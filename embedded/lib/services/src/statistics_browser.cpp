#include "planeslate/statistics_browser.hpp"
#include "planeslate/live_data.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
namespace planeslate {
std::string statistics_operator(const Aircraft& a){
    if(a.catalog&&!a.catalog->airline_unverified&&!a.catalog->airline_id.empty())return a.catalog->airline_id;
    return {}; // Code-only evidence cannot identify an operator uniquely.
}
std::string statistics_operator(const StatisticsRow& row){
    return row.verified_airline?row.key:statistics_operator(row.aircraft);
}
std::string statistics_airline_code(const StatisticsRow& row){
    if(row.verified_airline)return row.code;
    return row.aircraft.catalog?row.aircraft.catalog->airline_icao:std::string{};
}
Aircraft statistics_detail_aircraft(const StatisticsRow& row){
    auto aircraft=row.aircraft;
    if(row.verified_airline){
        auto identity=std::make_shared<CatalogIdentity>();
        identity->airline_id=row.key;
        identity->airline_icao=row.code;
        identity->airline_name=row.name;
        aircraft.catalog=std::move(identity);
    }
    return aircraft;
}
namespace {
StatisticsRow daily_row(const TodayRank& rank,unsigned tab){
    StatisticsRow row;
    row.key=rank.identity.empty()?rank.code:rank.identity;
    row.name=rank.name.empty()?rank.code:rank.name;
    row.code=rank.code;
    row.count=rank.count;
    row.airport_position=rank.position;
    if(tab==0){row.verified_airline=!rank.identity.empty();row.aircraft.airline_icao=rank.code;}
    if(tab==1)row.aircraft.type_icao=rank.code;
    row.aircraft.icao24="statistics:"+std::to_string(tab)+":"+row.key;
    return row;
}
const std::string& traffic_type(const Aircraft& a){return a.type_icao.empty()&&a.ogn_only()?a.ogn_model:a.type_icao;}
std::string type_name(const Aircraft& a){if(a.ogn_only()&&!a.ogn_model.empty())return a.ogn_model;return a.catalog&&!a.catalog->aircraft_name.empty()?a.catalog->aircraft_name:a.type_icao;}
std::optional<double> metric(const StatisticsRow& row,NearbySort sort){
    auto value=sort==NearbySort::distance?std::optional<double>{row.distance}:sort==NearbySort::altitude?row.aircraft.altitude_ft:row.aircraft.speed_kt;
    if(!value||!std::isfinite(*value)||(sort!=NearbySort::altitude&&*value<0))return {};return value;
}
}
StatisticsRows nearby_rows(const LiveSnapshot& live,NearbySort sort,unsigned filter_kind,const std::string& filter){
    StatisticsRows rows;std::set<std::string> seen;
    for(const auto& p:live.traffic.population){auto a=p.aircraft;for(char& ch:a.icao24)if(ch>='A'&&ch<='F')ch+=32;
        if(a.vehicle||!valid_aircraft_key(a.icao24)||!seen.insert(a.icao24).second)continue;
        if(filter_kind==1&&statistics_operator(a)!=filter)continue;if(filter_kind==2&&traffic_type(a)!=filter)continue;
        StatisticsRow row;row.key=a.icao24;row.name=a.callsign.empty()?a.registration:a.callsign;if(a.ogn_only()&&row.name.empty())row.name=a.ogn_competition.empty()?(a.position_source==AircraftSource::flarm?"FLARM":"OGN"):a.ogn_competition;row.code=a.type_icao;row.aircraft=std::move(a);row.distance=p.distance;rows.push_back(std::move(row));
    }
    std::sort(rows.begin(),rows.end(),[&](const auto& a,const auto& b){const auto av=metric(a,sort),bv=metric(b,sort);if(bool(av)!=bool(bv))return bool(av);if(av&&*av!=*bv)return sort==NearbySort::distance?*av<*bv:*av>*bv;return a.key<b.key;});return rows;
}
StatisticsRows nearby_groups(const LiveSnapshot& live,bool types){
    std::map<std::string,StatisticsRow,std::less<std::string>,detail::PsramAllocator<std::pair<const std::string,StatisticsRow>>> groups;
    for(const auto& row:nearby_rows(live,NearbySort::distance)){const auto& a=row.aircraft;const auto key=types?traffic_type(a):statistics_operator(a);auto& g=groups[key];
        if(!g.count){g.key=key;g.aircraft=a;g.code=types?a.type_icao:a.catalog?a.catalog->airline_icao:std::string{};g.name=key.empty()?"Unknown":types?type_name(a):a.catalog->airline_name;}
        ++g.count;
    }
    StatisticsRows result;for(auto& g:groups)result.push_back(std::move(g.second));
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.count!=b.count?a.count>b.count:a.name!=b.name?a.name<b.name:a.key<b.key;});return result;
}
StatisticsRows daily_top_rows(const LiveSnapshot& live,unsigned tab){
    StatisticsRows rows;if(!live.today_available)return rows;const auto& ranks=tab==0?live.today.airlines:tab==1?live.today.types:live.today.destinations;
    // Select only five references before allocating row metadata. Full daily
    // observations remain intact in TodayStore and the snapshot.
    std::array<const TodayRank*,5> top{};unsigned count=0;
    const auto before=[](const TodayRank& a,const TodayRank& b){const auto& an=a.name.empty()?a.code:a.name;const auto& bn=b.name.empty()?b.code:b.name;const auto& ak=a.identity.empty()?a.code:a.identity;const auto& bk=b.identity.empty()?b.code:b.identity;return a.count!=b.count?a.count>b.count:an!=bn?an<bn:ak<bk;};
    for(const auto& rank:ranks){unsigned at=0;while(at<count&&!before(rank,*top[at]))++at;if(at==5)continue;for(unsigned i=std::min(count,4u);i>at;--i)top[i]=top[i-1];top[at]=&rank;if(count<5)++count;}
    rows.reserve(count);
    for(unsigned index=0;index<count;++index)rows.push_back(daily_row(*top[index],tab));
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.count!=b.count?a.count>b.count:a.name!=b.name?a.name<b.name:a.key<b.key;});return rows;
}
StatisticsRows daily_rows(const LiveSnapshot& live,unsigned tab){
    StatisticsRows rows;if(!live.today_available)return rows;const auto& ranks=tab==0?live.today.airlines:tab==1?live.today.types:live.today.destinations;
    rows.reserve(ranks.size());
    for(const auto& rank:ranks)rows.push_back(daily_row(rank,tab));
    std::sort(rows.begin(),rows.end(),[](const auto& a,const auto& b){return a.count!=b.count?a.count>b.count:a.name!=b.name?a.name<b.name:a.key<b.key;});return rows;
}
}
