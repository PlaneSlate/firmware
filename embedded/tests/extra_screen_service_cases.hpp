#pragma once
#include "planeslate/weather.hpp"
#include "planeslate/plus_preferences.hpp"
#include "planeslate/local_time.hpp"
void extra_screen_service_cases(){
    {Settings original;CHECK(original.statistics_logo_style=="tail");JsonDocument choice;choice["statistics_logo_style"]="standard";CHECK(apply_plus_preferences(choice.as<JsonVariantConst>(),original));JsonDocument stored;write_plus_preferences(stored,original);Settings loaded;CHECK(apply_plus_preferences(stored.as<JsonVariantConst>(),loaded)&&loaded.statistics_logo_style=="standard");choice["statistics_logo_style"]="unknown";CHECK(!apply_plus_preferences(choice.as<JsonVariantConst>(),loaded));}
    {Settings saved;CHECK(saved.statistics_logos_enabled);JsonDocument options;
        options["statistics_logos_enabled"]=false;
        CHECK(apply_plus_preferences(options.as<JsonVariantConst>(),saved)&&!saved.statistics_logos_enabled);
        std::string wire;CHECK(encode_settings(saved,wire));
        Settings reopened;CHECK(decode_settings(wire,reopened)&&!reopened.statistics_logos_enabled);
    }
    Settings prefs;prefs.sky_bearing=225;prefs.sky_fov=120;prefs.sky_distance_km=37.5;prefs.observer_elevation_m=515;prefs.password="keep-me";JsonDocument encoded;write_plus_preferences(encoded,prefs);Settings restored;CHECK(apply_plus_preferences(encoded.as<JsonVariantConst>(),restored));CHECK(restored.sky_bearing==225&&restored.sky_fov==120&&restored.sky_distance_km==37.5&&restored.observer_elevation_m==515);
    for(const auto* raw:{"{\"sky_bearing\":360}","{\"sky_fov\":121}","{\"sky_distance_km\":0.4}","{\"sky_distance_km\":101}","{\"sky_distance_km\":true}","{\"sky_interactive\":1}","{\"history_days\":31}","{\"observer_elevation_m\":9001}"}){JsonDocument d;deserializeJson(d,raw);Settings unchanged;CHECK(!apply_plus_preferences(d.as<JsonVariantConst>(),unchanged));}
    JsonDocument clear;clear["observer_elevation_m"]=nullptr;CHECK(apply_plus_preferences(clear.as<JsonVariantConst>(),restored)&&!restored.observer_elevation_m);
    CHECK(weather_request_url({47.2,7.8},"Europe/Zurich").find("timezone=Europe%2FZurich")!=std::string::npos);CHECK(weather_request_url({47.2,7.8},"Europe/Zurich","abc").find("customer-api.open-meteo.com")==8);CHECK(weather_request_url({91,0},"UTC").empty());
    constexpr std::time_t at=1793534400;JsonDocument d;d["elevation"]=515;d["current_units"]["temperature_2m"]="°C";d["current_units"]["wind_speed_10m"]="km/h";d["current_units"]["pressure_msl"]="hPa";d["current"]["time"]=at;d["current"]["temperature_2m"]=12;d["current"]["weather_code"]=2;d["current"]["is_day"]=1;
    for(unsigned i=0;i<24;++i){d["hourly"]["time"][i]=at+i*3600;for(const auto* field:{"temperature_2m","weather_code","is_day","wind_speed_10m","wind_direction_10m","precipitation_probability","dew_point_2m","visibility"})d["hourly"][field][i]=field==std::string("visibility")?10000:12;}
    std::string raw;serializeJson(d,raw);WeatherSnapshot weather;CHECK(parse_weather(raw,{47.2,7.8},at,weather));CHECK(weather.available&&weather.temperature==12&&weather.terrain_elevation_m==515&&weather.hourly.size()==8&&weather.visibility_m==10000);CHECK(!parse_weather(raw,{47.2,7.8},at+20000,weather));
    WeatherCache cache;cache.configure(Position{47.2,7.8},"Europe/Zurich",true,30);CHECK(!cache.due(false,true,true,false,0));CHECK(!cache.due(true,false,true,false,0));CHECK(cache.due(true,true,true,false,0));CHECK(cache.accept(raw,at,1000));CHECK(!cache.due(false,true,true,false,1800000));CHECK(cache.due(false,true,true,false,1801000));cache.failure("offline",1801000);CHECK(cache.snapshot()->available&&cache.snapshot()->updated==at);CHECK(!cache.due(true,true,true,false,1801001));cache.configure(Position{48,8},"Europe/Zurich",true,30);CHECK(!cache.snapshot());
    d["current_units"]["temperature_2m"]="°F";raw.clear();serializeJson(d,raw);CHECK(!parse_weather(raw,{47.2,7.8},at,weather));
    MemoryFiles files;Aircraft a;a.icao24="4b1801";a.registration="HB-JCA";a.type_icao="A320";a.airline_icao="SWR";a.altitude_ft=10000;auto special=std::make_shared<CatalogIdentity>();special->special_categories={"government"};a.catalog=special;std::vector<PositionedAircraft> population{{a,8,0},{a,8,0}};
    {
        TodayStore store(files);CHECK(store.begin_day("2026-11-01"));CHECK(store.observe(population));CHECK(store.observe_routes({{"4b1801","SWR1","EGLL","LSZH","ZRH","Zurich"},{"4b1801","SWR1","EGLL","LSZH","ZRH","Zurich"},{"4b1802","SWR2","LSZH","EGLL","LHR","London"}}));TodaySummary summary;CHECK(store.summary(summary,"LSZH|ZRH"));CHECK(summary.unique_aircraft==1&&summary.destinations.size()==1&&summary.destinations[0].code=="LHR"&&summary.destinations[0].count==1);
        CHECK(store.observe_history(population,at,"Europe/Zurich",7,0));CHECK(store.observe_history(population,at+30,"Europe/Zurich",7,30000));CHECK(files.writes<20);CHECK(store.flush_history());TrafficHistorySnapshot h;CHECK(store.history(h,"today","aircraft",at+60,"Europe/Zurich",7));CHECK(h.available&&h.partial&&h.aircraft==1&&h.airlines==1&&h.types==1&&h.special==1&&h.average_altitude_ft==10000&&h.hours.size()==24);
    }
    {TodayStore store(files);TrafficHistorySnapshot h;CHECK(store.history(h,"today","airlines",at+60,"Europe/Zurich",7));CHECK(h.aircraft==1&&h.available);CHECK(store.observe_history(population,at+3600,"Europe/Zurich",7,1000));CHECK(store.history(h,"last24","types",at+3660,"Europe/Zurich",7));CHECK(h.aircraft==1&&h.types==1);unsigned appearances=0;for(const auto& hour:h.hours)appearances+=hour.aircraft;CHECK(appearances==2);}
    {
        AtomicStore disk(files);
        CHECK(disk.save("hist-"+std::to_string(at-3600),"invalid hour",1024));
        TodayStore store(files);TrafficHistorySnapshot h;
        CHECK(store.history(h,"today","aircraft",at+60,"Europe/Zurich",7));
        CHECK(h.available&&h.aircraft==1&&h.unreadable_hours==1&&h.requested_period=="today");
        CHECK(store.history(h,"last24","types",at+60,"Europe/Zurich",7));
        CHECK(h.available&&h.unreadable_hours==1&&h.requested_period=="last24");
    }
    {
        MemoryFiles damaged;AtomicStore disk(damaged);
        const auto hour="hist-"+std::to_string(at);
        CHECK(disk.save(hour,"invalid hour",1024));
        TodayStore store(damaged);TrafficHistorySnapshot h;
        CHECK(store.observe_history(population,at,"Europe/Zurich",7,0));
        CHECK(store.history(h,"today","aircraft",at+60,"Europe/Zurich",7));
        CHECK(h.available&&h.aircraft==1&&h.unreadable_hours==1);
        CHECK(store.observe_history(population,at+3600,"Europe/Zurich",7,3600000));
        CHECK(store.flush_history()&&disk.load(hour,1024).data=="invalid hour");
        CHECK(disk.load("hist-"+std::to_string(at+3600),1024).status==ReadStatus::ok);
    }
    // Europe/Zurich's actual calendar has 23/25 hours at DST changes.
    for(const auto test:std::vector<std::pair<std::time_t,unsigned>>{{1774785600,23},{1792929600,25}}){MemoryFiles empty;TodayStore store(empty);TrafficHistorySnapshot h;CHECK(store.history(h,"today","aircraft",test.first,"Europe/Zurich",7));CHECK(h.hours.size()==test.second&&!h.available);}
    {MemoryFiles empty;TodayStore store(empty);TrafficHistorySnapshot h;CHECK(store.observe_history(population,at,"Asia/Kolkata",7,0));CHECK(store.history(h,"today","aircraft",at+60,"Asia/Kolkata",7));CHECK(h.hours.size()==24&&h.aircraft==1);}
}
