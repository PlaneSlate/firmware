#include "esp_hosted_guard.hpp"
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
#include "hosted_rpc_guard.hpp"
#include <Arduino.h>
#include <esp_attr.h>
#include <esp_timer.h>
#include <esp_hosted_host_fw_ver.h>
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
#include <esp_heap_caps.h>
#include <cstring>
#endif
// Opaque SDK request. These entry points have one pointer argument and return
// one response pointer; their full transaction executes before returning.
struct Ctrl_cmd_t;
#define HOSTED_RPC(name) extern "C" Ctrl_cmd_t* __real_##name(Ctrl_cmd_t*);
#include "hosted_rpc_functions.inc"
#undef HOSTED_RPC
static_assert(ESP_HOSTED_VERSION_MAJOR_1==2&&ESP_HOSTED_VERSION_MINOR_1==12&&ESP_HOSTED_VERSION_PATCH_1==13,"Re-audit Hosted RPC serialization for SDK updates");
namespace {
planeslate::HostedRpcGate<> gate;
std::atomic<unsigned> calls{0},failures{0},consecutive{0};
std::atomic<std::uint64_t> last_ok{0},inflight{0},last_data{0};
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
std::atomic<unsigned> rx_psram_count{0},rx_fallback_count{0},rx_failed_count{0},rx_last_bytes{0};
enum class Request : unsigned {
    none,
#define HOSTED_RPC(name) name,
#include "hosted_rpc_functions.inc"
#undef HOSTED_RPC
};
constexpr const char* request_names[]={
    "",
#define HOSTED_RPC(name) #name,
#include "hosted_rpc_functions.inc"
#undef HOSTED_RPC
};
std::atomic<Request> active_request{Request::none},failed_request{Request::none};
struct RecoveryEvidence {
    unsigned magic,request,disconnect_reason,failed_requests,rx_failures,largest_dma_block;
    std::uint64_t uptime_ms,last_response_ms,last_data_ms,request_started_ms;
};
RTC_NOINIT_ATTR RecoveryEvidence previous_recovery;
constexpr unsigned evidence_magic=0x50535231;
#define PS_RPC_ACTIVE(name) active_request=Request::name
#define PS_RPC_FAILED(name) failed_request=Request::name
#define PS_RPC_DONE() active_request=Request::none
#else
#define PS_RPC_ACTIVE(name) ((void)0)
#define PS_RPC_FAILED(name) ((void)0)
#define PS_RPC_DONE() ((void)0)
#endif
RTC_NOINIT_ATTR unsigned recovery_magic,recoveries,recovery_reason;
constexpr unsigned magic=0x50535746;
planeslate::HostedRadioRecovery recovery;
std::uint64_t clock_ms(){return esp_timer_get_time()/1000;}
void failed(){++failures;++consecutive;}
#if defined(PLANESLATE_WIFI_SELFTEST)
std::atomic<bool> test_fault{false};
bool injected_fault(){return test_fault.load();}
#else
constexpr bool injected_fault(){return false;}
#endif
}
#define HOSTED_RPC(name) \
extern "C" Ctrl_cmd_t* __wrap_##name(Ctrl_cmd_t* req){ \
    return gate.transact([&]{ \
        ++calls;PS_RPC_ACTIVE(name);inflight=clock_ms(); \
        auto* response=__real_##name(req); \
        if(!response||injected_fault()){PS_RPC_FAILED(name);failed();}else{last_ok=clock_ms();consecutive=0;} \
        inflight=0;PS_RPC_DONE();return response; \
    }); \
}
#include "hosted_rpc_functions.inc"
#undef HOSTED_RPC
#undef PS_RPC_ACTIVE
#undef PS_RPC_FAILED
#undef PS_RPC_DONE
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
extern "C" void* __real_heap_caps_aligned_alloc(std::size_t,std::size_t,std::uint32_t);
extern "C" void* __wrap_heap_caps_aligned_alloc(std::size_t alignment,std::size_t bytes,std::uint32_t caps){
    constexpr auto internal_dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT;
    constexpr auto external_dma=MALLOC_CAP_SPIRAM|MALLOC_CAP_DMA|MALLOC_CAP_8BIT;
    constexpr auto cache_line=CONFIG_CACHE_L2_CACHE_LINE_SIZE;
    // ESP-Hosted 2.12.13 can lose the RX interrupt after a failed grow
    // allocation (espressif/esp-hosted-mcu#243). The streaming read task
    // requests block-padded buffers. Keep both retained receive buffers in
    // PSRAM so they don't fragment internal DMA memory needed by the bus.
    if(caps!=internal_dma||!bytes||bytes%cache_line||xPortInIsrContext()||!xTaskGetCurrentTaskHandle()||
       std::strcmp(pcTaskGetName(nullptr),"sdio_read")!=0)return __real_heap_caps_aligned_alloc(alignment,bytes,caps);
    rx_last_bytes=bytes;
    auto* buffer=__real_heap_caps_aligned_alloc(alignment<cache_line?cache_line:alignment,bytes,external_dma);
    if(buffer){++rx_psram_count;return buffer;}
    buffer=__real_heap_caps_aligned_alloc(alignment,bytes,caps);
    if(buffer)++rx_fallback_count;else ++rx_failed_count;
    return buffer;
}
#endif
namespace planeslate::esp {
HostedRpcHealth hosted_rpc_health(){return {calls.load(),failures.load(),consecutive.load(),recovery_magic==magic?recoveries:0,recovery_magic==magic?recovery_reason:0,last_ok.load(),inflight.load()};}
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
HostedRxHealth hosted_rx_health(){return {rx_psram_count.load(),rx_fallback_count.load(),rx_failed_count.load(),rx_last_bytes.load()};}
HostedRecoveryEvidence hosted_recovery_evidence(){
    const auto& evidence=previous_recovery;
    if(evidence.magic!=evidence_magic||evidence.request>=sizeof(request_names)/sizeof(request_names[0]))return {};
    return {true,request_names[evidence.request],evidence.disconnect_reason,evidence.failed_requests,
            evidence.rx_failures,evidence.largest_dma_block,evidence.uptime_ms,evidence.last_response_ms,
            evidence.last_data_ms,evidence.request_started_ms};
}
#endif
void hosted_note_station_activity(){last_data=clock_ms();}
bool hosted_station_active(){
    const auto recent=last_data.load();
    return !injected_fault()&&hosted_station_activity_recent(clock_ms(),recent);
}
unsigned hosted_recovery_due(std::uint64_t now,bool was_online,bool blocked,bool station_online){
    const bool data_active=station_online&&hosted_station_active();
    return recovery.due(now,was_online,blocked,data_active,last_ok.load(),inflight.load(),consecutive.load());
}
#if defined(PLANESLATE_WIFI_SELFTEST)
void hosted_test_begin_fault(){test_fault=true;Serial.println("[wifi-selftest] PlaneSlateWifiSelftest control fault injected");}
#endif
void hosted_record_recovery(unsigned reason,unsigned disconnect_reason){
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
    const auto request=reason==2?active_request.load():failed_request.load();
    previous_recovery={evidence_magic,static_cast<unsigned>(request),disconnect_reason,consecutive.load(),
                       rx_failed_count.load(),static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)),
                       clock_ms(),last_ok.load(),last_data.load(),inflight.load()};
#else
    (void)disconnect_reason;
#endif
    if(recovery_magic!=magic){recovery_magic=magic;recoveries=0;}++recoveries;recovery_reason=reason;
}
}
#else
namespace planeslate::esp {
HostedRpcHealth hosted_rpc_health(){return {};}
void hosted_note_station_activity(){}
bool hosted_station_active(){return false;}
unsigned hosted_recovery_due(std::uint64_t,bool,bool,bool){return 0;}
void hosted_record_recovery(unsigned,unsigned){}
}
#endif
