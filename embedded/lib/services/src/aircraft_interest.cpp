#include "planeslate/aircraft_interest.hpp"
#include "planeslate/look_families.hpp"
#include "planeslate/look_categories.hpp"
#include "planeslate/radar_symbol.hpp"
#include "planeslate/special_categories.hpp"
#include <algorithm>
#include <cmath>
namespace planeslate {
namespace {
std::string identity(const Aircraft& a){
    std::string registration;
    for(char c:a.registration){if(c=='-'||c==' '||c=='\t')continue;if(c>='a'&&c<='z')c-=32;registration+=c;}
    return registration.empty()?a.icao24:"reg:"+registration;
}
constexpr Millis observation_window=600000,shown_window=300000;
bool recent(Millis now,Millis at,Millis window){return now>=at&&now-at<=window;}
bool member(const std::string& value,const char* list){return !value.empty()&&std::string(list).find("|"+value+"|")!=std::string::npos;}
bool has(const std::vector<std::string>& values,const std::string& value){return std::find(values.begin(),values.end(),value)!=values.end();}
const char* category_types(const std::string& key){for(const auto& g:look_category_groups)if(key==g.code)return g.types;return nullptr;}
const char* family_types(const std::string& key){for(const auto& f:look_families)if(key==f.code)return f.types;return nullptr;}
}
bool watchlist_matches(const Aircraft& a,const InterestConfig& c){
    auto normal=[](std::string value,bool registration){std::string out;for(char x:value){if(x==' '||x=='\t'||(registration&&x=='-'))continue;out+=x>='a'&&x<='z'?x-32:x;}return out;};
    for(const auto& e:c.watchlist){
        if(e.kind=="callsign"&&normal(a.callsign,false)==e.key)return true;
        if(e.kind=="registration"&&normal(a.registration,true)==e.key)return true;
        if(e.kind=="aircraft"&&a.type_icao==e.key)return true;
        if(e.kind=="airline"&&a.catalog&&!a.catalog->airline_unverified&&a.catalog->airline_id==e.key)return true;
    }return false;
}
bool radar_filter_matches(RadarQuickFilter filter,const Aircraft& aircraft,const InterestConfig& interests){
    switch(filter){
        case RadarQuickFilter::all: return true;
        case RadarQuickFilter::watchlist: return watchlist_matches(aircraft,interests);
        case RadarQuickFilter::military:
            if(aircraft.catalog&&std::find(aircraft.catalog->special_categories.begin(),
                aircraft.catalog->special_categories.end(),"military")!=aircraft.catalog->special_categories.end())return true;
            return radar_category(aircraft)==radar_category_index("military");
        case RadarQuickFilter::helicopter:
            if(aircraft.emitter_category=="A7"||(aircraft.ogn_only()&&aircraft.ogn_category==3))return true;
            if(aircraft.catalog){
                const auto& type=aircraft.catalog->aircraft_type;
                if(type=="Helicopter"||type=="helicopter"||type=="Rotorcraft"||type=="rotorcraft")return true;
            }
            return radar_category(aircraft)==radar_category_index("helicopter");
        case RadarQuickFilter::glider:
            // The display shares a symbol for sailplanes, hang gliders and paragliders.
            if(aircraft.ogn_only()&&(aircraft.ogn_category==6||aircraft.ogn_category==7))return false;
            if(aircraft.emitter_category=="B1"||(aircraft.ogn_only()&&aircraft.ogn_category==1))return true;
            if(aircraft.catalog&&(aircraft.catalog->aircraft_type=="Glider"||aircraft.catalog->aircraft_type=="glider"))return true;
            return radar_category(aircraft)==radar_category_index("glider");
    }
    return false;
}
bool valid_look_preferences(const InterestConfig& c){
    unsigned sum=0;for(auto weight:c.weights){if(weight>100)return false;sum+=weight;}if(sum!=100||c.watchlist.size()>64)return false;
    for(unsigned i=0;i<c.watchlist.size();++i){const auto& e=c.watchlist[i];
        if(e.label.size()>120||std::any_of(e.label.begin(),e.label.end(),[](unsigned char c){return c<32||c==127;})||e.key.empty()||e.key.size()>86)return false;
        if(e.kind=="airline"){if(e.key.compare(0,6,"named:")==0){if(e.key.size()<7||e.key.substr(6).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")!=std::string::npos)return false;}else if(e.key.size()!=3||e.key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)return false;}
        else if(e.kind!="callsign"&&e.kind!="registration"&&e.kind!="aircraft")return false;
        if(e.kind!="airline"&&(e.key.size()>(e.kind=="aircraft"?4:e.kind=="callsign"?8:16)||e.key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos))return false;
        for(unsigned j=0;j<i;++j)if(c.watchlist[j].kind==e.kind&&c.watchlist[j].key==e.key)return false;
    }
    if(c.special_categories.size()>planeslate::special_categories.size())return false;
    for(unsigned i=0;i<c.special_categories.size();++i)if(std::find(c.special_categories.begin(),c.special_categories.begin()+i,c.special_categories[i])!=c.special_categories.begin()+i)return false;
    for(const auto& category:c.special_categories)if(std::none_of(special_categories.begin(),special_categories.end(),[&](const auto* id){return category==id;}))return false;
    if(c.special_enabled&&!c.special_all&&c.special_categories.empty())return false;
    if(c.special_priority!=SpecialPriority::off&&c.special_priority!=SpecialPriority::low&&c.special_priority!=SpecialPriority::medium&&c.special_priority!=SpecialPriority::high)return false;
    if(c.look_mode!=LookMode::all&&c.look_mode!=LookMode::custom_selection)return false;
    auto codes=[](const std::vector<std::string>& values,unsigned limit,unsigned min,unsigned max){
        if(values.size()>limit)return false;
        for(std::size_t i=0;i<values.size();++i){const auto& code=values[i];
            if(code.size()<min||code.size()>max||code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos||
               std::find(values.begin(),values.begin()+i,code)!=values.begin()+i)return false;}
        return true;
    };
    if(!codes(c.look_types,64,2,4)||!codes(c.look_airlines,64,3,3)||c.look_families.size()>16||c.look_categories.size()>5)return false;
    for(std::size_t i=0;i<c.look_families.size();++i)if(!family_types(c.look_families[i])||std::find(c.look_families.begin(),c.look_families.begin()+i,c.look_families[i])!=c.look_families.begin()+i)return false;
    for(std::size_t i=0;i<c.look_categories.size();++i)if(!category_types(c.look_categories[i])||std::find(c.look_categories.begin(),c.look_categories.begin()+i,c.look_categories[i])!=c.look_categories.begin()+i)return false;
    return true;
}
bool personal_interest_matches(const Aircraft& a,const InterestConfig& c){
    bool type=has(c.look_types,a.type_icao);
    for(const auto& key:c.look_families)if(auto members=family_types(key))type=type||member(a.type_icao,members);
    bool category=false;
    for(const auto& key:c.look_categories)if(auto members=category_types(key))category=category||member(a.type_icao,members);
    const bool airline=!a.airline_icao.empty()&&has(c.look_airlines,a.airline_icao);
    const bool use_category=!c.look_categories.empty(),use_type=!c.look_types.empty()||!c.look_families.empty(),use_airline=!c.look_airlines.empty();
    return (use_category||use_type||use_airline)&&(!use_category||category)&&(!use_type||type)&&(!use_airline||airline);
}
bool look_interest_matches(const Aircraft& a,const InterestConfig& c){return c.look_mode==LookMode::all||personal_interest_matches(a,c);}
void ObservationStatistics::expire(Millis now){
    // Match the inclusive scoring boundaries; map erase frees the owned node/strings.
    for(auto it=entries_.begin();it!=entries_.end();)
        if(!recent(now,it->second.seen,observation_window))it=entries_.erase(it);else ++it;
    for(auto it=shown_.begin();it!=shown_.end();)
        if(!recent(now,it->second,shown_window))it=shown_.erase(it);else ++it;
}
void ObservationStatistics::observe(const std::vector<PositionedAircraft>& population,Millis now){
    expire(now);
    for(const auto& p:population){if(p.aircraft.vehicle||!valid_aircraft_key(p.aircraft.icao24))continue;
        const auto key=identity(p.aircraft);
        if(key!=p.aircraft.icao24)entries_.erase(p.aircraft.icao24); // registration enrichment replaces the fallback identity
        if(!entries_.count(key)&&entries_.size()>=max_aircraft){auto oldest=std::min_element(entries_.begin(),entries_.end(),[](const auto& a,const auto& b){return a.second.seen<b.second.seen;});entries_.erase(oldest);}
        auto& entry=entries_[key];if(!p.aircraft.type_icao.empty())entry.type=p.aircraft.type_icao;
        if(!p.aircraft.airline_icao.empty())entry.airline=p.aircraft.airline_icao;entry.seen=now;
    }
}
unsigned ObservationStatistics::type_frequency(const std::string& type,Millis now)const{unsigned n=0;for(const auto& e:entries_)if(recent(now,e.second.seen,observation_window)&&e.second.type==type)++n;return n;}
unsigned ObservationStatistics::airline_frequency(const std::string& airline,Millis now)const{unsigned n=0;for(const auto& e:entries_)if(recent(now,e.second.seen,observation_window)&&e.second.airline==airline)++n;return n;}
void ObservationStatistics::shown(const std::string& id,Millis now){expire(now);if(!shown_.count(id)&&shown_.size()>=32){auto oldest=std::min_element(shown_.begin(),shown_.end(),[](const auto& a,const auto& b){return a.second<b.second;});shown_.erase(oldest);}shown_[id]=now;}
bool ObservationStatistics::recently_shown(const std::string& id,Millis now)const{auto e=shown_.find(id);return e!=shown_.end()&&recent(now,e->second,shown_window);}
namespace {
bool potentially_visible(const PositionedAircraft& p,const InterestConfig& c){
    const auto& a=p.aircraft;
    return !a.vehicle&&!a.on_ground.value_or(false)&&std::isfinite(p.distance)&&p.distance>=0&&p.distance<=c.look_distance_km&&
        a.altitude_ft&&std::isfinite(*a.altitude_ft)&&*a.altitude_ft>=0&&*a.altitude_ft*0.3048<=c.look_altitude_m&&
        a.position&&valid_position(*a.position)&&a.seen_seconds&&std::isfinite(*a.seen_seconds)&&*a.seen_seconds>=0&&*a.seen_seconds<=30;
}
}
bool look_outside_eligible(const PositionedAircraft& p,const InterestConfig& c){return c.look_outside&&look_interest_matches(p.aircraft,c)&&potentially_visible(p,c);}
InterestScore aircraft_interest(const PositionedAircraft& p,const ObservationStatistics& s,const InterestConfig& c,Millis now){
    InterestScore out;const auto& a=p.aircraft;
    if(!c.enabled||a.vehicle||!std::isfinite(p.distance)||p.distance<0)return out;
    out.total=30/(1+p.distance/5);
    const auto& weights=c.custom_interests?c.weights:default_interest_weights;
    const auto category=radar_category(a);if(category>=0)out.total+=weights[category];
    if(a.altitude_ft&&std::isfinite(*a.altitude_ft))out.total+=10/(1+std::max(0.0,*a.altitude_ft)*0.3048/2000);
    if(!a.type_icao.empty())out.total+=15.0/(1+s.type_frequency(a.type_icao,now));
    if(!a.airline_icao.empty())out.total+=10.0/(1+s.airline_frequency(a.airline_icao,now));
    // The maximum generic score is 85. A profile match has priority without
    // excluding other traffic when no interests match. No fixed type bonuses.
    out.preferred=c.legacy_selection&&personal_interest_matches(a,c);
    if(out.preferred)out.total+=100;
    out.potentially_visible=potentially_visible(p,c);
    if(p.distance<=2)out.total+=10;if(c.look_outside&&out.potentially_visible)out.total+=10;
    if(a.on_ground.value_or(false))out.total-=30;
    if(s.recently_shown(identity(a),now))out.total-=8;
    out.special=a.catalog&&!a.catalog->special_name.empty()&&a.observed_at&&recent(now,*a.observed_at,60000)&&
        a.position&&valid_position(*a.position)&&a.seen_seconds&&std::isfinite(*a.seen_seconds)&&*a.seen_seconds>=0&&*a.seen_seconds<=30;
    if(out.special&&c.special_enabled&&(c.special_all||std::any_of(a.catalog->special_categories.begin(),a.catalog->special_categories.end(),[&](const auto& category){return has(c.special_categories,category);}))&&c.special_priority!=SpecialPriority::off&&!s.recently_shown(identity(a),now))
        out.total+=c.special_priority==SpecialPriority::low?8:c.special_priority==SpecialPriority::high?30:18;
    return out;
}
std::string AircraftSelector::select(const std::vector<PositionedAircraft>& p,SelectionMode mode,const InterestConfig& config,Millis now,std::optional<double> sky_bearing,const AltitudeFilter& altitude_filter){
    if(p.empty()){selected_.clear();return {};}
    auto eligible=[&](const PositionedAircraft& a){return altitude_filter.allows(a.aircraft)&&!a.aircraft.vehicle&&valid_aircraft_key(a.aircraft.icao24)&&std::isfinite(a.distance)&&a.distance>=0&&(!a.aircraft.seen_seconds||(std::isfinite(*a.aircraft.seen_seconds)&&*a.aircraft.seen_seconds>=0&&*a.aircraft.seen_seconds<=(a.aircraft.ogn_only()?60:30)));};
    const bool directional=sky_bearing&&std::isfinite(*sky_bearing);
    const bool scored=directional||(mode==SelectionMode::interesting&&config.enabled);
    auto score_for=[&](const PositionedAircraft& a){
        const double base=mode==SelectionMode::closest||!config.enabled?-a.distance:aircraft_interest(a,statistics_,config,now).total;
        return base+(directional?30*(1-std::abs(std::remainder(double(a.bearing)-*sky_bearing,360.0))/180):0);
    };
    const bool watched=(directional||mode==SelectionMode::interesting)&&std::any_of(p.begin(),p.end(),[&](const auto& a){return eligible(a)&&watchlist_matches(a.aircraft,config);});
    const PositionedAircraft* best=nullptr;const PositionedAircraft* current=nullptr;double score=-1e9,current_score=-1e9;
    for(const auto& a:p){if(!altitude_filter.allows(a.aircraft)||(a.aircraft.seen_seconds&&(!std::isfinite(*a.aircraft.seen_seconds)||*a.aircraft.seen_seconds>60))||a.aircraft.vehicle||!valid_aircraft_key(a.aircraft.icao24)||!std::isfinite(a.distance)||a.distance<0)continue;
        const auto value=score_for(a);
        if(a.aircraft.icao24==selected_){current=&a;current_score=value;}
        if(watched&&(!eligible(a)||!watchlist_matches(a.aircraft,config)))continue;
        if(!best||value>score||(value==score&&a.aircraft.icao24<best->aircraft.icao24)){best=&a;score=value;}
        if(a.aircraft.icao24==selected_){current=&a;current_score=value;}
    }
    if(!best){selected_.clear();return {};}
    const auto dwell=current&&config.special_priority!=SpecialPriority::off&&aircraft_interest(*current,statistics_,config,now).special
        ?std::max<Millis>(60000,config.minimum_display_ms):config.minimum_display_ms;
    const bool special_dwell_over=current&&current->aircraft.catalog&&!current->aircraft.catalog->special_name.empty()&&
        config.special_priority!=SpecialPriority::off&&!recent(now,selected_at_,60000);
    if(current&&!directional&&mode==SelectionMode::interesting&&config.enabled&&now>=selected_at_+60000&&best==current&&p.size()>1){
        const PositionedAircraft* alternate=nullptr;double alternate_score=-1e9;
        for(const auto& item:p){if(&item==current||!eligible(item)||(watched&&!watchlist_matches(item.aircraft,config)))continue;
            const auto value=score_for(item);if(!alternate||value>alternate_score){alternate=&item;alternate_score=value;}}
        if(alternate){best=alternate;score=alternate_score;}
    }
    if(current&&scored&&best!=current&&
       (recent(now,selected_at_,dwell)||((directional||now<selected_at_+60000)&&(!watched||watchlist_matches(current->aircraft,config))&&!special_dwell_over&&score<current_score+config.switch_margin)))return selected_;
    if(selected_!=best->aircraft.icao24){selected_=best->aircraft.icao24;selected_at_=now;statistics_.shown(identity(best->aircraft),now);}
    return selected_;
}
std::optional<PositionedAircraft> look_outside_candidate(const std::vector<PositionedAircraft>& p,const ObservationStatistics& s,const InterestConfig& c,Millis now){
    std::optional<PositionedAircraft> best;double score=-1e9;
    for(const auto& a:p)if(look_outside_eligible(a,c)){auto value=aircraft_interest(a,s,c,now).total;if(!best||value>score){best=a;score=value;}}
    return best;
}
} // namespace planeslate
