#include "planeslate/airport_map.hpp"
#include <ArduinoJson.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <string_view>
namespace planeslate {
namespace {
constexpr std::size_t max_png=2*1024*1024;
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS) || !defined(ARDUINO_ARCH_ESP32)
struct OfflineRunway {
    char airport[5],ref[8];
    std::int32_t lat1,lon1,lat2,lon2;
};
#include "airport_runways.inc.hpp"
#endif
bool code(const std::string& s){return s.size()==4&&s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;}
bool hash(const std::string& s){return s.size()==64&&s.find_first_not_of("abcdef0123456789")==std::string::npos;}
std::optional<unsigned> runway_heading(std::string_view end){
    if(end.size()<2||end.size()>3||end[0]<'0'||end[0]>'3'||end[1]<'0'||end[1]>'9'||
       (end.size()==3&&end[2]!='L'&&end[2]!='C'&&end[2]!='R'))return {};
    const unsigned number=(end[0]-'0')*10+end[1]-'0';
    if(!number||number>36)return {};
    return number*10;
}
std::string runway_end(const std::string& ref,double track){
    const auto separator=ref.find('/');
    if(separator==std::string::npos)return ref;
    const std::string_view pair(ref);
    auto first=pair.substr(0,separator),second=pair.substr(separator+1);
    const auto trim=[](std::string_view end){
        const auto start=end.find_first_not_of(' ');
        return start==std::string_view::npos?std::string_view{}:end.substr(start,end.find_last_not_of(' ')-start+1);
    };
    first=trim(first);second=trim(second);
    const auto a=runway_heading(first),b=runway_heading(second);
    if(!a||!b||std::abs(int(*a)-int(*b))!=180)return ref;
    const auto error=[&](unsigned heading){return std::abs(std::remainder(track-heading,360.));};
    // Allow for magnetic variation and modest deviations from the centreline.
    if(error(*a)<=45)return std::string(first);
    if(error(*b)<=45)return std::string(second);
    return ref;
}
std::optional<AirportMap> metadata(JsonVariantConst m,const std::string& icao,bool plus,bool dark,bool overlay){
    AirportMap a;a.icao=m["airport_icao"].as<std::string>();a.variant=m["variant"].as<std::string>();a.style=m["style"].as<std::string>();
    a.overlay=overlay;
    if(a.icao!=icao||a.variant!=(plus?"plus":"mini")||a.style!=(overlay?"diagram_overlay":dark?"planeslate_dark":"planeslate_light")||m["projection"]!="EPSG:3857"||!m["rotation_deg"].is<unsigned>()||m["rotation_deg"].as<unsigned>()!=0)return {};
    a.width=m["width"].as<unsigned>();a.height=m["height"].as<unsigned>();a.version=m["asset_version"].as<unsigned>();
    if(!a.version||!a.width||!a.height)return {};
    if(overlay?(a.width>800||a.height>800):(a.width>(plus?1280u:800u)||a.height>(plus?720u:800u)||(!plus&&(a.width!=800||a.height!=800))))return {};
    const auto b=m["rendering_bounds"];a.min_x=b["min_x"].as<double>();a.min_y=b["min_y"].as<double>();a.max_x=b["max_x"].as<double>();a.max_y=b["max_y"].as<double>();
    for(const char* k:{"min_x","min_y","max_x","max_y"})if(!b[k].is<double>()||!std::isfinite(b[k].as<double>())||std::abs(b[k].as<double>())>20100000)return {};
    if(a.max_x<=a.min_x||a.max_y<=a.min_y||a.max_x-a.min_x>240000||a.max_y-a.min_y>240000)return {};
    if(m["runways"].is<JsonArrayConst>()){
        if(m["runways"].size()>128)return {};
        for(auto runway:m["runways"].as<JsonArrayConst>()){
            AirportMap::Runway r;r.ref=runway["ref"].as<std::string>();if(r.ref.size()>24||!runway["points"].is<JsonArrayConst>()||runway["points"].size()>512)return {};
            for(auto p:runway["points"].as<JsonArrayConst>()){
                if(!p.is<JsonArrayConst>()||p.size()!=2||!p[0].is<double>()||!p[1].is<double>())return {};
                const double x=p[0].as<double>(),y=p[1].as<double>();if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0||x>a.width||y>a.height)return {};r.points.push_back({x,y});
            }
            if(r.points.size()>=2&&!r.ref.empty())a.runways.push_back(std::move(r));
        }
    }
    return a;
}
}
std::optional<std::pair<double,double>> AirportMap::project(Position p,bool clip)const{
    if(!valid_position(p)||std::abs(p.latitude)>85.051128||max_x<=min_x||max_y<=min_y)return {};
    constexpr double r=6378137,rad=3.141592653589793/180;
    const double x=r*p.longitude*rad,y=r*std::log(std::tan(3.141592653589793/4+p.latitude*rad/2));
    if(clip&&(x<min_x||x>max_x||y<min_y||y>max_y))return {};
    return std::make_pair((x-min_x)/(max_x-min_x)*width,(max_y-y)/(max_y-min_y)*height);
}

std::shared_ptr<const AirportMap> airport_runway_geometry(const Airport& airport){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS) || !defined(ARDUINO_ARCH_ESP32)
    if(!valid_position(airport.position)||std::abs(airport.position.latitude)>85)return {};
    const auto first=std::lower_bound(std::begin(offline_runways),std::end(offline_runways),airport.icao,
        [](const OfflineRunway& runway,const std::string& code){return runway.airport<code;});
    if(first==std::end(offline_runways)||airport.icao!=first->airport)return {};
    constexpr double earth=6378137,rad=3.14159265358979323846/180;
    const double x=earth*airport.position.longitude*rad;
    const double y=earth*std::asinh(std::tan(airport.position.latitude*rad));
    auto map=std::make_shared<AirportMap>();
    map->icao=airport.icao;
    map->width=map->height=800;
    map->min_x=x-10000;map->max_x=x+10000;
    map->min_y=y-10000;map->max_y=y+10000;
    for(auto runway=first;runway!=std::end(offline_runways)&&airport.icao==runway->airport;++runway){
        const auto a=map->project({runway->lat1/1e6,runway->lon1/1e6});
        const auto b=map->project({runway->lat2/1e6,runway->lon2/1e6});
        if(a&&b)map->runways.push_back({runway->ref,{*a,*b}});
    }
    if(!map->runways.empty())return map;
#else
    (void)airport;
#endif
    return {};
}

AirportAircraft airport_aircraft(const Aircraft& aircraft,const AirportAircraft* previous,const AirportMap* map,Millis now,bool sparse_samples){
    AirportAircraft result;result.aircraft=aircraft;
    const auto reference=aircraft.position_age_reference.value_or(now);
    const auto age=aircraft.position_seen_seconds.value_or(aircraft.seen_seconds.value_or(0));
    if(!aircraft.position||reference>now||!std::isfinite(age)||age<0||age>60)return result;
    const auto elapsed=static_cast<Millis>(age*1000);
    result.position_at=reference>elapsed?reference-elapsed:0;
    if(!airport_position_within(result,now,airport_movement_position_age)||!aircraft.on_ground)return result;
    const bool ground=*aircraft.on_ground;
    result.motion=ground?AirportMotion::ground:AirportMotion::airborne;
    if(ground&&aircraft.speed_kt&&*aircraft.speed_kt>=4)result.motion=AirportMotion::taxiing;
    if(!previous||!previous->position_at||!previous->aircraft.on_ground||!previous->aircraft.position)return result;
    if(previous->transition_at&&result.position_at>=previous->transition_at&&now-previous->transition_at<=12000&&ground==*previous->aircraft.on_ground){
        result.motion=previous->motion;result.transition_at=previous->transition_at;result.runway=previous->runway;return result;
    }
    if(result.position_at==previous->position_at&&ground&&previous->motion==AirportMotion::stopped){
        result.motion=AirportMotion::stopped;return result;
    }
    if(result.position_at<=previous->position_at||result.position_at-previous->position_at>45000||
       aircraft.position_source!=previous->aircraft.position_source)return result;
    const auto distance=distance_km(*aircraft.position,*previous->aircraft.position);
    if(ground&&*previous->aircraft.on_ground&&aircraft.speed_kt.value_or(100)<=2&&previous->aircraft.speed_kt.value_or(100)<=2&&distance<=0.025)
        result.motion=AirportMotion::stopped;
    const auto sample_gap_ms=result.position_at-previous->position_at;
    // Up to 150 m/s between sparse reports, with a hard cap of 4 km.
    const double max_distance=sparse_samples?std::clamp(sample_gap_ms*0.00015,2.,4.):2.;
    if(!map||ground==*previous->aircraft.on_ground||distance<0.06||distance>max_distance||
       std::max(aircraft.speed_kt.value_or(0),previous->aircraft.speed_kt.value_or(0))<45)return result;
    // An airborne report can be outside the chart. The ground report
    // still needs to fall inside it and line up with a known runway.
    const auto a=map->project(*aircraft.position,!sparse_samples||ground);
    const auto b=map->project(*previous->aircraft.position,!sparse_samples||!ground);
    if(!a||!b)return result;
    const auto p=ground?*a:*b;
    constexpr double rad=3.141592653589793/180;
    const auto meters=std::cos(aircraft.position->latitude*rad);
    const auto sx=(map->max_x-map->min_x)/map->width*meters,sy=(map->max_y-map->min_y)/map->height*meters;
    const auto mx=(a->first-b->first)*sx,my=(a->second-b->second)*sy;
    const AirportMap::Runway* closest=nullptr;
    double best=65;
    for(const auto& runway:map->runways)for(unsigned i=1;i<runway.points.size();++i){
        const auto start=runway.points[i-1],end=runway.points[i];
        const auto dx=(end.first-start.first)*sx,dy=(end.second-start.second)*sy;
        const auto length=std::hypot(dx,dy);
        if(length<=0||std::abs(mx*dx+my*dy)<0.82*length*std::hypot(mx,my))continue;
        const auto x=(p.first-start.first)*sx,y=(p.second-start.second)*sy;
        const auto t=std::clamp((x*dx+y*dy)/(length*length),0.,1.);
        const auto offset=std::hypot(x-t*dx,y-t*dy);
        if(offset<=best){best=offset;closest=&runway;}
    }
    if(closest){
        result.motion=ground?AirportMotion::landing:AirportMotion::taking_off;
        result.transition_at=result.position_at;
        result.runway=runway_end(closest->ref,std::atan2(mx,-my)/rad);
    }
    return result;
}
bool fill_airport_movement_route(AirportMovement& movement,const Route& route,const Airport& airport){
    const auto& here=movement.arrival?route.destination:route.origin;
    const auto& here_iata=movement.arrival?route.destination_iata:route.origin_iata;
    if((airport.icao.empty()||here!=airport.icao)&&(airport.iata.empty()||here_iata!=airport.iata))return false;
    const auto& iata=movement.arrival?route.origin_iata:route.destination_iata;
    const auto& icao=movement.arrival?route.origin:route.destination;
    if(!valid_airport_mode_code(iata.empty()?icao:iata))return false;
    movement.other_airport=iata.empty()?icao:iata;
    movement.other_airport_name=movement.arrival?route.origin_name:route.destination_name;
    return true;
}

namespace {
class MapReader final:public Reader {
    std::unique_ptr<Reader> reader_;unsigned offset_,bytes_,at_=0;
public:
    MapReader(std::unique_ptr<Reader> r,unsigned offset,unsigned bytes):reader_(std::move(r)),offset_(offset),bytes_(bytes){}
    bool seek(std::size_t n)override{if(n>bytes_||!reader_->seek(std::size_t(offset_)+n))return false;at_=n;return true;}
    int read(char* p,std::size_t n)override{n=std::min<std::size_t>(n,bytes_-at_);if(!n)return 0;const int count=reader_->read(p,n);if(count<0||unsigned(count)>n)return -1;at_+=count;return count;}
};
class MapFiles final:public Files {
    Files& source_;std::string path_;unsigned offset_,bytes_;
public:
    MapFiles(Files& f,std::string path,unsigned offset,unsigned bytes):source_(f),path_(std::move(path)),offset_(offset),bytes_(bytes){}
    std::unique_ptr<Reader> open(const std::string& path)override{if(path!="airport-map.png")return {};auto r=source_.open(path_);if(!r)return {};auto result=std::make_unique<MapReader>(std::move(r),offset_,bytes_);if(!result->seek(0))return {};return result;}
    Blob read(const std::string&,std::size_t)override{return {ReadStatus::error,{}};}
    bool write_sync(const std::string&,const std::string&)override{return false;}
    bool remove(const std::string&)override{return false;}
    bool list(std::vector<std::string>&)override{return false;}
};
}
std::shared_ptr<const AirportMap> AirportMapCache::get(const Airport& airport,bool plus,bool dark,const std::function<bool()>& current){
    error_.clear();
    const auto unavailable=[&]()->std::shared_ptr<const AirportMap>{cached_.reset();key_.clear();error_="Airport map not available";return {};};
    if((current&&!current())||!code(airport.icao)||airport.maps_json.empty()||airport.maps_json.size()>32768||!safe_relative_path(airport.payload_path))return unavailable();
    JsonDocument doc;if(deserializeJson(doc,airport.maps_json)||!doc["assets"].is<JsonArrayConst>()||doc["variant"]!=(plus?"plus":"mini"))return unavailable();
    const bool overlay=doc["kind"]=="overlay";
    if(doc["assets"].size()!=(overlay?1:2))return unavailable();
    std::optional<AirportMap> selected;JsonVariantConst record;
    for(auto row:doc["assets"].as<JsonArrayConst>())if(auto map=metadata(row,airport.icao,plus,dark,overlay)){if(selected)return unavailable();selected=std::move(map);record=row;}
    if(!selected||selected->version!=doc["version"].as<unsigned>())return unavailable();
    if(overlay){
        selected->source=doc["provenance"]["source"].as<std::string>();
        if(selected->source.empty()||selected->source.size()>1200)return unavailable();
    }
    const auto digest=record["sha256"].as<std::string>();const auto bytes=record["bytes"].as<unsigned>(),offset=record["offset"].as<unsigned>();
    if(!hash(digest)||!bytes||bytes>max_png||offset<airport.payload_start||offset>airport.payload_end||bytes>airport.payload_end-offset)return unavailable();
    const auto key=airport.payload_path+":"+airport.icao+":"+selected->variant+":"+selected->style+":"+std::to_string(selected->version)+":"+digest;
    if(key==key_&&cached_)return cached_;
    MapFiles source(files_,airport.payload_path,offset,bytes);LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="airport-map.png";asset.hash=digest;asset.bytes=bytes;asset.width=selected->width;asset.height=selected->height;
    selected->image=decode_png(source,asset,selected->width,selected->height,current,true);
    if(current&&!current())return {};
    if(!selected->image)return unavailable();
    cached_=std::make_shared<AirportMap>(std::move(*selected));key_=key;return cached_;
}
}
