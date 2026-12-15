#include "planeslate/ogn.hpp"

#include "planeslate/flarm.hpp"
void flarm_receiver_cases(){
    CHECK(valid_flarm_receiver("flarm_hub","http://192.168.1.60"));
    CHECK(valid_flarm_receiver("nmea_tcp","stratux.local:2000"));
    CHECK(valid_flarm_receiver("nmea_udp","4353"));
    CHECK(!valid_flarm_receiver("nmea_udp","65536"));
    CHECK(!valid_flarm_receiver("ogn_aprs","http://receiver.local:50001"));
    FlarmTraffic stream;
    stream.nmea("$GPGGA,120000,4700.000,N,00800.000,E,1,09,0.9,400.0,M,45,M,,",1000);
    stream.nmea("$PFLAA,1,1000,300,50,2,AB1234,90,,40,1.5,1,0,0,45*00",1100);
    CHECK(stream.snapshot(1100).empty());
    stream.nmea("$PFLAA,1,1000,300,50,2,AB1234,90,,40,1.5,1,0,0,45",1200);
    const auto traffic=stream.snapshot(1200);
    CHECK(traffic.size()==1&&traffic[0].icao24=="ogn-flarm:ab1234"&&traffic[0].ogn_verified_icao.empty());
    CHECK(traffic[0].position->latitude>47.008&&traffic[0].position->longitude>8.003);
    CHECK(std::abs(*traffic[0].altitude_ft-450/0.3048)<.1&&traffic[0].flarm_rssi==45);
    stream.nmea("$PFLAA,1,1000,300,50,2,AB1234,90,,40,1.5,1,1",1300);
    CHECK(stream.snapshot(1300).empty());
    stream.nmea("$PFLAA,1,1000,300,50,1,AB1234,90,,40,1.5,F",1400);
    CHECK(stream.snapshot(1400).empty());
    stream.nmea("$PFLAU,0,1,0,1,2",1500);
    CHECK(stream.alarm()==2);
    stream.nmea("$PFLAA,1,1000,300,50,1,AB1234,90,,40,1.5,1",1600);
    CHECK(stream.snapshot(1600).empty());
    stream.nmea("$GPRMC,120001,A,4700.000,N,00800.000,E,0,0,121126,,,A",2000);
    stream.nmea("$PFLAA,1,1000,300,50,1,AB1234,90,,40,1.5,1",2100);
    const auto identified=stream.snapshot(2100);
    CHECK(identified.size()==1&&identified[0].ogn_verified_icao=="ab1234"&&!identified[0].altitude_ft);
    Aircraft adsb;adsb.icao24="ab1234";adsb.position=Position{47,8};adsb.observed_at=2000;
    std::vector<PositionedAircraft> combined{{adsb,0,0}};
    merge_ogn(combined,identified,{47,8},25,true,2100,true);
    CHECK(combined.size()==1&&combined[0].aircraft.position_source==AircraftSource::flarm);
    CHECK((combined[0].aircraft.traffic_sources&(traffic_adsb|traffic_local_flarm))==(traffic_adsb|traffic_local_flarm));
    CHECK(stream.snapshot(32100).empty());

    FlarmTraffic hub;
    const std::string nav=R"({"fix_valid":true,"latitude":47,"longitude":8,"alt_egm96":400,"heartbeat_counter":12})";
    const std::string rows=R"({"ABCDEF":{"heartbeat_counter":11,"id":"ABCDEF","id_type":2,"relative_north":500,"relative_east":0,"relative_vertical":20,"acft_type":3,"no_track":false}})";
    CHECK(hub.hub(nav,rows,2000,0));
    CHECK(hub.snapshot(2500).size()==1&&hub.snapshot(2500)[0].observed_at==1000);
    CHECK(hub.hub(nav,rows,3000,0)&&hub.snapshot(3000)[0].observed_at==1000);
    CHECK(!hub.hub(nav,rows,12000,0)&&hub.snapshot(12000).empty());
}
void ogn_cases(){
    flarm_receiver_cases();
    constexpr std::int64_t utc=1794441601;
    const std::string_view beacon="FLRABCDEF>OGFLR,qAS,TEST:/235959h5029.86N/00956.98E'342/049/A=005524 id06ABCDEF -454fpm";
    CHECK(ogn_login({47.24,7.82},100)=="user PLNSLT pass -1 vers PlaneSlate 1.0 filter r/47.240000/7.820000/100\r\n");
    CHECK(ogn_login({47.24,7.82},26).empty());
    CHECK(ogn_login_accepted("# logresp PLNSLT unverified, server TEST"));
    CHECK(!ogn_login_accepted("# logresp OTHER unverified, server TEST"));
    CHECK(!ogn_login_accepted("# logresp PLNSLT rejected, server TEST"));
    CHECK(ogn_retry_delay(0,0)==5000&&ogn_retry_delay(2,0)==20000&&ogn_retry_delay(100,0)==300000);
    OgnLines lines;
    unsigned packets=0;
    for(auto part:{beacon.substr(0,20),beacon.substr(20),std::string_view("\r\n# comment\n")}){
        for(char c:part)if(lines.push(c)==OgnLines::Result::line){
            CHECK(lines.line()==(packets==0?beacon:"# comment"));
            ++packets;
        }
    }
    for(unsigned i=0;i<600;++i)lines.push('x');
    CHECK(packets==2&&lines.push('\n')==OgnLines::Result::overflow);
    CHECK(lines.push('\n')==OgnLines::Result::line&&lines.line().empty());
    OgnPacket packet,other;
    CHECK(parse_ogn(beacon,utc,packet)==OgnParse::position);
    CHECK(packet.utc==utc-2&&packet.category==1&&packet.receiver=="TEST");
    CHECK(packet.key==ogn_directory_key("ogn-flarm:abcdef")&&!packet.withheld);
    CHECK(packet.position.latitude>50.49&&packet.position.latitude<50.50);
    CHECK(packet.altitude_ft==5524&&packet.speed_kt==49&&packet.track==342&&packet.climb_fpm==-454);
    CHECK(parse_ogn("TEST>OGNSDR,qAS,RECV:/235959h5029.86N/00956.98E'",utc,other)==OgnParse::ignored);
    CHECK(parse_ogn("OGNABCDEF>OGADSL,qAS,TEST:/235959h5029.86N/00956.98E' id0BAB CDEF",utc,other)==OgnParse::invalid);
    CHECK(parse_ogn("OGNABCDEF>OGADSL,qAS,TEST:/235959h5029.86N/00956.98E' id0BABCDEF",utc,other)==OgnParse::position&&other.protocol=="OGADSL");
    CHECK(parse_ogn("FNTABCDEF>OGNFNT,qAS,TEST:/235959h5029.86N/00956.98E' id1FABCDEF",utc,other)==OgnParse::position&&other.protocol=="OGNFNT");
    CHECK(parse_ogn("FLRABCDEF>APRS,qAS,TEST:/235959h9999.00N/00956.98E' id06ABCDEF",utc,other)==OgnParse::invalid);
    CHECK(parse_ogn("FLRABCDEF>APRS,qAS,TEST:/235959h5029.86N/00956.98E' idC6ABCDEF",utc,other)==OgnParse::position&&other.withheld);
    CHECK(parse_ogn("FLRABCDEF>APRS,qAS,TEST:/235959h5029.86N/00956.98E' id06ABCDEF",utc,other)==OgnParse::position&&!other.altitude_ft&&!other.track);
    constexpr auto header="#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED";
    OgnDirectory directory;
    CHECK(directory.line(header));
    CHECK(directory.line("'F','ABCDEF','LS-4','X-TEST','T4','Y','Y'"));
    CHECK(directory.line("'I','ABCDEF','LS-4','X-TEST','T4','Y','Y'"));
    CHECK(directory.line("'F','123456','Restricted','X-HIDDEN','H1','Y','N'"));
    CHECK(directory.line("'F','112233','Blocked','X-BLOCK','B1','N','Y'"));
    CHECK(directory.finish());
    const auto* blocked=directory.find(ogn_directory_key("ogn-flarm:112233"));
    CHECK(blocked&&!blocked->trackable()&&!blocked->identifiable());
    CHECK(!directory.find(ogn_directory_key("ogn-flarm:334455")));
    CHECK(directory.find(ogn_directory_key("ogn-flarm:123456"))->offset==0);
    CHECK(!ogn_directory_key("ogn-anon:00000001"));
    OgnDirectory duplicate;
    CHECK(duplicate.line(header)&&!duplicate.line("'F','ABCDEF','LS-4','X-TEST','T4','Y','?'"));
    CHECK(duplicate.line("'F','ABCDEF','','','','N','N'"));
    CHECK(duplicate.line("'F','ABCDEF','','','','Y','Y'"));
    CHECK(!duplicate.finish());
    OgnSettings settings;
    OgnTracks tracks;
    tracks.ingest(packet,directory,packet.position,settings,10000,utc);
    CHECK(tracks.snapshot(directory,10000).empty());
    settings.enabled=true;
    tracks.ingest(packet,directory,{0,0},settings,10000,utc);
    CHECK(tracks.snapshot(directory,10000).empty());
    tracks.ingest(packet,directory,packet.position,settings,10000,utc);
    auto list=tracks.snapshot(directory,10000);
    CHECK(list.size()==1&&list[0].registration=="X-TEST"&&list[0].ogn_competition=="T4");
    CHECK(list[0].receiver_station=="TEST");
    CHECK(list[0].icao24=="ogn-flarm:abcdef"&&!valid_icao24(list[0].icao24)&&valid_aircraft_key(list[0].icao24));
    CHECK(list[0].altitude_ft==5524&&list[0].geometric_altitude_ft==5524&&!list[0].barometric_altitude_ft);
    CHECK(radar_category(list[0])==5&&list[0].observed_at==8000&&list[0].seen_seconds==2);
    tracks.ingest(packet,directory,packet.position,settings,20000,utc+10);
    CHECK(tracks.snapshot(directory,20000)[0].observed_at==8000);
    CHECK(tracks.snapshot(directory,187999).size()==1&&tracks.snapshot(directory,188000).empty());
    packet.key=ogn_directory_key("ogn-flarm:123456");
    tracks.ingest(packet,directory,packet.position,settings,10000,utc);
    list=tracks.snapshot(directory,10000);
    CHECK(list.size()==1&&list[0].registration.empty()&&list[0].ogn_model.empty()&&list[0].ogn_competition.empty());
    CHECK(list[0].icao24.find("123456")==std::string::npos&&list[0].ogn_verified_icao.empty());
    CHECK(list[0].receiver_station.empty());
    packet.withheld=true;
    tracks.ingest(packet,directory,packet.position,settings,10001,utc);
    CHECK(tracks.snapshot(directory,10001).empty());
    packet.withheld=false;
    {
        OgnTracks private_tracks;
        auto receive=[&](std::string_view wire){
            CHECK(parse_ogn(wire,utc,other)==OgnParse::position);
            private_tracks.ingest(other,directory,packet.position,settings,10000,utc);
        };
        receive("FLR112233>OGFLR,qAS,TEST:/235959h5029.86N/00956.98E' id06112233");
        CHECK(private_tracks.snapshot(directory,10000).empty());
        receive("FLR334455>OGFLR,qAS,TEST:/235959h5029.86N/00956.98E' id06334455");
        receive("ICA445566>OGFLR,qAS,TEST:/235959h5029.86N/00956.98E' id05445566");
        receive("OGN334455>OGNTRK,qAS,TEST:/235959h5029.86N/00956.98E' id07334455");
        auto visible=private_tracks.snapshot(directory,10000);
        CHECK(visible.size()==2&&visible[0].icao24!=visible[1].icao24);
        for(const auto& contact:visible){
            CHECK(contact.icao24.rfind("ogn-anon:",0)==0&&contact.position&&contact.ogn_category==1);
            CHECK(contact.ogn_verified_icao.empty()&&contact.registration.empty()&&contact.callsign.empty()&&
                  contact.receiver_station.empty()&&contact.ogn_competition.empty()&&contact.ogn_model.empty());
        }
        receive("FLR334455>OGFLR,qAS,TEST:/235959h5029.86N/00956.98E' id86334455");
        CHECK(private_tracks.snapshot(directory,10000).size()==1);
        OgnDirectory updated;
        CHECK(updated.line(header)&&updated.line("'I','445566','','','','N','N'")&&updated.finish());
        CHECK(private_tracks.snapshot(updated,10000).empty());
    }
    packet.key=ogn_directory_key("ogn-icao:abcdef");
    tracks.ingest(packet,directory,packet.position,settings,10000,utc);
    list=tracks.snapshot(directory,10000);
    Aircraft adsb;adsb.icao24="abcdef";adsb.position=Position{packet.position.latitude+.05,packet.position.longitude};
    adsb.observed_at=9000;adsb.position_source=AircraftSource::external;
    std::vector<PositionedAircraft> population{{adsb,5,0}};
    merge_ogn(population,list,packet.position,25,true,10000);
    CHECK(population.size()==1&&population[0].aircraft.position->latitude==adsb.position->latitude&&population[0].aircraft.ogn_position_utc==packet.utc);
    population={{adsb,5,0}};
    merge_ogn(population,list,packet.position,25,false,10000);
    CHECK(population.size()==2&&aircraft_trail_key(list[0].icao24)!=aircraft_trail_key(adsb.icao24));
    OgnDirectory crowded;
    CHECK(crowded.line(header));
    for(unsigned i=1;i<=100;++i){
        char row[65];std::snprintf(row,sizeof(row),"'F','%06X','','','','Y','N'",i);
        CHECK(crowded.line(row));
    }
    CHECK(crowded.finish());
    tracks.clear();
    for(unsigned i=1;i<=100;++i){
        packet.key=(std::uint32_t('F')<<24)|i;
        tracks.ingest(packet,crowded,packet.position,settings,10000+i,utc);
    }
    CHECK(tracks.snapshot(crowded,10101).size()==OgnTracks::capacity);
}

void ogn_live_cases(){
    FakeHttp http;http.next={503,{},"Provider unavailable",0};
    AdsbLolProvider provider(http,reference::mappings);
    MemoryFiles daily,library;
    LiveInput input;
    input.location=Position{47.46,8.55};input.local_day="2026-11-12";input.timezone_name="Europe/Zurich";
    input.utc=1794441610;input.storage_ready=input.online=input.clock_valid=input.ogn.enabled=true;
    auto contacts=std::make_shared<std::vector<Aircraft>>();
    Aircraft registered;
    registered.icao24="ogn-flarm:abcdef";registered.registration="X-TEST";registered.ogn_model="LS-4";
    registered.ogn_category=1;registered.position_source=AircraftSource::ogn;
    registered.position=Position{47.47,8.55};registered.observed_at=9000;registered.ogn_position_utc=input.utc-1;
    registered.position_age_reference=9000;registered.position_seen_seconds=0;
    contacts->push_back(registered);
    auto anonymous=registered;anonymous.icao24="ogn-anon:00000001";anonymous.registration.clear();anonymous.ogn_model.clear();
    contacts->push_back(anonymous);
    bool permission=true;
    std::optional<Millis> revision=1;
    const auto configure=[&](LiveData& live){
        live.ogn_aircraft=[&](const auto&){return contacts;};
        live.ogn_directory_revision=[&]{return revision;};
        live.ogn_day_identity=[&](std::string_view key)->std::optional<Aircraft>{
            if(permission&&key==registered.icao24)return registered;
            return {};
        };
    };
    LiveData live(provider,daily,library);configure(live);
    live.tick(input,10000,[]{return true;});
    CHECK(live.snapshot().traffic.population.size()==2&&!live.snapshot().traffic.last_attempt_ok);
    CHECK(live.snapshot().today.unique_aircraft==2);
    CHECK(live.snapshot().today.unique_types==1&&live.snapshot().today.types.front().name=="LS-4");
    AtomicStore storage(daily);
    const auto saved=storage.load("ogn-today",32768);
    CHECK(saved.status==ReadStatus::ok&&saved.data.find("ogn-flarm:abcdef")!=std::string::npos);
    CHECK(saved.data.find("ogn-anon")==std::string::npos&&saved.data.find("X-TEST")==std::string::npos&&saved.data.find("47.47")==std::string::npos);
    for(const auto& file:daily.files)if(file.first.find("ogn-today")==std::string::npos)
        CHECK(file.second.find("ogn-flarm:abcdef")==std::string::npos);

    contacts=std::make_shared<std::vector<Aircraft>>();
    LiveData restarted(provider,daily,library);configure(restarted);
    restarted.tick(input,15000,[]{return true;});
    CHECK(restarted.snapshot().today.unique_aircraft==1&&restarted.snapshot().traffic.population.empty());
    permission=false;revision=2;
    restarted.tick(input,16000,[]{return true;});
    CHECK(restarted.snapshot().today.unique_aircraft==0);
    CHECK(storage.load("ogn-today",32768).data.find("ogn-flarm:abcdef")==std::string::npos);
    input.local_day="2026-11-13";input.utc+=86400;input.ogn.enabled=false;
    restarted.tick(input,18000,[]{return true;});
    CHECK(storage.load("ogn-today",32768).status==ReadStatus::missing);
}
