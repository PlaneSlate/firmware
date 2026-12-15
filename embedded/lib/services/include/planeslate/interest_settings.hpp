#pragma once
#include "planeslate/aircraft_interest.hpp"
#include "planeslate/special_categories.hpp"
#include <ArduinoJson.h>
namespace planeslate {
inline void write_look_preferences(JsonObject doc,const InterestConfig& c){
    doc["custom_interests"]=c.custom_interests;
    doc["legacy_selection"]=c.legacy_selection;
    auto weights=doc["interest_weights"].to<JsonArray>();for(auto n:c.weights)weights.add(n);
    auto watch=doc["watchlist"].to<JsonArray>();for(const auto& e:c.watchlist){auto row=watch.add<JsonObject>();row["kind"]=e.kind;row["key"]=e.key;row["label"]=e.label;}
    doc["special_enabled"]=c.special_enabled;doc["special_category_mode"]=c.special_all?"all":"custom";
    auto special=doc["special_categories"].to<JsonArray>();for(const auto& category:c.special_categories)special.add(category);
    doc["show_special_highlights"]=c.special_highlights;
    doc["special_aircraft_priority"]=c.special_priority==SpecialPriority::off?"off":c.special_priority==SpecialPriority::low?"low":c.special_priority==SpecialPriority::high?"high":"medium";
    doc["look_outside_mode"]=c.look_mode==LookMode::all?"all":"custom";
    auto add=[&](const char* key,const std::vector<std::string>& values){auto array=doc[key].to<JsonArray>();for(const auto& value:values)array.add(value);};
    add("look_outside_categories",c.look_categories);add("look_outside_types",c.look_types);
    add("look_outside_airlines",c.look_airlines);add("look_outside_families",c.look_families);
}
inline bool read_look_preferences(JsonVariantConst doc,InterestConfig& c){
    if(!doc["interest_weights"].isUnbound()){
        c.legacy_selection=false;
        if(!doc["interest_weights"].is<JsonArrayConst>()||doc["interest_weights"].size()!=8)return false;
        for(unsigned i=0;i<8;++i){if(!doc["interest_weights"][i].is<unsigned>())return false;c.weights[i]=doc["interest_weights"][i].as<unsigned>();}
    }
    if(!doc["custom_interests"].isUnbound()){
        if(!doc["custom_interests"].is<bool>())return false;
        c.custom_interests=doc["custom_interests"].as<bool>();
    }else if(!doc["interest_weights"].isUnbound())c.custom_interests=c.weights!=default_interest_weights;
    if(!doc["legacy_selection"].isUnbound()){if(!doc["legacy_selection"].is<bool>())return false;c.legacy_selection=doc["legacy_selection"].as<bool>();}
    if(!doc["watchlist"].isUnbound()){
        if(!doc["watchlist"].is<JsonArrayConst>()||doc["watchlist"].size()>64)return false;c.watchlist.clear();
        for(const auto row:doc["watchlist"].as<JsonArrayConst>()){
            if(!row.is<JsonObjectConst>()||row.size()!=3||!row["kind"].is<const char*>()||!row["key"].is<const char*>()||!row["label"].is<const char*>())return false;
            c.watchlist.push_back({row["kind"].as<std::string>(),row["key"].as<std::string>(),row["label"].as<std::string>()});
        }
    }
    if(!doc["special_enabled"].isUnbound()){if(!doc["special_enabled"].is<bool>())return false;c.special_enabled=doc["special_enabled"].as<bool>();}
    if(!doc["special_category_mode"].isUnbound()){
        if(doc["special_category_mode"]=="all")c.special_all=true;else if(doc["special_category_mode"]=="custom")c.special_all=false;else return false;
    }
    if(!doc["special_categories"].isUnbound()){
        if(!doc["special_categories"].is<JsonArrayConst>()||doc["special_categories"].size()>planeslate::special_categories.size())return false;c.special_categories.clear();
        for(const auto category:doc["special_categories"].as<JsonArrayConst>()){if(!category.is<const char*>())return false;c.special_categories.push_back(category.as<std::string>());}
    }
    if(!doc["show_special_highlights"].isUnbound()){
        if(!doc["show_special_highlights"].is<bool>())return false;
        c.special_highlights=doc["show_special_highlights"].as<bool>();
    }
    if(!doc["special_aircraft_priority"].isUnbound()){
        if(!doc["special_aircraft_priority"].is<const char*>())return false;
        const auto value=doc["special_aircraft_priority"].as<std::string>();
        if(value=="off")c.special_priority=SpecialPriority::off;else if(value=="low")c.special_priority=SpecialPriority::low;
        else if(value=="medium")c.special_priority=SpecialPriority::medium;else if(value=="high")c.special_priority=SpecialPriority::high;else return false;
    }
    if(!doc["look_outside_mode"].isUnbound()){
        if(!doc["look_outside_mode"].is<const char*>())return false;
        const auto mode=doc["look_outside_mode"].as<std::string>();
        if(mode=="all")c.look_mode=LookMode::all;else if(mode=="custom"||mode=="any"||mode=="type_airline")c.look_mode=LookMode::custom_selection;else return false;
    }
    auto read=[&](const char* key,std::vector<std::string>& out,unsigned limit){
        const auto value=doc[key];if(value.isUnbound())return true;
        if(!value.is<JsonArrayConst>()||value.size()>limit)return false;
        out.clear();for(const auto item:value.as<JsonArrayConst>()){if(!item.is<const char*>())return false;out.push_back(item.as<std::string>());}
        return true;
    };
    if(!read("look_outside_categories",c.look_categories,5)||!read("look_outside_types",c.look_types,64)||
        !read("look_outside_airlines",c.look_airlines,64)||!read("look_outside_families",c.look_families,16))return false;
    // Compatible exact legacy favorites become watchlist entries; larger/combined legacy
    // preferences remain intact for the existing matcher rather than being discarded.
    if(doc["watchlist"].isUnbound()&&c.watchlist.empty()&&c.look_families.empty()&&c.look_categories.empty()&&(c.look_types.empty()!=c.look_airlines.empty())&&c.look_types.size()+c.look_airlines.size()<=64){
        for(const auto& type:c.look_types)c.watchlist.push_back({"aircraft",type,type});
        for(const auto& airline:c.look_airlines)c.watchlist.push_back({"airline",airline,airline});
    }
    return valid_look_preferences(c);
}
}
