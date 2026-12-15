#pragma once
#include <cstdint>
namespace planeslate::micro_240_board {
inline constexpr unsigned native_size=240, logical_size=360, rows_per_transfer=12;
inline constexpr int display_clock=4, display_mosi=2, display_cs=5;
inline constexpr int display_dc=47, display_reset=38, backlight=42;
inline constexpr int touch_sda=11, touch_scl=7, touch_reset=6, touch_interrupt=12;
inline constexpr int sd_clock=17, sd_command=18, sd_data=21, sd_data3=13;
inline constexpr int amplifier_enable=46;
constexpr unsigned scale(unsigned pixel,unsigned from,unsigned to){return ((2*pixel+1)*to)/(2*from);}
constexpr unsigned scanout_at(unsigned pixel){return scale(pixel,native_size,logical_size);}
constexpr unsigned touch_at(unsigned pixel){return scale(pixel,native_size,logical_size);}
constexpr unsigned backlight_duty(unsigned percent){return 1023-(percent>100?100:percent)*1023/100;}
struct Point {int x,y;};
// Parse the CST816 register block starting at 0x02. The panel's hardware MX
// setting follows the board reference; no extra touch mirroring is applied.
constexpr bool touch_point(const std::uint8_t* b,Point& p){
    if((b[0]&15)!=1)return false;
    const unsigned x=((b[1]&15)<<8)|b[2], y=((b[3]&15)<<8)|b[4];
    if(x>=native_size||y>=native_size)return false;
    p={int(touch_at(x)),int(touch_at(y))};return true;
}
}
