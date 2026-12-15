#include "planeslate/content_update.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
namespace planeslate {
bool ContentUpdate::fail(const char* message){
    error_=message;component_.reset();library_.abort();catalog_.abort();return false;
}
bool ContentUpdate::header(){
    detail::BudgetAllocator allocator(16384);JsonDocument doc(&allocator);
    product_=content_product_id(product_);
    if(!detail::parse(doc,line_)||doc["format"]!="planeslate-content-v1"||doc["product"].as<std::string>()!=product_||
       (product_!="micro_360"&&product_!="mini_800")||doc["requires"]["content_reader"]!=1||
       !doc["sequence"].is<unsigned>()||!doc["sequence"].as<unsigned>()||!doc["version"].is<const char*>())return fail("Incompatible content package");
    // ArduinoJson serializes a missing/null value to "null" when converting
    // directly to std::string. A normal Micro package has no map variant.
    const auto field=doc["airport_variant"];
    if(!field.isNull()){
        if(!field.is<const char*>())return fail("Invalid airport map package variant");
        const auto variant=field.as<std::string>();
        const std::string expected=device_=="plus_1280"?"plus":device_=="mini_800"?"mini":"";
        if(!variant.empty()&&variant!=expected)return fail("Airport map package is for a different display");
    }
    version_=doc["version"].as<std::string>();sequence_=doc["sequence"];
    if(version_.empty()||version_.size()>48||version_.front()=='.'||version_.back()=='.'||version_.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=std::string::npos)return fail("Invalid content version");
    auto parts=doc["components"].as<JsonArray>();if(parts.size()!=2)return fail("Both content components are required");
    std::size_t total=line_.size()+1;
    for(unsigned i=0;i<2;++i){
        auto part=parts[i];digests_[i]=part["sha256"].as<std::string>();
        if(part["kind"]!=(i?"catalog":"library")||!part["bytes"].is<unsigned>()||!part["bytes"].as<unsigned>()||
           digests_[i].size()!=64||digests_[i].find_first_not_of("0123456789abcdef")!=std::string::npos)return fail("Invalid content component");
        sizes_[i]=part["bytes"].as<unsigned>();
        if(sizes_[i]>expected_-total)return fail("Invalid content length");total+=sizes_[i];
    }
    if(total!=expected_)return fail("Invalid content length");
    line_.clear();started_=true;left_=sizes_[0];
    component_=std::make_unique<LiveryUpdate>(library_,product_,sizes_[0],digests_[0],"library");return true;
}
bool ContentUpdate::write(const char* data,std::size_t size,Millis now){
    if(!error_.empty()||committed_)return false;
    if(!data||!expected_||expected_>1024u*1024*1024||size>expected_-received_)return fail("Invalid content download size");
    hash_.process(data,data+size);received_+=size;
    while(size){
        if(!started_){
            char c=*data++;--size;if(c=='\n'){if(!header())return false;}
            else{line_+=c;if(line_.size()>2048)return fail("Content header too large");}
        }else{
            if(done_>=2||!component_)return fail("Trailing content data");
            const auto amount=std::min(size,left_);
            if(!component_->write(data,amount,now)){const auto message=component_->error();return fail(message.c_str());}
            data+=amount;size-=amount;left_-=amount;
            if(!left_){
                // The last component is validated by finish(), after the caller
                // can release its TLS connection and download buffer. This
                // avoids overlapping transport and catalog-validation memory.
                if(done_==1){if(size)return fail("Trailing content data");break;}
                if(!component_->finish(now)){const auto message=component_->error();return fail(message.c_str());}
                component_.reset();++done_;
                if(done_==1){left_=sizes_[1];component_=std::make_unique<LiveryUpdate>(catalog_,product_,sizes_[1],digests_[1],"catalog");}
            }
        }
    }
    return true;
}
bool ContentUpdate::finish(Millis now){
    if(!error_.empty()||committed_)return false;
    if(received_!=expected_||!started_||done_!=1||left_||!component_)return fail("Incomplete content download");
    if(progress_)progress_({TransferPhase::verifying,received_,expected_});
    hash_.finish();if(picosha2::get_hash_hex_string(hash_)!=checksum_)return fail("Content checksum mismatch");
    if(!component_->finish(now)){const auto message=component_->error();return fail(message.c_str());}
    component_.reset();++done_;
    if(!library_.activate_content(catalog_,version_,sequence_,device_=="plus_1280"?"plus":device_=="mini_800"?"mini":"unsupported"))return fail("Shared content activation failed");
    committed_=true;return true;
}
}
