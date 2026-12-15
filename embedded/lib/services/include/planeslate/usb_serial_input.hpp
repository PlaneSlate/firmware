#pragma once
#include "planeslate/domain.hpp"
#include <string>
namespace planeslate {
// Only the USB receive task owns this bounded framing state. Callbacks must
// hand off requests, never access settings or SD files from the receive task.
class UsbSerialInput {
public:
    template<class Frame,class Console>
    void feed(char value,Millis now,Frame frame,Console console){
        expire(now);
        if(receiving_){
            touched_=now;
            if(value=='\n'){
                if(!overflow_&&line_.compare(0,5,"@PS1 ")==0)frame(line_.substr(5));
                reset();
            }else if(line_.size()<10005)line_+=value;
            else overflow_=true;
        }else if(value=='@'){receiving_=true;touched_=now;line_="@";}
        else if(value=='n'||value=='s')console(value);
    }
    void expire(Millis now){if(receiving_&&now-touched_>5000)reset();}
    std::size_t buffered()const{return line_.size();}
private:
    void reset(){receiving_=overflow_=false;line_.clear();}
    std::string line_;
    Millis touched_=0;
    bool receiving_=false,overflow_=false;
};
}
