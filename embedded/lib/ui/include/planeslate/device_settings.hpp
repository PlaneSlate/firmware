#pragma once
#include "planeslate/ui.hpp"
#include <ArduinoJson.h>

namespace planeslate::ui {
struct DeviceSettingsReply { int status; std::string body; };
struct DeviceSettingsPort {
    std::function<DeviceSettingsReply()> status;
    std::function<DeviceSettingsReply(const std::string&,const std::string&)> action;
    std::function<bool()> firmware_notice={};
};

// Each editor owns a draft. The port applies only the keys edited in this menu.
class DeviceSettingsMenu {
public:
    bool active() const { return active_; }
    bool take_sleep() const { return action_path_=="sleep"; }
    void open(bool plus,const DeviceSettingsPort&);
    bool touch(const TouchAction&,const DeviceSettingsPort&);
    void render(Canvas&) const;
    bool tick(Millis,const DeviceSettingsPort&);
private:
    struct Row {
        std::string key,label,display;
        char type='>';
        std::string options;
        double min=0,max=0,step=1;
        int index=-1;
    };
    bool active_=false,plus_=false,german_=false,uppercase_=false,unmasked_=false;
    int symbols_=0;
    int category_=-1,page_=0,parent_page_=0,choice_page_=0,watch_index_=-1;
    std::string group_,input_,error_,error_key_,confirm_,action_path_,action_body_;
    std::optional<Row> editor_;
    static ArduinoJson::Allocator* allocator();
    JsonDocument saved_{allocator()},draft_{allocator()},watch_entry_{allocator()},
        networks_{allocator()},results_{allocator()},update_{allocator()},health_{allocator()};
    Millis next_poll_=0;
    std::string operation_;
    bool search_pending_=false;
    bool watch_dirty_=false,scan_pending_=false;
    std::string title() const;
    std::vector<Row> rows() const;
    std::string tr(const char* en,const char* de) const { return german_?de:en; }
    JsonVariantConst value(const std::string&,int index=-1) const;
    std::string display_value(const Row&) const;
    void refresh(const DeviceSettingsPort&);
    void navigate_back();
    void open_editor(const Row&);
    void stage(JsonVariantConst,const Row&,JsonDocument&);
    bool commit(JsonDocument&,const DeviceSettingsPort&,const std::string& key={});
    bool action(const DeviceSettingsPort&,const std::string&,const std::string&);
    void select(const Row&,int x,const DeviceSettingsPort&);
    void finish_input(const DeviceSettingsPort&);
    void scan(const DeviceSettingsPort&,bool start);
};
void render_offline_settings_entry(Canvas&,bool german);
bool offline_settings_hit(bool plus,int x,int y);
}
