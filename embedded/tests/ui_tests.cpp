#include "planeslate/device_settings.hpp"
#include "planeslate/setup.hpp"
#include "planeslate/ui.hpp"
#include <ArduinoJson.h>
#include "planeslate/display_frame.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/sd_transfer.hpp"
#include "planeslate/radar_symbol.hpp"
#include "special_example.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <cmath>
#include <limits>
#include <chrono>
#include <algorithm>
using namespace planeslate;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"Failed line "<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
void save(const std::string& path,const ui::Canvas& c){std::ofstream f(path,std::ios::binary);f<<"P6\n"<<c.width<<' '<<c.height<<"\n255\n";for(unsigned i=0;i<c.width*c.height;++i){auto p=c.pixels[i];unsigned char rgb[3]={static_cast<unsigned char>(((p>>11)&31)*255/31),static_cast<unsigned char>(((p>>5)&63)*255/63),static_cast<unsigned char>((p&31)*255/31)};f.write(reinterpret_cast<char*>(rgb),3);}}
void light_map_contrast_cases(){
    for(unsigned size:{360u,800u,1280u}){
    const unsigned height=size==1280?720:size;
    std::vector<std::uint16_t> pixels(size*height);ui::Canvas c(pixels.data(),size,height);c.light=true;
    auto image=allocate_image(size,height,size==1280);CHECK(image);
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<size;++x)image->pixels[y*size+x]=x<size/2?0x405060ff:0xe0e8d8ff;
    const auto left=height/2*size+size/4,right=height/2*size+size*3/4;
    c.image(0,0,*image,true);
    CHECK(c.pixels[left]==ui::rgb(112,124,136));
    CHECK(c.pixels[right]==ui::rgb(232,238,226));
    c.soften_map();CHECK(c.pixels[left]==ui::rgb(112,124,136));
    MapFrame frame;frame.image=image;frame.viewport=map_viewport({47,7},size,height,50);frame.viewport.width=size;
    auto shifted=frame.viewport;shifted.left+=1;c.clear(ui::background);
    c.map_image(frame,shifted,true);
    CHECK(c.pixels[left]==ui::rgb(112,124,136));
    CHECK(c.pixels[right]==ui::rgb(232,238,226));
    CHECK(image->pixels[0]==0x405060ff);
    c.image(0,0,*image,false);CHECK(c.pixels[left]==ui::rgb(64,80,96));
    c.light=false;c.image(0,0,*image,true);
    CHECK(c.pixels[left]!=ui::rgb(112,124,136));
    }
}
void page_indicator_cases(const std::string& output){
    for(unsigned size:{360u,800u})for(Mode mode:{Mode::local,Mode::tracking})for(unsigned mask=0;mask<8;++mask)for(bool include_clock:{false,true}){
        Settings settings;settings.clock_enabled=include_clock;
        for(unsigned i=0;i<3;++i){settings.screen_enabled[i]=(mask>>i)&1;settings.tracking_screen_enabled[i]=!settings.screen_enabled[i];}
        const auto& enabled=mode==Mode::tracking?settings.tracking_screen_enabled:settings.screen_enabled;
        std::vector<std::uint16_t> pixels(size*size);ui::Canvas c(pixels.data(),size);c.clear(ui::background);
        for(unsigned active=0;active<5;++active){
            const bool clock=active==3;ui::render_page_dots(c,settings,mode,active,clock);
            unsigned runs=0,lime=0;bool in_dot=false,in_lime=false;const unsigned y=size==800?746:338;
            for(unsigned x=0;x<size;++x){const auto pixel=c.pixels[y*size+x];const bool dot=pixel!=ui::background,highlight=pixel==ui::accent;
                if(dot&&!in_dot)++runs;
                if(highlight&&!in_lime)++lime;
                in_dot=dot;in_lime=highlight;
            }
            const auto count=mode==Mode::tracking?3u:unsigned(std::count(enabled.begin(),enabled.end(),true))+(include_clock||clock?1:0)+(settings.weather_enabled&&settings.weather_rotate?1:0);
            CHECK(runs==count);CHECK(lime==unsigned(mode==Mode::tracking?active<3:clock||(active<3&&enabled[active])||(active==4&&settings.weather_enabled&&settings.weather_rotate)));
            c.clear(ui::background);
        }
    }
    for(unsigned size:{360u,800u}){
        for(unsigned release_contacts:{0u,1u}){
            Navigation nav;nav.page=1;nav.show_clock(1000);ui::Gestures gesture;
            ports::TouchSample down{int(size/2),int(size/2),true,1100};
            bool armed=ui::update_clock_contact(false,down,true,true);
            CHECK(armed&&!gesture.sample(down,1100,size));
            CHECK(ui::update_clock_contact(armed,{},false,true));
            auto release=down;release.pressed=false;release.contacts=release_contacts;release.at=1150;
            armed=ui::update_clock_contact(armed,release,false,true);
            auto tap=gesture.sample(release,1150,size);CHECK(armed&&tap&&tap->gesture==Gesture::tap);
            CHECK(nav.dismiss_clock(1150)&&nav.page==1&&!nav.clock_active(1150));
        }
        ports::TouchSample down{int(size/2),int(size/2),true,1000};
        CHECK(!ui::update_clock_contact(false,down,true,false));
        bool armed=ui::update_clock_contact(false,down,true,true);down.contacts=2;
        CHECK(!ui::update_clock_contact(armed,down,false,true));
        down.contacts=0;down.pressed=false;CHECK(!ui::update_clock_contact(false,down,false,true));
        Settings settings;settings.clock_enabled=true;settings.weather_enabled=false;settings.language="de";std::tm time{};time.tm_hour=10;time.tm_min=10;time.tm_wday=2;time.tm_mday=20;time.tm_mon=9;time.tm_year=126;
        std::vector<std::uint16_t> pixels(size*size);ui::Canvas c(pixels.data(),size);
        for(const char* style:{"split-flap","digital","analog"}){
            settings.clock_style=style;ui::render_clock(c,settings,time,false);save(output+"/"+std::to_string(size)+"-clock-four-dots-"+style+".ppm",c);
            // The Mini analog dial places navigation above its lower date area.
            const int y=size==800?(std::string(style)=="analog"?720:760):342,step=size==800?24:16;
            CHECK(c.pixels[y*size+size/2+3*step/2]==ui::accent);
        }
        settings.screen_enabled={{true,false,false}};ui::render_clock(c,settings,time,false);
        save(output+"/"+std::to_string(size)+"-clock-two-dots.ppm",c);
    }
}
void clock_render_cases(const std::string& output){
    page_indicator_cases(output);
    const char* en[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    const char* de[]={"Sonntag","Montag","Dienstag","Mittwoch","Donnerstag","Freitag","Samstag"};
    for(int day=0;day<7;++day){CHECK(std::string(ui::clock_weekday_name(day,false))==en[day]);CHECK(std::string(ui::clock_weekday_name(day,true))==de[day]);}
    for(int day:{-1,7,99,std::numeric_limits<int>::min(),std::numeric_limits<int>::max()})
        for(bool german:{false,true})CHECK(std::string(ui::clock_weekday_name(day,german))=="--");
    for(unsigned size:{360u,800u}){
        CHECK(ui::page_dots_hit(size,size/2,size==800?760:342));
        CHECK(!ui::page_dots_hit(size,size/2,size/2));CHECK(!ui::page_dots_hit(size,0,0));
        MapGestures shortcut;
        const int x=size/2,y=size==800?760:342;
        CHECK(!shortcut.sample(ports::TouchSample{x,y,true,1000},1000,size,true));
        CHECK(!shortcut.sample(ports::TouchSample{x,y,false,1050},1050,size,true));CHECK(shortcut.pending_tap());
        CHECK(!shortcut.sample({},1200,size,true));
        CHECK(!shortcut.sample(ports::TouchSample{x,y,true,1250},1250,size,true));
        auto double_tap=shortcut.sample(ports::TouchSample{x,y,false,1300},1300,size,true);
        CHECK(double_tap&&double_tap->kind==MapGestureKind::double_tap&&!shortcut.pending_tap());
        CHECK(!shortcut.sample({},1601,size,true));
        shortcut.sample(ports::TouchSample{x,y,true,2000},2000,size,true);shortcut.sample(ports::TouchSample{x,y,false,2050},2050,size,true);
        CHECK(shortcut.sample({},2351,size,true)->kind==MapGestureKind::tap);
        std::vector<std::uint16_t> pixels(size*size+2,0xabcd);ui::Canvas c(pixels.data()+1,size);Settings settings;
        std::tm time{};time.tm_year=126;time.tm_mon=9;time.tm_mday=20;time.tm_wday=2;time.tm_hour=10;time.tm_min=10;time.tm_sec=30;
        for(const char* style:{"split-flap","digital","analog"}){
            settings.clock_style=style;settings.clock_seconds=false;settings.clock_24h=true;
            ui::render_clock(c,settings,time,false);const auto minute=pixels;
            save(output+"/"+std::to_string(size)+"-clock-"+style+".ppm",c);
            Navigation night;night.page=1;night.menu_open=true;night.configure_night(NightBehavior::clock,0);
            LiveSnapshot empty;ui::View night_view{settings,night,empty,0,false,{}};night_view.clock_time=time;
            ui::render(c,night_view);CHECK(pixels==minute); // Clock Only wins over a retained menu, even when rotation clock is disabled.
            night.configure_night(NightBehavior::off,1000);CHECK(night.page==1&&night.menu_open&&!night.clock_active(1000));
            ++time.tm_sec;ui::render_clock(c,settings,time,false);CHECK(pixels==minute);
            settings.clock_seconds=true;ui::render_clock(c,settings,time,false);const auto seconds=pixels;
            ++time.tm_sec;ui::render_clock(c,settings,time,false);CHECK(std::string(style)=="analog"?pixels!=seconds:pixels==seconds);
            settings.clock_date=settings.clock_weekday=false;ui::render_clock(c,settings,time,false);CHECK(pixels!=seconds);
            settings.clock_date=settings.clock_weekday=true;settings.language="de";ui::render_clock(c,settings,time,true);CHECK(pixels!=minute);
            save(output+"/"+std::to_string(size)+"-clock-"+style+"-de.ppm",c);settings.language="en";
            CHECK(pixels.front()==0xabcd&&pixels.back()==0xabcd);
        }
        settings.clock_style="digital";settings.clock_24h=true;time.tm_hour=0;ui::render_clock(c,settings,time,false);const auto midnight=pixels;
        settings.clock_24h=false;ui::render_clock(c,settings,time,false);CHECK(pixels!=midnight);
        ui::render_clock(c,settings,{},false);CHECK(pixels!=midnight);
        save(output+"/"+std::to_string(size)+"-clock-unsynced.ppm",c);
        // Both selected designs must remain bounded at long localized dates,
        // midnight, wide digits and near-horizontal/vertical hand positions.
        for(const char* style:{"split-flap","digital","analog"})for(const char* language:{"en","de"}){
            settings.clock_style=style;settings.language=language;
            for(auto hour_minute:std::vector<std::pair<int,int>>{{0,0},{23,59},{11,11},{20,48},{6,30},{9,45}}){
                time.tm_hour=hour_minute.first;time.tm_min=hour_minute.second;time.tm_sec=59;time.tm_mon=8;time.tm_mday=30;time.tm_wday=3;
                settings.clock_seconds=true;ui::render_clock(c,settings,time,true);
                CHECK(pixels.front()==0xabcd&&pixels.back()==0xabcd);
            }
        }
    }
}
void trail_render_cases(const std::string& output){
    clock_render_cases(output);
    TrailPoint p;p.flags=trail_height_known;p.barometric_ft=2000;CHECK(ui::trail_color(p,true)==ui::rgb(255,153,0));
    p.barometric_ft=11000;CHECK(ui::trail_color(p,true)==ui::rgb(0,255,0));p.barometric_ft=30000;CHECK(ui::trail_color(p,true)==ui::rgb(0,100,255));
    p.barometric_ft=40000;CHECK(ui::trail_color(p,true)==ui::rgb(255,0,255));p.barometric_ft=51000;CHECK(ui::trail_color(p,true)==ui::rgb(255,0,0));
    p.barometric_ft=5000;CHECK(ui::trail_color(p,true)!=ui::rgb(255,153,0));p.flags=0;CHECK(ui::trail_color(p,true)==ui::rgb(140,150,155));
    p.flags=trail_on_ground|trail_ground_known|trail_height_known;CHECK(ui::trail_color(p,true)==ui::rgb(140,150,155));CHECK(ui::trail_color(p,false)==ui::accent);
    for(unsigned size:{360u,800u}){
        std::vector<std::uint16_t> buffer(size*size+2,0xabcd);ui::Canvas canvas(buffer.data()+1,size);
        auto pool=std::make_shared<TrailStorage>();auto& trail=pool->aircraft[0];trail.key=0xabcdef+1;trail.count=2;
        trail.points[0]={299000,0,-50000,2000,trail_height_known};trail.points[1]={300000,0,50000,30000,trail_height_known};
        const auto view=map_viewport({0,0},size,size,10);
        auto energy=[&]{std::uint64_t total=0;for(unsigned i=0;i<size*size;++i)total+=canvas.pixels[i];return total;};
        std::uint64_t previous=0;
        for(unsigned age:{0u,60000u,120000u,180000u,240000u,300000u}){
            canvas.clear(0);ui::draw_aircraft_trails(canvas,pool.get(),view,300000+age,true,true);
            if(age==300000)CHECK(energy()==0);else{CHECK(energy()>0);if(previous)CHECK(energy()==previous);previous=energy();}
        }
        auto tracked=std::make_unique<TrackingTrail>();tracked->key=trail.key;tracked->count=2;
        tracked->points[0]=trail.points[0];tracked->points[1]=trail.points[1];
        canvas.clear(0);ui::draw_tracking_trail(canvas,tracked.get(),view,660000,true);CHECK(energy()>0);
        const auto older=energy();canvas.clear(0);ui::draw_tracking_trail(canvas,tracked.get(),view,2100000,true);CHECK(energy()>0&&energy()<older);
        canvas.clear(0);ui::draw_tracking_trail(canvas,tracked.get(),view,3900000,true);CHECK(energy()==0);
        trail.count=1;canvas.clear(0);ui::draw_aircraft_trails(canvas,pool.get(),view,300000,true,true);CHECK(energy()==0);
        trail.count=2;trail.points[1].flags|=trail_break_before;ui::draw_aircraft_trails(canvas,pool.get(),view,300000,true,true);CHECK(energy()==0);
        trail.points[1].flags=trail_height_known|trail_on_ground;ui::draw_aircraft_trails(canvas,pool.get(),view,300000,true,false);CHECK(energy()==0);
        ui::draw_aircraft_trails(canvas,pool.get(),view,300000,false,true);CHECK(energy()>0);
        canvas.clear(0);ui::draw_aircraft_trails(canvas,pool.get(),view,300000,true,true,"000001");CHECK(energy()==0);
        trail.points[1].flags=trail_height_known;trail.points[0].longitude_e7=-100000000;trail.points[1].longitude_e7=100000000;
        canvas.clear(0);ui::draw_aircraft_trails(canvas,pool.get(),view,300000,true,true);CHECK(energy()>0);
        CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd&&canvas.pixels[0]==0&&canvas.pixels[size*size-1]==0);
        // Presentation fixture: sampled points at constant opacity and all palette ranges.
        *pool={};
        for(unsigned n=0;n<7;++n){auto& t=pool->aircraft[n];t.key=n+1;t.count=10;
            for(unsigned i=0;i<10;++i){auto& point=t.points[i];point.at=30000+i*30000;point.latitude_e7=std::lround((0.026-n*0.008+0.002*std::sin(i*0.8))*1e7);point.longitude_e7=std::lround((-0.03+i*0.007)*1e7);point.barometric_ft=2000+n*8000;point.flags=trail_height_known;}}
        canvas.clear(ui::background);ui::draw_aircraft_trails(canvas,pool.get(),view,300000,true,true);save(output+"/"+std::to_string(size)+"-aircraft-trails.ppm",canvas);
        for(unsigned n=7;n<max_aircraft;++n){pool->aircraft[n]=pool->aircraft[n%7];pool->aircraft[n].key=n+1;}
        const auto started=std::chrono::steady_clock::now();
        for(unsigned frame=0;frame<12;++frame){canvas.clear(ui::background);ui::draw_aircraft_trails(canvas,pool.get(),view,300000+frame*500,true,true);}
        const auto micros=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count();
        std::ofstream benchmark(output+"/"+std::to_string(size)+"-trails-benchmark.json");benchmark<<"{\"kind\":\"host_only\",\"aircraft\":256,\"points_each\":10,\"frames\":12,\"mean_us\":"<<micros/12<<",\"pool_bytes\":"<<sizeof(TrailStorage)<<"}";
    }
}
void route_overview_ui_cases(const std::string& output){
    Route route{"LSZH","KJFK",{47.458,8.556},{40.641,-73.778},"ZRH","JFK"};
    route.origin_name="Zürich";route.destination_name="New York";
    for(unsigned size:{360u,800u}){
        Settings settings;settings.language="en";Navigation nav;LiveSnapshot live;Aircraft a;a.icao24="abcdef";a.callsign="SWR14";a.airline_icao="SWR";a.type_icao="A333";
        a.position=great_circle_route(route)->points[40];a.position_age_reference=100000;a.position_seen_seconds=0;
        live.selected_aircraft=PositionedAircraft{a,10,0};live.selected_icao24=a.icao24;live.selected_route=route;live.selected_contact=100000;
        std::vector<std::uint16_t> pixels(size*size+2,0xabcd);ui::Canvas c(pixels.data()+1,size);ui::View view{settings,nav,live,100000,false,{}};
        CHECK(ui::route_link_hit(view,size,size/2,size==800?480:303));CHECK(!ui::route_link_hit(view,size,2,2));CHECK(ui::route_link_hit(view,size,size==800?100:70,size==800?440:282));
        nav.page=1;CHECK(!ui::route_link_hit(view,size,size/2,size==800?480:303));nav.page=0;
        live.selected_route.reset();CHECK(!ui::route_link_hit(view,size,size/2,size==800?480:303));live.selected_route=route;
        CHECK(ui::route_back_hit(size,size/2,size==800?750:338));CHECK(!ui::route_back_hit(size,size/2,size==800?690:305));
        CHECK(ui::route_back_hit(size,size/2,size-1));
        CHECK(ui::route_back_hit(size,size==800?270:110,size==800?730:325));
        CHECK(!ui::route_back_hit(size,10,size-1));
        RouteOverviewSnapshot overview;overview.aircraft=a;overview.route=route;overview.contact=100000;overview.flight="LX14";overview.metrics=route_metrics(route,*a.position);
        auto map=std::make_shared<MapFrame>();map->viewport=*route_viewport(route,size,size==800?365:164);map->image=allocate_image(map->viewport.width,map->viewport.height);std::fill(map->image->pixels.get(),map->image->pixels.get()+map->viewport.width*map->viewport.height,0x405060ff);map->loaded=map->expected=1;map->attribution="© OpenStreetMap contributors";overview.map=map;
        view.route_details=&overview;ui::render(c,view);const auto local=pixels;save(output+"/"+std::to_string(size)+"-route-back.ppm",c);
        // A uniform map retains the same contrast at its top and bottom.
        const int map_y=size==800?260:117,map_h=size==800?365:164;
        CHECK(c.pixels[(map_y+30)*size+size/2]==c.pixels[(map_y+map_h-30)*size+size/2]);
        CHECK(c.pixels[(map_y+30)*size+size/2]!=ui::background);
        nav.selected_icao24=a.icao24;for(Millis now=100000;now<150000;now+=1000){nav.touch_activity(now);nav.tick(now);}CHECK(nav.page==0&&nav.mode==Mode::local&&nav.selected_icao24==a.icao24);
        settings.language="de";ui::render(c,view);CHECK(pixels!=local);save(output+"/"+std::to_string(size)+"-route-back-de.ppm",c);settings.language="en";
        view.route_details=nullptr;nav.mode=Mode::tracking;nav.page=1;live.route_overview=overview;
        live.tracking.record.last=a;live.tracking.record.icao24=a.icao24;live.tracking.record.requested="LX14";
        live.tracking.record.last_contact=100000;live.tracking.route=route;
        ui::render(c,view);CHECK(pixels!=local);save(output+"/"+std::to_string(size)+"-route-overview.ppm",c);
        const auto fresh=pixels;view.now=160000;ui::render(c,view);CHECK(pixels!=fresh);
        CHECK(pixels.front()==0xabcd&&pixels.back()==0xabcd);

    }
}
#include "airport_ui_cases.hpp"
#include "radar_contour_preview.hpp"
#include "plus_ui_cases.hpp"
#include "tracking_screen_cases.hpp"
#include "plus_redesign_completion_cases.hpp"
#include "sky_view_cases.hpp"
#include "statistics_ui_cases.hpp"
#include "weather_rework_ui_cases.hpp"
#include "clock_design_cases.hpp"
#include "aircraft_detail_ui_cases.hpp"
#include "round_detail_cases.hpp"
#include "display_theme_ui_cases.hpp"
void immediate_prefetched_livery_cases(){
    Aircraft first,second;first.icao24="abc001";first.type_icao="A320";first.airline_icao="SWR";second=first;second.icao24="abc002";second.type_icao="B738";second.airline_icao="DLH";
    auto image=allocate_image(2,2);CHECK(image);LiveSnapshot live;live.traffic.population={{first,1,0},{second,2,0}};live.selected_aircraft=live.traffic.population[0];live.selected_icao24=first.icao24;
    LiveryResult asset;asset.status=LiveryStatus::exact;live.detail_images.push_back({live.traffic.population[1],asset,image,"prefetched"});
    ui::prepare_aircraft_details(live,second.icao24);CHECK(live.image==image&&live.selected_icao24==second.icao24&&!live.selected_route);
    // No worker refresh or route response is involved in the immediate swap.
    live.image.reset();Route route;route.origin="TEST";live.selected_route=route;
    ui::prepare_aircraft_details(live,second.icao24);CHECK(live.image==image&&live.selected_route->origin=="TEST");
    auto changed=std::make_shared<CatalogIdentity>();changed->version="new";changed->airline_id="changed";live.traffic.population[1].aircraft.catalog=changed;live.selected_aircraft=live.traffic.population[0];live.selected_icao24=first.icao24;
    ui::prepare_aircraft_details(live,second.icao24);CHECK(!live.image); // Never reuse another catalog identity.
}
void plus_missing_selection_and_progress_cases(const std::string& output){
    Aircraft a;a.icao24="abc001";a.type_icao="A320";a.position=Position{0,5};LiveSnapshot live;live.traffic.population={{a,2,90}};live.traffic.last_success=1000;live.traffic.last_attempt_ok=true;
    ui::prepare_aircraft_details(live,"abc999",true);CHECK(live.selected_aircraft&&live.selected_icao24==a.icao24);
    live.selected_aircraft.reset();ui::prepare_aircraft_details(live,"abc999");CHECK(!live.selected_aircraft); // Legacy strict selection is preserved.
    for(const std::string theme:{"light","dark"}){
        Settings settings;settings.display_theme=theme;settings.language="en";Navigation nav;live.selected_aircraft=live.traffic.population[0];live.selected_icao24=a.icao24;
        live.selected_route=Route{"AAA","BBB",{0,0},{0,10}};std::vector<std::uint16_t> pixels(1280*720);ui::Canvas c(pixels.data(),1280,720);c.set_theme(settings);ui::PlusControls controls;ui::View view{settings,nav,live,1100,false,{}};
        ui::render_plus(c,view,controls,nullptr);unsigned marker_pixels=0;for(int y=449;y<=469;++y)for(int x=752;x<=772;++x)if(y!=459&&pixels[y*1280+x]==c.color(ui::accent))++marker_pixels;
        CHECK(marker_pixels>8);save(output+"/plus-progress-marker-"+theme+".ppm",c);
        live.selected_aircraft.reset();ui::render_plus(c,view,controls,nullptr);const auto present=pixels;
        live.traffic.population.clear();live.radar_population.clear();view.setup_connected=true;ui::render_plus(c,view,controls,nullptr);CHECK(pixels!=present);
        const auto clear_sky=pixels;
        view.setup_connected=false;ui::render_plus(c,view,controls,nullptr);CHECK(pixels!=clear_sky);
        view.setup_connected=true;view.now=50000;ui::render_plus(c,view,controls,nullptr);CHECK(pixels!=clear_sky);
        view.now=1100;live.traffic.last_attempt_ok=false;ui::render_plus(c,view,controls,nullptr);CHECK(pixels!=clear_sky);
        live.traffic.last_attempt_ok=true;
        live.traffic.population={{a,2,90}};
    }
}
static void device_settings_cases(const std::string& output){
    struct FilesInMemory : Files {
        std::map<std::string,std::string> records;
        Blob read(const std::string& key,std::size_t limit) override {
            const auto found=records.find(key);
            if(found==records.end())return {};
            return found->second.size()<=limit?Blob{ReadStatus::ok,found->second}:Blob{ReadStatus::error,{}};
        }
        std::unique_ptr<Reader> open(const std::string&) override {return {};}
        bool write_sync(const std::string& key,const std::string& value) override {records[key]=value;return true;}
        bool remove(const std::string& key) override {records.erase(key);return true;}
        bool list(std::vector<std::string>& keys) override {for(const auto& item:records)keys.push_back(item.first);return true;}
    };
    struct OfflineNetwork : SetupNetwork {
        bool start_ap() override {return true;}
        void stop_ap() override {}
        bool connect(const Settings&) override {return false;}
        void cancel_connect() override {}
        bool connected() const override {return false;}
        std::string address() const override {return {};}
        unsigned scans=0;
        WifiScan scan(bool start) override {
            if(start){++scans;return {"scanning",{}};}
            return {"complete",{{"Guest",-60,false}}};
        }
    };
    for(bool is_plus:{false,true}){
        const auto& model=is_plus?plus:mini;
        FilesInMemory files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;
        OfflineNetwork net;Provisioning wifi(net);
        SetupApi api(store,settings,wifi,model,"example");
        wifi.begin(settings,ReadStatus::missing,0);
        ui::DeviceSettingsMenu menu;
        unsigned writes=0;
        ui::DeviceSettingsPort port{
            [&](){auto reply=api.device_status();return ui::DeviceSettingsReply{reply.status,std::move(reply.body)};},
            [&](const std::string& path,const std::string& body){
                if(path=="/api/settings")++writes;
                auto reply=api.device_action(path,body,100);
                return ui::DeviceSettingsReply{reply.status,std::move(reply.body)};
            }};
        auto tap=[&](int x,int y){return menu.touch({Gesture::tap,x,y},port);};
        auto close=[&](){if(is_plus)tap(1170,57);else{tap(240,125);if(menu.active())tap(240,125);}};
        auto click_row=[&](int row){tap(is_plus?560:400,(is_plus?162:224)+row*(is_plus?70:87)+30);};
        auto web_post=[&](const char* fields){
            std::string body=R"({"ssid":"Guest","open_network":true,"location_name":"Zürich","latitude":47.3769,"longitude":8.5417,"timezone":"CET-1CEST,M3.5.0,M10.5.0/3","timezone_name":"Europe/Zurich","provider":"adsb_lol")";
            body+=fields;body+='}';
            return api.handle({"POST","/api/settings",body,{{"host","planeslate.local"},{"origin","http://planeslate.local"},{"content-type","application/json"},{"x-planeslate-request","example"}}},100);
        };
        auto status=[&](){
            JsonDocument doc;
            const auto response=api.handle({"GET","/api/status","",{{"host","planeslate.local"}}},100);
            CHECK(response.status==200);
            CHECK(!deserializeJson(doc,response.body));
            return doc;
        };
        const unsigned w=is_plus?1280:800,h=is_plus?720:800;
        std::vector<std::uint16_t> pixels(w*h);
        ui::Canvas canvas=is_plus?ui::Canvas(pixels.data(),w,h):ui::Canvas(pixels.data(),w);
        const auto capture=[&](const char* kind){
            menu.render(canvas);
            save(output+(is_plus?"/plus-":"/mini-")+kind+".ppm",canvas);
        };
        auto display_category=[&](){if(!is_plus)click_row(0);};
        menu.open(is_plus,port);
        CHECK(menu.active()&&!net.connected());
        capture("settings-overview");
        display_category();
        capture("settings-display");
        CHECK(settings.ssid.empty()&&!settings.location);
        if(is_plus)tap(1132,192);
        else {click_row(0);tap(520,445);tap(530,625);}
        CHECK(writes==1&&settings.brightness!=80);
        CHECK(status()["brightness"]==settings.brightness);
        close();CHECK(!menu.active());
        CHECK(web_post(R"(,"language":"de","brightness":42,"display_theme":"light","device_name":"office","night_enabled":true,"night_start":"21:30","night_end":"06:30","missing_reporting":true)").status==200);
        menu.open(is_plus,port);
        display_category();
        canvas.set_theme(settings);menu.render(canvas);
        CHECK(settings.language=="de"&&settings.brightness==42&&settings.missing_reporting);
        // Cancel from the brightness editor. No write and the persisted value is retained.
        click_row(0);
        tap(is_plus?392:240,is_plus?109:125);
        CHECK(settings.brightness==42&&writes==1);
        if(is_plus)tap(1185,332);else {click_row(2);click_row(0);}
        CHECK(settings.display_theme=="dark");
        CHECK(status()["display_theme"]=="dark");
        close();CHECK(!menu.active());
        // A night schedule persists as one transaction, including two independent edits.
        menu.open(is_plus,port);
        display_category();
        tap(is_plus?610:405,645); // Display settings next page
        click_row(3); // Night Mode
        click_row(1); // Start time
        tap(is_plus?875:453,445); // +1 minute
        tap(is_plus?1120:540,642);
        click_row(2); // End time
        tap(is_plus?875:453,445); // +1 minute
        tap(is_plus?1120:540,642);
        CHECK(settings.night.start==21*60+30&&settings.night.end==6*60+30);
        tap(is_plus?1120:540,642); // transaction Save
        CHECK(settings.night.start==21*60+31&&status()["night_end"]=="06:31");
        close();CHECK(!menu.active());
        // An invalid plan keeps both prior times.
        CHECK(api.device_action("/api/settings",R"({"night_start":"07:00","night_end":"07:00"})",200).status==400);
        CHECK(settings.night.start==21*60+31&&settings.night.end==6*60+31);
        CHECK(api.device_action("/api/settings",R"({"night_enabled":true,"night_start":"22:00","night_end":"07:15"})",200).status==200);
        CHECK(status()["night_end"]=="07:15");
        // A text field uses the on-device keyboard. Saving the form preserves the other fields.
        menu.open(is_plus,port);
        if(is_plus)tap(140,520);
        else {tap(405,630);click_row(2);}
        click_row(1); // Local access
        click_row(0); // Device name
        const int kx=is_plus?348:133,ky=is_plus?278:268,kw=is_plus?86:53,kh=is_plus?62:54;
        tap(kx+9*kw,ky+4*kh+15); // Clear
        tap(kx+8*kw+10,ky+2*kh+15); // l
        tap(kx+10,ky+2*kh+15); // a
        tap(kx+4*kw+10,ky+3*kh+15); // b
        tap(is_plus?1120:540,642);
        CHECK(status()["device_name"]=="lab");
        if(is_plus)tap(1170,57);
        else {tap(240,125);tap(240,125);tap(240,125);}
        CHECK(!menu.active());
        menu.open(is_plus,port);
        if(is_plus)tap(140,460);
        else {tap(405,630);click_row(1);}
        click_row(0); // Missing reports toggle
        CHECK(status()["missing_reporting"]==false);
        close();CHECK(!menu.active());
        Settings rebooted;
        CHECK(store.load(rebooted)==ReadStatus::ok);
        CHECK(rebooted.device_name=="lab"&&rebooted.brightness==42&&rebooted.night.end==435&&!rebooted.missing_reporting);
        menu.open(is_plus,port);
        if(is_plus)tap(140,210);
        else click_row(1);
        canvas.set_theme(settings);capture("settings-radar");
        // Toggle precipitation through the actual device menu and verify persistence.
        tap(is_plus?610:405,645);
        const int rain_row=is_plus?4:1;
        CHECK(!settings.rain_radar_enabled);
        click_row(rain_row);
        CHECK(settings.rain_radar_enabled&&status()["rain_radar_enabled"]==true);
        Settings rain_saved;
        CHECK(store.load(rain_saved)==ReadStatus::ok&&rain_saved.rain_radar_enabled);
        capture("settings-rain-enabled");
        click_row(rain_row);
        CHECK(!settings.rain_radar_enabled&&status()["rain_radar_enabled"]==false);
        CHECK(store.load(rain_saved)==ReadStatus::ok&&!rain_saved.rain_radar_enabled);
        if(is_plus){
            tap(141,520); // WLAN category
            click_row(0); // Wi-Fi connection
            click_row(0); // start scan, without internet
            CHECK(net.scans==1);
            capture("settings-wifi-searching");
            click_row(0); // ongoing search is a status row, not a second start
            CHECK(net.scans==1&&menu.tick(1000,port));
            click_row(1); // select Guest after automatic refresh
            const auto before=writes;tap(1140,653);CHECK(writes==before); // confirmation before write
            tap(390,661);CHECK(writes==before); // cancel confirmation
        }
        CHECK(api.device_action("/api/settings",R"({"ssid":"Secured","open_network":false})",300).status==400);
        CHECK(settings.ssid=="Guest");
        CHECK(status()["password"].isUnbound());
        CHECK(status()["radar_prediction"]==false);
        CHECK(api.device_action("/api/settings",R"({"radar_prediction":true})",300).status==200);
        CHECK(settings.radar_prediction&&status()["radar_prediction"]==true);
        CHECK(api.device_action("/api/settings",R"({"radar_prediction":"true"})",300).status==400);
        CHECK(api.device_action("/api/reset","{}",400).status==400&&!api.restart_due(2000));
    }
}

static PositionedAircraft radar_sample(Position position,Millis now){
    Aircraft aircraft;
    aircraft.icao24="4b1800";
    aircraft.callsign="SWR65K";
    aircraft.type_icao="A320";
    aircraft.heading_degrees=90;
    aircraft.altitude_ft=5400;
    aircraft.position=position;
    aircraft.position_age_reference=now;
    aircraft.position_seen_seconds=0;
    constexpr Position observer{47.458,8.555};
    return {aircraft,distance_km(observer,position),bearing_degrees(observer,position)};
}

static void rain_radar_touch_cases(const std::string& output){
    constexpr std::time_t utc=1795010400;constexpr Position observer{47.458,8.555};
    for(const unsigned width:{360u,800u,1280u})for(const bool light:{false,true}){
        const auto height=width==1280?720u:width;
        Settings settings;settings.location=observer;settings.radius=Radius::near;settings.rain_radar_enabled=true;settings.show_aircraft_trails=false;settings.show_airports=false;settings.display_theme=light?"light":"dark";
        Navigation nav;nav.page=1;
        LiveSnapshot live;auto a=radar_sample({47.477,8.531},100000);live.traffic.population={a};live.selected_aircraft=a;live.selected_icao24=a.aircraft.icao24;live.traffic.last_success=100000;live.traffic.last_attempt_ok=true;
        auto map=std::make_shared<MapFrame>();map->viewport=map_viewport(observer,width==360?360:800,width==360?360:800,20);map->attribution="© OpenStreetMap contributors";map->loaded=map->expected=1;
        if(width==360)map->attribution+=" , © CARTO";
        auto base=allocate_image(map->viewport.width,map->viewport.height);CHECK(base);std::fill_n(base->pixels.get(),base->width*base->height,0x597b72ff);map->image=base;live.radar_map=map;
        auto weather=std::make_shared<RainRadarFrame>();weather->generated=utc;weather->layer.viewport=map->viewport;
        auto precipitation=allocate_image(256,256);CHECK(precipitation);std::fill_n(precipitation->pixels.get(),256*256,0x2080e0a0);weather->layer.image=precipitation;live.rain_radar=weather;
        MapExploration exploration;exploration.configure(observer,settings.radius,10,100000);
        ui::View view{settings,nav,live,100000,false,{}};view.utc=utc;view.exploration=width==360?nullptr:&exploration;
        std::vector<std::uint16_t> pixels(width*height),cache(std::max(width*height,800u*800));ui::Canvas canvas=width==1280?ui::Canvas(pixels.data(),width,height):ui::Canvas(pixels.data(),width);ui::PlusControls controls;
        auto render=[&](bool cached){canvas.radar_backdrop=cached&&width==800?cache.data():nullptr;if(width==1280)ui::render_plus(canvas,view,controls,cache.data(),cached);else ui::render(canvas,view);};
        render(false);const auto expected=pixels;render(true);CHECK(pixels==expected);
        std::fill(pixels.begin(),pixels.end(),0);render(true);CHECK(pixels==expected);
        const auto viewport=width==1280?ui::plus_viewport(*map):width==800?exploration.viewport(width):map->viewport;
        const auto xy=viewport.project(*a.aircraft.position);
        const auto hit=width==1280?ui::plus_radar_hit(view,std::lround(xy.first),std::lround(xy.second)):
            ui::radar_hit(width,settings.radius,live.traffic.population,std::lround(xy.first),std::lround(xy.second),map.get());
        CHECK(hit==a.aircraft.icao24);
        ui::Gestures gestures;gestures.sample(ports::TouchSample{int(width/2),int(height/2),true,1000},1000,width);
        gestures.sample(ports::TouchSample{int(width/2-width/4),int(height/2),true,1100},1100,width);
        auto swipe=gestures.sample(ports::TouchSample{int(width/2-width/4),int(height/2),false,1150},1150,width);CHECK(swipe&&swipe->gesture==Gesture::left);
        save(output+"/weather-"+std::to_string(width)+(light?"-light":"-dark")+".ppm",canvas);
        if(width==360){
            // The source/status is a dark credit strip, independent of theme.
            unsigned lettering=0,dark_strip=0;
            for(unsigned y=289;y<307;++y)for(unsigned x=80;x<280;++x){lettering+=pixels[y*width+x]==ui::white;dark_strip+=pixels[y*width+x]==ui::background;}
            CHECK(lettering>10&&dark_strip>50);
            const auto saved_rain=live.rain_radar;live.rain_radar.reset();render(true);
            save(output+"/weather-360-waiting"+(light?std::string("-light"):std::string("-dark"))+".ppm",canvas);
            live.rain_radar=saved_rain;
        }
        settings.rain_radar_opacity=0;render(true);const auto transparent=pixels;CHECK(transparent!=expected);render(false);CHECK(pixels==transparent);
        settings.rain_radar_opacity=100;render(true);const auto opaque=pixels;CHECK(opaque!=transparent);render(false);CHECK(pixels==opaque);
        view.utc=utc+1801;render(true);const auto stale=pixels;render(false);CHECK(pixels==stale&&stale!=opaque);
    }
}
static void radar_motion_cases(const std::string& output){
    rain_radar_touch_cases(output);
    ui::RadarMotion motion;
    constexpr Position observer{47.458,8.555};
    constexpr Position first{47.477,8.509}, second{47.477,8.531}, third{47.477,8.548};
    const auto earlier=radar_sample(first,100000);
    const auto next=radar_sample(second,110000);
    const auto following=radar_sample(third,110800);
    auto longitude=[&](const auto& sample){return motion.position(sample.aircraft)->longitude;};

    motion.update({earlier},100000);CHECK(!motion.moving());
    motion.update({next},110000);CHECK(motion.moving()&&longitude(next)==first.longitude);
    motion.update({next},110600);CHECK(std::abs(longitude(next)-(first.longitude+second.longitude)/2)<1e-8);
    motion.update({following},110800);
    CHECK(std::abs(longitude(following)-(first.longitude+(second.longitude-first.longitude)*2/3))<1e-8);
    motion.update({earlier},112000);CHECK(!motion.moving()&&longitude(following)==third.longitude);
    motion.update({following},145000);CHECK(!motion.moving()&&longitude(following)==third.longitude);
    const auto recovered=radar_sample(second,146000);
    motion.update({recovered},146000);CHECK(motion.moving()&&longitude(recovered)==third.longitude);
    motion.update({recovered},146600);CHECK(std::abs(longitude(recovered)-(third.longitude+second.longitude)/2)<1e-8);
    motion.update({recovered},147200);CHECK(!motion.moving()&&longitude(recovered)==second.longitude);
    motion.clear();
    const auto west=radar_sample({1,179.9},100000),east=radar_sample({1,-179.9},110000);
    motion.update({west},100000);motion.update({east},110000);motion.update({east},110600);
    CHECK(std::abs(std::abs(longitude(east))-180)<1e-8);

    auto late=next;
    late.aircraft.position_seen_seconds=29.5;
    motion.clear();motion.update({radar_sample(first,80500)},109900);
    motion.update({late},110000);CHECK(motion.moving());
    motion.update({late},110600);CHECK(!motion.moving()&&longitude(late)==second.longitude);

    Settings prediction_settings,decoded;
    std::string encoded;
    CHECK(!prediction_settings.radar_prediction);
    CHECK(ui::menu_hit(360,180,250)==10&&ui::menu_hit(360,180,270)==11&&ui::menu_hit(360,180,288)==12);
    prediction_settings.radar_prediction=true;
    CHECK(encode_settings(prediction_settings,encoded)&&decode_settings(encoded,decoded)&&decoded.radar_prediction);
    auto warmup=earlier,confirmed=radar_sample(second,135000),correction=radar_sample(third,170000);
    for(auto* sample:{&warmup,&confirmed,&correction}){
        sample->aircraft.speed_kt=140;
        sample->aircraft.altitude_ft=7400;
        sample->aircraft.barometric_altitude_ft=7400;
        sample->aircraft.vertical_rate_fpm=2400;
    }
    correction.aircraft.vertical_rate_fpm=-1800;
    motion.clear();motion.update({warmup},100000,true);
    motion.update({warmup},100200,true);
    CHECK(motion.moving()&&motion.estimated(warmup.aircraft)&&longitude(warmup)>first.longitude);
    motion.update({warmup},130000,true);CHECK(motion.estimated(warmup.aircraft));
    const auto climb=motion.predicted_trail(warmup.aircraft);
    CHECK(climb&&climb->altitude_ft==7400&&std::abs(climb->altitude_change_ft-1200)<.01);
    motion.update({confirmed},135000,true);motion.update({confirmed},155000,true);
    CHECK(motion.estimated(confirmed.aircraft)&&longitude(confirmed)>second.longitude);
    motion.update({confirmed},169999,true);const auto estimate=longitude(confirmed);
    CHECK(motion.estimated(confirmed.aircraft));
    motion.update({correction},170000,true);
    CHECK(motion.estimated(correction.aircraft)&&std::abs(longitude(correction)-estimate)<0.00001);
    CHECK(!motion.predicted_trail(correction.aircraft));
    motion.update({correction},171200,true);
    CHECK(!motion.estimated(correction.aircraft)&&std::abs(longitude(correction)-third.longitude)<1e-8);
    motion.update({correction},201200,true);
    const auto descent=motion.predicted_trail(correction.aircraft);
    CHECK(descent&&std::abs(descent->altitude_change_ft+900)<.01);
    motion.update({correction},230500,true);CHECK(motion.estimated(correction.aircraft));
    motion.update({correction},232000,true);
    CHECK(!motion.estimated(correction.aircraft)&&!motion.moving()&&longitude(correction)==third.longitude);
    CHECK(!motion.predicted_trail(correction.aircraft));
    auto turned=radar_sample({47.491,8.548},232000);
    turned.aircraft.speed_kt=140;turned.aircraft.heading_degrees=0;
    motion.update({turned},232100,true);motion.update({turned},237000,true);
    CHECK(motion.estimated(turned.aircraft)&&motion.position(turned.aircraft)->latitude>turned.aircraft.position->latitude);
    auto no_course=radar_sample(third,238000);
    motion.update({no_course},238000,true);motion.update({no_course},240000,true);
    CHECK(!motion.estimated(no_course.aircraft));
    motion.clear();motion.update({warmup},100000,false);motion.update({warmup},102000,true);
    motion.update({warmup},102200,true);CHECK(motion.estimated(warmup.aircraft));
    motion.clear();motion.update({warmup},100000,true);motion.update({confirmed},135000,true);
    motion.update({confirmed},155000,false);
    CHECK(!motion.estimated(confirmed.aircraft)&&!motion.moving()&&longitude(confirmed)==second.longitude);

    // Zürich RWY 10. The same heading at cruising altitude or climbing is not a landing.
    const Position approach{47.4603,8.5175};
    const auto limit=ui::landing_prediction_limit(approach,96,140,1860,-650);
    CHECK(limit&&*limit>18000&&*limit<24000);
    CHECK(!ui::landing_prediction_limit(approach,96,140,4600,-650));
    CHECK(!ui::landing_prediction_limit(approach,96,140,1860,650));
    CHECK(!ui::landing_prediction_limit(approach,61,140,1860,-650));
    auto landing=radar_sample(approach,300000);
    landing.aircraft.heading_degrees=96;landing.aircraft.speed_kt=140;
    landing.aircraft.barometric_altitude_ft=1860;landing.aircraft.vertical_rate_fpm=-650;
    motion.clear();motion.update({landing},300000,true);
    motion.update({landing},326000,true);const auto threshold=motion.position(landing.aircraft);
    CHECK(threshold&&distance_km(*threshold,{47.4589,8.53747})<.12);
    motion.update({landing},350000,true);
    CHECK(distance_km(*threshold,*motion.position(landing.aircraft))<.001);
    const auto approach_trail=motion.predicted_trail(landing.aircraft);
    CHECK(approach_trail&&distance_km(approach_trail->to,*threshold)<.001);
    auto rollout=radar_sample({47.4586,8.542},351000);rollout.aircraft.on_ground=true;
    motion.update({rollout},351000,true);motion.update({rollout},354000,true);
    CHECK(distance_km(*motion.position(rollout.aircraft),*rollout.aircraft.position)<.001&&!motion.predicted_trail(rollout.aircraft));

    using PopupAction=ui::FirmwarePopupAction;
    CHECK(ui::firmware_popup_hit(360,360,{Gesture::tap,120,286})==PopupAction::install);
    CHECK(ui::firmware_popup_hit(800,800,{Gesture::tap,550,635})==PopupAction::later);
    CHECK(ui::firmware_popup_hit(1280,720,{Gesture::tap,820,500})==PopupAction::next);
    CHECK(ui::firmware_popup_hit(360,360,{Gesture::right,120,286})==PopupAction::none);
    CHECK(ui::route_track_hit(360,landing.aircraft,180,65,true)&&ui::route_track_hit(800,landing.aircraft,400,65));
    CHECK(ui::route_track_hit(1280,landing.aircraft,340,45)&&!ui::route_back_hit(1280,340,45));
    landing.aircraft.vehicle=true;
    CHECK(!ui::route_track_hit(1280,landing.aircraft,340,45));

    {
        constexpr unsigned size=360;
        const auto viewport=map_viewport(observer,size,size,20);
        std::vector<std::uint16_t> pixels(size*size);
        ui::Canvas canvas(pixels.data(),size);
        canvas.clear(ui::background);
        const auto background=pixels[180*size+20];
        ui::draw_predicted_radar_trail(canvas,viewport,
            {map_position_at(viewport,20,180),map_position_at(viewport,120,180),7500,3000},true);
        CHECK(pixels[180*size+22]!=background&&pixels[180*size+28]==background);
        CHECK(pixels[180*size+102]!=background&&pixels[180*size+22]!=pixels[180*size+102]);
    }

    std::ifstream base(output+"/../zrh-base.ppm",std::ios::binary);
    std::vector<unsigned char> rgb_pixels;
    if(base){
        std::string signature;unsigned width,height,peak;
        base>>signature>>width>>height>>peak;base.get();
        CHECK(signature=="P6"&&width==800&&height==800&&peak==255);
        rgb_pixels.resize(width*height*3);
        base.read(reinterpret_cast<char*>(rgb_pixels.data()),rgb_pixels.size());CHECK(bool(base));
    }
    for(unsigned width:{360u,800u,1280u}){
        const unsigned height=width==1280?720:width;
        const unsigned map_size=width==360?360:800;
        Settings settings;
        settings.location=observer;
        settings.radius=Radius::near;
        settings.show_aircraft_trails=false;
        settings.display_theme="dark";
        Navigation nav;nav.page=1;nav.selected_icao24=earlier.aircraft.icao24;
        LiveSnapshot live;
        live.selected_icao24=earlier.aircraft.icao24;
        live.now.aircraft_count=1;
        auto map=std::make_shared<MapFrame>();
        map->viewport=map_viewport(observer,map_size,map_size,20);
        map->attribution="© OpenStreetMap contributors";
        auto image=allocate_image(map_size,map_size);CHECK(image);
        for(unsigned y=0;y<map_size;++y)for(unsigned x=0;x<map_size;++x){
            const auto i=(y*800/map_size*800+x*800/map_size)*3;
            image->pixels[y*map_size+x]=rgb_pixels.empty()?0x597b72ff:
                (std::uint32_t(rgb_pixels[i])<<24)|(std::uint32_t(rgb_pixels[i+1])<<16)|(std::uint32_t(rgb_pixels[i+2])<<8)|255;
        }
        map->image=image;live.radar_map=map;
        MapExploration exploration;exploration.configure(observer,settings.radius,10,100000);
        std::vector<std::uint16_t> pixels(width*height),auxiliary(800*800);
        ui::Canvas canvas=width==1280?ui::Canvas(pixels.data(),width,height):ui::Canvas(pixels.data(),width);
        ui::View view{settings,nav,live,100000,false,{}};
        view.setup_connected=true;view.exploration=width==360?nullptr:&exploration;view.radar_motion=&motion;
        ui::PlusControls controls;
        auto set_sample=[&](const PositionedAircraft& aircraft){
            live.traffic.population={aircraft};live.selected_aircraft=aircraft;
            live.traffic.last_success=aircraft.aircraft.position_age_reference;live.traffic.last_attempt_ok=true;
        };
        motion.clear();set_sample(earlier);ui::update_radar_motion(motion,view,width);set_sample(next);
        auto render=[&](Millis now){
            view.now=now;ui::update_radar_motion(motion,view,width);
            if(width==1280)ui::render_plus(canvas,view,controls,auxiliary.data());
            else ui::render(canvas,view);
        };
        for(unsigned frame=0;frame<7;++frame){
            render(110000+frame*200);
            save(output+"/radar-"+std::to_string(width)+"-"+std::to_string(frame)+".ppm",canvas);
            if(frame==3){
                const auto viewport=width==1280?ui::plus_viewport(*map):width==800?exploration.viewport(width):map->viewport;
                const auto xy=viewport.project(*motion.position(next.aircraft));
                const auto hit=width==1280?ui::plus_radar_hit(view,std::lround(xy.first),std::lround(xy.second)):
                    ui::radar_hit(width,settings.radius,live.traffic.population,std::lround(xy.first),std::lround(xy.second),map.get(),RadarQuickFilter::all,nullptr,&motion,observer);
                CHECK(hit==next.aircraft.icao24);
            }
        }
        render(140000);const auto stopped=pixels;
        save(output+"/radar-"+std::to_string(width)+"-stale.ppm",canvas);
        const auto viewport=width==1280?ui::plus_viewport(*map):width==800?exploration.viewport(width):map->viewport;
        const auto xy=viewport.project(*next.aircraft.position);
        render(141000);CHECK(!motion.moving()&&longitude(next)==second.longitude);
        // Plus can still update the age in its info card while the marker is stationary.
        const int x=std::lround(xy.first),y=std::lround(xy.second);
        bool same_marker=true;
        for(int row=y-8;row<=y+8;++row){
            const auto offset=row*width+x-8;
            same_marker&=std::equal(stopped.begin()+offset,stopped.begin()+offset+17,pixels.begin()+offset);
        }
        CHECK(same_marker);

        settings.radar_prediction=true;
        settings.show_aircraft_trails=true;
        auto history=std::make_shared<TrailStorage>();
        AircraftTrails recorder(history.get());
        live.trails=history;
        recorder.observe(warmup.aircraft,100000);
        recorder.observe(confirmed.aircraft,135000);
        motion.clear();set_sample(warmup);render(100000);
        set_sample(confirmed);render(135000);
        const std::array<Millis,21> preview_times{{136200,140000,145000,150000,155000,160000,165000,169800,
            170000,170400,170800,171200,180000,190000,200000,210000,223000,230000,230400,230800,232000}};
        for(unsigned frame=0;frame<preview_times.size();++frame){
            if(frame==8){set_sample(correction);recorder.observe(correction.aircraft,170000);}
            render(preview_times[frame]);
            save(output+"/prediction-"+std::to_string(width)+"-"+std::to_string(frame)+".ppm",canvas);
            if(frame==5){
                const auto with_trail=pixels;
                settings.show_aircraft_trails=false;render(preview_times[frame]);CHECK(with_trail!=pixels);
                settings.show_aircraft_trails=true;
            }
        }
    }
}

static void radar_runway_cases(const std::string& output){
    constexpr Position zurich{47.458,8.555};
    Settings settings;CHECK(!settings.show_radar_runways);
    settings.location=zurich;
    settings.language="de";
    settings.show_airports=false;
    settings.show_aircraft_trails=false;
    settings.radius=static_cast<Radius>(5);
    std::string stored;Settings loaded;
    CHECK(encode_settings(settings,stored)&&decode_settings(stored,loaded)&&!loaded.show_radar_runways);
    settings.show_radar_runways=true;
    CHECK(encode_settings(settings,stored)&&decode_settings(stored,loaded)&&loaded.show_radar_runways);
    auto map=std::make_shared<MapFrame>();
    map->viewport=map_viewport(zurich,800,800,10);
    map->attribution="© OpenStreetMap contributors";
    map->span_km=10;
    map->expected=map->loaded=1;
    auto image=allocate_image(800,800);CHECK(image);
    std::fill(image->pixels.get(),image->pixels.get()+800*800,0x648477ff);
    std::ifstream base(output+"/../zrh-base.ppm",std::ios::binary);
    if(base){
        std::string signature;unsigned w=0,h=0,peak=0;
        base>>signature>>w>>h>>peak;base.get();
        CHECK(signature=="P6"&&w==800&&h==800&&peak==255);
        for(unsigned i=0;i<w*h;++i){
            unsigned char rgb[3]{};
            base.read(reinterpret_cast<char*>(rgb),3);
            image->pixels[i]=(std::uint32_t(rgb[0])<<24)|(std::uint32_t(rgb[1])<<16)|(std::uint32_t(rgb[2])<<8)|255;
        }
    }
    if(base.is_open())CHECK(bool(base));
    map->image=image;
    LiveSnapshot live;live.radar_map=map;live.traffic.last_success=1000;live.traffic_status="Live";
    Aircraft first;first.icao24="4b1800";first.callsign="SWR65K";first.type_icao="A320";
    first.position=Position{47.467,8.524};first.heading_degrees=210;first.altitude_ft=5400;
    Aircraft second;second.icao24="3c6500";second.callsign="DLH83A";second.type_icao="A319";
    second.position=Position{47.442,8.575};second.heading_degrees=140;second.altitude_ft=3800;
    live.traffic.population={{first,3,210},{second,3,140}};
    live.radar_population=live.traffic.population;
    Navigation nav;nav.page=1;
    MapExploration exploration;exploration.configure(zurich,settings.radius,10,1000);
    for(const bool plus:{false,true}){
        const unsigned width=plus?1280:800,height=plus?720:800;
        std::vector<std::uint16_t> pixels(width*height),scratch(800*800);
        ui::Canvas canvas=plus?ui::Canvas(pixels.data(),width,height):ui::Canvas(pixels.data(),width);
        ui::View view{settings,nav,live,1000,false,{}};view.exploration=&exploration;view.setup_connected=true;
        ui::PlusControls controls;
        auto render=[&]{if(plus)ui::render_plus(canvas,view,controls,scratch.data(),false);else ui::render(canvas,view);};
        for(const char* theme:{"dark","light"}){
            settings.display_theme=theme;
            settings.show_radar_runways=false;render();const auto off=pixels;
            settings.show_radar_runways=true;render();CHECK(off!=pixels);
            save(output+(plus?"/plus-radar-runways-":"/mini-radar-runways-")+theme+".ppm",canvas);
        }
        if(!plus){
            exploration.configure(zurich,static_cast<Radius>(25),10,1000);
            settings.show_radar_runways=false;render();const auto zoomed_out=pixels;
            settings.show_radar_runways=true;render();CHECK(zoomed_out==pixels);
            exploration.configure(zurich,settings.radius,10,1000);
            exploration.pinch(0.5,1000);
            render();const auto before=pixels;
            view.now=6000;CHECK(exploration.show_home(view.now));
            render();CHECK(before==pixels);
            exploration.home(1000);
            LiveSnapshot empty;
            ui::View empty_radar{settings,nav,empty,1000,false,{}};
            empty_radar.setup_connected=true;
            ui::render(canvas,empty_radar);const auto no_radius_label=pixels;
            settings.radius=static_cast<Radius>(10);
            ui::render(canvas,empty_radar);CHECK(no_radius_label==pixels);
            settings.radius=static_cast<Radius>(5);
        }
        canvas.clear(ui::background);const auto bare=pixels;
        ui::draw_radar_runways(canvas,map_viewport(zurich,800,800,50));CHECK(bare==pixels);
        ui::draw_radar_runways(canvas,map_viewport(zurich,800,800,10));CHECK(bare!=pixels);
    }
}

static void today_over_ui_cases(const std::string& output){
    Settings settings;
    settings.location=Position{47.4,8.5};
    settings.location_name="Zurich";
    settings.today_over_enabled=true;
    Navigation nav;
    nav.configure_extra(today_over_page,true,true,15);
    nav.interact(Gesture::right,500,{});
    CHECK(nav.page==today_over_page);
    LiveSnapshot live;
    auto highlights=std::make_shared<TodayHighlights>();
    highlights->day="2026-11-16";
    highlights->scope=daily_highlight_scope(*settings.location,settings.radius,settings.timezone_name);
    for(auto kind:{HighlightKind::special,HighlightKind::rare,HighlightKind::closest}){
        DailyHighlight sample;
        sample.kind=kind;sample.aircraft.callsign="SWR123";sample.aircraft.type_icao="A320";
        sample.airline_name="SWISS";sample.distance_km=3.4;sample.closest_at=1794826000;
        highlights->rows.push_back(sample);
    }
    for(unsigned w:{360u,800u,1280u}){
        const auto h=w==1280?720:w;
        std::vector<std::uint16_t> pixels(w*h);
        ui::Canvas c(pixels.data(),w,h);
        ui::View view{settings,nav,live,1000,false,{}};
        ui::PlusControls controls;
        auto render=[&](){if(w==1280)ui::render_plus(c,view,controls,nullptr);else ui::render(c,view);};
        live.today_highlights.reset();render();
        const auto empty=pixels;
        live.today_highlights=highlights;render();
        CHECK(pixels!=empty);
        if(w==360){
            const auto first=pixels;
            view.today_highlight_index=1;render();
            CHECK(pixels!=first);
        }
        save(output+"/today-over-"+std::to_string(w)+".ppm",c);
    }
    nav.configure_extra(today_over_page,false,true,15);
    CHECK(nav.page!=today_over_page);
    nav.interact(Gesture::right,600,{});
    CHECK(nav.page!=today_over_page);
}
#include "free_rotation_cases.hpp"
int main(int argc,char** argv){
if(argc==3&&std::string(argv[1])=="--free-rotation"){free_rotation_checks(argv[2]);std::cout<<checks<<" free rotation checks passed\n";return 0;}if(argc==3&&std::string(argv[1])=="--today-over"){today_over_ui_cases(argv[2]);std::cout<<checks<<" Today over UI checks passed\n";return 0;}if(argc==3&&std::string(argv[1])=="--tracking-screens"){tracking_screen_cases(argv[2]);std::cout<<checks<<" tracking screen checks passed\n";return 0;}if(argc==3&&std::string(argv[1])=="--radar-motion"){radar_motion_cases(argv[2]);std::cout<<checks<<" radar motion checks passed\n";return 0;}if(argc==3&&std::string(argv[1])=="--radar-runways"){radar_runway_cases(argv[2]);std::cout<<checks<<" radar runway checks passed\n";return 0;}if(argc==3&&std::string(argv[1])=="--device-settings"){device_settings_cases(argv[2]);std::cout<<checks<<" device settings checks passed\n";return 0;}immediate_prefetched_livery_cases();if(argc==3&&std::string(argv[1])=="--sky-view"){sky_view_cases(argv[2]);std::cout<<checks<<" Sky View checks passed\n";return 0;}if(argc==3&&std::string(argv[1])=="--aircraft-details"){aircraft_detail_ui_cases(argv[2]);std::cout<<checks<<" aircraft detail UI checks passed\n";return 0;}if(argc==4&&std::string(argv[1])=="--radar-contours"){radar_contour_preview(argv[2],argv[3]);return 0;}if(argc==4&&std::string(argv[1])=="--airport-preview"){airport_preview(argv[2],argv[3]);return 0;}if(argc==4&&std::string(argv[1])=="--plus-airport-preview"){plus_airport_preview(argv[2],argv[3]);return 0;}if(argc==3&&std::string(argv[1])=="--airport-ui"){airport_rotation_cases();airport_motion_cases();airport_ui_cases(argv[2]);std::cout<<checks<<" airport UI checks passed\n";return 0;}CHECK(argc==2);today_over_ui_cases(argv[1]);airport_rotation_cases();airport_motion_cases();plus_redesign_completion_cases(argv[1]);plus_missing_selection_and_progress_cases(argv[1]);display_theme_ui_cases(argv[1]);clock_design_cases(argv[1]);aircraft_detail_ui_cases(argv[1]);round_detail_cases(argv[1]);plus_ui_cases(argv[1]);sky_view_cases(argv[1]);statistics_ui_cases(argv[1]);weather_rework_ui_cases(argv[1]);airport_ui_cases(argv[1]);route_overview_ui_cases(argv[1]);tracking_screen_cases(argv[1]);trail_render_cases(argv[1]);
    light_map_contrast_cases();
    { // Bright highlights saturate instead of wrapping in both map draw paths.
        auto image=allocate_image(4,4);std::fill(image->pixels.get(),image->pixels.get()+16,0xe0c880ffu);
        std::uint16_t pixels[16]{};ui::Canvas c(pixels,4);c.image(0,0,*image,false,150);
        CHECK(pixels[10]==ui::rgb(255,255,192));CHECK(image->pixels[0]==0xe0c880ffu);
        MapFrame map;map.image=image;map.viewport=map_viewport(Position{37.8,-122.2},4,4,50);
        auto shifted=map.viewport;shifted.left+=1;c.clear(0);c.map_image(map,shifted,false,150);
        CHECK(pixels[10]==ui::rgb(255,255,192));
    }
    CHECK(!ui::age_warning_due({},90000));
    CHECK(!ui::age_warning_due(1000,30999)&&!ui::age_warning_due(1000,60999));
    CHECK(!ui::age_warning_due(1000,90999));
    CHECK(ui::age_warning_due(1000,91000)&&ui::age_warning_due(1000,91001));
    CHECK(!ui::age_warning_due(1000,0));
    CHECK(!ui::age_warning_due(1000,900999,true)&&ui::age_warning_due(1000,901000,true));
    for(unsigned width:{360u,800u}){
        std::vector<std::uint16_t> source(width*width,0x07e0);
        source.front()=0xf800;source.back()=0x001f;
        std::vector<std::uint8_t> snapshot(ui::display_frame_bytes(width));
        CHECK(!ui::encode_display_frame(snapshot.data(),snapshot.size()-1,source.data(),width,7,1234));
        CHECK(ui::encode_display_frame(snapshot.data(),snapshot.size(),source.data(),width,7,1234));
        CHECK(snapshot[0]=='P'&&snapshot[3]=='1'&&snapshot[4]==(width&255)&&snapshot[5]==width>>8);
        CHECK(snapshot[8]==7&&snapshot[12]==0xd2&&snapshot[13]==4);
        CHECK(snapshot[16]==0&&snapshot[17]==0xf8&&snapshot.back()==0&&snapshot[snapshot.size()-2]==0x1f);
        source.front()=0;CHECK(snapshot[17]==0xf8); // Owned copy survives subsequent rendering.
        for(unsigned i=0;i<source.size();++i)source[i]=static_cast<std::uint16_t>(i);
        const auto upright=source;
        for(unsigned rotation:{0u,90u,180u,270u}){
            source=upright;ui::Canvas rotated(source.data(),width);rotated.rotate(rotation);
            CHECK(ui::encode_display_frame(snapshot.data(),snapshot.size(),source.data(),width,7,1234,rotation));
            for(std::size_t i=0;i<upright.size();++i)
                if(snapshot[16+2*i]!=(upright[i]&255)||snapshot[17+2*i]!=(upright[i]>>8))CHECK(false);
            CHECK(true);
        }
        CHECK(!ui::encode_display_frame(snapshot.data(),snapshot.size(),source.data(),width,7,1234,45.01));
    }
    CHECK(ui::display_frame_bytes(801)==0);
    CHECK(ui::display_accepts_deflate("gzip, deflate, br"));
    CHECK(ui::display_accepts_deflate(" \tdeflate "));
    CHECK(!ui::display_accepts_deflate(""));
    CHECK(!ui::display_accepts_deflate("gzip, deflate;q=0, br"));
    CHECK(!ui::display_accepts_deflate("x-deflate, gzip"));
    MapGestures mg;
    CHECK(!mg.sample(ports::TouchSample{400,400,true,0},0,800));
    CHECK(!mg.sample(ports::TouchSample{400,400,false,50},50,800));
    CHECK(!mg.sample({},350,800));
    CHECK(mg.sample({},351,800)->kind==MapGestureKind::tap);
    CHECK(!mg.sample(ports::TouchSample{400,400,true,500},500,800));
    CHECK(!mg.sample(ports::TouchSample{400,400,false,550},550,800));
    CHECK(!mg.sample(ports::TouchSample{410,400,true,650},650,800));
    CHECK(mg.sample(ports::TouchSample{410,400,false,700},700,800)->kind==MapGestureKind::double_tap);
    CHECK(!mg.sample({},1050,800));
    mg.sample(ports::TouchSample{300,300,true,1100},1100,800);
    auto drag=mg.sample(ports::TouchSample{320,310,true,1150},1150,800);
    CHECK(drag&&drag->kind==MapGestureKind::drag&&drag->dx==20&&drag->dy==10);
    CHECK(!mg.sample(ports::TouchSample{320,310,false,1200},1200,800)&&!mg.sample({},1550,800));
    ports::TouchSample two{300,400,true,1600};two.contacts=2;two.x2=500;two.y2=400;
    CHECK(!mg.sample(two,1600,800));two.x2=550;
    auto pinch=mg.sample(two,1650,800);CHECK(pinch&&pinch->kind==MapGestureKind::pinch&&pinch->scale==1.25);
    two.contacts=1;CHECK(!mg.sample(two,1700,800));two.pressed=false;
    CHECK(!mg.sample(two,1750,800)&&!mg.sample({},2100,800));
    mg.sample(ports::TouchSample{400,400,true,2200},2200,800);
    for(Millis t:{2400u,2600u,2800u})CHECK(!mg.sample(ports::TouchSample{400,400,true,t},t,800));
    CHECK(mg.sample(ports::TouchSample{400,400,true,2850},2850,800)->kind==MapGestureKind::long_press);
    CHECK(!mg.sample(ports::TouchSample{400,400,false,2900},2900,800));
    mg.sample(ports::TouchSample{400,400,true,3000},3000,800);
    CHECK(!mg.sample({},3251,800)&&!mg.sample(ports::TouchSample{400,400,false,3300},3300,800));
    mg.sample(ports::TouchSample{400,400,true,3400},3400,800);
    CHECK(!mg.sample(ports::TouchSample{-1,-1,false,3450},3450,800)&&!mg.sample({},3800,800));
    // Radar navigation consumes one release swipe, never a pan or pinch. This
    // path runs before marker/Look Outside hit testing in the Mini adapter.
    for(const auto& movement:std::vector<std::pair<std::pair<int,int>,MapGestureKind>>{
        {{-120,10},MapGestureKind::left},{{120,-10},MapGestureKind::right},
        {{10,-120},MapGestureKind::up},{{-10,120},MapGestureKind::down}}){
        MapGestures radar;
        CHECK(!radar.sample(ports::TouchSample{400,400,true,0},0,800,true));
        CHECK(!radar.sample(ports::TouchSample{400+movement.first.first,400+movement.first.second,true,100},100,800,true));
        auto swipe=radar.sample(ports::TouchSample{400,400,false,150},150,800,true);
        CHECK(swipe&&swipe->kind==movement.second);
        CHECK(!radar.sample({},500,800,true)); // No delayed marker selection.
        if(swipe->kind==MapGestureKind::left||swipe->kind==MapGestureKind::right){
            Navigation navigation;navigation.page=1;
            navigation.interact(swipe->kind==MapGestureKind::left?Gesture::left:Gesture::right,150,{});
            CHECK(navigation.page==(swipe->kind==MapGestureKind::left?2u:0u));
        }
    }
    {
        MapGestures radar;radar.sample(ports::TouchSample{400,400,true,0},0,800,true);
        CHECK(!radar.sample(ports::TouchSample{425,400,true,100},100,800,true));
        CHECK(!radar.sample(ports::TouchSample{425,400,false,150},150,800,true));
        CHECK(!radar.sample({},500,800,true)); // Short drag is not a tap.
        ports::TouchSample pinch_only{300,400,true,600};pinch_only.contacts=2;pinch_only.x2=500;pinch_only.y2=400;
        CHECK(!radar.sample(pinch_only,600,800,true));pinch_only.x2=600;
        CHECK(!radar.sample(pinch_only,650,800,true));pinch_only.pressed=false;
        CHECK(!radar.sample(pinch_only,700,800,true)&&!radar.sample({},1050,800,true));
        radar.sample(ports::TouchSample{400,400,true,1100},1100,800,true);
        CHECK(!radar.sample(ports::TouchSample{400,400,false,1150},1150,800,true));
        CHECK(radar.sample({},1451,800,true)->kind==MapGestureKind::tap);
        radar.sample(ports::TouchSample{400,400,true,1500},1500,800,true);
        radar.sample(ports::TouchSample{400,400,false,1550},1550,800,true);
        radar.sample(ports::TouchSample{410,400,true,1650},1650,800,true);
        CHECK(radar.sample(ports::TouchSample{410,400,false,1700},1700,800,true)->kind==MapGestureKind::double_tap);
    }
    { // Real map frames can leave >250 ms between valid touch samples.
        MapGestures radar;
        CHECK(!radar.sample(ports::TouchSample{500,400,true,0},0,800,true));
        CHECK(!radar.sample(ports::TouchSample{300,400,true,500},500,800,true));
        auto swipe=radar.sample(ports::TouchSample{300,400,false,950},950,800,true);
        CHECK(swipe&&swipe->kind==MapGestureKind::left);
        CHECK(!radar.sample({},1300,800,true));
    }
    two={300,400,true,3900};two.contacts=2;two.x2=500;two.y2=400;
    auto rotated=ui::orient_touch(two,800,90);CHECK(rotated&&rotated->x==400&&rotated->y==499&&rotated->x2==400&&rotated->y2==299);
    const std::vector<std::vector<std::uint16_t>> expected={{1,2,3,4,5,6,7,8,9},{7,4,1,8,5,2,9,6,3},{9,8,7,6,5,4,3,2,1},{3,6,9,2,5,8,1,4,7}};
    for(unsigned turn=0;turn<4;++turn){
        auto values=expected[0];ui::Canvas square(values.data(),3);square.rotate(turn*90);CHECK(values==expected[turn]);
        for(int y=0;y<3;++y)for(int x=0;x<3;++x){auto touch=ui::orient_touch(ports::TouchSample{x,y,true,123},3,turn*90);
            CHECK(touch&&touch->pressed&&expected[0][touch->y*3+touch->x]==values[y*3+x]);}
        square.rotate((360-turn*90)%360);CHECK(values==expected[0]);
    }
    CHECK(!ui::orient_touch({},360,90));
    CHECK(ui::orient_touch(ports::TouchSample{-1,-1,false,0},360,90)->x==-1);

    for(unsigned size:{360u,800u}){
        ui::Gestures g;CHECK(!g.sample(ports::TouchSample{200,200,true,0},0,size));
        CHECK(!g.sample(ports::TouchSample{200,200,true,699},699,size));
        CHECK(g.sample(ports::TouchSample{200,200,true,700},700,size)->gesture==Gesture::long_press);
        CHECK(!g.sample(ports::TouchSample{200,200,false,701},701,size));
        g.sample(ports::TouchSample{200,200,true,1000},1000,size);
        g.sample(ports::TouchSample{200-static_cast<int>(size/8),200,true,1100},1100,size);
        CHECK(g.sample(ports::TouchSample{200,200,false,1200},1200,size)->gesture==Gesture::left);
        g.sample(ports::TouchSample{100,100,true,1300},1300,size);g.sample({},1501,size);
        CHECK(!g.sample(ports::TouchSample{100,100,false,1600},1600,size));
        g.sample(ports::TouchSample{100,100,true,1700},1700,size);
        CHECK(g.sample(ports::TouchSample{100,100,false,1750},1750,size)->gesture==Gesture::tap);
        for(auto delta: {std::pair<int,int>{static_cast<int>(size/8),0},{0,-static_cast<int>(size/8)},{0,static_cast<int>(size/8)}}){
            g.sample(ports::TouchSample{200,200,true,2000},2000,size);
            g.sample(ports::TouchSample{200+delta.first,200+delta.second,true,2100},2100,size);
            auto action=g.sample(ports::TouchSample{200,200,false,2200},2200,size);
            CHECK(action&&action->gesture==(delta.first?Gesture::right:delta.second<0?Gesture::up:Gesture::down));
        }
        g.sample(ports::TouchSample{100,100,true,2300},2300,size);g.sample(ports::TouchSample{-1,-1,false,2310},2310,size);
        CHECK(!g.sample(ports::TouchSample{100,100,false,2400},2400,size));
        CHECK(ui::menu_hit(size,size/2,size==360?64:199)==0);CHECK(ui::menu_hit(size,0,0)==-1);
        std::vector<std::uint16_t> buffer(size*size+2,0xabcd);ui::Canvas c(buffer.data()+1,size);
        c.clear(0);c.text(size/2,80,"Suárez Zürich Madrid–Barajas",0,ui::white,300);auto accents=buffer;
        c.clear(0);c.text(size/2,80,"Su??rez Z??rich Madrid???Barajas",0,ui::white,300);CHECK(accents!=buffer);
        CHECK(c.text_width("é",0)<c.text_width("??",0));
        Settings settings;settings.location=Position{47.46,8.55};settings.ssid="Test";
        Navigation nav;nav.touch_activity(1000);nav.tick(30999);CHECK(nav.page==0);nav.tick(31000);CHECK(nav.page==1);nav.page=0;LiveSnapshot live;Aircraft a;a.icao24="4b1234";a.callsign="SWR2806";a.type_icao="A20N";a.airline_icao="SWR";a.registration="HB-JDB";a.altitude_ft=14500;a.speed_kt=320;
        DirectoryFiles demo(std::string(argv[1])+"/demo-sd");LiveryLibrary liveries(demo);
        auto art=liveries.lookup("BCS3","SWR",size==360?Layout::compact:Layout::large);
        live.image=decode_png(demo,art,size==360?300:640,size==360?88:180);
        if(live.image){a.type_icao="BCS3";a.registration="HB-DEMO";}
        live.selected_icao24=a.icao24;
        live.selected_route=Route{"LSZH","EDDF",{47.458,8.548},{50.038,8.562},"ZRH","FRA","Zurich Airport","Frankfurt Airport"};
        a.heading_degrees=45;a.position=Position{47.52,8.58};a.vertical_rate_fpm=0;
        OfflineMap radar_tiles(demo);live.radar_map=radar_tiles.render(*settings.location,size==360?Layout::compact:Layout::large,50,1000,[]{return true;});
        live.traffic.population={{a,8.4,40}};live.traffic.last_success=0;live.traffic.last_attempt_ok=true;live.traffic_status="Receiving local traffic";live.now=now_statistics(live.traffic.population);
        live.today_available=true;live.today={"2026-09-24",128,21,17,"A320"};nav.reconcile_selection(live.traffic.population);
        ui::View view{settings,nav,live,1000,false,{}};view.setup_connected=true;
        {
            auto history=std::make_shared<TrailStorage>();
            for(unsigned n=0;n<5;++n){auto& path=history->aircraft[n];path.key=n+1;path.count=11;
                for(unsigned i=0;i<11;++i){auto& point=path.points[i];point.at=1000+i*30000;point.latitude_e7=std::lround((47.32+n*0.05+0.018*std::sin(i*0.5))*1e7);point.longitude_e7=std::lround((8.28+i*0.045)*1e7);point.barometric_ft=2000+n*8500+i*500;point.flags=trail_height_known;}}
            history->aircraft[0].key=0x4b1234+1;
            live.trails=history;nav.page=1;view.now=301000;ui::render(c,view);const auto colored=buffer;
            save(std::string(argv[1])+"/"+std::to_string(size)+"-radar-trails-colored.ppm",c);
            settings.altitude_trail_colors=false;ui::render(c,view);CHECK(buffer!=colored);save(std::string(argv[1])+"/"+std::to_string(size)+"-radar-trails-lime.ppm",c);
            const auto lime=buffer;settings.show_aircraft_trails=false;ui::render(c,view);CHECK(buffer!=lime);const auto off=buffer;
            live.trails.reset();ui::render(c,view);CHECK(buffer==off);save(std::string(argv[1])+"/"+std::to_string(size)+"-radar-trails-off.ppm",c);
            live.trails=history;settings.show_aircraft_trails=settings.altitude_trail_colors=true;
            const auto inside=live.traffic.population[0].aircraft.position;
            live.traffic.population[0].aircraft.position=Position{49,12};
            ui::render(c,view);const auto departed=buffer;
            settings.show_aircraft_trails=false;ui::render(c,view);CHECK(buffer==departed);
            live.traffic.population[0].aircraft.position=inside;settings.show_aircraft_trails=true;
            ui::render(c,view);CHECK(buffer==colored); // Re-entry retains real buffered history.
            const auto population=live.traffic.population;live.traffic.population.clear();
            ui::render(c,view);const auto absent=buffer;
            settings.show_aircraft_trails=false;ui::render(c,view);CHECK(buffer==absent);
            live.traffic.population=population;settings.show_aircraft_trails=true;
            const auto ground_setting=settings.show_ground;
            settings.show_ground=false;live.traffic.population[0].aircraft.on_ground=true;
            ui::render(c,view);const auto landed=buffer;
            settings.show_aircraft_trails=false;ui::render(c,view);CHECK(buffer==landed);
            settings.show_aircraft_trails=true;settings.show_ground=true;
            ui::render(c,view);const auto ground_visible=buffer;
            settings.show_aircraft_trails=false;ui::render(c,view);CHECK(buffer==ground_visible);
            live.traffic.population=population;settings.show_ground=ground_setting;live.trails.reset();
            settings.show_aircraft_trails=settings.altitude_trail_colors=true;nav.page=0;view.now=1000;
        }
        ui::render(c,view);auto connected_frame=buffer;
        view.setup_connected=false;ui::render(c,view);CHECK(buffer!=connected_frame);
        save(std::string(argv[1])+"/"+std::to_string(size)+"-offline.ppm",c);
        view.setup_connected=true;ui::render(c,view);CHECK(buffer==connected_frame);
        for(unsigned page=0;page<3;++page){nav.page=page;ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);save(std::string(argv[1])+"/"+std::to_string(size)+"-page"+std::to_string(page)+".ppm",c);}
        // PS-056: highlight the aircraft displayed in the data snapshot, even
        // when navigation still carries a departed aircraft or pending tap.
        nav.page=1;auto normal_map=live.radar_map;live.radar_map.reset();
        settings.interest.look_outside=false;nav.selected_icao24="departed";
        ui::render(c,view);
        const int mx=size/2+std::lround(std::sin(40*3.141592653589793/180)*8.4/static_cast<unsigned>(settings.radius)*(size/2));
        const int my=size/2-std::lround(std::cos(40*3.141592653589793/180)*8.4/static_cast<unsigned>(settings.radius)*(size/2));
        CHECK(c.pixels[my*size+mx+(size==800?34:23)]==ui::accent);
        const auto active_frame=buffer;
        auto overlapping=a;overlapping.icao24="other";live.radar_population={live.traffic.population.front(),{overlapping,8.4,40}};
        ui::render(c,view);CHECK(c.pixels[my*size+mx]==ui::accent);
        // With no resolved snapshot yet, retain the existing navigation fallback.
        live.selected_icao24.clear();nav.selected_icao24=a.icao24;live.radar_population.clear();ui::render(c,view);CHECK(buffer==active_frame);
        live.selected_icao24=a.icao24;nav.selected_icao24=a.icao24;
        live.radar_map=normal_map;settings.interest.look_outside=true;
        settings.language="de";
        for(unsigned page=0;page<3;++page){nav.page=page;ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-page"+std::to_string(page)+"-de.ppm",c);}
        settings.language="en";
        std::shared_ptr<const Image> review_logo;
        { // Legacy logo snapshots and settings must never change Mini/Micro rendering.
            nav.page=0;settings.show_airline_logos=true;
            auto logo=allocate_image(size==800?96:48,size==800?32:18);
            std::fill(logo->pixels.get(),logo->pixels.get()+logo->width*logo->height,0xeef1e8ffu);
            live.airline_logo=logo;
            // Optional private dataset preview; never marks the source as distributable.
            auto review=demo.read("logo-review-preview.png",65536);
            if(review.status==ReadStatus::ok&&review.data.size()>=24){
                auto dimension=[&](unsigned offset){return (unsigned(static_cast<unsigned char>(review.data[offset]))<<24)|(unsigned(static_cast<unsigned char>(review.data[offset+1]))<<16)|(unsigned(static_cast<unsigned char>(review.data[offset+2]))<<8)|unsigned(static_cast<unsigned char>(review.data[offset+3]));};
                LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="logo-review-preview.png";asset.hash=sha256(review.data);asset.bytes=review.data.size();asset.width=dimension(16);asset.height=dimension(20);
                live.airline_logo=decode_png(demo,asset,size==800?96:48,size==800?32:18);
                CHECK(live.airline_logo);
            }
            review_logo=live.airline_logo;
            ui::render(c,view);const auto logo_frame=buffer;
            CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
            save(std::string(argv[1])+"/"+std::to_string(size)+"-airline-logo.ppm",c);
            settings.show_airline_logos=false;ui::render(c,view);CHECK(buffer==logo_frame);
            const auto fallback=buffer;settings.show_airline_logos=true;live.airline_logo.reset();ui::render(c,view);CHECK(buffer==fallback);
        }
        auto original_image=live.image;live.image.reset();nav.page=0;
        live.traffic.population.front().aircraft.airline_icao="EFW";
        ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-fallback.ppm",c);
        live.image=original_image;live.traffic.population.front().aircraft.airline_icao="SWR";nav.page=1;
        live.traffic.population.front().aircraft.heading_degrees=0;ui::render(c,view);auto north=buffer;
        live.traffic.population.front().aircraft.heading_degrees=90;ui::render(c,view);CHECK(north!=buffer);
        CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        live.traffic.population.front().aircraft.heading_degrees=45;
        // Geography reaches the round display edge; overlay/touch use the same projection.
        auto saved_map=live.radar_map;auto solid=std::make_shared<MapFrame>();
        auto map_image=allocate_image(size,size);std::fill(map_image->pixels.get(),map_image->pixels.get()+size*size,0x224466ffu);
        solid->image=map_image;solid->loaded=solid->expected=1;solid->viewport=map_viewport(*settings.location,size,size,50);
        live.radar_map=solid;nav.page=1;ui::render(c,view);
        CHECK(c.pixels[4*size+size/2]!=ui::rgb(34,68,102));
        CHECK(c.pixels[(size/2)*size+4]!=ui::rgb(34,68,102));
        CHECK(c.pixels[4*size+size/2]!=ui::background);
        CHECK(c.pixels[0]==ui::background&&buffer.front()==0xabcd&&buffer.back()==0xabcd);
        auto mark=solid->viewport.project(*a.position);
        CHECK(map_image->pixels[0]==0x224466ffu); // Styling must not modify cached map pixels or livery artwork.
        CHECK(c.pixels[static_cast<int>(mark.second+0.5)*size+static_cast<int>(mark.first+0.5)]==ui::accent);
        CHECK(ui::radar_hit(size,settings.radius,live.traffic.population,static_cast<int>(mark.first),static_cast<int>(mark.second),solid.get())==a.icao24);
        CHECK(ui::radar_hit(size,settings.radius,live.traffic.population,0,0,solid.get()).empty());
        auto carto=std::make_shared<MapFrame>(*solid);carto->attribution="© OpenStreetMap contributors, © CARTO";
        const auto previous_style=settings.map_style;
        for(const auto* style:{"positron","voyager","dark-matter"}){
            settings.map_style=style;live.radar_map=carto;ui::render(c,view);
            const auto expected=settings.map_style=="dark-matter"?ui::rgb(51,102,153):ui::rgb(27,54,81);
            CHECK(c.pixels[4*size+size/2]==expected);
            MapViewport shifted=carto->viewport;shifted.left+=1;
            c.clear(0);c.map_image(*carto,shifted,false,carto_brightness(settings.map_style));
            CHECK(c.pixels[(size/2)*size+size/2]==expected);
            carto->fallback=true;ui::render(c,view);
            CHECK(c.pixels[4*size+size/2]!=ui::rgb(34,68,102));carto->fallback=false;
        }
        settings.map_style=previous_style;
        live.radar_map=carto;ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        save(std::string(argv[1])+"/"+std::to_string(size)+"-carto-attribution.ppm",c);
        carto->fallback=true;carto->status="OSM fallback";ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        save(std::string(argv[1])+"/"+std::to_string(size)+"-carto-fallback.ppm",c);
        live.radar_map=saved_map;
        std::string flight="LX2806";view.flight_entry=&flight;
        ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-keyboard.ppm",c);
        int left=size==360?54:160,top=size==360?90:180,w=size==360?42:80,h=size==360?30:60;
        for(int i=0;i<36;++i)CHECK(ui::keyboard_hit(size,left+i%6*w+w/2,top+i/6*h+h/2)=="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[i]);
        CHECK(ui::keyboard_hit(size,0,0)==0);
        for(int i=0;i<3;++i)CHECK(ui::keyboard_hit(size,(size==360?72:190)+(size==360?72:140)*i+10,size==360?290:590)=="!<>"[i]);
        view.flight_entry=nullptr;nav.mode=Mode::tracking;
        live.tracking.record.requested="LX2806";live.tracking.record.state=TrackingState::tracking;live.tracking.record.last=a;live.tracking.record.icao24=a.icao24;live.tracking.status="TRACKING";
        live.tracking.record.last->position=Position{47.46,8.55};live.tracking.record.last->heading_degrees=98;
        live.tracking.airline_logo=review_logo;
        nav.page=0;ui::render(c,view);const auto tracking_with_logo=buffer;live.tracking.airline_logo.reset();ui::render(c,view);CHECK(buffer==tracking_with_logo);
        live.tracking.image=live.image;OfflineMap map(demo);
        live.tracking.map=map.render({47.46,8.55},size==360?Layout::compact:Layout::large,25,1000,[]{return true;});
        if(!live.tracking.map||!live.tracking.map->image){
            // Private SD map packs are optional on clean test hosts. A real
            // pixel-backed fixture is required to test trails and neighbors.
            auto fixture=std::make_shared<MapFrame>();fixture->viewport=map_viewport({47.46,8.55},size,size,50);
            auto image=allocate_image(size,size);CHECK(image);std::fill_n(image->pixels.get(),size*size,0x203a32ff);
            fixture->image=std::move(image);fixture->loaded=fixture->expected=1;live.tracking.map=std::move(fixture);
        }
        auto history=std::make_shared<TrackingTrail>();auto& path=*history;path.key=0x4b1234+1;path.count=3;
        unsigned n=0;for(auto position:{Position{47.4,8.48},Position{47.43,8.52},Position{47.46,8.55}}){auto& point=path.points[n];point.at=1000+n*30000;point.latitude_e7=std::lround(position.latitude*1e7);point.longitude_e7=std::lround(position.longitude*1e7);point.barometric_ft=10000+n*5000;point.flags=trail_height_known;++n;}live.tracking.trail=history;
        view.now=61000;
        for(unsigned page=0;page<3;++page){nav.page=page;ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);save(std::string(argv[1])+"/"+std::to_string(size)+"-tracking"+std::to_string(page)+".ppm",c);}
        nav.page=1;view.tracking_near=true;ui::render(c,view);const auto tracking_trails=buffer;
        {
            // Keep the neighbor below the compact tracking header (y >= 133).
            auto neighbor=a;neighbor.icao24="4b5678";neighbor.position=Position{47.48,8.61};
            auto neighbors=std::make_shared<std::vector<PositionedAircraft>>(std::initializer_list<PositionedAircraft>{{neighbor,5,45}});live.tracking.map_aircraft=neighbors;live.tracking.map_aircraft_contact=view.now;
            settings.tracking_show_other_aircraft=true;ui::render(c,view);CHECK(buffer!=tracking_trails);
            save(std::string(argv[1])+"/"+std::to_string(size)+"-tracking-surroundings.ppm",c);
            settings.tracking_show_other_aircraft=false;ui::render(c,view);CHECK(buffer==tracking_trails);
            settings.tracking_show_other_aircraft=true;(*neighbors)[0].aircraft.icao24=a.icao24;
            ui::render(c,view);CHECK(buffer==tracking_trails); // Never draw a second tracked marker.
            (*neighbors)[0].aircraft.icao24="4b5678";
            (*neighbors)[0].aircraft.on_ground=true;ui::render(c,view);CHECK(buffer==tracking_trails);
            (*neighbors)[0].aircraft.on_ground=false;
            (*neighbors)[0].aircraft.position=Position{49,12};ui::render(c,view);CHECK(buffer==tracking_trails);
            live.tracking.map_aircraft_contact=view.now-90000; // Unsigned clock underflow must not show future data.
            ui::render(c,view);CHECK(buffer==tracking_trails);
            settings.tracking_show_other_aircraft=false;live.tracking.map_aircraft.reset();live.tracking.map_aircraft_contact.reset();
        }
        settings.show_aircraft_trails=false;ui::render(c,view);CHECK(buffer!=tracking_trails);
        settings.show_aircraft_trails=true;settings.altitude_trail_colors=false;ui::render(c,view);CHECK(buffer!=tracking_trails);settings.altitude_trail_colors=true;
        view.now=1000;
        { // Special color is independent of classic/category style in Track-a-Flight.
            const auto saved_settings=settings;const auto saved_last=live.tracking.record.last;
            auto profile=std::make_shared<CatalogIdentity>();profile->special_name="Special tracking fixture";profile->special_categories={"government"};profile->radar_symbol="airliner_heavy";
            live.tracking.record.last->catalog=profile;nav.page=1;
            for(const char* style:{"generic","categories"}){
                settings.radar_symbol_style=style;settings.interest.special_highlights=true;ui::render(c,view);
                CHECK(std::find(c.pixels,c.pixels+size*size,ui::rgb(255,138,0))!=c.pixels+size*size);
                CHECK(std::find(c.pixels,c.pixels+size*size,ui::special_gold)==c.pixels+size*size); // Orange radar badge on both products.
                CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
                save(std::string(argv[1])+"/"+std::to_string(size)+"-tracking-special-"+style+".ppm",c);
                settings.interest.special_highlights=false;ui::render(c,view);
                CHECK(std::find(c.pixels,c.pixels+size*size,ui::rgb(255,138,0))==c.pixels+size*size);
            }
            live.tracking.record.last=saved_last;settings=saved_settings;
        }
        live.tracking.record.candidates={a,a};view.candidate_index=999;ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        nav.mode=Mode::local;view.tracking_near=false;live.trails.reset();
        view.setup=true;ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-setup.ppm",c);
        view.setup_connected=true;view.setup_target="http://192.168.1.23/#location";view.location_setup=true;
        ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-setup-connected.ppm",c);
        view.setup=false;view.location_setup=false;nav.menu_open=true;ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-menu.ppm",c);
        nav.menu_open=false;nav.page=0;
        if(live.selected_route){live.selected_route->destination="LEMD";live.selected_route->destination_iata="MAD";live.selected_route->destination_position={40.4722,-3.5608};live.selected_route->destination_name="Adolfo Suárez Madrid–Barajas International Airport";}
        ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-airport-unicode.ppm",c);
        auto metric=buffer;settings.imperial=true;settings.speed_knots=false;ui::render(c,view);CHECK(metric!=buffer);settings.imperial=false;settings.speed_knots=true;
        nav.page=2;nav.statistics=StatsPage::today;ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-today.ppm",c);
        live.today_available=false;live.today_incomplete=true;ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        nav.page=0;live.traffic.last_attempt_ok=false;view.now=100000;ui::render(c,view);
        live.traffic.population.clear();ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        auto waiting_frame=buffer;live.traffic.last_success=view.now;live.traffic.last_attempt_ok=true;
        ui::render(c,view);auto clear_en=buffer;CHECK(buffer!=waiting_frame);
        save(std::string(argv[1])+"/"+std::to_string(size)+"-clear-en.ppm",c);
        settings.language="de";ui::render(c,view);CHECK(buffer!=clear_en);
        save(std::string(argv[1])+"/"+std::to_string(size)+"-clear-de.ppm",c);
        nav.menu_open=true;ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-menu-de.ppm",c);nav.menu_open=false;
        view.setup=true;ui::render(c,view);save(std::string(argv[1])+"/"+std::to_string(size)+"-setup-de.ppm",c);view.setup=false;
        settings.language="en";live.traffic.last_attempt_ok=false;ui::render(c,view);CHECK(buffer!=clear_en);
        CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        c.rect(-5,-5,20,20,0);c.text(-100,0,std::string(200,'W'),3,0xffff,100);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        auto rgba=allocate_image(2,2);rgba->pixels[0]=0xff0000ff;rgba->pixels[1]=0xffffff00;
        rgba->pixels[2]=0x00ff0080;rgba->pixels[3]=0x0000ffff;
        c.clear(0);c.image(size/2,size/2,*rgba);
        CHECK(c.pixels[(size/2)*size+size/2]==0xf800&&c.pixels[(size/2)*size+size/2+1]==0);
        CHECK(c.pixels[(size/2+1)*size+size/2]!=0&&c.pixels[(size/2+1)*size+size/2]!=0x07e0);
        c.image(-1,-1,*rgba);c.image(size-1,size-1,*rgba);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        ui::render_transfer(c,{TransferPhase::receiving,41943040,104857600});save(std::string(argv[1])+"/"+std::to_string(size)+"-installing.ppm",c);const auto usb_frame=buffer;
        ui::render_transfer(c,{TransferPhase::receiving,41943040,104857600},false);CHECK(buffer!=usb_frame);
        ui::render_transfer(c,{TransferPhase::receiving,1048576,1048576});const auto received_frame=buffer;
        ui::render_transfer(c,{TransferPhase::verifying,1048576,1048576,7,10});CHECK(buffer!=received_frame);const auto verifying_frame=buffer;
        ui::render_transfer(c,{TransferPhase::complete,1048576,1048576});CHECK(buffer!=received_frame&&buffer!=verifying_frame);
        ui::render_transfer(c,{TransferPhase::failed,524288,1048576});CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
        CHECK(ui::radar_hit(size,settings.radius,{},size/2,size/2).empty());
        std::vector<PositionedAircraft> center={{a,0,0}};CHECK(ui::radar_hit(size,settings.radius,center,size/2,size/2)=="4b1234");
        {
            Settings tap_settings;tap_settings.radius=settings.radius;
            LiveSnapshot tap_live;tap_live.traffic.population=center;
            Navigation tap_nav;tap_nav.mode=Mode::local;tap_nav.page=1;
            ui::select_radar_marker(tap_nav,tap_settings,tap_live,1000,size/2,size/2,size);
            CHECK(tap_nav.page==0&&tap_nav.selected_icao24==a.icao24&&tap_nav.manual_selection(1001));
            tap_nav.page=1;
            ui::select_radar_marker(tap_nav,tap_settings,tap_live,2000,0,0,size);
            CHECK(tap_nav.page==1); // Empty radar taps do not change screens.
            auto other=a;other.icao24="abcdef";tap_live.radar_population={{other,0,0}};
            ui::select_radar_marker(tap_nav,tap_settings,tap_live,3000,size/2,size/2,size);
            CHECK(tap_nav.page==0&&tap_nav.selected_icao24==other.icao24);
            tap_live.selected_aircraft=center.front();tap_live.selected_icao24=a.icao24;
            tap_live.image=rgba;tap_live.selected_route=Route{};tap_live.selected_contact=12;
            ui::prepare_aircraft_details(tap_live,other.icao24);
            CHECK(tap_live.selected_aircraft&&tap_live.selected_aircraft->aircraft.icao24==other.icao24);
            CHECK(!tap_live.image&&!tap_live.selected_route&&!tap_live.selected_contact);
            tap_live.image=rgba;ui::prepare_aircraft_details(tap_live,other.icao24);
            CHECK(tap_live.image==rgba); // Worker-prepared matching artwork is preserved.
            ui::prepare_aircraft_details(tap_live,"ffffff");
            CHECK(!tap_live.selected_aircraft&&!tap_live.image&&!tap_live.selected_route);
        }
        if(size==360){
            nav.page=0;settings.aircraft_selection=SelectionMode::interesting;
            live.traffic.population={{a,1,45}};live.selected_aircraft=live.traffic.population.front();ui::render(c,view);
            CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);save(std::string(argv[1])+"/360-interesting.ppm",c);
            nav.page=1;live.look_outside=live.traffic.population.front();live.traffic.last_success=view.now;ui::render(c,view);
            CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);save(std::string(argv[1])+"/360-look-outside.ppm",c);
        }
        { // Geometry is shared by both products; all eight shapes remain distinct.
            const auto keep_live=live;const auto keep_nav=nav;const auto keep_settings=settings;
            std::vector<std::vector<std::uint16_t>> symbols;
            nav.mode=Mode::local;nav.page=1;live.look_outside.reset();settings.interest.look_outside=false;
            auto profile=std::make_shared<CatalogIdentity>();auto aircraft=a;aircraft.type_icao="ZZZZ";aircraft.catalog=profile;aircraft.heading_degrees=0;
            for(unsigned category=0;category<8;++category){
                profile->radar_symbol=radar_categories[category].id;live.radar_population={{aircraft,1,90}};live.traffic.population=live.radar_population;
                ui::render(c,view);symbols.push_back(buffer);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
                save(std::string(argv[1])+"/"+std::to_string(size)+"-radar-"+radar_categories[category].id+".ppm",c);
            }
            for(unsigned i=0;i<8;++i)for(unsigned j=i+1;j<8;++j)CHECK(symbols[i]!=symbols[j]);
            // Map style affects tip contrast, not classification or geometry.
            profile->radar_symbol="airliner_standard";
            auto contrast_map=std::make_shared<MapFrame>(*live.radar_map);contrast_map->fallback=false;live.radar_map=contrast_map;
            settings.map_style="positron";live.radar_population={{aircraft,1,90}};ui::render(c,view);const auto light_symbol=buffer;
            settings.map_style="dark-matter";ui::render(c,view);CHECK(buffer!=light_symbol);
            CHECK(std::find(buffer.begin(),buffer.end(),ui::rgb(168,183,190))!=buffer.end());
            profile->special_name="Contrast fixture";profile->special_categories={"government"};settings.interest.special_highlights=true;
            ui::render(c,view);CHECK(std::find(buffer.begin(),buffer.end(),ui::rgb(255,201,112))!=buffer.end());
            contrast_map->fallback=true;settings.map_style="positron";ui::render(c,view);
            CHECK(std::find(buffer.begin(),buffer.end(),ui::rgb(255,201,112))!=buffer.end());
            profile->special_name.clear();profile->special_categories.clear();
            aircraft.heading_degrees=90;live.radar_population={{aircraft,1,90}};ui::render(c,view);CHECK(buffer!=symbols[7]);
            // A validated SD outline takes precedence; missing outlines retain categories.
            aircraft.heading_degrees=0;profile->radar_symbol="airliner_standard";
            profile->radar_points={{0,-95},{20,-20},{90,30},{15,15},{25,85},{0,65},{-25,85},{-15,15},{-90,30},{-20,-20}};
            live.radar_population={{aircraft,1,90}};ui::render(c,view);const auto exact_shape=buffer;
            profile->radar_symbol="small_aircraft";ui::render(c,view);CHECK(buffer==exact_shape);
            profile->radar_points.clear();ui::render(c,view);CHECK(buffer!=exact_shape);
            // Balloon/airship category and SD outlines do not follow reported heading.
            // Ordinary aircraft still rotate; compare complete production radar frames.
            for(const auto type:{"Balloon","Airship"})for(bool outline:{false,true}){
                profile->radar_symbol.clear();profile->radar_assignment_present=true;profile->aircraft_type=type;
                if(outline)profile->radar_points={{0,-95},{65,-35},{45,45},{15,65},{15,95},{-15,95},{-15,65},{-45,45},{-65,-35}};
                aircraft.heading_degrees=0;live.radar_population={{aircraft,1,90}};ui::render(c,view);const auto upright=buffer;
                for(int heading:{45,90,180,270}){
                    aircraft.heading_degrees=heading;live.radar_population={{aircraft,1,90}};ui::render(c,view);CHECK(buffer==upright);
                }
                profile->radar_points.clear();
            }
            profile->aircraft_type.clear();profile->radar_symbol="airliner_standard";
            aircraft.heading_degrees=0;live.radar_population={{aircraft,1,90}};ui::render(c,view);const auto north=buffer;
            aircraft.heading_degrees=90;live.radar_population={{aircraft,1,90}};ui::render(c,view);CHECK(buffer!=north);
            CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
            save(std::string(argv[1])+"/"+std::to_string(size)+"-aircraft-shapes.ppm",c);
            live=keep_live;nav=keep_nav;settings=keep_settings;
        }
        { // Special metadata uses the existing screens, with independently switchable gold marks.
            const auto saved_live=live;const auto saved_nav=nav;const auto saved_settings=settings;
            auto profile=std::make_shared<CatalogIdentity>();profile->special_name="Synthetic Special Aircraft";profile->special_short_name="Test paint";
            profile->special_categories={"special_livery","historic"};profile->special_summary="Synthetic test description";
            for(unsigned i=0;i<35;++i)profile->special_description+="A documented synthetic aircraft. ";
            auto marked=a;marked.catalog=profile;marked.position=Position{47.47,8.56};
            live.traffic.population={{marked,1,45}};live.selected_aircraft=live.traffic.population.front();live.selected_icao24=marked.icao24;
            live.radar_population=live.traffic.population;live.look_outside.reset();settings.interest.look_outside=false;settings.interest.special_highlights=true;nav.mode=Mode::local;nav.page=0;
            ui::render(c,view);CHECK(std::find(c.pixels,c.pixels+size*size,ui::accent)!=c.pixels+size*size);
            CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);save(std::string(argv[1])+"/"+std::to_string(size)+"-special.ppm",c);
            settings.interest.special_highlights=false;ui::render(c,view);CHECK(std::find(c.pixels,c.pixels+size*size,ui::special_gold)==c.pixels+size*size);
            settings.interest.special_highlights=true;nav.page=1;ui::render(c,view);CHECK(std::find(c.pixels,c.pixels+size*size,ui::rgb(255,138,0))!=c.pixels+size*size);
            const double distance=double(size/2)/static_cast<unsigned>(settings.radius),angle=45*3.141592653589793/180;
            CHECK(ui::radar_hit(size,settings.radius,live.traffic.population,size/2+std::lround(std::sin(angle)*distance),size/2-std::lround(std::cos(angle)*distance))==marked.icao24);
            if(size==800){view.special_details=&marked;view.special_detail_page=0;ui::render(c,view);const auto first=buffer;
                CHECK(ui::special_detail_pages(marked)>1);save(std::string(argv[1])+"/800-special-details.ppm",c);
                view.special_detail_page=1;ui::render(c,view);CHECK(buffer!=first&&buffer.front()==0xabcd&&buffer.back()==0xabcd);view.special_details=nullptr;view.special_detail_page=0;}
            live=saved_live;nav=saved_nav;settings=saved_settings;
        }
        if(size==360){ // Render the same published Air Force One example with the compact layout.
            const auto keep_live=live;const auto keep_nav=nav;const auto keep_settings=settings;
            auto profile=std::make_shared<CatalogIdentity>();profile->aircraft_name="Boeing 747-200";profile->airline_name="United States - Air Force";
            profile->special_name=special_example::name;profile->special_short_name=special_example::short_name;profile->special_description=special_example::description;profile->special_summary=special_example::summary;profile->special_categories={"government"};
            Aircraft aircraft;aircraft.icao24="adfdf9";aircraft.registration="92-9000";aircraft.type_icao="B742";aircraft.catalog=profile;
            live.selected_aircraft=PositionedAircraft{aircraft,std::numeric_limits<double>::quiet_NaN(),0};live.selected_icao24=aircraft.icao24;live.selected_route.reset();live.look_outside.reset();
            DirectoryFiles source(argv[1]);LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="special-example.png";asset.hash=special_example::image_hash;asset.width=640;asset.height=162;asset.bytes=79184;
            live.image=decode_png(source,asset,300,70);
            nav.mode=Mode::local;nav.page=0;settings.interest.look_outside=false;settings.interest.special_highlights=true;
            ui::SpecialViewState state;state.reset(aircraft.icao24);view.special_view=&state;
            ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
            const auto information=buffer;
            save(std::string(argv[1])+"/360-special-air-force-one.ppm",c);
            // Flight values cannot affect the information page.
            live.selected_aircraft->distance=12;live.selected_aircraft->aircraft.altitude_ft=10000;
            ui::render(c,view);CHECK(buffer==information);
            live.selected_aircraft->distance=std::numeric_limits<double>::quiet_NaN();live.selected_aircraft->aircraft.altitude_ft.reset();
            CHECK(!ui::special_view_touch(state,aircraft,Gesture::left,180,180,360)&&state.page==0);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,180,180,360)&&state.page==1);
            ui::render(c,view);const auto details=buffer;CHECK(details!=information);
            CHECK(std::equal(information.begin()+1,information.begin()+1+360*205,details.begin()+1));
            save(std::string(argv[1])+"/360-special-air-force-one-flight-details.ppm",c);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,180,180,360)&&state.page==0);
            settings.interest.special_highlights=false;ui::render(c,view);CHECK(buffer==information);
            live.tracking.record.last=aircraft;live.tracking.record.candidates.clear();nav.mode=Mode::tracking;
            live.tracking.image=live.image;ui::render(c,view);CHECK(buffer!=information); // Tracking uses its own flight screen.
            state.reset("other-aircraft");CHECK(state.page==0);
            view.special_view=nullptr;
            live=keep_live;nav=keep_nav;settings=keep_settings;
        }
        if(size==800){
            const auto keep_live=live;const auto keep_nav=nav;const auto keep_settings=settings;
            auto profile=std::make_shared<CatalogIdentity>();profile->aircraft_name="Boeing 747-200";profile->airline_name="United States - Air Force";
            profile->special_name=special_example::name;profile->special_short_name=special_example::short_name;profile->special_description=special_example::description;profile->special_summary=special_example::summary;profile->special_categories={"government"};
            Aircraft aircraft;aircraft.icao24="adfdf9";aircraft.registration="92-9000";aircraft.type_icao="B742";aircraft.catalog=profile;
            live.selected_aircraft=PositionedAircraft{aircraft,std::numeric_limits<double>::quiet_NaN(),0};live.selected_icao24=aircraft.icao24;live.selected_route.reset();
            DirectoryFiles source(argv[1]);LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="special-example.png";asset.hash=special_example::image_hash;asset.width=640;asset.height=162;asset.bytes=79184;
            live.image=decode_png(source,asset,640,180); // Optional local published PNG fixture; fallback remains tested.
            nav.mode=Mode::local;nav.page=0;settings.interest.special_highlights=false;settings.interest.special_priority=SpecialPriority::off;
            ui::SpecialViewState state;state.reset(aircraft.icao24);view.special_view=&state;
            ui::render(c,view);const auto page_one=buffer;save(std::string(argv[1])+"/800-special-information.ppm",c);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,326,68)&&state.page==0&&!state.tooltip.empty());
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,400,500)&&state.tooltip.empty()&&state.page==0);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,400,660)&&state.full_text);ui::render(c,view);save(std::string(argv[1])+"/800-special-full-text.ppm",c);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::up,400,500)&&state.text_offset==5);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,400,500)&&!state.full_text&&state.page==0);
            CHECK(ui::special_view_touch(state,aircraft,Gesture::tap,400,710)&&state.page==1);ui::render(c,view);save(std::string(argv[1])+"/800-special-flight-details.ppm",c);
            CHECK(std::equal(page_one.begin()+1,page_one.begin()+1+800*390,buffer.begin()+1)); // Identical header and livery pixels.
            CHECK(buffer!=page_one&&buffer.front()==0xabcd&&buffer.back()==0xabcd);
            state.reset("new-aircraft");CHECK(state.page==0&&state.tooltip.empty()&&!state.full_text);
            view.special_view=nullptr;live=keep_live;nav=keep_nav;settings=keep_settings;
        }
        if(size==800){
            settings.location=Position{47.46,8.55};a.position=Position{47.47,8.56};a.altitude_ft=3000;a.seen_seconds=2;
            live.traffic.population={{a,1,45}};live.radar_population=live.traffic.population;live.look_outside=live.traffic.population.front();
            live.traffic.last_success=6000;nav.page=1;nav.selected_icao24=a.icao24;view.now=6000;
            // This regression must run on a clean checkout without demo-sd.
            DirectoryFiles preview_files(argv[1]);const auto preview_png=preview_files.read("rgba.png",1024);
            CHECK(preview_png.status==ReadStatus::ok);
            LiveryResult preview_asset;preview_asset.status=LiveryStatus::exact;preview_asset.path="rgba.png";
            preview_asset.hash=sha256(preview_png.data);preview_asset.bytes=preview_png.data.size();preview_asset.width=preview_asset.height=2;
            live.look_outside_livery=preview_asset;live.look_outside_image=decode_png(preview_files,preview_asset,360,98);
            CHECK(live.look_outside_image);
            CHECK(ui::look_outside_active(settings,live,view.now));
            ui::render(c,view);const auto exact_preview=buffer;
            live.look_outside_livery.status=LiveryStatus::silhouette;ui::render(c,view);
            CHECK(buffer==exact_preview); // Same verified fallback visible in the popup.
            live.look_outside_livery.status=LiveryStatus::invalid;ui::render(c,view);
            CHECK(buffer==exact_preview); // Retired Mini popup never overlays the radar.
            const auto unavailable_preview=buffer;
            for(auto status:{LiveryStatus::missing,LiveryStatus::unavailable}){
                live.look_outside_livery.status=status;ui::render(c,view);CHECK(buffer==unavailable_preview);
            }
            live.look_outside_livery=preview_asset;
            const auto priority_selected=live.selected_aircraft;
            auto priority_profile=std::make_shared<CatalogIdentity>();priority_profile->special_name="Special";priority_profile->special_categories={"government"};
            auto priority_aircraft=a;priority_aircraft.catalog=priority_profile;
            live.selected_aircraft=PositionedAircraft{priority_aircraft,1,45};
            settings.interest.special_enabled=true;settings.interest.special_all=true;
            const auto saved_priority=settings.interest.special_priority;
            for(auto priority:{SpecialPriority::low,SpecialPriority::medium,SpecialPriority::high}){settings.interest.special_priority=priority;CHECK(!ui::look_outside_active(settings,live,view.now));CHECK(!ui::look_outside_hit(settings,live,view.now,200,500));}
            settings.interest.special_priority=SpecialPriority::off;CHECK(ui::look_outside_active(settings,live,view.now));
            settings.interest.special_priority=saved_priority;live.selected_aircraft=priority_selected;
            CHECK(!ui::look_outside_hit(settings,live,view.now,200,500));
            CHECK(!ui::look_outside_hit(settings,live,view.now,200,700));
            auto other=a;other.icao24="abcdef";other.callsign="OTHER";other.position=Position{47.465,8.545};
            live.radar_population.push_back({other,2,180});
            MapExploration exploration;exploration.configure(*settings.location,settings.radius,10,0);exploration.pan(80,40,size,500);view.exploration=&exploration;
            ui::render(c,view);CHECK(buffer.front()==0xabcd&&buffer.back()==0xabcd);
            const auto focused=buffer;
            live.radar_population.pop_back();ui::render(c,view);CHECK(buffer!=focused); // Look Outside never hides other traffic.
            save(std::string(argv[1])+"/800-exploration.ppm",c);
            settings.interest.look_outside=false;CHECK(!ui::look_outside_active(settings,live,view.now));
            CHECK(!ui::look_outside_hit(settings,live,view.now,200,500));ui::render(c,view);CHECK(buffer!=focused);
            settings.interest.look_outside=true;CHECK(!ui::look_outside_active(settings,live,43501));
            view.exploration=nullptr;live.radar_map=solid;
            map_image->pixels[220*size+450]=0x789abcffu;
            ui::render(c,view);const auto softened=c.pixels[220*size+400];
            CHECK(softened!=ui::background&&softened!=c.pixels[220*size+450]);
            settings.interest.look_outside=false;ui::render(c,view);CHECK(softened==c.pixels[220*size+400]);
            CHECK(map_image->pixels[220*size+450]==0x789abcffu);
            const auto previous_style=settings.map_style;
            for(const auto* style:{"positron","voyager","dark-matter"}){
                settings.map_style=style;settings.interest.look_outside=true;ui::render(c,view);
                const auto expected=settings.map_style=="dark-matter"?ui::rgb(51,102,153):ui::rgb(27,54,81);
                CHECK(c.pixels[220*size+400]==expected);
                settings.interest.look_outside=false;ui::render(c,view);
                CHECK(c.pixels[220*size+400]==expected);
            }
            settings.map_style=previous_style;
            settings.interest.look_outside=true;live.radar_map=saved_map;view.exploration=&exploration;
            MapFrame projected;projected.viewport=exploration.viewport(size);auto point=projected.viewport.project(*a.position);
            CHECK(ui::radar_hit(size,exploration.radius(),live.radar_population,std::lround(point.first),std::lround(point.second),&projected)==a.icao24);
            auto overlap=a;overlap.icao24="abcdef";overlap.position=Position{47.471,8.56};
            auto op=projected.viewport.project(*overlap.position);
            CHECK(ui::radar_hit(size,exploration.radius(),{{a,1,45},{overlap,1,45}},std::lround(op.first),std::lround(op.second),&projected)==overlap.icao24);
            view.exploration=nullptr;
        }
    }
    std::cout<<checks<<" UI checks passed\n";
}
