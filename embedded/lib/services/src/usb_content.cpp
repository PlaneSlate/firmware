#include "planeslate/usb_content.hpp"
#include "planeslate/json_helpers.hpp"
namespace planeslate {
void UsbContent::tick(Millis now,bool mounted){
    const bool legacy_active=legacy_.active();
    legacy_.tick(now,mounted);
    if(legacy_active&&!legacy_.active())update({TransferPhase::failed});
    if(content_&&(!mounted||now-touched_>=60000)){content_.reset();update({TransferPhase::failed});}
}
std::string UsbContent::command(const std::string& wire,Millis now,bool mounted){
    tick(now,mounted);detail::BudgetAllocator allocator(32768);JsonDocument input(&allocator),reply;
    auto result=[&](const char* error=nullptr){reply["ok"]=!error;if(error)reply["error"]=error;std::string output;serializeJson(reply,output);return output;};
    if(wire.size()>10000||!detail::parse(input,wire)||!input.is<JsonObject>())return result("Invalid USB request");
    reply["id"]=input["id"];const auto op=input["op"].as<std::string>();
    if(op=="abort"){content_.reset();if(status_.phase!=TransferPhase::failed)update({TransferPhase::cancelled});return legacy_.command(wire,now,mounted);}
    if(op=="info"){
        const auto data=legacy_.command(wire,now,mounted);
        if(!detail::parse(reply,data))return result("Invalid SD response");
        reply["content_protocol"]=1;reply["product"]=product_;reply["content_product"]=content_product_id(product_);reply["active"]=active();
        reply["content_received"]=content_?content_->received():0;reply["progress_protocol"]=1;reply["content_delta"]=1;return result();
    }
    if(op=="content-start"){
        const auto hash=input["sha256"].as<std::string>();
        if(!mounted||active())return result("SD unavailable or another transfer is active");
        if(!input["bytes"].is<unsigned>()||!input["bytes"].as<unsigned>()||input["bytes"].as<unsigned>()>1024u*1024*1024||
           hash.size()!=64||hash.find_first_not_of("0123456789abcdef")!=std::string::npos)return result("Invalid content size or checksum");
        content_=std::make_unique<ContentUpdate>(root_,product_,input["bytes"].as<unsigned>(),hash);touched_=now;
        events_=input["progress_protocol"]==1;update({TransferPhase::receiving,0,input["bytes"].as<unsigned>()});
        content_->progress([this](const TransferProgress& p){auto status=p;status.received=content_->received();status.total=status_.total;update(status);});
        reply["offset"]=0;return result();
    }
    if(op=="content-chunk"||op=="content-finish"){
        if(!content_||!mounted)return result("No active content transfer");
        if(op=="content-finish"){
            const bool ok=content_->finish(now);const auto error=content_->error();content_.reset();
            update({ok?TransferPhase::complete:TransferPhase::failed});
            if(ok)changed_=true;return result(ok?nullptr:error.c_str());
        }
        const auto hex=input["hex"].as<std::string>();
        if(!input["offset"].is<unsigned>()||input["offset"].as<unsigned>()!=content_->received()||hex.empty()||hex.size()>8192||hex.size()%2||
           hex.find_first_not_of("0123456789abcdef")!=std::string::npos)return result("Invalid content chunk or offset");
        std::string bytes;bytes.reserve(hex.size()/2);
        auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
        for(std::size_t i=0;i<hex.size();i+=2)bytes+=static_cast<char>((digit(hex[i])<<4)|digit(hex[i+1]));
        if(!content_->write(bytes.data(),bytes.size(),now)){const auto error=content_->error();content_.reset();update({TransferPhase::failed});return result(error.c_str());}
        update({TransferPhase::receiving,content_->received(),status_.total});
        touched_=now;reply["offset"]=content_->received();return result();
    }
    if(content_)return result("A shared content transfer is active");
    const auto response=legacy_.command(wire,now,mounted);
    JsonDocument data;if(detail::parse(data,response)&&data["ok"]==true){
        if(op=="start"){events_=input["progress_protocol"]==1;legacy_offset_=0;update({TransferPhase::receiving,0,input["total_bytes"].as<unsigned>(),0,input["files"].as<unsigned>()});}
        else if(op=="put"){legacy_offset_=0;if(data["skip"]==true)status_.received+=input["bytes"].as<unsigned>();update({TransferPhase::receiving,status_.received,status_.total,status_.checked,status_.files});}
        else if(op=="chunk"){const auto offset=data["offset"].as<unsigned>();if(offset>=legacy_offset_)status_.received+=offset-legacy_offset_;legacy_offset_=offset;update({TransferPhase::receiving,status_.received,status_.total,status_.checked,status_.files});}
        else if(op=="finish")update({TransferPhase::receiving,status_.received,status_.total,status_.checked+1,status_.files});
        else if(op=="activate")update({TransferPhase::complete});
    }else if(op!="info")update({TransferPhase::failed});
    if(op=="activate"){JsonDocument data;if(detail::parse(data,response)&&data["ok"]==true)changed_=true;}
    return response;
}
}
