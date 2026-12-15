#pragma once
#include "planeslate/domain.hpp"
#include <string>
#include "planeslate/transfer_profile.hpp"
#include "planeslate/setup.hpp"
namespace planeslate::esp {
// Reception runs independently of UI rendering; setup requests return to UI.
bool start_usb_input();
bool take_usb_setup(std::string&);
unsigned take_usb_console();
bool submit_usb_sd(const std::string& command);
SetupResponse local_content_upload(const std::string& command);
SetupResponse local_livery_upload(const std::string& command);
bool tick_usb_sd(Millis now,bool mounted);
// Called only by the SD owner; new USB work wakes its ordinary idle wait.
void wait_usb_sd(Millis timeout);
bool usb_sd_active();
bool usb_sd_progress(TransferProgress&,Millis now);
// Consume only from the sole SD worker after tick_usb_sd.
bool usb_sd_changed();
bool usb_private_livery_changed();
bool usb_tail_changed();
}
