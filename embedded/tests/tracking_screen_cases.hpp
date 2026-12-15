#pragma once
void tracking_screen_cases(const std::string& output){
    const Route route{"LSZH","EHAM",{47.4581,8.5492},{52.3086,4.7639},"ZRH","AMS","Zürich","Amsterdam Schiphol"};
    auto load_pixels=[&](const std::string& name,unsigned width,unsigned height){
        std::ifstream file(output+"/"+name+".rgba",std::ios::binary);
        std::shared_ptr<Image> image;
        if(file){
            std::vector<unsigned char> rgba(width*height*4);
            file.read(reinterpret_cast<char*>(rgba.data()),rgba.size());CHECK(file.gcount()==std::streamsize(rgba.size()));
            image=allocate_image(width,height,width>800);
            for(unsigned i=0;i<width*height;++i)
                image->pixels[i]=(unsigned(rgba[4*i])<<24)|(unsigned(rgba[4*i+1])<<16)|(unsigned(rgba[4*i+2])<<8)|rgba[4*i+3];
        }
        return image;
    };
    for(unsigned size:{360u,800u,1280u}){
        const auto height=size==1280?720:size;
        const auto prefix=output+"/"+std::to_string(size)+"-track-";
        std::vector<std::uint16_t> frame(size*height+2,0xaced);
        ui::Canvas c=size==1280?ui::Canvas(frame.data()+1,size,height):ui::Canvas(frame.data()+1,size);
        Settings settings;settings.display_theme="light";settings.language="de";settings.clock_enabled=true;
        settings.weather_enabled=settings.weather_rotate=settings.sky_enabled=settings.sky_rotate=true;
        LiveSnapshot live;Navigation nav;nav.change_mode(Mode::tracking,10000);
        ui::View view{settings,nav,live,10000,false,{}};view.setup_connected=true;view.utc=1794234360;
        ui::PlusControls controls;
        auto render=[&]{if(size==1280)ui::render_plus(c,view,controls,nullptr);else ui::render(c,view);CHECK(frame.front()==0xaced&&frame.back()==0xaced);};
        auto& t=live.tracking;
        t.record.requested="SWR58E";t.record.state=TrackingState::searching;
        CHECK(ui::tracking_page_count(t)==1);
        ui::tracking_navigation(nav,t,size,Gesture::left,0,0,10000);CHECK(nav.page==0);
        render();save(prefix+"search.ppm",c);
        Aircraft a;a.icao24="4b1806";a.callsign="SWR58E";a.registration="HB-JCA";a.airline_icao="SWR";
        a.type_icao="BCS3";a.altitude_ft=31000;a.speed_kt=435;a.vertical_rate_fpm=0;a.heading_degrees=330;
        a.position=Position{50.42,6.12};a.position_age_reference=10000;a.position_seen_seconds=1;
        auto identity=std::make_shared<CatalogIdentity>();identity->airline_name="SWISS";identity->aircraft_name="Airbus A220-300";a.catalog=identity;
        unsigned artwork_w=0,artwork_h=0;
        if(std::ifstream dimensions(output+"/track-aircraft.txt");dimensions>>artwork_w>>artwork_h)
            t.image=load_pixels("track-aircraft",artwork_w,artwork_h);
        t.record.last=a;t.record.icao24=a.icao24;t.record.state=TrackingState::tracking;t.record.last_contact=10000;t.route=route;
        t.route_metrics=route_metrics(route,*a.position);
        t.remaining_km=distance_km(*a.position,route.destination_position);
        CHECK(ui::tracking_page_count(t)==2);
        CHECK(ui::tracking_navigation(nav,t,size,Gesture::right,0,0,10000)&&nav.page==1);
        nav.page=0;render();save(prefix+"flight.ppm",c);const auto flight=frame;
        if(size==1280){
            settings.language="en";
            t.record.last->vertical_rate_fpm=-1280;
            std::optional<ui::PlusAirlineTarget> target;
            ui::render_plus(c,view,controls,nullptr,true,&target);
            CHECK(target&&target->contains(ui::plus_airline_left(a)+10,87));
            CHECK(!target->contains(target->right+12,87)&&c.pixels[87*1280+target->right+12]!=c.color(ui::background));
            save(prefix+"descent.ppm",c);
            auto long_name=std::make_shared<CatalogIdentity>(*identity);
            long_name->airline_name=long_name->flight_airline_name=std::string(150,'W');
            t.record.last->catalog=long_name;
            settings.language="de";settings.display_theme="dark";
            ui::render_plus(c,view,controls,nullptr,true,&target);
            CHECK(target&&target->contains(980,87)&&!target->contains(1010,87));
            CHECK(c.pixels[87*1280+target->right+12]!=c.color(ui::background));
            CHECK(frame.front()==0xaced&&frame.back()==0xaced);
            settings.display_theme="light";t.record.last=a;
        }
        t.record.state=TrackingState::stale;render();CHECK(frame!=flight);t.record.state=TrackingState::tracking;
        auto make_map=[&](const std::string& name,MapViewport viewport){
            auto map=std::make_shared<MapFrame>();map->viewport=viewport;
            std::shared_ptr<Image> image;
            MapViewport fixture;
            if(std::ifstream coordinates(output+"/"+name+".txt");coordinates>>fixture.width>>fixture.height>>fixture.zoom>>
                fixture.center.latitude>>fixture.center.longitude>>fixture.top>>fixture.source_width>>fixture.source_height){
                map->viewport=fixture;image=load_pixels(name,fixture.width,fixture.height);
            }
            if(!image){image=allocate_image(viewport.width,viewport.height);std::fill_n(image->pixels.get(),viewport.width*viewport.height,0xd6e1d5ff);}
            map->image=image;map->loaded=map->expected=1;map->attribution="© OpenStreetMap contributors";
            return map;
        };
        live.route_overview.aircraft=a;live.route_overview.flight=t.record.requested;live.route_overview.route=route;
        live.route_overview.contact=t.record.last_contact;
        live.route_overview.map=size!=1280?make_map(size==800?"mini-full-route":"track-overview-round",*route_viewport(route,size,size,true,a.position)):
            make_map("track-overview",*route_viewport(route,800,320));
        t.map=size==800?make_map("mini-nearby-map",map_viewport(*a.position,size,size,100)):
            make_map("track-near",map_viewport(*a.position,360,360,100));
        auto trail=std::make_shared<TrackingTrail>();trail->key=1;trail->count=2;
        auto& first=trail->points[0];first.latitude_e7=501900000;first.longitude_e7=63400000;first.at=5000;
        auto& second=trail->points[1];second.latitude_e7=504200000;second.longitude_e7=61200000;second.at=10000;t.trail=trail;
        if(size==800)settings.language="en";
        nav.page=1;render();save(prefix+"route.ppm",c);const auto overall=frame;
        view.tracking_near=true;render();CHECK(frame!=overall);save(prefix+"near.ppm",c);
        if(size==800){
            CHECK(c.pixels[400*800+1]!=c.color(ui::background));
            CHECK(c.pixels[400*800+798]!=c.color(ui::background));
            CHECK(c.pixels[100*800+170]==c.color(ui::background));
            CHECK(c.pixels[0]==c.color(ui::background));
            CHECK(c.pixels[390*800+50]!=c.color(ui::background));
            CHECK(c.pixels[758*800+400]==c.color(ui::background));
            settings.display_theme="dark";render();save(prefix+"near-dark.ppm",c);
            view.tracking_near=false;render();save(prefix+"route-dark.ppm",c);
            settings.display_theme="light";
        }
        auto airport=std::make_shared<Airport>();airport->iata="AMS";airport->icao="EHAM";airport->name="Amsterdam Schiphol";airport->position=route.destination_position;t.destination=airport;
        CHECK(ui::tracking_page_count(t)==3);
        CHECK(ui::tracking_navigation(nav,t,size,Gesture::left,0,0,10000)&&nav.page==2);
        nav.auto_rotate=true;ui::configure_tracking_navigation(nav,settings,t);nav.tick(999999);CHECK(nav.page==0);
        nav.page=2;
        auto weather=std::make_shared<WeatherSnapshot>();weather->available=true;weather->temperature=13;weather->feels_like=11;
        weather->wind_kmh=19;weather->wind_direction=310;weather->visibility_m=18000;weather->cloud_cover=32;weather->code=2;
        weather->location=route.origin_position;weather->timezone="Europe/Amsterdam";weather->updated=view.utc;
        for(unsigned i=1;i<=6;++i){WeatherHour hour;hour.at=view.utc+3600*i;hour.temperature=14-i;hour.code=i<4?2:61;hour.precipitation=i*10;weather->hours.push_back(hour);}
        live.weather=weather;render();const auto wrong_weather=frame;
        weather->location=route.destination_position;render();CHECK(frame!=wrong_weather);save(prefix+"destination.ppm",c);
        nav.change_mode(Mode::tracking,1000000);nav.auto_rotate=true;ui::configure_tracking_navigation(nav,settings,t);
        nav.tick(1010000);CHECK(nav.page==1);nav.tick(1020000);CHECK(nav.page==2);nav.tick(1030000);CHECK(nav.page==0);
        settings.tracking_screen_enabled[2]=false;ui::configure_tracking_navigation(nav,settings,t);
        nav.tick(1040000);CHECK(nav.page==1);nav.tick(1050000);CHECK(nav.page==0);
        const int tab_y=size==1280?699:size==800?725:316;
        CHECK(ui::tracking_tab_hit(size,size/2,tab_y)==1);
        CHECK(ui::tracking_tab_hit(size,0,tab_y)==-1);
        CHECK(ui::tracking_navigation(nav,t,size,Gesture::tap,size/2,tab_y,10000)&&nav.page==1);
        CHECK(ui::tracking_map_mode_hit(size,size==1280?925:size==800?225:92,size==1280?105:size==800?164:79)==0);
        CHECK(ui::tracking_map_mode_hit(size,0,0)==-1);
        t.destination.reset();nav.page=2;ui::configure_tracking_navigation(nav,settings,t);CHECK(nav.page==0);
        nav.change_mode(Mode::local,10000);CHECK(!ui::tracking_navigation(nav,t,size,Gesture::left,0,0,10000));
    }
}
