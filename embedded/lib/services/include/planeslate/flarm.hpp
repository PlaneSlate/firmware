#pragma once
#include "planeslate/services.hpp"
#include <string_view>

namespace planeslate {

class FlarmTraffic {
public:
    void nmea(std::string_view sentence, Millis now);
    bool hub(const std::string& navigation, const std::string& aircraft, Millis now, std::int64_t utc);
    std::vector<Aircraft> snapshot(Millis now) const;
    std::optional<unsigned> alarm() const { return alarm_; }
private:
    struct Fix {
        Position position;
        std::optional<double> altitude_m;
        Millis at=0;
    };
    void update(Aircraft aircraft);
    std::optional<Fix> fix_;
    std::optional<double> gps_stamp_,gga_altitude_;
    Millis gps_at_=0,gga_at_=0;
    std::optional<unsigned> alarm_,hub_heartbeat_;
    Millis hub_advanced_=0;
    std::vector<Aircraft> tracks_;
};

}
