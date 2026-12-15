#include "planeslate/content_release.hpp"
#include "planeslate/json_helpers.hpp"
#include <set>
namespace planeslate {
namespace {
bool version_valid(const std::string& version){
    if(version.empty()||version.size()>40)return false;
    unsigned dots=0,digits=0;
    for(char c:version){if(c=='.'){if(!digits||++dots>2)return false;digits=0;}else if(c>='0'&&c<='9')++digits;else return false;}
    return dots==2&&digits;
}
bool digest_valid(const std::string& value){return value.size()==64&&value.find_first_not_of("0123456789abcdef")==std::string::npos;}
bool read_counts(JsonVariantConst value,std::array<ContentChangeCount,5>& out){
    const char* categories[]={"registrations","airlines","logos","liveries","aircraft"};
    if(!value.is<JsonObjectConst>()||value.size()!=5)return false;
    for(unsigned i=0;i<5;++i){auto counts=value[categories[i]];
        if(!counts.is<JsonObjectConst>()||counts.size()!=3||!counts["new"].is<unsigned>()||!counts["changed"].is<unsigned>()||!counts["removed"].is<unsigned>())return false;
        out[i]={counts["new"].as<unsigned>(),counts["changed"].as<unsigned>(),counts["removed"].as<unsigned>()};
        if(out[i].added>100000||out[i].changed>100000||out[i].removed>100000||out[i].added+out[i].changed>100000||out[i].removed+out[i].changed>100000)return false;
    }
    return true;
}
}
bool content_update_manifest(const std::string& wire,const std::string& product,
    const std::string& installed_version,unsigned installed_sequence,bool first_install,ContentRelease& out,bool plus_assets){
    if((product!="micro_360"&&product!="mini_800")||wire.size()>16384||
       (first_install&&(!installed_version.empty()||installed_sequence)))return false;
    detail::BudgetAllocator allocator(65536);JsonDocument doc(&allocator);
    if(!detail::parse(doc,wire)||doc["schema"]!=1||doc["component"]!="content"||doc["channel"]!="stable"||
       doc["requires"].size()!=2||doc["requires"]["content_reader"]!=1||(doc["requires"]["catalog_reader"]!=1&&doc["requires"]["catalog_reader"]!=2&&doc["requires"]["catalog_reader"]!=3&&doc["requires"]["catalog_reader"]!=4)||
       !doc["sequence"].is<unsigned>()||!doc["sequence"].as<unsigned>()||doc["sequence"].as<unsigned>()<installed_sequence||
       !doc["products"].is<JsonArrayConst>()||doc["products"].size()!=2)return false;
    ContentRelease result;result.version=doc["version"].as<std::string>();result.sequence=doc["sequence"];
    if(!version_valid(result.version)||(result.sequence==installed_sequence&&result.version!=installed_version)||
       (result.sequence>installed_sequence&&!installed_version.empty()&&result.version==installed_version))return false;
    std::set<std::string> products;
    for(JsonObjectConst item:doc["products"].as<JsonArrayConst>()){
        const auto id=item["id"].as<std::string>(),file=id+"-content-"+result.version+".psu";
        const auto url=item["url"].as<std::string>(),hash=item["sha256"].as<std::string>();
        if((id!="micro_360"&&id!="mini_800")||!products.insert(id).second||item["format"]!="planeslate-content-v1"||
           item["kind"]!="content"||item["file"]!=file||!item["bytes"].is<unsigned>()||!item["bytes"].as<unsigned>()||
           item["bytes"].as<unsigned>()>1024u*1024*1024||!digest_valid(hash)||
           (url!="https://github.com/PlaneSlate/planeslate/releases/download/content-"+result.version+"/"+file&&
            url!="https://github.com/PlaneSlate/liveries/releases/download/content-"+result.version+"/"+file))return false;
        if(id==product){result.url=url;result.checksum=hash;result.bytes=item["bytes"];}
    }
    std::array<ContentChangeCount,5> counts{};
    if(!read_counts(doc["first_install"],counts)||!doc["changes"].is<JsonArrayConst>()||doc["changes"].size()>16)return false;
    if(first_install){result.changes=counts;result.has_changes=true;}
    std::set<unsigned> sequences;std::set<std::string> versions;
    for(JsonObjectConst baseline:doc["changes"].as<JsonArrayConst>()){
        const auto version=baseline["from_version"].as<std::string>();
        if(!version_valid(version)||version==result.version||!baseline["from_sequence"].is<unsigned>()||!baseline["from_sequence"].as<unsigned>()||
           baseline["from_sequence"].as<unsigned>()>=result.sequence||!sequences.insert(baseline["from_sequence"].as<unsigned>()).second||
           !versions.insert(version).second||!digest_valid(baseline["inventory_sha256"].as<std::string>())||!read_counts(baseline["changes"],counts))return false;
        if(version==installed_version&&baseline["from_sequence"].as<unsigned>()==installed_sequence){result.changes=counts;result.has_changes=true;}
    }
    if(installed_sequence==result.sequence){result.changes={};result.has_changes=true;}
    if(plus_assets&&doc["requires"]["catalog_reader"]==4){
        const auto asset=doc["device_assets"]["plus_1280"];const auto file="plus_1280-content-"+result.version+".psu";
        const auto url=asset["url"].as<std::string>(),checksum=asset["sha256"].as<std::string>();
        if(asset["file"].as<std::string>()!=file||asset["airport_variant"]!="plus"||asset["format"]!="planeslate-content-v1"||!digest_valid(checksum)||!asset["bytes"].is<unsigned>()||!asset["bytes"].as<unsigned>()||asset["bytes"].as<unsigned>()>1024u*1024*1024||
           (url!="https://github.com/PlaneSlate/liveries/releases/download/content-"+result.version+"/"+file&&url!="https://github.com/PlaneSlate/planeslate/releases/download/content-"+result.version+"/"+file))return false;
        result.url=url;result.checksum=checksum;result.bytes=asset["bytes"].as<unsigned>();
    }
    out=std::move(result);return true;
}
}
