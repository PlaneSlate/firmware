#include "planeslate/sd_transfer.hpp"
#include "planeslate/sd_recovery.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/catalog_update.hpp"
#include "planeslate/content_update.hpp"
#include "planeslate/content_release.hpp"
#include "planeslate/usb_content.hpp"
#include "planeslate/usb_serial_input.hpp"
#include "planeslate/update_plan.hpp"
#include "planeslate/firmware_update.hpp"
#include "planeslate/livery_update.hpp"
#include "planeslate/release_reader.hpp"
#include "planeslate/aircraft_trails.hpp"
#include <filesystem>
#include <chrono>
#include "planeslate/services.hpp"
#include "planeslate/tail_import.hpp"
#include "planeslate/private_livery.hpp"
#include "planeslate/airline_tail.hpp"
#include "planeslate/plus_preferences.hpp"
#include "planeslate/weather.hpp"
#include "planeslate/local_time.hpp"
#include "planeslate/radar_symbol.hpp"
#include "planeslate/images.hpp"
#include "planeslate/map_cache.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/live_data.hpp"
#include "planeslate/route_enrichment.hpp"
#include "planeslate/map_interaction.hpp"
#include "planeslate/reference_mappings.hpp"
#include <ArduinoJson.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <set>

using namespace planeslate;
namespace {
unsigned checks = 0;
#define CHECK(expression) do { ++checks; if (!(expression)) { std::cerr << "Failed line " << __LINE__ << ": " << #expression << '\n'; std::exit(1); } } while (false)
void update_plan_cases(){
    UpdatePlan plan;std::array<std::string,3> status{"idle","idle","idle"};
    CHECK(plan.start(true,true,true));CHECK(!plan.start(true,true,true));
    auto command=plan.next(status);CHECK(command.component==0&&std::string(command.op)=="check");
    status[0]="checking";CHECK(plan.next(status).component==-1);
    status[0]="available";command=plan.next(status);CHECK(command.component==0&&std::string(command.op)=="install");
    status[0]="installing";CHECK(plan.next(status).component==-1);
    status[0]="installed";command=plan.next(status);CHECK(command.component==1&&std::string(command.op)=="check");
    status[1]="current";command=plan.next(status);CHECK(command.component==2&&std::string(command.op)=="check");
    status[2]="available";command=plan.next(status);CHECK(command.component==2&&std::string(command.op)=="install");
    status[2]="rebooting";CHECK(plan.next(status).component==-1);CHECK(!plan.active());CHECK(plan.state()=="rebooting");
    CHECK(plan.start(true,true,false));command=plan.next(status);CHECK(command.component==0);
    status[0]="error";CHECK(plan.next(status).component==-1);CHECK(plan.state()=="error");CHECK(!plan.active());
    CHECK(plan.start(false,true,false));command=plan.next(status);CHECK(command.component==1);
    status[1]="current";CHECK(plan.next(status).component==-1);CHECK(plan.state()=="completed");
    for(bool ready:{false,true})for(bool enabled:{false,true}){
      CHECK(automatic_update_due(1800000000,0,ready,enabled)==(ready&&enabled));
      CHECK(!automatic_update_due(1800000000,1799999999,ready,enabled));
      CHECK(automatic_update_due(1800000000,1800000000-86400,ready,enabled)==(ready&&enabled));
    }
    CHECK(!automatic_update_due(0,0,true,true));
    CHECK(automatic_update_due(1800000000,1800000001,true,true));
    Settings settings,restored;std::string wire;settings.auto_catalog_updates=false;settings.auto_asset_updates=false;
    CHECK(encode_settings(settings,wire));CHECK(decode_settings(wire,restored));
    CHECK(!restored.auto_catalog_updates&&!restored.auto_asset_updates);
    JsonDocument doc;deserializeJson(doc,wire);doc.remove("auto_catalog_updates");doc.remove("auto_asset_updates");wire.clear();serializeJson(doc,wire);
    CHECK(decode_settings(wire,restored));CHECK(restored.auto_catalog_updates&&restored.auto_asset_updates);
    doc["auto_catalog_updates"]="true";wire.clear();serializeJson(doc,wire);CHECK(!decode_settings(wire,restored));
}
void catalog_update_cases(){
    JsonDocument feed;feed["schema"]=1;feed["component"]="catalog";feed["channel"]="stable";feed["version"]="1.0.1";feed["sequence"]=2;feed["revision"]=264;feed["requires"]["catalog_reader"]=1;
    auto products=feed["products"].to<JsonArray>();
    for(const char* product:{"micro_360","mini_800"}){auto item=products.add<JsonObject>();item["id"]=product;item["kind"]="catalog";item["format"]="planeslate-update-v1";item["file"]=std::string(product)+"-catalog-1.0.1.psu";item["bytes"]=1024;item["sha256"]=std::string(64,'a');item["url"]="https://github.com/PlaneSlate/liveries/releases/download/catalog-1.0.1/"+item["file"].as<std::string>();}
    auto valid=[&](const std::string& product="micro_360",unsigned floor=1){std::string wire;serializeJson(feed,wire);CatalogRelease out;return catalog_update_manifest(wire,product,floor,out);};
    CHECK(valid());CHECK(valid("mini_800"));CHECK(!valid("micro_360",2));CHECK(!valid("unknown"));
    for(auto product:products)product["url"]="https://github.com/PlaneSlate/planeslate/releases/download/catalog-1.0.1/"+product["file"].as<std::string>();
    CHECK(valid());CHECK(valid("mini_800"));
    feed["products"][0]["url"]="https://github.com/Untrusted/catalog/releases/download/catalog-1.0.1/micro_360-catalog-1.0.1.psu";CHECK(!valid());
    for(auto product:products)product["url"]="https://github.com/PlaneSlate/liveries/releases/download/catalog-1.0.1/"+product["file"].as<std::string>();
    auto item=feed["products"][0];const auto url=item["url"].as<std::string>();item["url"]="https://evil.example/asset.psu";CHECK(!valid());item["url"]=url;
    item["bytes"]=-1;CHECK(!valid());item["bytes"]=1024;item["kind"]="library";CHECK(!valid());item["kind"]="catalog";
    feed["requires"]["catalog_reader"]=3;CHECK(valid());feed["requires"]["catalog_reader"]=4;CHECK(valid());feed["requires"]["catalog_reader"]=5;CHECK(!valid());feed["requires"]["catalog_reader"]=1;
    feed["products"][1]["id"]="micro_360";CHECK(!valid());feed["products"][1]["id"]="mini_800";
    feed["version"]="1..1";CHECK(!valid());feed["version"]="1.0.1";
    CatalogRelease out;CHECK(!catalog_update_manifest(std::string(16385,'x'),"micro_360",0,out));
}
void catalog_cases(const std::string& base){
    DirectoryFiles files(base+"/fixture-catalog");CatalogLibrary catalog(files);
    const auto manifest=files.read("catalog/manifest.json",4096);CHECK(manifest.status==ReadStatus::ok);
    CHECK(validate_catalog_manifest(files,manifest.data,true));
    // Local browser download verifies the compressed catalog before handing off
    // a bounded buffer; failed allocation/read/hash never publishes partial data.
    {
        JsonDocument with_places;CHECK(!deserializeJson(with_places,manifest.data));
        const std::string path="catalog/generations/test-catalog-2/cities.json.gz",payload="sample compressed data";
        with_places["requires"]["catalog_reader"]=2;auto meta=with_places["places"].to<JsonObject>();
        meta["path"]=path;meta["bytes"]=payload.size();meta["sha256"]=sha256(payload);
        std::string wire;serializeJson(with_places,wire);
        const auto root=base+"/fixture-catalog/";
        auto write=[&](const std::string& name,const std::string& body){std::ofstream output(root+name,std::ios::binary);output<<body;CHECK(output.good());};
        write(path,payload);write("catalog/manifest.json",wire);
        unsigned allocated=0,released=0;
        auto allocate=[&](std::size_t bytes){++allocated;CHECK(bytes==payload.size());return static_cast<std::uint8_t*>(std::malloc(bytes));};
        auto release=[&](std::uint8_t* p){++released;std::free(p);};
        auto result=load_places_catalog(files,allocate,release);
        CHECK(result.data&&result.bytes==payload.size());CHECK(std::string(reinterpret_cast<const char*>(result.data.get()),result.bytes)==payload);
        result={};CHECK(allocated==1&&released==1);
        CHECK(!load_places_catalog(files,[](std::size_t)->std::uint8_t*{return nullptr;},release).data);
        write(path,"bad");CHECK(!load_places_catalog(files,allocate,release).data);CHECK(released==2);
        write(path,std::string(payload.size(),'x'));CHECK(!load_places_catalog(files,allocate,release).data);CHECK(released==3);
        write(path,payload+"extra");CHECK(!load_places_catalog(files,allocate,release).data);CHECK(released==4);
        write("catalog/manifest.json",manifest.data);
    }
    std::string validation_error="stale error";
    CHECK(validate_catalog_manifest(files,manifest.data,true,&validation_error)&&validation_error.empty());
    CHECK(!validate_catalog_manifest(files,"{",true,&validation_error)&&validation_error=="Catalog manifest parse or allocation failed");
    CHECK(catalog.registration(" hb-aza ").status==ReadStatus::ok);
    auto special=catalog.registration("HB-AZA");JsonDocument row;CHECK(!deserializeJson(row,special.data));
    CHECK(row["airline"]=="named:example_brand"&&row["operator"]=="SWR"&&row["special"]["short_name"]=="Test");
    CHECK(catalog.version()=="test-catalog-2");
    CHECK(catalog.lookup("airlines","named:example_brand").status==ReadStatus::ok);
    CHECK(catalog.lookup("airlines","SWR").status==ReadStatus::ok);
    CHECK(catalog.lookup("aliases","IATA:LX").status==ReadStatus::ok);
    CHECK(catalog.lookup("aircraft","A320").status==ReadStatus::ok);
    CatalogResolver resolver(files);resolver.refresh(true);
    {
        Aircraft inherited;inherited.type_icao="A320";inherited.airline_icao="MIL";inherited.registration="UNKNOWN";
        resolver.enrich(inherited);CHECK(inherited.catalog&&inherited.catalog->special_name=="Military Aircraft");
        CHECK(inherited.catalog->special_categories==std::vector<std::string>{"military"});
        inherited.registration="NARMY";resolver.enrich(inherited);
        CHECK(inherited.catalog->special_name=="Test Special"&&inherited.catalog->special_short_name=="Test");
        CHECK(inherited.catalog->special_categories==std::vector<std::string>({"special_livery","military"}));
        inherited.registration="NNAMED";inherited.airline_icao="SWR";resolver.enrich(inherited);
        CHECK(inherited.catalog->registration_airline&&inherited.catalog->airline_id=="named:military");
        CHECK(inherited.catalog->special_categories==std::vector<std::string>{"military"});
        inherited.registration="UNRELATED";resolver.enrich(inherited);
        CHECK(inherited.catalog->special_categories.empty()&&inherited.catalog->special_name.empty());

        Aircraft corporate;corporate.type_icao="A320";corporate.airline_iata="XC";
        resolver.enrich(corporate);
        CHECK(corporate.catalog&&corporate.catalog->special_name=="Fleet aircraft");
        CHECK(corporate.catalog->special_short_name=="Fleet"&&corporate.catalog->special_categories==std::vector<std::string>{"corporate"});
        CHECK(corporate.catalog->special_description=="Shared description"&&corporate.catalog->special_summary=="Shared summary");
        corporate.registration="NCORP";corporate.airline_icao="MIL";resolver.enrich(corporate);
        CHECK(corporate.catalog->registration_airline&&corporate.catalog->special_name=="Test Special");
        CHECK(corporate.catalog->special_short_name=="Test"&&corporate.catalog->special_description=="Synthetic fixture");
        CHECK(corporate.catalog->special_summary=="Shared summary");
        CHECK(corporate.catalog->special_categories==std::vector<std::string>({"corporate","special_livery"}));
    }
    {
        Aircraft military;military.registration=" 15+01 ";military.type_icao="A320";
        resolver.enrich(military);
        CHECK(military.catalog&&military.catalog->special_name=="Test Special");
        CHECK(military.catalog->special_short_name=="Test"&&military.catalog->special_categories.size()==1);
        CHECK(catalog.registration("15+01").status==ReadStatus::ok);
        military.registration="1501";resolver.enrich(military);
        CHECK(military.catalog&&military.catalog->special_name.empty());
        for(const char* invalid:{"15++01","AB+CD","1+501","15+001"})
            CHECK(catalog.registration(invalid).status==ReadStatus::missing);
    }
    Aircraft evidence;evidence.registration=" hb-aza ";evidence.type_icao="A320";evidence.airline_icao="RYR";evidence.callsign="RYR123";
    resolver.enrich(evidence);CHECK(evidence.catalog&&evidence.catalog->airline_id=="named:example_brand");
    CHECK(evidence.catalog->registration_airline&&evidence.catalog->airline_name=="Example Brand"&&livery_airline(evidence).empty());
    CHECK(evidence.airline_icao=="RYR"&&evidence.callsign=="RYR123"); // observed operator/callsign unchanged
    CHECK(evidence.catalog->aircraft_name=="A320ceo"&&evidence.catalog->livery_filename=="A320ceo_HB-AZA.png");
    CHECK(evidence.catalog->special_name=="Test Special"&&evidence.catalog->special_short_name=="Test"&&evidence.catalog->special_categories.size()==1);
    CHECK(evidence.catalog->radar_points.size()==4&&evidence.catalog->radar_points.front().second==-95);
    auto identity=evidence.catalog;resolver.enrich(evidence);CHECK(evidence.catalog==identity);
    {
        Aircraft leased;leased.icao24="4b0001";leased.registration="HB-TST";leased.type_icao="A320";leased.airline_icao="SWR";leased.callsign="SWR42A";
        resolver.enrich(leased);CHECK(leased.catalog&&leased.catalog->airline_icao=="OAW"&&leased.catalog->airline_name=="Helvetic Airways");
        CHECK(leased.catalog->flight_airline_name=="Swiss"&&leased.airline_icao=="SWR");
        leased.callsign="OAW42A";resolver.enrich(leased);CHECK(leased.catalog->flight_airline_name.empty());
        leased.callsign="HBTST";resolver.enrich(leased);CHECK(leased.catalog->flight_airline_name.empty());
        leased.callsign="ZZZ42A";resolver.enrich(leased);CHECK(leased.catalog->flight_airline_name.empty());
    }
    for(unsigned limit:{32u,64u}){
    CatalogResolver bounded(files,limit);bounded.refresh(true);
    std::weak_ptr<const CatalogIdentity> evicted;
    for(unsigned i=0;i<300;++i){
        Aircraft next;next.registration="N"+std::to_string(i)+"XY";next.type_icao="A320";next.airline_icao="SWR";
        bounded.enrich(next);CHECK(next.catalog&&next.catalog->airline_name=="Swiss");
        if(i==0)evicted=next.catalog;
        CHECK(bounded.cached_entries()<=limit);
        CHECK(bounded.cached_bytes()<=limit*512);
    }
    CHECK(evicted.expired()); // historical identities release ownership, current snapshots stay valid
    }
    CHECK(identity&&identity->special_name=="Test Special");
    evidence.type_icao="B738";resolver.enrich(evidence);CHECK(evidence.catalog->registration_airline&&evidence.catalog->livery_filename.empty());
    evidence.registration="UNKNOWN";evidence.type_icao="A320";evidence.airline_icao="SWR";
    resolver.enrich(evidence);CHECK(evidence.catalog->airline_name=="Swiss"&&!evidence.catalog->registration_airline);
    evidence.airline_icao.clear();evidence.airline_iata="LX";resolver.enrich(evidence);CHECK(evidence.catalog->airline_id=="SWR");
    evidence.airline_iata.clear();evidence.airline_icao_hint="SWR";resolver.enrich(evidence);CHECK(evidence.catalog->airline_id=="SWR"&&evidence.airline_icao.empty());
    evidence.airline_icao_hint.clear();
    evidence.airline_iata="ZZ";resolver.enrich(evidence);CHECK(evidence.catalog->airline_id.empty()); // ambiguous IATA never selects arbitrarily
    resolver.refresh(false);resolver.enrich(evidence);CHECK(!evidence.catalog);
    for(const auto* key:{"N0000XY","N0499XY","N0999XY"})CHECK(catalog.registration(key).status==ReadStatus::ok);
    CHECK(catalog.registration("N1000XY").status==ReadStatus::missing);
    CHECK(catalog.registration("../HB-AZA").status==ReadStatus::missing);
    CHECK(catalog.lookup("history","HBAZA").status==ReadStatus::missing);
    JsonDocument parsed;CHECK(!deserializeJson(parsed,manifest.data));parsed["requires"]["catalog_reader"]=2;
    std::string incompatible;serializeJson(parsed,incompatible);CHECK(!validate_catalog_manifest(files,incompatible,true,&validation_error));
    CHECK(validation_error=="Catalog manifest schema invalid");
    CHECK(!deserializeJson(parsed,manifest.data));parsed["tables"]["registrations"]["record_bytes"]=8192;
    incompatible.clear();serializeJson(parsed,incompatible);CHECK(!validate_catalog_manifest(files,incompatible,true));
    const auto path="catalog/generations/test-catalog-2/registrations.jsonl";
    auto original=files.read(path,1024*1024);CHECK(original.status==ReadStatus::ok);
    auto rewrite=[&](const std::string& data){std::ofstream out(base+"/fixture-catalog/"+path,std::ios::binary|std::ios::trunc);out.write(data.data(),data.size());out.close();CHECK(!out.fail());};
    auto damaged=original.data;auto damage_at=damaged.find("HBAZA");CHECK(damage_at!=std::string::npos);damaged[damage_at]^=1;rewrite(damaged);
    CHECK(catalog.registration("HB-AZA").status==ReadStatus::error); // cached manifest still checks the actual row
    CHECK(!validate_catalog_manifest(files,manifest.data,true));
    CHECK(!validate_catalog_manifest(files,manifest.data,true,&validation_error));
    CHECK(validation_error=="Catalog file checksum/read failed: registrations.jsonl (sha256 differs)");
    CatalogResolver damaged_resolver(files);damaged_resolver.refresh(true);damaged_resolver.enrich(evidence);CHECK(!evidence.catalog);
    rewrite(original.data);CHECK(catalog.registration("HB-AZA").status==ReadStatus::ok);
    // Exercise the real transfer transaction, including an interrupted transfer.
    const auto target=base+"/catalog-transfer-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(target);
    DirectoryFiles destination(target);const auto before_transfer=installed_manifest(destination,"catalog");
    SdTransfer transfer(target);Millis now=0;
    auto call=[&](JsonDocument& request){std::string raw;serializeJson(request,raw);JsonDocument reply;CHECK(!deserializeJson(reply,transfer.command(raw,++now,true)));return reply;};
    CHECK(!deserializeJson(parsed,manifest.data));
    std::vector<std::pair<std::string,JsonDocument>> plan;
    for(const char* name:{"aircraft","airlines","aliases","registrations"})for(const char* kind:{"index","data"}){
        JsonDocument meta;meta.set(parsed["tables"][name][kind]);plan.emplace_back(meta["path"].as<std::string>(),std::move(meta));}
    std::sort(plan.begin(),plan.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    std::string plan_raw;for(const auto& item:plan)plan_raw+=item.first+"\t"+std::to_string(item.second["bytes"].as<unsigned>())+"\t"+item.second["sha256"].template as<std::string>()+"\n";
    JsonDocument start;start["op"]="start";start["kind"]="catalog";start["version"]="test-catalog-2";start["files"]=8;
    start["plan_sha256"]=sha256(plan_raw);start["manifest_sha256"]=sha256(manifest.data);
    CHECK(call(start)["ok"]==true);
    JsonDocument activate;activate["op"]="activate";activate["manifest"]=manifest.data;CHECK(call(activate)["ok"]==false);
    const auto after_incomplete=installed_manifest(destination,"catalog");CHECK(after_incomplete.status==before_transfer.status&&after_incomplete.data==before_transfer.data);
    JsonDocument abort;abort["op"]="abort";CHECK(call(abort)["ok"]==true);CHECK(call(start)["ok"]==true);
    for(const auto& item:plan){JsonDocument put;put["op"]="put";put["path"]=item.first;put["bytes"]=item.second["bytes"];put["sha256"]=item.second["sha256"];
        auto reply=call(put);CHECK(reply["ok"]==true);if(reply["skip"]==true)continue;
        const auto data=files.read(item.first,1024*1024);CHECK(data.status==ReadStatus::ok);
        for(std::size_t at=0;at<data.data.size();at+=4096)CHECK(transfer.write_binary(data.data.data()+at,std::min<std::size_t>(4096,data.data.size()-at),++now,true));
        JsonDocument finish;finish["op"]="finish";CHECK(call(finish)["ok"]==true);}
    const auto activation=call(activate);if(activation["ok"]!=true){std::string diagnostic;serializeJson(activation,diagnostic);std::cerr<<"Catalog activation: "<<diagnostic<<"\n";}CHECK(activation["ok"]==true);CatalogLibrary installed(destination);
    CHECK(installed.registration("HB-AZA").status==ReadStatus::ok);
}
void content_activation_cases(const std::string& base){
    const auto root=base+"/content-transfer-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::remove_all(root);std::filesystem::create_directories(root);
    auto content_info=[&](){SdTransfer reader(root);JsonDocument doc;CHECK(!deserializeJson(doc,reader.command("{\"op\":\"info\"}",0,true)));return doc;};
    CHECK(content_info()["content_first_install"]==true);CHECK(content_info()["content_ready"]==true);
    DirectoryFiles destination(root),source(base+"/fixture-catalog");Millis now=0;
    const auto catalog_manifest=source.read("catalog/manifest.json",4096);CHECK(catalog_manifest.status==ReadStatus::ok);
    auto stage=[&](SdTransfer& transfer,const char* kind,const std::string& raw){
        JsonDocument manifest;CHECK(!deserializeJson(manifest,raw));
        std::vector<std::pair<std::string,JsonDocument>> plan;
        if(std::string(kind)=="catalog"){
            for(const char* table:{"aircraft","airlines","aliases","registrations"})for(const char* file:{"index","data"}){
                JsonDocument item;item.set(manifest["tables"][table][file]);plan.emplace_back(item["path"].as<std::string>(),std::move(item));
            }
        }else{JsonDocument item;item.set(manifest["index"]);plan.emplace_back(item["path"].as<std::string>(),std::move(item));}
        std::sort(plan.begin(),plan.end(),[](const auto& a,const auto& b){return a.first<b.first;});
        std::string lines;for(const auto& item:plan)lines+=item.first+"\t"+std::to_string(item.second["bytes"].as<unsigned>())+"\t"+item.second["sha256"].template as<std::string>()+"\n";
        auto call=[&](JsonDocument& request){std::string wire;serializeJson(request,wire);JsonDocument reply;CHECK(!deserializeJson(reply,transfer.command(wire,++now,true)));return reply;};
        JsonDocument start;start["op"]="start";start["kind"]=kind;start["version"]=manifest["version"];start["files"]=plan.size();start["plan_sha256"]=sha256(lines);start["manifest_sha256"]=sha256(raw);
        CHECK(call(start)["ok"]==true);
        for(const auto& item:plan){
            JsonDocument put;put["op"]="put";put["path"]=item.first;put["bytes"]=item.second["bytes"];put["sha256"]=item.second["sha256"];
            auto reply=call(put);CHECK(reply["ok"]==true);if(reply["skip"]==true)continue;
            if(item.second["bytes"].as<unsigned>()){
                const auto data=source.read(item.first,1024*1024);CHECK(data.status==ReadStatus::ok);
                for(std::size_t at=0;at<data.data.size();at+=4096)CHECK(transfer.write_binary(data.data.data()+at,std::min<std::size_t>(4096,data.data.size()-at),++now,true));
            }
            JsonDocument finish;finish["op"]="finish";CHECK(call(finish)["ok"]==true);
        }
        JsonDocument activate;activate["op"]="activate";activate["manifest"]=raw;CHECK(call(activate)["ok"]==true);CHECK(transfer.staged());
    };
    auto library_manifest=[](const char* version){
        JsonDocument doc;doc["schema"]=1;doc["version"]=version;doc["mapping_version"]="v1";
        doc["index"]["path"]=std::string("library/generations/")+version+"/index.jsonl";
        doc["index"]["bytes"]=0;doc["index"]["sha256"]=sha256("");doc["index"]["entries"]=0;
        std::string raw;serializeJson(doc,raw);return raw;
    };
    const auto first_library=library_manifest("paired-1"),second_library=library_manifest("paired-2");
    SdTransfer library(root,true),catalog(root,true);
    stage(library,"library",first_library);
    CHECK(installed_manifest(destination,"library").status==ReadStatus::missing);
    CHECK(!library.activate_content(catalog,"1.0.0",1));
    stage(catalog,"catalog",catalog_manifest.data);
    CHECK(installed_manifest(destination,"catalog").status==ReadStatus::missing);
    CHECK(library.activate_content(catalog,"1.0.0",1));CHECK(!library.staged()&&!catalog.staged());
    {auto info=content_info();CHECK(info["content_version"]=="1.0.0");CHECK(info["content_sequence"]==1);CHECK(info["content_first_install"]==false);CHECK(info["content_ready"]==true);}
    CHECK(installed_manifest(destination,"library").data==first_library);
    CHECK(installed_manifest(destination,"catalog").data==catalog_manifest.data);
    {SdTransfer conflicting(root,true);JsonDocument request;request["op"]="start";request["kind"]="library";request["version"]="paired-1";request["files"]=1;request["plan_sha256"]=sha256("");request["manifest_sha256"]=sha256("changed manifest");
        std::string wire;serializeJson(request,wire);JsonDocument reply;CHECK(!deserializeJson(reply,conflicting.command(wire,++now,true)));CHECK(reply["ok"]==false);CHECK(!conflicting.active());}
    // Downloading both successors leaves the original pair visible until the single commit.
    stage(library,"library",second_library);
    JsonDocument newer;CHECK(!deserializeJson(newer,catalog_manifest.data));newer["revision"]=999;newer["version"]="paired-catalog-2";newer["sequence"]=2;
    std::filesystem::copy(base+"/fixture-catalog/catalog/generations/test-catalog-2",base+"/fixture-catalog/catalog/generations/paired-catalog-2",std::filesystem::copy_options::recursive|std::filesystem::copy_options::overwrite_existing);
    for(const char* table:{"aircraft","airlines","aliases","registrations"})for(const char* file:{"index","data"}){
        auto path=newer["tables"][table][file]["path"].as<std::string>();const auto at=path.find("test-catalog-2");CHECK(at!=std::string::npos);path.replace(at,14,"paired-catalog-2");newer["tables"][table][file]["path"]=path;
    }
    std::string second_catalog;serializeJson(newer,second_catalog);stage(catalog,"catalog",second_catalog);
    CHECK(installed_manifest(destination,"library").data==first_library);
    CHECK(installed_manifest(destination,"catalog").data==catalog_manifest.data);
    CHECK(!library.activate_content(catalog,"1.0.0",1)); // immutable publication cannot be replaced
    // A damaged staged index prevents the entire activation, even after staging succeeded.
    const auto index=newer["tables"]["aircraft"]["index"]["path"].as<std::string>();
    const auto original=destination.read(index,1024*1024);CHECK(original.status==ReadStatus::ok);
    auto damage=[&](const std::string& data){std::ofstream out(root+"/"+index,std::ios::binary|std::ios::trunc);out.write(data.data(),data.size());out.close();CHECK(!out.fail());};
    damage("damaged");CHECK(!library.activate_content(catalog,"1.0.1",2));
    CHECK(installed_manifest(destination,"library").data==first_library);
    CHECK(installed_manifest(destination,"catalog").data==catalog_manifest.data);
    damage(original.data);CHECK(library.activate_content(catalog,"1.0.1",2));
    CHECK(installed_manifest(destination,"library").data==second_library);
    CHECK(installed_manifest(destination,"catalog").data==second_catalog);
    // Legacy single-component transfers must not break an installed shared publication.
    SdTransfer legacy(root);JsonDocument request;request["op"]="start";request["kind"]="library";request["version"]="legacy";request["files"]=1;request["plan_sha256"]=sha256("");request["manifest_sha256"]=sha256("");
    std::string wire;serializeJson(request,wire);JsonDocument reply;CHECK(!deserializeJson(reply,legacy.command(wire,++now,true)));CHECK(reply["ok"]==false);
    stage(library,"library",second_library);stage(catalog,"catalog",second_catalog);
    CHECK(!library.activate_content(catalog,"0.9.0",1));CHECK(library.activate_content(catalog,"1.0.1",2));CHECK(!library.staged()&&!catalog.staged());
    // Simulate a torn newest activation record: recovery chooses the complete previous pair.
    AtomicStore records(destination);auto newest=records.load("usb-content",16384);CHECK(newest.status==ReadStatus::ok);
    CHECK(destination.write_sync(std::string("usb-content.")+newest.slot,"torn"));
    CHECK(installed_manifest(destination,"library").data==first_library);
    CHECK(installed_manifest(destination,"catalog").data==catalog_manifest.data);
}
void interaction_cases(){
    const Position home{47.46,8.55};
    MapExploration map;map.configure(home,Radius::normal,10,0);
    CHECK(!map.exploring()&&map.radius()==Radius::normal);
    for(auto r:map_radius_steps){CHECK(radius_from_km(r)&&discrete_map_radius(r)==r);}
    CHECK(radius_from_km(25)&&!radius_from_km(15));
    map.pinch(2,100);CHECK(map.exploring()&&static_cast<unsigned>(map.radius())==10);
    map.pinch(0.001,200);CHECK(static_cast<unsigned>(map.radius())==100);
    map.pinch(1000,300);CHECK(static_cast<unsigned>(map.radius())==1);
    map.home(400);map.pan(80,0,800,500);
    CHECK(map.center().longitude<home.longitude&&std::abs(map.center().latitude-home.latitude)<1e-10);
    CHECK(!map.show_home(5499)&&map.show_home(5500)&&!map.tick(10499)&&map.tick(10500));
    CHECK(!map.exploring()&&map.radius()==Radius::normal&&map.center().longitude==home.longitude);
    map.pinch(1.2,11000);map.pinch(1.2,11100);CHECK(static_cast<unsigned>(map.radius())==20);
    map.configure(home,Radius::near,10,11200);CHECK(!map.exploring()&&map.radius()==Radius::near);
    Aircraft a;a.icao24="4b1234";a.registration="HB-ABC";a.type_icao="A320";a.airline_icao="SWR";
    a.position=Position{47.47,8.55};a.altitude_ft=3000;a.seen_seconds=2;a.on_ground=false;
    PositionedAircraft close{a,1,bearing_degrees(home,*a.position)};
    CHECK(close.bearing==0&&bearing_degrees(home,{47.46,8.56})==90);
    map.auto_fit({close},12000);CHECK(static_cast<unsigned>(map.radius())==2&&map.center().longitude==home.longitude);
    map.auto_fit({},12100);CHECK(static_cast<unsigned>(map.radius())==1);
    map.auto_fit({{a,999,0}},12200);CHECK(static_cast<unsigned>(map.radius())==2); // geographic positions are authoritative
    InterestConfig config;ObservationStatistics stats;
    CHECK(look_outside_eligible(close,config));
    auto missing=close;missing.aircraft.altitude_ft.reset();CHECK(!look_outside_eligible(missing,config));
    missing=close;missing.aircraft.seen_seconds.reset();CHECK(!look_outside_eligible(missing,config));
    missing=close;missing.aircraft.seen_seconds=31;CHECK(!look_outside_eligible(missing,config));
    missing=close;missing.aircraft.on_ground=true;CHECK(!look_outside_eligible(missing,config));
    missing=close;missing.distance=9;CHECK(!look_outside_eligible(missing,config));
    missing=close;missing.aircraft.altitude_ft=20000;CHECK(!look_outside_eligible(missing,config));
    auto heavy=close;heavy.aircraft.icao24="4b5678";heavy.aircraft.registration="HB-DEF";heavy.aircraft.type_icao="A388";
    heavy.distance=4;
    stats.observe({close,heavy},0);stats.observe({close,heavy},100);
    CHECK(stats.type_frequency("A320",100)==1&&stats.airline_frequency("SWR",100)==2);
    auto duplicate=close;duplicate.aircraft.icao24="abcdef";duplicate.aircraft.registration="hb abc";
    stats.observe({duplicate},200);CHECK(stats.type_frequency("A320",200)==1);
    CHECK(stats.type_frequency("A320",600201)==0);
    auto regular_score=aircraft_interest(close,stats,config,200).total;
    CHECK(!aircraft_interest(heavy,stats,config,200).preferred&&aircraft_interest(heavy,stats,config,200).total<regular_score);
    config.look_types={"A388"};CHECK(aircraft_interest(heavy,stats,config,200).preferred&&aircraft_interest(heavy,stats,config,200).total>regular_score);
    stats.shown("reg:HBABC",201);CHECK(aircraft_interest(close,stats,config,201).total==regular_score-8);
    missing=close;missing.aircraft.type_icao.clear();missing.aircraft.airline_icao.clear();missing.aircraft.altitude_ft.reset();
    CHECK(std::isfinite(aircraft_interest(missing,stats,config,200).total));
    config.enabled=false;CHECK(aircraft_interest(close,stats,config,200).total==0);config.enabled=true;
    { // Priority is independent of highlighting and bounded below personal interests.
        auto profile=std::make_shared<CatalogIdentity>();profile->special_name="Test special";
        auto marked=close;marked.aircraft.catalog=profile;marked.aircraft.observed_at=0;
        ObservationStatistics observations;InterestConfig options;options.special_priority=SpecialPriority::off;
        const auto ordinary=aircraft_interest(marked,observations,options,0).total;
        options.special_priority=SpecialPriority::medium;CHECK(aircraft_interest(marked,observations,options,0).total==ordinary+18);
        options.special_highlights=false;CHECK(aircraft_interest(marked,observations,options,0).total==ordinary+18);
        options.special_priority=SpecialPriority::high;CHECK(aircraft_interest(marked,observations,options,0).total==ordinary+30);
        CHECK(!aircraft_interest(marked,observations,options,60001).special);
        observations.shown("reg:HBABC",0);CHECK(aircraft_interest(marked,observations,options,1).total==ordinary-8);
        AircraftSelector rotating;options.special_priority=SpecialPriority::medium;auto ordinary_plane=close;ordinary_plane.aircraft.icao24="abcdef";ordinary_plane.aircraft.registration="HB-OTHER";
        CHECK(rotating.select({ordinary_plane,marked},SelectionMode::interesting,options,0)==marked.aircraft.icao24);
        marked.aircraft.observed_at=30000;CHECK(rotating.select({ordinary_plane,marked},SelectionMode::interesting,options,30000)==marked.aircraft.icao24);
        marked.aircraft.observed_at=60000;CHECK(rotating.select({ordinary_plane,marked},SelectionMode::interesting,options,60001)==ordinary_plane.aircraft.icao24);
        options.special_priority=SpecialPriority(99);CHECK(!valid_look_preferences(options));
        Settings settings,restored;settings.interest.special_highlights=false;settings.interest.special_priority=SpecialPriority::high;
        std::string encoded;CHECK(encode_settings(settings,encoded)&&decode_settings(encoded,restored));
        CHECK(!restored.interest.special_highlights&&restored.interest.special_priority==SpecialPriority::high);
        JsonDocument old;CHECK(!deserializeJson(old,encoded));old.remove("show_special_highlights");old.remove("special_aircraft_priority");encoded.clear();serializeJson(old,encoded);
        CHECK(decode_settings(encoded,restored)&&restored.interest.special_highlights&&restored.interest.special_priority==SpecialPriority::medium);
    }
    AircraftSelector selector;selector.observe({close},0);
    CHECK(selector.select({close},SelectionMode::interesting,config,0)==a.icao24);
    selector.observe({close,heavy},1000);
    CHECK(selector.select({close,heavy},SelectionMode::interesting,config,1000)==a.icao24);
    CHECK(selector.select({close,heavy},SelectionMode::interesting,config,20001)==heavy.aircraft.icao24);
    CHECK(selector.select({close},SelectionMode::interesting,config,20002)==a.icao24);
    CHECK(selector.select({close,heavy},SelectionMode::closest,config,20003)==a.icao24);
    CHECK(selector.select({},SelectionMode::interesting,config,20004).empty());
    auto low=close, high=heavy, unknown=missing;
    low.aircraft.altitude_ft=1000;high.aircraft.altitude_ft=5000;unknown.aircraft.altitude_ft.reset();
    const AltitudeFilter filter{true,5000*AltitudeFilter::metres_per_foot,5000*AltitudeFilter::metres_per_foot};
    CHECK(filter.allows(high.aircraft)&&!filter.allows(low.aircraft)&&!filter.allows(unknown.aircraft));
    CHECK(AltitudeFilter{}.allows(unknown.aircraft));
    InterestConfig watched_low;
    watched_low.watchlist.push_back({"registration","HB-LOW",""});
    low.aircraft.registration="HB-LOW";
    CHECK(selector.select({low},SelectionMode::interesting,watched_low,21000)==low.aircraft.icao24);
    CHECK(selector.select({low,high,unknown},SelectionMode::interesting,watched_low,21001,{},filter)==high.aircraft.icao24);
    CHECK(look_outside_candidate({missing,heavy},stats,config,0)->aircraft.icao24==heavy.aircraft.icao24);
    config.look_outside=false;CHECK(!look_outside_candidate({close},stats,config,0));
    InterestConfig shared;shared.look_types={"A388"};shared.look_mode=LookMode::all;
    CHECK(personal_interest_matches(heavy.aircraft,shared)&&!personal_interest_matches(close.aircraft,shared));
    CHECK(look_outside_eligible(close,shared)); // All allows ordinary traffic despite profile.
    CHECK(aircraft_interest(heavy,stats,shared,0).total>aircraft_interest(close,stats,shared,0).total);
    shared.look_mode=LookMode::custom_selection;
    CHECK(!look_outside_eligible(close,shared)&&look_outside_eligible(heavy,shared));
    shared.look_outside=false;
    CHECK(aircraft_interest(close,stats,shared,0).potentially_visible); // Visibility is independent of switch/filter.
    CHECK(aircraft_interest(heavy,stats,shared,0).preferred&&!look_outside_candidate({heavy},stats,shared,0));
    AircraftSelector preferred_selector;preferred_selector.observe({close,heavy},0);
    CHECK(preferred_selector.select({close,heavy},SelectionMode::interesting,shared,0)==heavy.aircraft.icao24);
    CHECK(preferred_selector.select({close},SelectionMode::interesting,shared,1)==close.aircraft.icao24); // Fallback, never blank.
    CHECK(preferred_selector.select({close,heavy},SelectionMode::closest,shared,2)==close.aircraft.icao24);
    shared.enabled=false;CHECK(preferred_selector.select({close,heavy},SelectionMode::interesting,shared,3)==close.aircraft.icao24);
    shared.enabled=true;shared.look_types={"ZZZZ"};CHECK(preferred_selector.select({close},SelectionMode::interesting,shared,4)==close.aircraft.icao24);
    InterestConfig favorites;favorites.look_mode=LookMode::custom_selection;
    CHECK(!look_interest_matches(close.aircraft,favorites)&&!look_outside_candidate({close},stats,favorites,0));
    favorites.look_airlines={"SWR","DLH"};CHECK(look_interest_matches(close.aircraft,favorites));
    favorites.look_families={"A320"};CHECK(look_interest_matches(close.aircraft,favorites));
    auto variant=close.aircraft;variant.type_icao="A21N";CHECK(look_interest_matches(variant,favorites));
    variant.airline_icao="UAE";CHECK(!look_interest_matches(variant,favorites));
    favorites.look_airlines.clear();CHECK(look_interest_matches(variant,favorites));
    favorites.look_families.clear();favorites.look_types={"A388","B744"};
    CHECK(look_interest_matches(heavy.aircraft,favorites)&&!look_interest_matches(close.aircraft,favorites));
    favorites.look_categories={"large"};CHECK(look_interest_matches(heavy.aircraft,favorites));
    variant.type_icao="PC24";CHECK(!look_interest_matches(variant,favorites));
    favorites.look_types.clear();favorites.look_categories={"large","business"};CHECK(look_interest_matches(variant,favorites));
    variant.type_icao="B763";CHECK(look_interest_matches(variant,favorites));
    variant.type_icao="C510";CHECK(look_interest_matches(variant,favorites));
    variant.type_icao="DC3";favorites.look_categories={"special"};CHECK(look_interest_matches(variant,favorites));
    variant.type_icao.clear();CHECK(!look_interest_matches(variant,favorites));
    favorites.look_categories={"helicopters"};
    for(const char* code:{"R44","EC35","EC45","A139","A169","B407","S76"}){variant.type_icao=code;CHECK(look_interest_matches(variant,favorites));}
    variant.type_icao="E145";CHECK(!look_interest_matches(variant,favorites)); // ERJ145 is not EC145
    variant.type_icao="CLON";CHECK(!look_interest_matches(variant,favorites)); // gyrocopter is not a helicopter
    favorites.look_types={"EC35"};variant.type_icao="EC45";CHECK(!look_interest_matches(variant,favorites));
    favorites.look_types.clear();favorites.look_categories={"balloons"};variant.type_icao="BALL";CHECK(look_interest_matches(variant,favorites));
    variant.type_icao="SHIP";CHECK(!look_interest_matches(variant,favorites));
    favorites.look_categories={"balloons","helicopters"};variant.type_icao="R44";CHECK(look_interest_matches(variant,favorites));
    favorites.look_airlines={"SWR"};variant.airline_icao.clear();CHECK(!look_interest_matches(variant,favorites));
    favorites.look_airlines.clear();
    CHECK(valid_look_preferences(favorites));favorites.look_airlines={"SWR","SWR"};CHECK(!valid_look_preferences(favorites));
    favorites.look_airlines={"swr"};CHECK(!valid_look_preferences(favorites));favorites.look_airlines.clear();
    favorites.look_families={"UNKNOWN"};CHECK(!valid_look_preferences(favorites));
    { // Reproduce a settings record saved by the installed Esri test build.
        Settings original,restored;original.ssid="Saved WiFi";original.password="saved-password";original.screen_rotation=180;
        std::string wire;CHECK(encode_settings(original,wire));const auto baseline=wire;JsonDocument record;CHECK(!deserializeJson(record,wire));
        record["map_style"]="esri-streets";record["esri_api_key"]="test-only-not-a-real-key";wire.clear();serializeJson(record,wire);
        CHECK(decode_settings(wire,restored));
        CHECK(restored.ssid==original.ssid&&restored.password==original.password&&restored.screen_rotation==180);
        CHECK(restored.map_style=="osm"&&restored.deferred_map_style=="esri-streets");
        CHECK(restored.deferred_esri_api_key=="test-only-not-a-real-key");
        CHECK(encode_settings(restored,wire));JsonDocument canonical;CHECK(!deserializeJson(canonical,wire));canonical.remove("esri_api_key");canonical["map_style"]="osm";
        std::string preserved;serializeJson(canonical,preserved);CHECK(preserved==baseline); // Every original field survives, not just Wi-Fi.
        restored.brightness=42;CHECK(encode_settings(restored,wire));CHECK(!deserializeJson(record,wire));
        CHECK(record["map_style"]=="esri-streets"&&record["esri_api_key"]=="test-only-not-a-real-key");
        Settings again;CHECK(decode_settings(wire,again)&&again.brightness==42&&again.screen_rotation==180&&again.ssid==original.ssid);
        restored.map_style="voyager";CHECK(encode_settings(restored,wire));CHECK(!deserializeJson(record,wire));CHECK(record["map_style"]=="voyager");
        record["map_style"]="esri-satellite";wire.clear();serializeJson(record,wire);CHECK(decode_settings(wire,again)&&again.deferred_map_style=="esri-satellite");
        record["map_style"]="bad-style";wire.clear();serializeJson(record,wire);CHECK(!decode_settings(wire,again));
        record["map_style"]="osm";record["esri_api_key"]="bad key";wire.clear();serializeJson(record,wire);CHECK(!decode_settings(wire,again));
    }
    Settings custom,reloaded;custom.interest.look_mode=LookMode::custom_selection;custom.interest.look_airlines={"SWR","DLH"};
    custom.interest.look_types={"BCS3"};custom.interest.look_families={"B747"};custom.interest.look_categories={"large"};std::string wire;
    CHECK(encode_settings(custom,wire)&&decode_settings(wire,reloaded));
    CHECK(reloaded.interest.look_mode==LookMode::custom_selection&&reloaded.interest.look_airlines==custom.interest.look_airlines&&reloaded.interest.look_types==custom.interest.look_types&&reloaded.interest.look_families==custom.interest.look_families&&reloaded.interest.look_categories==custom.interest.look_categories);
    custom.interest.look_airlines.clear();custom.interest.look_types.clear();
    for(unsigned i=0;i<64;++i){custom.interest.look_airlines.push_back("X"+std::string(1,char('A'+i/26))+std::string(1,char('A'+i%26)));custom.interest.look_types.push_back("Z"+std::to_string(100+i));}
    CHECK(encode_settings(custom,wire)&&wire.size()<4096&&decode_settings(wire,reloaded)&&reloaded.interest.look_airlines.size()==64);
    custom.interest.look_airlines.push_back("ZZZ");CHECK(!encode_settings(custom,wire));
    Tracking tracking;CHECK(tracking.start_aircraft(a,0)&&tracking.record().icao24==a.icao24&&tracking.record().state==TrackingState::tracking);
    a.vehicle=true;CHECK(!tracking.start_aircraft(a,100));
    Settings settings,restored;std::string encoded;
    CHECK(encode_settings(settings,encoded)&&decode_settings(encoded,restored));
    CHECK(restored.map_touch_enabled&&restored.map_return_seconds==10&&restored.aircraft_selection==SelectionMode::closest);
    CHECK(restored.interest.enabled&&restored.interest.look_outside&&restored.interest.look_distance_km==8&&restored.interest.look_altitude_m==3000);
    JsonDocument old;CHECK(!deserializeJson(old,encoded));
    for(const char* key:{"map_touch_enabled","map_return_seconds","aircraft_selection","interest_enabled","look_outside_enabled","look_outside_distance_km","look_outside_altitude_m","look_outside_mode","look_outside_categories","look_outside_airlines","look_outside_types","look_outside_families"})old.remove(key);
    encoded.clear();serializeJson(old,encoded);CHECK(decode_settings(encoded,restored)&&restored.map_return_seconds==10&&restored.interest.enabled&&restored.interest.look_mode==LookMode::all&&restored.interest.look_airlines.empty());
    settings.map_return_seconds=2;CHECK(!valid_settings(settings));settings.map_return_seconds=10;
    settings.interest.look_distance_km=0;CHECK(!valid_settings(settings));settings.interest.look_distance_km=8;
    settings.interest.look_altitude_m=16000;CHECK(!valid_settings(settings));
}
void firmware_cases(){
    CHECK(matches_release_tail("bytes 14694539-230235451/230235452",14694539,230235452));
    CHECK(!matches_release_tail("bytes 14694538-230235451/230235452",14694539,230235452));
    CHECK(!matches_release_tail("bytes 14694539-230235450/230235452",14694539,230235452));
    CHECK(!matches_release_tail("bytes 14694539-230235451/230235453",14694539,230235452));
    CHECK(!matches_release_tail("",14694539,230235452));
    CHECK(!matches_release_tail("bytes 0-0/0",0,0));
    struct Client {
        std::uint32_t clock=0;std::size_t used=0;bool closed=false,stall=false;
        int available(){return !stall&&clock>=3&&used<6?2:0;}
        int read(std::uint8_t* p,std::size_t n){if(!available())return -1;for(std::size_t i=0;i<n;++i)p[i]=std::uint8_t('a'+used++);clock=0;return int(n);}
        bool connected(){return !closed;}
    } client;
    std::uint8_t block[6]{};
    auto now=[&](){return client.clock;};auto pause=[&](){++client.clock;};
    CHECK(read_release_block(client,block,6,now,pause,10)==6);
    CHECK(std::string(reinterpret_cast<char*>(block),6)=="abcdef");
    client.stall=true;client.clock=0;
    CHECK(read_release_block(client,block,6,now,pause,10)==0&&client.clock==10);
    client.closed=true;client.clock=0;
    CHECK(read_release_block(client,block,6,now,pause,10)==0&&client.clock==0);
    struct Target:FirmwareTarget {
        std::string data;bool activated=false,aborted=false,fail_write=false,fail_verify=false,fail_begin=false,fail_activate=false;
        bool begin(std::size_t)override{return !fail_begin;}
        bool write(const char* p,std::size_t n)override{if(fail_write)return false;data.append(p,n);return true;}
        bool verify(const FirmwareRelease& r)override{return !fail_verify&&sha256(data)==r.checksum&&data.find(firmware_marker(r))!=std::string::npos;}
        bool activate()override{if(fail_activate)return false;activated=true;return true;}
        void abort()override{aborted=true;}
    };
    CHECK(content_product_id(micro_480.id)==micro.id);
    CHECK(micro_480.width==micro.width&&micro_480.height==micro.height&&micro_480.layout==micro.layout);
    constexpr unsigned checked=1704067200;
    CHECK(firmware_check_due(checked,0)&&!firmware_check_due(checked-1,0));
    CHECK(!firmware_check_due(checked+firmware_check_interval-1,checked));
    CHECK(firmware_check_due(checked+firmware_check_interval,checked));
    for(const char* product:{"mini_800","micro_360","micro_480","plus_1280"}){
        FirmwareRelease release{product,"1.2.3",std::string(firmware_repository)+"firmware-1.2.3/device.bin","",2,0};
        const auto data="image"+firmware_marker(release)+"payload";release.bytes=data.size();release.checksum=sha256(data);
        JsonDocument doc;doc["schema"]=1;doc["format"]="planeslate-firmware-v1";doc["channel"]="stable";
        auto item=doc["products"].to<JsonArray>().add<JsonObject>();item["id"]=product;item["version"]=release.version;
        item["sequence"]=2;item["bytes"]=release.bytes;item["sha256"]=release.checksum;item["url"]=release.url;
        auto parse=[&](unsigned floor=1,std::size_t capacity=1024){std::string wire;serializeJson(doc,wire);FirmwareRelease out;return firmware_manifest(wire,product,floor,capacity,out);};
        CHECK(parse());CHECK(!parse(2));CHECK(!parse(1,1));
        item["url"]="https://evil.example/firmware.bin";CHECK(!parse());item["url"]=release.url;
        item["version"]="1..3";CHECK(!parse());item["version"]=release.version;
        item["bytes"]=-1;CHECK(!parse());item["bytes"]=release.bytes;
        item["sha256"]="bad";CHECK(!parse());item["sha256"]=release.checksum;
        item["id"]=std::string(product)==micro_480.id?micro.id:micro_480.id;
        CHECK(!parse());item["id"]=product;
        item["patch_notes"]["de"]="Radar verbessert.";
        CHECK(!parse());
        item["patch_notes"]["en"]="Improved radar.";
        CHECK(!parse()); // Bilingual offers use the exact product asset path.
        item["url"]=std::string(firmware_repository)+"firmware-1.2.3/"+product+"-firmware.bin";
        CHECK(parse());item.remove("patch_notes");item["url"]=release.url;
        if(std::string(product)=="mini_800"){
            auto parse_revision=[&](unsigned revision){std::string wire;serializeJson(doc,wire);FirmwareRelease out;return firmware_manifest(wire,product,1,1024,out,revision);};
            CHECK(!parse_revision(103));
            doc["channel"]="mini-p4-v1.3";
            item["chip_revision"]=103;
            CHECK(!parse_revision(103)); // Reject a stable-package URL even with v1.3 metadata.
            item["url"]=std::string(firmware_repository)+"mini-p4-v1.3-ota-1.2.3/mini_800-v1.3-firmware.bin";
            CHECK(parse_revision(103));CHECK(!parse_revision(302));CHECK(!parse());
            item["chip_revision"]=302;CHECK(!parse_revision(103));
        }
        Target target;{FirmwareUpdate update(target,release);CHECK(update.begin());
            for(char c:data)CHECK(update.write(&c,1));CHECK(update.finish());CHECK(target.activated);CHECK(!update.finish());}
        CHECK(!target.aborted);
        Target partial;{FirmwareUpdate update(partial,release);CHECK(update.begin());CHECK(update.write(data.data(),1));CHECK(!update.finish());CHECK(update.error()==FirmwareError::length);}
        CHECK(partial.aborted&&!partial.activated);
        Target corrupt;auto wrong=release;wrong.checksum=std::string(64,'0');
        {FirmwareUpdate update(corrupt,wrong);CHECK(update.begin());CHECK(update.write(data.data(),data.size()));CHECK(!update.finish());CHECK(update.error()==FirmwareError::stream_hash);}
        CHECK(corrupt.aborted&&!corrupt.activated);
        Target disk;disk.fail_verify=true;{FirmwareUpdate update(disk,release);CHECK(update.begin());CHECK(update.write(data.data(),data.size()));CHECK(!update.finish());CHECK(update.error()==FirmwareError::target_verify);}
        CHECK(!disk.activated&&disk.aborted);
        Target failure;failure.fail_write=true;{FirmwareUpdate update(failure,release);CHECK(update.begin());CHECK(!update.write(data.data(),data.size()));CHECK(!update.finish());CHECK(update.error()==FirmwareError::target_write);}
        CHECK(failure.aborted&&!failure.activated);
        Target overflow;{FirmwareUpdate update(overflow,release);CHECK(update.begin());CHECK(!update.write(data.data(),data.size()+1));CHECK(!update.finish());}
        CHECK(overflow.aborted&&!overflow.activated);
        Target wrong_product;auto mismatch=release;mismatch.product=release.product==micro_480.id?micro.id:micro_480.id;
        {FirmwareUpdate update(wrong_product,mismatch);CHECK(update.begin());CHECK(update.write(data.data(),data.size()));CHECK(!update.finish());}
        CHECK(!wrong_product.activated);
        CHECK(firmware_partition_fits_mapping(0x10000,0x780000,0x1000000));
        CHECK(firmware_partition_fits_mapping(0x790000,0x780000,0x1000000));
        CHECK(!firmware_partition_fits_mapping(0xc90000,0xc80000,0x1000000));
        CHECK(firmware_partition_fits_mapping(0xff0000,0x10000,0x1000000));
        CHECK(!firmware_partition_fits_mapping(0xff0000,0x10001,0x1000000));
        CHECK(!firmware_partition_fits_mapping(0x1000000,1,0x1000000));
        CHECK(!firmware_partition_fits_mapping(0,0,0x1000000));
        CHECK(!firmware_partition_fits_mapping(static_cast<std::size_t>(-1),2,0x1000000));
        Target cannot_begin;cannot_begin.fail_begin=true;FirmwareUpdate start_failure(cannot_begin,release);
        CHECK(!start_failure.begin()&&start_failure.error()==FirmwareError::target_begin);
        Target cannot_activate;cannot_activate.fail_activate=true;
        {FirmwareUpdate update(cannot_activate,release);CHECK(update.begin());CHECK(update.write(data.data(),data.size()));CHECK(!update.finish());CHECK(update.error()==FirmwareError::boot_selection);}
        CHECK(!cannot_activate.activated&&cannot_activate.aborted);
        Target check_only;{FirmwareUpdate update(check_only,release);CHECK(update.begin());CHECK(update.write(data.data(),data.size()));CHECK(update.verify());CHECK(!check_only.activated);CHECK(update.computed_checksum()==release.checksum);CHECK(update.verify()&&!check_only.activated);}
        CHECK(check_only.aborted&&!check_only.activated);
        for(const auto error:{FirmwareError::none,FirmwareError::state,FirmwareError::length,FirmwareError::target_begin,FirmwareError::target_write,FirmwareError::stream_hash,FirmwareError::sdk_end,FirmwareError::partition_read,FirmwareError::marker,FirmwareError::readback_hash,FirmwareError::boot_selection,FirmwareError::target_verify})CHECK(std::string(firmware_error_name(error)).size()>0);
    }
}
class MemoryReader final : public Reader {
    std::string data_;
    std::size_t offset_ = 0;
public:
    explicit MemoryReader(std::string data) : data_(std::move(data)) {}
    bool seek(std::size_t offset) override {if(offset>data_.size())return false;offset_=offset;return true;}
    int read(char* out, std::size_t capacity) override {
        auto count = std::min(capacity, data_.size() - offset_);
        std::memcpy(out, data_.data() + offset_, count); offset_ += count;
        return static_cast<int>(count);
    }
};
class MemoryFiles final : public Files {
public:
    std::map<std::string, std::string> files;
    int cut_write = -1, fail_write_after = -1;
    bool io_error = false, fail_remove = false, fail_list = false;
    std::string unreadable_path;
    unsigned writes = 0;
    Blob read(const std::string& path, std::size_t limit) override {
        if (io_error || (!unreadable_path.empty() && path == unreadable_path)) return {ReadStatus::error, {}};
        auto it = files.find(path);
        if (it == files.end()) return {};
        if (it->second.size() > limit) return {ReadStatus::error, {}};
        return {ReadStatus::ok, it->second};
    }
    std::unique_ptr<Reader> open(const std::string& path) override {
        auto value = read(path, 64 * 1024 * 1024);
        return value.status == ReadStatus::ok ? std::make_unique<MemoryReader>(value.data) : nullptr;
    }
    bool write_sync(const std::string& path, const std::string& data) override {
        ++writes;
        if (io_error || fail_write_after == 0) return false;
        if (fail_write_after > 0) --fail_write_after;
        if (cut_write >= 0) { files[path] = data.substr(0, cut_write); return false; }
        files[path] = data; return true;
    }
    bool remove(const std::string& path) override { if (fail_remove || io_error) return false; files.erase(path); return true; }
    bool list(std::vector<std::string>& out) override {
        if (io_error || fail_list) return false;
        out.clear(); for (const auto& item : files) out.push_back(item.first); return true;
    }
};
#include "planeslate/daily_highlights.hpp"
static void daily_highlights_cases(){
    MemoryFiles files;
    DailyHighlights highlights(files);
    const auto scope=daily_highlight_scope({47.4,8.5},Radius::normal,"Europe/Zurich");
    const std::time_t first=1794800000;
    auto observation=[](const char* address,const char* registration,const char* type,double distance,bool special=false,
                        const char* airline="",std::optional<double> altitude_ft={},bool heavy=false){
        Aircraft aircraft;
        aircraft.icao24=address;aircraft.registration=registration;aircraft.type_icao=type;aircraft.airline_icao=airline;
        aircraft.position=Position{47.4,8.5};aircraft.position_seen_seconds=0;
        aircraft.geometric_altitude_ft=altitude_ft;
        if(special||heavy){
            auto catalog=std::make_shared<CatalogIdentity>();
            if(special){catalog->special_categories={"special_livery"};catalog->special_name="Example";}
            if(heavy)catalog->wake_turbulence_category="H";
            aircraft.catalog=std::move(catalog);
        }
        return PositionedAircraft{std::move(aircraft),distance,0};
    };
    const std::vector<PositionedAircraft> familiar={observation("123456","HB-AAA","A320",6)};
    highlights.update(scope,"2026-11-13",first,0,&familiar);
    highlights.update(scope,"2026-11-14",first+86400,200000,&familiar);
    highlights.update(scope,"2026-11-15",first+172800,400000,&familiar);
    const auto now=first+259200;
    const std::vector<PositionedAircraft> inbound={
        observation("123456","HB-AAA","A320",6),
        observation("123457","HB-BBB","B744",8,true),
        observation("123458","HB-CCC","B752",9),
        observation("123459","HBAAA","A320",3)
    };
    const std::vector<PositionedAircraft> empty;
    highlights.update(scope,"2026-11-16",now,600000,&inbound);
    highlights.update(scope,"2026-11-16",now+180,780000,nullptr);
    CHECK(highlights.selection().empty());
    highlights.update(scope,"2026-11-16",now+181,781000,&empty);
    CHECK(highlights.selection().empty());
    highlights.update(scope,"2026-11-16",now+182,782000,&empty);
    auto rows=highlights.selection();
    CHECK(rows.size()==3);
    CHECK(rows[0].kind==HighlightKind::closest&&rows[0].distance_km==3);
    CHECK(rows[1].kind==HighlightKind::special&&rows[1].aircraft.registration=="HB-BBB");
    CHECK(rows[2].kind==HighlightKind::rare&&rows[2].aircraft.type_icao=="B752");
    const auto eligible=highlights.selection([](DailyHighlight& row,std::size_t){return row.aircraft.registration!="HB-BBB"&&row.distance_km!=3;});
    CHECK(eligible.size()==1&&eligible.front().aircraft.registration=="HB-CCC"&&eligible.front().kind==HighlightKind::closest);
    CHECK(highlights.selection([](DailyHighlight&,std::size_t){return false;}).empty());
    highlights.update(scope,"2026-11-16",now+310,910000,nullptr);
    DailyHighlights reloaded(files);
    reloaded.update(scope,"2026-11-16",now+311,0,nullptr);
    CHECK(reloaded.selection().size()==3);
    reloaded.update(scope,"2026-11-17",now+86400,200000,nullptr);
    CHECK(reloaded.selection().empty());

    MemoryFiles varied_files;
    DailyHighlights varied(varied_files);
    const std::vector<PositionedAircraft> history={
        observation("123456","HB-AAA","A320",6,false,"SWR"),
        observation("123457","HB-BBB","A21N",8,false,"BAW"),
        observation("123458","HB-CCC","B744",9,false,"DLH"),
        observation("123459","HB-DDD","B752",9,false,"AFR")
    };
    varied.update(scope,"2026-11-13",first,0,&history);
    varied.update(scope,"2026-11-14",first+86400,200000,&history);
    varied.update(scope,"2026-11-15",first+172800,400000,&history);
    const std::vector<PositionedAircraft> flights={
        observation("123456","HB-AAA","A320",2,false,"SWR"),
        observation("123457","HB-BBB","A21N",5,false,"BAW",1600),
        observation("123458","HB-CCC","B744",20,false,"DLH",16000,true),
        observation("123459","HB-DDD","B752",4,false,"KLM"),
        observation("123460","HB-EEE","A320",3,false,"SWR")
    };
    varied.update(scope,"2026-11-16",now,600000,&flights,0,200.);
    varied.update(scope,"2026-11-16",now+181,781000,&empty);
    varied.update(scope,"2026-11-16",now+182,782000,&empty);
    rows=varied.selection();
    CHECK(rows.size()==3&&rows[0].kind==HighlightKind::closest&&rows[1].kind==HighlightKind::low&&rows[2].kind==HighlightKind::heavy);
    const auto unusual=varied.selection([](DailyHighlight& row,std::size_t){return !row.heavy;});
    CHECK(unusual.size()==3&&unusual[2].kind==HighlightKind::unusual_operator&&unusual[2].aircraft.airline_icao=="KLM");
    varied.update(scope,"2026-11-16",now+310,910000,nullptr);
    DailyHighlights varied_reloaded(varied_files);
    varied_reloaded.update(scope,"2026-11-16",now+311,0,nullptr);
    rows=varied_reloaded.selection();
    CHECK(rows.size()==3&&rows[1].kind==HighlightKind::low&&rows[2].kind==HighlightKind::heavy);
}
#include "extra_screen_service_cases.hpp"
#include "catalog_verification_cases.hpp"
#include "today_scratch_memory_cases.hpp"
#include "today_rank_snapshot_cases.hpp"
class FakeHttp final : public HttpTransport {
public:
    std::function<void()> during_get;
    HttpReply next{200, R"({"ac":[],"msg":"No error"})", {}, 0};
    std::vector<std::string> urls;
    HttpReply get(const std::string& url, std::size_t limit) override {
        CHECK(limit == provider_body_limit); urls.push_back(url); if (during_get) during_get(); return next;
    }
};
const std::string aircraft_json = R"({"ac":[{"hex":"4B1234","flight":" SWR2806 ","r":"HB-XYZ","t":"A20N","lat":47.46,"lon":8.55,"alt_baro":12499.6,"gs":320.5,"track":98,"baro_rate":512,"seen":0.4}],"msg":"No error"})";
void custom_interests_cases(){
    Settings settings;CHECK(!settings.interest.custom_interests);
    settings.interest.weights={100,0,0,0,0,0,0,0};
    Aircraft a;a.icao24="abcdef";a.type_icao="A320";PositionedAircraft aircraft{a,5,0};ObservationStatistics observations;
    const auto standard=aircraft_interest(aircraft,observations,InterestConfig{},0).total;
    CHECK(aircraft_interest(aircraft,observations,settings.interest,0).total==standard);
    settings.interest.custom_interests=true;
    CHECK(aircraft_interest(aircraft,observations,settings.interest,0).total!=standard);
    std::string wire;CHECK(encode_settings(settings,wire));Settings restored;
    CHECK(decode_settings(wire,restored)&&restored.interest.custom_interests&&restored.interest.weights==settings.interest.weights);
    JsonDocument old;CHECK(!deserializeJson(old,wire));old.remove("custom_interests");serializeJson(old,wire=std::string{});
    CHECK(decode_settings(wire,restored)&&restored.interest.custom_interests); // Preserve older customized weights.
    settings.interest.custom_interests=false;CHECK(encode_settings(settings,wire));
    CHECK(decode_settings(wire,restored)&&!restored.interest.custom_interests&&restored.interest.weights==settings.interest.weights);
    CHECK(!deserializeJson(old,wire));old["custom_interests"]="yes";serializeJson(old,wire=std::string{});
    CHECK(!decode_settings(wire,restored));
}
void tracking_history_cases(){
    auto storage=std::make_unique<TrackingTrail>();TrackingHistory history(storage.get());
    history.select(1,"abcdef");
    Aircraft a;a.icao24="abcdef";a.position=Position{47,8};a.position_seen_seconds=0;
    auto observe=[&](Millis at,double latitude){a.position->latitude=latitude;a.position_age_reference=at;return history.observe(a,at);};
    CHECK(observe(10000,47));CHECK(!observe(10000,47.001));
    CHECK(observe(40000,47.001));
    history.expire(340000);CHECK(storage->count==2); // Not tied to radar's five minutes.
    CHECK(observe(350000,47.002));CHECK(storage->point(2).starts_segment());
    history.expire(3610000);CHECK(storage->count==2&&storage->point(0).at==40000);
    a.position_seen_seconds=301;CHECK(!observe(3611000,47.003));a.position_seen_seconds=0;
    a.icao24="000001";CHECK(!observe(3612000,47.003));a.icao24="abcdef";
    history.select(2,"abcdef");CHECK(storage->count==0); // Same aircraft, new session.
    CHECK(observe(10000,47));CHECK(!observe(20000,70));CHECK(observe(30000,47.001));
    CHECK(storage->point(1).starts_segment());
    history.select(3,"abcdef");
    // Rejected jumps create real segment boundaries, defeating bucket merging.
    // More than 255 retained points exercise both 16-bit indices and capacity.
    CHECK(observe(10000,47));
    for(unsigned i=1;i<=400;++i){CHECK(!observe(10000+i*5000,70));CHECK(observe(10001+i*5000,47+i*.0001));}
    CHECK(storage->count==300&&storage->first>0&&storage->point(299).at==2010001);
    history.expire(5610001);CHECK(storage->count==0);
    CHECK(observe(5620000,47));history.expire(50);CHECK(storage->count==0); // New clock epoch.
    CHECK(observe(10000,47));
    unsigned allocations=0;TrackingTrailSnapshots snapshots([&]{++allocations;return std::make_shared<TrackingTrail>();});
    auto first=snapshots.publish(history);CHECK(first&&first->count==1);
    CHECK(observe(40000,47.001));auto second=snapshots.publish(history);CHECK(second&&second!=first&&first->count==1);
    CHECK(observe(70000,47.002));CHECK(snapshots.publish(history)==second&&second->count==2&&allocations==2);
    history.select(4,"123456");CHECK(!snapshots.publish(history)); // Never publish old identity in a new session.
    first.reset();auto reset=snapshots.publish(history);CHECK(reset&&reset->key==0x123456+1&&reset->count==0);
    history.select(5,{});CHECK(storage->key==0&&storage->count==0);
    TrackingHistory absent(nullptr);absent.select(1,"abcdef");CHECK(!absent.observe(a,10000));absent.expire(10000);
    TrackingTrailSnapshots no_buffers({});CHECK(!no_buffers.available()&&!no_buffers.publish(absent));
    CHECK(sizeof(TrackingTrail)*3<=22*1024&&sizeof(TrailStorage)<=280*1024);
}
void aircraft_trail_cases(){
    auto memory=std::make_unique<TrailStorage>();AircraftTrails trails(memory.get());
    CHECK(sizeof(TrailPoint)==24&&sizeof(TrailStorage)<=280*1024);
    auto sample=[](Millis at,double lat=0,double lon=0){Aircraft a;a.icao24="abcdef";a.position=Position{lat,lon};a.observed_at=at;a.position_age_reference=at;a.position_seen_seconds=0;a.barometric_altitude_ft=10000;a.on_ground=false;return a;};
    auto a=sample(10000);CHECK(trails.observe(a,10000));
    CHECK(trails.aircraft_count()==1&&trails.point_count()==1&&trails.find("ABCDEF")->point(0).starts_segment());
    a=sample(11000,0.00001);CHECK(trails.observe(a,11000));CHECK(trails.find(a.icao24)->count==2);
    a=sample(12000,0.00002);CHECK(trails.observe(a,12000));CHECK(trails.find(a.icao24)->count==2);
    CHECK(trails.find(a.icao24)->point(0).at==10000&&trails.find(a.icao24)->point(1).at==12000);
    // Same coordinates from a later provider response do not rejuvenate a point.
    a.position_age_reference=13000;CHECK(!trails.observe(a,13000));CHECK(trails.find(a.icao24)->point(1).at==12000);
    a=sample(14000,0.00003);a.position_seen_seconds=3;
    CHECK(!trails.observe(a,14000));CHECK(trails.find(a.icao24)->point(1).at==12000);
    a=sample(30000,0.001);a.barometric_altitude_ft.reset();a.on_ground.reset();CHECK(trails.observe(a,30000));
    auto point=trails.find(a.icao24)->point(2);CHECK(!(point.flags&trail_height_known)&&!(point.flags&trail_ground_known));
    a=sample(60000,0.002);a.on_ground=true;a.barometric_altitude_ft=0;CHECK(trails.observe(a,60000));
    point=trails.find(a.icao24)->point(3);CHECK((point.flags&trail_on_ground)&&(point.flags&trail_ground_known)&&(point.flags&trail_height_known)&&point.barometric_ft==0);
    a=sample(90000,60,0);CHECK(!trails.observe(a,90000)); // Implausible jump is rejected.
    a=sample(100000,0.003);CHECK(trails.observe(a,100000));CHECK(trails.find(a.icao24)->point(4).starts_segment());
    a=sample(230001,10,0);CHECK(trails.observe(a,230001));CHECK(trails.find(a.icao24)->point(5).starts_segment());
    trails.expire(310000);CHECK(trails.find(a.icao24)->point(0).at==12000);
    trails.expire(530001);CHECK(!trails.find(a.icao24)&&trails.point_count()==0);
    // Age is position-specific; unknown, negative, pre-boot or future times are rejected.
    a=sample(600000);a.position_seen_seconds=30;CHECK(trails.observe(a,600000));CHECK(trails.find(a.icao24)->point(0).at==570000);
    for(int kind=0;kind<7;++kind){
        a=sample(610000,0.1);
        if(kind==0)a.position_seen_seconds.reset();if(kind==1)a.position_seen_seconds=-1;
        if(kind==2)a.position_seen_seconds=300;if(kind==3)a.position_seen_seconds=std::numeric_limits<float>::quiet_NaN();
        if(kind==4)a.position_age_reference.reset();if(kind==5)a.position_age_reference=620000;if(kind==6)a.position=Position{91,0};
        CHECK(!trails.observe(a,610000));
    }
    trails.clear();a=sample(0);a.position_seen_seconds=1;CHECK(!trails.observe(a,0));
    a=sample(1000);CHECK(trails.observe(a,1000));trails.expire(10);CHECK(trails.aircraft_count()==0);
    // Faster observations still cover five minutes; storage does not grow.
    trails.clear();
    for(unsigned i=0;i<=600;++i){a=sample(i*1000,i*0.00001);CHECK(trails.observe(a,i*1000));CHECK(trails.find(a.icao24)->count<=12);}
    auto track=trails.find(a.icao24);CHECK(track->point(0).at>=300000&&track->point(0).at<=330000&&track->point(track->count-1).at==600000);
    // Dense traffic has a fixed ceiling and deterministic eviction. ICAO 000000 is valid.
    trails.clear();
    for(unsigned id=0;id<=max_aircraft;++id){char text[7];std::snprintf(text,sizeof(text),"%06x",id);a=sample(1000);a.icao24=text;CHECK(trails.observe(a,1000));CHECK(trails.aircraft_count()<=max_aircraft);}
    CHECK(trails.aircraft_count()==max_aircraft&&!trails.find("000000")&&trails.find("000100"));
    AircraftTrails disabled(nullptr);CHECK(!disabled.available()&&!disabled.observe(a,1000));disabled.expire(400000);disabled.clear();CHECK(!disabled.find(a.icao24)&&disabled.point_count()==0);
    // Parse actual position age and barometric evidence without altering display fallback.
    auto parsed=parse_adsb_response(R"({"ac":[{"hex":"abcdef","lat":0,"lon":0,"seen":0,"seen_pos":45,"alt_geom":12000},{"hex":"000001","seen_pos":-1,"alt_baro":"ground"},{"hex":"000002","alt_baro":2500.7,"seen_pos":false}]})",reference::mappings);
    CHECK(parsed.ok&&parsed.aircraft[0].altitude_ft==12000&&!parsed.aircraft[0].barometric_altitude_ft&&parsed.aircraft[0].position_seen_seconds==45);
    CHECK(parsed.aircraft[1].on_ground==true&&!parsed.aircraft[1].position_seen_seconds);
    CHECK(parsed.aircraft[2].barometric_altitude_ft==2501&&!parsed.aircraft[2].position_seen_seconds);
    trails.clear();a=sample(10000);CHECK(trails.observe(a,10000));a=sample(40000,0.2);CHECK(trails.observe(a,40000)); // Fast airborne traffic.
    trails.clear();a=sample(10000);a.on_ground=true;CHECK(trails.observe(a,10000));a=sample(40000,0.2);a.on_ground=true;CHECK(!trails.observe(a,40000));
}
void aircraft_trail_integration_cases(){
    auto pool=std::make_unique<TrailStorage>();AircraftTrails trails(pool.get());
    MemoryFiles daily,library;FakeHttp http;AdsbLolProvider provider(http,reference::mappings);
    JsonDocument body;CHECK(!deserializeJson(body,aircraft_json));body["ac"][0]["seen_pos"]=0;
    auto encode=[&]{std::string text;serializeJson(body,text);http.next.body=text;};encode();
    LiveData live(provider,daily,library,nullptr,{},max_aircraft,&trails);
    LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=true;
    live.tick(input,10000,[]{return true;});CHECK(trails.point_count()==1&&http.urls.size()==1&&daily.writes==0&&library.writes==0);
    body["ac"][0]["lat"]=47.461;encode();live.tick(input,40000,[]{return true;});CHECK(trails.point_count()==2&&http.urls.size()==2);
    input.radius=Radius::far;live.tick(input,41000,[]{return true;});CHECK(trails.point_count()==2); // Radius does not reset history.
    struct NoRoute:HttpTransport{HttpReply get(const std::string&,std::size_t limit)override{CHECK(limit==16384);return {404,{}, {},0};}} no_route;
    auto tracked=std::make_unique<TrackingTrail>();TrackingHistory session_history(tracked.get());
    AdsbDbRoutes routes(no_route);TrackingService tracking(provider,routes,library,reference::mappings,{},max_aircraft,&trails,&session_history);
    TrackingRequest request;request.session=1;request.aircraft=live.snapshot().traffic.population.front().aircraft;
    body["ac"][0]["lat"]=47.462;encode();tracking.tick(request,true,true,false,false,Layout::compact,70000,[]{return true;});
    CHECK(trails.find("4b1234")&&trails.find("4b1234")->count==3); // Same store, no session reset.
    CHECK(tracked->key==0x4b1234+1&&tracked->count==1);
    input.location=Position{47.5,8.55};live.tick(input,80000,[]{return true;});CHECK(trails.point_count()==1);
    auto calls=http.urls.size();input.online=false;live.tick(input,380001,[]{return true;});
    CHECK(trails.point_count()==0&&http.urls.size()==calls&&daily.writes==0&&library.writes==0);
    tracking.tick(request,false,true,false,false,Layout::compact,380001,[]{return true;});
    CHECK(tracked->count==1&&http.urls.size()==calls); // Offline retains the session history.
    request.session=2;request.aircraft.reset();tracking.tick(request,false,true,false,false,Layout::compact,380002,[]{return true;});
    CHECK(tracked->key==0&&tracked->count==0); // Stopping tracking releases its identity.
    // A real provider failover cannot insert an older cached position or
    // replace message age with position age. Network time is not fresh data.
    struct TwoSources:HttpTransport {
        HttpReply lol,fi;
        HttpReply get(const std::string& url,std::size_t)override{return url.find("opendata.adsb.fi")!=std::string::npos?fi:lol;}
    } sources;
    Millis clock=10000;AdsbLolProvider fallback(sources,reference::mappings,[&]{return clock;},true);
    auto response=[&](double latitude,unsigned age){body["ac"][0]["lat"]=latitude;body["ac"][0]["seen_pos"]=age;std::string text;serializeJson(body,text);return HttpReply{200,text,{},0};};
    trails.clear();sources.lol=response(47.46,0);
    auto observation=fallback.by_hex("4b1234");CHECK(observation.ok&&!observation.aircraft[0].observed_at&&observation.aircraft[0].position_age_reference==10000);
    CHECK(trails.observe(observation.aircraft[0],clock));
    clock=40000;sources.lol={503,{},"unavailable",0};sources.fi=response(47.461,35);
    observation=fallback.by_hex("4b1234");CHECK(observation.ok&&std::string(fallback.active_provider())=="adsb_fi");
    // The fresh message may contribute metrics, but its older cached position
    // must not add or rejuvenate a geographic trail point.
    CHECK(trails.observe(observation.aircraft[0],clock)&&trails.point_count()==1);
    CHECK(trails.find("4b1234")->point(0).at==10000);
    clock=70000;sources.fi=response(47.461,0);observation=fallback.by_hex("4b1234");
    CHECK(observation.ok&&trails.observe(observation.aircraft[0],clock)&&trails.point_count()==2);
    clock=340000;sources.lol=response(47.462,0);observation=fallback.by_hex("4b1234");
    CHECK(observation.ok&&std::string(fallback.active_provider())=="adsb_lol"&&trails.observe(observation.aircraft[0],clock));
    CHECK(trails.find("4b1234")->point(trails.find("4b1234")->count-1).starts_segment());
}
void buffered_traffic_cases(){
    FakeHttp http;AdsbLolProvider provider(http,reference::mappings);
    auto pool=std::make_unique<TrailStorage>();AircraftTrails trails(pool.get());
    JsonDocument body;CHECK(!deserializeJson(body,aircraft_json));body["ac"].remove(1);
    body["ac"][0]["seen_pos"]=0;body["ac"][0]["lon"]=8.55;
    auto response=[&](double latitude){body["ac"][0]["lat"]=latitude;std::string wire;serializeJson(body,wire);http.next={200,wire,{},0};};
    // Around 30 km from home: outside the 25 km view but inside its query margin.
    MemoryFiles daily,library;LiveData live(provider,daily,library,nullptr,{},max_aircraft,&trails);
    LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=true;
    response(47.73);live.tick(input,10000,[]{return true;});
    CHECK(http.urls.back()=="https://api.adsb.lol/v2/point/47.460000/8.550000/21");
    CHECK(trails.point_count()==1&&live.snapshot().traffic.population.empty());
    live.tick(input,39999,[]{return true;});CHECK(http.urls.size()==1);
    response(47.71);live.tick(input,40000,[]{return true;});
    CHECK(trails.point_count()==2&&live.snapshot().traffic.population.empty());
    response(47.68);live.tick(input,70000,[]{return true;});
    CHECK(trails.point_count()==3&&live.snapshot().traffic.population.size()==1);
    CHECK(http.urls.size()==3&&daily.writes==0&&library.writes==0);
    // A location edit during HTTPS cannot leak the old area's observations.
    bool current=true;http.during_get=[&]{current=false;};response(47.67);
    live.tick(input,100000,[&]{return current;});CHECK(trails.point_count()==3);
    http.during_get={};current=true;
    // Panned radar uses the same margin without adding observations to TODAY.
    input.map_center=Position{47.5,8.55};response(47.72);
    live.tick(input,110000,[]{return true;});input.radar_visible=true;
    live.tick(input,111000,[]{return true;});
    CHECK(http.urls.back()=="https://api.adsb.lol/v2/point/47.500000/8.550000/21");
    CHECK(daily.writes==0);
    // Oversized replies preserve the last data and reduce only the next
    // scheduled query. No immediate second request or larger heap limit.
    FakeHttp dense;AdsbLolProvider dense_provider(dense,reference::mappings);LocalTraffic traffic(dense_provider,true);
    dense.next={200,aircraft_json,{},0};CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,1000));
    JsonDocument many;for(unsigned i=0;i<=max_aircraft;++i)many["ac"].add<JsonObject>()["hex"]="abcdef";
    std::string wire;serializeJson(many,wire);dense.next={200,wire,{},0};
    CHECK(!traffic.poll({47.46,8.55},Radius::normal,false,false,31000));
    CHECK(dense.urls.size()==2&&traffic.state().population.size()==1);
    CHECK(!traffic.poll({47.46,8.55},Radius::normal,false,false,60999)&&dense.urls.size()==2);
    dense.next={200,aircraft_json,{},0};CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,61000));
    CHECK(dense.urls.back().find("/14")==dense.urls.back().size()-3);
    CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,331000));
    CHECK(dense.urls.back().find("/21")==dense.urls.back().size()-3);
    // Both providers receive the expanded radius through their own endpoints.
    struct FallbackHttp:HttpTransport{std::vector<std::string> urls;HttpReply get(const std::string& u,std::size_t)override{urls.push_back(u);return u.find("opendata.adsb.fi")!=std::string::npos?HttpReply{200,aircraft_json,{},0}:HttpReply{503,{},"offline",0};}} alternate;
    AdsbLolProvider fallback(alternate,reference::mappings,{},true);LocalTraffic fi(fallback,true);
    CHECK(fi.poll({47.46,8.55},Radius::normal,false,false,10000));
    CHECK(alternate.urls.size()==2&&alternate.urls.back()=="https://opendata.adsb.fi/api/v3/lat/47.460000/lon/8.550000/dist/21");
}
void trail_snapshot_settings_cases(){
    auto memory=std::make_unique<TrailStorage>();AircraftTrails trails(memory.get());unsigned allocations=0;
    TrailSnapshots snapshots([&]{++allocations;return std::make_shared<TrailStorage>();});
    Aircraft aircraft;aircraft.icao24="abcdef";aircraft.position=Position{0,0};aircraft.position_age_reference=10000;aircraft.position_seen_seconds=0;
    CHECK(trails.observe(aircraft,10000));auto first=snapshots.publish(trails);
    CHECK(first&&first->aircraft[0].count==1&&allocations==2);
    aircraft.position=Position{0.001,0};aircraft.position_age_reference=40000;CHECK(trails.observe(aircraft,40000));
    auto second=snapshots.publish(trails);CHECK(second&&second!=first&&first->aircraft[0].count==1&&second->aircraft[0].count==2);
    aircraft.position=Position{0.002,0};aircraft.position_age_reference=70000;CHECK(trails.observe(aircraft,70000));
    CHECK(snapshots.publish(trails)==second&&allocations==2); // Two pinned readers never allocate a third buffer.
    first.reset();auto third=snapshots.publish(trails);CHECK(third!=second&&third->aircraft[0].count==3&&second->aircraft[0].count==2&&allocations==2);
    CHECK(snapshots.publish(trails)==third);second.reset();trails.clear();auto cleared=snapshots.publish(trails);CHECK(cleared&&cleared->aircraft[0].count==0);
    trails.clear();CHECK(!snapshots.publish(trails)); // A location/clock reset cannot republish an old pinned frame.
    third.reset();CHECK(snapshots.publish(trails));
    TrailSnapshots disabled([]{return std::shared_ptr<TrailStorage>{};});CHECK(!disabled.available()&&!disabled.publish(trails));
    unsigned attempt=0;std::weak_ptr<TrailStorage> allocated;
    TrailSnapshots partial([&]{if(++attempt==2)return std::shared_ptr<TrailStorage>{};auto p=std::make_shared<TrailStorage>();allocated=p;return p;});CHECK(!partial.available()&&allocated.expired());
    Settings settings,restored;std::string wire;CHECK(settings.show_aircraft_trails&&settings.altitude_trail_colors);
    settings.show_aircraft_trails=false;settings.altitude_trail_colors=false;
    CHECK(encode_settings(settings,wire)&&decode_settings(wire,restored)&&!restored.show_aircraft_trails&&!restored.altitude_trail_colors);
    JsonDocument doc;CHECK(!deserializeJson(doc,wire));doc.remove("show_aircraft_trails");doc.remove("altitude_trail_colors");wire.clear();serializeJson(doc,wire);
    CHECK(decode_settings(wire,restored)&&restored.show_aircraft_trails&&restored.altitude_trail_colors);
    for(const char* key:{"show_aircraft_trails","altitude_trail_colors"}){doc[key]="false";wire.clear();serializeJson(doc,wire);CHECK(!decode_settings(wire,restored));doc.remove(key);}
}
void provider_fallback_cases(){
    struct Providers:HttpTransport {
        HttpReply lol{503,{},"unavailable",0},fi{200,aircraft_json,{},0};
        std::vector<std::string> urls;
        HttpReply get(const std::string& url,std::size_t limit)override{
            CHECK(limit==provider_body_limit);urls.push_back(url);
            return url.find("opendata.adsb.fi")!=std::string::npos?fi:lol;
        }
    } http;
    Millis now=0;AdsbLolProvider provider(http,reference::mappings,[&]{return now;},true);
    auto result=provider.local({47.46,8.55},Radius::normal);
    CHECK(result.ok&&result.aircraft.size()==1&&std::string(provider.active_provider())=="adsb_fi");
    CHECK(http.urls.size()==2&&http.urls.back()=="https://opendata.adsb.fi/api/v3/lat/47.460000/lon/8.550000/dist/14");
    CHECK(!provider.by_hex("4b1234").ok&&provider.cancelled()&&http.urls.size()==2);
    now=1100;CHECK(provider.by_hex("4b1234").ok&&http.urls.back()=="https://opendata.adsb.fi/api/v2/hex/4b1234");
    now=2200;CHECK(provider.by_callsign("SWR2806").ok&&http.urls.back()=="https://opendata.adsb.fi/api/v2/callsign/SWR2806");
    now=300000;http.lol={200,R"({"ac":[]})",{},0};auto count=http.urls.size();
    CHECK(provider.by_hex("4b1234").ok&&http.urls.size()==count+1&&std::string(provider.active_provider())=="adsb_lol");
    // An empty sky is not an outage. Neither is a maintenance cancellation.
    http.lol.cancelled=true;count=http.urls.size();now+=30000;
    CHECK(!provider.by_hex("4b1234").ok&&provider.cancelled()&&http.urls.size()==count+1);
    http.lol={429,{}, {},900};http.fi={429,{}, {},120};now+=30000;
    CHECK(!provider.by_hex("4b1234").ok&&!provider.cancelled()&&provider.retry_after_seconds()==120);
    count=http.urls.size();now+=119999;
    CHECK(!provider.by_hex("4b1234").ok&&provider.cancelled()&&http.urls.size()==count);
    ++now;http.fi={200,aircraft_json,{},0};
    CHECK(provider.by_hex("4b1234").ok&&http.urls.size()==count+1);
    // The primary Retry-After is independent of a healthy fallback.
    now=1259999;count=http.urls.size();CHECK(provider.by_hex("4b1234").ok&&http.urls.size()==count+1&&std::string(provider.active_provider())=="adsb_fi");
    now=1260000;http.lol={200,R"({"ac":[]})",{},0};count=http.urls.size();
    CHECK(provider.by_hex("4b1234").ok&&http.urls.size()==count+1&&std::string(provider.active_provider())=="adsb_lol");
    count=http.urls.size();CHECK(!provider.by_callsign("bad/path").ok&&!provider.by_point({91,0},20).ok&&http.urls.size()==count);
    // Invalid and oversized success bodies also trigger failover; retain stale
    // traffic if both services fail instead of replacing it with an empty sky.
    now+=30000;http.lol={200,"broken",{},0};http.fi={200,aircraft_json,{},0};
    LocalTraffic traffic(provider);CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,now));
    const auto good=traffic.state().last_success;
    now+=30000;http.fi={503,{},"unavailable",0};
    CHECK(!traffic.poll({47.46,8.55},Radius::normal,false,false,now));
    CHECK(traffic.state().last_success==good&&traffic.state().population.size()==1&&!traffic.state().last_attempt_ok);
    now+=300000;http.lol={200,std::string(provider_body_limit+1,'x'),{},0};http.fi={200,aircraft_json,{},0};
    CHECK(provider.by_hex("4b1234").ok&&std::string(provider.active_provider())=="adsb_fi");
    now+=300000;http.lol={503,{},"unavailable",0};http.fi={};http.fi.cancelled=true;
    CHECK(!provider.by_hex("4b1234").ok&&provider.cancelled());
    Providers paced;Millis tick=0;unsigned waits=0;
    AdsbLolProvider aliases(paced,reference::mappings,[&]{return tick;},true,[&](Millis ms){CHECK(ms<=1100);tick+=ms;++waits;});
    CHECK(aliases.by_callsign("SWR12").ok&&aliases.by_callsign("LX12").ok&&aliases.by_hex("4b1234").ok);
    CHECK(waits==2&&tick==2200&&paced.urls.size()==4);
    paced.fi={429,{}, {},120};tick+=1100;CHECK(!aliases.by_hex("4b1234").ok);
    auto requests=paced.urls.size();CHECK(!aliases.by_hex("4b1234").ok&&aliases.cancelled()&&paced.urls.size()==requests&&waits==2);
    Providers retry;retry.lol={503,{},"maintenance",600};Millis clock=0;
    AdsbLolProvider maintenance(retry,reference::mappings,[&]{return clock;},true);
    CHECK(maintenance.by_hex("4b1234").ok);
    clock=300000;retry.lol={200,R"({"ac":[]})",{},0};
    CHECK(maintenance.by_hex("4b1234").ok&&std::string(maintenance.active_provider())=="adsb_fi");
    clock=600000;CHECK(maintenance.by_hex("4b1234").ok&&std::string(maintenance.active_provider())=="adsb_lol");
}
void provider_cases(const std::string& fixture) {
    Aircraft regional;regional.airline_icao="RPA";regional.registration=" n101hq ";
    CHECK(livery_airline(regional)=="AAL"&&std::string(regional_livery_brand(regional)->name)=="American Eagle");
    regional.registration="N202JQ";CHECK(livery_airline(regional)=="DAL");
    regional.registration="N721YX";CHECK(livery_airline(regional)=="UAL");
    regional.registration="N640RW";CHECK(livery_airline(regional)=="RPA"&&std::string(regional_livery_brand(regional)->name)=="Republic Airways");
    regional.airline_icao="SWR";regional.registration="HB-AZT";
    CHECK(livery_airline(regional)=="OAW"&&std::string(regional_livery_brand(regional)->name)=="Helvetic Airways");
    regional.registration="HB-AZF";CHECK(livery_airline(regional)=="OAW");
    regional.registration="HB-JDB";CHECK(livery_airline(regional)=="SWR");
    regional.registration="N403TD";
    CHECK(regional_livery_brand(regional)&&std::string(regional_livery_brand(regional)->name)=="HeliNY"&&livery_airline(regional).empty());
    regional.registration="N217MH";
    CHECK(regional_livery_brand(regional)&&std::string(regional_livery_brand(regional)->name)=="Private Owner"&&livery_airline(regional).empty());
    regional.registration="PR-GJR";
    CHECK(regional_livery_brand(regional)&&std::string(regional_livery_brand(regional)->name)=="Aero Rio Táxi Aéreo"&&livery_airline(regional).empty());
    regional.registration="N347MT";
    CHECK(regional_livery_brand(regional)&&std::string(regional_livery_brand(regional)->name)=="Northwell-Yale New Haven SkyHealth");
    regional.registration="N34HF";
    CHECK(regional_livery_brand(regional)&&std::string(regional_livery_brand(regional)->name)=="HeliFlite");
    regional.airline_icao="RPA";
    regional.registration="N000XX";CHECK(!regional_livery_brand(regional)&&livery_airline(regional)=="RPA");
    regional.registration="N101HQ";regional.airline_icao="SWR";CHECK(!regional_livery_brand(regional)&&livery_airline(regional)=="SWR");
    regional.airline_icao="ENY";CHECK(livery_airline(regional)=="AAL"&&regional.airline_icao=="ENY");
    for(const auto& callsign:{"HB-CAT","HBCAT","hbcat","HBC123","HB-C123","SWR123"}){
        JsonDocument doc;auto row=doc["ac"].add<JsonObject>();row["hex"]="4b1234";row["flight"]=callsign;
        row["r"]=std::string(callsign).find("123")!=std::string::npos?callsign:"HB-CAT";
        if(std::string(callsign)=="HBC123")row["r"]="HB-C123";
        std::string body;serializeJson(doc,body);auto result=parse_adsb_response(body,reference::mappings);
        CHECK(result.ok&&result.aircraft.size()==1&&result.aircraft[0].airline_icao.empty());
    }
    auto private_no_registration=parse_adsb_response(R"({"ac":[{"hex":"4b1234","flight":"HBCAT"}]})",reference::mappings);
    CHECK(private_no_registration.ok&&private_no_registration.aircraft[0].airline_icao.empty());
    auto airline_flight=parse_adsb_response(R"({"ac":[{"hex":"4b1234","flight":"HBC123","r":"HH-ABC"},{"hex":"abcdef","flight":"SWR12AB","r":"HB-JDB"}]})",reference::mappings);
    const AirlineMapping evidence_airlines[]={{"SWR","LX","Swiss","Swiss"}};
    const MappingView evidence_mappings{evidence_airlines,1,nullptr,0};
    auto evidence=parse_adsb_response(R"({"ac":[{"hex":"4b1234","flight":"ZZZ123","r":"HB-ABC","airline_iata":"Z9","registration_country":"Switzerland"},{"hex":"abcdef","flight":"LX12","r":"HB-ABD","airline_iata":"LX"}]})",evidence_mappings);
    CHECK(evidence.ok&&evidence.aircraft[0].airline_icao.empty()&&evidence.aircraft[0].airline_icao_hint=="ZZZ");
    CHECK(evidence.aircraft[0].airline_iata=="Z9"&&evidence.aircraft[0].registration_country=="Switzerland");
    CHECK(evidence.aircraft[1].airline_icao=="SWR");
    auto registration_hint=parse_adsb_response(R"({"ac":[{"hex":"4b1234","flight":"ZZZ123","r":"ZZ-Z123"}]})",evidence_mappings);
    CHECK(registration_hint.ok&&registration_hint.aircraft[0].airline_icao_hint.empty());
    CHECK(airline_flight.ok&&airline_flight.aircraft[0].airline_icao=="HBC"&&airline_flight.aircraft[1].airline_icao=="SWR");
    auto parsed = parse_adsb_response(aircraft_json, reference::mappings);
    if (!parsed.ok) std::cerr << parsed.error << '\n';
    CHECK(parsed.ok && parsed.aircraft.size() == 1);
    const auto& a = parsed.aircraft[0];
    CHECK(a.icao24 == "4b1234" && a.callsign == "SWR2806" && a.airline_icao == "SWR");
    CHECK(a.type_icao == "A20N" && a.altitude_ft == 12500 && a.speed_kt == 320.5 && a.on_ground == false);
    CHECK(a.heading_degrees == 98 && a.vertical_rate_fpm == 512 && a.seen_seconds && std::abs(*a.seen_seconds - 0.4) < 1e-6);
    CHECK(a.origin.empty() && a.destination.empty());
    auto ground = parse_adsb_response(R"({"ac":[{"hex":"abcdef","alt_baro":"ground","alt_geom":200,"gs":true,"lat":91,"lon":8}]})", reference::mappings);
    CHECK(ground.ok && ground.aircraft[0].on_ground == true && !ground.aircraft[0].altitude_ft && !ground.aircraft[0].speed_kt && !ground.aircraft[0].position);
    auto sparse = parse_adsb_response(R"({"ac":[{"hex":"abcdef","alt_baro":null,"alt_geom":"1000","category":"C2","track":400,"baro_rate":null,"geom_rate":-320}]})", reference::mappings);
    for(const char* code:{"0000","0075","1200","7777"}){
        auto parsed=parse_adsb_response(std::string("{\"ac\":[{\"hex\":\"abcdef\",\"squawk\":\"")+code+"\"}]}",reference::mappings);
        CHECK(parsed.ok&&parsed.aircraft.size()==1&&parsed.aircraft[0].squawk);
        CHECK(*parsed.aircraft[0].squawk==std::stoul(code));
    }
    for(const char* value:{"\"8888\"","\"12A0\"","\"123\"","\"01234\"","1200","true","null"}){
        auto parsed=parse_adsb_response(std::string("{\"ac\":[{\"hex\":\"abcdef\",\"squawk\":")+value+"}]}",reference::mappings);
        CHECK(parsed.ok&&parsed.aircraft.size()==1&&!parsed.aircraft[0].squawk);
    }
    CHECK(sparse.ok && sparse.aircraft[0].altitude_ft == 1000 && sparse.aircraft[0].vehicle && !sparse.aircraft[0].heading_degrees && sparse.aircraft[0].vertical_rate_fpm == -320);
    auto vehicle = parse_adsb_response(R"({"ac":[{"hex":"abcdef","t":"VEHICLE"}]})", reference::mappings);
    CHECK(vehicle.ok && vehicle.aircraft[0].vehicle && vehicle.aircraft[0].type_icao.empty());
    CHECK(!parse_adsb_response("<html>error</html>", reference::mappings).ok);
    CHECK(!parse_adsb_response("{}", reference::mappings).ok);
    CHECK(!parse_adsb_response(R"({"ac":[]}garbage)", reference::mappings).ok);
    CHECK(parse_adsb_response("{\"ac\":[]} \r\n\t", reference::mappings).ok);
    CHECK(!parse_adsb_response(R"({"ac":null})", reference::mappings).ok);
    CHECK(!parse_adsb_response(R"({"ac":[null]})", reference::mappings).ok);
    CHECK(!parse_adsb_response(R"({"ac":[{"hex":"../bad"}]})", reference::mappings).ok);
    CHECK(parse_adsb_response(R"({"ac":[{"hex":"~abcdef"}]})", reference::mappings).ok);
    CHECK(!parse_adsb_response(R"({"ac":[],"msg":"Error"})", reference::mappings).ok);
    CHECK(!parse_adsb_response(std::string(provider_body_limit + 1, ' '), reference::mappings).ok);
    JsonDocument oversized;
    for (unsigned i = 0; i <= max_aircraft; ++i) oversized["ac"].add<JsonObject>()["hex"] = "abcdef";
    std::string many; serializeJson(oversized, many);
    CHECK(!parse_adsb_response(many, reference::mappings).ok);
    std::ifstream input(fixture, std::ios::binary);
    CHECK(input.good());
    std::string recorded((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    auto live_fixture = parse_adsb_response(recorded, reference::mappings);
    CHECK(live_fixture.ok && live_fixture.aircraft.size() == 23);
    FakeHttp http; AdsbLolProvider provider(http, reference::mappings);
    CHECK(provider.local({47.46, 8.55}, Radius::normal).ok && http.urls.back().find("/14") == http.urls.back().size() - 3);
    CHECK(provider.local({0,0}, Radius::near).ok && http.urls.back().find("/6") == http.urls.back().size() - 2);
    CHECK(provider.local({0,0}, Radius::far).ok && http.urls.back().find("/27") == http.urls.back().size() - 3);
    CHECK(provider.by_callsign("SWR2806").ok && http.urls.back() == "https://api.adsb.lol/v2/callsign/SWR2806");
    CHECK(provider.by_hex("4b1234").ok && http.urls.back() == "https://api.adsb.lol/v2/hex/4b1234");
    auto count = http.urls.size();
    CHECK(!provider.by_callsign("SWR/../").ok && !provider.by_point({91,0}, 25).ok && !provider.by_point({0,0}, 251).ok && !provider.by_hex("bad").ok);
    CHECK(http.urls.size() == count);
    LocalTraffic traffic(provider);
    http.next.body = aircraft_json;
    CHECK(traffic.poll({47.46,8.55}, Radius::normal, false, false, 0));
    CHECK(traffic.state().population.size() == 1 && traffic.state().last_success == 0);
    CHECK(!traffic.poll({47.46,8.55}, Radius::normal, false, false, 29999));
    http.next = {429, {}, {}, 120};
    CHECK(!traffic.poll({47.46,8.55}, Radius::normal, false, false, 30000));
    CHECK(traffic.state().population.size() == 1 && traffic.state().last_success == 0 && !traffic.state().last_attempt_ok);
    count = http.urls.size();
    CHECK(!traffic.poll({47.46,8.55}, Radius::normal, false, false, 149999) && http.urls.size() == count);
    http.next = {200, R"({"ac":[]})", {}, 0};
    CHECK(traffic.poll({47.46,8.55}, Radius::normal, false, true, 150000) && traffic.state().population.empty());
    count = http.urls.size();
    CHECK(!traffic.poll({47.46,8.55}, Radius::normal, false, true, 449999) && http.urls.size() == count);
    http.next = {503, {}, {}, 0};
    CHECK(!traffic.poll({0,0}, Radius::near, false, false, 450000));
    CHECK(!traffic.state().last_success && traffic.state().population.empty());
    AdsbLolProvider pause_provider(http,reference::mappings);
    LocalTraffic paused(pause_provider);http.next={200,aircraft_json,{},0};
    CHECK(paused.poll({47.46,8.55},Radius::normal,false,false,0));
    http.next={};http.next.cancelled=true;
    CHECK(!paused.poll({47.46,8.55},Radius::normal,false,false,30000));
    CHECK(paused.state().last_attempt_ok&&paused.state().last_success==0&&paused.state().population.size()==1);
    http.next={200,aircraft_json,{},0};
    CHECK(paused.poll({47.46,8.55},Radius::normal,false,false,30001)); // No backoff from maintenance.
    CHECK(parse_retry_after("120",0)==120);
    CHECK(parse_retry_after(" 9999999999999999999999 ",0)==3600);
    CHECK(parse_retry_after("-1",0)==0&&parse_retry_after("",0)==0&&parse_retry_after("1.5",0)==0);
    CHECK(parse_retry_after("Thu, 01 Jan 1970 00:02:00 GMT",0)==120);
    CHECK(parse_retry_after("Thu, 01 Jan 1970 00:02:00 GMT",121)==0);
    CHECK(parse_retry_after("Thu, 01 Jan 1970 02:02:00 GMT",0)==3600);
    CHECK(parse_retry_after("Fri, 29 Feb 2000 00:00:00 GMT",951782399)==1);
    CHECK(parse_retry_after("Fri, 29 Feb 2100 00:00:00 GMT",0)==0);
    CHECK(parse_retry_after("Thu, 32 Jan 1970 00:02:00 GMT",0)==0);
    CHECK(parse_retry_after("Thu, 01 Jan 1970 00:02:00 UTC",0)==0);
    CHECK(parse_retry_after("Thu, 01 Jan 1970 00:02:00 GMT extra",0)==0);
    Millis clock=0;FakeHttp limited;limited.next={429,{}, {},120};
    limited.during_get=[&]{clock+=12000;};
    AdsbLolProvider shared(limited,reference::mappings,[&]{return clock;});
    LocalTraffic first(shared),second(shared);
    CHECK(!first.poll({0,0},Radius::near,false,false,0));
    CHECK(shared.completed_at()==12000&&shared.cooldown_remaining()==120000);
    const auto calls=limited.urls.size();
    clock=131999;
    CHECK(!first.poll({0,0},Radius::near,false,false,clock)&&limited.urls.size()==calls);
    CHECK(!second.poll({1,1},Radius::far,false,false,clock)&&shared.cancelled()&&limited.urls.size()==calls);
    CHECK(!shared.by_callsign("SWR123").ok&&shared.cancelled()&&limited.urls.size()==calls);
    CHECK(!shared.by_hex("4b1234").ok&&shared.cancelled()&&limited.urls.size()==calls);
    limited.during_get={};limited.next={200,aircraft_json,{},0};clock=132000;
    CHECK(first.poll({0,0},Radius::near,false,false,clock)&&!shared.cancelled()&&limited.urls.size()==calls+1);
    limited.next={429,{}, {},0};clock=162000;
    CHECK(!first.poll({0,0},Radius::near,false,false,clock)&&shared.cooldown_remaining()==60000);
    clock+=60000;CHECK(!first.poll({0,0},Radius::near,false,false,clock)&&shared.cooldown_remaining()==120000);
    clock+=120000;CHECK(!first.poll({0,0},Radius::near,false,false,clock)&&shared.cooldown_remaining()==240000);
    clock+=240000;CHECK(!first.poll({0,0},Radius::near,false,false,clock)&&shared.cooldown_remaining()==300000);
}
void atomic_cases() {
    CHECK(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    MemoryFiles disk; AtomicStore store(disk);
    CHECK(store.load("settings", 4096).status == ReadStatus::missing);
    CHECK(store.save("settings", "first", 4096));
    CHECK(store.save("settings", "second", 4096));
    auto baseline = disk.files;
    CHECK(store.save("settings", "third-value-is-longer", 4096));
    const auto encoded_length = disk.files["settings.a"].size();
    // Every possible interrupted byte boundary must leave the last complete copy readable.
    for (int cut = 0; cut < static_cast<int>(encoded_length); ++cut) {
        disk.files = baseline; disk.cut_write = cut;
        CHECK(!store.save("settings", "third-value-is-longer", 4096));
        auto recovered = store.load("settings", 4096);
        CHECK(recovered.status == ReadStatus::ok && recovered.data == "second");
    }
    disk.cut_write = -1; disk.files = baseline;
    disk.files["settings.b"].back() ^= 1;
    auto recovered = store.load("settings", 4096);
    CHECK(recovered.status == ReadStatus::ok && recovered.data == "first" && recovered.recovered);
    CHECK(store.save("settings", "repaired", 4096));
    CHECK(store.load("settings", 4096).data == "repaired");
    disk.io_error = true;
    auto writes = disk.writes;
    CHECK(store.load("settings", 4096).status == ReadStatus::error && !store.save("settings", "overwrite", 4096) && disk.writes == writes);
    disk.io_error = false; disk.files["settings.a"] = "corrupt"; disk.files["settings.b"] = "corrupt";
    CHECK(!store.save("settings", "defaults", 4096));
    CHECK(!store.save("../escape", "bad", 4096));
    CHECK(!safe_relative_path("a/../b") && !safe_relative_path("/absolute") && !safe_relative_path("C:/escape") && !safe_relative_path("a\\b") && !safe_relative_path("a//b"));
    CHECK(safe_relative_path("library/generations/v1/image.png"));
    // Existing records remain byte-for-byte compatible, including binary payloads,
    // SHA block boundaries and payloads substantially larger than report ledgers.
    auto wire=[](std::uint64_t generation,const std::string& body){
        const auto header="PS2\n"+std::to_string(generation)+"\n"+std::to_string(body.size())+"\n";
        return header+sha256(header+body)+"\n"+body;
    };
    for(std::size_t size:{0u,1u,55u,56u,63u,64u,65u,1023u,4096u,16384u,98304u}){
        MemoryFiles slots;AtomicStore records(slots);
        std::string body(size,'\0');for(std::size_t i=0;i<size;++i)body[i]=static_cast<char>((i*37+19)%256);
        slots.files["ledger.a"]=wire(17,body);slots.files["ledger.b"]=wire(16,"older");
        const auto read=records.load("ledger",98304);
        CHECK(read.status==ReadStatus::ok&&read.data==body&&read.generation==17&&read.slot=='a'&&!read.recovered);
        auto replacement=body.empty()?std::string("\0",1):body;replacement.back()^=1;
        CHECK(records.save("ledger",replacement,98304));
        CHECK(slots.files["ledger.b"]==wire(18,replacement));
        CHECK(records.load("ledger",98304).data==replacement);
        const auto writes_before=slots.writes;CHECK(records.save("ledger",replacement,98304)&&slots.writes==writes_before);
        for(const char* path:{"ledger.a","ledger.b"}){
            slots.unreadable_path=path;
            CHECK(records.load("ledger",98304).status==ReadStatus::error);
            CHECK(!records.save("ledger","overwrite",98304)&&slots.writes==writes_before);
        }
        slots.unreadable_path.clear();
        slots.files["ledger.a"]=wire(18,replacement);
        CHECK(records.load("ledger",98304).status==ReadStatus::ok);
        auto conflict=replacement;conflict.front()^=1;slots.files["ledger.a"]=wire(18,conflict);
        CHECK(records.load("ledger",98304).status==ReadStatus::error);
        CHECK(!records.save("ledger","overwrite",98304)&&slots.writes==writes_before);
    }
    MemoryFiles overflow;AtomicStore maximum(overflow);
    overflow.files["ledger.a"]=wire(UINT64_MAX,"last");
    CHECK(maximum.load("ledger",100).generation==UINT64_MAX);
    CHECK(!maximum.save("ledger","new",100)&&overflow.writes==0);
}
void settings_cases() {
    MemoryFiles disk; AtomicStore atomic(disk); SettingsStore store(atomic);
    Settings value; value.ssid = "Example network"; value.password = "test-only-password"; value.location = Position{47.46,8.55};
    CHECK(!value.missing_reporting && value.radius == Radius::normal);
    CHECK(store.save(value));
    Settings restored;
    CHECK(store.load(restored) == ReadStatus::ok && restored.ssid == value.ssid && restored.password == value.password && restored.location && std::abs(restored.location->longitude - 8.55) < 1e-6);
    CHECK(restored.screen_rotation==0);
    for(unsigned angle:{0u,90u,180u,270u}){value.screen_rotation=angle;CHECK(store.save(value));CHECK(store.load(restored)==ReadStatus::ok&&restored.screen_rotation==angle);}
    for(double angle:{0.1,0.5,1.0,45.0,90.1,179.9,270.5,359.9}){value.screen_rotation=angle;CHECK(store.save(value));auto loaded_rotation=store.load(restored);if(loaded_rotation!=ReadStatus::ok||std::abs(restored.screen_rotation-angle)>=1e-8)std::cerr<<"Rotation expected="<<angle<<" loaded="<<restored.screen_rotation<<" status="<<int(loaded_rotation)<<"\n";CHECK(loaded_rotation==ReadStatus::ok&&std::abs(restored.screen_rotation-angle)<1e-8);}
    value.screen_rotation=45.01;CHECK(!store.save(value));value.screen_rotation=360;CHECK(!store.save(value));value.screen_rotation=0;
    CHECK(!restored.imperial&&restored.speed_knots);
    value.imperial=true;value.speed_knots=false;CHECK(store.save(value));CHECK(store.load(restored)==ReadStatus::ok&&restored.imperial&&!restored.speed_knots);
    std::string legacy;CHECK(encode_settings(value,legacy));JsonDocument old;CHECK(!deserializeJson(old,legacy));old.remove("imperial");old.remove("speed_knots");old.remove("screen_rotation");legacy.clear();serializeJson(old,legacy);
    CHECK(decode_settings(legacy,restored)&&restored.screen_rotation==0&&!restored.imperial&&restored.speed_knots);
    old["imperial"]="yes";legacy.clear();serializeJson(old,legacy);CHECK(!decode_settings(legacy,restored));
    auto writes = disk.writes; CHECK(store.save(value) && disk.writes == writes);
    value.brightness = 101; CHECK(!store.save(value)); value.brightness = 80;
    value.radius = static_cast<Radius>(15); CHECK(!store.save(value)); value.radius = Radius::normal;
    value.screen_seconds[0] = 0; CHECK(!store.save(value)); value.screen_seconds[0] = 8;
    std::string encoded; CHECK(encode_settings(value, encoded));
    JsonDocument json; CHECK(!deserializeJson(json, encoded));
    json["schema"] = 99; encoded.clear(); serializeJson(json, encoded); CHECK(!decode_settings(encoded, restored));
    json["schema"] = 1; json["missing_reporting"] = "true"; encoded.clear(); serializeJson(json, encoded); CHECK(!decode_settings(encoded, restored));
    json["missing_reporting"] = false; json.remove("location"); encoded.clear(); serializeJson(json, encoded); CHECK(!decode_settings(encoded, restored));
    CHECK(restored.ssid == "Example network");
}
PositionedAircraft seen(const std::string& id, const std::string& type = "A20N", const std::string& airline = "SWR") {
    Aircraft a; a.icao24 = id; a.type_icao = type; a.airline_icao = airline; a.callsign = "NEVER-PERSIST"; a.position = Position{47,8};
    return {a, 3, 90};
}
void today_cases() {
    MemoryFiles disk; TodayStore today(disk); TodaySummary count;
    CHECK(!today.observe({seen("abcdef")}));
    CHECK(!today.begin_day("2026-02-29") && !today.begin_day("2026-13-01"));
    CHECK(today.begin_day("2026-09-24") && today.summary(count) && count.unique_aircraft == 0);
    CHECK(today.observe({seen("abcdef"),seen("abcdef"),seen("abc123","B738","RYR"),seen("4b0001")}));
    CHECK(today.summary(count) && count.unique_aircraft == 3 && count.unique_airlines == 2 && count.unique_types == 2 && count.common_type == "A20N");
    auto writes = disk.writes;
    CHECK(today.observe({seen("ABCDEF"),seen("abcdef", "", "")}) && disk.writes == writes);
    for (const auto& file : disk.files) CHECK(file.second.find("NEVER-PERSIST") == std::string::npos && file.second.find("latitude") == std::string::npos);
    TodayStore restarted(disk);
    CHECK(restarted.begin_day("2026-09-24") && restarted.summary(count) && count.unique_aircraft == 3);
    CHECK(restarted.observe({seen("abc123","A20N","SWR")}) && restarted.summary(count) && count.unique_types == 1 && count.unique_airlines == 1);
    // Partial multi-bucket batch: retry is idempotent, never counts an identity twice.
    disk.fail_write_after = 1;
    CHECK(!restarted.observe({seen("111111"),seen("222222")}));
    disk.fail_write_after = -1;
    CHECK(restarted.observe({seen("111111"),seen("222222")}) && restarted.summary(count) && count.unique_aircraft == 5);
    disk.fail_remove = true;
    CHECK(!restarted.begin_day("2026-09-25") && !restarted.summary(count));
    disk.fail_remove = false;
    TodayStore after_interrupted_rollover(disk);
    CHECK(after_interrupted_rollover.begin_day("2026-09-25") && after_interrupted_rollover.summary(count) && count.unique_aircraft == 0);
    for (const auto& file : disk.files) CHECK(file.first == "today-date.a" || file.first == "today-date.b");
    // All possible identities in one shard; no silent capacity cut-off.
    std::vector<PositionedAircraft> batch;
    for (unsigned i = 0; i < 4096; ++i) {
        char id[7]; std::snprintf(id, sizeof(id), "abc%03x", i); batch.push_back(seen(id));
    }
    CHECK(after_interrupted_rollover.observe(batch));
    CHECK(after_interrupted_rollover.summary(count) && count.unique_aircraft == 4096);
    TodayStore full_restart(disk);
    CHECK(full_restart.begin_day("2026-09-25") && full_restart.summary(count) && count.unique_aircraft == 4096);
    disk.fail_list = true; CHECK(!full_restart.summary(count)); disk.fail_list = false;
    // Registrations identify the physical aircraft even across different ICAO24s.
    MemoryFiles reg_disk;TodayStore registered(reg_disk);
    CHECK(registered.begin_day("2026-10-08"));
    auto reg_seen=[](const std::string& id,const std::string& registration){auto value=seen(id);value.aircraft.registration=registration;return value;};
    {
        MemoryFiles military_disk;TodayStore military(military_disk);
        CHECK(military.begin_day("2026-10-08"));
        CHECK(military.observe({reg_seen("111111","15+01"),reg_seen("222222","15+01"),reg_seen("333333","1501")}));
        CHECK(military.summary(count)&&count.unique_aircraft==2);
        TodayStore restarted_military(military_disk);
        CHECK(restarted_military.begin_day("2026-10-08")&&restarted_military.summary(count)&&count.unique_aircraft==2);
    }
    CHECK(registered.observe({reg_seen("111111","HB-ABC")}));
    auto reg_writes=reg_disk.writes;
    for(unsigned refresh=0;refresh<100;++refresh){
        auto aircraft=reg_seen("111111","hb abc");aircraft.aircraft.callsign="SWR"+std::to_string(refresh);
        CHECK(registered.observe({aircraft})&&registered.summary(count)&&count.unique_aircraft==1);
    }
    CHECK(reg_disk.writes==reg_writes);
    CHECK(registered.observe({reg_seen("222222","HBABC"),reg_seen("333333","HB-DEF"),reg_seen("444444","")}));
    CHECK(registered.summary(count)&&count.unique_aircraft==3);
    // Missing metadata must not lose an already known registration.
    CHECK(registered.observe({reg_seen("222222","")}));
    CHECK(registered.summary(count)&&count.unique_aircraft==3);
    TodayStore reg_restart(reg_disk);
    CHECK(reg_restart.begin_day("2026-10-08")&&reg_restart.summary(count)&&count.unique_aircraft==3);
    // A previously unidentified aircraft gets merged when its registration arrives.
    CHECK(reg_restart.observe({reg_seen("444444","HB-ABC")}));
    CHECK(reg_restart.summary(count)&&count.unique_aircraft==2);
    auto vehicle=reg_seen("555555","HB-GHI");vehicle.aircraft.vehicle=true;
    CHECK(reg_restart.observe({vehicle})&&reg_restart.summary(count)&&count.unique_aircraft==2);
    CHECK(reg_restart.begin_day("2026-10-09")&&reg_restart.summary(count)&&count.unique_aircraft==0);
    // Existing schema-1 daily records remain readable and upgrade on observation.
    MemoryFiles legacy_disk;AtomicStore legacy_store(legacy_disk);
    CHECK(legacy_store.save("today-date","2026-10-08",32));
    CHECK(legacy_store.save("today-abc",R"({"schema":1,"day":"2026-10-08","identities":[["abc001","A20N","SWR"],["abc002","A20N","SWR"]]})",384*1024));
    TodayStore legacy(legacy_disk);CHECK(legacy.begin_day("2026-10-08")&&legacy.summary(count)&&count.unique_aircraft==2);
    CHECK(legacy.observe({reg_seen("abc001","HB-ABC"),reg_seen("abc002","HB ABC")}));
    CHECK(legacy.summary(count)&&count.unique_aircraft==1);
    TodayStore legacy_restart(legacy_disk);CHECK(legacy_restart.begin_day("2026-10-08")&&legacy_restart.summary(count)&&count.unique_aircraft==1);
}
std::string serialize(const JsonDocument& doc) { std::string output; serializeJson(doc, output); return output; }
std::string png_header(unsigned width, unsigned height) {
    // Header-only fixture exercises resolver validation, not PNG decoder validation.
    const unsigned char signature[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
    std::string png(reinterpret_cast<const char*>(signature), sizeof(signature));
    for (unsigned dimension : {width, height}) for (int shift : {24,16,8,0}) png += static_cast<char>((dimension >> shift) & 255);
    return png;
}
void create_library(MemoryFiles& disk, bool exact = true, bool fallback = true, bool unsafe = false, const std::string& version = "v1") {
    const std::string prefix = "library/generations/"+version+"/";
    std::string index;
    for (const auto& airline : {std::string("SWR"), std::string("*")}) {
        if ((airline == "SWR" && !exact) || (airline == "*" && !fallback)) continue;
        JsonDocument entry;
        auto path = unsafe ? "../escape.png" : prefix + (airline == "*" ? "silhouette.png" : "swr.png");
        auto png = png_header(360,100); disk.files[path] = png;
        entry["type"] = "A20N"; entry["airline"] = airline; entry["layout"] = "compact";
        entry["path"] = path; entry["width"] = 360; entry["height"] = 100; entry["bytes"] = png.size(); entry["sha256"] = sha256(png);
        index += serialize(entry) + "\n";
    }
    disk.files[prefix + "index.jsonl"] = index;
    JsonDocument manifest;
    manifest["schema"] = 1; manifest["version"] = version; manifest["mapping_version"] = "fixture";
    manifest["index"]["path"] = prefix + "index.jsonl"; manifest["index"]["sha256"] = sha256(index);
    manifest["index"]["bytes"] = index.size(); manifest["index"]["entries"] = unsigned(exact) + unsigned(fallback);
    disk.files["library/manifest.json"] = serialize(manifest);
}
void livery_cases() {
    // Chunk boundaries must not weaken full-file hashing or split index rows.
    for(std::size_t bytes:{1023u,1024u,1025u,4097u}) {
        MemoryFiles fs;create_library(fs,true,false);JsonDocument row,manifest;
        CHECK(!deserializeJson(row,fs.files["library/generations/v1/index.jsonl"]));
        const auto path=row["path"].as<std::string>();
        auto artwork=png_header(360,100);artwork.resize(bytes,'x');fs.files[path]=artwork;
        row["bytes"]=bytes;row["sha256"]=sha256(artwork);
        row["fixture_padding"]=std::string(600,'p');
        const auto target=serialize(row)+"\n";CHECK(target.size()<=1025);
        row["type"]="B738";auto index=serialize(row)+"\n";
        row["type"]="B739";index+=serialize(row)+"\n";index+=target;
        CHECK(index.size()>1024);fs.files["library/generations/v1/index.jsonl"]=index;
        CHECK(!deserializeJson(manifest,fs.files["library/manifest.json"]));
        manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);manifest["index"]["entries"]=3;
        fs.files["library/manifest.json"]=serialize(manifest);
        LiveryLibrary valid(fs);CHECK(valid.lookup("A20N","SWR",Layout::compact).status==LiveryStatus::exact);
        fs.files[path].back()^=1;
        LiveryLibrary damaged(fs);CHECK(damaged.lookup("A20N","SWR",Layout::compact).status==LiveryStatus::invalid);
        fs.files[path]=artwork.substr(0,artwork.size()-1);
        LiveryLibrary truncated(fs);CHECK(truncated.lookup("A20N","SWR",Layout::compact).status==LiveryStatus::invalid);
    }
    { // Separate asset type, rights gate, checksum fallback and old settings.
        MemoryFiles fs;create_library(fs,true,false);
        auto raw=fs.files["library/generations/v1/index.jsonl"];JsonDocument row;
        CHECK(!deserializeJson(row,raw));row["type"]="LOGO";row["asset_type"]="airline_logo";row["review_status"]="cleared";
        auto put=[&]{auto text=serialize(row)+"\n";fs.files["library/generations/v1/index.jsonl"]=text;JsonDocument manifest;CHECK(!deserializeJson(manifest,fs.files["library/manifest.json"]));manifest["index"]["bytes"]=text.size();manifest["index"]["sha256"]=sha256(text);fs.files["library/manifest.json"]=serialize(manifest);};
        put();LiveryLibrary logos(fs);CHECK(logos.logo("SWR",Layout::compact).status==LiveryStatus::exact);
        CHECK(logos.lookup("LOGO","SWR",Layout::compact).status==LiveryStatus::missing);
        row["review_status"]="pending";put();CHECK(logos.logo("SWR",Layout::compact).status==LiveryStatus::missing);
        row["review_status"]="cleared";put();fs.files[row["path"].as<std::string>()]="broken";CHECK(logos.logo("SWR",Layout::compact).status==LiveryStatus::invalid);
        Settings old,newer;std::string wire;CHECK(encode_settings(old,wire));JsonDocument doc;CHECK(!deserializeJson(doc,wire));doc.remove("show_airline_logos");wire=serialize(doc);CHECK(decode_settings(wire,newer)&&!newer.show_airline_logos);old.show_airline_logos=true;CHECK(encode_settings(old,wire)&&decode_settings(wire,newer)&&!newer.show_airline_logos);
    }

    MemoryFiles disk; LiveryLibrary library(disk);
    { // Explicit filenames reuse the existing indexed asset without inventing an Airline code.
        MemoryFiles fs;create_library(fs,true,false);JsonDocument entry,manifest;
        CHECK(!deserializeJson(entry,fs.files["library/generations/v1/index.jsonl"]));
        entry["source_filename"]="A320ceo_Registration.png";
        auto wire=serialize(entry)+"\n";fs.files["library/generations/v1/index.jsonl"]=wire;
        CHECK(!deserializeJson(manifest,fs.files["library/manifest.json"]));manifest["index"]["bytes"]=wire.size();manifest["index"]["sha256"]=sha256(wire);fs.files["library/manifest.json"]=serialize(manifest);
        LiveryLibrary images(fs);Aircraft a;a.type_icao="A20N";a.airline_icao="RYR";
        auto local=std::make_shared<CatalogIdentity>();local->airline_id="named:test";local->registration_airline=true;local->livery_filename="A320ceo_Registration.png";a.catalog=local;
        CHECK(images.aircraft(a,Layout::compact).status==LiveryStatus::exact);
        CHECK(images.aircraft(a,Layout::large).status==LiveryStatus::missing);
        a.type_icao="B738";CHECK(images.aircraft(a,Layout::compact).status==LiveryStatus::missing);
        a.type_icao="A20N";local->livery_filename="../escape.png";CHECK(images.aircraft(a,Layout::compact).status==LiveryStatus::missing);
        local->livery_filename="missing.png";a.airline_icao="SWR";CHECK(images.aircraft(a,Layout::compact).status==LiveryStatus::exact); // callsign fallback
        local->livery_filename="A320ceo_Registration.png";
        entry["asset_type"]="registration_livery";entry["airline"]="*";
        wire=serialize(entry)+"\n";fs.files["library/generations/v1/index.jsonl"]=wire;
        manifest["index"]["bytes"]=wire.size();manifest["index"]["sha256"]=sha256(wire);fs.files["library/manifest.json"]=serialize(manifest);
        CHECK(images.aircraft(a,Layout::compact).status==LiveryStatus::exact);
        CHECK(images.lookup("A20N","SWR",Layout::compact).status==LiveryStatus::missing); // never a neutral master or standard airline image
        fs.files[entry["path"].as<std::string>()]="damaged";
        CHECK(images.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
    }
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::unavailable);
    create_library(disk);
    auto exact = library.lookup("A20N","SWR",Layout::compact);
    CHECK(exact.status == LiveryStatus::exact && exact.width == 360 && exact.version == "v1");
    CHECK(library.lookup("A20N","RYR",Layout::compact).status == LiveryStatus::silhouette);
    CHECK(library.lookup("A20N","RYR",Layout::compact).exact_missing);
    CHECK(library.lookup("A20N","SWR",Layout::large).status == LiveryStatus::missing);
    CHECK(library.lookup("B738","SWR",Layout::compact).status == LiveryStatus::missing);
    disk.files[exact.path].back() ^= 1;
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::silhouette);
    CHECK(!library.lookup("A20N","SWR",Layout::compact).exact_missing);
    disk.files["library/generations/v1/silhouette.png"] = "broken";
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::invalid);
    create_library(disk); disk.files["library/generations/v1/index.jsonl"].back() = ' ';
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::invalid);
    create_library(disk, true, false, true);
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::invalid);
    create_library(disk, true, true, false, "1.0.0");
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::exact);
    CHECK(library.lookup("A20N","SWR",Layout::compact).version == "1.0.0");
    create_library(disk, false, false);
    CHECK(library.lookup("A20N","SWR",Layout::compact).status == LiveryStatus::missing);
}
class LocalRouteFixture final : public RouteLookup {
public:
    unsigned calls=0;std::function<void()> during;
    std::optional<Route> forced_route;
    std::optional<Route> cached(const std::string&,Millis)const override{return forced_route;}
    std::optional<Route> lookup(const std::string& identifier) override {
        ++calls;if(during)during();
        if(identifier!="SWR2806")return {};
        if(forced_route)return forced_route;
        return Route{"LSZH","EDDF",{47.458,8.548},{50.038,8.562},"ZRH","FRA"};
    }
};
void local_route_cases(){
    for(auto layout:{Layout::compact,Layout::large}){
        FakeHttp aircraft_http;aircraft_http.next.body=aircraft_json;AdsbLolProvider aircraft_provider(aircraft_http,reference::mappings);
        MemoryFiles day,sd;LocalRouteFixture route_source;
        route_source.forced_route=Route{"OTHH","YMML",{25.273,51.608},{-37.673,144.843}};
        LiveData observed(aircraft_provider,day,sd,&route_source);
        LiveInput context;context.location=Position{47.46,8.55};context.online=context.clock_valid=true;context.layout=layout;
        observed.tick(context,0,[]{return true;});
        CHECK(observed.snapshot().selected_aircraft&&!observed.snapshot().selected_route&&route_source.calls==1);
        const auto aircraft_id=observed.snapshot().selected_icao24;
        route_source.forced_route=Route{"LSZH","EDDF",{47.458,8.548},{50.038,8.562}};
        observed.refresh_selection(context,1000,[]{return true;});
        CHECK(observed.snapshot().selected_route&&observed.snapshot().selected_icao24==aircraft_id&&route_source.calls==1);
        route_source.forced_route=Route{"OTHH","YMML",{25.273,51.608},{-37.673,144.843}};
        // A new provider result is checked immediately as well as cached results.
        observed.tick(context,31000,[]{return true;});
        CHECK(observed.snapshot().selected_aircraft&&!observed.snapshot().selected_route);
    }
    FakeHttp http;http.next.body=aircraft_json;AdsbLolProvider provider(http,reference::mappings);
    MemoryFiles daily,library;LocalRouteFixture routes;LiveData live(provider,daily,library,&routes);
    LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=true;
    live.tick(input,0,[]{return true;});
    CHECK(routes.calls==1&&live.snapshot().selected_route&&live.snapshot().selected_route->origin_iata=="ZRH");
    live.tick(input,1000,[]{return true;});CHECK(routes.calls==1);
    input.online=false;live.tick(input,31000,[]{return true;});CHECK(routes.calls==1&&live.snapshot().selected_route);
    input.online=true;input.sleeping=true;live.tick(input,32000,[]{return true;});CHECK(routes.calls==1);
    input.sleeping=false;bool current=true;routes.during=[&]{current=false;};
    live.tick(input,33000,[&]{return current;});CHECK(routes.calls==2&&!live.snapshot().selected_route);
    routes.during={};live.tick(input,34000,[]{return true;});CHECK(live.snapshot().selected_route);
    http.next.body=aircraft_json;auto at=http.next.body.find("SWR2806");CHECK(at!=std::string::npos);
    http.next.body.replace(at,7,"SWR9999");live.tick(input,332000,[]{return true;});
    CHECK(!live.snapshot().selected_route);
    input.location=Position{0,0};input.online=false;live.tick(input,333000,[]{return true;});
    CHECK(live.snapshot().selected_icao24.empty()&&!live.snapshot().selected_route);
}
void live_cases() {
    FakeHttp http; http.next.body = aircraft_json;
    AdsbLolProvider provider(http, reference::mappings);
    MemoryFiles daily, library; create_library(library);
    LiveData live(provider, daily, library);
    LiveInput in; in.location = Position{47.46,8.55}; in.local_day = "2026-09-24";
    in.timezone_name = "Europe/Zurich"; in.storage_ready = true;
    auto current = [] { return true; };
    live.tick(in, 0, current);
    CHECK(http.urls.empty() && daily.writes == 0 && !live.snapshot().today_available);
    in.online = true; live.tick(in, 1, current); CHECK(http.urls.empty());
    in.clock_valid = true; live.tick(in, 2, current);
    CHECK(http.urls.size() == 1 && live.snapshot().now.aircraft_count == 1);
    CHECK(live.snapshot().today_available && live.snapshot().today.unique_aircraft == 1);
    CHECK(live.snapshot().selected_icao24 == "4b1234" && live.snapshot().livery.status == LiveryStatus::exact);
    auto writes = daily.writes;
    live.tick(in, 1000, current); CHECK(http.urls.size() == 1 && daily.writes == writes);
    live.tick(in, 30002, current); CHECK(live.snapshot().today.unique_aircraft == 1 && daily.writes == writes);
    http.next = {503, {}, "Provider unavailable", 0};
    live.tick(in, 60002, current);
    CHECK(live.snapshot().traffic.population.size() == 1 && !live.snapshot().traffic.last_attempt_ok);
    CHECK(live.snapshot().traffic.last_success == 30002);
    in.online = false; in.local_day = "2026-09-25";
    live.tick(in, 60003, current);
    CHECK(live.snapshot().today_available && live.snapshot().today.unique_aircraft == 0);
    CHECK(live.snapshot().traffic.population.size() == 1); // useful stale view, never counted again
    auto calls = http.urls.size(); live.tick(in, 160000, current); CHECK(http.urls.size() == calls);
    in.location = Position{0,0}; live.tick(in, 160001, current);
    CHECK(live.snapshot().traffic.population.empty() && live.snapshot().now.aircraft_count == 0);
    CHECK(live.snapshot().selected_icao24.empty() && live.snapshot().livery.path.empty());
    in.location = Position{47.46,8.55}; in.online = true;
    http.next = {200, aircraft_json, {}, 0};
    auto requested = in;
    http.during_get = [&] { in.local_day = "2026-09-26"; };
    live.tick(requested, 160002, [&] { return same_observation_context(requested, in); });
    CHECK(live.snapshot().traffic.population.empty() && !live.snapshot().today_available);
    TodayStore inspect(daily); CHECK(inspect.begin_day("2026-09-25"));
    TodaySummary summary; CHECK(inspect.summary(summary) && summary.unique_aircraft == 0);
    http.during_get = {}; live.tick(in, 160003, current);
    CHECK(live.snapshot().today.day == "2026-09-26" && live.snapshot().today.unique_aircraft == 1);
    LiveData reboot(provider, daily, library);
    in.online = false; reboot.tick(in, 170000, current);
    CHECK(reboot.snapshot().today_available && reboot.snapshot().today.unique_aircraft == 1);
    in.online = true; in.storage_ready = false; live.tick(in, 190003, current);
    CHECK(!live.snapshot().today_available && live.snapshot().today_incomplete && live.snapshot().livery.path.empty());
    in.storage_ready = true; live.tick(in, 190004, current);
    CHECK(live.snapshot().today_available && live.snapshot().today_incomplete);
    in.local_day = "2026-09-27"; daily.io_error = true; writes = daily.writes;
    live.tick(in, 200000, current);
    CHECK(!live.snapshot().today_available);
    auto failed_writes = daily.writes;
    live.tick(in, 201000, current); CHECK(daily.writes == failed_writes);
    daily.io_error = false; in.online = false; live.tick(in, 230000, current);
    CHECK(live.snapshot().today_available && live.snapshot().today.unique_aircraft == 0);
    CHECK(!live.snapshot().today_incomplete);
    in.online = true; in.sleeping = true; live.tick(in, 230001, current); calls = http.urls.size();
    live.tick(in, 260001, current); CHECK(http.urls.size() == calls);
    live.tick(in, 530001, current); CHECK(http.urls.size() == calls + 1);
    auto other = in; other.radius = Radius::near; CHECK(!same_observation_context(in, other));
    other = in; other.timezone_name = "UTC"; CHECK(!same_observation_context(in, other));
    other = in; other.selected_icao24 = "abcdef"; CHECK(same_observation_context(in, other));
    other=in;other.map_center=Position{48,9};other.map_radius=static_cast<Radius>(75);
    CHECK(same_observation_context(in,other)&&!same_map_context(in,other));
    // Exploration requests are independent of the configured observation area.
    FakeHttp explore_http;explore_http.next={200,aircraft_json,{},0};
    AdsbLolProvider explore_provider(explore_http,reference::mappings);MemoryFiles explore_daily,explore_library;
    LiveData explore(explore_provider,explore_daily,explore_library);
    LiveInput area;area.location=Position{47.46,8.55};area.radius=Radius::normal;area.layout=Layout::large;
    area.online=area.clock_valid=area.storage_ready=area.radar_visible=true;area.local_day="2026-10-08";
    explore.tick(area,0,current);CHECK(explore.snapshot().today.unique_aircraft==1);
    const auto home_writes=explore_daily.writes;
    area.map_center=Position{47.8,8.55};area.map_radius=Radius::near;
    explore.tick(area,100,current);CHECK(explore_http.urls.size()==1);
    std::string outside=aircraft_json;auto replace=[&](const std::string& from,const std::string& to){const auto at=outside.find(from);CHECK(at!=std::string::npos);outside.replace(at,from.size(),to);};
    replace("4B1234","abcdef");replace("47.46","47.8");
    explore_http.next.body=outside;explore.tick(area,851,current);
    CHECK(explore_http.urls.size()==2&&explore.snapshot().radar_population.size()==1);
    CHECK(explore.snapshot().radar_population.front().aircraft.icao24=="abcdef");
    CHECK(explore.snapshot().radar_population.front().distance>25); // distance still from home
    CHECK(explore.snapshot().today.unique_aircraft==1&&explore_daily.writes==home_writes&&explore.snapshot().traffic.population.front().aircraft.icao24=="4b1234");
    area.selected_icao24="abcdef";area.radar_visible=false;explore.refresh_selection(area,852,current);
    CHECK(explore.snapshot().selected_aircraft&&explore.snapshot().selected_aircraft->aircraft.icao24=="abcdef");
    area.map_center.reset();explore.tick(area,900,current);
    CHECK(explore.snapshot().selected_aircraft->aircraft.icao24=="abcdef"&&explore.snapshot().today.unique_aircraft==1);
    area.online=false;explore.tick(area,62000,current);
    CHECK(explore.snapshot().selected_aircraft->aircraft.icao24=="4b1234"&&!explore.snapshot().look_outside);
}
class RouteHttp final : public HttpTransport {
public:
    HttpReply reply;
    std::function<HttpReply(const std::string&)> respond;
    unsigned calls=0;
    HttpReply get(const std::string& url,std::size_t limit) override {
        CHECK(limit==16384&&url.find("https://api.adsbdb.com/v0/callsign/")==0);++calls;return respond?respond(url):reply;
    }
};
const std::string route_json=R"({"response":{"flightroute":{"callsign":"SWR2806","callsign_iata":"LX2806","callsign_icao":"SWR2806","origin":{"icao_code":"LSZH","name":"Zurich Airport","latitude":47.46,"longitude":8.55},"destination":{"icao_code":"LSGG","name":"Geneva Airport","latitude":46.23,"longitude":6.11}}}})";
void catalog_live_cases(const std::string& base){
    DirectoryFiles source(base+"/fixture-catalog");MemoryFiles sd,daily;FakeHttp http;
    const auto raw=source.read("catalog/manifest.json",4096);CHECK(raw.status==ReadStatus::ok);sd.files["catalog/manifest.json"]=raw.data;
    JsonDocument catalog;CHECK(!deserializeJson(catalog,raw.data));
    for(JsonPair table:catalog["tables"].as<JsonObject>())for(const char* kind:{"index","data"}){
        const auto path=table.value()[kind]["path"].as<std::string>();const auto file=source.read(path,1024*1024);CHECK(file.status==ReadStatus::ok);sd.files[path]=file.data;
    }
    create_library(sd,true,false);std::ifstream png_file(base+"/rgba.png",std::ios::binary);const std::string png((std::istreambuf_iterator<char>(png_file)),{});
    JsonDocument image,manifest;CHECK(!deserializeJson(image,sd.files["library/generations/v1/index.jsonl"]));
    image["type"]="A320";image["width"]=2;image["height"]=2;image["bytes"]=png.size();image["sha256"]=sha256(png);
    sd.files[image["path"].as<std::string>()]=png;const auto index=serialize(image)+"\n";sd.files["library/generations/v1/index.jsonl"]=index;
    CHECK(!deserializeJson(manifest,sd.files["library/manifest.json"]));manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);sd.files["library/manifest.json"]=serialize(manifest);
    auto response=aircraft_json;response.replace(response.find("HB-XYZ"),6,"HB-AZA");response.replace(response.find("A20N"),4,"A320");
    http.next={200,response,{},0};AdsbLolProvider provider(http,reference::mappings);LiveData data(provider,daily,sd);
    LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=input.storage_ready=true;input.show_airline_logos=true;
    data.tick(input,0,[]{return true;});
    CHECK(data.snapshot().selected_aircraft&&data.snapshot().selected_aircraft->aircraft.catalog);
    const auto& selected=data.snapshot().selected_aircraft->aircraft;
    CHECK(selected.catalog->airline_name=="Example Brand"&&selected.airline_icao=="SWR");
    CHECK(data.snapshot().traffic.population.front().aircraft.catalog->aircraft_name=="A320ceo");
    data.tick(input,1000,[]{return true;});CHECK(http.urls.size()==1); // catalog never adds provider requests
    CHECK(!data.snapshot().airline_logo);
    const auto highlighted_image=data.snapshot().image;CHECK(highlighted_image);input.interest.special_highlights=false;
    data.refresh_selection(input,1500,[]{return true;});CHECK(data.snapshot().image&&data.snapshot().image!=highlighted_image);CHECK(http.urls.size()==1);
    RouteHttp route_http;AdsbDbRoutes routes(route_http);TrackingService tracking(provider,routes,sd,reference::mappings);
    TrackingRequest request;request.session=1;request.aircraft=selected;
    tracking.tick(request,true,true,false,true,Layout::compact,2000,[]{return true;});
    CHECK(tracking.snapshot().record.last&&tracking.snapshot().record.last->catalog);
    CHECK(tracking.snapshot().record.last->catalog->airline_name=="Example Brand");
    CHECK(tracking.snapshot().record.last->airline_icao=="SWR"&&tracking.snapshot().record.last->callsign=="SWR2806");
    CHECK(http.urls.size()==2&&route_http.calls==1); // One independently cached tracking-route lookup.
    CHECK(!tracking.snapshot().airline_logo);
    const auto tracking_image=tracking.snapshot().image;CHECK(tracking_image);request.special_highlights=false;
    tracking.tick(request,true,true,false,true,Layout::compact,2500,[]{return true;});CHECK(tracking.snapshot().image&&tracking.snapshot().image!=tracking_image);CHECK(http.urls.size()==2);
    input.storage_ready=false;data.tick(input,3000,[]{return true;});CHECK(!data.snapshot().selected_aircraft->aircraft.catalog);
}
void tracking_map_settings_cases(){
    for(auto layout:{Layout::compact,Layout::large}){
        FakeHttp http;RouteHttp route_http;route_http.reply={404,{}, {},0};
        MemoryFiles files;AdsbLolProvider provider(http,reference::mappings);AdsbDbRoutes routes(route_http);
        TrackingService service(provider,routes,files,reference::mappings);
        const std::string wire=R"({"ac":[{"hex":"4b1234","flight":"SWR2806","lat":47.46,"lon":8.55,"alt_baro":12000,"seen_pos":0,"seen":0},{"hex":"4b5678","lat":47.50,"lon":8.58,"alt_baro":10000,"seen_pos":0,"seen":0},{"hex":"4b5679","lat":49,"lon":8.58,"alt_baro":10000,"seen_pos":0,"seen":0},{"hex":"4b5680","lat":47.47,"lon":8.55,"alt_baro":"ground","seen_pos":0,"seen":0}]})";
        http.next={200,wire,{},0};
        TrackingRequest request;request.session=1;request.aircraft=parse_adsb_response(wire,reference::mappings).aircraft.front();
        CHECK(request.map_span_km==100&&!request.show_other_aircraft);
        unsigned points=0;bool fail=false,current=true;
        http.during_get=[&]{if(http.urls.back().find("/point/")!=std::string::npos){++points;http.next=fail?HttpReply{503,{},"unavailable",0}:HttpReply{200,wire,{},0};}else http.next={200,wire,{},0};};
        auto tick=[&](Millis now,bool online=true,bool sleeping=false){service.tick(request,online,true,sleeping,false,layout,now,[&]{return current;});};
        tick(10000);CHECK(points==0&&(!service.snapshot().map_aircraft||service.snapshot().map_aircraft->empty()));
        request.show_other_aircraft=true;request.map_span_km=40;tick(10001);CHECK(points==0);
        request.map_visible=true;tick(10002);CHECK(points==1);
        CHECK(service.snapshot().map_aircraft->size()==1&&(*service.snapshot().map_aircraft)[0].aircraft.icao24=="4b5678");
        const auto held_traffic=service.snapshot().map_aircraft;
        CHECK(service.snapshot().map&&service.snapshot().map->span_km==40);
        tick(20000);CHECK(points==1);request.map_visible=false;tick(40002);CHECK(points==1);
        request.map_visible=true;tick(40003);CHECK(points==2);
        CHECK(service.snapshot().map_aircraft!=held_traffic&&held_traffic->size()==1);
        request.show_other_aircraft=false;tick(40004);CHECK(points==2&&(!service.snapshot().map_aircraft||service.snapshot().map_aircraft->empty()));
        request.show_other_aircraft=true;tick(40005,true,true);CHECK(points==2); // Sleeping never downloads surroundings.
        tick(40006,false);CHECK(points==2&&(!service.snapshot().map_aircraft||service.snapshot().map_aircraft->empty()));
        tick(70000);CHECK(points==3);request.map_span_km=100;tick(70001);CHECK(points==4);
        CHECK(service.snapshot().map&&service.snapshot().map->span_km==100);
        fail=true;tick(100001);CHECK(points==5);tick(100002);CHECK(points==5);
        request.map_visible=false;tick(190002);CHECK((!service.snapshot().map_aircraft||service.snapshot().map_aircraft->empty()));
        request.session=2;current=false;tick(220002);CHECK((!service.snapshot().map_aircraft||service.snapshot().map_aircraft->empty()));
        request.session=3;current=true;fail=false;
        http.during_get=[&]{http.next={200,wire,{},0};if(http.urls.back().find("/point/")!=std::string::npos)current=false;};
        tick(250002);CHECK(!service.snapshot().map_aircraft); // Discard late surroundings after a session/settings replacement.
        CHECK(files.writes==0);
    }
}
void tracking_route_metrics_cases(){
    tracking_map_settings_cases();
    for(auto layout:{Layout::compact,Layout::large}){
        Millis moment=10000;FakeHttp flight_http;RouteHttp route_http;
        JsonDocument flight;CHECK(!deserializeJson(flight,aircraft_json));flight["ac"].remove(1);
        flight["ac"][0]["lat"]=64.14;flight["ac"][0]["lon"]=-21.94;flight["ac"][0]["seen_pos"]=0;
        auto encode_flight=[&]{std::string wire;serializeJson(flight,wire);flight_http.next={200,wire,{},0};};encode_flight();
        JsonDocument wrong;CHECK(!deserializeJson(wrong,route_json));auto route=wrong["response"]["flightroute"];
        route["origin"]["latitude"]=25.273;route["origin"]["longitude"]=51.608;
        route["destination"]["latitude"]=-37.673;route["destination"]["longitude"]=144.843;
        std::string wire;serializeJson(wrong,wire);route_http.reply={200,wire,{},0};
        AdsbLolProvider flight_provider(flight_http,reference::mappings,[&]{return moment;});AdsbDbRoutes route_provider(route_http);MemoryFiles sd;
        TrackingService tracked(flight_provider,route_provider,sd,reference::mappings);
        TrackingRequest selected;selected.session=1;selected.aircraft=parse_adsb_response(flight_http.next.body,reference::mappings).aircraft.front();
        tracked.tick(selected,true,true,false,false,layout,moment,[]{return true;});
        CHECK(tracked.snapshot().record.state==TrackingState::tracking&&tracked.snapshot().record.last);
        CHECK(!tracked.snapshot().route&&!tracked.snapshot().route_metrics&&tracked.snapshot().route_rejected&&route_http.calls==1);
        // Recover from the same cached route once the observations support it.
        flight["ac"][0]["lat"]=25.273;flight["ac"][0]["lon"]=51.608;encode_flight();moment+=30000;
        tracked.tick(selected,true,true,false,false,layout,moment,[]{return true;});
        CHECK(tracked.snapshot().record.state==TrackingState::tracking&&tracked.snapshot().route&&!tracked.snapshot().route_rejected&&route_http.calls==1);
    }
    Millis now=10000;bool current=true;FakeHttp http;RouteHttp route_http;
    JsonDocument body;CHECK(!deserializeJson(body,aircraft_json));body["ac"].remove(1);body["ac"][0]["seen_pos"]=0;
    auto encode=[&]{std::string text;serializeJson(body,text);http.next={200,text,{},0};};encode();
    AdsbLolProvider provider(http,reference::mappings,[&]{return now;});AdsbDbRoutes routes(route_http);
    route_http.reply={200,route_json,{},0};MemoryFiles files;
    TrackingService service(provider,routes,files,reference::mappings);
    TrackingRequest request;request.session=1;request.aircraft=parse_adsb_response(http.next.body,reference::mappings).aircraft.front();
    auto tick=[&](Millis at,bool online=true){now=at;service.tick(request,online,true,false,false,Layout::compact,now,[&]{return current;});};
    tick(now);const auto first=service.snapshot();
    CHECK(first.route&&first.route->origin=="LSZH"&&first.route->destination=="LSGG");
    CHECK(first.destination&&first.destination->icao=="LSGG");
    CHECK(first.route_expires_at==1810000&&first.route_metrics&&!first.route_stale&&route_http.calls==1);
    CHECK(first.record.last->position->longitude==request.aircraft->position->longitude); // No projected-position substitution.
    body["ac"][0]["lon"]=8.0;encode();tick(40000);
    CHECK(route_http.calls==1&&service.snapshot().route_metrics);
    CHECK(service.snapshot().record.last->position->longitude==8.0);
    CHECK(std::abs(first.route_metrics->progress-service.snapshot().route_metrics->progress)>.01);
    auto requests=http.urls.size();tick(1810000,false);
    CHECK(service.snapshot().route&&service.snapshot().route_stale&&!service.snapshot().route_metrics&&!service.snapshot().destination);
    CHECK(http.urls.size()==requests&&route_http.calls==1);
    route_http.reply={503,{},"unavailable",0};tick(1810001);
    CHECK(service.snapshot().record.state==TrackingState::tracking); // Route failure does not reject good ADS-B.
    CHECK(service.snapshot().route_stale&&service.snapshot().route_expires_at==1810000&&!service.snapshot().route_metrics);
    CHECK(route_http.calls==2);
    JsonDocument rerouted;CHECK(!deserializeJson(rerouted,route_json));
    auto dest=rerouted["response"]["flightroute"]["destination"];
    dest["icao_code"]="LFPG";dest["latitude"]=49.01;dest["longitude"]=2.55;
    std::string wire;serializeJson(rerouted,wire);route_http.reply={200,wire,{},0};tick(1870001);
    CHECK(service.snapshot().route&&service.snapshot().route->destination=="LFPG"&&!service.snapshot().route_stale&&service.snapshot().route_metrics);
    CHECK(service.snapshot().destination&&service.snapshot().destination->icao=="LFPG");
    CHECK(route_http.calls==3);
    // Old/unknown position evidence cannot produce a fresh progress estimate.
    const auto last_remaining=service.snapshot().remaining_km;
    CHECK(last_remaining.has_value());
    body["ac"][0]["seen_pos"]=90;encode();tick(1900001);CHECK(!service.snapshot().route_metrics&&service.snapshot().route);
    CHECK(service.snapshot().remaining_km==last_remaining);
    body["ac"][0].remove("seen_pos");encode();tick(1930001);CHECK(!service.snapshot().route_metrics);
    body["ac"][0]["seen_pos"]=0;encode();tick(1960001);CHECK(service.snapshot().route_metrics);
    // A changed operational callsign invalidates the route immediately, even
    // when fetching its replacement fails. Requested aliases cannot override it.
    body["ac"][0]["flight"]="SWR9999";encode();route_http.reply={503,{},"unavailable",0};tick(1990001);
    CHECK(!service.snapshot().route&&!service.snapshot().route_metrics&&service.snapshot().record.last->callsign=="SWR9999");
    // A late route result for a replaced session is never adopted.
    request.session=2;body["ac"][0]["flight"]="SWR2806";encode();request.aircraft=parse_adsb_response(http.next.body,reference::mappings).aircraft.front();
    route_http.respond=[&](const std::string&){current=false;return HttpReply{200,route_json,{},0};};tick(2020001);
    CHECK(!service.snapshot().route&&!service.snapshot().route_metrics);
    route_http.respond={};current=true;request.session=3;route_http.reply={200,route_json,{},0};tick(2050001);
    CHECK(service.snapshot().route&&service.snapshot().route_metrics);
    route_http.reply={404,{}, {},0};tick(3850001);
    CHECK(!service.snapshot().route&&!service.snapshot().route_metrics&&!service.snapshot().route_stale);
    CHECK(files.writes==0);
}
void tracking_service_cases() {
    auto with_iata=route_json;
    with_iata.insert(with_iata.find("\"icao_code\":\"LSZH\""),"\"iata_code\":\"ZRH\",");
    with_iata.insert(with_iata.find("\"icao_code\":\"LSGG\""),"\"iata_code\":\"GVA\",");
    auto airports=parse_route_response(with_iata,"LX2806");
    CHECK(airports&&airports->origin_iata=="ZRH"&&airports->destination_iata=="GVA");
    auto parsed=parse_route_response(route_json,"LX2806");
    CHECK(parsed&&parsed->origin_name=="Zurich Airport"&&parsed->destination_name=="Geneva Airport");
    auto city_route=route_json;
    city_route.replace(city_route.find("\"name\":\"Zurich Airport\""),23,"\"municipality\":\" Zurich \",\"name\":\"Zurich Airport\"");
    auto cities=parse_route_response(city_route,"LX2806");
    CHECK(cities&&cities->origin_name=="Zurich"&&cities->destination_name=="Geneva Airport");
    for(const auto& item:std::vector<std::pair<std::string,std::string>>{{"LGKR","Corfu"},{"LEMD","Madrid"},{"KJFK","New York"},{"EGLL","London Heathrow"},{"EGKK","London Gatwick"}}){
        auto familiar=city_route;familiar.replace(familiar.find("LSZH"),4,item.first);
        auto result=parse_route_response(familiar,"LX2806");
        CHECK(result&&result->origin_name==item.second&&result->origin==item.first);
    }
    for(const std::string& invalid:std::vector<std::string>{"   ",std::string(121,'x'),"bad\\ncity"}){
        auto fallback=route_json;fallback.insert(fallback.find("\"name\""),"\"municipality\":\""+invalid+"\",");
        auto result=parse_route_response(fallback,"LX2806");
        CHECK(result&&result->origin_name=="Zurich Airport");
    }
    CHECK(parsed&&parsed->origin_iata.empty()&&parsed->destination_iata.empty());
    CHECK(parsed&&parsed->origin=="LSZH"&&parsed->destination=="LSGG");
    CHECK(!parse_route_response(route_json,"LX9999"));
    CHECK(!parse_route_response(route_json+"garbage","LX2806"));
    CHECK(!parse_route_response(std::string(16385,'x'),"LX2806"));
    auto broken=route_json;broken.replace(broken.find("47.46"),5,"99.99");
    CHECK(!parse_route_response(broken,"LX2806"));
    RouteHttp rh;rh.reply={200,route_json,{},0};AdsbDbRoutes routes(rh);
    auto current=[] {return true;};routes.begin(0,current);
    CHECK(routes.lookup("LX2806")->origin=="LSZH"&&rh.calls==1);
    CHECK(routes.cached("LX2806",1)->origin=="LSZH"&&rh.calls==1);
    CHECK(!routes.cached("UNKNOWN",1)&&rh.calls==1);
    CHECK(!routes.cached("LX2806",1800000)&&rh.calls==1);
    CHECK(routes.lookup("LX2806")->origin=="LSZH"&&rh.calls==1);
    routes.begin(1800000,current);CHECK(routes.lookup("LX2806")&&rh.calls==2);
    rh.reply={404,{}, {},0};routes.clear();routes.begin(600001,current);
    for(unsigned i=0;i<5;++i)CHECK(!routes.lookup("LX"+std::to_string(i)));
    CHECK(routes.incomplete()&&rh.calls==6);
    routes.begin(600002,current);CHECK(!routes.lookup("LX0")&&rh.calls==6);
    CHECK(!routes.lookup("LX4")&&rh.calls==7&&!routes.incomplete());
    routes.begin(600003,[]{return false;});CHECK(!routes.lookup("LX0")&&routes.incomplete()&&rh.calls==7);
    routes.begin(600004,current);rh.reply={500,{}, {},0};CHECK(!routes.lookup("LX99")&&routes.incomplete());
    routes.begin(630005,current);rh.reply={200,"{}",{},0};CHECK(!routes.lookup("LX99")&&routes.incomplete());
    RouteHttp bounded_http;bounded_http.reply={404,{}, {},0};AdsbDbRoutes bounded_routes(bounded_http,64);
    for(unsigned i=0;i<300;++i){bounded_routes.begin(700000+i,current);CHECK(!bounded_routes.lookup("LX"+std::to_string(i)));CHECK(bounded_routes.cached_entries()<=64);CHECK(!bounded_routes.incomplete());}
    auto bounded_calls=bounded_http.calls;bounded_routes.begin(701000,current);CHECK(!bounded_routes.lookup("LX299")&&bounded_http.calls==bounded_calls);
    CHECK(!bounded_routes.lookup("LX0")&&bounded_http.calls==bounded_calls+1); // evicted routes can be fetched again
    FakeHttp http;http.next={200,aircraft_json,{},0};
    AdsbLolProvider provider(http,reference::mappings);MemoryFiles files;create_library(files);bool mounted=true;
    TrackingService service(provider,routes,files,reference::mappings);
    TrackingRequest request{1,0,"LX2806",{}};
    auto tick=[&](Millis now,bool online=true,bool sleeping=false){service.tick(request,online,true,sleeping,mounted,Layout::compact,now,current);};
    tick(0);CHECK(service.snapshot().record.icao24=="4b1234");
    CHECK(service.snapshot().record.state==TrackingState::tracking);
    const auto retained=service.snapshot().livery.path;CHECK(!retained.empty()&&files.writes==0);
    mounted=false;tick(1);CHECK(service.snapshot().livery.path==retained);
    mounted=true;files.io_error=true;tick(2);CHECK(service.snapshot().record.livery==retained);
    auto count=http.urls.size();tick(29999);CHECK(http.urls.size()==count);
    tick(30000);CHECK(http.urls.back().find("/hex/4b1234")!=std::string::npos);
    tick(30001,false);CHECK(service.snapshot().record.state==TrackingState::stale&&service.snapshot().record.last);
    http.next={200,R"({"ac":[]})",{},0};tick(60000);
    CHECK(service.snapshot().record.icao24=="4b1234"&&service.snapshot().record.last);
    http.next={200,aircraft_json,{},0};tick(90000);
    CHECK(service.snapshot().record.state==TrackingState::tracking);
    tick(120000,true,true);count=http.urls.size();tick(150000,true,true);CHECK(http.urls.size()==count);
    tick(150001,true,false);CHECK(http.urls.size()==count+1);
    request={2,0,"LX2806",{}};bool active=true;
    http.during_get=[&]{active=false;};service.tick(request,true,true,false,false,Layout::compact,160000,[&]{return active;});
    CHECK(!service.snapshot().record.last); // late search result was discarded
    http.during_get={};request={3,0,"",{}};tick(160001);
    CHECK(service.snapshot().record.state==TrackingState::idle&&service.snapshot().record.requested.empty());
    request={4,0,"LX2806",{}};
    http.next={200,R"({"ac":[{"hex":"4b1234","flight":"SWR2806"},{"hex":"4b5678","flight":"SWR2806"}]})",{},0};tick(170000);
    CHECK(service.snapshot().record.candidates.size()==2&&service.snapshot().record.icao24.empty());
    request.choice_revision=1;request.chosen_icao24="4b5678";tick(170001);
    CHECK(service.snapshot().record.icao24=="4b5678");
    CHECK(http.urls.back().find("/hex/4b5678")!=std::string::npos);
    request={5,0,"LX2806",{}};
    http.next={200,R"({"ac":[{"hex":"4b1234","flight":"SWR2806","alt_baro":"ground","gs":0}]})",{},0};
    tick(200000);tick(260000);tick(320000);
    CHECK(service.snapshot().record.state==TrackingState::landed);
    count=http.urls.size();tick(619999);CHECK(http.urls.size()==count&&service.snapshot().record.state==TrackingState::landed);
    tick(620000);CHECK(service.snapshot().record.state==TrackingState::idle);
    CHECK(service.snapshot().livery.path.empty()&&files.writes==0);
    // A matching route cannot cause a premature lock while other candidates remain unchecked.
    RouteHttp fallback_http;
    fallback_http.respond=[&](const std::string& url) {
        if(url.find("LX2806")!=std::string::npos)return HttpReply{200,route_json,{},0};
        if(url.find("SWR11A")!=std::string::npos){auto body=route_json;auto pos=body.find("SWR2806");while(pos!=std::string::npos){body.replace(pos,7,"SWR11A");pos=body.find("SWR2806");}return HttpReply{200,body,{},0};}
        return HttpReply{404,{}, {},0};
    };
    AdsbDbRoutes fallback_routes(fallback_http);FakeHttp search;
    search.during_get=[&] {
        search.next={200,search.urls.back().find("/point/")==std::string::npos?R"({"ac":[]})":
          R"({"ac":[{"hex":"4b0001","flight":"SWR11A"},{"hex":"4b0002","flight":"SWR22A"},{"hex":"4b0003","flight":"SWR33A"},{"hex":"4b0004","flight":"SWR44A"},{"hex":"4b0005","flight":"SWR55A"}]})",{},0};
    };
    AdsbLolProvider search_provider(search,reference::mappings);
    TrackingService fallback(search_provider,fallback_routes,files,reference::mappings);
    request={1,0,"LX2806",{}};
    fallback.tick(request,true,true,false,false,Layout::compact,0,current);
    CHECK(fallback.snapshot().record.icao24.empty()&&fallback_http.calls==4);
    CHECK(fallback.snapshot().record.candidates.size()==1);
    CHECK(fallback.snapshot().record.candidates.front().icao24=="4b0001");
    CHECK(fallback.snapshot().status!="Checking flight routes");
    fallback.tick(request,true,true,false,false,Layout::compact,5000,current);
    CHECK(fallback.snapshot().record.icao24=="4b0001"&&fallback_http.calls==6);
    CHECK(fallback.snapshot().record.last->origin=="LSZH"&&fallback.snapshot().record.last->destination=="LSGG");
    // A confirmed callsign displays immediately even when its route is down.
    for(auto layout:{Layout::compact,Layout::large}){
        FakeHttp direct_http;direct_http.next={200,aircraft_json,{},0};
        AdsbLolProvider direct_provider(direct_http,reference::mappings);
        RouteHttp unavailable;unavailable.reply={503,{},"unavailable",0};AdsbDbRoutes pending_routes(unavailable);
        TrackingService direct(direct_provider,pending_routes,files,reference::mappings);
        TrackingRequest flight{1,0,"SWR2806",{}};
        direct.tick(flight,true,true,false,false,layout,1000,current);
        CHECK(direct.snapshot().record.icao24=="4b1234");
        CHECK(direct.snapshot().record.state==TrackingState::tracking);
        CHECK(direct.snapshot().status=="TRACKING"&&!direct.snapshot().route);
        direct.tick(flight,true,true,false,false,layout,31000,current);
        CHECK(direct.snapshot().record.state==TrackingState::tracking);
        CHECK(direct_http.urls.back().find("/hex/4b1234")!=std::string::npos);
    }
    // A user can select a verified route match before the rest finish.
    request={2,0,"LX2806",{}};
    fallback_routes.clear();fallback.tick(request,true,true,false,false,Layout::compact,10000,current);
    CHECK(fallback.snapshot().record.candidates.size()==1&&fallback.snapshot().record.icao24.empty());
    request.choice_revision=1;request.chosen_icao24="4b0001";
    fallback.tick(request,true,true,false,false,Layout::compact,10001,current);
    CHECK(fallback.snapshot().record.icao24=="4b0001");


}
void private_livery_upload_cases(const std::string& root){
    DirectoryFiles fixtures(root);const auto png=fixtures.read("rgba.png",4096).data;CHECK(!png.empty());
    const auto folder=root+"/private-upload-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(folder);
    DirectoryFiles files(folder);PrivateLiveryImport upload(folder,[](const std::string& code){return code=="C172"||code=="A20N";});
    Millis now=1;unsigned id=0;
    auto send=[&](JsonDocument& d,bool mounted=true){d["id"]=++id;std::string wire;serializeJson(d,wire);JsonDocument response;CHECK(!deserializeJson(response,upload.command(wire,now++,mounted)));return response;};
    auto hex=[](const std::string& bytes){std::string text;for(unsigned char c:bytes){text+="0123456789abcdef"[c>>4];text+="0123456789abcdef"[c&15];}return text;};
    JsonDocument start;start["op"]="private-start";start["type"]="c172";start["registration"]="d-abcd";start["bytes"]=unsigned(png.size());start["width"]=2;start["height"]=2;start["sha256"]=sha256(png);start["replace"]=false;
    auto ready=send(start);CHECK(ready["ok"]==true&&ready["filename"]=="C172_D-ABCD.png"&&upload.active());CHECK(send(start)["ok"]==false);
    JsonDocument chunk;chunk["op"]="private-chunk";chunk["offset"]=1;chunk["hex"]=hex(png);CHECK(send(chunk)["ok"]==false);chunk["offset"]=0;
    const auto good_hex=hex(png);chunk["hex"]="zz";CHECK(send(chunk)["ok"]==false);chunk["hex"]=good_hex;CHECK(send(chunk)["offset"]==png.size());
    JsonDocument finish;finish["op"]="private-finish";auto result=send(finish);CHECK(result["ok"]==true&&result["replaced"]==false&&!upload.active()&&upload.changed()&&!upload.changed());
    const std::string path="custom/liveries/C172_D-ABCD.png";CHECK(files.read(path,4096).data==png);
    Aircraft a;a.type_icao="C172";a.registration="D-ABCD";LiveryLibrary library(files);
    for(auto layout:{Layout::compact,Layout::large})CHECK(library.aircraft(a,layout).path==path);
    CHECK(send(start)["ok"]==false);start["replace"]=true;CHECK(send(start)["ok"]==true);
    auto damaged=png;damaged.back()^=1;chunk["hex"]=hex(damaged);CHECK(send(chunk)["ok"]==true);CHECK(send(finish)["ok"]==false);CHECK(files.read(path,4096).data==png&&!upload.changed());
    // A bad checksum, interruption, expiry or unmount cannot replace old data.
    start["sha256"]=std::string(64,'0');CHECK(send(start)["ok"]==true);chunk["hex"]=good_hex;CHECK(send(chunk)["ok"]==true);CHECK(send(finish)["ok"]==false);CHECK(files.read(path,4096).data==png);
    start["sha256"]=sha256(png);CHECK(send(start)["ok"]==true);CHECK(send(finish)["ok"]==false);
    JsonDocument abort;abort["op"]="private-abort";CHECK(send(abort)["ok"]==true&&!upload.active());CHECK(files.read(path,4096).data==png);
    CHECK(send(start)["ok"]==true);upload.tick(now+60001,true);CHECK(!upload.active()&&files.read(path,4096).data==png);
    CHECK(send(start)["ok"]==true);CHECK(send(chunk,false)["ok"]==false&&!upload.active());CHECK(files.read(path,4096).data==png);
    start["type"]="ZZZZ";CHECK(send(start)["ok"]==false);start["type"]="C172";start["registration"]="../settings";CHECK(send(start)["ok"]==false);start["registration"]="D-ABCD";
    start["path"]="settings";CHECK(send(start)["ok"]==false);start.remove("path");start["bytes"]=4*1024*1024+1;CHECK(send(start)["ok"]==false);start["bytes"]=unsigned(png.size());
    CHECK(send(start)["ok"]==true);CHECK(send(chunk)["ok"]==true);CHECK(send(finish)["ok"]==true&&upload.changed());
    // Preserve the previous picture across a power-loss activation window.
    CHECK(std::rename((folder+"/"+path).c_str(),(folder+"/"+path+".previous").c_str())==0);
    CHECK(library.aircraft(a,Layout::compact).path==path+".previous");
    CHECK(send(start)["ok"]==true);CHECK(files.read(path,4096).data==png);CHECK(send(abort)["ok"]==true);
    CHECK(files.read(path+".upload",4096).status==ReadStatus::missing);
}
void image_cases(const std::string& root) {
    std::ifstream input(root+"/rgba.png",std::ios::binary);
    const std::string png((std::istreambuf_iterator<char>(input)),{});
    { // Private registration artwork works without a manifest on every layout.
        MemoryFiles files;LiveryLibrary library(files);Aircraft a;a.type_icao="a20n";a.registration="hb-aza";
        const std::string path="custom/liveries/A20N_HB-AZA.png";files.files[path]=png;
        for(auto layout:{Layout::compact,Layout::large}){
            auto asset=library.aircraft(a,layout);CHECK(asset.status==LiveryStatus::exact&&asset.version=="private"&&asset.path==path);
            CHECK(asset.bytes==png.size()&&asset.hash==sha256(png));
            auto image=decode_livery(files,library,a,layout,asset,layout==Layout::compact?340:760,240,[]{return true;});
            CHECK(image&&image->pixels[0]==0xff0000ff);
            a.registration="HB-AZB";CHECK(library.aircraft(a,layout).status!=LiveryStatus::exact);a.registration="hb-aza";
        }
        a.type_icao="A20N";CHECK(library.aircraft(a,Layout::compact,false).status==LiveryStatus::unavailable);
        for(const auto* bad:{"", "../HB-AZA", "HB/AZA", "HB\\AZA", "HB:AZA", " HB-AZA", "HB_AZA", "+1501"}){
            a.registration=bad;CHECK(library.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
        }
        a.registration="15+01";files.files["custom/liveries/A20N_15+01.png"]=png;
        CHECK(library.aircraft(a,Layout::compact).status==LiveryStatus::exact);
        a.registration="1501";CHECK(library.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
        a.registration="HB-AZA";a.type_icao="../A";CHECK(library.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
        a.type_icao="A20N";
        for(const auto& invalid:{std::string("not PNG"),png.substr(0,32),std::string(4*1024*1024+1,'x')}){
            files.files[path]=invalid;CHECK(library.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
        }
        auto unsupported=png;unsupported[24]=16;files.files[path]=unsupported;
        CHECK(library.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
        files.files[path]=png;files.files[path][16]=1;CHECK(library.aircraft(a,Layout::compact).status!=LiveryStatus::exact);
    }
    {
        MemoryFiles files;create_library(files,true,false);JsonDocument row,manifest;
        const auto path=std::string("library/generations/v1/");files.files[path+"swr.png"]=png;
        deserializeJson(row,files.files[path+"index.jsonl"]);row["width"]=2;row["height"]=2;row["bytes"]=png.size();row["sha256"]=sha256(png);
        auto index=serialize(row)+"\n";files.files[path+"index.jsonl"]=index;
        deserializeJson(manifest,files.files["library/manifest.json"]);manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);files.files["library/manifest.json"]=serialize(manifest);
        Aircraft aircraft;aircraft.type_icao="A20N";aircraft.airline_icao="SWR";
        const auto measured=compare_livery(files,aircraft,Layout::compact,[]{return true;});
        CHECK(measured.identical&&measured.indexed.cache_bytes>0);
        CHECK(measured.indexed.lookup_bytes<measured.baseline.lookup_bytes);
        CHECK(!compare_livery(files,aircraft,Layout::compact,[]{return false;}).identical);
        LiveryLibrary cached(files,true);CHECK(cached.aircraft(aircraft,Layout::compact).status==LiveryStatus::exact);
        CHECK(cached.cached_index_bytes()>0);cached.invalidate_index();CHECK(cached.cached_index_bytes()==0);
        CHECK(cached.aircraft(aircraft,Layout::compact).status==LiveryStatus::exact);
        files.files[path+"swr.png"]="damaged";CHECK(cached.aircraft(aircraft,Layout::compact).status!=LiveryStatus::exact);
        cached.invalidate_index();files.files[path+"index.jsonl"]="corrupt\n";
        CHECK(cached.aircraft(aircraft,Layout::compact).status==LiveryStatus::invalid&&cached.cached_index_bytes()==0);
    }
    { // A matching hash/IHDR alone does not make an override a decodable PNG.
        MemoryFiles files;create_library(files,true,false);JsonDocument standard,override,manifest;
        CHECK(!deserializeJson(standard,files.files["library/generations/v1/index.jsonl"]));
        const auto prefix=std::string("library/generations/v1/");files.files[prefix+"swr.png"]=png;
        standard["width"]=2;standard["height"]=2;standard["bytes"]=png.size();standard["sha256"]=sha256(png);standard["source_filename"]="A20N_Swiss.png";
        override.set(standard);const auto broken=png_header(2,2);files.files[prefix+"override.png"]=broken;
        override["airline"]="BAW";override["path"]=prefix+"override.png";override["source_filename"]="A20N_HB-AZA.png";override["sha256"]=sha256(broken);override["bytes"]=broken.size();
        auto index=serialize(standard)+"\n"+serialize(override)+"\n";files.files[prefix+"index.jsonl"]=index;
        CHECK(!deserializeJson(manifest,files.files["library/manifest.json"]));manifest["index"]["entries"]=2;manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);files.files["library/manifest.json"]=serialize(manifest);
        LiveryLibrary library(files);Aircraft a;a.type_icao="A20N";a.airline_icao="SWR";
        auto identity=std::make_shared<CatalogIdentity>();identity->registration_airline=true;identity->airline_id="BAW";identity->airline_icao="BAW";identity->livery_filename="A20N_HB-AZA.png";a.catalog=identity;
        auto asset=library.aircraft(a,Layout::compact);CHECK(asset.hash==sha256(broken));
        const auto image=decode_livery(files,library,a,Layout::compact,asset,300,88,[]{return true;});
        CHECK(image&&image->pixels[0]==0xff0000ff&&asset.hash==sha256(png));
        asset=library.aircraft(a,Layout::compact);
        CHECK(decode_livery(files,library,a,Layout::compact,asset,300,88,[]{return true;},LiveryArtwork::exact_only));
        CHECK(asset.status==LiveryStatus::exact&&asset.hash==sha256(png));
        standard["airline"]="*";index=serialize(standard)+"\n";files.files[prefix+"index.jsonl"]=index;
        manifest["index"]["entries"]=1;manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);files.files["library/manifest.json"]=serialize(manifest);
        asset=library.aircraft(a,Layout::compact);CHECK(asset.status==LiveryStatus::silhouette);
        CHECK(!decode_livery(files,library,a,Layout::compact,asset,300,88,[]{return true;},LiveryArtwork::exact_only));
        CHECK(decode_livery(files,library,a,Layout::compact,asset,300,88,[]{return true;}));
        CHECK(a.catalog->livery_filename=="A20N_HB-AZA.png"&&a.airline_icao=="SWR");
        asset=library.aircraft(a,Layout::compact);CHECK(!decode_livery(files,library,a,Layout::compact,asset,300,88,[]{return false;}));
    }
    // Local selection must complete while a provider request has not returned.
    {
        MemoryFiles daily,library;create_library(library,true,false);
        const std::string prefix="library/generations/v1/";
        library.files[prefix+"swr.png"]=png;
        JsonDocument entry;deserializeJson(entry,library.files[prefix+"index.jsonl"]);
        entry["width"]=2;entry["height"]=2;entry["bytes"]=png.size();entry["sha256"]=sha256(png);
        entry["layout"]="large";
        auto index=serialize(entry)+"\n";library.files[prefix+"index.jsonl"]=index;
        JsonDocument manifest;deserializeJson(manifest,library.files["library/manifest.json"]);
        manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);
        library.files["library/manifest.json"]=serialize(manifest);
        FakeHttp http;JsonDocument population;deserializeJson(population,aircraft_json);
        population["ac"][0]["alt_baro"]=2000;
        auto second=population["ac"].add<JsonObject>();
        second["hex"]="4b5678";second["flight"]="RYR123";second["t"]="A20N";
        second["lat"]=47.47;second["lon"]=8.55;second["alt_baro"]=10000;second["seen"]=0;
        http.next.body=serialize(population);AdsbLolProvider provider(http,reference::mappings);
        LocalRouteFixture routes;LiveData* active=nullptr;bool map_wait_checked=false;
        TileLoader waiting_map=[&](unsigned,unsigned,unsigned){
            // Foreground artwork must be ready before tile loading can wait.
            if(!map_wait_checked)CHECK(active&&active->snapshot().image);
            map_wait_checked=true;return std::shared_ptr<const Image>{};
        };
        LiveData live(provider,daily,library,&routes,waiting_map);active=&live;LiveInput first;
        first.location=Position{47.46,8.55};first.online=first.clock_valid=first.storage_ready=true;
        first.layout=Layout::large;first.radar_visible=false;
        first.selected_icao24="4b1234";auto current=[]{return true;};
        live.tick(first,0,current);CHECK(live.snapshot().image&&live.snapshot().selected_icao24==first.selected_icao24);
        CHECK(!live.snapshot().look_outside&&!live.snapshot().look_outside_image);
        CHECK(map_wait_checked);const auto prefetched=live.snapshot().look_outside_image;
        first.radar_visible=true;live.refresh_selection(first,0,current);
        CHECK(live.snapshot().look_outside_image==prefetched); // No decode on entry.
        auto off_radar=first;off_radar.radar_visible=false;live.refresh_selection(off_radar,0,current);
        CHECK(live.snapshot().look_outside_image==prefetched); // Keep one bounded preview warm.

        auto next=first;next.selected_icao24="4b5678";
        live.refresh_selection(next,1,current);
        CHECK(!live.snapshot().image&&!live.snapshot().look_outside_image);
        CHECK(!live.snapshot().look_outside);
        auto disabled=next;disabled.interest.look_outside=false;
        live.refresh_selection(disabled,2,current);CHECK(!live.snapshot().look_outside_image);
        live.refresh_selection(first,3,current);CHECK(!live.snapshot().look_outside_image);
        bool serviced=false;
        http.during_get=[&]{
            live.refresh_selection(next,30001,current);
            CHECK(live.snapshot().selected_icao24==next.selected_icao24&&!live.snapshot().image);
            live.refresh_selection(first,30002,current);
            CHECK(live.snapshot().selected_icao24==first.selected_icao24&&live.snapshot().image);
            CHECK(live.snapshot().image->pixels[0]==0xff0000ff);serviced=true;
        };
        routes.during=[&]{live.refresh_selection(next,30003,current);};
        live.tick(first,30000,current);CHECK(serviced);
        CHECK(live.snapshot().selected_icao24==next.selected_icao24&&!live.snapshot().selected_route);
        const auto requests=http.urls.size();
        next.online=false;live.refresh_selection(next,30003,current);
        CHECK(!live.snapshot().image&&http.urls.size()==requests);
        live.refresh_selection(first,30004,[]{return false;});
        CHECK(live.snapshot().selected_icao24==next.selected_icao24&&!live.snapshot().image);
        auto other_area=first;other_area.location=Position{0,0};
        live.refresh_selection(other_area,30005,current);CHECK(!live.snapshot().image);
        live.refresh_selection(first,30006,current);CHECK(live.snapshot().image);
        auto without_sd=first;without_sd.storage_ready=false;
        live.refresh_selection(without_sd,30007,current);CHECK(!live.snapshot().image);
        CHECK(!live.snapshot().look_outside_image);
        live.refresh_selection(first,30008,current);CHECK(live.snapshot().image);
        CHECK(!live.snapshot().look_outside_image);
        live.refresh_selection(first,67501,current);CHECK(!live.snapshot().look_outside_image);
        // Compact selection reuses one of two bounded prepared images, without
        // new provider calls. Invalidating or expiring the cache decodes afresh.
        http.during_get={};
        auto compact_library=library;
        entry["layout"]="compact";index=serialize(entry)+"\n";
        compact_library.files[prefix+"index.jsonl"]=index;manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);
        compact_library.files["library/manifest.json"]=serialize(manifest);
        LiveData compact(provider,daily,compact_library);auto compact_input=first;compact_input.layout=Layout::compact;
        compact.tick(compact_input,0,current);const auto prepared=compact.snapshot().image;CHECK(prepared);
        const auto calls_before=http.urls.size();auto other_compact=compact_input;other_compact.selected_icao24=next.selected_icao24;
        compact.refresh_selection(other_compact,1,current);CHECK(!compact.snapshot().image);
        compact.refresh_selection(compact_input,2,current);CHECK(compact.snapshot().image==prepared&&http.urls.size()==calls_before);
        compact.invalidate_livery();compact.refresh_selection(compact_input,3,current);CHECK(compact.snapshot().image&&compact.snapshot().image!=prepared);
        const auto refreshed=compact.snapshot().image;
        compact.refresh_selection(other_compact,4,current);compact.refresh_selection(compact_input,60004,current);
        CHECK(compact.snapshot().image&&compact.snapshot().image!=refreshed);
        // A newly eligible aircraft without an exact livery must never inherit
        // the previous candidate's cached artwork; restoring it decodes again.
        http.during_get={};routes.during={};
        population["ac"][0]["alt_baro"]=10000;population["ac"][1]["alt_baro"]=2000;
        http.next.body=serialize(population);live.tick(first,90000,current);
        CHECK(!live.snapshot().look_outside);
        CHECK(!live.snapshot().look_outside_image&&live.snapshot().look_outside_livery.status!=LiveryStatus::exact);
        population["ac"][0]["alt_baro"]=2000;population["ac"][1]["alt_baro"]=10000;
        http.next.body=serialize(population);live.tick(first,120000,current);
        CHECK(!live.snapshot().look_outside);
        CHECK(!live.snapshot().look_outside_image);

    }
    { // Retired secondary previews cannot compete with the selected fallback.
        MemoryFiles daily,library;create_library(library,false,true);
        const std::string prefix="library/generations/v1/";
        library.files[prefix+"silhouette.png"]=png;
        JsonDocument entry;deserializeJson(entry,library.files[prefix+"index.jsonl"]);
        entry["width"]=2;entry["height"]=2;entry["bytes"]=png.size();entry["sha256"]=sha256(png);entry["layout"]="large";
        auto index=serialize(entry)+"\n";library.files[prefix+"index.jsonl"]=index;
        JsonDocument manifest;deserializeJson(manifest,library.files["library/manifest.json"]);
        manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);library.files["library/manifest.json"]=serialize(manifest);
        FakeHttp http;JsonDocument population;deserializeJson(population,aircraft_json);population["ac"][0]["alt_baro"]=2000;http.next.body=serialize(population);
        AdsbLolProvider provider(http,reference::mappings);LiveData live(provider,daily,library,nullptr,{});
        LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=input.storage_ready=true;input.layout=Layout::large;
        live.tick(input,0,[]{return true;});const auto& snapshot=live.snapshot();
        CHECK(snapshot.image&&!snapshot.look_outside_image);
        CHECK(snapshot.livery.status==LiveryStatus::silhouette&&snapshot.look_outside_livery.status!=LiveryStatus::exact);
        CHECK(snapshot.look_outside_livery.hash.empty());
        CHECK(snapshot.image->pixels[0]==0xff0000ff);
    }
    MemoryFiles files;files.files["test.png"]=png;
    LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="test.png";asset.width=asset.height=2;asset.bytes=png.size();asset.hash=sha256(png);
    auto image=decode_png(files,asset,300,88);
    CHECK(image&&image->width==2&&image->height==2);
    CHECK(image->pixels[0]==0xff0000ff&&image->pixels[1]==0x00ff0080);
    CHECK(image->pixels[2]==0xffffff00&&image->pixels[3]==0x0000ffff);
    CHECK(decode_png(files,asset,1,1)->pixels[0]==0xff0000ff);
    CHECK(!decode_png(files,asset,300,88,[]{return false;}));
    files.files["test.png"].back()^=1;CHECK(!decode_png(files,asset,300,88));
    asset.hash=sha256(files.files["test.png"]);CHECK(!decode_png(files,asset,300,88));
    files.files["test.png"]=png;asset.hash=sha256(png);asset.width=3;CHECK(!decode_png(files,asset,300,88));
    asset.width=2;asset.bytes=4*1024*1024+1;CHECK(!decode_png(files,asset,300,88));
    asset.bytes=png.size();files.io_error=true;CHECK(!decode_png(files,asset,300,88));
    CHECK(!allocate_image(801,800)&&!allocate_image(0,10));
}
void route_overview_cases(){
    const Route route{"LSZH","KJFK",{47.458,8.556},{40.641,-73.778}};
    for(const auto& r:std::array<Route,5>{{route,{"LIMC","EDDK",{45.63,8.72},{50.87,7.14}},{"AAAA","BBBB",{0,179},{0,-179}},{"AAAA","BBBB",{80,-90},{80,90}},{"AAAA","BBBB",{47,8},{47.001,8.001}}}})for(unsigned n:{360u,800u}){
        auto viewport=route_viewport(r,n,n,true);CHECK(viewport);
        const auto geometry=great_circle_route(r);CHECK(geometry);
        const double top=n==800?.31:.42,bottom=n==800?.72:.65;
        for(auto p:geometry->points){auto xy=viewport->project(p);CHECK(xy.first>=n*.18-.01&&xy.first<=n*.82+.01&&xy.second>=n*top-.01&&xy.second<=n*bottom+.01);CHECK(std::hypot(xy.first-n/2.,xy.second-n/2.)<n*.46);}
        auto north=viewport->center;north.latitude+=.001;CHECK(viewport->project(north).second<viewport->project(viewport->center).second);
    }
    for(auto r:std::array<Route,5>{{route,{"FACT","FAOR",{-33.9696,18.5972},{-26.1392,28.246}},{"AAAA","BBBB",{0,179},{0,-179}},{"AAAA","BBBB",{80,-90},{80,90}},{"AAAA","BBBB",{47,8},{47.001,8.001}}}}){
        auto geometry=great_circle_route(r);CHECK(geometry);
        for(auto dims:std::array<std::pair<unsigned,unsigned>,2>{{{800,365},{360,164}}}){
            auto v=route_viewport(r,dims.first,dims.second);CHECK(v&&v->zoom<=16);
            for(auto p:geometry->points){auto xy=v->project(p);CHECK(std::isfinite(xy.first)&&std::isfinite(xy.second));CHECK(xy.first>=v->width*.16-0.01&&xy.first<=v->width*.84+0.01&&xy.second>=v->height*.23-0.01&&xy.second<=v->height*.70+0.01);}
        }
    }
    for(const auto& r:std::array<Route,3>{{route,{"EDDB","LSZH",{52.3667,13.5033},{47.4581,8.5555}},{"AAAA","BBBB",{0,179},{0,-179}}}}){
        const Position observed{r.destination_position.latitude+.04,r.destination_position.longitude+.04};
        const auto v=plus_route_viewport(r,observed);CHECK(v&&v->width==1008&&v->height==285);
        for(const auto p:{r.origin_position,r.destination_position,observed}){const auto xy=v->project(p);CHECK(xy.first>=v->width*(70./800)&&xy.first<=v->width*(730./800)&&xy.second>=v->height*(64./428)&&xy.second<=v->height*(328./428));}
        const auto geometry=great_circle_route(r);for(const auto p:geometry->points){const auto xy=v->project(p);CHECK(xy.first>=0&&xy.first<=v->width&&xy.second>=0&&xy.second<=v->height);}
    }
    const Route bent{"AAAA","BBBB",{0,-20},{0,20}};
    const Position via{4,3};
    const auto legs=observed_route_path(bent,via);
    CHECK(legs&&legs->split>0&&legs->split<legs->points.size()-1);
    CHECK(legs->points[legs->split].latitude==via.latitude&&legs->points[legs->split].longitude==via.longitude);
    CHECK(std::abs(legs->remaining_km-distance_km(via,bent.destination_position))<.001);
    CHECK(legs->travelled_km+legs->remaining_km>distance_km(bent.origin_position,bent.destination_position));
    const auto bent_view=route_viewport(bent,800,800,true,via);
    CHECK(bent_view&&!mini_route_position_outside(*bent_view,via));
    for(const auto position:legs->points){
        const auto pixel=bent_view->project(position);
        CHECK(pixel.first>=143.99&&pixel.first<=656.01&&pixel.second>=247.99&&pixel.second<=576.01);
    }
    const auto departed=observed_route_path(bent,bent.origin_position);
    const auto arrived=observed_route_path(bent,bent.destination_position);
    CHECK(departed&&departed->split==0&&departed->travelled_km==0);
    CHECK(arrived&&arrived->split==arrived->points.size()-1&&arrived->remaining_km==0);
    CHECK(!plus_route_viewport({"A","B",{NAN,0},{0,0}},{}));
    CHECK(plus_route_viewport({"A","B",{47,8},{47,8}},{}));
    CHECK(!route_viewport({"A","B",{0,0},{0,0}},640,298));CHECK(!route_viewport(route,0,298));
    MemoryFiles files;unsigned loads=0;auto tile=allocate_image(256,256);std::fill(tile->pixels.get(),tile->pixels.get()+256*256,0x405060ff);
    RouteOverviewService service(files,[&](unsigned,unsigned,unsigned){++loads;return tile;});service.source([]{return "© OpenStreetMap contributors";},[]{return false;});
    Aircraft a;a.icao24="abcdef";a.callsign="SWR14";a.position=great_circle_route(route)->points[40];a.position_age_reference=100000;a.position_seen_seconds=0;
    RouteOverviewInput input{a,route,100000,false,"LX14"};auto current=[]{return true;};
    service.tick(input,Layout::large,1,99999,current,false);CHECK(!service.snapshot().map&&loads==0);
    service.tick(input,Layout::large,1,100000,current);const auto first=service.snapshot().map;
    CHECK(first&&first->loaded==first->expected&&loads>0&&loads<=30);CHECK(first->image->width==800&&first->image->height==365);
    CHECK(service.snapshot().metrics&&std::abs(service.snapshot().metrics->progress-.625)<1e-8);
    service.tick(input,Layout::large,1,110000,current,false);CHECK(service.snapshot().map==first);
    service.tick(input,Layout::large,1,120000,current,true);CHECK(service.snapshot().map==first);
    const auto count=loads;input.aircraft.position=great_circle_route(route)->points[42];input.aircraft.position_age_reference=130000;input.contact=130000;
    service.tick(input,Layout::large,1,130000,current);CHECK(service.snapshot().map==first&&loads==count);CHECK(service.snapshot().metrics->progress>.65);
    service.tick(input,Layout::large,1,190000,current);CHECK(!service.snapshot().metrics&&loads==count);
    input.stale=true;service.tick(input,Layout::large,2,190001,current);CHECK(!service.snapshot().metrics&&loads>count);
    service.tick(std::nullopt,Layout::large,2,190002,current);CHECK(!service.snapshot().map&&service.snapshot().aircraft.icao24.empty());
    service.tick(input,Layout::compact,2,190003,[]{return false;});CHECK(!service.snapshot().map);
    service.tick(input,Layout::compact,2,192004,current);CHECK(service.snapshot().map->image->width==360&&service.snapshot().map->image->height==164);
    input.route.reset();service.tick(input,Layout::compact,2,192005,current);CHECK(!service.snapshot().map&&!service.snapshot().metrics);
    {
        RouteOverviewService plus_service(files,[&](unsigned,unsigned,unsigned){return tile;});
        RouteOverviewInput plus_input{a,route,200000,false,"LX14"};plus_input.aircraft.position=Position{50,-20};
        plus_service.tick(plus_input,Layout::large,1,200000,current,true,true);
        const auto first_plus=plus_service.snapshot().map;CHECK(first_plus&&first_plus->image->width==1008&&first_plus->image->height==285);
        plus_input.aircraft.position=Position{-30,40};
        plus_service.tick(plus_input,Layout::large,1,200001,current,true,true);
        CHECK(plus_service.snapshot().map!=first_plus&&plus_service.snapshot().route);
        auto p=plus_service.snapshot().map->viewport.project(*plus_input.aircraft.position);
        const auto& bounds=plus_service.snapshot().map->viewport;CHECK(p.first>=bounds.width*(70./800)&&p.first<=bounds.width*(730./800)&&p.second>=bounds.height*(64./428)&&p.second<=bounds.height*(328./428));
        plus_input.route->destination_position=Position{NAN,NAN};
        plus_service.tick(plus_input,Layout::large,1,200002,current,true,true);
        CHECK(plus_service.snapshot().route&&!plus_service.snapshot().map&&!plus_service.snapshot().metrics);
    }
    {
        RouteOverviewInput mini_input{a,route,0,false,"LX14"};
        unsigned budget=1;
        RouteOverviewService mini(files,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{
            if(!budget)return {};
            --budget;
            return tile;
        });
        const auto tick=[&](Millis now){mini.tick(mini_input,Layout::large,1,now,current,true,false,true);};
        tick(0);
        const auto partial=mini.snapshot().map;
        CHECK(partial&&partial->loaded==1&&partial->expected>1);
        CHECK(partial->image->pixels[400*800+400]==0x405060ff);
        budget=1;
        tick(249);CHECK(mini.snapshot().map==partial&&budget==1);
        tick(250);CHECK(mini.snapshot().map->loaded==2&&budget==0&&partial->loaded==1);
        tick(500);CHECK(mini.snapshot().map->loaded==2);
        const auto stalled=mini.snapshot().map;
        budget=1;
        tick(2499);CHECK(mini.snapshot().map==stalled&&budget==1);
        tick(2500);CHECK(mini.snapshot().map->loaded==3&&budget==0);
        for(Millis now=2750;mini.snapshot().map->loaded<partial->expected&&now<10000;now+=250){
            budget=1;
            tick(now);
        }
        const auto complete=mini.snapshot().map;
        CHECK(complete->loaded==partial->expected);
        RecentRouteMap recent;
        recent.remember(route,complete,1,10000);
        recent.expire(9999); // The main loop sampled time before the worker published.
        CHECK(recent.find(route,1,10001)==complete);
        CHECK(!recent.find(route,2,10001));
        auto changed_route=route;
        changed_route.destination_position.latitude+=.01;
        CHECK(!recent.find(changed_route,1,10001));
        CHECK(!recent.find(route,1,130000));
        recent.expire(130000);
        CHECK(!recent.find(route,1,10001));
        recent.remember(route,complete,1,10000);
        mini.tick(std::nullopt,Layout::large,1,10001,current);
        CHECK(!mini.snapshot().map);
        budget=1;
        mini.tick(mini_input,Layout::large,1,10002,current,true,false,true,recent.find(route,1,10002));
        CHECK(mini.snapshot().map==complete&&budget==1);
        RouteOverviewService late_cache(files,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{
            if(!budget)return {};
            --budget;
            return tile;
        });
        budget=0;
        late_cache.tick(mini_input,Layout::large,1,10001,current,true,false,true);
        CHECK(late_cache.snapshot().map&&!late_cache.snapshot().map->loaded);
        budget=1;
        late_cache.tick(mini_input,Layout::large,1,10002,current,true,false,true,complete);
        CHECK(late_cache.snapshot().map==complete&&budget==1);
    }
    CHECK(files.writes==0);
    for(auto layout:{Layout::compact,Layout::large}){
        auto rejected=input;rejected.route=Route{"OTHH","YMML",{25.273,51.608},{-37.673,144.843}};
        rejected.aircraft.position=Position{64.14,-21.94};rejected.aircraft.heading_degrees=90;rejected.aircraft.speed_kt=450;
        const auto requests_before=loads;
        service.tick(rejected,layout,3,200000,current);
        CHECK(!service.snapshot().route&&!service.snapshot().map&&!service.snapshot().metrics&&loads==requests_before);
        CHECK(service.snapshot().aircraft.icao24==rejected.aircraft.icao24);
        unsigned budget=0,downloads=0;
        RouteOverviewService rotating(files,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{if(!budget)return {};--budget;++downloads;return tile;});
        input.route=route;
        budget=1;rotating.tick(input,layout,1,0,current,true);
        CHECK(rotating.snapshot().map&&rotating.snapshot().map->loaded==1);
        for(unsigned pass=1;pass<=30&&rotating.snapshot().map->loaded<rotating.snapshot().map->expected;++pass){
            budget=1;rotating.tick(input,layout,1,pass*2000,current,false);
        }
        const auto ready=rotating.snapshot().map;const auto count=downloads;
        CHECK(ready&&ready->loaded==ready->expected&&ready->loaded>1);
        rotating.tick(input,layout,1,70000,current,false);
        rotating.tick(input,layout,1,80000,current,true);
        CHECK(rotating.snapshot().map==ready&&downloads==count);
    }
}
void map_cases(const std::string& root){
    // One fresh tile per worker pass, with no retained compressed tiles: partial
    // frames must still converge, rather than losing coverage after eviction.
    for(auto layout:{Layout::compact,Layout::large}){
        MemoryFiles empty;unsigned budget=0,calls=0;std::string source="test source";
        auto tile=allocate_image(256,256);std::fill(tile->pixels.get(),tile->pixels.get()+256*256,0x405060ff);
        OfflineMap incremental(empty,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{++calls;if(!budget)return {};--budget;return tile;});
        incremental.source([&]{return source;},[]{return false;});
        for(bool route_map:{false,true}){
            std::shared_ptr<const MapFrame> previous;
            for(unsigned pass=0;pass<30;++pass){
                budget=1;const auto before=previous?previous->loaded:0;
                const Route route{"LSZH","KJFK",{47.458,8.556},{40.641,-73.778}};
                auto frame=route_map?incremental.render_route(route,layout,pass,[]{return true;},previous):
                    incremental.render({47.46,8.55},layout,100,pass,[]{return true;},previous);
                CHECK(frame&&frame->loaded==before+1);CHECK(!previous||previous->loaded==before);
                CHECK(frame->image!= (previous?previous->image:nullptr));previous=frame;
                if(frame->loaded==frame->expected)break;
            }
            CHECK(previous&&previous->loaded==previous->expected&&previous->loaded>1);
            CHECK(!incremental.render({47.46,8.55},layout,100,100,[]{return false;},previous));
        }
        // Provider changes cannot carry painted tiles into another map style.
        budget=1;auto partial=incremental.render({47.46,8.55},layout,100,200,[]{return true;});
        source="different source";budget=1;
        auto replaced=incremental.render({47.46,8.55},layout,100,201,[]{return true;},partial);
        CHECK(replaced&&replaced->loaded==1&&partial->loaded==1&&calls>0);
        budget=1;auto moved=incremental.render({48,9},layout,100,202,[]{return true;},replaced);
        CHECK(moved&&moved->loaded==1);
        FakeHttp http;AdsbLolProvider provider(http,reference::mappings);unsigned radar_loads=0;
        LiveData live(provider,empty,empty,nullptr,[&](unsigned,unsigned,unsigned){++radar_loads;return tile;});
        LiveInput input;input.layout=layout;input.location=Position{47.46,8.55};input.radar_visible=true;
        live.tick(input,0,[]{return true;});const auto ready=live.snapshot().radar_map;const auto loaded=radar_loads;
        CHECK(ready&&ready->loaded==ready->expected);
        input.radar_visible=false;live.tick(input,5000,[]{return true;});
        input.radar_visible=true;live.tick(input,10000,[]{return true;});
        CHECK(live.snapshot().radar_map==ready&&radar_loads==loaded);
    }
    for(auto center:{Position{47.46,8.55},Position{0,179.9},Position{85,0},Position{-85,-179.9}}){
        auto v=map_viewport(center,300,164,100);auto xy=v.project(center);
        CHECK(std::abs(xy.first-150)<0.001&&std::abs(xy.second-82)<0.001);
        CHECK(v.zoom<=16&&v.source_width>0&&v.source_height>0);
    }
    auto crossing=map_viewport({0,179.9},300,164,100).project({0,-179.9});CHECK(crossing.first>150&&crossing.first<300);
    auto near=map_viewport({47.46,8.55},300,164,25).project({47.46,8.56});
    auto far=map_viewport({47.46,8.55},300,164,100).project({47.46,8.56});
    CHECK(near.first>far.first&&far.first>150);
    DirectoryFiles files(root+"/fixture-map");OfflineMap map(files);auto current=[]{return true;};
    auto frame=map.render({0,179.9},Layout::compact,500,1234,current);
    CHECK(frame&&frame->loaded==frame->expected&&frame->loaded==2);
    CHECK(frame->viewport.width==360&&frame->position_at==1234&&frame->attribution=="Synthetic test map");
    CHECK(frame->image->pixels[180*360+180]!=0x10272bffu);
    auto large=map.render({0,0},Layout::large,100,4567,current);
    CHECK(large&&large->viewport.width==800&&large->viewport.height==800&&large->loaded);
    for(unsigned radius:{1u,2u,5u,10u,20u,25u,30u,40u,50u,75u,100u}){
        auto radar=map.render({0,0},Layout::compact,2*radius,0,current);
        CHECK(radar&&radar->span_km==2*radius&&radar->image->width==360&&radar->image->height==360);
        auto center=radar->viewport.project({0,0});CHECK(std::abs(center.first-180)<0.001&&std::abs(center.second-180)<0.001);
    }
    CHECK(!map.render({0,0},Layout::compact,25,0,[]{return false;}));
    CHECK(!map.render({91,0},Layout::compact,25,0,current));
    CHECK(!map.render({0,0},Layout::compact,51,0,current));
    MemoryFiles empty;OfflineMap missing(empty);frame=missing.render({0,0},Layout::compact,25,0,current);
    CHECK(frame&&frame->loaded==0&&frame->status=="Install offline map pack");
    empty.files["maps/manifest.json"]=R"({"schema":1,"version":"../escape","min_zoom":0,"max_zoom":16,"attribution":"bad"})";
    CHECK(missing.render({0,0},Layout::compact,25,0,current)->loaded==0);
    // A valid manifest must not turn tampered tile data into displayed geography.
    empty.files["maps/manifest.json"]=files.read("maps/manifest.json",4096).data;
    const std::string tile="maps/generations/test/0/0/0";
    empty.files[tile+".json"]=files.read(tile+".json",512).data;
    empty.files[tile+".png"]=files.read(tile+".png",512*1024).data;
    CHECK(missing.render({0,0},Layout::compact,25,0,current)->loaded==1);
    auto original_manifest=empty.files["maps/manifest.json"];
    JsonDocument parent_manifest;CHECK(!deserializeJson(parent_manifest,original_manifest));parent_manifest["max_zoom"]=1;
    empty.files["maps/manifest.json"].clear();serializeJson(parent_manifest,empty.files["maps/manifest.json"]);
    auto fallback=missing.render({0,0},Layout::compact,25,0,current);
    CHECK(fallback&&fallback->viewport.zoom==1&&fallback->loaded==fallback->expected&&fallback->loaded==4);
    CHECK(fallback->image->pixels[180*360+180]!=0x10272bffu);
    empty.files["maps/manifest.json"]=original_manifest;
    empty.files[tile+".png"].back()^=1;
    auto corrupt=missing.render({0,0},Layout::compact,25,0,current);
    CHECK(corrupt&&corrupt->loaded==0&&corrupt->expected==1&&corrupt->status=="Map coverage 0/1");

    const Route polar{"EGLL","NZAA",{51.47,-.454},{-37.008,174.792}};
    unsigned requests=0;
    bool can_download=true;
    OfflineMap compact(empty,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{++requests;return {};});
    compact.source([]{return "(c) OpenStreetMap contributors";},[]{return false;},[&]{return can_download;});
    auto pending=compact.render_round_route(polar,Layout::compact,0,current);
    CHECK(pending&&pending->loading&&pending->loaded==0&&requests>0);
    can_download=false;
    auto unavailable=compact.render_round_route(polar,Layout::compact,1,current,pending);
    CHECK(unavailable&&!unavailable->loading&&unavailable->loaded==0);
    CHECK(pending->viewport.zoom==0);
    empty.files[tile+".png"]=files.read(tile+".png",512*1024).data;
    requests=0;
    auto cached=compact.render_round_route(polar,Layout::compact,2,current);
    CHECK(cached&&cached->loaded==cached->expected&&cached->loaded>0&&!cached->loading&&requests==0);
}
void map_cache_cases(const std::string& root){
    DirectoryFiles fixtures(root);
    std::string tile;
    for(unsigned depth:{1u,2u,4u,8u}){
        tile=fixtures.read("palette-"+std::to_string(depth)+".png",512*1024).data;CHECK(!tile.empty());
        MemoryFiles f;f.files["tile.png"]=tile;
        LiveryResult a;a.status=LiveryStatus::exact;a.path="tile.png";a.bytes=tile.size();a.hash=sha256(tile);a.width=a.height=256;
        CHECK(!decode_png(f,a,256,256)); // Livery contract stays canonical.
        auto image=decode_png(f,a,256,256,{},true);CHECK(image);
        CHECK(image->pixels[0]==0x0a141eff);
        if(depth<8)CHECK(image->pixels[1]==0x646e7880);
    }
    struct MapHttp:HttpTransport{
        unsigned calls=0;HttpReply reply;std::string url;
        HttpReply get(const std::string& u,std::size_t limit)override{CHECK(limit==512*1024);++calls;url=u;return reply;}
    } http;
    http.reply={200,tile,{},0};MemoryFiles files;MapCache cache(files,http);
    constexpr std::uint64_t utc=1800000000,week=604800;
    cache.begin(utc,0,true,[]{return false;});CHECK(!cache.tile(2,1,1)&&http.calls==0);
    cache.begin(utc,0,false,[]{return true;});CHECK(!cache.tile(2,1,1)&&http.calls==0);
    cache.begin(0,0,true,[]{return true;});CHECK(!cache.tile(2,1,1)&&http.calls==0);
    cache.begin(utc,0,true,[]{return true;});CHECK(!cache.tile(17,1,1)&&!cache.tile(2,4,0)&&http.calls==0);
    CHECK(cache.tile(2,1,1)&&http.calls==1&&http.url=="https://tile.openstreetmap.org/2/1/1.png");
    CHECK(cache.tile(2,1,1)&&http.calls==1&&cache.sd_hits()==1&&cache.sd_writes()==1);
    CHECK(!cache.tile(2,1,2)&&http.calls==1);
    cache.begin_cached(utc,250,true);
    CHECK(cache.tile(2,1,1)&&!cache.tile(2,1,2)&&http.calls==1&&cache.sd_writes()==1);
    MapCache restored(files,http);restored.begin(utc+week-1,100,true,[]{return true;});CHECK(restored.tile(2,1,1)&&http.calls==1);
    restored.begin(utc+week+1,200,true,[]{return false;});CHECK(restored.tile(2,1,1)&&http.calls==1);
    auto saved=files.files;
    http.reply={200,"broken PNG",{},0};restored.begin(utc+week+1,300,true,[]{return true;});
    CHECK(restored.tile(2,1,1)&&http.calls==2&&files.files==saved);
    restored.begin(utc+week+1,301,true,[]{return true;});CHECK(!restored.tile(2,1,2)&&http.calls==2);
    http.reply={200,tile,{},0};restored.begin(utc+week+1,300301,true,[]{return true;});CHECK(restored.tile(2,1,1)&&http.calls==3);
    MemoryFiles failed;failed.cut_write=10;MapCache failure(failed,http);failure.begin(utc,0,true,[]{return true;});CHECK(!failure.tile(0,0,0));
    MemoryFiles full;AtomicStore store(full);for(unsigned i=0;i<256;++i)CHECK(store.save("tile-8-"+std::to_string(i)+"-0",std::to_string(utc)+"\n"+tile,512*1024+32));
    MapCache limited(full,http);unsigned before=http.calls;limited.begin(utc+1,0,true,[]{return true;});CHECK(!limited.tile(8,0,1)&&http.calls==before);
    limited.begin(utc+week+1,300001,true,[]{return true;});CHECK(limited.tile(8,0,1)&&http.calls==before+1);
    // A visible Mini route polls one asynchronous tile without entering provider backoff.
    struct PendingTileHttp : HttpTransport {
        unsigned polls=0;
        std::string tile;
        HttpReply get(const std::string&,std::size_t)override{CHECK(false);return {};}
        HttpReply get_background(const std::string&,std::size_t)override{
            if(++polls==1){HttpReply waiting;waiting.pending=true;return waiting;}
            return {200,tile,{},0};
        }
    } asynchronous;
    asynchronous.tile=tile;
    MemoryFiles route_files;
    MapCache route_cache(route_files,asynchronous);
    route_cache.begin(utc,0,true,[]{return true;},true);
    CHECK(!route_cache.tile(2,1,1)&&!route_cache.tile(2,1,2)&&asynchronous.polls==1&&route_cache.last_error().empty());
    route_cache.begin(utc,250,true,[]{return true;},true);
    CHECK(route_cache.tile(2,1,1)&&asynchronous.polls==2&&route_cache.downloaded()==1);
    // Dynamic maps also render with no manual map manifest at a new location.
    MemoryFiles empty;auto image=cache.tile(2,1,1);CHECK(image);
    OfflineMap online(empty,[&](unsigned,unsigned,unsigned){return image;});
    auto frame=online.render({47.46,8.55},Layout::large,50,0,[]{return true;});
    CHECK(frame&&frame->expected>0&&frame->loaded==frame->expected&&frame->attribution.find("OpenStreetMap")!=std::string::npos);
}

void livery_image_cache_cases(){
    LiveryImageCache cache;cache.configure(true);LiveryResult asset;asset.status=LiveryStatus::exact;asset.hash="verified";
    auto image=allocate_image(640,180);CHECK(image);cache.store({"first",asset,image,0});
    CHECK(cache.get("first",600001)->image==image); // No minute expiry on Plus.
    for(unsigned i=0;i<20;++i){cache.store({"key"+std::to_string(i),asset,image,1},"first");CHECK(cache.metrics().bytes<=LiveryImageCache::plus_budget&&cache.metrics().entries<=LiveryImageCache::plus_entries);}
    CHECK(cache.contains("first",600001)&&cache.metrics().evictions>0);
    auto large=allocate_image(1280,720,true);CHECK(large);cache.store({"large",asset,large,2});CHECK(cache.metrics().bytes<=LiveryImageCache::plus_budget);
    cache.store({"missing",{},nullptr,0});CHECK(cache.contains("missing",59999)&&!cache.contains("missing",60000));
    cache.clear();CHECK(!cache.contains("first",600001)&&cache.metrics().bytes==0);
    cache.configure(false);cache.store({"a",asset,image,0});cache.store({"b",asset,image,0});CHECK(cache.get("a",1));cache.store({"c",asset,image,1});CHECK(!cache.contains("b",1)&&cache.contains("a",1));CHECK(!cache.contains("a",60000));
}
void foreground_livery_priority_cases(const std::string& root){
    // A private paint must never leak to another registration via prefetch or
    // the selected-image cache, even with identical aircraft type/operator.
    for(unsigned device=0;device<3;++device){
        MemoryFiles local,days;DirectoryFiles fixture(root);const auto png=fixture.read("rgba.png",4096).data;
        local.files["custom/liveries/A20N_HB-ONE.png"]=png;
        JsonDocument traffic;CHECK(!deserializeJson(traffic,aircraft_json));auto first=traffic["ac"][0].as<JsonObject>();first["r"]="HB-ONE";
        auto second=traffic["ac"].as<JsonArray>().add<JsonObject>();CHECK(second.set(first));second["hex"]="4b5678";second["r"]="HB-TWO";
        FakeHttp http;http.next.body=serialize(traffic);AdsbLolProvider provider(http,reference::mappings);LiveData live(provider,days,local);
        LiveInput input;input.location=Position{47.46,8.55};input.layout=device?Layout::large:Layout::compact;
        input.online=input.clock_valid=input.storage_ready=true;input.plus_dashboard=device==2;input.round_details=device!=2;input.selected_icao24="4b1234";
        live.tick(input,0,[]{return true;});CHECK(live.snapshot().image&&live.snapshot().livery.version=="private");
        input.selected_icao24="4b5678";live.refresh_selection(input,1000,[]{return true;});
        CHECK(live.snapshot().selected_icao24=="4b5678"&&!live.snapshot().image&&live.snapshot().livery.version!="private");
    }

    MemoryFiles files,daily;create_library(files,true,false);DirectoryFiles fixtures(root);const auto png=fixtures.read("rgba.png",512*1024).data;
    JsonDocument row,manifest;CHECK(!deserializeJson(row,files.files["library/generations/v1/index.jsonl"]));const auto path=row["path"].as<std::string>();
    row["layout"]="large";row["width"]=row["height"]=2;row["bytes"]=png.size();row["sha256"]=sha256(png);files.files[path]=png;
    const auto index=serialize(row)+"\n";files.files["library/generations/v1/index.jsonl"]=index;
    CHECK(!deserializeJson(manifest,files.files["library/manifest.json"]));manifest["index"]["bytes"]=index.size();manifest["index"]["entries"]=1;manifest["index"]["sha256"]=sha256(index);files.files["library/manifest.json"]=serialize(manifest);
    FakeHttp http;http.next.body=aircraft_json;AdsbLolProvider provider(http,reference::mappings);bool published=false;unsigned tiles=0,events=0;
    auto tile=allocate_image(256,256);std::fill_n(tile->pixels.get(),256*256,0x405060ff);
    LiveData live(provider,daily,files,nullptr,[&](unsigned,unsigned,unsigned){CHECK(published);++tiles;return tile;});
    live.selection_ready=[&](const LiveInput&){if(!live.snapshot().image||live.snapshot().selected_icao24!="4b1234")std::cerr<<"Priority event id="<<live.snapshot().selected_icao24<<" status="<<unsigned(live.snapshot().livery.status)<<" path="<<live.snapshot().livery.path<<"\n";CHECK(live.snapshot().image&&live.snapshot().selected_icao24=="4b1234");published=true;++events;};
    LiveInput input;input.location=Position{47.46,8.55};input.layout=Layout::large;input.online=input.clock_valid=input.storage_ready=input.plus_dashboard=true;input.show_airports=false;
    live.tick(input,0,[]{return true;});CHECK(published&&events==1&&tiles>0);
    const auto image=live.snapshot().image;live.tick(input,1000,[]{return true;});CHECK(live.snapshot().image==image&&events==1);
    // A cached neighbour must survive beyond one minute and be usable even
    // when its PNG cannot be reopened; invalidation must discard that image.
    JsonDocument population;CHECK(!deserializeJson(population,aircraft_json));
    auto second=population["ac"].as<JsonArray>().add<JsonObject>();CHECK(second.set(population["ac"][0].as<JsonObject>()));
    second["hex"]="4b5678";second["t"]="B738";second["flight"]="DLH123";second["r"]="";
    row["type"]="B738";row["airline"]="DLH";const auto expanded=index+serialize(row)+"\n";
    files.files["library/generations/v1/index.jsonl"]=expanded;manifest["index"]["entries"]=2;manifest["index"]["bytes"]=expanded.size();manifest["index"]["sha256"]=sha256(expanded);files.files["library/manifest.json"]=serialize(manifest);
    http.next.body=serialize(population);LiveData prepared(provider,daily,files);auto next=input;next.selected_icao24="4b1234";
    bool neighbour_published=false;
    prepared.selection_ready=[&](const LiveInput&){for(const auto& ready:prepared.snapshot().detail_images)if(ready.aircraft.aircraft.icao24=="4b5678"&&ready.image)neighbour_published=true;};
    prepared.tick(next,100000,[]{return true;});CHECK(prepared.snapshot().livery_cache_metrics.prefetched==1);
    CHECK(neighbour_published&&prepared.snapshot().livery_cache_metrics.ui_ready==2);
    MemoryFiles mini_files=files;LiveData mini_prepared(provider,daily,mini_files);auto mini_input=next;mini_input.plus_dashboard=false;mini_input.round_details=true;
    mini_prepared.tick(mini_input,110000,[]{return true;});
    CHECK(mini_prepared.snapshot().livery_cache_metrics.prefetched==1&&mini_prepared.snapshot().livery_cache_metrics.ui_ready==2);
    mini_files.files[path]="unavailable";mini_input.selected_icao24="4b5678";
    mini_prepared.refresh_selection(mini_input,180001,[]{return true;});
    CHECK(mini_prepared.snapshot().image&&mini_prepared.snapshot().selected_icao24=="4b5678"&&mini_prepared.snapshot().livery_cache_metrics.hits>0);
    // Route HTTPS stays pending: no synchronous get and no loss of the image.
    struct PendingRouteHttp final:HttpTransport{
        bool complete=false;unsigned polls=0;
        HttpReply get(const std::string&,std::size_t)override{CHECK(false);return {};}
        HttpReply get_background(const std::string&,std::size_t)override{++polls;if(complete)return {200,route_json,{},0};HttpReply pending;pending.pending=true;return pending;}
    } route_http;
    AdsbDbRoutes pending_routes(route_http,16,true);pending_routes.begin(200000,[]{return true;});
    LiveData waiting(provider,daily,files,&pending_routes);auto waiting_input=input;waiting_input.selected_icao24="4b1234";
    bool image_before_route=false;waiting.selection_ready=[&](const LiveInput&){if(waiting.snapshot().image&&!waiting.snapshot().selected_route)image_before_route=true;};
    waiting.tick(waiting_input,200000,[]{return true;});CHECK(image_before_route&&waiting.snapshot().image&&!waiting.snapshot().selected_route&&pending_routes.pending());
    CHECK(pending_routes.cached_entries()==0); // A pending reply is not a cached missing route.
    // Repeated pending polls must not exhaust the request budget or wait for another full tick.
    waiting_input.plus_dashboard=true;
    for(Millis t=200101;t<201000;t+=101)waiting.refresh_selection(waiting_input,t,[]{return true;});
    CHECK(route_http.polls>4);
    route_http.complete=true;waiting.refresh_selection(waiting_input,201100,[]{return true;});
    CHECK(waiting.snapshot().selected_route&&waiting.snapshot().image&&!pending_routes.pending());
    const auto image_with_route=waiting.snapshot().image;pending_routes.begin(200201,[]{return true;});waiting.refresh_selection(waiting_input,200201,[]{return true;});CHECK(waiting.snapshot().image==image_with_route);

    files.unreadable_path=path;const auto calls=http.urls.size();next.selected_icao24="4b5678";
    prepared.refresh_selection(next,170001,[]{return true;});CHECK(prepared.snapshot().selected_icao24=="4b5678"&&prepared.snapshot().image);CHECK(http.urls.size()==calls);
    CHECK(prepared.snapshot().livery_cache_metrics.hits>0);prepared.invalidate_livery();prepared.refresh_selection(next,170002,[]{return true;});CHECK(!prepared.snapshot().image);
}

void statistics_operator_logo_cases(const std::string& root){
    MemoryFiles files,daily;create_library(files,true,false);DirectoryFiles fixtures(root);const auto png=fixtures.read("palette-8.png",512*1024).data;
    JsonDocument row,manifest;CHECK(!deserializeJson(row,files.files["library/generations/v1/index.jsonl"]));const auto path=row["path"].as<std::string>();
    row["type"]="LOGO";row["airline"]="SWR";row["layout"]="large";row["asset_type"]="airline_logo";row["review_status"]="cleared";
    row["width"]=row["height"]=256;row["bytes"]=png.size();row["sha256"]=sha256(png);files.files[path]=png;
    const auto index=serialize(row)+"\n";files.files["library/generations/v1/index.jsonl"]=index;
    CHECK(!deserializeJson(manifest,files.files["library/manifest.json"]));manifest["index"]["bytes"]=index.size();manifest["index"]["entries"]=1;manifest["index"]["sha256"]=sha256(index);files.files["library/manifest.json"]=serialize(manifest);
    FakeHttp http;AdsbLolProvider provider(http,reference::mappings);LiveData live(provider,daily,files);
    LiveInput input;input.location=Position{47.46,8.55};input.plus_dashboard=input.storage_ready=true;input.statistics_tail_logo=false;
    input.statistics_request.kind=3;input.statistics_request.tab=0;StatisticsRow airline;airline.key="swiss-stable-operator-id";airline.code="SWR";airline.name="Swiss";
    auto identity=std::make_shared<CatalogIdentity>();identity->airline_id=airline.key;identity->airline_icao="SWR";airline.aircraft.catalog=identity;input.statistics_request.rows.push_back(airline);
    live.tick(input,0,[]{return true;});CHECK(live.snapshot().statistics_assets.size()==1);
    CHECK(live.snapshot().statistics_assets[0].image&&live.snapshot().statistics_assets[0].preview_state=="ready");
    const auto ready=live.snapshot().statistics_assets[0].image;const auto loads=live.snapshot().statistics_preview_metrics.loads;
    input.statistics_request.kind=0;live.tick(input,1,[]{return true;});
    input.statistics_request.kind=3;live.tick(input,2,[]{return true;});
    CHECK(live.snapshot().statistics_assets.size()==1&&live.snapshot().statistics_assets[0].image==ready);
    CHECK(live.snapshot().statistics_preview_metrics.loads==loads);
    auto different=std::make_shared<CatalogIdentity>();different->airline_id="OAW";different->airline_icao="OAW";different->airline_name="Helvetic Airways";
    airline.key="OAW";airline.name=different->airline_name;airline.aircraft.catalog=different;airline.aircraft.airline_icao="SWR";
    input.statistics_request.rows={airline};live.tick(input,2000,[]{return true;});
    CHECK(live.snapshot().statistics_assets.size()==1&&!live.snapshot().statistics_assets[0].image);
    // Replay existing SD observations with SWISS callsigns. Counts are grouped
    // by the persisted operator; only the presentation code is corrected.
    DirectoryFiles catalog(root+"/fixture-catalog");MemoryFiles observations;TodayStore stored(observations);
    CHECK(stored.begin_day("2026-11-03"));
    Aircraft leased;leased.icao24="4b0001";leased.registration="HB-TST";leased.callsign="SWR42A";leased.airline_icao="SWR";leased.catalog=different;
    Aircraft swiss=leased;swiss.icao24="4b0002";swiss.registration="HB-SWR";swiss.catalog=identity;
    CHECK(stored.observe({{leased,1,0},{swiss,2,0}}));
    LiveData replay(provider,observations,catalog);LiveInput replay_input;replay_input.plus_dashboard=replay_input.storage_ready=replay_input.clock_valid=true;replay_input.local_day="2026-11-03";
    replay.tick(replay_input,0,[]{return true;});const auto& today=replay.snapshot().today;
    CHECK(today.unique_aircraft==2&&today.airlines.size()==2);
    const auto operated=std::find_if(today.airlines.begin(),today.airlines.end(),[](const auto& rank){return rank.identity=="OAW";});
    CHECK(operated!=today.airlines.end()&&operated->code=="OAW"&&operated->count==1&&operated->name=="Helvetic Airways");
    TodaySummary raw;CHECK(stored.summary(raw));const auto unmodified=std::find_if(raw.airlines.begin(),raw.airlines.end(),[](const auto& rank){return rank.identity=="OAW";});
    CHECK(unmodified!=raw.airlines.end()&&unmodified->code=="SWR");

}

void sparse_livery_index_cases(){
    MemoryFiles memory;create_library(memory,true,false);const std::string path="library/generations/v1/index.jsonl";
    JsonDocument row,manifest;CHECK(!deserializeJson(row,memory.files[path]));
    std::string index=memory.files[path];
    for(unsigned i=0;i<7000;++i){char type[5];std::snprintf(type,sizeof(type),"%04X",i);row["type"]=type;index+=serialize(row)+"\n";}
    CHECK(index.size()>1024*1024&&index.size()<8*1024*1024);memory.files[path]=index;
    CHECK(!deserializeJson(manifest,memory.files["library/manifest.json"]));manifest["index"]["bytes"]=index.size();manifest["index"]["sha256"]=sha256(index);manifest["index"]["entries"]=7001;memory.files["library/manifest.json"]=serialize(manifest);
    struct Counting:Files{
        MemoryFiles& source;std::size_t bytes=0,seeks=0;explicit Counting(MemoryFiles& m):source(m){}
        struct Input:Reader{Counting& owner;std::unique_ptr<Reader> input;Input(Counting& o,std::unique_ptr<Reader> in):owner(o),input(std::move(in)){}int read(char* p,std::size_t n)override{auto result=input->read(p,n);if(result>0)owner.bytes+=result;return result;}bool seek(std::size_t n)override{++owner.seeks;return input->seek(n);}};
        Blob read(const std::string& p,std::size_t n)override{return source.read(p,n);}std::unique_ptr<Reader> open(const std::string& p)override{auto in=source.open(p);if(p.find("index.jsonl")!=std::string::npos&&in)return std::make_unique<Input>(*this,std::move(in));return in;}
        bool write_sync(const std::string& p,const std::string& s)override{return source.write_sync(p,s);}bool remove(const std::string& p)override{return source.remove(p);}bool list(std::vector<std::string>& v)override{return source.list(v);}
    } files(memory);
    LiveryLibrary library(files,true);auto first=library.lookup("A20N","SWR",Layout::compact);CHECK(first.status==LiveryStatus::exact);
    CHECK(files.bytes>=index.size()&&library.cached_index_bytes()>0&&library.cached_index_bytes()<index.size());
    files.bytes=files.seeks=0;auto second=library.lookup("A20N","SWR",Layout::compact);
    CHECK(second.status==LiveryStatus::exact&&second.hash==first.hash&&files.bytes<4096&&files.seeks>0);
    auto& damaged=memory.files[path];auto found=damaged.find("A20N");CHECK(found!=std::string::npos);damaged[found]='B';
    CHECK(library.lookup("A20N","SWR",Layout::compact).status==LiveryStatus::invalid);
}

void proximity_reopen_cases(){
    const Position home{47.46,8.55};
    const auto radar=map_viewport(home,800,800,100);
    CHECK(mini_proximity_fits(radar,home,{47.49,8.57}));
    CHECK(!mini_proximity_fits(radar,home,{48.10,9.52}));
    CHECK(!mini_proximity_fits(map_viewport(home,360,360,100),home,home));
    FakeHttp http;http.next.body=aircraft_json;AdsbLolProvider provider(http,reference::mappings);
    MemoryFiles daily,library;create_library(library);unsigned tiles=0;
    auto tile=allocate_image(256,256);std::fill_n(tile->pixels.get(),256*256,0x405060ff);
    LiveData live(provider,daily,library,nullptr,[&](unsigned,unsigned,unsigned){++tiles;return tile;});
    LiveInput input;input.location=Position{47.46,8.55};input.online=input.clock_valid=input.storage_ready=input.plus_dashboard=true;
    input.layout=Layout::large;input.show_airports=false;input.selected_icao24="4b1234";input.detail_kind=5;
    live.tick(input,0,[]{return true;});auto ready=live.snapshot().detail_map;
    CHECK(ready&&ready->loaded==ready->expected&&live.snapshot().detail_image_id=="4b1234");
    input.detail_kind=0;live.refresh_selection(input,1,[]{return true;});
    CHECK(live.snapshot().detail_map==ready);
    input.detail_kind=5;const auto calls=tiles;live.refresh_selection(input,2,[]{return true;});
    CHECK(live.snapshot().detail_map==ready&&tiles==calls);
    live.tick(input,3,[]{return true;});CHECK(live.snapshot().detail_map==ready&&tiles==calls);
    auto different=live.snapshot().selected_aircraft->aircraft;different.icao24="abcdef";input.detail_target=different;
    live.refresh_selection(input,4,[]{return true;});CHECK(!live.snapshot().detail_map&&live.snapshot().detail_image_id=="abcdef");
    MemoryFiles mini_daily;
    bool cache_pass=false,cached_published=false;
    LiveData mini(provider,mini_daily,library,nullptr,[&](unsigned,unsigned,unsigned){
        return cache_pass?tile:std::shared_ptr<const Image>{};
    });
    mini.proximity_cache_pass=[&](bool enabled){cache_pass=enabled;};
    mini.selection_ready=[&](const LiveInput&){
        const auto& frame=mini.snapshot().detail_map;
        if(frame&&frame->loaded&&mini.snapshot().detail_image_id=="abcdef")cached_published=true;
    };
    input.plus_dashboard=false;input.round_details=true;
    mini.tick(input,5,[]{return true;});
    CHECK(cached_published&&mini.snapshot().detail_map->loaded==mini.snapshot().detail_map->expected);

}

void carto_route_contrast_cases(){
    const Route route{"LSZH","EGLL",{47.458,8.556},{51.47,-.454}};
    for(bool dark:{false,true}){
        MemoryFiles files;auto tile=allocate_image(256,256);
        const unsigned low=dark?24:224,high=dark?48:255;
        for(unsigned i=0;i<256*256;++i){const auto c=(i%256<128)?low:high;tile->pixels[i]=(c<<24)|(c<<16)|(c<<8)|255;}
        std::string source="(c) CARTO";unsigned budget=100;
        OfflineMap maps(files,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{if(!budget)return {};--budget;return tile;});
        maps.source([&]{return source;},[]{return false;});
        auto enhanced=maps.render_plus_route(route,Position{48,7},0,[]{return true;});
        CHECK(enhanced&&enhanced->loaded==enhanced->expected&&enhanced->route_contrast);
        auto range=[](const MapFrame& frame){unsigned lo=255,hi=0;for(unsigned i=0;i<frame.image->width*frame.image->height;++i){const auto c=frame.image->pixels[i]>>24;lo=std::min(lo,c);hi=std::max(hi,c);}return hi-lo;};
        CHECK(range(*enhanced)>high-low);
        auto position=maps.render(route.origin_position,Layout::large,100,0,[]{return true;});
        auto proximity=maps.render_proximity(route.origin_position,route.destination_position,0,[]{return true;});
        CHECK(position&&!position->route_contrast&&range(*position)==high-low);
        CHECK(proximity&&!proximity->route_contrast&&range(*proximity)==high-low);
        CHECK(tile->pixels[0]==((low<<24)|(low<<16)|(low<<8)|255));
        std::shared_ptr<const MapFrame> partial;
        for(unsigned pass=0;pass<30;++pass){budget=1;partial=maps.render_plus_route(route,Position{48,7},0,[]{return true;},partial);if(partial->loaded==partial->expected)break;}
        CHECK(partial&&partial->loaded==partial->expected);
        CHECK(std::equal(partial->image->pixels.get(),partial->image->pixels.get()+partial->image->width*partial->image->height,enhanced->image->pixels.get()));
        source="OpenStreetMap";budget=100;
        auto osm=maps.render_plus_route(route,Position{48,7},0,[]{return true;});
        CHECK(osm&&!osm->route_contrast&&range(*osm)==high-low);
    }
}

void voyager_sd_cases(const std::string& root) {
    for(const std::string style:{"voyager","positron","dark-matter"}){
    DirectoryFiles fixtures(root);const auto png=fixtures.read("palette-8.png",512*1024).data;
    struct Transport:HttpTransport {unsigned calls=0;HttpReply reply;HttpReply get(const std::string&,std::size_t)override{++calls;return reply;}} http;
    constexpr std::uint64_t utc=1800000000;constexpr const char* key="voyager-cache-test-key";
    http.reply={200,png,{},0};MemoryFiles disk;MapCache cache(disk,http);cache.configure(style,key);
    OfflineMap maps(disk,[&](unsigned z,unsigned x,unsigned y){return cache.tile(z,x,y);});
    const Position home{47.241147,7.8230774},aircraft{47.307,7.694};
    std::shared_ptr<const MapFrame> position,proximity;
    for(unsigned pass=0;pass<40;++pass){
        cache.begin(utc,pass*1000,true,[]{return true;});
        position=maps.render(home,Layout::large,100,0,[]{return true;},position);
        if(position&&position->loaded==position->expected)break;
    }
    CHECK(position&&position->loaded==position->expected&&position->loaded>0);
    for(unsigned pass=0;pass<40;++pass){
        cache.begin(utc,pass*1000,true,[]{return true;});
        proximity=maps.render_proximity(home,aircraft,0,[]{return true;},proximity);
        if(proximity&&proximity->loaded==proximity->expected)break;
    }
    CHECK(proximity&&proximity->loaded==proximity->expected&&proximity->loaded>0);
    cache.begin(utc,0,true,[]{return true;});CHECK(cache.tile(2,1,1));
    CHECK(cache.sd_writes()>0);const auto calls=http.calls;
    // Reconstruct both cache and renderers: there are no surviving RAM frames,
    // and network loading is disabled. Both viewports must be complete on SD.
    MapCache reboot(disk,http);reboot.configure(style,key);reboot.begin(utc+1,0,true,[]{return false;});
    OfflineMap restored(disk,[&](unsigned z,unsigned x,unsigned y){return reboot.tile(z,x,y);});
    auto a=restored.render(home,Layout::large,100,0,[]{return true;});
    auto b=restored.render_proximity(home,aircraft,0,[]{return true;});
    CHECK(a&&a->loaded==a->expected&&b&&b->loaded==b->expected);
    CHECK(reboot.tile(2,1,1));
    CHECK(http.calls==calls&&reboot.sd_hits()>0&&reboot.downloaded()==0);
    CHECK(a->image->pixels[0]==position->image->pixels[0]&&b->image->pixels[0]==proximity->image->pixels[0]);
    for(const auto& item:disk.files)CHECK(item.second.find(key)==std::string::npos&&item.first.find(key)==std::string::npos);
    reboot.configure(style,"another-key");reboot.begin(utc+1,0,true,[]{return false;});
    CHECK(!reboot.tile(2,1,1));
    MemoryFiles failed;failed.fail_write_after=0;MapCache unwritable(failed,http);unwritable.configure(style,key);
    unwritable.begin(utc,0,true,[]{return true;});CHECK(unwritable.tile(2,1,1)&&unwritable.sd_writes()==0);
    // Server freshness survives restart; neither expired nor damaged records
    // are displayed. A failed SD write still permits the fresh network image.
    MemoryFiles short_disk;MapCache short_cache(short_disk,http);short_cache.configure(style,key);
    http.reply.cache_control="max-age=60";http.reply.age_seconds=30;
    short_cache.begin(utc,0,true,[]{return true;});CHECK(short_cache.tile(2,1,1));
    MapCache fresh(short_disk,http);fresh.configure(style,key);fresh.begin(utc+29,0,true,[]{return false;});CHECK(fresh.tile(2,1,1));
    MapCache expired(short_disk,http);expired.configure(style,key);expired.begin(utc+30,0,true,[]{return false;});CHECK(!expired.tile(2,1,1));
    short_cache.begin(utc+31,0,true,[]{return true;});CHECK(short_cache.tile(2,1,2));
    for(auto& item:short_disk.files)item.second.back()^=1;
    MapCache damaged(short_disk,http);damaged.configure(style,key);damaged.begin(utc+32,0,true,[]{return false;});CHECK(!damaged.tile(2,1,2));
    for(const auto& policy:{"no-store","no-cache","max-age=0"}){
        MemoryFiles denied;MapCache no_store(denied,http);no_store.configure(style,key);
        http.reply.cache_control=policy;http.reply.age_seconds=0;
        no_store.begin(utc,0,true,[]{return true;});no_store.tile(2,1,1);
        CHECK(no_store.sd_writes()==0);
        for(const auto& item:denied.files)CHECK(item.first.find("cart1-")==std::string::npos);
    }
    }
}

void carto_cases(const std::string& root) {
    DirectoryFiles fixtures(root);auto png=fixtures.read("palette-8.png",512*1024).data;CHECK(!png.empty());
    struct Transport:HttpTransport {
        unsigned calls=0;std::string url;HttpReply reply;
        HttpReply get(const std::string& u,std::size_t)override{++calls;url=u;return reply;}
    } http;
    constexpr std::uint64_t utc=1800000000;
    constexpr const char* key="test-only-carto-key";
    MemoryFiles disk;MapCache cache(disk,http);
    http.reply={200,png,{},0};
    for(const auto& style:{"dark-matter","positron","voyager"}) {
        cache.configure(style,key);cache.begin(utc,0,true,[]{return true;});
        const auto before=http.calls;CHECK(cache.tile(2,1,1));
        CHECK(http.calls==before+1&&http.url==std::string("https://basemaps.cartocdn.com/rastertiles/")+carto_tiles(style)+"/2/1/1.png?key="+key);
        CHECK((!disk.files.empty())&&cache.attribution().find("CARTO")!=std::string::npos&&!cache.fallback());
        // Ten minutes of 30-second observations reuse a single provider response.
        for(unsigned t=30;t<=600;t+=30){cache.begin(utc+t,t*1000,true,[]{return true;});CHECK(cache.tile(2,1,1));}
        CHECK(http.calls==before+1);
    }
    {
        MemoryFiles cold_disk;
        MapCache cold(cold_disk,http);
        cold.configure("voyager",key);
        OfflineMap map(cold_disk,[&](unsigned z,unsigned x,unsigned y){return cold.tile(z,x,y);});
        map.source([&]{return cold.attribution();},[&]{return cold.fallback();},[&]{return cold.can_download();});
        const Route route{"LSZH","EKCH",{47.458,8.556},{55.618,12.656}};
        const Position observed{48.4,9.2};
        for(bool radar:{false,true}){
            std::shared_ptr<const MapFrame> frame;
            for(unsigned pass=0;pass<20;++pass){
                auto before=http.calls;
                cold.begin(utc,pass*250,true,[]{return true;},false,true);
                frame=radar?map.render(route.origin_position,Layout::large,100,0,[]{return true;},frame):
                    map.render_round_route(route,Layout::large,0,[]{return true;},frame,observed);
                CHECK(frame&&http.calls-before<=2);
                if(pass==0)CHECK(frame->loaded>=2);
                if(frame->loaded==frame->expected)break;
            }
            CHECK(frame&&frame->loaded==frame->expected);
        }
        CHECK(cold.carto_timing().samples==cold.downloaded()&&cold.carto_timing().http==200);
        const auto calls=http.calls;
        cold.begin(utc,5000,true,[]{return false;},false,true);
        CHECK(!cold.tile(0,0,0)&&http.calls==calls);
    }
    disk.files.clear(); // Subsequent provider cases start with an empty SD cache.
    for(const auto& style:{"stamen-toner-lite","stamen-toner-dark","stamen-terrain"}){
        cache.configure(style,"test-only-stadia-key");cache.begin(utc,0,true,[]{return true;});
        auto before=http.calls;CHECK(cache.tile(2,1,1));
        CHECK(http.calls==before+1&&http.url==std::string("https://tiles.stadiamaps.com/tiles/")+stadia_tiles(style)+"/2/1/1.png?api_key=test-only-stadia-key");
        CHECK(cache.attribution().find("Stadia Maps")!=std::string::npos&&cache.attribution().find("Stamen Design")!=std::string::npos&&cache.attribution().find("OpenMapTiles")!=std::string::npos);
        cache.begin(utc+30,30000,true,[]{return true;});CHECK(cache.tile(2,1,1)&&http.calls==before+1);
        CHECK(disk.files.empty());
        cache.configure(style,"");CHECK(cache.fallback()&&cache.memory_bytes()==0);
        cache.configure(style,"replacement-key");http.reply={401,{},"",0};cache.begin(utc,0,true,[]{return true;});
        CHECK(!cache.tile(2,1,1)&&cache.fallback()&&cache.last_error()=="Stadia HTTP 401");
        CHECK(cache.attribution().find("Stadia")==std::string::npos&&cache.last_error().find("replacement-key")==std::string::npos);
        http.reply={200,png,{},0};
    }
    CHECK(dark_map_style("stamen-toner-dark")&&!dark_map_style("stamen-toner-lite"));
    cache.configure("positron",key);http.reply.cache_control="public, max-age=60";http.reply.age_seconds=30;
    // Provider age may exceed our retention cap while the CDN tile remains fresh.
    http.reply.cache_control="public, max-age=2592000";http.reply.age_seconds=864000;
    cache.begin(utc,0,false,[]{return true;});auto aged_calls=http.calls;
    CHECK(cache.tile(2,1,1)&&!cache.fallback()&&http.calls==aged_calls+1);
    cache.begin(utc+604799,604799000,false,[]{return true;});CHECK(cache.tile(2,1,1)&&http.calls==aged_calls+1);
    cache.begin(utc+604800,604800000,false,[]{return true;});CHECK(cache.tile(2,1,1)&&http.calls==aged_calls+2);
    cache.configure("voyager",key);cache.configure("positron",key);
    http.reply.cache_control="public, max-age=60";http.reply.age_seconds=30;
    cache.begin(utc,0,false,[]{return true;});auto calls=http.calls;CHECK(cache.tile(2,1,1));
    CHECK(!cache.tile(2,1,2)&&http.calls==calls+1); // One request per pass; works without SD.
    cache.begin(utc+29,29000,false,[]{return false;});CHECK(cache.tile(2,1,1)&&http.calls==calls+1);
    cache.begin(utc+30,30000,false,[]{return false;});CHECK(!cache.tile(2,1,1)&&http.calls==calls+1);
    cache.begin(utc+31,31000,false,[]{return true;});CHECK(cache.tile(2,1,1)&&http.calls==calls+2);
    // Key replacement and switching styles cannot reuse another session's tiles.
    cache.configure("positron","replacement-test-key");CHECK(cache.memory_bytes()==0);
    http.reply={429,{},"",600};cache.begin(utc,0,true,[]{return true;});calls=http.calls;
    CHECK(!cache.tile(2,1,1)&&http.calls==calls+1&&cache.fallback());
    CHECK(cache.last_error()=="CARTO HTTP 429"&&cache.last_error().find(key)==std::string::npos);
    http.reply={200,png,{},0};cache.begin(utc+1,1000,true,[]{return true;});
    CHECK(cache.tile(2,1,1)&&http.url=="https://tile.openstreetmap.org/2/1/1.png");
    calls=http.calls;cache.begin(utc+300,300000,true,[]{return true;});CHECK(cache.tile(2,1,1)&&http.calls==calls);
    cache.begin(utc+600,600000,true,[]{return true;});CHECK(cache.tile(2,1,1)&&!cache.fallback()&&http.calls==calls+1);
    CHECK(cache.last_error().empty());
    cache.configure("voyager","");CHECK(cache.fallback()&&cache.memory_bytes()==0);
    calls=http.calls;cache.begin(utc+601,601000,true,[]{return true;});CHECK(cache.tile(2,1,1)&&http.calls==calls);
    for(const auto& policy:{"no-store","no-cache","max-age=0"}) {
        cache.configure("dark-matter",key);cache.configure("positron",key);
        http.reply={200,png,{},0};http.reply.cache_control=policy;
        cache.begin(utc,0,true,[]{return true;});CHECK(cache.tile(2,1,1)&&cache.fallback()&&cache.memory_bytes()==0);
    }
    cache.configure("voyager",key);http.reply={};http.reply.cancelled=true;
    cache.begin(utc,0,true,[]{return true;});CHECK(!cache.tile(8,0,0)&&!cache.fallback());
    http.reply={200,png,{},0};cache.begin(utc,1,true,[]{return true;});CHECK(cache.tile(8,0,0));
    cache.configure("dark-matter",key);cache.configure("voyager",key);http.reply={200,png,{},0};
    for(unsigned x=0;x<40;++x){cache.begin(utc,x*100,true,[]{return true;});CHECK(cache.tile(8,x,0));CHECK(cache.memory_bytes()<=1024*1024);}
    calls=http.calls;cache.begin(utc,5000,true,[]{return true;});CHECK(cache.tile(8,0,0)&&http.calls==calls&&cache.sd_hits()>0); // RAM eviction reuses Voyager SD.
    cache.begin(utc+604800,604800000,true,[]{return false;});CHECK(cache.memory_bytes()==0);
    for(const auto& entry:disk.files)CHECK(entry.second.find(key)==std::string::npos);
    // Local settings restore the key after restart; legacy records remain valid.
    Settings settings;std::string wire;settings.map_style="voyager";settings.carto_api_key=key;
    CHECK(encode_settings(settings,wire)&&wire.find(key)!=std::string::npos);
    Settings restored;CHECK(decode_settings(wire,restored)&&restored.map_style=="voyager"&&restored.carto_api_key==key);
    JsonDocument old;CHECK(!deserializeJson(old,wire));old.remove("map_style");old.remove("carto_api_key");wire.clear();serializeJson(old,wire);
    CHECK(decode_settings(wire,restored)&&restored.map_style=="osm"&&restored.carto_api_key.empty());
    for(const char* invalid:{"123","\"injected&key\"","null"}) {
        auto malformed=wire;malformed.insert(1,std::string("\"carto_api_key\":")+invalid+",");
        CHECK(!decode_settings(malformed,restored));
    }
    settings.map_style="invalid";CHECK(!valid_settings(settings));settings.map_style="osm";settings.carto_api_key="key&injection";CHECK(!valid_settings(settings));
    LiveInput a,b;b.map_style="voyager";CHECK(!same_map_context(a,b)&&same_observation_context(a,b));
    b=a;++b.map_revision;CHECK(!same_map_context(a,b));
    cache.configure("voyager",key);http.reply={200,png,{},0};http.reply.expires="Thu, 01 Jan 1970 00:00:00 GMT";
    cache.begin(utc,0,true,[]{return true;});CHECK(cache.tile(2,1,1)&&cache.fallback()&&cache.memory_bytes()==0);
    cache.configure("positron",key);http.reply={200,png,{},0};http.reply.expires="Fri, 01 Jan 2038 00:00:00 GMT";
    cache.begin(utc,0,true,[]{return true;});CHECK(cache.tile(2,1,1)&&!cache.fallback());
    cache.begin(utc+604800,604800000,true,[]{return false;});CHECK(cache.memory_bytes()==0);
    cache.configure("dark-matter",key);http.reply={200,png,{},0};cache.begin(utc,0,true,[]{return true;});CHECK(cache.tile(2,1,1));
    cache.begin(utc-1,1,true,[]{return false;});CHECK(cache.memory_bytes()==0); // Clock rollback never extends retention.
    // Rendering shares geometry on both products and carries all attribution.
    cache.configure("voyager",key);cache.begin(utc,0,true,[]{return true;});auto image=cache.tile(2,1,1);CHECK(image);
    OfflineMap renderer(disk,[&](unsigned,unsigned,unsigned){return image;});
    renderer.source([&]{return cache.attribution();},[&]{return cache.fallback();});
    for(auto layout:{Layout::compact,Layout::large}) {
        auto frame=renderer.render({47.46,8.55},layout,50,0,[]{return true;});
        CHECK(frame&&frame->loaded==frame->expected&&frame->attribution.find("CARTO")!=std::string::npos&&!frame->fallback);
        CHECK(frame->image->width==(layout==Layout::compact?360u:800u));
    }
    MemoryFiles daily,library;AdsbLolProvider provider(http,reference::mappings);unsigned tile_reads=0;
    LiveData live(provider,daily,library,nullptr,[&](unsigned,unsigned,unsigned){++tile_reads;return image;});
    LiveInput input;input.location=Position{47.46,8.55};input.radius=Radius::normal;input.radar_visible=true;input.storage_ready=true;
    {
        MemoryFiles mini_daily,mini_library;
        auto image=allocate_image(256,256);
        bool seen_before_selection=false, selection_started=false;
        unsigned budget=0,published_tiles=0;
        LiveData mini(provider,mini_daily,mini_library,nullptr,[&](unsigned,unsigned,unsigned)->std::shared_ptr<const Image>{
            if(!budget)return {};
            --budget;return image;
        });
        mini.radar_ready=[&](const LiveInput&){
            seen_before_selection=!selection_started;
            published_tiles=mini.snapshot().radar_map->loaded;
        };
        mini.progress=[&](const char* stage){
            if(std::string(stage)=="selection"||std::string(stage)=="secure-selection")selection_started=true;
        };
        auto mini_input=input;mini_input.round_details=true;mini_input.plus_dashboard=false;
        mini_input.map_style="voyager";mini_input.layout=Layout::large;mini_input.radar_visible=true;
        budget=1;mini.tick(mini_input,0,[]{return true;});
        CHECK(seen_before_selection&&published_tiles==1);
        selection_started=false;budget=1;mini.tick(mini_input,250,[]{return true;});
        CHECK(seen_before_selection&&published_tiles==2);
    }
    live.tick(input,0,[]{return true;});auto original=live.snapshot().radar_map;CHECK(original&&original->loaded==original->expected);
    input.map_style="voyager";++input.map_revision;
    live.tick(input,1,[]{return true;});CHECK(live.snapshot().radar_map&&live.snapshot().radar_map!=original);
    auto changed=live.snapshot().radar_map;auto reads=tile_reads;
    live.tick(input,2,[]{return true;});CHECK(live.snapshot().radar_map==changed&&tile_reads==reads);
    ++input.map_revision;live.tick(input,3,[]{return true;});CHECK(live.snapshot().radar_map!=changed); // Key revision invalidates immediately.
}

void directory_cases(const std::string& root) {
    DirectoryFiles files(root); AtomicStore store(files);
    for(std::size_t bytes:{0u,1023u,1024u,1025u,4097u}) {
        std::string body(bytes,'x');if(bytes)body.back()='\0';
        CHECK(files.write_sync("native-read-boundary",body));
        const auto result=files.read("native-read-boundary",bytes);
        CHECK(result.status==ReadStatus::ok&&result.data==body);
        if(bytes)CHECK(files.read("native-read-boundary",bytes-1).status==ReadStatus::error);
        CHECK(files.remove("native-read-boundary"));
    }
    CHECK(store.save("native-test", "durable", 1024));
    DirectoryFiles reopened(root); AtomicStore restored(reopened);
    CHECK(restored.load("native-test", 1024).data == "durable");
    CHECK(!files.write_sync("../outside", "bad") && !files.open("../outside"));
    std::vector<std::string> names; CHECK(files.list(names) && !names.empty());
    CHECK(store.erase("native-test") && store.load("native-test", 1024).status == ReadStatus::missing);
}
}

void usb_input_cases(){
    UsbSerialInput input;std::vector<std::string> frames;std::string commands;
    auto frame=[&](const std::string& wire){frames.push_back(wire);};
    auto console=[&](char command){commands+=command;};
    auto feed=[&](const std::string& text,Millis now){std::size_t peak=0;for(char c:text){input.feed(c,now,frame,console);peak=std::max(peak,input.buffered());}CHECK(peak<=10005);};
    // Packet boundaries and serial reads need not align; console commands inside
    // a valid, malformed or oversized frame must never trigger Wi-Fi actions.
    const std::string first="{\"id\":1,\"op\":\"content-chunk\",\"hex\":\"abcd\",\"note\":\"ns\"}";
    feed("noise@PS1 "+first.substr(0,13),1);
    commands.clear();CHECK(frames.empty());
    feed(first.substr(13)+"\n@PS1 {\"id\":2}\n",2);
    CHECK(frames.size()==2&&frames[0]==first&&frames[1]=="{\"id\":2}");CHECK(commands.empty());
    frames.clear();feed("@wrong ns\n",3);CHECK(frames.empty()&&commands.empty());
    const std::string maximum(10000,'a');feed("@PS1 "+maximum+"\n",4);
    CHECK(frames.size()==1&&frames[0]==maximum);frames.clear();
    feed("@PS1 "+maximum+"@PS1 ns\n",5);CHECK(frames.empty()&&commands.empty());
    feed("@PS1 incomplete",6);input.expire(5007);CHECK(input.buffered()==0);
    feed("@PS1 {\"id\":3}\nns",5008);CHECK(frames.size()==1&&commands=="ns");
    // A sequence of full USB payloads can be drained without a UI tick.
    frames.clear();commands.clear();
    const std::string block="{\"id\":4,\"op\":\"content-chunk\",\"hex\":\""+std::string(8192,'a')+"\"}";
    for(unsigned i=0;i<8;++i)feed("@PS1 "+block+"\n",6000+i);
    CHECK(frames.size()==8&&frames.back()==block&&commands.empty());
}
void usb_cases(const std::string& base) {
    CHECK(authorized_plus_sd_format("{\"id\":1,\"op\":\"format-sd\",\"product\":\"plus_1280\",\"confirm\":\"ERASE_PLUS_SD_CONTENTS\"}"));
    for(const auto* wire:{"{}","{\"id\":1,\"op\":\"info\",\"product\":\"plus_1280\",\"confirm\":\"ERASE_PLUS_SD_CONTENTS\"}","{\"id\":1,\"op\":\"format-sd\",\"product\":\"mini_800\",\"confirm\":\"ERASE_PLUS_SD_CONTENTS\"}","{\"id\":1,\"op\":\"format-sd\",\"product\":\"plus_1280\",\"confirm\":false}","{\"id\":1,\"op\":\"format-sd\",\"product\":\"plus_1280\",\"confirm\":\"ERASE_PLUS_SD_CONTENTS\",\"path\":\"nvs\"}"})CHECK(!authorized_plus_sd_format(wire));
    auto root=base+"/usb-transfer-test";std::filesystem::remove_all(root);std::filesystem::create_directories(root);
    DirectoryFiles fs(root);SdTransfer transfer(root);Millis now=1;
    auto call=[&](JsonDocument& request){std::string wire;serializeJson(request,wire);JsonDocument response;CHECK(!deserializeJson(response,transfer.command(wire,now++,true)));return response;};
    auto op=[&](const char* name){JsonDocument q;q["op"]=name;return q;};
    const std::string path="library/generations/1.0.0/index.jsonl",data="",hash=sha256(data);
    JsonDocument manifest;manifest["schema"]=1;manifest["version"]="1.0.0";manifest["mapping_version"]="v1";
    manifest["index"]["path"]=path;manifest["index"]["bytes"]=0;manifest["index"]["sha256"]=hash;manifest["index"]["entries"]=0;
    std::string raw;serializeJson(manifest,raw);
    auto start=op("start");start["kind"]="library";start["version"]="1.0.0";start["files"]=1;
    start["manifest_sha256"]=sha256(raw);start["plan_sha256"]=sha256(path+"\t0\t"+hash+"\n");
    CHECK(call(start)["ok"]==true&&transfer.active());
    auto activate=op("activate");activate["manifest"]=raw;CHECK(call(activate)["ok"]==false);
    auto put=op("put");put["path"]="../settings";put["bytes"]=0;put["sha256"]=hash;CHECK(call(put)["ok"]==false);
    put["path"]=path;CHECK(call(put)["ok"]==true);
    auto finish=op("finish");CHECK(call(finish)["ok"]==true);CHECK(call(activate)["ok"]==true&&!transfer.active());
    CHECK(installed_manifest(fs,"library").data==raw);
    CHECK(call(start)["ok"]==true);CHECK(call(put)["skip"]==true);CHECK(call(activate)["ok"]==true);
    // A partial transfer or bad hash never changes the active manifest.
    start["version"]="partial";CHECK(call(start)["ok"]==true);
    put["path"]="library/generations/partial/test.png";put["bytes"]=2;put["sha256"]=sha256("ab");CHECK(call(put)["ok"]==true);
    auto chunk=op("chunk");chunk["offset"]=1;chunk["hex"]="6162";CHECK(call(chunk)["ok"]==false);
    chunk["offset"]=0;chunk["hex"]="zz";CHECK(call(chunk)["ok"]==false);
    chunk["hex"]="6163";CHECK(call(chunk)["ok"]==true);CHECK(call(finish)["ok"]==false&&!transfer.active());
    CHECK(installed_manifest(fs,"library").data==raw);
    CHECK(call(start)["ok"]==true);CHECK(call(put)["ok"]==true);
    CHECK(!transfer.write_binary("abc",3,now++,true));
    CHECK(transfer.write_binary("a",1,now++,true));
    CHECK(call(finish)["ok"]==false); // Incomplete binary payload cannot publish.
    CHECK(transfer.write_binary("b",1,now++,true));CHECK(call(finish)["ok"]==true);
    CHECK(transfer.profile().bytes==2&&transfer.profile().writes==2);
    transfer.abort();
    CHECK(installed_manifest(fs,"library").data==raw);
    // The payload may split JSON records and file boundaries at arbitrary network chunks.
    const auto update_root=root+"/stream";std::filesystem::create_directories(update_root);
    JsonDocument header;header["format"]="planeslate-update-v1";header["product"]="mini_800";header["version"]="1.0.0";
    header["files"]=1;header["manifest"]=raw;header["manifest_sha256"]=sha256(raw);header["plan_sha256"]=sha256(path+"\t1\t"+sha256("x")+"\n");
    JsonDocument entry;entry["path"]=path;entry["bytes"]=1;entry["sha256"]=sha256("x");
    std::string wire,record;serializeJson(header,wire);serializeJson(entry,record);wire+='\n'+record+'\n'+"x";
    SdTransfer streamed(update_root);LiveryUpdate update(streamed,"mini_800",wire.size(),sha256(wire));
    for(const char c:wire)CHECK(update.write(&c,1,now++));
    // File hash is valid but manifest index size/hash is not: activation must fail.
    CHECK(!update.finish(now++));
    CHECK(update.error()=="Invalid livery index");
    DirectoryFiles stream_files(update_root);
    CHECK(installed_manifest(stream_files,"library").status==ReadStatus::missing);
    CHECK(call(start)["ok"]==true);CHECK(call(put)["ok"]==true);transfer.tick(now+60001,true);CHECK(!transfer.active());
    CHECK(!std::filesystem::exists(root+"/library/generations/partial/test.png.upload"));
    CHECK(call(start)["ok"]==true);transfer.tick(now,false);CHECK(!transfer.active());
    // Paired streams may spend more than one USB idle window verifying a
    // large catalog. Their enclosing ContentUpdate owns network deadlines.
    {
        SdTransfer staged(root,true);std::string wire;serializeJson(start,wire);
        CHECK(staged.command(wire,now,true).find("\"ok\":true")!=std::string::npos);
        staged.tick(now+120000,true);CHECK(staged.active());
        put["path"]="library/generations/partial/slow.png";serializeJson(put,wire=std::string{});
        CHECK(staged.command(wire,now+120001,true).find("\"ok\":true")!=std::string::npos);
        CHECK(staged.write_binary("ab",2,now+240002,true));
        staged.tick(now+240003,false);CHECK(!staged.active());
        CHECK(!staged.write_binary("a",1,now+240004,true));CHECK(staged.binary_error()=="SD transfer expired or inactive");
    }
    auto invalid=transfer.command(std::string(10001,'x'),now,true);CHECK(invalid.find("false")!=std::string::npos);
    // Manual recovery with a new manifest takes precedence over the old USB activation.
    std::ofstream manual(root+"/library/manifest.json");manual<<"manual replacement";manual.close();
    CHECK(installed_manifest(fs,"library").data=="manual replacement");
}
void directory_cache_cases(const std::string& base) {
    const auto root=base+"/sd-parent-cache";
    std::filesystem::create_directories(root);
    SdTransfer transfer(root);Millis now=1;
    auto call=[&](JsonDocument& q){std::string wire;serializeJson(q,wire);JsonDocument r;CHECK(!deserializeJson(r,transfer.command(wire,now++,true)));return r;};
    JsonDocument start;start["op"]="start";start["kind"]="library";start["version"]="cache";
    start["files"]=3;start["plan_sha256"]=sha256("plan");start["manifest_sha256"]=sha256("manifest");
    CHECK(call(start)["ok"]==true);
    const auto prefix="library/generations/cache/";
    JsonDocument put;put["op"]="put";put["bytes"]=1;put["sha256"]=sha256("a");
    JsonDocument finish;finish["op"]="finish";
    for(const char* name:{"ab/00.png","ab/01.png"}){
        put["path"]=std::string(prefix)+name;CHECK(call(put)["ok"]==true);
        CHECK(transfer.write_binary("a",1,now++,true));CHECK(call(finish)["ok"]==true);
    }
    // A similar textual prefix must not be mistaken for a checked ancestor.
    std::ofstream(root+"/"+prefix+"aba")<<"blocked";
    put["path"]=std::string(prefix)+"aba/02.png";
    CHECK(call(put)["error"]=="Cannot create SD directory");
    transfer.abort();CHECK(call(start)["ok"]==true);
    // New transfers must revalidate directories cached by the previous one.
    std::filesystem::remove(root+"/"+prefix+"ab/00.png");
    std::filesystem::remove(root+"/"+prefix+"ab/01.png");
    std::filesystem::remove(root+"/"+prefix+"ab");
    std::ofstream(root+"/"+prefix+"ab")<<"blocked";
    put["path"]=std::string(prefix)+"ab/02.png";
    CHECK(call(put)["error"]=="Cannot create SD directory");
    transfer.abort();
    std::filesystem::remove(root+"/"+prefix+"ab");
    std::filesystem::remove(root+"/"+prefix+"aba");
}
void radar_selection_cases(){
    Aircraft plain;plain.icao24="abcdef";plain.callsign="SWR123";plain.registration="HB-JNA";plain.type_icao="ZZZZ";plain.airline_icao="SWR";plain.seen_seconds=1;
    CHECK(radar_category(plain)==-1);plain.emitter_category="A7";CHECK(radar_category(plain)==4);
    auto metadata=std::make_shared<CatalogIdentity>();metadata->aircraft_type="Helicopter";plain.catalog=metadata;
    for(unsigned i=0;i<8;++i){metadata->radar_symbol=radar_categories[i].id;CHECK(radar_category(plain)==int(i));}
    metadata->radar_symbol.clear();CHECK(radar_category(plain)==4);metadata->aircraft_type="LandPlane";metadata->wake_turbulence_category="H";CHECK(radar_category(plain)==1);
    InterestConfig preferences;CHECK(valid_look_preferences(preferences));preferences.weights={100,0,0,0,0,0,0,0};
    preferences.watchlist={{"callsign","SWR123","Swiss flight"},{"registration","HBJNA","HB-JNA"},{"airline","SWR","Swiss"},{"aircraft","ZZZZ","Test aircraft"}};
    CHECK(valid_look_preferences(preferences)&&watchlist_matches(plain,preferences));auto other=plain;other.callsign="SWR1234";other.registration="HB-OTHER";other.airline_icao="BAW";other.type_icao="A320";other.catalog.reset();CHECK(!watchlist_matches(other,preferences));
    plain.catalog.reset();preferences.watchlist={{"callsign","SWR123","Swiss flight"}};
    AircraftSelector selector;PositionedAircraft near{other,1,0},watched{plain,30,0};near.aircraft.icao24="123abc";
    CHECK(selector.select({near,watched},SelectionMode::interesting,preferences,0)==plain.icao24);
    watched.aircraft.seen_seconds=90;CHECK(selector.select({near,watched},SelectionMode::interesting,preferences,1)==near.aircraft.icao24);
    watched.aircraft.seen_seconds=1;CHECK(selector.select({near,watched},SelectionMode::interesting,preferences,2)==near.aircraft.icao24);
    CHECK(selector.select({near,watched},SelectionMode::interesting,preferences,20002)==plain.icao24);
    auto second=watched;second.aircraft.icao24="abc123";second.distance=40;CHECK(selector.select({watched,second},SelectionMode::interesting,preferences,80003)==second.aircraft.icao24);
    Settings settings;settings.interest=preferences;std::string encoded;CHECK(encode_settings(settings,encoded));Settings loaded;CHECK(decode_settings(encoded,loaded)&&loaded.interest.weights==preferences.weights&&loaded.interest.watchlist.size()==1);
    preferences.weights[0]=101;CHECK(!valid_look_preferences(preferences));preferences.weights[0]=100;preferences.watchlist.push_back(preferences.watchlist[0]);CHECK(!valid_look_preferences(preferences));
    Navigation nav;nav.select_marker(plain.icao24,0,{watched});CHECK(nav.manual_selection(29999)&&!nav.manual_selection(30000));
}
#include "airport_service_cases.hpp"
#include "airport_map_cases.hpp"
#include "aircraft_detail_service_cases.hpp"
#include "statistics_service_cases.hpp"
#include "weather_rework_service_cases.hpp"
#include "content_header_cases.hpp"
#include "traffic_timestamp_cases.hpp"
#include "own_receiver_cases.hpp"
#include "ogn_cases.hpp"

void route_enrichment_cases(const std::string& folder){
    const auto root=folder+"/vrs-test";std::filesystem::create_directories(root);DirectoryFiles files(root);
    AtomicStore(files).erase("route-sessions");
    const std::string body=R"({"callsign":"ITY110","airport_codes":"LIRF-EHAM","_airports":[{"icao":"LIRF","iata":"FCO","location":"Rome","lat":41.804501,"lon":12.2508},{"icao":"EHAM","iata":"AMS","location":"Amsterdam","lat":52.308601,"lon":4.76389}]})";
    CHECK(normalize_route_callsign(" ity110 ")=="ITY110");CHECK(vrs_route_url("ITY110")=="https://vrs-standing-data.adsb.lol/routes/IT/ITY110.json");CHECK(vrs_route_url("../bad").empty());
    auto parsed=parse_vrs_route(body,"ITY110");CHECK(parsed&&parsed->origin_iata=="FCO"&&parsed->confidence=="estimated");CHECK(!parse_vrs_route(body,"ITY111"));CHECK(!parse_vrs_route("{}","ITY110"));
    struct Http final:HttpTransport{
        std::string body;unsigned requests=0;int status=200;bool wait=false;std::vector<std::string> urls;
        HttpReply get(const std::string& url,std::size_t)override{urls.push_back(url);++requests;if(wait){HttpReply r;r.pending=true;return r;}return {status,status==200?body:"",{},0};}
    }http;http.body=body;
    AdsbDbRoutes fallback(http,64,true);RouteEnrichment routes(http,fallback,files,64);
    Aircraft a;a.icao24="abc123";a.callsign="ITY110";a.position=Position{47,7};a.heading_degrees=335;a.on_ground=false;
    std::vector<PositionedAircraft> visible{{a,1,1}};constexpr std::time_t utc=1794900600;
    routes.observe(visible,0,utc,true);auto hit=routes.cached("ITY110",0);CHECK(hit&&hit->source=="vrs_online");const auto session=hit->flight_session_id;CHECK(http.requests==1);
    routes.observe(visible,30000,utc+30,true);CHECK(http.requests==1);CHECK(routes.health().available==1);
    RouteEnrichment reboot(http,fallback,files,64);reboot.observe(visible,0,utc+40,false);CHECK(reboot.cached("ITY110",0));CHECK(http.requests==1);
    visible[0].aircraft.on_ground=true;visible[0].aircraft.position=Position{52.30,4.76};visible[0].aircraft.heading_degrees.reset();routes.observe(visible,60000,utc+60,false);
    routes.observe(visible,160000,utc+160,false);visible[0].aircraft.on_ground=false;
    routes.observe(visible,170000,utc+170,false);CHECK(!routes.cached("ITY110",170000));
    routes.observe(visible,172000,utc+172,true);hit=routes.cached("ITY110",172000);CHECK(hit&&hit->flight_session_id!=session);
    visible[0].aircraft.callsign="ITY999";http.status=404;
    routes.observe(visible,200000,utc+200,true);CHECK(!routes.cached("ITY999",200000));const auto after=http.requests;
    routes.observe(visible,300000,utc+300,true);CHECK(http.requests==after);
    std::vector<PositionedAircraft> fifty;for(unsigned i=0;i<50;++i){auto aircraft=a;char id[7];std::snprintf(id,sizeof(id),"%06x",i+32);aircraft.icao24=id;aircraft.callsign="TST"+std::to_string(i+100);fifty.push_back({aircraft,1,1});}
    routes.observe(fifty,400000,utc+400,false);CHECK(routes.health().visible==50&&routes.health().queue==50);
    routes.selected("TST149",402000);http.wait=true;routes.observe(fifty,402000,utc+402,true);
    CHECK(routes.pending()&&http.urls.back()==vrs_route_url("TST149"));http.wait=false;
    routes.observe(fifty,403000,utc+403,true);CHECK(!routes.pending()&&routes.health().queue==49);
    http.status=200;routes.selected("ITY110",406000);routes.observe_aircraft(a,406000,utc+406,true);
    CHECK(routes.health().visible==51&&routes.cached("ITY110",406000));
    AdsbDbRoutes tracked(http,64);tracked.preferred(routes);tracked.begin(406000,[]{return true;});const auto before_preferred=http.requests;
    CHECK(tracked.lookup("ITY110")&&http.requests==before_preferred);
}
void rain_radar_cases(const std::string& folder) {
    route_enrichment_cases(folder);
    constexpr std::time_t utc=1794900600;
    struct RainHttp final : HttpTransport {
        std::string png;
        bool tile_pending=true,unavailable=false;
        unsigned manifests=0,tiles=0;
        std::string url;
        HttpReply get(const std::string& address,std::size_t limit) override {
            if(address==rain_radar_manifest_url){
                ++manifests;
                CHECK(limit==16384);
                if(unavailable)return {503,{},"",120};
                return {200,R"({"host":"https://api.librewxr.net","radar":{"past":[{"time":1794900600,"path":"/v2/radar/good123"},{"time":1794900610,"path":"/v2/radar/../bad"},{"time":1794900000,"path":"/v2/radar/old"}],"nowcast":[{"time":1794900620,"path":"/v2/radar/forecast"}]}})","",0};
            }
            ++tiles;url=address;
            CHECK(limit==rain_radar_tile_limit);
            if(tile_pending){HttpReply pending;pending.pending=true;return pending;}
            return {200,png,"",0};
        }
    } http;
    DirectoryFiles files(folder);
    http.png=files.read("palette-4.png",rain_radar_tile_limit).data;
    CHECK(!http.png.empty());
    RainRadar radar(http);
    const auto zurich=map_viewport({47.45,8.56},800,800,50);
    radar.tick(zurich,256,utc,0);
    CHECK(!radar.frame()&&http.manifests==1&&http.tiles==1);
    CHECK(http.url.rfind("https://api.librewxr.net/v2/radar/good123/256/",0)==0);
    CHECK(http.url.find("/47.45000/8.56000/2/1_0.png")!=std::string::npos);
    http.tile_pending=false;
    radar.tick(zurich,256,utc,100);
    const auto frame=radar.frame();
    CHECK(frame&&frame->layer.image&&frame->generated==utc);
    CHECK(frame->layer.viewport.source_width==256&&frame->layer.image->width==256);
    CHECK((frame->layer.image->pixels[1]&255)==128);
    CHECK(frame->covers(zurich,utc+600)&&!frame->covers(zurich,utc+1801));
    CHECK(!frame->covers(map_viewport({29.98,-95.34},360,360,50),utc));
    radar.tick(map_viewport({47.46,8.60},360,360,50),256,utc+20,20000);
    CHECK(http.manifests==1&&radar.frame()==frame);
    http.unavailable=true;
    radar.tick(zurich,256,utc+300,300000);
    radar.tick(zurich,256,utc+310,310000);
    CHECK(http.manifests==2&&radar.frame()==frame);
    radar.clear();
    CHECK(!radar.frame());
    CHECK(weather_radar_request_url("https://tiles.example.org/v2/radar/1794900600/256/8/47.45/8.56/2/1_0.png",true));
    CHECK(!weather_radar_request_url("http://tiles.example.org/v2/radar/a.png",true));
    CHECK(!weather_radar_request_url("https://tiles.example.org/v2/radar/../a.png",true));
    const auto cache_path=folder+"/weather-cache-test";std::filesystem::create_directories(cache_path);DirectoryFiles cache_files(cache_path);
    AtomicStore(cache_files).erase("weather-cache");
    http.unavailable=false;const auto tiles_before=http.tiles;
    {RainRadar cached(http,&cache_files,1024*1024);cached.tick(zurich,256,utc,0);CHECK(cached.frame()&&cached.health().cached_tiles==1);}
    CHECK(http.tiles==tiles_before+1);
    {RainRadar cached(http,&cache_files,1024*1024);cached.tick(zurich,256,utc,0);CHECK(cached.frame()&&cached.health().cache_hits==1&&http.tiles==tiles_before+1);
        cached.configure(3);http.tile_pending=true;cached.tick(zurich,256,utc,2000);CHECK(cached.frame()&&cached.frame()->color==2);
        http.tile_pending=false;cached.tick(zurich,256,utc,2100);CHECK(cached.frame()&&cached.frame()->color==3);
    }
}

int main(int argc, char** argv) {
    if(argc==3&&std::string(argv[1])=="--vrs-local"){
        DirectoryFiles files(argv[2]);LocalVrsRoutes local(files);auto route=local.lookup("ITY110");
        CHECK(route&&route->origin=="LIRF"&&route->destination=="EHAM"&&route->origin_iata=="FCO"&&route->confidence=="estimated");
        CHECK(!local.lookup("THISISUNKNOWN"));
        std::cout<<checks<<" full VRS index checks passed\n";return 0;
    }
    if(argc==3&&std::string(argv[1])=="--rain-live"){
        DirectoryFiles files(argv[2]);
        struct Http final:HttpTransport{
            DirectoryFiles& files;unsigned size=256,requests=0;std::string manifest;
            explicit Http(DirectoryFiles& f):files(f){}
            HttpReply get(const std::string& url,std::size_t limit)override{
                ++requests;if(url==rain_radar_manifest_url)return {200,manifest,{},0};
                return {200,files.read("live-"+std::to_string(size)+"-47.45.png",limit).data,{},0};
            }
        }http(files);
        http.manifest=files.read("weather.json",16384).data;JsonDocument doc;CHECK(!deserializeJson(doc,http.manifest));
        const std::time_t utc=doc["generated"].as<std::time_t>();
        for(auto size:{256u,512u}){
            http.size=size;RainRadar radar(http);const auto viewport=map_viewport({47.45,8.56},800,800,50);
            radar.tick(viewport,size,utc,0);auto frame=radar.frame();
            CHECK(frame&&frame->layer.image&&frame->layer.image->width==size&&frame->covers(viewport,utc));
            CHECK(radar.health().colors.size()==15&&radar.health().memory_bytes==size*size*4);
            const auto requests=http.requests;radar.tick(viewport,size,utc+10,10000);CHECK(http.requests==requests);
        }
        std::cout<<checks<<" live LibreWXR PNG checks passed\n";return 0;
    }
    if(argc==3&&std::string(argv[1])=="--rain-radar"){
        rain_radar_cases(argv[2]);
        std::cout<<checks<<" rain radar checks passed\n";
        return 0;
    }
    if(argc==2&&std::string(argv[1])=="--ogn-ddb-stdin"){
        OgnDirectory directory;std::string line;unsigned rows=0;
        while(std::getline(std::cin,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();CHECK(directory.line(line));++rows;}
        CHECK(directory.finish());std::cout<<rows<<" DDB lines validated\n";return 0;
    }
    daily_highlights_cases();
    own_receiver_cases();receiver_live_cases();
    if(argc==3&&std::string(argv[1])=="--airport-maps"){
        airport_map_cases(argv[2]);std::cout<<checks<<" local airport map checks passed\n";return 0;
    }
    if(argc==3&&std::string(argv[1])=="--content-feed"){
        std::ifstream input(argv[2],std::ios::binary);const std::string raw((std::istreambuf_iterator<char>(input)),{});
        JsonDocument doc;CHECK(!deserializeJson(doc,raw));ContentRelease result;
        auto valid=[&](const std::string& installed,unsigned sequence,bool first=false,const std::string& product="micro_360"){
            std::string wire;serializeJson(doc,wire);return content_update_manifest(wire,product,installed,sequence,first,result);};
        const auto version=doc["version"].as<std::string>();const unsigned sequence=doc["sequence"];
        CHECK(valid("",0,true));CHECK(result.has_changes&&result.bytes&&result.version==version);
        CHECK(valid("",0,false));CHECK(!result.has_changes); // old unpaired installation is not a first install
        CHECK(valid("0.0.0",0,false));CHECK(!result.has_changes); // unknown baseline is never guessed
        CHECK(valid(version,sequence));CHECK(result.has_changes&&result.changes[0].added==0&&result.changes[0].changed==0);
        CHECK(!valid("wrong",sequence));CHECK(!valid(version,sequence+1));CHECK(!valid(version,sequence,true));
        CHECK(valid("",0,true,"mini_800"));CHECK(!valid("",0,true,"unknown"));
        for(JsonObject baseline:doc["changes"].as<JsonArray>()){
            CHECK(valid(baseline["from_version"].as<std::string>(),baseline["from_sequence"].as<unsigned>()));CHECK(result.has_changes);
            CHECK(result.changes[0].added==baseline["changes"]["registrations"]["new"].as<unsigned>());
            CHECK(result.changes[2].added==baseline["changes"]["logos"]["new"].as<unsigned>());
        }
        if(doc["changes"].size()){
            auto changes=doc["changes"].as<JsonArray>();JsonDocument duplicate;duplicate.set(changes[0]);changes.add(duplicate.as<JsonObject>());
            CHECK(!valid("",0));changes.remove(changes.size()-1);
        }
        auto item=doc["products"][0];const auto url=item["url"].as<std::string>();item["url"]="https://evil.example/content.psu";CHECK(!valid("",0));item["url"]=url;
        item["bytes"]=-1;CHECK(!valid("",0));item["bytes"]=1024;
        item["format"]="planeslate-update-v1";CHECK(!valid("",0));item["format"]="planeslate-content-v1";
        doc["requires"]["content_reader"]=2;CHECK(!valid("",0));doc["requires"]["content_reader"]=1;
        doc["first_install"]["logos"]["new"]=-1;CHECK(!valid("",0));doc["first_install"]["logos"]["new"]=0;
        doc["products"][1]["id"]="micro_360";CHECK(!valid("",0));
        CHECK(!content_update_manifest(std::string(16385,'x'),"micro_360","",0,false,result));
        std::cout<<checks<<" content feed checks passed\n";return 0;
    }
    if(argc==3&&std::string(argv[1])=="--content-usb"){
        std::ifstream input(argv[2],std::ios::binary);const std::string raw((std::istreambuf_iterator<char>(input)),{});CHECK(!raw.empty());
        JsonDocument header;CHECK(!deserializeJson(header,raw.substr(0,raw.find('\n'))));const auto product=header["product"].as<std::string>();
        const auto root=std::string(argv[2])+".usb.sd";std::filesystem::create_directories(root);DirectoryFiles files(root);UsbContent usb(root,product);Millis now=1;
        std::vector<TransferProgress> transfer_progress;usb.progress([&](const TransferProgress& p){transfer_progress.push_back(p);});
        auto call=[&](const char* op,std::size_t offset=0,const std::string& data="",const std::string& digest=""){
            JsonDocument request;request["id"]=++now;request["op"]=op;
            if(std::string(op)=="content-start"){request["bytes"]=raw.size();request["sha256"]=digest.empty()?sha256(raw):digest;}
            if(std::string(op)=="content-chunk"){request["offset"]=offset;std::string hex;for(unsigned char c:data){hex+="0123456789abcdef"[c>>4];hex+="0123456789abcdef"[c&15];}request["hex"]=hex;}
            std::string wire;serializeJson(request,wire);JsonDocument reply;CHECK(!deserializeJson(reply,usb.command(wire,now,true)));CHECK(reply["id"]==now);return reply;
        };
        auto send=[&](){for(std::size_t at=0;at<raw.size();at+=4096){auto reply=call("content-chunk",at,raw.substr(at,4096));CHECK(reply["ok"]==true);CHECK(reply["offset"]==std::min(at+4096,raw.size()));}};
        CHECK(call("info")["content_protocol"]==1);CHECK(call("info")["product"]==product);CHECK(call("info")["progress_protocol"]==1);
        CHECK(call("content-finish")["ok"]==false);CHECK(!usb.changed());
        CHECK(call("content-start")["ok"]==true);CHECK(usb.active());CHECK(call("content-start")["ok"]==false);
        CHECK(call("content-chunk",1,"x")["ok"]==false);CHECK(call("start")["ok"]==false);
        send();CHECK(installed_manifest(files,"library").status==ReadStatus::missing);CHECK(installed_manifest(files,"catalog").status==ReadStatus::missing);
        CHECK(call("abort")["ok"]==true);CHECK(!usb.active());CHECK(!usb.changed());
        CHECK(call("content-start")["ok"]==true);usb.tick(now+60000,true);CHECK(!usb.active());CHECK(call("content-finish")["ok"]==false);
        CHECK(call("content-start")["ok"]==true);send();CHECK(call("content-finish")["ok"]==true);CHECK(!usb.active());CHECK(usb.changed());CHECK(!usb.changed());
        CHECK(usb.status().phase==TransferPhase::complete&&usb.status().received==raw.size()&&usb.status().total==raw.size());
        CHECK(!usb.events()); // Old senders receive no unsolicited protocol frames.
        CHECK(std::any_of(transfer_progress.begin(),transfer_progress.end(),[](const auto& p){return p.phase==TransferPhase::verifying;}));
        CHECK(std::any_of(transfer_progress.begin(),transfer_progress.end(),[](const auto& p){return p.phase==TransferPhase::activating;}));
        const auto library=installed_manifest(files,"library"),catalog=installed_manifest(files,"catalog");CHECK(library.status==ReadStatus::ok&&catalog.status==ReadStatus::ok);
        CHECK(call("content-start",0,"",std::string(64,'0'))["ok"]==true);send();CHECK(call("content-finish")["ok"]==false);CHECK(!usb.changed());
        CHECK(installed_manifest(files,"library").data==library.data);CHECK(installed_manifest(files,"catalog").data==catalog.data);
        CHECK(call("content-start")["ok"]==true);usb.tick(++now,false);CHECK(!usb.active());CHECK(!usb.changed());
        std::cout<<checks<<" shared USB content checks passed\n";return 0;
    }
    if(argc==4&&(std::string(argv[1])=="--content-install"||std::string(argv[1])=="--content-verify")){
        std::ifstream input(argv[2],std::ios::binary);const std::string raw((std::istreambuf_iterator<char>(input)),{});
        JsonDocument header;CHECK(!deserializeJson(header,raw.substr(0,raw.find('\n'))));
        std::filesystem::create_directories(argv[3]);ContentUpdate update(argv[3],header["product"].as<std::string>(),raw.size(),sha256(raw));
        for(std::size_t at=0;at<raw.size();at+=4096)CHECK(update.write(raw.data()+at,std::min<std::size_t>(4096,raw.size()-at),1+at/4096));
        CHECK(update.finish(2+raw.size()/4096));
        DirectoryFiles files(argv[3]);CHECK(installed_manifest(files,"library").status==ReadStatus::ok);CHECK(installed_manifest(files,"catalog").status==ReadStatus::ok);
        if(std::string(argv[1])=="--content-install"){
            CatalogLibrary catalog(files);CHECK(catalog.registration("HB-AZA").status==ReadStatus::ok);
            LiveryLibrary library(files);CHECK(library.lookup("A320","SWR",header["product"]=="micro_360"?Layout::compact:Layout::large).status==LiveryStatus::exact);
        }
        std::cout<<checks<<" shared content install checks passed\n";return 0;
    }
    if(argc==3&&std::string(argv[1])=="--content-stream"){
        std::ifstream input(argv[2],std::ios::binary);const std::string raw((std::istreambuf_iterator<char>(input)),{});
        CHECK(!raw.empty());JsonDocument header;CHECK(!deserializeJson(header,raw.substr(0,raw.find('\n'))));
        const auto product=header["product"].as<std::string>();
        const auto root=std::string(argv[2])+".sd";std::filesystem::create_directories(root);DirectoryFiles files(root);
        auto unchanged=[&](){CHECK(installed_manifest(files,"library").status==ReadStatus::missing);CHECK(installed_manifest(files,"catalog").status==ReadStatus::missing);};
        {ContentUpdate wrong(root,product=="micro_360"?"mini_800":"micro_360",raw.size(),sha256(raw));CHECK(!wrong.write(raw.data(),raw.size(),1));}unchanged();
        {ContentUpdate interrupted(root,product,raw.size(),sha256(raw));const bool accepted=interrupted.write(raw.data(),raw.size()-1,2);if(!accepted)std::cerr<<"Interrupted content stream: "<<interrupted.error()<<"\n";CHECK(accepted);CHECK(!interrupted.finish(3));}unchanged();
        {ContentUpdate damaged(root,product,raw.size(),std::string(64,'0'));CHECK(damaged.write(raw.data(),raw.size(),4));CHECK(!damaged.finish(5));}unchanged();
        // Catalog validation must run in finish(), after the transport can be
        // released, and still reject a staged file damaged before activation.
        {ContentUpdate deferred(root,product,raw.size(),sha256(raw));CHECK(deferred.write(raw.data(),raw.size(),5));
            std::string index_path;
            for(const auto& entry:std::filesystem::recursive_directory_iterator(root+"/catalog/generations"))
                if(entry.path().filename()=="airlines.idx"){index_path=entry.path().string();break;}
            CHECK(!index_path.empty());
            std::ifstream saved(index_path,std::ios::binary);const std::string original((std::istreambuf_iterator<char>(saved)),{});saved.close();
            {std::ofstream out(index_path,std::ios::binary|std::ios::trunc);out<<"damaged";}
            CHECK(!deferred.finish(6));CHECK(deferred.error().find("airlines.idx")!=std::string::npos);
            {std::ofstream out(index_path,std::ios::binary|std::ios::trunc);out.write(original.data(),original.size());}
        }unchanged();
        {ContentUpdate missing_image(root,product,raw.size(),sha256(raw));CHECK(missing_image.write(raw.data(),raw.size(),6));
            bool removed=false;for(const auto& entry:std::filesystem::recursive_directory_iterator(root+"/library/generations")){
                if(entry.path().extension()==".png"){CHECK(std::filesystem::remove(entry.path()));removed=true;break;}
            }
            CHECK(removed);CHECK(!missing_image.finish(7));}unchanged();
        {ContentUpdate update(root,product,raw.size(),sha256(raw));
            for(std::size_t at=0;at<raw.size();at+=73){const bool ok=update.write(raw.data()+at,std::min<std::size_t>(73,raw.size()-at),6+at/73);if(!ok)std::cerr<<update.error()<<"\n";CHECK(ok);}
            unchanged();CHECK(update.finish(7+raw.size()/73));CHECK(!update.finish(8+raw.size()/73));}
        CHECK(installed_manifest(files,"library").status==ReadStatus::ok);CHECK(installed_manifest(files,"catalog").status==ReadStatus::ok);
        CatalogLibrary catalog(files);CHECK(catalog.registration("HB-AZA").status==ReadStatus::ok);
        LiveryLibrary library(files);CHECK(library.lookup("A320","SWR",product=="micro_360"?Layout::compact:Layout::large).status==LiveryStatus::exact);
        std::cout<<checks<<" shared content stream checks passed\n";return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--library-images") {
        DirectoryFiles files(argv[2]);
        auto manifest=files.read("library/manifest.json",4096);JsonDocument m;CHECK(!deserializeJson(m,manifest.data));
        auto index=files.read(m["index"]["path"].as<std::string>(),64*1024*1024);CHECK(index.status==ReadStatus::ok);
        std::istringstream lines(index.data);std::string line;unsigned count=0;std::set<std::string> seen;
        while(std::getline(lines,line)){
            JsonDocument e;CHECK(!deserializeJson(e,line));
            LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=e["path"].as<std::string>();
            asset.hash=e["sha256"].as<std::string>();asset.bytes=e["bytes"];asset.width=e["width"];asset.height=e["height"];
            if(!seen.insert(asset.path).second)continue;
            auto image=decode_png(files,asset,640,180);
            if(!image)std::cerr<<"Cannot decode "<<e["type"].as<std::string>()<<" "<<e["airline"].as<std::string>()<<" "<<asset.path<<"\n";
            CHECK(image);bool visible=false;
            for(unsigned i=0;i<image->width*image->height;++i)visible|=(image->pixels[i]&255)>16;
            CHECK(visible);++count;
        }
        std::cout<<count<<" library images decoded with visible pixels\n";return 0;
    }
    if(argc==3&&(std::string(argv[1])=="--catalog-stream"||std::string(argv[1])=="--catalog-stream-verify"||std::string(argv[1])=="--catalog-military")){
        std::ifstream input(argv[2],std::ios::binary);const std::string raw((std::istreambuf_iterator<char>(input)),{});
        CHECK(!raw.empty());JsonDocument header;CHECK(!deserializeJson(header,raw.substr(0,raw.find('\n'))));
        const auto product=header["product"].as<std::string>();CHECK(product=="micro_360"||product=="mini_800");
        const auto root=std::string(argv[2])+".sd";std::filesystem::create_directories(root);DirectoryFiles files(root);
        const auto before=installed_manifest(files,"catalog");
        {SdTransfer sd(root);LiveryUpdate wrong_component(sd,product,raw.size(),sha256(raw));CHECK(!wrong_component.write(raw.data(),raw.size(),1));}
        {SdTransfer sd(root);LiveryUpdate wrong_product(sd,product=="micro_360"?"mini_800":"micro_360",raw.size(),sha256(raw),"catalog");CHECK(!wrong_product.write(raw.data(),raw.size(),2));}
        {SdTransfer sd(root);LiveryUpdate interrupted(sd,product,raw.size(),sha256(raw),"catalog");CHECK(interrupted.write(raw.data(),raw.find('\n')+1,3));CHECK(!interrupted.finish(4));}
        {SdTransfer sd(root);LiveryUpdate damaged(sd,product,raw.size(),std::string(64,'0'),"catalog");CHECK(damaged.write(raw.data(),raw.size(),5));CHECK(!damaged.finish(6));}
        const auto after=installed_manifest(files,"catalog");CHECK(after.status==before.status&&after.data==before.data);
        {SdTransfer sd(root);LiveryUpdate update(sd,product,raw.size(),sha256(raw),"catalog");
            const std::size_t chunk=std::string(argv[1])=="--catalog-stream"?73:4096;
            for(std::size_t at=0;at<raw.size();at+=chunk){const bool ok=update.write(raw.data()+at,std::min<std::size_t>(chunk,raw.size()-at),7+at/chunk);if(!ok)std::cerr<<"Catalog stream error at "<<at<<": "<<update.error()<<"\n";CHECK(ok);}
            CHECK(update.finish(raw.size()/chunk+8));}
        CatalogLibrary catalog(files);
        if(std::string(argv[1])=="--catalog-military"){
            CatalogResolver resolver(files);resolver.refresh(true);
            Aircraft military;military.registration="15+01";military.type_icao="A320";
            resolver.enrich(military);CHECK(military.catalog&&military.catalog->special_name=="Test Paint");
            CHECK(military.catalog->special_categories.size()==1);
            military.registration="1501";resolver.enrich(military);
            CHECK(military.catalog&&military.catalog->special_name.empty());
        }else if(std::string(argv[1])=="--catalog-stream"){
            CHECK(catalog.registration("HB-AZA").status==ReadStatus::ok);
            CHECK(catalog.lookup("aliases","IATA:ZZ").status==ReadStatus::missing); // empty table is valid
        }else{CHECK(catalog.lookup("aircraft","A320").status==ReadStatus::ok);CHECK(catalog.lookup("airlines","SWR").status==ReadStatus::ok);}
        std::cout<<checks<<" catalog stream interoperability checks passed\n";return 0;
    }
    if (argc == 3 && std::string(argv[1]) == "--pack") {
        DirectoryFiles files(argv[2]); LiveryLibrary library(files);
        auto result = library.lookup("A20N", "SWR", Layout::compact);
        CHECK(result.status == LiveryStatus::exact && result.width == 1 && result.height == 1 && result.version == "test-v1");
        CHECK(library.lookup("A20N", "SWR", Layout::large).status == LiveryStatus::exact);
        std::cout << checks << " pack interoperability checks passed\n";
        return 0;
    }
    CHECK(argc == 3);
    rain_radar_cases(argv[2]);
    ogn_cases();ogn_live_cases();
    content_header_cases(argv[2]);
    traffic_timestamp_cases();
    extra_screen_service_cases();
    {
      FakeHttp http;AdsbLolProvider provider(http,reference::mappings);LocalTraffic traffic(provider);http.next.body=aircraft_json;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,1000));
      JsonDocument doc;deserializeJson(doc,aircraft_json);doc["ac"][0].remove("t");std::string raw;serializeJson(doc,raw);http.next.body=raw;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,31000));CHECK(traffic.state().population[0].aircraft.type_icao=="A20N");
      doc["ac"][0]["r"]="HB-OTHER";raw.clear();serializeJson(doc,raw);http.next.body=raw;CHECK(traffic.poll({47.46,8.55},Radius::normal,false,false,61000));CHECK(traffic.state().population[0].aircraft.type_icao.empty());
    }
    {
      const auto root=std::string(argv[2])+"/tail-import-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());std::filesystem::create_directories(root);DirectoryFiles fixture(argv[2]);auto png=fixture.read("rgba.png",4096);CHECK(png.status==ReadStatus::ok);TailImport importer(root);unsigned id=0;
      auto send=[&](JsonDocument& d){d["id"]=++id;std::string raw;serializeJson(d,raw);JsonDocument response;CHECK(!deserializeJson(response,importer.command(raw,id,true)));return response["ok"].as<bool>();};
      JsonDocument start;start["op"]="tail-start";start["airline"]="TST";start["width"]=2;start["height"]=2;start["bytes"]=unsigned(png.data.size());start["sha256"]=sha256(png.data);CHECK(send(start));
      JsonDocument chunk;chunk["op"]="tail-chunk";chunk["offset"]=0;std::string hex;for(unsigned char c:png.data){hex+="0123456789abcdef"[c>>4];hex+="0123456789abcdef"[c&15];}chunk["hex"]=hex;CHECK(send(chunk));JsonDocument finish;finish["op"]="tail-finish";CHECK(send(finish)&&importer.changed());DirectoryFiles files(root);LiveryResult tail;CHECK(load_airline_tail(files,"TST",tail));
      start["airline"]="../NVS";CHECK(!send(start));start["airline"]="BAD";start["path"]="nvs";CHECK(!send(start));start.remove("path");start["sha256"]=std::string(64,'0');CHECK(send(start));CHECK(send(chunk));CHECK(!send(finish));CHECK(!load_airline_tail(files,"BAD",tail));
      // A managed content generation overrides USB tails, including removals.
      const std::string prefix="library/generations/tails-1/";std::filesystem::create_directories(root+"/"+prefix);
      DirectoryFiles generation(root+"/"+prefix),library_directory(root+"/library");CHECK(generation.write_sync("TST.png",png.data));JsonDocument row;row["type"]="TAIL";row["airline"]="TST";row["layout"]="large";row["asset_type"]="airline_logo";row["review_status"]="cleared";row["path"]=prefix+"TST.png";row["sha256"]=sha256(png.data);row["bytes"]=unsigned(png.data.size());row["width"]=2;row["height"]=2;
      std::string index;serializeJson(row,index);index+='\n';CHECK(generation.write_sync("index.jsonl",index));
      JsonDocument manifest;manifest["schema"]=1;manifest["version"]="tails-1";manifest["mapping_version"]="v1";manifest["airline_tails"]=true;manifest["index"]["path"]=prefix+"index.jsonl";manifest["index"]["bytes"]=unsigned(index.size());manifest["index"]["entries"]=1;manifest["index"]["sha256"]=sha256(index);std::string raw;serializeJson(manifest,raw);CHECK(library_directory.write_sync("manifest.json",raw));
      CHECK(load_airline_tail(files,"TST",tail)&&tail.path==prefix+"TST.png");
      row["airline"]="NEW";index.clear();serializeJson(row,index);index+='\n';CHECK(generation.write_sync("index.jsonl",index));manifest["index"]["sha256"]=sha256(index);raw.clear();serializeJson(manifest,raw);CHECK(library_directory.write_sync("manifest.json",raw));
      CHECK(!load_airline_tail(files,"TST",tail));CHECK(load_airline_tail(files,"NEW",tail));
    }
    {std::ifstream fixture(std::string(argv[2])+"/real-weather.json");if(fixture){std::string raw((std::istreambuf_iterator<char>(fixture)),{});JsonDocument d;CHECK(!deserializeJson(d,raw));WeatherSnapshot weather;CHECK(parse_weather(raw,{47,8},d["current"]["time"].as<std::time_t>(),weather));CHECK(weather.terrain_elevation_m&&weather.hourly.size()==8);}}
    private_livery_upload_cases(argv[2]);
    aircraft_detail_service_cases(argv[2]);
    catalog_verification_cases(argv[2]);
    today_scratch_memory_cases();
    today_rank_snapshot_cases();
    catalog_cases(argv[2]);
    airport_service_cases(argv[2]);
    airport_map_cases(argv[2]);
    content_activation_cases(argv[2]);
    catalog_update_cases();
    update_plan_cases();
    firmware_cases();
    interaction_cases();radar_selection_cases();
    statistics_service_cases();weather_rework_service_cases(argv[2]);
    usb_input_cases();usb_cases(argv[2]);
    directory_cache_cases(argv[2]);
    custom_interests_cases();tracking_history_cases();route_overview_cases();tracking_route_metrics_cases();buffered_traffic_cases();trail_snapshot_settings_cases();aircraft_trail_cases();aircraft_trail_integration_cases();provider_fallback_cases();provider_cases(argv[1]); atomic_cases(); settings_cases(); today_cases(); livery_cases(); local_route_cases(); live_cases(); catalog_live_cases(argv[2]); tracking_service_cases(); image_cases(argv[2]); map_cases(argv[2]); map_cache_cases(argv[2]); livery_image_cache_cases();foreground_livery_priority_cases(argv[2]); statistics_operator_logo_cases(argv[2]); sparse_livery_index_cases(); proximity_reopen_cases(); carto_route_contrast_cases(); voyager_sd_cases(argv[2]); carto_cases(argv[2]); directory_cases(argv[2]);
    std::cout << checks << " service checks passed\n";
}
