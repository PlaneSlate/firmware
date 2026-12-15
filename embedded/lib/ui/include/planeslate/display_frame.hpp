#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include "planeslate/rotation_raster.hpp"

namespace planeslate::ui {
// Browser requests advertise unweighted codings. Leave other clients on raw PSF1.
inline bool display_accepts_deflate(std::string_view encodings){
    while(!encodings.empty()){
        const auto comma=encodings.find(',');
        const auto token=encodings.substr(0,comma);
        const auto first=token.find_first_not_of(" \t");
        if(first!=std::string_view::npos&&token.substr(first,token.find_last_not_of(" \t")-first+1)=="deflate")return true;
        if(comma==std::string_view::npos)break;
        encodings.remove_prefix(comma+1);
    }
    return false;
}
// PSF1: 16-byte header, then tightly packed RGB565 little-endian pixels.
inline std::size_t display_frame_bytes(unsigned width,unsigned height=0) {
    if(!height)height=width;
    return ((width==360||width==466||width==800)&&height==width)||(width==1280&&height==720) ? 16+std::size_t(width)*height*2 : 0;
}
inline bool encode_display_frame(std::uint8_t* out,std::size_t capacity,
                                 const std::uint16_t* pixels,unsigned width,
                                 std::uint32_t sequence,std::uint32_t captured_at,double rotation=0,unsigned height=0) {
    if(!height)height=width;
    const auto size=display_frame_bytes(width,height);
    if(!out||!pixels||!size||capacity<size||!valid_screen_rotation(rotation))return false;
    if(width!=height&&rotation!=0&&rotation!=180)return false;
    out[0]='P';out[1]='S';out[2]='F';out[3]='1';
    for(unsigned i=0;i<2;++i){out[4+i]=width>>(8*i);out[6+i]=height>>(8*i);}
    for(unsigned i=0;i<4;++i){out[8+i]=sequence>>(8*i);out[12+i]=captured_at>>(8*i);}
    const ScreenRotation transform(width,rotation);
    const bool arbitrary=!quarter_rotation(rotation);
    for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
        unsigned sx=x,sy=y;
        if(rotation==90){sx=width-1-y;sy=x;}
        else if(rotation==180){sx=width-1-x;sy=height-1-y;}
        else if(rotation==270){sx=y;sy=width-1-x;}
        const auto i=std::size_t(y)*width+x;
        auto pixel=pixels[std::size_t(sy)*width+sx];
        if(arbitrary){std::int32_t xx,yy;transform.map(x,y,xx,yy,false);pixel=rotation_sample(pixels,width,xx,yy,pixels[0]);}
        out[16+2*i]=pixel&255;out[17+2*i]=pixel>>8;
    }
    return true;
}
}
