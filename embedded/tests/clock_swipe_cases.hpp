#pragma once
void clock_swipe_cases(){
    for(unsigned width:{360u,800u,1280u})for(Mode mode:{Mode::local,Mode::tracking})for(Gesture direction:{Gesture::left,Gesture::right}){
        Navigation nav;nav.mode=mode;nav.auto_rotate=false;nav.selected_icao24="abcdef";
        nav.configure_clock(true,10,false,0);nav.configure_weather(width==1280,true,15);nav.configure_extra(5,width>=800&&mode==Mode::local,true,15);nav.page=3;
        const unsigned height=width==1280?720:width;ui::Gestures gestures;
        const int from=direction==Gesture::left?width*3/4:width/4,to=direction==Gesture::left?width/4:width*3/4;
        CHECK(!gestures.sample(ports::TouchSample{from,int(height/2),true,1000},1000,width));
        CHECK(!gestures.sample(ports::TouchSample{to,int(height/2),true,1100},1100,width));
        auto release=ports::TouchSample{to,int(height/2),false,1200};release.contacts=0;
        auto action=gestures.sample(release,1200,width);CHECK(action&&action->gesture==direction);
        CHECK(ui::swipe_clock(nav,action->gesture,1200,{}));
        const unsigned next=direction==Gesture::right?2:width==1280?4:width==800&&mode==Mode::local?5:0;
        CHECK(nav.page==next&&!nav.clock_active(1200)&&nav.mode==mode&&nav.selected_icao24=="abcdef");
        Navigation overlay;overlay.page=1;overlay.show_clock(1000);
        CHECK(ui::swipe_clock(overlay,direction,1200,{}));CHECK(overlay.page==(direction==Gesture::left?2u:0u)&&!overlay.clock_active(1200));
    }
    for(unsigned width:{360u,800u,1280u})for(Gesture direction:{Gesture::left,Gesture::right}){
        Navigation entry;entry.auto_rotate=false;entry.configure_clock(true,10,false,0);entry.page=direction==Gesture::left?2:0;
        ui::Gestures gesture;const int from=direction==Gesture::left?width*3/4:width/4,to=direction==Gesture::left?width/4:width*3/4;
        CHECK(!gesture.sample(ports::TouchSample{from,180,true,1000},1000,width));
        CHECK(!gesture.sample(ports::TouchSample{to,180,true,1100},1100,width));
        auto release=ports::TouchSample{to,180,false,1200};release.contacts=0;
        auto action=gesture.sample(release,1200,width);CHECK(action&&action->gesture==direction);
        entry.interact(action->gesture,1200,{});CHECK(entry.page==3&&entry.clock_active(1200));
        CHECK(entry.dismiss_clock(1300)&&entry.page==(direction==Gesture::left?2u:0u));
        entry.interact(Gesture::up,1400,{});CHECK(!entry.clock_active(1400));
    }
    Navigation nav;nav.configure_clock(true,10,false,0);nav.page=3;
    CHECK(!ui::swipe_clock(nav,Gesture::tap,1000,{}));CHECK(nav.page==3);
    CHECK(!ui::swipe_clock(nav,Gesture::up,1000,{}));CHECK(nav.page==3);
    nav.configure_night(NightBehavior::clock,2000);CHECK(!ui::swipe_clock(nav,Gesture::left,2100,{}));CHECK(nav.night_clock()&&nav.page==3);
    nav.configure_night(NightBehavior::off,2200);nav.configure_clock(true,10,true,2300);
    CHECK(!ui::swipe_clock(nav,Gesture::right,2400,{}));CHECK(nav.permanent_clock()&&nav.clock_active(2400));
    nav.configure_clock(true,10,false,2500);nav.page=3;nav.menu_open=true;
    CHECK(!ui::swipe_clock(nav,Gesture::left,2600,{}));CHECK(nav.page==3&&nav.menu_open);
}
