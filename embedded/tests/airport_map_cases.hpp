#pragma once
#include "planeslate/airport_map.hpp"
#include "planeslate/offline_map.hpp"
#include <type_traits>
void airport_map_cases(const std::string& base){
    static_assert(!std::is_constructible<AirportMapCache,Files&,HttpTransport&>::value,"Local maps must not acquire a network dependency");
    DirectoryFiles fixture(base);
    for(bool plus:{false,true}){
        auto png=fixture.read(plus?"airport-map-plus.png":"airport-map-mini.png",2*1024*1024);CHECK(png.status==ReadStatus::ok);
        Airport airport;airport.id="oa:1";airport.icao="LSZH";airport.payload_path="catalog/generations/test/airports.bin";airport.payload_start=16;airport.payload_end=16+png.data.size();
        MemoryFiles files;files.files[airport.payload_path]=std::string(16,'x')+png.data;
        JsonDocument manifest;manifest["version"]=1;manifest["variant"]=plus?"plus":"mini";
        for(bool dark:{false,true}){
            auto row=manifest["assets"].add<JsonObject>();row["airport_icao"]="LSZH";row["asset_version"]=1;row["variant"]=plus?"plus":"mini";row["style"]=dark?"planeslate_dark":"planeslate_light";row["projection"]="EPSG:3857";row["rotation_deg"]=0;
            row["width"]=plus?1280:800;row["height"]=plus?720:800;row["sha256"]=sha256(png.data);row["bytes"]=unsigned(png.data.size());row["offset"]=16;
            row["rendering_bounds"]["min_x"]=900000.;row["rendering_bounds"]["max_x"]=1000000.;row["rendering_bounds"]["min_y"]=5900000.;row["rendering_bounds"]["max_y"]=6100000.;
        }
        serializeJson(manifest,airport.maps_json);AirportMapCache cache(files);
        auto map=cache.get(airport,plus,true,[]{return true;});CHECK(map&&map->image&&map->image->width==(plus?1280u:800u));
        CHECK(cache.get(airport,plus,true,[]{return true;})==map);
        const auto p=map->project({47.4647,8.54917});CHECK(p&&p->first>0&&p->first<map->width&&p->second>0&&p->second<map->height);CHECK(!map->project({0,0}));
        auto light=cache.get(airport,plus,false,[]{return true;});CHECK(light&&light->style=="planeslate_light");
        AirportMapCache reboot(files);CHECK(reboot.get(airport,plus,true,[]{return true;}));
        CHECK(!reboot.get(airport,!plus,true,[]{return true;}));
        auto other=airport;other.icao="EDDF";CHECK(!cache.get(other,plus,true,[]{return true;}));
        CHECK(!cache.get(airport,plus,true,[]{return false;}));
        CHECK(cache.get(airport,plus,true,[]{return true;}));
        AirportMapCache damaged(files);files.files[airport.payload_path].back()^=1;CHECK(!damaged.get(airport,plus,true,[]{return true;}));
        files.files[airport.payload_path]=std::string(16,'x')+png.data;airport.payload_end=20;CHECK(!damaged.get(airport,plus,true,[]{return true;}));
        airport.maps_json.clear();CHECK(!damaged.get(airport,plus,true,[]{return true;}));

        const auto alpha=fixture.read("rgba.png",2*1024*1024);
        CHECK(alpha.status==ReadStatus::ok);
        files.files[airport.payload_path]=std::string(16,'x')+alpha.data;
        airport.payload_end=16+alpha.data.size();
        manifest["kind"]="overlay";manifest["provenance"]["source"]="Survey";
        manifest["assets"].remove(1);
        auto overlay=manifest["assets"][0];
        overlay["width"]=2;overlay["height"]=2;overlay["style"]="diagram_overlay";
        overlay["sha256"]=sha256(alpha.data);overlay["bytes"]=unsigned(alpha.data.size());
        serializeJson(manifest,airport.maps_json);
        auto chart=cache.get(airport,plus,false,[]{return true;});
        CHECK(chart&&chart->overlay&&chart->source=="Survey"&&chart->image->width==2);
        CHECK(cache.get(airport,plus,true,[]{return true;})==chart);
    }
    MemoryFiles files;auto tile=allocate_image(256,256);
    std::fill_n(tile->pixels.get(),256*256,0x3388ccff);
    OfflineMap map(files,[&](unsigned,unsigned,unsigned){return tile;});
    const auto frame=map.render_airport({41.97694,-87.90815},1000,[]{return true;});
    CHECK(frame&&frame->span_km==10&&frame->loaded==frame->expected&&frame->loaded>0);
    const auto old_view=map_viewport({41.97694,-87.90815},800,800,10);
    CHECK(frame->viewport.width==800&&frame->viewport.zoom==old_view.zoom+1);
    CHECK(frame->viewport.source_width>=800&&frame->viewport.source_height>=800);
    CHECK(frame->viewport.source_width==2*old_view.source_width&&frame->expected>32);
    CHECK(frame->viewport.project({41.98,-87.90})==old_view.project({41.98,-87.90}));
    CHECK(frame->image->pixels[400*800+400]==0x3388ccff);

    unsigned remaining=1;
    OfflineMap partial(files,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{
        if(!remaining)return {};
        --remaining;
        return tile;
    });
    const Position airport_center{41.97694,-87.90815};
    const auto initial=partial.render_airport(airport_center,1000,[]{return true;});
    CHECK(initial&&initial->loaded==1&&initial->image->pixels[400*800+400]==0x3388ccff);
    LiveInput miniInput;
    miniInput.layout=Layout::large;miniInput.airport_mode_code="ORD";miniInput.online=miniInput.clock_valid=true;
    CHECK(mini_airport_map_unfinished(miniInput,initial.get()));
    miniInput.plus_dashboard=true;CHECK(!mini_airport_map_unfinished(miniInput,initial.get()));
    miniInput.plus_dashboard=false;miniInput.sleeping=true;CHECK(!mini_airport_map_unfinished(miniInput,initial.get()));
    miniInput.sleeping=false;miniInput.airport_mode_code.clear();CHECK(!mini_airport_map_unfinished(miniInput,initial.get()));

    // The higher-resolution airport view can resume a partial frame beyond tile 32.
    remaining=33;
    const auto first=partial.render_airport(airport_center,2000,[]{return true;},initial);
    CHECK(first&&first->loaded==34&&first->expected>first->loaded);
    remaining=first->expected-first->loaded;
    const auto completed=partial.render_airport(airport_center,3000,[]{return true;},first);
    CHECK(completed&&completed->loaded==completed->expected&&remaining==0);

    Airport airport;
    airport.icao="KLAX";
    airport.position={33.94,-118.4085};
    const auto geometry=airport_runway_geometry(airport);
    CHECK(geometry&&!geometry->image&&geometry->runways.size()==4);
    Aircraft on_runway;
    on_runway.position=Position{33.949119,-118.431187};
    on_runway.on_ground=true;
    on_runway.speed_kt=85;
    const auto ground=airport_aircraft(on_runway,nullptr,geometry.get(),100000);
    auto in_air=on_runway;
    in_air.position=Position{33.952112,-118.401954};
    in_air.on_ground=false;
    in_air.speed_kt=145;
    const auto takeoff=airport_aircraft(in_air,&ground,geometry.get(),130000,true);
    CHECK(takeoff.motion==AirportMotion::taking_off&&takeoff.runway=="06L");
    CHECK(airport_aircraft(in_air,&ground,geometry.get(),130000).motion==AirportMotion::airborne);
    CHECK(airport_aircraft(in_air,&ground,geometry.get(),101000,true).transition_at==0);
    const auto approaching=airport_aircraft(in_air,nullptr,geometry.get(),100000);
    const auto landing=airport_aircraft(on_runway,&approaching,geometry.get(),130000,true);
    CHECK(landing.motion==AirportMotion::landing&&landing.runway=="24R");
    CHECK(airport_aircraft(on_runway,&approaching,nullptr,130000,true).transition_at==0);
    auto away_from_runway=on_runway;
    away_from_runway.position->latitude+=.003;
    CHECK(airport_aircraft(away_from_runway,&approaching,geometry.get(),130000,true).transition_at==0);
    CHECK(airport_aircraft(on_runway,&approaching,geometry.get(),146000,true).transition_at==0);
    const auto plus=map.render_airport({47.458056,8.548056},1000,[]{return true;},{},true);
    CHECK(plus&&plus->viewport.width==800&&plus->viewport.height==515&&plus->span_km==6&&plus->loaded==plus->expected);

    DirectoryFiles airports(base+"/fixture-airport-kord");
    MemoryFiles daily;
    FakeHttp http;
    AdsbLolProvider provider(http,reference::mappings);
    LiveData live(provider,daily,airports,nullptr,[&](unsigned,unsigned,unsigned){return tile;});
    AirportMapCache overlays(airports);
    live.airport_map_cache(overlays);
    live.airport_mode_position([](const std::string&){return Position{41.97694,-87.90815};});
    LiveInput input;
    input.layout=Layout::large;
    input.plus_dashboard=input.airport_map_visible=input.online=input.clock_valid=input.storage_ready=true;
    input.airport_mode_code="KORD";
    input.utc=1794300000;
    const auto current=[]{return true;};

    // Reciprocal movements on 09C/27C, with another transition away from every runway.
    http.next.body=R"({"ac":[{"hex":"abcd01","lat":41.98831,"lon":-87.929,"alt_baro":500,"gs":140},{"hex":"abcd02","lat":41.980,"lon":-87.929,"alt_baro":500,"gs":140}]})";
    live.tick(input,1000,current);
    CHECK(live.snapshot().mode_airport&&live.snapshot().mode_airport->icao=="KORD");
    CHECK(!live.snapshot().airport_map&&live.snapshot().airport_basemap);
    CHECK(!live.snapshot().airport_movements);
    http.next.body=R"({"ac":[{"hex":"abcd01","lat":41.98832,"lon":-87.917,"alt_baro":"ground","gs":105},{"hex":"abcd02","lat":41.980,"lon":-87.917,"alt_baro":"ground","gs":105}]})";
    input.utc+=30;
    live.tick(input,31000,current);
    CHECK(live.snapshot().airport_movements&&live.snapshot().airport_movements->size()==1);
    CHECK(live.snapshot().airport_movements->front().arrival&&live.snapshot().airport_movements->front().runway=="09C");
    http.next.body=R"({"ac":[{"hex":"abcd01","lat":41.98831,"lon":-87.929,"alt_baro":500,"gs":145}]})";
    input.utc+=30;
    live.tick(input,61000,current);
    CHECK(live.snapshot().airport_movements&&live.snapshot().airport_movements->size()==2);
    CHECK(!live.snapshot().airport_movements->front().arrival&&live.snapshot().airport_movements->front().runway=="27C");

    FakeHttp mini_http;
    AdsbLolProvider mini_provider(mini_http,reference::mappings);
    LiveData mini(mini_provider,daily,airports,nullptr,[&](unsigned,unsigned,unsigned){return tile;});
    mini.airport_mode_position([](const std::string&){return Position{41.97694,-87.90815};});
    input.plus_dashboard=false;
    mini_http.next.body=R"({"ac":[{"hex":"abcd01","lat":41.98831,"lon":-87.929,"alt_baro":500,"gs":140}]})";
    mini.tick(input,1000,current);
    CHECK(mini.snapshot().airport_traffic&&mini.snapshot().airport_traffic->aircraft.size()==1);
    const auto fix_at=mini.snapshot().airport_traffic->aircraft.front().position_at;
    mini_http.next.body=R"({"ac":[]})";
    input.utc+=30;
    mini.tick(input,31000,current);
    CHECK(mini.snapshot().airport_traffic->aircraft.size()==1);
    const auto& last_fix=mini.snapshot().airport_traffic->aircraft.front();
    CHECK(last_fix.position_at==fix_at);
    CHECK(mini.snapshot().airport_traffic->shows(last_fix,fix_at+45000));
    CHECK(!airport_position_within(last_fix,fix_at+45000,airport_movement_position_age));
    CHECK(!mini.snapshot().airport_movements);
    input.utc+=31;
    mini.tick(input,62000,current);
    CHECK(mini.snapshot().airport_traffic->aircraft.empty());
    CHECK(!mini.snapshot().airport_movements);
}
