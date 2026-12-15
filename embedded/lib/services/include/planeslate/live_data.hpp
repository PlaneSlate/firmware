#pragma once
#include "planeslate/statistics_preview_cache.hpp"
#include "planeslate/livery_image_cache.hpp"
#include "planeslate/services.hpp"
#include "planeslate/daily_highlights.hpp"
#include "planeslate/ogn.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/tracking_service.hpp"
#include "planeslate/aircraft_trails.hpp"
#include "planeslate/route_overview.hpp"
#include "planeslate/airport_catalog.hpp"
#include "planeslate/airport_map.hpp"
#include "planeslate/weather.hpp"
#include "planeslate/rain_radar.hpp"
#include "planeslate/aircraft_details.hpp"
#include <functional>
#include "planeslate/statistics_browser.hpp"

namespace planeslate {
// Deliberately excludes credentials. Owned snapshots cross the task boundary.
inline constexpr unsigned alliance_detail_kind=12, alliance_logo_page_size=8;
struct LiveInput {
    OgnSettings ogn;
    std::string receiver_mode="external",receiver_url;
    std::optional<Position> location;
    Radius radius = Radius::normal;
    Layout layout = Layout::compact;
    bool sleeping = false, online = false, clock_valid = false;
    bool show_airline_logos = false; // Legacy persisted field; unused on Mini/Micro.
    bool airline_tails=false; // Plus only; distinct from legacy wordmark logos.
    bool plus_dashboard=false,round_details=false,exclude_nearest_airport=true,statistics_tail_logo=true;
    bool statistics_logos_enabled=true;
    bool weather_enabled=false,weather_visible=false;
    unsigned weather_update_minutes=30;
    bool today_over_enabled=false;
    std::optional<double> today_observer_elevation_m;
    bool timeline_visible=false,sky_visible=false;
    unsigned sky_bearing=180;
    unsigned history_days=7;
    std::string timeline_period="today",timeline_mode="aircraft";
    std::time_t utc=0,today_sample_floor=0;
    bool auto_catalog_updates=true,auto_asset_updates=true;
    bool auto_firmware_checks=true;
    bool storage_ready = false, radar_visible = false, missing_reporting = false;
    bool rain_radar_enabled=false;
    unsigned rain_radar_color=2;
    std::string local_day, timezone_name, selected_icao24;
    SelectionMode aircraft_selection=SelectionMode::closest;
    AltitudeFilter altitude_filter;
    InterestConfig interest;
    std::optional<Position> map_center;
    Radius map_radius=Radius::normal;
    std::string map_style="osm";
    bool show_aircraft_trails=true,show_airports=true,sky_enabled=false;
    std::array<bool,7> airport_categories{{true,true,false,false,false,false,false}};
    std::string airport_id,airport_mode_code,airport_selected_icao24;
    bool airport_map_dark=false,airport_map_visible=false;
    bool tracking_overview_visible=false;
    std::uint64_t map_revision=0;
    unsigned detail_kind=0;
    unsigned alliance_offset=0;
    std::optional<Aircraft> detail_target;
    std::shared_ptr<const Airport> airport_target,weather_target;
    StatisticsRequest statistics_request;
};
bool same_observation_context(const LiveInput&, const LiveInput&);
inline bool statistics_previews_enabled(const LiveInput& input) {
    return input.plus_dashboard || (input.round_details && input.layout == Layout::large);
}
inline bool map_network_allowed(const LiveInput& input,bool finishing_frame=false){
    return (input.radar_visible||input.airport_map_visible||((input.plus_dashboard||input.round_details)&&input.detail_kind==5)||finishing_frame)&&input.online&&input.clock_valid&&!input.sleeping;
}
bool same_map_context(const LiveInput&,const LiveInput&);
inline bool mini_foreground_carto(const LiveInput& input) {
    return input.round_details&&input.layout==Layout::large&&input.map_style!="osm"&&!stadia_style(input.map_style);
}
struct PreparedAircraftImage {PositionedAircraft aircraft;LiveryResult asset;std::shared_ptr<const Image> image;std::string key;};
struct AirportAircraftDetails {
    Aircraft aircraft;
    std::string key;
    std::shared_ptr<const Image> image;
    std::optional<Route> route;
};
struct LiveSnapshot {
    std::vector<StatisticsAsset> statistics_assets;
    std::uint64_t statistics_assets_revision=0;
    StatisticsPreviewMetrics statistics_preview_metrics;
    LiveryCacheMetrics livery_cache_metrics;
    std::shared_ptr<const DetailCatalog> detail_catalog;
    std::shared_ptr<const AirlineAlliance> alliance;
    std::string alliance_airline,alliance_logo_group;
    ServiceRole alliance_role=ServiceRole::unknown;
    unsigned alliance_logo_offset=0;
    std::array<std::shared_ptr<const Image>,alliance_logo_page_size> alliance_member_logos;
    std::shared_ptr<const Image> detail_neutral,detail_livery,detail_logo;
    std::string detail_image_id,provider_name;
    std::shared_ptr<const MapFrame> detail_map;
    AirlineDaySummary airline_day;
    std::shared_ptr<const WeatherSnapshot> weather;
    std::vector<PreparedAircraftImage> detail_images;
    std::shared_ptr<const TrafficHistorySnapshot> history;
    std::shared_ptr<const TodayHighlights> today_highlights;
    std::shared_ptr<const AirportList> airports;
    std::string airport_logo_id;
    std::shared_ptr<const Image> airport_logo;
    std::shared_ptr<const AirportMap> airport_map;
    std::shared_ptr<const MapFrame> airport_basemap;
    std::shared_ptr<const AirportTraffic> airport_traffic;
    std::shared_ptr<const Airport> mode_airport;
    std::string mode_airport_code;
    bool mode_airport_checked=false;
    std::shared_ptr<const std::vector<AirportMovement>> airport_movements;
    std::shared_ptr<const AirportAircraftDetails> airport_aircraft_details;
    RouteOverviewSnapshot route_overview;
    std::shared_ptr<const TrailStorage> trails;
    bool trails_unavailable=false;
    TrafficState traffic;
    std::optional<Millis> adsb_last_success,ogn_generation;
    TodaySummary adsb_today;
    NowStatistics now;
    TodaySummary today;
    bool today_available = false, today_incomplete = false;
    std::string traffic_status = "Starting", today_status = "Waiting for local date";
    std::string selected_icao24;
    LiveryResult livery;
    std::shared_ptr<const Image> image, airline_logo;
    std::shared_ptr<const Image> today_airline_tail,today_type_image,today_destination_logo;
    std::string nearest_airport;
    LiveryResult logo_asset;
    TrackingSnapshot tracking;
    std::optional<Route> selected_route;
    std::shared_ptr<const MapFrame> radar_map;
    std::shared_ptr<const RainRadarFrame> rain_radar;
    std::vector<PositionedAircraft> radar_population;
    std::optional<PositionedAircraft> selected_aircraft,look_outside;
    LiveryResult look_outside_livery;
    std::shared_ptr<const Image> look_outside_image;
    std::optional<Millis> selected_contact=std::nullopt;
    AltitudeFilter applied_altitude_filter;
};

inline bool mini_airport_map_unfinished(const LiveInput& input, const MapFrame* frame) {
    return input.layout == Layout::large && !input.plus_dashboard && !input.airport_mode_code.empty() &&
           input.online && input.clock_valid && !input.sleeping &&
           frame && frame->loaded > 0 && frame->loaded < frame->expected;
}

class LiveData {
public:
    std::function<void(const char*)> progress;
    std::function<void(const LiveInput&)> selection_ready;
    std::function<void(bool)> proximity_cache_pass;
    std::function<std::shared_ptr<const std::vector<Aircraft>>(const LiveInput&)> ogn_aircraft;
    std::function<std::optional<Millis>()> ogn_directory_revision;
    std::function<std::optional<Aircraft>(std::string_view)> ogn_day_identity;
    void refresh_ogn(const LiveInput&,Millis);
    std::function<void(const LiveInput&)> traffic_ready, radar_ready;
    LiveData(AdsbLolProvider&, Files& daily, Files& library, RouteLookup* routes = nullptr, TileLoader loader = {},std::size_t catalog_limit=max_aircraft,AircraftTrails* trails=nullptr);
    std::size_t catalog_entries()const{return catalog_.cached_entries();}
    // Called only by the data task. Recheck context after blocking provider I/O.
    void tick(const LiveInput&, Millis, const std::function<bool()>& still_current, const std::function<bool()>& map_current={});
    // Local SD work only; may run cooperatively while network I/O is pending.
    // Never changes the traffic population or daily statistics.
    void refresh_receiver(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_selection(const LiveInput&, Millis, const std::function<bool()>& still_current);
    void invalidate_airline_tails(){statistics_previews_.clear();statistics_daily_signature_=0;statistics_asset_key_.clear();next_statistics_work_=next_statistics_retry_=0;snapshot_.statistics_assets.clear();retry_logo_=next_highlights_=0;logo_key_.clear();highlights_key_.clear();}
    void invalidate_livery() {detail_asset_key_.clear();snapshot_.detail_livery.reset();snapshot_.today_highlights.reset();statistics_previews_.clear();statistics_daily_signature_=0;detail_library_.invalidate();statistics_asset_key_.clear();next_statistics_work_=next_statistics_retry_=0;snapshot_.statistics_assets.clear();retry_livery_=retry_look_livery_=retry_logo_=0; logo_key_.clear(); livery_key_.clear(); look_livery_key_.clear(); prepared_liveries_.clear();snapshot_.detail_images.clear();snapshot_.airport_aircraft_details.reset();highlights_key_.clear();next_highlights_=0; library_.invalidate_index(); }
    const LiveSnapshot& snapshot() const { return snapshot_; }
    void map_source(std::function<std::string()> attribution,std::function<bool()> fallback,std::function<bool()> can_download={}) {
        map_.source(std::move(attribution),std::move(fallback),std::move(can_download));
    }
    void airport_map_cache(AirportMapCache& cache){airport_maps_=&cache;}
    void statistics_airport_position(std::function<std::optional<Position>(const std::string&)> lookup){statistics_airport_position_=std::move(lookup);}
    void airport_mode_position(std::function<std::optional<Position>(const std::string&)> lookup){airport_mode_position_=std::move(lookup);}
private:
    AdsbLolProvider& provider_;
    AircraftTrails* trails_=nullptr;
    std::optional<Position> trail_location_;
    Files& daily_;
    DailyHighlights daily_highlights_;
    void refresh_today_highlights(const LiveInput&,Millis,bool,const std::function<bool()>&);
    CatalogLibrary detail_library_;
    AirlineDayStore airline_days_;
    Millis next_detail_map_=0,next_detail_catalog_=0;
    std::string detail_asset_key_;
    std::string alliance_lookup_key_,alliance_logos_key_;
    Millis next_alliance_lookup_=0;
    void refresh_alliance(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_route(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_details(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_detail_map(const LiveInput&,Millis,const std::function<bool()>&);
    LiveryLibrary library_;
    CatalogResolver catalog_;
    Files& library_files_;
    AirportCatalog airports_;
    AirportMapCache* airport_maps_=nullptr;
    std::string airport_logo_key_;
    void refresh_airport_logo(const LiveInput&,const std::function<bool()>&);
    std::unique_ptr<LocalTraffic> traffic_;
    std::unique_ptr<LocalTraffic> airport_traffic_;
    std::shared_ptr<const AirportMap> airport_runways_;
    std::string airport_traffic_id_;
    void refresh_airport_traffic(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_airport_routes(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_airport_movement_artwork(const LiveInput&,const std::function<bool()>&);
    void refresh_airport_aircraft_details(const LiveInput&,Millis,const std::function<bool()>&);
    Millis next_airport_route_=0;
    Millis next_airport_aircraft_route_=0;
    Millis next_airport_basemap_=0;
    std::string airport_basemap_id_;
    std::unique_ptr<TodayStore> today_;
    TodaySummary adsb_today_;
    struct OgnDayEntry {std::string model,icao;std::int64_t utc=0;bool persist=true;};
    std::map<std::string,OgnDayEntry> ogn_today_;
    std::string ogn_disk_day_;
    std::optional<Millis> ogn_disk_revision_;
    Millis next_ogn_save_=0;
    bool ogn_day_dirty_=false;
    void sync_ogn_day(const LiveInput&,Millis);
    std::string ogn_day_;
    std::optional<Millis> ogn_day_revision_;
    Millis next_ogn_refresh_=0;
    bool ogn_applied_=false;
    void update_ogn_summary(const LiveInput&);
    std::optional<LiveInput> previous_;
    LiveSnapshot snapshot_;
    OfflineMap map_;
    Millis next_map_ = 0;
    void refresh_radar_map(const LiveInput&,Millis,const std::function<bool()>&);
    RouteLookup* routes_;
    std::string route_key_;
    Millis next_route_ = 0;
    std::string day_, livery_key_, logo_key_;
    Millis retry_logo_=0;
    bool poll_traffic(const LiveInput&,Millis,const std::function<bool()>&);
    bool traffic_polling_=false,receiver_fresh_=false;
    Millis retry_today_ = 0, retry_livery_ = 0;
    LiveryImageCache prepared_liveries_;
    Millis next_livery_prefetch_=0;
    void prepare_next_livery(const LiveInput&,Millis,const std::function<bool()>&);
    void publish_prepared_liveries(const LiveInput&);
    AircraftSelector selector_;
    std::unique_ptr<LocalTraffic> exploration_;
    std::optional<Position> exploration_center_;
    Radius exploration_radius_=Radius::normal;
    Millis exploration_changed_=0;
    Millis next_exploration_request_=0;
    std::optional<Millis> radar_contact_;
    std::string look_livery_key_;
    Millis retry_look_livery_=0;
    void refresh_highlights(const LiveInput&,Millis,const std::function<bool()>&);
    void refresh_statistics(const LiveInput&,Millis,const std::function<bool()>&,bool background=false);
    void refresh_statistics_legacy(const LiveInput&,Millis,const std::function<bool()>&);
    StatisticsAsset load_statistics_asset(const LiveInput&,unsigned,unsigned,const StatisticsRow&,const std::function<bool()>&);
    StatisticsPreviewCache statistics_previews_;
    std::string statistics_preview_day_;std::uint64_t statistics_daily_signature_=0;
    std::array<StatisticsRows,3> statistics_daily_top_;
    Millis next_statistics_work_=0,next_statistics_retry_=0;
    std::size_t statistics_prefetch_cursor_=0;
    std::function<std::optional<Position>(const std::string&)> statistics_airport_position_;
    std::function<std::optional<Position>(const std::string&)> airport_mode_position_;

    std::string statistics_asset_key_,rank_names_version_;
    struct RankLabel {std::string name,icao;};
    std::map<std::string,RankLabel,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,RankLabel>>> rank_labels_;
    Millis next_history_=0;
    bool statistics_logos_enabled_=true;
    std::string history_selection_;
    std::string highlights_key_,excluded_destination_;
    Millis next_highlights_=0;
    std::unique_ptr<AirportCatalog> statistics_airports_;
    double statistics_radius_=10;
};
} // namespace planeslate
