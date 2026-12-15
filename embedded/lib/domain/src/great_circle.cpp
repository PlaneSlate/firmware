#include "planeslate/domain.hpp"
#include <algorithm>
#include <cmath>

namespace planeslate {
namespace {
constexpr double pi=3.14159265358979323846,earth_km=6371.0088;
struct Vector {double x,y,z;};
double dot(Vector a,Vector b){return a.x*b.x+a.y*b.y+a.z*b.z;}
Vector cross(Vector a,Vector b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
Vector scale(Vector a,double f){return {a.x*f,a.y*f,a.z*f};}
Vector unit(Position p){const double lat=p.latitude*pi/180,lon=p.longitude*pi/180;return {std::cos(lat)*std::cos(lon),std::cos(lat)*std::sin(lon),std::sin(lat)};}
Position position(Vector v){return {std::atan2(v.z,std::hypot(v.x,v.y))*180/pi,std::atan2(v.y,v.x)*180/pi};}
struct Arc {Vector start,normal,tangent;double angle;};
std::optional<Arc> arc(const Route& route){
    if(!valid_position(route.origin_position)||!valid_position(route.destination_position))return {};
    const auto a=unit(route.origin_position),b=unit(route.destination_position),n=cross(a,b);
    const double length=std::sqrt(dot(n,n)),angle=std::atan2(length,dot(a,b));
    if(angle<.001/earth_km||pi-angle<1e-5)return {};
    const auto normal=scale(n,1/length);
    return Arc{a,normal,cross(normal,a),angle};
}
Position point(const Arc& a,double angle){
    const auto x=scale(a.start,std::cos(angle)),y=scale(a.tangent,std::sin(angle));
    return position({x.x+y.x,x.y+y.y,x.z+y.z});
}
}
std::optional<GreatCircleRoute> great_circle_route(const Route& route){
    auto a=arc(route);if(!a)return {};
    GreatCircleRoute out;out.distance_km=a->angle*earth_km;
    for(std::size_t i=0;i<out.points.size();++i)out.points[i]=point(*a,a->angle*i/(out.points.size()-1));
    out.points.front()=route.origin_position;out.points.back()=route.destination_position;
    return out;
}
std::optional<ObservedRoutePath> observed_route_path(const Route& route,std::optional<Position> observed){
    if(!valid_position(route.origin_position)||!valid_position(route.destination_position))return {};
    if(observed&&valid_position(*observed)){
        const Route first{{},{},route.origin_position,*observed};
        const Route second{{},{},*observed,route.destination_position};
        const auto travelled=arc(first),remaining=arc(second);
        const double travelled_km=travelled?travelled->angle*earth_km:distance_km(first.origin_position,first.destination_position);
        const double remaining_km=remaining?remaining->angle*earth_km:distance_km(second.origin_position,second.destination_position);
        if((travelled||travelled_km<.001)&&(remaining||remaining_km<.001)&&(travelled||remaining)){
            constexpr unsigned samples=64;
            ObservedRoutePath path;
            path.points.reserve((travelled?samples:0)+(remaining?samples:0)+1);
            const auto append=[&](const Arc& leg){for(unsigned i=1;i<samples;++i)path.points.push_back(point(leg,leg.angle*i/samples));};
            if(travelled){path.points.push_back(first.origin_position);append(*travelled);}
            path.split=path.points.size();
            path.points.push_back(*observed);
            if(remaining){append(*remaining);path.points.push_back(second.destination_position);}
            path.travelled_km=travelled_km;
            path.remaining_km=remaining_km;
            return path;
        }
    }
    const auto direct=great_circle_route(route);
    if(!direct)return {};
    ObservedRoutePath path;
    path.points.assign(direct->points.begin(),direct->points.end());
    path.remaining_km=direct->distance_km;
    return path;
}
std::optional<RouteMetrics> route_metrics(const Route& route,Position observed){
    auto a=arc(route);if(!a||!valid_position(observed))return {};
    const auto p=unit(observed);
    const double x=dot(p,a->start),y=dot(p,a->tangent);
    // At a pole of the route's great circle, every projection is equally close.
    if(std::hypot(x,y)<1e-10)return {};
    const double along=std::atan2(y,x);
    // Preserve exact endpoint semantics despite unit-vector roundoff.
    const double fraction=along<=1e-12?0:along>=a->angle-1e-12?1:along/a->angle;
    RouteMetrics out;out.total_km=a->angle*earth_km;out.along_track_km=along*earth_km;
    // Positive cross-track is on the normal's side (left when travelling A→B).
    out.cross_track_km=std::asin(std::clamp(dot(p,a->normal),-1.,1.))*earth_km;
    out.progress=fraction;out.remaining_km=(1-fraction)*out.total_km;
    out.ideal_position=fraction==0?route.origin_position:fraction==1?route.destination_position:point(*a,fraction*a->angle);
    return out;
}
bool route_plausible(const Route& route,const Aircraft& aircraft){
    if(!aircraft.position||!valid_position(*aircraft.position))return true;
    const auto metrics=route_metrics(route,*aircraft.position);
    if(!metrics)return false;
    // Distance to the finite arc also rejects points beyond either endpoint,
    // which cross-track distance to the infinite great circle cannot detect.
    const double corridor=std::clamp(metrics->total_km*.12,100.,600.);
    if(distance_km(*aircraft.position,metrics->ideal_position)>corridor)return false;
    // Terminal manoeuvres, ground movement and incomplete course data are not
    // evidence against a route. Compare true track with bearing to destination.
    if(aircraft.on_ground.value_or(false)||!aircraft.speed_kt||!std::isfinite(*aircraft.speed_kt)||*aircraft.speed_kt<180||
       !aircraft.heading_degrees||!std::isfinite(*aircraft.heading_degrees)||*aircraft.heading_degrees<0||*aircraft.heading_degrees>=360||
       distance_km(*aircraft.position,route.origin_position)<150||distance_km(*aircraft.position,route.destination_position)<150)return true;
    const double difference=std::remainder(*aircraft.heading_degrees-bearing_degrees(*aircraft.position,route.destination_position),360.);
    return std::abs(difference)<=120;
}
}
