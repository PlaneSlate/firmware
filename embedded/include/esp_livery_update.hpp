#pragma once
#include "planeslate/setup.hpp"
#include "planeslate/transfer_profile.hpp"
namespace planeslate::esp {
SetupResponse content_update_action(const std::string&);
SetupResponse private_livery_upload_action(const std::string&);
SetupResponse livery_update_action(const std::string&);
SetupResponse catalog_update_action(const std::string&);
bool tick_livery_update(bool mounted);
bool livery_update_busy();
bool livery_update_progress(TransferProgress&);
SetupResponse update_all_action(const std::string&);
SetupResponse coordinated_firmware_action(const std::string&);
void tick_update_plan(bool mounted,bool online,bool awake,bool catalog,bool assets);
}
