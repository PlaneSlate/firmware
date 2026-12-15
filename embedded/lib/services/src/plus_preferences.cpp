#include "planeslate/plus_preferences.hpp"
#include <cmath>
namespace planeslate {
namespace {
struct Flag {const char* key;bool Settings::* member;};
constexpr Flag flags[]={{"statistics_logos_enabled",&Settings::statistics_logos_enabled},{"sky_enabled",&Settings::sky_enabled},{"sky_rotate",&Settings::sky_rotate},{"sky_labels",&Settings::sky_labels},{"sky_guides",&Settings::sky_guides},{"sky_background",&Settings::sky_background},{"sky_interactive",&Settings::sky_interactive},{"sky_compass",&Settings::sky_compass}};
struct Number {const char* key;unsigned Settings::* member;};
constexpr Number numbers[]={{"sky_elevation",&Settings::sky_elevation},{"sky_bearing",&Settings::sky_bearing},{"sky_fov",&Settings::sky_fov},{"sky_seconds",&Settings::sky_seconds},{"history_days",&Settings::history_days}};
struct Text {const char* key;std::string Settings::* member;};
const Text texts[]={{"radar_label_mode",&Settings::radar_label_mode},{"nearby_sort",&Settings::nearby_sort},{"statistics_logo_style",&Settings::statistics_logo_style},{"timeline_period",&Settings::timeline_period},{"timeline_mode",&Settings::timeline_mode}};
}
bool plus_preference_key(const std::string& key){if(key=="observer_elevation_m"||key=="sky_distance_km")return true;for(const auto& row:flags)if(key==row.key)return true;for(const auto& row:numbers)if(key==row.key)return true;for(const auto& row:texts)if(key==row.key)return true;return false;}
bool valid_plus_preferences(const Settings& s){
    if(s.radar_label_mode!="minimal"&&s.radar_label_mode!="smart"&&s.radar_label_mode!="detailed")return false;
    if(s.sky_elevation!=15&&s.sky_elevation!=10&&s.sky_elevation!=30&&s.sky_elevation!=60&&s.sky_elevation!=90)return false;
    if(s.nearby_sort!="distance"&&s.nearby_sort!="altitude"&&s.nearby_sort!="speed")return false;
    if(s.statistics_logo_style!="tail"&&s.statistics_logo_style!="standard")return false;
    if(!std::isfinite(s.sky_distance_km)||s.sky_distance_km<.5||s.sky_distance_km>100)return false;
    if(s.sky_bearing>=360||(s.sky_fov!=90&&s.sky_fov!=120&&s.sky_fov!=180&&s.sky_fov!=360)||s.history_days<1||s.history_days>30)return false;
    for(auto seconds:{s.sky_seconds,s.nearby_seconds})if(seconds<1||seconds>120)return false;
    if(s.observer_elevation_m&&(!std::isfinite(*s.observer_elevation_m)||*s.observer_elevation_m< -500||*s.observer_elevation_m>9000))return false;
    return (s.timeline_mode=="aircraft"||s.timeline_mode=="airlines"||s.timeline_mode=="types")&&(s.timeline_period=="today"||s.timeline_period=="yesterday"||s.timeline_period=="last24");
}
bool apply_plus_preferences(JsonVariantConst doc,Settings& settings){
    for(const auto& row:flags)if(!doc[row.key].isUnbound()){if(!doc[row.key].is<bool>())return false;settings.*(row.member)=doc[row.key].as<bool>();}
    for(const auto& row:numbers)if(!doc[row.key].isUnbound()){if(!doc[row.key].is<unsigned>())return false;settings.*(row.member)=doc[row.key].as<unsigned>();}
    for(const auto& row:texts)if(!doc[row.key].isUnbound()){if(!doc[row.key].is<const char*>())return false;settings.*(row.member)=doc[row.key].as<std::string>();}
    if(!doc["sky_distance_km"].isUnbound()){if(!doc["sky_distance_km"].is<double>())return false;settings.sky_distance_km=doc["sky_distance_km"].as<double>();}
    if(!doc["observer_elevation_m"].isUnbound()){if(doc["observer_elevation_m"].isNull())settings.observer_elevation_m.reset();else{if(!doc["observer_elevation_m"].is<double>())return false;settings.observer_elevation_m=doc["observer_elevation_m"].as<double>();}}
    settings.nearby_enabled=settings.nearby_rotate=false;
    return valid_plus_preferences(settings);
}
void write_plus_preferences(JsonDocument& doc,const Settings& settings){doc["sky_distance_km"]=settings.sky_distance_km;for(const auto& row:flags)doc[row.key]=settings.*(row.member);for(const auto& row:numbers)doc[row.key]=settings.*(row.member);for(const auto& row:texts)doc[row.key]=settings.*(row.member);if(settings.observer_elevation_m)doc["observer_elevation_m"]=*settings.observer_elevation_m;else doc["observer_elevation_m"]=nullptr;}
}
