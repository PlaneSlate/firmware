#pragma once
#include <cstdint>
#include <optional>
#include <array>
#include <algorithm>

namespace planeslate {
// Radio-specific failures must not repeatedly select the strongest broken
// mesh AP. The caller serializes event/worker access; no heap or radio RPCs.
class WifiMeshCandidates {
public:
    using Radio=std::array<std::uint8_t,6>;
    struct Candidate {Radio radio{};unsigned channel=0;int rssi=-127;};
    void reset(){*this={};}
    void begin_attempt(const std::optional<Candidate>& selected,std::uint32_t now){attempting_=true;pinned_=selected.has_value();attempted_=selected?selected->radio:Radio{};attempt_started_=now;}
    void associated(const Radio& radio){if(attempting_&&valid(radio)&&(!pinned_||radio==attempted_))attempted_=radio;}
    void got_ip(){if(attempting_&&valid(attempted_))succeeded(attempted_);attempting_=false;}
    std::optional<Radio> attempt_timeout(std::uint32_t now){
        if(!attempting_||std::uint32_t(now-attempt_started_)<30000||!valid(attempted_))return {};
        const auto radio=attempted_;attempting_=false;
        // Local attempt expiry is not a Wi-Fi reason event. Reuse only storage.
        failed(radio,203,now);return radio;
    }
    void begin_scan(std::uint32_t now){count_=0;sampled_=now;}
    void add(const Radio& radio,unsigned channel,int rssi){
        if(channel<1||channel>14||rssi < -95||!valid(radio))return;
        for(unsigned i=0;i<count_;++i)if(candidates_[i].radio==radio){candidates_[i]={radio,channel,rssi};return;}
        if(count_<candidates_.size())candidates_[count_++]={radio,channel,rssi};
        else{auto weakest=std::min_element(candidates_.begin(),candidates_.end(),[](const auto& a,const auto& b){return a.rssi<b.rssi;});if(rssi>weakest->rssi)*weakest={radio,channel,rssi};}
    }
    bool failed(const Radio& radio,unsigned reason,std::uint32_t now){
        // Ignore local intentional disconnects and events without an identity.
        if(!valid(radio)||!(reason==2||reason==4||reason==15||reason==16||
            reason==200||reason==201||reason==202||reason==203||reason==204||reason==205))return false;
        if(attempting_&&(!valid(attempted_)||radio==attempted_))attempting_=false;
        for(auto& f:failures_)if(f.used&&f.radio==radio){f.at=now;return true;}
        auto& f=failures_[next_failure_++%failures_.size()];f={radio,now,true};return true;
    }
    void succeeded(const Radio& radio){for(auto& f:failures_)if(f.used&&f.radio==radio)f.used=false;}
    bool blocked(const Radio& radio,std::uint32_t now)const{
        for(const auto& f:failures_)if(f.used&&f.radio==radio&&std::uint32_t(now-f.at)<300000)return true;
        return false;
    }
    std::optional<Candidate> best(std::uint32_t now)const{
        if(!count_||std::uint32_t(now-sampled_)>300000)return {};
        std::optional<Candidate> result;
        for(unsigned i=0;i<count_;++i){const auto& c=candidates_[i];if(!blocked(c.radio,now)&&(!result||c.rssi>result->rssi))result=c;}
        return result;
    }
private:
    static bool valid(const Radio& r){return std::any_of(r.begin(),r.end(),[](auto b){return b!=0;})&&!(r[0]&1);}
    struct Failure {Radio radio{};std::uint32_t at=0;bool used=false;};
    std::array<Candidate,8> candidates_{};
    std::array<Failure,8> failures_{};
    unsigned count_=0,next_failure_=0;
    std::uint32_t sampled_=0;
    Radio attempted_{};
    std::uint32_t attempt_started_=0;
    bool attempting_=false,pinned_=false;
};
inline bool fresh_wifi_candidate(std::uint64_t now,std::uint64_t sampled,bool same_network,unsigned channel,int rssi){
    return same_network&&channel>=1&&channel<=14&&rssi>=-75&&now>=sampled&&now-sampled<=60000;
}
// Hosted Wi-Fi queries cross the P4/C6 bus. Share a bounded peer sample across
// status, health and roaming instead of querying on every display-loop pass.
class WifiPeerPolling {
public:
    bool due(std::uint64_t now,bool connected,std::uint32_t connection){
        if(!connected){sampled_.reset();return false;}
        if(sampled_&&connection_==connection&&now>=*sampled_&&now-*sampled_<5000)return false;
        sampled_=now;connection_=connection;return true;
    }
private:
    std::optional<std::uint64_t> sampled_;
    std::uint32_t connection_=0;
};
// A failed association may keep retrying a distant mesh radio. Search only
// between attempts, with the existing long cooldown and no active setup client.
// A station-mode toggle does not stop the shared radio while the setup AP
// remains enabled. Bound full radio stop/start recovery to repeated failures,
// never a working link or an active setup session. No host reboot or NVS write.
class WifiRadioRestart {
public:
    bool due(std::uint64_t now,bool connected,bool protected_session,unsigned attempts){
        if(connected||protected_session||attempts<3||(last_&&now-*last_<300000))return false;
        last_=now;return true;
    }
private:
    std::optional<std::uint64_t> last_;
};
class WifiRecoveryScan {
public:
    bool due(std::uint64_t now,bool connected,bool idle,bool paused,unsigned attempts,unsigned required=2){
        if(connected||!idle||paused||attempts<required||now<next_)return false;
        next_=now+300000;return true;
    }
private:
    std::uint64_t next_=0;
};
// Scan only after sustained poor reception. Hysteresis and a five-minute
// cooldown prevent mesh ping-pong and repeated off-channel interruptions.
class WifiRoaming {
public:
    bool scan_due(std::uint64_t now, bool connected, int rssi, bool paused, bool preserve_working_link=false) {
        if (preserve_working_link || !connected || paused || rssi > -75) { weak_since_.reset(); return false; }
        if (!weak_since_) weak_since_ = now;
        if (now - *weak_since_ < 60000 || now < next_scan_) return false;
        next_scan_ = now + 300000; weak_since_.reset(); return true;
    }
    static bool better(int current, int candidate, bool different_radio, bool preserve_working_link=false) {
        return !preserve_working_link && different_radio && current <= -75 && candidate >= -70 && candidate - current >= 12;
    }
private:
    std::optional<std::uint64_t> weak_since_;
    std::uint64_t next_scan_ = 0;
};
}
