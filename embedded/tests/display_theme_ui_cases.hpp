#pragma once
void display_theme_ui_cases(const std::string& output){
    for(unsigned width:{360u,800u,1280u}){
        const auto height=width==1280?720u:width;
        std::vector<std::uint16_t> guarded(width*height+2,0xbeef),aux(1280*720);
        ui::Canvas c(guarded.data()+1,width,height);c.round=width!=1280;
        Settings settings;settings.location=Position{47.45,8.55};settings.observer_elevation_m=420;settings.sky_enabled=true;settings.weather_enabled=true;settings.clock_enabled=true;
        Navigation nav;LiveSnapshot live;live.traffic.last_success=1000;live.traffic.last_attempt_ok=true;live.today_available=true;live.now.aircraft_count=12;live.now.airlines=9;live.now.nearest_km=1.7;live.now.highest_ft=39000;live.now.fastest_kt=467;live.today.unique_aircraft=130;live.today.unique_airlines=55;live.today.unique_types=38;
        ui::View view{settings,nav,live,2000,false,{}};view.setup_connected=true;ui::PlusControls controls;
        auto paint=[&]{if(width==1280)ui::render_plus(c,view,controls,aux.data());else ui::render(c,view);CHECK(guarded.front()==0xbeef&&guarded.back()==0xbeef);};
        for(unsigned page:{0u,1u,2u,3u,4u,5u}){
            if(width==360&&page==5)continue;
            nav.page=page;settings.display_theme="dark";paint();const auto dark=guarded;
            settings.display_theme="light";paint();CHECK(c.light&&guarded!=dark);
            save(output+"/theme-"+std::to_string(width)+"-"+std::to_string(page)+"-light.ppm",c);
            settings.display_theme="dark";paint();CHECK(guarded==dark);
        }
        nav.page=0;nav.menu_open=true;settings.display_theme="light";paint();save(output+"/theme-"+std::to_string(width)+"-menu.ppm",c);nav.menu_open=false;
        // Retained split-flap pixels must be repainted on a theme switch.
        ui::ClockAnimation animation;std::tm time{};time.tm_year=126;time.tm_mon=10;time.tm_mday=5;time.tm_hour=11;time.tm_min=59;time.tm_wday=4;
        nav.page=3;view.clock_time=time;view.clock_animation=&animation;settings.display_theme="dark";
        CHECK(ui::update_clock_animation(animation,settings,time,true,1000,width));paint();
        settings.display_theme="light";CHECK(ui::update_clock_animation(animation,settings,time,true,1040,width));CHECK(!animation.painted);paint();CHECK(c.pixels[height/2*width+2]==ui::rgb(245,247,242));
        // UI-coloured source pixels, pure white, and alpha retain their source values.
        auto image=allocate_image(4,1);const std::uint32_t art[]={0x08181bff,0xe8f1e8ff,0xcaF469ff,0xff000080};
        std::copy(art,art+4,image->pixels.get());c.light=true;c.clear(ui::background);c.image(width/2-2,height/2,*image);
        CHECK(c.pixels[height/2*width+width/2-2]==ui::background);CHECK(c.pixels[height/2*width+width/2-1]==ui::white);CHECK(c.pixels[height/2*width+width/2]==ui::accent);
        const auto light_alpha=c.pixels[height/2*width+width/2+1];c.light=false;c.clear(ui::rgb(245,247,242));c.image(width/2-2,height/2,*image);CHECK(c.pixels[height/2*width+width/2+1]==light_alpha);
        // QR quiet zones stay white in either theme.
        settings.display_theme="light";view.setup=true;paint();
        CHECK(std::find(c.pixels,c.pixels+width*height,0xffff)!=c.pixels+width*height);
    }
}
