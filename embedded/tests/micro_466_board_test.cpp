#include "micro_466_board.hpp"
#include "planeslate/services.hpp"
#include <cassert>
#include <cstdio>
using namespace planeslate::micro_466_board;
int main(){
#if defined(PLANESLATE_MICRO_466) && !defined(PLANESLATE_MICRO_466_WAVESHARE)
    assert(planeslate::Settings{}.screen_rotation==90);
#else
    assert(planeslate::Settings{}.screen_rotation==0);
#endif
    // Every native pixel stays on the compact canvas, with mirrored endpoints.
    for(unsigned raw=0;raw<native_size;++raw){
        assert(touch_at(raw,360)<360);
        if(raw)assert(touch_at(raw,360)<=touch_at(raw-1,360));
    }
    assert(touch_at(0,360)==359 && touch_at(465,360)==0);
    // Scanout and input agree to within one logical pixel after scaling.
    for(unsigned logical=0;logical<360;++logical){
        const unsigned physical=pixel_at(logical,360,native_size);
        const unsigned input=touch_at(native_size-1-physical,360);
        assert(input==logical);
    }
    // DMA windows and final band must all satisfy CO5300 even alignment.
    unsigned rows=0;
    for(unsigned y=0;y<native_size;y+=rows_per_transfer){
        const auto n=native_size-y<rows_per_transfer?native_size-y:rows_per_transfer;
        assert(y%2==0 && n%2==0 && column_offset+native_size<=473);
        rows+=n;
    }
    assert(rows==466);
    // The SD SPI bus is electrically separate from QSPI and shared I2C.
    const int pins[]={display_reset,display_enable,display_cs,display_clock,
        display_d0,display_d1,display_d2,display_d3,i2c_sda,i2c_scl,
        sd_cs,sd_clock,sd_mosi,sd_miso};
    for(unsigned i=0;i<sizeof(pins)/sizeof(*pins);++i)
        for(unsigned j=0;j<i;++j)if(pins[i]>=0&&pins[j]>=0)assert(pins[i]!=pins[j]);
#if defined(PLANESLATE_MICRO_466_WAVESHARE)
    static_assert(display_enable==-1 && display_reset==39 && display_cs==12 && display_clock==38);
    static_assert(display_d0==4 && display_d1==5 && display_d2==6 && display_d3==7);
    static_assert(i2c_sda==15 && i2c_scl==14 && touch_reset==40 && touch_interrupt==11);
    static_assert(sd_cs==41 && sd_clock==2 && sd_mosi==1 && sd_miso==3);
    for(const auto pin:pins)assert(pin!=touch_reset&&pin!=touch_interrupt);
    std::puts("Waveshare SKU 31261 pins, defaults, touch geometry, even windows and bus isolation passed");
#else
    static_assert(display_enable==16 && display_reset==17 && sd_cs==38);
    std::puts("LilyGO scanout, touch scaling, even windows and bus isolation passed");
#endif
}
