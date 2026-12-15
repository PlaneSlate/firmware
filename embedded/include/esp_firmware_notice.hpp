#pragma once
#include "esp_firmware_update.hpp"
#include "esp_livery_update.hpp"
#include "planeslate/ui.hpp"

namespace planeslate::esp {
class FirmwarePrompt {
public:
    bool active() const { return offer_.sequence!=0; }
    void allow_automatic(bool allowed){if(!manual_&&!allowed)offer_={};}
    bool open(bool german,bool manual=false){
        if(active())return false;
        offer_=firmware_notice(german,manual);
        page_=0;busy_=false;manual_=manual;
        return active();
    }
    void render(ui::Canvas& canvas,const Settings& settings){
        canvas.set_theme(settings);canvas.german=settings.language=="de";
        pages_=ui::render_firmware_popup(canvas,offer_.version,offer_.notes,page_,busy_);
    }
    void touch(unsigned width,unsigned height,const ui::TouchAction& touch){
        using Action=ui::FirmwarePopupAction;
        const auto action=ui::firmware_popup_hit(width,height,touch);
        if(action==Action::previous&&page_>0)--page_;
        if(action==Action::next&&page_+1<pages_)++page_;
        if(action!=Action::install&&action!=Action::later)return;
        const auto op=action==Action::install?"notice-install":"notice-later";
        const auto reply=coordinated_firmware_action(std::string("{\"op\":\"")+op+"\",\"sequence\":"+std::to_string(offer_.sequence)+"}");
        if(reply.status==200||firmware_notice(false,true).sequence!=offer_.sequence)offer_={};
        else busy_=true;
    }
private:
    FirmwareNotice offer_;
    unsigned page_=0,pages_=1;
    bool busy_=false,manual_=false;
};
}
