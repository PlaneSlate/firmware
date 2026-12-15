#pragma once
void traffic_timestamp_cases(){
    Millis clock=200000;FakeHttp http;http.next={200,aircraft_json,{},0};http.during_get=[&]{clock+=7000;};
    AdsbLolProvider provider(http,reference::mappings,[&]{return clock;});LocalTraffic traffic(provider);
    CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,1000));
    CHECK(traffic.state().last_success==200000); // SD work preceded the actual request.
    CHECK(provider.completed_at()==207000);
    CHECK(!traffic.state().population.empty());
    CHECK(traffic.state().population.front().aircraft.position_age_reference==200000);
    CHECK(clock-*traffic.state().last_success==7000); // Download time remains part of age.
    const auto requests=http.urls.size();clock=236999;
    CHECK(!traffic.poll({47.46,8.55},Radius::normal,false,false,clock)&&http.urls.size()==requests);
    clock=237000;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,1000));
    CHECK(traffic.state().last_success==237000);
    http.next={503,{},"offline",0};clock=274000;
    CHECK(!traffic.poll({47.46,8.55},Radius::normal,false,false,clock));
    CHECK(traffic.state().last_success==237000); // Failure cannot freshen retained observations.
    JsonDocument empty;CHECK(!deserializeJson(empty,aircraft_json));empty["ac"].to<JsonArray>();
    std::string body;serializeJson(empty,body);http.next={200,body,{},0};clock=400000;
    CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,clock));
    CHECK(traffic.state().population.empty()&&traffic.state().last_success==400000);
}
