#include "planeslate/daily_highlights.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
#include <cstdio>
#include <limits>

namespace planeslate {
namespace {
constexpr std::size_t max_visitors=1024, max_store_bytes=384*1024;
constexpr std::time_t finish_after=120, max_position_age=60;
constexpr Millis save_interval=120000;
constexpr double low_flyby_max_height_m=600, low_flyby_max_distance_km=8;

std::string physical_key(const Aircraft& aircraft){
    std::string key;
    for(unsigned char c:aircraft.registration){
        if(c=='-'||c==' '||c=='\t')continue;
        if(c>='a'&&c<='z')c-=32;
        if(!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='+')return "icao:"+aircraft.icao24;
        key+=char(c);
    }
    if(key.size()<2||key=="UNKNOWN"||key=="NONE"||key=="NULL")return "icao:"+aircraft.icao24;
    return "reg:"+key;
}

bool better(const DailyHighlight& a,const DailyHighlight& b){
    if(a.distance_km!=b.distance_km)return a.distance_km<b.distance_km;
    if(a.closest_at!=b.closest_at)return a.closest_at>b.closest_at;
    return a.aircraft.icao24<b.aircraft.icao24;
}
bool valid_day(const std::string& day){
    return day.size()==10&&std::count(day.begin(),day.end(),'-')==2&&day[4]=='-'&&day[7]=='-'&&day.find_first_not_of("0123456789-")==std::string::npos;
}
// Convert a local calendar date to a day number without involving UTC or DST.
int day_number(const std::string& day){
    if(!valid_day(day))return 0;
    const int month=std::stoi(day.substr(5,2)),date=std::stoi(day.substr(8,2));
    int year=std::stoi(day.substr(0,4));
    if(year<2024||month<1||month>12||date<1||date>31)return 0;
    year-=month<=2;
    return 365*year+year/4-year/100+year/400+(153*(month>2?month-3:month+9)+2)/5+date;
}
bool type_known(const std::string& type){
    return !type.empty()&&type.size()<=4&&type!="UNKN"&&type.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;
}

bool known_operator(const std::string& code){
    return code.size()==3&&code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos;
}
DailyHighlight from_observation(const PositionedAircraft& observed,std::time_t at,std::optional<double> observer_elevation_m){
    const auto& aircraft=observed.aircraft;
    DailyHighlight out;
    out.aircraft.icao24=aircraft.icao24;
    out.aircraft.callsign=aircraft.callsign;
    out.aircraft.registration=aircraft.registration;
    out.aircraft.type_icao=aircraft.type_icao;
    out.aircraft.airline_icao=aircraft.airline_icao;
    out.distance_km=observed.distance;
    out.closest_at=at;
    const auto altitude=aircraft.geometric_altitude_ft?aircraft.geometric_altitude_ft:aircraft.altitude_ft;
    if(altitude&&observer_elevation_m){
        const auto height=*altitude*.3048-*observer_elevation_m;
        if(std::isfinite(height)&&height>0)out.height_above_observer_m=height;
    }
    if(aircraft.catalog){
        const auto& wake=aircraft.catalog->wake_turbulence_category;
        out.heavy=wake=="H"||wake=="J";
        out.airline_name=aircraft.catalog->airline_name;
        out.type_name=aircraft.catalog->aircraft_name;
        if(!aircraft.catalog->special_categories.empty()&&!aircraft.catalog->special_name.empty())
            out.special_name=aircraft.catalog->special_name;
    }
    return out;
}
}

const char* highlight_kind_key(HighlightKind kind){
    switch(kind){
        case HighlightKind::special:return "special";
        case HighlightKind::rare:return "rare";
        case HighlightKind::closest:return "closest";
        case HighlightKind::low:return "low";
        case HighlightKind::heavy:return "heavy";
        case HighlightKind::unusual_operator:return "unusual_operator";
        case HighlightKind::nearby:return "nearby";
    }
    return "nearby";
}

std::string daily_highlight_scope(Position center,Radius radius,const std::string& timezone){
    char coordinates[64];
    std::snprintf(coordinates,sizeof(coordinates),"%.6f,%.6f/%u/",center.latitude,center.longitude,unsigned(radius));
    return coordinates+timezone;
}

void DailyHighlights::load(){
    const auto blob=store_.load("today-over",max_store_bytes);
    if(blob.status!=ReadStatus::ok)return;
    detail::BudgetAllocator budget(1200*1024,true);
    JsonDocument doc(&budget);
    if(!detail::parse(doc,blob.data)||doc["schema"]!=1||doc["scope"]!=scope_)return;
    const std::string saved_day=doc["day"]|"";
    if(!day_number(saved_day)||saved_day>day_)return;
    const auto read_days=[&](const char* field,Days& destination,bool (*valid)(const std::string&)){
        for(JsonPairConst entry:doc[field].as<JsonObjectConst>()){
            const std::string date=entry.key().c_str();
            const auto age=day_number(day_)-day_number(date);
            if(age<0||age>30)continue;
            auto& entries=destination[date];
            for(auto value:entry.value().as<JsonArrayConst>()){
                const std::string code=value|"";
                if(entries.size()<max_visitors&&valid(code))entries.insert(code);
            }
        }
    };
    read_days("types",days_,type_known);
    read_days("operators",operators_by_day_,known_operator);
    if(saved_day!=day_)return;
    const auto read=[&](JsonArrayConst items,JsonObjectConst details,Rows& rows,bool active){
        for(auto item:items){
            if(rows.size()>=max_visitors)break;
            if(!item.is<JsonArrayConst>()||item.size()!=11)continue;
            Pass pass;
            auto& h=pass.closest;
            h.aircraft.icao24=item[0]|"";h.aircraft.callsign=item[1]|"";
            h.aircraft.registration=item[2]|"";h.aircraft.type_icao=item[3]|"";h.aircraft.airline_icao=item[4]|"";
            h.airline_name=item[5]|"";h.type_name=item[6]|"";h.special_name=item[7]|"";
            h.distance_km=item[8]|-1.;h.closest_at=item[9].as<std::time_t>();pass.last_seen=item[10].as<std::time_t>();
            if(!valid_aircraft_key(h.aircraft.icao24)||!std::isfinite(h.distance_km)||h.distance_km<0||
               h.distance_km>100||h.closest_at<1704067200||pass.last_seen<h.closest_at)continue;
            const auto key=active?h.aircraft.icao24:physical_key(h.aircraft);
            const auto meta=details[key];
            const auto height=meta[0]|0.;
            if(std::isfinite(height)&&height>0)h.height_above_observer_m=height;
            h.heavy=meta[1]|false;
            rows.try_emplace(key,std::move(pass));
        }
    };
    read(doc["active"].as<JsonArrayConst>(),doc["activeDetails"].as<JsonObjectConst>(),current_,true);
    read(doc["completed"].as<JsonArrayConst>(),doc["completedDetails"].as<JsonObjectConst>(),completed_,false);
}

void DailyHighlights::save(Millis now){
    if(!dirty_||now<next_save_)return;
    next_save_=now+save_interval;
    detail::BudgetAllocator budget(1200*1024,true);
    JsonDocument doc(&budget);
    doc["schema"]=1;doc["scope"]=scope_;doc["day"]=day_;
    auto dates=doc["types"].to<JsonObject>();
    for(const auto& [date,types]:days_){auto list=dates[date].to<JsonArray>();for(const auto& type:types)list.add(type);}
    auto operators=doc["operators"].to<JsonObject>();
    for(const auto& [date,codes]:operators_by_day_){auto list=operators[date].to<JsonArray>();for(const auto& code:codes)list.add(code);}
    const auto write=[](JsonArray items,JsonObject details,const Rows& rows){
        for(const auto& entry:rows){
            const auto& pass=entry.second;
            const auto& h=pass.closest;
            auto item=items.add<JsonArray>();
            item.add(h.aircraft.icao24);item.add(h.aircraft.callsign);item.add(h.aircraft.registration);
            item.add(h.aircraft.type_icao);item.add(h.aircraft.airline_icao);item.add(h.airline_name);item.add(h.type_name);item.add(h.special_name);
            item.add(h.distance_km);item.add(h.closest_at);item.add(pass.last_seen);
            if(h.heavy||h.height_above_observer_m){
                auto meta=details[entry.first].to<JsonArray>();
                meta.add(h.height_above_observer_m.value_or(0));
                meta.add(h.heavy);
            }
        }
    };
    write(doc["active"].to<JsonArray>(),doc["activeDetails"].to<JsonObject>(),current_);
    write(doc["completed"].to<JsonArray>(),doc["completedDetails"].to<JsonObject>(),completed_);
    if(doc.overflowed()||measureJson(doc)>max_store_bytes)return;
    std::string data;
    serializeJson(doc,data);
    if(store_.save("today-over",data,max_store_bytes))dirty_=false;
}

void DailyHighlights::complete(const Pass& pass){
    const auto key=physical_key(pass.closest.aircraft);
    const auto found=completed_.find(key);
    if(found!=completed_.end()){
        if(better(pass.closest,found->second.closest))found->second=pass;
    }else if(completed_.size()<max_visitors)completed_.emplace(key,pass);
    else{
        const auto worst=std::max_element(completed_.begin(),completed_.end(),[](const auto& a,const auto& b){return better(a.second.closest,b.second.closest);});
        if(better(pass.closest,worst->second.closest)){completed_.erase(worst);completed_.emplace(key,pass);}
    }
    dirty_=true;
}

void DailyHighlights::update(const std::string& scope,const std::string& day,std::time_t utc,Millis now,
                             const std::vector<PositionedAircraft>* fresh,std::time_t sample_floor,std::optional<double> observer_elevation_m){
    if(!day_number(day)||scope.empty()||utc<1704067200)return;
    if(scope_!=scope){
        scope_=scope;day_=day;current_.clear();completed_.clear();days_.clear();operators_by_day_.clear();dirty_=false;next_save_=0;
        load();
    }else if(day_!=day){
        day_=day;current_.clear();completed_.clear();dirty_=true;next_save_=0;
    }
    for(auto* calendar:{&days_,&operators_by_day_}){
        for(auto it=calendar->begin();it!=calendar->end();){
            const auto age=day_number(day)-day_number(it->first);
            if(age<0||age>30){it=calendar->erase(it);dirty_=true;}else ++it;
        }
    }
    if(fresh){
        std::set<std::string> seen;
        for(const auto& observed:*fresh){
            const auto& a=observed.aircraft;
            if(!valid_aircraft_key(a.icao24)||a.ogn_only()||!a.position||a.vehicle||a.on_ground.value_or(false)||
               !std::isfinite(observed.distance)||observed.distance<0||observed.distance>100)continue;
            const double age=a.position_seen_seconds.value_or(0);
            if(!std::isfinite(age)||age>max_position_age||age<0)continue;
            const auto at=utc-static_cast<std::time_t>(age);
            if(at<sample_floor)continue;
            seen.insert(a.icao24);
            if(type_known(a.type_icao)&&days_[day_].size()<max_visitors)dirty_|=days_[day_].insert(a.type_icao).second;
            if(known_operator(a.airline_icao)&&operators_by_day_[day_].size()<max_visitors)dirty_|=operators_by_day_[day_].insert(a.airline_icao).second;
            if(current_.size()>=max_visitors&&!current_.count(a.icao24))continue;
            auto sample=from_observation(observed,at,observer_elevation_m);
            auto& pass=current_[a.icao24];
            if(at<=pass.last_seen){pass.misses=0;continue;}
            if(pass.misses>=2&&at-pass.last_seen>=finish_after){
                complete(pass);
                pass={};
            }
            pass.misses=0;
            if(!pass.last_seen||better(sample,pass.closest))pass.closest=std::move(sample);
            else{
                if(!sample.aircraft.registration.empty())pass.closest.aircraft.registration=sample.aircraft.registration;
                if(!sample.aircraft.type_icao.empty())pass.closest.aircraft.type_icao=sample.aircraft.type_icao;
                if(!sample.aircraft.airline_icao.empty())pass.closest.aircraft.airline_icao=sample.aircraft.airline_icao;
                if(!sample.airline_name.empty())pass.closest.airline_name=std::move(sample.airline_name);
                if(!sample.type_name.empty())pass.closest.type_name=std::move(sample.type_name);
                if(!sample.special_name.empty())pass.closest.special_name=std::move(sample.special_name);
                pass.closest.heavy|=sample.heavy;
            }
            pass.last_seen=at;dirty_=true;
        }
        for(auto it=current_.begin();it!=current_.end();){
            if(!seen.count(it->first)&&++it->second.misses>=2&&utc-it->second.last_seen>=finish_after){
                complete(it->second);
                it=current_.erase(it);
            }else ++it;
        }
    }
    save(now);
}

std::vector<DailyHighlight> DailyHighlights::selection(const PrepareHighlight& prepare)const{
    std::vector<const DailyHighlight*> closest;
    for(const auto& item:completed_)closest.push_back(&item.second.closest);
    std::sort(closest.begin(),closest.end(),[](auto a,auto b){return better(*a,*b);});
    using Frequencies=std::map<std::string,unsigned>;
    const auto frequencies=[&](const Days& calendar,Frequencies& counts){
        unsigned observed_days=0;
        for(const auto& [date,codes]:calendar)if(date<day_&&!codes.empty()){
            ++observed_days;
            for(const auto& code:codes)++counts[code];
        }
        return observed_days;
    };
    Frequencies type_counts,operator_counts;
    const auto type_days=frequencies(days_,type_counts),operator_days=frequencies(operators_by_day_,operator_counts);
    const auto frequency=[](const Frequencies& counts,const std::string& code){
        const auto it=counts.find(code);
        return it==counts.end()?0u:it->second;
    };
    std::vector<DailyHighlight> rows;
    rows.reserve(3);
    std::set<const DailyHighlight*> tried;
    auto add=[&](const DailyHighlight* candidate,HighlightKind kind){
        if(!tried.insert(candidate).second)return false;
        rows.push_back(*candidate);
        rows.back().kind=kind;
        if(prepare&&!prepare(rows.back(),rows.size()-1)){
            rows.pop_back();
            return false;
        }
        return true;
    };
    for(auto item:closest)if(add(item,HighlightKind::closest))break;
    if(rows.empty())return rows;

    struct Candidate {const DailyHighlight* row;HighlightKind kind;double score;};
    std::vector<Candidate> candidates;
    const auto rank=[&](const DailyHighlight* row,HighlightKind kind,double score=0){
        candidates.push_back({row,kind,score});
    };
    for(auto item:closest){
        if(tried.count(item))continue;
        const auto& aircraft=item->aircraft;
        const auto type_frequency=frequency(type_counts,aircraft.type_icao);
        const auto operator_frequency=frequency(operator_counts,aircraft.airline_icao);
        if(!item->special_name.empty())rank(item,HighlightKind::special);
        if(type_days>=3&&type_known(aircraft.type_icao)&&type_frequency<type_days)rank(item,HighlightKind::rare,type_frequency);
        if(item->distance_km<=low_flyby_max_distance_km&&item->height_above_observer_m&&
           *item->height_above_observer_m<=low_flyby_max_height_m)rank(item,HighlightKind::low,*item->height_above_observer_m);
        if(item->heavy)rank(item,HighlightKind::heavy);
        if(operator_days>=3&&known_operator(aircraft.airline_icao)&&operator_frequency<=operator_days/4)
            rank(item,HighlightKind::unusual_operator,operator_frequency);
        rank(item,HighlightKind::nearby);
    }
    std::stable_sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){
        return a.kind!=b.kind?a.kind<b.kind:a.score<b.score;
    });
    const auto duplicate=[&](const Candidate& candidate,bool diversity){
        return std::any_of(rows.begin(),rows.end(),[&](const auto& selected){
            const auto& a=candidate.row->aircraft;
            const auto& b=selected.aircraft;
            if(candidate.kind!=HighlightKind::nearby&&candidate.kind==selected.kind)return true;
            return diversity&&((!a.airline_icao.empty()&&a.airline_icao==b.airline_icao)||
                               (!a.type_icao.empty()&&a.type_icao==b.type_icao));
        });
    };
    for(bool diversity:{true,false})for(const auto& candidate:candidates){
        if(rows.size()==3)return rows;
        if(!duplicate(candidate,diversity))add(candidate.row,candidate.kind);
    }
    return rows;
}
}
