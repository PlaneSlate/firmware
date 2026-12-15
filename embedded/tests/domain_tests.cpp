#include "planeslate/domain.hpp"
#include "planeslate/sky_view.hpp"
#include "planeslate/reference_mappings.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>

using namespace planeslate;
unsigned checks = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { std::cerr << __FILE__ << ':' << __LINE__ << " failed: " << #__VA_ARGS__ << '\n'; std::exit(1); } } while (false)
#include "reference_cases.hpp"
#include "night_mode_cases.hpp"

Aircraft aircraft(std::string id = "4b1801") {
    Aircraft a;
    a.icao24 = id; a.callsign = "SWR2806"; a.registration = "HB-JCA";
    a.type_icao = "A20N"; a.airline_icao = "SWR";
    a.position = Position{46.9, -20}; a.altitude_ft = 34000; a.speed_kt = 440; a.on_ground = false;
    return a;
}
struct Provider : TrackingProvider {
    std::map<std::string, FetchResult> callsigns;
    FetchResult hex{true, {}, {}}, point{true, {}, {}};
    std::vector<std::string> queried;
    FetchResult by_callsign(const std::string& value) override {
        queried.push_back("callsign:" + value);
        return callsigns.count(value) ? callsigns[value] : FetchResult{true, {}, {}};
    }
    FetchResult by_hex(const std::string& value) override { queried.push_back("hex:" + value); return hex; }
    FetchResult by_point(Position, unsigned radius) override { CHECK(radius == 250); queried.push_back("point"); return point; }
};
struct Routes : RouteLookup {
    std::map<std::string, Route> values;
    std::optional<Route> lookup(const std::string& value) override {
        if (values.count(value)) return values[value];
        return std::nullopt;
    }
};

void tracking_cases() {
    Tracking t;
    Provider provider;
    Routes routes;
    auto a = aircraft();
    provider.callsigns["SWR2806"] = {true, {a}, {}};
    CHECK(t.start("lx-2806", reference::mappings));
    CHECK(refresh_tracking(t, provider, routes, 0));
    CHECK(t.record().state == TrackingState::tracking);
    CHECK(t.record().icao24 == a.icao24);
    CHECK(distance_km({47.4, 8.5}, *a.position) > 1000);
    t.retain_livery("generation-7/swr-a20n", true);
    CHECK(refresh_tracking(t, provider, routes, 30000));
    CHECK(t.record().state == TrackingState::stale);
    CHECK(t.record().last->registration == "HB-JCA");
    CHECK(t.age(60000) == 60000);
    CHECK(t.record().livery == "generation-7/swr-a20n");
    provider.hex = {true, {aircraft("aaaaaa")}, {}};
    CHECK(refresh_tracking(t, provider, routes, 90000));
    CHECK(t.record().icao24 == a.icao24);
    CHECK(t.record().state == TrackingState::stale);
    a.registration.clear(); a.type_icao.clear(); a.airline_icao.clear();
    a.speed_kt.reset(); a.altitude_ft.reset();
    provider.hex = {true, {a}, {}};
    CHECK(refresh_tracking(t, provider, routes, 120000));
    CHECK(t.record().state == TrackingState::tracking);
    CHECK(t.record().last->registration == "HB-JCA");
    CHECK(!t.record().last->altitude_ft);
    CHECK(!t.record().last->speed_kt);
    t.retain_livery("silhouette", false);
    CHECK(t.record().livery == "generation-7/swr-a20n");
    CHECK(provider.queried.back() == "hex:4b1801");
    a.on_ground = true; a.speed_kt = 10; a.altitude_ft = 0;
    t.accept({a}, 180000);
    Aircraft sparse = a; sparse.on_ground.reset(); sparse.speed_kt.reset(); sparse.altitude_ft.reset();
    t.accept({sparse}, 240000);
    CHECK(t.record().landing_points == 1);
    t.accept({a}, 300000); t.accept({a}, 360000);
    CHECK(t.record().state == TrackingState::landed);
    t.retain_livery("different", true);
    CHECK(t.record().livery == "generation-7/swr-a20n");
    t.tick(659999); CHECK(t.record().state == TrackingState::landed);
    t.tick(660000); CHECK(t.record().state == TrackingState::idle);
    CHECK(t.record().livery.empty());

    CHECK(t.start("LX2806", reference::mappings));
    t.accept({aircraft("aaaaaa"), aircraft("bbbbbb"), aircraft("aaaaaa")}, 0);
    CHECK(t.record().state == TrackingState::searching);
    CHECK(t.record().candidates.size() == 2);
    CHECK(!t.choose("cccccc", 0));
    CHECK(t.choose("BBBBBB", 0));
    CHECK(t.record().icao24 == "bbbbbb");
    t.stop(); CHECK(t.record().state == TrackingState::idle);
    CHECK(t.record().candidates.empty());
    CHECK(!t.start("garbage", reference::mappings));
    CHECK(t.record().state == TrackingState::idle);

    auto operating = aircraft();
    operating.callsign = "AEE5ZH";
    Provider operating_provider;
    operating_provider.callsigns[operating.callsign] = {true, {operating}, {}};
    CHECK(t.start("aee5zh", reference::mappings));
    CHECK(t.record().state == TrackingState::searching);
    CHECK(t.record().requested == operating.callsign);
    CHECK(refresh_tracking(t, operating_provider, routes, 0));
    CHECK(operating_provider.queried == std::vector<std::string>{"callsign:AEE5ZH"});
    CHECK(t.record().state == TrackingState::tracking);
    CHECK(t.record().icao24 == operating.icao24);
}

void worldwide_route_cases() {
    Tracking t;
    Provider p;
    Routes routes;
    Route route{"LSZH", "LSGG", {47.45, 8.55}, {46.24, 6.10}};
    routes.values["LX2806"] = route;
    routes.values["SWR7AB"] = route;
    routes.values["SWR9CD"] = {"LSZH", "KJFK", {47.45, 8.55}, {40.64, -73.77}};
    auto match = aircraft(); match.callsign = "SWR7AB";
    auto other = aircraft("aaaaaa"); other.callsign = "SWR9CD";
    p.point = {true, {match, other}, {}};
    CHECK(t.start("LX2806", reference::mappings));
    CHECK(refresh_tracking(t, p, routes, 1234));
    CHECK(t.record().icao24 == match.icao24);
    CHECK(t.record().last->callsign == "SWR7AB");
    CHECK(std::count(p.queried.begin(), p.queried.end(), "point") == 2);
    p.hex.ok = false;
    CHECK(!refresh_tracking(t, p, routes, 2000));
    CHECK(t.record().state == TrackingState::stale);
    t.stop(); CHECK(refresh_tracking(t, p, routes, 3000));
    CHECK(t.start("LX2806", reference::mappings));
    p.point.aircraft.assign(max_aircraft + 1, match);
    CHECK(!refresh_tracking(t, p, routes, 4000));
    CHECK(t.record().state == TrackingState::searching);
}

void navigation_cases() {
    Navigation nav;
    auto a = aircraft(), b = aircraft("bbbbbb");
    a.position = Position{0, 0.1}; b.position = Position{0, 0.2};
    auto population = local_population({b, a}, {0, 0}, Radius::normal);
    CHECK(population.size() == 2);
    nav.reconcile_selection(population);
    CHECK(nav.selected_icao24 == a.icao24);
    nav.tick(7999); CHECK(nav.page == 0);
    nav.tick(8000); CHECK(nav.page == 1);
    nav.tick(14000); CHECK(nav.page == 2);
    nav.interact(Gesture::tap, 14000, population);
    CHECK(nav.statistics == StatsPage::today);
    nav.tick(43999); CHECK(nav.page == 2);
    nav.interact(Gesture::up, 43999, population);
    CHECK(nav.selected_icao24 == b.icao24);
    nav.tick(73998); CHECK(nav.page == 2);
    nav.tick(73999); CHECK(nav.page == 0);
    nav.select_marker(a.icao24, 74000, population);
    CHECK(nav.page == 0 && nav.selected_icao24 == a.icao24);
    nav.interact(Gesture::long_press, 75000, population);
    nav.tick(200000); CHECK(nav.page == 0 && nav.menu_open);
    nav.close_menu(200000); nav.tick(229999); CHECK(nav.page == 0);
    nav.tick(230000); CHECK(nav.page == 1);
    nav.change_mode(Mode::tracking, 240000);
    nav.interact(Gesture::up, 240001, population);
    CHECK(nav.selected_icao24 == a.icao24);
    CHECK(std::string(nav.screen()) == "Flight");
    nav.interact(Gesture::left, 240002, population);
    CHECK(std::string(nav.screen()) == "Track");
    nav.interact(Gesture::left, 240003, population);
    CHECK(std::string(nav.screen()) == "Flight Info");
    nav.sleep(240004); nav.tick(999999); CHECK(nav.page == 2);
    nav.interact(Gesture::left, 1000000, population);
    CHECK(!nav.sleeping && nav.page == 2); // Wake consumes the gesture.
    CHECK(!nav.set_duration(3, 10)); CHECK(!nav.set_duration(0, 0));
    CHECK(nav.set_duration(0, 9));
    nav.change_mode(Mode::local, 1000001);
    nav.reconcile_selection({}); CHECK(nav.selected_icao24.empty());
}

void local_cases() {
    CHECK(!radius_from_km(15)); CHECK(radius_from_km(25) == Radius::normal);
    auto a = aircraft(), b = aircraft("bbbbbb"), c = aircraft("cccccc");
    a.position = Position{0, 0.1}; b.position = Position{0, 0.3}; c.position = Position{0, 0.01};
    c.vehicle = true;
    CHECK(local_population({a, b, c}, {0, 0}, Radius::near).empty());
    auto values = local_population({a, a, b, c}, {0, 0}, Radius::normal);
    CHECK(values.size() == 1);
    CHECK(local_population({a, b, c}, {0, 0}, Radius::far).size() == 2);
    auto stats = now_statistics(values);
    CHECK(stats.aircraft_count == 1 && stats.airlines == 1 && stats.common_type == "A20N");
    CHECK(stats.nearest_km && *stats.nearest_km > 11 && *stats.nearest_km < 12);
    a.on_ground = true;
    CHECK(local_population({a}, {0, 0}, Radius::normal).empty());
    CHECK(local_population({a}, {0, 0}, Radius::normal, true).size() == 1);
    a.position = Position{NAN, 0};
    CHECK(local_population({a}, {0, 0}, Radius::far, true).empty());
    CHECK(!now_statistics({}).nearest_km);
    CHECK(now_statistics({}).types==0);
    Aircraft type_a,type_b,type_c;type_a.type_icao="A320";type_b.type_icao="A320";type_c.type_icao="B738";
    CHECK(now_statistics({{type_a,1,0},{type_b,2,0},{type_c,3,0},{Aircraft{},4,0}}).types==2);
    CHECK(!now_statistics({}).highest_ft&&!now_statistics({}).fastest_kt);
    Aircraft slow,fast;slow.altitude_ft=1000;slow.speed_kt=0;fast.altitude_ft=22000;fast.speed_kt=480;
    auto extrema=now_statistics({{slow,1,0},{fast,2,0}});
    CHECK(extrema.highest_ft==22000&&extrema.fastest_kt==480);
    fast.altitude_ft.reset();fast.speed_kt.reset();
    extrema=now_statistics({{slow,1,0},{fast,2,0}});CHECK(extrema.highest_ft==1000&&extrema.fastest_kt==0);
    CHECK(freshness({}, 0, 30000) == Freshness::stale);
    CHECK(freshness(0, 37500, 30000) == Freshness::live);
    CHECK(freshness(0, 37501, 30000) == Freshness::delayed);
    CHECK(freshness(0, 60001, 30000) == Freshness::stale);
    CHECK(std::isfinite(distance_km({0, 0}, {0, 180})));
    CHECK(airline_mapping(reference::mappings, "swr") != nullptr);
    CHECK(type_mapping(reference::mappings, "a20n") != nullptr);
}

void flight_phase_cases(){
    Aircraft a;CHECK(flight_phase(a)==FlightPhase::unknown);
    a.on_ground=true;CHECK(flight_phase(a)==FlightPhase::ground);a.on_ground=false;
    a.altitude_ft=99;a.speed_kt=59;CHECK(flight_phase(a)==FlightPhase::ground);
    a.altitude_ft=100;a.speed_kt=60;CHECK(flight_phase(a)==FlightPhase::cruise);
    a.vertical_rate_fpm=501;CHECK(flight_phase(a)==FlightPhase::climb);
    a.vertical_rate_fpm=500;CHECK(flight_phase(a)==FlightPhase::cruise);
    a.vertical_rate_fpm=-500;CHECK(flight_phase(a)==FlightPhase::cruise);
    a.vertical_rate_fpm=-501;CHECK(flight_phase(a)==FlightPhase::descent);
    a.altitude_ft.reset();a.speed_kt.reset();CHECK(flight_phase(a)==FlightPhase::unknown);
    a.altitude_ft=NAN;a.speed_kt=NAN;CHECK(flight_phase(a)==FlightPhase::unknown);
}
void route_progress_cases(){
    Route route{"AAAA","BBBB",{0,0},{0,10}};
    Aircraft routed;routed.position=Position{0,5};routed.speed_kt=450;routed.heading_degrees=90;
    CHECK(route_plausible(route,routed));
    routed.heading_degrees=270;CHECK(!route_plausible(route,routed));
    routed.heading_degrees=90;routed.position=Position{2,5};CHECK(!route_plausible(route,routed));
    routed.position=Position{0,-5};CHECK(!route_plausible(route,routed));
    routed.position=Position{0,.5};routed.heading_degrees=270;CHECK(route_plausible(route,routed));
    routed.position=Position{0,5};routed.speed_kt=90;CHECK(route_plausible(route,routed));
    routed.speed_kt=450;routed.heading_degrees.reset();CHECK(route_plausible(route,routed));
    routed.heading_degrees=NAN;CHECK(route_plausible(route,routed));
    routed.position.reset();CHECK(route_plausible(route,routed));
    Route qatar{"OTHH","YMML",{25.273,51.608},{-37.673,144.843}};
    routed.position=Position{64.14,-21.94};routed.heading_degrees=90;CHECK(!route_plausible(qatar,routed));
    Route plausible_dateline{"AAAA","BBBB",{0,170},{0,-170}};
    routed.position=Position{0,180};routed.heading_degrees=90;CHECK(route_plausible(plausible_dateline,routed));
    routed.heading_degrees=270;CHECK(!route_plausible(plausible_dateline,routed));
    CHECK(route_progress(route,Position{0,0})==0.0);
    CHECK(std::abs(*route_progress(route,Position{0,5})-0.5)<0.000001);
    CHECK(route_progress(route,Position{0,10})==1.0);
    CHECK(route_progress(route,Position{0,20})==1.0);
    CHECK(!route_progress(route,{}));CHECK(!route_progress(route,Position{NAN,0}));
    route.destination_position=route.origin_position;CHECK(!route_progress(route,Position{0,1}));
    route.origin_position={0,179};route.destination_position={0,-179};
    CHECK(std::abs(*route_progress(route,Position{0,180})-0.5)<0.000001);
    route={"AAAA","BBBB",{0,0},{0,10}};
    auto m=route_metrics(route,{20,5});CHECK(m);
    CHECK(std::abs(m->progress-.5)<1e-10); // Sideways distance cannot advance progress.
    CHECK(std::abs(m->cross_track_km-6371.0088*20*3.141592653589793/180)<1e-8);
    CHECK(std::abs(m->ideal_position.latitude)<1e-10&&std::abs(m->ideal_position.longitude-5)<1e-10);
    CHECK(std::abs(m->remaining_km-m->total_km/2)<1e-8);
    auto behind=route_metrics(route,{2,-3}),beyond=route_metrics(route,{2,15});CHECK(behind&&beyond);
    CHECK(behind->along_track_km<0&&behind->progress==0&&behind->ideal_position.longitude==0);
    CHECK(beyond->progress==1&&beyond->remaining_km==0&&beyond->ideal_position.longitude==10);
    auto south=route_metrics(route,{-20,5});CHECK(south&&south->cross_track_km<0&&std::abs(south->progress-.5)<1e-10);
    CHECK(!route_metrics(route,{90,0})); // Projection onto equator is ambiguous.
    auto samples=great_circle_route(route);CHECK(samples&&samples->points.size()==65);
    double sum=0;
    for(unsigned i=1;i<samples->points.size();++i){CHECK(valid_position(samples->points[i]));sum+=distance_km(samples->points[i-1],samples->points[i]);}
    CHECK(std::abs(sum-samples->distance_km)<1e-6);
    CHECK(samples->points.front().longitude==0&&samples->points.back().longitude==10);
    Route reverse{"BBBB","AAAA",route.destination_position,route.origin_position};auto rev=route_metrics(reverse,{20,3});
    CHECK(rev&&std::abs(rev->progress-.7)<1e-10&&rev->cross_track_km<0);
    Route pacific{"KSFO","RJTT",{37.62,-122.38},{35.55,139.78}};
    auto ocean=great_circle_route(pacific);CHECK(ocean&&ocean->distance_km>8000&&ocean->distance_km<9000);
    CHECK(ocean->points[32].latitude>40&&std::abs(ocean->points[32].longitude)>150);
    auto halfway=route_metrics(pacific,ocean->points[32]);CHECK(halfway&&std::abs(halfway->progress-.5)<1e-10&&std::abs(halfway->cross_track_km)<1e-6);
    Route polar{"AAAA","BBBB",{80,-90},{80,90}};auto pole=great_circle_route(polar);
    CHECK(pole&&pole->points[32].latitude>89.99999);
    auto polar_mid=route_metrics(polar,pole->points[32]);CHECK(polar_mid&&std::abs(polar_mid->progress-.5)<1e-8);
    Route dateline{"AAAA","BBBB",{0,179},{0,-179}};auto date=great_circle_route(dateline);
    CHECK(date&&std::abs(std::abs(date->points[32].longitude)-180)<1e-8);
    CHECK(std::abs(route_metrics(dateline,{10,-180})->progress-.5)<1e-8);
    Route tiny{"AAAA","BBBB",{0,0},{0,.0001}};CHECK(great_circle_route(tiny));
    tiny.destination_position.longitude=.000001;CHECK(!great_circle_route(tiny));
    for(Position end:std::array<Position,5>{{{0,0},{0,180},{0,179.9999},{NAN,0},{91,0}}}){
        Route invalid{"AAAA","BBBB",{0,0},end};CHECK(!great_circle_route(invalid)&&!route_metrics(invalid,{0,1}));
    }
    CHECK(!route_metrics(route,{0,181}));CHECK(!route_metrics(route,{NAN,0}));
}

int main() {
    night_mode_cases();
    { // A clock tap restores the real previous page without a new touch pause.
        for(Mode mode:{Mode::local,Mode::tracking})for(unsigned page=0;page<3;++page){
            Navigation n;n.mode=mode;n.page=page;n.selected_icao24="abcdef";
            n.show_clock(2000);CHECK(n.dismiss_clock(5000));
            CHECK(n.page==page&&n.mode==mode&&n.selected_icao24=="abcdef"&&!n.clock_active(5000));
            const Millis next=page==0?11000:9000;
            n.tick(next-1);CHECK(n.page==page);n.tick(next);CHECK(n.page==(page+1)%3);
        }
        Navigation rotation;rotation.configure_clock(true,10,false,0);
        rotation.tick(8000);rotation.tick(14000);rotation.tick(20000);CHECK(rotation.page==3);
        CHECK(rotation.dismiss_clock(22000)&&rotation.page==2);
        rotation.tick(27999);CHECK(rotation.page==2);rotation.tick(28000);CHECK(rotation.page==3);
        Navigation skipped;skipped.configure_clock(true,10,false,0);skipped.set_screens({{false,true,false}});
        skipped.tick(8000);skipped.tick(14000);CHECK(skipped.page==3);
        skipped.dismiss_clock(15000);CHECK(skipped.page==1);skipped.tick(20999);CHECK(skipped.page==1);
        Navigation backwards;backwards.configure_clock(true,10,false,0);backwards.interact(Gesture::right,1000,{});
        CHECK(backwards.page==3&&backwards.clock_active(1000));
        CHECK(backwards.dismiss_clock(1100)&&backwards.page==0);
        for(Mode mode:{Mode::local,Mode::tracking})for(bool extras:{false,true}){
            Navigation gestures;gestures.mode=mode;gestures.configure_clock(true,10,false,0);gestures.auto_rotate=false;
            if(extras)gestures.configure_extra(5,true,true,15);
            const std::vector<unsigned> sequence=extras?std::vector<unsigned>{0,1,2,3,5}:std::vector<unsigned>{0,1,2,3};
            for(Gesture direction:{Gesture::left,Gesture::right}){
                gestures.page=0;unsigned index=0;
                for(unsigned i=0;i<24;++i){index=(index+(direction==Gesture::left?1:sequence.size()-1))%sequence.size();gestures.interact(direction,1000+i,{});CHECK(gestures.page==sequence[index]);CHECK(gestures.clock_active(1000+i)==(sequence[index]==3));}
            }
            gestures.configure_clock(false,10,false,2000);gestures.page=2;
            gestures.interact(Gesture::left,2100,{});CHECK(gestures.page==(extras?5u:0u)&&!gestures.clock_active(2100));
        }
        {Navigation aircraft;aircraft.configure_clock(true,10,false,0);Aircraft first,second;first.icao24="abc001";second.icao24="abc002";std::vector<PositionedAircraft> visible{{first,1,0},{second,2,0}};aircraft.selected_icao24=first.icao24;
        aircraft.interact(Gesture::up,1000,visible);CHECK(aircraft.selected_icao24==second.icao24&&aircraft.page==0&&!aircraft.clock_active(1000));
        aircraft.interact(Gesture::down,1100,visible);CHECK(aircraft.selected_icao24==first.icao24&&aircraft.page==0&&!aircraft.clock_active(1100));}
        Navigation permanent;permanent.configure_clock(false,10,true,3000);CHECK(permanent.dismiss_clock(7000));
        CHECK(!permanent.permanent_clock()&&!permanent.clock_active(7000));
        permanent.tick(11999);CHECK(permanent.page==0);permanent.tick(12000);CHECK(permanent.page==1);
        Navigation inactive;CHECK(!inactive.dismiss_clock(5000));inactive.tick(8000);CHECK(inactive.page==1);
        Navigation disabled;disabled.configure_clock(true,10,false,0);disabled.tick(8000);disabled.tick(14000);disabled.tick(20000);
        disabled.configure_clock(false,10,false,21000);CHECK(disabled.page==2&&!disabled.clock_active(21000));
    }
    {
        Navigation n;n.show_clock(3000);CHECK(n.clock_active(3000)&&n.page==0);
        n.tick(12999);CHECK(n.page==0);n.tick(13000);CHECK(!n.clock_active(13000)&&n.page==0);
        n.tick(17999);CHECK(n.page==0);n.tick(18000);CHECK(n.page==1);
        Navigation again;again.selected_icao24="abcdef";again.show_clock(3000);again.show_clock(5000);
        again.tick(14999);CHECK(again.clock_active(14999));again.tick(15000);CHECK(again.page==0&&again.selected_icao24=="abcdef");
        again.tick(19999);CHECK(again.page==0);again.tick(20000);CHECK(again.page==1);
        Navigation rotation_clock;rotation_clock.configure_clock(true,5,false,0);
        rotation_clock.tick(8000);rotation_clock.tick(14000);rotation_clock.tick(20000);CHECK(rotation_clock.page==3&&std::string(rotation_clock.screen())=="Clock");
        rotation_clock.tick(24999);CHECK(rotation_clock.page==3);rotation_clock.tick(25000);CHECK(rotation_clock.page==0);
        rotation_clock.configure_clock(false,5,true,28000);rotation_clock.tick(100000);CHECK(rotation_clock.clock_active(100000)&&rotation_clock.page==0);
        rotation_clock.show_clock(101000);rotation_clock.configure_clock(false,5,false,110000);
        rotation_clock.tick(114999);CHECK(rotation_clock.page==0);rotation_clock.tick(115000);CHECK(rotation_clock.page==1);
        Navigation touch;const auto before=touch;touch.touch_activity(2000);touch=before;touch.show_clock(2500);
        touch.tick(12500);touch.tick(17999);CHECK(touch.page==0);touch.tick(18000);CHECK(touch.page==1);
        Navigation disabled;disabled.page=3;disabled.configure_clock(false,10,false,0);CHECK(disabled.page==0);
        Navigation mode;mode.show_clock(1000);mode.change_mode(Mode::tracking,2000);CHECK(!mode.clock_active(2000)&&mode.mode==Mode::tracking);
        Navigation menu;menu.configure_clock(false,10,true,3000);menu.interact(Gesture::long_press,5000,{});CHECK(menu.menu_open);
        menu.close_menu(6000);menu.configure_clock(false,10,false,13000);menu.tick(17999);CHECK(menu.page==0);menu.tick(18000);CHECK(menu.page==1);
        Navigation sleep_clock;sleep_clock.configure_clock(false,10,true,3000);sleep_clock.sleep(5000);sleep_clock.interact(Gesture::tap,6000,{});CHECK(!sleep_clock.sleeping);
        sleep_clock.configure_clock(false,10,false,13000);sleep_clock.tick(17999);CHECK(sleep_clock.page==0);sleep_clock.tick(18000);CHECK(sleep_clock.page==1);
    }
    Navigation rotation;
    rotation.set_screens({{false,true,false}});
    CHECK(rotation.set_duration(0,1));rotation.tick(1000);CHECK(rotation.page==1);
    rotation.tick(7000);CHECK(rotation.page==1);
    rotation.interact(Gesture::left,8000,{});CHECK(rotation.page==1);
    rotation.tick(37000);CHECK(rotation.page==1);
    rotation.tick(38000);CHECK(rotation.page==1);
    rotation.change_mode(Mode::tracking,39000);rotation.set_screens({{true,false,true}});
    rotation.tick(40000);CHECK(rotation.page==2);
    rotation.auto_rotate=false;rotation.tick(999999);CHECK(rotation.page==2);
    {
        CHECK(sky_symbol_heading(90,0)==90);CHECK(sky_symbol_heading(270,0)==270);
        CHECK(sky_symbol_heading(90,90)==0);CHECK(sky_symbol_heading(0,90)==270);
        CHECK(sky_symbol_heading(1,359)==2);CHECK(sky_symbol_heading(359,1)==358);
        CHECK(!sky_symbol_heading({},0));CHECK(!sky_symbol_heading(std::nan(""),0));
        CHECK(sky_pan(0,-300,120,1200,2)==60);
        CHECK(sky_pan(359,-10,120,1200)==0);CHECK(sky_pan(1,20,120,1200)==359);CHECK(sky_pan(225,-600,120,1200)==285);CHECK(sky_pan(0,1280,360,580)>=0);double centre=359;for(int i=0;i<1000;++i){centre=sky_pan(centre,-23,180,580);CHECK(centre>=0&&centre<360);}
        Aircraft flag;flag.icao24="ac2154";flag.registration="N8808Q";flag.airline_icao="SWR";CHECK(registration_country_code(flag)=="US");flag.icao24="4b1801";CHECK(registration_country_code(flag)=="CH");flag.icao24="3c6750";CHECK(registration_country_code(flag)=="DE");flag.icao24="";CHECK(registration_country_code(flag).empty());flag.registration_country="gb";CHECK(registration_country_code(flag)=="GB");
        Aircraft a; a.position=Position{0,1};a.altitude_ft=35000;
        auto sky=sky_position({0,0},0,a);CHECK(sky&&std::abs(sky->bearing-90)<1e-8&&sky->approximate);CHECK(sky->elevation>4&&sky->elevation<6);
        a.position=Position{1,0};sky=sky_position({0,0},0,a);CHECK(sky&&std::abs(sky->bearing)<1e-8);
        a.position=Position{-1,0};sky=sky_position({0,0},0,a);CHECK(sky&&std::abs(sky->bearing-180)<1e-8);
        a.position=Position{0,0};sky=sky_position({0,0},0,a);CHECK(sky&&sky->elevation>89.99);
        a.position=Position{0,1};a.altitude_ft=0;sky=sky_position({0,0},0,a);CHECK(sky&&sky->elevation<0);CHECK(!sky_projection(*sky,90,120));
        a.altitude_ft.reset();CHECK(!sky_position({0,0},0,a));a.geometric_altitude_ft=35000;CHECK(sky_position({0,0},0,a));CHECK(!sky_position({0,0},{},a));
        for(double centre:{0.,180.,225.,359.})for(double fov:{90.,120.,180.}){
            SkyPosition point;point.elevation=30;point.bearing=centre;auto projected=sky_projection(point,centre,fov);CHECK(projected&&std::abs(projected->first-.5)<1e-9&&std::abs(projected->second-.5)<1e-9);
            for(double sign:{-1.,1.}){point.bearing=std::fmod(centre+sign*fov/2+360,360);projected=sky_projection(point,centre,fov);CHECK(projected&&std::abs(projected->first-(sign+1)/2)<1e-9);point.bearing+=sign*.01;CHECK(!sky_projection(point,centre,fov));}
        }
        SkyPosition p;p.bearing=359;p.elevation=0;CHECK(sky_projection(p,0,120));p.elevation=90;CHECK(!sky_projection(p,0,120));
        Aircraft approaching;
        approaching.position=Position{0,-.05};approaching.speed_kt=216;approaching.heading_degrees=90;
        approaching.position_age_reference=60000;approaching.position_seen_seconds=2;
        const std::array<SkyObservation,2> history{{{{0,-.09},20000},{{0,-.07},40000}}};
        auto flyby=sky_flyby({.02,0},approaching,62000,history);
        CHECK(flyby&&std::abs(flyby->seconds-46)<.1&&std::abs(flyby->distance_km-2.224)<.01&&flyby->bearing==180);
        flyby=sky_flyby({0,0},approaching,62000,history);CHECK(flyby&&!flyby->bearing);
        CHECK(!sky_flyby({.02,0},approaching,88000,history)); // Position age reaches 30 seconds.
        CHECK(!sky_flyby({0,-.08},approaching,62000,history)); // Closest approach has passed.
        CHECK(!sky_flyby({0,.5},approaching,62000,history)); // Beyond the forecast horizon.
        auto turn=history;turn[0].position={-.02,-.07};
        CHECK(!sky_flyby({.02,0},approaching,62000,turn));
        approaching.heading_degrees=55;CHECK(!sky_flyby({.02,0},approaching,62000,history));
        approaching.heading_degrees=90;approaching.on_ground=true;
        CHECK(!sky_flyby({.02,0},approaching,62000,history));
        approaching.on_ground=false;approaching.position_seen_seconds.reset();
        CHECK(!sky_flyby({.02,0},approaching,62000,history));
        Navigation n;n.configure_extra(5,true,true,15);n.auto_rotate=false;n.page=2;n.interact(Gesture::left,1000,{});CHECK(n.page==5);n.interact(Gesture::left,2000,{});CHECK(n.page==0);n.configure_extra(5,false,true,15);n.page=2;n.interact(Gesture::left,3000,{});CHECK(n.page==0);
    }
    {
        Navigation weather;weather.configure_weather(true,false,15);weather.auto_rotate=false;
        weather.page=4;weather.interact(Gesture::left,1000,{});CHECK(weather.page==0);
        weather.page=4;weather.interact(Gesture::right,2000,{});CHECK(weather.page==2);
        weather.page=4;weather.configure_clock(true,10,false,3000);weather.interact(Gesture::right,4000,{});CHECK(weather.page==3);CHECK(weather.dismiss_clock(4100)&&weather.page==4);
    }
    {
        Navigation local;
        local.auto_rotate=false;
        local.set_screens({{true,true,false}});
        local.configure_weather(true,false,15);
        local.configure_extra(5,true,false,15);
        local.configure_extra(today_over_page,true,true,15);
        local.interact(Gesture::left,1000,{});CHECK(local.page==1);
        local.interact(Gesture::left,2000,{});CHECK(local.page==today_over_page);
        local.interact(Gesture::left,3000,{});CHECK(local.page==0);
        local.interact(Gesture::right,4000,{});CHECK(local.page==today_over_page);
        local.interact(Gesture::right,5000,{});CHECK(local.page==1);
        local.interact(Gesture::right,6000,{});CHECK(local.page==0);
    }
    flight_phase_cases(); route_progress_cases(); reference_cases(); tracking_cases(); worldwide_route_cases(); navigation_cases(); local_cases();
    std::cout << checks << " domain checks passed\n";
}
