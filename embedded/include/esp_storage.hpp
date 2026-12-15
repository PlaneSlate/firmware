#pragma once
#include "planeslate/domain.hpp"
namespace planeslate::esp {
// Single owner: the data worker. Never formats, and never mounts from the UI task.
void tick_storage(Millis);
bool storage_ready();
const std::string& storage_status();
#if defined(PLANESLATE_PLUS)
// Explicit physical-USB recovery only; caller must restart after this operation.
bool format_plus_sd_for_recovery();
#endif
} // namespace planeslate::esp
