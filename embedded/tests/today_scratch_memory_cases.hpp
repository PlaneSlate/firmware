#pragma once
void today_scratch_memory_cases(){
    MemoryFiles files;TodayStore today(files);CHECK(today.begin_day("2026-11-05"));
    std::vector<PositionedAircraft> aircraft;std::vector<DailyFlight> flights;
    for(unsigned i=0;i<256;++i){
        char id[7];std::snprintf(id,sizeof(id),"%06x",0x4b0000+i);
        Aircraft a;a.icao24=id;a.type_icao="A320";a.airline_icao="SWR";a.callsign="SWR"+std::to_string(i+1);PositionedAircraft positioned{};positioned.aircraft=a;aircraft.push_back(std::move(positioned));
        std::string destination="KAAA";destination[2]='A'+i/26;destination[3]='A'+i%26;
        flights.push_back({id,a.callsign,"LSZH",destination,{},"Airport with a deliberately long stored destination name"});
    }
    CHECK(today.observe(aircraft));CHECK(today.observe_routes(flights));TodaySummary out;CHECK(today.summary(out));
    CHECK(out.unique_aircraft==256&&out.unique_airlines==1&&out.unique_types==1&&out.destinations_available&&out.destinations.size()==256);
    for(const auto& destination:out.destinations)CHECK(destination.count==1&&!destination.name.empty());
    CHECK(today.observe(aircraft)&&today.observe_routes(flights));CHECK(today.summary(out)&&out.unique_aircraft==256&&out.destinations.size()==256);
    files.io_error=true;CHECK(!today.summary(out));files.io_error=false;
    TodayStore reboot(files);CHECK(reboot.begin_day("2026-11-05"));CHECK(reboot.summary(out)&&out.unique_aircraft==256&&out.destinations.size()==256);
}
