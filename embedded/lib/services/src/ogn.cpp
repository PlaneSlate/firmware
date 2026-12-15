#include "planeslate/ogn.hpp"
#include "planeslate/reference_mappings.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>

namespace planeslate {
namespace {
constexpr std::string_view login_name="PLNSLT";
bool starts(std::string_view s,std::string_view prefix){return s.substr(0,prefix.size())==prefix;}
bool ends(std::string_view s,std::string_view suffix){return s.size()>=suffix.size()&&s.substr(s.size()-suffix.size())==suffix;}
std::optional<unsigned> number(std::string_view s,unsigned base=10){
    if(s.empty()||s.size()>8)return {};
    unsigned value=0;
    for(char c:s){
        const unsigned digit=c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:99;
        if(digit>=base)return {};
        value=value*base+digit;
    }
    return value;
}
std::optional<double> coordinate(std::string_view s,unsigned degrees,char positive,char negative){
    if(s.size()!=degrees+6||s[degrees+2]!='.')return {};
    auto d=number(s.substr(0,degrees)),m=number(s.substr(degrees,2)),f=number(s.substr(degrees+3,2));
    if(!d||!m||!f||*m>=60||(s.back()!=positive&&s.back()!=negative))return {};
    return (*d+(*m+*f/100.)/60.)*(s.back()==positive?1:-1);
}
char namespace_letter(unsigned type){
    constexpr char types[]={'?','I','F','O'};
    return types[type&3];
}
std::string hex_key(unsigned value,unsigned width){
    char text[12];std::snprintf(text,sizeof(text),"%0*x",int(width),value);return text;
}
bool printable(std::string_view s){
    return std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32||c==127;});
}
}
const char* ogn_connection_name(OgnConnection value){
    switch(value){
        case OgnConnection::disabled:return "disabled";
        case OgnConnection::disconnected:return "disconnected";
        case OgnConnection::connecting:return "connecting";
        case OgnConnection::connected:return "connected";
        case OgnConnection::error:return "error";
    }
    return "error";
}
std::string ogn_login(Position home,unsigned radius){
    if(!valid_position(home)||radius<25||radius>250||radius%25)return {};
    char line[100];
    const int n=std::snprintf(line,sizeof(line),"user %s pass -1 vers PlaneSlate 1.0 filter r/%.6f/%.6f/%u\r\n",login_name.data(),home.latitude,home.longitude,radius);
    return n>0&&static_cast<std::size_t>(n)<sizeof(line)?std::string(line,n):std::string{};
}
bool ogn_login_accepted(std::string_view line){
    if(!starts(line,"# logresp PLNSLT "))return false;
    line.remove_prefix(17);
    return starts(line,"unverified,")||starts(line,"verified,");
}
Millis ogn_retry_delay(unsigned attempts,unsigned random){
    const unsigned delay=std::min(300000u,5000u<<std::min(attempts,6u));
    return delay+random%(delay/4+1);
}
OgnLines::Result OgnLines::push(char c){
    if(finished_)clear();
    if(c=='\n'){
        finished_=true;
        if(length_&&buffer_[length_-1]=='\r')--length_;
        return overflow_?Result::overflow:Result::line;
    }
    if(length_<buffer_.size()&&!overflow_)buffer_[length_++]=c;
    else overflow_=true;
    return Result::pending;
}
OgnParse parse_ogn(std::string_view line,std::int64_t utc,OgnPacket& out){
    out={};
    if(line.empty()||line.front()=='#')return OgnParse::ignored;
    const auto gt=line.find('>'),colon=line.find(':');
    if(gt==std::string_view::npos||colon==std::string_view::npos||colon<=gt)return OgnParse::invalid;
    const auto path=line.substr(gt+1,colon-gt-1);
    const auto dst=path.substr(0,path.find(','));
    if(dst!="APRS"&&dst!="OGFLR"&&dst!="OGFLR6"&&dst!="OGFLR7"&&dst!="OGNTRK"&&dst!="OGNFLR"&&dst!="OGADSL"&&dst!="OGNFNT")return OgnParse::ignored;
    out.protocol=dst;
    auto body=line.substr(colon+1);
    if(body.empty()||(body.front()!='/'&&body.front()!='@'))return OgnParse::ignored;
    // A standard OGN aircraft beacon carries an id word. Station positions do not.
    if(body.find(" id")==std::string_view::npos)return OgnParse::ignored;
    if(body.size()<27||body[7]!='h'||utc<1704067200)return OgnParse::invalid;
    auto h=number(body.substr(1,2)),m=number(body.substr(3,2)),sec=number(body.substr(5,2));
    auto lat=coordinate(body.substr(8,8),2,'N','S'),lon=coordinate(body.substr(17,9),3,'E','W');
    if(!h||!m||!sec||*h>23||*m>59||*sec>59||!lat||!lon||!valid_position({*lat,*lon}))return OgnParse::invalid;
    out.position={*lat,*lon};
    out.utc=utc-utc%86400+*h*3600+*m*60+*sec;
    if(out.utc-utc>43200)out.utc-=86400;
    if(utc-out.utc>43200)out.utc+=86400;
    if(out.utc>utc+5||utc-out.utc>=180)return OgnParse::ignored;
    const auto last_comma=path.rfind(',');
    if(last_comma!=std::string_view::npos&&path.size()-last_comma<=17&&last_comma>=4&&
       path.substr(last_comma-4,3)==",qA")out.receiver=path.substr(last_comma+1);
    body.remove_prefix(27);
    if(body.size()>=7&&body[3]=='/'){
        auto course=number(body.substr(0,3)),speed=number(body.substr(4,3));
        if(course&&*course<=360)out.track=*course%360;
        if(speed)out.speed_kt=*speed;
        body.remove_prefix(7);
    }
    if(starts(body,"/A=")&&body.size()>=9){
        const auto value=body.substr(3,6);
        const bool negative=value.front()=='-';
        if(auto altitude=number(negative?value.substr(1):value))out.altitude_ft=negative?-double(*altitude):double(*altitude);
        body.remove_prefix(9);
    }
    while(!body.empty()){
        if(body.front()==' '){body.remove_prefix(1);continue;}
        const auto end=body.find(' ');
        const auto token=body.substr(0,end);
        if(starts(token,"id")){
            if(out.key||token.size()!=10)return OgnParse::invalid;
            auto flags=number(token.substr(2,2),16),id=number(token.substr(4),16);
            if(!flags||!id||!*id)return OgnParse::invalid;
            if((*flags&3)==0)return OgnParse::ignored;
            out.key=(std::uint32_t(namespace_letter(*flags))<<24)|*id;
            out.flarm_beacon=starts(dst,"OGFLR")||dst=="OGNFLR"||
                (dst=="APRS"&&namespace_letter(*flags)=='F');
            out.category=(*flags>>2)&15;
            if(out.category==15)return OgnParse::ignored;
            out.withheld=(*flags&0xc0)!=0;
        }else if(ends(token,"fpm")&&token.size()>=5){
            const auto value=token.substr(0,token.size()-3);
            if(value.front()=='+'||value.front()=='-')
                if(auto climb=number(value.substr(1));climb&&*climb<=30000)out.climb_fpm=value.front()=='-'?-double(*climb):double(*climb);
        }
        if(end==std::string_view::npos)break;
        body.remove_prefix(end+1);
    }
    return out.key?OgnParse::position:OgnParse::invalid;
}

namespace {
constexpr std::size_t ogn_directory_text_limit=1600000;
}
#if defined(PLANESLATE_MICRO_480)
bool OgnDirectory::reserve_text(std::size_t required){
    if(required<=text_capacity_)return true;
    if(required>ogn_directory_text_limit)return false;
    // XIP occupies part of PSRAM. Keep space available for the currently
    // active directory while its replacement is streamed and validated.
    const auto capacity=std::min(ogn_directory_text_limit,
        std::max({required,text_capacity_*2,std::size_t{65536}}));
#if defined(ARDUINO_ARCH_ESP32)
    auto* data=static_cast<char*>(heap_caps_realloc(text_.get(),capacity,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
#else
    auto* data=static_cast<char*>(std::realloc(text_.get(),capacity));
#endif
    if(!data)return false;
    text_.release();
    text_.reset(data);
    text_capacity_=capacity;
    return true;
}
#endif
bool OgnDirectory::allocate(){
    if(entries_&&text_)return true;
    constexpr auto entries_bytes=60000*sizeof(Entry);
#if defined(ARDUINO_ARCH_ESP32)
    entries_.reset(static_cast<Entry*>(heap_caps_malloc(entries_bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)));
#if !defined(PLANESLATE_MICRO_480)
    text_.reset(static_cast<char*>(heap_caps_malloc(ogn_directory_text_limit,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)));
#endif
#else
    entries_.reset(static_cast<Entry*>(std::malloc(entries_bytes)));
#if !defined(PLANESLATE_MICRO_480)
    text_.reset(static_cast<char*>(std::malloc(ogn_directory_text_limit)));
#endif
#endif
#if defined(PLANESLATE_MICRO_480)
    return entries_&&reserve_text(1);
#else
    return entries_&&text_;
#endif
}
bool OgnDirectory::line(std::string_view row){
    if(!allocate())return false;
    if(!header_){
        header_=row=="#DEVICE_TYPE,DEVICE_ID,AIRCRAFT_MODEL,REGISTRATION,CN,TRACKED,IDENTIFIED";
        return header_;
    }
    if(row.empty())return true;
    if(++rows_>60000)return false;
    std::array<std::string_view,7> fields{};
    for(auto& field:fields){
        if(row.size()<2||row.front()!='\'')return false;
        row.remove_prefix(1);
        auto end=row.find("',");
        if(&field==&fields.back())end=row.size()&&row.back()=='\''?row.size()-1:std::string_view::npos;
        if(end==std::string_view::npos)return false;
        field=row.substr(0,end);
        row.remove_prefix(end+(&field==&fields.back()?1:2));
    }
    if(!row.empty()||fields[0].size()!=1||std::string_view("FIO").find(fields[0][0])==std::string_view::npos||
       fields[1].size()!=6||(fields[5]!="Y"&&fields[5]!="N")||(fields[6]!="Y"&&fields[6]!="N"))return false;
    const auto id=number(fields[1],16);
    if(!id)return false;
    const auto key=(std::uint32_t(fields[0][0])<<24)|*id;
    // Keep explicit opt-outs in the index, without identifying metadata.
    unsigned offset=Entry::tracking_disabled;
    if(fields[5]=="Y"){
        offset=0;
        if(fields[6]=="Y"){
#if defined(PLANESLATE_MICRO_480)
            if(!reserve_text(text_size_+124))return false;
#else
            if(text_size_+124>ogn_directory_text_limit)return false;
#endif
            offset=static_cast<unsigned>(text_size_)+1;
            constexpr std::array<unsigned,3> maximum{{80,24,12}};
            for(unsigned i=0;i<maximum.size();++i){
                auto value=fields[2+i];
                if(value.size()<=maximum[i]&&printable(value))for(char c:value)text_[text_size_++]=c;
                text_[text_size_++]=0;
            }
        }
    }
    entries_[count_++]={key,offset};
    return true;
}
bool OgnDirectory::finish(){
    if(!header_||!rows_)return false;
    auto* first=entries_.get();
    std::sort(first,first+count_,[](auto a,auto b){return a.key<b.key;});
    for(std::size_t i=1;i<count_;++i)if(entries_[i-1].key==entries_[i].key)return false;
    return true;
}
const OgnDirectory::Entry* OgnDirectory::find(std::uint32_t key)const{
    if(!count_)return nullptr;
    auto* first=entries_.get();
    auto found=std::lower_bound(first,first+count_,key,[](auto entry,auto value){return entry.key<value;});
    return found!=first+count_&&found->key==key?found:nullptr;
}
void OgnDirectory::identify(const Entry& entry,Aircraft& a)const{
    if(!entry.identifiable())return;
    auto at=text_.get()+entry.offset-1;
    a.ogn_model=at;at+=a.ogn_model.size()+1;
    a.registration=at;at+=a.registration.size()+1;
    a.ogn_competition=at;
}
void OgnTracks::ingest(const OgnPacket& p,const OgnDirectory& directory,Position home,const OgnSettings& settings,Millis now,std::int64_t utc){
    if(!p.key)return;
    auto at=std::find_if(slots_.begin(),slots_.end(),[&](const auto& slot){return slot.packet.key==p.key;});
    const bool glider=p.category==1||p.category==2||p.category==6||p.category==7;
    const auto distance=distance_km(home,p.position);
    const auto* permission=directory.find(p.key);
    if(!settings.enabled||p.withheld||p.category==15||(permission?!permission->trackable():!p.flarm_beacon)||!std::isfinite(distance)||distance>settings.radius||
       (glider?!settings.gliders:!settings.other)){
        if(at!=slots_.end())*at={};
        return;
    }
    if(p.utc>utc+5||utc-p.utc>=180)return;
    if(at!=slots_.end()&&p.utc<=at->packet.utc){
        if(p.utc==at->packet.utc)at->packet.sources|=p.sources;
        return;
    }
    const auto age=static_cast<Millis>(std::max<std::int64_t>(0,utc-p.utc))*1000;
    if(age>now)return;
    if(at==slots_.end()){
        at=std::min_element(slots_.begin(),slots_.end(),[](const auto& a,const auto& b){
            return (a.packet.key?a.at:0)<(b.packet.key?b.at:0);
        });
        serial_=serial_%0xffffff+1;
        at->serial=serial_;
    }
    at->packet=p;
    at->packet.receiver={};
    at->packet.protocol={};
    at->receiver.fill(0);
    at->protocol.fill(0);
    if(permission&&permission->identifiable()&&p.receiver.size()<at->receiver.size())
        std::copy(p.receiver.begin(),p.receiver.end(),at->receiver.begin());
    if(p.protocol.size()<at->protocol.size())
        std::copy(p.protocol.begin(),p.protocol.end(),at->protocol.begin());
    at->at=now-age;
}
std::vector<Aircraft> OgnTracks::snapshot(const OgnDirectory& directory,Millis now){
    std::vector<Aircraft> out;
    for(auto& slot:slots_){
        if(!slot.packet.key)continue;
        const auto& p=slot.packet;
        const auto* permission=directory.find(p.key);
        if((permission?!permission->trackable():!p.flarm_beacon)||now<slot.at||now-slot.at>=ogn_expiry){slot={};continue;}
        Aircraft a;
        const bool identified=permission&&permission->identifiable();
        const char ns=static_cast<char>(p.key>>24);
        a.icao24=identified?std::string(ns=='F'?"ogn-flarm:":ns=='I'?"ogn-icao:":"ogn-tracker:")+hex_key(p.key&0xffffff,6):
            "ogn-anon:"+hex_key(slot.serial,8);
        if(identified&&ns=='I')a.ogn_verified_icao=hex_key(p.key&0xffffff,6);
        if(identified)directory.identify(*permission,a);
        auto code=a.ogn_model;
        for(auto& c:code)if(c>='a'&&c<='z')c-=32;
        if(type_mapping(reference::mappings,code))a.type_icao=std::move(code);
        a.ogn_category=p.category;
        a.position_source=AircraftSource::ogn;
        a.traffic_sources=p.sources;
        a.receiver_message_type=slot.protocol.data();
        if(identified)a.receiver_station=slot.receiver.data();
        a.ogn_position_utc=p.utc;
        a.position=p.position;
        a.altitude_ft=a.geometric_altitude_ft=p.altitude_ft;
        a.speed_kt=p.speed_kt;a.heading_degrees=p.track;a.vertical_rate_fpm=p.climb_fpm;
        a.position_age_reference=slot.at;a.position_seen_seconds=0;
        a.seen_seconds=(now-slot.at)/1000.;
        a.observed_at=slot.at;
        out.push_back(std::move(a));
    }
    return out;
}
std::uint32_t ogn_directory_key(std::string_view key){
    const char type=starts(key,"ogn-flarm:")?'F':starts(key,"ogn-icao:")?'I':starts(key,"ogn-tracker:")?'O':0;
    const auto colon=key.find(':');
    if(!type||colon==std::string_view::npos||key.size()-colon!=7)return 0;
    const auto id=number(key.substr(colon+1),16);
    return id&&*id?(std::uint32_t(type)<<24)|*id:0;
}
void combine_flarm(std::vector<Aircraft>& traffic,std::vector<Aircraft> local){
    for(auto& contact:local){
        const auto existing=std::find_if(traffic.begin(),traffic.end(),[&](const auto& a){return a.icao24==contact.icao24;});
        if(existing==traffic.end()){traffic.push_back(std::move(contact));continue;}
        const unsigned sources=existing->traffic_sources|contact.traffic_sources;
        if(contact.observed_at>=existing->observed_at){
            contact.registration=existing->registration;
            if(!existing->ogn_model.empty())contact.ogn_model=existing->ogn_model;
            contact.ogn_competition=existing->ogn_competition;
            contact.type_icao=existing->type_icao;
            contact.receiver_station=existing->receiver_station;
            *existing=std::move(contact);
        }
        existing->traffic_sources=sources;
    }
}
void merge_ogn(std::vector<PositionedAircraft>& population,const std::vector<Aircraft>& ogn,Position home,unsigned radius,bool merge,Millis now,bool prefer_flarm){
    for(const auto& a:ogn){
        if(!a.position||!a.observed_at||now<*a.observed_at||now-*a.observed_at>=ogn_expiry)continue;
        const auto distance=distance_km(home,*a.position);
        if(!std::isfinite(distance)||distance>radius)continue;
        if(merge&&!a.ogn_verified_icao.empty()){
            auto same=std::find_if(population.begin(),population.end(),[&](const auto& p){return p.aircraft.icao24==a.ogn_verified_icao;});
            if(same!=population.end()&&
               (a.registration.empty()||same->aircraft.registration.empty()||a.registration==same->aircraft.registration)){
                const auto adsb_at=same->aircraft.observed_at;
                const bool adsb_fresh=adsb_at&&now>=*adsb_at&&now-*adsb_at<ogn_fresh;
                if((prefer_flarm||!adsb_fresh)&&now-*a.observed_at<ogn_fresh){
                    auto replacement=a;
                    replacement.adsb_observed_at=adsb_at;
                    replacement.traffic_sources|=same->aircraft.traffic_sources|traffic_adsb;
                    if(replacement.callsign.empty())replacement.callsign=same->aircraft.callsign;
                    if(replacement.registration.empty())replacement.registration=same->aircraft.registration;
                    if(replacement.type_icao.empty())replacement.type_icao=same->aircraft.type_icao;
                    *same={std::move(replacement),distance,bearing_degrees(home,*a.position)};
                }else{
                    same->aircraft.ogn_position_utc=a.ogn_position_utc;
                    same->aircraft.adsb_observed_at=adsb_at;
                    same->aircraft.traffic_sources|=a.traffic_sources|traffic_adsb;
                    same->aircraft.flarm_alarm=a.flarm_alarm;
                    same->aircraft.flarm_radio_source=a.flarm_radio_source;
                    same->aircraft.flarm_rssi=a.flarm_rssi;
                    same->aircraft.flarm_no_track=a.flarm_no_track;
                    same->aircraft.receiver_station=a.receiver_station;
                }
                continue;
            }
        }
        if(population.size()<max_aircraft)population.push_back({a,distance,bearing_degrees(home,*a.position)});
    }
    std::sort(population.begin(),population.end(),[](const auto& a,const auto& b){
        return a.distance==b.distance?a.aircraft.icao24<b.aircraft.icao24:a.distance<b.distance;
    });
}
}
