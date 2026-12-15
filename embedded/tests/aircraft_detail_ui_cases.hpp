#pragma once
void aircraft_detail_ui_cases(const std::string& output){
    const unsigned w=1280,h=720;std::vector<std::uint16_t> guard(w*h+2,0xbeef);ui::Canvas c(guard.data()+1,w,h);
    Settings settings;settings.language="de";settings.location=Position{47.45,8.55};Navigation nav;LiveSnapshot live;
    Aircraft a;a.icao24="000abc";a.callsign="SWR257";a.registration="HB-JDI";a.type_icao="A20N";a.airline_icao="SWR";
    a.position=Position{47.6,8.8};a.barometric_altitude_ft=2725;a.altitude_ft=2725;a.vertical_rate_fpm=-960;a.speed_kt=240;a.heading_degrees=250;
    a.squawk=1140;a.seen_seconds=5;a.position_seen_seconds=6;a.position_age_reference=300000;a.observed_at=300000;
    auto identity=std::make_shared<CatalogIdentity>();identity->airline_id="SWR";identity->airline_name="SWISS";identity->aircraft_name="Airbus A320neo";a.catalog=identity;
    live.selected_icao24=a.icao24;live.selected_aircraft=PositionedAircraft{a,20,45};live.selected_contact=300000;live.traffic.last_success=300000;live.provider_name="ADSB.lol";
    ui::View view{settings,nav,live,304000,false,{}};ui::PlusControls controls;unsigned tab=99;
    CHECK(ui::plus_detail_hit(view,400,360,tab)==ui::DetailKind::none);
    CHECK(ui::plus_detail_hit(view,1000,130,tab)==ui::DetailKind::none);
    CHECK(ui::plus_detail_hit(view,450,420,tab)==ui::DetailKind::type);
    const int airline_x=ui::plus_airline_left(live.selected_aircraft->aircraft)+12;
    CHECK(ui::plus_detail_hit(view,airline_x,86,tab)==ui::DetailKind::airline);
    CHECK(ui::plus_detail_hit(view,airline_x,35,tab)==ui::DetailKind::none);
    CHECK(!ui::plus_menu_hit(airline_x,86)&&ui::plus_menu_hit(1204,30));
    std::optional<ui::PlusAirlineTarget> airline_target;
    ui::render_plus(c,view,controls,nullptr,false,&airline_target);
    CHECK(airline_target&&airline_target->contains(airline_x,86));
    CHECK(!airline_target->contains(1204,30)&&!airline_target->contains(airline_x,126));
    live.selected_aircraft->aircraft.callsign="NEXT123";
    CHECK(airline_target->aircraft.callsign=="SWR257");
    live.selected_aircraft->aircraft.callsign=a.callsign;
    nav.page=1;ui::render_plus(c,view,controls,nullptr,false,&airline_target);
    CHECK(!airline_target);nav.page=0;
    {
        settings.display_theme="light";
        auto graphic=allocate_image(440,100);std::fill_n(graphic->pixels.get(),440*100,0u);
        for(unsigned y=52;y<77;++y)std::fill_n(graphic->pixels.get()+440*y,440,0x688782ffu);
        graphic->pixels[439]=graphic->pixels[99*440+439]=0x688782ffu;
        live.image=graphic;ui::render_plus(c,view,controls,nullptr);
        const auto frame_pixel=61*w+16;CHECK(c.pixels[frame_pixel]!=ui::rgb(255,255,255));
        graphic->pixels[3*440+22]=0x688782ffu;ui::render_plus(c,view,controls,nullptr);
        CHECK(c.pixels[frame_pixel]==ui::rgb(255,255,255));
        DirectoryFiles files(output);JsonDocument metadata;std::ifstream stream(output+"/statistics-preview-assets.json");if(stream)deserializeJson(metadata,stream);
        auto item=metadata["aircraft"]["abc000"];LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=item["path"]|"";asset.hash=item["sha256"]|"";asset.bytes=item["bytes"]|0u;asset.width=item["width"]|0u;asset.height=item["height"]|0u;
        live.image=asset.path.empty()?nullptr:decode_png(files,asset,400,120,{},true);
        ui::render_plus(c,view,controls,nullptr);save(output+"/plus-aircraft-header.ppm",c);
        const auto normal=guard;
        auto operated=std::make_shared<CatalogIdentity>(*identity);operated->airline_name="Helvetic Airways";operated->airline_id=operated->airline_icao="OAW";operated->flight_airline_name="SWISS";
        live.selected_aircraft->aircraft.catalog=operated;ui::render_plus(c,view,controls,nullptr,false,&airline_target);save(output+"/plus-aircraft-operated-by.ppm",c);CHECK(guard!=normal);
        CHECK(airline_target&&airline_target->contains(airline_x,123));
        CHECK(ui::plus_detail_hit(view,airline_x,123,tab)==ui::DetailKind::airline);
        live.selected_aircraft->aircraft.catalog=identity;
        live.image.reset();settings.display_theme="dark";
    }
    CHECK(ui::plus_detail_hit(view,1000,430,tab)==ui::DetailKind::proximity);
    CHECK(ui::plus_detail_hit(view,700,600,tab)==ui::DetailKind::proximity);
    CHECK(ui::plus_detail_hit(view,300,630,tab)==ui::DetailKind::identification);
    CHECK(ui::plus_detail_hit(view,100,530,tab)==ui::DetailKind::history&&tab==0);
    CHECK(ui::plus_detail_hit(view,400,530,tab)==ui::DetailKind::history&&tab==1);
    CHECK(ui::plus_detail_hit(view,1100,530,tab)==ui::DetailKind::history&&tab==2);
    CHECK(ui::plus_detail_hit(view,790,420,tab)==ui::DetailKind::none&&ui::route_link_hit(view,1280,790,420)==false);
    CHECK(ui::detail_add_watchlist(settings,a,false));CHECK(ui::detail_add_watchlist(settings,a,false));CHECK(settings.interest.watchlist.size()==1);
    CHECK(ui::detail_add_watchlist(settings,a,true));CHECK(ui::detail_add_watchlist(settings,a,true));CHECK(settings.interest.watchlist.size()==2);
    CHECK(ui::detail_watchlisted(settings,a,false)&&ui::detail_watchlisted(settings,a,true));
    auto another=std::make_shared<CatalogIdentity>(*identity);another->airline_id="named:other-swr";Aircraft other=a;other.catalog=another;
    CHECK(!ui::detail_watchlisted(settings,other,true));
    another->airline_id="SWR";another->airline_unverified=true;CHECK(!ui::detail_watchlisted(settings,other,true));
    ui::PlusDetailState detail;detail.open(ui::DetailKind::livery,a,live,settings);CHECK(detail.aircraft.icao24=="000abc");
    LiveSnapshot unrelated;unrelated.selected_icao24="abcdef";unrelated.selected_aircraft=PositionedAircraft{other,0,0};detail.refresh(unrelated);CHECK(detail.aircraft.icao24=="000abc");
    auto data=std::make_shared<DetailCatalog>();data->key="A20N:SWR";data->status="ok";data->manufacturer="Airbus";data->model="A320neo";
    data->length_m=37.57;data->span_m=35.8;data->height_m=11.76;data->seats_min=150;data->seats_max=180;data->range_km=6400;data->mtow_kg=79000;
    data->description_de="Die A320neo ist eine Weiterentwicklung der A320-Familie. Moderne Triebwerke und Sharklets prägen das für Kurz- und Mittelstrecken eingesetzte Verkehrsflugzeug.";
    data->wikipedia_de="https://de.wikipedia.org/wiki/Airbus-A320-Familie";data->wikipedia_en="https://en.wikipedia.org/wiki/Airbus_A320neo_family";
    data->sources="Nur Testfixture · keine Produktionsdaten";data->airline_id="SWR";data->airline_name="SWISS";data->full_name="Swiss International Air Lines";data->country="Schweiz";data->country_code="CH";data->iata="LX";data->icao="SWR";data->callsign="SWISS";
    data->airline_description_de="Schweizer Fluggesellschaft mit Drehkreuzen in Zürich und Genf.";data->airline_wikipedia_de="https://de.wikipedia.org/wiki/Swiss";
    live.detail_catalog=data;live.airline_day={true,true,"2026-11-03",17,17,{{"A20N",{},{},8},{"BCS3",{},{},6},{"A333",{},{},3}}};
    DirectoryFiles files(output);
    auto image=[&](const char* name,unsigned width,unsigned height){const auto blob=files.read(name,8*1024*1024);LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=name;asset.bytes=blob.data.size();asset.hash=sha256(blob.data);if(blob.data.size()>=24){auto dimension=[&](unsigned at){unsigned value=0;for(unsigned i=0;i<4;++i)value=(value<<8)|static_cast<unsigned char>(blob.data[at+i]);return value;};asset.width=dimension(16);asset.height=dimension(20);}return decode_png(files,asset,width,height,{},true);};
    live.image=image("detail-livery.png",1200,400);live.detail_neutral=image("detail-neutral.png",680,220);live.detail_logo=image("detail-logo.png",500,130);live.detail_image_id=a.icao24;
    auto storage=std::make_shared<TrailStorage>();AircraftTrails trails(storage.get());
    for(unsigned i=0;i<30;++i){Aircraft p=a;p.seen_seconds=0;p.position_seen_seconds=0;p.observed_at=p.position_age_reference=10000+i*10000;p.barometric_altitude_ft=8000-int(i)*180;p.speed_kt=240-int(i);p.vertical_rate_fpm=i<15?900:-900;trails.observe(p,*p.observed_at);}
    live.trails=storage;
    auto map=std::make_shared<MapFrame>();
    map->viewport=*proximity_viewport(*settings.location,*a.position);auto map_image=allocate_image(840,528,true);CHECK(map_image);std::fill_n(map_image->pixels.get(),840*528,0x10272bffu);map->image=map_image;map->attribution="Map unavailable · test fixture";live.detail_map=map;
    DirectoryFiles source_files(output+"/fixture-detail-catalog");CatalogLibrary source_library(source_files);
    Aircraft source_aircraft;source_aircraft.type_icao="A320";const auto source_catalog=load_detail_catalog(source_library,source_aircraft);
    data->sources=source_catalog.sources;data->sources_de=source_catalog.sources_de;
    for(const auto kind:{ui::DetailKind::livery,ui::DetailKind::type,ui::DetailKind::airline,ui::DetailKind::history,ui::DetailKind::proximity,ui::DetailKind::identification,ui::DetailKind::squawks,ui::DetailKind::sources}){
        detail.open(kind,a,live,settings);view.detail=&detail;detail.source_text=settings.language=="de"?data->sources_de:data->sources;
        ui::render_plus(c,view,controls,nullptr);save(output+"/detail-"+std::to_string(unsigned(kind))+".ppm",c);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);
        if(kind==ui::DetailKind::proximity){const auto home=map->viewport.project(*settings.location);const int x=28+int(std::lround(home.first*780/map->viewport.width)),y=110+int(std::lround(home.second*564/map->viewport.height));CHECK(c.pixels[y*w+x]==ui::accent);}
    }
    detail.open(ui::DetailKind::history,a,live,settings);
    view.detail=&detail;
    for(unsigned tab=0;tab<3;++tab){
        detail.tab=tab;
        ui::render_plus(c,view,controls,nullptr);
        const auto metric_history=guard;
        ui::plus_detail_touch(detail,settings,Gesture::tap,1120,676);
        ui::render_plus(c,view,controls,nullptr);
        CHECK(guard==metric_history);
        if(tab==1)settings.speed_knots=true;else settings.imperial=true;
        ui::render_plus(c,view,controls,nullptr);
        CHECK(guard!=metric_history);
        settings.imperial=settings.speed_knots=false;
    }
    detail.open(ui::DetailKind::proximity,a,live,settings);view.detail=&detail;settings.imperial=false;
    ui::render_plus(c,view,controls,nullptr);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);
    const std::vector<std::uint16_t> metric(c.pixels,c.pixels+w*h);
    ui::plus_detail_touch(detail,settings,Gesture::tap,1100,665);ui::render_plus(c,view,controls,nullptr);
    CHECK(std::equal(metric.begin(),metric.end(),c.pixels));
    settings.imperial=true;ui::render_plus(c,view,controls,nullptr);
    CHECK(!std::equal(metric.begin(),metric.end(),c.pixels));settings.imperial=false;
    detail.open(ui::DetailKind::type,a,live,settings);ui::plus_detail_touch(detail,settings,Gesture::tap,800,550);CHECK(detail.kind==ui::DetailKind::qr);CHECK(!detail.back()&&detail.kind==ui::DetailKind::type);
    detail.open(ui::DetailKind::identification,a,live,settings);
    ui::plus_detail_touch(detail,settings,Gesture::tap,200,620);CHECK(detail.kind==ui::DetailKind::squawks);
    ui::render_plus(c,view,controls,nullptr);const auto first_codes=guard;
    ui::Gestures squawk_swipe;
    CHECK(!squawk_swipe.sample(ports::TouchSample{450,420,true,1000},1000,w,56));
    CHECK(!squawk_swipe.sample(ports::TouchSample{450,348,true,1100},1100,w,56));
    const auto swipe=squawk_swipe.sample(ports::TouchSample{450,348,false,1200},1200,w,56);
    CHECK(swipe&&swipe->gesture==Gesture::up);
    ui::plus_detail_touch(detail,settings,swipe->gesture,swipe->x,swipe->y);CHECK(detail.offset==1);
    ui::render_plus(c,view,controls,nullptr);const auto middle_codes=guard;CHECK(middle_codes!=first_codes);
    save(output+"/plus-squawk-next-page.ppm",c);
    ui::plus_detail_touch(detail,settings,Gesture::tap,835,640);CHECK(detail.offset==2);
    ui::render_plus(c,view,controls,nullptr);CHECK(guard!=middle_codes);
    ui::plus_detail_touch(detail,settings,Gesture::up,450,348);CHECK(detail.offset==2);
    ui::plus_detail_touch(detail,settings,Gesture::tap,123,640);CHECK(detail.offset==1);
    ui::plus_detail_touch(detail,settings,Gesture::down,450,420);CHECK(detail.offset==0);
    ui::render_plus(c,view,controls,nullptr);CHECK(guard==first_codes);
    CHECK(!detail.back()&&detail.kind==ui::DetailKind::identification);CHECK(detail.back()&&!detail.active());
    for(unsigned i=0;i<3;++i){detail.open(ui::DetailKind::history,a,live,settings,i);view.detail=&detail;ui::render_plus(c,view,controls,nullptr);save(output+"/detail-history-"+std::to_string(i)+".ppm",c);}
    for(unsigned n:{8u,80u,300u,700u}){c.clear(ui::background);const auto url="https://en.wikipedia.org/wiki/"+std::string(n,'A');ui::render_detail_qr(c,url,28,28,208);ui::render_detail_qr(c,url,384,110,512);save(output+"/detail-qr-"+std::to_string(n)+".ppm",c);}
    c.clear(ui::background);ui::render_detail_qr(c,"https://example.com/wiki/a",28,28,208);CHECK(c.pixels[100*w+100]==ui::background);
    // Empty catalogs, missing measurements, negative values and long names remain bounded.
    detail.open(ui::DetailKind::type,a,live,settings);detail.catalog.reset();view.detail=&detail;ui::render_plus(c,view,controls,nullptr);save(output+"/detail-type-empty.ppm",c);
    data->model=std::string(150,'W');data->description_de=std::string(1800,'W');detail.catalog=data;detail.offset=100000;ui::render_plus(c,view,controls,nullptr);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);
    auto line_storage=std::make_shared<TrailStorage>();auto& track=line_storage->aircraft[0];track.key=0xabc+1;track.measurement_count=2;live.trails=line_storage;
    for(unsigned chart=0;chart<3;++chart){
        track.measurements[0]={250000,1000,200,-500,13};track.measurements[1]={285000,1000,200,-500,13};
        detail.open(ui::DetailKind::history,a,live,settings,chart);view.detail=&detail;
        auto has_line=[&]{ui::render_plus(c,view,controls,nullptr);const auto middle=(track.measurement(0).at+track.measurement(1).at)/2;const int x=1212-int((view.now-middle)*1100/300000);for(int y=382;y<=574;++y)if(c.pixels[y*w+x]==ui::accent)return true;return false;};
        CHECK(has_line()); // A normal 30-second poll plus response latency still connects.
        track.measurements[1].flags|=32;CHECK(!has_line());
        track.measurements[1].flags=13;track.measurements[0].at=180000;CHECK(!has_line());
        if(chart!=1){track.measurements[0].at=250000;track.measurements[1].flags=13|(chart==0?2:16);CHECK(!has_line());}
    }
    // Both watchlist identities can be toggled independently, including removal.
    CHECK(ui::detail_toggle_watchlist(settings,a,true));CHECK(!ui::detail_watchlisted(settings,a,true));CHECK(ui::detail_watchlisted(settings,a,false));
    CHECK(ui::detail_toggle_watchlist(settings,a,true));CHECK(ui::detail_watchlisted(settings,a,true));
    CHECK(ui::plus_detail_hit(view,110,430,tab)==ui::DetailKind::none);
    // Expanded description preserves its parent and has its own scroll state.
    const std::string type_paragraph="Der Airbus A320neo ist eine Weiterentwicklung der A320-Familie. Moderne Triebwerke und Sharklets prägen das für Kurz- und Mittelstrecken eingesetzte Verkehrsflugzeug.";
    data->description_de=type_paragraph+"\n\n"+type_paragraph+"\n\n"+type_paragraph;
    detail.open(ui::DetailKind::type,a,live,settings);
    ui::plus_detail_touch(detail,settings,Gesture::tap,600,580);CHECK(detail.kind==ui::DetailKind::description&&detail.source_text==data->description_de);
    ui::render_plus(c,view,controls,nullptr);save(output+"/plus-type-description.ppm",c);
    CHECK(!detail.back()&&detail.kind==ui::DetailKind::type);
    settings.language="en";settings.display_theme="light";
    detail.open(ui::DetailKind::airline,a,live,settings);
    ui::plus_detail_touch(detail,settings,Gesture::tap,600,580);CHECK(detail.kind==ui::DetailKind::airline);
    data->airline_description_en="Swiss International Air Lines AG, stylised as SWISS, is the flag carrier of Switzerland and a subsidiary of the Lufthansa Group, as well as a Star Alliance member. It operates scheduled services in Europe and to North America, South America, Africa and Asia. Zurich Airport serves as its main hub, and Geneva Airport as its secondary hub.\n\nThe company maintains its registered office and operational headquarters in Kloten, near Zurich Airport.";
    ui::render_plus(c,view,controls,nullptr);save(output+"/plus-airline-read-more.ppm",c);
    ui::plus_detail_touch(detail,settings,Gesture::tap,500,580);CHECK(detail.kind==ui::DetailKind::airline);
    ui::plus_detail_touch(detail,settings,Gesture::tap,600,580);CHECK(detail.kind==ui::DetailKind::description);
    ui::render_plus(c,view,controls,nullptr);save(output+"/plus-airline-description.ppm",c);
    detail.source_text.clear();
    for(unsigned i=1;i<=34;++i)detail.source_text+="Paragraph "+std::to_string(i)+"\n";
    ui::render_plus(c,view,controls,nullptr);const auto first_page=guard;
    ui::plus_detail_touch(detail,settings,Gesture::up,600,450);CHECK(detail.offset==1);
    ui::render_plus(c,view,controls,nullptr);CHECK(guard!=first_page);
    ui::plus_detail_touch(detail,settings,Gesture::left,600,450);CHECK(detail.offset==2);
    ui::plus_detail_touch(detail,settings,Gesture::up,600,450);CHECK(detail.offset==2);
    ui::plus_detail_touch(detail,settings,Gesture::down,600,450);CHECK(detail.offset==1);
    ui::plus_detail_touch(detail,settings,Gesture::down,600,450);CHECK(detail.offset==0);
    ui::plus_detail_touch(detail,settings,Gesture::down,600,450);CHECK(detail.offset==0);
    ui::render_plus(c,view,controls,nullptr);CHECK(guard==first_page);
    ui::plus_detail_touch(detail,settings,Gesture::tap,44,44);CHECK(detail.kind==ui::DetailKind::airline&&detail.offset==0);
    settings.language="de";settings.display_theme="dark";
    // History is laid out in logical coordinates, then fitted to the requested
    // 1024 x 800 reference frame without distorting the screen or losing cards.
    std::vector<std::uint16_t> reference(1024*800,ui::background);ui::Canvas ref(reference.data(),1024,800);ref.clear(ui::background);
    detail.open(ui::DetailKind::history,a,live,settings);view.detail=&detail;ui::render_plus(c,view,controls,nullptr);
    for(int y=0;y<576;++y)for(int x=0;x<1024;++x)reference[(y+112)*1024+x]=c.pixels[(y*720/576)*1280+x*1280/1024];save(output+"/detail-history-reference-1024x800.ppm",ref);
    view.detail=nullptr;
    nav.page=2;
    settings.timeline_period="last24";
    auto timeline=std::make_shared<TrafficHistorySnapshot>();
    timeline->available=true;
    timeline->requested_period="last24";
    timeline->period="Last 24 Hours";
    timeline->mode="aircraft";
    timeline->aircraft=3;
    timeline->hours.push_back({0,"12:00",3,1,1,10,true});
    live.history=timeline;
    controls.browser.open(ui::StatisticsScreen::timeline,live);
    ui::render_plus(c,view,controls,nullptr);
    CHECK(c.pixels[420*w+110]==c.color(ui::muted));
    settings.timeline_period="today";
    ui::render_plus(c,view,controls,nullptr);
    CHECK(c.pixels[420*w+110]!=c.color(ui::muted));
}
