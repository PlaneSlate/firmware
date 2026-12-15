#include "planeslate/services.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
namespace planeslate {
namespace {
constexpr std::size_t limit=384*1024;
bool airport_code(const std::string& code,unsigned min=3,unsigned max=4){return code.size()>=min&&code.size()<=max&&code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos;}
using Flights=std::map<std::string,DailyFlight,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,DailyFlight>>>;
// Flight records use the same dated, atomic SD buckets as aircraft identities.
bool read_flights(AtomicStore& store,const std::string& key,const std::string& day,Flights& rows,std::string& error){
    auto fail=[&](const char* reason){error="Daily routes cannot be read: "+key+" ("+reason+")";return false;};
    const auto blob=store.load(key,limit);if(blob.status==ReadStatus::missing)return true;
    detail::BudgetAllocator budget(2*1024*1024,true);JsonDocument doc(&budget);
    if(blob.status!=ReadStatus::ok)return fail("record read or checksum");
    if(!detail::parse(doc,blob.data))return fail("JSON or memory budget");
    if(doc["schema"]!=1)return fail("schema");
    if(doc["day"]!=day)return fail("date");
    if(!doc["flights"].is<JsonArrayConst>()||doc["flights"].size()>4096)return fail("flight list");
    for(auto item:doc["flights"].as<JsonArrayConst>()){
        if(!item.is<JsonArrayConst>()||(item.size()!=6&&item.size()!=8))return fail("row shape");
        for(unsigned i=0;i<6;++i)if(!item[i].is<const char*>())return fail("row field type");
        DailyFlight f{item[0].as<std::string>(),item[1].as<std::string>(),item[2].as<std::string>(),item[3].as<std::string>(),item[4].as<std::string>(),item[5].as<std::string>()};
        if(item.size()==8&&item[6].is<double>()&&item[7].is<double>()&&valid_position({item[6].as<double>(),item[7].as<double>()}))f.destination_position=Position{item[6].as<double>(),item[7].as<double>()};
        if(!valid_icao24(f.icao24)||f.icao24.substr(0,3)!=key.substr(6))return fail("aircraft identity");
        if(f.callsign.size()>8)return fail("callsign");
        if((!f.origin.empty()&&!airport_code(f.origin))||!airport_code(f.destination)||(!f.destination_iata.empty()&&!airport_code(f.destination_iata,3,3)))return fail("airport code");
        if(f.destination_name.size()>160)return fail("airport name");
        const auto identity=f.icao24+"|"+f.callsign+"|"+f.origin+"|"+f.destination;
        if(!rows.emplace(identity,std::move(f)).second)return fail("duplicate identity");
    }
    return true;
}
}
bool TodayStore::observe_routes(const std::vector<DailyFlight>& flights){
    if(day_.empty()){error_="Daily routes need a local date";return false;}
    std::map<std::string,std::vector<DailyFlight>,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,std::vector<DailyFlight>>>> groups;
    for(auto f:flights){
        if(!valid_icao24(f.icao24)||!airport_code(f.destination)||(!f.origin.empty()&&!airport_code(f.origin))||f.destination_name.size()>160)continue;
        for(char& c:f.icao24)if(c>='A'&&c<='F')c+=32;
        f.callsign=normalize_flight_number(f.callsign);
        if(f.callsign.size()>8)continue;
        if(!f.destination_iata.empty()&&!airport_code(f.destination_iata,3,3))f.destination_iata.clear();
        groups["route-"+f.icao24.substr(0,3)].push_back(std::move(f));
    }
    for(auto& group:groups){
        Flights rows;if(!read_flights(store_,group.first,day_,rows,error_))return false;
        bool changed=false;
        for(auto& f:group.second){const auto key=f.icao24+"|"+f.callsign+"|"+f.origin+"|"+f.destination;auto found=rows.find(key);
            if(found==rows.end()){rows.emplace(key,std::move(f));changed=true;}
            else if((found->second.destination_iata.empty()&&!f.destination_iata.empty())||(found->second.destination_name.empty()&&!f.destination_name.empty())||(!found->second.destination_position&&f.destination_position)){found->second=std::move(f);changed=true;}
        }
        if(!changed)continue;if(rows.size()>4096){error_="Daily route bucket full";return false;}
        detail::BudgetAllocator budget(2*1024*1024,true);JsonDocument doc(&budget);doc["schema"]=1;doc["day"]=day_;auto list=doc["flights"].to<JsonArray>();
        for(const auto& row:rows){const auto& f=row.second;auto item=list.add<JsonArray>();for(const auto* field:{&f.icao24,&f.callsign,&f.origin,&f.destination,&f.destination_iata,&f.destination_name})item.add(*field);if(f.destination_position){item.add(f.destination_position->latitude);item.add(f.destination_position->longitude);}}
        std::string raw;serializeJson(doc,raw);if(raw.size()>limit||!store_.save(group.first,raw,limit)){error_="Cannot save daily routes";return false;}
    }
    return true;
}
bool TodayStore::destination_summary(TodaySummary& out,const std::string& excluded){
    std::vector<std::string> names;if(!keys(names))return false;
    std::map<std::string,TodayRank,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,TodayRank>>> destinations;
    for(const auto& key:names){if(key.compare(0,6,"route-")!=0)continue;Flights rows;
        if(!read_flights(store_,key,day_,rows,error_))return false;
        for(const auto& row:rows){const auto& f=row.second;const auto omitted="|"+excluded+"|";
            if(!excluded.empty()&&(omitted.find("|"+f.destination+"|")!=std::string::npos||(!f.destination_iata.empty()&&omitted.find("|"+f.destination_iata+"|")!=std::string::npos)))continue;
            const auto code=f.destination_iata.empty()?f.destination:f.destination_iata;auto& rank=destinations[f.destination];rank.identity=f.destination;rank.position=f.destination_position;rank.code=code;if(!f.destination_name.empty())rank.name=f.destination_name;++rank.count;
        }
    }
    out.destinations.reserve(destinations.size());
    for(auto& row:destinations)out.destinations.push_back(std::move(row.second));
    std::sort(out.destinations.begin(),out.destinations.end(),[](const TodayRank& a,const TodayRank& b){return a.count!=b.count?a.count>b.count:a.code<b.code;});
    return true;
}
}
