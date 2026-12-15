#pragma once
#include "planeslate/setup.hpp"
#include "planeslate/transfer_profile.hpp"
namespace planeslate::esp {
SetupResponse firmware_update_action(const std::string&);
bool firmware_update_busy();
bool firmware_update_progress(TransferProgress&);
void tick_firmware_update();
void schedule_firmware_check(bool online);
struct FirmwareNotice {
    unsigned sequence=0;
    std::string version,notes;
};
FirmwareNotice firmware_notice(bool german,bool include_dismissed=false);
void firmware_boot_health(bool healthy);
void tick_firmware_health();
}
