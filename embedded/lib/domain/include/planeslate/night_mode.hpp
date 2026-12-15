#pragma once
#include "planeslate/domain.hpp"
#include <ctime>
namespace planeslate {
struct NightSettings {
    bool enabled=false;
    unsigned start=22*60,end=7*60,brightness=10;
    NightBehavior behavior=NightBehavior::dim;
};
std::optional<unsigned> parse_day_time(const std::string&);
std::string day_time(unsigned minute);
const char* night_behavior_name(NightBehavior);
std::optional<NightBehavior> parse_night_behavior(const std::string&);
bool valid_night_settings(const NightSettings&);
NightBehavior scheduled_night(const NightSettings&,const std::optional<std::tm>&);
// Overrides affect the display only, never persisted settings or tracking state.
class NightMode {
public:
    NightBehavior update(const NightSettings&,const std::optional<std::tm>&,Millis now);
    bool wake(Millis now);
    bool wake(Navigation&,Millis now);
    NightBehavior behavior()const{return effective_;}
    NightBehavior scheduled_behavior()const{return scheduled_;}
    unsigned brightness(unsigned daytime)const{return scheduled_==NightBehavior::off?daytime:settings_.brightness;}
private:
    NightSettings settings_;
    NightBehavior scheduled_=NightBehavior::off,effective_=NightBehavior::off;
    Millis wake_until_=0;
};
}
