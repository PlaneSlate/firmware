#include "esp_mini_diagnostics.hpp"
#if (defined(PLANESLATE_MINI_DIAGNOSTICS) && defined(PLANESLATE_MINI)) || (defined(PLANESLATE_PLUS_DIAGNOSTICS) && defined(PLANESLATE_PLUS))
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <cstdio>
namespace planeslate::esp::mini_diag {
namespace {
State state;
TaskHandle_t sampler=nullptr;
std::atomic<std::uint32_t> stack_checked[static_cast<unsigned>(Lane::count)]{};
// The normal HWCDC API has bounded lock/write waits (100 ms / 20 attempts).
// Keep its settings intact. This task alone can wait; no application lock is held.
// Missing USB capacity drops observations; it never retries or flushes.
void emit(const char* line,int size){
    // The Plus uses UART, whose small TX ring otherwise drops all but the
    // first lane in each sample burst. Only this diagnostic task waits.
#if defined(PLANESLATE_PLUS)
    vTaskDelay(pdMS_TO_TICKS(12));
#endif
    if(size<=0||size>=224||!Serial||Serial.availableForWrite()<size){state.add(Counter::drops);return;}
    if(Serial.write(reinterpret_cast<const std::uint8_t*>(line),size)!=static_cast<std::size_t>(size))state.add(Counter::drops);
}
void sample(void*){
    for(;;){
        const auto now=static_cast<std::uint32_t>(millis());char line[224];
        for(unsigned i=0;i<static_cast<unsigned>(Lane::count);++i){
            const auto s=state.read(static_cast<Lane>(i));
            emit(line,snprintf(line,sizeof(line),"[diag-mini] v=1 ms=%lu lane=%u phase=%lu age=%lu seq=%lu stack=%lu\n",
                (unsigned long)now,i,(unsigned long)s.phase,(unsigned long)age(now,s.since),(unsigned long)s.sequence,(unsigned long)s.stack));
        }
        emit(line,snprintf(line,sizeof(line),"[diag-mini] v=1 ms=%lu mem=%u,%u dma=%u,%u desc=%u,%u sampler_stack=%u\n",(unsigned long)now,
            unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
            unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA)),
            unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA_DESC_AHB)),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA_DESC_AHB)),
            unsigned(uxTaskGetStackHighWaterMark(nullptr))));
        emit(line,snprintf(line,sizeof(line),"[diag-mini] v=1 ms=%lu i2c_age=%lu frame_age=%lu flags=%lu\n",(unsigned long)now,
            (unsigned long)age(now,state.last_i2c.load()),(unsigned long)age(now,state.last_frame.load()),(unsigned long)state.flags.load()));
        for(unsigned i=0;i<static_cast<unsigned>(Counter::count);++i)
            emit(line,snprintf(line,sizeof(line),"[diag-mini] v=1 ms=%lu counter=%u value=%lu\n",(unsigned long)now,i,(unsigned long)state.counters[i].load()));
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
}
void start(){if(!sampler&&xTaskCreate(sample,"mini-diag",4096,nullptr,1,&sampler)!=pdPASS)Serial.println("[diag-mini] v=1 sampler_start_failed=1");}
void mark(Lane lane,Phase phase){
    const auto now=static_cast<std::uint32_t>(millis());auto& checked=stack_checked[static_cast<unsigned>(lane)];
    unsigned stack=0;auto previous=checked.load(std::memory_order_relaxed);
    if(age(now,previous)>=10000&&checked.compare_exchange_strong(previous,now))stack=uxTaskGetStackHighWaterMark(nullptr);
    state.mark(lane,phase,now,stack);
}
void add(Counter counter){state.add(counter);}
void i2c_ok(){state.last_i2c.store(millis(),std::memory_order_relaxed);}
void frame(){state.last_frame.store(millis(),std::memory_order_relaxed);}
void touch_flags(bool raw,bool clock,bool wake){state.flags.store(unsigned(raw)|(unsigned(clock)<<1)|(unsigned(wake)<<2),std::memory_order_relaxed);}
}
#endif
