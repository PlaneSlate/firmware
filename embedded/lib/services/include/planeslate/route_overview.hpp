#pragma once
#include "planeslate/offline_map.hpp"
namespace planeslate {
struct RouteOverviewInput {
    Aircraft aircraft;
    std::optional<Route> route;
    std::optional<Millis> contact;
    bool stale=false;
    std::string flight={};
};
struct RouteOverviewSnapshot : RouteOverviewInput {
    std::shared_ptr<const MapFrame> map;
    std::optional<RouteMetrics> metrics;
};
// Keep the last Mini route frame briefly so reopening can display it immediately.
class RecentRouteMap {
public:
    void remember(const Route&,std::shared_ptr<const MapFrame>,std::uint64_t revision,Millis now);
    std::shared_ptr<const MapFrame> find(const Route&,std::uint64_t revision,Millis now)const;
    void expire(Millis now);
private:
    static constexpr Millis lifetime=120000;
    Route route_;
    std::shared_ptr<const MapFrame> map_;
    std::uint64_t revision_=0;
    Millis saved_=0;
};
// Worker-only map preparation, sharing the existing tile loader/cache.
class RouteOverviewService {
public:
    RouteOverviewService(Files& files,TileLoader loader):map_(files,std::move(loader)){}
    void source(std::function<std::string()> attribution,std::function<bool()> fallback,std::function<bool()> can_download={}) {
        map_.source(std::move(attribution),std::move(fallback),std::move(can_download));
    }
    void tick(const std::optional<RouteOverviewInput>&,Layout,std::uint64_t revision,Millis,const std::function<bool()>&,bool visible=true,bool plus_detail=false,bool round_detail=false,std::shared_ptr<const MapFrame> reopen_map={});
    const RouteOverviewSnapshot& snapshot()const{return snapshot_;}
private:
    OfflineMap map_;
    RouteOverviewSnapshot snapshot_;
    std::string key_;
    Millis next_map_=0;
};
}
