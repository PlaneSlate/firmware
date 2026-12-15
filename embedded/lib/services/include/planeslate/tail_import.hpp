#pragma once
#include "planeslate/services.hpp"
#include <cstdio>
#include <picosha2.h>
namespace planeslate {
// Fixed external SD tail directory; request fields never choose a filesystem path.
class TailImport {
public:
 explicit TailImport(std::string root):root_(std::move(root)){}
 ~TailImport(){abort();}
 std::string command(const std::string&,Millis,bool mounted);
 void tick(Millis now,bool mounted){if(file_>=0&&(!mounted||now-touched_>60000))abort();}
 bool active()const{return file_>=0;}
 bool changed(){const bool value=changed_;changed_=false;return value;}
private:
 void abort();
 std::string root_,airline_,hash_;
 int file_=-1;unsigned bytes_=0,received_=0,width_=0,height_=0;
 Millis touched_=0;bool changed_=false;
};
}
