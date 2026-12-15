#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <limits>

namespace planeslate {
// Cache only single-sector reads (FatFs directory/FAT lookups). Multi-sector
// image readback remains a physical read. The disk writer invalidates BEFORE
// every write, including failed/partial writes. No dirty data is retained.
template<unsigned Sets=256,unsigned Ways=16> class SdSectorCache {
public:
    static constexpr unsigned sector_bytes=512,slots=Sets*Ways;
    struct Entry {std::uint32_t sector=0,stamp=0;bool valid=false;};
    SdSectorCache(Entry* entries,std::uint8_t* data):entries_(entries),data_(data){clear();}
    void clear(){if(entries_)for(unsigned i=0;i<slots;++i)entries_[i].valid=false;}
    void invalidate(std::uint32_t sector,unsigned count){
        if(!entries_)return;
        if(count>=Sets||std::uint64_t(sector)+count>std::uint64_t(std::numeric_limits<std::uint32_t>::max())+1){clear();return;}
        for(unsigned n=0;n<count;++n){auto begin=((sector+n)%Sets)*Ways;
            for(unsigned i=begin;i<begin+Ways;++i)if(entries_[i].valid&&entries_[i].sector==sector+n)entries_[i].valid=false;}
    }
    template<class Read> bool read(std::uint8_t* target,std::uint32_t sector,unsigned count,Read physical){
        if(!target||!count)return false;
        if(!entries_||!data_||count!=1){++physical_reads;const bool ok=physical(target,sector,count);if(!ok)clear();return ok;}
        if(++clock_==0){for(unsigned i=0;i<slots;++i)entries_[i].stamp=0;clock_=1;}
        const auto begin=(sector%Sets)*Ways;unsigned victim=begin;bool empty=false;
        for(unsigned i=begin;i<begin+Ways;++i){auto& entry=entries_[i];
            if(entry.valid&&entry.sector==sector){std::memcpy(target,data_+i*sector_bytes,sector_bytes);entry.stamp=clock_;++hits;return true;}
            if(!entry.valid){victim=i;empty=true;}
            else if(!empty&&entry.stamp<entries_[victim].stamp)victim=i;
        }
        ++physical_reads;if(!physical(target,sector,count)){clear();return false;}
        std::memcpy(data_+victim*sector_bytes,target,sector_bytes);entries_[victim]={sector,clock_,true};return true;
    }
    std::uint32_t hits=0,physical_reads=0;
private:
    Entry* entries_;std::uint8_t* data_;std::uint32_t clock_=0;
};
}
