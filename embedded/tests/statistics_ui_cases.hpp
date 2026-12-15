#pragma once
#include "planeslate/plus_ui.hpp"
#include <limits>
void statistics_ui_cases(const std::string& output){
    LiveSnapshot live;live.today_available=true;live.today_incomplete=true;live.today.day="2026-11-03";live.traffic.last_success=1000;live.traffic.last_attempt_ok=true;
    const char* ids[]={"SWR","EZY","DLH","BAW","KLM"};const char* names[]={"SWISS","easyJet","Lufthansa","British Airways","KLM"};
    const char* types[]={"A20N","BCS3","B738","A333","PC12"};const char* type_names[]={"Airbus A320neo","Airbus A220-300","Boeing 737-800","Airbus A330-300","Pilatus PC-12"};
    for(unsigned i=0;i<12;++i){const unsigned group=i<5?0:i<8?1:i<10?2:i==10?3:4;Aircraft a;char hex[8];std::snprintf(hex,sizeof(hex),"%06x",0xabc000+i);a.icao24=hex;a.callsign=std::string(ids[group])+std::to_string(257+i);a.registration="REG-"+std::to_string(i);a.type_icao=types[group];a.airline_icao=ids[group];a.altitude_ft=3000+i*2000;a.speed_kt=160+i*25;auto c=std::make_shared<CatalogIdentity>();c->airline_id=ids[group];c->airline_name=names[group];c->airline_icao=ids[group];c->aircraft_name=type_names[group];a.catalog=c;live.traffic.population.push_back({a,10.6+i*4,100});}
    live.now=now_statistics(live.traffic.population);
    auto sorted=nearby_rows(live,NearbySort::distance);CHECK(sorted.size()==12&&sorted.front().key=="abc000");
    auto groups=nearby_groups(live,false);CHECK(groups.size()==5&&groups.front().count==5);
    auto filtered=nearby_rows(live,NearbySort::speed,1,"SWR");CHECK(filtered.size()==5&&filtered.front().key=="abc004");
    CHECK(nearby_rows(live,NearbySort::altitude,2,"BCS3").size()==3);
    // Missing and invalid metrics sort last. Legitimate negative altitudes remain valid.
    auto original=live.traffic.population;live.traffic.population[0].aircraft.altitude_ft=-50;live.traffic.population[1].aircraft.altitude_ft.reset();live.traffic.population[2].aircraft.altitude_ft=std::numeric_limits<double>::quiet_NaN();
    sorted=nearby_rows(live,NearbySort::altitude);CHECK(sorted[9].key=="abc000"&&sorted[10].key=="abc001"&&sorted[11].key=="abc002");
    live.traffic.population.push_back(live.traffic.population.front());CHECK(nearby_rows(live,NearbySort::distance).size()==12);
    auto duplicate_operator=std::make_shared<CatalogIdentity>(*live.traffic.population[0].aircraft.catalog);duplicate_operator->airline_id="named:other";duplicate_operator->airline_name="Different operator";live.traffic.population[0].aircraft.catalog=duplicate_operator;
    CHECK(nearby_groups(live,false).size()==6&&nearby_rows(live,NearbySort::distance,1,"named:other").size()==1);
    live.traffic.population=original;
    for(unsigned i=0;i<5;++i){TodayRank airline;airline.code=ids[i];airline.identity=ids[i];airline.name=names[i];airline.count=40-i*8;live.today.airlines.push_back(airline);TodayRank type;type.code=types[i];type.name=type_names[i];type.count=32-i*6;live.today.types.push_back(type);}
    const char* airports[]={"LSZH","EGLL","EDDF","LFPG","EHAM"};const char* airport_names[]={"Zürich","London Heathrow","Frankfurt","Paris Charles de Gaulle","Amsterdam Schiphol"};
    for(unsigned i=0;i<5;++i){TodayRank rank;rank.code=airports[i];rank.identity=airports[i];rank.name=airport_names[i];rank.count=i?22-i*4:42;live.today.destinations.push_back(rank);}
    Settings settings;settings.language="de";settings.speed_knots=false;Navigation nav;nav.page=2;ui::View view{settings,nav,live,2000,false,{}};ui::PlusControls controls;
    std::vector<std::uint16_t> pixels(1280*720+2,0x1234),aux(1280*720);ui::Canvas canvas(pixels.data()+1,1280,720);
    JsonDocument metadata;std::ifstream file(output+"/statistics-preview-assets.json");if(file)deserializeJson(metadata,file);
    {
        const auto original=live;const auto preferences=settings;
        auto graphic=[&](const char* family,const char* key){DirectoryFiles files(output);const auto m=metadata[family][key];LiveryResult png;png.status=LiveryStatus::exact;png.path=m["path"]|"";png.hash=m["sha256"]|"";png.bytes=m["bytes"]|0u;png.width=m["width"]|0u;png.height=m["height"]|0u;return png.path.empty()?std::shared_ptr<const Image>{}:decode_png(files,png,260,80,{},true);};
        live.today.unique_aircraft=1562;live.today_airline_tail=graphic("airline","SWR");live.today_type_image=graphic("type","A20N");live.today_destination_logo=graphic("airport","LSZH");
        settings.display_theme="light";settings.location=Position{47,8};view.setup_connected=true;
        for(unsigned i=0;i<8;++i){live.traffic.last_success=1000+i*12000;view.now=*live.traffic.last_success+2000;live.now.aircraft_count=8+i/2;live.now.airlines=4+i%3;live.now.types=3+i/3;live.today.unique_aircraft=1555+i;controls.statistics_trend.observe(live,settings,view.now);}
        live.now=now_statistics(live.traffic.population);CHECK(controls.statistics_trend.count==8);
        for(unsigned i=0;i<10;++i){const auto b=ui::plus_statistics_boxes[i];CHECK(ui::statistics_card_hit(b.x+b.w/2,b.y+b.h/2)==int(i));CHECK(ui::statistics_card_hit(b.x+b.w,b.y+b.h/2)==-1);}
        CHECK(ui::statistics_aircraft(live,2)->aircraft.icao24=="abc000");CHECK(ui::statistics_aircraft(live,3)->aircraft.icao24=="abc00b");CHECK(ui::statistics_aircraft(live,4)->aircraft.icao24=="abc00b");
        for(const auto* language:{"en","de"}){settings.language=language;ui::render_plus(canvas,view,controls,aux.data());save(output+"/plus-statistics-light-"+language+".ppm",canvas);}
        live.now={};live.traffic.population.clear();ui::render_plus(canvas,view,controls,aux.data());save(output+"/plus-statistics-empty.ppm",canvas);
        CHECK(ui::statistics_card_hit(100,400,true)==-1&&ui::statistics_card_hit(500,200,true)==5);
        CHECK(pixels.front()==0x1234&&pixels.back()==0x1234);live=original;settings=preferences;view.now=2000;controls.statistics_trend={};
    }
    auto assets=[&]{live.statistics_assets.clear();for(const auto& row:controls.browser.request().rows){StatisticsAsset asset;asset.key=row.key;const std::string family=controls.browser.screen==ui::StatisticsScreen::nearby?"aircraft":controls.browser.tab==0?"airline":controls.browser.tab==1?"type":"airport";const auto meta=metadata[family][row.key];if(!meta.isNull()){DirectoryFiles files(output);LiveryResult png;png.status=LiveryStatus::exact;png.path=meta["path"].as<std::string>();png.hash=meta["sha256"].as<std::string>();png.bytes=meta["bytes"];png.width=meta["width"];png.height=meta["height"];asset.image=decode_png(files,png,260,80,{},true);CHECK(asset.image);}live.statistics_assets.push_back(std::move(asset));}};
    controls.browser.open(ui::StatisticsScreen::nearby,live);assets();ui::render_plus(canvas,view,controls,aux.data());save(output+"/statistics-nearby.png.ppm",canvas);
    for(unsigned tab=0;tab<2;++tab){controls.browser.open(ui::StatisticsScreen::groups,live,tab);assets();ui::render_plus(canvas,view,controls,aux.data());save(output+"/statistics-groups-"+std::to_string(tab)+".ppm",canvas);}
    for(unsigned tab=0;tab<3;++tab){controls.browser.open(ui::StatisticsScreen::daily,live,tab);assets();ui::render_plus(canvas,view,controls,aux.data());save(output+"/statistics-daily-"+std::to_string(tab)+".ppm",canvas);CHECK(canvas.pixels[238*1280+660]==ui::accent);CHECK(pixels.front()==0x1234&&pixels.back()==0x1234);}
    // Every visible ranking row requests its catalog graphic, including ranks below five.
    for(unsigned tab=0;tab<3;++tab){auto& ranks=tab==0?live.today.airlines:tab==1?live.today.types:live.today.destinations;
        for(unsigned i=5;i<15;++i){TodayRank rank;rank.code="R"+std::to_string(i);rank.identity=rank.code;rank.name="Rank "+std::to_string(i);rank.count=1;ranks.push_back(rank);}
        CHECK(daily_rows(live,tab).size()==15&&daily_top_rows(live,tab).size()==5);
        controls.browser.open(ui::StatisticsScreen::daily,live,tab);CHECK(controls.browser.request().rows.size()==5);
        controls.browser.scroll(4);CHECK(controls.browser.request().rows.size()==5&&controls.browser.request().rows.front().key==daily_rows(live,tab)[4].key);
        controls.browser.scroll(1);CHECK(controls.browser.offset()==5&&controls.browser.request().kind==3&&controls.browser.request().rows.size()==5&&controls.browser.request().rows.front().key==daily_rows(live,tab)[5].key);
        assets();ui::render_plus(canvas,view,controls,aux.data());CHECK(canvas.pixels[238*1280+660]==ui::accent&&canvas.pixels[238*1280+700]==ui::grid);save(output+"/statistics-daily-text-"+std::to_string(tab)+".ppm",canvas);
    }
    controls.browser.main_sort=NearbySort::speed;controls.browser.open(ui::StatisticsScreen::nearby,live,0,true);controls.browser.scroll(4);CHECK(controls.browser.offset()==4);controls.browser.main_sort=NearbySort::speed;
    controls.browser.screen=ui::StatisticsScreen::overview;controls.browser.back(live);CHECK(controls.browser.screen==ui::StatisticsScreen::nearby&&controls.browser.offset()==4&&controls.browser.sort==NearbySort::speed);
    controls.browser.open(ui::StatisticsScreen::groups,live,1);controls.browser.group_scroll[1]=2;controls.browser.screen=ui::StatisticsScreen::nearby;controls.browser.filter_kind=2;controls.browser.filter="BCS3";controls.browser.back(live);CHECK(controls.browser.screen==ui::StatisticsScreen::groups&&controls.browser.tab==1);
    // A received snapshot does not replace the UI's pressed-row model until refresh is explicitly allowed.
    controls.browser.open(ui::StatisticsScreen::nearby,live);const auto pressed=controls.browser.rows.front().key;std::reverse(live.traffic.population.begin(),live.traffic.population.end());CHECK(controls.browser.rows.front().key==pressed);controls.browser.refresh(live);CHECK(controls.browser.rows.front().key==pressed);
    controls.browser.open(ui::StatisticsScreen::daily,live);controls.browser.daily_scroll[0]=10;live.today.day="2026-11-04";controls.browser.refresh(live);CHECK(controls.browser.offset()==0);
    for(unsigned card=0;card<6;++card)CHECK(ui::statistics_card_hit(ui::plus_statistics_boxes[card].x,ui::plus_statistics_boxes[card].y)==int(card));
    live.traffic.last_attempt_ok=false;const auto retained=nearby_rows(live,NearbySort::distance);CHECK(retained.size()==12);
    for(bool imperial:{false,true})for(bool knots:{false,true}){settings.imperial=imperial;settings.speed_knots=knots;controls.browser.open(ui::StatisticsScreen::nearby,live,1);ui::render_plus(canvas,view,controls,aux.data());CHECK(pixels.front()==0x1234&&pixels.back()==0x1234);}
    // Render the approved Mini hierarchy with real data, both languages and missing SD/traffic.
    {
        LiveSnapshot mini;mini.traffic.last_success=1000;mini.traffic.last_attempt_ok=true;
        mini.today_available=true;mini.now.aircraft_count=12;mini.now.airlines=9;mini.now.nearest_km=1.7;
        mini.now.highest_ft=11880/.3048;mini.now.fastest_kt=865/1.852;
        mini.today.unique_aircraft=130;mini.today.unique_airlines=55;mini.today.unique_types=38;
        Settings prefs;prefs.speed_knots=false;Navigation pages;pages.page=2;
        ui::View mini_view{prefs,pages,mini,2000,false,{}};mini_view.setup_connected=true;
        std::vector<std::uint16_t> guarded(800*800+2,0xbeef);ui::Canvas round(guarded.data()+1,800);
        for(const auto* language:{"de","en"}){
            prefs.language=language;ui::render(round,mini_view);
            CHECK(guarded.front()==0xbeef&&guarded.back()==0xbeef);
            CHECK(round.pixels[730*800+400]==ui::background); // Decorative skyline removed.
            save(output+"/mini-statistics-approved-"+language+".ppm",round);
        }
        const auto complete=guarded;mini.today_incomplete=true;ui::render(round,mini_view);CHECK(guarded!=complete);
        save(output+"/mini-statistics-partial.ppm",round);
        mini.today_available=false;mini.traffic.last_success.reset();mini.now={};ui::render(round,mini_view);
        CHECK(guarded.front()==0xbeef&&guarded.back()==0xbeef);
        save(output+"/mini-statistics-unavailable.ppm",round);
    }

}
