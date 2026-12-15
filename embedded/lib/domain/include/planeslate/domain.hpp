#pragma once

#include <array>
#include <cstdint>
#include <ctime>
#include <optional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace planeslate {
using Millis = std::uint64_t;
constexpr std::size_t max_aircraft = 256;

enum class Layout { compact, large };
struct Product {
    const char* id;
    const char* name;
    unsigned width;
    unsigned height;
    Layout layout;
};
inline constexpr Product micro{"micro_360", "PlaneSlate Micro", 360, 360, Layout::compact};
// The 2.8C board scales the shared compact canvas at scanout.
inline constexpr Product micro_480{"micro_480", "PlaneSlate Micro", micro.width, micro.height, micro.layout};
inline constexpr Product micro_466{"micro_466", "PlaneSlate Micro", micro.width, micro.height, micro.layout};
inline constexpr Product micro_240{"micro_240", "PlaneSlate Micro", micro.width, micro.height, micro.layout};
inline constexpr Product mini{"mini_800", "PlaneSlate Mini", 800, 800, Layout::large};
inline constexpr Product plus{"plus_1280", "PlaneSlate Plus", 1280, 720, Layout::large};
// Plus deliberately reuses the large artwork/catalog package. Firmware identity
// stays plus_1280; a Mini executable must never be accepted on Plus.
inline std::string content_product_id(const std::string& id){return id==plus.id?mini.id:(id==micro_480.id||id==micro_466.id||id==micro_240.id)?micro.id:id;}

struct AirlineMapping { const char* icao; const char* iata; const char* name; const char* artwork; const char* radar_symbol=""; };
struct TypeMapping { const char* icao; const char* display; const char* artwork; const char* radar_symbol=""; };
struct MappingView {
    const AirlineMapping* airlines;
    std::size_t airline_count;
    const TypeMapping* types;
    std::size_t type_count;
};
const AirlineMapping* airline_mapping(const MappingView&, const std::string& icao);
const TypeMapping* type_mapping(const MappingView&, const std::string& icao);
std::string normalize_flight_number(const std::string& input);
std::vector<std::string> callsign_candidates(const std::string& input, const MappingView&);

struct Position { double latitude = 0; double longitude = 0; };
bool valid_position(Position);
double distance_km(Position from, Position to);
unsigned bearing_degrees(Position from, Position to);

enum class ServiceRole { unknown, passenger, cargo };
inline ServiceRole service_role(std::string_view value){
    if(value=="passenger")return ServiceRole::passenger;
    if(value=="cargo")return ServiceRole::cargo;
    return ServiceRole::unknown;
}

// Local catalog metadata never replaces provider/operator evidence.
struct CatalogIdentity {
    std::string version, airline_id, airline_name, airline_icao;
    std::string flight_airline_name; // A different, unambiguous callsign airline for a registered operator.
    std::string aircraft_name, master_name, livery_filename;
    std::string radar_symbol, aircraft_type, engine_type, wake_turbulence_category;
    std::string special_name, special_short_name, special_description, special_summary;
    std::vector<std::string> special_categories;
    std::vector<std::pair<short,short>> radar_points; // Bounded SD-catalog outline, never SVG XML.
    bool registration_airline = false,radar_assignment_present=false;
    bool airline_unverified=false; // Legacy code-only matches lack uniqueness evidence.
    ServiceRole role=ServiceRole::unknown;
};
enum class AircraftSource { unknown, own_receiver, external, ogn, flarm };
enum TrafficSourceFlag : unsigned { traffic_adsb=1, traffic_ogn=2, traffic_local_flarm=4 };
struct Aircraft {
    std::string icao24, callsign, registration, type_icao, airline_icao;
    std::string origin, destination, emitter_category;
    std::optional<Position> position;
    std::optional<double> altitude_ft, speed_kt;
    std::optional<double> geometric_altitude_ft;
    std::optional<double> heading_degrees, vertical_rate_fpm, seen_seconds;
    // Trail evidence stays separate from the display's geometric-height fallback.
    std::optional<std::int32_t> barometric_altitude_ft;
    std::optional<std::uint16_t> squawk; // Four octal digits represented as a zero-padded number.
    std::optional<float> position_seen_seconds;
    std::optional<Millis> position_age_reference;
    std::optional<bool> on_ground;
    bool vehicle = false;
    // Provider/callsign evidence is distinct from a resolved local Airline.
    std::string airline_icao_hint, airline_iata, registration_country;
    std::shared_ptr<const CatalogIdentity> catalog;
    std::optional<Millis> observed_at;
    bool vertical_rate_geometric=false;
    AircraftSource position_source=AircraftSource::unknown;
    std::optional<std::int64_t> ogn_position_utc;
    std::optional<Millis> adsb_observed_at;
    std::string ogn_verified_icao,ogn_model,ogn_competition;
    unsigned ogn_category=0;
    unsigned traffic_sources=0;
    std::string receiver_message_type;
    std::string receiver_station;
    std::optional<unsigned> flarm_alarm,flarm_radio_source;
    std::optional<double> flarm_rssi;
    std::optional<bool> flarm_no_track;
    bool ogn_only()const{return position_source==AircraftSource::ogn||position_source==AircraftSource::flarm;}
};
enum class FlightPhase { unknown, ground, climb, cruise, descent };
struct LiveryBrand { const char* icao; const char* name; };
std::optional<LiveryBrand> regional_livery_brand(const Aircraft&);
std::string livery_airline(const Aircraft&);
FlightPhase flight_phase(const Aircraft&);
const char* flight_phase_label(FlightPhase);
bool valid_icao24(const std::string&);
bool valid_aircraft_key(const std::string&);
std::uint32_t aircraft_trail_key(const std::string&);
enum class Radius : unsigned { near = 10, normal = 25, far = 50 };
inline constexpr std::array<unsigned,10> map_radius_steps{{1,2,5,10,20,30,40,50,75,100}};
std::optional<Radius> radius_from_km(unsigned);
std::string registration_country_code(const Aircraft&);
struct PositionedAircraft { Aircraft aircraft; double distance; unsigned bearing; };
std::vector<PositionedAircraft> local_population(const std::vector<Aircraft>&, Position, Radius, bool show_ground = false);

enum class Mode { local, tracking, airport };
inline constexpr std::array<unsigned,4> airport_rotation_pages{{1,2,4,3}};
inline constexpr const char* mode_key(Mode mode){return mode==Mode::airport?"airport":mode==Mode::tracking?"tracking":"local";}
inline bool valid_airport_mode_code(const std::string& code){
    return (code.size()==3||code.size()==4)&&code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos;
}
inline constexpr unsigned today_over_page=8;
enum class Gesture { left, right, up, down, tap, long_press };
enum class RadarQuickFilter { all, helicopter, military, glider, watchlist };
enum class StatsPage { now, today };
enum class NightBehavior { off, dim, sleep, clock };
class Navigation {
public:
    Mode mode = Mode::local;
    RadarQuickFilter radar_filter = RadarQuickFilter::all;
    bool radar_filter_open = false;
    StatsPage statistics = StatsPage::now;
    bool auto_rotate = true;
    bool menu_open = false;
    bool sleeping = false;
    unsigned page = 0;
    std::string selected_icao24;
    const char* screen() const;
    bool set_duration(unsigned page_index, unsigned seconds);
    void set_screens(const std::array<bool,3>& enabled) { enabled_ = enabled; }
    void configure_airport(const std::array<bool,4>&,const std::array<unsigned,4>&,Millis);
    void step_airport(bool forward,Millis);
    void change_mode(Mode, Millis now);
    void interact(Gesture, Millis now, const std::vector<PositionedAircraft>&);
    void select_marker(const std::string&, Millis now, const std::vector<PositionedAircraft>&);
    void close_menu(Millis now);
    void touch_activity(Millis now);
    bool manual_selection(Millis now) const { return (night_blocks()?night_started_:now) < manual_until_; }
    void sleep(Millis now);
    void tick(Millis now);
    void configure_clock(bool enabled,unsigned seconds,bool permanent,Millis now);
    void configure_extra(unsigned index,bool enabled,bool rotate,unsigned seconds){if(index>=4){index-=4;if(index<extra_enabled_.size()){extra_enabled_[index]=enabled;extra_rotate_[index]=rotate;extra_durations_[index]=Millis(seconds)*1000;if(page==index+4&&!enabled)page=0;}}}
    void configure_weather(bool enabled,bool rotate,unsigned seconds){configure_extra(4,enabled,rotate,seconds);}
    void show_clock(Millis now);
    bool dismiss_clock(Millis now);
    bool clock_active(Millis now)const{return night_==NightBehavior::clock||clock_permanent_||page==3||(clock_hold_&&(night_blocks()?night_started_:now)<clock_until_);}
    bool permanent_clock()const{return clock_permanent_;}
    void configure_night(NightBehavior,Millis now);
    bool night_clock()const{return night_==NightBehavior::clock;}
    bool night_sleep()const{return night_==NightBehavior::sleep;}
    bool display_sleeping()const{return sleeping||night_sleep();}
    void reconcile_selection(const std::vector<PositionedAircraft>&);
private:
    std::array<Millis, 3> durations_{{8000, 6000, 6000}};
    std::array<bool,3> enabled_{{true,true,true}};
    std::array<bool,4> airport_enabled_{{true,true,true,true}};
    std::array<unsigned,4> airport_seconds_{{15,15,15,10}};
    Millis changed_at_ = 0, paused_until_ = 0;
    Millis manual_until_ = 0;
    bool clock_enabled_=false,clock_permanent_=false,clock_hold_=false;
    std::array<bool,5> extra_enabled_{},extra_rotate_{};
    std::array<Millis,5> extra_durations_{{15000,15000,15000,15000,15000}};
    Millis page_duration(unsigned index)const{return index>=4&&index<4+extra_durations_.size()?extra_durations_[index-4]:index==3?clock_duration_:durations_[index%3];}
    Millis clock_duration_=10000,clock_started_=0,clock_until_=0;
    unsigned clock_return_page_=0;
    Millis clock_return_remaining_=8000;
    NightBehavior night_=NightBehavior::off;
    Millis night_started_=0;
    bool night_blocks()const{return night_sleep()||night_clock();}
    bool screen_enabled(unsigned index)const;
    void step_screen(bool forward,Millis now);
    void remember_clock_return(Millis now);
    void finish_clock(Millis now);
    void pause(Millis now);
};

enum class TrackingState { idle, searching, tracking, stale, landed };
struct TrackingRecord {
    TrackingState state = TrackingState::idle;
    std::string requested, icao24, livery;
    std::vector<std::string> callsigns;
    std::vector<Aircraft> candidates;
    std::optional<Aircraft> last;
    std::optional<Millis> last_contact, landing_candidate_since, landed_at;
    unsigned landing_points = 0;
};
class Tracking {
public:
    static constexpr Millis landed_hold_ms = 300000;
    bool start(const std::string&, const MappingView&);
    bool start_aircraft(Aircraft,Millis);
    void stop();
    void accept(const std::vector<Aircraft>&, Millis now, bool complete=true);
    void missing();
    bool choose(const std::string& icao24, Millis now);
    void retain_livery(const std::string& validated_asset, bool exact);
    void tick(Millis now);
    Millis age(Millis now) const;
    const TrackingRecord& record() const { return record_; }
private:
    TrackingRecord record_;
    void observe(Aircraft, Millis now);
};

struct Route {
    std::string origin, destination;
    Position origin_position, destination_position;
    std::string origin_iata{}, destination_iata{};
    std::string origin_name{}, destination_name{};
    std::string source{}, confidence="unknown", flight_session_id{};
    std::time_t fetched_at=0;
    bool plausible=true;
    // Retain the full standing-data itinerary without asserting an active leg.
    std::vector<std::string> intermediate_airports{};
};
// Shortest unambiguous great-circle arc, using distance_km's 6371.0088 km sphere.
// Coincident (<1 m) and nearly antipodal (<64 m from antipodal) endpoints
// return unknown. Sampled points describe the ideal route, never history.
struct GreatCircleRoute {
    double distance_km=0;
    std::array<Position,65> points{};
};
struct RouteMetrics {
    double total_km=0,along_track_km=0,cross_track_km=0;
    double progress=0,remaining_km=0;
    Position ideal_position{}; // Clamped projection onto the route segment.
};
std::optional<GreatCircleRoute> great_circle_route(const Route&);
struct ObservedRoutePath {
    std::vector<Position> points;
    std::size_t split=0;
    double travelled_km=0,remaining_km=0;
};
std::optional<ObservedRoutePath> observed_route_path(const Route&,std::optional<Position> observed);
std::optional<RouteMetrics> route_metrics(const Route&, Position);
// Reject only positive geographic/course contradictions; never filters aircraft.
bool route_plausible(const Route&, const Aircraft&);
// Stateless geometry only; callers must independently check data freshness.
std::optional<double> route_progress(const Route&, std::optional<Position>);
struct FetchResult {
    bool ok = false;
    std::vector<Aircraft> aircraft;
    std::string error;
};
// Implementations execute on the data worker, never the touch/render thread.
class TrackingProvider {
public:
    virtual ~TrackingProvider() = default;
    virtual FetchResult by_callsign(const std::string&) = 0;
    virtual FetchResult by_hex(const std::string&) = 0;
    virtual FetchResult by_point(Position, unsigned radius_nm) = 0;
};
class RouteLookup {
public:
    virtual ~RouteLookup() = default;
    virtual std::optional<Route> lookup(const std::string& identifier) = 0;
    virtual std::optional<Route> cached(const std::string&,Millis) const { return {}; }
    virtual bool incomplete() const { return false; }
    virtual bool pending() const { return false; }
    virtual bool nonblocking() const { return false; }
    virtual void selected(const std::string&,Millis) {}
    virtual void observe(const std::vector<PositionedAircraft>&,Millis,std::time_t,bool) {}
    virtual std::uint64_t revision()const{return 0;}
    virtual bool session_scoped()const{return false;}
};
// Port of FlightTrackingManager's global search, including operational callsigns.
bool refresh_tracking(Tracking&, TrackingProvider&, RouteLookup&, Millis now);

enum class Freshness { live, delayed, stale };
Freshness freshness(std::optional<Millis> last_success, Millis now, Millis interval);
struct NowStatistics {
    std::size_t aircraft_count = 0, airlines = 0;
    std::optional<double> nearest_km;
    std::string common_type;
    std::optional<double> highest_ft, fastest_kt;
    std::size_t types = 0;
};
NowStatistics now_statistics(const std::vector<PositionedAircraft>&);
} // namespace planeslate
