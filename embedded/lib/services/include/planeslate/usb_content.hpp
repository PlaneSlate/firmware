#pragma once
#include "planeslate/content_update.hpp"
namespace planeslate {
// Serial recovery uses the same paired decoder and sole SD worker as Wi-Fi.
class UsbContent {
public:
    UsbContent(std::string root,std::string product):root_(std::move(root)),product_(std::move(product)),legacy_(root_){legacy_.progress([this](const TransferProgress& p){auto status=p;status.received=status_.received;status.total=status_.total;update(status);});}
    std::string command(const std::string&,Millis,bool mounted);
    void tick(Millis,bool mounted);
    bool active()const{return content_||legacy_.active();}
    bool changed(){const bool result=changed_;changed_=false;return result;}
    void progress(TransferProgressSink sink){sink_=std::move(sink);}
    bool events()const{return events_;}
    const TransferProgress& status()const{return status_;}
private:
    TransferProgressSink sink_;
    TransferProgress status_;
    bool events_=false;
    std::size_t legacy_offset_=0;
    void update(TransferProgress p){if(!p.total){p.received=status_.received;p.total=status_.total;}status_=p;if(sink_)sink_(status_);}
    std::string root_,product_;
    SdTransfer legacy_;
    std::unique_ptr<ContentUpdate> content_;
    Millis touched_=0;
    bool changed_=false;
};
}
