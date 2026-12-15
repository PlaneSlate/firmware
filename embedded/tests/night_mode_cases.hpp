#include "planeslate/night_mode.hpp"
std::optional<std::tm> night_time(int hour,int minute){std::tm t{};t.tm_hour=hour;t.tm_min=minute;return t;}
void night_mode_cases(){
    NightSettings s;CHECK(!s.enabled&&valid_night_settings(s));
    CHECK(scheduled_night(s,night_time(23,0))==NightBehavior::off);
    CHECK(!parse_day_time("24:00")&&!parse_day_time("23:60")&&!parse_day_time("7:00")&&!parse_day_time("aa:bb")&&!parse_day_time("07:00x"));
    for(unsigned minute=0;minute<1440;++minute)CHECK(parse_day_time(day_time(minute))==minute);
    CHECK(day_time(1440).empty());s.enabled=true;
    for(const auto interval:{std::pair<unsigned,unsigned>{1320,420},{540,1020},{0,1},{1439,0}}){
        s.start=interval.first;s.end=interval.second;
        for(unsigned minute=0;minute<1440;++minute){
            const bool expected=s.start<s.end?minute>=s.start&&minute<s.end:minute>=s.start||minute<s.end;
            CHECK((scheduled_night(s,night_time(minute/60,minute%60))==NightBehavior::dim)==expected);
        }
    }
    s.start=s.end;CHECK(!valid_night_settings(s)&&scheduled_night(s,night_time(23,0))==NightBehavior::off);
    s=NightSettings{};s.enabled=true;
    CHECK(scheduled_night(s,{})==NightBehavior::off&&scheduled_night(s,night_time(-1,0))==NightBehavior::off&&scheduled_night(s,night_time(24,0))==NightBehavior::off&&scheduled_night(s,night_time(23,60))==NightBehavior::off);
    // Zurich wall-clock traces around DST (spring: 01:59 -> 03:00;
    // autumn: 02:59 -> 02:00). Overnight windows remain active throughout.
    for(const auto local:{night_time(1,59),night_time(3,0),night_time(2,59),night_time(2,0)})CHECK(scheduled_night(s,local)==NightBehavior::dim);
    CHECK(scheduled_night(s,night_time(6,59))==NightBehavior::dim&&scheduled_night(s,night_time(7,0))==NightBehavior::off);
    for(auto behavior:{NightBehavior::dim,NightBehavior::sleep,NightBehavior::clock}){
        s.behavior=behavior;NightMode controller;
        CHECK(controller.update(s,night_time(23,0),100)==behavior); // Boot during the window.
        CHECK(controller.brightness(80)==10);
        if(behavior==NightBehavior::dim)CHECK(!controller.wake(101));
        else{
            CHECK(controller.wake(101)&&controller.behavior()==NightBehavior::dim);
            CHECK(controller.scheduled_behavior()==behavior); // Wake changes output, not the scheduled sleep/clock state.
            const Millis duration=behavior==NightBehavior::sleep?30000:10000;
            CHECK(controller.update(s,night_time(23,0),100+duration)==NightBehavior::dim);
            CHECK(controller.update(s,night_time(23,0),101+duration)==behavior);
            controller.wake(102+duration);
        }
        CHECK(controller.update(s,night_time(7,0),100000)==NightBehavior::off&&controller.brightness(80)==80);
        CHECK(controller.update(s,{},100001)==NightBehavior::off);
        controller.update(s,night_time(23,0),100002);controller.wake(100003);
        s.enabled=false;CHECK(controller.update(s,night_time(23,0),100004)==NightBehavior::off&&controller.brightness(50)==50);s.enabled=true;
    }
    for(auto mode:{Mode::local,Mode::tracking})for(auto night:{NightBehavior::sleep,NightBehavior::clock}){
        Navigation n;n.change_mode(mode,0);n.tick(8000);CHECK(n.page==1);
        n.configure_night(night,10000);n.tick(90000);CHECK(n.page==1);
        n.touch_activity(95000); // Retained detail overlays must not reset frozen timers.
        CHECK(n.clock_active(90000)==(night==NightBehavior::clock));CHECK(n.display_sleeping()==(night==NightBehavior::sleep));
        CHECK(!n.sleeping); // Worker sleep stays separate from scheduled display sleep.
        n.configure_night(NightBehavior::off,100000);n.tick(103999);CHECK(n.page==1);n.tick(104000);CHECK(n.page==2);
        // An interrupted ten-second clock resumes its exact remaining time.
        Navigation temporary;temporary.change_mode(mode,0);temporary.show_clock(1000);temporary.configure_night(night,3000);
        temporary.tick(90000);temporary.configure_night(NightBehavior::off,100000);
        CHECK(temporary.clock_active(107999));temporary.tick(108000);CHECK(!temporary.clock_active(108000));
        temporary.tick(114999);CHECK(temporary.page==0);temporary.tick(115000);CHECK(temporary.page==1);
        Navigation permanent;permanent.configure_clock(false,10,true,0);permanent.configure_night(night,1000);
        permanent.tick(90000);permanent.configure_night(NightBehavior::off,100000);
        CHECK(permanent.permanent_clock()&&permanent.clock_active(100000)&&!permanent.display_sleeping());
        CHECK(permanent.dismiss_clock(100001)&&!permanent.clock_active(100001));
        // A clock tap leaves a rotating/temporary clock too, but never clears
        // an explicitly saved permanent clock. Wake is not written to settings.
        for(unsigned underlying=0;underlying<3;++underlying){
            Navigation back;back.change_mode(mode,0);back.configure_clock(true,10,underlying==2,0);
            if(underlying==0){back.tick(8000);back.tick(14000);back.tick(20000);CHECK(back.page==3);}
            if(underlying==1)back.show_clock(21000);
            NightMode controller;s.behavior=NightBehavior::clock;
            back.configure_night(controller.update(s,night_time(23,0),22000),22000);
            CHECK(back.night_clock()&&back.clock_active(23000));
            CHECK(controller.wake(back,23000));CHECK(!back.night_clock()&&back.clock_active(23000)==(underlying==2));
            if(underlying==0)CHECK(back.page==2);
            back.configure_night(controller.update(s,night_time(23,0),33000),33000);CHECK(back.night_clock());
            back.configure_night(controller.update(s,night_time(7,0),34000),34000);
            CHECK(!back.night_clock()&&back.permanent_clock()==(underlying==2));
        }
        // Switching night presentation directly keeps one continuous pause.
        Navigation switches;switches.configure_night(NightBehavior::clock,2000);switches.configure_night(NightBehavior::sleep,5000);
        switches.configure_night(NightBehavior::dim,10000);switches.tick(15999);CHECK(switches.page==0);switches.tick(16000);CHECK(switches.page==1);
    }
}
