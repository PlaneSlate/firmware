#pragma once
#include "planeslate/clock_flaps.hpp"
#include <cstdio>
void clock_wheel_cases(){
    CHECK(ui::clock_flap_count('1','2')==1);
    CHECK(ui::clock_flap_count('5','0')==5);
    CHECK(ui::clock_flap_count('9','0')==1);
    for(int from=0;from<10;++from)for(int to=0;to<10;++to){
        const auto count=unsigned((to-from+10)%10);
        CHECK(ui::clock_flap_count(char('0'+from),char('0'+to))==count);
        for(unsigned step=0;step<=count;++step){
            const auto flap=ui::clock_flap_frame(char('0'+from),char('0'+to),step*100);
            CHECK(flap.previous==char('0'+(from+step)%10));
            CHECK(flap.moving==(step<count));
            if(flap.moving){CHECK(flap.phase==0);CHECK(flap.current==char('0'+(from+step+1)%10));}
        }
    }
    // Every natural minute, in both supported time formats, on all products.
    for(unsigned width:{360u,800u,1280u})for(bool format24:{false,true})for(int minute=0;minute<1440;++minute){
        Settings s;s.clock_style="split-flap";s.clock_24h=format24;
        std::tm t{};t.tm_year=126;t.tm_mon=10;t.tm_mday=3;t.tm_wday=2;t.tm_hour=minute/60;t.tm_min=minute%60;t.tm_sec=59;
        auto digits=[&]{char text[8];const int h=format24?t.tm_hour:(t.tm_hour%12?t.tm_hour%12:12);std::snprintf(text,sizeof(text),"%02d%02d",h,t.tm_min);return std::string(text);};
        const auto previous=digits();ui::ClockAnimation a;
        CHECK(ui::update_clock_animation(a,s,t,true,1000,width));
        if(++t.tm_min==60){t.tm_min=0;if(++t.tm_hour==24){t.tm_hour=0;++t.tm_mday;++t.tm_wday;}}t.tm_sec=0;
        const auto target=digits();CHECK(ui::update_clock_animation(a,s,t,true,1100,width));
        CHECK(a.previous==previous&&a.current==target&&a.phase==0&&a.travel==0);
        const unsigned longest=ui::clock_flap_longest(previous,target),period=width==360?160:240;
        CHECK(longest>=1&&longest<=9);
        for(unsigned step=0;step<=longest;++step){
            ui::update_clock_animation(a,s,t,true,1100+step*period,width);
            CHECK(a.travel==step*100); // Every wheel runs at exactly one flap per period.
            for(unsigned i=0;i<4;++i){
                const auto count=unsigned((target[i]-previous[i]+10)%10);
                const auto flap=ui::clock_flap_frame(previous[i],target[i],a.travel);
                if(step<count){CHECK(flap.moving&&flap.phase==0);CHECK(flap.previous==char('0'+(previous[i]-'0'+step)%10));}
                else CHECK(!flap.moving&&flap.current==target[i]&&flap.previous==target[i]);
            }
        }
        CHECK(a.phase==100);
    }
}
