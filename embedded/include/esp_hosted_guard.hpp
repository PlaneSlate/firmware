#pragma once
#include <cstdint>
namespace planeslate::esp {
struct HostedRpcHealth {unsigned calls=0,failures=0,consecutive_failures=0,recoveries=0,recovery_reason=0;std::uint64_t last_ok_ms=0,inflight_ms=0;};
HostedRpcHealth hosted_rpc_health();
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
struct HostedRxHealth {unsigned psram_count, fallback_count, failed_count, last_bytes;};
HostedRxHealth hosted_rx_health();
struct HostedRecoveryEvidence {
    bool available;
    const char* request;
    unsigned disconnect_reason, failed_requests, rx_failures, largest_dma_block;
    std::uint64_t uptime_ms, last_response_ms, last_data_ms, request_started_ms;
};
HostedRecoveryEvidence hosted_recovery_evidence();
#endif
void hosted_note_station_activity();
bool hosted_station_active();
unsigned hosted_recovery_due(std::uint64_t now,bool was_online,bool blocked,bool station_online);
void hosted_record_recovery(unsigned reason,unsigned disconnect_reason=0);
}

#if defined(PLANESLATE_WIFI_SELFTEST)
namespace planeslate::esp {void hosted_test_begin_fault();}
#endif
