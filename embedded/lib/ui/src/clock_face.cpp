#include "planeslate/ui.hpp"
#include "planeslate/clock_digits.hpp"
#include "planeslate/clock_logo.hpp"
#include "planeslate/clock_settings.hpp"
#include "planeslate/clock_flaps.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace planeslate::ui {
namespace {
constexpr float pi=3.141592653589793f;
constexpr auto ink=rgb(249,245,226),lime=rgb(181,245,32),petrol=rgb(0,24,26);
constexpr auto tile_top=rgb(39,43,43),tile_bottom=rgb(30,34,34);
bool valid_time(const std::optional<std::tm>& t){return t&&t->tm_year>=124&&t->tm_mon>=0&&t->tm_mon<12&&t->tm_mday>=1&&t->tm_mday<=31&&t->tm_hour>=0&&t->tm_hour<24&&t->tm_min>=0&&t->tm_min<60&&t->tm_sec>=0&&t->tm_sec<=60;}
std::string time_digits(const Settings& s,const std::optional<std::tm>& t){
    if(!valid_time(t))return "----";
    char text[8];const int h=s.clock_24h?t->tm_hour:(t->tm_hour%12?t->tm_hour%12:12);
    std::snprintf(text,sizeof(text),"%02d%02d",h,t->tm_min);return text;
}
// Gregorian civil days, independent of host timezone and DST.
std::int64_t minute_key(const std::tm& t){
    int y=t.tm_year+1900,m=t.tm_mon+1;y-=m<=2;const int era=y/400,yoe=y-era*400;
    const int doy=(153*(m+(m>2?-3:9))+2)/5+t.tm_mday-1;
    return (std::int64_t(era)*146097+yoe*365+yoe/4-yoe/100+doy)*1440+t.tm_hour*60+t.tm_min;
}
std::string options(const Settings& s,unsigned width){return supported_clock_style(s.clock_style,width)+"/"+s.display_theme+"/"+s.language+"/"+s.timezone_name+"/"+std::to_string(s.clock_24h)+std::to_string(s.clock_date)+std::to_string(s.clock_weekday)+std::to_string(s.clock_seconds)+std::to_string(s.screen_rotation)+std::to_string(width)+std::to_string(s.clock_enabled)+std::to_string(s.screen_enabled[0])+std::to_string(s.screen_enabled[1])+std::to_string(s.screen_enabled[2])+std::to_string(s.tracking_screen_enabled[0])+std::to_string(s.tracking_screen_enabled[1])+std::to_string(s.tracking_screen_enabled[2])+std::to_string(s.weather_enabled&&s.weather_rotate)+std::to_string(s.sky_enabled&&s.sky_rotate)+std::to_string(s.nearby_enabled&&s.nearby_rotate);}
std::string date_text(const Settings& s,const std::tm& t,bool plus){
    static constexpr const char* de[]={"JAN","FEB","MÄR","APR","MAI","JUN","JUL","AUG","SEP","OKT","NOV","DEZ"};
    static constexpr const char* en[]={"JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};
    static constexpr const char* wd_de[]={"SO","MO","DI","MI","DO","FR","SA"};
    static constexpr const char* wd_en[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
    const bool german=s.language=="de";std::string out;
    if(s.clock_weekday&&t.tm_wday>=0&&t.tm_wday<7)out=(german?wd_de:wd_en)[t.tm_wday];
    if(s.clock_date){char text[32];std::snprintf(text,sizeof(text),"%02d %s",t.tm_mday,(german?de:en)[t.tm_mon]);if(!out.empty())out+=' ';out+=text;if(plus)out+=" "+std::to_string(t.tm_year+1900);}
    return out;
}
void logo(Canvas& c,int center,int y,int width){
    const int height=width*clock_logo::height/clock_logo::width;
    for(int row=0;row<height;++row)for(int col=0;col<width;++col){
        const unsigned at=(row*clock_logo::height/height)*clock_logo::width+col*clock_logo::width/width;
        const auto packed=clock_logo::alpha[at/2];const unsigned alpha=at%2?packed&15:packed>>4;
        if(alpha)c.pixel(center-width/2+col,y+row,ink,alpha);
    }
}
// Fit actual ink bounds into a fixed digit slot. Reuse the embedded font.
void glyph(Canvas& c,char value,int x,int y,int width,int height,std::uint16_t color,int clip_top=-1,int clip_bottom=10000,float squash=1.f,int hinge=0){
    if(value<'0'||value>'9'){c.rect(x+width/5,y+height/2,width*3/5,std::max(2,height/25),color);return;}
    auto alpha=[&](int col,int row)->unsigned{if(col<0||row<0||col>=int(clock_digits::width)||row>=int(clock_digits::height))return 0u;const unsigned at=row*clock_digits::width+col;const auto p=clock_digits::pixels[(value-'0')*clock_digits::stride+at/2];return at%2?p&15:p>>4;};
    const float scale_x=float(width)/clock_digits::width,scale_y=float(height)/clock_digits::height;
    if(squash<.001f)return;
    const float projected_top=hinge?hinge+(y-hinge)*squash:float(y);
    // Inverse projection samples each destination pixel once. Forward mapping
    // stacks many source rows onto one row as the flap approaches its edge.
    const int first=std::max(clip_top,int(std::ceil(projected_top-.5f)));
    const int last=std::min(clip_bottom,int(std::ceil(projected_top+height*squash-.5f)));
    for(int dest=first;dest<last;++dest){
        for(int col=0;col<width;++col){const float sx=(col+.5f)/scale_x-.5f,sy=(dest+.5f-projected_top)/(squash*scale_y)-.5f;const int ix=std::floor(sx),iy=std::floor(sy);const float fx=sx-ix,fy=sy-iy;
            const unsigned a=std::lround((alpha(ix,iy)*(1-fx)+alpha(ix+1,iy)*fx)*(1-fy)+(alpha(ix,iy+1)*(1-fx)+alpha(ix+1,iy+1)*fx)*fy);
            if(a)c.pixel(x+col,dest,color,a);
        }
    }
}
void panel(Canvas& c,int x,int y,int w,int h,bool detailed){
    const int radius=std::max(3,w/10);
    if(c.width==1280)for(int row=0;row<5;++row)c.line(x+radius,y+h+row,x+w-radius,y+h+row,muted,15-row*2);
    for(int row=0;row<h;++row){int inset=0;if(row<radius)inset=radius-int(std::sqrt(float(radius*radius-(radius-row)*(radius-row))));else if(row>=h-radius)inset=radius-int(std::sqrt(float(radius*radius-(row-(h-radius-1))*(row-(h-radius-1)))));
        c.rect(x+inset,y+row,w-2*inset,1,row<h/2?tile_top:tile_bottom);
    }
    if(detailed){c.rect(x+2,y+h/2-8,4,16,rgb(18,22,22));c.rect(x+w-6,y+h/2-8,4,16,rgb(18,22,22));}
}
void hinges(Canvas& c,int x,int y,int w){
    for(int xx:{x+3,x+w-10}){c.rect(xx,y-12,7,25,rgb(18,22,22));c.line(xx+1,y-10,xx+1,y+10,muted,100);c.circle(xx+3,y-7,1,grid,true);c.circle(xx+3,y+7,1,grid,true);}
}
std::uint16_t flap_shade(Canvas& c,std::uint16_t color,float light){
    color=c.color(color);
    return (unsigned(((color>>11)&31)*light)<<11)|(unsigned(((color>>5)&63)*light)<<5)|unsigned((color&31)*light);
}
void falling_flap(Canvas& c,int x,int y,int w,int h,char previous,char next,unsigned phase){
    Canvas paint=c;paint.light=false;
    const int mid=y+h/2,radius=std::max(3,w/10);
    const float cosine=std::cos(phase*pi/100.f),projection=std::abs(cosine);
    const bool upper=phase<50;
    if(projection<.001f)return; // At 90 degrees only the centre hinge is visible.
    const float light=c.width==360?1.f:.76f+.24f*projection;
    const auto surface=flap_shade(c,upper?tile_top:tile_bottom,light);
    const int first=upper?int(std::ceil(mid-(h/2)*projection-.5f)):mid;
    const int last=upper?mid:int(std::ceil(mid+(h-h/2)*projection-.5f));
    // A flap is opaque: its background must cover the next upper half / old
    // lower half, including the spaces inside and around the moving glyph.
    for(int row=first;row<last;++row){
        const int source=std::clamp(int(std::floor(h/2+(row+.5f-mid)/projection)),0,h-1);
        int inset=0;
        if(source<radius)inset=radius-int(std::sqrt(float(radius*radius-(radius-source)*(radius-source))));
        else if(source>=h-radius)inset=radius-int(std::sqrt(float(radius*radius-(source-(h-radius-1))*(source-(h-radius-1)))));
        paint.rect(x+inset,row,w-2*inset,1,surface);
    }
    const int digit_h=h*79/100;
    glyph(paint,upper?previous:next,x+w/10,y+(h-digit_h)/2,w*8/10,digit_h,flap_shade(c,ink,light),first,last,projection,mid);
    if(c.width!=360&&phase>0){
        // The moving free edge travels down towards, then away from, the hinge.
        const int edge=upper?first:last-1;
        paint.line(x+radius,edge,x+w-radius-1,edge,flap_shade(c,surface,.65f));
    }
}
void hand(Canvas& c,int cx,int cy,float turn,float length,float width,std::uint16_t color,float tail=0){
    const float angle=turn*2*pi,dx=std::sin(angle),dy=-std::cos(angle);
    const float ax=cx-tail*dx,ay=cy-tail*dy,bx=cx+length*dx,by=cy+length*dy,vx=bx-ax,vy=by-ay,len=vx*vx+vy*vy;
    const bool horizontal=std::abs(vx)>=std::abs(vy);const float start=horizontal?ax:ay,end=horizontal?bx:by,minor=horizontal?ay:ax,delta=end-start,md=horizontal?vy:vx;
    const float band=(width+1)*std::sqrt(1+(md/delta)*(md/delta));
    for(int major=std::floor(std::min(start,end)-width-1);major<=std::ceil(std::max(start,end)+width+1);++major){const float mid=minor+std::clamp((major-start)/delta,0.f,1.f)*md;
        for(int side=std::floor(mid-band);side<=std::ceil(mid+band);++side){const int x=horizontal?major:side,y=horizontal?side:major;const float t=std::clamp(((x-ax)*vx+(y-ay)*vy)/len,0.f,1.f);const float distance=std::hypot(x-ax-t*vx,y-ay-t*vy);const unsigned a=std::lround(std::clamp(width+.5f-distance,0.f,1.f)*15);if(a)c.pixel(x,y,color,a);}
    }
}
}
void render_planeslate_logo(Canvas& c,int center,int y,int width){logo(c,center,y,width);}
bool update_clock_animation(ClockAnimation& a,const Settings& s,const std::optional<std::tm>& time,bool active,Millis now,unsigned width){
    if(!active){a.active=false;a.painted=false;a.phase=100;a.travel=100;return false;}
    const auto opt=options(s,width),digits=time_digits(s,time);const auto key=valid_time(time)?minute_key(*time):-1;
    const bool seconds=s.clock_seconds&&supported_clock_style(s.clock_style,width)=="analog";
    const auto second=key<0?-1:key*60+(seconds?time->tm_sec:0);
    const auto observed=key<0?-1:key*60+time->tm_sec;
    const bool reset=!a.active||opt!=a.options||(key<0)!=(a.minute<0);
    bool dirty=reset||key!=a.minute||second!=a.second;
    if(reset){a.previous=digits;a.current=digits;a.phase=100;a.travel=100;a.painted=false;}
    else if(key!=a.minute){
        a.previous=a.current;a.current=digits;
        // Only observed adjacent minutes animate; sync jumps/re-entry settle.
        a.phase=(supported_clock_style(s.clock_style,width)=="split-flap"&&key==a.minute+1&&observed>a.observed_second&&observed-a.observed_second<=2&&time->tm_sec<2&&now-a.last_tick<1500)?0:100;a.started=now;
        a.travel=a.phase<100?0:100*clock_flap_longest(a.previous,a.current);
    }
    if(a.phase<100){const auto longest=clock_flap_longest(a.previous,a.current);const unsigned travel=std::min<Millis>(100*longest,((now-a.started)/40)*100/(width==360?4:6));dirty|=travel!=a.travel;a.travel=travel;a.phase=travel/longest;}
    a.active=true;a.options=opt;a.minute=key;a.second=second;a.observed_second=observed;a.last_tick=now;return dirty;
}
void render_clock(Canvas& c,const Settings& s,const std::optional<std::tm>& time,bool /*permanent*/,Mode mode,ClockAnimation* a){
    c.set_theme(s);c.german=s.language=="de";const bool plus=c.width==1280,mini=c.width==800;const int center=c.width/2;
    const auto style=supported_clock_style(s.clock_style,c.width);const bool split=style=="split-flap",analog=style=="analog";
    const bool valid=valid_time(time);const auto digits=time_digits(s,time),date=valid?date_text(s,*time,plus):std::string{};
    auto opt=options(s,c.width);
    if(mini){
        opt+=std::to_string(unsigned(mode));
        if(mode==Mode::airport)for(bool enabled:s.airport_screen_enabled)opt+=enabled?'1':'0';
    }
    const unsigned phase=a&&a->active?a->phase:100;
    const unsigned longest=a?clock_flap_longest(a->previous,digits):1;
    const unsigned travel=a&&phase<100?a->travel:100*longest;
    const bool incremental=a&&a->painted&&a->buffer==c.pixels&&s.screen_rotation==0&&!analog&&a->painted_options==opt&&a->painted_date==date;
    if(!incremental){c.clear(petrol);logo(c,center,plus?(split?30:40):mini?(analog?174:135):(analog?91:65),plus?(split?410:250):mini?(analog?176:240):(analog?95:110));}
    if(analog&&valid){
        const float r=c.width/360.f;const int cy=std::lround(180*r);
        for(int i=0;i<60;++i){if(!mini&&i%5)continue;const float angle=i*pi/30,dx=std::sin(angle),dy=-std::cos(angle);const int inner=std::lround((i%5?164:155)*r),outer=std::lround(171*r);
            for(int off=-int(i%5?0:r);off<=int(i%5?0:r);++off)c.line(center+std::lround(inner*dx+off*dy),cy+std::lround(inner*dy-off*dx),center+std::lround(outer*dx+off*dy),cy+std::lround(outer*dy-off*dx),ink);
        }
        auto number=[&](const char* text,int x,int y){c.text(std::lround(x*r),std::lround(y*r),text,mini?3:2,ink,std::lround(70*r));};
        number("12",180,25);number("3",313,161);number("6",180,292);number("9",47,161);
        c.text(center,std::lround(254*r),date,mini?3:1,lime,std::lround(235*r));
        if(!s.clock_24h)c.text(center,std::lround(229*r),time->tm_hour<12?"AM":"PM",mini?0:4,ink,std::lround(60*r));
        hand(c,center,cy,(time->tm_hour%12+time->tm_min/60.f+(s.clock_seconds?time->tm_sec/3600.f:0))/12,78*r,3.4f*r,ink);
        hand(c,center,cy,(time->tm_min+(s.clock_seconds?time->tm_sec/60.f:0))/60,132*r,2.1f*r,ink);
        if(s.clock_seconds)hand(c,center,cy,time->tm_sec/60.f,145*r,.65f*r,lime,18*r);
        c.circle(center,cy,std::lround(4*r),s.clock_seconds?lime:ink,true);
    }else{
        const int tile_w=plus?238:mini?158:68,tile_h=plus?345:mini?260:116;
        const int gap=plus?18:mini?12:7,colon=plus?68:mini?40:20;
        const int total=4*tile_w+2*gap+colon,start=center-total/2,top=plus?172:mini?286:126;
        const int digit_h=split?tile_h*79/100:tile_h*85/100;
        for(unsigned i=0;i<4;++i){const int x=start+i*(tile_w+gap)+(i>=2?colon-gap:0);
            const char previous=a&&a->previous.size()==4?a->previous[i]:digits[i];
            const auto flap=clock_flap_frame(previous,digits[i],travel);
            const auto painted=clock_flap_frame(previous,digits[i],a?a->painted_travel:travel);
            const bool changed_flap=split&&(flap.previous!=painted.previous||flap.current!=painted.current||flap.phase!=painted.phase);
            if(incremental&&a->painted_digits.size()==4&&a->painted_digits[i]==digits[i]&&!changed_flap)continue;
            c.rect(x-1,top-1,tile_w+2,tile_h+(plus?7:2),petrol);
            if(split)panel(c,x,top,tile_w,tile_h,c.width!=360);
            const int gx=x+tile_w/10,gy=top+(tile_h-digit_h)/2,gw=tile_w*8/10,mid=top+tile_h/2;
            const bool changing=split&&flap.moving;
            if(changing){
                glyph(c,flap.current,gx,gy,gw,digit_h,ink,top,mid);
                glyph(c,flap.previous,gx,gy,gw,digit_h,ink,mid,top+tile_h);
                falling_flap(c,x,top,tile_w,tile_h,flap.previous,flap.current,flap.phase);
            }else glyph(c,digits[i],gx,gy,gw,digit_h,ink);
            if(split&&c.width!=360){c.rect(x+2,mid-8,4,16,rgb(18,22,22));c.rect(x+tile_w-6,mid-8,4,16,rgb(18,22,22));}
            if(split){c.rect(x,mid,tile_w,plus?1:c.width==360?2:3,rgb(7,12,12));if(plus){c.line(x+10,mid+1,x+tile_w-10,mid+1,rgb(7,12,12),50);hinges(c,x,mid,tile_w);}}
        }
        if(!incremental){const int radius=plus?12:mini?10:5;c.circle(center,top+tile_h*35/100,radius,ink,true);c.circle(center,top+tile_h*65/100,radius,ink,true);}
        const int date_y=plus?574:mini?618:271;
        if(!incremental){
            if(split&&plus&&!date.empty()){
                int card_width=0;std::size_t at=0;while(at<date.size()){auto end=date.find(' ',at);if(end==std::string::npos)end=date.size();card_width+=c.text_width(date.substr(at,end-at),3)*85/100+28+(at?14:0);at=end+1;}
                int x=center-card_width/2;std::size_t begin=0;
                while(begin<date.size()){auto end=date.find(' ',begin);if(end==std::string::npos)end=date.size();const auto word=date.substr(begin,end-begin);const int w=c.text_width(word,3)*85/100+28;panel(c,x,date_y-10,w,74,false);c.text_scaled(x+w/2,date_y+2,word,3,lime,w-12,85);c.rect(x,date_y+27,w,1,rgb(7,12,12));hinges(c,x,date_y+27,w);x+=w+14;begin=end+1;}
            }else c.text(center,date_y,date,plus?3:mini?3:1,lime,plus?1150:mini?560:290);
        }
        const int extras_y=plus?660:mini?690:309;
        if(!s.clock_24h||!valid){
            c.rect(center-(plus?240:mini?200:110),extras_y,plus?480:mini?400:220,mini?32:22,petrol);
            std::string extras;if(valid&&!s.clock_24h)extras=time->tm_hour<12?"AM":"PM";
            else extras=c.german?"Warte auf Zeit":"Waiting for time";
            c.text(center,extras_y,extras,mini?1:0,ink,plus?480:mini?400:220);
        }
    }
    if(!incremental){
        // Keep Mini analog page dots above the six o'clock tick marks.
        const int dots_y=plus?703:mini?(analog&&valid?720:mode==Mode::airport?746:760):342;
        render_page_dots(c,s,mode,3,true,dots_y);
    }
    if(a){a->painted=true;a->buffer=c.pixels;a->painted_options=opt;a->painted_digits=digits;a->painted_date=date;a->painted_phase=phase;a->painted_travel=travel;}
}
}
