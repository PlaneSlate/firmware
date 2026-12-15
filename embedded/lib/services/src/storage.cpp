#include "planeslate/display_theme.hpp"
#include "planeslate/screen_rotation.hpp"
#include "planeslate/registration_identity.hpp"
#include "planeslate/services.hpp"
#include "planeslate/clock_settings.hpp"
#include "planeslate/airport_preferences.hpp"
#include "planeslate/plus_preferences.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/night_settings.hpp"
#include "planeslate/interest_settings.hpp"
#include <picosha2.h>
#include <algorithm>
#include <limits>
#include <set>
#include <utility>

namespace planeslate {
using namespace detail;
namespace {
constexpr std::size_t bucket_limit = 384 * 1024;
template<class K,class V>using DailyMap=std::map<K,V,std::less<K>,detail::PsramAllocator<std::pair<const K,V>>>;
bool integer(const std::string& value, std::uint64_t& out) {
    if (value.empty() || value.size() > 20) return false;
    out = 0;
    for (char c : value) {
        if (c < '0' || c > '9' || out > (std::numeric_limits<std::uint64_t>::max() - (c - '0')) / 10) return false;
        out = out * 10 + c - '0';
    }
    return true;
}
bool key_valid(const std::string& key) {
    return !key.empty() && key.size() <= 64 && key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == std::string::npos;
}
void hash_fragment(picosha2::hash256_one_by_one& hash, std::string::const_iterator first, std::string::const_iterator last) {
    // picosha2 buffers an entire process() argument before consuming its blocks.
    // Bound each argument so even large SD records use a small temporary buffer.
    while (first != last) {
        const auto end = first + std::min<std::size_t>(512, static_cast<std::size_t>(last - first));
        hash.process(first, end);
        first = end;
    }
}
SavedBlob unpack(const Blob& raw, char slot, std::size_t limit) {
    SavedBlob result;
    result.slot = slot; result.status = raw.status;
    if (raw.status != ReadStatus::ok) return result;
    result.status = ReadStatus::error;
    if (raw.data.compare(0, 4, "PS2\n") != 0) return result;
    auto gen_end = raw.data.find('\n', 4), length_end = raw.data.find('\n', gen_end == std::string::npos ? raw.data.size() : gen_end + 1);
    if (gen_end == std::string::npos || length_end == std::string::npos) return result;
    auto hash_end = raw.data.find('\n', length_end + 1);
    std::uint64_t length = 0;
    if (hash_end == std::string::npos || hash_end - length_end != 65 ||
        !integer(raw.data.substr(4, gen_end - 4), result.generation) || !result.generation ||
        !integer(raw.data.substr(gen_end + 1, length_end - gen_end - 1), length) || length > limit || length != raw.data.size() - hash_end - 1) return result;
    // Authenticate the same header and payload without another payload-sized copy.
    picosha2::hash256_one_by_one hash;
    hash_fragment(hash, raw.data.begin(), raw.data.begin() + length_end + 1);
    hash_fragment(hash, raw.data.begin() + hash_end + 1, raw.data.end());
    hash.finish();
    if (picosha2::get_hash_hex_string(hash) != raw.data.substr(length_end + 1, 64)) return result;
    result.data = raw.data.substr(hash_end + 1);
    result.status = ReadStatus::ok;
    return result;
}
bool date_valid(const std::string& day) {
    if (day.size() != 10 || day[4] != '-' || day[7] != '-') return false;
    std::uint64_t year, month, date;
    if (!integer(day.substr(0, 4), year) || !integer(day.substr(5, 2), month) || !integer(day.substr(8, 2), date) || year < 2020 || year > 9999 || month < 1 || month > 12) return false;
    constexpr unsigned days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    unsigned maximum = days[month - 1];
    if (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)) ++maximum;
    return date >= 1 && date <= maximum;
}
bool bucket_key(const std::string& key) {
    return key.size() == 9 && (key.compare(0, 6, "today-") == 0||key.compare(0,6,"route-")==0) && key.substr(6).find_first_not_of("0123456789abcdef") == std::string::npos;
}
std::string daily_registration(const std::string& input) {
    if(input.size()>32)return {};
    std::string result;
    for(char c:input){
        if(c=='-'||c==' '||c=='\t')continue;
        if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
        if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='+'))return {};
        result+=c;
    }
    if(result.find('+')!=std::string::npos&&!military_registration(result))return {};
    if(result.size()<2||result=="UNKNOWN"||result=="NONE"||result=="NULL"||result=="NA")return {};
    return result;
}
}
std::string sha256(const std::string& input) { return picosha2::hash256_hex_string(input); }
bool safe_relative_path(const std::string& path) {
    if (path.empty() || path.size() > 192 || path.front() == '/' || path.back() == '/') return false;
    std::size_t start = 0;
    while (start < path.size()) {
        auto end = path.find('/', start);
        auto part = path.substr(start, end == std::string::npos ? end : end - start);
        if (part.empty() || part == "." || part == ".." || part.front() == '.' || part.back() == '.' ||
            part.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") != std::string::npos) return false;
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return true;
}
SavedBlob AtomicStore::load(const std::string& key, std::size_t limit) {
    SavedBlob failure; failure.status = ReadStatus::error;
    if (!key_valid(key) || limit > 1024 * 1024) return failure;
    SavedBlob a, b;
    // An unreadable slot may be newer. Fail closed and release each raw buffer
    // before reading the other slot; only the validated payloads need to coexist.
    {
        auto raw = files_.read(key + ".a", limit + 128);
        if (raw.status == ReadStatus::error) return failure;
        a = unpack(raw, 'a', limit);
    }
    {
        auto raw = files_.read(key + ".b", limit + 128);
        if (raw.status == ReadStatus::error) return failure;
        b = unpack(raw, 'b', limit);
    }
    if (a.status == ReadStatus::ok && b.status == ReadStatus::ok) {
        if (a.generation == b.generation && a.data != b.data) return failure;
        return a.generation >= b.generation ? std::move(a) : std::move(b);
    }
    if (a.status == ReadStatus::ok) { a.recovered = b.status == ReadStatus::error; return a; }
    if (b.status == ReadStatus::ok) { b.recovered = a.status == ReadStatus::error; return b; }
    if (a.status == ReadStatus::missing && b.status == ReadStatus::missing) return {};
    return failure;
}
bool AtomicStore::save(const std::string& key, const std::string& data, std::size_t limit) {
    auto current = load(key, limit);
    if (current.status == ReadStatus::error || data.size() > limit || current.generation == std::numeric_limits<std::uint64_t>::max()) return false;
    if (current.status == ReadStatus::ok && current.data == data) return true;
    const auto generation = current.generation + 1;
    const std::string header = "PS2\n" + std::to_string(generation) + "\n" + std::to_string(data.size()) + "\n";
    const char slot = current.slot == 'a' ? 'b' : 'a';
    current = {}; // Equality and generation checks are complete; release the old payload.
    picosha2::hash256_one_by_one hash;
    hash_fragment(hash, header.begin(), header.end());
    hash_fragment(hash, data.begin(), data.end());
    hash.finish();
    std::string encoded;
    encoded.reserve(header.size() + 65 + data.size());
    encoded.append(header).append(picosha2::get_hash_hex_string(hash)).append("\n").append(data);
    const auto path = key + "." + slot;
    if (!files_.write_sync(path, encoded)) return false;
    auto checked = unpack(files_.read(path, limit + 128), slot, limit);
    return checked.status == ReadStatus::ok && checked.generation == generation && checked.data == data;
}
bool AtomicStore::erase(const std::string& key) {
    if (!key_valid(key)) return false;
    bool a = files_.remove(key + ".a"), b = files_.remove(key + ".b");
    return a && b;
}
bool valid_settings(const Settings& value) {
    if(value.rain_radar_opacity>100||value.rain_radar_opacity%5||value.rain_radar_color>255)return false;
    if(!valid_plus_preferences(value)||!value.altitude_filter.valid())return false;
    if(!value.ogn.valid()||(!value.adsb_enabled&&!value.ogn.enabled))return false;
    if(value.receiver_mode!="external"&&value.receiver_mode!="only"&&value.receiver_mode!="hybrid")return false;
    if((!value.receiver_url.empty()&&!valid_receiver_url(value.receiver_url))||(value.receiver_mode!="external"&&value.receiver_url.empty()))return false;
    if(value.today_over_seconds<1||value.today_over_seconds>120)return false;
    if(value.weather_update_minutes<15||value.weather_update_minutes>180||value.weather_screen_seconds<1||value.weather_screen_seconds>120||!valid_carto_key(value.weather_api_key))return false;
    if(value.radar_symbol_style!="categories"&&value.radar_symbol_style!="generic")return false;
    if(!valid_map_style(value.map_style)||!valid_carto_key(value.carto_api_key)||!valid_carto_key(value.stadia_api_key))return false;
    if(!value.deferred_map_style.empty()&&value.deferred_map_style!="esri-streets"&&value.deferred_map_style!="esri-satellite")return false;
    if(value.deferred_esri_api_key.size()>2048||value.deferred_esri_api_key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.")!=std::string::npos)return false;
    if(!valid_look_preferences(value.interest))return false;
    if(value.map_return_seconds<3||value.map_return_seconds>120||
       !std::isfinite(value.interest.look_distance_km)||value.interest.look_distance_km<0.5||value.interest.look_distance_km>100||
       !std::isfinite(value.interest.look_altitude_m)||value.interest.look_altitude_m<100||value.interest.look_altitude_m>15000||
       (value.aircraft_selection!=SelectionMode::closest&&value.aircraft_selection!=SelectionMode::interesting))return false;
    if(value.device_name.size()>36 || (!value.device_name.empty() &&
       (value.device_name.front()=='-' || value.device_name.back()=='-' ||
        value.device_name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos)))return false;
    if(value.language!="en"&&value.language!="de")return false;
    if((value.mode!=Mode::local&&value.mode!=Mode::tracking&&value.mode!=Mode::airport)||!valid_airport_preferences(value))return false;
    if(value.clock_duration<1||value.clock_duration>120||!valid_clock_style(value.clock_style)||!valid_display_theme(value.display_theme)||!valid_night_settings(value.night))return false;
    if(value.tracking_flight.size()>8||(!value.tracking_flight.empty()&&normalize_flight_number(value.tracking_flight)!=value.tracking_flight))return false;
    if(!radius_from_km(static_cast<unsigned>(value.tracking_radius)))return false;
    const bool common_screen=value.today_over_enabled||value.clock_enabled||(value.weather_enabled&&value.weather_rotate);
    const bool local_extra=common_screen||(value.sky_enabled&&value.sky_rotate);
    if((!local_extra&&std::none_of(value.screen_enabled.begin(),value.screen_enabled.end(),[](bool x){return x;}))||(!common_screen&&std::none_of(value.tracking_screen_enabled.begin(),value.tracking_screen_enabled.end(),[](bool x){return x;})))return false;
    for(auto seconds:value.tracking_screen_seconds)if(seconds<1||seconds>120)return false;
    if(!valid_screen_rotation(value.screen_rotation))return false;
#if defined(PLANESLATE_PLUS)
    if(!quarter_rotation(value.screen_rotation))return false;
#endif
    if (value.timezone_name.size() > 96 || value.timezone_name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_+-/") != std::string::npos) return false;
    if (value.location_name.size() > 160 || value.location_name.find_first_of("\r\n") != std::string::npos || value.location_name.find('\0') != std::string::npos ||
        value.timezone.size() > 96 || value.timezone.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789<>,.+-:/") != std::string::npos) return false;
    if (value.ssid.size() > 32 || value.password.size() > 64 || value.ssid.find('\0') != std::string::npos || value.password.find('\0') != std::string::npos ||
        (value.ssid.empty() && !value.password.empty()) || !radius_from_km(static_cast<unsigned>(value.radius)) || value.brightness > 100 ||
        (value.location && !valid_position(*value.location))) return false;
    for (auto seconds : value.screen_seconds) if (seconds < 1 || seconds > 120) return false;
    return true;
}
bool encode_settings(const Settings& value, std::string& out) {
    if (!valid_settings(value)) return false;
    BudgetAllocator allocator(65536); JsonDocument doc(&allocator);
    write_plus_preferences(doc,value);
    doc["receiver_mode"]=value.receiver_mode;doc["receiver_url"]=value.receiver_url;
    doc["adsb_enabled"]=value.adsb_enabled;
    doc["ogn_source"]=value.ogn.source;doc["ogn_protocol"]=value.ogn.protocol;doc["ogn_receiver"]=value.ogn.receiver;
    doc["flight_data_prefer_flarm"]=value.ogn.prefer_flarm;
    doc["ogn_enabled"]=value.ogn.enabled;doc["ogn_radius_km"]=value.ogn.radius;
    doc["ogn_gliders"]=value.ogn.gliders;doc["ogn_other"]=value.ogn.other;doc["ogn_merge"]=value.ogn.merge;
    doc["schema"] = 2; doc["ssid"] = value.ssid; doc["password"] = value.password;
    auto airport_categories=doc["airport_categories"].to<JsonArray>();for(bool flag:value.airport_categories)airport_categories.add(flag);
    doc["show_radar_runways"]=value.show_radar_runways;
    doc["radar_prediction"]=value.radar_prediction;
    doc["show_airports"]=value.show_airports;doc["show_aircraft_trails"]=value.show_aircraft_trails;doc["altitude_trail_colors"]=value.altitude_trail_colors;
    doc["rain_radar_enabled"]=value.rain_radar_enabled;
    doc["rain_radar_opacity"]=value.rain_radar_opacity;doc["rain_radar_color"]=value.rain_radar_color;
    doc["map_style"]=value.map_style=="osm"&&!value.deferred_map_style.empty()?value.deferred_map_style:value.map_style;doc["radar_symbol_style"]=value.radar_symbol_style;
    if(!value.deferred_esri_api_key.empty())doc["esri_api_key"]=value.deferred_esri_api_key;
    doc["exclude_nearest_airport"]=value.exclude_nearest_airport;
    doc["today_over_enabled"]=value.today_over_enabled;doc["today_over_seconds"]=value.today_over_seconds;
    doc["weather_enabled"]=value.weather_enabled;doc["weather_rotate"]=value.weather_rotate;doc["weather_coordinates"]=value.weather_coordinates;doc["weather_hourly"]=value.weather_hourly;doc["weather_sun"]=value.weather_sun;doc["weather_update_minutes"]=value.weather_update_minutes;doc["weather_screen_seconds"]=value.weather_screen_seconds;doc["weather_api_key"]=value.weather_api_key;
    doc["show_aircraft_labels"]=value.show_aircraft_labels;doc["show_label_altitude"]=value.show_label_altitude;doc["show_radar_rings"]=value.show_radar_rings;doc["selected_card_expanded"]=value.selected_card_expanded;
    doc["carto_api_key"]=value.carto_api_key;doc["stadia_api_key"]=value.stadia_api_key;
    doc["location_name"] = value.location_name; doc["timezone"] = value.timezone;
    doc["timezone_name"] = value.timezone_name;
    if (value.location) { doc["location"]["latitude"] = value.location->latitude; doc["location"]["longitude"] = value.location->longitude; }
    else doc["location"] = nullptr;
    doc["radius_km"] = static_cast<unsigned>(value.radius); doc["brightness"] = value.brightness;
    doc["language"]=value.language;
    doc["device_name"]=value.device_name;doc["mdns_conflict"]=value.mdns_conflict;
    doc["mode"]=mode_key(value.mode);doc["tracking_flight"]=value.tracking_flight;write_airport_preferences(doc,value);
    doc["clock_enabled"]=value.clock_enabled;
    doc["clock_permanent"]=value.clock_permanent;
    doc["clock_24h"]=value.clock_24h;
    doc["clock_date"]=value.clock_date;
    doc["clock_weekday"]=value.clock_weekday;
    doc["clock_seconds"]=value.clock_seconds;
    doc["display_theme"]=value.display_theme;
    doc["clock_duration"]=value.clock_duration;doc["clock_style"]=value.clock_style;
    write_night_settings(doc,value.night);
    doc["tracking_radius_km"]=static_cast<unsigned>(value.tracking_radius);
    doc["tracking_show_other_aircraft"]=value.tracking_show_other_aircraft;
    auto enabled=doc["screen_enabled"].to<JsonArray>();for(auto flag:value.screen_enabled)enabled.add(flag);
    auto tracking_enabled=doc["tracking_screen_enabled"].to<JsonArray>();for(auto flag:value.tracking_screen_enabled)tracking_enabled.add(flag);
    auto tracking_seconds=doc["tracking_screen_seconds"].to<JsonArray>();for(auto seconds:value.tracking_screen_seconds)tracking_seconds.add(seconds);
    doc["screen_rotation"]=canonical_screen_rotation(value.screen_rotation);
    doc["temperature_fahrenheit"]=value.temperature_fahrenheit;doc["imperial"]=value.imperial;doc["speed_knots"]=value.speed_knots;
    doc["auto_rotate"] = value.auto_rotate; doc["show_ground"] = value.show_ground; doc["missing_reporting"] = value.missing_reporting;
    doc["map_touch_enabled"]=value.map_touch_enabled;doc["map_return_seconds"]=value.map_return_seconds;
    doc["altitude_filter_enabled"]=value.altitude_filter.enabled;
    doc["altitude_filter_min_m"]=value.altitude_filter.minimum_m;
    doc["altitude_filter_max_m"]=value.altitude_filter.maximum_m;
    doc["aircraft_selection"]=value.aircraft_selection==SelectionMode::interesting?"interesting":"closest";
    doc["show_airline_logos"]=value.show_airline_logos;
    doc["auto_catalog_updates"]=value.auto_catalog_updates;doc["auto_asset_updates"]=value.auto_asset_updates;
    doc["auto_firmware_checks"]=value.auto_firmware_checks;
    doc["interest_enabled"]=value.interest.enabled;doc["look_outside_enabled"]=value.interest.look_outside;
    doc["look_outside_distance_km"]=value.interest.look_distance_km;doc["look_outside_altitude_m"]=value.interest.look_altitude_m;
    write_look_preferences(doc.as<JsonObject>(),value.interest);
    auto durations = doc["screen_seconds"].to<JsonArray>();
    for (auto seconds : value.screen_seconds) durations.add(seconds);
    out = serialize(doc); return !out.empty();
}
bool decode_settings(const std::string& json, Settings& out) {
    if (json.size() > 8192) return false;
    BudgetAllocator allocator(65536); JsonDocument doc(&allocator);
    if (!parse(doc, json) || !doc.is<JsonObject>() || !doc["schema"].is<unsigned>() || (doc["schema"] != 1 && doc["schema"] != 2 && doc["schema"] != 3) ||
        !doc["ssid"].is<const char*>() || !doc["password"].is<const char*>() || !doc["radius_km"].is<unsigned>() || !doc["brightness"].is<unsigned>() ||
        !doc["auto_rotate"].is<bool>() || !doc["show_ground"].is<bool>() || !doc["missing_reporting"].is<bool>() ||
        !doc["screen_seconds"].is<JsonArray>() || doc["screen_seconds"].size() != 3 || doc["location"].isUnbound()) return false;
    Settings value;
#if defined(PLANESLATE_PLUS)
    value.sky_enabled=true;
#endif
    if(!apply_plus_preferences(doc.as<JsonVariantConst>(),value))return false;
    if(!doc["clock_enabled"].isUnbound()){if(!doc["clock_enabled"].is<bool>())return false;value.clock_enabled=doc["clock_enabled"].as<bool>();}
    if(!doc["clock_permanent"].isUnbound()){if(!doc["clock_permanent"].is<bool>())return false;value.clock_permanent=doc["clock_permanent"].as<bool>();}
    if(!doc["clock_24h"].isUnbound()){if(!doc["clock_24h"].is<bool>())return false;value.clock_24h=doc["clock_24h"].as<bool>();}
    if(!doc["clock_date"].isUnbound()){if(!doc["clock_date"].is<bool>())return false;value.clock_date=doc["clock_date"].as<bool>();}
    if(!doc["clock_weekday"].isUnbound()){if(!doc["clock_weekday"].is<bool>())return false;value.clock_weekday=doc["clock_weekday"].as<bool>();}
    if(!doc["clock_seconds"].isUnbound()){if(!doc["clock_seconds"].is<bool>())return false;value.clock_seconds=doc["clock_seconds"].as<bool>();}
    if(!doc["clock_duration"].isUnbound()){if(!doc["clock_duration"].is<unsigned>())return false;value.clock_duration=doc["clock_duration"].as<unsigned>();}
    value.display_theme=doc["display_theme"].is<const char*>()?supported_display_theme(doc["display_theme"].as<std::string>()):"dark";
    if(!doc["clock_style"].isUnbound())value.clock_style=doc["clock_style"].is<const char*>()?supported_clock_style(doc["clock_style"].as<std::string>(),0):"split-flap";
    if(!read_night_settings(doc.as<JsonVariantConst>(),value.night))return false;
    if(!doc["tracking_radius_km"].isUnbound()){
        if(!doc["tracking_radius_km"].is<unsigned>())return false;
        auto radius=radius_from_km(doc["tracking_radius_km"].as<unsigned>());if(!radius)return false;
        value.tracking_radius=*radius;
    }
    if(!doc["tracking_show_other_aircraft"].isUnbound()){
        if(!doc["tracking_show_other_aircraft"].is<bool>())return false;
        value.tracking_show_other_aircraft=doc["tracking_show_other_aircraft"].as<bool>();
    }
    for(const char* key:{"radar_prediction","show_radar_runways","show_airports","show_aircraft_trails","altitude_trail_colors","rain_radar_enabled"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return false;
    if(!doc["airport_categories"].isUnbound()){
        const auto flags=doc["airport_categories"];
        if(!flags.is<JsonArray>()||flags.size()!=value.airport_categories.size())return false;
        for(unsigned i=0;i<value.airport_categories.size();++i){if(!flags[i].is<bool>())return false;value.airport_categories[i]=flags[i].as<bool>();}
    }
    value.show_radar_runways=doc["show_radar_runways"]|false;
    value.radar_prediction=doc["radar_prediction"]|false;
    value.show_airports=doc["show_airports"]|true;value.show_aircraft_trails=doc["show_aircraft_trails"]|true;value.altitude_trail_colors=doc["altitude_trail_colors"]|true;
    value.rain_radar_enabled=doc["rain_radar_enabled"]|false;
    for(const char* key:{"rain_radar_opacity","rain_radar_color"})if(!doc[key].isUnbound()&&!doc[key].is<unsigned>())return false;
    value.rain_radar_opacity=doc["rain_radar_opacity"]|50u;value.rain_radar_color=doc["rain_radar_color"]|2u;
    const auto read_ogn_flag=[&](const char* key,bool& field){
        if(doc[key].isUnbound())return true;
        if(!doc[key].is<bool>())return false;
        field=doc[key].as<bool>();return true;
    };
    if(!read_ogn_flag("adsb_enabled",value.adsb_enabled)||!read_ogn_flag("flight_data_prefer_flarm",value.ogn.prefer_flarm)||
       !read_ogn_flag("ogn_enabled",value.ogn.enabled)||!read_ogn_flag("ogn_gliders",value.ogn.gliders)||
       !read_ogn_flag("ogn_other",value.ogn.other)||!read_ogn_flag("ogn_merge",value.ogn.merge))return false;
    if(!doc["ogn_radius_km"].isUnbound()){
        if(!doc["ogn_radius_km"].is<unsigned>())return false;
        value.ogn.radius=doc["ogn_radius_km"].as<unsigned>();
    }
    for(const char* key:{"receiver_mode","receiver_url"})if(!doc[key].isUnbound()&&!doc[key].is<const char*>())return false;
    if(!doc["receiver_mode"].isUnbound())value.receiver_mode=doc["receiver_mode"].as<std::string>();
    if(!doc["receiver_url"].isUnbound())value.receiver_url=doc["receiver_url"].as<std::string>();
    for(const char* key:{"ogn_source","ogn_protocol","ogn_receiver"})if(!doc[key].isUnbound()&&!doc[key].is<const char*>())return false;
    if(!doc["ogn_source"].isUnbound())value.ogn.source=doc["ogn_source"].as<std::string>();
    if(!doc["ogn_protocol"].isUnbound())value.ogn.protocol=doc["ogn_protocol"].as<std::string>();
    if(!doc["ogn_receiver"].isUnbound())value.ogn.receiver=doc["ogn_receiver"].as<std::string>();
    if(!doc["radar_symbol_style"].isUnbound()){if(!doc["radar_symbol_style"].is<const char*>())return false;value.radar_symbol_style=doc["radar_symbol_style"].as<std::string>();}
    if(!doc["carto_api_key"].isUnbound()) {
        if(!doc["carto_api_key"].is<const char*>())return false;
        value.carto_api_key=doc["carto_api_key"].as<std::string>();
    }
    if(!doc["stadia_api_key"].isUnbound()) {
        if(!doc["stadia_api_key"].is<const char*>())return false;
        value.stadia_api_key=doc["stadia_api_key"].as<std::string>();
    }
    if(!doc["map_style"].isUnbound()) {
        if(!doc["map_style"].is<const char*>())return false;
        value.map_style=doc["map_style"].as<std::string>();
    }
    if(!doc["show_airline_logos"].isUnbound()&&!doc["show_airline_logos"].is<bool>())return false;
    value.show_airline_logos=false; // Accept legacy boolean, but logos are not supported on Mini/Micro.
    if(!doc["exclude_nearest_airport"].isUnbound()&&!doc["exclude_nearest_airport"].is<bool>())return false;
    value.exclude_nearest_airport=doc["exclude_nearest_airport"]|true;
    for(const char* key:{"weather_enabled","weather_rotate","weather_coordinates","weather_hourly","weather_sun"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return false;
    if(!doc["today_over_enabled"].isUnbound()&&!doc["today_over_enabled"].is<bool>())return false;
    if(!doc["today_over_seconds"].isUnbound()&&!doc["today_over_seconds"].is<unsigned>())return false;
    value.today_over_enabled=doc["today_over_enabled"]|false;value.today_over_seconds=doc["today_over_seconds"]|15u;
    value.weather_enabled=doc["weather_enabled"]|true;value.weather_rotate=doc["weather_rotate"]|true;value.weather_coordinates=doc["weather_coordinates"]|true;value.weather_hourly=doc["weather_hourly"]|true;value.weather_sun=doc["weather_sun"]|true;
    for(const char* key:{"weather_update_minutes","weather_screen_seconds"})if(!doc[key].isUnbound()&&!doc[key].is<unsigned>())return false;
    value.weather_update_minutes=doc["weather_update_minutes"]|30u;value.weather_screen_seconds=doc["weather_screen_seconds"]|15u;
    if(!doc["weather_api_key"].isUnbound()){if(!doc["weather_api_key"].is<const char*>())return false;value.weather_api_key=doc["weather_api_key"].as<std::string>();}
    for(const char* key:{"show_aircraft_labels","show_label_altitude","show_radar_rings","selected_card_expanded"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return false;
    value.show_aircraft_labels=doc["show_aircraft_labels"]|true;value.show_label_altitude=doc["show_label_altitude"]|true;value.show_radar_rings=doc["show_radar_rings"]|true;value.selected_card_expanded=doc["selected_card_expanded"]|true;
    for(const char* key:{"auto_catalog_updates","auto_asset_updates","auto_firmware_checks"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return false;
    value.auto_catalog_updates=doc["auto_catalog_updates"]|true;value.auto_asset_updates=doc["auto_asset_updates"]|true;
    value.auto_firmware_checks=doc["auto_firmware_checks"]|true;
    if(!doc["mode"].isUnbound()) {
        if(doc["mode"]=="local"||doc["mode"]=="airport")value.mode=Mode::local;
        else if(doc["mode"]=="tracking")value.mode=Mode::tracking;
        else return false;
    }
    if(!doc["tracking_flight"].isUnbound()) {
        if(!doc["tracking_flight"].is<const char*>())return false;
        value.tracking_flight=doc["tracking_flight"].as<std::string>();
    }
    for(const char* key:{"screen_enabled","tracking_screen_enabled","tracking_screen_seconds"}) {
        if(doc[key].isUnbound())continue;
        if(!doc[key].is<JsonArray>()||doc[key].size()!=3)return false;
        for(unsigned i=0;i<3;++i) {
            if(std::string(key)=="tracking_screen_seconds") {
                if(!doc[key][i].is<unsigned>())return false;
                value.tracking_screen_seconds[i]=doc[key][i].as<unsigned>();
            }else {
                if(!doc[key][i].is<bool>())return false;
                (std::string(key)=="screen_enabled"?value.screen_enabled:value.tracking_screen_enabled)[i]=doc[key][i].as<bool>();
            }
        }
    }

    if(!read_airport_preferences(doc.as<JsonVariantConst>(),value)||!read_look_preferences(doc.as<JsonVariantConst>(),value.interest))return false;
    for(const char* key:{"map_touch_enabled","interest_enabled","look_outside_enabled"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return false;
    if(!doc["map_return_seconds"].isUnbound()&&!doc["map_return_seconds"].is<unsigned>())return false;
    for(const char* key:{"look_outside_distance_km","look_outside_altitude_m"})if(!doc[key].isUnbound()&&!doc[key].is<double>())return false;
    if(!doc["altitude_filter_enabled"].isUnbound()){
        if(!doc["altitude_filter_enabled"].is<bool>())return false;
        value.altitude_filter.enabled=doc["altitude_filter_enabled"].as<bool>();
    }
    for(auto limit : {std::make_pair("altitude_filter_min_m",&value.altitude_filter.minimum_m),
                      std::make_pair("altitude_filter_max_m",&value.altitude_filter.maximum_m)}){
        if(doc[limit.first].isUnbound())continue;
        if(!doc[limit.first].is<double>())return false;
        *limit.second=doc[limit.first].as<double>();
    }
    if(!doc["aircraft_selection"].isUnbound()){
        const auto mode=doc["aircraft_selection"].as<std::string>();if(mode!="closest"&&mode!="interesting")return false;
        value.aircraft_selection=mode=="interesting"?SelectionMode::interesting:SelectionMode::closest;
    }
    value.map_touch_enabled=doc["map_touch_enabled"]|true;value.map_return_seconds=doc["map_return_seconds"]|10u;
    value.interest.enabled=doc["interest_enabled"]|true;value.interest.look_outside=doc["look_outside_enabled"]|true;
    value.interest.look_distance_km=doc["look_outside_distance_km"]|8.0;value.interest.look_altitude_m=doc["look_outside_altitude_m"]|3000.0;
    if(!doc["device_name"].isUnbound()){if(!doc["device_name"].is<const char*>())return false;value.device_name=doc["device_name"].as<std::string>();}
    if(!doc["mdns_conflict"].isUnbound()){if(!doc["mdns_conflict"].is<bool>())return false;value.mdns_conflict=doc["mdns_conflict"].as<bool>();}
    if(!doc["language"].isUnbound()){if(!doc["language"].is<const char*>())return false;value.language=doc["language"].as<std::string>();}
    if (doc["schema"] == 2) {
        if (!doc["location_name"].is<const char*>() || !doc["timezone"].is<const char*>()) return false;
        value.location_name = doc["location_name"].as<std::string>(); value.timezone = doc["timezone"].as<std::string>();
        if (!doc["timezone_name"].isUnbound()) { if (!doc["timezone_name"].is<const char*>()) return false; value.timezone_name = doc["timezone_name"].as<std::string>(); }
    }
    for(const char* key:{"imperial","speed_knots","temperature_fahrenheit"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return false;
    if(!doc["screen_rotation"].isUnbound()&&!doc["screen_rotation"].is<double>())return false;
    value.screen_rotation=doc["screen_rotation"] | Settings{}.screen_rotation;
    if(!valid_screen_rotation(value.screen_rotation))return false;
    value.screen_rotation=canonical_screen_rotation(value.screen_rotation);
    value.temperature_fahrenheit=doc["temperature_fahrenheit"].isUnbound()?(doc["imperial"] | false):doc["temperature_fahrenheit"].as<bool>();value.imperial=doc["imperial"] | false;value.speed_knots=doc["speed_knots"] | true;
    value.ssid = doc["ssid"].as<std::string>(); value.password = doc["password"].as<std::string>();
    auto radius = radius_from_km(doc["radius_km"].as<unsigned>()); if (!radius) return false;
    value.radius = *radius; value.brightness = doc["brightness"].as<unsigned>();
    value.auto_rotate = doc["auto_rotate"].as<bool>(); value.show_ground = doc["show_ground"].as<bool>(); value.missing_reporting = doc["missing_reporting"].as<bool>();
    for (unsigned i = 0; i < 3; ++i) {
        if (!doc["screen_seconds"][i].is<unsigned>()) return false;
        value.screen_seconds[i] = doc["screen_seconds"][i].as<unsigned>();
    }
    if (!doc["location"].isNull()) {
        if (!doc["location"].is<JsonObject>() || !doc["location"]["latitude"].is<double>() || !doc["location"]["longitude"].is<double>()) return false;
        value.location = Position{doc["location"]["latitude"].as<double>(), doc["location"]["longitude"].as<double>()};
    }
    // Timeline no longer participates in main navigation. Keep configurations
    // with only the removed screen usable without changing Wi-Fi or location.
    if(!value.today_over_enabled&&!value.clock_enabled&&!(value.weather_enabled&&value.weather_rotate)&&!(value.sky_enabled&&value.sky_rotate)&&std::none_of(value.screen_enabled.begin(),value.screen_enabled.end(),[](bool enabled){return enabled;}))value.screen_enabled[2]=true;
    // A supported test-firmware extension must not invalidate Wi-Fi, rotation
    // and every other saved setting when updating to this stable feature set.
    if(value.map_style=="esri-streets"||value.map_style=="esri-satellite"){
        value.deferred_map_style=value.map_style;value.map_style="osm";
    }
    if(!doc["esri_api_key"].isUnbound()){
        if(!doc["esri_api_key"].is<const char*>())return false;
        value.deferred_esri_api_key=doc["esri_api_key"].as<std::string>();
    }
    if (!valid_settings(value)) return false;
    out = std::move(value); return true;
}
ReadStatus SettingsStore::load(Settings& out) {
    auto saved = store_.load("settings", 8192);
    if (saved.status != ReadStatus::ok) return saved.status;
    return decode_settings(saved.data, out) ? ReadStatus::ok : ReadStatus::error;
}
bool SettingsStore::save(const Settings& value) {
    std::string data; return encode_settings(value, data) && store_.save("settings", data, 8192);
}
bool SettingsStore::reset() { return store_.erase("settings"); }
bool TodayStore::keys(std::vector<std::string>& result) {
    std::vector<std::string> names;
    if (!files_.list(names)) { error_ = "Cannot enumerate daily storage"; return false; }
    std::set<std::string,std::less<std::string>,detail::PsramAllocator<std::string>> unique;
    for (const auto& name : names) {
        if (name.size() == 11 && (name.substr(9) == ".a" || name.substr(9) == ".b") && bucket_key(name.substr(0, 9))) unique.insert(name.substr(0, 9));
    }
    result.assign(unique.begin(), unique.end()); return true;
}
bool TodayStore::begin_day(const std::string& day) {
    day_.clear(); error_.clear();
    if (!date_valid(day)) { error_ = "Local date is not valid"; return false; }
    auto previous = store_.load("today-date", 32);
    if (previous.status == ReadStatus::error || (previous.status == ReadStatus::ok && !date_valid(previous.data))) { error_ = "Daily date record is corrupt"; return false; }
    // Commit the new date first. Interrupted cleanup is resumed on every startup.
    if (!store_.save("today-date", day, 32)) { error_ = "Cannot save daily date"; return false; }
    std::vector<std::string> names;
    if (!keys(names)) return false;
    for (const auto& key : names) {
        auto blob = store_.load(key, bucket_limit);
        BudgetAllocator allocator; JsonDocument doc(&allocator);
        if (blob.status != ReadStatus::ok || !parse(doc, blob.data) || !doc["day"].is<const char*>()) { error_ = "Daily identity storage is corrupt"; return false; }
        if (doc["day"].as<std::string>() != day && !store_.erase(key)) { error_ = "Cannot reset previous daily identities"; return false; }
    }
    day_ = day; return true;
}
bool TodayStore::bucket(const std::string& key, Identities& identities) {
    identities.clear();
    auto blob = store_.load(key, bucket_limit);
    if (blob.status == ReadStatus::missing) return true;
    BudgetAllocator allocator; JsonDocument doc(&allocator);
    if (blob.status != ReadStatus::ok || !parse(doc, blob.data) || (doc["schema"] != 1 && doc["schema"] != 2 && doc["schema"] != 3) || doc["day"].as<std::string>() != day_ || !doc["identities"].is<JsonArray>() || doc["identities"].size() > 4096) { error_ = "Daily identities cannot be read"; return false; }
    const bool stable=doc["schema"]==3,registrations=stable||doc["schema"]==2;
    for (JsonVariantConst item : doc["identities"].as<JsonArrayConst>()) {
        if (!item.is<JsonArrayConst>() || item.size() != (stable?5u:registrations?4u:3u) || !item[0].is<const char*>() || !item[1].is<const char*>() || !item[2].is<const char*>() || (registrations&&!item[3].is<const char*>()) || (stable&&!item[4].is<const char*>())) { error_ = "Invalid daily identity"; return false; }
        auto id = item[0].as<std::string>(), type = item[1].as<std::string>(), airline = item[2].as<std::string>();
        auto operator_id=stable?item[4].as<std::string>():std::string{};
        if(operator_id.size()>160||operator_id.find_first_of("\r\n")!=std::string::npos)return false;
        auto registration=registrations?item[3].as<std::string>():std::string{};
        if ((!registration.empty()&&daily_registration(registration)!=registration)||!valid_icao24(id) || id.substr(0, 3) != key.substr(6) || (!type.empty() && !code(type, 1, 4)) || (!airline.empty() && !code(airline, 3, 3)) || !identities.emplace(id, std::array<std::string,4>{type,airline,registration,operator_id}).second) { error_ = "Invalid daily identity"; return false; }
    }
    return true;
}
bool TodayStore::observe(const std::vector<PositionedAircraft>& population) {
    error_.clear();
    if (day_.empty()) { error_ = "Daily statistics need a valid local date"; return false; }
    std::map<std::string, std::vector<const Aircraft*>> groups;
    for (const auto& entry : population) {
        const auto& aircraft = entry.aircraft;
        if (!valid_icao24(aircraft.icao24) || aircraft.vehicle) continue;
        auto id = aircraft.icao24;
        for (char& c : id) if (c >= 'A' && c <= 'F') c += 'a' - 'A';
        groups["today-" + id.substr(0, 3)].push_back(&aircraft);
    }
    for (const auto& group : groups) {
        Identities identities; if (!bucket(group.first, identities)) return false;
        bool changed = false;
        for (const auto* aircraft : group.second) {
            auto id = aircraft->icao24;
            for (char& c : id) if (c >= 'A' && c <= 'F') c += 'a' - 'A';
            auto inserted = identities.emplace(id, std::array<std::string,4>{});
            auto& value = inserted.first->second; changed |= inserted.second;
            if (code(aircraft->type_icao, 1, 4) && value[0] != aircraft->type_icao) { value[0] = aircraft->type_icao; changed = true; }
            if (code(aircraft->airline_icao, 3, 3) && value[1] != aircraft->airline_icao) { value[1] = aircraft->airline_icao; changed = true; }
            if(aircraft->catalog&&!aircraft->catalog->airline_unverified&&!aircraft->catalog->airline_id.empty()&&value[3]!=aircraft->catalog->airline_id){value[3]=aircraft->catalog->airline_id;changed=true;}
            const auto registration=daily_registration(aircraft->registration);
            if(!registration.empty()&&value[2]!=registration){value[2]=registration;changed=true;}
        }
        if (!changed) continue;
        BudgetAllocator allocator; JsonDocument doc(&allocator);
        doc["schema"] = 3; doc["day"] = day_;
        auto list = doc["identities"].to<JsonArray>();
        for (const auto& identity : identities) {
            auto item = list.add<JsonArray>(); item.add(identity.first);for(const auto& field:identity.second)item.add(field);
        }
        auto encoded = serialize(doc);
        if (encoded.empty() || !store_.save(group.first, encoded, bucket_limit)) { error_ = "Cannot persist daily identities"; return false; }
    }
    return true;
}
bool TodayStore::summary(TodaySummary& out,const std::string& excluded_destination) {
    error_.clear();
    if (day_.empty()) { error_ = "Daily statistics need a valid local date"; return false; }
    TodaySummary value; value.day = day_;
    DailyMap<std::string,std::size_t> types;
    DailyMap<std::string,std::size_t> airlines;
    DailyMap<std::string,std::array<std::string,3>> aircraft;
    DailyMap<std::string,DailyMap<std::string,std::size_t>> type_airlines;
    std::vector<std::string> names; if (!keys(names)) return false;
    for (const auto& key : names) {
        if(key.compare(0,6,"route-")==0)continue;
        Identities identities; if (!bucket(key, identities)) return false;
        for (const auto& identity : identities) {
            const auto& fields=identity.second;
            auto& row=aircraft[fields[2].empty()?"icao:"+identity.first:"reg:"+fields[2]];
            if(!fields[0].empty())row[0]=fields[0];if(!fields[1].empty())row[1]=fields[1];if(!fields[3].empty())row[2]=fields[3];
        }
    }
    value.unique_aircraft=aircraft.size();
    for(const auto& item:aircraft){const auto& row=item.second;if(!row[0].empty())++types[row[0]];if(!row[1].empty()||!row[2].empty())++airlines[row[2].empty()?"code:"+row[1]:row[2]];if(!row[0].empty()&&!row[1].empty())++type_airlines[row[0]][row[1]];}
    value.unique_airlines = airlines.size(); value.unique_types = types.size();
    value.airlines.reserve(airlines.size());value.types.reserve(types.size());
    std::size_t highest = 0;
    for (const auto& type : types) if (type.second > highest) { highest = type.second; value.common_type = type.first; }
    for(const auto& row:airlines){TodayRank rank;rank.count=row.second;const bool legacy=row.first.compare(0,5,"code:")==0;rank.identity=legacy?"":row.first;rank.code=legacy?row.first.substr(5):"";if(!legacy)for(const auto& a:aircraft)if(a.second[2]==row.first&&!a.second[1].empty()){rank.code=a.second[1];break;}value.airlines.push_back(std::move(rank));}
    for(const auto& row:types){std::string sample;std::size_t most=0;for(const auto& airline:type_airlines[row.first])if(airline.second>most){most=airline.second;sample=airline.first;}value.types.push_back({row.first,{},sample,row.second});}
    const auto rank=[](const TodayRank& a,const TodayRank& b){return a.count!=b.count?a.count>b.count:a.code<b.code;};
    std::sort(value.airlines.begin(),value.airlines.end(),rank);std::sort(value.types.begin(),value.types.end(),rank);
    // Optional route rankings must not invalidate independently saved aircraft,
    // airline and type totals. Keep route errors visible without deleting data.
    if(!destination_summary(value,excluded_destination)){
        value.destinations.clear();value.destinations_available=false;value.destination_status=error_;error_.clear();
    }
    out = std::move(value); return true;
}
} // namespace planeslate
