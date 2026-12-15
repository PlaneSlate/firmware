#include "planeslate/ui.hpp"
#include <algorithm>
#include <cmath>

namespace planeslate::ui {
namespace {
struct Runway {
    std::int32_t south_lat,south_lon,north_lat,north_lon;
    std::int16_t south_elevation,north_elevation;
    int midpoint_lat_twice()const{return south_lat+north_lat;}
};
constexpr Runway runways[]={
#include "radar_runway_data.inc"
};
constexpr double degrees=1e-6,radians=0.017453292519943295;
auto runway_begin(double south){
    return std::lower_bound(std::begin(runways),std::end(runways),south*2/degrees,
        [](const Runway& runway,double limit){return runway.midpoint_lat_twice()<limit;});
}
}
std::optional<Millis> landing_prediction_limit(Position fix,double heading,double speed,double altitude,double climb){
    if(!valid_position(fix)||!std::isfinite(heading)||!std::isfinite(altitude)||
       !std::isfinite(climb)||climb>-180||!(speed>=35&&speed<=210))return {};
    const double longitude_scale=111.195*std::cos(fix.latitude*radians);
    const double east=std::sin(heading*radians),north=std::cos(heading*radians);
    const double speed_km_s=speed*1.852/3600.;
    auto local=[&](int lat,int lon){
        return std::pair{std::remainder(lon*degrees-fix.longitude,360.)*longitude_scale,
            (lat*degrees-fix.latitude)*111.195};
    };
    std::optional<Millis> result;
    for(auto r=runway_begin(fix.latitude-.09);r!=std::end(runways)&&r->midpoint_lat_twice()<=(fix.latitude+.09)*2/degrees;++r){
        const auto [a_x,a_y]=local(r->south_lat,r->south_lon);
        const auto [b_x,b_y]=local(r->north_lat,r->north_lon);
        if((std::abs(a_x)>8&&std::abs(b_x)>8)||(std::abs(a_y)>8&&std::abs(b_y)>8))continue;
        const double length=std::hypot(b_x-a_x,b_y-a_y);
        if(length<.25||length>8.)continue;
        const double x=(b_x-a_x)/length,y=(b_y-a_y)/length,alignment=east*x+north*y;
        if(std::abs(alignment)<.978)continue; // Within 12 degrees of the runway heading.
        const bool forward=alignment>0;
        const int height=forward?r->south_elevation:r->north_elevation;
        const double agl=altitude-height;
        if(height==-32768||agl< -120||agl>1500)continue;
        const double threshold_x=forward?a_x:b_x,threshold_y=forward?a_y:b_y;
        const double s=forward?1.:-1.;
        const double along=(threshold_x*x+threshold_y*y)*s;
        if(along>5.||along< -length-.1)continue;
        const double distance=std::max(0.,along/std::abs(alignment));
        const double cross=(threshold_x-distance*east)*y-(threshold_y-distance*north)*x;
        const double seconds=distance/speed_km_s;
        const double arrival_agl=agl+seconds*climb/60.;
        if(std::abs(cross)>.16||arrival_agl>325||arrival_agl< -400)continue;
        const auto limit=static_cast<Millis>(seconds*1000.);
        if(!result||limit<*result)result=limit;
    }
    return result;
}
void draw_radar_runways(Canvas& canvas,const MapViewport& view){
#if !defined(PLANESLATE_MICRO)
    if(!view.width||!view.height||view.source_width<=0||view.source_height<=0)return;
    const auto west=map_position_at(view,0,view.height/2.0);
    const auto east=map_position_at(view,view.width,view.height/2.0);
    if(distance_km(west,east)>20.1)return;

    constexpr double latitude_margin=0.10;
    const auto north=map_position_at(view,view.width/2.0,0).latitude+latitude_margin;
    const auto south=map_position_at(view,view.width/2.0,view.height).latitude-latitude_margin;
    const auto begin=runway_begin(south);
    const double half_world_pixels=std::ldexp(128.0,view.zoom)*view.width/view.source_width;
    const auto ink=canvas.light?rgb(20,76,84):rgb(153,216,212);
    const int top=canvas.round?0:62,bottom=canvas.round?int(view.height):int(view.height)-42;
    for(auto runway=begin;runway!=std::end(runways)&&runway->midpoint_lat_twice()<=north*2/degrees;++runway){
        const auto a=view.project({runway->south_lat*degrees,runway->south_lon*degrees});
        const auto b=view.project({runway->north_lat*degrees,runway->north_lon*degrees});
        const double dx=b.first-a.first,dy=b.second-a.second,length=std::hypot(dx,dy);
        if(length<4||std::abs(dx)>half_world_pixels)continue;
        const bool vertical=std::abs(dx)<std::abs(dy);
        for(int offset=-1;offset<=1;++offset){
            const int x=vertical?offset:0,y=vertical?0:offset;
            const unsigned opacity=offset==0?170:120;
            canvas.clipped_line(a.first+x,a.second-top+y,b.first+x,b.second-top+y,
                0,top,view.width,bottom-top,ink,opacity,opacity);
        }
    }
#else
    (void)canvas;
    (void)view;
#endif
}
} // namespace planeslate::ui
