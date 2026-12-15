#pragma once
void weather_rework_service_cases(const std::string&){
    std::ifstream file(std::filesystem::path(__FILE__).parent_path()/"fixtures/weather-model.json");CHECK(file);std::string raw((std::istreambuf_iterator<char>(file)),{});JsonDocument json;CHECK(!deserializeJson(json,raw));WeatherSnapshot w;const std::time_t now=json["current"]["time"].as<std::time_t>();CHECK(parse_weather(raw,{47.4581,8.5555},now,w));CHECK(w.hours.size()==49&&w.days.size()==3&&w.minimum==5&&w.maximum==8&&w.timezone=="Europe/Zurich");
    CHECK(weather_request_url({47,8},"UTC").find("forecast_hours=48")!=std::string::npos&&weather_request_url({47,8},"UTC").find("precipitation,")!=std::string::npos);
    auto total=weather_precipitation_24h(w,now);CHECK(total&&std::abs(*total-24)<1e-8);auto missing=w;missing.hours[9].amount_mm.reset();CHECK(!weather_precipitation_24h(missing,now));missing=w;missing.hours.erase(missing.hours.begin()+9);CHECK(!weather_precipitation_24h(missing,now));
    auto zero=w;for(auto& h:zero.hours)h.amount_mm=0;CHECK(weather_precipitation_24h(zero,now)==0);CHECK(!weather_precipitation_24h(w,now+3*86400));
    const auto chance=weather_next_hour(w,now);CHECK(chance.start==1793700000&&chance.end==1793703600&&chance.probability==20);
    const auto forecast=weather_forecast(w,now);CHECK(forecast[0]&&forecast[7]);for(unsigned i=1;i<8;++i)CHECK(forecast[i]->at-forecast[i-1]->at==10800);
    missing=w;const auto absent=forecast[2]->at;missing.hours.erase(std::remove_if(missing.hours.begin(),missing.hours.end(),[&](const auto& h){return h.at==absent;}),missing.hours.end());CHECK(!weather_forecast(missing,now)[2]&&weather_forecast(missing,now)[3]);
    const auto day_sun=weather_next_sun(w,now);CHECK(!day_sun.rise&&day_sun.at==1793721900);const auto night_sun=weather_next_sun(w,1793728800);CHECK(night_sun.rise&&night_sun.at==1793772840);CHECK(weather_local_day(w,1793748600)==&w.days[1]);CHECK(weather_daylight(w,now)==true&&weather_daylight(w,1793728800)==false);
    WeatherCache cache;cache.configure(Position{47.4581,8.5555},"Europe/Zurich",true,30);CHECK(cache.due(true,true,true,false,0));CHECK(cache.accept(raw,now,10));auto prior=cache.snapshot();for(unsigned i=0;i<100;++i)CHECK(!cache.due(true,true,true,false,100+i));cache.failure("Offline",1000);CHECK(cache.snapshot()->available&&cache.snapshot()->temperature==prior->temperature&&cache.snapshot()->valid_at==prior->valid_at);
    JsonDocument units;CHECK(!deserializeJson(units,raw));units["hourly_units"]["precipitation"]="inch";std::string bad;serializeJson(units,bad);WeatherSnapshot wrong;CHECK(parse_weather(bad,{47,8},now,wrong)&&!weather_precipitation_24h(wrong,now));
    // The two repeated local 02:30 times at the autumn transition share a local day.
    WeatherSnapshot autumn;autumn.timezone="Europe/Zurich";autumn.days.push_back({1792879200,1792908000,1792944000,{},{}});CHECK(weather_local_day(autumn,1792888200)&&weather_local_day(autumn,1792891800));
}
