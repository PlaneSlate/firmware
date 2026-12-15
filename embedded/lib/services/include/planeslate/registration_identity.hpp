#pragma once
#include <string>

namespace planeslate {
// The plus is significant: 15+01 and 1501 are different registrations.
inline bool military_registration(const std::string& value) {
    return value.size()==5&&value[2]=='+'&&
        value[0]>='0'&&value[0]<='9'&&value[1]>='0'&&value[1]<='9'&&
        value[3]>='0'&&value[3]<='9'&&value[4]>='0'&&value[4]<='9';
}
}
