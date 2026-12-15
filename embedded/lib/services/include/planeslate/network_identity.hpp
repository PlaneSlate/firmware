#pragma once
#include "planeslate/services.hpp"

namespace planeslate {
// DNS label only: input may be a friendly name or an existing .local name.
inline bool normalize_device_name(std::string input, std::string& result) {
    if (input.size() > 160) return false;
    const std::pair<const char*, const char*> substitutions[] = {
        {"ä","ae"},{"Ä","ae"},{"ö","oe"},{"Ö","oe"},{"ü","ue"},{"Ü","ue"},{"ß","ss"},
        {"é","e"},{"É","e"},{"è","e"},{"ê","e"},{"á","a"},{"à","a"},{"â","a"},
        {"ó","o"},{"ô","o"},{"í","i"},{"ï","i"},{"ú","u"},{"ñ","n"},{"ç","c"}};
    for (auto entry : substitutions) {
        std::size_t pos=0;
        while ((pos=input.find(entry.first,pos))!=std::string::npos) {
            input.replace(pos,std::char_traits<char>::length(entry.first),entry.second);
            pos+=std::char_traits<char>::length(entry.second);
        }
    }
    auto first=input.find_first_not_of(" \t\r\n");
    input=first==std::string::npos?"":input.substr(first,input.find_last_not_of(" \t\r\n")-first+1);
    for (char& c:input) if(c>='A'&&c<='Z') c+=32;
    if(input.size()>=6&&input.substr(input.size()-6)==".local")input.resize(input.size()-6);
    if(input.compare(0,11,"planeslate-")==0)input.erase(0,11);
    result.clear(); bool separator=false;
    for(unsigned char c:input) {
        if((c>='a'&&c<='z')||(c>='0'&&c<='9')) {
            if(separator&&!result.empty())result+='-';
            result+=static_cast<char>(c);separator=false;
        } else separator=true;
    }
    return !result.empty()&&result.size()<=36;
}
inline std::string product_hostname(Product product) {
    return std::string(product.id)=="plus_1280"?"planeslate-plus":product.layout==Layout::large?"planeslate-mini":"planeslate-micro";
}
inline std::string requested_hostname(Product product,const Settings& settings) {
    return settings.device_name.empty()?product_hostname(product):"planeslate-"+settings.device_name;
}
inline std::string resolved_hostname(Product product,const Settings& settings,const std::string& hardware_id) {
    return requested_hostname(product,settings)+(settings.mdns_conflict?"-"+hardware_id:"");
}
inline std::string nfc_hostname(Product product,const std::string& hardware_id) {
    return product_hostname(product)+"-"+hardware_id;
}
} // namespace planeslate
