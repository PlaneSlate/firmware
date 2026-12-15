// Receiver-only and hybrid behavior against independent local and external feeds.
void own_receiver_cases(){
    const std::string url="http://192.168.1.50/skyaware/data/aircraft.json";
    CHECK(valid_receiver_url(url));CHECK(valid_receiver_url("https://pi.local:8080/data/aircraft.json"));
    for(const auto& invalid:{"file:///tmp/data.json","http://pi/","http://pi:0/data.json","http://pi:99999/data.json","http://user:secret@pi/data.json","http://pi/data.json?key=secret","http://pi\\bad/data.json","http:///data.json","http://pi/data.json\r\nX: y"})CHECK(!valid_receiver_url(invalid));
    Settings settings,restored;std::string saved;
    settings.receiver_mode="hybrid";settings.receiver_url=url;
    CHECK(encode_settings(settings,saved)&&decode_settings(saved,restored));CHECK(restored.receiver_mode=="hybrid"&&restored.receiver_url==url);
    JsonDocument old;CHECK(!deserializeJson(old,saved));old.remove("receiver_mode");old.remove("receiver_url");saved.clear();serializeJson(old,saved);
    CHECK(decode_settings(saved,restored)&&restored.receiver_mode=="external"&&restored.receiver_url.empty());
    settings.receiver_mode="only";settings.receiver_url.clear();CHECK(!valid_settings(settings));
    settings.receiver_url=url;settings.receiver_mode="bogus";CHECK(!valid_settings(settings));
    const auto utc=std::time(nullptr);
    JsonDocument snapshot;snapshot["now"]=utc;
    auto row=snapshot["aircraft"].to<JsonArray>().add<JsonObject>();
    row["hex"]="4b1234";row["flight"]="SWR123";row["lat"]=47.46;row["lon"]=8.55;row["seen"]=0;row["seen_pos"]=1;row["alt_baro"]=10000;
    auto wire=[&]{std::string s;serializeJson(snapshot,s);return s;};
    CHECK(parse_receiver_response(wire(),reference::mappings,utc,1000).aircraft.size()==1);
    snapshot["now"]=double(utc)+.25;CHECK(parse_receiver_response(wire(),reference::mappings,utc,1000).aircraft.size()==1);
    snapshot["now"]=utc-90;CHECK(!parse_receiver_response(wire(),reference::mappings,utc,1000).ok);
    snapshot["now"]=utc+90;CHECK(!parse_receiver_response(wire(),reference::mappings,utc,1000).ok);
    snapshot["now"]=utc;row["seen_pos"]=40;CHECK(parse_receiver_response(wire(),reference::mappings,utc,1000).aircraft.empty());
    row.remove("seen_pos");CHECK(parse_receiver_response(wire(),reference::mappings,utc,1000).aircraft.empty());row["seen_pos"]=1;
    struct Feeds:HttpTransport{
        HttpReply own,external;unsigned local_requests=0,external_requests=0;
        HttpReply get(const std::string&,std::size_t)override{++external_requests;return external;}
        HttpReply get_receiver(const std::string& url,std::size_t)override{if(url.find("/db/")!=std::string::npos)return {404,{},"missing",0};++local_requests;return own;}
    } feeds;
    feeds.own={200,wire(),{},0};
    feeds.external={200,R"({"ac":[{"hex":"4b1234","flight":"SWR123","lat":47.5,"lon":8.6,"seen":0,"seen_pos":0,"alt_baro":20000,"r":"HB-TEST","t":"A320"},{"hex":"4b5678","lat":47.47,"lon":8.56,"seen":0,"seen_pos":0}],"msg":"No error"})",{},0};
    AdsbLolProvider provider(feeds,reference::mappings);provider.configure_receiver("only",url);
    auto own=provider.by_point({47.46,8.55},20);CHECK(own.ok&&own.aircraft.size()==1&&feeds.external_requests==0);
    CHECK(provider.by_callsign("SWR123").aircraft.size()==1);CHECK(provider.by_callsign("SWR999").aircraft.empty());
    CHECK(provider.by_hex("4b5678").aircraft.empty());CHECK(provider.by_point({0,0},1).aircraft.empty());
    feeds.own.status=503;CHECK(!provider.by_point({47.46,8.55},20).ok&&feeds.external_requests==0);feeds.own.status=200;
    provider.configure_receiver("hybrid",url);auto mixed=provider.by_point({47.46,8.55},20);
    CHECK(mixed.ok&&mixed.aircraft.size()==2);CHECK(mixed.aircraft[0].altitude_ft==10000&&mixed.aircraft[0].registration=="HB-TEST"&&mixed.aircraft[0].type_icao=="A320");
    CHECK(std::string(provider.active_provider())=="Own ADS-B + ADSB.lol");
    provider.configure_receiver("only",url);provider.configure_receiver("hybrid",url);feeds.own.status=503;CHECK(provider.by_point({47.46,8.55},20).aircraft.size()==2&&std::string(provider.active_provider())=="adsb_lol");
    provider.configure_receiver("only",url);provider.configure_receiver("hybrid",url);feeds.own.status=200;feeds.external.status=503;CHECK(provider.by_point({47.46,8.55},20).aircraft.size()==1&&std::string(provider.active_provider())=="Own ADS-B");
    feeds.own.status=503;CHECK(!provider.by_point({47.46,8.55},20).ok);
    LiveInput a,b;b.receiver_mode="only";b.receiver_url=url;CHECK(!same_observation_context(a,b));
}

void receiver_live_cases(){
    Millis clock=0;const auto utc=std::time(nullptr);
    const std::string url="http://pi.local/skyaware/data/aircraft.json";
    struct Receiver:HttpTransport{
        std::string snapshot,db=R"({"45102":{"r":"EC-MIQ","t":"A319"}})";
        unsigned positions=0,metadata=0,external=0;bool pending=false,fail_database=false,fail_primary=false;std::vector<std::string> paths;
        HttpReply get_receiver(const std::string& url,std::size_t limit)override{
            CHECK(limit==provider_body_limit);paths.push_back(url);
            if(url.find("/db/")!=std::string::npos){++metadata;return fail_database?HttpReply{404,{},"missing",0}:HttpReply{200,db,{},0};}
            ++positions;return {200,snapshot,{},0};
        }
        HttpReply get(const std::string& u,std::size_t)override{++external;if(fail_primary&&u.find("api.adsb.lol")!=std::string::npos)return {503,{},"offline",0};return {200,R"({"ac":[{"hex":"4b5678","lat":47.47,"lon":8.56,"seen":0,"seen_pos":0,"r":"HB-EXT","t":"A320"}]})",{},0};}
        HttpReply get_background(const std::string& u,std::size_t n)override{if(pending){HttpReply r;r.pending=true;return r;}return get(u,n);}
    } http;
    JsonDocument doc;doc["now"]=utc;auto row=doc["aircraft"].to<JsonArray>().add<JsonObject>();
    row["hex"]="345102";row["flight"]="VLG7KM";row["lat"]=47.46;row["lon"]=8.55;row["seen"]=0;row["seen_pos"]=0;row["alt_baro"]=39000;
    auto update=[&]{http.snapshot.clear();serializeJson(doc,http.snapshot);};update();
    AdsbLolProvider provider(http,reference::mappings,[&]{return clock;});provider.configure_receiver("only",url);
    LocalTraffic traffic(provider);CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock));
    auto own=traffic.state().population.at(0).aircraft;
    if(own.registration!="EC-MIQ"||own.type_icao!="A319"||livery_airline(own)!="VLG")std::cerr<<"Receiver identity: "<<own.registration<<" / "<<own.type_icao<<" / "<<livery_airline(own)<<" metadata requests="<<http.metadata<<" last="<<http.paths.back()<<"\n";
    CHECK(own.registration=="EC-MIQ"&&own.type_icao=="A319"&&livery_airline(own)=="VLG");
    CHECK(own.position_source==AircraftSource::own_receiver);
    CHECK(http.metadata==1&&http.external==0&&http.paths.back()=="http://pi.local/skyaware/db/3.json");
    MemoryFiles files;create_library(files,true,false);JsonDocument art,manifest;
    CHECK(!deserializeJson(art,files.files["library/generations/v1/index.jsonl"]));art["type"]="A319";art["airline"]="VLG";
    const auto index=serialize(art)+"\n";files.files["library/generations/v1/index.jsonl"]=index;
    CHECK(!deserializeJson(manifest,files.files["library/manifest.json"]));manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);files.files["library/manifest.json"]=serialize(manifest);
    LiveryLibrary library(files);CHECK(library.aircraft(own,Layout::compact).status==LiveryStatus::exact);
    clock=999;CHECK(!traffic.poll({47.46,8.55},Radius::normal,false,false,clock)&&http.positions==1);
    clock=1000;row["lat"]=47.48;update();CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock));
    CHECK(http.positions==2&&http.metadata==1&&std::abs(traffic.state().population[0].aircraft.position->latitude-47.48)<.00001);
    provider.configure_receiver("hybrid",url);clock=2000;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock));CHECK(http.external==1&&traffic.state().population.size()==2);
    for(const auto& item:traffic.state().population)CHECK(item.aircraft.position_source==(item.aircraft.icao24=="345102"?AircraftSource::own_receiver:AircraftSource::external));
    for(unsigned second=3;second<32;++second){clock=second*1000;row["lat"]=47.46+second*.0001;update();CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock));CHECK(http.external==1);}
    auto external_row=std::find_if(traffic.state().population.begin(),traffic.state().population.end(),[](const auto& a){return a.aircraft.icao24=="4b5678";});
    CHECK(external_row!=traffic.state().population.end()&&external_row->aircraft.position_seen_seconds&&*external_row->aircraft.position_seen_seconds==29);
    clock=32000;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock)&&http.external==2);
    CHECK(http.positions==33&&http.metadata==2); // Receiver mode change clears metadata; normal ticks reuse it.
    provider.configure_receiver("only",url);provider.configure_receiver("hybrid",url);http.pending=true;clock=33000;
    CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock)&&traffic.state().population.size()==1);
    clock=34000;row["lat"]=47.49;update();CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock));
    CHECK(std::abs(traffic.state().population[0].aircraft.position->latitude-47.49)<.00001&&http.external==2);
    http.pending=false;clock=35000;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock)&&http.external==3&&traffic.state().population.size()==2);
    // An aircraft outside the local receiver's range must not depend on the
    // background radar poll before its tracking update can be used.
    http.pending=true;
    auto tracked=provider.by_hex("4b5678");
    CHECK(tracked.ok&&tracked.aircraft.size()==1&&tracked.aircraft.front().icao24=="4b5678");
    CHECK(http.external==4);
    http.pending=false;
    // A readsb feed carrying its own identities needs no SkyAware database.
    provider.configure_receiver("only",url);row["r"]="EC-ABC";row["t"]="A320";update();auto metadata=http.metadata;
    CHECK(provider.by_hex("345102").aircraft[0].registration=="EC-ABC"&&http.metadata==metadata);
    // Missing metadata is negative-cached and does not interrupt live positions.
    row.remove("r");row.remove("t");update();provider.configure_receiver("only","http://other.local/data/aircraft.json");http.fail_database=true;
    CHECK(provider.by_hex("345102").ok);metadata=http.metadata;clock=36000;CHECK(provider.by_hex("345102").ok&&http.metadata==metadata);
    // Uppercase block paths, recursive children and a bounded two-block budget.
    http.fail_database=false;row["hex"]="4b1234";update();provider.configure_receiver("only",url);
    http.db=R"({"children":["4B","4B1"]})";metadata=http.metadata;CHECK(provider.by_hex("4b1234").ok&&http.metadata==metadata+2);
    http.db=R"({"234":{"r":"HB-TEST","t":"A20N"}})";clock=37000;
    auto split=provider.by_hex("4b1234");CHECK(split.ok&&split.aircraft[0].registration=="HB-TEST");
    CHECK(http.paths.back()=="http://pi.local/skyaware/db/4B1.json");
    // Large database blocks retain only requested rows, including identities
    // near the end of the block; unrelated registrations must not fill the pool.
    provider.configure_receiver("only",url);http.db="{";
    for(unsigned i=0;i<4000;++i){char key[8];std::snprintf(key,sizeof(key),"%05X",i);http.db+=std::string("\"")+key+"\":{\"r\":\"UNRELATED-"+std::to_string(i)+"\",\"t\":\"A320\"},";}
    http.db+="\"B1234\":{\"r\":\"HB-TEST\",\"t\":\"A20N\"}}";
    CHECK(http.db.size()<provider_body_limit);
    auto large=provider.by_hex("4b1234");CHECK(large.ok&&large.aircraft[0].registration=="HB-TEST"&&large.aircraft[0].type_icao=="A20N");
    // Receiver updates continue through the data-task selection callback while
    // unrelated map/route requests wait; no 30-second provider gate applies.
    MemoryFiles daily,assets;AdsbLolProvider live_provider(http,reference::mappings,[&]{return clock;});LiveData live(live_provider,daily,assets);
    LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=true;input.receiver_mode="only";input.receiver_url=url;
    clock=38000;live.tick(input,clock,[]{return true;});auto contact=live.snapshot().traffic.last_success;
    row["lat"]=47.50;update();clock=39000;live.refresh_receiver(input,clock,[]{return true;});
    CHECK(live.snapshot().traffic.last_success!=contact&&live.snapshot().traffic.population.at(0).aircraft.position->latitude==47.50);
    CHECK(live.snapshot().radar_population.at(0).aircraft.position->latitude==47.50);
    // Leaving a pending hybrid request must preserve normal external failover.
    AdsbLolProvider fallback(http,reference::mappings,[&]{return clock;},true);
    http.pending=true;fallback.configure_receiver("hybrid",url);CHECK(fallback.by_point({47.46,8.55},20).ok);
    fallback.configure_receiver("external",url);http.fail_primary=true;auto count=http.external;
    CHECK(fallback.by_point({47.46,8.55},20).ok&&http.external==count+2&&std::string(fallback.active_provider())=="adsb_fi");
}
