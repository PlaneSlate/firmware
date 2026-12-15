#pragma once
void statistics_service_cases(){
    MemoryFiles files;TodayStore store(files);CHECK(store.begin_day("2026-11-03"));
    Aircraft a;a.icao24="abc001";a.registration="REG-1";a.type_icao="A20N";a.airline_icao="SWR";auto first=std::make_shared<CatalogIdentity>();first->airline_id="operator:first";a.catalog=first;
    Aircraft b=a;b.icao24="abc002";b.registration="REG-2";auto second=std::make_shared<CatalogIdentity>();second->airline_id="operator:second";b.catalog=second;
    CHECK(store.observe({{a,1,0},{b,2,0},{a,1,0}}));TodaySummary summary;CHECK(store.summary(summary));CHECK(summary.unique_aircraft==2&&summary.airlines.size()==2&&summary.unique_airlines==2);CHECK(summary.airlines[0].identity!=summary.airlines[1].identity);
    TodayStore restarted(files);CHECK(restarted.begin_day("2026-11-03")&&restarted.summary(summary)&&summary.airlines.size()==2);
    DailyFlight flight{"abc001","SWR1","EDDF","LSZH","ZRH","Zürich",Position{47.4581,8.5555}};CHECK(restarted.observe_routes({flight,flight}));CHECK(restarted.summary(summary));CHECK(summary.destinations.size()==1&&summary.destinations[0].count==1&&summary.destinations[0].identity=="LSZH"&&summary.destinations[0].position);
    CHECK(restarted.summary(summary,"LSZH|ZRH")&&summary.destinations.empty());
    AtomicStore atomic(files);
    CHECK(atomic.save("route-abc","{\"schema\":1,\"day\":\"2026-11-03\",\"flights\":[[\"invalid\"]]}",384*1024));
    CHECK(restarted.summary(summary)&&summary.unique_aircraft==2&&summary.unique_airlines==2&&summary.unique_types==1);
    CHECK(!summary.destinations_available&&summary.destinations.empty()&&summary.destination_status.find("route-abc")!=std::string::npos);
    const auto damaged_routes=atomic.load("route-abc",384*1024);
    CHECK(!restarted.observe_routes({flight})); // A bad route record is retained, never overwritten.
    CHECK(atomic.load("route-abc",384*1024).data==damaged_routes.data);
    Settings before;before.nearby_sort="speed";before.ssid="saved-network";before.password="saved-password";before.screen_enabled={false,false,false};before.weather_enabled=false;before.sky_enabled=false;before.nearby_enabled=false;before.clock_enabled=true;
    std::string encoded;CHECK(encode_settings(before,encoded));JsonDocument doc;CHECK(!deserializeJson(doc,encoded));doc.remove("nearby_enabled");doc.remove("nearby_rotate");doc.remove("nearby_seconds");doc["gallery_enabled"]=true;doc["gallery_rotate"]=true;doc["gallery_seconds"]=27;doc["timeline_enabled"]=true;doc["timeline_rotate"]=true;doc["clock_enabled"]=false;encoded.clear();serializeJson(doc,encoded);Settings after;CHECK(decode_settings(encoded,after));CHECK(!after.nearby_enabled&&!after.nearby_rotate&&after.nearby_sort=="speed"&&after.ssid==before.ssid&&after.password==before.password);
    doc["gallery_enabled"]=false;doc["gallery_rotate"]=false;encoded.clear();serializeJson(doc,encoded);CHECK(decode_settings(encoded,after)&&after.screen_enabled[2]);CHECK(after.ssid==before.ssid);
    CHECK(encode_settings(after,encoded)&&encoded.find("gallery_")==std::string::npos&&encoded.find("timeline_enabled")==std::string::npos);
    CHECK(restarted.begin_day("2026-11-04")&&restarted.summary(summary)&&summary.unique_aircraft==0&&summary.destinations.empty());
}
