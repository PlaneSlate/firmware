#pragma once
#include <ArduinoJson.h>
#include <string>
namespace planeslate {
inline bool authorized_plus_sd_format(const std::string& wire){
    if(wire.size()>512)return false;
    JsonDocument doc;
    return !deserializeJson(doc,wire)&&doc.is<JsonObject>()&&doc.size()==4&&
        doc["id"].is<unsigned>()&&doc["op"]=="format-sd"&&
        doc["product"]=="plus_1280"&&doc["confirm"]=="ERASE_PLUS_SD_CONTENTS";
}
}
