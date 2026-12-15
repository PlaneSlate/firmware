#pragma once

// Waveshare ESP32-S3-Touch-AMOLED-1.75, SKU 31261 (not LilyGO or 1.75C).
// Verified against waveshareteam/ESP32-S3-Touch-AMOLED-1.75:
// examples/arduino/libraries/Mylibrary/pin_config.h and 06_LVGL_Widgets.
namespace planeslate::micro_466_board {
inline constexpr unsigned native_size=466, column_offset=6, rows_per_transfer=12;
inline constexpr int display_reset=39, display_enable=-1;
inline constexpr int display_cs=12, display_clock=38;
inline constexpr int display_d0=4, display_d1=5, display_d2=6, display_d3=7;
inline constexpr int i2c_sda=15, i2c_scl=14, touch_interrupt=11, touch_reset=40;
inline constexpr int sd_cs=41, sd_mosi=1, sd_miso=3, sd_clock=2;
constexpr unsigned pixel_at(unsigned pixel,unsigned from,unsigned to){
    return ((2*pixel+1)*to)/(2*from);
}
constexpr unsigned touch_at(unsigned raw,unsigned logical_size){
    // Vendor LVGL example mirrors both CST9217 axes for display rotation 0.
    return pixel_at(native_size-1-raw,native_size,logical_size);
}
static_assert(native_size%2==0 && column_offset%2==0 && rows_per_transfer%2==0);
}
