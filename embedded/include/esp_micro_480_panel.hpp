#pragma once

#if defined(PLANESLATE_MICRO_480)
#include <cstdint>

namespace planeslate::esp::micro_480_board {
inline constexpr unsigned native_size=480;
inline constexpr unsigned logical_size=360;
inline constexpr int shared_clock=2, shared_data=1, sd_data=42;
inline constexpr int backlight=6, i2c_sda=15, i2c_scl=7, touch_interrupt=16;
inline constexpr std::uint8_t lcd_reset=1u<<0, touch_reset=1u<<1, lcd_select=1u<<2, sd_data3=1u<<3;

// The housing turns the panel 46.5 degrees clockwise viewed from the front.
// Sample the logical frame counterclockwise and use the same mapping for touch.
// These fixed-point coefficients include the 360-to-480 scale.
inline constexpr int pixel_unit=1<<16;
inline constexpr int scaled_cos=33834, scaled_sin=35654;
struct FixedPoint { int x,y; };

constexpr FixedPoint panel_to_canvas(int x,int y){
    constexpr int centre=logical_size*pixel_unit/2;
    constexpr int last=native_size-1;
    const int dx=2*x-last,dy=2*y-last;
    return {centre+(scaled_cos*dx-scaled_sin*dy)/2,
            centre+(scaled_sin*dx+scaled_cos*dy)/2};
}

constexpr void orient_touch(int& x,int& y){
    if(x<0||y<0||x>=int(native_size)||y>=int(native_size)){
        x=y=-1;
        return;
    }
    const auto point=panel_to_canvas(x,y);
    constexpr int edge=logical_size*pixel_unit-1;
    const auto pixel=[](int value){return (value<0?0:value>edge?edge:value)/pixel_unit;};
    x=pixel(point.x);
    y=pixel(point.y);
}

const char* initialize_panel();
bool flush_frame(const std::uint16_t* pixels);
}
#endif
