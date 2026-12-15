#pragma once
#include "planeslate/plus_ui.hpp"
namespace planeslate::ui {
enum class RoundStatistics {none,nearby,mix,daily,overview,timeline,coverage};
struct RoundDetails {
    PlusDetailState aircraft;
    StatisticsBrowser browser;
    RoundStatistics statistics=RoundStatistics::none;
    RoundStatistics statistics_parent=RoundStatistics::none;
    std::optional<Airport> destination;
    unsigned hour=0,display_size=360;
    std::string period="today",history_mode="aircraft";
    bool history_today=true;
    bool aircraft_overview=false,detail_from_overview=false;
    bool description_open=false;
    unsigned description_offset=0;
    std::vector<std::string> description_lines;
    bool active()const{return aircraft.active()||statistics!=RoundStatistics::none||destination.has_value();}
    void refresh(const LiveSnapshot&);
    // Consumes navigation inside one detail view; true also for back/invalid taps.
    bool touch(Settings&,Navigation&,const LiveSnapshot&,Millis,Gesture,int x,int y,unsigned size);
    void open_statistics(RoundStatistics,const LiveSnapshot&,unsigned tab=0);
    StatisticsRequest request()const{return browser.request();}
    bool timeline_visible()const{return statistics==RoundStatistics::timeline||statistics==RoundStatistics::overview||statistics==RoundStatistics::coverage;}
};
DetailKind round_aircraft_hit(const View&,unsigned size,int x,int y,unsigned& tab);
bool round_statistics_hit(RoundDetails&,Navigation&,const LiveSnapshot&,unsigned size,int x,int y);
const MapFrame* mini_proximity_map(const View&,const PlusDetailState&);
void render_round_details(Canvas&,const View&,const RoundDetails&);
void draw_round_map_backdrop(Canvas&,const Settings&,const MapFrame*,bool route);
void draw_mini_route_path(Canvas&,const ObservedRoutePath&,const MapViewport&);
struct RoundRouteValues {std::optional<double> total_km;std::optional<PlusRouteEstimate> estimate;};
RoundRouteValues round_route_values(const RouteOverviewSnapshot&,const PlusDetailState&,Millis);
void render_round_weather(Canvas&,const View&);
}
