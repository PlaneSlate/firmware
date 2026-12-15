#pragma once
#include "planeslate/airport_catalog.hpp"
void airport_service_cases(const std::string& base){
    DirectoryFiles files(base+"/fixture-airports");AirportCatalog catalog(files);
    const auto current=[]{return true;};
    {auto raw=files.read("catalog/manifest.json",4096);std::string error;const auto valid=validate_catalog_manifest(files,raw.data,true,&error);if(!valid)std::cerr<<"Airport fixture manifest: "<<error<<'\n';CHECK(valid);}
    auto a=catalog.nearby({47,8},30,current);if(!a)std::cerr<<"Airport lookup: "<<catalog.error()<<'\n';CHECK(a&&a->size()==32);CHECK(a->front().id=="oa:1");CHECK(a->back().id=="oa:32");CHECK(catalog.nearby({47,8},30,current)==a);
    CHECK(a->front().gates&&*a->front().gates==42);CHECK(a->front().scheduled_service&&!*a->front().scheduled_service);CHECK(a->front().description_de=="Flughafen Zürich.");
    for(auto layout:{Layout::compact,Layout::large}){auto image=airport_logo(files,a->front(),layout,current);CHECK(image&&image->width==2&&image->height==2);CHECK(!airport_logo(files,a->front(),layout,[]{return false;}));}
    std::array<bool,7> categories{};
    auto none=catalog.nearby({47,8},30,current,categories);CHECK(none&&none->empty());
    categories[0]=true;auto large=catalog.nearby({47,8},30,current,categories);CHECK(large&&large->size()==1&&large->front().id=="oa:40");
    for(const auto& airport:*large)CHECK(airport.type==AirportType::large);
    CHECK(catalog.nearby({47,8},30,current)->size()==32);
    auto dateline=catalog.nearby({0,180},30,current);CHECK(dateline&&dateline->size()==2);
    CHECK(std::abs((*a)[2].position.latitude-47.002)<1e-9);
    DirectoryFiles mismatched_files(base+"/fixture-airports-coordinate-mismatch");AirportCatalog mismatched(mismatched_files);
    CHECK(!mismatched.nearby({47,8},30,current)); // Hashed payload still must match its index.
    auto empty=catalog.nearby({-60,0},10,current);CHECK(empty&&empty->empty());
    CHECK(!catalog.nearby({47,8},30,[]{return false;}));CHECK(!catalog.nearby({91,8},30,current));
    DirectoryFiles old_files(base+"/fixture-catalog");AirportCatalog old(old_files);CHECK(!old.nearby({47,8},30,current));
    CHECK(catalog.nearby({47,8},30,current));
    const auto path=base+"/fixture-airports/catalog/generations/test-catalog-2/airports.bin";
    std::fstream damaged(path,std::ios::in|std::ios::out|std::ios::binary);damaged.seekp(-1,std::ios::end);damaged.put('!');damaged.close();
    catalog.invalidate();CHECK(!catalog.nearby({47,8},30,current));
    Settings settings;CHECK(settings.show_airports);
    MemoryFiles memory;AtomicStore atomic(memory);SettingsStore store(atomic);settings.show_airports=false;CHECK(store.save(settings));Settings restored;CHECK(store.load(restored)==ReadStatus::ok);CHECK(!restored.show_airports);
}
