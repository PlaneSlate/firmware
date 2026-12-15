#pragma once
namespace planeslate {
// Initialized on the setup owner before publishing work to any network task.
class LocalNetworkStartup {
    bool ready_=false;
public:
    template<class Initialize> bool start(Initialize initialize) {
        if(!ready_)ready_=initialize();
        return ready_;
    }
    bool ready() const {return ready_;}
};
}
