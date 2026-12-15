#include "planeslate/system_health.hpp"
#include "planeslate/firmware_identity.hpp"
#include "planeslate/night_mode.hpp"
#include <ArduinoJson.h>
#include <algorithm>
#include <cstdlib>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif
namespace planeslate {
namespace {
class HealthAllocator:public ArduinoJson::Allocator {
public:
    void* allocate(std::size_t n)override{
#if defined(ARDUINO_ARCH_ESP32)
        return heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
        return std::malloc(n);
#endif
    }
    void deallocate(void* p)override{std::free(p);}
    void* reallocate(void* p,std::size_t n)override{
#if defined(ARDUINO_ARCH_ESP32)
        return heap_caps_realloc(p,n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
        return std::realloc(p,n);
#endif
    }
};
constexpr const char* ids[]={"chip","firmware_compatibility","psram","display","touch","sd","storage_space","required_files","aircraft_catalog","airline_catalog","livery_manifest","asset_integrity","configuration","location","timezone","map_configuration","wifi","ip","gateway","dns","internet","provider","provider_data","data_freshness","time","memory"};
const char* trigger_name(AuditTrigger t){switch(t){case AuditTrigger::first_run:return "first_run";case AuditTrigger::firmware_update:return "firmware_update";case AuditTrigger::asset_update:return "asset_update";case AuditTrigger::manual:return "manual";default:return "startup";}}
const char* reset_name(ResetReason r){switch(r){case ResetReason::power_on:return "power_on";case ResetReason::software:return "software";case ResetReason::panic:return "panic";case ResetReason::watchdog:return "watchdog";case ResetReason::brownout:return "brownout";case ResetReason::deep_sleep:return "deep_sleep";case ResetReason::other:return "other";default:return "unknown";}}
const char* update_name(unsigned s){switch(s){case 1:return "idle";case 2:return "working";case 3:return "current";case 4:return "error";default:return "not_tested";}}
const char* action(const char* id){const std::string key=id;if(key=="wifi"||key=="ip"||key=="dns"||key=="gateway")return "connection";if(key=="location"||key=="timezone"||key=="configuration")return "location";if(key=="memory")return "restart";if(key=="display"||key=="touch"||key=="map_configuration")return "display";return "updates";}
std::string version(const std::string& s){return !s.empty()&&s.size()<=24&&s.find_first_not_of("0123456789.")==std::string::npos?s:std::string{};}
template<class T>void put(JsonObject object,const char* key,const std::optional<T>& value){if(value)object[key]=*value;else object[key]=nullptr;}
CheckStatus observed(std::optional<bool> value){return !value?CheckStatus::not_tested:*value?CheckStatus::pass:CheckStatus::fail;}
}
const char* check_status_name(CheckStatus s){switch(s){case CheckStatus::pass:return "PASS";case CheckStatus::warning:return "WARNING";case CheckStatus::fail:return "FAIL";case CheckStatus::not_applicable:return "NOT APPLICABLE";default:return "NOT TESTED";}}
CheckStatus SystemHealth::memory_status(const HealthFacts& f){
    if(!f.heap_free||!f.heap_largest)return CheckStatus::not_tested;
    if(*f.heap_free<12288||*f.heap_largest<8192)return CheckStatus::fail;
    if(*f.heap_free<32768||*f.heap_largest<20480||(f.heap_minimum&&*f.heap_minimum<16384))return CheckStatus::warning;
    return CheckStatus::pass;
}
void SystemHealth::event(unsigned code,CheckStatus status){history_[history_head_]={facts_.uptime,code,status};history_head_=(history_head_+1)%history_.size();history_size_=std::min<unsigned>(history_size_+1,history_.size());}
void SystemHealth::observe_memory(std::uint64_t free,Millis at,MemorySamplePhase phase){
    ++memory_samples_;
    if(!sampled_minimum_||free<*sampled_minimum_){sampled_minimum_=free;sampled_minimum_at_=at;sampled_minimum_phase_=phase;}
}
void SystemHealth::update(const HealthFacts& f){
    if(sampled_&&f.uptime<facts_.uptime){sampled_=audited_=false;history_size_=history_head_=0;pending_=AuditTrigger::startup;sampled_minimum_.reset();memory_samples_=0;sampled_minimum_at_=0;sampled_minimum_phase_=MemorySamplePhase::periodic;}
    if(f.heap_free)observe_memory(*f.heap_free,f.uptime,MemorySamplePhase::periodic);
    const auto previous_version=facts_.storage.asset_version;const bool was_installing=facts_.maintenance;facts_=f;
    const unsigned state=(f.wifi?1u:0u)|(f.traffic_valid?2u:0u)|(f.storage.mounted?4u:0u)|(static_cast<unsigned>(memory_status(f))<<3);
    if(!sampled_){event(0,CheckStatus::not_tested);sampled_=true;}
    else if(state!=previous_state_){if((state^previous_state_)&1)event(1,f.wifi?CheckStatus::pass:CheckStatus::warning);if((state^previous_state_)&2)event(2,f.traffic_valid?CheckStatus::pass:CheckStatus::warning);if((state^previous_state_)&4)event(3,f.storage.mounted?CheckStatus::pass:CheckStatus::warning);if((state^previous_state_)&~7u)event(4,memory_status(f));}
    previous_state_=state;
    if(audited_&&!previous_version.empty()&&previous_version!=f.storage.asset_version&&!f.storage.asset_version.empty())pending_=AuditTrigger::asset_update;
    if(audited_&&was_installing&&!f.maintenance&&f.asset_update_state==3)pending_=AuditTrigger::asset_update;
    if(pending_&&!f.maintenance&&f.configured&&(f.traffic_sampled||f.uptime>=90000)){const auto trigger=*pending_;run(trigger);}
}
void SystemHealth::run(AuditTrigger trigger){
    using S=CheckStatus;const auto& f=facts_;std::array<S,26> status{};status.fill(S::not_tested);
    status[0]=f.chip_revision?S::pass:S::not_tested;status[1]=observed(f.chip_compatible);
    status[2]=!f.psram_total?S::not_tested:*f.psram_total?S::pass:S::fail;
    status[3]=observed(f.display_ready);status[4]=observed(f.touch_ready);
    if(f.storage.measured){status[5]=f.storage.mounted?S::pass:S::fail;status[7]=f.storage.files_readable?S::pass:S::fail;status[8]=f.storage.aircraft_catalog?S::pass:S::fail;status[9]=f.storage.airline_catalog?S::pass:S::fail;status[10]=f.storage.livery_manifest?S::pass:S::warning;}
    if(f.storage.free_bytes)status[6]=*f.storage.free_bytes<4u*1024*1024?S::fail:*f.storage.free_bytes<64u*1024*1024?S::warning:S::pass;
    status[12]=!f.configured?S::not_tested:f.configuration_valid?S::pass:S::fail;
    status[13]=f.location_valid?S::pass:S::fail;status[14]=f.timezone_valid?S::pass:S::warning;status[15]=f.map_valid?S::pass:S::warning;
    status[16]=!f.configured?S::not_tested:f.wifi?S::pass:S::fail;status[17]=f.wifi?(f.ip?S::pass:S::fail):S::not_tested;
    // No gateway ping or independent DNS probe is manufactured from an IP.
    if(f.wifi&&!f.gateway_configured)status[18]=S::warning;
    if(f.wifi&&!f.dns_configured)status[19]=S::warning;
    if(f.requests&&(f.response_ms||f.traffic_sampled)){status[20]=f.http>0?S::pass:S::warning;status[21]=f.http==200?S::pass:S::warning;if(f.http==200&&f.traffic_sampled)status[22]=f.traffic_valid?S::pass:S::fail;}
    if(f.data_age_seconds)status[23]=*f.data_age_seconds>3u*f.refresh_seconds?S::warning:S::pass;
    status[24]=f.time_synced?S::pass:S::warning;status[25]=memory_status(f);
    for(unsigned i=0;i<checks_.size();++i)checks_[i]={ids[i],status[i]};
    audited_=true;audit_at_=f.uptime;trigger_=trigger;pending_.reset();S overall=S::pass;
    for(auto s:status)if(s==S::fail)overall=S::fail;else if((s==S::warning||s==S::not_tested)&&overall!=S::fail)overall=S::warning;
    event(5,overall);
}
void write_ogn_health(JsonObject object,const OgnStatus& status,Millis now){
    const auto age=[now](const std::optional<Millis>& at)->std::optional<Millis>{
        return at&&now>=*at?std::optional<Millis>{(now-*at)/1000}:std::nullopt;
    };
    object["connection"]=ogn_connection_name(status.connection);
    object["receiver"]=ogn_connection_name(status.receiver);
    object["receiver_error"]=status.receiver_error;
    object["active"]=status.active;
    object["reconnects"]=status.reconnects;
    object["parser_errors"]=status.parser_errors;
    object["directory_ready"]=status.directory_ready;
    object["directory_error"]=status.directory_error;
    object["error"]=status.error;
    put(object,"last_position_age_seconds",age(status.last_position));
    put(object,"directory_age_seconds",age(status.directory_updated));
}
std::string SystemHealth::json(const Product& product,bool diagnostic_export,const OgnStatus& ogn)const {
    HealthAllocator allocator;JsonDocument doc(&allocator);doc["schema"]=1;doc["kind"]=diagnostic_export?"planeslate-diagnostics":"planeslate-health";
    const auto& f=facts_;auto device=doc["device"].to<JsonObject>();device["product"]=product.id;device["firmware"]=firmware_version;device["configuration_schema"]=2;device["uptime_ms"]=f.uptime;device["restart_reason"]=reset_name(f.reset_reason);put(device,"estimated_restart_utc",f.restart_utc);put(device,"boot_count",f.boot_count);put(device,"crash_count",f.crash_count);put(device,"chip_revision",f.chip_revision);put(device,"firmware_bytes",f.firmware_bytes);put(device,"ota_free_bytes",f.ota_free);
    write_ogn_health(doc["ogn"].to<JsonObject>(),ogn,f.uptime);
    auto memory=doc["memory"].to<JsonObject>();put(memory,"total_bytes",f.heap_total);put(memory,"free_bytes",f.heap_free);put(memory,"minimum_bytes",f.heap_minimum);put(memory,"largest_block_bytes",f.heap_largest);put(memory,"psram_total_bytes",f.psram_total);put(memory,"psram_free_bytes",f.psram_free);put(memory,"psram_minimum_bytes",f.psram_minimum);memory["status"]=check_status_name(memory_status(f));
    memory["minimum_kind"]="sum_of_region_low_watermarks";
    put(memory,"sampled_minimum_bytes",sampled_minimum_);memory["sample_count"]=memory_samples_;
    put(memory,"sampled_minimum_at_ms",sampled_minimum_?std::optional<Millis>(sampled_minimum_at_):std::nullopt);
    if(sampled_minimum_)memory["sampled_minimum_phase"]=sampled_minimum_phase_==MemorySamplePhase::web_status?"web_status":"periodic";
    else memory["sampled_minimum_phase"]=nullptr;
    auto storage=doc["storage"].to<JsonObject>();storage["measured"]=f.storage.measured;storage["mounted"]=f.storage.mounted;storage["sampled_at_ms"]=f.storage.measured_at;put(storage,"total_bytes",f.storage.total_bytes);put(storage,"free_bytes",f.storage.free_bytes);put(storage,"livery_bytes",f.storage.livery_bytes);put(storage,"cache_bytes",f.storage.cache_bytes);storage["asset_version"]=version(f.storage.asset_version);storage["catalog_version"]=version(f.storage.catalog_version);storage["asset_update"]=update_name(f.asset_update_state);storage["firmware_update"]=update_name(f.firmware_update_state);
    auto network=doc["network"].to<JsonObject>();network["connected"]=f.wifi;put(network,"rssi_dbm",f.rssi);put(network,"connected_seconds",f.connected_seconds);network["reconnect_count"]=f.reconnects;network["disconnect_count"]=f.disconnects;put(network,"last_disconnect_reason",f.disconnect_reason);
    auto adsb=doc["adsb"].to<JsonObject>();adsb["provider"]=f.traffic_provider;adsb["requests"]=f.requests;adsb["failed_requests"]=f.failures;adsb["consecutive_errors"]=f.consecutive_errors;adsb["http_status"]=f.http;adsb["tls_error"]=f.tls;adsb["response_observed"]=f.traffic_sampled;adsb["valid_response"]=f.traffic_valid;adsb["aircraft_count"]=f.aircraft;put(adsb,"data_age_seconds",f.data_age_seconds);adsb["response_ms"]=f.response_ms;adsb["refresh_seconds"]=f.refresh_seconds;
    auto attempts=adsb["recent_attempts"].to<JsonArray>();
    for(unsigned i=0;i<std::min<unsigned>(f.provider_history.count,f.provider_history.attempts.size());++i){
        const auto& a=f.provider_history.attempts[i];auto row=attempts.add<JsonObject>();
        row["at_ms"]=a.at_ms;row["duration_ms"]=a.duration_ms;row["phase"]=connection_phase_name(a.phase);row["provider"]=a.fi?"adsb_fi":"adsb_lol";
        row["http_status"]=a.http;row["tls_error"]=a.tls;row["socket_errno_snapshot"]=a.socket_errno_snapshot;
        row["dns_ms"]=a.dns_ms;row["connect_ms"]=a.connect_ms;row["tls_ms"]=a.tls_ms;
        row["internal_free_before"]=a.internal_free;row["internal_largest_before"]=a.internal_largest;
    }
    auto display=doc["display"].to<JsonObject>();put(display,"initialized",f.display_ready);put(display,"touch_initialized",f.touch_ready);display["mode"]=f.tracking?"tracking":"local";display["page"]=f.page;display["brightness_percent"]=f.brightness;display["sleeping"]=f.sleeping;display["render_count"]=f.render_count;display["render_errors"]=f.render_errors;put(display,"last_render_us",f.last_render_us);put(display,"mean_render_us",f.mean_render_us);
    put(display,"night_enabled",f.night_enabled);put(display,"night_time_valid",f.night_time_valid);
    if(f.night_mode)display["night_mode"]=night_behavior_name(*f.night_mode);else display["night_mode"]=nullptr;
    if(f.night_scheduled)display["night_scheduled"]=night_behavior_name(*f.night_scheduled);else display["night_scheduled"]=nullptr;
    auto audit=doc["audit"].to<JsonObject>();audit["completed"]=audited_;audit["trigger"]=trigger_name(trigger_);put(audit,"at_ms",audited_?std::optional<Millis>(audit_at_):std::nullopt);
    auto checks=audit["checks"].to<JsonArray>();CheckStatus overall=CheckStatus::pass;
    for(unsigned i=0;i<checks_.size();++i){const auto s=audited_?checks_[i].status:CheckStatus::not_tested;auto row=checks.add<JsonObject>();row["id"]=ids[i];row["status"]=check_status_name(s);row["action"]=action(ids[i]);if(s==CheckStatus::fail)overall=CheckStatus::fail;else if((s==CheckStatus::warning||s==CheckStatus::not_tested)&&overall!=CheckStatus::fail)overall=CheckStatus::warning;}
    audit["status"]=check_status_name(overall);
    auto events=doc["events"].to<JsonArray>();constexpr const char* names[]={"startup","wifi_changed","provider_changed","storage_changed","memory_changed","audit_completed"};
    for(unsigned i=0;i<history_size_;++i){const auto& e=history_[(history_head_+history_.size()-history_size_+i)%history_.size()];auto row=events.add<JsonObject>();row["at_ms"]=e.at;row["event"]=names[e.code];row["status"]=check_status_name(e.status);}
    doc["privacy"]["local_only"]=true;doc["privacy"]["network_identifiers_included"]=false;doc["privacy"]["location_included"]=false;doc["privacy"]["secrets_included"]=false;
    if(doc.overflowed())return "{\"error\":\"Diagnostics unavailable: insufficient memory\"}";
    // A fixed 32-KiB reservation consumed scarce internal RAM even for a
    // small report. JSON nodes already live in PSRAM; size the returned body.
    const auto bytes=measureJson(doc);
    if(bytes>32768)return "{\"error\":\"Diagnostics unavailable: response too large\"}";
    std::string output;output.reserve(bytes);serializeJson(doc,output);return output;
}
} // namespace planeslate
