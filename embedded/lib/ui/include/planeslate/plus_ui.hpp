#pragma once
#include "planeslate/ui.hpp"
namespace planeslate::ui {
struct PlusControls;
// Plus uses the existing settings actions with landscape-specific touch areas.
int plus_settings_hit(int x,int y);
bool plus_settings_update(unsigned action,Settings&);
void render_plus_settings(Canvas&,const View&);
int plus_mode_hit(int x,int y);
int plus_screen_menu_hit(const View&,int x,int y);
void render_plus_screen_menu(Canvas&,const View&,const PlusControls&);
inline constexpr int plus_screen_menu_settings=8,plus_screen_menu_hold=9;
void render_planeslate_logo(Canvas&,int center,int y,int width);
int plus_airline_left(const Aircraft&);
bool plus_airline_hit(const View&,int x,int y);
struct PlusAirlineTarget {
    Aircraft aircraft;
    int left,top,right,bottom;
    bool contains(int x,int y) const {return x>=left&&x<right&&y>=top&&y<bottom;}
};
const Aircraft* plus_visible_aircraft(const View&);
inline bool plus_menu_hit(int x,int y){return x>=1175&&x<1233&&y>=8&&y<56;}
enum class PlusAirportHeader { none, settings, info };
inline PlusAirportHeader plus_airport_header_hit(unsigned page,int x,int y){
    if(!page||y<0||y>=61)return PlusAirportHeader::none;
    if(x>=1175&&x<1234)return PlusAirportHeader::settings;
    if(page==1&&x>=1082&&x<1142)return PlusAirportHeader::info;
    return PlusAirportHeader::none;
}
inline constexpr int airport_board_tabs_x=24,airport_board_tabs_y=76;
inline constexpr int airport_board_tab_width=170,airport_board_tab_height=46,airport_board_tab_gap=12;
inline int plus_airport_board_tab_hit(unsigned page,int x,int y){
    if(page!=2||x<airport_board_tabs_x||y<airport_board_tabs_y||y>=airport_board_tabs_y+airport_board_tab_height)return -1;
    const int offset=x-airport_board_tabs_x;
    if(offset<airport_board_tab_width)return 0;
    if(offset>=airport_board_tab_width+airport_board_tab_gap&&offset<2*airport_board_tab_width+airport_board_tab_gap)return 1;
    return -1;
}
bool plus_cycle_aircraft(Navigation&,LiveSnapshot&,Gesture,Millis,std::optional<PositionedAircraft>* pinned=nullptr);
enum class DetailKind : unsigned {none,livery,type,airline,history,proximity,identification,squawks,qr,sources,route,description,alliance=alliance_detail_kind};
struct AllianceButton {
    int x,y,w,h;
    bool contains(int px,int py) const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
inline constexpr AllianceButton mini_alliance_badge{265,291,270,50};
inline constexpr AllianceButton plus_alliance_badge{475,111,218,70};
inline constexpr AllianceButton plus_overview_alliance_badge{952,67,295,48};
struct PlusDetailState {
    DetailKind kind=DetailKind::none,parent=DetailKind::none;
    Aircraft aircraft;
    std::optional<Millis> contact;
    std::shared_ptr<const Image> image,neutral,logo;
    std::shared_ptr<const DetailCatalog> catalog;
    std::shared_ptr<const MapFrame> map;
    AirlineDaySummary airline_day;
    std::string url,source_text,provider;
    unsigned tab=0,offset=0;
    std::shared_ptr<const AirlineAlliance> alliance;
    std::shared_ptr<PlusDetailState> alliance_parent;
    DetailKind alliance_return=DetailKind::none;
    unsigned alliance_offset=0,alliance_text_offset=0;
    bool alliance_members=false;
    std::string alliance_url;
    bool active()const{return kind!=DetailKind::none;}
    void open(DetailKind,const Aircraft&,const LiveSnapshot&,const Settings&,unsigned start_tab=0);
    void refresh(const LiveSnapshot&);
    bool back();
    bool open_alliance(const LiveSnapshot&,DetailKind previous);
};
const AirlineAlliance* displayed_alliance(const LiveSnapshot&,const Aircraft&);
bool alliance_detail_touch(PlusDetailState&,const Settings&,Gesture,int x,int y,bool mini);
void draw_alliance_badge(Canvas&,AllianceButton,const AirlineAlliance&);
void render_alliance_detail(Canvas&,const View&,const PlusDetailState&);
DetailKind plus_detail_hit(const View&,int x,int y,unsigned& tab);
bool detail_watchlisted(const Settings&,const Aircraft&,bool airline);
bool detail_add_watchlist(Settings&,const Aircraft&,bool airline);
bool detail_toggle_watchlist(Settings&,const Aircraft&,bool airline);
// Executes only local detail actions. Settings persistence remains with the caller.
bool plus_detail_touch(PlusDetailState&,Settings&,Gesture,int x,int y,const LiveSnapshot* live=nullptr);
bool plus_detail_reading_touch(PlusDetailState&,const Settings&,Gesture,int x,int y);
void render_detail_qr(Canvas&,const std::string&,int x,int y,int extent);
// Logical 1280x720 landscape; portrait scanout is confined to the board adapter.
enum class StatisticsScreen : unsigned {none,nearby,groups,daily,timeline,overview};
struct StatisticsBrowser {
    StatisticsScreen screen=StatisticsScreen::none,return_screen=StatisticsScreen::none;
    NearbySort sort=NearbySort::distance,main_sort=NearbySort::distance;
    unsigned tab=0,group_tab=0,filter_kind=0;
    std::string filter,filter_label,day;
    std::array<unsigned,3> daily_scroll{{0,0,0}};
    std::array<unsigned,2> group_scroll{{0,0}};
    unsigned nearby_scroll=0,visible_rows=5;
    bool main=false;
    StatisticsRows rows;
    unsigned offset()const;
    void scroll(int delta);
    void refresh(const LiveSnapshot&);
    void open(StatisticsScreen,const LiveSnapshot&,unsigned initial=0,bool main_entry=false);
    void back(const LiveSnapshot&);
    StatisticsRequest request()const;
private:
    TodayRanks daily_source_;
    unsigned daily_tab_=3;
};
void render_statistics_browser(Canvas&,const View&,const StatisticsBrowser&);
int statistics_card_hit(int x,int y,bool empty=false);
bool statistics_live_current(const LiveSnapshot&,Millis);
const PositionedAircraft* statistics_aircraft(const LiveSnapshot&,unsigned card);
struct PlusStatisticsBox {int x,y,w,h;};
inline constexpr std::array<PlusStatisticsBox,10> plus_statistics_boxes{{
    {28,152,340,156},{380,152,336,156},{28,318,340,138},
    {380,318,336,138},{28,468,340,142},{380,468,336,142},
    {740,138,516,102},{740,250,516,110},{740,370,516,114},{740,494,516,116}
}};
inline constexpr std::array<PlusStatisticsBox,3> plus_statistics_empty_boxes{{
    {28,152,220,125},{258,152,220,125},{488,152,228,125}
}};
// Bounded, observed local counts; never invent a trend before two fresh samples.
struct PlusStatisticsTrend {
    struct Sample {Millis at;std::array<std::size_t,4> counts;};
    std::array<Sample,60> samples{};
    unsigned count=0;
    std::optional<Position> location;
    unsigned radius=0;
    std::string day;
    void observe(const LiveSnapshot&,const Settings&,Millis);
};
struct PlusControls {
    mutable PlusStatisticsTrend statistics_trend;
    bool held=false,menu=false,range_menu=false,weather_location_details=false;
    Millis menu_until=0,clock_until=0;
    bool clock_active=false,clock_visible=true;
    void clock_activity(Millis now){clock_visible=true;clock_until=now+10000;}
    bool clock_tick(bool active,Millis now){bool changed=false;if(active&&!clock_active){clock_activity(now);changed=true;}clock_active=active;if(active&&clock_visible&&now>=clock_until){clock_visible=false;changed=true;}return changed;}
    StatisticsBrowser browser;
    std::string timeline_period,timeline_mode;
    double sky_centre=-1;
    unsigned sky_default=999;
    void reveal(Millis now){menu=true;menu_until=now+6000;}
    bool tick(Millis now){if(menu&&now>=menu_until){menu=false;return true;}return false;}
};
struct PlusRouteEstimate {double remaining_km,progress;unsigned percent;};
std::optional<PlusRouteEstimate> plus_route_estimate(const RouteOverviewSnapshot&,Millis);
void invalidate_plus_map_cache();
MapViewport plus_viewport(const MapFrame&);
std::string plus_radar_hit(const View&,int x,int y);
// With map_cache=true the exclusive auxiliary buffer holds 1280*720 pixels.
void render_plus(Canvas&,const View&,const PlusControls&,std::uint16_t* auxiliary,bool map_cache=false,
                 std::optional<PlusAirlineTarget>* airline_target=nullptr);
int plus_radar_control_hit(const View&,const PlusControls&,int x,int y);
const Airport* plus_airport_hit(const View&,int x,int y);
// Ancillary screens reuse the existing 800px setup/keyboard/menu renderer,
// fitted to a centered 720px square. Drawing and hit testing use inverse maps.
inline std::pair<int,int> plus_auxiliary_point(int x,int y){return {(x-280)*800/720,y*800/720};}
inline ports::TouchSample plus_orient_touch(ports::TouchSample sample,unsigned degrees){
    if(degrees==180){sample.x=1279-sample.x;sample.y=719-sample.y;sample.x2=1279-sample.x2;sample.y2=719-sample.y2;}
    return sample;
}
}
