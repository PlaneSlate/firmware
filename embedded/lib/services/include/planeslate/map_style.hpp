#pragma once
#include <string>
namespace planeslate {
inline unsigned carto_brightness(const std::string& s){return s=="dark-matter"?150:s=="positron"||s=="voyager"?80:100;}
inline bool stadia_style(const std::string& s) {return s=="stamen-toner-lite"||s=="stamen-toner-dark"||s=="stamen-toner-auto"||s=="stamen-terrain";}
inline bool dark_map_style(const std::string& s) {return s=="dark-matter"||s=="stamen-toner-dark"||s=="stamen-toner-auto";}
inline const char* stadia_tiles(const std::string& s) {return s=="stamen-toner-lite"||s=="stamen-toner-auto"?"stamen_toner_lite":s=="stamen-toner-dark"?"stamen_toner_dark":"stamen_terrain";}
inline std::string effective_map_style(const std::string& s,bool night){return s=="stamen-toner-auto"?(night?"stamen-toner-dark":"stamen-toner-lite"):s;}
inline bool valid_map_style(const std::string& s) {
    return s=="osm"||s=="dark-matter"||s=="positron"||s=="voyager"||stadia_style(s);
}
inline bool valid_carto_key(const std::string& s) {
    return s.size()<=256&&s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")==std::string::npos;
}
inline const char* carto_tiles(const std::string& s) {
    return s=="dark-matter"?"dark_all":s=="positron"?"light_all":"voyager";
}
} // namespace planeslate
