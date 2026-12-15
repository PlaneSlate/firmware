#include "planeslate/night_mode.hpp"
#include <cstdio>
namespace planeslate {
std::optional<unsigned> parse_day_time(const std::string& s){
    if(s.size()!=5||s[2]!=':')return {};
    for(unsigned i:{0u,1u,3u,4u})if(s[i]<'0'||s[i]>'9')return {};
    const unsigned hour=(s[0]-'0')*10+s[1]-'0',minute=(s[3]-'0')*10+s[4]-'0';
    if(hour>23||minute>59)return {};return hour*60+minute;
}
std::string day_time(unsigned minute){
    if(minute>=1440)return {};char text[6];std::snprintf(text,sizeof(text),"%02u:%02u",minute/60,minute%60);return text;
}
const char* night_behavior_name(NightBehavior b){
    switch(b){case NightBehavior::dim:return "dim";case NightBehavior::sleep:return "sleep";case NightBehavior::clock:return "clock";default:return "off";}
}
std::optional<NightBehavior> parse_night_behavior(const std::string& name){
    if(name=="dim")return NightBehavior::dim;if(name=="sleep")return NightBehavior::sleep;if(name=="clock")return NightBehavior::clock;return {};
}
bool valid_night_settings(const NightSettings& s){return s.start<1440&&s.end<1440&&s.start!=s.end&&s.brightness<=100&&(s.behavior==NightBehavior::dim||s.behavior==NightBehavior::sleep||s.behavior==NightBehavior::clock);}
NightBehavior scheduled_night(const NightSettings& s,const std::optional<std::tm>& local){
    if(!s.enabled||!valid_night_settings(s)||!local||local->tm_hour<0||local->tm_hour>23||local->tm_min<0||local->tm_min>59)return NightBehavior::off;
    const unsigned minute=local->tm_hour*60+local->tm_min;
    const bool active=s.start<s.end?minute>=s.start&&minute<s.end:minute>=s.start||minute<s.end;
    return active?s.behavior:NightBehavior::off;
}
NightBehavior NightMode::update(const NightSettings& s,const std::optional<std::tm>& local,Millis now){
    const auto next=scheduled_night(s,local);
    if(next!=scheduled_||s.enabled!=settings_.enabled||s.start!=settings_.start||s.end!=settings_.end||s.behavior!=settings_.behavior||s.brightness!=settings_.brightness)wake_until_=0;
    settings_=s;scheduled_=next;effective_=next!=NightBehavior::off&&now<wake_until_?NightBehavior::dim:next;return effective_;
}
bool NightMode::wake(Millis now){
    if(effective_!=NightBehavior::sleep&&effective_!=NightBehavior::clock)return false;
    wake_until_=now+(effective_==NightBehavior::sleep?30000:10000);effective_=NightBehavior::dim;return true;
}
bool NightMode::wake(Navigation& nav,Millis now){
    const bool clock=effective_==NightBehavior::clock;
    if(!wake(now))return false;
    nav.configure_night(effective_,now);
    if(clock&&!nav.permanent_clock())nav.dismiss_clock(now);
    return true;
}
void Navigation::configure_night(NightBehavior next,Millis now){
    const bool blocked=night_blocks(),will_block=next==NightBehavior::sleep||next==NightBehavior::clock;
    if(blocked&&!will_block){
        const Millis duration=now>=night_started_?now-night_started_:0;
        auto stamp=[&](Millis& value){value=value<=night_started_?value+duration:now;};
        stamp(changed_at_);
        if(paused_until_>night_started_)paused_until_+=duration;
        if(manual_until_>night_started_)manual_until_+=duration;
        if(clock_hold_){stamp(clock_started_);if(clock_until_>night_started_)clock_until_+=duration;}
    }else if(!blocked&&will_block)night_started_=now;
    night_=next;
}
}
