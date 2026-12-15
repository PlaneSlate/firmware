#pragma once
#include <array>
#include <string>
namespace planeslate {
struct RadarCategory {const char* id;const char* name;};
inline constexpr std::array<RadarCategory,8> radar_categories{{
    {"airliner_standard","Standard Airliner"},
    {"airliner_heavy","Heavy Airliner"},
    {"small_aircraft","Small Aircraft"},
    {"business_jet","Business Jet"},
    {"helicopter","Helicopter"},
    {"glider","Glider"},
    {"balloon","Balloon / Airship"},
    {"military","Military"},
}};
inline int radar_category_index(const std::string& id){for(unsigned i=0;i<radar_categories.size();++i)if(id==radar_categories[i].id)return i;return -1;}
inline bool valid_radar_symbol(const std::string& id){return id.empty()||radar_category_index(id)>=0;}
}
