#pragma once
#include "planeslate/reference_mappings.hpp"
class DetailProbeHttp final:public HttpTransport {
public:
    bool visible=true;unsigned calls=0;
    HttpReply get(const std::string&,std::size_t)override{++calls;return {200,visible?R"({"ac":[{"hex":"abcdef","lat":0.01,"lon":0.01,"alt_baro":10000,"gs":200,"seen":0,"seen_pos":0,"t":"A320","flight":"SWR1"}]})":R"({"ac":[]})",{}};}
};
void aircraft_detail_service_cases(const std::string& root){
    CHECK(squawk_text({})=="—"&&squawk_text(7)=="0007"&&squawk_text(0)=="0000");
    CHECK(squawk_text(7780)=="—"&&squawk_text(888)=="—");
    CHECK(international_squawk(7500)&&international_squawk(7600)&&international_squawk(7700));
    CHECK(!international_squawk(1140)&&!international_squawk(1200)&&!international_squawk({}));
    bool fallback=false;CHECK(detail_article("","https://en.wikipedia.org/wiki/Airbus",true,fallback)=="https://en.wikipedia.org/wiki/Airbus"&&fallback);
    CHECK(!valid_article_url("https://en.wikipedia.org.evil/wiki/a"));CHECK(!valid_article_url("https://example.com/wiki/a"));CHECK(!valid_article_url("http://en.wikipedia.org/wiki/a"));CHECK(!valid_article_url("https://en.wikipedia.org/wiki/"));
    MemoryFiles daily;AirlineDayStore store(daily);Aircraft a;a.icao24="000abc";a.type_icao="A20N";auto catalog=std::make_shared<CatalogIdentity>();catalog->airline_id="named:operator-one";a.catalog=catalog;
    CHECK(store.observe("2026-11-03",{{a,0,0}}));CHECK(store.summary(catalog->airline_id).aircraft==1);const auto writes=daily.writes;
    a.callsign="OTHER";CHECK(store.observe("2026-11-03",{{a,0,0}}));CHECK(daily.writes==writes&&store.summary(catalog->airline_id).encounters==1);
    AirlineDayStore reboot(daily);CHECK(reboot.observe("2026-11-03",{{a,0,0}}));CHECK(reboot.summary(catalog->airline_id).encounters==1);
    auto second=std::make_shared<CatalogIdentity>();second->airline_id="named:operator-two";Aircraft b=a;b.catalog=second;b.icao24="000def";
    CHECK(reboot.observe("2026-11-03",{{a,0,0},{b,0,0}}));CHECK(reboot.summary(catalog->airline_id).aircraft==1&&reboot.summary(second->airline_id).aircraft==1);
    a.catalog.reset();CHECK(reboot.observe("2026-11-03",{{a,0,0}}));CHECK(!reboot.summary("").available);
    CHECK(reboot.observe("2026-11-04",{}));CHECK(reboot.summary(second->airline_id).aircraft==0);
    auto pool=std::make_unique<TrailStorage>();AircraftTrails history(pool.get());a.icao24="000abc";a.position.reset();a.observed_at=10000;a.seen_seconds=0;a.barometric_altitude_ft=-100;a.speed_kt=0;a.vertical_rate_fpm=-10;
    CHECK(history.observe(a,10000));const auto* trail=history.find(a.icao24);CHECK(trail&&trail->count==0&&trail->measurement_count==1);CHECK(trail->measurement(0).altitude_ft==-100&&trail->measurement(0).speed_kt==0);
    CHECK(!history.observe(a,11000));a.observed_at=11000;CHECK(!history.observe(a,11000));
    a.observed_at=20000;CHECK(history.observe(a,20000));CHECK(trail->measurement_count==2); // A fresh constant sample is real evidence.
    a.barometric_altitude_ft.reset();a.geometric_altitude_ft=500;a.vertical_rate_geometric=true;a.observed_at=30000;CHECK(history.observe(a,30000));CHECK((trail->measurement(2).flags&18)==18);
    a.speed_kt.reset();a.vertical_rate_fpm.reset();a.observed_at=40000;CHECK(history.observe(a,40000));CHECK(!(trail->measurement(3).flags&12));
    history.measurement_gap();a.observed_at=45000;CHECK(history.observe(a,45000));CHECK(trail->measurement(trail->measurement_count-1).flags&32);
    a.observed_at=47000;CHECK(history.observe(a,47000));CHECK(trail->measurement(trail->measurement_count-1).flags&32);
    for(unsigned i=0;i<1000;++i){a.observed_at=50000+i*1000;history.observe(a,*a.observed_at);}CHECK(trail->measurement_count<=32);CHECK(*a.observed_at-trail->measurement(0).at<trail_lifetime);
    history.expire(*a.observed_at+trail_lifetime);CHECK(!history.find(a.icao24));
    a.position=Position{0,0};a.position_seen_seconds=0;a.seen_seconds.reset();a.observed_at.reset();history.clear();
    for(unsigned i=0;i<4;++i){a.position=Position{0,.1+i*.01};a.position_age_reference=10000+i*30000;history.observe(a,*a.position_age_reference);}
    const auto proximity=proximity_estimate(history.find(a.icao24),{0,0},100000);CHECK(proximity.minimum_km&&proximity.trend==1);
    CHECK(!proximity_estimate(history.find(a.icao24),{0,0},250000).trend_known);
    history.clear();
    a.position=Position{0,.03};a.position_age_reference=10000;CHECK(history.observe(a,10000));
    a.position=Position{0,.01};a.position_age_reference=40000;CHECK(history.observe(a,40000));
    const auto approaching=proximity_estimate(history.find(a.icao24),{0,0},45000);
    CHECK(approaching.trend_known&&approaching.trend==-1&&approaching.minimum_km);
    CHECK(!proximity_estimate(history.find(a.icao24),{0,0},70000).trend_known);
    DirectoryFiles files(root+"/fixture-catalog");CatalogLibrary library(files);Aircraft type;type.type_icao="A320";
    const auto detail=load_detail_catalog(library,type);CHECK(detail.status=="basic"&&!detail.height_m&&!detail.mtow_kg); // Old catalogs remain readable.
    CatalogResolver legacy(files);legacy.refresh(true);Aircraft old;old.type_icao="A320";old.airline_icao="SWR";legacy.enrich(old);
    CHECK(old.catalog&&old.catalog->airline_id=="SWR"&&!old.catalog->airline_unverified);
    CHECK(load_detail_catalog(library,old).airline_name=="Swiss");
    DirectoryFiles legacy_duplicates(root+"/fixture-detail-legacy");CatalogResolver old_duplicates(legacy_duplicates);old_duplicates.refresh(true);
    Aircraft duplicate;duplicate.type_icao="A320";duplicate.airline_icao="SWR";old_duplicates.enrich(duplicate);CHECK(duplicate.catalog&&duplicate.catalog->airline_unverified);
    duplicate.airline_iata="T1";old_duplicates.enrich(duplicate);CHECK(duplicate.catalog&&duplicate.catalog->airline_id=="named:two"&&!duplicate.catalog->airline_unverified);
    DirectoryFiles extended(root+"/fixture-detail-catalog");CatalogResolver resolver(extended);resolver.refresh(true);
    Aircraft resolved;resolved.type_icao="A320";resolved.airline_icao="SWR";resolver.enrich(resolved);CHECK(resolved.catalog&&resolved.catalog->airline_id.empty());
    resolved.registration="AMATCH";resolver.enrich(resolved);CHECK(resolved.catalog&&resolved.catalog->airline_id=="named:one");
    CatalogLibrary extended_library(extended);const auto details=load_detail_catalog(extended_library,resolved);
    CHECK(details.manufacturer=="Test maker"&&details.model=="Test model"&&details.height_m&&details.span_m);
    CHECK(std::abs(*details.height_m-11.76)<1e-5&&std::abs(*details.span_m-35.8)<1e-5);
    CHECK(details.seats_min==150&&details.seats_max==180&&details.range_km==6400&&details.mtow_kg==79000);
    CHECK(details.sources.find("English source")!=std::string::npos&&details.sources.find("Deutsche Quelle")==std::string::npos);
    CHECK(details.sources_de.find("Deutsche Quelle")!=std::string::npos&&details.sources_de.find("English source")==std::string::npos);
    CHECK(details.sources.find("Licence: CC-BY-SA-4.0")!=std::string::npos&&details.sources.find("oldid=123")!=std::string::npos);
    CHECK(details.sources.find("Data source: openap")!=std::string::npos&&details.sources_de.find("Datenquelle: openap")!=std::string::npos);
    CHECK(details.sources.find('{')==std::string::npos&&details.sources_de.find('\r')==std::string::npos);
    CHECK(details.range_definition=="maximum"&&details.variant=="Synthetic variant"&&details.description_de=="Beschreibung");
    CHECK(details.airline_id=="named:one"&&details.full_name=="Test full name"&&details.country_code=="CH");
    CHECK(details.wikipedia_en=="https://en.wikipedia.org/wiki/Airbus_A320_family"&&!details.airline_wikipedia_en.empty());
    Aircraft aliased;aliased.type_icao="A320";aliased.airline_icao="SWR";aliased.airline_iata="T1";resolver.enrich(aliased);
    CHECK(aliased.catalog&&aliased.catalog->airline_id=="named:two"&&!aliased.catalog->airline_unverified);
    // Cooperative selection work is called while HTTPS is waiting. It must
    // never recursively start proximity tile/network work.
    DetailProbeHttp transport;AdsbLolProvider provider(transport,reference::mappings);MemoryFiles local,artwork;unsigned tile_calls=0;
    LiveData live(provider,local,artwork,nullptr,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{++tile_calls;return {};});
    LiveInput input;input.location=Position{0,0};input.layout=Layout::large;input.plus_dashboard=true;input.detail_kind=5;input.online=input.clock_valid=input.storage_ready=true;input.local_day="2026-11-03";input.selected_icao24="abcdef";
    CHECK(map_network_allowed(input));auto hidden=input;hidden.detail_kind=0;CHECK(!map_network_allowed(hidden));CHECK(map_network_allowed(hidden,true));hidden.sleeping=true;CHECK(!map_network_allowed(hidden,true));
    live.tick(input,10000,[]{return true;});if(!tile_calls){const auto& frame=live.snapshot().detail_map;std::cerr<<"Proximity probe: "<<live.snapshot().selected_icao24<<" / "<<(frame?frame->status:"no frame")<<" / "<<(frame?frame->viewport.source_width:0)<<" x "<<(frame?frame->viewport.source_height:0)<<'\n';}CHECK(tile_calls>0);const auto prepared=tile_calls;
    live.refresh_selection(input,40000,[]{return true;});CHECK(tile_calls==prepared);
    transport.visible=false;live.tick(input,150000,[]{return true;});
    CHECK(live.snapshot().selected_aircraft&&live.snapshot().selected_aircraft->aircraft.icao24=="abcdef");
    CHECK(live.snapshot().selected_aircraft->aircraft.position_age_reference==10000);
    input.detail_kind=0;const auto requests=transport.calls;live.refresh_selection(input,151000,[]{return true;});
    CHECK(live.snapshot().selected_aircraft&&live.snapshot().selected_aircraft->aircraft.icao24=="abcdef"&&requests==transport.calls);
    CHECK(squawk_meaning(3055,true)=="Transpondercode zur Identifikation");CHECK(squawk_meaning(7700,false)=="Emergency");CHECK(squawk_explanation(3055,false).find("3055")!=std::string::npos);CHECK(squawk_meaning({},false)=="No squawk received");
    const auto close=proximity_viewport({47.4,8.5},{47.6,8.7});CHECK(close&&close->width==780&&close->height==564);CHECK(std::abs(close->source_width/780-close->source_height/564)<1e-9);
    const auto dateline=proximity_viewport({10,179.9},{10,-179.9});CHECK(dateline);for(const auto p:{Position{10,179.9},Position{10,-179.9}}){const auto xy=dateline->project(p);CHECK(xy.first>=32&&xy.first<=748&&xy.second>=32&&xy.second<=532);}
}
