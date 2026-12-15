#pragma once
#include "planeslate/statistics_preview_cache.hpp"
#include <filesystem>
#include <fstream>
#include <chrono>
class PreviewCountingFiles final:public Files {
public:
    DirectoryFiles inner;unsigned reads=0,opens=0;
    explicit PreviewCountingFiles(const std::string& root):inner(root){}
    Blob read(const std::string& p,std::size_t n)override{++reads;return inner.read(p,n);}
    std::unique_ptr<Reader> open(const std::string& p)override{++opens;return inner.open(p);}
    bool write_sync(const std::string& p,const std::string& b)override{return inner.write_sync(p,b);}
    bool remove(const std::string& p)override{return inner.remove(p);}
    bool list(std::vector<std::string>& out)override{return inner.list(out);}
};
void statistics_preview_cache_cases(const std::string& root){
    StatisticsAsset a;a.image=allocate_image(32,16);CHECK(a.image);
    StatisticsPreviewCache cache(8192,2);StatisticsAsset ready;
    CHECK(cache.store("airline:A",100,a));CHECK(cache.store("type:A320",100,a));
    CHECK(cache.get("airline:A",200,ready)&&ready.image==a.image);
    CHECK(cache.store("airport:LSZH",200,a));CHECK(!cache.contains("type:A320",200)&&cache.contains("airline:A",200));
    CHECK(!cache.store("background",200,a,true)&&cache.contains("airline:A",200));
    CHECK(cache.metrics().bytes<=8192&&cache.metrics().entries==2&&cache.metrics().evictions==1);
    StatisticsAsset missing;CHECK(cache.store("missing",300,missing));CHECK(cache.get("missing",301,ready)&&!ready.image);
    CHECK(!cache.get("missing",120300,ready));CHECK(cache.metrics().negative_hits==1);
    StatisticsAsset oversized;oversized.image=allocate_image(100,100);CHECK(!cache.store("huge",400,oversized));
    cache.clear();CHECK(cache.metrics().bytes==0&&cache.metrics().entries==0);
    cache.pin({"top:airline","top:airport"});
    CHECK(cache.store("top:airline",500,a,true)&&cache.store("ordinary",500,a));
    CHECK(cache.store("top:airport",600,a,true)&&!cache.contains("ordinary",600));
    CHECK(!cache.store("other-view",700,a)&&cache.contains("top:airline",700));
    CHECK(cache.metrics().pinned_targets==2&&cache.metrics().pinned_entries==2&&cache.metrics().pinned_images==2);
    CHECK(cache.metrics().pinned.size()==2&&cache.metrics().pinned[0].state=="ready"&&cache.metrics().pinned[0].image);
    cache.pin({"top:airport"});CHECK(cache.store("other-view",800,a));CHECK(cache.contains("top:airport",800));cache.clear();
    // Real local tail decoding: a second view must reuse the same pixels with no SD reads.
    const auto folder=root+"/fixture-airports";std::filesystem::create_directories(folder+"/tail-logos");
    PreviewCountingFiles files(folder);DirectoryFiles originals(root);auto png=originals.read("rgba.png",4096);CHECK(png.status==ReadStatus::ok);
    {std::ofstream out(folder+"/tail-logos/TST.png",std::ios::binary);out<<png.data;CHECK(bool(out));}
    const auto raw=std::string("{\"schema\":1,\"airline\":\"TST\",\"path\":\"tail-logos/TST.png\",\"width\":2,\"height\":2,\"bytes\":")+std::to_string(png.data.size())+",\"sha256\":\""+sha256(png.data)+"\"}";
    {std::ofstream out(folder+"/tail-logos/TST.json");out<<raw;CHECK(bool(out));}
    DetailProbeHttp http;AdsbLolProvider provider(http,reference::mappings);MemoryFiles daily;
    LiveData live(provider,daily,files);LiveInput input;input.plus_dashboard=true;input.storage_ready=true;input.statistics_tail_logo=true;input.local_day="2026-11-04";
    StatisticsRow row;row.key="TST";auto identity=std::make_shared<CatalogIdentity>();identity->airline_id="TST";identity->airline_icao="TST";row.aircraft.catalog=identity;
    StatisticsRow absent=row;absent.key="OTH";auto other=std::make_shared<CatalogIdentity>();other->airline_id="OTH";absent.aircraft.catalog=other;
    input.statistics_request={3,0,{row,absent}};
    const auto begin=std::chrono::steady_clock::now();live.tick(input,1000,[]{return true;});
    CHECK(live.snapshot().statistics_assets.size()==2&&live.snapshot().statistics_assets[0].image&&!live.snapshot().statistics_assets[1].image);
    CHECK(live.snapshot().statistics_preview_metrics.loads==1);const auto first_image=live.snapshot().statistics_assets[0].image;
    const auto first_revision=live.snapshot().statistics_assets_revision;
    live.refresh_selection(input,1100,[]{return true;});CHECK(live.snapshot().statistics_preview_metrics.loads==2);
    const auto cold_reads=files.reads,cold_opens=files.opens;
    const auto cold_us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count();
    input.statistics_request={};live.refresh_selection(input,1200,[]{return true;});CHECK(live.snapshot().statistics_assets.empty());
    input.statistics_request={2,0,{row,absent}};live.refresh_selection(input,1300,[]{return true;});
    CHECK(live.snapshot().statistics_assets[0].image==first_image&&live.snapshot().statistics_assets_revision>first_revision);
    CHECK(files.reads==cold_reads&&files.opens==cold_opens&&live.snapshot().statistics_preview_metrics.loads==2);
    // Missing images are retained too, while cancelled work never enters the cache.
    live.refresh_selection(input,1400,[]{return false;});CHECK(live.snapshot().statistics_preview_metrics.loads==2);
    live.invalidate_airline_tails();live.refresh_selection(input,1500,[]{return true;});CHECK(live.snapshot().statistics_preview_metrics.loads==3);
    live.refresh_selection(input,1600,[]{return true;});CHECK(live.snapshot().statistics_preview_metrics.loads==4);
    const auto airport_reads=files.reads;
    StatisticsRow airport;airport.key="LSZH";airport.airport_position=Position{47,8};input.statistics_request={3,2,{airport}};
    live.refresh_selection(input,1700,[]{return true;});CHECK(live.snapshot().statistics_assets[0].image&&live.snapshot().statistics_assets[0].airport);
    const auto airport_image=live.snapshot().statistics_assets[0].image;CHECK(airport_image->width<=140&&airport_image->height<=76&&files.reads>airport_reads);
    const auto loaded_airport_reads=files.reads,loaded_airport_opens=files.opens;
    input.statistics_request={};live.refresh_selection(input,1800,[]{return true;});
    airport.airport_position.reset();input.statistics_request={3,2,{airport}};live.refresh_selection(input,1900,[]{return true;});
    CHECK(live.snapshot().statistics_assets[0].image==airport_image&&files.reads==loaded_airport_reads&&files.opens==loaded_airport_opens);
    input.statistics_request={3,1,{}};StatisticsRow type;type.key="A320";type.aircraft.type_icao="A320";input.statistics_request.rows={type};
    live.refresh_selection(input,2000,[]{return true;});const auto type_reads=files.reads;
    input.statistics_request={2,1,{type}};live.refresh_selection(input,2100,[]{return true;});CHECK(files.reads==type_reads);
    // Content replacement invalidates previews, including formerly missing entries.
    live.invalidate_livery();live.refresh_selection(input,2200,[]{return true;});CHECK(files.reads>type_reads);
    const auto invalidations=live.snapshot().statistics_preview_metrics.invalidations;
    input.storage_ready=false;live.tick(input,2300,[]{return true;});CHECK(live.snapshot().statistics_preview_metrics.entries==0&&live.snapshot().statistics_preview_metrics.invalidations>invalidations);
    CHECK(http.calls==0); // Caching and warming do not introduce network calls.
    // All day families warm fairly, without opening a statistics page.
    MemoryFiles all_day;TodayStore store(all_day);CHECK(store.begin_day("2026-11-04"));Aircraft observed;observed.icao24="abc001";observed.type_icao="A320";observed.catalog=identity;
    CHECK(store.observe({{observed,1,0}}));DailyFlight destination{"abc001","TST1","EDDF","LSZH","ZRH","Zurich",Position{47,8}};CHECK(store.observe_routes({destination}));
    LiveData warm(provider,all_day,files);LiveInput background; background.round_details=true;background.layout=Layout::large;background.storage_ready=true;background.clock_valid=true;background.statistics_tail_logo=true;background.local_day="2026-11-04";
    for(unsigned i=0;i<6;++i)warm.tick(background,3000+i*100,[]{return true;});
    CHECK(warm.snapshot().statistics_preview_metrics.prefetched==3&&warm.snapshot().statistics_preview_metrics.entries==3&&http.calls==0);
    CHECK(warm.snapshot().statistics_preview_metrics.pinned_targets==3&&warm.snapshot().statistics_preview_metrics.pinned_entries==3);
    CHECK(warm.snapshot().statistics_preview_metrics.pinned.size()==3);for(const auto& entry:warm.snapshot().statistics_preview_metrics.pinned)CHECK(!entry.key.empty()&&entry.state!="pending");
    const auto warm_reads=files.reads,warm_opens=files.opens; background.statistics_request={3,2,{airport}};
    warm.statistics_airport_position([](const std::string&)->std::optional<Position>{return Position{47,8};});
    warm.refresh_selection(background,3700,[]{return true;});CHECK(warm.snapshot().statistics_assets[0].image&&files.reads==warm_reads&&files.opens==warm_opens);
    for(unsigned i=0;i<70;++i){StatisticsRow pressure;pressure.key="pressure"+std::to_string(i);pressure.aircraft.type_icao="ZZZZ";background.statistics_request={1,0,{pressure}};warm.refresh_selection(background,4000+i*100,[]{return true;});}
    CHECK(warm.snapshot().statistics_preview_metrics.entries<=64&&warm.snapshot().statistics_preview_metrics.pinned_entries==3);
    const auto pressure_reads=files.reads,pressure_opens=files.opens,pressure_loads=warm.snapshot().statistics_preview_metrics.loads;
    background.statistics_request={3,2,{airport}};warm.refresh_selection(background,12000,[]{return true;});
    CHECK(warm.snapshot().statistics_assets[0].image&&files.reads==pressure_reads&&files.opens==pressure_opens&&warm.snapshot().statistics_preview_metrics.loads==pressure_loads);
    background.statistics_request={};
    background.timezone_name="Europe/Zurich";
    background.utc=1793793600; // A synthetic observation on 2026-11-04.
    CHECK(store.observe_history({{observed,1,0}},background.utc,background.timezone_name,7,12000));
    CHECK(store.flush_history());
    background.timeline_visible=true;
    background.timeline_mode="airlines";
    warm.tick(background,12100,[]{return true;});
    const auto shared_history=warm.snapshot().history;
    CHECK(shared_history&&shared_history->available&&shared_history->aircraft==1);
    background.timeline_mode="aircraft";
    warm.tick(background,12200,[]{return true;});
    CHECK(warm.snapshot().history==shared_history);
    background.local_day="2026-11-05";background.clock_valid=false;warm.tick(background,13000,[]{return true;});CHECK(warm.snapshot().statistics_preview_metrics.invalidations>1);
    std::ofstream(root+"/statistics-preview-benchmark.json")<<"{\"cold_reads\":"<<cold_reads<<",\"cold_opens\":"<<cold_opens<<",\"cold_us\":"<<cold_us<<",\"warm_additional_reads\":0,\"warm_additional_opens\":0,\"cache_budget_bytes\":2097152,\"day_families_prefetched\":3,\"network_requests\":"<<http.calls<<"}";
}
