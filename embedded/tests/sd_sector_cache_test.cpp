#include "sd_sector_cache.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
    using Cache=planeslate::SdSectorCache<2,2>;
    std::array<Cache::Entry,Cache::slots> entries{};
    std::array<std::uint8_t,Cache::slots*512> data{};
    std::array<std::uint8_t,32*512> disk{};
    std::array<std::uint8_t,1024> result{};
    unsigned calls=0;bool fail=false;
    auto read=[&](std::uint8_t* target,std::uint32_t sector,unsigned count){++calls;if(fail||sector+count>32)return false;std::memcpy(target,disk.data()+sector*512,count*512);return true;};
    Cache cache(entries.data(),data.data());disk[512]=42;
    assert(cache.read(result.data(),1,1,read)&&result[0]==42&&calls==1);
    assert(cache.read(result.data(),1,1,read)&&result[0]==42&&calls==1);
    cache.invalidate(1,1);disk[512]=43;
    assert(cache.read(result.data(),1,1,read)&&result[0]==43&&calls==2);
    cache.invalidate(1,1);fail=true;assert(!cache.read(result.data(),1,1,read));
    fail=false;disk[512]=44;assert(cache.read(result.data(),1,1,read)&&result[0]==44);
    auto at=calls;assert(cache.read(result.data(),1,2,read)&&calls==at+1);
    assert(cache.read(result.data(),1,2,read)&&calls==at+2); // Never cache multi-sector image readback.
    assert(cache.read(result.data(),3,1,read));assert(cache.read(result.data(),5,1,read));
    at=calls;assert(cache.read(result.data(),1,1,read)&&calls==at+1); // Bounded set eviction.
    cache.invalidate(0,32);at=calls;assert(cache.read(result.data(),1,1,read)&&calls==at+1);
    cache.clear();assert(cache.read(result.data(),2,1,read));fail=true;
    assert(!cache.read(result.data(),4,1,read));fail=false;at=calls;
    assert(cache.read(result.data(),2,1,read)&&calls==at+1); // Read errors discard all cached media state.
    Cache disabled(nullptr,nullptr);at=calls;
    assert(disabled.read(result.data(),1,1,read)&&calls==at+1);
    assert(disabled.read(result.data(),1,1,read)&&calls==at+2);
    assert(!cache.read(result.data(),0,0,read));assert(!cache.read(nullptr,0,1,read));
    // A small, repeatedly scanned directory stays hot without retaining dirty writes.
    cache.clear();at=calls;
    for(unsigned loop=0;loop<100;++loop)for(unsigned sector=0;sector<4;++sector)assert(cache.read(result.data(),sector,1,read));
    assert(calls-at==4);
    std::uint32_t random=17;
    for(unsigned step=0;step<5000;++step){
        random=random*1664525u+1013904223u;const unsigned sector=(random>>8)%30,count=1+(random&1);
        if(random&4){
            cache.invalidate(sector,count);
            // Includes a partially completed write: the cache must never retain
            // any of the old sectors even when the device reports failure.
            const unsigned changed=(random&8)?count:1;
            std::memset(disk.data()+sector*512,static_cast<unsigned char>(step),changed*512);
        }else{
            assert(cache.read(result.data(),sector,count,read));
            assert(std::memcmp(result.data(),disk.data()+sector*512,count*512)==0);
        }
    }
    std::puts("SD read cache: hits, write invalidation, read errors, eviction, bounded memory, no-cache fallback and physical multi-sector readback passed");
}
