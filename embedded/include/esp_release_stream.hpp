#pragma once
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Arduino.h>
#include <esp_timer.h>
#include <algorithm>
#include <memory>
#include "planeslate/release_reader.hpp"
namespace planeslate::esp {
struct ReleaseMetrics {
    std::uint64_t read_us=0, write_us=0, elapsed_us=0;
    std::size_t bytes=0, chunks=0, smallest=SIZE_MAX, largest=0;
};
// Only known-length identity bodies. Chunked/encoded bodies fail closed.
template<class Sink>
bool release_stream(HTTPClient& http, NetworkClientSecure& client, std::size_t expected,
                    Sink&& sink, ReleaseMetrics& m) {
    if(!expected || http.getSize()!=static_cast<int>(expected) ||
       !http.header("Transfer-Encoding").isEmpty() ||
       (!http.header("Content-Encoding").isEmpty() && http.header("Content-Encoding")!="identity"))return false;
    // One bounded heap buffer, four existing HTTPClient blocks per read. Never on worker stack.
    const auto capacity=std::min(std::size_t(16384),expected);
    std::unique_ptr<std::uint8_t[]> buffer(new(std::nothrow) std::uint8_t[capacity]);
    if(!buffer)return false;
    const auto start=esp_timer_get_time();auto yield_at=millis();
    struct Elapsed {ReleaseMetrics& m;std::int64_t start;~Elapsed(){m.elapsed_us=esp_timer_get_time()-start;}} elapsed{m,start};
    while(m.bytes<expected){
        if(esp_timer_get_time()-start>1800000000LL)return false;
        auto at=esp_timer_get_time();
        const auto n=read_release_block(client,buffer.get(),std::min(capacity,expected-m.bytes),
                                       [](){return millis();},[](){delay(1);},15000);
        m.read_us+=esp_timer_get_time()-at;
        if(!n)return false;
        ++m.chunks;m.smallest=std::min(m.smallest,n);m.largest=std::max(m.largest,n);
        at=esp_timer_get_time();const bool ok=sink(buffer.get(),n);
        m.write_us+=esp_timer_get_time()-at;if(!ok)return false;m.bytes+=n;
        // Bound CPU residency for watchdog/other tasks, independent of network chunk size.
        if(millis()-yield_at>=20){delay(1);yield_at=millis();}
    }
    return true;
}
inline void log_release_metrics(const char* kind,const ReleaseMetrics& m){
    Serial.printf("[%s] bytes=%u chunks=%u min=%u max=%u read_us=%llu sink_us=%llu elapsed_us=%llu MiB_s=%.3f\n",kind,
        unsigned(m.bytes),unsigned(m.chunks),unsigned(m.chunks?m.smallest:0),unsigned(m.largest),
        (unsigned long long)m.read_us,(unsigned long long)m.write_us,(unsigned long long)m.elapsed_us,
        m.elapsed_us?double(m.bytes)*1000000.0/1048576.0/m.elapsed_us:0.0);
}
}
