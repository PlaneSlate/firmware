#include "planeslate/plus_ui.hpp"
#include <cstdlib>
#include <filesystem>
#include "planeslate/directory_files.hpp"
#include <fstream>
#include <iostream>
using namespace planeslate;
unsigned checks=0;
#define CHECK(value) do{++checks;if(!(value)){std::cerr<<"Failed line "<<__LINE__<<": "<<#value<<'\n';std::exit(1);}}while(false)
void save(const std::string& path,const ui::Canvas& c){
    std::ofstream file(path,std::ios::binary);file<<"P6\n"<<c.width<<' '<<c.height<<"\n255\n";
    for(unsigned i=0;i<c.width*c.height;++i){const auto p=c.pixels[i];const unsigned char color[]={static_cast<unsigned char>(((p>>11)&31)*255/31),static_cast<unsigned char>(((p>>5)&63)*255/63),static_cast<unsigned char>((p&31)*255/31)};file.write(reinterpret_cast<const char*>(color),3);}
}
int main(int argc,char** argv){
    CHECK(argc==2);const std::string output=argv[1];
    // Each card's four interior corners and centre must invoke the same
    // established action. Gutters and the outside of the screen are inert.
    for(int action=0;action<11;++action){
        const int x=action<8?28+action%2*622:28+(action-8)*418,y=action<8?116+action/2*112:602;
        const int w=action<8?602:388,h=action<8?96:72;
        for(const auto p:std::array<std::pair<int,int>,5>{{{x,y},{x+w-1,y},{x,y+h-1},{x+w-1,y+h-1},{x+w/2,y+h/2}}})CHECK(ui::plus_settings_hit(p.first,p.second)==action);
    }
    CHECK(ui::plus_settings_hit(40,40)==10);CHECK(ui::plus_settings_hit(640,200)==-1);CHECK(ui::plus_settings_hit(1280,700)==-1);CHECK(ui::plus_settings_hit(-1,200)==-1);CHECK(ui::plus_settings_hit(400,580)==-1);
    CHECK(ui::plus_settings_hit(120,40)==-1);
    for(int y=116;y<548;++y)for(int x=630;x<650;++x)CHECK(ui::plus_settings_hit(x,y)==-1);
    for(int y:{220,332,444,580,690})for(int x=28;x<1252;++x)CHECK(ui::plus_settings_hit(x,y)==-1);
    for(int x:{430,846})for(int y=602;y<674;++y)CHECK(ui::plus_settings_hit(x,y)==-1);
    for(unsigned rotation:{0u,180u})for(int action=0;action<11;++action){
        const int x=action<8?28+action%2*622+301:28+(action-8)*418+194,y=action<8?116+action/2*112+48:638;
        ports::TouchSample sample{};sample.x=rotation?1279-x:x;sample.y=rotation?719-y:y;
        sample=ui::plus_orient_touch(sample,rotation);CHECK(ui::plus_settings_hit(sample.x,sample.y)==action);
    }
    Settings settings;settings.display_theme="light";settings.location=Position{47.45,8.55};settings.brightness=80;settings.auto_rotate=true;
    Navigation navigation;navigation.menu_open=true;LiveSnapshot live;ui::View view{settings,navigation,live,1000,false,{}};ui::PlusControls controls;
    std::vector<std::uint16_t> guard(1280*720+2,0xbeef);ui::Canvas c(guard.data()+1,1280,720);
    for(const auto& language:{"en","de"}){
        settings.language=language;ui::render_plus(c,view,controls,nullptr);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);
        CHECK(c.pixels[640*1280+900]==c.color(ui::accent));save(output+"/plus-settings-"+language+".ppm",c);
    }
    settings.location.reset();settings.imperial=true;settings.speed_knots=true;settings.auto_rotate=false;settings.screen_rotation=180;settings.brightness=100;navigation.mode=Mode::tracking;
    ui::render_plus(c,view,controls,nullptr);save(output+"/plus-settings-tracking.ppm",c);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);
    settings.display_theme="dark";ui::render_plus(c,view,controls,nullptr);save(output+"/plus-settings-dark.ppm",c);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);
    // Exercise the exact mutation helper used by the on-device settings handler.
    Settings value;value.ssid="settings-regression";value.password="preserved-test-value";value.location=Position{47.45,8.55};value.tracking_flight="SWR92";value.mode=Mode::tracking;
    value.brightness=95;CHECK(ui::plus_settings_update(5,value)&&value.brightness==100);CHECK(ui::plus_settings_update(5,value)&&value.brightness==20);
    value.brightness=0;CHECK(ui::plus_settings_update(5,value)&&value.brightness==20);
    std::filesystem::create_directories(output+"/settings-store");DirectoryFiles files(output+"/settings-store");AtomicStore atomic(files);SettingsStore store(atomic);
    for(unsigned action=2;action<8;++action){const auto before=value;CHECK(ui::plus_settings_update(action,value));CHECK(store.save(value));Settings loaded;CHECK(store.load(loaded)==ReadStatus::ok);
        CHECK(loaded.ssid==before.ssid);CHECK(loaded.password==before.password);CHECK(loaded.location);CHECK(std::abs(loaded.location->latitude-before.location->latitude)<1e-6&&std::abs(loaded.location->longitude-before.location->longitude)<1e-6);
        CHECK(loaded.mode==value.mode&&loaded.tracking_flight==value.tracking_flight);
        CHECK(loaded.radius==value.radius&&loaded.imperial==value.imperial&&loaded.speed_knots==value.speed_knots&&loaded.brightness==value.brightness&&loaded.screen_rotation==value.screen_rotation&&loaded.auto_rotate==value.auto_rotate);value=loaded;
    }
    const auto unchanged=value;for(unsigned action:{0u,1u,8u,9u,10u,99u}){CHECK(!ui::plus_settings_update(action,value));CHECK(value.ssid==unchanged.ssid&&value.brightness==unchanged.brightness);}
    for(Mode mode:{Mode::local,Mode::tracking})for(unsigned page=0;page<6;++page)for(auto point:std::array<std::pair<int,int>,2>{{{40,40},{1058,638}}}){
        navigation.mode=mode;navigation.page=page;navigation.selected_icao24="abc123";navigation.menu_open=true;
        CHECK(ui::plus_settings_hit(point.first,point.second)==10);navigation.close_menu(2000);
        CHECK(!navigation.menu_open&&navigation.page==page&&navigation.mode==mode&&navigation.selected_icao24=="abc123");
    }
    navigation.menu_open=true;navigation.close_menu(3000);navigation.sleep(3000);CHECK(navigation.display_sleeping());
    navigation=Navigation{};navigation.menu_open=true;
    for(unsigned i=0;i<8;++i){settings.language=i%2?"de":"en";settings.display_theme=i<6?"light":"dark";settings.imperial=bool(i&2);settings.speed_knots=bool(i&1);settings.auto_rotate=bool(i&1);settings.screen_rotation=i&4?180:0;settings.brightness=std::array<unsigned,4>{{0,20,80,100}}[i%4];settings.location=i&1?std::nullopt:std::optional<Position>{{47.45,8.55}};navigation.mode=i&1?Mode::tracking:Mode::local;
        ui::render_plus(c,view,controls,nullptr);CHECK(guard.front()==0xbeef&&guard.back()==0xbeef);save(output+"/plus-settings-case-"+std::to_string(i)+".ppm",c);
    }
    // Round-device action coordinates keep their original meaning.
    CHECK(ui::menu_hit(800,200,165)==0);CHECK(ui::menu_hit(360,100,60)==0);
    std::cout<<checks<<" Plus settings checks passed\n";
}
