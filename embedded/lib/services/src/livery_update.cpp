#include "planeslate/livery_update.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
namespace planeslate {
namespace {
std::string wire(JsonDocument& doc){std::string out;serializeJson(doc,out);return out;}
}
bool LiveryUpdate::fail(const char* message){error_=message;if(started_)storage_.abort();return false;}
bool LiveryUpdate::command(const std::string& request,Millis now){
    const auto response=storage_.command(request,now,true);JsonDocument reply;
    if(!detail::parse(reply,response))return fail("Invalid SD transfer response");
    if(reply["ok"]!=true){
        const auto reason=reply["error"].as<std::string>();
        return fail(reason.empty()?"SD transfer rejected the update":reason.c_str());
    }
    skip_=reply["skip"]==true;return true;
}
bool LiveryUpdate::record(Millis now){
    detail::BudgetAllocator allocator(32768);JsonDocument doc(&allocator);
    if(!detail::parse(doc,line_)||!doc.is<JsonObject>())return fail("Invalid update record");
    line_.clear();
    if(!started_){
        delta_=doc["format"]=="planeslate-update-v2";
        const auto kind=doc["kind"] | "library";
        if((doc["format"]!="planeslate-update-v1"&&!delta_)||doc["product"].as<std::string>()!=product_||
           !doc["files"].is<unsigned>()||!doc["manifest"].is<const char*>()||
           (kind_!="library"&&kind_!="catalog")||kind_!=kind||(kind_=="catalog"&&delta_))return fail("Update is not for this product/component");
        files_=doc["files"];manifest_=doc["manifest"].as<std::string>();
        if(!files_||files_>100001||manifest_.size()>4096||(kind_=="catalog"&&(files_<8||files_>10)))return fail("Invalid update size");
        doc["op"]="start";doc["kind"]=kind_;
        if(!command(wire(doc),now))return false;
        started_=true;return true;
    }
    if(done_>=files_||!doc["bytes"].is<unsigned>()||(kind_!="catalog"&&doc["bytes"].as<unsigned>()==0))return fail("Unexpected update file");
    if(!doc["reuse"].isUnbound()){
        if(!delta_||!doc["reuse"].is<const char*>())return fail("Unexpected local reuse record");
        doc["op"]="reuse";if(!command(wire(doc),now))return false;++done_;return true;
    }
    left_=doc["bytes"].as<unsigned>();offset_=0;
    doc["op"]="put";
    if(!command(wire(doc),now))return false;
    if(!left_){if(!skip_&&!command("{\"op\":\"finish\"}",now))return false;++done_;}
    return true;
}
bool LiveryUpdate::write(const char* data,std::size_t size,Millis now){
    if(!error_.empty()||committed_)return false;
    if(!expected_||expected_>1024u*1024*1024||size>expected_-received_)return fail("Update download too large");
    hash_.process(data,data+size);received_+=size;
    while(size){
        if(left_){
            const auto amount=std::min({size,left_,std::size_t(32768)});
            if(!skip_&&!storage_.write_binary(data,amount,now,true))
                return fail(storage_.binary_error().empty()?"SD binary write failed":storage_.binary_error().c_str());

            data+=amount;
            size-=amount;
            left_-=amount;
            offset_+=amount;
            if(!left_){if(!skip_&&!command("{\"op\":\"finish\"}",now))return false;++done_;}
        }else{
            char c=*data++;--size;
            if(c=='\n'){if(!record(now))return false;}
            else {line_+=c;if(line_.size()>8192)return fail("Update header too large");}
        }
    }
    return true;
}
bool LiveryUpdate::finish(Millis now){
    if(!error_.empty()||committed_)return false;
    if(received_!=expected_||!started_||left_||!line_.empty()||done_!=files_)return fail("Incomplete update");
    hash_.finish();if(picosha2::get_hash_hex_string(hash_)!=checksum_)return fail("Update checksum mismatch");
    JsonDocument command_doc;command_doc["op"]="activate";command_doc["manifest"]=manifest_;
    if(!command(wire(command_doc),now))return false;
    committed_=true;return true;
}
}
