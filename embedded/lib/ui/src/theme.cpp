#include "planeslate/ui.hpp"
namespace planeslate::ui {
std::uint16_t Canvas::color(std::uint16_t ink) const{
    if(!light)return ink;
    switch(ink){
        case rgb(8,24,27):return rgb(245,247,242);
        case rgb(232,241,232):return rgb(19,47,48);
        case rgb(139,166,163):return rgb(85,108,105);
        case rgb(202,244,105):return rgb(67,105,10);
        case rgb(38,66,69):return rgb(204,216,208);
        case rgb(249,245,226):return rgb(19,47,48);
        case rgb(181,245,32):return rgb(67,105,10);
        case rgb(0,24,26):return rgb(245,247,242);
        case rgb(39,43,43):return rgb(230,235,226);
        case rgb(30,34,34):return rgb(221,228,217);
        case rgb(18,22,22):return rgb(136,157,146);
        case rgb(7,12,12):return rgb(148,164,151);
        case rgb(43,78,87):return rgb(190,207,197);
        case rgb(15,37,41):return rgb(234,241,231);
        case rgb(10,29,33):return rgb(234,241,231);
        case rgb(15,49,50):return rgb(230,239,228);
        case rgb(12,20,32):return rgb(234,241,231);
        case rgb(16,40,43):return rgb(239,243,236);
        case rgb(157,216,255):return rgb(39,102,139);
        case rgb(137,174,188):return rgb(71,109,122);
        case rgb(120,190,220):return rgb(42,111,143);
        case rgb(156,222,235):return rgb(39,102,115);
        case rgb(164,228,239):return rgb(39,102,115);
        case rgb(166,199,208):return rgb(85,108,105);
        case rgb(154,189,199):return rgb(85,108,105);
        case rgb(179,202,203):return rgb(85,108,105);
        case rgb(51,89,104):return rgb(190,207,197);
        case rgb(48,86,102):return rgb(190,207,197);
        case rgb(60,94,108):return rgb(190,207,197);
        case rgb(167,235,145):return rgb(67,105,10);
        case rgb(24,58,72):return rgb(213,226,217);
        case rgb(9,38,48):return rgb(227,236,226);
        case rgb(6,30,40):return rgb(190,207,197);
        case rgb(168,183,190):return rgb(85,108,105);
        case rgb(246,207,76):return rgb(164,110,7);
        case rgb(135,203,72):return rgb(67,105,10);
        case rgb(255,106,88):return rgb(181,51,36);
        case rgb(255,138,0):return rgb(176,83,0);
        case rgb(255,201,112):return rgb(131,71,12);
        default:return ink;
    }
}
}
