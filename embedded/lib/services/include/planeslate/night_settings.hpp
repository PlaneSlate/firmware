#pragma once
#include <ArduinoJson.h>
#include "planeslate/night_mode.hpp"
namespace planeslate::detail {
inline void write_night_settings(JsonDocument& doc,const NightSettings& s){
    doc["night_enabled"]=s.enabled;doc["night_start"]=day_time(s.start);doc["night_end"]=day_time(s.end);
    doc["night_behavior"]=night_behavior_name(s.behavior);doc["night_brightness"]=s.brightness;
}
inline bool read_night_settings(JsonVariantConst doc,NightSettings& s){
    if(!doc["night_enabled"].isUnbound()){if(!doc["night_enabled"].is<bool>())return false;s.enabled=doc["night_enabled"].as<bool>();}
    for(const char* key:{"night_start","night_end"})if(!doc[key].isUnbound()){
        if(!doc[key].is<const char*>())return false;const auto minute=parse_day_time(doc[key].as<std::string>());if(!minute)return false;
        (std::string(key)=="night_start"?s.start:s.end)=*minute;
    }
    if(!doc["night_behavior"].isUnbound()){
        if(!doc["night_behavior"].is<const char*>())return false;const auto behavior=parse_night_behavior(doc["night_behavior"].as<std::string>());if(!behavior)return false;s.behavior=*behavior;
    }
    if(!doc["night_brightness"].isUnbound()){if(!doc["night_brightness"].is<unsigned>())return false;s.brightness=doc["night_brightness"].as<unsigned>();}
    return valid_night_settings(s);
}
}
