#pragma once
#include "planeslate/domain.hpp"
#include <ctime>
namespace planeslate {
struct WeatherHour {
    std::time_t at=0;
    std::optional<double> temperature,wind_kmh,direction,precipitation;
    std::optional<unsigned> code;
    std::optional<double> amount_mm; // Total over the preceding hour, never probability.
    bool day=true,day_valid=false;
};
struct WeatherDay {std::time_t at=0,sunrise=0,sunset=0;std::optional<double> minimum,maximum;};
struct WeatherSnapshot {
    bool available=false,day=true,day_valid=false;
    Position location;
    std::time_t updated=0,valid_at=0,sunrise=0,sunset=0;
    Millis next_attempt=0;
    std::optional<double> temperature,feels_like,humidity,pressure_hpa,visibility_m,wind_kmh,wind_direction,gust_kmh,dew_point,cloud_cover,precipitation,minimum,maximum;
    std::optional<unsigned> code;
    std::vector<WeatherHour> hourly; // Compact compatibility view.
    std::vector<WeatherHour> hours; // At most 72 immutable hourly model records.
    std::vector<WeatherDay> days;
    std::string timezone;
    std::optional<double> terrain_elevation_m;
    std::string status="Weather not loaded";
};
std::string weather_request_url(Position,const std::string& timezone,const std::string& api_key={});
bool parse_weather(const std::string&,Position,std::time_t retrieved,WeatherSnapshot&,const std::string& timezone={});
struct WeatherChance {std::time_t start=0,end=0;std::optional<double> probability;};
WeatherChance weather_next_hour(const WeatherSnapshot&,std::time_t now);
std::optional<double> weather_precipitation_24h(const WeatherSnapshot&,std::time_t now);
const WeatherDay* weather_local_day(const WeatherSnapshot&,std::time_t);
std::array<const WeatherHour*,8> weather_forecast(const WeatherSnapshot&,std::time_t now);
struct WeatherSun {std::time_t at=0,other=0;bool rise=false;};
WeatherSun weather_next_sun(const WeatherSnapshot&,std::time_t now);
std::optional<bool> weather_daylight(const WeatherSnapshot&,std::time_t at);
const char* weather_description(std::optional<unsigned> code,bool day=true);
class WeatherCache {
public:
    void configure(std::optional<Position>,const std::string& zone,bool enabled,unsigned interval_minutes);
    bool due(bool visible,bool online,bool clock_valid,bool sleeping,Millis now);
    bool accept(const std::string&,std::time_t retrieved,Millis now);
    void failure(const std::string&,Millis now,unsigned retry_after=0);
    std::uint64_t revision()const{return revision_;}
    const std::shared_ptr<const WeatherSnapshot>& snapshot()const{return snapshot_;}
private:
    std::optional<Position> location_;
    std::string zone_;
    bool enabled_=false,activated_=false;
    unsigned interval_=30,failures_=0;
    Millis next_=0;
    std::uint64_t revision_=0;
    std::shared_ptr<const WeatherSnapshot> snapshot_;
};
}
