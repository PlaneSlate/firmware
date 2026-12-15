#pragma once
#include <ArduinoJson.h>
#include "planeslate/airport_map.hpp"
#include "planeslate/plus_ui.hpp"
#include "planeslate/airport_preferences.hpp"
#include "planeslate/local_time.hpp"
#include <filesystem>
void airport_preview(const std::string& input,const std::string& output){
    std::ifstream file(input);const std::string raw((std::istreambuf_iterator<char>(file)),{});JsonDocument doc;
    CHECK(!deserializeJson(doc,raw));
    for(auto item:doc["categories"].as<JsonArrayConst>()){
        const auto row=item["airport"];Airport a;a.id=row["id"].as<std::string>();a.ident=row["ident"].as<std::string>();
        a.name=row["name"].as<std::string>();a.city=row["city"].as<std::string>();a.country=row["country_name"].as<std::string>();a.icao=row["icao"].as<std::string>();a.iata=row["iata"].as<std::string>();
        a.position={row["latitude"].as<double>(),row["longitude"].as<double>()};a.type=static_cast<AirportType>(item["type"].as<unsigned>());a.description_de=item["description"].as<std::string>();
        if(row["elevation_m"].is<double>())a.elevation_m=row["elevation_m"].as<double>();
        if(row["gates"].is<unsigned>())a.gates=row["gates"].as<unsigned>();
        if(row["scheduled_service"].is<bool>())a.scheduled_service=row["scheduled_service"].as<bool>();
        if(row["passengers"].is<std::uint64_t>()){a.passengers=row["passengers"].as<std::uint64_t>();a.passengers_year=row["passengers_year"].as<unsigned>();}
        for(auto r:row["runways"].as<JsonArrayConst>()){AirportFacility f;f.first=r["ends"][0].as<std::string>();f.second=r["ends"][1].as<std::string>();f.surface=r["surface"].as<std::string>();f.closed=r["closed"].as<bool>();f.lighted=r["lighted"].as<bool>();if(r["length_m"].is<double>())f.length_m=r["length_m"].as<double>();if(r["width_m"].is<double>())f.width_m=r["width_m"].as<double>();a.facilities.push_back(f);}
        for(unsigned size:{360u,800u}){std::vector<std::uint16_t> pixels(size*size);ui::Canvas c(pixels.data(),size);Settings settings;settings.language="de";
            const auto pages=ui::airport_pages(a,size,true);
            for(unsigned page=0;page<pages;++page){ui::render_airport(c,settings,a,page);save(output+"/"+item["key"].as<std::string>()+"-"+std::to_string(size)+"-"+std::to_string(page)+".ppm",c);}
        }
    }
}
void airport_ui_cases(const std::string& output){
    Airport a;a.id="oa:4505";a.name="Zürich Airport";a.city="Zurich";a.country="Switzerland";a.icao="LSZH";a.iata="ZRH";a.type=AirportType::large;a.position={47.458056,8.548056};a.elevation_m=432;
    for(const auto ends:{std::pair<const char*,const char*>{"10","28"},{"14","32"},{"16","34"}}){AirportFacility f;f.first=ends.first;f.second=ends.second;f.length_m=3700;f.width_m=60;f.surface="CON";f.lighted=true;a.facilities.push_back(f);}
    CHECK(ui::airport_pages(a)==4);a.facilities.push_back(a.facilities.front());CHECK(ui::airport_pages(a)==5);a.facilities.pop_back();
    for(unsigned width:{800u,1280u}){
        const unsigned height=width==800?800:720;Settings settings;Navigation nav;LiveSnapshot live;ui::View view{settings,nav,live,1000,false,{}};view.airport_details=&a;
        auto map=std::make_shared<AirportMap>();map->icao=a.icao;map->variant=width==800?"mini":"plus";map->width=width;map->height=height;
        map->runways.push_back({"14/32",{{200,200},{600,600}}});live.airport_map=map;
        const int x=width==800?400:290,y=width==800?400:374;
        CHECK(ui::airport_map_runway_hit(view,width,height,x,y)=="14/32");
        CHECK(ui::airport_map_runway_hit(view,width,height,x,y+10)=="14/32");
        CHECK(ui::airport_map_runway_hit(view,width,height,x,y+50).empty());
        CHECK(ui::airport_map_runway_hit(view,width,height,650,650).empty());
        map->icao="EDDF";CHECK(ui::airport_map_runway_hit(view,width,height,400,400).empty());
        live.airport_map.reset();CHECK(ui::airport_map_runway_hit(view,width,height,400,400).empty());

        auto basemap=std::make_shared<MapFrame>();
        basemap->viewport=map_viewport(a.position,800,800,10);basemap->loaded=1;
        auto background=allocate_image(800,800);
        std::fill_n(background->pixels.get(),800*800,0x00ff00ff);
        basemap->image=background;live.airport_basemap=basemap;
        auto chart=allocate_image(2,2);
        chart->pixels[0]=0xff0000ff;chart->pixels[1]=0;chart->pixels[2]=0;chart->pixels[3]=0xff0000ff;
        map->icao=a.icao;map->overlay=true;map->image=chart;map->width=map->height=2;
        constexpr double radians=3.141592653589793/180;
        const double mx=6378137*a.position.longitude*radians,my=6378137*std::asinh(std::tan(a.position.latitude*radians));
        map->min_x=mx-1000;map->max_x=mx+1000;map->min_y=my-1000;map->max_y=my+1000;
        map->runways={{"14/32",{{0,0},{2,2}}}};live.airport_map=map;
        std::vector<std::uint16_t> pixels(width*height);
        auto canvas=width==800?ui::Canvas(pixels.data(),width):ui::Canvas(pixels.data(),width,height);
        ui::render_airport_map(canvas,view);
        const int cx=width==800?400:450,cy=width==800?400:348;
        const auto at=[&](int x,int y){return pixels[y*width+x];};
        CHECK(at(cx-20,cy-20)!=at(cx+20,cy-20));
        CHECK(at(cx+20,cy-20)==at(cx+170,cy-100));
        CHECK(ui::airport_map_runway_hit(view,width,height,cx,cy)=="14/32");
        CHECK(ui::airport_map_runway_hit(view,width,height,cx+30,cy-30).empty());
        if(width==800){
            nav.change_mode(Mode::airport,1000);
            auto traffic=std::make_shared<AirportTraffic>();
            traffic->airport_id=a.id;
            AirportAircraft marker;marker.aircraft.icao24="123456";marker.aircraft.callsign="TEST123";
            marker.aircraft.position=a.position;marker.position_at=1000;
            traffic->aircraft.push_back(marker);live.airport_traffic=traffic;
            CHECK(ui::airport_map_aircraft_hit(view,400,400,800)=="123456");
            CHECK(ui::airport_map_aircraft_hit(view,435,400,800).empty());
            CHECK(ui::mini_airport_card_hit(520,628)&&!ui::mini_airport_card_close_hit(520,628));
            CHECK(ui::mini_airport_card_close_hit(602,565)&&!ui::mini_airport_card_hit(400,746));
            auto details=std::make_shared<AirportAircraftDetails>();details->aircraft=marker.aircraft;
            auto livery=allocate_image(2,2);std::fill_n(livery->pixels.get(),4,0xff0000ff);details->image=livery;
            live.airport_aircraft_details=details;view.airport_selected_icao24=marker.aircraft.icao24;
            ui::render_airport_map(canvas,view);
            CHECK(at(522,628)==ui::rgb(255,0,0));
            view.airport_selected_icao24="654321";
            ui::render_airport_map(canvas,view);
            CHECK(at(522,628)!=ui::rgb(255,0,0));
        }
        if(width==1280){
            nav.change_mode(Mode::airport,1000);map->overlay=false;
            ui::render_airport_map(canvas,view);
            CHECK(at(cx-20,cy-30)==at(cx+20,cy-30));
            CHECK(at(25,350)==at(cx+170,cy-100));
            CHECK(at(23,350)!=at(25,350));
            CHECK(ui::airport_map_runway_hit(view,width,height,cx,cy)=="14/32");
            auto traffic=std::make_shared<AirportTraffic>();traffic->airport_id=a.id;
            AirportAircraft aircraft;aircraft.aircraft.icao24="123456";aircraft.aircraft.position=a.position;aircraft.position_at=1000;
            traffic->aircraft.push_back(aircraft);live.airport_traffic=traffic;
            CHECK(ui::airport_map_selection(ui::airport_map_traffic(view),"")==&traffic->aircraft.front());
            CHECK(ui::airport_map_aircraft_hit(view,cx,cy)=="123456");
            CHECK(ui::airport_map_aircraft_hit(view,cx+35,cy).empty());
            auto second=aircraft;second.aircraft.icao24="654321";second.aircraft.position=Position{a.position.latitude,a.position.longitude+.01};
            traffic->aircraft.push_back(second);
            const auto rows=ui::airport_map_traffic(view);
            const auto* hit=ui::airport_map_row_hit(rows,0,1235,ui::airport_traffic_top+ui::airport_traffic_row_height+5);
            CHECK(hit==&traffic->aircraft[1]);
            const auto [px,py]=basemap->viewport.project(*second.aircraft.position);
            const auto map_id=ui::airport_map_aircraft_hit(view,cx+std::lround((px-400)*548/800*2.25),cy+std::lround((py-400)*548/800*2.25));
            CHECK(map_id=="654321");
            CHECK(ui::airport_map_selection(rows,map_id)==hit);
            CHECK(!ui::airport_map_row_hit(rows,0,1235,ui::airport_traffic_top+2*ui::airport_traffic_row_height));
            CHECK(!ui::airport_map_row_hit(rows,0,917,ui::airport_traffic_top));
            map->overlay=true;
        }
        live.airport_basemap.reset();
        CHECK(ui::airport_map_runway_hit(view,width,height,cx,cy).empty());
    }
    Airport heli=a;heli.type=AirportType::heliport;heli.facilities.clear();CHECK(ui::airport_pages(heli)==4);
    {std::ifstream source(std::string(__FILE__).substr(0,std::string(__FILE__).find_last_of("/\\"))+"/../lib/ui/src/airport_ui.cpp");const std::string text((std::istreambuf_iterator<char>(source)),{});CHECK(!text.empty());CHECK(text.find("\xc3\x83")==std::string::npos);CHECK(text.find("\xc3\x82")==std::string::npos);CHECK(text.find("\xc3\xa2\xe2\x82\xac")==std::string::npos);}
    for(unsigned size:{360u,800u}){
        a.passengers.reset();a.passengers_year=0;
        std::vector<std::uint16_t> buffer(size*size+2,0xabcd);ui::Canvas c(buffer.data()+1,size);Settings settings;settings.location=a.position;settings.language="de";
        for(unsigned kind=0;kind<7;++kind){Airport variant=a;variant.type=static_cast<AirportType>(kind);variant.gates=42;variant.scheduled_service=false;variant.description_de="Ein Flughafen mit regionalen Verbindungen.";
            for(unsigned page:{0u,1u,2u,999u}){ui::render_airport(c,settings,variant,page);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);}}
        Airport long_profile=a;long_profile.description_de=std::string(2000,'a');
        long_profile.description_en="";for(unsigned i=0;i<150;++i)long_profile.description_en+="Airport description ";
        CHECK(ui::airport_pages(long_profile,size,false)>3);
        ui::render_airport(c,settings,a,0);save(output+"/"+std::to_string(size)+"-airport-overview-missing.ppm",c);const auto missing=buffer;
        a.passengers=12345678;a.passengers_year=2025;ui::render_airport(c,settings,a,0);CHECK(missing!=buffer);save(output+"/"+std::to_string(size)+"-airport-overview.ppm",c);
        ui::render_airport(c,settings,a,1);save(output+"/"+std::to_string(size)+"-airport-runways.ppm",c);
        LiveSnapshot live;live.airports=std::make_shared<AirportList>(AirportList{a});
        CHECK(ui::airport_hit(size,settings,live,size/2,size/2));
        settings.show_airports=false;CHECK(!ui::airport_hit(size,settings,live,size/2,size/2));c.clear(ui::background);const auto hidden=buffer;ui::draw_airports(c,settings,live,nullptr,settings.radius);CHECK(buffer==hidden);
        settings.show_airports=true;settings.airport_categories[0]=false;
        CHECK(!ui::airport_hit(size,settings,live,size/2,size/2));
        ui::draw_airports(c,settings,live,nullptr,settings.radius);CHECK(buffer==hidden);
        settings.airport_categories[0]=true;CHECK(ui::airport_hit(size,settings,live,size/2,size/2));
        ui::draw_airports(c,settings,live,nullptr,settings.radius);CHECK(buffer!=hidden);
        Aircraft aircraft;aircraft.icao24="abcdef";aircraft.position=a.position;live.traffic.population.push_back({aircraft,0,0});CHECK(!ui::airport_hit(size,settings,live,size/2,size/2));
        CHECK(ui::airport_back_hit(size,size/2,size==800?700:310));CHECK(!ui::airport_back_hit(size,size/2,size/2));
        std::vector<std::vector<std::uint16_t>> icons;
        for(unsigned kind=0;kind<7;++kind){c.clear(ui::background);ui::airport_symbol(c,size/2,size/2,64,static_cast<AirportType>(kind),true);for(const auto& prior:icons)CHECK(prior!=buffer);icons.push_back(buffer);}
    }
}
void airport_motion_cases(){
    AirportMap map;map.width=1280;map.height=720;map.min_x=map.min_y=-5000;map.max_x=map.max_y=5000;
    map.runways.push_back({"09/27",{{560,360},{780,360}}});
    Aircraft a;a.position=Position{0,.001};a.on_ground=true;a.speed_kt=0;a.position_seen_seconds=0;a.position_age_reference=100000;
    const auto first=airport_aircraft(a,nullptr,&map,100000);
    CHECK(first.motion==AirportMotion::ground);
    a.position_age_reference=102000;
    CHECK(airport_aircraft(a,&first,&map,102000).motion==AirportMotion::stopped);
    a.speed_kt=18;
    CHECK(airport_aircraft(a,&first,&map,102000).motion==AirportMotion::taxiing);
    a.speed_kt=110;a.on_ground=false;a.position=Position{0,.004};a.position_age_reference=107000;
    const auto departure=airport_aircraft(a,&first,&map,107000);
    CHECK(departure.motion==AirportMotion::taking_off&&departure.runway=="09");
    CHECK(airport_aircraft(a,&first,nullptr,107000).motion==AirportMotion::airborne);
    a.position=Position{.001,.006};a.position_age_reference=112000;a.on_ground=true;
    CHECK(airport_aircraft(a,&departure,&map,112000).motion==AirportMotion::taxiing);
    a.position=Position{0,.006};
    const auto arrival=airport_aircraft(a,&departure,&map,112000);
    CHECK(arrival.motion==AirportMotion::landing&&arrival.runway=="09");
    a.position=Position{0,.002};
    map.runways.front().ref="09L / 27R";
    const auto reciprocal=airport_aircraft(a,&departure,&map,112000);
    CHECK(reciprocal.motion==AirportMotion::landing&&reciprocal.runway=="27R");
    map.runways.front().ref="A/B";
    CHECK(airport_aircraft(a,&departure,&map,112000).runway=="A/B");
    CHECK(airport_aircraft(a,&departure,&map,150000).motion==AirportMotion::unknown);
    Airport airport;airport.icao="LSZH";airport.iata="ZRH";
    Route route{"EGLL","LSZH",{51.47,-.45},{47.46,8.55},"LHR","ZRH","London Heathrow","Zurich"};
    AirportMovement movement;movement.arrival=true;
    CHECK(fill_airport_movement_route(movement,route,airport));
    CHECK(movement.other_airport=="LHR"&&movement.other_airport_name=="London Heathrow");
    movement={};
    CHECK(!fill_airport_movement_route(movement,route,airport)&&movement.other_airport.empty());
    std::swap(route.origin,route.destination);std::swap(route.origin_iata,route.destination_iata);std::swap(route.origin_name,route.destination_name);
    CHECK(fill_airport_movement_route(movement,route,airport)&&movement.other_airport=="LHR");
}
void airport_rotation_cases(){
    Settings settings;settings.mode=Mode::airport;settings.airport_mode_code="LSZH";
    settings.airport_screen_enabled={{true,false,true,true}};settings.airport_screen_seconds={{2,3,4,5}};
    JsonDocument doc;planeslate::detail::write_airport_preferences(doc,settings);
    Settings restored;restored.mode=Mode::airport;
    CHECK(planeslate::detail::read_airport_preferences(doc.as<JsonVariantConst>(),restored));
    CHECK(restored.airport_mode_code=="LSZH"&&restored.airport_screen_enabled==settings.airport_screen_enabled&&restored.airport_screen_seconds==settings.airport_screen_seconds);
    settings.ssid="Saved network";settings.password="saved password";settings.location=Position{47.46,8.55};
    std::string saved;CHECK(encode_settings(settings,saved)&&decode_settings(saved,restored));
    CHECK(restored.mode==Mode::local&&restored.ssid==settings.ssid&&restored.password==settings.password);
    CHECK(restored.location&&std::abs(restored.location->latitude-47.46)<1e-6&&std::abs(restored.location->longitude-8.55)<1e-6);
    CHECK(restored.airport_mode_code=="LSZH"&&restored.airport_screen_enabled==settings.airport_screen_enabled&&restored.airport_screen_seconds==settings.airport_screen_seconds);
    doc["airport_screen_seconds"][1]=121;CHECK(!planeslate::detail::read_airport_preferences(doc.as<JsonVariantConst>(),restored));
    doc.clear();restored={};CHECK(planeslate::detail::read_airport_preferences(doc.as<JsonVariantConst>(),restored)); // Existing settings.
    Navigation nav;nav.change_mode(Mode::airport,1000);
    nav.configure_airport(settings.airport_screen_enabled,settings.airport_screen_seconds,1000);
    CHECK(ui::plus_airport_rotation_hit(settings,620,703)==1);
    CHECK(ui::plus_airport_rotation_hit(settings,640,703)==4);
    CHECK(ui::plus_airport_rotation_hit(settings,660,703)==3);
    CHECK(ui::plus_airport_rotation_hit(settings,660,670)==-1);
    using Header=ui::PlusAirportHeader;
    for(unsigned rotation:{0u,180u})for(int x:{1112,1204}){
        ui::Gestures gestures;
        auto down=ui::plus_orient_touch({x,28,true,1100},rotation);
        CHECK(!gestures.sample(ui::plus_orient_touch(down,rotation),1100,1280));
        down.pressed=false;
        const auto up=gestures.sample(ui::plus_orient_touch(down,rotation),1200,1280);
        CHECK(up&&up->gesture==Gesture::tap&&ui::plus_airport_header_hit(1,up->x,up->y)==(x==1112?Header::info:Header::settings));
    }
    CHECK(ui::plus_airport_header_hit(2,1112,28)==Header::none);
    CHECK(ui::plus_airport_header_hit(1,1156,28)==Header::none);
    CHECK(ui::plus_airport_header_hit(1,1204,63)==Header::none);
    CHECK(ui::plus_airport_board_tab_hit(2,24,76)==0);
    CHECK(ui::plus_airport_board_tab_hit(2,193,121)==0);
    CHECK(ui::plus_airport_board_tab_hit(2,194,100)==-1);
    CHECK(ui::plus_airport_board_tab_hit(2,205,100)==-1);
    CHECK(ui::plus_airport_board_tab_hit(2,206,76)==1);
    CHECK(ui::plus_airport_board_tab_hit(2,375,121)==1);
    CHECK(ui::plus_airport_board_tab_hit(2,376,100)==-1);
    CHECK(ui::plus_airport_board_tab_hit(2,24,75)==-1);
    CHECK(ui::plus_airport_board_tab_hit(2,206,122)==-1);
    CHECK(ui::plus_airport_board_tab_hit(1,206,100)==-1);
    CHECK(nav.page==1);nav.tick(2999);CHECK(nav.page==1);nav.tick(3000);CHECK(nav.page==4);
    nav.tick(7000);CHECK(nav.page==3&&nav.clock_active(7000));
    nav.tick(12000);CHECK(nav.page==1&&!nav.clock_active(12000));
    nav.interact(Gesture::right,12100,{});CHECK(nav.page==3);
    nav.configure_airport({{false,true,false,false}},settings.airport_screen_seconds,12100);CHECK(nav.page==2);
    nav.interact(Gesture::left,12200,{});CHECK(nav.page==2);
    LiveSnapshot live;
    auto movements=std::make_shared<std::vector<AirportMovement>>(6,AirportMovement{"","SWR123","AMS","16",1000,true,{},{},false});
    live.airport_movements=movements;
    ui::View view{settings,nav,live,12200,false,{}};
    Airport airport;airport.icao="LSZH";airport.iata="ZRH";view.airport_details=&airport;
    std::vector<std::uint16_t> pixels(1280*720);
    ui::Canvas canvas(pixels.data(),1280,720);
    ui::render_plus(canvas,view,{},nullptr,false);
    const auto six=pixels;
    movements->push_back(movements->front());
    ui::render_plus(canvas,view,{},nullptr,false);
    CHECK(std::equal(pixels.begin(),pixels.begin()+571*1280,six.begin()));
    CHECK(!std::equal(pixels.begin()+571*1280,pixels.begin()+637*1280,six.begin()+571*1280));
    CHECK(std::equal(pixels.begin()+637*1280,pixels.end(),six.begin()+637*1280));
    const auto seven=pixels;
    movements->push_back(movements->front());
    ui::render_plus(canvas,view,{},nullptr,false);
    CHECK(pixels==seven);
    auto& first=movements->front();first.runway.clear();
    ui::render_plus(canvas,view,{},nullptr,false);
    const auto no_airport_or_runway=pixels;
    first.other_airport="EGLL";first.other_airport_name="EGLL";first.runway="14/32";
    ui::render_plus(canvas,view,{},nullptr,false);
    CHECK(pixels==no_airport_or_runway);
    first.other_airport_name="London Heathrow Airport";first.runway="14L";
    ui::render_plus(canvas,view,{},nullptr,false);
    CHECK(pixels!=no_airport_or_runway);
    auto plane=std::make_shared<Aircraft>();plane->airline_icao="SWR";
    first.aircraft=plane;
    auto thumbnail=allocate_image(60,20);CHECK(thumbnail);
    std::fill_n(thumbnail->pixels.get(),1200,0xff0000ff);
    first.livery=thumbnail;
    ui::render_plus(canvas,view,{},nullptr,false);
    CHECK(pixels[208*1280+1008]==ui::rgb(255,0,0));
    view.airport_board_arrivals=false;
    ui::render_plus(canvas,view,{},nullptr,false);
    CHECK(pixels[208*1280+1008]!=ui::rgb(255,0,0));
    CHECK(pixels[119*1280+250]==canvas.color(ui::accent));
    view.airport_board_arrivals=true;
    nav.change_mode(Mode::local,12300);
    for(const std::string language:{"en","de"}){
        settings.language=language;
        view.plus_mode_picker=true;
        ui::render_plus_settings(canvas,view);
        CHECK(pixels[186*1280+330]==canvas.color(ui::accent));
    }
    view.plus_mode_picker=false;
    CHECK(ui::plus_mode_hit(600,180)==0&&ui::plus_mode_hit(600,280)==1&&ui::plus_mode_hit(600,380)==2);
    CHECK(ui::plus_mode_hit(600,229)==-1&&ui::plus_mode_hit(42,42)==2&&ui::plus_mode_hit(600,480)==-1);
    nav.change_mode(Mode::airport,12300);
    settings.airport_screen_enabled={{false,true,false,false}};
    CHECK(ui::plus_screen_menu_hit(view,1000,80)==2&&ui::plus_screen_menu_hit(view,1000,120)==-1&&
        ui::plus_screen_menu_hit(view,1000,160)==ui::plus_screen_menu_settings);
    nav.change_mode(Mode::local,12300);CHECK(nav.page==0);
    CHECK(ui::menu_hit(800,400,176)==0);
    CHECK(ui::mini_mode_hit(400,280)==0&&ui::mini_mode_hit(400,365)==1&&ui::mini_mode_hit(400,470)==2&&ui::mini_mode_hit(400,550)==-1);
    CHECK(ui::mini_mode_hit(400,305)==-1&&ui::mini_mode_hit(184,280)==-1);
    nav.interact(Gesture::long_press,12400,{});view.mini_mode_picker=true;
    std::vector<std::uint16_t> mini_pixels(800*800);ui::Canvas mini(mini_pixels.data(),800);
    ui::render(mini,view);
    CHECK(mini_pixels[263*800+211]==mini.color(ui::accent));
    nav.change_mode(Mode::tracking,12500);nav.interact(Gesture::long_press,12500,{});ui::render(mini,view);
    CHECK(mini_pixels[349*800+211]==mini.color(ui::accent)&&mini_pixels[263*800+211]==mini.color(ui::background));
}
void plus_airport_preview(const std::string& input,const std::string& output){
    DirectoryFiles files(input);
    const auto raw=files.read("plus-light.json",128*1024);CHECK(raw.status==ReadStatus::ok);
    JsonDocument doc;CHECK(!deserializeJson(doc,raw.data));
    auto map=std::make_shared<AirportMap>();map->icao="LSZH";map->variant="plus";map->style="planeslate_light";map->width=1280;map->height=720;
    const auto bounds=doc["rendering_bounds"];map->min_x=bounds["min_x"].as<double>();map->max_x=bounds["max_x"].as<double>();
    map->min_y=bounds["min_y"].as<double>();map->max_y=bounds["max_y"].as<double>();
    const auto png=files.read("plus-light.png",2*1024*1024);CHECK(png.status==ReadStatus::ok);
    LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="plus-light.png";asset.hash=sha256(png.data);asset.bytes=unsigned(png.data.size());asset.width=1280;asset.height=720;
    map->image=decode_png(files,asset,1280,720,{},true);CHECK(map->image);
    for(const auto row:doc["runways"].as<JsonArrayConst>()){
        AirportMap::Runway runway;runway.ref=row["ref"].as<std::string>();
        for(const auto p:row["points"].as<JsonArrayConst>())runway.points.push_back({p[0].as<double>(),p[1].as<double>()});
        if(!runway.ref.empty()&&runway.points.size()>=2)map->runways.push_back(std::move(runway));
    }
    Airport a;a.id="oa:4505";a.name="Flughafen Zürich";a.city="Zürich";a.country="Schweiz";a.icao="LSZH";a.iata="ZRH";a.type=AirportType::large;a.position={47.458056,8.548056};
    a.description_de="Der Flughafen Zürich ist der grösste Flughafen der Schweiz. Er liegt nördlich der Stadt Zürich bei Kloten und ist das wichtigste Drehkreuz von SWISS.";
    a.website="https://www.flughafen-zuerich.ch/";a.passengers=32600000;a.passengers_year=2025;
    a.facilities={{"10","28","CON",2500,60,false,true},{"14","32","CON",3300,60,false,true},{"16","34","CON",3700,60,false,true}};
    auto traffic=std::make_shared<AirportTraffic>();traffic->airport_id=a.id;traffic->updated=100000;
    const char* callsigns[]={"SWR66T","DLH27N","EZY78QT","SWR54V","KLM17F","AFR15Y"};
    const Position positions[]={{47.466,8.557},{47.481,8.548},{47.457,8.553},{47.472,8.559},{47.459,8.544},{47.495,8.537}};
    const AirportMotion motions[]={AirportMotion::taxiing,AirportMotion::landing,AirportMotion::stopped,AirportMotion::taking_off,AirportMotion::ground,AirportMotion::airborne};
    for(unsigned i=0;i<6;++i){AirportAircraft item;item.aircraft.icao24="4b180"+std::to_string(i);item.aircraft.callsign=callsigns[i];item.aircraft.position=positions[i];item.aircraft.heading_degrees=150+i*40;item.motion=motions[i];item.position_at=100000;traffic->aircraft.push_back(std::move(item));}
    Settings settings;settings.language="de";settings.display_theme="light";settings.weather_enabled=true;
    Navigation nav;LiveSnapshot live;live.airport_map=map;live.airport_traffic=traffic;
    DirectoryFiles preview_files(output);
    const auto artwork=[&](const std::string& name,unsigned width,unsigned height){
        const auto png=preview_files.read(name,2*1024*1024);
        if(png.status!=ReadStatus::ok)return std::shared_ptr<const Image>{};
        LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=name;asset.hash=sha256(png.data);asset.bytes=unsigned(png.data.size());
        asset.width=width;asset.height=height;
        return decode_png(preview_files,asset,width,height,{},true);
    };
    live.airport_logo=artwork("airport-logo.png",330,85);live.airport_logo_id=a.id;
    if(auto base=artwork("airport-base.png",800,515)){
        auto frame=std::make_shared<MapFrame>();frame->image=std::move(base);frame->loaded=frame->expected=1;
        frame->viewport=map_viewport(a.position,800,515,4);frame->attribution="© OpenStreetMap contributors · ODbL";
        live.airport_basemap=std::move(frame);
    }
    auto selected=std::make_shared<AirportAircraftDetails>();selected->aircraft=traffic->aircraft.front().aircraft;
    selected->aircraft.airline_icao="SWR";selected->aircraft.type_icao="BCS3";
    selected->image=artwork("airport-aircraft.png",145,40);
    selected->route=Route{"LSZH","EHAM",a.position,{52.31,4.77},"ZRH","AMS","Zürich","Amsterdam"};
    live.airport_aircraft_details=std::move(selected);
    ui::View view{settings,nav,live,100000,false,{}};view.airport_details=&a;view.airport_selected_icao24=traffic->aircraft.front().aircraft.icao24;
    std::vector<std::uint16_t> pixels(1280*720),square(800*800);ui::Canvas canvas(pixels.data(),1280,720);
    const char* names[]={"overview","runways","profile","map"};
    for(unsigned page=0;page<4;++page){view.airport_page=page;ui::render_plus(canvas,view,{},square.data(),false);save(output+"/plus-airport-"+names[page]+".ppm",canvas);}
    DirectoryFiles fixtures((std::filesystem::path(__FILE__).parent_path()/"fixtures").string());
    const auto raw_weather=fixtures.read("weather-model.json",65536);CHECK(raw_weather.status==ReadStatus::ok);
    JsonDocument weather_doc;CHECK(!deserializeJson(weather_doc,raw_weather.data));
    view.utc=weather_doc["current"]["time"].as<std::time_t>();
    auto weather=std::make_shared<WeatherSnapshot>();CHECK(parse_weather(raw_weather.data,a.position,view.utc,*weather));live.weather=weather;
    auto movements=std::make_shared<std::vector<AirportMovement>>();
    movements->push_back({traffic->aircraft[1].aircraft.icao24,"DLH27N","FRA","14",view.utc-60,true,"DLH27N","Frankfurt Airport",true});
    const char* arrival_flights[]={"SAS841","KLM17F","BAW712","AFR15Y","EZY78QT","AUA42L"};
    const char* arrival_airports[]={"Oslo Gardermoen","Amsterdam Schiphol","London Heathrow","Paris Charles de Gaulle","London Gatwick","Vienna International Airport"};
    for(int i=0;i<6;++i)movements->push_back({{},arrival_flights[i],{},i==4?"32":"14",view.utc-180-i*120,true,{},arrival_airports[i],true});
    movements->push_back({traffic->aircraft[3].aircraft.icao24,"SWR54V","LHR","16",view.utc-120,false,"SWR54V","London Heathrow",true});
    const char* sample_flights[]={"SWR82P","SWR3MD","CPA382","SWR2MF","SWR4WG","SWR258"};
    const char* sample_codes[]={"CAI","MRS","HKG","HAJ","BEG","TLV"};
    const char* sample_names[]={"Cairo International Airport","Marseille Provence Airport","Hong Kong International Airport","Hannover Airport","Belgrade Nikola Tesla Airport","Ben Gurion Airport"};
    for(int i=0;i<6;++i)movements->push_back({{},sample_flights[i],sample_codes[i],i==2?"34":"28",view.utc-240-i*120,false,{},sample_names[i],true});
    for(auto& movement:*movements){
        auto aircraft=std::make_shared<Aircraft>();
        aircraft->airline_icao=movement.flight.substr(0,3);
        movement.livery=artwork("airport-aircraft-"+aircraft->airline_icao+".png",180,48);
        movement.aircraft=std::move(aircraft);
    }
    live.airport_movements=movements;
    settings.airport_mode_code="LSZH";settings.mode=Mode::airport;nav.change_mode(Mode::airport,view.now);
    view.setup_connected=true;view.weather_airport=&a;
    std::tm time{};if(timezone_local_time("Europe/Zurich",view.utc,time))view.clock_time=time;
    const char* mode_names[]={"map","arrivals","weather","clock"};
    for(unsigned i=0;i<airport_rotation_pages.size();++i){
        nav.page=airport_rotation_pages[i];ui::render_plus(canvas,view,{},square.data(),false);
        save(output+"/plus-airport-mode-"+mode_names[i]+".ppm",canvas);
    }
    nav.page=2;view.airport_board_arrivals=false;ui::render_plus(canvas,view,{},square.data(),false);
    save(output+"/plus-airport-mode-departures.ppm",canvas);
    settings.display_theme="dark";settings.language="en";ui::render_plus(canvas,view,{},square.data(),false);
    save(output+"/plus-airport-mode-departures-dark.ppm",canvas);
    settings.display_theme="light";settings.language="de";
    nav.page=1;view.airport_mode_overview=true;ui::render_plus(canvas,view,{},square.data(),false);
    save(output+"/plus-airport-mode-overview.ppm",canvas);
    view.airport_mode_overview=false;live.airport_basemap.reset();ui::render_plus(canvas,view,{},square.data(),false);
    save(output+"/plus-airport-mode-map-offline.ppm",canvas);
    settings.language="en";
    ui::PlusControls overlay;overlay.reveal(view.now);ui::render_plus(canvas,view,overlay,square.data(),false);
    save(output+"/plus-screen-menu.ppm",canvas);
    view.plus_mode_picker=true;ui::render_plus_settings(canvas,view);save(output+"/plus-quick-settings-mode.ppm",canvas);
    nav.change_mode(Mode::local,view.now);nav.interact(Gesture::long_press,view.now,{});view.mini_mode_picker=true;
    ui::Canvas mini(square.data(),800);ui::render(mini,view);save(output+"/mini-quick-settings-mode.ppm",mini);
}
