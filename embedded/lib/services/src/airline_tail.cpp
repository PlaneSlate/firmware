#include "planeslate/airline_tail.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/sd_transfer.hpp"
namespace planeslate {
std::shared_ptr<const Image> load_airline_tail(Files& files,const std::string& icao,LiveryResult& out,const std::function<bool()>& current,LiveryLibrary* library){
    out={};if(icao.size()!=3||icao.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)return {};
    if(current&&!current())return {};
    const auto installed=installed_manifest(files,"library");
    if(installed.status==ReadStatus::error)return {};
    if(installed.status==ReadStatus::ok){
        detail::BudgetAllocator budget(8192);JsonDocument manifest(&budget);
        if(!detail::parse(manifest,installed.data))return {};
        if(manifest["airline_tails"]==true){
            LiveryLibrary temporary(files);auto asset=(library?*library:temporary).lookup("TAIL",icao,Layout::large,true);
            if(asset.status!=LiveryStatus::exact)return {};
            const auto image=decode_png(files,asset,128,96,current,true);
            if(image&&(!current||current()))out=asset;else return {};
            return image;
        }
    }
    const auto stem="tail-logos/"+icao;
    const auto record=files.read(stem+".json",1024);
    if(record.status!=ReadStatus::ok)return {};
    detail::BudgetAllocator budget(8192);JsonDocument doc(&budget);
    if(!detail::parse(doc,record.data)||doc["schema"]!=1||doc["airline"]!=icao||doc["path"]!=stem+".png"||
       !doc["width"].is<unsigned>()||!doc["height"].is<unsigned>()||!doc["bytes"].is<unsigned>())return {};
    LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=stem+".png";asset.hash=doc["sha256"].as<std::string>();
    asset.width=doc["width"];asset.height=doc["height"];asset.bytes=doc["bytes"];
    if(asset.hash.size()!=64||asset.hash.find_first_not_of("0123456789abcdef")!=std::string::npos)return {};
    const auto image=decode_png(files,asset,128,96,current,true);
    if(!image||(current&&!current()))return {};
    out=asset;return image;
}
}
