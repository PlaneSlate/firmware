#include "esp_usb_sd.hpp"
#include "esp_livery_update.hpp"
#include "esp_firmware_update.hpp"
#include "esp_mini_diagnostics.hpp"
#include "esp_live.hpp"
#include "esp_ui.hpp"
#include "esp_ogn.hpp"
#include "product.hpp"
#include "planeslate/missing_reports.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/sd_transfer.hpp"
#include "planeslate/map_cache.hpp"
#include "planeslate/route_enrichment.hpp"
#include "esp_services.hpp"
#include "esp_setup.hpp"
#include "esp_storage.hpp"
#include "esp_board.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/reference_mappings.hpp"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <new>
#include <esp_heap_caps.h>
#include <esp_vfs_fat.h>
#include <ctime>
#include <freertos/queue.h>
#include "planeslate/images.hpp"
#include <ArduinoJson.h>
#include <atomic>

namespace planeslate::esp {
namespace {
#if defined(PLANESLATE_MICRO)
constexpr std::size_t catalog_cache_limit=24,route_cache_limit=32;
#else
// Preserve the internal heap needed by the C6 transport. SD metadata need not
// retain every aircraft seen during a long session; routes expire independently.
constexpr std::size_t catalog_cache_limit=64,route_cache_limit=128;
#endif
SemaphoreHandle_t mutex = nullptr;
LiveInput pending;
std::string pending_map_key;
std::string pending_weather_key;
std::uint64_t map_revision=0;
LiveSnapshot published;
RouteEnrichmentHealth route_enrichment_health;
RainRadarHealth rain_radar_health;
MissingReports::AirlineStatus airline_report_status;
unsigned airline_report_attempts=0;
int airline_report_http=0;
TrackingRequest tracking_request;
unsigned configured_tracking_radius=50;
std::optional<RouteOverviewInput> route_request;
std::uint64_t route_request_revision=0;
#if defined(PLANESLATE_MINI)
RecentRouteMap recent_route_map;
struct CachedProximityMap {
    std::shared_ptr<const MapFrame> frame;
    std::string aircraft_id;
    std::uint64_t map_revision=0;
};
CachedProximityMap cached_proximity_map;
Millis mini_route_requested_at=0;
std::optional<Millis> mini_route_first_map_ms,mini_route_complete_map_ms;
MapCache::CartoTiming mini_carto_timing;
#endif
bool profile_pending=false;
bool profile_running=false;
std::string profile_result="{\"state\":\"idle\"}";
Millis profile_started=0;
bool places_pending=false,places_ready=false;
unsigned places_generation=0;
PlacesCatalog places_result;
HealthStorage storage_health;
HealthStorage measure_storage_health(Files& files,Millis now){
    HealthStorage out;out.measured=true;out.measured_at=now;out.mounted=storage_ready();if(!out.mounted)return out;
    std::uint64_t total=0,free=0;if(esp_vfs_fat_info("/sdcard",&total,&free)==ESP_OK){out.total_bytes=total;out.free_bytes=free;}
    const auto raw=installed_manifest(files,"catalog");JsonDocument catalog;
    if(raw.status==ReadStatus::ok&&validate_catalog_manifest(files,raw.data,false)&&!deserializeJson(catalog,raw.data)){
        out.catalog_version=catalog["version"].as<std::string>();bool readable=true;
        for(const char* table:{"aircraft","airlines","aliases","registrations"})for(const char* kind:{"index","data"}){
            const auto meta=catalog["tables"][table][kind];auto input=files.open(meta["path"].as<std::string>());char first;
            const bool ok=input&&(!meta["bytes"].as<unsigned>()||input->read(&first,1)==1);readable=readable&&ok;
            if(std::string(table)=="aircraft"&&!ok)out.aircraft_catalog=false;
        }
        out.files_readable=readable;out.aircraft_catalog=readable&&catalog["tables"]["aircraft"]["entries"].as<unsigned>()>0;
        out.airline_catalog=readable&&catalog["tables"]["airlines"]["entries"].as<unsigned>()>0;
    }
    const auto library=installed_manifest(files,"library");JsonDocument manifest;
    if(library.status==ReadStatus::ok&&!deserializeJson(manifest,library.data)&&manifest["schema"]==1&&manifest["index"]["entries"].is<unsigned>()){
        out.asset_version=manifest["version"].as<std::string>();const auto path=manifest["index"]["path"].as<std::string>();
        const auto prefix="library/generations/"+out.asset_version+"/";
        if(safe_relative_path(path)&&path.compare(0,prefix.size(),prefix)==0){auto input=files.open(path);char first;out.livery_manifest=input&&input->read(&first,1)==1;}
    }
    return out;
}
struct NetworkRequest { Millis started=0,admitted=0,completed=0;bool probe=false;bool receiver=false;std::string url;std::size_t limit=0;HttpReply reply;std::string report;MissingReportKind kind=MissingReportKind::livery; };
struct NetworkJob : NetworkRequest {std::atomic<bool> done{false},cancelled{false};};
using NetworkJobOwner=std::shared_ptr<NetworkJob>;
portMUX_TYPE route_timing_lock=portMUX_INITIALIZER_UNLOCKED;
std::array<RouteTiming,16> route_timings{};unsigned route_timing_count=0,route_timing_next=0,route_sample_id=0;
NetworkJobOwner route_probe;Millis route_probe_started=0;
bool route_url(const std::string& url){return url.rfind("https://api.adsbdb.com/v0/callsign/",0)==0;}
void record_route_timing(RouteTiming& sample,bool update=false){
    portENTER_CRITICAL(&route_timing_lock);
    if(update){for(auto& old:route_timings)if(old.id&&old.id==sample.id){old=sample;break;}}
    else{sample.id=++route_sample_id;route_timings[route_timing_next++%route_timings.size()]=sample;route_timing_count=std::min<unsigned>(route_timing_count+1,route_timings.size());}
    portEXIT_CRITICAL(&route_timing_lock);
}
QueueHandle_t network_jobs=nullptr,receiver_jobs=nullptr,enrichment_jobs=nullptr;
SemaphoreHandle_t network_done=nullptr;
NetworkRequest preview_job;
std::atomic<bool> preview_ready{false},preview_requested{false};
bool preview_pending=false;
unsigned preview_id=0;
Millis preview_started=0;

void network_worker(void* argument){
    const auto jobs=argument?receiver_jobs:network_jobs;
    HttpsTransport transport;
    Millis next_stack_sample=0;
    for(;;){
        mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::idle);
        NetworkJobOwner* queued=nullptr;
        // One TLS worker, with a separate bounded low-priority handoff. A
        // background route/weather request cannot occupy the map/traffic slot.
        const bool received=argument?xQueueReceive(jobs,&queued,portMAX_DELAY)==pdTRUE:
            (xQueueReceive(network_jobs,&queued,0)==pdTRUE||xQueueReceive(enrichment_jobs,&queued,pdMS_TO_TICKS(20))==pdTRUE);
        if(received){
            auto job=std::move(*queued);delete queued;
            mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::request);
            const auto job_started=static_cast<Millis>(esp_timer_get_time()/1000);
            if(!job->cancelled.load())job->reply=job->report.empty()?(job->receiver?transport.get_receiver(job->url,job->limit):transport.get(job->url,job->limit)):post_missing_report(job->report,[job]{return !job->cancelled.load();},job->kind);
            mini_diag::add(mini_diag::Counter::completed);mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::complete);
            job->completed=static_cast<Millis>(esp_timer_get_time()/1000);
            if(route_url(job->url)){
                auto& sample=job->reply.route_timing;sample.admission_ms=job->admitted>=job->started?job->admitted-job->started:0;sample.queue_ms=job_started>=job->admitted?job_started-job->admitted:0;sample.probe=job->probe;sample.http=job->reply.status;
                if(job->probe&&job->reply.status==200){const auto at=esp_timer_get_time();const auto parsed=parse_route_response(job->reply.body,job->url.substr(job->url.find_last_of('/')+1));sample.parse_us=esp_timer_get_time()-at;sample.observed=true;}
                record_route_timing(sample);
            }
            job->done.store(true,std::memory_order_release);
            if(millis()>=next_stack_sample){next_stack_sample=millis()+60000;Serial.printf("[network-worker] stack_free_min=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));}
        }
    }
}
// Only HTTPS moves to another task. All SD access remains on the data task,
// including selection updates while TLS/DNS/downloads are pending.
class ResponsiveHttp final : public HttpTransport {
public:
    bool enrichment=false;
    void cancel_background(){for(auto& item:background_)item.second->cancelled.store(true);background_.clear();}
    int last_report_status=0;
    HttpReply get_background(const std::string& url,std::size_t limit) override {
        if(usb_sd_active()||livery_update_busy()||firmware_update_busy()){HttpReply r;r.cancelled=true;return r;}
        auto found=background_.find(url);
        if(found!=background_.end()){
            const auto& job=found->second;
            if(job->done.load(std::memory_order_acquire)){auto reply=std::move(job->reply);reply.request_started_at=job->started;if(reply.route_timing.id){reply.route_timing.pickup_ms=static_cast<Millis>(esp_timer_get_time()/1000)-job->completed;record_route_timing(reply.route_timing,true);}background_.erase(found);return reply;}
            if(static_cast<Millis>(esp_timer_get_time()/1000)-job->started>=60000){job->cancelled.store(true);background_.erase(found);return {0,{},"External request deadline exceeded",0};}
        }else{
            const auto at=static_cast<Millis>(esp_timer_get_time()/1000);
            for(auto it=background_.begin();it!=background_.end();){
                const auto& job=it->second;
                if(at-job->started>=60000){
                    job->cancelled.store(true);it=background_.erase(it);
                }else ++it;
            }
            // Keep admitted tiles until their caller collects them. Evicting
            // one whenever a fifth URL is considered can endlessly restart a
            // large cold route, even if that fifth request cannot be queued.
            if(background_.size()>=4){HttpReply reply;reply.pending=true;return reply;}
            auto job=std::make_shared<NetworkJob>();job->url=url;job->limit=limit;job->started=static_cast<Millis>(esp_timer_get_time()/1000);
            auto* queued=new(std::nothrow)NetworkJobOwner(job);
            if(!queued)return {0,{},"Network queue allocation failed",0};
            const auto now=job->started;
            if(route_url(url)){auto wait=route_admission_.find(url);if(wait!=route_admission_.end())job->started=wait->second;}
            job->admitted=now;
            if(xQueueSend(enrichment?enrichment_jobs:network_jobs,&queued,0)==pdTRUE){route_admission_.erase(url);background_[url]=std::move(job);}else{delete queued;if(route_url(url)){if(route_admission_.size()>=4)route_admission_.erase(route_admission_.begin());route_admission_.emplace(url,job->started);}}
        }
        HttpReply reply;reply.pending=true;return reply;
    }
    void route_observed(const HttpReply& reply,std::uint32_t parse_us)override{if(reply.route_timing.id){auto sample=reply.route_timing;sample.parse_us=parse_us;sample.observed=true;record_route_timing(sample,true);}}
    std::function<void()> while_waiting;
    HttpReply get(const std::string& url,std::size_t limit) override {
        if(usb_sd_active()||livery_update_busy()||firmware_update_busy()){HttpReply reply;reply.cancelled=true;return reply;}
        mini_diag::add(mini_diag::Counter::jobs);
        auto job=std::make_shared<NetworkJob>();job->url=url;job->limit=limit;
        return run(job);

    }
    HttpReply get_receiver(const std::string& url,std::size_t limit) override {
        if(usb_sd_active()||livery_update_busy()||firmware_update_busy()){HttpReply r;r.cancelled=true;return r;}
        auto job=std::make_shared<NetworkJob>();job->url=url;job->limit=limit;job->receiver=true;return run(job);
    }
    bool report(const std::string& body,const std::function<bool()>& current,MissingReportKind kind=MissingReportKind::livery) {
        last_report_status=0;
        mini_diag::add(mini_diag::Counter::jobs);
        if(!current())return false;
        auto job=std::make_shared<NetworkJob>();job->report=body;job->kind=kind;
        auto reply=run(job,current);last_report_status=reply.status;return reply.status==202;
    }
private:
    std::map<std::string,NetworkJobOwner> background_;
    std::map<std::string,Millis> route_admission_;
    HttpReply run(const NetworkJobOwner& job,const std::function<bool()>& allowed={}){
        if(while_waiting)while_waiting();
        mini_diag::mark(mini_diag::Lane::handoff,mini_diag::Phase::queued);
        auto* queued=new(std::nothrow)NetworkJobOwner(job);
        if(!queued)return {0,{},"Network queue allocation failed",0};
        job->admitted=static_cast<Millis>(esp_timer_get_time()/1000);if(!job->started)job->started=job->admitted;
        if(xQueueSendToFront(job->receiver&&job->url.rfind("http://",0)==0?receiver_jobs:network_jobs,&queued,pdMS_TO_TICKS(100))!=pdTRUE){
            delete queued;mini_diag::mark(mini_diag::Lane::handoff,mini_diag::Phase::idle);
            return {0,{},"Network worker busy",0};
        }
        const auto started=millis();mini_diag::mark(mini_diag::Lane::handoff,mini_diag::Phase::request);
        while(!job->done.load(std::memory_order_acquire)){
            if((allowed&&!allowed())||static_cast<std::uint32_t>(millis()-started)>=60000){
                job->cancelled.store(true);mini_diag::mark(mini_diag::Lane::handoff,mini_diag::Phase::idle);
                // The worker owns its reference until completion. No queued
                // pointer or consent callback can outlive a caller stack frame.
                return {0,{},"Network worker deadline exceeded",0};
            }
            if(while_waiting)while_waiting();vTaskDelay(pdMS_TO_TICKS(20));
        }
        mini_diag::mark(mini_diag::Lane::handoff,mini_diag::Phase::idle);
        return std::move(job->reply);
    }
};
class CancelableHttp final : public HttpTransport {
public:
    ResponsiveHttp transport;
    HttpReply get_background(const std::string& url,std::size_t limit) override {
        if(current&&!current()){HttpReply r;r.cancelled=true;return r;}
        return transport.get_background(url,limit);
    }
    HttpReply get_receiver(const std::string& url,std::size_t limit) override {
        if(current&&!current()){HttpReply r;r.cancelled=true;return r;}
        return transport.get_receiver(url,limit);
    }
    std::function<bool()> current;
    HttpReply get(const std::string& url,std::size_t limit) override {
        if(current&&!current())return {0,{},"Search cancelled",0};
        return transport.get(url,limit);
    }
};
std::string sd_status = "Starting SD";
Millis next_input = 0;
unsigned downloaded_tiles=0,map_sd_hits=0,map_sd_writes=0;
bool map_fallback=false;
std::string map_error;
LiveInput inputs() {
    xSemaphoreTake(mutex, portMAX_DELAY); auto value = pending; xSemaphoreGive(mutex); return value;
}
void worker(void*) {
    CancelableHttp transport;
    DirectoryFiles rain_cache("/sdcard/planeslate/weather-cache");
    ResponsiveHttp rain_http;rain_http.enrichment=true;
    RainRadar rain(rain_http,&rain_cache,product.layout==Layout::compact?1024*1024:4*1024*1024);
    AdsbLolProvider provider(transport, reference::mappings,[]{return static_cast<Millis>(esp_timer_get_time()/1000);},true,[](Millis ms){delay(static_cast<unsigned>(ms));});
    auto* trail_memory=heap_caps_malloc(sizeof(TrailStorage),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    auto* trail_storage=trail_memory?new(trail_memory)TrailStorage{}:nullptr;
    AircraftTrails trails(trail_storage); // Task-lifetime pool; null safely disables collection.
    TrailSnapshots trail_frames([&]()->std::shared_ptr<TrailStorage>{
        if(!trails.available())return {};
        auto* raw=heap_caps_malloc(sizeof(TrailStorage),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!raw)return {};
        return {new(raw)TrailStorage{},[](TrailStorage* p){p->~TrailStorage();heap_caps_free(p);}};
    });
    auto* tracking_memory=heap_caps_malloc(sizeof(TrackingTrail),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    TrackingHistory tracking_history(tracking_memory?new(tracking_memory)TrackingTrail{}:nullptr);
    TrackingTrailSnapshots tracking_frames([&]()->std::shared_ptr<TrackingTrail>{
        if(!tracking_history.available())return {};
        auto* raw=heap_caps_malloc(sizeof(TrackingTrail),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!raw)return {};
        return {new(raw)TrackingTrail{},[](TrackingTrail* p){p->~TrackingTrail();heap_caps_free(p);}};
    });
    CatalogVerificationCache catalog_verification;
    DirectoryFiles daily("/sdcard/planeslate/daily"), library("/sdcard",&catalog_verification);
    MissingReports reports(library);
    CatalogLibrary catalog(library);
    DirectoryFiles map_files("/sdcard/planeslate/map-cache");
    ResponsiveHttp map_http;MapCache maps(map_files,map_http);
    std::uint64_t network_map_revision=0;
    AirportMapCache airport_maps(library);
    WeatherCache home_weather_cache,airport_weather_cache;NetworkJobOwner weather_job;bool weather_job_airport=false;std::uint64_t weather_revision=0;std::string applied_weather_key;
    TileLoader load_tile=[&](unsigned z,unsigned x,unsigned y){return maps.tile(z,x,y);};
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
    ResponsiveHttp route_http;AdsbDbRoutes local_routes(route_http,route_cache_limit,true);
#else
    ResponsiveHttp route_http;AdsbDbRoutes local_routes(route_http,route_cache_limit,true);
#endif
    route_http.enrichment=true;
    RouteEnrichment enriched_routes(route_http,local_routes,library,product.layout==Layout::compact?64:256);
#if defined(PLANESLATE_MICRO) || defined(PLANESLATE_MINI)
    // Keep task-lifetime snapshots in PSRAM so the data task has room for
    // catalog lookups and the cooperative work performed during network waits.
    void* data_object=heap_caps_malloc(sizeof(LiveData),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    void* tracking_object=heap_caps_malloc(sizeof(TrackingService),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!data_object||!tracking_object){heap_caps_free(data_object);heap_caps_free(tracking_object);Serial.println("[data-start] service_memory_unavailable");vTaskDelete(nullptr);return;}
    auto& data=*new(data_object)LiveData(provider,daily,library,&enriched_routes,load_tile,catalog_cache_limit,&trails);
#else
    LiveData data(provider, daily, library, &enriched_routes,load_tile,catalog_cache_limit,&trails);
#endif
    data.airport_map_cache(airport_maps);
    data.ogn_aircraft=[](const LiveInput& input){return read_ogn(input.ogn,input.location);};
    data.ogn_day_identity=ogn_day_identity;
    data.ogn_directory_revision=[](){
        const auto health=ogn_status();
        return health.directory_ready?health.directory_updated:std::nullopt;
    };
    std::vector<std::string> startup_stages;
    std::function<void()> foreground_progress;
    data.progress=[&](const char* stage){if(std::find(startup_stages.begin(),startup_stages.end(),stage)==startup_stages.end()){startup_stages.push_back(stage);Serial.printf("[receiver-start] stage=%s stack=%u\n",stage,unsigned(uxTaskGetStackHighWaterMark(nullptr)));}if(foreground_progress)foreground_progress();vTaskDelay(1);};
    data.statistics_airport_position(offline_airport_position);
    if(product.layout==Layout::large)data.airport_mode_position(offline_airport_mode_position);
    AdsbDbRoutes routes(transport,route_cache_limit);
    routes.preferred(enriched_routes);
#if defined(PLANESLATE_MICRO) || defined(PLANESLATE_MINI)
    auto& tracking=*new(tracking_object)TrackingService(provider,routes,library,reference::mappings,load_tile,catalog_cache_limit,&trails,&tracking_history);
#else
    TrackingService tracking(provider,routes,library,reference::mappings,load_tile,catalog_cache_limit,&trails,&tracking_history);
#endif
#if defined(PLANESLATE_MICRO)
    // The data task can refresh selection from inside an HTTPS wait. Keep its
    // large, task-owned snapshots off that stack, which also serves route math.
    struct WorkerScratch {
        LiveInput input;
        std::optional<TrackingSnapshot> previous_tracking;
        RouteOverviewService overview;
        WorkerScratch(Files& files,const TileLoader& loader):overview(files,loader){}
    };
    void* scratch_memory=heap_caps_malloc(sizeof(WorkerScratch),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!scratch_memory){
        data.~LiveData();tracking.~TrackingService();
        heap_caps_free(data_object);heap_caps_free(tracking_object);
        Serial.println("[data-start] scratch_memory_unavailable");vTaskDelete(nullptr);return;
    }
    auto& scratch=*new(scratch_memory)WorkerScratch(library,load_tile);
    auto& overview=scratch.overview;
#else
    RouteOverviewService overview(library,load_tile);
#endif
    const auto map_attribution=[&]{return maps.attribution();};
    const auto map_uses_fallback=[&]{return maps.fallback();};
    const auto map_can_download=[&]{return maps.can_download();};
    overview.source(map_attribution,map_uses_fallback,map_can_download);
    data.map_source(map_attribution,map_uses_fallback,map_can_download);
    tracking.map_source(map_attribution,map_uses_fallback,map_can_download);
    auto publish_selection=[&](const LiveInput& latest){
        const auto& ready=data.snapshot();
        xSemaphoreTake(mutex,portMAX_DELAY);
#if defined(PLANESLATE_MINI)
        if(latest.detail_kind==5&&pending.detail_kind==5&&latest.detail_target&&pending.detail_target&&
           ready.detail_image_id==latest.detail_target->icao24&&ready.detail_image_id==pending.detail_target->icao24&&
           same_map_context(latest,pending)){
            published.detail_image_id=ready.detail_image_id;
            published.detail_map=ready.detail_map;
        }
#endif
        if(same_observation_context(latest,pending)&&latest.altitude_filter==pending.altitude_filter&&latest.selected_icao24==pending.selected_icao24){
            published.selected_icao24=ready.selected_icao24;published.livery=ready.livery;
            published.livery_cache_metrics=ready.livery_cache_metrics;published.image=ready.image;published.detail_images=ready.detail_images;published.airline_logo=ready.airline_logo;published.logo_asset=ready.logo_asset;published.selected_route=ready.selected_route;published.selected_aircraft=ready.selected_aircraft;published.selected_contact=ready.selected_contact;
            if(latest.detail_kind==pending.detail_kind){published.detail_catalog=ready.detail_catalog;published.detail_livery=ready.detail_livery;published.detail_neutral=ready.detail_neutral;published.detail_logo=ready.detail_logo;published.detail_image_id=ready.detail_image_id;published.airline_day=ready.airline_day;published.provider_name=ready.provider_name;if(same_map_context(latest,pending))published.detail_map=ready.detail_map;}
            published.alliance=ready.alliance;published.alliance_airline=ready.alliance_airline;published.alliance_role=ready.alliance_role;
            published.alliance_logo_group=ready.alliance_logo_group;published.alliance_logo_offset=ready.alliance_logo_offset;
            published.alliance_member_logos=ready.alliance_member_logos;
            // Publish the matching traffic freshness with the prepared card
            // while map HTTPS is pending, rather than waiting for every tile.
            published.traffic=ready.traffic;published.now=ready.now;published.traffic_status=ready.traffic_status;
            if(same_map_context(latest,pending))published.radar_population=latest.map_center?ready.radar_population:ready.traffic.population;
            const auto& requested=latest.statistics_request;const auto& pending_request=pending.statistics_request;
            bool same_statistics=requested.kind==pending_request.kind&&requested.tab==pending_request.tab&&requested.rows.size()==pending_request.rows.size()&&latest.statistics_tail_logo==pending.statistics_tail_logo&&latest.statistics_logos_enabled==pending.statistics_logos_enabled;
            if(same_statistics)for(unsigned i=0;i<requested.rows.size();++i)if(requested.rows[i].key!=pending_request.rows[i].key)same_statistics=false;
            if(same_statistics){published.statistics_assets=ready.statistics_assets;published.statistics_assets_revision=ready.statistics_assets_revision;published.statistics_preview_metrics=ready.statistics_preview_metrics;}
            published.look_outside=ready.look_outside;published.look_outside_livery=ready.look_outside_livery;published.look_outside_image=ready.look_outside_image;
        }
        xSemaphoreGive(mutex);
    };
    Millis next_ogn_publication=0;
    bool refreshing_selection=false;
    auto refresh_selection=[&](bool network_wait=false){
        if(refreshing_selection||usb_sd_active()||livery_update_busy()||firmware_update_busy())return;
        // A receiver request can invoke the network wait callback again.
        refreshing_selection=true;
        auto latest=inputs();latest.storage_ready=storage_ready();
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        mini_diag::mark(mini_diag::Lane::selection,mini_diag::Phase::traffic);
        if(!network_wait&&latest.ogn.enabled&&now>=next_ogn_publication){
            next_ogn_publication=now+750;
            data.refresh_ogn(latest,now);
            if(data.traffic_ready)data.traffic_ready(latest);
        }
        data.refresh_receiver(latest,now,[&]{return same_observation_context(latest,inputs())&&latest.storage_ready==storage_ready();});
        data.refresh_selection(latest,now,[&]{auto next=inputs();return
            same_observation_context(latest,next)&&latest.altitude_filter==next.altitude_filter&&latest.selected_icao24==next.selected_icao24&&
            latest.layout==next.layout&&latest.storage_ready==storage_ready();});
        mini_diag::mark(mini_diag::Lane::selection,mini_diag::Phase::idle);
        publish_selection(latest);
        refreshing_selection=false;
    };
#if defined(PLANESLATE_MINI)
    MapCache cached_route_tiles(map_files,map_http);
    OfflineMap cached_route(library,[&](unsigned z,unsigned x,unsigned y){return cached_route_tiles.tile(z,x,y);});
    cached_route.source([&]{return cached_route_tiles.attribution();},[&]{return cached_route_tiles.fallback();});
    std::string attempted_proximity;
    std::uint64_t attempted_proximity_revision=0;
    Millis next_proximity_attempt=0;
    const auto publish_cached_proximity=[&]{
        if(!storage_ready()||usb_sd_active()||livery_update_busy()||firmware_update_busy())return;
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(pending.detail_kind!=5||pending.sleeping||!pending.location||
           !pending.detail_target||!pending.detail_target->position){
            xSemaphoreGive(mutex);
            attempted_proximity.clear();
            return;
        }
        const auto& target=*pending.detail_target;
        const auto home=*pending.location,position=*target.position;
        const auto& radar=published.radar_map;
        const auto& detail=published.detail_map;
        const auto& cached=cached_proximity_map;
        const bool complete_radar=radar&&radar->loaded&&radar->loaded==radar->expected&&
            mini_proximity_fits(radar->viewport,home,position);
        const bool complete_detail=detail&&detail->loaded&&detail->loaded==detail->expected&&
            published.detail_image_id==target.icao24&&mini_proximity_fits(detail->viewport,home,position);
        const bool usable_cache=cached.frame&&cached.aircraft_id==target.icao24&&
            cached.map_revision==pending.map_revision&&mini_proximity_fits(cached.frame->viewport,home,position);
        if(complete_radar||complete_detail||usable_cache||
           (attempted_proximity==target.icao24&&attempted_proximity_revision==pending.map_revision&&now<next_proximity_attempt)){
            xSemaphoreGive(mutex);
            return;
        }
        const auto request=pending;
        const auto map_key=pending_map_key;
        xSemaphoreGive(mutex);
        attempted_proximity=request.detail_target->icao24;
        attempted_proximity_revision=request.map_revision;
        next_proximity_attempt=now+2000;
        const auto still_open=[&]{
            return pending.detail_kind==5&&pending.detail_target&&
                pending.detail_target->icao24==request.detail_target->icao24&&
                !pending.sleeping&&same_map_context(request,pending);
        };
        const auto current=[&]{
            xSemaphoreTake(mutex,portMAX_DELAY);
            const bool same=still_open();
            xSemaphoreGive(mutex);
            return same&&!usb_sd_active()&&!livery_update_busy()&&!firmware_update_busy();
        };
        cached_route_tiles.configure(request.map_style,map_key);
        cached_route_tiles.begin_cached(std::time(nullptr),now,true);
        auto frame=cached_route.render_proximity(home,position,now,current,{},800);
        if(!frame||!frame->loaded)return;
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(still_open())cached_proximity_map={std::move(frame),request.detail_target->icao24,request.map_revision};
        xSemaphoreGive(mutex);
    };
    MapCache mini_route_tiles(map_files,map_http);
    RouteOverviewService mini_route_overview(library,[&](unsigned z,unsigned x,unsigned y){
        return mini_route_tiles.tile(z,x,y);
    });
    mini_route_overview.source([&]{return mini_route_tiles.attribution();},
        [&]{return mini_route_tiles.fallback();},[&]{return mini_route_tiles.can_download();});
    std::uint64_t active_route_revision=0;
    Millis next_route_poll=0;
    const auto pump_mini_route=[&]{
        if(usb_sd_active()||livery_update_busy()||firmware_update_busy())return;
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        xSemaphoreTake(mutex,portMAX_DELAY);
        const auto revision=route_request_revision;
        if(!route_request||pending.sleeping){
            xSemaphoreGive(mutex);
            if(active_route_revision){
                map_http.cancel_background();
                mini_route_overview.tick({},Layout::large,0,now,[]{return true;},false);
                active_route_revision=0;
            }
            return;
        }
        if(revision==active_route_revision&&now<next_route_poll){
            xSemaphoreGive(mutex);
            return;
        }
        if(revision!=active_route_revision){
            map_http.cancel_background();
            mini_route_overview.tick({},Layout::large,0,now,[]{return true;},false);
            active_route_revision=revision;
        }
        next_route_poll=now+250;
        auto input=*route_request;
        const auto style_revision=pending.map_revision;
        const auto map_style=pending.map_style;
        const auto map_key=pending_map_key;
        xSemaphoreGive(mutex);

        const auto& local=data.snapshot();
        if(local.selected_aircraft&&local.selected_aircraft->aircraft.icao24==input.aircraft.icao24){
            input.aircraft=local.selected_aircraft->aircraft;
            input.contact=local.selected_contact;
            if(local.selected_route)input.route=local.selected_route;
        }
        const auto storage=storage_ready();
        xSemaphoreTake(mutex,portMAX_DELAY);
        auto reopen=storage&&input.route?recent_route_map.find(*input.route,style_revision,now):nullptr;
        xSemaphoreGive(mutex);
        const auto current=[revision,style_revision]{
            xSemaphoreTake(mutex,portMAX_DELAY);
            const bool same=route_request_revision==revision&&pending.map_revision==style_revision&&!pending.sleeping;
            xSemaphoreGive(mutex);
            return same&&!usb_sd_active()&&!livery_update_busy()&&!firmware_update_busy();
        };
        mini_route_tiles.configure(map_style,map_key);
        mini_route_tiles.begin(std::time(nullptr),now,storage,[current]{
            const auto latest=inputs();
            return latest.online&&latest.clock_valid&&current();
        },true,map_style!="osm"&&!stadia_style(map_style));
        mini_route_overview.tick(input,Layout::large,style_revision,now,current,true,false,true,std::move(reopen));
        const auto ready_at=static_cast<Millis>(esp_timer_get_time()/1000);
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(route_request_revision==revision&&pending.map_revision==style_revision&&!pending.sleeping){
            route_request=std::move(input);
            published.route_overview=mini_route_overview.snapshot();
            const auto& frame=published.route_overview.map;
            if(storage&&published.route_overview.route&&frame&&frame->loaded){
                recent_route_map.remember(*published.route_overview.route,frame,style_revision,ready_at);
                if(!mini_route_first_map_ms)mini_route_first_map_ms=ready_at-mini_route_requested_at;
                if(frame->loaded==frame->expected&&!mini_route_complete_map_ms)
                    mini_route_complete_map_ms=ready_at-mini_route_requested_at;
            }
        }
        xSemaphoreGive(mutex);
    };
#endif
    data.selection_ready=publish_selection;
    data.traffic_ready=[&](const LiveInput& latest){
        const auto& ready=data.snapshot();xSemaphoreTake(mutex,portMAX_DELAY);
        if(same_observation_context(latest,pending)){
            published.traffic=ready.traffic;published.now=ready.now;published.traffic_status=ready.traffic_status;
            published.adsb_last_success=ready.adsb_last_success;
            if(!latest.map_center)published.radar_population=ready.traffic.population;
        }
        xSemaphoreGive(mutex);
    };
#if defined(PLANESLATE_MINI)
    bool proximity_cache_only=false;
    data.proximity_cache_pass=[&](bool cached){proximity_cache_only=cached;};
    data.radar_ready=[&](const LiveInput& latest){
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(same_map_context(latest,pending))published.radar_map=data.snapshot().radar_map;
        xSemaphoreGive(mutex);
    };
#endif
    const auto while_waiting=[&]{
        if(refreshing_selection)return;
#if defined(PLANESLATE_MINI)
        // Route map work stays on the SD-owning data task and never waits on HTTPS.
        pump_mini_route();
        publish_cached_proximity();
#endif
        refresh_selection(true);
    };
#if defined(PLANESLATE_MINI)
    // Service foreground maps at safe data-stage boundaries as well as during
    // HTTPS waits. Long SD/statistics work must not delay collecting ready tiles.
    foreground_progress=[&]{pump_mini_route();publish_cached_proximity();};
#endif
    transport.transport.while_waiting=while_waiting;
    map_http.while_waiting=while_waiting;
    Millis next_diagnostic = 0;
    Millis next_airline_scan = 0;
    Millis next_aircraft_scan = 0;
    Millis next_storage_health=0;
    bool startup_sample=true;
#if defined(PLANESLATE_MICRO)
    bool first_traffic_logged=false,first_livery_logged=false;
#endif
    for (;;) {
        const auto now = static_cast<Millis>(esp_timer_get_time() / 1000);
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::storage);
        tick_storage(now);
        if(!storage_ready()){
            catalog_verification.invalidate();
#if defined(PLANESLATE_MINI)
            xSemaphoreTake(mutex,portMAX_DELAY);
            recent_route_map={};
            cached_proximity_map={};
            xSemaphoreGive(mutex);
#endif
        }
        if(startup_sample)Serial.printf("[data-start] phase=storage stack_free=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        xSemaphoreTake(mutex,portMAX_DELAY);auto probe=route_probe;xSemaphoreGive(mutex);
        if(probe&&!probe->admitted&&!probe->done.load()){
            auto* queued=new(std::nothrow)NetworkJobOwner(probe);if(queued){probe->admitted=now;if(xQueueSend(network_jobs,&queued,0)!=pdTRUE){probe->admitted=0;delete queued;}}
        }
        auto update_input=inputs();
        if(!livery_update_busy()&&!firmware_update_busy()&&tick_usb_sd(now,storage_ready())){
            // No display-time readers race USB writes: this worker owns all SD access.
            vTaskDelay(pdMS_TO_TICKS(2));continue;
        }
        if(usb_sd_changed()){
            catalog_verification.invalidate();
            data.invalidate_livery();tracking.invalidate_livery();
        }
        if(usb_tail_changed())data.invalidate_airline_tails();
        if(usb_private_livery_changed()){data.invalidate_livery();tracking.invalidate_livery();}
        if(usb_sd_active()){vTaskDelay(pdMS_TO_TICKS(2));continue;}
#if defined(PLANESLATE_MINI)
        pump_mini_route();
        publish_cached_proximity();
#endif
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update);
        tick_update_plan(storage_ready(),update_input.online, !update_input.sleeping,update_input.auto_catalog_updates,update_input.auto_asset_updates);
        if(update_input.auto_firmware_checks&&!livery_update_busy())schedule_firmware_check(update_input.online);
        tick_firmware_update();
        if(tick_livery_update(storage_ready())){
            catalog_verification.invalidate();
            data.invalidate_livery();tracking.invalidate_livery();
        }
        if(startup_sample){Serial.printf("[data-start] phase=content stack_free=%u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));startup_sample=false;}
        if(livery_update_busy()||firmware_update_busy()){vTaskDelay(pdMS_TO_TICKS(2));continue;}
        if(preview_requested.exchange(false,std::memory_order_acquire)){
            if(now-preview_started>=30000)preview_job.reply={0,{},"Preview expired",0};
            else preview_job.reply=map_http.get(preview_job.url,preview_job.limit);
            preview_ready.store(true,std::memory_order_release);
            continue;
        }
        if(now>=next_storage_health){
            next_storage_health=now+60000;auto measured=measure_storage_health(library,now);measured.cache_bytes=maps.memory_bytes();
            xSemaphoreTake(mutex,portMAX_DELAY);storage_health=std::move(measured);xSemaphoreGive(mutex);
        }
        unsigned places_job=0;
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(places_pending){places_pending=false;places_job=places_generation;}
        xSemaphoreGive(mutex);
        if(places_job){
            auto result=load_places_catalog(library,[](std::size_t size){return static_cast<std::uint8_t*>(heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));},[](std::uint8_t* p){heap_caps_free(p);});
            xSemaphoreTake(mutex,portMAX_DELAY);
            if(places_job==places_generation){places_result=std::move(result);places_ready=true;}
            xSemaphoreGive(mutex);continue;
        }
        bool run_profile=false;std::optional<Aircraft> profile_aircraft;
        xSemaphoreTake(mutex,portMAX_DELAY);
        if(profile_pending){profile_pending=false;profile_running=true;run_profile=true;profile_result="{\"state\":\"running\"}";
            if(published.selected_aircraft)profile_aircraft=published.selected_aircraft->aircraft;}
        xSemaphoreGive(mutex);
        if(run_profile){
            JsonDocument report;
            if(profile_aircraft){
                const auto result=compare_livery(library,*profile_aircraft,product.layout,[]{return !usb_sd_active()&&!livery_update_busy()&&!firmware_update_busy();});
                report["state"]=result.identical?"complete":"failed";report["identical_pixels"]=result.identical;report["warmup_us"]=result.warmup_us;
                auto fields=[&](const char* name,const LiveryMeasurement& sample){auto row=report[name].to<JsonObject>();
                    row["lookup_us"]=sample.lookup_us;row["decode_us"]=sample.decode_us;row["lookup_bytes"]=sample.lookup_bytes;row["decode_bytes"]=sample.decode_bytes;row["cache_bytes"]=sample.cache_bytes;};
                fields("baseline",result.baseline);fields("indexed",result.indexed);
            }else report["state"]="no_aircraft";
            std::string response;serializeJson(report,response);xSemaphoreTake(mutex,portMAX_DELAY);profile_result=std::move(response);profile_running=false;xSemaphoreGive(mutex);
            continue;
        }
        xSemaphoreTake(mutex,portMAX_DELAY);
#if defined(PLANESLATE_MICRO)
        auto& input=scratch.input;
        input=pending;
#else
        auto input=pending;
#endif
        auto map_key=pending_map_key;auto weather_key=pending_weather_key;xSemaphoreGive(mutex);
        if(network_map_revision!=input.map_revision){map_http.cancel_background();network_map_revision=input.map_revision;}
        static unsigned input_reads=0;if(input_reads<6){++input_reads;Serial.printf("[data-input] location=%u online=%u clock=%u mode=%s\n",input.location.has_value(),input.online,input.clock_valid,input.receiver_mode.c_str());}
        static unsigned last_flags=~0u;const unsigned flags=unsigned(input.location.has_value())|(unsigned(input.online)<<1)|(unsigned(input.clock_valid)<<2);
        if(flags!=last_flags){last_flags=flags;Serial.printf("[data-input-state] flags=%u\n",flags);}
        input.storage_ready=storage_ready();maps.configure(input.map_style,map_key);
        auto& weather_cache=input.weather_target?airport_weather_cache:home_weather_cache;
        {
            const auto weather_location=input.weather_target?std::optional<Position>{input.weather_target->position}:input.location;
            const auto weather_zone=input.weather_target?std::string("auto"):input.timezone_name;
            if(applied_weather_key!=weather_key){weather_cache.configure(weather_location,weather_zone,false,input.weather_update_minutes);applied_weather_key=weather_key;}
            weather_cache.configure(weather_location,weather_zone,input.weather_enabled,input.weather_update_minutes);
            if(weather_job&&(weather_revision!=weather_cache.revision()||weather_job_airport!=bool(input.weather_target))){weather_job->cancelled.store(true);weather_job.reset();}
            if(weather_job&&weather_job->done.load(std::memory_order_acquire)){
                if(weather_job->reply.status==200)weather_cache.accept(weather_job->reply.body,std::time(nullptr),now);
                else weather_cache.failure("Weather update unavailable",now,weather_job->reply.retry_after_seconds);
                weather_job.reset();
            }
        }
        const auto& home_weather=home_weather_cache.snapshot();
        if(input.today_over_enabled&&!input.today_observer_elevation_m&&input.location&&home_weather&&home_weather->available&&
           home_weather->location.latitude==input.location->latitude&&home_weather->location.longitude==input.location->longitude)
            input.today_observer_elevation_m=home_weather->terrain_elevation_m;
        transport.current={};
        local_routes.begin(now, [&] { return same_observation_context(input, inputs()); });

        struct OverviewWork {
            std::uint64_t revision,session,choice;
            bool local,round;
        };
        const auto prepare_overview=[&](const TrackingRequest* tracked)->std::optional<OverviewWork>{
            const bool local_only=!tracked;
            xSemaphoreTake(mutex,portMAX_DELAY);
            auto route_input=route_request;
            const auto route_revision=route_request_revision;
            const auto session=tracked?tracked->session:tracking_request.session;
            const auto choice=tracked?tracked->choice_revision:tracking_request.choice_revision;
            xSemaphoreGive(mutex);
#if defined(PLANESLATE_MINI)
            if(local_only||route_input)return {};
#else
            if(local_only&&!route_input)return {};
#endif
            const bool local_overview=route_input.has_value();
            if(route_input){
                const auto& local=data.snapshot();
                if(local.selected_aircraft&&local.selected_aircraft->aircraft.icao24==route_input->aircraft.icao24){
                    route_input->aircraft=local.selected_aircraft->aircraft;
                    if(!local_only||local.selected_route)route_input->route=local.selected_route;
                    route_input->contact=local.selected_contact;
                    // Retain the latest observation if this aircraft later leaves
                    // the local population; never jump back to the opening position.
                    xSemaphoreTake(mutex,portMAX_DELAY);
                    if(route_request_revision==route_revision)route_request=route_input;
                    xSemaphoreGive(mutex);
                }
            }else{
                const auto& t=tracking.snapshot();
                if(t.record.last)route_input=RouteOverviewInput{*t.record.last,t.route,t.record.last_contact,t.route_stale,t.record.requested};
            }
            const auto overview_current=[input,route_revision,session,choice]{
                auto latest=inputs();xSemaphoreTake(mutex,portMAX_DELAY);
                const bool same=route_request_revision==route_revision&&session==tracking_request.session&&choice==tracking_request.choice_revision;
                xSemaphoreGive(mutex);
                return same&&same_map_context(input,latest)&&
                    !latest.sleeping&&!usb_sd_active()&&!livery_update_busy()&&!firmware_update_busy();
            };
            const bool foreground_carto=local_overview&&mini_foreground_carto(input);
            maps.begin(std::time(nullptr),static_cast<Millis>(esp_timer_get_time()/1000),input.storage_ready,[&,overview_current,local_overview]{
                auto latest=inputs();const auto& frame=overview.snapshot().map;
                const bool unfinished=frame&&(frame->loading||(frame->loaded&&frame->loaded<frame->expected));
                return (input.tracking_overview_visible||local_overview||unfinished)&&overview_current()&&latest.online&&latest.clock_valid;
            // A Mini route keeps advancing from cache while tile requests run on the HTTPS task.
            },local_only||input.layout==Layout::compact,foreground_carto);
            mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::overview);
            const bool round_route=input.round_details;
            const auto overview_now=static_cast<Millis>(esp_timer_get_time()/1000);
            overview.tick(route_input,input.layout,input.map_revision,overview_now,overview_current,
                          input.tracking_overview_visible||local_overview,input.plus_dashboard,round_route);
            return OverviewWork{route_revision,session,choice,local_overview,round_route};
        };
        // The caller holds the publication mutex.
        const auto publish_overview=[&](const OverviewWork& work){
            if(route_request_revision!=work.revision||tracking_request.session!=work.session||
               tracking_request.choice_revision!=work.choice||!same_map_context(input,pending))return;
#if defined(PLANESLATE_MINI)
            if(route_request)return;
#endif
            published.route_overview=overview.snapshot();
        };
        std::optional<OverviewWork> route_work;
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO)
        // Build and publish the foreground map before other requests can
        // hold the data worker. Keep all tile and SD access on this task.
        route_work=prepare_overview(nullptr);
        if(route_work){
            xSemaphoreTake(mutex,portMAX_DELAY);
            publish_overview(*route_work);
            xSemaphoreGive(mutex);
        }
#endif

        const auto map_current=[input]{
            const auto latest=inputs();
#if defined(PLANESLATE_MINI)
            if(input.detail_kind==5){
                if(latest.detail_kind!=5)return false;
                const auto& expected=input.detail_target?input.detail_target->icao24:input.selected_icao24;
                const auto& current=latest.detail_target?latest.detail_target->icao24:latest.selected_icao24;
                if(expected!=current)return false;
            }
#endif
            return same_map_context(input,latest);
        };
        maps.begin(std::time(nullptr),now,input.storage_ready,[&,input,map_current]{
            auto latest=inputs();const auto& snapshot=data.snapshot();
            const auto& frame=input.airport_map_visible?snapshot.airport_basemap:snapshot.radar_map;
            const bool unfinished=(frame&&frame->loaded&&frame->loaded<frame->expected)||
                mini_airport_map_unfinished(latest,snapshot.airport_basemap.get());
#if defined(PLANESLATE_MINI)
            if(proximity_cache_only)return false;
#endif
            return map_network_allowed(latest,unfinished)&&map_current();
        },input.layout==Layout::compact&&input.detail_kind==5,mini_foreground_carto(input)&&(input.radar_visible||input.detail_kind==5));
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::traffic);
        data.tick(input,static_cast<Millis>(esp_timer_get_time()/1000),[&] { return same_observation_context(input,inputs()); },map_current);
        xSemaphoreTake(mutex, portMAX_DELAY);auto request=tracking_request;xSemaphoreGive(mutex);
        request.special_highlights=input.interest.special_highlights;
        transport.current=[request,input,revision=input.map_revision] {
            xSemaphoreTake(mutex,portMAX_DELAY);
            bool same=request.session==tracking_request.session&&request.choice_revision==tracking_request.choice_revision&&request.map_span_km==tracking_request.map_span_km&&request.show_other_aircraft==tracking_request.show_other_aircraft&&request.map_revision==tracking_request.map_revision;
            xSemaphoreGive(mutex);return same&&same_observation_context(input,inputs())&&request.map_revision==revision&&!usb_sd_active()&&!livery_update_busy()&&!firmware_update_busy();
        };
        maps.begin(std::time(nullptr),now,input.storage_ready,[request,revision=input.map_revision]{
            auto latest=inputs();xSemaphoreTake(mutex,portMAX_DELAY);
            bool visible=tracking_request.map_visible&&request.session==tracking_request.session&&request.choice_revision==tracking_request.choice_revision&&request.map_span_km==tracking_request.map_span_km&&request.show_other_aircraft==tracking_request.show_other_aircraft&&request.map_revision==tracking_request.map_revision;
            xSemaphoreGive(mutex);return visible&&request.map_revision==revision&&latest.online&&latest.clock_valid&&!latest.sleeping;
        },input.layout==Layout::compact);
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::tracking);
        tracking.tick(request,input.online,input.clock_valid,input.sleeping,input.storage_ready,input.layout,
                      static_cast<Millis>(esp_timer_get_time()/1000),transport.current);
        if(tracking.snapshot().record.last){
            enriched_routes.selected(tracking.snapshot().record.last->callsign,now);
            enriched_routes.observe_aircraft(*tracking.snapshot().record.last,now,input.utc,input.online&&input.clock_valid&&!input.sleeping);
        }
        refresh_selection();
        if(!route_work)route_work=prepare_overview(&request);
        xSemaphoreTake(mutex,portMAX_DELAY);
        const bool rain_enabled=pending.rain_radar_enabled;
        const bool rain_visible=pending.location&&pending.online&&pending.clock_valid&&!pending.sleeping;
        const auto rain_color=pending.rain_radar_color;
        const auto rain_center=pending.map_center?pending.map_center:pending.location;
        const auto rain_radius=pending.map_center?pending.map_radius:pending.radius;
        const auto rain_utc=pending.utc;
        const bool rain_widescreen=pending.plus_dashboard;
        const unsigned rain_tile_size=pending.layout==Layout::compact?256:512;
        xSemaphoreGive(mutex);
        if(!rain_enabled)rain.clear();
        else if(rain_visible&&rain_center){
            rain.configure(rain_color);
            auto view=map_viewport(*rain_center,800,800,2*static_cast<unsigned>(rain_radius));
            if(rain_widescreen){
                const double height=view.source_width*720/1280;
                view.top+=(view.source_height-height)/2;
                view.source_height=height;
            }
            rain.tick(view,rain_tile_size,rain_utc,now);
        }
        auto history=(input.show_aircraft_trails||input.round_details||input.sky_enabled)?trail_frames.publish(trails):std::shared_ptr<const TrailStorage>{};
        auto tracking_trail=input.show_aircraft_trails?tracking_frames.publish(tracking_history):std::shared_ptr<const TrackingTrail>{};
        xSemaphoreTake(mutex, portMAX_DELAY);
#if defined(PLANESLATE_MICRO)
        auto& previous_tracking=scratch.previous_tracking.emplace(std::move(published.tracking));
#else
        auto previous_tracking=std::move(published.tracking);
#endif
#if defined(PLANESLATE_MINI)
        auto current_route=std::move(published.route_overview);
#endif
        published = data.snapshot();
        route_enrichment_health=enriched_routes.health();rain_radar_health=rain.health();
        if(pending.rain_radar_enabled)published.rain_radar=rain.frame();
#if defined(PLANESLATE_MINI)
        if(route_request)published.route_overview=std::move(current_route);
#endif
        if(input.weather_enabled)published.weather=weather_cache.snapshot();
        if(route_work)publish_overview(*route_work);
        if(same_observation_context(input,pending))published.trails=std::move(history);
        published.trails_unavailable=input.show_aircraft_trails&&(!trails.available()||!trail_frames.available());
        if(!same_map_context(input,pending))published.radar_map.reset();
        if(request.session==tracking_request.session&&request.choice_revision==tracking_request.choice_revision&&request.map_span_km==tracking_request.map_span_km&&request.show_other_aircraft==tracking_request.show_other_aircraft&&request.map_revision==tracking_request.map_revision){
            published.tracking=tracking.snapshot();
            published.tracking.trail=std::move(tracking_trail);
            published.tracking.history_unavailable=input.show_aircraft_trails&&(!tracking_history.available()||!tracking_frames.available());
        }
        else published.tracking=std::move(previous_tracking);
#if defined(PLANESLATE_MICRO)
        scratch.previous_tracking.reset();
#endif
        sd_status = storage_status();downloaded_tiles=maps.downloaded();map_sd_hits=maps.sd_hits();map_sd_writes=maps.sd_writes();
#if defined(PLANESLATE_MINI)
        map_sd_hits+=cached_route_tiles.sd_hits()+mini_route_tiles.sd_hits();
        map_sd_writes+=mini_route_tiles.sd_writes();
        downloaded_tiles+=mini_route_tiles.downloaded();
        mini_carto_timing=route_request?mini_route_tiles.carto_timing():maps.carto_timing();
#endif
        map_fallback=maps.fallback();
        map_error=maps.last_error();
        xSemaphoreGive(mutex);
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::reports);
#if defined(PLANESLATE_MICRO)
        const auto ready_at=static_cast<Millis>(esp_timer_get_time()/1000);
        if(!first_traffic_logged&&data.snapshot().traffic.last_success&&data.snapshot().traffic.last_attempt_ok){
            first_traffic_logged=true;Serial.printf("[startup-ready] traffic_ms=%llu\n",static_cast<unsigned long long>(ready_at));
        }
        if(!first_livery_logged&&data.snapshot().image){
            first_livery_logged=true;Serial.printf("[startup-ready] livery_ms=%llu\n",static_cast<unsigned long long>(ready_at));
        }
#endif
        // Queue weather after the normal aircraft work; the UI and SD owner
        // never wait for it. At most one bounded request is in flight.
        if(input.weather_enabled&&!weather_job&&weather_cache.due(input.weather_visible,input.online,input.clock_valid,input.sleeping,now)){
            auto job=std::make_shared<NetworkJob>();job->url=weather_request_url(input.weather_target?input.weather_target->position:*input.location,input.weather_target?"auto":input.timezone_name,weather_key);job->limit=65536;
            auto* queued=job->url.empty()?nullptr:new(std::nothrow)NetworkJobOwner(job);
            if(queued&&xQueueSend(network_jobs,&queued,0)==pdTRUE){weather_job=std::move(job);weather_revision=weather_cache.revision();weather_job_airport=bool(input.weather_target);}
            else{delete queued;weather_cache.failure("Weather worker busy",now);}
        }
        auto can_report=[&]{auto latest=inputs();return !usb_sd_active()&&!livery_update_busy()&&!firmware_update_busy()&&latest.missing_reporting&&latest.online&&latest.clock_valid&&!latest.sleeping&&storage_ready();};
        auto send_report=[&](const std::string& body){return transport.transport.report(body,can_report);};
        const char* report_product=product.layout==Layout::compact?micro.id:product.id;
        const auto& snapshot=data.snapshot();
        for(const auto& item:snapshot.traffic.population)if(!item.aircraft.ogn_only()&&item.aircraft.icao24==snapshot.selected_icao24){
    reports.submit(item.aircraft.type_icao,livery_airline(item.aircraft),snapshot.livery,report_product,
                   can_report(),std::time(nullptr),send_report,can_report,item.aircraft.registration);break;
}
        const auto& tracked=tracking.snapshot();
        if(can_report()&&now>=next_airline_scan){
            next_airline_scan=now+60000;
            auto send_airline=[&](const std::string& body){const auto sent=transport.transport.report(body,can_report,MissingReportKind::airline);xSemaphoreTake(mutex,portMAX_DELAY);airline_report_http=transport.transport.last_report_status;++airline_report_attempts;xSemaphoreGive(mutex);return sent;};
            bool sent=false;
            if(tracked.record.state==TrackingState::tracking&&tracked.record.last)
                sent=reports.submit_airline(*tracked.record.last,report_product,true,std::time(nullptr),send_airline,can_report);
            if(!sent&&snapshot.traffic.last_attempt_ok)for(const auto& item:snapshot.traffic.population)
                if(reports.submit_airline(item.aircraft,report_product,true,std::time(nullptr),send_airline,can_report))break;
            xSemaphoreTake(mutex,portMAX_DELAY);airline_report_status=reports.airline_status();xSemaphoreGive(mutex);
        }
        if(can_report()&&now>=next_aircraft_scan){
            next_aircraft_scan=now+60000;
            auto send_aircraft=[&](const std::string& body){return transport.transport.report(body,can_report,MissingReportKind::aircraft);};
            auto report_aircraft=[&](const Aircraft& aircraft){
                if(aircraft.type_icao.empty()||type_mapping(reference::mappings,aircraft.type_icao))return false;
                // An SD catalog can cover newer types than the compiled fallback.
                const auto known=catalog.lookup("aircraft",aircraft.type_icao);
                if(known.status==ReadStatus::error)return false;
                return reports.submit_aircraft(aircraft,known.status==ReadStatus::ok,report_product,true,std::time(nullptr),send_aircraft,can_report);
            };
            bool sent=false;
            if(tracked.record.state==TrackingState::tracking&&tracked.record.last)sent=report_aircraft(*tracked.record.last);
            if(!sent&&snapshot.traffic.last_attempt_ok)for(const auto& item:snapshot.traffic.population)if(report_aircraft(item.aircraft))break;
        }
        if(tracked.record.state==TrackingState::tracking&&tracked.record.last)
            reports.submit(tracked.record.last->type_icao,livery_airline(*tracked.record.last),tracked.livery,report_product,
                           can_report(),std::time(nullptr),send_report,can_report,tracked.record.last->registration);
        if(now>=next_diagnostic){
            next_diagnostic=now+30000;
#if defined(PLANESLATE_MICRO)
            Serial.printf("[catalog-verify] full=%u reused=%u verify_ms=%llu\n",catalog_verification.full_checks(),catalog_verification.hits(),static_cast<unsigned long long>(catalog_verification.verification_us()/1000));
#endif
            Serial.printf("[data-worker] stack_free_min=%u heap=%u aircraft=%u catalog_cache=%u route_cache=%u tracking_routes=%u\n",static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)),ESP.getFreeHeap(),static_cast<unsigned>(data.snapshot().now.aircraft_count),static_cast<unsigned>(data.catalog_entries()),static_cast<unsigned>(local_routes.cached_entries()),static_cast<unsigned>(routes.cached_entries()));
        }
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::idle);
        wait_usb_sd(250);
    }
}
std::string livery_description(const LiveryResult& result) {
    switch (result.status) {
        case LiveryStatus::exact: return "Local livery verified (" + result.version + ")";
        case LiveryStatus::silhouette: return "Local silhouette verified (" + result.version + ")";
        case LiveryStatus::missing: return "No matching local livery";
        case LiveryStatus::invalid: return "Local livery validation failed";
        default: return "Local livery unavailable or no aircraft selected";
    }
}
}
bool request_places_download(){
    if(!mutex||usb_sd_active()||livery_update_busy()||firmware_update_busy())return false;
    xSemaphoreTake(mutex,portMAX_DELAY);++places_generation;if(!places_generation)++places_generation;
    places_pending=true;places_ready=false;places_result={};xSemaphoreGive(mutex);return true;
}
bool read_places_download(PlacesCatalog& out){
    if(!mutex)return false;xSemaphoreTake(mutex,portMAX_DELAY);
    const bool ready=places_ready;if(ready){out=std::move(places_result);places_ready=false;}
    xSemaphoreGive(mutex);return ready;
}
void cancel_places_download(){
    if(!mutex)return;xSemaphoreTake(mutex,portMAX_DELAY);++places_generation;
    places_pending=places_ready=false;places_result={};xSemaphoreGive(mutex);
}
bool request_tracking(const std::string& flight, TrackingSnapshot& initial) {
    const auto normalized=normalize_flight_number(flight);
    if(!mutex||normalized.empty())return false;
    xSemaphoreTake(mutex,portMAX_DELAY);
    ++tracking_request.session;tracking_request.flight=normalized;tracking_request.map_span_km=2*configured_tracking_radius;
    tracking_request.aircraft.reset();
    tracking_request.chosen_icao24.clear();tracking_request.choice_revision=0;
    published.tracking={};published.tracking.session=tracking_request.session;
    published.tracking.record.state=TrackingState::searching;
    published.tracking.record.requested=normalized;published.tracking.status="SEARCHING";
    initial=published.tracking;
    xSemaphoreGive(mutex);return true;
}
bool request_tracking(const Aircraft& aircraft,TrackingSnapshot& initial){
    if(!mutex||!valid_icao24(aircraft.icao24)||aircraft.vehicle)return false;
    xSemaphoreTake(mutex,portMAX_DELAY);
    ++tracking_request.session;tracking_request.flight.clear();tracking_request.aircraft=aircraft;
    tracking_request.map_span_km=2*configured_tracking_radius;tracking_request.chosen_icao24.clear();tracking_request.choice_revision=0;
    published.tracking={};published.tracking.session=tracking_request.session;
    published.tracking.record.state=TrackingState::tracking;published.tracking.record.last=aircraft;
    published.tracking.record.icao24=aircraft.icao24;
    published.tracking.record.requested=aircraft.callsign.empty()?(aircraft.registration.empty()?aircraft.icao24:aircraft.registration):aircraft.callsign;
    published.tracking.record.last_contact=static_cast<Millis>(esp_timer_get_time()/1000);
    published.tracking.status="TRACKING";
    initial=published.tracking;
    xSemaphoreGive(mutex);return true;
}
void stop_tracking() {
    if(!mutex)return;
    xSemaphoreTake(mutex,portMAX_DELAY);++tracking_request.session;tracking_request.flight.clear();
    tracking_request.aircraft.reset();
    published.tracking={};published.tracking.session=tracking_request.session;xSemaphoreGive(mutex);
}
void choose_tracking(const std::string& id) {
    if(!mutex)return;
    xSemaphoreTake(mutex,portMAX_DELAY);tracking_request.chosen_icao24=id;
    ++tracking_request.choice_revision;xSemaphoreGive(mutex);
}
bool read_livery_cache_metrics(LiveryCacheMetrics& out){if(!mutex)return false;xSemaphoreTake(mutex,portMAX_DELAY);out=published.livery_cache_metrics;xSemaphoreGive(mutex);return true;}
bool read_enrichment_health(RouteEnrichmentHealth& routes,RainRadarHealth& rain){
    if(!mutex||xSemaphoreTake(mutex,pdMS_TO_TICKS(20))!=pdTRUE)return false;
    routes=route_enrichment_health;rain=rain_radar_health;xSemaphoreGive(mutex);return true;
}
bool read_statistics_preview_metrics(StatisticsPreviewMetrics& out){
    if(!mutex)return false;xSemaphoreTake(mutex,portMAX_DELAY);out=published.statistics_preview_metrics;xSemaphoreGive(mutex);return true;
}
std::shared_ptr<const TodayHighlights> read_today_highlights(){
    if(!mutex||xSemaphoreTake(mutex,0)!=pdTRUE)return {};
    auto highlights=published.today_highlights;
    xSemaphoreGive(mutex);
    return highlights;
}
bool read_live_snapshot(LiveSnapshot& out) {
    if(!mutex || xSemaphoreTake(mutex,0)!=pdTRUE)return false;
    out=published;
    if(pending.ogn.enabled||(out.selected_aircraft&&out.selected_aircraft->aircraft.ogn_only())||
       std::any_of(out.traffic.population.begin(),out.traffic.population.end(),[](const auto& p){return p.aircraft.ogn_only();})||
       std::any_of(out.radar_population.begin(),out.radar_population.end(),[](const auto& p){return p.aircraft.ogn_only();})){
        const auto permitted=read_ogn(pending.ogn,pending.location);
        if(!permitted||out.ogn_generation!=ogn_status().directory_updated){out.today=out.adsb_today;out.today_available=!out.today.day.empty();}
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        const auto allowed=[&](const Aircraft& aircraft){
            return !aircraft.ogn_only()||(permitted&&std::any_of(permitted->begin(),permitted->end(),[&](const auto& current){
                return current.icao24==aircraft.icao24&&current.registration==aircraft.registration&&
                    current.ogn_model==aircraft.ogn_model&&current.ogn_competition==aircraft.ogn_competition&&
                    current.observed_at&&now>=*current.observed_at&&now-*current.observed_at<ogn_expiry;
            }));
        };
        const auto filter=[&](auto& population){
            const auto size=population.size();
            population.erase(std::remove_if(population.begin(),population.end(),[&](const auto& p){return !allowed(p.aircraft);}),population.end());
            return size!=population.size();
        };
        const bool removed=filter(out.traffic.population)|filter(out.radar_population);
        if(removed){out.now=now_statistics(out.traffic.population);out.trails.reset();}
        if(out.selected_aircraft&&!allowed(out.selected_aircraft->aircraft)){
            out.selected_aircraft.reset();out.selected_icao24.clear();out.image.reset();out.detail_image_id.clear();
        }
        if(out.look_outside&&!allowed(out.look_outside->aircraft)){
            out.look_outside.reset();out.look_outside_image.reset();
        }
    }
#if defined(PLANESLATE_MINI)
    const auto& cached=cached_proximity_map;
    if(pending.detail_kind==5&&pending.detail_target&&pending.location&&pending.detail_target->position&&
       cached.frame&&cached.map_revision==pending.map_revision&&cached.aircraft_id==pending.detail_target->icao24&&
       mini_proximity_fits(cached.frame->viewport,*pending.location,*pending.detail_target->position)&&
       (!out.detail_map||out.detail_image_id!=cached.aircraft_id||
        (out.detail_map->loaded<out.detail_map->expected&&out.detail_map->loaded<cached.frame->loaded))){
        out.detail_map=cached.frame;
        out.detail_image_id=cached.aircraft_id;
    }
    if((!out.route_overview.map||!out.route_overview.map->loaded)&&route_request&&route_request->route){
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        auto map=recent_route_map.find(*route_request->route,pending.map_revision,now);
        if(map&&route_plausible(*route_request->route,route_request->aircraft)){
            static_cast<RouteOverviewInput&>(out.route_overview)=*route_request;
            out.route_overview.map=std::move(map);
            if(!mini_route_first_map_ms)mini_route_first_map_ms=now-mini_route_requested_at;
            if(out.route_overview.map->loaded==out.route_overview.map->expected&&!mini_route_complete_map_ms)
                mini_route_complete_map_ms=now-mini_route_requested_at;
        }
    }
#endif
    const auto& altitude_filter=pending.altitude_filter;
    out.applied_altitude_filter=altitude_filter;
    if(altitude_filter.enabled){
        const auto excluded=[&](const auto& item){return !altitude_filter.allows(item.aircraft);};
        auto& nearby=out.traffic.population;
        nearby.erase(std::remove_if(nearby.begin(),nearby.end(),excluded),nearby.end());
        auto& radar=out.radar_population;
        radar.erase(std::remove_if(radar.begin(),radar.end(),excluded),radar.end());
        if(out.tracking.map_aircraft&&std::any_of(out.tracking.map_aircraft->begin(),out.tracking.map_aircraft->end(),excluded)){
            auto visible=std::make_shared<std::vector<PositionedAircraft>>();
            std::copy_if(out.tracking.map_aircraft->begin(),out.tracking.map_aircraft->end(),std::back_inserter(*visible),
                         [&](const auto& item){return !excluded(item);});
            out.tracking.map_aircraft=std::move(visible);
        }
        if(out.selected_aircraft&&excluded(*out.selected_aircraft)){
            out.selected_aircraft.reset();out.selected_contact.reset();out.selected_icao24.clear();
            out.selected_route.reset();out.livery={};out.image.reset();out.airline_logo.reset();
            out.detail_image_id.clear();
        }
        if(out.look_outside&&excluded(*out.look_outside)){
            out.look_outside.reset();out.look_outside_image.reset();
        }
        if(nearby.empty()&&out.traffic_status=="Receiving local traffic")out.traffic_status="Clear sky";
    }
    if(pending.clock_valid&&out.traffic_status=="Waiting for secure network time")out.traffic_status="Loading local data";
    xSemaphoreGive(mutex); return true;
}
bool start_live_data() {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    // No socket worker may run after local TCP/IP initialization failed.
    if(!setup_local_network_ready())return false;
#endif
    if (mutex) return true;
    mutex = xSemaphoreCreateMutex();
    if (!mutex) return false;
    network_jobs=xQueueCreate(1,sizeof(NetworkJobOwner*));receiver_jobs=xQueueCreate(1,sizeof(NetworkJobOwner*));enrichment_jobs=xQueueCreate(2,sizeof(NetworkJobOwner*));network_done=xSemaphoreCreateBinary();
    TaskHandle_t network_task=nullptr,receiver_task=nullptr;
    // Bounded one-request handoff; no SD readers run on the HTTPS task.
#if defined(PLANESLATE_MICRO)
    constexpr unsigned network_stack=16384,data_stack=32768;
#else
    constexpr unsigned network_stack=32768,data_stack=49152;
#endif
    if(network_jobs&&receiver_jobs&&enrichment_jobs&&network_done&&xTaskCreate(network_worker,"planeslate-http",network_stack,nullptr,1,&network_task)==pdPASS){
        if(xTaskCreate(network_worker,"planeslate-lan",8192,reinterpret_cast<void*>(1),1,&receiver_task)!=pdPASS){vTaskDelete(network_task);network_task=nullptr;}
        if(network_task){
        if(xTaskCreate(worker,"planeslate-data",data_stack,nullptr,1,nullptr)==pdPASS)return true;
        vTaskDelete(network_task);vTaskDelete(receiver_task);
        }
    }
    if(receiver_jobs){vQueueDelete(receiver_jobs);receiver_jobs=nullptr;}
    if(enrichment_jobs){vQueueDelete(enrichment_jobs);enrichment_jobs=nullptr;}
    if(network_jobs){vQueueDelete(network_jobs);network_jobs=nullptr;}
    if(network_done){vSemaphoreDelete(network_done);network_done=nullptr;}
    vSemaphoreDelete(mutex); mutex = nullptr; return false;
}
// Main-task state; the existing data/HTTPS worker fills preview_job.reply.
// Sharing that worker avoids a second simultaneous TLS allocation on Micro.
void expire_map_preview(Millis now){
    if(preview_pending&&preview_ready.load(std::memory_order_acquire)&&now-preview_started>=60000){
        preview_job={};preview_pending=false;preview_ready.store(false,std::memory_order_relaxed);
    }
}
SetupResponse start_map_preview(const std::string& style,const std::string& key,unsigned z,unsigned x,unsigned y){
    const auto now=static_cast<Millis>(esp_timer_get_time()/1000);expire_map_preview(now);
    if(preview_pending&&preview_ready.load(std::memory_order_acquire)&&now-preview_started>=2000){
        preview_job={};preview_pending=false;preview_ready.store(false,std::memory_order_relaxed);
    }
    if(!network_jobs||!setup_network_connected())return {503,"{\"error\":\"Map preview unavailable.\"}"};
    if(preview_pending||usb_sd_active()||livery_update_busy()||firmware_update_busy())return {409,"{\"error\":\"Preview paused during installation or another preview.\"}"};
    if(preview_started&&now-preview_started<2000)return {429,"{\"error\":\"Wait before refreshing the preview.\"}"};
    if(!valid_map_style(style)||style=="osm"||key.empty()||!valid_carto_key(key)||z>16||x>=(1u<<z)||y>=(1u<<z))return {400,"{\"error\":\"Invalid map preview request.\"}"};
    const bool stadia=stadia_style(style);
    preview_job={};preview_job.limit=128*1024;
    preview_job.url=(stadia?std::string("https://tiles.stadiamaps.com/tiles/")+stadia_tiles(style):std::string("https://basemaps.cartocdn.com/rastertiles/")+carto_tiles(style))+"/"+std::to_string(z)+"/"+std::to_string(x)+"/"+std::to_string(y)+".png"+(stadia?"?api_key=":"?key=")+key;
    preview_ready.store(false,std::memory_order_relaxed);
    preview_pending=true;preview_started=now;if(!++preview_id)++preview_id;
    preview_requested.store(true,std::memory_order_release);
    return {202,"{\"id\":"+std::to_string(preview_id)+"}"};
}
SetupResponse read_map_preview(unsigned id){
    expire_map_preview(static_cast<Millis>(esp_timer_get_time()/1000));
    if(!preview_pending||id!=preview_id)return {409,"{\"error\":\"Map preview expired. Try again.\"}"};
    if(!preview_ready.load(std::memory_order_acquire))return {202,"{\"id\":"+std::to_string(id)+"}"};
    auto reply=std::move(preview_job.reply);preview_job={};preview_pending=false;preview_ready.store(false,std::memory_order_relaxed);
    const auto ttl=std::min(3600u,map_tile_lifetime(reply,std::time(nullptr)));
    constexpr unsigned char signature[]={137,80,78,71,13,10,26,10};
    bool png=reply.body.size()>=24;
    for(unsigned i=0;png&&i<8;++i)png=static_cast<unsigned char>(reply.body[i])==signature[i];
    if(png){const auto* b=reinterpret_cast<const unsigned char*>(reply.body.data());png=b[16]==0&&b[17]==0&&b[18]==1&&b[19]==0&&b[20]==0&&b[21]==0&&b[22]==1&&b[23]==0;}
    if(reply.status!=200||!reply.error.empty()||!png||!ttl)return {503,"{\"error\":\"Map provider preview unavailable.\"}"};
    return {200,std::move(reply.body),ttl};
}
SetupResponse route_profile_action(const std::string& wire){
    JsonDocument input;if(deserializeJson(input,wire)||input.size()!=1||!input["op"].is<const char*>())return {400,"{\"error\":\"Invalid route profiling request\"}"};
    const auto op=input["op"].as<std::string>();if(op!="status"&&op!="sample")return {400,"{\"error\":\"Invalid route profiling action\"}"};
    if(!mutex)return {503,"{\"error\":\"Data worker unavailable\"}"};
    if(op=="sample"){
        if(usb_sd_active()||livery_update_busy()||firmware_update_busy())return {409,"{\"error\":\"Installation in progress\"}"};
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);xSemaphoreTake(mutex,portMAX_DELAY);
        if((route_probe&&!route_probe->done.load())||(route_probe_started&&now-route_probe_started<5000)||!published.selected_aircraft||published.selected_aircraft->aircraft.callsign.empty()){xSemaphoreGive(mutex);return {409,"{\"error\":\"Wait for selected aircraft or profiling cooldown\"}"};}
        auto job=std::make_shared<NetworkJob>();job->probe=true;job->started=now;job->limit=16384;job->url="https://api.adsbdb.com/v0/callsign/"+published.selected_aircraft->aircraft.callsign;route_probe=std::move(job);route_probe_started=now;xSemaphoreGive(mutex);
    }
    std::array<RouteTiming,16> samples{};unsigned count,next;portENTER_CRITICAL(&route_timing_lock);samples=route_timings;count=route_timing_count;next=route_timing_next;portEXIT_CRITICAL(&route_timing_lock);
    JsonDocument out;auto history=out["samples"].to<JsonArray>();for(unsigned i=0;i<count;++i){const auto& sample=samples[(next-count+i)%samples.size()];auto row=history.add<JsonObject>();
        row["id"]=sample.id;row["selection_ms"]=sample.selection_ms;row["probe"]=sample.probe;row["http"]=sample.http;row["admission_ms"]=sample.admission_ms;row["queue_ms"]=sample.queue_ms;row["dns_ms"]=sample.dns_ms;row["connect_ms"]=sample.connect_ms;row["tls_ms"]=sample.tls_ms;row["headers_ms"]=sample.headers_ms;row["body_ms"]=sample.body_ms;row["network_ms"]=sample.network_ms;row["pickup_ms"]=sample.pickup_ms;row["parse_us"]=sample.parse_us;row["observed"]=sample.observed;
    }
    xSemaphoreTake(mutex,portMAX_DELAY);out["state"]=route_probe&&!route_probe->done.load()?"pending":"ready";out["traffic_count"]=published.traffic.population.size();out["radar_count"]=published.radar_population.size();out["selected_available"]=bool(published.selected_aircraft);
#if defined(PLANESLATE_MINI)
    auto carto=out["carto"].to<JsonObject>();
    carto["samples"]=mini_carto_timing.samples;
    carto["last_http"]=mini_carto_timing.http;
    carto["last_request_ms"]=mini_carto_timing.request_ms;
    carto["last_process_ms"]=mini_carto_timing.process_ms;
    if(pending.detail_kind==5){
        auto worker=out["proximity_worker"].to<JsonObject>();
        worker["pinned_position"]=pending.detail_target&&pending.detail_target->position.has_value();
        worker["tiles_loaded"]=published.detail_map?published.detail_map->loaded:0;
        worker["tiles_expected"]=published.detail_map?published.detail_map->expected:0;
    }
    if(route_request){
        auto route_map=out["route_map"].to<JsonObject>();
        if(mini_route_first_map_ms)route_map["first_background_ms"]=*mini_route_first_map_ms;
        else route_map["first_background_ms"]=nullptr;
        if(mini_route_complete_map_ms)route_map["complete_background_ms"]=*mini_route_complete_map_ms;
        else route_map["complete_background_ms"]=nullptr;
        auto frame=published.route_overview.map;
        if(!frame&&route_request->route)
            frame=recent_route_map.find(*route_request->route,pending.map_revision,static_cast<Millis>(esp_timer_get_time()/1000));
        route_map["tiles_loaded"]=frame?frame->loaded:0;
        route_map["tiles_expected"]=frame?frame->expected:0;
    }
#endif
    xSemaphoreGive(mutex);
#if defined(PLANESLATE_MINI)
    const auto paint=ui_health().proximity;
    auto proximity=out["proximity"].to<JsonObject>();
    proximity["open"]=paint.open;
    proximity["opening"]=paint.opening;
    proximity["radar_reused"]=paint.radar_reused;
    proximity["tiles_loaded"]=paint.tiles_loaded;
    proximity["tiles_expected"]=paint.tiles_expected;
    if(paint.first_ms)proximity["first_ms"]=*paint.first_ms;
    else proximity["first_ms"]=nullptr;
    if(paint.complete_ms)proximity["complete_ms"]=*paint.complete_ms;
    else proximity["complete_ms"]=nullptr;
#endif
    std::string body;serializeJson(out,body);return {200,std::move(body)};
}
SetupResponse livery_profile_action(const std::string& wire){
    JsonDocument input;
    if(deserializeJson(input,wire)||input.size()!=1||!input["op"].is<const char*>())return {400,"{\"error\":\"Invalid profiling request\"}"};
    if(!mutex)return {503,"{\"error\":\"Data worker unavailable\"}"};
    const auto op=input["op"].as<std::string>();
    if(op!="compare"&&op!="status")return {400,"{\"error\":\"Invalid profiling action\"}"};
    if(op=="compare"&&(usb_sd_active()||livery_update_busy()||firmware_update_busy()))return {409,"{\"error\":\"Installation in progress\"}"};
    xSemaphoreTake(mutex,portMAX_DELAY);
    if(op=="compare"){
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        if(profile_pending||profile_running||!published.selected_aircraft||(profile_started&&now-profile_started<60000)){
            xSemaphoreGive(mutex);return {409,"{\"error\":\"Wait for an aircraft or the profiling cooldown\"}"};
        }
        profile_pending=true;profile_started=now;profile_result="{\"state\":\"queued\"}";
    }
    auto result=profile_result;xSemaphoreGive(mutex);return {200,result};
}
void show_route_overview(const Aircraft& aircraft,const Route& route,std::optional<Millis> contact){
    if(!mutex)return;
    xSemaphoreTake(mutex,portMAX_DELAY);
    route_request=RouteOverviewInput{aircraft,route,contact,false};
    ++route_request_revision;
#if defined(PLANESLATE_MINI)
    mini_route_requested_at=static_cast<Millis>(esp_timer_get_time()/1000);
    mini_route_first_map_ms.reset();
    mini_route_complete_map_ms.reset();
#endif
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO)
    published.route_overview={};
#endif
    xSemaphoreGive(mutex);
}
void close_route_overview(){if(!mutex)return;xSemaphoreTake(mutex,portMAX_DELAY);route_request.reset();++route_request_revision;published.route_overview={};xSemaphoreGive(mutex);}
void tick_live_data(const Settings& settings, const Navigation& navigation, Product product, Millis now,std::optional<Position> map_center,Radius map_radius,const std::string& airport_id) {
    static unsigned input_probes=0;
    if(input_probes<6){++input_probes;Serial.printf("[live-input] now=%llu next=%llu mutex=%u location=%u mode=%s\n",static_cast<unsigned long long>(now),static_cast<unsigned long long>(next_input),mutex!=nullptr,settings.location.has_value(),settings.receiver_mode.c_str());}
    if (!mutex || now < next_input) return;
    next_input = now + 100;
    configure_ogn(settings.ogn,settings.location,setup_network_connected());
    LiveInput input; input.ogn=settings.ogn;input.receiver_mode=settings.adsb_enabled?settings.receiver_mode:"disabled";input.receiver_url=settings.receiver_url; input.location = settings.location; input.radius = settings.radius; input.layout = product.layout;
    input.radar_visible=airport_id.empty()&&navigation.mode==Mode::local&&navigation.page==1&&!navigation.menu_open&&!navigation.display_sleeping()&&!navigation.clock_active(now);
    input.rain_radar_enabled=settings.rain_radar_enabled;
    input.rain_radar_color=settings.rain_radar_color;
    input.altitude_filter=settings.altitude_filter;
    input.aircraft_selection=settings.aircraft_selection;input.interest=settings.interest;input.sky_bearing=settings.sky_bearing;
    if(product.layout==Layout::large)input.interest.look_outside=false;
    input.map_center=map_center;input.map_radius=map_radius;input.map_style=settings.map_style;input.airport_id=airport_id;
    input.airport_map_dark=dark_map_style(settings.map_style);
    input.missing_reporting=settings.missing_reporting;input.show_aircraft_trails=settings.show_aircraft_trails;input.show_airports=settings.show_airports;input.airport_categories=settings.airport_categories;
    input.auto_catalog_updates=settings.auto_catalog_updates;input.auto_asset_updates=settings.auto_asset_updates;
    input.auto_firmware_checks=settings.auto_firmware_checks;
    input.show_airline_logos=false;
    input.airline_tails=std::string(product.id)=="plus_1280";
    input.plus_dashboard=std::string(product.id)=="plus_1280";
    if(product.layout==Layout::large&&navigation.mode==Mode::airport){
        input.airport_mode_code=settings.airport_mode_code;
        input.airport_map_visible=navigation.page==1&&!navigation.menu_open&&!navigation.display_sleeping()&&!navigation.clock_active(now);
    }
input.round_details=!input.plus_dashboard;
    input.sky_enabled=product.layout==Layout::large&&settings.sky_enabled;
    input.detail_kind=aircraft_detail_kind();
    input.statistics_tail_logo=settings.statistics_logo_style=="tail";
#if defined(PLANESLATE_MINI)
    input.statistics_logos_enabled=settings.statistics_logos_enabled;
#endif
    input.exclude_nearest_airport=settings.exclude_nearest_airport;
    input.weather_enabled=settings.weather_enabled||(product.layout==Layout::large&&settings.sky_enabled&&!settings.observer_elevation_m);
    input.weather_visible=navigation.page==4||(navigation.page==5&&!settings.observer_elevation_m);
    input.weather_update_minutes=settings.weather_update_minutes;
    const auto screen=ui_health();input.statistics_request=screen.statistics_request;input.detail_target=screen.detail_target;input.alliance_offset=screen.alliance_offset;input.airport_target=screen.airport_target;input.weather_target=navigation.page==5&&!settings.observer_elevation_m?nullptr:screen.weather_target;
    input.airport_selected_icao24=screen.airport_selected_icao24;
    input.airport_map_visible=(input.airport_map_visible||screen.airport_map_visible)&&
        !navigation.menu_open&&!navigation.display_sleeping()&&!navigation.clock_active(now);
    if(!input.airport_mode_code.empty()){
        input.weather_enabled=bool(input.weather_target)&&(settings.airport_screen_enabled[2]||settings.airport_screen_enabled[3]||settings.airport_screen_enabled[1]);
        input.weather_visible=navigation.page==4||navigation.page==3||navigation.page==2;
    }
    const bool tracking=navigation.mode==Mode::tracking;
    const bool tracking_awake=tracking&&!navigation.menu_open&&!navigation.display_sleeping()&&!navigation.clock_active(now);
    const bool tracking_route=tracking_awake&&navigation.page==1;
    // The round overview needs several tiles. Keep preparing it between
    // short visits to the Route page when it is part of Micro's rotation.
    const bool tracking_route_rotates=input.layout==Layout::compact&&navigation.auto_rotate&&settings.tracking_screen_enabled[1];
    input.tracking_overview_visible=tracking_awake&&(tracking_route||tracking_route_rotates)&&!screen.tracking_near;
    if((input.plus_dashboard||input.round_details)&&input.statistics_request.kind==3&&input.statistics_request.tab==2)for(auto& row:input.statistics_request.rows)if(!row.airport_position)row.airport_position=offline_airport_position(row.key);
    input.today_over_enabled=settings.today_over_enabled;
    input.today_observer_elevation_m=settings.observer_elevation_m;
    input.timeline_visible=screen.timeline_visible;input.timeline_period=screen.timeline_period.empty()?settings.timeline_period:screen.timeline_period;input.timeline_mode=screen.timeline_mode.empty()?settings.timeline_mode:screen.timeline_mode;input.history_days=settings.history_days;input.sky_visible=navigation.page==5;
    // Scheduled display sleep does not slow ADS-B polling or background tracking.
    input.sleeping = navigation.sleeping;
    input.selected_icao24 = navigation.manual_selection(now)?navigation.selected_icao24:std::string{}; input.timezone_name = settings.timezone_name;
    if(input.detail_kind)input.selected_icao24=navigation.selected_icao24;
    input.online = setup_network_connected();
    const auto utc = std::time(nullptr);
    input.utc=utc;
    input.clock_valid = utc >= 1704067200;
    static unsigned last_flags=~0u;const unsigned flags=unsigned(input.location.has_value())|(unsigned(input.online)<<1)|(unsigned(input.clock_valid)<<2);
    if(flags!=last_flags){last_flags=flags;Serial.printf("[main-input-state] flags=%u\n",flags);}
    if (input.clock_valid && !settings.timezone_name.empty()) {
        std::tm local{}; char day[16]{};
        if (local_device_time(settings.timezone_name,utc,local) && std::strftime(day, sizeof(day), "%Y-%m-%d", &local)) {
            input.local_day = day;
            if(local.tm_hour==0&&local.tm_min<=1)input.today_sample_floor=utc-local.tm_min*60-local.tm_sec;
        }
        const bool night=settings.night.enabled?screen.night_scheduled!=NightBehavior::off:local.tm_hour>=20||local.tm_hour<7;
        input.airport_map_dark=dark_map_style(settings.map_style)||(settings.map_style=="osm"&&night);
        input.map_style=effective_map_style(settings.map_style,night);
    }
    xSemaphoreTake(mutex, portMAX_DELAY);
    if(tracking){
        input.weather_target=published.tracking.destination;
        input.weather_enabled=bool(input.weather_target);
        input.weather_visible=navigation.page==2&&!navigation.menu_open&&!navigation.display_sleeping()&&!navigation.clock_active(now);
    }
    pending_weather_key=settings.weather_api_key;
    if(route_request)input.selected_icao24=route_request->aircraft.icao24;
    const auto& selected_map_key=stadia_style(settings.map_style)?settings.stadia_api_key:settings.carto_api_key;
    if(pending.map_style!=input.map_style||pending_map_key!=selected_map_key) {
        ++map_revision;pending_map_key=selected_map_key;
        published.radar_map.reset();published.tracking.map.reset();published.route_overview.map.reset();
#if defined(PLANESLATE_MINI)
        recent_route_map={};
#endif
    }
#if defined(PLANESLATE_MINI)
    recent_route_map.expire(now);
#endif
    input.map_revision=map_revision;tracking_request.map_revision=map_revision;
    if(configured_tracking_radius!=static_cast<unsigned>(settings.tracking_radius)){
        configured_tracking_radius=static_cast<unsigned>(settings.tracking_radius);
        tracking_request.map_span_km=2*configured_tracking_radius;published.tracking.map.reset();
    }
    tracking_request.show_other_aircraft=settings.tracking_show_other_aircraft;
    tracking_request.airline_tails=input.airline_tails;
    if(!settings.tracking_show_other_aircraft){published.tracking.map_aircraft.reset();published.tracking.map_aircraft_contact.reset();}
    tracking_request.map_visible=tracking_route&&screen.tracking_near;
    pending = std::move(input);
    SetupDiagnostics diagnostics;
    diagnostics.ogn=ogn_status();
    diagnostics.health_storage=storage_health;
    diagnostics.sd = sd_status;diagnostics.map_downloaded=downloaded_tiles;diagnostics.map_sd_hits=map_sd_hits;diagnostics.map_sd_writes=map_sd_writes;
    diagnostics.map_fallback=map_fallback;
    diagnostics.map_error=map_error;
    diagnostics.missing_airline_entries=airline_report_status.entries;
    diagnostics.missing_airline_evictions=airline_report_status.evictions;
    diagnostics.missing_airline_state=airline_report_status.state;
    diagnostics.missing_airline_attempts=airline_report_attempts;
    diagnostics.missing_airline_http=airline_report_http;
    if(published.radar_map){diagnostics.map_loaded=published.radar_map->loaded;diagnostics.map_expected=published.radar_map->expected;}
    diagnostics.display = display_status();
    diagnostics.livery = livery_description(published.livery);
    diagnostics.livery_image = static_cast<bool>(published.image);
    if(!published.image && (published.livery.status==LiveryStatus::exact || published.livery.status==LiveryStatus::silhouette))
        diagnostics.livery = "Local file verified; image decode failed";
    for(const auto& item:published.traffic.population)if(item.aircraft.icao24==published.selected_icao24){
        if(item.aircraft.traffic_sources&traffic_local_flarm){
            diagnostics.selected_source=item.aircraft.traffic_sources&traffic_adsb?"adsb+flarm":"flarm";break;
        }
        if(item.aircraft.ogn_only()){diagnostics.selected_source="ogn";break;}
        diagnostics.selected_source=item.aircraft.ogn_position_utc?"adsb+ogn":item.aircraft.position_source==AircraftSource::own_receiver?"own":item.aircraft.position_source==AircraftSource::external?"external":"unknown";
        diagnostics.selected_registration=item.aircraft.registration;diagnostics.selected_icao24=item.aircraft.icao24;diagnostics.selected_type=item.aircraft.type_icao;diagnostics.selected_airline=item.aircraft.airline_icao;break;
    }
    diagnostics.traffic = pending.clock_valid&&published.traffic_status=="Waiting for secure network time"?"Loading local data":published.traffic_status;
    diagnostics.traffic_last_attempt_ok = published.traffic.last_attempt_ok;
    diagnostics.traffic_sampled=published.adsb_last_success.has_value()||!published.traffic.error.empty();
    diagnostics.traffic_updates=published.traffic.updates;diagnostics.traffic_sample_ms=published.adsb_last_success;
    if(published.adsb_last_success && now>=*published.adsb_last_success)diagnostics.traffic_age_seconds=(now-*published.adsb_last_success)/1000;
    diagnostics.today = published.today_status + (published.today_incomplete ? "; some observations could not be saved" : "");
    diagnostics.aircraft = published.now.aircraft_count;
    xSemaphoreGive(mutex);
    set_setup_diagnostics(diagnostics);
}
} // namespace planeslate::esp
