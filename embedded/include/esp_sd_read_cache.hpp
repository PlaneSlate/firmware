#pragma once
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO)
#include <sdmmc_cmd.h>
namespace planeslate::esp {
void start_sd_read_cache(sdmmc_card_t*);
void stop_sd_read_cache();
void log_sd_read_cache();
}
#endif
