#pragma once
#include "planeslate/aircraft_interest.hpp"
#include "planeslate/domain.hpp"
#include "planeslate/route_timing.hpp"
#include "planeslate/night_mode.hpp"
#include "planeslate/map_style.hpp"
#include <map>
#include <algorithm>
#include <functional>
#include <memory>
#include <ctime>
#include "planeslate/psram_allocator.hpp"

namespace planeslate {
enum class MissingReportKind { livery, airline, aircraft };
constexpr std::size_t provider_body_limit = 256 * 1024;
struct HttpReply {
    int status = 0;
    std::string body, error;
    unsigned retry_after_seconds = 0;
    std::string cache_control = {};
    unsigned age_seconds = 0;
    std::string expires = {};
    bool cancelled = false; // Maintenance pauses are not provider failures.
    bool pending = false; // An asynchronous request has not completed yet.
    std::optional<Millis> request_started_at=std::nullopt;
    RouteTiming route_timing{};
};
class HttpTransport {
public:
    virtual ~HttpTransport() = default;
    // HTTPS, verified certificates, no redirects; enforce limit while receiving.
    virtual HttpReply get(const std::string& url, std::size_t limit) = 0;
    virtual HttpReply get_receiver(const std::string& url,std::size_t limit) { return get(url,limit); }
    virtual HttpReply get_background(const std::string& url,std::size_t limit) { return get(url,limit); }
    virtual void route_observed(const HttpReply&,std::uint32_t) {}
};
FetchResult parse_adsb_response(const std::string&, const MappingView&);
std::string callsign_airline_hint(const Aircraft&);
bool valid_receiver_url(const std::string&);
bool valid_ogn_receiver(const std::string&);
bool valid_flarm_receiver(const std::string& protocol,const std::string& address);
FetchResult parse_receiver_response(const std::string&, const MappingView&, std::time_t utc, Millis received);
unsigned parse_retry_after(const std::string&, std::uint64_t utc_seconds);
class AdsbLolProvider final : public TrackingProvider {
public:
    AdsbLolProvider(HttpTransport& transport, const MappingView& mappings, std::function<Millis()> clock = {}, bool fi_fallback = false,
                    std::function<void(Millis)> wait = {})
        : transport_(transport), mappings_(mappings), clock_(std::move(clock)), fi_fallback_(fi_fallback), wait_(std::move(wait)) {}
    FetchResult by_callsign(const std::string&) override;
    FetchResult by_hex(const std::string&) override;
    FetchResult by_point(Position, unsigned radius_nm) override;
    FetchResult local(Position, Radius);
    std::uint64_t receiver_revision()const{return receiver_revision_;}
    bool configure_receiver(const std::string& mode, const std::string& url);
    Millis poll_interval()const{return receiver_mode_=="external"?30000:1000;}
    bool busy()const{return busy_;}
    unsigned retry_after_seconds() const { return retry_after_; }
    bool cancelled() const { return cancelled_; }
    void observe_time(Millis now) { observed_now_=now; }
    Millis completed_at() const { return completed_at_; }
    Millis started_at() const { return started_at_; }
    Millis current_time(Millis fallback) const { return clock_?std::max(fallback,clock_()):fallback; }
    Millis cooldown_remaining() const {
        if(receiver_mode_=="only")return 0;
        const auto now=clock_?clock_():observed_now_;
        const auto until=fi_fallback_&&now<primary_retry_at_?std::max(fi_cooldown_until_,fi_next_request_):cooldown_until_;
        return now<until?until-now:0;
    }
    const char* active_provider() const { return receiver_active_?"Own ADS-B":hybrid_active_?(active_fi_?"Own ADS-B + adsb.fi":"Own ADS-B + ADSB.lol"):active_fi_?"adsb_fi":"adsb_lol"; }
private:
    void receiver_metadata(std::vector<Aircraft>&);
    struct ReceiverIdentity {std::string registration,type,prefix;Millis retry=0,expires=0;};
    std::map<std::string,ReceiverIdentity> receiver_identities_;
    struct ExternalSnapshot {std::string endpoint;FetchResult result;Millis next=0,at=0;bool fi=false;};
    std::vector<ExternalSnapshot> external_snapshots_;
    bool busy_=false,background_pending_=false;
    FetchResult receiver();
    FetchResult combined(const std::string&, const std::string&, const std::function<bool(const Aircraft&)>&,bool tracking=false);
    std::uint64_t receiver_revision_=0;
    std::string receiver_mode_="external",receiver_url_;
    bool receiver_active_=false,hybrid_active_=false;
    FetchResult fetch(const std::string& endpoint,const std::string& fi_endpoint,bool background=false);
    FetchResult fetch_one(const std::string& endpoint,bool fi,bool background);
    HttpTransport& transport_;
    MappingView mappings_;
    unsigned retry_after_ = 0;
    bool cancelled_ = false;
    std::function<Millis()> clock_;
    Millis observed_now_=0,started_at_=0,completed_at_=0,cooldown_until_=0;
    unsigned rate_failures_=0;
    bool fi_fallback_=false,active_fi_=false;
    Millis primary_retry_at_=0,fi_cooldown_until_=0,fi_next_request_=0;
    unsigned fi_rate_failures_=0;
    std::function<void(Millis)> wait_;
};
struct TrafficState {
    std::uint64_t updates=0;
    std::vector<PositionedAircraft> population;
    std::optional<Millis> last_success;
    std::string error;
    bool last_attempt_ok = false;
};
class LocalTraffic {
public:
    explicit LocalTraffic(AdsbLolProvider& provider, bool buffered = false) : provider_(provider), buffered_(buffered) {}
    // Returns true only when a new successful observation is available for TODAY.
    using Observations = std::function<void(const std::vector<Aircraft>&, Millis)>;
    bool poll(Position, Radius, bool show_ground, bool sleeping, Millis now, const Observations& = {});
    const TrafficState& state() const { return state_; }
private:
    AdsbLolProvider& provider_;
    TrafficState state_;
    std::optional<Position> center_;
    Radius radius_ = Radius::normal;
    bool ground_ = false;
    Millis next_poll_ = 0;
    unsigned failures_ = 0;
    bool buffered_ = false;
    Millis margin_retry_ = 0;
    std::uint64_t receiver_revision_=0;
};

enum class ReadStatus { ok, missing, error };
struct Blob { ReadStatus status = ReadStatus::missing; std::string data; };
class Reader {
public:
    virtual ~Reader() = default;
    // Negative on I/O error, zero at EOF.
    virtual int read(char* destination, std::size_t capacity) = 0;
    virtual bool seek(std::size_t) { return false; }
};
class CatalogVerificationCache;
class Files {
public:
    virtual ~Files() = default;
    virtual Blob read(const std::string& path, std::size_t limit) = 0;
    virtual std::unique_ptr<Reader> open(const std::string& path) = 0;
    virtual bool write_sync(const std::string& path, const std::string& data) = 0;
    virtual bool remove(const std::string& path) = 0;
    virtual bool list(std::vector<std::string>& names) = 0;
    // Optional, task-local verification shared by consumers of immutable SD generations.
    virtual CatalogVerificationCache* catalog_verification_cache() { return nullptr; }
};
bool safe_relative_path(const std::string&);
std::string sha256(const std::string&);
struct SavedBlob {
    ReadStatus status = ReadStatus::missing;
    std::string data;
    std::uint64_t generation = 0;
    char slot = 'b';
    bool recovered = false;
};
// Alternate slots; validate inactive write before considering it committed.
class AtomicStore {
public:
    explicit AtomicStore(Files& files) : files_(files) {}
    SavedBlob load(const std::string& key, std::size_t limit);
    bool save(const std::string& key, const std::string& data, std::size_t limit);
    bool erase(const std::string& key);
private:
    Files& files_;
};
struct OgnSettings {
    bool enabled=false,gliders=true,other=true,merge=true;
    unsigned radius=100;
    std::string source="external",protocol="flarm_hub",receiver;
    bool prefer_flarm=false;
    bool valid()const{
        return radius>=25&&radius<=250&&radius%25==0&&
            (source=="external"||source=="only"||source=="hybrid")&&
            (protocol=="flarm_hub"||protocol=="nmea_tcp"||protocol=="nmea_udp"||protocol=="ogn_aprs")&&
            receiver.size()<=260&&(!enabled||source=="external"||valid_flarm_receiver(protocol,receiver));
    }
    bool operator==(const OgnSettings& x)const{
        return enabled==x.enabled&&gliders==x.gliders&&other==x.other&&merge==x.merge&&
            radius==x.radius&&source==x.source&&protocol==x.protocol&&receiver==x.receiver&&prefer_flarm==x.prefer_flarm;
    }
};
struct Settings {
    OgnSettings ogn;
    bool adsb_enabled=true;
    std::string receiver_mode="external",receiver_url;
    std::string ssid, password;
    std::string map_style="osm",radar_symbol_style="categories";
    bool show_aircraft_trails=true,altitude_trail_colors=true;
    bool show_airports=true;
    bool rain_radar_enabled=false;
    unsigned rain_radar_opacity=50,rain_radar_color=2;
    bool exclude_nearest_airport=true;
    bool show_aircraft_labels=true,show_label_altitude=true,show_radar_rings=true,selected_card_expanded=true;
    bool weather_enabled=true,weather_rotate=true,weather_coordinates=true,weather_hourly=true,weather_sun=true;
    bool today_over_enabled=false;
    unsigned today_over_seconds=15;
    unsigned weather_update_minutes=30,weather_screen_seconds=15;
    std::string weather_api_key;
    bool sky_enabled=false,sky_rotate=true,sky_labels=true,sky_guides=true,sky_background=true;
    std::string statistics_logo_style="tail";
    bool statistics_logos_enabled=true;
    unsigned sky_bearing=180,sky_fov=120,sky_elevation=30;
    std::string radar_label_mode="smart";
    double sky_distance_km=30;
    bool sky_interactive=true,sky_compass=true;
    unsigned sky_seconds=15,nearby_seconds=15;
    std::optional<double> observer_elevation_m;
    bool nearby_enabled=false,nearby_rotate=false; // Retired main-screen fields; Nearby is a Statistics detail.
    std::string nearby_sort="distance";
    std::string timeline_period="today",timeline_mode="aircraft";
    unsigned history_days=7;
    // AirportType order: large, medium, small, heliport, seaplane, balloon, closed.
    std::array<bool,7> airport_categories{{true,true,false,false,false,false,false}};
    // Local NVS settings only; never expose the key in status responses or SD assets.
    std::string carto_api_key,stadia_api_key;
    // Preserve settings written by Esri test firmware while this stable build
    // renders its supported OSM fallback. Never expose this key in status.
    std::string deferred_map_style,deferred_esri_api_key;
    std::string language = "en";
    std::string device_name;
    bool mdns_conflict = false; // Internal, persisted only after a hostname conflict.
    std::string location_name, timezone, timezone_name;
    std::optional<Position> location;
    Radius radius = Radius::normal;
    unsigned brightness = 80;
    Mode mode = Mode::local;
    std::string tracking_flight;
    Radius tracking_radius = Radius::far;
    bool tracking_show_other_aircraft = false;
    bool clock_enabled=false,clock_permanent=false,clock_24h=true;
    bool clock_date=true,clock_weekday=true,clock_seconds=false;
    unsigned clock_duration=10;
    std::string clock_style="split-flap";
    std::string display_theme="dark";
    NightSettings night;
    double screen_rotation =
#if defined(PLANESLATE_MICRO_466)
        90; // LilyGO board mounted clockwise in the cable-down housing.
#else
        0;
#endif
    bool imperial = false, speed_knots = true, temperature_fahrenheit = false;
    bool auto_rotate = true, show_ground = false, missing_reporting = false;
    bool show_airline_logos = false; // Legacy persisted field; unused on Mini/Micro.
    bool auto_catalog_updates=true, auto_asset_updates=true;
    bool auto_firmware_checks=true;
    std::array<unsigned, 3> screen_seconds{{8, 6, 6}};
    std::array<bool, 3> screen_enabled{{true,true,true}}, tracking_screen_enabled{{true,true,true}};
    std::string airport_mode_code;
    std::array<bool,4> airport_screen_enabled{{true,true,true,true}};
    std::array<unsigned,4> airport_screen_seconds{{15,15,15,10}};
    std::array<unsigned, 3> tracking_screen_seconds{{8,6,6}};
    bool show_radar_runways=false;
    bool radar_prediction=false;
    bool map_touch_enabled=true;
    unsigned map_return_seconds=10;
    SelectionMode aircraft_selection=SelectionMode::closest;
    AltitudeFilter altitude_filter;
    InterestConfig interest;
};
bool valid_settings(const Settings&);
bool encode_settings(const Settings&, std::string&);
bool decode_settings(const std::string&, Settings&);
class SettingsStore {
public:
    explicit SettingsStore(AtomicStore& store) : store_(store) {}
    ReadStatus load(Settings&);
    bool save(const Settings&);
    bool reset();
private:
    AtomicStore& store_;
};
struct TodayRank {
    std::string code,name,sample_airline;
    std::size_t count=0;
    std::string identity{};
    std::optional<Position> position{};
};
// Published day rankings are shared across worker/UI snapshots. Mutations detach
// first, so readers retain an immutable view without duplicating every name.
class TodayRanks {
    using Storage=std::vector<TodayRank,detail::PsramAllocator<TodayRank>>;
    std::shared_ptr<Storage> values_;
    const Storage& read()const{static const Storage empty;return values_?*values_:empty;}
    Storage& write(){if(!values_)values_=detail::make_psram_shared<Storage>();else if(values_.use_count()>1)values_=detail::make_psram_shared<Storage>(*values_);return *values_;}
public:
    using iterator=Storage::iterator;using const_iterator=Storage::const_iterator;
    TodayRanks()=default;
    TodayRanks(std::initializer_list<TodayRank> rows):values_(detail::make_psram_shared<Storage>(rows)){}
    TodayRanks& operator=(std::initializer_list<TodayRank> rows){values_=detail::make_psram_shared<Storage>(rows);return *this;}
    std::size_t size()const{return values_?values_->size():0;}
    bool empty()const{return size()==0;}
    bool shares_storage(const TodayRanks& other)const{return values_==other.values_;}
    void reserve(std::size_t size){if(size)write().reserve(size);}
    void clear(){values_.reset();}
    void push_back(const TodayRank& row){write().push_back(row);}
    void push_back(TodayRank&& row){write().push_back(std::move(row));}
    TodayRank& operator[](std::size_t index){return write()[index];}
    const TodayRank& operator[](std::size_t index)const{return read()[index];}
    TodayRank& front(){return write().front();}
    const TodayRank& front()const{return read().front();}
    TodayRank& back(){return write().back();}
    const TodayRank& back()const{return read().back();}
    iterator begin(){return write().begin();}iterator end(){return write().end();}
    const_iterator begin()const{return read().begin();}const_iterator end()const{return read().end();}
    const_iterator cbegin()const{return read().cbegin();}const_iterator cend()const{return read().cend();}
    iterator erase(const_iterator position){const auto offset=position-read().cbegin();auto& rows=write();return rows.erase(rows.cbegin()+offset);}
};
struct DailyFlight {
    std::string icao24,callsign,origin,destination,destination_iata,destination_name;
    std::optional<Position> destination_position{};
};
struct HistoryColumn {
    std::time_t utc=0;
    std::string label;
    std::size_t aircraft=0,airlines=0,types=0;
    unsigned measured_minutes=0;
    bool complete=false;
};
struct TrafficHistorySnapshot {
    bool available=false,partial=true;
    std::string period,requested_period,mode,status;
    unsigned unreadable_hours=0;
    std::vector<std::string> dates;
    std::vector<HistoryColumn> hours;
    std::size_t aircraft=0,airlines=0,types=0,special=0;
    std::optional<double> average_altitude_ft;
    std::optional<unsigned> peak,quietest;
};
struct TodaySummary {
    std::string day;
    std::size_t unique_aircraft = 0, unique_airlines = 0, unique_types = 0;
    std::string common_type;
    TodayRanks airlines{},types{},destinations{};
    bool destinations_available=true;
    std::string destination_status{};
};
class TodayStore {
public:
    explicit TodayStore(Files& files) : files_(files), store_(files) {}
    ~TodayStore();
    // Caller supplies trusted local calendar date after timezone conversion.
    // No updates while time is unknown; a date change starts a new current day.
    bool begin_day(const std::string& iso_date);
    bool observe(const std::vector<PositionedAircraft>& fresh_local_population);
    bool observe_routes(const std::vector<DailyFlight>&);
    bool summary(TodaySummary&,const std::string& excluded_destination={});
    bool observe_history(const std::vector<PositionedAircraft>&,std::time_t utc,const std::string& zone,unsigned retention_days,Millis now);
    bool history(TrafficHistorySnapshot&,const std::string& period,const std::string& mode,std::time_t utc,const std::string& zone,unsigned retention_days);
    bool flush_history();
    const std::string& error() const { return error_; }
private:
    // ICAO24 -> type, airline, normalized registration (empty when unknown).
    using Identities = std::map<std::string, std::array<std::string, 4>,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,std::array<std::string,4>>>>;
    struct HistoryBuffer;
    std::shared_ptr<HistoryBuffer> history_buffer_;
    std::vector<std::string> history_dates_;
    std::string history_dates_zone_;
    std::time_t history_dates_hour_=0;
    bool keys(std::vector<std::string>&);
    bool bucket(const std::string&, Identities&);
    bool destination_summary(TodaySummary&,const std::string&);
    Files& files_;
    AtomicStore store_;
    std::string day_, error_;
};
enum class LiveryStatus { exact, silhouette, missing, unavailable, invalid };
struct LiveryResult {
    LiveryStatus status = LiveryStatus::unavailable;
    std::string path, version, hash;
    unsigned width = 0, height = 0, bytes = 0;
    // Only an intact index can establish that a pair is genuinely missing.
    bool exact_missing = false;
};
class LiveryLibrary {
public:
    explicit LiveryLibrary(Files& files,bool cache_index=false) : files_(files),cache_index_(cache_index) {}
    void invalidate_index(){index_key_.clear();index_text_.reset();index_rows_.reset();index_count_=index_bytes_=0;}
    std::size_t cached_index_bytes()const{return (index_text_?index_bytes_:0)+index_count_*sizeof(IndexRow);}
    // Entirely local. SHA-256 verification is streamed, including the index.
    LiveryResult lookup(const std::string& aircraft_type, const std::string& airline_icao, Layout, bool logo = false, const std::string& source_filename = {});
    LiveryResult aircraft(const Aircraft&, Layout, bool allow_private = true);
    LiveryResult logo(const std::string& airline_icao, Layout layout) { return lookup("LOGO", airline_icao, layout, true); }
private:
    LiveryResult private_aircraft(const Aircraft&);
    Files& files_;
    struct IndexRow {std::uint32_t offset,length;char type[5];bool compact;std::array<unsigned char,32> digest;};
    bool cache_index_;
    std::string index_key_;
    std::unique_ptr<char[]> index_text_;
    std::unique_ptr<IndexRow[]> index_rows_;
    unsigned index_count_=0,index_bytes_=0;
};
} // namespace planeslate
