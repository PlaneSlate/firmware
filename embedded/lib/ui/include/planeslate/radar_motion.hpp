#pragma once
#include "planeslate/domain.hpp"
#include <unordered_map>

namespace planeslate::ui {
struct PredictedRadarTrail {
    Position from,to;
    std::optional<double> altitude_ft;
    double altitude_change_ft=0;
};
std::optional<Millis> landing_prediction_limit(Position,double heading,double speed_kt,double altitude_ft,double vertical_fpm);
// Presentation state only. Recorded traffic and trails retain the received fixes.
class RadarMotion {
public:
    static constexpr Millis frame_interval=200;
    void update(const std::vector<PositionedAircraft>&,Millis now,bool prediction=false);
    void clear(){tracks_.clear();moving_=false;}
    bool moving()const{return moving_;}
    bool intermediate_frame()const;
    std::optional<Position> position(const Aircraft&)const;
    bool estimated(const Aircraft&)const;
    std::optional<PredictedRadarTrail> predicted_trail(const Aircraft&)const;

private:
    struct Track {
        Position from,target;
        Millis started=0, fresh_until=0;
        std::optional<double> fix_time;
        AircraftSource source=AircraftSource::unknown;
        bool present=false, sliding=false;
        Millis forecast_from=0, forecast_until=0;
        double heading=0, speed=0;
        bool correction_from_estimate=false;
        std::optional<double> altitude_ft={};
        double vertical_fpm=0;
        std::optional<Millis> landing_limit{};
    };
    static Position displayed(const Track&,Millis);
    static bool estimated(const Track&,Millis);
    std::unordered_map<std::string,Track> tracks_;
    Millis frame_at_=0;
    bool moving_=false;
    bool prediction_enabled_=false;
};
}
