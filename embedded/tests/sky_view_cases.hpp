// Sky View interaction, selection invariants and native-size visual fixtures.
void sky_view_cases(const std::string& output){
    Settings settings;settings.location=Position{47,8};settings.observer_elevation_m=420;settings.sky_enabled=true;settings.sky_bearing=136;settings.language="de";
    Navigation nav;nav.page=5;LiveSnapshot live;live.traffic.last_success=1000;
    Aircraft a;a.icao24="abcdef";a.callsign="AFR99KB";a.type_icao="BCS3";a.airline_icao="AFR";a.registration="F-HZUA";a.position=Position{46.946,8.076};a.altitude_ft=10000;a.barometric_altitude_ft=10000;a.heading_degrees=60;
    auto identity=std::make_shared<CatalogIdentity>();identity->airline_name="Air France";identity->aircraft_name="A220-300";a.catalog=identity;
    live.selected_icao24=a.icao24;live.selected_aircraft=PositionedAircraft{a,8.4,136};live.traffic.population={*live.selected_aircraft};
    ui::SkyInteraction state;ui::View view{settings,nav,live,2000,false,{}};view.sky_interaction=&state;view.sky_center=136;
    for(unsigned size:{800u,1280u}){
        const auto position=sky_position(*settings.location,settings.observer_elevation_m,a);CHECK(position);
        const auto projected=sky_projection(*position,136,settings.sky_fov,size==800?45:settings.sky_elevation);CHECK(projected);
        const int x=std::lround((size==800?70:64)+projected->first*(size==800?660:1152)),y=std::lround((size==800?214:164)+projected->second*(size==800?276:236));
        CHECK(ui::sky_tap(view,size,x,y,state)==a.icao24);CHECK(state.candidates.empty());
        CHECK(ui::sky_reset_hit(size,size==800?638:1128,size==800?173:103));CHECK(!ui::sky_reset_hit(size,400,400));CHECK(ui::sky_pan_hit(size,x,y));
        std::vector<std::uint16_t> storage(size*(size==800?800:720)+2,0xabcd);ui::Canvas c(storage.data()+1,size,size==800?800:720);c.round=size==800;c.german=true;
        ui::PlusControls controls;std::vector<std::uint16_t> aux(1280*720);
        auto paint=[&](const std::string& suffix){if(size==800)ui::render(c,view);else ui::render_plus(c,view,controls,aux.data());save(output+"/sky-"+std::to_string(size)+"-"+suffix+".ppm",c);CHECK(storage.front()==0xabcd&&storage.back()==0xabcd);};
        paint("default");if(size==1280){const auto theme=settings.display_theme;settings.display_theme="light";paint("light");settings.display_theme=theme;}view.sky_center=sky_pan(136,-24,120,120);CHECK(view.sky_center==160&&settings.sky_bearing==136);paint("manual");
        const auto before=live;
        auto history=std::make_shared<TrailStorage>();auto& trail=history->aircraft.front();
        trail.key=aircraft_trail_key(a.icao24);trail.count=3;
        trail.points[0]={20000,470200000,79100000,0,trail_break_before};
        trail.points[1]={40000,470200000,79300000,0,0};
        trail.points[2]={58000,470200000,79500000,0,0};
        live.trails=history;live.traffic.last_success=60000;view.now=62000;
        auto& flying=live.selected_aircraft->aircraft;
        flying.position=Position{47.02,7.95};flying.speed_kt=216;flying.heading_degrees=90;
        flying.position_age_reference=60000;flying.position_seen_seconds=2;
        live.traffic.population.front()=*live.selected_aircraft;
        paint("flyby");
        const int forecast_y=size==800?628:610,forecast_x=size==800?400:282;
        auto forecast_pixels=[&]{
            std::vector<std::uint16_t> pixels;
            for(int y=forecast_y;y<forecast_y+15;++y){const auto* row=c.pixels+size*y+forecast_x-95;pixels.insert(pixels.end(),row,row+190);}
            return pixels;
        };
        const auto forecast=forecast_pixels();
        flying.heading_degrees=130;paint("flyby-turn");const auto hidden=forecast_pixels();CHECK(hidden!=forecast);
        flying.heading_degrees=90;view.now=88000;paint("flyby-stale");
        CHECK(forecast_pixels()!=forecast);
        if(size==1280){
            CHECK(ui::sky_flybys_toggle_hit(1100,460,false)&&!ui::sky_flybys_toggle_hit(1100,460,true));
            CHECK(ui::sky_flybys_toggle_hit(1100,100,true)&&!ui::sky_flybys_toggle_hit(1100,100,false));
            view.now=62000;state.upcoming_flybys=true;
            const auto make_aircraft=[&](unsigned i,const char* call,const char* airline,const char* model,
                                         double latitude,double longitude,double speed){
                auto item=*live.selected_aircraft;auto& b=item.aircraft;
                b.icao24="00000"+std::to_string(i);b.callsign=call;b.position=Position{latitude,longitude};b.speed_kt=speed;
                auto catalog=std::make_shared<CatalogIdentity>();catalog->airline_name=airline;catalog->aircraft_name=model;b.catalog=catalog;
                auto& h=history->aircraft[i];h.key=aircraft_trail_key(b.icao24);h.count=3;
                for(unsigned j=0;j<3;++j)h.points[j]={20000+18000*j,std::int32_t(std::lround(latitude*1e7)),
                    std::int32_t(std::lround(longitude*1e7))-int(2-j)*200000,0,0};
                return item;
            };
            const auto nearest=make_aircraft(1,"SWR18K","SWISS","A220-300",47.017,7.96,235);
            live.traffic.population={make_aircraft(2,"DLH42X","Lufthansa","A320neo",47.048,7.87,220),
                make_aircraft(3,"EZY65GN","easyJet","A319",46.966,7.91,238),nearest,
                make_aircraft(4,"KLM1927","KLM","Embraer E195-E2",47.071,7.83,223),
                make_aircraft(5,"BAW710","British Airways","A320neo",46.939,7.75,232)};
            paint("upcoming-flybys");
            auto first_row=[&]{return std::vector<std::uint16_t>(c.pixels+210*size,c.pixels+283*size);};
            const auto sorted_first=first_row();
            auto stale=nearest;stale.aircraft.position_seen_seconds=31;
            auto turning=nearest;turning.aircraft.heading_degrees=145;
            live.traffic.population={stale,turning};paint("upcoming-empty");CHECK(first_row()!=sorted_first);
            live.traffic.population={nearest};paint("upcoming-single");CHECK(first_row()==sorted_first);
            state.upcoming_flybys=false;
        }
        live=before;view.now=2000;
        // A selection and new positions do not own or mutate the viewing direction.
        live.selected_aircraft->aircraft.heading_degrees=270;paint("update");CHECK(view.sky_center==160);
        view.sky_center=136;
        const auto selected=live.selected_aircraft;
        live.selected_aircraft->aircraft.seen_seconds=61;
        live.traffic.population.clear();
        paint("last-known");
        const int marker_y=y-(size==800?25:28);
        CHECK(c.pixels[marker_y*size+x]==c.color(ui::muted));
        CHECK(ui::sky_aircraft_hit(view,size,x,y).empty());
        live.selected_aircraft=selected;
        live.traffic.population={*selected};
        paint("live-again");
        CHECK(c.pixels[marker_y*size+x]==c.color(ui::accent));
        view.sky_center=316;paint("offscreen");CHECK(view.sky_center==316&&live.selected_icao24==a.icao24);view.sky_center=settings.sky_bearing;
        auto other=*live.selected_aircraft;other.aircraft.icao24="123abc";other.aircraft.callsign="KLM72N";live.traffic.population.push_back(other);
        bool opened=false;for(int py=y-80;py<=y+20&&!opened;py+=2)for(int px=x-90;px<=x+90;px+=2){ui::sky_tap(view,size,px,py,state);if(!state.candidates.empty()){opened=true;break;}}
        CHECK(opened&&state.candidates.size()==2);paint("group");const auto chosen=ui::sky_tap(view,size,size==800?400:640,size==800?315:220,state);CHECK(!chosen.empty()&&state.candidates.empty());CHECK(view.sky_center==136);
        live.traffic.population.resize(1);live.traffic.population.front().aircraft.altitude_ft.reset();live.traffic.population.front().aircraft.geometric_altitude_ft.reset();CHECK(ui::sky_aircraft_hit(view,size,x,y).empty());paint("missing-height");live.traffic.population.front()=*live.selected_aircraft;
        live.traffic.population.front().aircraft.seen_seconds=61;CHECK(ui::sky_aircraft_hit(view,size,x,y).empty());live.traffic.population.front().aircraft.seen_seconds.reset();
        live.selected_aircraft->aircraft.altitude_ft=100000;live.traffic.population.front()=*live.selected_aircraft;paint("above");live.selected_aircraft->aircraft.altitude_ft=0;live.traffic.population.front()=*live.selected_aircraft;paint("below");live.selected_aircraft->aircraft=a;live.traffic.population.front()=*live.selected_aircraft;
        live.selected_aircraft->aircraft.callsign="VERYLONGCALLSIGN";auto long_name=std::make_shared<CatalogIdentity>(*identity);long_name->airline_name="A very long airline name that must fit the circular display";live.selected_aircraft->aircraft.catalog=long_name;paint("long-names");live.selected_aircraft->aircraft=a;
        for(unsigned i=0;i<8;++i){auto dense=*live.selected_aircraft;dense.aircraft.icao24="00000"+std::to_string(i);dense.aircraft.callsign="DENSE"+std::to_string(i);dense.aircraft.position=Position{46.946,8.025+.014*i};dense.aircraft.altitude_ft=1800;live.traffic.population.push_back(dense);}paint("dense");live.traffic.population.resize(1);
        // Render without the physical mask: no foreground may rely on clipping at the rim.
        if(size==800){c.round=false;paint("unmasked");for(int py=0;py<800;++py)for(int px=0;px<800;++px)if(std::hypot(px-400,py-400)>390)CHECK(c.pixels[py*800+px]==ui::background);c.round=true;}
    }
    // Existing pointer gesture input serves touch and mouse-style press/move/release.
    for(unsigned size:{800u,1280u}){MapGestures gestures;ports::TouchSample pointer{400,300,true,1000};CHECK(!gestures.sample(pointer,1000,size,false));pointer.x=440;auto move=gestures.sample(pointer,1050,size,false);CHECK(move&&move->kind==MapGestureKind::drag);pointer.pressed=false;CHECK(!gestures.sample(pointer,1100,size,false));CHECK(!gestures.sample({},1500,size,false));}
}
