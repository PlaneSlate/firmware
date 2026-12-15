#pragma once
#include "planeslate/tracking_service.hpp"

namespace planeslate {
std::string normalize_route_callsign(std::string);
std::string vrs_route_url(const std::string&);
std::optional<Route> parse_vrs_route(const std::string&,const std::string&);
// Sorted fixed-size index on SD; payloads remain on disk, not in a RAM database.
class LocalVrsRoutes {
public:
    explicit LocalVrsRoutes(Files& files):files_(files){}
    std::optional<Route> lookup(const std::string&);
private:
    Files& files_;
};
struct RouteEnrichmentHealth {
    unsigned visible=0,available=0,queue=0,cache_hits=0,local_hits=0,online_hits=0,fallbacks=0,failures=0;
};
class RouteEnrichment final : public RouteLookup {
public:
    RouteEnrichment(HttpTransport&,AdsbDbRoutes&,Files&,std::size_t limit=128);
    void selected(const std::string& id,Millis)override{selected_=normalize_route_callsign(id);}
    void observe(const std::vector<PositionedAircraft>&,Millis,std::time_t,bool)override;
    void observe_aircraft(const Aircraft&,Millis,std::time_t,bool);
    std::optional<Route> lookup(const std::string&)override;
    std::optional<Route> cached(const std::string&,Millis)const override;
    bool pending()const override{return pending_;}
    bool nonblocking()const override{return true;}
    bool session_scoped()const override{return true;}
    std::uint64_t revision()const override{return revision_;}
    const RouteEnrichmentHealth& health()const{return health_;}
private:
    struct Session {
        Aircraft aircraft;
        std::string id;
        std::optional<Route> route;
        std::time_t seen=0,started=0,ground_since=0;
        std::optional<double> ground_altitude_ft;
        Millis retry=0;
        unsigned failures=0;
        bool fallback=false,local_checked=false,visible=false;
    };
    HttpTransport& http_;
    AdsbDbRoutes& fallback_;
    LocalVrsRoutes local_;
    AtomicStore store_;
    std::map<std::string,Session,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,Session>>> sessions_;
    std::map<std::string,std::time_t> negative_;
    std::string selected_,active_;
    std::size_t limit_;
    Millis now_=0,next_request_=0,next_save_=0;
    Millis vrs_retry_after_=0;
    unsigned vrs_failures_=0;
    std::time_t utc_=0;
    std::uint64_t revision_=0;
    bool pending_=false,loaded_=false,dirty_=false;
    mutable RouteEnrichmentHealth health_;
    void load();
    void save();
    void accept(Session&,Route);
    void work();
    void observe_impl(const std::vector<PositionedAircraft>&,Millis,std::time_t,bool,bool merge);
};
}
