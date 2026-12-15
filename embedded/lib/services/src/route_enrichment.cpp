#include "planeslate/route_enrichment.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>

namespace planeslate {
namespace {
std::string route_text(JsonVariantConst value,std::size_t max){
    if(!value.is<const char*>())return {};
    auto text=value.as<std::string>();
    if(text.size()>max||std::any_of(text.begin(),text.end(),[](unsigned char c){return c<32||c==127;}))return {};
    return text;
}
}
std::string normalize_route_callsign(std::string id){
    const auto first=id.find_first_not_of(' '),last=id.find_last_not_of(' ');
    if(first==std::string::npos)return {};
    id=id.substr(first,last-first+1);
    for(auto& c:id)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return detail::code(id,2,12)?id:std::string{};
}
std::string vrs_route_url(const std::string& id){
    const auto normalized=normalize_route_callsign(id);
    return normalized.empty()?std::string{}:"https://vrs-standing-data.adsb.lol/routes/"+normalized.substr(0,2)+"/"+normalized+".json";
}
std::optional<Route> parse_vrs_route(const std::string& body,const std::string& id){
    if(body.size()>16384)return {};
    detail::BudgetAllocator allocator(49152,true);JsonDocument doc(&allocator);
    if(!detail::parse(doc,body)||detail::text(doc["callsign"],12)!=id)return {};
    const auto airports=doc["_airports"].as<JsonArrayConst>();
    if(airports.size()<2||airports.size()>12)return {};
    Route route;std::string sequence;
    for(unsigned i=0;i<airports.size();++i){
        const auto a=airports[i];const auto code=detail::text(a["icao"],4);
        const auto lat=detail::number(a["lat"]),lon=detail::number(a["lon"]);
        if(!detail::code(code,4,4)||!lat||!lon||!valid_position({*lat,*lon}))return {};
        if(i)sequence+='-';sequence+=code;
        const auto iata=detail::text(a["iata"],3);
        if(i==0){route.origin=code;route.origin_position={*lat,*lon};route.origin_iata=detail::code(iata,3,3)?iata:"";route.origin_name=route_text(a["location"],120);}
        else if(i+1==airports.size()){route.destination=code;route.destination_position={*lat,*lon};route.destination_iata=detail::code(iata,3,3)?iata:"";route.destination_name=route_text(a["location"],120);}
        else route.intermediate_airports.push_back(code);
    }
    if(sequence!=detail::text(doc["airport_codes"],128)||route.origin==route.destination)return {};
    route.source="vrs_online";route.confidence="estimated";
    return route;
}
namespace {
unsigned little32(const char* p){return unsigned((unsigned char)p[0])|(unsigned((unsigned char)p[1])<<8)|(unsigned((unsigned char)p[2])<<16)|(unsigned((unsigned char)p[3])<<24);}
bool read_exact(Reader& reader,char* out,std::size_t size){
    while(size){const auto n=reader.read(out,size);if(n<=0||std::size_t(n)>size)return false;size-=n;out+=n;}return true;
}
double little_double(const char* p){
    const std::uint64_t bits=std::uint64_t(little32(p))|(std::uint64_t(little32(p+4))<<32);
    double result;std::memcpy(&result,&bits,8);return result;
}
}
std::optional<Route> LocalVrsRoutes::lookup(const std::string& id){
    // A tiny atomic manifest selects immutable, hash-verified generations.
    const auto manifest=AtomicStore(files_).load("vrs-current",2048);
    if(manifest.status!=ReadStatus::ok)return {};
    JsonDocument doc;if(deserializeJson(doc,manifest.data))return {};
    const auto path=doc["path"].as<std::string>();
    if(!safe_relative_path(path)||path.rfind("planeslate/vrs/",0)!=0)return {};
    auto reader=files_.open(path);if(!reader)return {};
    char header[32];if(!read_exact(*reader,header,32)||std::memcmp(header,"PSVRS002",8))return {};
    unsigned left=0,right=little32(header+8);const auto bytes=little32(header+12);
    const auto airport_offset=little32(header+16),airport_count=little32(header+20);
    if(right>2000000||bytes>128*1024*1024||airport_offset!=32+right*24||airport_count>100000||
       airport_offset>bytes||std::uint64_t(airport_offset)+airport_count*96ull>bytes)return {};
    while(left<right){
        const auto middle=left+(right-left)/2;char record[24]{};
        if(!reader->seek(32+std::size_t(middle)*24)||!read_exact(*reader,record,24)||record[12])return {};
        const auto compared=id.compare(record);
        if(compared<0)right=middle;
        else if(compared>0)left=middle+1;
        else{
            const auto offset=little32(record+16),size=little32(record+20);
            if(size<8||size>48||size%4||offset<std::uint64_t(airport_offset)+airport_count*96ull||offset>bytes||size>bytes-offset||!reader->seek(offset))return {};
            char itinerary[48];if(!read_exact(*reader,itinerary,size))return {};
            Route route;route.source="vrs_local";route.confidence="estimated";
            for(unsigned i=0;i<size/4;++i){
                const auto airport=little32(itinerary+i*4);char data[96];
                if(airport>=airport_count||!reader->seek(airport_offset+airport*96)||!read_exact(*reader,data,96)||data[4]||data[8]||data[95])return {};
                const std::string code(data),iata(data+5),name(data+32);
                Position position{little_double(data+16),little_double(data+24)};
                if(!detail::code(code,4,4)||(!iata.empty()&&!detail::code(iata,3,3))||!valid_position(position))return {};
                if(i==0){route.origin=code;route.origin_iata=iata;route.origin_name=name;route.origin_position=position;}
                else if(i+1==size/4){route.destination=code;route.destination_iata=iata;route.destination_name=name;route.destination_position=position;}
                else route.intermediate_airports.push_back(code);
            }
            if(route.origin==route.destination)return {};
            return route;
        }
    }
    return {};
}
RouteEnrichment::RouteEnrichment(HttpTransport& http,AdsbDbRoutes& fallback,Files& files,std::size_t limit)
    :http_(http),fallback_(fallback),local_(files),store_(files),limit_(std::clamp<std::size_t>(limit,16,256)){}
void RouteEnrichment::load(){
    const auto saved=store_.load("route-sessions",192*1024);
    if(saved.status!=ReadStatus::ok)return;
    detail::BudgetAllocator allocator(256*1024,true);JsonDocument doc(&allocator);
    if(!detail::parse(doc,saved.data))return;
    for(const auto row:doc["sessions"].as<JsonArrayConst>()){
        if(sessions_.size()>=limit_)break;
        Session s;const auto hex=route_text(row["hex"],12);s.aircraft.callsign=detail::text(row["callsign"],12);
        s.seen=row["seen"]|std::time_t(0);s.started=row["started"]|s.seen;s.ground_since=row["ground"]|std::time_t(0);s.id=route_text(row["session"],80);
        s.ground_altitude_ft=detail::number(row["ground_altitude_ft"]);
        if(!valid_aircraft_key(hex)||s.aircraft.callsign.empty()||s.seen>utc_+60||utc_-s.seen>6*3600)continue;
        s.aircraft.icao24=hex;
        if(row["airborne"].is<bool>())s.aircraft.on_ground=!row["airborne"].as<bool>();
        // Persist normalized route fields as a compact, provider-independent object.
        auto r=row["route"];
        if(r.is<JsonObjectConst>()){
            Route value;value.origin=detail::text(r["origin"],4);value.destination=detail::text(r["destination"],4);
            value.origin_position={r["olat"]|999.,r["olon"]|999.};value.destination_position={r["dlat"]|999.,r["dlon"]|999.};
            if(detail::code(value.origin,4,4)&&detail::code(value.destination,4,4)&&valid_position(value.origin_position)&&valid_position(value.destination_position)&&value.origin!=value.destination){
                value.source=route_text(r["source"],24);value.confidence=route_text(r["confidence"],16);value.fetched_at=r["fetched"]|s.seen;
                value.origin_iata=detail::text(r["oiata"],3);value.destination_iata=detail::text(r["diata"],3);value.origin_name=route_text(r["oname"],120);value.destination_name=route_text(r["dname"],120);value.flight_session_id=s.id;s.route=std::move(value);
            }
        }
        sessions_.emplace(hex,std::move(s));
    }
    for(const auto n:doc["negative"].as<JsonArrayConst>()){
        const auto id=detail::text(n[0],12);const auto expires=n[1].as<std::time_t>();
        if(negative_.size()<limit_&&normalize_route_callsign(id)==id&&expires>utc_&&expires<=utc_+21600)negative_[id]=expires;
    }
}
void RouteEnrichment::save(){
    detail::BudgetAllocator allocator(256*1024,true);JsonDocument doc(&allocator);auto rows=doc["sessions"].to<JsonArray>();
    for(const auto& item:sessions_){const auto& s=item.second;auto row=rows.add<JsonObject>();
        row["hex"]=item.first;row["callsign"]=s.aircraft.callsign;row["session"]=s.id;row["seen"]=s.seen;row["started"]=s.started;row["ground"]=s.ground_since;
        if(s.ground_altitude_ft)row["ground_altitude_ft"]=*s.ground_altitude_ft;
        if(s.aircraft.on_ground)row["airborne"]=!*s.aircraft.on_ground;
        if(!s.route)continue;const auto& r=*s.route;auto obj=row["route"].to<JsonObject>();
        obj["origin"]=r.origin;obj["destination"]=r.destination;obj["olat"]=r.origin_position.latitude;obj["olon"]=r.origin_position.longitude;obj["dlat"]=r.destination_position.latitude;obj["dlon"]=r.destination_position.longitude;
        obj["source"]=r.source;obj["confidence"]=r.confidence;obj["fetched"]=r.fetched_at;obj["oiata"]=r.origin_iata;obj["diata"]=r.destination_iata;obj["oname"]=r.origin_name;obj["dname"]=r.destination_name;
    }
    auto negatives=doc["negative"].to<JsonArray>();for(const auto& n:negative_)if(n.second>utc_){auto row=negatives.add<JsonArray>();row.add(n.first);row.add(n.second);}
    std::string body;serializeJson(doc,body);
    if(!doc.overflowed()&&store_.save("route-sessions",body,192*1024))dirty_=false;
    next_save_=now_+60000;
}
void RouteEnrichment::accept(Session& s,Route route){
    if(!route.intermediate_airports.empty()||!route_plausible(route,s.aircraft))return;
    if(s.route&&s.route->confidence=="confirmed"&&route.confidence!="confirmed")return;
    route.flight_session_id=s.id;route.fetched_at=utc_;route.plausible=true;s.route=std::move(route);s.failures=0;s.retry=0;dirty_=true;++revision_;
}
void RouteEnrichment::observe(const std::vector<PositionedAircraft>& aircraft,Millis now,std::time_t utc,bool online){
    observe_impl(aircraft,now,utc,online,false);
}
void RouteEnrichment::observe_aircraft(const Aircraft& aircraft,Millis now,std::time_t utc,bool online){
    observe_impl({PositionedAircraft{aircraft,0,0}},now,utc,online,true);
}
void RouteEnrichment::observe_impl(const std::vector<PositionedAircraft>& aircraft,Millis now,std::time_t utc,bool online,bool merge){
    now_=now;utc_=utc;if(utc<1704067200)return;
    if(!loaded_){load();loaded_=true;}
    if(!merge)for(auto& s:sessions_)s.second.visible=false;
    for(const auto& p:aircraft){
        auto a=p.aircraft;a.callsign=normalize_route_callsign(a.callsign);
        if(a.callsign.empty()||!valid_aircraft_key(a.icao24)||a.ogn_only())continue;
        auto found=sessions_.find(a.icao24);
        if(found==sessions_.end()&&sessions_.size()>=limit_){
            auto victim=sessions_.end();for(auto it=sessions_.begin();it!=sessions_.end();++it)if(it->first!=active_&&(!it->second.visible)&&(victim==sessions_.end()||it->second.seen<victim->second.seen))victim=it;
            if(victim==sessions_.end())continue;sessions_.erase(victim);
        }
        auto& s=sessions_[a.icao24];
        if(!s.id.empty()&&s.aircraft.callsign==a.callsign&&a.observed_at&&s.aircraft.observed_at==a.observed_at){
            s.visible=true;continue; // Repainting a retained fix is not a new sighting.
        }
        const bool near_airport=s.route&&a.position&&
            (distance_km(*a.position,s.route->origin_position)<1.5||distance_km(*a.position,s.route->destination_position)<1.5);
        const bool slow_and_level=!a.on_ground&&near_airport&&a.speed_kt&&*a.speed_kt<20&&a.altitude_ft&&s.aircraft.altitude_ft&&
            std::abs(*a.altitude_ft-*s.aircraft.altitude_ft)<50;
        const bool grounded=(a.on_ground&&*a.on_ground)||slow_and_level;
        const bool airborne=(a.on_ground&&!*a.on_ground)||(!a.on_ground&&a.speed_kt.value_or(0)>65&&
            a.altitude_ft.value_or(0)>s.ground_altitude_ft.value_or(350)+150);
        const bool departure=s.ground_since&&utc-s.ground_since>=90&&airborne;
        if(s.id.empty()||s.aircraft.callsign!=a.callsign||utc-s.seen>1800||departure){
            if(!s.id.empty()){fallback_.forget(a.callsign);negative_.erase(a.callsign);}
            s={};s.started=utc;s.id=a.icao24+":"+a.callsign+":"+std::to_string(utc);dirty_=true;++revision_;
        }
        if(grounded){if(!s.ground_since)s.ground_since=utc;if(a.altitude_ft)s.ground_altitude_ft=a.altitude_ft;}
        else if(airborne){s.ground_since=0;s.ground_altitude_ft.reset();}
        s.aircraft=std::move(a);s.seen=utc;s.visible=true;
        if(s.route&&!route_plausible(*s.route,s.aircraft)){s.route.reset();s.retry=0;s.local_checked=false;dirty_=true;++revision_;}
    }
    for(auto it=negative_.begin();it!=negative_.end();)if(it->second<=utc)it=negative_.erase(it);else ++it;
    if(online)work();
    health_.visible=health_.available=health_.queue=0;
    for(const auto& item:sessions_)if(item.second.visible){++health_.visible;if(item.second.route)++health_.available;else if(!negative_.count(item.second.aircraft.callsign))++health_.queue;}
    if(now>=next_save_&&(!sessions_.empty()||dirty_))save();
}
void RouteEnrichment::work(){
    if(active_.empty()){
        if(now_<next_request_)return;
        auto best=sessions_.end();
        for(auto it=sessions_.begin();it!=sessions_.end();++it){auto& s=it->second;
            if(!s.visible||s.route||s.retry>now_||negative_.count(s.aircraft.callsign))continue;
            if(best==sessions_.end()||s.aircraft.callsign==selected_||s.started<best->second.started)best=it;
            if(s.aircraft.callsign==selected_)break;
        }
        if(best==sessions_.end())return;
        active_=best->first;pending_=true;
    }
    auto it=sessions_.find(active_);if(it==sessions_.end()){active_.clear();pending_=false;return;}auto& s=it->second;
    if(!s.local_checked){s.local_checked=true;if(auto route=local_.lookup(s.aircraft.callsign)){
        accept(s,std::move(*route));if(s.route){++health_.local_hits;active_.clear();pending_=false;return;}
    }}
    std::optional<Route> route;
    if(!s.fallback&&now_<vrs_retry_after_){s.fallback=true;s.failures=std::max(1u,s.failures);}
    if(!s.fallback){
        const auto reply=http_.get_background(vrs_route_url(s.aircraft.callsign),16384);
        if(reply.pending)return;
        if(reply.cancelled){active_.clear();pending_=false;return;}
        if(reply.status==404||(reply.status==200&&reply.error.empty()))vrs_failures_=0;
        else{
            vrs_failures_=std::min(6u,vrs_failures_+1);
            vrs_retry_after_=now_+std::max<Millis>(std::min(reply.retry_after_seconds,3600u)*1000ull,std::min<Millis>(3600000,15000ull<<vrs_failures_));
        }
        if(reply.status==200&&reply.error.empty())route=parse_vrs_route(reply.body,s.aircraft.callsign);
        if(route){accept(s,std::move(*route));if(s.route){++health_.online_hits;active_.clear();pending_=false;next_request_=now_+1500;return;}}
        if(reply.status!=404){++health_.failures;++s.failures;}
        s.fallback=true;
    }
    fallback_.begin(now_,[]{return true;});route=fallback_.lookup(s.aircraft.callsign);
    if(fallback_.pending())return;
    if(route){route->source="adsbdb";route->confidence="estimated";accept(s,std::move(*route));++health_.fallbacks;}
    if(!s.route){
        if(fallback_.incomplete()||s.failures){s.failures=std::min(s.failures+1,8u);s.retry=now_+std::min<Millis>(3600000,15000ull<<s.failures);}
        else {if(negative_.size()>=limit_)negative_.erase(negative_.begin());negative_[s.aircraft.callsign]=utc_+21600;dirty_=true;}
    }
    s.fallback=false;active_.clear();pending_=false;next_request_=now_+1500;
}
std::optional<Route> RouteEnrichment::cached(const std::string& raw,Millis)const{
    const auto id=normalize_route_callsign(raw);const Session* found=nullptr;
    for(const auto& item:sessions_)if(item.second.aircraft.callsign==id&&item.second.visible){
        if(found&&found->id!=item.second.id)return {};found=&item.second;
    }
    if(found&&found->route){++health_.cache_hits;return found->route;}
    return {};
}
std::optional<Route> RouteEnrichment::lookup(const std::string& id){return cached(id,now_);}
}
