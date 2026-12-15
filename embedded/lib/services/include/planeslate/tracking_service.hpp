#pragma once
#include "planeslate/services.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/offline_map.hpp"
#include "planeslate/aircraft_trails.hpp"
#include <functional>
#include <set>
namespace planeslate {
struct Airport;
std::optional<Route> parse_route_response(const std::string&, const std::string& identifier);
// Session-only cache: no tracking history is written to storage.
class AdsbDbRoutes final : public RouteLookup {
public:
    explicit AdsbDbRoutes(HttpTransport& http,std::size_t cache_limit=1024,bool background=false): http_(http),cache_limit_(cache_limit?cache_limit:1),background_(background) {}
    std::size_t cached_entries()const{return cache_.size();}
    void begin(Millis now, std::function<bool()> current);
    void clear() { cache_.clear(); }
    void forget(const std::string& id){cache_.erase(id);}
    void preferred(RouteLookup& routes){preferred_=&routes;}
    std::optional<Route> lookup(const std::string&) override;
    std::optional<Route> cached(const std::string&,Millis) const override;
    std::optional<Millis> expires_at(const std::string&) const;
    bool incomplete() const override { return incomplete_; }
    bool pending() const override { return pending_; }
    bool nonblocking() const override { return background_; }
    void selected(const std::string& id,Millis now)override{if(id!=selected_id_){selected_id_=id;selected_at_=now;}}
    bool budget_exhausted() const { return exhausted_; }
private:
    struct Entry { std::optional<Route> route; Millis expires; };
    HttpTransport& http_;
    RouteLookup* preferred_=nullptr;
    std::size_t cache_limit_;
    std::map<std::string,Entry,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,Entry>>> cache_;
    std::function<bool()> current_;
    Millis now_=0, retry_after_=0,selected_at_=0;
    std::string selected_id_;
    std::set<std::string> background_pending_;
    unsigned remaining_=0;
    bool incomplete_=false, exhausted_=false,background_=false,pending_=false;
};
struct TrackingRequest {
    std::uint64_t session=0, choice_revision=0;
    std::string flight, chosen_icao24;
    unsigned map_span_km=100;
    bool map_visible=false;
    std::optional<Aircraft> aircraft=std::nullopt;
    bool special_highlights=true;
    std::uint64_t map_revision=0;
    bool show_other_aircraft=false;
    bool airline_tails=false;
};
struct TrackingSnapshot {
    std::uint64_t session=0;
    TrackingRecord record;
    std::optional<Route> route;
    std::shared_ptr<const Airport> destination;
    std::optional<RouteMetrics> route_metrics;
    std::optional<double> remaining_km; // Last verified position for this route.
    std::optional<Millis> route_expires_at;
    bool route_stale=false;
    bool route_rejected=false;
    LiveryResult livery;
    std::string status;
    std::shared_ptr<const Image> image, airline_logo;
    LiveryResult logo_asset;
    std::shared_ptr<const MapFrame> map;
    std::shared_ptr<const TrackingTrail> trail;
    bool history_unavailable=false;
    std::shared_ptr<const std::vector<PositionedAircraft>> map_aircraft;
    std::optional<Millis> map_aircraft_contact;
};
class TrackingService {
public:
    TrackingService(AdsbLolProvider&, AdsbDbRoutes&, Files&, MappingView, TileLoader loader = {},std::size_t catalog_limit=max_aircraft,AircraftTrails* trails=nullptr,TrackingHistory* history=nullptr);
    void tick(const TrackingRequest&, bool online, bool clock_valid, bool sleeping,
              bool storage_ready, Layout, Millis, const std::function<bool()>& current);
    void invalidate_livery() { next_livery_=next_logo_=0; logo_key_.clear(); snapshot_.image.reset(); snapshot_.airline_logo.reset(); }
    const TrackingSnapshot& snapshot() const { return snapshot_; }
    void map_source(std::function<std::string()> attribution,std::function<bool()> fallback,std::function<bool()> can_download={}) {
        map_.source(std::move(attribution),std::move(fallback),std::move(can_download));
    }
private:
    AdsbLolProvider& provider_;
    AircraftTrails* trails_=nullptr;
    TrackingHistory* history_=nullptr;
    AdsbDbRoutes& routes_;
    LiveryLibrary library_;
    CatalogResolver catalog_;
    Files& files_;
    OfflineMap map_;
    std::optional<Millis> mapped_contact_;
    Millis next_map_=0;
    unsigned map_span_=100;
    std::uint64_t map_revision_=0;
    MappingView mappings_;
    Tracking tracking_;
    TrackingSnapshot snapshot_;
    std::uint64_t receiver_revision_=0,choice_=0;
    Millis next_poll_=0, next_livery_=0;
    unsigned failures_=0;
    std::string logo_key_,livery_key_;
    Millis next_logo_=0;
    std::string route_identifier_;
    Millis next_route_=0;
    bool was_sleeping_=false, was_map_visible_=false;
    bool neighbors_enabled_=false;
    unsigned neighbors_span_=100, neighbor_failures_=0;
    Millis next_neighbors_=0;
};
}
