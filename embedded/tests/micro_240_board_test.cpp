#include "micro_240_board.hpp"
#include "planeslate/domain.hpp"
#include "planeslate/firmware_identity.hpp"
#include <cassert>
#include <cstdio>
#include <string>
using namespace planeslate::micro_240_board;
int main(){
    assert(planeslate::content_product_id("micro_240")=="micro_360");
    assert(std::string(PLANESLATE_FIRMWARE_PRODUCT)=="micro_240");
    assert(std::string(planeslate::compiled_firmware_hardware).find("spotpear-box-touch")!=std::string::npos);
    assert(backlight_duty(0)==1023 && backlight_duty(100)==0 && backlight_duty(200)==0);
    const int pins[]={display_clock,display_mosi,display_cs,display_dc,display_reset,backlight,
        touch_sda,touch_scl,touch_reset,touch_interrupt,sd_clock,sd_command,sd_data,sd_data3,amplifier_enable};
    for(unsigned i=0;i<sizeof(pins)/sizeof(*pins);++i)for(unsigned j=0;j<i;++j)assert(pins[i]!=pins[j]);
    unsigned count=0;
    for(unsigned y=0;y<native_size;++y)for(unsigned x=0;x<native_size;++x){
        std::uint8_t b[]={1,std::uint8_t(0x80|(x>>8)),std::uint8_t(x),std::uint8_t(y>>8),std::uint8_t(y),0};
        Point p{};assert(touch_point(b,p));
        assert(p.x==int(scanout_at(x))&&p.y==int(scanout_at(y)));
        assert(p.x>=0&&p.y>=0&&p.x<int(logical_size)&&p.y<int(logical_size));++count;
    }
    assert(scanout_at(0)==0 && scanout_at(239)==359);
    Point p{};
    for(unsigned fingers:{0u,2u,15u,255u}){
        std::uint8_t b[]={std::uint8_t(fingers),0,120,0,120,0};assert(!touch_point(b,p));
    }
    std::uint8_t bad_x[]={1,0,240,0,100,0};assert(!touch_point(bad_x,p));
    std::uint8_t bad_y[]={1,0,100,0,240,0};assert(!touch_point(bad_y,p));
    assert(native_size%rows_per_transfer==0);
    std::printf("%u touch positions, invalid reports, scaling, bus pins, dimming and firmware identity passed\n",count);
}
