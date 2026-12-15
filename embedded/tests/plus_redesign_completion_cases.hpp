#pragma once
#include "planeslate/plus_preferences.hpp"
void plus_redesign_completion_cases(const std::string& output){
    ui::PlusControls controls;
    CHECK(controls.clock_tick(true,100));CHECK(controls.clock_visible);
    CHECK(!controls.clock_tick(true,10099));CHECK(controls.clock_visible);
    CHECK(controls.clock_tick(true,10100));CHECK(!controls.clock_visible);
    controls.clock_activity(12000);CHECK(controls.clock_visible);
    CHECK(!controls.clock_tick(true,21999));CHECK(controls.clock_tick(true,22000));
    controls.clock_tick(false,23000);CHECK(controls.clock_tick(true,24000)&&controls.clock_visible);
    for(const auto* mode:{"minimal","smart","detailed"})for(unsigned elevation:{10u,15u,30u,60u,90u}){
        Settings settings;JsonDocument input;input["radar_label_mode"]=mode;input["sky_elevation"]=elevation;
        CHECK(apply_plus_preferences(input.as<JsonVariantConst>(),settings));CHECK(settings.radar_label_mode==mode&&settings.sky_elevation==elevation);
        JsonDocument roundtrip;write_plus_preferences(roundtrip,settings);Settings restored;CHECK(apply_plus_preferences(roundtrip.as<JsonVariantConst>(),restored));CHECK(restored.radar_label_mode==mode&&restored.sky_elevation==elevation);
    }
    {Settings settings;JsonDocument input;input["radar_label_mode"]="broken";CHECK(!apply_plus_preferences(input.as<JsonVariantConst>(),settings));}
    {Settings settings;JsonDocument input;input["sky_elevation"]=0;CHECK(!apply_plus_preferences(input.as<JsonVariantConst>(),settings));}
    auto pool=std::make_unique<TrailStorage>();AircraftTrails history(pool.get());Aircraft a;a.icao24="abc123";a.seen_seconds=0;a.position_seen_seconds=0;a.altitude_ft=1000;
    for(Millis now=10000;now<=610000;now+=10000){a.position=Position{47.,8.+double(now-10000)/10000000};a.observed_at=a.position_age_reference=now;history.observe(a,now);const auto* trail=history.find(a.icao24);CHECK(trail&&trail->first_seen==10000);}
    CHECK(history.find(a.icao24)->point(0).at>10000); // Rolling trail does not truncate session duration.
    history.expire(1000000);CHECK(!history.find(a.icao24));a.observed_at=a.position_age_reference=1000000;history.observe(a,1000000);CHECK(history.find(a.icao24)->first_seen==1000000);
    history.clear();a.position=Position{47,8};a.altitude_ft.reset();
    for(Millis now=10000;now<=610000;now+=10000){a.observed_at=a.position_age_reference=now;history.observe(a,now);CHECK(history.find(a.icao24)&&history.find(a.icao24)->first_seen==10000);}
    Settings settings;settings.language="en";settings.location=Position{47,8};Navigation nav;nav.page=1;LiveSnapshot live;live.selected_icao24=a.icao24;live.selected_aircraft=PositionedAircraft{a,1,90};live.selected_contact=1000000;live.traffic.population={{a,1,90}};
    auto other=a;other.icao24="abc124";other.callsign="OTHER";other.position=Position{47.02,8.02};live.traffic.population.push_back({other,2,45});live.radar_population=live.traffic.population;
    std::vector<std::uint16_t> pixels(1280*720+2,0xbeef);ui::Canvas c(pixels.data()+1,1280,720);ui::View view{settings,nav,live,1000000,false,{}};
    std::vector<std::uint16_t> minimal;
    for(const auto* mode:{"minimal","smart","detailed"}){settings.radar_label_mode=mode;ui::render_plus(c,view,controls,nullptr);CHECK(pixels.front()==0xbeef&&pixels.back()==0xbeef);if(settings.radar_label_mode=="minimal")minimal=pixels;else CHECK(pixels!=minimal);save(output+"/plus-label-"+mode+".ppm",c);}
    settings.clock_enabled=true;nav.configure_clock(true,120,true,1000000);view.clock_time=std::tm{};view.clock_time->tm_year=126;view.clock_time->tm_mon=10;view.clock_time->tm_mday=7;
    controls.clock_visible=true;ui::render_plus(c,view,controls,nullptr);const auto shown=pixels;controls.clock_visible=false;ui::render_plus(c,view,controls,nullptr);CHECK(pixels!=shown);
}
