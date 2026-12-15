#include "planeslate/route_overview.hpp"
#include <cmath>
namespace planeslate {
void RecentRouteMap::remember(const Route& route,std::shared_ptr<const MapFrame> map,std::uint64_t revision,Millis now){
    if(!map||!map->loaded)return;
    if(map_!=map||revision_!=revision){
        route_=route;
        map_=std::move(map);
        revision_=revision;
    }
    saved_=now;
}
std::shared_ptr<const MapFrame> RecentRouteMap::find(const Route& route,std::uint64_t revision,Millis now)const{
    if(!map_||revision!=revision_||now<saved_||now-saved_>=lifetime)return {};
    const auto same=[](Position a,Position b){return a.latitude==b.latitude&&a.longitude==b.longitude;};
    if(route.origin!=route_.origin||route.destination!=route_.destination||
       !same(route.origin_position,route_.origin_position)||!same(route.destination_position,route_.destination_position))return {};
    return map_;
}
void RecentRouteMap::expire(Millis now){
    // The UI may pass a timestamp taken before the worker published this frame.
    if(map_&&now>=saved_&&now-saved_>=lifetime)*this={};
}
void RouteOverviewService::tick(const std::optional<RouteOverviewInput>& input,Layout layout,std::uint64_t revision,Millis now,const std::function<bool()>& current,bool visible,bool plus_detail,bool round_detail,std::shared_ptr<const MapFrame> reopen_map){
    if(!input){snapshot_={};key_.clear();next_map_=0;return;}
    static_cast<RouteOverviewInput&>(snapshot_)=*input;snapshot_.metrics.reset();
    if(!plus_detail&&snapshot_.route&&!route_plausible(*snapshot_.route,input->aircraft)){
        snapshot_.route.reset();snapshot_.map.reset();key_.clear();next_map_=0;return;
    }
    const auto& a=input->aircraft;
    if(input->route&&!input->stale&&a.position&&a.position_age_reference&&now>=*a.position_age_reference&&a.position_seen_seconds&&
       std::isfinite(*a.position_seen_seconds)&&*a.position_seen_seconds>=0&&
       double(now-*a.position_age_reference)+double(*a.position_seen_seconds)*1000<60000)
        snapshot_.metrics=route_metrics(*input->route,*a.position);
    const auto key=input->route?a.icao24+":"+a.callsign+":"+input->route->origin+":"+input->route->destination+":"+
        std::to_string(input->route->origin_position.latitude)+":"+std::to_string(input->route->origin_position.longitude)+":"+
        std::to_string(input->route->destination_position.latitude)+":"+std::to_string(input->route->destination_position.longitude)+":"+
        std::to_string(revision)+":"+std::to_string(int(layout))+":"+std::to_string(plus_detail)+":"+std::to_string(round_detail):std::string{};
    const bool mini_round=round_detail&&layout==Layout::large;
    if(key!=key_){
        snapshot_.map=std::move(reopen_map);
        key_=key;
        next_map_=snapshot_.map&&snapshot_.map->loaded==snapshot_.map->expected?snapshot_.map->position_at+300000:0;
    }
    else if(mini_round&&reopen_map&&reopen_map->loaded&&(!snapshot_.map||!snapshot_.map->loaded)){
        snapshot_.map=std::move(reopen_map);
        next_map_=snapshot_.map->loaded==snapshot_.map->expected?snapshot_.map->position_at+300000:0;
    }
    if(plus_detail&&snapshot_.map&&a.position&&valid_position(*a.position)){
        const auto& v=snapshot_.map->viewport;const auto p=v.project(*a.position);
        if(p.first<70||p.first>v.width-70||p.second<64||p.second>v.height-100)next_map_=0;
    }
    if(!plus_detail&&!round_detail&&snapshot_.map&&a.position&&valid_position(*a.position)){
        const auto& v=snapshot_.map->viewport;const auto p=v.project(*a.position);
        if(p.first<v.width*.1||p.first>v.width*.9||p.second<v.height*.13||p.second>v.height*.87)next_map_=0;
    }
    if(mini_round&&snapshot_.map&&a.position&&mini_route_position_outside(snapshot_.map->viewport,*a.position))next_map_=0;
    const bool unfinished=snapshot_.map&&(snapshot_.map->loading||(snapshot_.map->loaded&&snapshot_.map->loaded<snapshot_.map->expected));
    if(!key.empty()&&(visible||unfinished)&&now>=next_map_){
        auto frame=round_detail?map_.render_round_route(*input->route,layout,now,current,snapshot_.map,a.position):plus_detail?map_.render_plus_route(*input->route,a.position,now,current,snapshot_.map):map_.render_route(*input->route,layout,now,current,snapshot_.map,a.position);
        if(!current())return;
        const auto loaded_before=snapshot_.map?snapshot_.map->loaded:0;
        if(frame)snapshot_.map=std::move(frame);
        const bool complete=snapshot_.map&&snapshot_.map->loaded&&snapshot_.map->loaded==snapshot_.map->expected;
        const bool round_progress=round_detail&&snapshot_.map&&snapshot_.map->loaded>loaded_before;
        next_map_=now+2000;
        if(complete)next_map_=now+300000;
        else if(round_progress)next_map_=now+250;
        else if(round_detail&&snapshot_.map&&snapshot_.map->loading)next_map_=now+(mini_round?750:500);
    }
}
}
