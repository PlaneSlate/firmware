#pragma once
#include "planeslate/services.hpp"
#include "planeslate/statistics_browser.hpp"
#include "planeslate/map_interaction.hpp"
namespace planeslate::esp {
bool start_ui();
// Owned immutable snapshot; caller frees with heap_caps_free after HTTP send.
std::uint8_t* capture_display(std::size_t& bytes);
const MapExploration& map_exploration();
std::string selected_airport_id();
struct ProximityPaint {
    bool open=false,radar_reused=false;
    unsigned opening=0,tiles_loaded=0,tiles_expected=0;
    std::optional<Millis> first_ms,complete_ms;
};
struct UiHealth {
    ProximityPaint proximity;bool display=false,touch=false;
    unsigned page=0,alliance_offset=0,brightness=0,count=0,errors=0,last_us=0,mean_us=0;
    unsigned radar_intermediate_frames=0;
    bool tracking=false,sleeping=false;bool night_enabled=false,night_time_valid=false;
    NightBehavior night_mode=NightBehavior::off,night_scheduled=NightBehavior::off;
    StatisticsRequest statistics_request;bool timeline_visible=false,tracking_near=false,airport_map_visible=false;
    std::optional<Aircraft> detail_target;std::shared_ptr<const Airport> airport_target,weather_target;
    std::string timeline_period{},timeline_mode{},airport_selected_icao24;
};
unsigned aircraft_detail_kind();
UiHealth ui_health();
void tick_ui(Settings&,SettingsStore&,Navigation&,Millis);
}
