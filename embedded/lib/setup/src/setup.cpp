#include "planeslate/display_theme.hpp"
#include "planeslate/screen_rotation.hpp"
#include "planeslate/setup.hpp"
#include "planeslate/clock_settings.hpp"
#include "planeslate/plus_preferences.hpp"
#include "planeslate/firmware_identity.hpp"
#include "planeslate/network_identity.hpp"
#include "planeslate/radar_categories.hpp"
#include "planeslate/special_categories.hpp"
#include "planeslate/timezones.hpp"
#include "planeslate/night_settings.hpp"
#include <ArduinoJson.h>
#include "planeslate/json_helpers.hpp"
#include "planeslate/interest_settings.hpp"
#include <qrcodegen.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string_view>

namespace planeslate {
WifiScan normalized_scan(WifiScan scan){
    std::vector<WifiNetwork> rows;
    for(auto& n:scan.networks){
        if(n.ssid.empty()||n.ssid.size()>32||n.ssid==setup_ssid||std::any_of(n.ssid.begin(),n.ssid.end(),[](unsigned char c){return c<32||c==127;}))continue;
        auto same=std::find_if(rows.begin(),rows.end(),[&](const auto& v){return v.ssid==n.ssid;});
        if(same==rows.end())rows.push_back(n);else if(n.rssi>same->rssi)*same=n;
    }
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.rssi!=b.rssi?a.rssi>b.rssi:a.ssid<b.ssid;});
    if(rows.size()>32)rows.resize(32);scan.networks=std::move(rows);return scan;
}

namespace {
std::string lower(std::string value) { for (char& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A'; return value; }
std::string trim(std::string value) {
    auto start = value.find_first_not_of(" \t");
    return start == std::string::npos ? std::string{} : value.substr(start, value.find_last_not_of(" \t") - start + 1);
}
std::string header(const SetupRequest& request, const std::string& key) {
    auto found = request.headers.find(key); return found == request.headers.end() ? std::string{} : found->second;
}
std::string json(const JsonDocument& doc) { std::string result; serializeJson(doc, result); return result; }
SetupResponse error(int code, const char* message) { JsonDocument doc; doc["error"] = message; return {code, json(doc)}; }
bool timezone_known(const std::string& zone, const std::string& name) {
    for (const auto& entry : setup_timezones) if (zone == entry.rule && name == entry.name) return true;
    return false;
}
}
void Provisioning::ensure_ap(Millis now) {
    if (ap_ || now < ap_retry_) return;
    ap_ = network_.start_ap(); ap_retry_ = now + 5000;
    if (!ap_) phase_ = "network_error";
}
void Provisioning::begin(const Settings& settings, ReadStatus status, Millis now) {
    storage_error_ = status == ReadStatus::error;
    if (storage_error_ || settings.ssid.empty()) {
        phase_ = storage_error_ ? "storage_error" : "setup"; ensure_ap(now);
    } else { pending_ = now; tick(settings, now); }
}
void Provisioning::queue_connect(Millis now,bool user) { pending_ = now + 750; storage_error_ = false; user_connect_ = user; }
WifiScan Provisioning::scan(bool start, Millis now) {
    if (start && !network_.connected()) {
        // A user-requested search takes priority over an offline connection retry.
        if (connecting_) network_.cancel_connect();
        connecting_ = false; user_connect_ = false; pending_.reset(); retry_ = now + 60000;
        phase_ = storage_error_ ? "storage_error" : "setup"; ensure_ap(now);
    }
    auto result = network_.scan(start); scanning_ = result.state == "scanning"; return result;
}
void Provisioning::tick(const Settings& settings, Millis now) {
    // Do not start a station connection while the radio is searching.
    if (scanning_ && scan(false, now).state == "scanning") return;
    if (storage_error_ || settings.ssid.empty()) {
        phase_ = storage_error_ ? "storage_error" : "setup"; ensure_ap(now); return;
    }
    // A phone is associated before it has a DHCP lease. Keep the shared radio
    // stable during provisioning; only an explicit Save may interrupt it.
    const bool setup_client = ap_ && network_.setup_client_active();
    if (setup_client && !network_.connected() && !user_connect_) {
        if (connecting_) network_.cancel_connect();
        connecting_ = false; pending_.reset(); retry_ = now + 60000;
        phase_ = "setup";
        return;
    }
    if (pending_ && now >= *pending_) {
        // After repeated association failures, Mini may need a pure station
        // attempt. Never tear down an active setup session or an explicit Save.
        // stop_ap precedes connect on the serialized radio FIFO. Restore the
        // fallback AP through the existing timeout/failure path if this fails.
        if(ap_&&!setup_client&&!user_connect_&&!network_.connected()&&network_.station_only_recovery()){
            network_.stop_ap();ap_=false;ap_retry_=now;
        }
        pending_.reset(); online_since_.reset(); lost_since_.reset();
        connecting_ = true; attempt_ = now; phase_ = "connecting";
        if (!network_.connect(settings)) { connecting_ = false; user_connect_ = false; phase_ = "network_error"; retry_ = now + std::clamp<Millis>(network_.retry_delay(),1000,60000); ensure_ap(now); }
        return;
    }
    if (pending_) return;
    if (network_.connected()) {
        connecting_ = false; user_connect_ = false; lost_since_.reset(); phase_ = "online";
        if (!online_since_) online_since_ = now;
        if (ap_ && !setup_client && now - *online_since_ >= 60000) { network_.stop_ap(); ap_ = false; }
        return;
    }
    online_since_.reset();
    if (connecting_ && now - attempt_ < 45000) { phase_ = "connecting"; return; }
    if (connecting_) { network_.cancel_connect(); connecting_ = false; user_connect_ = false; retry_ = now + std::clamp<Millis>(network_.retry_delay(),1000,60000); phase_ = "setup"; ensure_ap(now); return; }
    if (phase_ == "online") { lost_since_ = now; phase_ = "reconnecting"; retry_ = now; }
    if (lost_since_ && now - *lost_since_ >= 45000) ensure_ap(now);
    if (now >= retry_) { pending_ = now; retry_ = now + 60000; }
    if (ap_ || phase_ == "network_error" || phase_ == "setup") ensure_ap(now);
}
bool SetupRequestParser::parse_headers() {
    const auto first_end = buffer_.find("\r\n");
    if (first_end == std::string::npos) return false;
    auto first = buffer_.substr(0, first_end);
    auto a = first.find(' '), b = first.find(' ', a == std::string::npos ? first.size() : a + 1);
    if (a == std::string::npos || b == std::string::npos || first.substr(b + 1) != "HTTP/1.1") return false;
    request_.method = first.substr(0, a); request_.path = first.substr(a + 1, b - a - 1);
    if (request_.path.empty() || request_.path.front() != '/' || request_.path.size() > 256 || request_.path.find_first_of("\r\n\t") != std::string::npos) return false;
    unsigned count = 0;
    for (auto start = first_end + 2; start < buffer_.size() - 2;) {
        auto end = buffer_.find("\r\n", start), colon = buffer_.find(':', start);
        if (end == std::string::npos || colon == std::string::npos || colon >= end || ++count > 24) return false;
        auto name = lower(buffer_.substr(start, colon - start));
        if (name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos || request_.headers.count(name)) return false;
        auto value = trim(buffer_.substr(colon + 1, end - colon - 1));
        for (unsigned char c : value) if (c < 32 || c == 127) return false;
        request_.headers.emplace(name, value); start = end + 2;
    }
    if (!request_.headers.count("host") || request_.headers.count("transfer-encoding")) return false;
    auto length = header(request_, "content-length");
    if (!length.empty()) {
        if (length.size() > 4) return false;
        for (char c : length) { if (c < '0' || c > '9') return false; body_size_ = body_size_ * 10 + c - '0'; }
        if (body_size_ > 8192) return false;
    } else if (request_.method == "POST") return false;
    if (request_.method == "GET" && body_size_) return false;
    return true;
}
bool SetupRequestParser::feed(const char* bytes, std::size_t count) {
    if (failed_ || complete_) return false;
    for (std::size_t i = 0; i < count; ++i) {
        if (complete_) { failed_ = true; return false; }
        if (!headers_) {
            buffer_ += bytes[i];
            if (buffer_.size() > 4096 || bytes[i] == '\0') { failed_ = true; return false; }
            if (buffer_.size() >= 4 && buffer_.compare(buffer_.size() - 4, 4, "\r\n\r\n") == 0) {
                if (!parse_headers()) { failed_ = true; return false; }
                headers_ = true; buffer_.clear(); complete_ = body_size_ == 0;
            }
        } else {
            request_.body += bytes[i]; complete_ = request_.body.size() == body_size_;
        }
    }
    return true;
}
bool SetupApi::host_allowed(const std::string& input) const {
    auto host = lower(input);
    if (host.size() > 3 && host.substr(host.size() - 3) == ":80") host.resize(host.size() - 3);
    return host == "planeslate.local" || (!local_hostname.empty() && host == local_hostname+".local") ||
        (!previous_hostname.empty() && host == previous_hostname+".local") ||
        (!nfc_hostname.empty() && host == nfc_hostname+".local") ||
        (provisioning_.ap_active() && host == "192.168.4.1") || (!provisioning_.address().empty() && host == provisioning_.address());
}
SetupResponse SetupApi::status() const {
    detail::BudgetAllocator allocator(128*1024,true);JsonDocument doc(&allocator);
    write_plus_preferences(doc,settings_);
    doc["product"] = product_.name; doc["product_id"] = product_.id; doc["version"] = firmware_version; doc["simulation"] = simulation;
    doc["device_name"]=settings_.device_name;doc["mdns_ready"]=mdns_ready;
    doc["local_hostname"]=local_hostname.empty()?"":local_hostname+".local";
    doc["local_webui_url"]=local_hostname.empty()?"":"http://"+local_hostname+".local/";
    doc["nfc_url"]=nfc_hostname.empty()?"":"http://"+nfc_hostname+".local/";
    doc["phase"] = provisioning_.phase(); doc["setup_hotspot"] = provisioning_.ap_active(); doc["address"] = provisioning_.address();
    doc["storage_error"] = storage_ == ReadStatus::error;
    doc["request_key"] = nonce_; doc["ssid"] = settings_.ssid; doc["password_saved"] = !settings_.password.empty();
    doc["location_name"] = settings_.location_name; doc["timezone"] = settings_.timezone;
    doc["timezone_name"] = settings_.timezone_name;
    if (settings_.location) { doc["latitude"] = settings_.location->latitude; doc["longitude"] = settings_.location->longitude; }
    else { doc["latitude"] = nullptr; doc["longitude"] = nullptr; }
    doc["language"]=settings_.language;doc["missing_reporting"]=settings_.missing_reporting;
    doc["mode"]=mode_key(settings_.mode);doc["tracking_flight"]=settings_.tracking_flight;
    auto enabled=doc["screen_enabled"].to<JsonArray>();for(auto flag:settings_.screen_enabled)enabled.add(flag);
    auto tracking_enabled=doc["tracking_screen_enabled"].to<JsonArray>();for(auto flag:settings_.tracking_screen_enabled)tracking_enabled.add(flag);
    auto tracking_seconds=doc["tracking_screen_seconds"].to<JsonArray>();for(auto seconds:settings_.tracking_screen_seconds)tracking_seconds.add(seconds);
    doc["show_airline_logos"]=settings_.show_airline_logos;
    doc["auto_catalog_updates"]=settings_.auto_catalog_updates;doc["auto_asset_updates"]=settings_.auto_asset_updates;
    doc["auto_firmware_checks"]=settings_.auto_firmware_checks;
    doc["brightness"]=settings_.brightness;doc["auto_rotate"]=settings_.auto_rotate;doc["show_ground"]=settings_.show_ground;
    auto seconds=doc["screen_seconds"].to<JsonArray>();for(auto duration:settings_.screen_seconds)seconds.add(duration);
    doc["display_theme"]=supported_display_theme(settings_.display_theme);
    doc["screen_rotation"]=settings_.screen_rotation;
    doc["radius_km"]=static_cast<unsigned>(settings_.radius);
    doc["clock_enabled"]=settings_.clock_enabled;
    doc["clock_permanent"]=settings_.clock_permanent;
    doc["clock_24h"]=settings_.clock_24h;
    doc["clock_date"]=settings_.clock_date;
    doc["clock_weekday"]=settings_.clock_weekday;
    doc["clock_seconds"]=settings_.clock_seconds;
    doc["clock_duration"]=settings_.clock_duration;doc["clock_style"]=supported_clock_style(settings_.clock_style,product_.width);
    auto clock_styles=doc["clock_styles"].to<JsonArray>();clock_styles.add("split-flap");clock_styles.add("digital");if(product_.width!=1280)clock_styles.add("analog");
    detail::write_night_settings(doc,settings_.night);
    doc["tracking_radius_km"]=static_cast<unsigned>(settings_.tracking_radius);
    doc["tracking_show_other_aircraft"]=settings_.tracking_show_other_aircraft;
    doc["map_touch_enabled"]=settings_.map_touch_enabled;doc["map_return_seconds"]=settings_.map_return_seconds;
    auto airport_categories=doc["airport_categories"].to<JsonArray>();for(bool flag:settings_.airport_categories)airport_categories.add(flag);
    if(product_.layout==Layout::large)doc["show_radar_runways"]=settings_.show_radar_runways;
    doc["radar_prediction"]=settings_.radar_prediction;
    doc["show_airports"]=settings_.show_airports;doc["show_aircraft_trails"]=settings_.show_aircraft_trails;doc["altitude_trail_colors"]=settings_.altitude_trail_colors;
    doc["rain_radar_enabled"]=settings_.rain_radar_enabled;
    doc["rain_radar_opacity"]=settings_.rain_radar_opacity;doc["rain_radar_color"]=settings_.rain_radar_color;
    doc["map_style"]=settings_.map_style;doc["radar_symbol_style"]=settings_.radar_symbol_style;
    doc["exclude_nearest_airport"]=settings_.exclude_nearest_airport;
    doc["today_over_enabled"]=settings_.today_over_enabled;doc["today_over_seconds"]=settings_.today_over_seconds;
    doc["weather_enabled"]=settings_.weather_enabled;doc["weather_rotate"]=settings_.weather_rotate;doc["weather_coordinates"]=settings_.weather_coordinates;doc["weather_hourly"]=settings_.weather_hourly;doc["weather_sun"]=settings_.weather_sun;doc["weather_update_minutes"]=settings_.weather_update_minutes;doc["weather_screen_seconds"]=settings_.weather_screen_seconds;doc["weather_key_active"]=!settings_.weather_api_key.empty();
    doc["show_aircraft_labels"]=settings_.show_aircraft_labels;doc["show_label_altitude"]=settings_.show_label_altitude;doc["show_radar_rings"]=settings_.show_radar_rings;doc["selected_card_expanded"]=settings_.selected_card_expanded;
    doc["carto_key_active"]=!settings_.carto_api_key.empty();doc["stadia_key_active"]=!settings_.stadia_api_key.empty();
    const bool map_key_missing=(stadia_style(settings_.map_style)?settings_.stadia_api_key:settings_.carto_api_key).empty();
    doc["map_fallback"]=settings_.map_style!="osm"&&(map_key_missing||diagnostics.map_fallback);
    doc["map_effective_style"]=settings_.map_style=="osm"||map_key_missing||diagnostics.map_fallback?"osm":settings_.map_style;
    doc["map_error"]=diagnostics.map_error;
    doc["altitude_filter_enabled"]=settings_.altitude_filter.enabled;
    doc["altitude_filter_min_m"]=settings_.altitude_filter.minimum_m;
    doc["altitude_filter_max_m"]=settings_.altitude_filter.maximum_m;
    doc["aircraft_selection"]=settings_.aircraft_selection==SelectionMode::interesting?"interesting":"closest";
    write_look_preferences(doc.as<JsonObject>(),settings_.interest);
    auto radar=doc["radar_categories"].to<JsonArray>();for(const auto& category:radar_categories){auto row=radar.add<JsonObject>();row["id"]=category.id;row["name"]=category.name;}
    auto special=doc["available_special_categories"].to<JsonArray>();for(const auto* category:special_categories)special.add(category);
    doc["interest_enabled"]=settings_.interest.enabled;doc["look_outside_enabled"]=settings_.interest.look_outside;
    doc["look_outside_distance_km"]=settings_.interest.look_distance_km;doc["look_outside_altitude_m"]=settings_.interest.look_altitude_m;
    doc["temperature_fahrenheit"]=settings_.temperature_fahrenheit;doc["imperial"]=settings_.imperial;doc["speed_knots"]=settings_.speed_knots;
    doc["receiver_mode"]=settings_.receiver_mode;doc["receiver_url"]=settings_.receiver_url;
    doc["adsb_enabled"]=settings_.adsb_enabled;
    doc["ogn_source"]=settings_.ogn.source;doc["ogn_protocol"]=settings_.ogn.protocol;doc["ogn_receiver"]=settings_.ogn.receiver;
    doc["flight_data_prefer_flarm"]=settings_.ogn.prefer_flarm;
    doc["ogn_enabled"]=settings_.ogn.enabled;doc["ogn_radius_km"]=settings_.ogn.radius;
    doc["ogn_gliders"]=settings_.ogn.gliders;doc["ogn_other"]=settings_.ogn.other;doc["ogn_merge"]=settings_.ogn.merge;
    auto ogn=doc["ogn"].to<JsonObject>();write_ogn_health(ogn,diagnostics.ogn,health.facts().uptime);
    doc["provider"] = "adsb_lol"; doc["sd_status"] = diagnostics.sd;
    doc["radar_tiles_loaded"]=diagnostics.map_loaded;doc["radar_tiles_expected"]=diagnostics.map_expected;doc["map_tiles_downloaded"]=diagnostics.map_downloaded;
    doc["map_sd_cache_hits"]=diagnostics.map_sd_hits;doc["map_sd_cache_writes"]=diagnostics.map_sd_writes;
    doc["livery_status"] = diagnostics.livery;
    doc["livery_image_ready"] = diagnostics.livery_image;
    doc["selected_registration"]=diagnostics.selected_registration;doc["selected_icao24"]=diagnostics.selected_icao24;
    doc["selected_source"]=diagnostics.selected_source;
    doc["traffic_updates"]=diagnostics.traffic_updates;doc["traffic_refresh_ms"]=settings_.receiver_mode=="external"?30000:1000;
    if(diagnostics.traffic_sample_ms)doc["traffic_sample_ms"]=*diagnostics.traffic_sample_ms;else doc["traffic_sample_ms"]=nullptr;
    doc["selected_type"] = diagnostics.selected_type;doc["selected_airline"] = diagnostics.selected_airline;
    if(diagnostics.traffic_age_seconds)doc["traffic_age_seconds"] = *diagnostics.traffic_age_seconds;else doc["traffic_age_seconds"] = nullptr;
    doc["traffic_last_attempt_ok"] = diagnostics.traffic_last_attempt_ok;
    doc["traffic_status"] = diagnostics.traffic; doc["today_status"] = diagnostics.today;
    doc["missing_airline_entries"]=diagnostics.missing_airline_entries;
    doc["missing_airline_evictions"]=diagnostics.missing_airline_evictions;
    doc["missing_airline_attempts"]=diagnostics.missing_airline_attempts;
    doc["missing_airline_http"]=diagnostics.missing_airline_http;
    doc["missing_airline_state"]=diagnostics.missing_airline_state;
    doc["aircraft_count"] = diagnostics.aircraft;
    doc["display_status"] = diagnostics.display;
    if(status_extension)status_extension(doc.as<JsonObject>());
    if(doc.overflowed())return error(503,"Status unavailable: insufficient memory");
    // Larger than the pinned SDK's 4 KiB internal-malloc preference. Avoid
    // growing the response through a succession of small internal allocations.
    std::string body;body.reserve(std::max<std::size_t>(16384,measureJson(doc)));
    serializeJson(doc,body);
    if(status_observer)status_observer();
    return {200,std::move(body)};
}
std::optional<std::string> SetupApi::usb_preferences(const std::string& wire,Millis now) {
    if(wire.size()>10000)return {};
    JsonDocument input;
    if(deserializeJson(input,wire)||!input.is<JsonObject>())return {};
    const auto op=input["op"].as<std::string>();
    if(op!="preferences"&&op!="setup")return {};
    JsonDocument reply;reply["id"]=input["id"];reply["ok"]=false;
    auto fail=[&](const char* why){reply["error"]=why;return std::optional<std::string>(json(reply));};
    if(!input["id"].is<unsigned>())return fail("Invalid request id");
    if(op=="setup"){
        for(JsonPairConst item:input.as<JsonObjectConst>()){
            std::string key=item.key().c_str();if(key!="id"&&key!="op"&&key!="path"&&key!="body")return fail("Unknown USB setup field");
        }
        if(!input["path"].is<const char*>())return fail("Invalid USB setup action");
        const auto path=input["path"].as<std::string>();
        SetupResponse response;
        if(path=="/api/status"){
            if(!input["body"].isUnbound())return fail("Status does not accept settings");
            response=status();
        }else{
            const bool diagnostic=path=="/api/content-update"||path=="/api/health";
            if(path!="/api/device-timezones"&&path!="/api/settings"&&path!="/api/wifi-scan"&&!diagnostic)return fail("Unsupported USB setup action");
            if(!input["body"].is<JsonObject>())return fail("Invalid USB setup body");
            // Read-only diagnostics remain available when the network is stuck.
            // Physical USB does not gain install, restart or health-audit actions.
            if(diagnostic&&(input["body"].size()!=1||input["body"]["op"]!="status"))return fail("USB diagnostics are read-only");
            // Physical USB is the authorization boundary. Reuse all HTTP
            // validation and atomic saves; the HTTP nonce is never exported.
            std::string request_body;serializeJson(input["body"],request_body);
            SetupRequest request{"POST",path,request_body,{{"host","planeslate.local"},{"content-type","application/json"},{"x-planeslate-request",nonce_}}};
            response=handle(request,now);
        }
        JsonDocument body;
        if(deserializeJson(body,response.body))return fail("Invalid setup response");
        if(path=="/api/status"){
            body.remove("request_key");body.remove("password");body.remove("carto_api_key");body.remove("stadia_api_key");
            body["usb_setup_protocol"]=1;
        }
        reply["ok"]=true;reply["status"]=response.status;reply["body"].set(body.as<JsonVariantConst>());
        return json(reply);
    }
    for(JsonPairConst item:input.as<JsonObjectConst>()){
        std::string key=item.key().c_str();
        if(key!="id"&&key!="op"&&key!="missing_reporting")return fail("Unknown preference");
    }
    if(storage_==ReadStatus::error)return fail("Saved settings cannot be read");
    if(restart_at_)return fail("Device restarting");
    if(!input["missing_reporting"].isUnbound()){
        if(!input["missing_reporting"].is<bool>())return fail("Invalid reporting choice");
        Settings candidate=settings_;candidate.missing_reporting=input["missing_reporting"].as<bool>();
        if(!store_.save(candidate)){storage_=ReadStatus::error;return fail("Preference was not confirmed saved");}
        settings_=std::move(candidate);storage_=ReadStatus::ok;
    }
    reply["ok"]=true;reply["missing_reporting"]=settings_.missing_reporting;
    return json(reply);
}
SetupResponse SetupApi::handle(const SetupRequest& request, Millis now) {
    if (!host_allowed(header(request, "host"))) return error(403, "Use the local WebUI name or the device IP address.");
    if (request.method == "GET" && request.path == "/api/status") return status();
    if (request.method != "POST") return error(405, "This action needs a POST request.");
    auto origin = header(request, "origin");
    if ((!origin.empty() && origin != "http://" + header(request, "host")) || nonce_.empty() || header(request, "x-planeslate-request") != nonce_)
        return error(403, "Reload this page before trying again.");
    if (header(request, "content-type") != "application/json" || request.body.size() > 8192) return error(400, "Invalid request format.");
    return dispatch(request.path,request.body,now,false);
}
SetupResponse SetupApi::device_action(const std::string& path,const std::string& body,Millis now) {
    if(path!="/api/settings"&&path!="/api/wifi-scan"&&path!="/api/restart"&&path!="/api/reset"&&
       path!="/api/firmware-update"&&path!="/api/content-update"&&path!="/api/health")
        return error(404,"Unknown device action.");
    return dispatch(path,body,now,true);
}
SetupResponse SetupApi::dispatch(const std::string& path,const std::string& body,Millis now,bool on_device) {
    if(body.size()>8192) return error(400,"Invalid request format.");
    detail::BudgetAllocator allocator(65536); JsonDocument doc(&allocator);
    if (!detail::parse(doc, body) || !doc.is<JsonObject>()) return error(400, "Invalid request data.");
    if (restart_at_) return error(409, "The device is restarting.");
    if(maintenance_busy&&maintenance_busy()&&!((path=="/api/firmware-update"||path=="/api/update-all"||path=="/api/content-update")&&doc["op"]=="status"))
        return error(409,"Firmware update busy");
    if(on_device&&path=="/api/device-timezones"){
        if(doc.size()!=1||!doc["q"].is<const char*>())return error(400,"Invalid timezone query.");
        auto query=doc["q"].as<std::string>();
        const auto lower=[](std::string value){
            for(char& c:value)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
            return value;
        };
        query=lower(std::move(query));
        if(query.empty()||query.size()>96)return error(400,"Enter part of a timezone name.");
        doc.clear();auto names=doc.to<JsonArray>();
        for(const auto& zone:setup_timezones){
            if(lower(zone.name).find(query)==std::string::npos)continue;
            names.add(zone.name);
            if(names.size()==72)break;
        }
        return {200,json(doc)};
    }
    if(path=="/api/health"){
        if(doc.size()!=1||!doc["op"].is<const char*>())return error(400,"Invalid health request.");
        const auto op=doc["op"].as<std::string>();
        if(op!="status"&&op!="audit"&&op!="export")return error(400,"Invalid health action.");
        if(op=="audit"&&health.facts().maintenance)return error(409,"Wait until installation is complete.");
        if(op=="audit")health.run(AuditTrigger::manual);
        return {200,health.json(product_,op=="export",diagnostics.ogn)};
    }
    if(path=="/api/map-preview"){
        if(doc["op"]=="result"){
            if(doc.size()!=2||!doc["id"].is<unsigned>()||doc["id"].as<unsigned>()==0)return error(400,"Invalid map preview request.");
            return map_preview_result?map_preview_result(doc["id"]):error(503,"Map preview unavailable.");
        }
        if(doc.size()!=5||doc["op"]!="start"||!doc["style"].is<const char*>()||!doc["z"].is<unsigned>()||!doc["x"].is<unsigned>()||!doc["y"].is<unsigned>())return error(400,"Invalid map preview request.");
        const auto style=doc["style"].as<std::string>();const unsigned z=doc["z"],x=doc["x"],y=doc["y"];
        if(!valid_map_style(style)||style=="osm"||z>16||x>=(1u<<z)||y>=(1u<<z))return error(400,"Invalid map preview request.");
        const auto& key=stadia_style(style)?settings_.stadia_api_key:settings_.carto_api_key;
        if(key.empty())return error(409,"Save your map provider key before previewing.");
        return map_preview_start?map_preview_start(style,key,z,x,y):error(503,"Map preview unavailable.");
    }
    if(path=="/api/today-poster"){
        if(doc.size()!=0)return error(400,"Invalid poster request.");
        return today_poster_action?today_poster_action():error(503,"Poster unavailable.");
    }
    if(path=="/api/display-frame"){
        if(doc.size()!=0)return error(400,"Invalid display request.");
        return display_action?display_action():error(503,"Display preview unavailable.");
    }
    if(path=="/api/route-profile")return route_profile_action?route_profile_action(body):error(503,"Route profiling unavailable.");
    if(path=="/api/livery-profile")return livery_profile_action?livery_profile_action(body):error(503,"Livery profiling unavailable.");
    if(path=="/api/places"||path=="/api/airports"){
        if(doc.size()!=1||!doc["q"].is<const char*>())return error(400,"Invalid place query.");
        auto query=doc["q"].as<std::string>();
        if(query.size()<2||query.size()>80)return error(400,"Invalid place query.");
        for(unsigned char c:query)if(c<32||c==127)return error(400,"Invalid place query.");
        const auto& action=path=="/api/airports"?airports_action:places_action;
        if(!action)return error(503,"Place search unavailable.");
        return action(query);
    }
    if(path=="/api/update-all"&&update_all_action)return update_all_action(body);
    if(path=="/api/private-livery")return private_livery_action?private_livery_action(body):error(503,"Private livery upload unavailable");
    if(path=="/api/private-livery-types"){
        if(doc.size()!=0)return error(400,"Invalid aircraft type request");
        return private_livery_types_action?private_livery_types_action():error(503,"Aircraft type list unavailable");
    }
    if(path=="/api/content-update"&&content_action)return content_action(body);
    if(path=="/api/firmware-update"&&firmware_action)return firmware_action(body);
    if(path=="/api/livery-update" && livery_action) return livery_action(body);
    if(path=="/api/catalog-update" && catalog_action) return catalog_action(body);
    if(path=="/api/wifi-scan"){
        if(!doc["start"].is<bool>()||doc.size()!=1)return error(400,"Invalid scan request.");
        auto scan=normalized_scan(provisioning_.scan(doc["start"].as<bool>(),now));
        doc.clear();doc["state"]=scan.state;doc["message"]=scan.message;auto rows=doc["networks"].to<JsonArray>();
        for(const auto& network:scan.networks){auto item=rows.add<JsonObject>();item["ssid"]=network.ssid;item["rssi"]=network.rssi;item["secured"]=network.secured;}
        return {200,json(doc)};
    }
    if (path == "/api/restart") { restart_at_ = now + 1000; return {200, "{\"message\":\"Restarting. Reopen planeslate.local in a moment.\"}"}; }
    if (path == "/api/reset") {
        if (doc["confirm"] != "RESET") return error(400, "Confirm the settings reset first.");
        if (!store_.reset()) { storage_ = ReadStatus::error; return error(503, "Settings could not be fully reset. Please retry."); }
        settings_ = {}; storage_ = ReadStatus::missing; restart_at_ = now + 1000;
        return {200, "{\"message\":\"Settings cleared. Rejoin PLANESLATE-Setup after restart.\"}"};
    }
    if (path != "/api/settings") return error(404, "Unknown action.");
    if (storage_ == ReadStatus::error) return error(409, "Saved settings could not be read. Reset settings explicitly before replacing them.");
    const bool partial_settings=on_device||(doc.size()==1&&!doc["auto_firmware_checks"].isUnbound());
    for (JsonPairConst item : doc.as<JsonObjectConst>()) {
        const std::string key = item.key().c_str();
        if(plus_preference_key(key))continue;
        if(product_.layout==Layout::large&&key=="show_radar_runways")continue;
        if(key=="radar_prediction")continue;
        if(key=="altitude_filter_enabled"||key=="altitude_filter_min_m"||key=="altitude_filter_max_m")continue;
        if(key=="exclude_nearest_airport"||key=="show_aircraft_labels"||key=="show_label_altitude"||key=="show_radar_rings"||key=="selected_card_expanded")continue;
        if(product_.layout==Layout::large&&(key=="airport_mode_code"||key=="airport_screen_enabled"||key=="airport_screen_seconds"))continue;
        if(key=="adsb_enabled"||key=="receiver_mode"||key=="receiver_url"||key=="ogn_enabled"||key=="ogn_source"||
           key=="ogn_protocol"||key=="ogn_receiver"||key=="ogn_radius_km"||key=="ogn_gliders"||key=="ogn_other"||
           key=="ogn_merge"||key=="flight_data_prefer_flarm")continue;
        if(key=="today_over_enabled"||key=="today_over_seconds")continue;
        if(key=="weather_enabled"||key=="weather_rotate"||key=="weather_coordinates"||key=="weather_hourly"||key=="weather_sun"||key=="weather_update_minutes"||key=="weather_screen_seconds"||key=="weather_api_key"||key=="rain_radar_enabled"||key=="rain_radar_opacity"||key=="rain_radar_color")continue;
        if (key != "night_enabled" && key != "night_start" && key != "night_end" && key != "night_behavior" && key != "night_brightness" && key != "show_airports" && key != "airport_categories" && key != "show_aircraft_trails" && key != "altitude_trail_colors" && key != "radar_symbol_style" && key != "custom_interests" && key != "interest_weights" && key != "watchlist" && key != "special_enabled" && key != "special_category_mode" && key != "special_categories" && key != "map_style" && key != "carto_api_key" && key != "stadia_api_key" && key != "mode" && key != "tracking_flight" && key != "clock_enabled" && key != "clock_permanent" && key != "clock_24h" && key != "clock_date" && key != "clock_weekday" && key != "clock_seconds" && key != "display_theme" && key != "clock_style" && key != "clock_duration" && key != "tracking_radius_km" && key != "tracking_show_other_aircraft" && key != "brightness" && key != "temperature_fahrenheit" && key != "imperial" && key != "speed_knots" && key != "screen_rotation" && key != "auto_rotate" && key != "auto_catalog_updates" && key != "auto_asset_updates" && key != "auto_firmware_checks" && key != "show_airline_logos" && key != "show_special_highlights" && key != "special_aircraft_priority" && key != "show_ground" && key != "screen_seconds" && key != "screen_enabled" && key != "tracking_screen_enabled" && key != "tracking_screen_seconds" && key != "look_outside_mode" && key != "look_outside_categories" && key != "look_outside_types" && key != "look_outside_airlines" && key != "look_outside_families" && key != "radius_km" && key != "map_touch_enabled" && key != "map_return_seconds" && key != "aircraft_selection" && key != "interest_enabled" && key != "look_outside_enabled" && key != "look_outside_distance_km" && key != "look_outside_altitude_m" && key != "device_name" && key != "language" && key != "missing_reporting" && key != "ssid" && key != "password" && key != "open_network" && key != "location_name" && key != "latitude" && key != "longitude" && key != "timezone" && key != "timezone_name" && key != "provider")
            return error(400, "Unknown setting.");
    }
    if (!partial_settings && (!doc["ssid"].is<const char*>() || !doc["open_network"].is<bool>() || !doc["location_name"].is<const char*>() || !doc["timezone"].is<const char*>() || !doc["timezone_name"].is<const char*>() ||
        !doc["latitude"].is<double>() || !doc["longitude"].is<double>() || doc["provider"] != "adsb_lol")) return error(400, "Complete Wi-Fi, location and timezone first.");
    Settings candidate = settings_;
    const auto read_ogn_flag=[&](const char* key,bool& field){
        if(doc[key].isUnbound())return true;
        if(!doc[key].is<bool>())return false;
        field=doc[key].as<bool>();return true;
    };
    if(!read_ogn_flag("adsb_enabled",candidate.adsb_enabled)||!read_ogn_flag("flight_data_prefer_flarm",candidate.ogn.prefer_flarm)||
       !read_ogn_flag("ogn_enabled",candidate.ogn.enabled)||!read_ogn_flag("ogn_gliders",candidate.ogn.gliders)||
       !read_ogn_flag("ogn_other",candidate.ogn.other)||!read_ogn_flag("ogn_merge",candidate.ogn.merge))
        return error(400,"Invalid OGN setting.");
    if(!doc["ogn_radius_km"].isUnbound()){
        if(!doc["ogn_radius_km"].is<unsigned>())return error(400,"Invalid OGN radius.");
        candidate.ogn.radius=doc["ogn_radius_km"].as<unsigned>();
    }
    if(candidate.ogn.radius<25||candidate.ogn.radius>250||candidate.ogn.radius%25)
        return error(400,"OGN radius must be 25–250 km in steps of 25 km.");
    for(const char* key:{"ogn_source","ogn_protocol","ogn_receiver"})if(!doc[key].isUnbound()&&!doc[key].is<const char*>())
        return error(400,"Invalid FLARM receiver setting.");
    if(!doc["ogn_source"].isUnbound())candidate.ogn.source=doc["ogn_source"].as<std::string>();
    if(!doc["ogn_protocol"].isUnbound())candidate.ogn.protocol=doc["ogn_protocol"].as<std::string>();
    if(!doc["ogn_receiver"].isUnbound())candidate.ogn.receiver=doc["ogn_receiver"].as<std::string>();
    if(!candidate.ogn.valid())return error(400,"Enter a valid address or listening port for the selected FLARM receiver.");
    if(!candidate.adsb_enabled&&!candidate.ogn.enabled)return error(400,"Select at least one flight data source.");
    for(const char* key:{"receiver_mode","receiver_url"})if(!doc[key].isUnbound()&&!doc[key].is<const char*>())return error(400,"Invalid ADS-B receiver setting.");
    if(!doc["receiver_mode"].isUnbound())candidate.receiver_mode=doc["receiver_mode"].as<std::string>();
    if(!doc["receiver_url"].isUnbound())candidate.receiver_url=doc["receiver_url"].as<std::string>();
    if((candidate.receiver_mode!="external"&&candidate.receiver_mode!="only"&&candidate.receiver_mode!="hybrid")||(!candidate.receiver_url.empty()&&!valid_receiver_url(candidate.receiver_url))||(candidate.receiver_mode!="external"&&candidate.receiver_url.empty()))return error(400,"Enter a valid ADS-B receiver JSON URL.");
    if(!apply_plus_preferences(doc.as<JsonVariantConst>(),candidate))return error(400,"Invalid extended screen preference.");
    if(!doc["today_over_enabled"].isUnbound()){
        if(!doc["today_over_enabled"].is<bool>())return error(400,"Invalid Today over setting.");
        candidate.today_over_enabled=doc["today_over_enabled"].as<bool>();
    }
    if(!doc["today_over_seconds"].isUnbound()){
        if(!doc["today_over_seconds"].is<unsigned>())return error(400,"Invalid Today over duration.");
        candidate.today_over_seconds=doc["today_over_seconds"].as<unsigned>();
    }
    for(const char* key:{"weather_enabled","weather_rotate","weather_coordinates","weather_hourly","weather_sun","rain_radar_enabled"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return error(400,"Invalid weather preference.");
    if(!doc["rain_radar_enabled"].isUnbound())candidate.rain_radar_enabled=doc["rain_radar_enabled"].as<bool>();
    for(const char* key:{"rain_radar_opacity","rain_radar_color"})if(!doc[key].isUnbound()&&!doc[key].is<unsigned>())return error(400,"Invalid weather radar preference.");
    if(!doc["rain_radar_opacity"].isUnbound())candidate.rain_radar_opacity=doc["rain_radar_opacity"].as<unsigned>();
    if(!doc["rain_radar_color"].isUnbound())candidate.rain_radar_color=doc["rain_radar_color"].as<unsigned>();
    if(candidate.rain_radar_opacity>100||candidate.rain_radar_opacity%5||candidate.rain_radar_color>255)return error(400,"Invalid weather radar preference.");
    if(!doc["weather_enabled"].isUnbound())candidate.weather_enabled=doc["weather_enabled"].as<bool>();
    if(!doc["weather_rotate"].isUnbound())candidate.weather_rotate=doc["weather_rotate"].as<bool>();
    if(!doc["weather_coordinates"].isUnbound())candidate.weather_coordinates=doc["weather_coordinates"].as<bool>();
    if(!doc["weather_hourly"].isUnbound())candidate.weather_hourly=doc["weather_hourly"].as<bool>();
    if(!doc["weather_sun"].isUnbound())candidate.weather_sun=doc["weather_sun"].as<bool>();
    if(!doc["weather_update_minutes"].isUnbound()){if(!doc["weather_update_minutes"].is<unsigned>())return error(400,"Invalid weather interval.");candidate.weather_update_minutes=doc["weather_update_minutes"].as<unsigned>();}
    if(!doc["weather_screen_seconds"].isUnbound()){if(!doc["weather_screen_seconds"].is<unsigned>())return error(400,"Invalid weather duration.");candidate.weather_screen_seconds=doc["weather_screen_seconds"].as<unsigned>();}
    if(!doc["weather_api_key"].isUnbound()){if(!doc["weather_api_key"].is<const char*>())return error(400,"Invalid weather key.");candidate.weather_api_key=doc["weather_api_key"].as<std::string>();}
    for(const char* key:{"show_aircraft_labels","show_label_altitude","show_radar_rings","selected_card_expanded"})if(!doc[key].isUnbound()&&!doc[key].is<bool>())return error(400,"Invalid radar display preference.");
    if(!doc["show_aircraft_labels"].isUnbound())candidate.show_aircraft_labels=doc["show_aircraft_labels"].as<bool>();
    if(!doc["show_label_altitude"].isUnbound())candidate.show_label_altitude=doc["show_label_altitude"].as<bool>();
    if(!doc["show_radar_rings"].isUnbound())candidate.show_radar_rings=doc["show_radar_rings"].as<bool>();
    if(!doc["selected_card_expanded"].isUnbound())candidate.selected_card_expanded=doc["selected_card_expanded"].as<bool>();
    if(!doc["exclude_nearest_airport"].isUnbound()){
        if(!doc["exclude_nearest_airport"].is<bool>())return error(400,"Invalid nearest-airport exclusion.");
        candidate.exclude_nearest_airport=doc["exclude_nearest_airport"].as<bool>();
    }
    if(!doc["map_style"].isUnbound()) {
        if(!doc["map_style"].is<const char*>()||!valid_map_style(doc["map_style"].as<std::string>()))return error(400,"Invalid map style.");
        candidate.map_style=doc["map_style"].as<std::string>();
        if(candidate.map_style!=settings_.map_style)candidate.deferred_map_style.clear();
    }
    if(!doc["radar_symbol_style"].isUnbound()){if(!doc["radar_symbol_style"].is<const char*>())return error(400,"Invalid radar style.");candidate.radar_symbol_style=doc["radar_symbol_style"].as<std::string>();}
    if(!doc["carto_api_key"].isUnbound()) {
        if(!doc["carto_api_key"].is<const char*>()||!valid_carto_key(doc["carto_api_key"].as<std::string>()))return error(400,"Invalid CARTO key.");
        candidate.carto_api_key=doc["carto_api_key"].as<std::string>();
    }
    if(!doc["stadia_api_key"].isUnbound()) {
        if(!doc["stadia_api_key"].is<const char*>()||!valid_carto_key(doc["stadia_api_key"].as<std::string>()))return error(400,"Invalid Stadia key.");
        candidate.stadia_api_key=doc["stadia_api_key"].as<std::string>();
    }
    if(!doc["mode"].isUnbound()) {
        if(doc["mode"]=="local")candidate.mode=Mode::local;
        else if(doc["mode"]=="tracking")candidate.mode=Mode::tracking;
        else return error(400,"Invalid display settings.");
    }
    if(!doc["clock_enabled"].isUnbound()){if(!doc["clock_enabled"].is<bool>())return error(400,"Invalid clock setting.");candidate.clock_enabled=doc["clock_enabled"].as<bool>();}
    if(!doc["clock_permanent"].isUnbound()){if(!doc["clock_permanent"].is<bool>())return error(400,"Invalid clock setting.");candidate.clock_permanent=doc["clock_permanent"].as<bool>();}
    if(!doc["clock_24h"].isUnbound()){if(!doc["clock_24h"].is<bool>())return error(400,"Invalid clock setting.");candidate.clock_24h=doc["clock_24h"].as<bool>();}
    if(!doc["clock_date"].isUnbound()){if(!doc["clock_date"].is<bool>())return error(400,"Invalid clock setting.");candidate.clock_date=doc["clock_date"].as<bool>();}
    if(!doc["clock_weekday"].isUnbound()){if(!doc["clock_weekday"].is<bool>())return error(400,"Invalid clock setting.");candidate.clock_weekday=doc["clock_weekday"].as<bool>();}
    if(!doc["clock_seconds"].isUnbound()){if(!doc["clock_seconds"].is<bool>())return error(400,"Invalid clock setting.");candidate.clock_seconds=doc["clock_seconds"].as<bool>();}
    if(!doc["clock_duration"].isUnbound()){if(!doc["clock_duration"].is<unsigned>())return error(400,"Invalid clock setting.");candidate.clock_duration=doc["clock_duration"].as<unsigned>();}
    if(!doc["display_theme"].isUnbound()){if(!doc["display_theme"].is<const char*>())return error(400,"Invalid display theme.");candidate.display_theme=doc["display_theme"].as<std::string>();if(!valid_display_theme(candidate.display_theme))return error(400,"Invalid display theme.");}
    if(!doc["clock_style"].isUnbound()){if(!doc["clock_style"].is<const char*>())return error(400,"Invalid clock setting.");candidate.clock_style=doc["clock_style"].as<std::string>();if(!valid_clock_style(candidate.clock_style))return error(400,"Invalid clock design.");}
    if(!detail::read_night_settings(doc.as<JsonVariantConst>(),candidate.night))return error(400,"Check night mode times, behavior and brightness. Start and end must differ.");
    if(!doc["tracking_flight"].isUnbound()) {
        if(!doc["tracking_flight"].is<const char*>())return error(400,"Invalid display settings.");
        candidate.tracking_flight=doc["tracking_flight"].as<std::string>();
    }
    for(const char* key:{"screen_enabled","tracking_screen_enabled","tracking_screen_seconds"}) {
        if(doc[key].isUnbound())continue;
        if(!doc[key].is<JsonArray>()||doc[key].size()!=3)return error(400,"Invalid display settings.");
        for(unsigned i=0;i<3;++i) {
            if(std::string(key)=="tracking_screen_seconds") {
                if(!doc[key][i].is<unsigned>())return error(400,"Invalid display settings.");
                candidate.tracking_screen_seconds[i]=doc[key][i].as<unsigned>();
            }else {
                if(!doc[key][i].is<bool>())return error(400,"Invalid display settings.");
                (std::string(key)=="screen_enabled"?candidate.screen_enabled:candidate.tracking_screen_enabled)[i]=doc[key][i].as<bool>();
            }
        }
    }
    if(!doc["airport_categories"].isUnbound()){
        const auto flags=doc["airport_categories"];
        if(!flags.is<JsonArray>()||flags.size()!=candidate.airport_categories.size())return error(400,"Invalid airport categories.");
        for(unsigned i=0;i<candidate.airport_categories.size();++i){if(!flags[i].is<bool>())return error(400,"Invalid airport category.");candidate.airport_categories[i]=flags[i].as<bool>();}
    }
    if(!doc["show_radar_runways"].isUnbound()){
        if(!doc["show_radar_runways"].is<bool>())return error(400,"Invalid runway display setting.");
        candidate.show_radar_runways=doc["show_radar_runways"].as<bool>();
    }
    if(!doc["radar_prediction"].isUnbound()){
        if(!doc["radar_prediction"].is<bool>())return error(400,"Invalid radar prediction setting.");
        candidate.radar_prediction=doc["radar_prediction"].as<bool>();
    }
    for(const char* key:{"show_airports","show_aircraft_trails","altitude_trail_colors","temperature_fahrenheit","imperial","speed_knots","auto_rotate","show_ground","show_airline_logos","auto_catalog_updates","auto_asset_updates","auto_firmware_checks"}) {
        if(doc[key].isUnbound())continue;
        if(!doc[key].is<bool>())return error(400,"Invalid display choice.");
        if(std::string(key)=="show_airports")candidate.show_airports=doc[key].as<bool>();
        if(std::string(key)=="show_aircraft_trails")candidate.show_aircraft_trails=doc[key].as<bool>();
        if(std::string(key)=="altitude_trail_colors")candidate.altitude_trail_colors=doc[key].as<bool>();
        if(std::string(key)=="temperature_fahrenheit")candidate.temperature_fahrenheit=doc[key].as<bool>();
        if(std::string(key)=="imperial")candidate.imperial=doc[key].as<bool>();
        if(std::string(key)=="speed_knots")candidate.speed_knots=doc[key].as<bool>();
        if(std::string(key)=="auto_rotate")candidate.auto_rotate=doc[key].as<bool>();
        if(std::string(key)=="show_airline_logos")candidate.show_airline_logos=doc[key].as<bool>();
        if(std::string(key)=="show_ground")candidate.show_ground=doc[key].as<bool>();
        if(std::string(key)=="auto_catalog_updates")candidate.auto_catalog_updates=doc[key].as<bool>();
        if(std::string(key)=="auto_asset_updates")candidate.auto_asset_updates=doc[key].as<bool>();
        if(std::string(key)=="auto_firmware_checks")candidate.auto_firmware_checks=doc[key].as<bool>();
    }
    if(!doc["brightness"].isUnbound()){
        if(!doc["brightness"].is<unsigned>())return error(400,"Invalid display value.");
        candidate.brightness=doc["brightness"].as<unsigned>();
    }
    if(!doc["screen_rotation"].isUnbound()){
        if(!doc["screen_rotation"].is<double>()||!valid_screen_rotation(doc["screen_rotation"].as<double>()))return error(400,"Screen orientation must be 0.0 to 359.9 degrees in 0.1 degree steps.");
        if(product_.id==std::string("plus_1280")&&!quarter_rotation(doc["screen_rotation"].as<double>()))return error(400,"Plus requires 90 degree orientation steps.");
        candidate.screen_rotation=canonical_screen_rotation(doc["screen_rotation"].as<double>());
    }
    if(!doc["screen_seconds"].isUnbound()) {
        if(!doc["screen_seconds"].is<JsonArray>()||doc["screen_seconds"].size()!=3)return error(400,"Invalid screen durations.");
        for(unsigned i=0;i<3;++i){if(!doc["screen_seconds"][i].is<unsigned>())return error(400,"Invalid screen duration.");candidate.screen_seconds[i]=doc["screen_seconds"][i].as<unsigned>();}
    }
    if(candidate.mode==Mode::tracking&&(settings_.mode!=Mode::tracking||candidate.tracking_flight!=settings_.tracking_flight)&&candidate.tracking_flight.empty())return error(400,"Enter a flight number for Track a Flight.");

    if(!read_look_preferences(doc.as<JsonVariantConst>(),candidate.interest))return error(400,"Invalid Look Outside preferences.");
    for(const char* key:{"map_touch_enabled","interest_enabled","look_outside_enabled"})
        if(!doc[key].isUnbound()&&!doc[key].is<bool>())return error(400,"Invalid interaction choice.");
    if(!doc["map_touch_enabled"].isUnbound())candidate.map_touch_enabled=doc["map_touch_enabled"].as<bool>();
    if(!doc["interest_enabled"].isUnbound())candidate.interest.enabled=doc["interest_enabled"].as<bool>();
    if(!doc["look_outside_enabled"].isUnbound())candidate.interest.look_outside=doc["look_outside_enabled"].as<bool>();
    if(!doc["map_return_seconds"].isUnbound()){
        if(!doc["map_return_seconds"].is<unsigned>())return error(400,"Invalid return time.");candidate.map_return_seconds=doc["map_return_seconds"].as<unsigned>();
    }
    if(!doc["radius_km"].isUnbound()){
        if(!doc["radius_km"].is<unsigned>())return error(400,"Invalid radius.");const auto radius=radius_from_km(doc["radius_km"].as<unsigned>());
        if(!radius)return error(400,"Invalid radius.");candidate.radius=*radius;
    }
    if(!doc["tracking_radius_km"].isUnbound()){
        if(!doc["tracking_radius_km"].is<unsigned>())return error(400,"Invalid tracking radius.");
        auto radius=radius_from_km(doc["tracking_radius_km"].as<unsigned>());
        if(!radius)return error(400,"Invalid tracking radius.");candidate.tracking_radius=*radius;
    }
    if(!doc["tracking_show_other_aircraft"].isUnbound()){
        if(!doc["tracking_show_other_aircraft"].is<bool>())return error(400,"Invalid tracking traffic choice.");
        candidate.tracking_show_other_aircraft=doc["tracking_show_other_aircraft"].as<bool>();
    }
    if(!doc["altitude_filter_enabled"].isUnbound()){
        if(!doc["altitude_filter_enabled"].is<bool>())return error(400,"Enter a valid minimum and maximum altitude.");
        candidate.altitude_filter.enabled=doc["altitude_filter_enabled"].as<bool>();
    }
    for(auto limit : {std::make_pair("altitude_filter_min_m",&candidate.altitude_filter.minimum_m),
                      std::make_pair("altitude_filter_max_m",&candidate.altitude_filter.maximum_m)}){
        if(doc[limit.first].isUnbound())continue;
        if(!doc[limit.first].is<double>())return error(400,"Enter a valid minimum and maximum altitude.");
        *limit.second=doc[limit.first].as<double>();
    }
    if(!candidate.altitude_filter.valid())return error(400,"Minimum altitude must not exceed maximum altitude.");
    if(!doc["aircraft_selection"].isUnbound()){
        if(doc["aircraft_selection"]=="closest")candidate.aircraft_selection=SelectionMode::closest;
        else if(doc["aircraft_selection"]=="interesting")candidate.aircraft_selection=SelectionMode::interesting;
        else return error(400,"Invalid aircraft selection.");
    }
    if(!doc["look_outside_distance_km"].isUnbound()){
        if(!doc["look_outside_distance_km"].is<double>())return error(400,"Invalid viewing distance.");candidate.interest.look_distance_km=doc["look_outside_distance_km"].as<double>();
    }
    if(!doc["look_outside_altitude_m"].isUnbound()){
        if(!doc["look_outside_altitude_m"].is<double>())return error(400,"Invalid viewing altitude.");candidate.interest.look_altitude_m=doc["look_outside_altitude_m"].as<double>();
    }
    if(!doc["device_name"].isUnbound()){
        if(!doc["device_name"].is<const char*>())return error(400,"Invalid device name.");
        auto input=doc["device_name"].as<std::string>();std::string normalized;
        if(!input.empty()&&!normalize_device_name(input,normalized))return error(400,"Invalid device name.");
        if(normalized!=candidate.device_name){candidate.device_name=normalized;candidate.mdns_conflict=false;}
    }
    if(!doc["language"].isUnbound()){if(!doc["language"].is<const char*>())return error(400,"Invalid language.");candidate.language=doc["language"].as<std::string>();}
    if(!doc["missing_reporting"].isUnbound()){if(!doc["missing_reporting"].is<bool>())return error(400,"Invalid reporting choice.");candidate.missing_reporting=doc["missing_reporting"].as<bool>();}
    const bool network_edit = !partial_settings || !doc["ssid"].isUnbound() ||
        !doc["open_network"].isUnbound() || !doc["password"].isUnbound();
    if (network_edit) {
        if (!doc["ssid"].is<const char*>() || !doc["open_network"].is<bool>())
            return error(400, "Enter the Wi-Fi network name and security.");
        candidate.ssid = doc["ssid"].as<std::string>();
        if (candidate.ssid.empty() || candidate.ssid.size()>32) return error(400, "Enter a network name of 1–32 bytes.");
        if (doc["open_network"].as<bool>()) candidate.password.clear();
        else if (!doc["password"].isUnbound()) {
            if (!doc["password"].is<const char*>()) return error(400, "Invalid Wi-Fi password.");
            candidate.password = doc["password"].as<std::string>();
        } else if (candidate.ssid != settings_.ssid || candidate.password.empty())
            return error(400, "Enter the password for this network, or choose an open network.");
        if (!doc["open_network"].as<bool>() && !(candidate.password.size() >= 8 && candidate.password.size() <= 63) &&
            !(candidate.password.size() == 64 && candidate.password.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos))
            return error(400, "Wi-Fi passwords need 8–63 characters or a 64-digit hexadecimal key.");
    }
    const bool location_edit = !partial_settings || !doc["location_name"].isUnbound() ||
        !doc["latitude"].isUnbound() || !doc["longitude"].isUnbound() ||
        !doc["timezone_name"].isUnbound() || !doc["timezone"].isUnbound();
    if (location_edit) {
        if (!doc["location_name"].is<const char*>() || !doc["latitude"].is<double>() || !doc["longitude"].is<double>() ||
            !doc["timezone_name"].is<const char*>()) return error(400, "Enter the location name, latitude, longitude and timezone.");
        candidate.location_name = doc["location_name"].as<std::string>();
        candidate.location = Position{doc["latitude"].as<double>(), doc["longitude"].as<double>()};
        candidate.timezone_name = doc["timezone_name"].as<std::string>();
        candidate.timezone = doc["timezone"].as<std::string>();
        if(on_device) {
            for(const auto& zone : setup_timezones) if(candidate.timezone_name==zone.name) {
                candidate.timezone=zone.rule;
                break;
            }
        }
        if(candidate.location_name.empty() || !valid_position(*candidate.location) ||
           !timezone_known(candidate.timezone,candidate.timezone_name))
            return error(400,"Check the location name, coordinates and timezone.");
    }
    const bool plus=std::string(product_.id)=="plus_1280",large=plus||std::string(product_.id)=="mini_800";
    const bool common_screen=candidate.today_over_enabled||candidate.clock_enabled||(plus&&candidate.weather_enabled&&candidate.weather_rotate);
    const bool local_extra=common_screen||(large&&candidate.sky_enabled&&candidate.sky_rotate);
    if(!local_extra&&std::none_of(candidate.screen_enabled.begin(),candidate.screen_enabled.end(),[](bool enabled){return enabled;}))return error(400,"Choose at least one screen for each mode.");
    candidate.clock_style=supported_clock_style(candidate.clock_style,product_.width);
    if (!valid_settings(candidate)) return error(400, "Check the entered setting values.");
    std::string prepared_settings;
    if(!encode_settings(candidate,prepared_settings)||prepared_settings.size()>8192)
        return error(400,"Settings exceed local storage limits. Remove some watchlist entries and retry.");
    if (!store_.save(candidate)) { storage_ = ReadStatus::error; return error(503, "Settings were not confirmed saved. Reopen setup before retrying."); }
    const bool network_changed=candidate.ssid!=settings_.ssid||candidate.password!=settings_.password;
    if(storage_==ReadStatus::missing||!settings_.location)health.automatic_trigger(AuditTrigger::first_run);
    settings_ = std::move(candidate); storage_ = ReadStatus::ok;
    if((partial_settings&&!network_edit&&!location_edit)||(!network_changed&&provisioning_.phase()=="online")||settings_.ssid.empty())return {200,"{\"message\":\"Saved. Settings updated.\"}"};
    provisioning_.queue_connect(now);
    return {200, "{\"message\":\"Saved. Connecting to your Wi-Fi; the setup hotspot stays available if connection fails.\"}"};
}
std::string setup_qr_svg() {
    std::uint8_t temporary[qrcodegen_BUFFER_LEN_FOR_VERSION(3)], qr[qrcodegen_BUFFER_LEN_FOR_VERSION(3)];
    if (!qrcodegen_encodeText(setup_url, temporary, qr, qrcodegen_Ecc_MEDIUM, 1, 3, qrcodegen_Mask_AUTO, true)) return {};
    const int size = qrcodegen_getSize(qr);
    std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 " + std::to_string(size + 8) + " " + std::to_string(size + 8) + "\" shape-rendering=\"crispEdges\"><rect width=\"100%\" height=\"100%\" fill=\"white\"/><path fill=\"black\" d=\"";
    for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) if (qrcodegen_getModule(qr, x, y)) svg += "M" + std::to_string(x+4) + " " + std::to_string(y+4) + "h1v1h-1z";
    return svg + "\"/></svg>";
}
std::string timezone_for_time(const std::string& name, std::int64_t utc) {
    for (const auto& zone : setup_timezones) if (name == zone.name) {
        if (zone.count && utc >= zone.transitions[0].epoch && utc <= zone.transitions[zone.count-1].epoch) {
            const auto* end = zone.transitions + zone.count;
            const auto* after = std::upper_bound(zone.transitions, end, utc, [](std::int64_t at, const TimezoneTransition& transition) { return at < transition.epoch; });
            const auto east = (after-1)->seconds_east;
            const auto magnitude = static_cast<unsigned>(east < 0 ? -east : east);
            char rule[32];
            std::snprintf(rule, sizeof(rule), "<LCL>%c%u:%02u:%02u", east >= 0 ? '-' : '+', magnitude/3600, (magnitude/60)%60, magnitude%60);
            return rule;
        }
        return zone.rule;
    }
    return {};
}
} // namespace planeslate
