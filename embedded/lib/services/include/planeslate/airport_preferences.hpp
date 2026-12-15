#pragma once
#include "planeslate/services.hpp"
#include <ArduinoJson.h>
#include <algorithm>

namespace planeslate::detail {
inline bool valid_airport_preferences(const Settings& settings){
    if((settings.mode==Mode::airport||!settings.airport_mode_code.empty())&&!valid_airport_mode_code(settings.airport_mode_code))return false;
    return std::any_of(settings.airport_screen_enabled.begin(),settings.airport_screen_enabled.end(),[](bool enabled){return enabled;})&&
           std::all_of(settings.airport_screen_seconds.begin(),settings.airport_screen_seconds.end(),[](unsigned seconds){return seconds>=1&&seconds<=120;});
}
inline bool read_airport_preferences(JsonVariantConst doc,Settings& settings){
    const auto code=doc["airport_mode_code"],enabled=doc["airport_screen_enabled"],seconds=doc["airport_screen_seconds"];
    if(!code.isUnbound()){
        if(!code.is<const char*>())return false;
        settings.airport_mode_code=code.as<std::string>();
    }
    if((!enabled.isUnbound()&&(!enabled.is<JsonArrayConst>()||enabled.size()!=4))||
       (!seconds.isUnbound()&&(!seconds.is<JsonArrayConst>()||seconds.size()!=4)))return false;
    for(unsigned i=0;i<4;++i){
        if(!enabled.isUnbound()){if(!enabled[i].is<bool>())return false;settings.airport_screen_enabled[i]=enabled[i].as<bool>();}
        if(!seconds.isUnbound()){if(!seconds[i].is<unsigned>())return false;settings.airport_screen_seconds[i]=seconds[i].as<unsigned>();}
    }
    return valid_airport_preferences(settings);
}
inline void write_airport_preferences(JsonDocument& doc,const Settings& settings){
    doc["airport_mode_code"]=settings.airport_mode_code;
    auto enabled=doc["airport_screen_enabled"].to<JsonArray>();for(bool value:settings.airport_screen_enabled)enabled.add(value);
    auto seconds=doc["airport_screen_seconds"].to<JsonArray>();for(unsigned value:settings.airport_screen_seconds)seconds.add(value);
}
}
