#include "planeslate/flarm.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace planeslate {
namespace {
constexpr Millis fix_lifetime=10000,contact_lifetime=30000;
constexpr double metres_to_feet=1/0.3048;

std::optional<unsigned> integer(std::string_view text,int base=10){
    if(text.empty())return {};
    unsigned value=0;
    const auto result=std::from_chars(text.data(),text.data()+text.size(),value,base);
    if(result.ec!=std::errc{}||result.ptr!=text.data()+text.size())return {};
    return value;
}
std::optional<double> decimal(std::string_view text){
    if(text.empty()||text.size()>20||text.find_first_not_of("+-0123456789.")!=std::string_view::npos)return {};
    const std::string copy(text);
    char* end=nullptr;
    const auto value=std::strtod(copy.c_str(),&end);
    if(end!=copy.c_str()+copy.size()||!std::isfinite(value))return {};
    return value;
}
std::optional<double> coordinate(std::string_view text,std::string_view hemisphere,unsigned degrees){
    if(text.size()<degrees+2||hemisphere.size()!=1)return {};
    const auto d=integer(text.substr(0,degrees));
    const auto minutes=decimal(text.substr(degrees));
    const char positive=degrees==2?'N':'E',negative=degrees==2?'S':'W';
    if(!d||!minutes||*minutes<0||*minutes>=60||(hemisphere.front()!=positive&&hemisphere.front()!=negative))return {};
    return (*d+*minutes/60)*(hemisphere.front()==positive?1:-1);
}
Position offset_wgs84(Position fix,double north,double east){
    // Convert the receiver's local east/north tangent plane back to WGS84.
    constexpr double rad=3.14159265358979323846/180;
    constexpr double major=6378137,minor=6356752.314245;
    constexpr double e2=1-minor*minor/(major*major),ep2=major*major/(minor*minor)-1;
    const auto lat=fix.latitude*rad,lon=fix.longitude*rad;
    const auto sl=std::sin(lat),cl=std::cos(lat),so=std::sin(lon),co=std::cos(lon);
    const auto normal=major/std::sqrt(1-e2*sl*sl);
    const auto x=(normal*cl-north*sl)*co-east*so;
    const auto y=(normal*cl-north*sl)*so+east*co;
    const auto z=(normal*(1-e2))*sl+north*cl;
    const auto p=std::hypot(x,y),theta=std::atan2(z*major,p*minor);
    return {std::atan2(z+ep2*minor*std::pow(std::sin(theta),3),
                       p-e2*major*std::pow(std::cos(theta),3))/rad,std::atan2(y,x)/rad};
}
std::string contact_key(std::string id,unsigned type){
    if(type>2||!valid_icao24(id))return {};
    for(auto& c:id)if(c>='A'&&c<='F')c+=32;
    if(id=="000000")return {};
    return (type==1?"ogn-icao:":type==2?"ogn-flarm:":"flarm-random:")+id;
}
struct RelativeContact {
    std::string key;
    std::optional<double> north,east,vertical,track,speed,climb,rssi;
    std::optional<unsigned> category,alarm,radio_source;
    std::optional<bool> no_track;
};
Aircraft absolute_contact(const RelativeContact& contact,Position position,std::optional<double> altitude,Millis at){
    Aircraft result;
    result.icao24=contact.key;
    if(result.icao24.rfind("ogn-icao:",0)==0)result.ogn_verified_icao=result.icao24.substr(9);
    result.position_source=AircraftSource::flarm;
    result.traffic_sources=traffic_local_flarm;
    result.ogn_category=contact.category.value_or(0);
    constexpr const char* types[]={"","Glider","Tow plane","Rotorcraft","Parachute","Drop plane","Hang glider",
        "Paraglider","Powered aircraft","Jet aircraft","Unknown","Balloon","Airship","UAV","","Static object"};
    if(result.ogn_category<16)result.ogn_model=types[result.ogn_category];
    result.flarm_alarm=contact.alarm;
    result.flarm_radio_source=contact.radio_source;
    result.flarm_rssi=contact.rssi;
    result.flarm_no_track=contact.no_track;
    if(contact.no_track.value_or(false)||result.ogn_category>=15||
       !contact.north||!contact.east||std::hypot(*contact.north,*contact.east)>250000)return result;
    const auto projected=offset_wgs84(position,*contact.north,*contact.east);
    if(!valid_position(projected))return result;
    result.position=projected;
    if(contact.vertical&&altitude&&std::abs(*contact.vertical)<=30000)
        result.altitude_ft=result.geometric_altitude_ft=(*altitude+*contact.vertical)*metres_to_feet;
    if(contact.track&&*contact.track>=0&&*contact.track<360)result.heading_degrees=contact.track;
    if(contact.speed&&*contact.speed>=0&&*contact.speed<=1500)result.speed_kt=*contact.speed*3600/1852;
    if(contact.climb&&std::abs(*contact.climb)<=300)result.vertical_rate_fpm=*contact.climb*metres_to_feet*60;
    result.vertical_rate_geometric=result.vertical_rate_fpm.has_value();
    result.observed_at=result.position_age_reference=at;
    result.position_seen_seconds=0;
    return result;
}
}

void FlarmTraffic::update(Aircraft aircraft){
    if(aircraft.icao24.empty())return;
    const auto same=std::find_if(tracks_.begin(),tracks_.end(),[&](const auto& old){return old.icao24==aircraft.icao24;});
    if(aircraft.flarm_no_track.value_or(false)||aircraft.ogn_category==15){
        if(same!=tracks_.end())tracks_.erase(same);
        return;
    }
    if(!aircraft.position)return;
    if(same!=tracks_.end()){
        if(aircraft.observed_at>same->observed_at)*same=std::move(aircraft);
    }else if(tracks_.size()<64)tracks_.push_back(std::move(aircraft));
    else *std::min_element(tracks_.begin(),tracks_.end(),[](const auto& a,const auto& b){return a.observed_at<b.observed_at;})=std::move(aircraft);
}

void FlarmTraffic::nmea(std::string_view sentence,Millis now){
    if(sentence.empty()||sentence.size()>160||sentence.front()!='$')return;
    sentence.remove_prefix(1);
    const auto star=sentence.find('*');
    if(star!=std::string_view::npos){
        if(sentence.size()-star!=3)return;
        unsigned checksum=0;
        for(char c:sentence.substr(0,star))checksum^=static_cast<unsigned char>(c);
        if(integer(sentence.substr(star+1),16)!=checksum)return;
        sentence=sentence.substr(0,star);
    }
    std::array<std::string_view,20> fields{};
    unsigned count=0;
    while(count<fields.size()){
        const auto comma=sentence.find(',');
        fields[count++]=sentence.substr(0,comma);
        if(comma==std::string_view::npos)break;
        sentence.remove_prefix(comma+1);
    }
    const auto name=fields[0];
    const bool gga=name.size()==5&&name.substr(2)=="GGA";
    const bool rmc=name.size()==5&&name.substr(2)=="RMC";
    if(gga||rmc){
        if(count<(gga?11:10))return;
        const auto quality=integer(fields[6]).value_or(0);
        if(gga?(quality==0||quality>5):fields[2]!="A"){
            fix_.reset();gps_stamp_.reset();gga_altitude_.reset();return;
        }
        const auto stamp=decimal(fields[1]);
        if(!stamp||*stamp<0||*stamp>=240000)return;
        const auto hhmmss=static_cast<unsigned>(*stamp);
        if(hhmmss/100%100>=60||hhmmss%100>=60)return;
        const unsigned start=gga?2:3;
        const auto lat=coordinate(fields[start],fields[start+1],2);
        const auto lon=coordinate(fields[start+2],fields[start+3],3);
        if(!lat||!lon||!valid_position({*lat,*lon})){fix_.reset();gga_altitude_.reset();return;}
        if(!gps_stamp_||*stamp!=*gps_stamp_){gps_stamp_=stamp;gps_at_=now;}
        if(gga){
            gga_altitude_=fields[10]=="M"?decimal(fields[9]):std::nullopt;
            gga_at_=gps_at_;
        }
        const auto altitude=now>=gga_at_&&now-gga_at_<fix_lifetime?gga_altitude_:std::nullopt;
        fix_=Fix{{*lat,*lon},altitude,gps_at_};
    }else if(name=="PFLAU"&&count>=6){
        alarm_=integer(fields[5]);
        if(integer(fields[3])==0){fix_.reset();gps_stamp_.reset();gga_altitude_.reset();}
    }else if(name=="PFLAA"&&count>=12){
        const auto id_type=integer(fields[5]);
        if(!id_type)return;
        RelativeContact c;
        c.key=contact_key(std::string(fields[6]),*id_type);
        c.north=decimal(fields[2]);c.east=decimal(fields[3]);c.vertical=decimal(fields[4]);
        c.track=decimal(fields[7]);c.speed=decimal(fields[9]);c.climb=decimal(fields[10]);c.category=integer(fields[11],16);
        c.alarm=integer(fields[1]);c.radio_source=integer(fields[13]);c.rssi=decimal(fields[14]);
        if(const auto privacy=integer(fields[12]);privacy&&*privacy<=1)c.no_track=*privacy!=0;
        if(c.no_track.value_or(false)){Aircraft withheld;withheld.icao24=c.key;withheld.flarm_no_track=true;update(std::move(withheld));}
        else if(fix_&&now>=fix_->at&&now-fix_->at<fix_lifetime)
            update(absolute_contact(c,fix_->position,fix_->altitude_m,now));
    }
}

bool FlarmTraffic::hub(const std::string& navigation,const std::string& aircraft,Millis now,std::int64_t utc){
    detail::BudgetAllocator budget(96*1024);
    JsonDocument nav(&budget),rows(&budget);
    if(!detail::parse(nav,navigation)||!detail::parse(rows,aircraft)||!rows.is<JsonObjectConst>())return false;
    const auto lat=detail::number(nav["latitude"]),lon=detail::number(nav["longitude"]);
    if(!nav["fix_valid"].is<bool>()||!nav["fix_valid"].as<bool>()||!lat||!lon||
       !valid_position({*lat,*lon})||!nav["heartbeat_counter"].is<unsigned>()){
        tracks_.clear();
        return false;
    }
    const auto time=nav["time_epoch"].as<std::int64_t>();
    if(time>0&&utc>=1704067200&&(time>utc+5||utc-time>10)){tracks_.clear();return false;}
    const auto heartbeat=nav["heartbeat_counter"].as<unsigned>();
    if(!hub_heartbeat_||heartbeat!=*hub_heartbeat_){
        if(hub_heartbeat_&&heartbeat<*hub_heartbeat_)tracks_.clear();
        hub_heartbeat_=heartbeat;
        hub_advanced_=now;
    }
    if(now-hub_advanced_>=fix_lifetime){tracks_.clear();return false;}
    const auto altitude=detail::number(nav["alt_egm96"]);
    for(JsonPairConst pair:rows.as<JsonObjectConst>()){
        const auto row=pair.value();
        if(!row["id_type"].is<unsigned>()||!row["id"].is<const char*>())continue;
        RelativeContact c;
        c.key=contact_key(row["id"].as<std::string>(),row["id_type"].as<unsigned>());
        if(row["no_track"].is<bool>())c.no_track=row["no_track"].as<bool>();
        if(c.no_track.value_or(false)){Aircraft withheld;withheld.icao24=c.key;withheld.flarm_no_track=true;update(std::move(withheld));continue;}
        if(!row["heartbeat_counter"].is<unsigned>())continue;
        const auto target_heartbeat=row["heartbeat_counter"].as<unsigned>();
        if(target_heartbeat>heartbeat||heartbeat-target_heartbeat>3)continue;
        const auto age=static_cast<Millis>(heartbeat-target_heartbeat)*1000;
        if(age>hub_advanced_)continue;
        c.north=detail::number(row["relative_north"]);c.east=detail::number(row["relative_east"]);
        c.vertical=detail::number(row["relative_vertical"]);c.track=detail::number(row["track_deg"]);
        c.speed=detail::number(row["groundspeed"]);c.climb=detail::number(row["climbrate"]);c.rssi=detail::number(row["rssi"]);
        if(row["acft_type"].is<unsigned>())c.category=row["acft_type"].as<unsigned>();
        if(row["alarm_level"].is<unsigned>())c.alarm=row["alarm_level"].as<unsigned>();
        if(row["source"].is<unsigned>())c.radio_source=row["source"].as<unsigned>();
        update(absolute_contact(c,{*lat,*lon},altitude,hub_advanced_-age));
    }
    return true;
}

std::vector<Aircraft> FlarmTraffic::snapshot(Millis now)const{
    std::vector<Aircraft> result;
    for(const auto& a:tracks_)if(a.observed_at&&now>=*a.observed_at&&now-*a.observed_at<contact_lifetime){
        result.push_back(a);
        result.back().seen_seconds=(now-*a.observed_at)/1000.;
    }
    return result;
}
}
