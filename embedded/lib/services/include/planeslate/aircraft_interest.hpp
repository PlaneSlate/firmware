#pragma once
#include "planeslate/domain.hpp"
#include <cmath>
#include <map>
namespace planeslate {
struct AltitudeFilter {
    static constexpr double metres_per_foot = 0.3048;
    bool enabled = false;
    double minimum_m = 0;
    double maximum_m = 20000;

    bool valid() const {
        return std::isfinite(minimum_m) && std::isfinite(maximum_m) && minimum_m <= maximum_m;
    }
    bool allows(const Aircraft& aircraft) const {
        if (!enabled) return true;
        if (!aircraft.altitude_ft || !std::isfinite(*aircraft.altitude_ft)) return false;
        // Use the same provider-normalized altitude that PlaneSlate displays.
        const double metres = *aircraft.altitude_ft * metres_per_foot;
        return metres >= minimum_m && metres <= maximum_m;
    }
    bool operator==(const AltitudeFilter& other) const {
        return enabled == other.enabled && minimum_m == other.minimum_m && maximum_m == other.maximum_m;
    }
};
enum class SelectionMode { closest, interesting };
enum class LookMode { all, custom_selection };
enum class SpecialPriority { off, low, medium, high };
struct WatchEntry {std::string kind,key,label;};
inline constexpr std::array<unsigned,8> default_interest_weights{{13,13,13,13,12,12,12,12}};
struct InterestConfig {
    std::array<unsigned,8> weights=default_interest_weights;
    bool custom_interests=false;
    std::vector<WatchEntry> watchlist;
    bool special_enabled=true,special_all=true,legacy_selection=true;
    std::vector<std::string> special_categories;
    bool enabled=true,look_outside=true;
    bool special_highlights=true;
    SpecialPriority special_priority=SpecialPriority::medium;
    double look_distance_km=8,look_altitude_m=3000;
    Millis minimum_display_ms=20000;
    double switch_margin=12;
    LookMode look_mode=LookMode::all;
    std::vector<std::string> look_categories,look_types,look_airlines,look_families;
};
struct InterestScore { double total=0; bool potentially_visible=false,preferred=false,special=false; };
// Bounded, session-only observations: no extra SD writes or cloud dependencies.
class ObservationStatistics {
public:
    // Drop entries outside their scoring windows, including during quiet/offline ticks.
    void expire(Millis);
    void observe(const std::vector<PositionedAircraft>&,Millis);
    unsigned type_frequency(const std::string&,Millis) const;
    unsigned airline_frequency(const std::string&,Millis) const;
    void shown(const std::string&,Millis);
    bool recently_shown(const std::string&,Millis) const;
private:
    struct Entry { std::string type,airline;Millis seen=0; };
    std::map<std::string,Entry> entries_;
    std::map<std::string,Millis> shown_;
};
bool look_outside_eligible(const PositionedAircraft&,const InterestConfig&);
bool personal_interest_matches(const Aircraft&,const InterestConfig&);
bool look_interest_matches(const Aircraft&,const InterestConfig&);
bool valid_look_preferences(const InterestConfig&);
bool radar_filter_matches(RadarQuickFilter,const Aircraft&,const InterestConfig&);
bool watchlist_matches(const Aircraft&,const InterestConfig&);
InterestScore aircraft_interest(const PositionedAircraft&,const ObservationStatistics&,const InterestConfig&,Millis);
class AircraftSelector {
public:
    std::string select(const std::vector<PositionedAircraft>&,SelectionMode,const InterestConfig&,Millis,std::optional<double> sky_bearing={},const AltitudeFilter& altitude_filter={});
    void expire(Millis now){statistics_.expire(now);}
    void observe(const std::vector<PositionedAircraft>& p,Millis now){statistics_.observe(p,now);}
    const ObservationStatistics& statistics()const{return statistics_;}
    void reset(){selected_.clear();statistics_={};}
private:
    ObservationStatistics statistics_;
    std::string selected_;
    Millis selected_at_=0;
};
std::optional<PositionedAircraft> look_outside_candidate(const std::vector<PositionedAircraft>&,const ObservationStatistics&,const InterestConfig&,Millis);
} // namespace planeslate
