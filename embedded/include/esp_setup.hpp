#pragma once
#include "planeslate/setup.hpp"
#include <ctime>
namespace planeslate::esp {
void start_setup(SettingsStore&, Settings&, ReadStatus, Product, Millis now);
void tick_setup(Millis now);
bool setup_ready();
SetupResponse device_settings_status();
SetupResponse device_settings_action(const std::string& path,const std::string& body,Millis now);
bool setup_local_network_ready();
bool setup_network_connected();
bool setup_access_point_active();
bool local_device_time(const std::string& timezone,std::time_t utc,std::tm& out);
bool place_search_pending();
bool setup_response_pending();
std::optional<Position> offline_airport_position(const std::string&);
std::optional<Position> offline_airport_mode_position(const std::string&);
void set_setup_diagnostics(const SetupDiagnostics&);
}
