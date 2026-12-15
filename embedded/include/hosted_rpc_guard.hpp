#pragma once
#include <atomic>
#include <cassert>
#include <cstdint>
#include <mutex>
namespace planeslate {
// ESP-Hosted 2.12.x hands synchronous responses through one unkeyed queue.
// Hold this lock across send AND response consumption, including SDK callers.
// No application/UI lock may be held by users of this gate.
template<class Mutex=std::mutex> class HostedRpcGate {
    Mutex mutex_;
public:
    template<class Work> auto transact(Work fn)->decltype(fn()){
        std::lock_guard<Mutex> lock(mutex_);return fn();
    }
};
class HostedRadioRecovery {
    bool requested_=false;
public:
    unsigned due(std::uint64_t now,bool was_online,bool blocked,bool data_active,
                 std::uint64_t last_ok,std::uint64_t inflight,unsigned failures){
        if(requested_||!was_online||blocked||data_active)return 0;
        const unsigned reason=inflight&&now>=inflight&&now-inflight>=90000?2:
            failures>=3&&last_ok&&now>=last_ok&&now-last_ok>=60000?1:0;
        if(reason)requested_=true;return reason;
    }
};
inline bool hosted_station_activity_recent(std::uint64_t now,std::uint64_t last_data){
    return last_data && now>=last_data && now-last_data<60000;
}

// A timed-out RSSI query says nothing about the station's association.
// Require repeated explicit "not connected" replies for the same connection.
class HostedPeerLoss {
    std::uint32_t connection_=0;
    unsigned missing_=0;
public:
    bool confirmed(std::uint32_t connection,bool not_associated,bool protected_link){
        if(connection_!=connection||!not_associated||protected_link)missing_=0;
        connection_=connection;
        return connection && not_associated && !protected_link && ++missing_==3;
    }
};
}
