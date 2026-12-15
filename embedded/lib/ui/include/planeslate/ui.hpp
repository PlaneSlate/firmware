#pragma once
#include "planeslate/live_data.hpp"
#include "planeslate/ports.hpp"
#include "planeslate/map_interaction.hpp"
#include "planeslate/radar_motion.hpp"
#include "planeslate/transfer_profile.hpp"
#include <ctime>
#include <string_view>
namespace planeslate::ui {
const char* aircraft_source_label(const Aircraft&,bool german=false,bool distinguish_receivers=false);
std::string aircraft_display_identity(const Aircraft&);
std::string airline_label(const Aircraft&,bool german=false);
struct PlusDetailState;
struct RoundDetails;
struct SkyInteraction { std::vector<std::string> candidates; unsigned offset=0; bool upcoming_flybys=false; };
constexpr std::uint16_t rgb(unsigned r,unsigned g,unsigned b) { return ((r>>3)<<11)|((g>>2)<<5)|(b>>3); }
inline constexpr auto background=rgb(8,24,27), white=rgb(232,241,232), muted=rgb(139,166,163), accent=rgb(202,244,105), grid=rgb(38,66,69);
inline constexpr auto special_gold=rgb(229,184,80);
inline bool age_warning_due(std::optional<Millis> contact,Millis now,bool sleeping=false){
    return contact&&now>=*contact&&now-*contact>=(sleeping?900000u:90000u);
}
class Canvas {
public:
    Canvas(std::uint16_t* p,unsigned size): pixels(p),size(size),width(size),height(size),round(true) {}
    Canvas(std::uint16_t* p,unsigned w,unsigned h): pixels(p),size(w),width(w),height(h),round(false) {}
    std::uint16_t* pixels; unsigned size,width,height;
    bool round;
    bool german=false,light=false;
    // Optional RGB565 background cache owned by the device UI, never an RGBA frame.
    std::uint16_t* radar_backdrop=nullptr;
    void set_theme(const Settings& settings){light=settings.display_theme=="light";}
    std::uint16_t color(std::uint16_t) const;
    void pixel_raw(int,int,std::uint16_t,unsigned alpha=15);
    void pixel_alpha_raw(int,int,std::uint16_t,unsigned alpha,bool dither=false);
    void clear(std::uint16_t);
    bool rotate(double degrees,std::uint16_t* scratch=nullptr);
    void image(int x,int y,const Image&,bool map=false,unsigned brightness=100);
    void map_image(const MapFrame&,const MapViewport&,bool soften=true,unsigned brightness=100,unsigned opacity=15,bool fixed_projection=false);
    void soften_map();
    void pixel(int,int,std::uint16_t,unsigned alpha=15);
    void pixel_alpha(int,int,std::uint16_t,unsigned alpha,bool dither=false);
    void rect(int,int,int,int,std::uint16_t);
    void line(int,int,int,int,std::uint16_t,unsigned alpha=255);
    void clipped_line(double,double,double,double,int,int,int,int,std::uint16_t,double alpha0=255,double alpha1=255);
    void circle(int,int,int,std::uint16_t,bool fill=false);
    int text_width(const std::string&,unsigned font) const;
    void text(int,int,std::string,unsigned font,std::uint16_t,int max_width,bool centered=true);
    void text_scaled(int,int,std::string,unsigned font,std::uint16_t,int max_width,unsigned percent,bool centered=true);
};
std::uint16_t trail_color(const TrailPoint&,bool altitude_colors);
void draw_predicted_radar_trail(Canvas&,const MapViewport&,const PredictedRadarTrail&,bool altitude_colors);
void draw_aircraft_trails(Canvas&,const TrailStorage*,const MapViewport&,Millis,bool altitude_colors,bool show_ground,const std::string& only_icao24={});
void draw_tracking_trail(Canvas&,const TrackingTrail*,const MapViewport&,Millis,bool altitude_colors);
void draw_plus_aircraft_trails(Canvas&,const TrailStorage*,const MapViewport&,Millis,bool altitude_colors,bool show_ground,const std::string& selected,const std::vector<PositionedAircraft>* visible=nullptr,
                              RadarQuickFilter filter=RadarQuickFilter::all,const InterestConfig* interests=nullptr);
void draw_filled_history_segment(Canvas&,int x0,int y0,int x1,int y1,int baseline,std::uint16_t ink);
std::optional<ports::TouchSample> orient_touch(std::optional<ports::TouchSample>,unsigned size,double degrees);
struct TouchAction { Gesture gesture; int x,y; };
enum class FirmwarePopupAction { none, previous, next, install, later };
FirmwarePopupAction firmware_popup_hit(unsigned width,unsigned height,const TouchAction&);
unsigned render_firmware_popup(Canvas&,const std::string& version,const std::string& notes,unsigned page,bool busy);
void draw_radar_runways(Canvas&,const MapViewport&);
bool round_radar_filter_tap(Navigation&,unsigned size,int x,int y);
void select_radar_marker(Navigation&,const Settings&,const LiveSnapshot&,Millis,int x,int y,unsigned size,const RadarMotion* =nullptr);
// Render the tapped identity immediately, before worker-owned SD work finishes.
void prepare_aircraft_details(LiveSnapshot&,const std::string& selected,bool fallback=false);
class Gestures {
public:
    std::optional<TouchAction> sample(std::optional<ports::TouchSample>,Millis,unsigned display_size,int vertical_swipe_distance=0);
    bool touching() const { return active_; }
    void cancel() { active_=false; emitted_=false; }
private:
    bool active_=false,emitted_=false;
    int x_=0,y_=0,last_x_=0,last_y_=0,max_move_=0;
    Millis down_=0,last_=0;
};
struct SpecialViewState {
    std::string aircraft_id,tooltip;
    unsigned page=0,text_offset=0;
    bool full_text=false;
    void reset(const std::string& id){if(aircraft_id!=id){*this={};aircraft_id=id;}}
};
struct ClockAnimation {
    std::string options,previous,current;
    std::int64_t minute=-1,second=-1,observed_second=-1;
    Millis started=0,last_tick=0;
    unsigned phase=100;
    unsigned travel=100,painted_travel=100;
    bool active=false,painted=false;
    std::uint16_t* buffer=nullptr;
    std::string painted_date,painted_digits,painted_options;
    unsigned painted_phase=100;
};
bool update_clock_animation(ClockAnimation&,const Settings&,const std::optional<std::tm>&,bool active,Millis,unsigned width);
bool special_view_touch(SpecialViewState&,const Aircraft&,Gesture,int x,int y,unsigned display_size=800);
struct View {
    const Settings& settings;
    const Navigation& navigation;
    const LiveSnapshot& live;
    Millis now;
    bool setup=false;
    std::string notice;
    const std::string* flight_entry=nullptr;
    unsigned candidate_index=0;
    bool setup_connected=false, setup_ap=true, location_setup=false;
    std::string setup_target="http://192.168.4.1/";
    const MapExploration* exploration=nullptr;
    const Aircraft* special_details=nullptr;
    unsigned special_detail_page=0;
    const SpecialViewState* special_view=nullptr;
    const RouteOverviewSnapshot* route_details=nullptr;
    std::optional<std::tm> clock_time=std::nullopt;
    const Airport* airport_details=nullptr;
    std::string airport_runway={};
    unsigned airport_page=0;
    unsigned airport_traffic_offset=0;
    std::string airport_selected_icao24={};
    bool airport_mode_overview=false,airport_board_arrivals=true;
    bool tracking_near=false;
    double sky_center=-1;
    const PlusDetailState* detail=nullptr;
    const RoundDetails* round_details=nullptr;
    ClockAnimation* clock_animation=nullptr;
    std::time_t utc=0;
    const Airport* weather_airport=nullptr;
    SkyInteraction* sky_interaction=nullptr;
    bool mini_mode_picker=false;
    bool plus_mode_picker=false;
    const RadarMotion* radar_motion=nullptr;
    unsigned today_highlight_index=0;
};
void update_radar_motion(RadarMotion&,const View&,unsigned width);
void aircraft_fallback_symbol(Canvas&,const Aircraft&,int x,int y,unsigned radius,std::uint16_t color=muted);
void airport_symbol(Canvas&,int x,int y,unsigned diameter,AirportType,bool filled);
void draw_airports(Canvas&,const Settings&,const LiveSnapshot&,const MapFrame*,Radius);
const Airport* airport_hit(unsigned,const Settings&,const LiveSnapshot&,int x,int y,const MapFrame* =nullptr);
unsigned airport_pages(const Airport&,unsigned size=800,bool german=false);
bool airport_back_hit(unsigned,int,int);
void render_airport(Canvas&,const Settings&,const Airport&,unsigned page,const Image* logo=nullptr);
void render_plus_airport_overview(Canvas&,const View&);
void render_plus_airport_movements(Canvas&,const View&);
void render_mini_airport_movements(Canvas&,const View&);
void render_plus_airport_navigation(Canvas&,const View&);
int plus_airport_rotation_hit(const Settings&,int x,int y);
bool render_qr(Canvas&,int center_x,int y,int scale,const std::string&);
void render_airport_map(Canvas&,const View&);
struct AirportMapScene {
    const Airport* airport;
    const AirportMap* chart;
    const MapFrame* basemap;
    const AirportTraffic* traffic;
    Mode mode;
    Millis now;
    std::string_view selected_icao24;
};
inline AirportMapScene airport_map_scene(const View& v){
    return {v.airport_details,v.live.airport_map.get(),v.live.airport_basemap.get(),v.live.airport_traffic.get(),
        v.navigation.mode,v.now,v.airport_selected_icao24};
}
std::vector<const AirportAircraft*> airport_map_traffic(const AirportMapScene&);
inline auto airport_map_traffic(const View& v){return airport_map_traffic(airport_map_scene(v));}
inline constexpr unsigned airport_traffic_page_size=6;
inline constexpr int airport_traffic_top=308,airport_traffic_row_height=44;
const AirportAircraft* airport_map_selection(const std::vector<const AirportAircraft*>&,const std::string&,bool fallback=true);
const AirportAircraft* airport_map_row_hit(const std::vector<const AirportAircraft*>&,unsigned offset,int x,int y);
std::string airport_map_aircraft_hit(const AirportMapScene&,int x,int y,unsigned screen_width=1280);
inline std::string airport_map_aircraft_hit(const View& v,int x,int y,unsigned screen_width=1280){
    return airport_map_aircraft_hit(airport_map_scene(v),x,y,screen_width);
}
bool mini_airport_card_hit(int x,int y);
bool mini_airport_card_close_hit(int x,int y);
void render_plus_airport_logo(Canvas&,const View&,int right);
std::string airport_map_runway_hit(const AirportMapScene&,unsigned width,unsigned height,int x,int y);
inline std::string airport_map_runway_hit(const View& v,unsigned width,unsigned height,int x,int y){
    return airport_map_runway_hit(airport_map_scene(v),width,height,x,y);
}
bool route_link_hit(const View&,unsigned size,int x,int y);
bool route_back_hit(unsigned size,int x,int y);
bool route_track_hit(unsigned size,const Aircraft&,int x,int y,bool detail=false);
bool draw_detail_route_track_button(Canvas&,const Aircraft&);
unsigned tracking_page_count(const TrackingSnapshot&);
void render_tracking_page_dots(Canvas&,const TrackingSnapshot&,unsigned selected);
int tracking_tab_hit(unsigned width,int x,int y);
int tracking_map_mode_hit(unsigned width,int x,int y);
bool tracking_navigation(Navigation&,const TrackingSnapshot&,unsigned width,Gesture,int x,int y,Millis);
void configure_tracking_navigation(Navigation&,const Settings&,const TrackingSnapshot&);
unsigned special_detail_pages(const Aircraft&);
void render_transfer(Canvas&,const TransferProgress&,bool usb=true);
void render(Canvas&,const View&);
void render_sky_mini(Canvas&,const View&);
std::string sky_aircraft_hit(const View&,unsigned size,int x,int y);
std::string sky_tap(const View&,unsigned size,int x,int y,SkyInteraction&);
bool sky_flybys_toggle_hit(int x,int y,bool open);
bool sky_reset_hit(unsigned size,int x,int y);
bool sky_pan_hit(unsigned size,int x,int y);
void render_clock(Canvas&,const Settings&,const std::optional<std::tm>&,bool permanent,Mode mode=Mode::local,ClockAnimation* animation=nullptr);
void weather_icon(Canvas&,int x,int y,int radius,std::optional<unsigned> code,bool day);
struct ScreenPages {
    std::array<unsigned,8> pages{};unsigned count=0;
    unsigned size()const{return count;}
    unsigned operator[](unsigned i)const{return pages[i];}
};
ScreenPages selected_screen_pages(const Settings&,Mode,unsigned width,bool clock_visible=false);
void render_page_dots(Canvas&,const Settings&,Mode,unsigned page,bool clock_visible=false,int y=-1);
bool update_clock_contact(bool armed,const std::optional<ports::TouchSample>&,bool first_contact,bool allowed);
bool swipe_clock(Navigation&,Gesture,Millis,const std::vector<PositionedAircraft>&);
const char* clock_weekday_name(int weekday,bool german);
bool page_dots_hit(unsigned size,int x,int y);
bool look_outside_active(const Settings&,const LiveSnapshot&,Millis);
bool look_outside_hit(const Settings&,const LiveSnapshot&,Millis,int x,int y);
// Same geometry drives drawing and hit testing.
std::string radar_hit(unsigned size,Radius,const std::vector<PositionedAircraft>&,int,int,const MapFrame* map=nullptr,
                      RadarQuickFilter filter=RadarQuickFilter::all,const InterestConfig* interests=nullptr,
                      const RadarMotion* motion=nullptr,std::optional<Position> observer={});
int menu_hit(unsigned size,int x,int y);
int mini_mode_hit(int x,int y);
// A-Z/0-9, backspace (<), submit (>), cancel (!). Zero means outside a key.
char keyboard_hit(unsigned size,int x,int y);
} // namespace planeslate::ui
