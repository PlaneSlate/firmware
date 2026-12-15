#include "planeslate/weather.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/local_time.hpp"
#include <algorithm>
#include <cstdio>
#include <cmath>
namespace planeslate {
namespace {
std::string url_part(const std::string& value){const char* hex="0123456789ABCDEF";std::string out;for(unsigned char c:value){if((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.')out+=c;else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}return out;}
std::optional<double> number(JsonVariantConst value,double lo,double hi){if(!value.is<double>())return {};const auto n=value.as<double>();return std::isfinite(n)&&n>=lo&&n<=hi?std::optional<double>{n}:std::nullopt;}
std::time_t timestamp(JsonVariantConst value){if(!value.is<std::uint64_t>())return 0;const auto n=value.as<std::uint64_t>();return n>=1704067200ULL&&n<=7258118400ULL?static_cast<std::time_t>(n):0;}
std::optional<unsigned> condition(JsonVariantConst value){auto n=number(value,0,99);return n&&std::floor(*n)==*n?std::optional<unsigned>{unsigned(*n)}:std::nullopt;}
}
std::string weather_request_url(Position location,const std::string& timezone,const std::string& api_key){
    if(!valid_position(location)||timezone.empty()||timezone.size()>80||api_key.size()>256||api_key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return {};
    char coordinates[96];std::snprintf(coordinates,sizeof(coordinates),"latitude=%.6f&longitude=%.6f",location.latitude,location.longitude);
    return std::string(api_key.empty()?"https://api.open-meteo.com/v1/forecast?":"https://customer-api.open-meteo.com/v1/forecast?")+coordinates+
        "&timezone="+url_part(timezone)+"&timeformat=unixtime&forecast_days=3&forecast_hours=48&past_hours=1&wind_speed_unit=kmh&temperature_unit=celsius&current=temperature_2m,apparent_temperature,relative_humidity_2m,weather_code,is_day,cloud_cover,wind_speed_10m,wind_direction_10m,wind_gusts_10m,pressure_msl&hourly=temperature_2m,weather_code,is_day,wind_speed_10m,wind_direction_10m,precipitation_probability,precipitation,dew_point_2m,visibility&daily=sunrise,sunset,temperature_2m_max,temperature_2m_min"+(api_key.empty()?"":"&apikey="+url_part(api_key));
}
bool parse_weather(const std::string& raw,Position location,std::time_t retrieved,WeatherSnapshot& result,const std::string& fallback_zone){
    if(raw.size()>65536||!valid_position(location)||retrieved<1704067200)return false;
    detail::BudgetAllocator budget(256*1024,true);JsonDocument doc(&budget);
    if(!detail::parse(doc,raw)||doc["error"]==true||!doc["current"].is<JsonObjectConst>()||!doc["hourly"].is<JsonObjectConst>())return false;
    const auto units=doc["current_units"];
    if(units["temperature_2m"]!="°C"||units["wind_speed_10m"]!="km/h"||units["pressure_msl"]!="hPa")return false;
    for(const auto& field:std::array<std::pair<const char*,const char*>,6>{{{"temperature_2m","°C"},{"wind_speed_10m","km/h"},{"dew_point_2m","°C"},{"visibility","m"},{"precipitation_probability","%"},{"precipitation","mm"}}})if(!doc["hourly_units"][field.first].isUnbound()&&doc["hourly_units"][field.first]!=field.second){if(std::string(field.first)!="precipitation")return false;}
    WeatherSnapshot next;next.timezone=doc["timezone"].is<const char*>()?doc["timezone"].as<std::string>():fallback_zone;
    if(next.timezone.size()>96||next.timezone.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_+-/")!=std::string::npos)return false;
    next.location=location;next.updated=retrieved;const auto current=doc["current"];next.valid_at=timestamp(current["time"]);
    next.terrain_elevation_m=number(doc["elevation"],-500,9000);
    if(!next.valid_at||std::abs(double(next.valid_at)-retrieved)>10800)return false;
    next.temperature=number(current["temperature_2m"],-100,70);next.feels_like=number(current["apparent_temperature"],-120,90);next.humidity=number(current["relative_humidity_2m"],0,100);next.pressure_hpa=number(current["pressure_msl"],800,1150);
    next.wind_kmh=number(current["wind_speed_10m"],0,500);next.wind_direction=number(current["wind_direction_10m"],0,360);next.gust_kmh=number(current["wind_gusts_10m"],0,600);next.cloud_cover=number(current["cloud_cover"],0,100);next.code=condition(current["weather_code"]);next.day_valid=current["is_day"]==0||current["is_day"]==1;next.day=current["is_day"]!=0;
    const auto hourly=doc["hourly"];const auto times=hourly["time"].as<JsonArrayConst>();
    if(times.isNull()||times.size()>72)return false;
    for(const char* field:{"temperature_2m","weather_code","is_day","wind_speed_10m","wind_direction_10m","precipitation_probability","dew_point_2m","visibility"})if(!hourly[field].is<JsonArrayConst>()||hourly[field].size()!=times.size())return false;
    std::time_t previous=0;std::size_t nearest=0;double delta=1e20;
    for(std::size_t i=0;i<times.size();++i){const auto at=timestamp(times[i]);if(!at||at<=previous)return false;previous=at;const double d=std::abs(double(at-next.valid_at));if(d<delta){delta=d;nearest=i;}}
    if(times.size()&&delta<=7200){next.visibility_m=number(hourly["visibility"][nearest],0,200000);next.dew_point=number(hourly["dew_point_2m"][nearest],-120,70);next.precipitation=number(hourly["precipitation_probability"][nearest],0,100);}
    const bool amounts=hourly["precipitation"].is<JsonArrayConst>()&&hourly["precipitation"].size()==times.size()&&doc["hourly_units"]["precipitation"]=="mm";
    std::time_t last=0;
    for(std::size_t i=0;i<times.size();++i){const auto at=timestamp(times[i]);
        WeatherHour hour;hour.at=at;hour.temperature=number(hourly["temperature_2m"][i],-100,70);hour.wind_kmh=number(hourly["wind_speed_10m"][i],0,500);hour.direction=number(hourly["wind_direction_10m"][i],0,360);hour.precipitation=number(hourly["precipitation_probability"][i],0,100);hour.code=condition(hourly["weather_code"][i]);hour.day_valid=hourly["is_day"][i]==0||hourly["is_day"][i]==1;hour.day=hourly["is_day"][i]!=0;
        if(amounts)hour.amount_mm=number(hourly["precipitation"][i],0,1000);
        next.hours.push_back(hour);
        if(next.hourly.size()<8&&at>=next.valid_at-900&&(!last||at-last>=10800)){next.hourly.push_back(hour);last=at;}
    }
    const auto daily=doc["daily"];const auto days=daily["time"].as<JsonArrayConst>();
    if(!days.isNull()&&days.size()<=3){for(unsigned i=0;i<days.size();++i){WeatherDay day;day.at=timestamp(days[i]);if(!day.at)continue;day.sunrise=timestamp(daily["sunrise"][i]);day.sunset=timestamp(daily["sunset"][i]);day.minimum=number(daily["temperature_2m_min"][i],-100,70);day.maximum=number(daily["temperature_2m_max"][i],-100,70);if(day.minimum&&day.maximum&&*day.minimum>*day.maximum){day.minimum.reset();day.maximum.reset();}next.days.push_back(day);}}
    if(const auto* today=weather_local_day(next,retrieved)){next.sunrise=today->sunrise;next.sunset=today->sunset;next.minimum=today->minimum;next.maximum=today->maximum;}
    next.available=next.temperature.has_value()||next.code.has_value()||next.wind_kmh.has_value();if(!next.available)return false;
    next.status="Open-Meteo · Model forecast";result=std::move(next);return true;
}
WeatherChance weather_next_hour(const WeatherSnapshot& w,std::time_t now){
    if(now<=0)return {};for(const auto& h:w.hours)if(h.at-3600>=now&&h.at-3600<now+3600)return {h.at-3600,h.at,h.precipitation};return {};
}
std::optional<double> weather_precipitation_24h(const WeatherSnapshot& w,std::time_t now){
    if(now<=0)return {};double sum=0;std::time_t covered=now;
    for(const auto& h:w.hours){const auto from=std::max(now,h.at-3600),to=std::min(now+86400,h.at);if(to<=from)continue;
        if(from!=covered||!h.amount_mm||!std::isfinite(*h.amount_mm)||*h.amount_mm<0)return {};sum+=*h.amount_mm*double(to-from)/3600.;covered=to;
    }return covered==now+86400?std::optional<double>{sum}:std::nullopt;
}
const WeatherDay* weather_local_day(const WeatherSnapshot& w,std::time_t at){
    std::tm selected{};if(!timezone_local_time(w.timezone,at,selected))return nullptr;
    for(const auto& d:w.days){std::tm day{};if(timezone_local_time(w.timezone,d.at,day)&&selected.tm_year==day.tm_year&&selected.tm_yday==day.tm_yday)return &d;}return nullptr;
}
std::array<const WeatherHour*,8> weather_forecast(const WeatherSnapshot& w,std::time_t now){
    std::array<const WeatherHour*,8> result{};if(now<=0)return result;const auto& hours=w.hours.empty()?w.hourly:w.hours;std::time_t start=0;
    for(const auto& h:hours)if(h.at>=now&&h.at<now+10800){start=h.at;break;}if(!start)return result;
    for(unsigned i=0;i<8;++i)for(const auto& h:hours)if(h.at==start+i*10800){result[i]=&h;break;}return result;
}
WeatherSun weather_next_sun(const WeatherSnapshot& w,std::time_t now){
    WeatherSun result;if(now<=0)return result;for(const auto& d:w.days)for(bool rise:{true,false}){const auto at=rise?d.sunrise:d.sunset;if(at>now&&(!result.at||at<result.at))result={at,rise?d.sunset:d.sunrise,rise};}return result;
}
std::optional<bool> weather_daylight(const WeatherSnapshot& w,std::time_t at){
    if(const auto* d=weather_local_day(w,at);d&&d->sunrise&&d->sunset)return at>=d->sunrise&&at<d->sunset;return {};
}
const char* weather_description(std::optional<unsigned> code,bool day){
    if(!code)return "Conditions unavailable";switch(*code){case 0:return day?"Clear sky":"Clear night";case 1:return "Mainly clear";case 2:return "Partly cloudy";case 3:return "Overcast";case 45:case 48:return "Fog";case 51:case 53:case 55:return "Drizzle";case 56:case 57:return "Freezing drizzle";case 61:case 63:case 65:return "Rain";case 66:case 67:return "Freezing rain";case 71:case 73:case 75:case 77:return "Snow";case 80:case 81:case 82:return "Rain showers";case 85:case 86:return "Snow showers";case 95:case 96:case 99:return "Thunderstorm";default:return "Conditions unavailable";}
}
void WeatherCache::configure(std::optional<Position> location,const std::string& zone,bool enabled,unsigned interval){
    interval_=std::clamp(interval,15u,180u);
    const bool changed=location_.has_value()!=location.has_value()||(location&&location_&&(location->latitude!=location_->latitude||location->longitude!=location_->longitude))||zone_!=zone||enabled_!=enabled;
    if(changed){location_=location;zone_=zone;enabled_=enabled;activated_=false;next_=0;failures_=0;snapshot_.reset();++revision_;}
}
bool WeatherCache::due(bool visible,bool online,bool clock_valid,bool sleeping,Millis now){
    if(visible&&enabled_)activated_=true;
    return enabled_&&activated_&&location_&&valid_position(*location_)&&!zone_.empty()&&online&&clock_valid&&!sleeping&&now>=next_;
}
bool WeatherCache::accept(const std::string& raw,std::time_t retrieved,Millis now){
    auto next=std::make_shared<WeatherSnapshot>();
    if(!location_||!parse_weather(raw,*location_,retrieved,*next,zone_)){failure("Weather response invalid",now);return false;}
    if(next->timezone.empty()||next->timezone=="auto"){failure("Weather timezone unavailable",now);return false;}
    failures_=0;next_=now+Millis(interval_)*60000;next->next_attempt=next_;snapshot_=std::move(next);return true;
}
void WeatherCache::failure(const std::string& reason,Millis now,unsigned retry_after){
    ++failures_;const auto delay=std::max<unsigned>(std::min(1800u,300u*(1u<<std::min(failures_-1,3u))),std::min(3600u,retry_after));next_=now+Millis(delay)*1000;
    auto next=snapshot_?std::make_shared<WeatherSnapshot>(*snapshot_):std::make_shared<WeatherSnapshot>();
    next->next_attempt=next_;next->status=reason;next->location=location_.value_or(Position{});snapshot_=std::move(next);
}
}
