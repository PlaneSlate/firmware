#pragma once
#include <string>
namespace planeslate {
inline bool valid_display_theme(const std::string& value){return value=="dark"||value=="light";}
inline std::string supported_display_theme(const std::string& value){return valid_display_theme(value)?value:"dark";}
}
