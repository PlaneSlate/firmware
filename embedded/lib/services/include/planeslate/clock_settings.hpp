#pragma once
#include "planeslate/services.hpp"
namespace planeslate {
inline bool valid_clock_style(const std::string& style){return style=="digital"||style=="split-flap"||style=="analog";}
// Split-Flap is the default. Normalize saved values without discarding
// unrelated preferences, including when an Analog configuration reaches Plus.
inline std::string supported_clock_style(const std::string& style,unsigned width){
    return valid_clock_style(style)&&!(width==1280&&style=="analog")?style:"split-flap";
}
}
