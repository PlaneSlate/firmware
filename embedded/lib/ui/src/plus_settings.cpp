#include "planeslate/plus_ui.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace planeslate::ui {
namespace {
struct SettingsBox {
    int x,y,w,h;
    bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
SettingsBox settings_box(unsigned action){
    if(action<8)return {28+int(action%2)*622,116+int(action/2)*112,602,96};
    return {28+int(action-8)*418,602,388,72};
}
void settings_card(Canvas& c,SettingsBox b,bool selected=false){
    const auto fill=selected?accent:background;
    // Thin rounded outlines share the existing theme palette.
    constexpr int radius=10;
    for(int y=0;y<b.h;++y){
        const int dy=y<radius?radius-y:y>=b.h-radius?y-(b.h-radius-1):0;
        const int inset=dy?radius-int(std::sqrt(std::max(0,radius*radius-dy*dy))):0;
        c.rect(b.x+inset,b.y+y,b.w-2*inset,1,fill);
        c.pixel(b.x+inset,b.y+y,selected?accent:grid);
        c.pixel(b.x+b.w-inset-1,b.y+y,selected?accent:grid);
    }
    c.line(b.x+radius,b.y,b.x+b.w-radius-1,b.y,selected?accent:grid);
    c.line(b.x+radius,b.y+b.h-1,b.x+b.w-radius-1,b.y+b.h-1,selected?accent:grid);
}
void settings_chevron(Canvas& c,int x,int y){c.line(x,y-7,x+7,y,muted);c.line(x+7,y,x,y+7,muted);}
SettingsBox mode_box(unsigned i){return {300,148+int(i)*100,680,76};}
constexpr int screen_left=916,screen_width=340,screen_top=62,screen_row=51;
ScreenPages screen_menu_pages(const View& v){
    ScreenPages pages;
    const auto mode=v.navigation.mode;
    if(mode==Mode::airport)return selected_screen_pages(v.settings,mode,1280);
    if(mode==Mode::tracking){
        for(unsigned i=0;i<tracking_page_count(v.live.tracking);++i)pages.pages[pages.count++]=i;
        return pages;
    }
    for(unsigned i:{0u,1u,2u,4u,5u,6u,today_over_page,3u}){
        if((i==4&&!v.settings.weather_enabled)||(i==5&&!v.settings.sky_enabled)||(i==today_over_page&&!v.settings.today_over_enabled))continue;
        pages.pages[pages.count++]=i;
    }
    return pages;
}
int menu_settings_y(unsigned count){return screen_top+int(count)*screen_row+21;}
}

int plus_screen_menu_hit(const View& v,int x,int y){
    if(x<screen_left||x>=screen_left+screen_width)return -1;
    const auto pages=screen_menu_pages(v);
    if(y>=screen_top&&y<screen_top+int(pages.count)*screen_row)return int(pages[(y-screen_top)/screen_row]);
    const int top=menu_settings_y(pages.count);
    if(y>=top&&y<top+screen_row)return plus_screen_menu_settings;
    if(v.navigation.mode==Mode::local&&y>=top+screen_row&&y<top+2*screen_row)return plus_screen_menu_hold;
    return -1;
}

void render_plus_screen_menu(Canvas& c,const View& v,const PlusControls& controls){
    if(!controls.menu)return;
    const auto pages=screen_menu_pages(v);
    const auto mode=v.navigation.mode;
    const bool local=mode==Mode::local,de=c.german;
    const int settings_y=menu_settings_y(pages.count),end=settings_y+(local?2:1)*screen_row;
    settings_card(c,{screen_left,8,screen_width,end-8});
    c.text(screen_left+18,23,de?"Bildschirme":"Screens",1,muted,230,false);
    c.line(1197,23,1211,37,muted);c.line(1211,23,1197,37,muted);
    const char* local_en[]={"Aircraft","Radar","Statistics","Clock","Weather","Sky View","Nearby"};
    const char* local_de[]={"Flugzeug","Radar","Statistik","Uhr","Wetter","Himmelsansicht","In der Nähe"};
    const char* airport_en[]={"","Airport Map","Observed Movements","Clock","Airport Weather"};
    const char* airport_de[]={"","Flughafenkarte","Beobachtete Bewegungen","Uhr","Flughafenwetter"};
    const char* tracking_en[]={"Flight","Route","Destination"};
    const char* tracking_de[]={"Flug","Route","Ziel"};
    const auto labels=local?(de?local_de:local_en):mode==Mode::airport?(de?airport_de:airport_en):(de?tracking_de:tracking_en);
    for(unsigned i=0;i<pages.count;++i){
        const unsigned page=pages[i];const int y=screen_top+int(i)*screen_row;
        const unsigned current=local&&v.navigation.clock_active(v.now)?3:v.navigation.page;
        const bool active=page==current;
        if(active)c.rect(screen_left+1,y,3,screen_row,accent);
        c.text(screen_left+18,y+13,page==today_over_page?(de?"Heute über …":"Today over …"):labels[page],1,active?accent:white,screen_width-58,false);
        c.line(screen_left+18,y+screen_row-1,screen_left+screen_width-18,y+screen_row-1,grid);
    }
    c.text(screen_left+18,settings_y+13,de?"Einstellungen":"Settings",1,white,screen_width-58,false);
    settings_chevron(c,screen_left+screen_width-32,settings_y+25);
    if(local)c.text(screen_left+18,settings_y+screen_row+13,
        controls.held?(de?"Rotation fortsetzen":"Resume rotation"):(de?"Rotation pausieren":"Pause rotation"),
        0,muted,screen_width-58,false);
}

int plus_mode_hit(int x,int y){
    if(x>=20&&x<72&&y>=12&&y<78)return 2;
    for(unsigned i=0;i<3;++i)if(mode_box(i).contains(x,y))return int(i);
    return -1;
}

int plus_settings_hit(int x,int y){
    if(x>=20&&x<72&&y>=12&&y<78)return 10;
    for(unsigned i=0;i<11;++i)if(settings_box(i).contains(x,y))return int(i);
    return -1;
}

bool plus_settings_update(unsigned action,Settings& s){
    switch(action){
    case 2:s.radius=s.radius==Radius::near?Radius::normal:s.radius==Radius::normal?Radius::far:Radius::near;return true;
    case 3:s.imperial=!s.imperial;return true;
    case 4:s.speed_knots=!s.speed_knots;return true;
    case 5:s.brightness=s.brightness>=100?20:std::min(100u,s.brightness+20);return true;
    case 6:s.screen_rotation=s.screen_rotation==180?0:180;return true;
    case 7:s.auto_rotate=!s.auto_rotate;return true;
    default:return false;
    }
}

void render_plus_settings(Canvas& c,const View& v){
    c.set_theme(v.settings);c.german=v.settings.language=="de";c.clear(background);
    const bool de=c.german;const auto& s=v.settings;
    c.line(49,27,34,43,white);c.line(34,43,49,59,white);
    c.text(78,24,v.plus_mode_picker?(de?"Modus auswählen":"Choose mode"):(de?"Schnelleinstellungen":"Quick Settings"),2,white,850,false);
    c.text(1110,34,"PlaneSlate Plus",0,muted,280,true);
    c.line(28,82,1252,82,grid);
    if(v.plus_mode_picker){
        const char* choices[]={de?"Lokal":"Local",de?"Flug verfolgen":"Track a Flight",de?"Zurück":"Back"};
        for(unsigned i=0;i<3;++i){
            const auto b=mode_box(i);settings_card(c,b);
            const bool active=i<2&&i==unsigned(v.navigation.mode);
            if(active)c.circle(b.x+30,b.y+38,5,accent,true);
            c.text(b.x+52,b.y+22,choices[i],2,active?accent:white,b.w-112,false);
            if(i<2)settings_chevron(c,b.x+b.w-32,b.y+38);
        }
        return;
    }
    const char* labels_en[]={"MODE","OBSERVER LOCATION","RADAR RANGE","UNITS","SPEED UNIT","BRIGHTNESS","SCREEN ORIENTATION","AUTO ROTATE"};
    const char* labels_de[]={"MODUS","BEOBACHTERSTANDORT","RADARREICHWEITE","EINHEITEN","GESCHWINDIGKEITSEINHEIT","HELLIGKEIT","BILDSCHIRMAUSRICHTUNG","AUTOMATISCHER WECHSEL"};
    std::string location=de?"Standort festlegen":"Set location";
    if(s.location&&valid_position(*s.location)){
        char coordinates[64];std::snprintf(coordinates,sizeof(coordinates),"%.3f° %c · %.3f° %c",std::abs(s.location->latitude),s.location->latitude<0?'S':'N',std::abs(s.location->longitude),s.location->longitude<0?'W':'E');location=coordinates;
    }
    char range[32];if(s.imperial)std::snprintf(range,sizeof(range),"%.1f mi",static_cast<unsigned>(s.radius)*.621371);else std::snprintf(range,sizeof(range),"%u km",static_cast<unsigned>(s.radius));
    const std::array<std::string,8> values{{
        v.navigation.mode==Mode::tracking?(de?"Flug verfolgen":"Track a Flight"):(de?"Lokal":"Local"),location,
        std::string(range),s.imperial?(de?"Imperial":"Imperial"):(de?"Metrisch":"Metric"),
        s.speed_knots?(de?"Knoten · kt":"Knots · kt"):s.imperial?"mph":"km/h",
        std::to_string(s.brightness)+" %",std::to_string(unsigned(s.screen_rotation))+"°",s.auto_rotate?(de?"Ein":"On"):(de?"Aus":"Off")
    }};
    for(unsigned i=0;i<8;++i){
        const auto b=settings_box(i);settings_card(c,b);
        c.text(b.x+22,b.y+12,de?labels_de[i]:labels_en[i],0,muted,b.w-80,false);
        c.text(b.x+22,b.y+43,values[i],i==1?1:2,white,i==5?230:i==7?390:b.w-80,false);
        if(i==5){
            c.rect(b.x+270,b.y+65,260,5,grid);const int filled=int(260*std::min(s.brightness,100u)/100);if(filled)c.rect(b.x+270,b.y+65,filled,5,accent);
        }
        if(i==7){
            const int x=b.x+b.w-92,y=b.y+47;
            c.rect(x,y,54,26,s.auto_rotate?accent:grid);c.circle(x,y+13,13,s.auto_rotate?accent:grid,true);c.circle(x+54,y+13,13,s.auto_rotate?accent:grid,true);
            c.circle(s.auto_rotate?x+54:x,y+13,9,background,true);
        }else settings_chevron(c,b.x+b.w-30,b.y+54);
    }
    const char* footer_en[]={"Wi-Fi / WebUI","Sleep display","Done"};
    const char* footer_de[]={"WLAN / WebUI","Display schlafen legen","Fertig"};
    for(unsigned i=8;i<11;++i){const auto b=settings_box(i);settings_card(c,b,i==10);c.text(b.x+b.w/2,b.y+23,de?footer_de[i-8]:footer_en[i-8],1,i==10?background:white,b.w-32);}
    if(!v.notice.empty())c.text(640,684,v.notice,0,accent,1200);
}
}
