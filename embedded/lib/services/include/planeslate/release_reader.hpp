#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
namespace planeslate {
inline bool matches_release_tail(const std::string& content_range,std::size_t first,std::size_t total) {
    return first<total && content_range=="bytes "+std::to_string(first)+"-"+
           std::to_string(total-1)+"/"+std::to_string(total);
}

// Secure clients may return -1 when no TLS payload is available yet.
// Wait for available bytes before reading, with a progress-based idle limit.
template<class Client,class Clock,class Pause>
std::size_t read_release_block(Client& client,std::uint8_t* buffer,std::size_t wanted,
                              Clock now,Pause pause,std::uint32_t idle_ms) {
    std::size_t used=0;auto last=now();
    while(used<wanted){
        const int available=client.available();
        if(available>0){
            const auto count=std::min(wanted-used,std::size_t(available));
            const int n=client.read(buffer+used,count);
            if(n>0){used+=std::size_t(n);last=now();continue;}
        }
        if(!client.connected()||std::uint32_t(now()-last)>=idle_ms)break;
        pause();
    }
    return used;
}
}
