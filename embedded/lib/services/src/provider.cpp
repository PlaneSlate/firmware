#include "planeslate/services.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
#include <cstdio>

namespace planeslate {
using namespace detail;
namespace {
std::string registration_key(std::string value) {
    value.erase(std::remove_if(value.begin(),value.end(),[](char c){return c=='-'||c==' ';}),value.end());
    return value;
}
}
std::string callsign_airline_hint(const Aircraft& aircraft) {
    const auto& flight=aircraft.callsign;
    // A registration can be broadcast as the callsign, with or without its dash.
    // Prefix membership alone is not evidence of an airline flight (HBCAT != HBC).
    if(!aircraft.registration.empty()&&registration_key(flight)==registration_key(aircraft.registration))return {};
    if(!code(flight,4,12)||flight[3]<'0'||flight[3]>'9')return {};
    for(unsigned i=0;i<3;++i)if(flight[i]<'A'||flight[i]>'Z')return {};
    auto prefix=flight.substr(0,3);
    return prefix;
}
static FetchResult parse_traffic_response(const std::string& body,const MappingView& mappings,bool local_receiver) {
    if (body.size() > provider_body_limit) return {false, {}, "Provider response exceeds memory limit"};
    // Parse nodes are temporary and need no DMA/internal-RAM access.
    BudgetAllocator allocator(768 * 1024,true);
    JsonDocument doc(&allocator);
    const bool parsed=parse(doc,body);
    if(doc.overflowed())return {false,{},"Provider response exceeds memory limit"};
    if (!parsed || !doc.is<JsonObject>() || (!doc["ac"].is<JsonArray>()&&!doc["aircraft"].is<JsonArray>()))
        return {false, {}, "Invalid provider response"};
    if (!doc["msg"].isNull() && doc["msg"] != "No error") return {false, {}, "Provider reported an error"};
    auto entries = (doc["ac"].is<JsonArray>()?doc["ac"]:doc["aircraft"]).as<JsonArrayConst>();
    if (entries.size() > max_aircraft) return {false, {}, "Provider aircraft capacity exceeded"};
    FetchResult result{true, {}, {}};
    result.aircraft.reserve(entries.size());
    for (JsonVariantConst entry : entries) {
        // Invalid rows cannot be mistaken for a valid empty sky.
        if (!entry.is<JsonObjectConst>()) return {false, {}, "Invalid aircraft record"};
        Aircraft aircraft;aircraft.position_source=local_receiver?AircraftSource::own_receiver:AircraftSource::external;
        aircraft.traffic_sources=traffic_adsb;
        aircraft.icao24 = text(entry["hex"]);
        for (char& c : aircraft.icao24) if (c >= 'A' && c <= 'F') c += 'a' - 'A';
        // A local bridge can emit non-ICAO hex IDs. Keep them in a separate namespace.
        if (!valid_icao24(aircraft.icao24)) {
            if(aircraft.icao24.empty()||aircraft.icao24.front()!='~')return {false, {}, "Invalid aircraft identity"};
            const auto id=aircraft.icao24.substr(1);
            if(!local_receiver||!valid_icao24(id))continue;
            aircraft.icao24="receiver-nonicao:"+id;
        }
        aircraft.callsign = text(entry["flight"]);
        aircraft.registration = text(entry["r"]);
        const auto provider_type = text(entry["t"]);
        aircraft.type_icao = provider_type;
        if (!code(aircraft.type_icao, 1, 4)) aircraft.type_icao.clear();
        const auto category = text(entry["category"]);
        if(category.size()==2)aircraft.emitter_category=category;
        const auto kind = text(entry["type"]);
        if(local_receiver)aircraft.receiver_message_type=text(entry["type"],24);
        aircraft.vehicle = (category.size() == 2 && category[0] == 'C' && category[1] >= '1' && category[1] <= '7') ||
            provider_type == "GRND" || provider_type == "GND" || provider_type == "GROUND" || provider_type == "VEH" || provider_type == "VEHICLE" || kind == "ADSB_ICAO_NT";
        aircraft.airline_icao_hint=text(entry["airline_icao"],3);
        if(aircraft.airline_icao_hint.size()!=3||aircraft.airline_icao_hint.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)
            aircraft.airline_icao_hint=callsign_airline_hint(aircraft);
        if(airline_mapping(mappings,aircraft.airline_icao_hint))aircraft.airline_icao=aircraft.airline_icao_hint;
        aircraft.airline_iata=text(entry["airline_iata"],2);
        if(!code(aircraft.airline_iata,2,2))aircraft.airline_iata.clear();
        // IATA is an optional provider field. Resolve it only when unambiguous.
        if(aircraft.airline_icao.empty()&&!aircraft.airline_iata.empty()){
            std::string match;bool ambiguous=false;
            for(std::size_t i=0;i<mappings.airline_count;++i)if(aircraft.airline_iata==mappings.airlines[i].iata){
                if(!match.empty()&&match!=mappings.airlines[i].icao)ambiguous=true;
                match=mappings.airlines[i].icao;
            }
            if(!ambiguous)aircraft.airline_icao=match;
        }
        if(entry["registration_country"].is<const char*>()){
            auto country=entry["registration_country"].as<std::string>();
            if(country.size()<=80&&std::none_of(country.begin(),country.end(),[](unsigned char c){return c<32||c==127;}))aircraft.registration_country=country;
        }
        auto lat = number(entry["lat"]), lon = number(entry["lon"]);
        if (lat && lon && valid_position({*lat, *lon})) aircraft.position = Position{*lat, *lon};
        const bool grounded = text(entry["alt_baro"]) == "GROUND";
        const auto barometric=number(entry["alt_baro"]);
        const auto geometric=number(entry["alt_geom"]);
        if(geometric&&*geometric>=-2000&&*geometric<=100000)aircraft.geometric_altitude_ft=std::round(*geometric);
        if(barometric&&*barometric>=-2000&&*barometric<=100000)
            aircraft.barometric_altitude_ft=static_cast<std::int32_t>(std::round(*barometric));
        if (grounded) aircraft.on_ground = true;
        else {
            aircraft.altitude_ft = number(entry["alt_baro"]);
            if (!aircraft.altitude_ft) aircraft.altitude_ft = number(entry["alt_geom"]);
            if (aircraft.altitude_ft) {
                *aircraft.altitude_ft = std::round(*aircraft.altitude_ft);
                aircraft.on_ground = false;
            }
        }
        aircraft.speed_kt = number(entry["gs"]);
        if (aircraft.speed_kt && *aircraft.speed_kt < 0) aircraft.speed_kt.reset();
        aircraft.heading_degrees = number(entry["track"]);
        if (aircraft.heading_degrees && (*aircraft.heading_degrees < 0 || *aircraft.heading_degrees >= 360)) aircraft.heading_degrees.reset();
        aircraft.vertical_rate_fpm = number(entry["baro_rate"]);
        if (!aircraft.vertical_rate_fpm) {aircraft.vertical_rate_fpm = number(entry["geom_rate"]);aircraft.vertical_rate_geometric=aircraft.vertical_rate_fpm.has_value();}
        if(entry["squawk"].is<const char*>()){
            const std::string code=entry["squawk"].as<std::string>();
            if(code.size()==4&&std::all_of(code.begin(),code.end(),[](char c){return c>='0'&&c<='7';})){
                unsigned value=0;for(char c:code)value=value*10+unsigned(c-'0');
                aircraft.squawk=static_cast<std::uint16_t>(value);
            }
        }
        aircraft.seen_seconds = number(entry["seen"]);
        if (aircraft.seen_seconds && *aircraft.seen_seconds < 0) aircraft.seen_seconds.reset();
        const auto position_age=number(entry["seen_pos"]);
        if(position_age&&*position_age>=0&&*position_age<=86400)
            aircraft.position_seen_seconds=static_cast<float>(*position_age);
        result.aircraft.push_back(std::move(aircraft));
    }
    return result;
}
FetchResult parse_adsb_response(const std::string& body,const MappingView& mappings){
    return parse_traffic_response(body,mappings,false);
}
bool valid_receiver_url(const std::string& url) {
    if(url.empty()||url.size()>384||url.find_first_of("?#@\\")!=std::string::npos||
       std::any_of(url.begin(),url.end(),[](unsigned char c){return c<=32||c>=127;}))return false;
    const auto begin=url.rfind("http://",0)==0?7u:url.rfind("https://",0)==0?8u:0u;
    if(!begin)return false;
    const auto slash=url.find('/',begin);
    if(slash==std::string::npos||slash+1==url.size())return false;
    auto host=url.substr(begin,slash-begin);
    const auto colon=host.find(':');
    if(colon!=std::string::npos){
        const auto port=host.substr(colon+1);unsigned value=0;
        if(port.empty()||port.size()>5||port.find_first_not_of("0123456789")!=std::string::npos)return false;
        for(char c:port)value=value*10+unsigned(c-'0');
        if(!value||value>65535)return false;
        host.resize(colon);
    }
    return !host.empty()&&host.front()!='.'&&host.back()!='.'&&host.front()!='-'&&host.back()!='-'&&
        host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")==std::string::npos;
}
bool valid_ogn_receiver(const std::string& address){
    return address.size()<=260&&address.find(':')!=std::string::npos&&
        address.find('/')==std::string::npos&&valid_receiver_url("http://"+address+"/aprs");
}
bool valid_flarm_receiver(const std::string& protocol,const std::string& address){
    if(protocol=="nmea_udp"){
        if(address.empty()||address.size()>5||address.find_first_not_of("0123456789")!=std::string::npos)return false;
        const auto port=std::stoul(address);
        return port>0&&port<=65535;
    }
    if(protocol=="flarm_hub"){
        return address.rfind("http://",0)==0&&address.find('/',7)==std::string::npos&&
            valid_receiver_url(address+"/api/flarm/status/navigation");
    }
    return (protocol=="nmea_tcp"||protocol=="ogn_aprs")&&valid_ogn_receiver(address);
}
FetchResult parse_receiver_response(const std::string& body,const MappingView& mappings,std::time_t utc,Millis received){
    if(body.size()>provider_body_limit)return {false,{},"Receiver response exceeds memory limit"};
    double snapshot=0;
    {
        BudgetAllocator allocator(768*1024,true);JsonDocument doc(&allocator);
        if(!parse(doc,body)||doc.overflowed()||!doc["aircraft"].is<JsonArray>())return {false,{},"Invalid receiver JSON"};
        auto timestamp=number(doc["now"]);
        if(!timestamp||*timestamp<0)return {false,{},"Receiver JSON needs a valid timestamp"};
        snapshot=*timestamp;
    }
    const double age=utc>=1704067200?double(utc)-snapshot:0;
    if(age>60||age < -60)return {false,{},"Receiver snapshot is stale or clock is incorrect"};
    auto result=parse_traffic_response(body,mappings,true);
    if(!result.ok)return result;
    for(auto& a:result.aircraft){
        a.position_source=AircraftSource::own_receiver;
        if(a.seen_seconds)*a.seen_seconds+=std::max(0.0,age);
        if(a.position_seen_seconds)*a.position_seen_seconds+=static_cast<float>(std::max(0.0,age));
        a.position_age_reference=received;
    }
    result.aircraft.erase(std::remove_if(result.aircraft.begin(),result.aircraft.end(),[](const Aircraft& a){
        return !a.seen_seconds||*a.seen_seconds>30||!a.position||!a.position_seen_seconds||*a.position_seen_seconds>30;
    }),result.aircraft.end());
    return result;
}
bool AdsbLolProvider::configure_receiver(const std::string& mode,const std::string& url){
    if(mode==receiver_mode_&&url==receiver_url_)return false;
    ++receiver_revision_;receiver_mode_=mode;receiver_url_=url;receiver_active_=hybrid_active_=false;
    receiver_identities_.clear();external_snapshots_.clear();background_pending_=false;
    cancelled_=false;retry_after_=0;return true;
}
FetchResult AdsbLolProvider::receiver(){
    cancelled_=false;retry_after_=0;
    if(!valid_receiver_url(receiver_url_))return {false,{},"Set a valid receiver JSON URL"};
    started_at_=clock_?clock_():observed_now_;
    auto reply=transport_.get_receiver(receiver_url_,provider_body_limit);
    completed_at_=std::max(started_at_,clock_?clock_():observed_now_);
    cancelled_=reply.cancelled;
    if(cancelled_)return {false,{},""};
    if(reply.status!=200||!reply.error.empty())return {false,{},"Own ADS-B receiver unavailable"};
    return parse_receiver_response(reply.body,mappings_,std::time(nullptr),started_at_);
}
void AdsbLolProvider::receiver_metadata(std::vector<Aircraft>& aircraft){
    // SkyAware's database is separate from aircraft.json. Other compatible
    // receivers may supply r/t directly; a missing database never fails traffic.
    const std::string suffix="/data/aircraft.json";
    if(receiver_url_.size()<suffix.size()||receiver_url_.compare(receiver_url_.size()-suffix.size(),suffix.size(),suffix)!=0)return;
    const auto base=receiver_url_.substr(0,receiver_url_.size()-suffix.size())+"/db/";
    const auto now=clock_?clock_():observed_now_;
    auto upper=[](std::string value){for(char& c:value)if(c>='a'&&c<='z')c-=32;return value;};
    for(const auto& a:aircraft)if(valid_icao24(a.icao24)&&(a.registration.empty()||a.type_icao.empty())&&!receiver_identities_.count(a.icao24)){
        if(receiver_identities_.size()>=128)receiver_identities_.erase(receiver_identities_.begin());
        receiver_identities_[a.icao24].prefix=upper(a.icao24.substr(0,1));
    }
    // At most two block requests per pass, not a request for every aircraft.
    for(unsigned budget=0;budget<2;++budget){
        std::string prefix;
        for(const auto& a:aircraft){auto it=receiver_identities_.find(a.icao24);if(it==receiver_identities_.end())continue;
            auto& id=it->second;
            if(now>=id.expires&&now>=id.retry){prefix=id.prefix.empty()?upper(a.icao24.substr(0,1)):id.prefix;break;}}
        if(prefix.empty())break;
        const auto reply=transport_.get_receiver(base+prefix+".json",provider_body_limit);
        if(reply.cancelled){cancelled_=true;return;}
        // Retaining an entire SkyAware block makes ArduinoJson's string pool
        // compare thousands of unrelated registrations on the ESP32. Filter at
        // parse time so work and retained nodes track the received aircraft.
        BudgetAllocator filter_allocator(32*1024,true);JsonDocument filter(&filter_allocator);
        filter["children"]=true;
        for(const auto& a:aircraft){
            const auto it=receiver_identities_.find(a.icao24);if(it==receiver_identities_.end())continue;
            const auto hex=upper(a.icao24);const auto& id=it->second;
            if((id.prefix.empty()?hex.substr(0,1):id.prefix)!=prefix||now<id.retry||now<id.expires)continue;
            auto row=filter[hex.substr(prefix.size())].to<JsonObject>();row["r"]=true;row["t"]=true;
        }
        BudgetAllocator allocator(128*1024,true);JsonDocument doc(&allocator);
        const bool valid=reply.status==200&&reply.error.empty()&&reply.body.size()<=provider_body_limit&&!filter.overflowed()&&parse(doc,reply.body,DeserializationOption::Filter(filter))&&!doc.overflowed()&&doc.is<JsonObject>();
        for(auto& a:aircraft){auto it=receiver_identities_.find(a.icao24);if(it==receiver_identities_.end())continue;
            auto& id=it->second;const auto hex=upper(a.icao24);
            const auto wanted=id.prefix.empty()?hex.substr(0,1):id.prefix;
            if(wanted!=prefix||now<id.retry||now<id.expires)continue;
            id.retry=now+300000;
            if(!valid)continue;
            const auto row=doc[hex.substr(prefix.size())].as<JsonVariantConst>();
            if(row.is<JsonObjectConst>()){
                auto registration=text(row["r"],20),type=text(row["t"],4);
                if(!registration.empty()&&registration.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+")==std::string::npos)id.registration=registration;
                if(code(type,1,4))id.type=type;
                id.expires=now+21600000;id.prefix=hex.substr(0,1);
            }else{
                const auto next=hex.substr(0,prefix.size()+1);bool child=false;
                for(const auto value:doc["children"].as<JsonArrayConst>())if(value==next)child=true;
                if(prefix.size()<6&&child){id.prefix=next;id.retry=0;}
                else{id.expires=now+300000;id.prefix=hex.substr(0,1);}
            }
        }
    }
    for(auto& a:aircraft){const auto it=receiver_identities_.find(a.icao24);if(it==receiver_identities_.end())continue;
        if(a.registration.empty())a.registration=it->second.registration;
        if(a.type_icao.empty())a.type_icao=it->second.type;
    }
}
FetchResult AdsbLolProvider::combined(const std::string& endpoint,const std::string& alternate,const std::function<bool(const Aircraft&)>& matches,bool tracking){
    struct Busy {bool& value;explicit Busy(bool& v):value(v){value=true;}~Busy(){value=false;}} guard(busy_);
    receiver_active_=hybrid_active_=false;
    if(receiver_mode_=="disabled")return {false,{},"ADS-B disabled"};
    if(receiver_mode_=="external")return fetch(endpoint,alternate);
    auto own=receiver();
    if(cancelled_)return own;
    if(own.ok)own.aircraft.erase(std::remove_if(own.aircraft.begin(),own.aircraft.end(),[&](const Aircraft& a){return !matches(a);}),own.aircraft.end());
    const auto own_started=started_at_;
    if(own.ok)receiver_metadata(own.aircraft);
    if(cancelled_)return {false,{},""};
    if(receiver_mode_=="only"){receiver_active_=true;completed_at_=current_time(completed_at_);return own;}
    const auto now=clock_?clock_():observed_now_;
    auto cached=std::find_if(external_snapshots_.begin(),external_snapshots_.end(),[&](const ExternalSnapshot& c){return c.endpoint==endpoint;});
    if(cached==external_snapshots_.end()){
        if(external_snapshots_.size()>=4)external_snapshots_.erase(external_snapshots_.begin());
        external_snapshots_.push_back({endpoint,{}});cached=external_snapshots_.end()-1;
    }
    if(now>=cached->next){
        // An empty receiver result does not settle a targeted flight lookup.
        // Collect the Internet result now instead of waiting for a later poll.
        background_pending_=false;auto update=fetch(endpoint,alternate,!tracking||!own.aircraft.empty());
        if(update.ok){cached->result=std::move(update);cached->fi=active_fi_;cached->at=started_at_;}
        if(!background_pending_)cached->next=current_time(now)+std::max<Millis>(30000,retry_after_*1000ULL);
    }
    auto external=cached->result;active_fi_=cached->fi;
    if(external.ok&&now>=cached->at&&now-cached->at>=60000)external={false,{},"External data is stale"};
    if(!external.ok&&external.error.empty())external.error="External provider unavailable";
    if(external.ok){
        for(auto& a:external.aircraft){
            const auto reference=a.position_age_reference.value_or(now);
            const auto age=now>=reference?double(now-reference)/1000:0;
            if(a.seen_seconds)*a.seen_seconds+=age;
            if(a.position_seen_seconds)*a.position_seen_seconds+=static_cast<float>(age);
            a.position_age_reference=now;
        }
        external.aircraft.erase(std::remove_if(external.aircraft.begin(),external.aircraft.end(),[](const Aircraft& a){
            return (a.seen_seconds&&*a.seen_seconds>=60)||(a.position_seen_seconds&&*a.position_seen_seconds>=60);
        }),external.aircraft.end());
    }
    if(own.ok)started_at_=own_started;
    completed_at_=current_time(completed_at_);
    if(cancelled_&&!cooldown_remaining())return external;
    if(!own.ok){cancelled_=false;retry_after_=0;return external;}
    cancelled_=false;retry_after_=0;
    if(!external.ok){receiver_active_=true;return own;}
    hybrid_active_=true;
    for(auto& a:own.aircraft){
        auto found=std::find_if(external.aircraft.begin(),external.aircraft.end(),[&](const Aircraft& other){return other.icao24==a.icao24;});
        if(found!=external.aircraft.end()){
            if(a.registration.empty())a.registration=found->registration;
            if(a.type_icao.empty())a.type_icao=found->type_icao;
        }
    }
    for(auto& a:external.aircraft){
        if(own.aircraft.size()>=max_aircraft)break;
        if(std::none_of(own.aircraft.begin(),own.aircraft.end(),[&](const Aircraft& local){return local.icao24==a.icao24;}))own.aircraft.push_back(std::move(a));
    }
    return own;
}
unsigned parse_retry_after(const std::string& raw,std::uint64_t utc) {
    if(raw.empty()||raw.size()>64)return 0;
    const auto first=raw.find_first_not_of(" \t"),last=raw.find_last_not_of(" \t");
    if(first==std::string::npos)return 0;
    const auto value=raw.substr(first,last-first+1);
    if(value.find_first_not_of("0123456789")==std::string::npos){
        unsigned seconds=0;for(char c:value)seconds=std::min(3600u,seconds*10+static_cast<unsigned>(c-'0'));
        return seconds;
    }
    char weekday[4]{},month[4]{},zone[4]{};unsigned day=0,year=0,hour=0,minute=0,second=0;int used=0;
    if(std::sscanf(value.c_str(),"%3[^,], %u %3s %u %u:%u:%u %3s%n",weekday,&day,month,&year,&hour,&minute,&second,zone,&used)!=8||
       used!=static_cast<int>(value.size())||value.size()!=29||value[3]!=','||std::string(zone)!="GMT"||year<1970||year>9999||hour>23||minute>59||second>59)return 0;
    const std::string months="JanFebMarAprMayJunJulAugSepOctNovDec",weekdays="MonTueWedThuFriSatSun";
    const auto m=months.find(month),w=weekdays.find(weekday);
    if(m==std::string::npos||m%3||w==std::string::npos||w%3)return 0;
    const unsigned index=static_cast<unsigned>(m/3);
    const bool leap=year%4==0&&(year%100!=0||year%400==0);
    const unsigned lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};
    if(!day||day>lengths[index]+(index==1&&leap?1u:0u))return 0;
    const auto leaps=[](unsigned y){return y/4-y/100+y/400;};
    std::uint64_t days=365ULL*(year-1970)+leaps(year-1)-leaps(1969)+day-1;
    for(unsigned i=0;i<index;++i)days+=lengths[i]+(i==1&&leap?1u:0u);
    const auto target=days*86400+hour*3600+minute*60+second;
    return target>utc?static_cast<unsigned>(std::min<std::uint64_t>(3600,target-utc)):0;
}
FetchResult AdsbLolProvider::fetch_one(const std::string& endpoint,bool fi,bool background) {
    auto start=clock_?clock_():observed_now_;
    auto& cooldown=fi?fi_cooldown_until_:cooldown_until_;
    auto& rate_failures=fi?fi_rate_failures_:rate_failures_;
    if(start<cooldown){cancelled_=true;return {false,{},""};}
    if(fi&&start<fi_next_request_){
        // Tracking can resolve several aliases in one refresh. Pace those
        // requests on the existing network worker rather than abandoning the
        // whole refresh at the same alias on every attempt.
        if(!wait_){cancelled_=true;return {false,{},""};}
        wait_(std::min<Millis>(1100,fi_next_request_-start));
        start=clock_?clock_():observed_now_;
        if(start<fi_next_request_){cancelled_=true;return {false,{},""};}
    }
    active_fi_=fi;
    started_at_=start;
    const auto url=(fi?"https://opendata.adsb.fi/api/":"https://api.adsb.lol/") + endpoint;
    auto reply = background?transport_.get_background(url,provider_body_limit):transport_.get(url,provider_body_limit);
    if(reply.pending){background_pending_=true;return {false,{},"External update pending"};}
    start=reply.request_started_at.value_or(start);started_at_=start;
    completed_at_=std::max(start,clock_?clock_():observed_now_);
    cancelled_=reply.cancelled;
    if(cancelled_)return {false,{},""};
    retry_after_ = std::min(reply.retry_after_seconds, 3600u);
    // Public adsb.fi access allows at most one request per second, including
    // invalid requests. Share this gate across radar, callsign and hex lookups.
    if(fi)fi_next_request_=completed_at_+1100;
    if(reply.status==429||reply.status==420){
        rate_failures=std::min(rate_failures+1,4u);
        const auto pause=std::max<Millis>(retry_after_*1000ULL,std::min<Millis>(300000,30000ULL<<rate_failures));
        cooldown=completed_at_+pause;
    }else if(reply.status==200){rate_failures=0;}
    if(reply.status!=200&&retry_after_)cooldown=std::max(cooldown,completed_at_+retry_after_*1000ULL);
    if (!reply.error.empty() || reply.status != 200)
        return {false, {}, reply.error.empty() ? "Provider HTTP " + std::to_string(reply.status) : reply.error};
    auto result=parse_adsb_response(reply.body,mappings_);
    // Conservative local reference: never count download/handshake time as
    // fresh position time. Never fall back from seen_pos to message age seen.
    if(result.ok)for(auto& aircraft:result.aircraft)aircraft.position_age_reference=start;
    return result;
}
FetchResult AdsbLolProvider::fetch(const std::string& endpoint,const std::string& fi_endpoint,bool background) {
    const auto alternate=fi_endpoint.empty()?"v2/"+endpoint:fi_endpoint;
    const auto start=clock_?clock_():observed_now_;
    cancelled_=false;retry_after_=0;
    if(fi_fallback_&&start<primary_retry_at_)return fetch_one(alternate,true,background);
    auto primary=fetch_one("v2/"+endpoint,false,background);
    if(!fi_fallback_||primary.ok||cancelled_||background_pending_)return primary;
    // Release the failed response before starting a second HTTPS exchange.
    // A valid empty sky is success and never triggers failover.
    primary_retry_at_=std::max(completed_at_+300000,cooldown_until_);
    primary.aircraft.clear();
    cancelled_=false;retry_after_=0;
    auto fallback=fetch_one(alternate,true,background);
    if(cancelled_)return fallback;
    return fallback;
}
FetchResult AdsbLolProvider::by_callsign(const std::string& callsign) {
    if (!code(callsign, 2, 12)) return {false, {}, "Invalid callsign"};
    return combined("callsign/" + callsign,{},[&](const Aircraft& a){return a.callsign==callsign;},true);
}
FetchResult AdsbLolProvider::by_hex(const std::string& hex) {
    if (!valid_icao24(hex)) return {false, {}, "Invalid ICAO24"};
    return combined("hex/" + hex,{},[&](const Aircraft& a){return a.icao24==hex;},true);
}
FetchResult AdsbLolProvider::by_point(Position center, unsigned radius) {
    if (!valid_position(center) || radius < 1 || radius > 250) return {false, {}, "Invalid point query"};
    char endpoint[96];
    std::snprintf(endpoint, sizeof(endpoint), "point/%.6f/%.6f/%u", center.latitude, center.longitude, radius);
    char alternate[112];
    std::snprintf(alternate,sizeof(alternate),"v3/lat/%.6f/lon/%.6f/dist/%u",center.latitude,center.longitude,radius);
    return combined(endpoint,alternate,[&](const Aircraft& a){return a.position&&distance_km(center,*a.position)<=radius*1.852;});
}
FetchResult AdsbLolProvider::local(Position center, Radius radius) {
    const auto km = static_cast<unsigned>(radius);
    if (!radius_from_km(km)) return {false, {}, "Invalid radar radius"};
    return by_point(center, static_cast<unsigned>(std::ceil(km / 1.852)));
}
bool LocalTraffic::poll(Position center, Radius radius, bool ground, bool sleeping, Millis now, const Observations& observations) {
    now=provider_.current_time(now);
    if (receiver_revision_!=provider_.receiver_revision() || !center_ || center_->latitude != center.latitude || center_->longitude != center.longitude || radius != radius_ || ground != ground_) {
        receiver_revision_=provider_.receiver_revision();center_ = center; radius_ = radius; ground_ = ground;
        state_ = {}; failures_ = 0; next_poll_ = 0; margin_retry_ = 0;
    }
    if (now < next_poll_) return false;
    provider_.observe_time(now);
    // Collect real positions before aircraft reach the visible circle. Keep
    // the same cadence, response limit and visible population/statistics.
    const bool margin = buffered_ && now >= margin_retry_;
    const auto km = static_cast<unsigned>(radius);
    auto result = margin && radius_from_km(km)
        ? provider_.by_point(center, static_cast<unsigned>(std::ceil(km * 1.5 / 1.852)))
        : provider_.local(center, radius);
    if(provider_.cancelled())return false;
    state_.last_attempt_ok = result.ok;
    state_.error = result.error;
    Millis interval = sleeping ? 300000 : provider_.poll_interval();
    if (result.ok) {
        // Missing static identity fields in a later response do not erase a
        // previously observed type. Never reuse live position/height/speed.
        if(state_.last_success&&now>=*state_.last_success&&now-*state_.last_success<=300000)for(auto& aircraft:result.aircraft){
            const auto old=std::find_if(state_.population.begin(),state_.population.end(),[&](const PositionedAircraft& item){return item.aircraft.icao24==aircraft.icao24;});
            if(old==state_.population.end())continue;const auto& known=old->aircraft;
            if(!aircraft.registration.empty()&&!known.registration.empty()&&aircraft.registration!=known.registration)continue;
            if(aircraft.type_icao.empty())aircraft.type_icao=known.type_icao;
            if(aircraft.registration.empty())aircraft.registration=known.registration;
            if(aircraft.registration_country.empty())aircraft.registration_country=known.registration_country;
        }
        if(observations)observations(result.aircraft,std::max(now,provider_.completed_at()));
        state_.population = local_population(result.aircraft, center, radius, ground);
        // SD work can delay this call, and a fallback request can start later
        // again. Timestamp the actual successful request, retaining transport
        // time as observation age rather than marking completion as fresh.
        state_.last_success = std::max(now,provider_.started_at());++state_.updates; failures_ = 0;
    } else {
        // Never increase the bounded parser/transport capacity or issue an
        // immediate third request. Retry at the visible radius next poll.
        if(margin&&(result.error=="Provider aircraft capacity exceeded" ||
           result.error=="Provider response exceeds memory limit" ||
           result.error=="Incomplete or oversized provider response"))
            margin_retry_=std::max(now,provider_.completed_at())+300000;
        failures_ = std::min(failures_ + 1, 4u);
        interval = std::max(interval, provider_.poll_interval()==1000?std::min<Millis>(10000,1000ULL<<failures_):std::min<Millis>(300000,15000ULL<<failures_));
        interval = std::max(interval, static_cast<Millis>(provider_.retry_after_seconds()) * 1000);
    }
    next_poll_ = std::max(now,provider_.completed_at()) + interval;
    return result.ok;
}
} // namespace planeslate
