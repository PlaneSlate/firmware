#pragma once
#include <array>
#include <cstdint>
#include <string>
namespace planeslate {
// Reuses the three existing installers. Assets precede mappings; firmware reboots last.
struct UpdateCommand { int component=-1; const char* op="status"; };
class UpdatePlan {
    std::array<bool,3> enabled_{};
    int component_=0;
    bool install_=false,issued_=false,active_=false;
    std::string state_="idle";
public:
    bool start(bool assets,bool catalog,bool firmware){
        if(active_)return false;
        enabled_={assets,catalog,firmware};component_=0;install_=issued_=false;
        active_=true;state_="running";return true;
    }
    bool active()const{return active_;}
    int component()const{return component_;}
    const std::string& state()const{return state_;}
    void fail(){active_=false;state_="error";}
    UpdateCommand next(const std::array<std::string,3>& states){
        if(!active_)return {};
        while(component_<3){
            if(!enabled_[component_]){++component_;continue;}
            if(!issued_){issued_=true;return {component_,install_?"install":"check"};}
            const auto& state=states[component_];
            if(state=="error"){fail();return {};}
            if(!install_&&state=="available"){install_=true;issued_=false;continue;}
            if(state=="current"||state=="installed"){
                ++component_;install_=issued_=false;continue;
            }
            if(component_==2&&state=="rebooting"){active_=false;state_="rebooting";}
            return {};
        }
        active_=false;state_="completed";return {};
    }
};
inline bool automatic_update_due(std::int64_t now,std::int64_t last,bool ready,bool enabled){
    return ready&&enabled&&now>=1704067200&&(last==0||now<last||now-last>=86400);
}
}
