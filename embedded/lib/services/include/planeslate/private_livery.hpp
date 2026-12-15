#pragma once
#include "planeslate/services.hpp"
#include <functional>
#include <utility>
namespace planeslate {
// Registration punctuation is significant; callers never supply a path.
inline std::string private_livery_filename(std::string type,std::string registration){
    auto normalize=[](std::string& value,unsigned limit,bool reg){
        if(value.empty()||value.size()>limit)return false;
        for(char& c:value){if(c>='a'&&c<='z')c=char(c-'a'+'A');
            if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||(reg&&(c=='-'||c=='+'))))return false;}
        return value.front()!='-'&&value.front()!='+';
    };
    return normalize(type,4,false)&&normalize(registration,32,true)?type+"_"+registration+".png":std::string{};
}
class PrivateLiveryImport {
public:
    PrivateLiveryImport(std::string root,std::function<bool(const std::string&)> known_type):root_(std::move(root)),known_type_(std::move(known_type)){}
    ~PrivateLiveryImport(){abort();}
    std::string command(const std::string&,Millis,bool mounted);
    void tick(Millis now,bool mounted){if(active()&&(!mounted||now-touched_>60000))abort();}
    bool active()const{return file_>=0;}
    bool changed(){return std::exchange(changed_,false);}
private:
    void abort();
    std::string root_,filename_,hash_;
    std::function<bool(const std::string&)> known_type_;
    int file_=-1;unsigned bytes_=0,received_=0,width_=0,height_=0;
    Millis touched_=0;bool replace_=false,changed_=false;
};
}
