#pragma once
#include "planeslate/offline_map.hpp"
#include "planeslate/ports.hpp"
namespace planeslate {
unsigned discrete_map_radius(double);
Position map_position_at(const MapViewport&,double x,double y);
class MapExploration {
public:
    void configure(Position home,Radius radius,unsigned timeout_seconds,Millis now);
    void home(Millis now);
    void pan(double dx,double dy,unsigned size,Millis now);
    void pinch(double scale,Millis now);
    void auto_fit(const std::vector<PositionedAircraft>&,Millis now);
    bool tick(Millis now);
    void activity(Millis now){last_=now;}
    Position center()const{return center_;}
    Radius radius()const{return radius_;}
    bool exploring()const{return exploring_;}
    bool show_home(Millis now)const{return exploring_&&now>=last_&&now-last_>=timeout_/2;}
    MapViewport viewport(unsigned size)const{return map_viewport(center_,size,size,2*static_cast<unsigned>(radius_));}
private:
    Position home_{},center_{};
    Radius default_=Radius::normal,radius_=Radius::normal;
    Millis last_=0,timeout_=10000;
    bool configured_=false,exploring_=false;
    double desired_radius_=25;
};
enum class MapGestureKind { tap,double_tap,long_press,drag,pinch,left,right,up,down };
struct MapGesture { MapGestureKind kind;int x=0,y=0;double dx=0,dy=0,scale=1; };
class MapGestures {
public:
    std::optional<MapGesture> sample(std::optional<ports::TouchSample>,Millis,unsigned size,bool navigation_only=false);
    void cancel(){active_=dragged_=pinched_=long_=pending_=false;}
    bool touching()const{return active_;}
    bool pending_tap()const{return pending_;}
private:
    bool active_=false,dragged_=false,pinched_=false,long_=false,pending_=false;
    int x_=0,y_=0,last_x_=0,last_y_=0,tap_x_=0,tap_y_=0;
    Millis down_=0,tap_at_=0,last_sample_=0;
    double separation_=0;
};
} // namespace planeslate
