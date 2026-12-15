#pragma once
#include "planeslate/local_time_offsets.hpp"
#include <ctime>
#include <string>
namespace planeslate {
// Shared immutable IANA transitions; does not modify process-global TZ state.
inline bool timezone_local_time(const std::string& name,std::time_t utc,std::tm& out,std::int32_t* offset=nullptr){
    if(utc<local_offsets_start||utc>=local_offsets_end)return false;
    for(const auto& zone:local_offset_zones)if(name==zone.name){
        if(!zone.count)return false;std::size_t lo=0,hi=zone.count;
        while(lo<hi){const auto mid=lo+(hi-lo)/2;if(zone.transitions[mid].epoch<=utc)lo=mid+1;else hi=mid;}
        const auto east=zone.transitions[lo?lo-1:0].seconds_east;const std::time_t local=utc+east;if(offset)*offset=east;
#ifdef _WIN32
        return gmtime_s(&out,&local)==0;
#else
        return gmtime_r(&local,&out)!=nullptr;
#endif
    }
    return false;
}
}
