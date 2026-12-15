#include "esp_heap_diagnostics.hpp"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <atomic>
namespace planeslate::esp {
namespace {
std::atomic<unsigned> failures{0},last_bytes{0},last_caps{0};
void failed(std::size_t bytes,std::uint32_t caps,const char*){
    // A heap failure hook must not log or allocate. Report from the loop later.
    last_bytes.store(bytes,std::memory_order_relaxed);last_caps.store(caps,std::memory_order_relaxed);
    failures.fetch_add(1,std::memory_order_release);
}
}
void start_heap_diagnostics(){heap_caps_register_failed_alloc_callback(failed);}
void tick_heap_diagnostics(){
    static unsigned reported=0;static std::uint32_t next=0;const auto now=millis();
    if(static_cast<std::int32_t>(now-next)<0)return;
    const auto count=failures.load(std::memory_order_acquire);
    if(count==reported)return;reported=count;
    next=now+1000;
    Serial.printf("[alloc] n=%u bytes=%u caps=%x\n",count,last_bytes.load(),last_caps.load());
}
}
