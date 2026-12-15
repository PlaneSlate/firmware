#pragma once
#include "planeslate/ogn.hpp"
#include <ArduinoJson.h>
#include "planeslate/domain.hpp"
#include "planeslate/network_diagnostics.hpp"
#include <array>
#include <optional>
#include <string>

namespace planeslate {
enum class CheckStatus { pass, warning, fail, not_tested, not_applicable };
enum class AuditTrigger { startup, first_run, firmware_update, asset_update, manual };
enum class ResetReason { unknown, power_on, software, panic, watchdog, brownout, deep_sleep, other };
enum class MemorySamplePhase { periodic, web_status };
struct HealthStorage {
    bool measured=false,mounted=false,files_readable=false,aircraft_catalog=false,airline_catalog=false,livery_manifest=false;
    std::string asset_version,catalog_version;
    std::optional<std::uint64_t> total_bytes,free_bytes,livery_bytes,cache_bytes;
    Millis measured_at=0;
};
struct HealthFacts {
    Millis uptime=0;
    std::optional<std::uint64_t> restart_utc;
    ResetReason reset_reason=ResetReason::unknown;
    std::optional<unsigned> boot_count,crash_count,chip_revision;
    std::optional<bool> chip_compatible,display_ready,touch_ready;
    std::optional<std::uint64_t> heap_total,heap_free,heap_minimum,heap_largest,psram_total,psram_free,psram_minimum,firmware_bytes,ota_free;
    HealthStorage storage;
    bool configured=false,configuration_valid=false,location_valid=false,timezone_valid=false,map_valid=false;
    bool wifi=false,ip=false,gateway_configured=false,dns_configured=false,time_synced=false;
    std::optional<int> rssi,disconnect_reason;
    unsigned reconnects=0,disconnects=0;
    std::optional<Millis> connected_seconds;
    unsigned requests=0,failures=0,consecutive_errors=0,response_ms=0,refresh_seconds=30;
    int http=0,tls=0;
    std::string traffic_provider="adsb_lol";
    ProviderHistory provider_history;
    bool traffic_sampled=false,traffic_valid=false,maintenance=false;
    std::optional<Millis> data_age_seconds;
    std::size_t aircraft=0;
    unsigned page=0,brightness=0;
    bool tracking=false,sleeping=false;
    std::optional<bool> night_enabled,night_time_valid;
    std::optional<NightBehavior> night_mode,night_scheduled;
    unsigned render_count=0,render_errors=0;
    std::optional<unsigned> last_render_us,mean_render_us;
    unsigned firmware_update_state=0,asset_update_state=0; // fixed state codes, never free error text
};
struct HealthCheck {const char* id;CheckStatus status;};
class SystemHealth {
public:
    void update(const HealthFacts&);
    void automatic_trigger(AuditTrigger trigger){pending_=trigger;}
    void run(AuditTrigger);
    std::string json(const Product&,bool diagnostic_export=false,const OgnStatus& ogn={})const;
    const HealthFacts& facts()const{return facts_;}
    const std::array<HealthCheck,26>& checks()const{return checks_;}
    bool audited()const{return audited_;}
    static CheckStatus memory_status(const HealthFacts&);
    // Samples are simultaneous totals, unlike the SDK's per-region low-water sum.
    // This is bounded observation, not allocation tracing: shorter peaks can be missed.
    void observe_memory(std::uint64_t free,Millis at,MemorySamplePhase phase);
private:
    std::optional<std::uint64_t> sampled_minimum_;
    Millis sampled_minimum_at_=0;
    std::uint64_t memory_samples_=0;
    MemorySamplePhase sampled_minimum_phase_=MemorySamplePhase::periodic;
    struct Event {Millis at=0;unsigned code=0;CheckStatus status=CheckStatus::not_tested;};
    HealthFacts facts_;
    std::array<HealthCheck,26> checks_{};
    std::array<Event,16> history_{};
    unsigned history_head_=0,history_size_=0,previous_state_=0;
    bool sampled_=false,audited_=false;
    Millis audit_at_=0;
    std::optional<AuditTrigger> pending_=AuditTrigger::startup;
    AuditTrigger trigger_=AuditTrigger::startup;
    void event(unsigned,CheckStatus);
};
void write_ogn_health(JsonObject,const OgnStatus&,Millis);
const char* check_status_name(CheckStatus);
} // namespace planeslate
