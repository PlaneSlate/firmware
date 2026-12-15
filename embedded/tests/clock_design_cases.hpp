#pragma once
#include "planeslate/clock_settings.hpp"
#include "planeslate/local_time.hpp"
#include "clock_wheel_cases.hpp"
#include "clock_swipe_cases.hpp"
void clock_flap_projection_cases(){
 auto require=[](bool condition,const char* message){if(!condition)std::cerr<<message<<'\n';CHECK(condition);};
 for(unsigned width:{360u,800u,1280u}){
  const unsigned height=width==1280?720:width;
  Settings s;s.clock_style="split-flap";s.language="de";s.clock_enabled=true;
  std::tm t{};t.tm_year=126;t.tm_mon=10;t.tm_mday=3;t.tm_wday=2;t.tm_hour=10;t.tm_min=58;t.tm_sec=59;
  std::vector<std::uint16_t> guarded(width*height+2,0xabcd),old(width*height),next(width*height);
  ui::Canvas c(guarded.data()+1,width,height),o(old.data(),width,height),n(next.data(),width,height);c.round=o.round=n.round=width!=1280;
  ui::render_clock(o,s,t,true);ui::ClockAnimation a;ui::update_clock_animation(a,s,t,true,1000,width);ui::render_clock(c,s,t,true,Mode::local,&a);
  ++t.tm_min;t.tm_sec=0;ui::render_clock(n,s,t,true);ui::update_clock_animation(a,s,t,true,1100,width);ui::render_clock(c,s,t,true,Mode::local,&a);
  require(std::equal(old.begin(),old.end(),guarded.begin()+1),"At 0 degrees the old opaque flap must hide the new upper digit");
  const int w=width==1280?238:width==800?158:68,h=width==1280?345:width==800?260:116;
  const int top=width==1280?172:width==800?286:126,mid=top+h/2;
  const int gap=width==1280?18:width==800?12:7,colon=width==1280?68:width==800?40:20;
  const int start=width/2-(4*w+2*gap+colon)/2,x=start+3*(w+gap)+colon-gap;
  for(unsigned phase:{25u,50u,75u,100u}){
   a.phase=phase;a.travel=phase;ui::render_clock(c,s,t,true,Mode::local,&a);
   for(unsigned y=0;y<height;++y)require(std::equal(old.begin()+y*width,old.begin()+y*width+x-1,guarded.begin()+1+y*width),"Unchanged digits must not animate");
   const int edge=phase==25?int(mid-h/2*std::cos(phase*3.141592653589793/100)):mid;
   for(int y=top+2;y<edge-2;++y)for(int col=x+2;col<x+w-2;++col)require(c.pixels[y*width+col]==next[y*width+col],"The falling top flap must reveal the next upper half from the top down");
   if(phase<=50)for(int y=mid+10;y<top+h;++y)for(int col=x;col<x+w;++col)require(c.pixels[y*width+col]==old[y*width+col],"The old lower half must remain until the flap passes the hinge");
   if(phase==50)for(int y=top;y<mid-2;++y)for(int col=x;col<x+w;++col)require(c.pixels[y*width+col]==next[y*width+col],"At 90 degrees the next upper half must be entirely unobstructed");
   require(guarded.front()==0xabcd&&guarded.back()==0xabcd,"Framebuffer bounds");
  }
  require(std::equal(next.begin(),next.end(),guarded.begin()+1),"At 180 degrees the next digit must be exact");
 }
}
void clock_design_cases(const std::string& output){
    clock_swipe_cases();
    clock_wheel_cases();
    clock_flap_projection_cases();
    CHECK(Settings{}.clock_style=="split-flap");
    CHECK(supported_clock_style("analog",1280)=="split-flap");
    CHECK(supported_clock_style("digital",1280)=="digital");
    CHECK(supported_clock_style("bad",360)=="split-flap");
    std::tm time{};time.tm_year=126;time.tm_mon=10;time.tm_mday=3;time.tm_wday=2;time.tm_hour=10;time.tm_min=58;time.tm_sec=59;
    for(unsigned width:{360u,800u,1280u}){
        const unsigned height=width==1280?720:width;
        std::vector<std::uint16_t> storage(width*height+2,0x1234),reference(width*height);
        ui::Canvas canvas(storage.data()+1,width,height),full(reference.data(),width,height);canvas.round=full.round=width!=1280;
        Settings s;s.language="de";s.clock_enabled=true;
        for(const std::string style:{"split-flap","digital","analog"}){
            if(width==1280&&style=="analog")continue;
            s.clock_style=style;s.clock_seconds=style=="analog"&&width==800;
            ui::render_clock(canvas,s,time,true);save(output+"/watch-"+std::to_string(width)+"-"+style+".ppm",canvas);
            if(width==1280&&style=="split-flap"){const auto saved=s;auto local=time;local.tm_mday=6;local.tm_wday=5;local.tm_hour=15;local.tm_min=13;s.language="en";s.display_theme="light";ui::render_clock(canvas,s,local,true);save(output+"/watch-1280-light.ppm",canvas);s=saved;}
            CHECK(storage.front()==0x1234&&storage.back()==0x1234);
        }
        s.clock_style="split-flap";s.clock_seconds=false;
        for(const std::string style:{"split-flap","digital"}){
            s.clock_style=style;s.clock_seconds=true;auto first=time;first.tm_sec=0;
            ui::render_clock(full,s,first,true);ui::render_clock(canvas,s,time,true);
            CHECK(std::equal(reference.begin(),reference.end(),storage.begin()+1));
            ui::ClockAnimation quiet;CHECK(ui::update_clock_animation(quiet,s,first,true,1000,width));
            first.tm_sec=1;CHECK(!ui::update_clock_animation(quiet,s,first,true,2000,width));
        }
        s.clock_style="split-flap";s.clock_seconds=false;
        ui::ClockAnimation a;auto t=time;
        CHECK(ui::update_clock_animation(a,s,t,true,1000,width)&&a.phase==100);
        ui::render_clock(canvas,s,t,true,Mode::local,&a);
        CHECK(!ui::update_clock_animation(a,s,t,true,1010,width));
        // Repeated idle polling must not redraw the invalid-time state either.
        ui::ClockAnimation invalid;CHECK(ui::update_clock_animation(invalid,s,{},true,1000,width));
        CHECK(!ui::update_clock_animation(invalid,s,{},true,1010,width));
        ui::render_clock(full,s,{},true);save(output+"/watch-"+std::to_string(width)+"-unsynced.ppm",full);
        t.tm_min=59;t.tm_sec=0;
        CHECK(ui::update_clock_animation(a,s,t,true,1100,width)&&a.phase==0);
        CHECK(a.previous=="1058"&&a.current=="1059");
        const auto before=storage;
        ui::render_clock(canvas,s,t,true,Mode::local,&a);
        for(unsigned elapsed:{40u,80u,120u,160u,200u,240u,280u}){
            ui::update_clock_animation(a,s,t,true,1100+elapsed,width);
            ui::render_clock(canvas,s,t,true,Mode::local,&a);
        }
        CHECK(a.phase==100);ui::render_clock(full,s,t,true);
        CHECK(std::equal(reference.begin(),reference.end(),storage.begin()+1));
        // Only the rightmost digit surface changes on 10:58 -> 10:59.
        const unsigned right=width==1280?width/2+290:width==800?width/2+170:width/2+75;
        for(unsigned y=0;y<height;++y)CHECK(std::equal(storage.begin()+1+y*width,storage.begin()+1+y*width+right,before.begin()+1+y*width));
        // Sync jumps, DST changes, long stalls and reopening never replay.
        t.tm_hour=14;CHECK(ui::update_clock_animation(a,s,t,true,1500,width)&&a.phase==100);
        t.tm_min=0;t.tm_hour=15;CHECK(ui::update_clock_animation(a,s,t,true,4000,width)&&a.phase==100);
        CHECK(!ui::update_clock_animation(a,s,t,false,4100,width)&&!a.active&&!a.painted);
        t.tm_min=1;CHECK(ui::update_clock_animation(a,s,t,true,4200,width)&&a.phase==100);
        t.tm_min=2;CHECK(ui::update_clock_animation(a,s,t,true,4250,width)&&a.phase==100); // A 60-second sync correction is not a natural boundary.
        // Day/month/year boundaries are adjacent civil minutes.
        for(int month:{0,10,11}){
            t=time;t.tm_mon=month;t.tm_mday=month==10?30:31;t.tm_hour=23;t.tm_min=59;
            ui::update_clock_animation(a,s,t,false,5000,width);ui::update_clock_animation(a,s,t,true,5100,width);
            t.tm_mday=1;t.tm_hour=t.tm_min=t.tm_sec=0;if(month==11){t.tm_mon=0;++t.tm_year;}else ++t.tm_mon;
            CHECK(ui::update_clock_animation(a,s,t,true,5200,width)&&a.phase==0);
            ui::update_clock_animation(a,s,t,true,5200+9*(width==360?160:240),width);ui::render_clock(canvas,s,t,true,Mode::local,&a);ui::render_clock(full,s,t,true);
            CHECK(std::equal(reference.begin(),reference.end(),storage.begin()+1));
        }
        s.clock_24h=false;t.tm_hour=0;ui::update_clock_animation(a,s,t,true,5600,width);CHECK(a.current.substr(0,2)=="12"&&a.phase==100);
        // Real timezone conversion at both European DST boundaries.
        std::tm local{};CHECK(timezone_local_time("Europe/Zurich",1774745999,local)); // 2026-03-29 00:59:59 UTC
        ui::update_clock_animation(a,s,local,false,6000,width);ui::update_clock_animation(a,s,local,true,6100,width);
        CHECK(timezone_local_time("Europe/Zurich",1774746000,local));
        CHECK(ui::update_clock_animation(a,s,local,true,6200,width)&&a.phase==100);
        CHECK(timezone_local_time("Europe/Zurich",1792889999,local));
        ui::update_clock_animation(a,s,local,true,6300,width);
        CHECK(timezone_local_time("Europe/Zurich",1792890000,local));
        CHECK(ui::update_clock_animation(a,s,local,true,6400,width)&&a.phase==100);
    }
}

