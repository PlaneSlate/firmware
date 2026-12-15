#pragma once
#include <cmath>
#include <cstdint>
#include <limits>
#include <algorithm>
namespace planeslate {
inline bool valid_screen_rotation(double degrees){
    if(!std::isfinite(degrees)||degrees<0||degrees>=360)return false;
    const auto canonical=std::round(degrees*10)/10;
    if(canonical>=360)return false;
    // The existing JSON parser may use single-precision intermediates. Allow
    // its rounding error, then store an exact canonical tenth on ingestion.
    return std::abs(degrees-canonical)<=std::max(1e-9,std::abs(canonical)*std::numeric_limits<float>::epsilon());
}
inline double canonical_screen_rotation(double degrees){return std::round(degrees*10)/10;}
inline bool quarter_rotation(double degrees){return valid_screen_rotation(degrees)&&std::lround(degrees*10)%900==0;}
// Pixel-center geometry shared by raster rotation, capture and inverse touch.
struct ScreenRotation {
    std::int32_t cosine=65536,sine=0,centre=0;
    ScreenRotation(unsigned size,double degrees):centre(std::int32_t(size-1)*32768){
        switch(std::lround(degrees*10)){
        case 0:return;
        case 900:cosine=0;sine=65536;return;
        case 1800:cosine=-65536;sine=0;return;
        case 2700:cosine=0;sine=-65536;return;
        default:break;
        }
        const auto radians=degrees*3.14159265358979323846/180;
        cosine=std::lround(std::cos(radians)*65536);sine=std::lround(std::sin(radians)*65536);
    }
    void map(int x,int y,std::int32_t& sx,std::int32_t& sy,bool inverse=true)const{
        const auto dx=std::int64_t(x)*65536-centre,dy=std::int64_t(y)*65536-centre;
        const auto sn=inverse?sine:-sine;
        sx=centre+((cosine*dx+sn*dy)>>16);sy=centre+((-sn*dx+cosine*dy)>>16);
    }
};
}
