#pragma once
#include <string>
namespace planeslate::ui {
// Every wheel carries the complete decimal sequence, including minute tens.
constexpr unsigned clock_flap_count(char from,char to){
    return from>='0'&&from<='9'&&to>='0'&&to<='9'?unsigned((to-from+10)%10):0;
}
inline unsigned clock_flap_longest(const std::string& from,const std::string& to){
    unsigned longest=1;
    for(unsigned i=0;i<from.size()&&i<to.size();++i){const auto count=clock_flap_count(from[i],to[i]);if(count>longest)longest=count;}
    return longest;
}
struct ClockFlapFrame {char previous,current;unsigned phase;bool moving;};
// Travel is hundredths of one physical flap, shared by all four wheels.
inline ClockFlapFrame clock_flap_frame(char from,char to,unsigned travel){
    const auto count=clock_flap_count(from,to);
    if(!count||travel>=count*100)return {to,to,100,false};
    const char previous=char('0'+(from-'0'+travel/100)%10);
    return {previous,char('0'+(previous-'0'+1)%10),travel%100,true};
}
}
