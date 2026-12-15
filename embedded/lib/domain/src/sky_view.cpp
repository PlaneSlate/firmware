#include "planeslate/sky_view.hpp"
#include <algorithm>
#include <cmath>
namespace planeslate {
namespace {
constexpr double rad=3.141592653589793/180;
double sky_bearing(Position from,Position to){
    const double latitude=from.latitude*rad,target=to.latitude*rad;
    const double delta=(to.longitude-from.longitude)*rad;
    return std::atan2(std::sin(delta)*std::cos(target),
        std::cos(latitude)*std::sin(target)-std::sin(latitude)*std::cos(target)*std::cos(delta))/rad;
}
}
std::optional<SkyFlyby> sky_flyby(Position observer,const Aircraft& aircraft,Millis now,
                                const std::array<SkyObservation,2>& history){
    constexpr double earth_km=6371.0088;
    constexpr double max_age_seconds=30,max_forecast_seconds=300,max_course_change=20;
    if(!valid_position(observer)||aircraft.vehicle||aircraft.on_ground.value_or(false)||
       !aircraft.position||!valid_position(*aircraft.position)||!aircraft.speed_kt||
       !std::isfinite(*aircraft.speed_kt)||*aircraft.speed_kt<=0||*aircraft.speed_kt>1500||
       !aircraft.heading_degrees||!std::isfinite(*aircraft.heading_degrees)||
       *aircraft.heading_degrees<0||*aircraft.heading_degrees>=360||
       !aircraft.position_age_reference||*aircraft.position_age_reference>now||
       !aircraft.position_seen_seconds||!std::isfinite(*aircraft.position_seen_seconds)||
       *aircraft.position_seen_seconds<0)return {};
    const auto reference=*aircraft.position_age_reference;
    const double delay=*aircraft.position_seen_seconds;
    const double age=double(now-reference)/1000+delay;
    if(age>=max_age_seconds||delay*1000>reference)return {};
    const auto at=reference-Millis(std::ceil(delay*1000));
    const auto& [earlier,recent]=history;
    if(!valid_position(earlier.position)||!valid_position(recent.position)||
       earlier.at>=recent.at||recent.at>=at||at-earlier.at>90000||
       distance_km(earlier.position,recent.position)<.05||
       distance_km(recent.position,*aircraft.position)<.05)return {};
    const double older_course=sky_bearing(earlier.position,recent.position);
    const double recent_course=sky_bearing(recent.position,*aircraft.position);
    const double course=*aircraft.heading_degrees;
    if(std::abs(std::remainder(course-recent_course,360.0))>max_course_change||
       std::abs(std::remainder(older_course-course,360.0))>max_course_change||
       std::abs(std::remainder(older_course-recent_course,360.0))>max_course_change)return {};

    // Closest point on the great circle defined by the reported ground track.
    const auto position=*aircraft.position;
    const double separation=distance_km(position,observer)/earth_km;
    const double offset=(sky_bearing(position,observer)-course)*rad;
    const double along=std::atan2(std::sin(separation)*std::cos(offset),std::cos(separation));
    const double seconds=along*earth_km/(*aircraft.speed_kt*1.852/3600)-age;
    if(!std::isfinite(seconds)||seconds<=0||seconds>max_forecast_seconds)return {};
    const double lat=position.latitude*rad,lon=position.longitude*rad,track=course*rad;
    const double closest_lat=std::asin(std::clamp(std::sin(lat)*std::cos(along)+
        std::cos(lat)*std::sin(along)*std::cos(track),-1.,1.));
    const double closest_lon=lon+std::atan2(std::sin(track)*std::sin(along)*std::cos(lat),
        std::cos(along)-std::sin(lat)*std::sin(closest_lat));
    const Position closest{closest_lat/rad,std::remainder(closest_lon/rad,360.0)};
    const double distance=distance_km(observer,closest);
    return SkyFlyby{seconds,distance,distance<.05?std::nullopt:
        std::optional<unsigned>{bearing_degrees(observer,closest)%360}};
}
std::optional<double> sky_symbol_heading(std::optional<double> heading,double direction){
    if(!heading||!std::isfinite(*heading)||!std::isfinite(direction))return {};
    return std::fmod(std::fmod(*heading-direction,360.0)+360.0,360.0);
}
double sky_pan(double centre,double pixels,double fov,double width,double sensitivity){
    if(!std::isfinite(centre)||!std::isfinite(pixels)||!std::isfinite(fov)||!std::isfinite(width)||width<=0||!std::isfinite(sensitivity)||sensitivity<=0)return centre;
    return std::fmod(std::fmod(centre-pixels*fov*sensitivity/width,360.0)+360.0,360.0);
}
std::optional<SkyPosition> sky_position(Position observer,std::optional<double> elevation,const Aircraft& aircraft){
    if(!valid_position(observer)||!elevation||!std::isfinite(*elevation)||*elevation< -500||*elevation>9000||!aircraft.position||!valid_position(*aircraft.position))return {};
    const auto altitude=aircraft.geometric_altitude_ft?aircraft.geometric_altitude_ft:aircraft.altitude_ft;
    if(!altitude||!std::isfinite(*altitude)||*altitude< -2000||*altitude>100000)return {};
    constexpr double a=6378137,e2=6.69437999014e-3;
    auto ecef=[&](Position p,double h){const double lat=p.latitude*rad,lon=p.longitude*rad,n=a/std::sqrt(1-e2*std::sin(lat)*std::sin(lat));return std::array<double,3>{{(n+h)*std::cos(lat)*std::cos(lon),(n+h)*std::cos(lat)*std::sin(lon),(n*(1-e2)+h)*std::sin(lat)}};};
    const auto origin=ecef(observer,*elevation),target=ecef(*aircraft.position,*altitude*.3048);const double x=target[0]-origin[0],y=target[1]-origin[1],z=target[2]-origin[2],lat=observer.latitude*rad,lon=observer.longitude*rad;
    const double east=-std::sin(lon)*x+std::cos(lon)*y,north=-std::sin(lat)*std::cos(lon)*x-std::sin(lat)*std::sin(lon)*y+std::cos(lat)*z,up=std::cos(lat)*std::cos(lon)*x+std::cos(lat)*std::sin(lon)*y+std::sin(lat)*z;
    const double horizontal=std::hypot(east,north);if(horizontal<.001&&std::abs(up)<.001)return {};
    // Geoid separation and local pressure corrections are not available.
    // Label the angle as estimated rather than treating MSL/baro and GNSS
    // ellipsoid heights as interchangeable exact reference systems.
    const double bearing=std::fmod(sky_bearing(observer,*aircraft.position)+360,360);
    return SkyPosition{bearing,distance_km(observer,*aircraft.position),std::atan2(up,horizontal)/rad,true};
}
std::optional<std::pair<double,double>> sky_projection(const SkyPosition& point,double centre,double fov,double maximum){
    if(!std::isfinite(point.bearing)||!std::isfinite(point.elevation)||!std::isfinite(centre)||!std::isfinite(fov)||fov<=0||fov>360||!std::isfinite(maximum)||maximum<=0||maximum>90||point.elevation<0||point.elevation>maximum)return {};
    const double relative=std::remainder(point.bearing-centre,360.0);if(std::abs(relative)>fov/2)return {};
    return std::pair<double,double>{.5+relative/fov,1-point.elevation/maximum};
}
}
