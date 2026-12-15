#include "planeslate/ui.hpp"
namespace planeslate::ui {
const char* clock_weekday_name(int weekday,bool german){
    // Keep the bounds check value-based and independent of the language branch.
    // ESP GCC miscompiled the former array[std::clamp(value, 0, 6)] expression
    // with uninitialized temporary bounds in its English branch.
    if(weekday<0||weekday>6)return "--";
    static constexpr const char* en[]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
    static constexpr const char* de[]={"Sonntag","Montag","Dienstag","Mittwoch","Donnerstag","Freitag","Samstag"};
    if(german)return de[static_cast<unsigned>(weekday)];
    return en[static_cast<unsigned>(weekday)];
}
bool page_dots_hit(unsigned size,int x,int y){
    if(size!=360&&size!=800)return false;
    const int dx=2*x+1-int(size),dy=2*y+1-int(size);
    if(dx*dx+dy*dy>int(size*size))return false;
    return x>=int(size/2)-(size==800?90:48)&&x<=int(size/2)+(size==800?90:48)&&
           y>=(size==800?720:322)&&y<=(size==800?785:359);
}
}
