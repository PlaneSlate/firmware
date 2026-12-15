#include "esp_storage.hpp"
#include "esp_board.hpp"
#include "esp_micro_480_panel.hpp"
#include "esp_sd_read_cache.hpp"
#include <Arduino.h>
#include <sys/stat.h>
#include <cerrno>
#if defined(PLANESLATE_MICRO)
#include <Wire.h>
#if defined(PLANESLATE_MICRO_466)
#include <SD.h>
#include "micro_466_board.hpp"
#else
#include <SD_MMC.h>
#if defined(PLANESLATE_MICRO_240)
#include "micro_240_board.hpp"
#endif
#endif
#include <vfs_api.h>
#else
#include <esp_vfs_fat.h>
#include <driver/sdmmc_host.h>
#include <esp_heap_caps.h>
#include <sdmmc_cmd.h>
#include <sd_pwr_ctrl_by_on_chip_ldo.h>
#include <esp32-hal-ldo.h>
#endif

namespace planeslate::esp {
namespace {
bool mounted = false;
Millis retry_at = 0, probe_at = 0;
std::string status = "SD not checked";
bool directory(const char* path) {
    struct stat info{};
    if (stat(path, &info) == 0) return S_ISDIR(info.st_mode);
    return errno == ENOENT && mkdir(path, 0700) == 0;
}
#if defined(PLANESLATE_MICRO)
#if defined(PLANESLATE_MICRO_466)
// The display owns SPI2. Each 466-pixel board uses its own pin map on SPI3.
SPIClass sd_spi(HSPI);
bool mount_card() {
    using namespace micro_466_board;
    sd_spi.begin(sd_clock,sd_miso,sd_mosi,sd_cs);
    if(SD.begin(sd_cs,sd_spi,4000000,"/sdcard",5,false))return true;
    SD.end();sd_spi.end();return false;
}
bool probe_card() {
    std::uint8_t sector[512];
    return SD.cardType()!=CARD_NONE && SD.readRAW(sector,0);
}
void unmount_card() { SD.end();sd_spi.end(); }
#else
#if defined(PLANESLATE_MICRO_480)
using namespace micro_480_board;
// Deselect LCD control and hold SD DAT3 high before using the shared wires.
bool sd_mode_pin() { return expander_output(lcd_select|sd_data3,lcd_select|sd_data3); }
#elif defined(PLANESLATE_MICRO_240)
bool sd_mode_pin() {
    pinMode(micro_240_board::sd_data3,OUTPUT);
    digitalWrite(micro_240_board::sd_data3,HIGH);
    return true;
}
#else
bool sd_mode_pin() { return expander_output(0x08,0x08); }
#endif

// Own a normal Arduino SDMMC instance and expose its protected card handle.
// This retains the SDK's mounting, pin ownership and teardown behavior.
class CachedSdMmc final : public fs::SDMMCFS {
public:
    CachedSdMmc() : fs::SDMMCFS(fs::FSImplPtr(new VFSImpl())) {}
    sdmmc_card_t* card() const { return _card; }
};
CachedSdMmc micro_sd;
bool mount_card() {
    if (!sd_mode_pin()) { status = "SD control chip unavailable"; return false; }
    delay(10);
#if defined(PLANESLATE_MICRO_480)
    if (!micro_sd.setPins(shared_clock, shared_data, sd_data, -1, -1, -1)) return false;
#elif defined(PLANESLATE_MICRO_240)
    using namespace micro_240_board;
    if (!micro_sd.setPins(sd_clock,sd_command,sd_data,-1,-1,-1)) return false;
#else
    if (!micro_sd.setPins(14, 17, 16, -1, -1, -1)) return false;
#endif
    if (!micro_sd.begin("/sdcard", true, false, 10000, 5)) return false;
    start_sd_read_cache(micro_sd.card());
    return true;
}
// Probe the physical card, never a cached sector, to detect removal.
bool probe_card() { return micro_sd.card() && sdmmc_get_status(micro_sd.card()) == ESP_OK; }
void unmount_card() { stop_sd_read_cache(); micro_sd.end(); }
#endif
#else
sdmmc_card_t* card = nullptr;
sd_pwr_ctrl_handle_t power = nullptr;
#if defined(PLANESLATE_PLUS)
void* sd_dma_buffer = nullptr;
#endif
void unmount_card() {
    stop_sd_read_cache();
    if (card) { esp_vfs_fat_sdcard_unmount("/sdcard", card); card = nullptr; }
#if defined(PLANESLATE_PLUS)
    heap_caps_free(sd_dma_buffer); sd_dma_buffer=nullptr;
#endif
    if (power) { sd_pwr_ctrl_del_on_chip_ldo(power); power = nullptr; ldoSdmmcDriverDetached(4); }
}
bool mount_card() {
    // Use the Waveshare pins directly, not the generic evaluation board's GPIO45 power switch.
    sd_pwr_ctrl_ldo_config_t ldo{}; ldo.ldo_chan_id = 4;
    ldoSdmmcPrepareAcquire(4);
    if (sd_pwr_ctrl_new_on_chip_ldo(&ldo, &power) != ESP_OK) { ldoSdmmcDriverCreateFailed(4); return false; }
    ldoSdmmcDriverAttached(4);
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0; host.max_freq_khz = 20000; host.pwr_ctrl_handle = power;
#if defined(PLANESLATE_PLUS)
    // Keep FatFs's unaligned reads/writes independent of the contested internal
    // DMA heap. The slot 0 card owns the use of this buffer until unmount.
    sd_dma_buffer=heap_caps_aligned_alloc(CONFIG_CACHE_L2_CACHE_LINE_SIZE,8192,
                                          MALLOC_CAP_SPIRAM|MALLOC_CAP_DMA|MALLOC_CAP_8BIT);
    host.dma_aligned_buffer=sd_dma_buffer;
#endif
    // Slot 0 IOMUX: CLK43/CMD44/D0..D3=39..42. Slot 1 belongs to C6 Wi-Fi.
    // IDF's IOMUX validation requires zero pin fields, not GPIO_NUM_NC.
    sdmmc_slot_config_t slot{};
    slot.width = 4; slot.cd = SDMMC_SLOT_NO_CD; slot.wp = SDMMC_SLOT_NO_WP;
    esp_vfs_fat_sdmmc_mount_config_t config{};
    config.format_if_mount_failed = false; config.max_files = 5; config.allocation_unit_size = 16384;
    config.disk_status_check_enable = true;
    if (esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &config, &card) == ESP_OK) {
        start_sd_read_cache(card);
        return true;
    }
    unmount_card(); return false;
}
bool probe_card() { return card && sdmmc_get_status(card) == ESP_OK; }
#endif
}
void tick_storage(Millis now) {
    if (mounted && now >= probe_at) {
        probe_at = now + 5000;
        if (!probe_card()) { unmount_card(); mounted = false; status = "SD disconnected; reinsert card"; retry_at = now + 30000; }
    }
    if (mounted || now < retry_at) return;
    retry_at = now + 30000;
    status = "Cannot mount SD; insert a FAT32 card";
    if (!mount_card()) return;
    if (!directory("/sdcard/planeslate") || !directory("/sdcard/planeslate/daily") || !directory("/sdcard/planeslate/map-cache")) {
        status = "Cannot prepare daily storage on SD"; unmount_card(); return;
    }
    mounted = true; probe_at = now + 5000; status = "SD mounted";
    // Optional cache failure must never prevent using the aircraft library.
    directory("/sdcard/planeslate/weather-cache");
}
bool storage_ready() { return mounted; }
const std::string& storage_status() { return status; }
#if defined(PLANESLATE_PLUS)
bool format_plus_sd_for_recovery(){
    if(!mounted||!card)return false;
    // The target is fixed to the mounted external SD; never the NVS volume.
    const auto result=esp_vfs_fat_sdcard_format("/sdcard",card);
    status=result==ESP_OK?"SD formatted; restarting":"SD format failed";
    return result==ESP_OK;
}
#endif
} // namespace planeslate::esp
