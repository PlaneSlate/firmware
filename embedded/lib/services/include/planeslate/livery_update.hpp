#pragma once
#include "planeslate/sd_transfer.hpp"
namespace planeslate {
// Bounded streaming decoder. Files are staged using the existing SD transaction.
// Activation is a separate final step after the entire download hash is verified.
class LiveryUpdate {
public:
    LiveryUpdate(SdTransfer& storage, std::string product, std::size_t bytes, std::string checksum, std::string kind="library")
        : storage_(storage), product_(std::move(product)), checksum_(std::move(checksum)), kind_(std::move(kind)), expected_(bytes) {}
    ~LiveryUpdate() { if(started_ && !committed_)storage_.abort(); }
    bool write(const char*,std::size_t,Millis);
    bool finish(Millis);
    const std::string& error() const { return error_; }
    std::size_t received() const { return received_; }
private:
    bool command(const std::string&,Millis);
    bool fail(const char*);
    bool record(Millis);
    SdTransfer& storage_;
    std::string product_,checksum_,kind_,line_,manifest_,error_;
    std::size_t expected_,received_=0,left_=0,offset_=0;
    unsigned files_=0,done_=0;
    bool started_=false,skip_=false,committed_=false,delta_=false;
    picosha2::hash256_one_by_one hash_;
};
}
