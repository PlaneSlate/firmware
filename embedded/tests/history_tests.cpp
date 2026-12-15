// Count actual live C++ allocations: expiry must return memory, not only hide scores.
#include "planeslate/aircraft_interest.hpp"
#include <cstdio>
#include <cstdlib>
#include <new>
#include <cstddef>
#include <limits>
using namespace planeslate;
namespace {
std::size_t live_bytes=0,live_blocks=0;
struct alignas(std::max_align_t) Allocation { std::size_t size; };
unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x)){std::fprintf(stderr,"History check failed at %d: %s\n",__LINE__,#x);std::exit(1);}} while(false)
PositionedAircraft aircraft(unsigned id){
    char hex[7];std::snprintf(hex,sizeof(hex),"%06x",id);
    Aircraft a;a.icao24=hex;a.type_icao="A320";a.airline_icao="SWR";
    return {a,1,0};
}
}
void* operator new(std::size_t size){
    if(size>std::numeric_limits<std::size_t>::max()-sizeof(Allocation))throw std::bad_alloc();
    auto* p=static_cast<Allocation*>(std::malloc(sizeof(Allocation)+(size?size:1)));
    if(!p)throw std::bad_alloc();p->size=size;live_bytes+=size;++live_blocks;return p+1;
}
void operator delete(void* raw) noexcept {
    if(!raw)return;auto* p=static_cast<Allocation*>(raw)-1;live_bytes-=p->size;--live_blocks;std::free(p);
}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete[](void* raw) noexcept {::operator delete(raw);}
void operator delete(void* raw,std::size_t) noexcept {::operator delete(raw);}
void operator delete[](void* raw,std::size_t) noexcept {::operator delete(raw);}
int main(){
    const std::vector<PositionedAircraft> one{aircraft(1)};
    const auto baseline=live_bytes,blocks=live_blocks;
    {
        ObservationStatistics stats;stats.observe(one,1000);const auto observations=live_bytes;
        CHECK(observations>baseline);stats.shown("000001",1000);const auto both=live_bytes;
        CHECK(both>observations);
        stats.expire(301000);CHECK(stats.recently_shown("000001",301000));CHECK(live_bytes==both);
        stats.expire(301001);CHECK(!stats.recently_shown("000001",301001));CHECK(live_bytes==observations);
        stats.expire(601000);CHECK(stats.type_frequency("A320",601000)==1);CHECK(stats.airline_frequency("SWR",601000)==1);
        stats.expire(601001);CHECK(stats.type_frequency("A320",601001)==0);CHECK(live_bytes==baseline&&live_blocks==blocks);
        // Refresh extends only the observed entry, and a quiet empty response still cleans up.
        stats.observe(one,700000);stats.observe(one,1200000);stats.expire(1300001);
        CHECK(stats.type_frequency("A320",1300001)==1);
        stats.observe({},1800001);CHECK(live_bytes==baseline&&live_blocks==blocks);
        // A restarted/rewound monotonic epoch must not keep future-dated entries indefinitely.
        stats.observe(one,2000000);stats.shown("000001",2000000);stats.expire(1);
        CHECK(live_bytes==baseline&&live_blocks==blocks);
    }
    // Mixed-age entries: preserve a current observation while removing the older one.
    {
        ObservationStatistics stats;stats.observe(one,0);stats.observe({aircraft(2)},500000);
        stats.expire(600001);CHECK(stats.type_frequency("A320",600001)==1);
        stats.expire(1100001);CHECK(live_bytes==baseline&&live_blocks==blocks);
    }
    // Registration enrichment must replace the fallback identity without double counting.
    {
        ObservationStatistics stats;stats.observe(one,0);auto enriched=one;
        enriched[0].aircraft.registration="HB-ABC";stats.observe(enriched,1);
        CHECK(stats.type_frequency("A320",1)==1);CHECK(stats.airline_frequency("SWR",1)==1);
        stats.expire(600002);
    }
    CHECK(live_bytes==baseline&&live_blocks==blocks);
    // Reappearance after expiry must not resurrect metadata from an old observation.
    {
        ObservationStatistics stats;stats.observe(one,0);auto unknown=one;
        unknown[0].aircraft.type_icao.clear();unknown[0].aircraft.airline_icao.clear();
        stats.observe(unknown,600001);
        CHECK(stats.type_frequency("A320",600001)==0&&stats.airline_frequency("SWR",600001)==0);
        stats.expire(1200002);
    }
    CHECK(live_bytes==baseline&&live_blocks==blocks);
    // Keep the existing hard limits even when every entry remains within its time window.
    {
        ObservationStatistics stats;
        for(unsigned i=1;i<=300;++i){stats.observe({aircraft(i)},i);stats.shown(std::to_string(i),i);}
        CHECK(stats.type_frequency("A320",300)==max_aircraft);
        CHECK(!stats.recently_shown("1",300)&&stats.recently_shown("300",300));
        stats.expire(600301);CHECK(live_bytes==baseline&&live_blocks==blocks);
    }
    // Repeated high -> low -> empty cycles, with new identities on every cycle.
    std::size_t low_plateau=0,peak=0;
    ObservationStatistics cycling;
    for(unsigned cycle=0;cycle<100;++cycle){
        const Millis now=10000000ULL+cycle*2000000ULL;
        auto& stats=cycling;
        for(unsigned i=0;i<80;++i){auto p=aircraft(1000+cycle*80+i);stats.observe({p},now);stats.shown(p.aircraft.icao24,now);}
        if(live_bytes-baseline>peak)peak=live_bytes-baseline;
        for(unsigned i=0;i<4;++i)stats.observe({aircraft(1000+cycle*80+i)},now+500000);
        stats.expire(now+600001);CHECK(stats.type_frequency("A320",now+600001)==4);
        if(!cycle)low_plateau=live_bytes-baseline;
        CHECK(live_bytes-baseline==low_plateau);
        stats.expire(now+1100001);CHECK(live_bytes==baseline&&live_blocks==blocks);
    }
    // Integration entry point used by LiveData's quiet/offline ticks.
    {AircraftSelector selector;selector.observe(one,0);selector.expire(600001);CHECK(live_bytes==baseline&&live_blocks==blocks);}
    {
        InterestConfig config;config.special_priority=SpecialPriority::off;
        auto front=aircraft(8001),back=aircraft(8002);front.bearing=136;back.bearing=316;front.distance=8;back.distance=1;
        AircraftSelector selector;
        CHECK(selector.select({front,back},SelectionMode::closest,config,0,136)==front.aircraft.icao24);
        // 359/0 uses circular distance; no hard exclusion of the opposite half.
        front.bearing=359;back.bearing=180;selector.reset();
        CHECK(selector.select({front,back},SelectionMode::closest,config,0,0)==front.aircraft.icao24);
        back.distance=.1;front.distance=80;selector.reset();
        CHECK(selector.select({front,back},SelectionMode::closest,config,0,0)==back.aircraft.icao24);
        front.distance=8;back.distance=8;front.bearing=136;back.bearing=140;selector.reset();
        CHECK(selector.select({front,back},SelectionMode::closest,config,0,136)==front.aircraft.icao24);
        back.bearing=136;front.bearing=140;
        CHECK(selector.select({front,back},SelectionMode::closest,config,1000,136)==front.aircraft.icao24);
        CHECK(selector.select({front,back},SelectionMode::closest,config,90000,136)==front.aircraft.icao24);
        config.watchlist.push_back({"aircraft","B777","Watched"});back.aircraft.type_icao="B777";back.bearing=316;selector.reset();
        CHECK(selector.select({front,back},SelectionMode::interesting,config,0,136)==back.aircraft.icao24);
    }
    std::printf("%u history checks passed; 100 cycles, peak %zu B, low plateau %zu B, final retained 0 B\n",checks,peak,low_plateau);
}
