#pragma once
#include "planeslate/screen_rotation.hpp"
#include <algorithm>
namespace planeslate::ui {
// RGB565 interpolation with fixed-point coordinates; no floating-point work in
// the pixel loop. Missing source pixels blend with the selected background.
inline std::uint16_t rotation_sample(const std::uint16_t* source,unsigned size,std::int32_t fx,std::int32_t fy,std::uint16_t background){
    const int x=fx>>16,y=fy>>16;
    const unsigned ax=(std::uint32_t(fx)&65535)>>8,ay=(std::uint32_t(fy)&65535)>>8;
    auto pixel=[&](int xx,int yy){return xx>=0&&yy>=0&&xx<int(size)&&yy<int(size)?source[std::size_t(yy)*size+xx]:background;};
    const unsigned p[]={pixel(x,y),pixel(x+1,y),pixel(x,y+1),pixel(x+1,y+1)};
    const unsigned weight[]={(256-ax)*(256-ay),ax*(256-ay),(256-ax)*ay,ax*ay};
    unsigned red=0,green=0,blue=0;
    for(unsigned i=0;i<4;++i){red+=((p[i]>>11)&31)*weight[i];green+=((p[i]>>5)&63)*weight[i];blue+=(p[i]&31)*weight[i];}
    return (((red+32768)>>16)<<11)|(((green+32768)>>16)<<5)|((blue+32768)>>16);
}
inline void rotate_raster(const std::uint16_t* source,std::uint16_t* target,unsigned size,double degrees,std::uint16_t background){
    const ScreenRotation transform(size,degrees);
    for(unsigned y=0;y<size;++y){
        std::int32_t sx,sy;transform.map(0,y,sx,sy);
        for(unsigned x=0;x<size;++x,sx+=transform.cosine,sy-=transform.sine)
            target[std::size_t(y)*size+x]=rotation_sample(source,size,sx,sy,background);
    }
}
}
