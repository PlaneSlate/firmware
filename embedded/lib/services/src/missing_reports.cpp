#include "planeslate/registration_identity.hpp"
#include "planeslate/missing_reports.hpp"
#include "planeslate/json_helpers.hpp"
namespace planeslate {
namespace {
bool retire_oldest(JsonDocument& state){
    std::string oldest;std::int64_t until=INT64_MAX;
    for(JsonPair entry:state.as<JsonObject>())if(entry.value().as<std::int64_t>()<until){oldest=entry.key().c_str();until=entry.value().as<std::int64_t>();}
    if(oldest.empty())return false;state.remove(oldest);return true;
}
bool code(const std::string& s, unsigned low, unsigned high, bool digits) {
    if(s.size()<low || s.size()>high)return false;
    for(char c:s)if(!(c>='A'&&c<='Z') && !(digits&&c>='0'&&c<='9'))return false;
    return true;
}
std::string normalize_registration(const std::string& raw) {
    const auto first=raw.find_first_not_of(" ");
    if(first==std::string::npos)return {};
    auto value=raw.substr(first,raw.find_last_not_of(" ")-first+1);
    if(military_registration(value))return value;
    if(value.empty()||value.size()>16)return {};
    for(char& c:value){
        if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');
        if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='-')return {};
    }
    if(value.front()=='-')return {};
    return value;
}
}
bool MissingReports::submit_aircraft(const Aircraft& aircraft,bool type_known,const std::string& product,bool enabled,
    std::int64_t utc,const Send& send,const std::function<bool()>& current) {
    if(!enabled||!current()||type_known||aircraft.vehicle||!code(aircraft.type_icao,2,4,true)||
       (product!="micro_360"&&product!="mini_800")||utc<1704067200||utc<next_aircraft_attempt_||
       (aircraft.seen_seconds&&*aircraft.seen_seconds>120))return false;
    auto registration=normalize_registration(aircraft.registration);
    if(!registration.empty()&&(registration.back()=='-'||registration.find("--")!=std::string::npos))registration.clear();
    const auto reservation=sha256(aircraft.type_icao+"|"+registration).substr(0,24);
    auto saved=store_.load("missing-aircraft",16384);if(saved.status==ReadStatus::error)return false;
    // Ledger nodes need no DMA/internal memory; keep Wi-Fi and SD headroom.
    detail::BudgetAllocator budget(65536,true);JsonDocument state(&budget);
    if(saved.status==ReadStatus::ok&&(deserializeJson(state,saved.data)||!state.is<JsonObject>()))return false;
    if(saved.status==ReadStatus::missing)state.to<JsonObject>();
    if(state.size()>256)return false;
    std::vector<std::string> expired;
    for(JsonPair entry:state.as<JsonObject>()){
        const std::string id=entry.key().c_str();
        if(id.size()!=24||id.find_first_not_of("0123456789abcdef")!=std::string::npos||!entry.value().is<std::int64_t>()||entry.value().as<std::int64_t>()<0)return false;
        if(entry.value().as<std::int64_t>()<=utc)expired.push_back(id);
    }
    for(const auto& id:expired)state.remove(id);
    if(!state[reservation].isUnbound())return false;
    if(state.size()>=256&&!retire_oldest(state))return false;
    next_aircraft_attempt_=utc+60;
    state[reservation]=utc+3600;std::string encoded;serializeJson(state,encoded);
    if(state.overflowed()||!store_.save("missing-aircraft",encoded,16384)||!current())return false;
    JsonDocument payload;payload["schema_version"]=1;payload["product"]=product;
    auto report=payload["reports"].to<JsonArray>().add<JsonObject>();
    report["category"]="missing_aircraft";report["key"]=aircraft.type_icao;report["count"]=1;
    report["fingerprint"]=sha256("missing_aircraft|"+aircraft.type_icao).substr(0,24);
    if(!registration.empty())report["registrations"].to<JsonArray>().add(registration);
    std::string body;serializeJson(payload,body);
    if(!current()||!send(body))return false;
    state[reservation]=utc+7*86400;encoded.clear();serializeJson(state,encoded);
    store_.save("missing-aircraft",encoded,16384);return true;
}
bool MissingReports::submit_airline(const Aircraft& aircraft,const std::string& product,bool enabled,
    std::int64_t utc,const Send& send,const std::function<bool()>& current) {
    if(!enabled||!current()||utc<1704067200||utc<next_airline_attempt_||aircraft.vehicle||!aircraft.airline_icao.empty()||
       (aircraft.catalog&&!aircraft.catalog->airline_id.empty()))return false;
    const auto registration=normalize_registration(aircraft.registration);
    const auto icao=code(aircraft.airline_icao_hint,3,3,false)?aircraft.airline_icao_hint:std::string{};
    const auto iata=code(aircraft.airline_iata,2,2,true)?aircraft.airline_iata:std::string{};
    if(registration.empty()&&icao.empty()&&iata.empty())return false;
    auto country=aircraft.registration_country;
    if(country.size()>80)country.clear();
    for(unsigned char c:country)if(c<32||c==127){country.clear();break;}
    const auto key=(icao.empty()&&registration.empty()?"IATA:"+iata:icao)+"|"+registration;
    const auto reservation=sha256(key+"|"+iata+"|"+country).substr(0,24);
    auto saved=store_.load("missing-airlines",16384);
    if(saved.status==ReadStatus::error){airline_status_.state="Ledger read error";return false;}
    detail::BudgetAllocator budget(65536,true);JsonDocument state(&budget);
    if(saved.status==ReadStatus::ok&&(deserializeJson(state,saved.data)||!state.is<JsonObject>())){airline_status_.state="Invalid ledger";return false;}
    if(saved.status==ReadStatus::missing)state.to<JsonObject>();
    if(state.size()>256){airline_status_.state="Invalid ledger size";return false;}
    std::vector<std::string> expired;
    for(JsonPair entry:state.as<JsonObject>()){
        const std::string id=entry.key().c_str();
        if(id.size()!=24||id.find_first_not_of("0123456789abcdef")!=std::string::npos||!entry.value().is<std::int64_t>()||entry.value().as<std::int64_t>()<0)return false;
        if(entry.value().as<std::int64_t>()<=utc)expired.push_back(id);
    }
    for(const auto& id:expired)state.remove(id);
    airline_status_.entries=state.size();
    if(!state[reservation].isUnbound()){airline_status_.state="Deduplicated";return false;}
    // Keep the ledger bounded without blocking every new registration for days.
    // Retire the earliest-expiring reservation only when a new one needs space.
    if(state.size()>=256){
        if(!retire_oldest(state))return false;++airline_status_.evictions;
    }
    next_airline_attempt_=utc+60;
    state[reservation]=utc+3600;std::string encoded;serializeJson(state,encoded);
    if(state.overflowed()||!store_.save("missing-airlines",encoded,16384)){airline_status_.state="Ledger write error";return false;}
    airline_status_.entries=state.size();
    if(!current()){airline_status_.state="Cancelled";return false;}
    JsonDocument payload;payload["schema_version"]=1;payload["product"]=product;
    auto report=payload["reports"].to<JsonArray>().add<JsonObject>();
    report["category"]="missing_airlines";report["key"]=key;report["count"]=1;
    report["fingerprint"]=sha256("missing_airlines|"+key).substr(0,24);
    report["icao"]=icao;report["iata"]=iata;report["registration"]=registration;report["country"]=country;
    if(valid_icao24(aircraft.icao24))report["icao24"]=aircraft.icao24;
    if(code(aircraft.type_icao,2,4,true))report["aircraft_type"]=aircraft.type_icao;
    if(code(aircraft.callsign,2,12,true))report["callsign"]=aircraft.callsign;
    std::string body;serializeJson(payload,body);
    if(!current()||!send(body)){airline_status_.state="Send failed";return false;}
    state[reservation]=utc+7*86400;encoded.clear();serializeJson(state,encoded);
    airline_status_.state=store_.save("missing-airlines",encoded,16384)?"Sent":"Sent; ledger write failed";return true;
}
bool MissingReports::submit(const std::string& type,const std::string& airline,const LiveryResult& livery,
    const std::string& product,bool enabled,std::int64_t utc,const Send& send,const std::function<bool()>& current,const std::string& registration) {
    if(!enabled || !current() || utc<1704067200 || utc<next_attempt_ || !livery.exact_missing ||
       !code(type,2,4,true) || !code(airline,3,3,false)) return false;
    const auto normalized=normalize_registration(registration);
    next_attempt_=utc+60;
    auto saved=store_.load("missing-reports",16384);
    if(saved.status==ReadStatus::error)return false;
    detail::BudgetAllocator budget(65536,true);JsonDocument state(&budget);
    if(saved.status==ReadStatus::ok && (deserializeJson(state,saved.data)||!state.is<JsonObject>()))return false;
    if(saved.status==ReadStatus::missing)state.to<JsonObject>();
    if(state.size()>256)return false;
    std::vector<std::string> expired;
    for(JsonPair entry:state.as<JsonObject>()) {
        std::string key=entry.key().c_str();auto separator=key.find('|');
        auto reg_separator=key.find('|',separator==std::string::npos?0:separator+1);
        auto operator_code=key.substr(separator==std::string::npos?0:separator+1,reg_separator==std::string::npos?std::string::npos:reg_separator-separator-1);
        if(separator==std::string::npos||!code(key.substr(0,separator),2,4,true)||!code(operator_code,3,3,false)||
           (reg_separator!=std::string::npos&&(normalize_registration(key.substr(reg_separator+1)).empty()||normalize_registration(key.substr(reg_separator+1))!=key.substr(reg_separator+1)))||
           !entry.value().is<std::int64_t>()||entry.value().as<std::int64_t>()<0)return false;
        if(entry.value().as<std::int64_t>()<=utc)expired.push_back(key);
    }
    for(const auto& key:expired)state.remove(key);
    const auto key=type+"|"+airline;
    const auto reservation=normalized.empty()?key:key+"|"+normalized;
    if(!state[reservation].isUnbound())return false;
    if(state.size()>=256&&!retire_oldest(state))return false;
    // Reserve durably before network I/O; a restart cannot create a retry storm.
    state[reservation]=utc+3600;std::string encoded;serializeJson(state,encoded);
    if(state.overflowed()||!store_.save("missing-reports",encoded,16384)||!current())return false;
    JsonDocument payload;payload["schema_version"]=1;payload["product"]=product;
    auto report=payload["reports"].to<JsonArray>().add<JsonObject>();
    report["category"]="missing_liveries";report["key"]=key;report["count"]=1;
    report["fingerprint"]=sha256("missing_liveries|"+key).substr(0,24);
    if(!normalized.empty())report["registrations"].to<JsonArray>().add(normalized);
    std::string body;serializeJson(payload,body);
    if(!current()||!send(body))return false;
    state[reservation]=utc+7*86400;encoded.clear();serializeJson(state,encoded);
    store_.save("missing-reports",encoded,16384);
    return true;
}
}
