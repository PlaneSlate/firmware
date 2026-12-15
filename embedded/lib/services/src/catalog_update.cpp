#include "planeslate/catalog_update.hpp"
#include "planeslate/json_helpers.hpp"
#include <set>
namespace planeslate {
bool catalog_update_manifest(const std::string& wire,const std::string& product,unsigned minimum,CatalogRelease& out){
    if((product!="micro_360"&&product!="mini_800")||wire.size()>16384)return false;
    detail::BudgetAllocator allocator(32768);JsonDocument doc(&allocator);
    if(!detail::parse(doc,wire)||doc["schema"]!=1||doc["component"]!="catalog"||doc["channel"]!="stable"||
       doc["requires"].size()!=1||(doc["requires"]["catalog_reader"]!=1&&doc["requires"]["catalog_reader"]!=2&&doc["requires"]["catalog_reader"]!=3&&doc["requires"]["catalog_reader"]!=4)||!doc["sequence"].is<unsigned>()||
       doc["sequence"].as<unsigned>()<=minimum||!doc["revision"].is<unsigned>()||doc["products"].size()!=2)return false;
    const auto version=doc["version"].as<std::string>();
    if(version.empty()||version.size()>32)return false;
    unsigned dots=0,digits=0;
    for(char c:version){if(c=='.'){if(!digits||++dots>2)return false;digits=0;}else if(c>='0'&&c<='9')++digits;else return false;}
    if(dots!=2||!digits)return false;
    std::set<std::string> ids;CatalogRelease result;
    for(JsonObjectConst item:doc["products"].as<JsonArrayConst>()){
        const auto id=item["id"].as<std::string>(),file=id+"-catalog-"+version+".psu";
        const auto hash=item["sha256"].as<std::string>();
        if((id!="micro_360"&&id!="mini_800")||!ids.insert(id).second||item["format"]!="planeslate-update-v1"||
           item["kind"]!="catalog"||item["file"].as<std::string>()!=file||!item["bytes"].is<unsigned>()||
           !item["bytes"].as<unsigned>()||item["bytes"].as<unsigned>()>128u*1024*1024||
           hash.size()!=64||hash.find_first_not_of("0123456789abcdef")!=std::string::npos||
           (item["url"].as<std::string>()!="https://github.com/PlaneSlate/liveries/releases/download/catalog-"+version+"/"+file&&
            item["url"].as<std::string>()!="https://github.com/PlaneSlate/planeslate/releases/download/catalog-"+version+"/"+file))return false;
        if(id==product)result={version,item["url"].as<std::string>(),hash,doc["sequence"].as<unsigned>(),item["bytes"].as<unsigned>()};
    }
    out=std::move(result);return !out.url.empty();
}
}
