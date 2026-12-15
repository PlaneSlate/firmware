#pragma once
#include "planeslate/images.hpp"
#include "planeslate/airport_catalog.hpp"
namespace planeslate {
struct AirportMap {
    std::string icao,style,variant,source;
    unsigned version=0,width=0,height=0;
    double min_x=0,min_y=0,max_x=0,max_y=0;
    bool overlay=false;
    std::shared_ptr<const Image> image;
    struct Runway {std::string ref;std::vector<std::pair<double,double>> points;};
    std::vector<Runway> runways;
    std::optional<std::pair<double,double>> project(Position,bool clip=true)const;
};
enum class AirportMotion { unknown, airborne, ground, stopped, taxiing, taking_off, landing };
struct AirportAircraft {
    Aircraft aircraft;
    Millis position_at=0, transition_at=0;
    AirportMotion motion=AirportMotion::unknown;
    std::string runway;
};
inline constexpr Millis airport_movement_position_age=35000;
inline bool airport_position_within(const AirportAircraft& a,Millis now,Millis max_age){
    return a.position_at&&(now<a.position_at||now-a.position_at<=max_age);
}
inline constexpr unsigned airport_board_rows=7;
struct AirportMovement {
    std::string icao24,flight,other_airport,runway;
    std::time_t utc=0;
    bool arrival=false;
    std::string callsign,other_airport_name;
    bool route_checked=false;
    std::shared_ptr<const Aircraft> aircraft{};
    std::shared_ptr<const Image> livery{};
    bool artwork_checked=false;
};
bool fill_airport_movement_route(AirportMovement&,const Route&,const Airport&);
struct AirportTraffic {
    std::string airport_id;
    Millis updated=0;
    std::vector<AirportAircraft> aircraft;
    bool extend_external_display=false;
    bool shows(const AirportAircraft& a,Millis now)const{
        const bool external=extend_external_display&&a.aircraft.position_source==AircraftSource::external;
        return airport_position_within(a,now,external?60000:airport_movement_position_age);
    }
};
AirportAircraft airport_aircraft(const Aircraft&,const AirportAircraft*,const AirportMap*,Millis now,bool sparse_samples=false);
std::shared_ptr<const AirportMap> airport_runway_geometry(const Airport&);
// SD/data task only. No network transport exists in this loader.
class AirportMapCache {
public:
    explicit AirportMapCache(Files& files):files_(files){}
    std::shared_ptr<const AirportMap> get(const Airport&,bool plus,bool dark,const std::function<bool()>& current);
    const std::string& error()const{return error_;}
private:
    Files& files_;
    std::string key_,error_;
    std::shared_ptr<const AirportMap> cached_;
};
}
