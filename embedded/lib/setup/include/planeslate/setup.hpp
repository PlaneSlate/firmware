#pragma once
#include "planeslate/services.hpp"
#include "planeslate/system_health.hpp"
#include <functional>
#include <ArduinoJson.h>

namespace planeslate {
inline constexpr const char* setup_ssid = "PLANESLATE-Setup";
inline constexpr const char* setup_url = "http://192.168.4.1/";
struct WifiNetwork { std::string ssid; int rssi=0; bool secured=true; };
struct WifiScan { std::string state="unavailable"; std::vector<WifiNetwork> networks; std::string message{}; };
WifiScan normalized_scan(WifiScan);
class SetupNetwork {
public:
    virtual ~SetupNetwork() = default;
    virtual WifiScan scan(bool) { return {}; }
    virtual bool start_ap() = 0;
    virtual void stop_ap() = 0;
    virtual bool connect(const Settings&) = 0;
    virtual void cancel_connect() = 0;
    virtual Millis retry_delay() { return 60000; }
    virtual bool station_only_recovery() const { return false; }
    virtual bool connected() const = 0;
    virtual bool setup_client_active() const { return false; }
    virtual std::string address() const = 0;
};
class Provisioning {
public:
    explicit Provisioning(SetupNetwork& network) : network_(network) {}
    void begin(const Settings&, ReadStatus, Millis);
    void queue_connect(Millis now,bool user=true);
    void tick(const Settings&, Millis);
    const std::string& phase() const { return phase_; }
    bool ap_active() const { return ap_; }
    std::string address() const { return network_.address(); }
    WifiScan scan(bool start, Millis now);
private:
    void ensure_ap(Millis);
    SetupNetwork& network_;
    std::string phase_ = "starting";
    bool ap_ = false, connecting_ = false, storage_error_ = false, scanning_ = false;
    bool user_connect_ = false;
    std::optional<Millis> pending_, online_since_, lost_since_;
    Millis attempt_ = 0, retry_ = 0, ap_retry_ = 0;
};
struct SetupRequest {
    std::string method, path, body;
    std::map<std::string, std::string> headers;
};
// Incremental framing, checked before allocating body storage. No chunked requests.
class SetupRequestParser {
public:
    bool feed(const char* bytes, std::size_t count);
    bool complete() const { return complete_; }
    bool failed() const { return failed_; }
    const SetupRequest& request() const { return request_; }
private:
    bool parse_headers();
    std::string buffer_;
    SetupRequest request_;
    std::size_t body_size_ = 0;
    bool headers_ = false, complete_ = false, failed_ = false;
};
struct SetupResponse { int status = 200; std::string body; unsigned preview_seconds=0; };
struct SetupDiagnostics {
    OgnStatus ogn;
    std::string sd = "SD not checked", livery = "Local livery not checked";
    std::string traffic = "Data worker not started", today = "Daily storage not checked";
    std::size_t aircraft = 0;
    unsigned map_loaded=0,map_expected=0,map_downloaded=0,map_sd_hits=0,map_sd_writes=0;
    std::string selected_source;
    bool map_fallback=false;
    std::string map_error;
    std::string selected_type, selected_airline, selected_registration, selected_icao24;
    std::uint64_t traffic_updates=0;
    std::optional<Millis> traffic_sample_ms;
    unsigned missing_airline_entries=0,missing_airline_evictions=0,missing_airline_attempts=0;
    int missing_airline_http=0;
    std::string missing_airline_state="Not checked";
    bool livery_image = false, traffic_last_attempt_ok = false, traffic_sampled=false;
    std::optional<Millis> traffic_age_seconds;
    std::string display = "Display not initialized";
    HealthStorage health_storage;
};
class SetupApi {
public:
    SetupApi(SettingsStore& store, Settings& settings, Provisioning& provisioning, Product product, std::string nonce)
        : store_(store), settings_(settings), provisioning_(provisioning), product_(product), nonce_(std::move(nonce)) {}
    void storage_status(ReadStatus status) { storage_ = status; }
    bool configuration_readable()const{return storage_==ReadStatus::ok;}
    SetupResponse handle(const SetupRequest&, Millis);
    SetupResponse device_status() const { return status(); }
    SetupResponse device_action(const std::string& path,const std::string& body,Millis);
    bool host_allowed(const std::string&) const;
    std::optional<std::string> usb_preferences(const std::string&, Millis now = 0);
    bool restart_due(Millis now) const { return restart_at_ && now >= *restart_at_; }
    std::function<SetupResponse(const std::string&)> livery_action;
    std::function<SetupResponse(const std::string&)> content_action;
    std::function<SetupResponse(const std::string&)> private_livery_action;
    std::function<SetupResponse()> private_livery_types_action;
    std::function<SetupResponse(const std::string&)> catalog_action;
    std::function<SetupResponse(const std::string&)> update_all_action;
    std::function<SetupResponse(const std::string&)> firmware_action;
    std::function<SetupResponse(const std::string&)> places_action;
    std::function<SetupResponse(const std::string&)> airports_action;
    std::function<SetupResponse()> display_action,today_poster_action;
    std::function<SetupResponse(const std::string&,const std::string&,unsigned,unsigned,unsigned)> map_preview_start;
    std::function<SetupResponse(unsigned)> map_preview_result;
    std::function<SetupResponse(const std::string&)> livery_profile_action;
    std::function<SetupResponse(const std::string&)> route_profile_action;
    std::function<bool()> maintenance_busy;
    // Append board-only fields before the single serialization; no reparsing.
    std::function<void(JsonObject)> status_extension;
    std::function<void()> status_observer;
    bool simulation = false;
    std::string local_hostname, nfc_hostname, previous_hostname;
    bool mdns_ready = false;
    SetupDiagnostics diagnostics;
    SystemHealth health;
private:
    SetupResponse dispatch(const std::string& path,const std::string& body,Millis,bool on_device);
    SetupResponse status() const;
    SettingsStore& store_;
    Settings& settings_;
    Provisioning& provisioning_;
    Product product_;
    std::string nonce_;
    ReadStatus storage_ = ReadStatus::missing;
    std::optional<Millis> restart_at_;
};
std::string setup_qr_svg();
// Explicit IANA transitions take precedence over recurring POSIX footer rules.
std::string timezone_for_time(const std::string& iana_name, std::int64_t utc_epoch);
} // namespace planeslate
