#include "planeslate/firmware_update.hpp"
#include "planeslate/json_helpers.hpp"
namespace planeslate {
namespace {
bool version_ok(const std::string& value){
    if(value.empty()||value.size()>32)return false;
    unsigned dots=0,digits=0;
    for(char c:value){if(c=='.'){if(!digits||++dots>2)return false;digits=0;}
        else if(c>='0'&&c<='9'){++digits;}else return false;}
    return dots==2&&digits>0;
}
}
bool firmware_manifest(const std::string& wire,const std::string& product,unsigned minimum,
                       std::size_t capacity,FirmwareRelease& out,unsigned hardware_revision){
    if((product!="mini_800"&&product!="micro_360"&&product!="micro_480"&&product!="plus_1280")||wire.size()>16384)return false;
    if(hardware_revision&&(hardware_revision!=103||(product!="mini_800"&&product!="plus_1280")))return false;
    JsonDocument doc;
    if(!detail::parse(doc,wire)||doc["schema"]!=1||doc["format"]!="planeslate-firmware-v1"||
       doc["channel"]!=(hardware_revision?(product=="plus_1280"?"plus-p4-v1.3":"mini-p4-v1.3"):"stable")||!doc["products"].is<JsonArray>())return false;
    FirmwareRelease candidate;unsigned matches=0;
    for(JsonObject item:doc["products"].as<JsonArray>()){
        if(item["id"].as<std::string>()!=product)continue;
        if(++matches!=1||!item["sequence"].is<unsigned>()||!item["bytes"].is<unsigned>())return false;
        candidate={product,item["version"].as<std::string>(),item["url"].as<std::string>(),
                   item["sha256"].as<std::string>(),item["sequence"].as<unsigned>(),item["bytes"].as<unsigned>(),hardware_revision};
        if(hardware_revision&&(!item["chip_revision"].is<unsigned>()||item["chip_revision"].as<unsigned>()!=hardware_revision||
           candidate.url!=std::string(firmware_repository)+(product=="plus_1280"?"plus-p4-v1.3-":"mini-p4-v1.3-ota-")+candidate.version+"/"+product+"-v1.3-firmware.bin"))return false;
        const std::string prefix=firmware_repository;
        if(candidate.sequence<=minimum||!version_ok(candidate.version)||!candidate.bytes||candidate.bytes>capacity||
           candidate.checksum.size()!=64||candidate.checksum.find_first_not_of("0123456789abcdef")!=std::string::npos||
           candidate.url.compare(0,prefix.size(),prefix)!=0||candidate.url.size()>400)return false;
        const auto path=candidate.url.substr(prefix.size());
        if(path.empty()||path.find("..")!=std::string::npos||path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/")!=std::string::npos)return false;
        const auto notes=item["patch_notes"];
        if(!notes.isNull()){
            if(!notes.is<JsonObject>()||notes.size()!=2)return false;
            for(const auto& lang:{"de","en"}){
                if(!notes[lang].is<const char*>())return false;
                const auto text=notes[lang].as<std::string>();
                if(text.size()>600||text.find_first_not_of(" \n\r\t")==std::string::npos||
                   std::any_of(text.begin(),text.end(),[](unsigned char ch){return ch<32&&ch!='\n';}))return false;
                (lang[0]=='d'?candidate.notes_de:candidate.notes_en)=text;
            }
            if(!hardware_revision&&candidate.url!=prefix+"firmware-"+candidate.version+"/"+product+"-firmware.bin")return false;
        }
    }
    if(matches!=1)return false;out=std::move(candidate);return true;
}
std::string firmware_marker(const FirmwareRelease& r){return "PlaneSlateFirmware:"+r.product+":"+r.version+":"+std::to_string(r.sequence)+":";}
const char* firmware_error_name(FirmwareError error){
    switch(error){case FirmwareError::none:return "none";case FirmwareError::state:return "state";case FirmwareError::length:return "length";
    case FirmwareError::target_begin:return "target_begin";case FirmwareError::target_write:return "target_write";
    case FirmwareError::stream_hash:return "stream_hash";case FirmwareError::sdk_end:return "sdk_end";
    case FirmwareError::partition_read:return "partition_read";case FirmwareError::marker:return "marker";
    case FirmwareError::readback_hash:return "readback_hash";case FirmwareError::boot_selection:return "boot_selection";
    default:return "target_verify";}
}
bool FirmwareUpdate::begin(){
    if(started_||failed_||!release_.bytes){error_=FirmwareError::state;return false;}
    started_=target_.begin(release_.bytes);failed_=!started_;if(failed_)error_=FirmwareError::target_begin;return started_;
}
bool FirmwareUpdate::write(const char* data,std::size_t size){
    if(!started_||failed_||committed_){if(!failed_)error_=FirmwareError::state;return false;}
    if(!data||!size||size>release_.bytes-received_){error_=FirmwareError::length;return failed_=true,false;}
    if(!target_.write(data,size)){error_=FirmwareError::target_write;return failed_=true,false;}
    hash_.process(data,data+size);received_+=size;return true;
}
bool FirmwareUpdate::verify(){
    if(!started_||failed_||committed_){if(!failed_)error_=FirmwareError::state;return false;}
    if(verified_)return true;
    if(received_!=release_.bytes){error_=FirmwareError::length;return false;}
    hash_.finish();checksum_=picosha2::get_hash_hex_string(hash_);
    if(checksum_!=release_.checksum){error_=FirmwareError::stream_hash;return failed_=true,false;}
    if(!target_.verify(release_)){error_=target_.error();return failed_=true,false;}
    verified_=true;error_=FirmwareError::none;return true;
}
bool FirmwareUpdate::finish(){
    if(!verify())return false;
    committed_=target_.activate();failed_=!committed_;error_=committed_?FirmwareError::none:FirmwareError::boot_selection;return committed_;
}
}
