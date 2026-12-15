namespace {
std::string plus_weather_number(std::optional<double> value,const char* suffix,unsigned decimals=0){
    if(!value||!std::isfinite(*value))return "—";char b[64];std::snprintf(b,sizeof(b),"%.*f%s",int(decimals),*value,suffix);return b;
}
std::string plus_temperature(std::optional<double> value,const Settings& settings){return plus_weather_number(value?std::optional<double>{settings.temperature_fahrenheit?*value*1.8+32:*value}:std::nullopt,settings.temperature_fahrenheit?"°F":"°C");}
std::string plus_weather_wind(std::optional<double> value,const Settings& settings){return value?speed_value(*value/1.852,settings):"—";}
std::string plus_local_time(std::time_t at,const std::string& zone,bool full=false){
    std::tm local{};if(!at||!timezone_local_time(zone,at,local))return "—";char value[48];std::strftime(value,sizeof(value),full?"%d %b %H:%M":"%H:%M",&local);return value;
}
void weather_frame(Canvas& c,int x,int y,int width,int height){c.line(x+7,y,x+width-7,y,grid);c.line(x+7,y+height,x+width-7,y+height,grid);c.line(x,y+7,x,y+height-7,grid);c.line(x+width,y+7,x+width,y+height-7,grid);for(int i=0;i<7;++i){const int delta=7-int(std::sqrt(49-(7-i)*(7-i)));c.pixel(x+delta,y+i,grid);c.pixel(x+width-delta,y+i,grid);c.pixel(x+delta,y+height-i,grid);c.pixel(x+width-delta,y+height-i,grid);}}
std::string weather_day_label(const std::string& zone,std::time_t at,std::time_t now){
    std::tm current{},point{};if(!timezone_local_time(zone,now,current)||!timezone_local_time(zone,at,point))return "—";
    if(current.tm_year==point.tm_year&&current.tm_yday==point.tm_yday)return "TODAY";
    if((point.tm_year==current.tm_year&&point.tm_yday==current.tm_yday+1)||(point.tm_year==current.tm_year+1&&current.tm_mon==11&&current.tm_mday==31&&point.tm_yday==0))return "TOMORROW";
    char text[32];std::strftime(text,sizeof(text),"%d %b",&point);return text;
}
void plus_weather_icon(Canvas& c,int x,int y,int radius,std::optional<unsigned> code,bool day){
    if(!code){c.text(x,y-radius/2,"—",2,muted,radius*2);return;}
    const auto n=*code;
    if(n<=2){
        if(day){const auto sun=rgb(246,207,76);c.circle(x-radius/4,y-radius/4,radius/2,sun,true);for(int angle=0;angle<360;angle+=45){const double a=angle*3.141592653589793/180;c.line(x-radius/4+int(radius*.66*std::sin(a)),y-radius/4-int(radius*.66*std::cos(a)),x-radius/4+int(radius*.84*std::sin(a)),y-radius/4-int(radius*.84*std::cos(a)),sun);}}
        else {c.circle(x-radius/4,y-radius/4,radius/2,white,true);c.circle(x,y-radius/2,radius/2,background,true);}
        if(n<2)return;
    }
    const auto cloud=rgb(137,174,188);c.circle(x-radius/3,y+radius/8,radius/3,cloud,true);c.circle(x,y-radius/12,radius/2,cloud,true);c.circle(x+radius/2,y+radius/8,radius/3,cloud,true);c.rect(x-radius/3,y+radius/8,radius*5/6,radius/3,cloud);
    if(n==45||n==48){for(int i=0;i<3;++i)c.line(x-radius,y+radius/2+i*radius/5,x+radius,y+radius/2+i*radius/5,muted);}
    else if(n>=51&&n<=86){const bool snow=(n>=71&&n<=77)||n>=85;for(int i=-1;i<=1;++i){const int xx=x+i*radius/2,yy=y+radius/2;if(snow){c.line(xx-3,yy,xx+3,yy+8,white);c.line(xx+3,yy,xx-3,yy+8,white);}else c.line(xx,yy,xx-radius/7,yy+radius/3,rgb(120,190,220));}}
    else if(n>=95){const auto lightning=rgb(246,207,76);c.line(x+radius/6,y+radius/3,x-radius/8,y+radius*2/3,lightning);c.line(x-radius/8,y+radius*2/3,x+radius/8,y+radius*2/3,lightning);c.line(x+radius/8,y+radius*2/3,x-radius/6,y+radius,lightning);}
}
#include "plus_weather_dashboard.inc.hpp"
void plus_weather(Canvas& c,const View& v,const PlusControls& controls){
    c.german=false; // This screen intentionally remains English.
    const auto* airport=v.weather_airport;const auto* w=v.live.weather.get();
    const auto expected=airport?std::optional<Position>{airport->position}:v.settings.location;
    if(w&&expected&&distance_km(w->location,*expected)>.1)w=nullptr;
    const auto zone=w&&!w->timezone.empty()?w->timezone:airport?std::string{}:v.settings.timezone_name;
    const auto now=v.utc;
    const auto title=airport?airport->name+(airport->iata.empty()?"":" · "+airport->iata):v.settings.location_name.empty()?"Current location":v.settings.location_name;
    if(controls.weather_location_details){
        c.text(24,78,"< Back",1,white,220,false);c.text(24,144,title,2,white,1200,false);
        if(expected){c.text(24,220,"Latitude  "+plus_weather_number(expected->latitude,"°",5),1,white,1100,false);c.text(24,268,"Longitude  "+plus_weather_number(expected->longitude,"°",5),1,white,1100,false);}
        c.text(24,322,"Timezone  "+(zone.empty()?std::string("Waiting for location timezone"):zone),1,muted,1200,false);
        if(airport){weather_frame(c,24,390,430,60);c.text(239,407,"Use configured location",1,accent,400);}
        c.text(24,500,"Precipitation: hourly model amounts; boundary hours are prorated.",0,muted,1200,false);
        c.text(24,535,"Weather values are model forecasts, not METAR observations.",0,muted,1200,false);return;
    }
    c.text(24,63,title,2,white,870,false);c.text(26,108,(airport&&!airport->country.empty()?airport->country+" · ":"")+std::string("Local time ")+plus_local_time(now,zone),0,muted,870,false);
    if(w&&w->available){
        const auto fetched_age=now>=w->updated&&w->updated?std::optional<double>{double((now-w->updated)/60)}:std::nullopt;
        const auto value_age=now>=w->valid_at&&w->valid_at?std::optional<double>{double((now-w->valid_at)/60)}:std::nullopt;
        const bool stale=value_age&&*value_age>v.settings.weather_update_minutes*2;
        const std::string age=!v.setup_connected?"Offline · "+plus_weather_number(value_age," min old"):stale?"Stale values · "+plus_weather_number(value_age," min old"):"Updated "+plus_local_time(w->updated,zone)+" · "+plus_weather_number(fetched_age," min ago");
        c.text(916,79,age,0,stale||!v.setup_connected?accent:muted,340,false);
    }
    if(!w||!w->available){c.text(640,245,!expected?"Set a location":!v.setup_connected?"Weather unavailable · offline":"Loading weather for this location",2,white,1180);c.text(640,315,w?w->status:"Open-Meteo · Model forecast",0,muted,1180);c.text(24,691,"Open-Meteo · Model forecast · CC BY 4.0",0,muted,600,false);return;}
    plus_weather_dashboard(c,v,*w,zone,now);
}
}
