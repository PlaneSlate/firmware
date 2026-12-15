#include "planeslate/wifi_roaming.hpp"
#include <cstdlib>
#include <iostream>
#define CHECK(c) do{++checks;if(!(c))std::abort();}while(false)
int main(){
    using Policy=planeslate::WifiMeshCandidates;
    unsigned checks=0;Policy p;
    const Policy::Radio a{2,0,0,0,0,1},b{2,0,0,0,0,2},c{2,0,0,0,0,3},d{2,0,0,0,0,4};
    p.begin_scan(100);p.add(a,1,-36);p.add(b,1,-74);p.add(c,6,-82);p.add(d,11,-93);
    CHECK(p.best(100)->radio==a);
    CHECK(p.failed(a,15,200));CHECK(p.best(201)->radio==b);
    CHECK(p.failed(b,204,300));CHECK(p.best(301)->radio==c);
    CHECK(p.failed(c,202,400));CHECK(p.best(401)->radio==d);
    CHECK(p.failed(d,201,500));CHECK(!p.best(501));
    // A new scan must not forget failures or force a -75 dBm admission gate.
    p.begin_scan(600);p.add(a,1,-30);p.add(c,6,-81);
    CHECK(!p.best(601));p.succeeded(c);CHECK(p.best(602)->radio==c);
    CHECK(p.blocked(a,603));CHECK(!p.failed(c,8,604));CHECK(p.best(605)->radio==c);
    CHECK(!p.failed({},15,605));CHECK(!p.failed({255,255,255,255,255,255},15,605));
    CHECK(!p.blocked(a,300200));CHECK(p.best(300200)->radio==a);
    CHECK(!p.best(300601));
    p.reset();CHECK(!p.best(1));CHECK(!p.blocked(a,1));
    // Cooldowns survive the 32-bit millis rollover.
    p.begin_scan(0xfffffff0u);p.add(a,1,-36);p.add(b,1,-80);
    p.failed(a,15,0xfffffff8u);CHECK(p.best(32)->radio==b);CHECK(p.blocked(a,32));
    p.succeeded(a);CHECK(p.best(33)->radio==a);
    // Retain the strongest eight candidates, independent of scan ordering.
    p.reset();p.begin_scan(10);
    for(unsigned i=0;i<32;++i){Policy::Radio r{2,0,0,0,1,static_cast<unsigned char>(i)};p.add(r,1,-94+int(i));}
    CHECK(p.best(11)->rssi==-63);
    p.add(a,0,-20);p.add(a,15,-20);p.add(a,1,-96);CHECK(p.best(12)->rssi==-63);
    // Association without an IP must cool down after the local attempt expires,
    // even though the ensuing SDK disconnect reason is intentional (8).
    p.reset();p.begin_scan(10);p.add(a,1,-36);p.add(b,1,-74);
    p.begin_attempt({},100);p.associated(a);CHECK(!p.attempt_timeout(1000));
    CHECK(p.attempt_timeout(45100)==a);CHECK(p.best(45101)->radio==b);
    CHECK(!p.failed(a,8,45102));CHECK(p.blocked(a,45103));
    p.begin_attempt(p.best(45104),45104);p.associated(b);p.got_ip();
    CHECK(!p.attempt_timeout(95104));CHECK(!p.blocked(b,95104));
    CHECK(p.blocked(a,95104));
    p.begin_attempt(p.best(95105),95105);p.associated(a);
    CHECK(p.attempt_timeout(140105)==b); // Late event cannot replace pinned identity.
    p.reset();p.begin_attempt({},1);CHECK(!p.attempt_timeout(45001));
    // Repeated attempts rotate through all available radios before expiry.
    for(unsigned run=0;run<100;++run){p.reset();p.begin_scan(100);p.add(a,1,-36);p.add(b,1,-74);p.add(c,1,-82);p.add(d,1,-93);
        for(const auto& radio:{a,b,c,d}){auto next=p.best(1000);CHECK(next&&next->radio==radio);p.failed(radio,15,1000);}
        CHECK(!p.best(1001));}
    // Full radio restart is bounded and never interrupts working Wi-Fi or setup.
    planeslate::WifiRadioRestart restart;
    CHECK(!restart.due(0,false,false,2));
    CHECK(!restart.due(100,true,false,3));
    CHECK(!restart.due(200,false,true,3));
    CHECK(restart.due(300,false,false,3));
    CHECK(!restart.due(300299,false,false,99));
    CHECK(restart.due(300300,false,false,3));
    CHECK(!restart.due(700000,true,false,99));
    CHECK(!restart.due(700000,false,true,99));
    CHECK(restart.due(700000,false,false,3));
    std::cout<<checks<<" mesh recovery checks passed\n";
}
