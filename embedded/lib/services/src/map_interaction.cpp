#include "planeslate/map_interaction.hpp"
#include <algorithm>
#include <cmath>
namespace planeslate {
unsigned discrete_map_radius(double desired){
    if(!std::isfinite(desired)||desired<=1)return 1;
    unsigned best=map_radius_steps.front();double error=1e9;
    for(auto radius:map_radius_steps){auto e=std::abs(std::log(desired/radius));if(e<error){best=radius;error=e;}}
    return best;
}
Position map_position_at(const MapViewport& v,double x,double y){
    const double world=256.0*std::pow(2.0,v.zoom),pi=3.141592653589793;
    double longitude=(v.left+x*v.source_width/v.width)/world*360-180;
    longitude=std::fmod(longitude+540,360)-180;
    const double py=std::clamp(v.top+y*v.source_height/v.height,0.0,world);
    return {std::atan(std::sinh(pi*(1-2*py/world)))*180/pi,longitude};
}
void MapExploration::configure(Position home,Radius radius,unsigned seconds,Millis now){
    timeout_=std::clamp(seconds,3u,120u)*1000;
    if(!configured_||home.latitude!=home_.latitude||home.longitude!=home_.longitude||radius!=default_){home_=home;default_=radius;configured_=true;this->home(now);}
}
void MapExploration::home(Millis now){center_=home_;radius_=default_;desired_radius_=static_cast<unsigned>(radius_);last_=now;exploring_=false;}
void MapExploration::pan(double dx,double dy,unsigned size,Millis now){
    if(!configured_||!size||!std::isfinite(dx)||!std::isfinite(dy))return;
    center_=map_position_at(viewport(size),size/2.0-dx,size/2.0-dy);exploring_=true;last_=now;
}
void MapExploration::pinch(double scale,Millis now){
    if(!configured_||!std::isfinite(scale)||scale<=0)return;
    desired_radius_=std::clamp(desired_radius_/scale,1.0,100.0);
    const auto next=static_cast<Radius>(discrete_map_radius(desired_radius_));
    if(next!=radius_){radius_=next;exploring_=true;}last_=now;
}
void MapExploration::auto_fit(const std::vector<PositionedAircraft>& population,Millis now){
    center_=home_;double furthest=0;
    for(const auto& a:population)if(a.aircraft.position&&valid_position(*a.aircraft.position))furthest=std::max(furthest,distance_km(home_,*a.aircraft.position));
    unsigned radius=100;for(auto r:map_radius_steps)if(r>=furthest*1.1){radius=r;break;}
    radius_=static_cast<Radius>(radius);desired_radius_=radius;exploring_=true;last_=now;
}
bool MapExploration::tick(Millis now){if(exploring_&&now>=last_&&now-last_>=timeout_){home(now);return true;}return false;}
std::optional<MapGesture> MapGestures::sample(std::optional<ports::TouchSample> s,Millis now,unsigned size,bool navigation_only){
    // A valid sample after a slow Radar frame continues navigation just as it
    // does on the other screens. Missing samples still cancel a lost contact.
    if(active_&&now>=last_sample_&&now-last_sample_>(s?1000:250)){cancel();return {};}
    if(pending_&&!active_&&now>=tap_at_&&now-tap_at_>300){pending_=false;return MapGesture{MapGestureKind::tap,tap_x_,tap_y_};}
    if(!s)return {};
    last_sample_=now;
    if(s->x<0||s->y<0||s->contacts>2||(s->pressed&&(s->x>=int(size)||s->y>=int(size)||
       (s->contacts==2&&(s->x2<0||s->y2<0||s->x2>=int(size)||s->y2>=int(size)))))){cancel();return {};}
    if(s->pressed){
        if(!active_){active_=true;dragged_=pinched_=long_=false;down_=now;x_=last_x_=s->x;y_=last_y_=s->y;separation_=0;}
        if(s->contacts==2){
            const double separation=std::hypot(s->x2-s->x,s->y2-s->y);
            pending_=false;pinched_=true;
            if(navigation_only||separation<20)return {};
            if(!separation_){separation_=separation;return {};}
            const double scale=separation/separation_;
            if(std::abs(std::log(scale))>=0.18){separation_=separation;return MapGesture{MapGestureKind::pinch,s->x,s->y,0,0,scale};}
            return {};
        }
        if(pinched_||long_)return {};
        if(std::hypot(s->x-x_,s->y-y_)>8||dragged_){
            dragged_=true;pending_=false;auto event=MapGesture{MapGestureKind::drag,s->x,s->y,double(s->x-last_x_),double(s->y-last_y_)};
            last_x_=s->x;last_y_=s->y;return navigation_only?std::optional<MapGesture>{}:event;
        }
        if(now>=down_&&now-down_>=650){long_=true;pending_=false;return MapGesture{MapGestureKind::long_press,s->x,s->y};}
        return {};
    }
    if(!active_)return {};
    active_=false;
    if(pinched_||long_)return {};
    if(dragged_){
        if(navigation_only){
            const int dx=last_x_-x_,dy=last_y_-y_;
            if(std::max(std::abs(dx),std::abs(dy))>=int(size/10))
                return MapGesture{std::abs(dx)>std::abs(dy)?(dx<0?MapGestureKind::left:MapGestureKind::right):(dy<0?MapGestureKind::up:MapGestureKind::down),last_x_,last_y_};
        }
        return {};
    }
    if(pending_&&now>=tap_at_&&now-tap_at_<=300&&std::hypot(x_-tap_x_,y_-tap_y_)<=35){pending_=false;return MapGesture{MapGestureKind::double_tap,x_,y_};}
    pending_=true;tap_at_=now;tap_x_=x_;tap_y_=y_;return {};
}
} // namespace planeslate
