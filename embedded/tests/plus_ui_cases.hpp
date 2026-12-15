#pragma once
#include "planeslate/plus_ui.hpp"
#include "planeslate/sky_view.hpp"
#include "planeslate/network_identity.hpp"
#include "planeslate/airline_tail.hpp"
#include <filesystem>
void plus_ui_cases(const std::string& output){
    {
        Settings settings;settings.clock_enabled=true;
        settings.sky_enabled=settings.nearby_enabled=settings.weather_enabled=true;
        settings.sky_rotate=settings.nearby_rotate=settings.weather_rotate=false;
        for(unsigned width:{360u,800u,1280u}){const auto pages=ui::selected_screen_pages(settings,Mode::local,width);CHECK(pages.size()==4);for(unsigned i=0;i<4;++i)CHECK(pages[i]==i);}
        settings.sky_rotate=true;CHECK(ui::selected_screen_pages(settings,Mode::local,1280).size()==5);CHECK(ui::selected_screen_pages(settings,Mode::local,800).size()==5);CHECK(ui::selected_screen_pages(settings,Mode::local,360).size()==4);
        CHECK(ui::selected_screen_pages(settings,Mode::tracking,1280).size()==3);
        settings.screen_enabled={false,false,false};settings.clock_enabled=false;settings.sky_rotate=false;CHECK(ui::selected_screen_pages(settings,Mode::local,1280).size()==0);
    }
    {
        DirectoryFiles files(output);const auto png=files.read("rgba.png",4096);CHECK(png.status==ReadStatus::ok);
        std::filesystem::create_directories(output+"/tail-logos");DirectoryFiles tails(output+"/tail-logos");CHECK(tails.write_sync("TST.png",png.data));
        JsonDocument meta;meta["schema"]=1;meta["airline"]="TST";meta["path"]="tail-logos/TST.png";meta["width"]=2;meta["height"]=2;meta["bytes"]=unsigned(png.data.size());meta["sha256"]=sha256(png.data);
        auto write_meta=[&]{std::string text;serializeJson(meta,text);CHECK(tails.write_sync("TST.json",text));};write_meta();
        LiveryResult asset;auto image=load_airline_tail(files,"TST",asset);CHECK(image&&asset.status==LiveryStatus::exact);
        CHECK(image->width==2&&image->height==2&&(image->pixels[2]&255)==0);
        CHECK(!load_airline_tail(files,"../TST",asset)&&!load_airline_tail(files,"tst",asset));
        CHECK(!load_airline_tail(files,"ZZZ",asset)&&!load_airline_tail(files,"TST",asset,[]{return false;}));
        meta["sha256"]=std::string(64,'0');write_meta();CHECK(!load_airline_tail(files,"TST",asset));
        meta["sha256"]=sha256(png.data);meta["airline"]="SWR";write_meta();CHECK(!load_airline_tail(files,"TST",asset));
        meta["airline"]="TST";meta["path"]="rgba.png";write_meta();CHECK(!load_airline_tail(files,"TST",asset));
        CHECK(tails.write_sync("TST.json",std::string(2048,'x')));CHECK(!load_airline_tail(files,"TST",asset));
    }
    {
        Settings settings;settings.language="en";settings.display_theme="light";settings.receiver_mode="hybrid";
        Navigation nav;LiveSnapshot live;Aircraft a;a.icao24="4b1234";a.callsign="SWR123";a.type_icao="A320";a.position_source=AircraftSource::own_receiver;
        live.selected_icao24=a.icao24;live.selected_aircraft=PositionedAircraft{a,12,90};
        std::vector<std::uint16_t> pixels(1280*720);ui::Canvas canvas(pixels.data(),1280,720);ui::PlusControls controls;ui::View view{settings,nav,live,1000,false,{}};
        CHECK(std::string(ui::aircraft_source_label(a,false,true))=="ADS-B · Own receiver");
        ui::render_plus(canvas,view,controls,nullptr);auto own=pixels;save(output+"/plus-hybrid-own.ppm",canvas);
        live.selected_aircraft->aircraft.position_source=AircraftSource::external;ui::render_plus(canvas,view,controls,nullptr);CHECK(own!=pixels);save(output+"/plus-hybrid-external.ppm",canvas);
        settings.receiver_mode="only";ui::render_plus(canvas,view,controls,nullptr);auto hidden=pixels;live.selected_aircraft->aircraft.position_source=AircraftSource::own_receiver;ui::render_plus(canvas,view,controls,nullptr);CHECK(hidden==pixels);
        RouteOverviewSnapshot route;route.aircraft=a;route.route=Route{"LSZH","EGLL",{47.458,8.556},{51.47,-.454}};
        auto map=std::make_shared<MapFrame>();auto image=allocate_image(800,428);std::fill_n(image->pixels.get(),800*428,0x445566ff);map->image=image;map->loaded=map->expected=1;map->attribution="(c) CARTO";map->viewport=map_viewport({49,4},800,428,1000);route.map=map;
        view.route_details=&route;settings.map_style="voyager";ui::render_plus(canvas,view,controls,nullptr);
        CHECK(std::count(pixels.begin(),pixels.end(),ui::rgb(68,85,102))>150000);save(output+"/plus-route-carto-light-contrast.ppm",canvas);
    }
    {
        LiveSnapshot live;live.today_available=true;live.today.day="2026-11-06";
        TodayRank airline;airline.code="SWR";airline.identity="swiss-id";airline.name="Swiss";airline.count=5;live.today.airlines.push_back(airline);
        TodayRank type;type.code="A320";type.count=5;live.today.types.push_back(type);
        TodayRank destination;destination.code="LSZH";destination.name="Zurich";destination.count=5;live.today.destinations.push_back(destination);
        ui::StatisticsBrowser browser;std::vector<StatisticsRequest> retained;
        for(unsigned i=0;i<300;++i){browser.open(ui::StatisticsScreen::daily,live,i%3);browser.refresh(live);CHECK(browser.rows.size()==1);auto request=browser.request();CHECK(request.rows.size()==1);retained.push_back(std::move(request));if(retained.size()>6)retained.erase(retained.begin());}
        browser.open(ui::StatisticsScreen::daily,live,0);auto request=browser.request();browser.open(ui::StatisticsScreen::daily,live,2);
        CHECK(!request.rows[0].aircraft.catalog&&statistics_operator(request.rows[0])=="swiss-id");
        const auto detail=statistics_detail_aircraft(request.rows[0]);
        CHECK(detail.catalog&&detail.catalog->airline_id=="swiss-id"&&detail.catalog->airline_icao=="SWR");
        browser.open(ui::StatisticsScreen::daily,live,0);
        const auto* previous_rows=browser.rows.data();
        browser.refresh(live);
        CHECK(browser.rows.data()==previous_rows&&browser.rows[0].count==5);
        live.today.airlines[0].count=6;
        browser.refresh(live);
        CHECK(browser.rows[0].count==6);
    }
    {
        ui::Gestures gestures;std::optional<ui::TouchAction> action;
        // Touch frames collected during a slow render retain acquisition times.
        for(const auto sample:std::array<ports::TouchSample,3>{{{1000,300,true,100},{500,300,true,160},{500,300,false,180}}}){
            if(auto event=gestures.sample(sample,sample.at,1280))action=event;
        }
        CHECK(action&&action->gesture==Gesture::left);
    }
    const unsigned w=1280,h=720;
    std::vector<std::uint16_t> storage(w*h+2,0x1234),aux(w*h);
    ui::Canvas c(storage.data()+1,w,h);c.clear(ui::background);
    {
        Settings selected;selected.clock_enabled=true;selected.sky_enabled=selected.nearby_enabled=true;
        Navigation clock;clock.page=3;LiveSnapshot empty;ui::View clock_view{selected,clock,empty,1000,false,{}};ui::PlusControls clock_controls;
        auto count_dots=[&]{unsigned count=0;bool previous=false;for(unsigned x=450;x<830;++x){const bool dot=(c.pixels[703*w+x]==ui::accent||c.pixels[703*w+x]==ui::grid);if(dot&&!previous)++count;previous=dot;}return count;};
        ui::render_plus(c,clock_view,clock_controls,aux.data());CHECK(count_dots()==6);
        selected.sky_rotate=selected.nearby_rotate=selected.weather_rotate=false;
        ui::render_plus(c,clock_view,clock_controls,aux.data());CHECK(count_dots()==4);
        save(output+"/plus-clock-four-dots.ppm",c);c.clear(ui::background);
    }
    CHECK(storage.front()==0x1234&&storage.back()==0x1234);
    // Rectangular corners must be drawable; square/circular clipping would lose them.
    c.pixel(0,0,ui::white);c.pixel(1279,719,ui::accent);c.pixel_alpha(1279,0,ui::white,255);
    CHECK(c.pixels[0]==ui::white&&c.pixels[719*w+1279]==ui::accent&&c.pixels[1279]==ui::white);
    c.pixel(1280,719,0);c.pixel(1279,720,0);CHECK(storage.back()==0x1234);
    c.rotate(180);CHECK(c.pixels[0]==ui::accent&&c.pixels[w*h-1]==ui::white);c.rotate(180);
    std::vector<std::uint8_t> frame(ui::display_frame_bytes(w,h));
    CHECK(ui::encode_display_frame(frame.data(),frame.size(),c.pixels,w,42,1234,0,h));
    CHECK((frame[4]|(unsigned(frame[5])<<8))==w&&(frame[6]|(unsigned(frame[7])<<8))==h);
    CHECK((frame[16]|(unsigned(frame[17])<<8))==ui::white);
    CHECK(!ui::encode_display_frame(frame.data(),frame.size()-1,c.pixels,w,42,1234,0,h));
    CHECK(!ui::encode_display_frame(frame.data(),frame.size(),c.pixels,w,42,1234,90,h));
    CHECK(ui::display_frame_bytes(1280,800)==0&&ui::display_frame_bytes(800)==1280016);
    CHECK(product_hostname(plus)=="planeslate-plus"&&content_product_id(plus.id)==mini.id);
    CHECK(content_product_id(micro.id)==micro.id);
    for(const auto point:std::vector<std::pair<int,int>>{{0,0},{1279,0},{0,719},{1279,719},{640,360}}){
        ports::TouchSample sample{point.first,point.second,true,100};
        auto turned=ui::plus_orient_touch(sample,180);auto restored=ui::plus_orient_touch(turned,180);
        CHECK(restored.x==sample.x&&restored.y==sample.y);
    }
    auto square=ui::plus_auxiliary_point(640,360);CHECK(square.first==400&&square.second==400);
    ui::PlusControls controls;controls.reveal(1000);
    CHECK(!controls.tick(6999)&&controls.menu);CHECK(controls.tick(7000)&&!controls.menu);
    Settings settings;settings.imperial=true;settings.speed_knots=true;Navigation nav;LiveSnapshot live;
    Aircraft aircraft;aircraft.icao24="495001";aircraft.callsign="TP931";aircraft.registration="CS-TUA";aircraft.type_icao="A339";aircraft.airline_icao="TAP";
    aircraft.position=Position{41.95,-87.65};aircraft.altitude_ft=12400;aircraft.speed_kt=286;aircraft.heading_degrees=45;
    live.selected_icao24=aircraft.icao24;live.selected_aircraft=PositionedAircraft{aircraft,8.4,30};live.traffic.last_success=1000;live.selected_contact=1000;
    live.traffic.population.push_back(*live.selected_aircraft);live.radar_population=live.traffic.population;
    Route route;route.origin="LSZH";route.destination="LPPT";route.origin_name="Zürich";route.destination_name="Lissabon";live.selected_route=route;
    // Optional real local assets improve review screenshots; regressions also run without them.
    JsonDocument previews;std::ifstream metadata(output+"/plus-preview-assets.json");
    if(metadata)deserializeJson(previews,metadata);
    auto load=[&](const char* key){LiveryResult asset;asset.status=LiveryStatus::exact;
        asset.path=previews[key]["path"].as<std::string>();asset.width=previews[key]["width"];asset.height=previews[key]["height"];
        asset.bytes=previews[key]["bytes"];asset.hash=previews[key]["sha256"].as<std::string>();DirectoryFiles files(output);
        return decode_png(files,asset,800,220,{},true);
    };
    live.image=load("tap");if(metadata)CHECK(live.image);
    {DirectoryFiles files(output);LiveryResult asset;live.airline_logo=load_airline_tail(files,"TAP",asset);}
    ui::View view{settings,nav,live,2000,false,{}};view.setup_connected=true;
    ui::render_plus(c,view,controls,aux.data());save(output+"/plus-aircraft.ppm",c);
    CHECK(ui::route_link_hit(view,1280,790,420));CHECK(!ui::route_link_hit(view,1280,1000,420));
    {const auto saved=live.selected_route;live.selected_route.reset();CHECK(!ui::route_link_hit(view,1280,790,420));live.selected_route=saved;}
    {const auto saved=live.selected_icao24;live.selected_icao24="other";CHECK(!ui::route_link_hit(view,1280,790,420));live.selected_icao24=saved;}
    {RouteOverviewSnapshot details;details.aircraft=aircraft;details.route=live.selected_route;details.contact=live.selected_contact;view.route_details=&details;
        ui::render_plus(c,view,controls,aux.data());save(output+"/plus-route-overview.ppm",c);CHECK(storage.front()==0x1234&&storage.back()==0x1234);view.route_details=nullptr;}
    CHECK(ui::route_back_hit(1280,32,28)&&ui::route_back_hit(1280,190,70));
    CHECK(!ui::route_back_hit(1280,640,680)&&!ui::route_back_hit(1280,205,40));
    {
        const auto saved_settings=settings;settings.language="de";settings.imperial=false;settings.map_style="dark-matter";
        RouteOverviewSnapshot detail;detail.contact=1000;detail.aircraft=aircraft;detail.aircraft.callsign="SWR5XL";detail.aircraft.airline_icao="SWR";
        detail.aircraft.position_age_reference=1000;detail.aircraft.position_seen_seconds=0;
        Route short_route{"EDDB","LSZH",{52.3667,13.5033},{47.4581,8.5555},"BER","ZRH","Berlin","Zürich"};
        detail.route=short_route;detail.aircraft.position=Position{50.2,10.7};
        auto estimate=ui::plus_route_estimate(detail,2000);CHECK(estimate);
        CHECK(std::abs(estimate->remaining_km-distance_km(*detail.aircraft.position,short_route.destination_position))<1e-8);
        CHECK(std::abs(estimate->progress-*route_progress(short_route,detail.aircraft.position))<1e-8);
        detail.aircraft.position=Position{47.45811,8.55551};estimate=ui::plus_route_estimate(detail,2000);CHECK(estimate&&estimate->remaining_km>0&&estimate->percent==99);
        detail.aircraft.position=short_route.destination_position;CHECK(ui::plus_route_estimate(detail,2000)->percent==100);
        detail.aircraft.position=short_route.origin_position;CHECK(ui::plus_route_estimate(detail,2000)->percent==0);
        detail.aircraft.position=Position{-40,150};CHECK(ui::plus_route_estimate(detail,2000)->percent<=99);
        detail.aircraft.position.reset();CHECK(!ui::plus_route_estimate(detail,2000));
        detail.aircraft.position=Position{NAN,8};CHECK(!ui::plus_route_estimate(detail,2000));
        detail.aircraft.position=short_route.destination_position;detail.route->origin_position=short_route.destination_position;CHECK(!ui::plus_route_estimate(detail,2000));
        detail.route=short_route;CHECK(!ui::plus_route_estimate(detail,61000));detail.stale=true;CHECK(!ui::plus_route_estimate(detail,2000));detail.stale=false;
        DirectoryFiles files(output);
        auto loader=[&](unsigned z,unsigned x,unsigned y)->std::shared_ptr<const Image>{
            const auto name="route-tiles/"+std::to_string(z)+"-"+std::to_string(x)+"-"+std::to_string(y)+".png";
            const auto blob=files.read(name,512*1024);if(blob.status!=ReadStatus::ok)return {};
            LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=name;asset.width=asset.height=256;asset.bytes=blob.data.size();asset.hash=sha256(blob.data);return decode_png(files,asset,256,256,{},true);
        };
        OfflineMap route_map(files,loader);route_map.source([]{return "© OpenStreetMap contributors";},[]{return true;});
        auto render_case=[&](const std::string& name){
            detail.map=detail.route?route_map.render_plus_route(*detail.route,detail.aircraft.position,2000,[]{return true;}):nullptr;
            view.route_details=&detail;ui::render_plus(c,view,controls,nullptr);save(output+"/plus-route-"+name+".ppm",c);
            CHECK(storage.front()==0x1234&&storage.back()==0x1234);
            CHECK(c.pixels[328*w+28]==c.color(ui::background));
            if(!ui::plus_route_estimate(detail,2000))CHECK(storage.front()==0x1234&&storage.back()==0x1234);
            if(detail.map){const auto& vp=detail.map->viewport;
                if(const auto arc=great_circle_route(*detail.route)){
                    const auto point=vp.project(arc->points[16]);const int px=28+int(std::lround(point.first*1224/vp.width)),py=328+int(std::lround(point.second*346/vp.height));
                    // Route strokes blend with the map. Compare against the same
                    // map without overlays instead of requiring an opaque palette colour.
                    std::array<std::uint16_t,441> route_pixels{};unsigned sample=0;
                    for(int dy=-10;dy<=10;++dy)for(int dx=-10;dx<=10;++dx)route_pixels[sample++]=c.pixels[(py+dy)*w+px+dx];
                    const auto saved_route=detail.route;detail.route.reset();ui::render_plus(c,view,controls,nullptr);
                    bool route_ink=false;sample=0;for(int dy=-10;dy<=10;++dy)for(int dx=-10;dx<=10;++dx)route_ink|=route_pixels[sample++]!=c.pixels[(py+dy)*w+px+dx];
                    detail.route=saved_route;ui::render_plus(c,view,controls,nullptr);CHECK(route_ink);
                }
                JsonDocument meta;meta["zoom"]=vp.zoom;meta["left"]=vp.left;meta["top"]=vp.top;meta["source_width"]=vp.source_width;meta["source_height"]=vp.source_height;
                std::ofstream out(output+"/plus-route-"+name+".json");serializeJson(meta,out);
                for(auto p:{detail.route->origin_position,detail.route->destination_position,*detail.aircraft.position}){const auto xy=vp.project(p);CHECK(xy.first>=vp.width*.07&&xy.first<=vp.width*.93&&xy.second>=vp.height*.07&&xy.second<=vp.height*.93);}
            }
        };
        // Detect the aircraft silhouette away from the route baseline. A completed
        // route segment is also accent-coloured, so its centre pixel is not proof
        // that an aircraft is present (or absent).
        auto aircraft_ink=[&](int centre){unsigned count=0;for(int y=118;y<=172;++y)for(int x=centre-28;x<=centre+28;++x)if(std::abs(y-145)>4&&c.pixels[y*w+x]==c.color(ui::accent))++count;return count;};
        detail.route=Route{"AAAA","BBBB",{0,0},{0,10},"AAA","BBB","Origin","Destination"};
        for(const auto* theme:{"light","dark"}){
            settings.display_theme=theme;
            for(int step=0;step<=2;++step){
                detail.aircraft.position=Position{0,double(step)*5};
                view.route_details=&detail;ui::render_plus(c,view,controls,nullptr);
                const int expected_x=425+step*215;
                CHECK(aircraft_ink(expected_x)>50);
                if(step!=1)CHECK(aircraft_ink(640)==0);
                save(output+"/plus-route-progress-"+theme+"-"+std::to_string(step)+".ppm",c);
            }
            detail.stale=true;ui::render_plus(c,view,controls,nullptr);
            CHECK(aircraft_ink(425)==0&&aircraft_ink(640)==0&&aircraft_ink(855)<=20); // Static destination arrow remains.
            detail.stale=false;detail.aircraft.position.reset();ui::render_plus(c,view,controls,nullptr);
            CHECK(aircraft_ink(425)==0&&aircraft_ink(640)==0&&aircraft_ink(855)<=20);
        }
        detail.aircraft.position=Position{0,5};detail.aircraft.heading_degrees=90;detail.stale=false;
        for(const auto* theme:{"light","dark"}){
            settings.display_theme=theme;render_case(std::string("stroke-")+theme);
            const auto& vp=detail.map->viewport;auto x=[&](double lon){return 28+int(std::lround(vp.project({0,lon}).first*1224/vp.width));};
            const int y=328+int(std::lround(vp.project({0,5}).second*346/vp.height));
            const auto route_frame=storage;const auto saved_route=detail.route;detail.route.reset();ui::render_plus(c,view,controls,nullptr);detail.route=saved_route;
            auto rendered=[&](int xx,int yy){return route_frame[1+yy*w+xx];};
            auto changed=[&](int xx,int yy){return rendered(xx,yy)!=c.pixels[yy*w+xx];};
            const int flown=x(2.5);CHECK(changed(flown,y-2)&&changed(flown,y)&&changed(flown,y+2));
            CHECK(!changed(flown,y-3)&&!changed(flown,y+3)&&rendered(flown,y)!=c.color(ui::accent));
            unsigned dashes=0,gaps=0;
            for(int xx=x(6.2);xx<x(9);++xx){dashes+=rendered(xx,y)==c.color(ui::accent);gaps+=!changed(xx,y);}
            CHECK(dashes>=20&&gaps>=8);
        }
        detail.route=short_route;detail.aircraft.position=Position{50.2,10.7};render_case("short");
        detail.aircraft.position=Position{47.47,8.56};render_case("near-destination");
        detail.route=Route{"WSSS","KEWR",{1.3644,103.9915},{40.6895,-74.1745},"SIN","EWR","Singapore","New York Newark"};detail.aircraft.position=Position{65,20};render_case("long");
        detail.route.reset();detail.aircraft.position.reset();render_case("missing");
        detail.route=short_route;detail.route->destination_position=Position{NAN,NAN};render_case("missing-coordinates");
        detail.route=short_route;detail.route->origin_position=short_route.destination_position;detail.aircraft.position=short_route.destination_position;render_case("coincident");
        detail.route=short_route;detail.route->destination_name="Ein sehr langer Flughafenname für den Textbreitentest";detail.aircraft.position=short_route.destination_position;render_case("long-name");
        auto partial=std::make_shared<MapFrame>();partial->viewport=*plus_route_viewport(*detail.route,detail.aircraft.position);partial->fallback=true;
        auto blank=allocate_image(800,428);std::fill_n(blank->pixels.get(),800*428,0x10272bffu);partial->image=blank;detail.map=partial;
        ui::render_plus(c,view,controls,nullptr);CHECK(c.pixels[610*w+60]==c.color(ui::rgb(15,37,41)));
        view.route_details=nullptr;settings=saved_settings;
    }
    CHECK(storage.front()==0x1234&&storage.back()==0x1234);
    auto map=std::make_shared<MapFrame>();map->viewport=map_viewport(*aircraft.position,800,800,50);map->attribution="© OpenStreetMap contributors © CARTO · Preview";map->loaded=map->expected=1;
    std::ifstream rgb_file(output+"/plus-map.rgb",std::ios::binary);
    if(rgb_file){std::vector<unsigned char> rgb(800*800*3);rgb_file.read(reinterpret_cast<char*>(rgb.data()),rgb.size());CHECK(rgb_file.gcount()==std::streamsize(rgb.size()));auto image=allocate_image(800,800);
        for(unsigned i=0;i<800*800;++i)image->pixels[i]=(unsigned(rgb[3*i])<<24)|(unsigned(rgb[3*i+1])<<16)|(unsigned(rgb[3*i+2])<<8)|255;map->image=image;
    }
    // A tracking map needs actual pixels. The optional photographic preview
    // is absent on clean test runs; supply a deterministic offline map instead
    // of accidentally testing the loading placeholder as a selected aircraft.
    if(!map->image){auto image=allocate_image(800,800);CHECK(image);std::fill_n(image->pixels.get(),800*800,0xd6e1d5ff);map->image=std::move(image);}
    live.radar_map=map;nav.page=1;
    auto viewport=ui::plus_viewport(*map);auto center=viewport.project(*aircraft.position);
    CHECK(std::abs(center.first-640)<1&&std::abs(center.second-360)<1);
    CHECK(ui::plus_radar_hit(view,640,360)==aircraft.icao24);
    CHECK(ui::plus_radar_hit(view,0,0).empty()&&ui::plus_radar_hit(view,640,650).empty());
    {
        MapExploration exploration;
        auto radar_with_runways=view;
        radar_with_runways.exploration=&exploration;
        const auto previous_runways=settings.show_radar_runways;
        settings.show_radar_runways=true;
        for(int y:{486,548,610})CHECK(ui::plus_radar_control_hit(radar_with_runways,controls,1225,y)==0);
        settings.show_radar_runways=previous_runways;
    }
    CHECK(ui::plus_radar_control_hit(view,controls,1108,28)==1);
    CHECK(ui::plus_radar_control_hit(view,controls,1173,28)==0);
    CHECK(ui::plus_radar_control_hit(view,controls,1108,82)==0);
    controls.range_menu=true;
    for(int i=0;i<3;++i)CHECK(ui::plus_radar_control_hit(view,controls,1108,82+48*i)==10+i);
    CHECK(ui::plus_radar_control_hit(view,controls,1108,106)==0);
    controls.range_menu=false;
    auto airports=std::make_shared<AirportList>();Airport airport;airport.id="oa:1";airport.type=AirportType::large;airport.iata="TST";airport.position=Position{aircraft.position->latitude+.04,aircraft.position->longitude-.08};airports->push_back(airport);live.airports=airports;settings.show_airports=true;
    const auto ap=viewport.project(airport.position);CHECK(ui::plus_airport_hit(view,std::lround(ap.first)+28,std::lround(ap.second))!=nullptr);settings.show_airports=false;CHECK(!ui::plus_airport_hit(view,std::lround(ap.first),std::lround(ap.second)));settings.show_airports=true;
    ui::render_plus(c,view,controls,aux.data());save(output+"/plus-radar.ppm",c);
    CHECK(c.pixels[360*w+674]==ui::rgb(252,253,248));
    CHECK(c.pixels[335*w+830]==ui::rgb(61,97,12));
    {
        const auto saved_theme=settings.display_theme;
        settings.display_theme="light";
        ui::render_plus(c,view,controls,aux.data());save(output+"/plus-radar-selection.ppm",c);
        ui::Canvas mini(aux.data(),800);ui::render(mini,view);
        CHECK(mini.pixels[400*800+439]==ui::rgb(252,253,248));
        CHECK(mini.pixels[451*800+409]==ui::rgb(61,97,12));
        save(output+"/mini-radar-selection.ppm",mini);
        nav.mode=Mode::tracking;
        live.tracking.record.state=TrackingState::searching;
        live.tracking.record.requested=aircraft.callsign;
        live.tracking.status="SEARCHING";
        nav.page=0;ui::render_plus(c,view,controls,aux.data());save(output+"/plus-flight-search.ppm",c);
        nav.page=1;view.tracking_near=true;live.tracking.map=map;live.tracking.record.last=aircraft;
        CHECK(ui::plus_radar_hit(view,640,360)==aircraft.icao24);
        ui::render_plus(c,view,controls,aux.data());CHECK(c.pixels[385*w+611]==ui::rgb(252,253,248));
        nav.mode=Mode::local;view.tracking_near=false;live.tracking={};settings.display_theme=saved_theme;
    }
    {
        const auto saved_top=map->viewport.top;const auto saved_center=map->viewport.center;const bool expanded=settings.selected_card_expanded,labels=settings.show_aircraft_labels;
        settings.show_aircraft_labels=false;
        // Move the selected aircraft into the old card footprint without changing its identity.
        map->viewport.top-=240*viewport.source_height/720;
        map->viewport.center.longitude+=240*viewport.source_width/1280/(256*std::pow(2.,viewport.zoom))*360;
        for(bool large:{false,true}){
            settings.selected_card_expanded=large;
            CHECK(ui::plus_radar_control_hit(view,controls,400,600)==0);
            CHECK(ui::plus_radar_control_hit(view,controls,400,100)!=4); // Header filters must not hit the card.
            CHECK(ui::plus_radar_control_hit(view,controls,400,150)==4); // Alternative card is below the 120px header.
            ui::render_plus(c,view,controls,aux.data());CHECK(c.pixels[600*w+429]==ui::accent);
            save(output+(large?"/plus-radar-card-clear-expanded.ppm":"/plus-radar-card-clear-compact.ppm"),c);
        }
        map->viewport.top=saved_top;map->viewport.center=saved_center;settings.selected_card_expanded=expanded;settings.show_aircraft_labels=labels;
        CHECK(ui::plus_radar_control_hit(view,controls,400,100)!=4);
        CHECK(ui::plus_radar_control_hit(view,controls,400,620)==4);
    }
    // The same source tile must have the same colors on Mini and Plus,
    // including the OSM fallback when a provider style is unavailable.
    {
        auto saved_image=map->image;const auto saved_style=settings.map_style;
        std::vector<std::uint16_t> mini_pixels(800*800); // Do not overwrite the Plus backdrop cache.
        auto tile=allocate_image(800,800);std::fill_n(tile->pixels.get(),800*800,0x336699ffu);map->image=tile;
        settings.interest.look_outside=false;
        for(const auto* style:{"osm","positron","voyager","dark-matter"})for(bool fallback:{false,true}){
            settings.map_style=style;map->fallback=fallback;
            ui::Canvas mini_canvas(mini_pixels.data(),800);ui::render(mini_canvas,view);
            // Sample unobstructed map pixels, away from the Mini status badge
            // at y=221 (shown intentionally when fallback is active).
            const auto expected=mini_canvas.pixels[300*800+200];
            ui::render_plus(c,view,controls,aux.data());
            if(c.pixels[300*w+200]!=expected){std::cerr<<"Map parity style="<<style<<" fallback="<<fallback<<" expected="<<expected<<" actual="<<c.pixels[300*w+200]<<'\n';save(output+"/parity-mini.ppm",mini_canvas);save(output+"/parity-plus.ppm",c);}
            CHECK(c.pixels[300*w+200]==expected);
        }
        map->image=saved_image;map->fallback=false;settings.map_style=saved_style;settings.interest.look_outside=true;
    }
    auto special=std::make_shared<CatalogIdentity>();special->airline_name="United States Air Force";special->aircraft_name="Boeing VC-25A";special->special_name="Air Force One";
    special->special_categories={"government"};
    special->special_summary="Presidential transport. The call sign Air Force One applies whenever the US president is aboard.";
    live.selected_aircraft->aircraft.catalog=special;live.selected_aircraft->aircraft.registration="82-8000";live.selected_aircraft->aircraft.icao24="adfdf8";live.selected_icao24="adfdf8";
    live.image=load("special");if(metadata)CHECK(live.image);nav.page=2;nav.statistics=StatsPage::today;
    live.airline_logo.reset(); // A different operator must not retain the prior tail.
    ui::render_plus(c,view,controls,aux.data());save(output+"/plus-special.ppm",c);
    CHECK(c.pixels[76*w+20]==ui::rgb(255,138,0));
    controls.reveal(2000);controls.held=true;ui::render_plus(c,view,controls,aux.data());save(output+"/plus-menu.ppm",c);
    CHECK(c.pixels[70*w+1230]==c.color(ui::background));
    CHECK(ui::plus_screen_menu_hit(view,1000,80)==0&&ui::plus_screen_menu_hit(view,100,80)==-1);
    controls.menu=false;nav.statistics=StatsPage::now;
    live.today_available=true;live.today.unique_aircraft=54;live.today.airlines={{"SWR","SWISS",{},9}};live.today.types={{"A320","Airbus A320","SWR",14}};live.today.destinations={{"LHR","London Heathrow",{},12}};live.today_type_image.reset();{DirectoryFiles files(output);LiveryResult tail;live.today_airline_tail=load_airline_tail(files,"SWR",tail);if(metadata)CHECK(live.today_airline_tail);}
    nav.page=2;ui::render_plus(c,view,controls,aux.data());save(output+"/plus-statistics.ppm",c);
    CHECK(ui::statistics_card_hit(900,270)==7&&ui::statistics_card_hit(900,430)==8&&ui::statistics_card_hit(900,600)==9);
    CHECK(ui::statistics_card_hit(50,170)==0&&ui::statistics_card_hit(900,170)==6);
    for(unsigned i=1;i<23;++i)live.today.airlines.push_back({"T"+std::to_string(i),"Example Airline "+std::to_string(i),{},24-i});
    for(unsigned tab=0;tab<3;++tab){controls.browser.open(ui::StatisticsScreen::daily,live,tab);ui::render_plus(c,view,controls,aux.data());save(output+"/plus-statistics-rank-"+std::to_string(tab)+".ppm",c);CHECK(storage.front()==0x1234&&storage.back()==0x1234);}
    controls.browser.open(ui::StatisticsScreen::daily,live,0);controls.browser.scroll(100);CHECK(controls.browser.offset()==18);
    ui::render_plus(c,view,controls,aux.data());save(output+"/plus-statistics-rank-last.ppm",c);
    controls.browser={};
    auto weather=std::make_shared<WeatherSnapshot>();weather->available=true;weather->temperature=12;weather->feels_like=11;weather->humidity=68;weather->pressure_hpa=1018;weather->visibility_m=10000;weather->wind_kmh=8;weather->wind_direction=250;weather->gust_kmh=14;weather->dew_point=6;weather->cloud_cover=37;weather->precipitation=10;weather->minimum=7;weather->maximum=16;weather->code=2;weather->location=*settings.location;weather->terrain_elevation_m=180;weather->updated=1793534400;weather->valid_at=weather->updated;weather->sunrise=weather->updated-10000;weather->sunset=weather->updated+20000;
    for(unsigned i=0;i<8;++i){WeatherHour hour;hour.at=weather->updated+i*10800;hour.temperature=12-i;hour.wind_kmh=8;hour.code=2;weather->hourly.push_back(hour);}live.weather=weather;nav.page=4;ui::render_plus(c,view,controls,aux.data());save(output+"/plus-weather.ppm",c);
    nav.page=5;ui::render_plus(c,view,controls,aux.data());save(output+"/plus-sky.ppm",c);{ui::Canvas mini_canvas(aux.data(),800);ui::render(mini_canvas,view);save(output+"/mini-sky.ppm",mini_canvas);}
    nav.page=6;controls.browser.open(ui::StatisticsScreen::nearby,live,0,true);ui::render_plus(c,view,controls,aux.data());save(output+"/plus-nearby.ppm",c);controls.browser={};
    auto history=std::make_shared<TrafficHistorySnapshot>();history->available=true;history->period="2026-11-01";history->requested_period="today";history->mode="aircraft";history->aircraft=54;history->types=8;history->airlines=6;history->special=2;history->average_altitude_ft=22000;for(unsigned i=0;i<24;++i){HistoryColumn hour;hour.label=std::to_string(i)+":00 +01:00";hour.aircraft=i<12?i:24-i;hour.measured_minutes=60;history->hours.push_back(hour);}history->peak=12;history->quietest=0;live.history=history;nav.page=2;controls.browser.open(ui::StatisticsScreen::timeline,live);ui::render_plus(c,view,controls,aux.data());save(output+"/plus-timeline.ppm",c);controls.browser={};
    CHECK(storage.front()==0x1234&&storage.back()==0x1234);
    // The new Sky range is independent of retired Look Outside settings.
    settings.location=Position{47,8};settings.observer_elevation_m=420;settings.sky_distance_km=30;settings.sky_bearing=4;settings.interest.look_outside=true;settings.interest.look_distance_km=8;
    Aircraft distant;distant.icao24="abcdef";distant.position=Position{47.14,8.02};distant.altitude_ft=4200;live.traffic.population={{distant,15.8,4}};live.traffic.last_success=1000;view.now=2000;
    const auto sky=sky_position(*settings.location,settings.observer_elevation_m,distant);CHECK(sky);const auto projected=sky_projection(*sky,4,settings.sky_fov);CHECK(projected);
    for(unsigned size:{800u,1280u}){const auto p=sky_projection(*sky,4,settings.sky_fov,size==800?45:60);CHECK(p);const int x=std::lround((size==800?110:64)+p->first*(size==800?580:1152)),y=std::lround((size==800?234:164)+p->second*236);CHECK(ui::sky_aircraft_hit(view,size,x,y)=="abcdef");settings.sky_distance_km=8;CHECK(ui::sky_aircraft_hit(view,size,x,y).empty());settings.sky_distance_km=30;}
    view.now=70000;CHECK(ui::sky_aircraft_hit(view,1280,640,380).empty());view.now=2000;
    view.setup=true;ui::render_plus(c,view,controls,aux.data());save(output+"/plus-setup.ppm",c);
    CHECK(c.pixels[0]==ui::background&&storage.front()==0x1234&&storage.back()==0x1234);
}
