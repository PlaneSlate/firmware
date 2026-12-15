#include "planeslate/ui.hpp"
namespace planeslate::ui {
namespace {
int tracking_dot_step(unsigned width){return width==1280?20:width==800?24:16;}
int tracking_dot_y(unsigned width){return width==1280?703:width==800?746:338;}
}
unsigned tracking_page_count(const TrackingSnapshot& tracking){
    if(!tracking.record.last||!tracking.record.candidates.empty())return 1;
    return tracking.destination?3:2;
}
int tracking_tab_hit(unsigned width,int x,int y){
    const int step=tracking_dot_step(width),left=int(width/2)-step*3/2;
    return x>=left&&x<left+step*3&&std::abs(y-tracking_dot_y(width))<=24?(x-left)/step:-1;
}
void render_tracking_page_dots(Canvas& canvas,const TrackingSnapshot& tracking,unsigned selected){
    const auto available=tracking_page_count(tracking);
    const int step=tracking_dot_step(canvas.width),first=int(canvas.width/2)-step;
    const int radius=canvas.width==1280?4:canvas.width==800?5:3;
    for(unsigned i=0;i<3;++i)
        canvas.circle(first+int(i)*step,tracking_dot_y(canvas.width),radius,i==selected?accent:i<available?muted:grid,true);
}
int tracking_map_mode_hit(unsigned width,int x,int y){
    const int left=width==1280?904:width==800?212:74,top=width==1280?85:width==800?145:67;
    const int step=width==1280?174:width==800?188:106,height=width==1280?48:width==800?44:29;
    return x>=left&&x<left+step*2&&y>=top&&y<top+height?(x-left)/step:-1;
}
bool tracking_navigation(Navigation& nav,const TrackingSnapshot& tracking,unsigned width,Gesture gesture,int x,int y,Millis now){
    if(nav.mode!=Mode::tracking||nav.menu_open)return false;
    const unsigned count=tracking_page_count(tracking);
    int page=-1;
    if(gesture==Gesture::tap)page=tracking_tab_hit(width,x,y);
    else if(gesture==Gesture::left||(width==360&&gesture==Gesture::up))page=(nav.page+1)%count;
    else if(gesture==Gesture::right||(width==360&&gesture==Gesture::down))page=(nav.page+count-1)%count;
    if(page<0)return false;
    if(unsigned(page)<count){nav.page=unsigned(page);nav.close_menu(now);nav.touch_activity(now);}
    return true;
}
void configure_tracking_navigation(Navigation& nav,const Settings& settings,const TrackingSnapshot& tracking){
    const unsigned count=tracking_page_count(tracking);
    if(nav.page>=count)nav.page=0;
    auto enabled=settings.tracking_screen_enabled;
    for(unsigned i=count;i<enabled.size();++i)enabled[i]=false;
    nav.set_screens(enabled);
    nav.auto_rotate=nav.auto_rotate&&count>1;
}
bool swipe_clock(Navigation& nav,Gesture gesture,Millis now,const std::vector<PositionedAircraft>& population){
    if(!nav.clock_active(now)||nav.permanent_clock()||nav.night_clock()||nav.menu_open||nav.display_sleeping())return false;
    if(gesture!=Gesture::left&&gesture!=Gesture::right)return false;
    if(nav.page!=3)nav.dismiss_clock(now);
    nav.interact(gesture,now,population);
    return true;
}
ScreenPages selected_screen_pages(const Settings& settings,Mode mode,unsigned width,bool clock_visible){
    ScreenPages result;const auto& enabled=mode==Mode::tracking?settings.tracking_screen_enabled:settings.screen_enabled;
    auto add=[&](unsigned page){result.pages[result.count++]=page;};
    if(mode==Mode::airport){
        for(unsigned i=0;i<airport_rotation_pages.size();++i)if(settings.airport_screen_enabled[i])add(airport_rotation_pages[i]);
        return result;
    }
    if(mode==Mode::tracking){for(unsigned page=0;page<3;++page)add(page);return result;}
    for(unsigned i=0;i<3;++i)if(enabled[i])add(i);
    if(settings.clock_enabled||clock_visible)add(3);
    if(settings.weather_enabled&&settings.weather_rotate)add(4);
    if(mode==Mode::local){
        if((width==800||width==1280)&&settings.sky_enabled&&settings.sky_rotate)add(5);
        if(settings.today_over_enabled)add(today_over_page);
    }
    return result;
}
int plus_airport_rotation_hit(const Settings& settings,int x,int y){
    const auto pages=selected_screen_pages(settings,Mode::airport,1280);
    const int left=640-int(pages.size())*10;
    return y>=680&&y<720&&x>=left&&x<left+int(pages.size())*20?int(pages[(x-left)/20]):-1;
}
void render_page_dots(Canvas& canvas,const Settings& settings,Mode mode,unsigned page,bool clock_visible,int y){
    const auto pages=selected_screen_pages(settings,mode,canvas.width,clock_visible);const auto count=pages.size();
    if(!count)return;
    const bool large=canvas.size==800;
    const bool plus=canvas.width==1280;
    const int step=plus?20:large?24:16,first=int(canvas.width/2)-(int(count)-1)*step/2;
    if(y<0)y=large?746:338;
    const unsigned selected=clock_visible?3:page;
    for(unsigned i=0;i<count;++i)canvas.circle(first+int(i)*step,y,plus?4:large?5:3,pages[i]==selected?accent:grid,true);
}
bool update_clock_contact(bool armed,const std::optional<ports::TouchSample>& sample,bool first_contact,bool allowed){
    if(!sample)return armed;
    if(first_contact)return allowed&&sample->pressed&&sample->contacts==1;
    // A normal GT9271 release has contacts == 0. Keep its armed tap through
    // release; only an actual multi-finger press cancels the clock contact.
    if(sample->pressed&&sample->contacts!=1)return false;
    return armed;
}
}
