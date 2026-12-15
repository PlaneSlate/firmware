#pragma once
#include "planeslate/livery_update.hpp"

namespace planeslate {
// One bounded stream containing the two existing component streams. Neither
// staged component becomes visible until the complete outer checksum is valid.
class ContentUpdate {
public:
    ContentUpdate(std::string root,std::string product,std::size_t bytes,std::string checksum)
        : library_(root,true),catalog_(std::move(root),true),device_(product),product_(std::move(product)),checksum_(std::move(checksum)),expected_(bytes) {}
    ~ContentUpdate() { library_.abort();catalog_.abort(); }
    bool write(const char*,std::size_t,Millis);
    bool finish(Millis);
    const std::string& error() const { return error_; }
    std::size_t received() const { return received_; }
    void progress(TransferProgressSink sink){progress_=std::move(sink);library_.progress(progress_);catalog_.progress(progress_);}
private:
    TransferProgressSink progress_;
    bool header();
    bool fail(const char*);
    SdTransfer library_,catalog_;
    std::string device_,product_,checksum_,line_,version_,error_;
    std::array<std::size_t,2> sizes_{};
    std::array<std::string,2> digests_{};
    std::unique_ptr<LiveryUpdate> component_;
    std::size_t expected_,received_=0,left_=0;
    unsigned sequence_=0,done_=0;
    bool started_=false,committed_=false;
    picosha2::hash256_one_by_one hash_;
};
}
