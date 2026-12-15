#pragma once
#include "planeslate/services.hpp"
#include <ArduinoJson.h>
namespace planeslate {
bool plus_preference_key(const std::string&);
bool valid_plus_preferences(const Settings&);
bool apply_plus_preferences(JsonVariantConst,Settings&);
void write_plus_preferences(JsonDocument&,const Settings&);
}
