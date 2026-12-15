#pragma once

#if defined(PLANESLATE_MICRO_466_WAVESHARE)
#include "micro_466_waveshare_board.hpp"
#else

// LilyGO T-Display-S3 AMOLED 1.75 H741-01 / H0175Y003AM.
// Pin reference: Xinyuan-LilyGO/T-Display-S3-AMOLED-1.43-1.75,
// components/private_library/pin_config.h (not the 1.43-inch panel).
namespace planeslate::micro_466_board {
inline constexpr unsigned native_size=466, column_offset=6, rows_per_transfer=12;
inline constexpr int display_reset=17, display_enable=16;
inline constexpr int display_cs=10, display_clock=12;
inline constexpr int display_d0=11, display_d1=13, display_d2=14, display_d3=15;
inline constexpr int i2c_sda=7, i2c_scl=6, touch_interrupt=9;
inline constexpr int sd_cs=38, sd_mosi=39, sd_miso=40, sd_clock=41;
inline constexpr int battery_adc=4;
constexpr unsigned pixel_at(unsigned pixel,unsigned from,unsigned to){
    return ((2*pixel+1)*to)/(2*from);
}
constexpr unsigned touch_at(unsigned raw,unsigned logical_size){
    return pixel_at(native_size-1-raw,native_size,logical_size);
}
static_assert(native_size%2==0 && column_offset%2==0 && rows_per_transfer%2==0);
}
#endif
