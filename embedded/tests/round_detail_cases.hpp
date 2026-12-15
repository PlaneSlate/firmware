#pragma once
#include "planeslate/round_details.hpp"
#include <map>
struct RoundMemoryFiles:Files {
    std::map<std::string,std::string> values;
    Blob read(const std::string& p,std::size_t n)override{auto i=values.find(p);return i==values.end()?Blob{}:i->second.size()>n?Blob{ReadStatus::error,{}}:Blob{ReadStatus::ok,i->second};}
    std::unique_ptr<Reader> open(const std::string&)override{return {};}
    bool write_sync(const std::string& p,const std::string& data)override{values[p]=data;return true;}
    bool remove(const std::string& p)override{values.erase(p);return true;}
    bool list(std::vector<std::string>& out)override{for(const auto& p:values)out.push_back(p.first);return true;}
};
void round_detail_cases(const std::string& output){
    Settings settings;settings.language="de";settings.location=Position{47.45,8.55};settings.location_name="Zürich";settings.timezone_name="Europe/Zurich";
    RoundMemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);settings.temperature_fahrenheit=true;CHECK(store.save(settings));Settings loaded;CHECK(store.load(loaded)==ReadStatus::ok&&loaded.temperature_fahrenheit);settings.temperature_fahrenheit=false;CHECK(store.save(settings));CHECK(store.load(loaded)==ReadStatus::ok&&!loaded.temperature_fahrenheit);
    std::string legacy;CHECK(encode_settings(settings,legacy));JsonDocument old;CHECK(!deserializeJson(old,legacy));old.remove("temperature_fahrenheit");old["imperial"]=true;std::string old_json;serializeJson(old,old_json);Settings migrated;CHECK(decode_settings(old_json,migrated)&&migrated.temperature_fahrenheit);old["temperature_fahrenheit"]=false;old_json.clear();serializeJson(old,old_json);CHECK(decode_settings(old_json,migrated)&&!migrated.temperature_fahrenheit&&migrated.imperial);
    Navigation nav;LiveSnapshot live;live.provider_name="ADSB.lol";live.selected_contact=live.traffic.last_success=300000;live.traffic.last_attempt_ok=true;live.today_available=true;live.today.day="2026-11-03";live.today.unique_aircraft=182;live.today.unique_airlines=23;live.today.unique_types=28;
    Aircraft a;a.icao24="000abc";a.callsign="SWR257";a.registration="HB-JDI";a.type_icao="A20N";a.airline_icao="SWR";a.position=Position{47.405,8.414};a.altitude_ft=a.barometric_altitude_ft=2725;a.speed_kt=240;a.vertical_rate_fpm=-960;a.squawk=3055;a.observed_at=a.position_age_reference=300000;a.seen_seconds=5;a.position_seen_seconds=6;
    auto identity=std::make_shared<CatalogIdentity>();identity->airline_id="SWR";identity->airline_icao="SWR";identity->airline_name="SWISS";identity->aircraft_name="Airbus A320neo";a.catalog=identity;live.selected_aircraft=PositionedAircraft{a,11.4,244};live.selected_icao24=a.icao24;
    for(unsigned i=0;i<12;++i){auto p=*live.selected_aircraft;p.aircraft.icao24="abcde"+std::string(1,"0123456789ab"[i]);p.aircraft.callsign="SWR"+std::to_string(i);p.distance=1+i;live.traffic.population.push_back(p);}live.now=now_statistics(live.traffic.population);
    auto data=std::make_shared<DetailCatalog>();data->key="A20N:SWR";data->status="ok";data->manufacturer="Airbus";data->model="A320neo";data->length_m=37.57;data->span_m=35.8;data->height_m=11.76;data->typical_seats="150–180";data->range_km=6400;data->mtow_kg=79000;data->airline_name="SWISS";data->airline_id="SWR";data->full_name="Swiss International Air Lines";data->country="Schweiz";data->iata="LX";data->icao="SWR";data->callsign="SWISS";data->sources="Testquelle\nNur synthetische Prüfdaten";data->description_de="Weiterentwicklung der A320-Familie mit neuen Triebwerken und Sharklets.";live.detail_catalog=data;live.detail_image_id=a.icao24;live.airline_day={true,true,"2026-11-03",24,17,{}};
    auto storage=std::make_shared<TrailStorage>();AircraftTrails trails(storage.get());for(unsigned i=0;i<24;++i){auto p=a;p.seen_seconds=0;p.observed_at=p.position_age_reference=70000+i*10000;p.barometric_altitude_ft=7000-int(i)*185;trails.observe(p,*p.observed_at);}live.trails=storage;
    Route route;route.origin="LSZH";route.origin_iata="ZRH";route.origin_name="Zürich";route.destination="CYUL";route.destination_iata="YUL";route.destination_name="Montréal";route.origin_position=*settings.location;route.destination_position={45.47,-73.74};live.selected_route=route;live.route_overview.aircraft=a;live.route_overview.route=route;live.route_overview.contact=300000;live.route_overview.metrics=route_metrics(route,*a.position);
    auto weather=std::make_shared<WeatherSnapshot>();weather->available=true;weather->location=*settings.location;weather->temperature=12;weather->feels_like=10;weather->code=2;weather->day=true;weather->day_valid=true;weather->wind_kmh=14;weather->gust_kmh=26;weather->wind_direction=225;weather->minimum=8;weather->maximum=13;weather->timezone=settings.timezone_name;weather->updated=weather->valid_at=1793710800;weather->sunset=weather->updated+12000;for(unsigned i=0;i<24;++i){WeatherHour h;h.at=weather->updated+i*3600;h.temperature=12-i*.25;h.precipitation=60;weather->hours.push_back(h);}live.weather=weather;
    auto history=std::make_shared<TrafficHistorySnapshot>();history->available=true;history->mode="aircraft";history->period=live.today.day;history->aircraft=182;history->airlines=23;history->types=28;history->peak=12;for(unsigned i=0;i<24;++i){HistoryColumn h;h.label=(i<10?"0":"")+std::to_string(i)+":00";h.aircraft=i<8?0:12+i;h.airlines=i;h.types=i;h.measured_minutes=i>=8&&i!=11?60:0;history->hours.push_back(h);}live.history=history;
    {ui::PlusDetailState detail;detail.open(ui::DetailKind::route,a,live,settings);auto old=live.route_overview;old.contact=1;old.aircraft.position_age_reference=1;old.metrics.reset();auto values=ui::round_route_values(old,detail,304000);CHECK(values.total_km&&*values.total_km>5000&&values.estimate);values=ui::round_route_values(old,detail,370000);CHECK(values.total_km&&!values.estimate);detail.aircraft.position.reset();values=ui::round_route_values(old,detail,304000);CHECK(values.total_km&&!values.estimate);old.route->destination_position={NAN,0};CHECK(!ui::round_route_values(old,detail,304000).total_km);}
    for(unsigned n:{360u,800u}){
        std::vector<std::uint16_t> pixels(n*n+2,0xbeef);ui::Canvas canvas(pixels.data()+1,n);ui::View view{settings,nav,live,304000,false,{}};view.utc=weather->updated;view.setup_connected=true;ui::RoundDetails state;state.display_size=n;view.round_details=&state;
        auto map=std::make_shared<MapFrame>();map->viewport=*round_proximity_viewport(*settings.location,*a.position,n);auto image=allocate_image(n,n);CHECK(image);std::fill_n(image->pixels.get(),n*n,0x10272bff);map->image=image;map->attribution="© OpenStreetMap contributors · Testfixture";map->expected=map->loaded=1;live.detail_map=map;auto route_map=std::make_shared<MapFrame>(*map);route_map->viewport=*route_viewport(route,n,n,true);live.route_overview.map=route_map;
        state.aircraft.open(ui::DetailKind::type,a,live,settings);
        ui::render(canvas,view);
        const auto metric_type=pixels;
        settings.imperial=true;
        ui::render(canvas,view);
        CHECK(pixels!=metric_type);
        settings.imperial=false;
        state.aircraft.open(ui::DetailKind::history,a,live,settings);
        for(unsigned tab=0;tab<3;++tab){
            state.aircraft.tab=tab;
            ui::render(canvas,view);
            const auto metric_history=pixels;
            state.touch(settings,nav,live,304000,Gesture::tap,int(n*.5),int(n*.9),n);
            ui::render(canvas,view);
            CHECK(pixels==metric_history);
            if(tab==1)settings.speed_knots=true;else settings.imperial=true;
            ui::render(canvas,view);
            CHECK(pixels!=metric_history);
            settings.imperial=settings.speed_knots=false;
        }
        for(auto kind:{ui::DetailKind::livery,ui::DetailKind::type,ui::DetailKind::airline,ui::DetailKind::history,ui::DetailKind::proximity,ui::DetailKind::identification,ui::DetailKind::route}){state.aircraft.open(kind,a,live,settings);ui::render(canvas,view);CHECK(pixels.front()==0xbeef&&pixels.back()==0xbeef);save(output+"/round-"+std::to_string(n)+"-aircraft-"+std::to_string(unsigned(kind))+".ppm",canvas);}
        if(n==800){
            live.radar_map=map;
            auto saved_detail=live.detail_map;
            live.detail_map.reset();
            CHECK(ui::mini_proximity_map(view,state.aircraft)==map.get());
            auto partial=std::make_shared<MapFrame>(*map);
            partial->expected=2;
            live.detail_map=partial;
            CHECK(ui::mini_proximity_map(view,state.aircraft)==map.get());
            live.detail_map.reset();
            auto outside=state.aircraft;
            outside.aircraft.position=Position{0,0};
            CHECK(!ui::mini_proximity_map(view,outside));
            live.detail_map=std::move(saved_detail);
            live.radar_map.reset();
            {
                std::vector<std::uint16_t> map_pixels(n*n);
                ui::Canvas map_only(map_pixels.data(),n);
                map_only.set_theme(settings);
                map_only.clear(ui::background);
                ui::draw_round_map_backdrop(map_only,settings,route_map.get(),true);
                const auto clear_map=map_pixels[300*n+100];
                CHECK(clear_map!=map_only.color(ui::background));
                CHECK(canvas.pixels[300*n+100]==clear_map);
                for(const auto offset:{97*n+315,700*n+235}){
                    CHECK(canvas.pixels[offset]!=map_pixels[offset]);
                    CHECK(canvas.pixels[offset]!=canvas.color(ui::background));
                }
            }
            {
                auto preview_live=live;
                preview_live.route_overview={};
                const Route eastbound{"AAAA","BBBB",{0,-30},{0,30},{},{},"London Heathrow","Frankfurt"};
                preview_live.selected_route=eastbound;
                auto preview_aircraft=a;
                preview_aircraft.position=Position{0,0};
                preview_live.selected_aircraft->aircraft=preview_aircraft;
                ui::RoundDetails preview;
                preview.display_size=n;
                preview.aircraft.open(ui::DetailKind::route,preview_aircraft,preview_live,settings);
                ui::View preview_view{settings,nav,preview_live,304000,false,{}};
                preview_view.round_details=&preview;
                ui::render(canvas,preview_view);
                const auto viewport=route_viewport(eastbound,n,n,true);
                CHECK(viewport);
                for(const auto airport:{eastbound.origin_position,eastbound.destination_position}){
                    const auto point=viewport->project(airport);
                    const int x=std::lround(point.first),y=std::lround(point.second);
                    unsigned label_pixels=0;
                    for(int row=y-145;row<y-16;++row)for(int col=x-115;col<x+115;++col)
                        if(canvas.pixels[row*n+col]==canvas.color(ui::white))++label_pixels;
                    CHECK(label_pixels>100);
                }
                const int y=std::lround(viewport->project({0,0}).second);
                const auto ink=[&](int x,int row){return canvas.pixels[row*n+x]!=canvas.color(ui::background);};
                for(int x=230;x<350;++x)CHECK(ink(x,y)&&ink(x,y+1));
                unsigned dash_pixels=0;
                for(int x=450;x<570;++x)if(ink(x,y))++dash_pixels;
                CHECK(dash_pixels>20&&dash_pixels<110);
                preview_view.now=370000;
                ui::render(canvas,preview_view);
                for(int x=230;x<350;++x)CHECK(ink(x,y)&&ink(x,y+1));
                unsigned stale_dashes=0;
                for(int x=450;x<570;++x)if(ink(x,y))++stale_dashes;
                CHECK(stale_dashes==dash_pixels);
                preview_live.selected_icao24="123456";
                ui::render(canvas,preview_view);
                CHECK(!ink(240,y)&&!ink(460,y));
            }
            {
                auto airport_settings=settings;
                airport_settings.display_theme="light";
                airport_settings.clock_style="analog";
                airport_settings.weather_sun=true;
                Navigation airport_nav;
                airport_nav.change_mode(Mode::airport,304000);
                Airport airport;
                airport.name="Test Airport";
                airport.position=weather->location;
                ui::View airport_view{airport_settings,airport_nav,live,304000,false,{}};
                airport_view.airport_details=airport_view.weather_airport=&airport;
                airport_view.setup_connected=true;
                airport_view.utc=weather->updated;

                airport_nav.page=3;
                std::tm clock{};
                clock.tm_year=126;clock.tm_mon=10;clock.tm_mday=9;clock.tm_hour=23;clock.tm_min=20;
                airport_view.clock_time=clock;
                ui::render(canvas,airport_view);
                CHECK(canvas.pixels[720*n+436]==canvas.color(ui::accent));
                CHECK(canvas.pixels[746*n+436]!=canvas.color(ui::accent));
                CHECK(canvas.pixels[760*n+436]!=canvas.color(ui::accent));
                save(output+"/mini-airport-clock-footer.ppm",canvas);

                airport_nav.page=4;
                ui::render(canvas,airport_view);
                const auto with_sun=pixels;
                CHECK(canvas.pixels[746*n+412]==canvas.color(ui::accent));
                save(output+"/mini-airport-weather-footer.ppm",canvas);
                airport_settings.weather_sun=false;
                ui::render(canvas,airport_view);
                CHECK(with_sun!=pixels);
                CHECK(std::equal(pixels.begin()+1+710*n,pixels.end(),with_sun.begin()+1+710*n));
            }
            auto prose=std::make_shared<DetailCatalog>(*data);
            prose->airline_description_de.clear();prose->description_de.clear();
            for(unsigned i=0;i<18;++i){prose->airline_description_de+="Abschnitt "+std::to_string(i+1)+": Eine längere Beschreibung mit Zürich, Größe und vollständigen Informationen. ";prose->description_de+="Abschnitt "+std::to_string(i+1)+": Flugzeugtyp mit längerer Beschreibung, Triebwerken und technischen Einzelheiten. ";}
            for(auto kind:{ui::DetailKind::airline,ui::DetailKind::type}){
                state.aircraft.open(kind,a,live,settings);state.aircraft.catalog=prose;
                std::string saved_settings;CHECK(encode_settings(settings,saved_settings));
                CHECK(state.touch(settings,nav,live,304000,Gesture::tap,400,kind==ui::DetailKind::airline?615:650,n));
                CHECK(state.description_open&&state.description_offset==0&&state.aircraft.kind==kind);
                CHECK(!state.description_lines.empty()&&state.description_lines.front().rfind("Abschnitt 1:",0)==0);
                std::string after_open;CHECK(encode_settings(settings,after_open));CHECK(after_open==saved_settings);
                ui::render(canvas,view);auto first=pixels;
                save(output+(kind==ui::DetailKind::airline?"/mini-airline-description.ppm":"/mini-type-description.ppm"),canvas);
                state.touch(settings,nav,live,304000,Gesture::up,400,400,n);CHECK(state.description_offset==4);
                ui::render(canvas,view);CHECK(pixels!=first);
                state.touch(settings,nav,live,304000,Gesture::down,400,400,n);CHECK(state.description_offset==0);
                ui::render(canvas,view);CHECK(pixels==first);
                for(unsigned i=0;i<200;++i)state.touch(settings,nav,live,304000,Gesture::up,400,400,n);
                const auto bottom=state.description_offset;CHECK(bottom>4&&bottom<200);
                CHECK(state.description_lines.back().find("Informationen.")!=std::string::npos||state.description_lines.back().find("Einzelheiten.")!=std::string::npos);
                state.touch(settings,nav,live,304000,Gesture::up,400,400,n);CHECK(state.description_offset==bottom);
                ui::render(canvas,view);save(output+(kind==ui::DetailKind::airline?"/mini-airline-description-bottom.ppm":"/mini-type-description-bottom.ppm"),canvas);
                state.touch(settings,nav,live,304000,Gesture::down,400,400,n);CHECK(state.description_offset==bottom-4);
                state.touch(settings,nav,live,304000,Gesture::tap,176,80,n);CHECK(!state.description_open&&state.aircraft.kind==kind);
                state.touch(settings,nav,live,304000,Gesture::tap,400,kind==ui::DetailKind::airline?615:650,n);CHECK(state.description_open&&state.description_offset==0);
                state.touch(settings,nav,live,304000,Gesture::tap,520,700,n);CHECK(state.description_offset==4);
                state.touch(settings,nav,live,304000,Gesture::tap,280,700,n);CHECK(state.description_offset==0);
                state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(!state.description_open&&state.aircraft.kind==kind);
                CHECK(pixels.front()==0xbeef&&pixels.back()==0xbeef);
            }
            // Fall back to the available language; absent descriptions have no dead link.
            auto fallback=std::make_shared<DetailCatalog>(*data);fallback->airline_description_en="Available English description.";
            state.aircraft.open(ui::DetailKind::airline,a,live,settings);state.aircraft.catalog=fallback;
            state.touch(settings,nav,live,304000,Gesture::tap,400,615,n);CHECK(state.description_open);
            state.touch(settings,nav,live,304000,Gesture::right,0,0,n);fallback->airline_description_en.clear();
            state.touch(settings,nav,live,304000,Gesture::tap,400,615,n);CHECK(!state.description_open);
            auto airline=std::make_shared<CatalogIdentity>(*a.catalog);
            airline->airline_name="LOT Polish Airlines";
            auto lot=a;lot.catalog=airline;
            state.aircraft.open(ui::DetailKind::airline,lot,live,settings);
            state.aircraft.aircraft.catalog=airline;
            auto lot_details=std::make_shared<DetailCatalog>(*data);
            lot_details->full_name="Polskie Linie Lotnicze LOT";lot_details->country="Poland";lot_details->iata="LO";lot_details->icao="LOT";
            state.aircraft.catalog=lot_details;
            ui::render(canvas,view);save(output+"/mini-airline-long-name.ppm",canvas);
            nav.page=2;state={};CHECK(ui::round_statistics_hit(state,nav,live,n,400,625));
            CHECK(state.statistics==ui::RoundStatistics::timeline&&state.timeline_visible());
            state.touch(settings,nav,live,304000,Gesture::tap,400,260,n);
            CHECK(state.browser.tab==1&&state.history_mode=="airlines");
            ui::render(canvas,view);
            CHECK(canvas.pixels[500*n+425]==ui::grid); // The shared history still draws its gaps.
            state.touch(settings,nav,live,304000,Gesture::tap,225,260,n);
            CHECK(state.browser.tab==0&&state.history_mode=="aircraft"&&state.period=="today");
            ui::render(canvas,view);
            CHECK(canvas.pixels[500*n+425]==ui::grid&&pixels.front()==0xbeef&&pixels.back()==0xbeef);
            state.touch(settings,nav,live,304000,Gesture::tap,600,260,n);
            CHECK(state.browser.tab==2&&state.history_mode=="types");
            state.touch(settings,nav,live,304000,Gesture::tap,400,150,n);CHECK(state.period=="yesterday");
            state.open_statistics(ui::RoundStatistics::timeline,live);
            ui::render(canvas,view);save(output+"/mini-traffic-timeline.ppm",canvas);
            auto future=std::make_shared<TrafficHistorySnapshot>(*history);
            for(unsigned i=0;i<future->hours.size();++i){future->hours[i].utc=view.utc+(int(i)-10)*3600;future->hours[i].measured_minutes=i<10?60:0;}
            future->hours[8].measured_minutes=0;live.history=future;ui::render(canvas,view);
            CHECK(canvas.pixels[500*n+610]==ui::background); // Future hour: zero, no grey bar.
            CHECK(canvas.pixels[500*n+360]==ui::grid); // Past unobserved hour remains a gap.
            save(output+"/mini-traffic-timeline-future-zero.ppm",canvas);live.history=history;
            state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(!state.active());
            CHECK(ui::round_statistics_hit(state,nav,live,n,240,670));CHECK(state.statistics==ui::RoundStatistics::timeline);
            // Each visible Mini metric opens its matching list and sorting.
            struct MiniStatHit {int x,y;ui::RoundStatistics screen;unsigned tab;};
            const MiniStatHit hits[]={{400,230,ui::RoundStatistics::nearby,0},
                {260,420,ui::RoundStatistics::mix,0},{540,420,ui::RoundStatistics::nearby,0},
                {260,530,ui::RoundStatistics::nearby,1},{540,530,ui::RoundStatistics::nearby,2},
                {400,625,ui::RoundStatistics::timeline,0},{240,670,ui::RoundStatistics::timeline,0},
                {400,670,ui::RoundStatistics::daily,0},{560,670,ui::RoundStatistics::daily,1}};
            for(const auto& hit:hits){state={};CHECK(ui::round_statistics_hit(state,nav,live,n,hit.x,hit.y));
                CHECK(state.statistics==hit.screen);
                if(hit.screen==ui::RoundStatistics::nearby)CHECK(unsigned(state.browser.sort)==hit.tab);
                else CHECK(state.browser.tab==hit.tab);
            }
            for(int y:{80,350,482,590,600,646,720}){state={};CHECK(!ui::round_statistics_hit(state,nav,live,n,400,y));}
            state={};nav.page=0;
            settings.display_theme="light";settings.language="en";
            state.open_statistics(ui::RoundStatistics::mix,live);
            state.browser.rows.clear();
            const char* codes[]={"SWR","OAW","TUI","EJU"};
            const char* names[]={"SWISS","Helvetic Airways","Tui fly Deutschland","easyJet Europe"};
            const unsigned counts[]={6,5,2,2};
            const auto aircraft_count=live.now.aircraft_count;
            live.now.aircraft_count=20;
            for(unsigned i=0;i<4;++i){
                StatisticsRow row;row.key=row.code=codes[i];row.name=names[i];row.count=counts[i];
                state.browser.rows.push_back(std::move(row));
            }
            ui::render(canvas,view);
            const auto without_logos=pixels;
            DirectoryFiles preview_files(output);
            for(const auto* code:codes){
                StatisticsAsset preview;preview.key=code;preview.fingerprint="2:0:"+preview.key;
                const auto path="mini-traffic-logo-"+preview.key+".png";
                const auto png=preview_files.read(path,16384);
                if(png.status==ReadStatus::ok){
                    LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=path;asset.hash=sha256(png.data);
                    asset.bytes=unsigned(png.data.size());asset.width=150;asset.height=34;
                    preview.image=decode_png(preview_files,asset,150,34,{},true);
                    CHECK(preview.image);
                }else{
                    auto sample=allocate_image(80,24);CHECK(sample);
                    std::fill_n(sample->pixels.get(),80*24,0x5588bbff);
                    preview.image=std::move(sample);
                }
                live.statistics_assets.push_back(std::move(preview));
            }
            ui::render(canvas,view);
            CHECK(pixels!=without_logos);
            for(unsigned row=0;row<4;++row){
                const auto top=(296+88*row)*n;
                CHECK(std::equal(pixels.begin()+top,pixels.begin()+top+37*n,without_logos.begin()+top));
            }
            save(output+"/mini-traffic-mix-airlines.ppm",canvas);
            settings.statistics_logos_enabled=false;
            ui::render(canvas,view);
            CHECK(pixels==without_logos);
            settings.statistics_logos_enabled=true;
            live.statistics_assets.clear();live.now.aircraft_count=aircraft_count;
            settings.display_theme="dark";settings.language="de";state={};
        }
        if(n==360){
            state={};nav.page=2;nav.statistics=StatsPage::today;
            CHECK(ui::round_statistics_hit(state,nav,live,n,180,130));
            CHECK(state.statistics==ui::RoundStatistics::timeline&&state.timeline_visible());
            CHECK(state.period=="today"&&state.history_mode=="aircraft");
            ui::render(canvas,view);save(output+"/micro-traffic-timeline.ppm",canvas);
            state.touch(settings,nav,live,304000,Gesture::tap,180,100,n);CHECK(state.history_mode=="airlines");
            state.touch(settings,nav,live,304000,Gesture::tap,270,100,n);CHECK(state.history_mode=="types");
            state.touch(settings,nav,live,304000,Gesture::tap,180,65,n);CHECK(state.period=="yesterday");
            state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(!state.active()&&nav.statistics==StatsPage::today);
            nav.statistics=StatsPage::now;CHECK(ui::round_statistics_hit(state,nav,live,n,180,130));CHECK(state.statistics==ui::RoundStatistics::nearby);
            state={};nav.page=0;
        }
        unsigned hit_tab=99;for(int y:n==800?std::vector<int>{150,205,240}:std::vector<int>{80,110,135})CHECK(ui::round_aircraft_hit(view,n,n/2,y,hit_tab)==ui::DetailKind::airline);
        state.aircraft.open(ui::DetailKind::airline,a,live,settings);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.7),int(n*.2),n);CHECK(state.aircraft.kind==ui::DetailKind::type&&state.aircraft.aircraft.icao24==a.icao24);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.5),int(n*.92),n);CHECK(state.aircraft.kind==ui::DetailKind::sources);state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(state.aircraft.kind==ui::DetailKind::type);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.3),int(n*.2),n);CHECK(state.aircraft.kind==ui::DetailKind::airline);
        state.aircraft.open(ui::DetailKind::livery,a,live,settings);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.5),int(n*.91),n);CHECK(state.aircraft.kind==ui::DetailKind::identification);if(n==800)CHECK(ui::round_aircraft_hit(view,n,545,680,hit_tab)==ui::DetailKind::identification);
        state.aircraft.open(ui::DetailKind::history,a,live,settings);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.75),int(n*.23),n);CHECK(state.aircraft.tab==2);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.5),int(n*.9),n);CHECK(state.aircraft.active()&&state.aircraft.tab==2);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.2),int(n*.1),n);CHECK(!state.aircraft.active());
        for(auto screen:{ui::RoundStatistics::nearby,ui::RoundStatistics::mix,ui::RoundStatistics::daily,ui::RoundStatistics::overview,ui::RoundStatistics::timeline,ui::RoundStatistics::coverage}){state.open_statistics(screen,live);ui::render(canvas,view);CHECK(pixels.front()==0xbeef&&pixels.back()==0xbeef);save(output+"/round-"+std::to_string(n)+"-statistics-"+std::to_string(unsigned(screen))+".ppm",canvas);}
        nav.page=2;CHECK(!ui::round_statistics_hit(state,nav,live,n,n/2,n==800?715:290));nav.page=0;state.open_statistics(ui::RoundStatistics::overview,live);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.34),int(n*.68),n);CHECK(state.statistics==ui::RoundStatistics::timeline);state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(state.statistics==ui::RoundStatistics::overview);state.touch(settings,nav,live,304000,Gesture::tap,int(n*.66),int(n*.68),n);CHECK(state.statistics==ui::RoundStatistics::coverage);state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(state.statistics==ui::RoundStatistics::overview);
        state.open_statistics(ui::RoundStatistics::nearby,live);for(unsigned i=0;i<20;++i){state.touch(settings,nav,live,304000,Gesture::up,0,0,n);state.refresh(live);}CHECK(state.browser.offset()==12-(n==800?4:3));CHECK(state.request().rows.back().key==state.browser.rows.back().key);
        state.touch(settings,nav,live,304000,Gesture::tap,int(n*.4),int(n*.4),n);CHECK(state.aircraft.active()&&state.aircraft_overview);
        ui::render(canvas,view);
        CHECK(pixels.front()==0xbeef&&pixels.back()==0xbeef);
        state.touch(settings,nav,live,304000,Gesture::right,0,0,n);CHECK(!state.aircraft.active()&&state.statistics==ui::RoundStatistics::nearby);
        state={};nav.page=4;view.round_details=&state;settings.temperature_fahrenheit=false;ui::render(canvas,view);auto celsius=pixels;save(output+"/round-"+std::to_string(n)+"-weather-celsius.ppm",canvas);CHECK(!state.touch(settings,nav,live,304000,Gesture::tap,int(n*.64),int(n*.3),n));CHECK(!settings.temperature_fahrenheit);settings.temperature_fahrenheit=true;ui::render(canvas,view);CHECK(pixels!=celsius);save(output+"/round-"+std::to_string(n)+"-weather-fahrenheit.ppm",canvas);CHECK(pixels.front()==0xbeef&&pixels.back()==0xbeef);settings.temperature_fahrenheit=false;nav.page=0;
        if(n==800){
            settings.screen_enabled={true,true,true};
            settings.clock_enabled=settings.weather_enabled=settings.weather_rotate=true;
            settings.sky_enabled=settings.sky_rotate=true;
            nav.page=1;
            map->attribution="© OpenStreetMap contributors, © CARTO";
            live.radar_map=map;
            ui::render(canvas,view);
            CHECK(canvas.pixels[746*n+340]==canvas.color(ui::grid));
            CHECK(canvas.pixels[746*n+364]==canvas.color(ui::accent));
            CHECK(canvas.pixels[746*n+460]==canvas.color(ui::grid));
            CHECK(canvas.pixels[746*n+473]==canvas.color(ui::background));
            CHECK(canvas.pixels[736*n+473]!=canvas.color(ui::background));
            CHECK(canvas.pixels[763*n+400]==canvas.color(ui::background));
            CHECK(canvas.pixels[785*n+400]!=canvas.color(ui::background));
        }
        auto crossing=round_proximity_viewport({10,179.9},{10,-179.9},n);CHECK(crossing&&crossing->width==n&&crossing->height==n);for(auto p:{Position{10,179.9},Position{10,-179.9}}){auto xy=crossing->project(p);CHECK(std::hypot(xy.first-n/2.,xy.second-n/2.)<n*.46);}
    }
}
