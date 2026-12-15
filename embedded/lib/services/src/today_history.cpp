#include "planeslate/services.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/local_time.hpp"
#include <set>
#include <cstdio>
namespace planeslate {
namespace {
constexpr std::size_t history_limit=768*1024,maximum_hour_identities=4096,maximum_period_identities=20000;
template<class K,class V>using ExternalMap=std::map<K,V,std::less<K>,detail::PsramAllocator<std::pair<const K,V>>>;
struct Identity {std::string type,airline,registration;std::optional<double> altitude;bool special=false;std::uint64_t minutes=0;std::uint32_t columns=0;};
bool identifier_code(const std::string& s,unsigned min,unsigned max){return s.size()>=min&&s.size()<=max&&s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;}
std::string date_text(const std::tm& local){char value[16];std::strftime(value,sizeof(value),"%Y-%m-%d",&local);return value;}
std::string prior_day(std::string day){unsigned y=0,m=0,d=0;if(std::sscanf(day.c_str(),"%u-%u-%u",&y,&m,&d)!=3||m<1||m>12||d<1||d>31)return {};if(--d==0){if(--m==0){m=12;--y;}const unsigned lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};d=lengths[m-1];if(m==2&&y%4==0&&(y%100!=0||y%400==0))++d;}char text[16];std::snprintf(text,sizeof(text),"%04u-%02u-%02u",y,m,d);return text;}
std::string registration_key(const std::string& raw){std::string out;for(char c:raw){if(c=='-'||c==' '||c=='\t')continue;if(c>='a'&&c<='z')c-=32;if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='+')||out.size()>=32)return {};out+=c;}return out.size()>=2&&out!="UNKNOWN"&&out!="NONE"&&out!="NULL"?out:std::string{};}
bool history_key(const std::string& key,std::time_t& at){if(key.size()<12||key.size()>18||key.compare(0,5,"hist-")||key.substr(5).find_first_not_of("0123456789")!=std::string::npos)return false;std::uint64_t n=0;for(char c:key.substr(5))n=n*10+c-'0';if(n<1704067200||n>7258118400ULL||n%3600)return false;at=static_cast<std::time_t>(n);return true;}
bool history_keys(Files& files,std::vector<std::pair<std::time_t,std::string>>& keys){std::vector<std::string> names;if(!files.list(names))return false;std::set<std::string,std::less<std::string>,detail::PsramAllocator<std::string>> unique;for(const auto& name:names)if(name.size()>2&&(name.substr(name.size()-2)==".a"||name.substr(name.size()-2)==".b")){const auto key=name.substr(0,name.size()-2);std::time_t at;if(history_key(key,at))unique.insert(key);}for(const auto& key:unique){std::time_t at;history_key(key,at);keys.push_back({at,key});}std::sort(keys.begin(),keys.end());return true;}
template<class Buffer>bool read_hour(AtomicStore& store,const std::string& key,Buffer& out){
    const auto blob=store.load(key,history_limit);if(blob.status==ReadStatus::missing)return true;
    detail::BudgetAllocator budget(3*1024*1024,true);JsonDocument doc(&budget);
    if(blob.status!=ReadStatus::ok||!detail::parse(doc,blob.data)||doc["schema"]!=1||!doc["utc"].is<std::uint64_t>()||!doc["coverage"].is<std::uint64_t>()||!doc["rows"].is<JsonArrayConst>()||doc["rows"].size()>maximum_hour_identities)return false;
    std::time_t expected;if(!history_key(key,expected)||doc["utc"].as<std::uint64_t>()!=std::uint64_t(expected))return false;
    out.utc=expected;out.coverage=doc["coverage"].as<std::uint64_t>();if(out.coverage>>60)return false;
    for(auto item:doc["rows"].as<JsonArrayConst>()){
        if(!item.is<JsonArrayConst>()||item.size()!=8||!item[0].is<const char*>()||!item[1].is<const char*>()||!item[2].is<const char*>()||!item[3].is<const char*>()||!item[5].is<bool>()||!item[6].is<std::uint64_t>())return false;
        const auto id=item[0].as<std::string>();Identity row;row.type=item[1].as<std::string>();row.airline=item[2].as<std::string>();row.registration=item[3].as<std::string>();row.special=item[5].as<bool>();row.minutes=item[6].as<std::uint64_t>();
        if(!valid_icao24(id)||(!row.type.empty()&&!identifier_code(row.type,1,4))||(!row.airline.empty()&&!identifier_code(row.airline,3,3))||row.registration.size()>32||row.minutes>>60)return false;
        if(item[4].is<double>()){const auto n=item[4].as<double>();if(!std::isfinite(n)||n< -2000||n>100000)return false;row.altitude=n;}else if(!item[4].isNull())return false;
        if(!out.rows.emplace(id,std::move(row)).second)return false;
    }
    return true;
}
unsigned bit_count(std::uint64_t bits){unsigned n=0;while(bits){bits&=bits-1;++n;}return n;}
}
struct TodayStore::HistoryBuffer {std::time_t utc=0;std::uint64_t coverage=0;ExternalMap<std::string,Identity> rows;bool dirty=false,unreadable=false;Millis flushed=0;};
TodayStore::~TodayStore(){flush_history();}
bool TodayStore::flush_history(){
    if(!history_buffer_||!history_buffer_->dirty||history_buffer_->unreadable)return true;const auto& hour=*history_buffer_;
    detail::BudgetAllocator budget(3*1024*1024,true);JsonDocument doc(&budget);doc["schema"]=1;doc["utc"]=std::uint64_t(hour.utc);doc["coverage"]=hour.coverage;auto list=doc["rows"].to<JsonArray>();
    for(const auto& entry:hour.rows){const auto& row=entry.second;auto item=list.add<JsonArray>();item.add(entry.first);item.add(row.type);item.add(row.airline);item.add(row.registration);if(row.altitude)item.add(*row.altitude);else item.add(nullptr);item.add(row.special);item.add(row.minutes);item.add(0);}
    std::string raw;serializeJson(doc,raw);if(raw.empty()||raw.size()>history_limit||!store_.save("hist-"+std::to_string(hour.utc),raw,history_limit)){error_="Cannot save hourly statistics";return false;}
    history_buffer_->dirty=false;return true;
}
bool TodayStore::observe_history(const std::vector<PositionedAircraft>& population,std::time_t utc,const std::string& zone,unsigned retention,Millis now){
    std::tm local{};if(!timezone_local_time(zone,utc,local)){error_="Timeline needs valid local time";return false;}
    const auto hour=utc-utc%3600;
    if(!history_buffer_||history_buffer_->utc!=hour){
        if(!flush_history())return false;auto next=std::make_shared<HistoryBuffer>();next->utc=hour;next->flushed=now;
        if(!read_hour(store_,"hist-"+std::to_string(hour),*next)){
            // Preserve the existing file. Collect new observations in RAM until the next hour.
            next=std::make_shared<HistoryBuffer>();next->utc=hour;next->flushed=now;next->unreadable=true;
        }
        history_buffer_=std::move(next);
        std::string oldest=date_text(local);for(unsigned i=1;i<std::clamp(retention,1u,30u);++i)oldest=prior_day(oldest);
        std::vector<std::pair<std::time_t,std::string>> keys;if(!history_keys(files_,keys))return false;
        for(const auto& key:keys){std::tm end{};if(timezone_local_time(zone,key.first+3599,end)&&date_text(end)<oldest&&!store_.erase(key.second)){error_="Cannot prune hourly statistics";return false;}}
    }
    auto& bucket=*history_buffer_;const auto bit=std::uint64_t(1)<<unsigned((utc-hour)/60);if(!(bucket.coverage&bit)){bucket.coverage|=bit;bucket.dirty=true;}
    for(const auto& item:population){const auto& a=item.aircraft;if(!valid_icao24(a.icao24)||a.vehicle)continue;auto id=a.icao24;for(char& c:id)if(c>='A'&&c<='F')c+=32;
        if(!bucket.rows.count(id)&&bucket.rows.size()>=maximum_hour_identities){error_="Hourly identity limit reached";return false;}
        auto& row=bucket.rows[id];if(!(row.minutes&bit)){row.minutes|=bit;bucket.dirty=true;}
        auto update=[&](std::string& old,const std::string& value){if(!value.empty()&&old!=value){old=value;bucket.dirty=true;}};
        if(identifier_code(a.type_icao,1,4))update(row.type,a.type_icao);if(identifier_code(a.airline_icao,3,3))update(row.airline,a.airline_icao);update(row.registration,registration_key(a.registration));
        if(!row.altitude&&a.altitude_ft&&std::isfinite(*a.altitude_ft)&&*a.altitude_ft>=-2000&&*a.altitude_ft<=100000){row.altitude=a.altitude_ft;bucket.dirty=true;}
        if(a.catalog&&!a.catalog->special_categories.empty()&&!row.special){row.special=true;bucket.dirty=true;}
    }
    if(now>=bucket.flushed&&now-bucket.flushed>=300000){if(!flush_history())return false;bucket.flushed=now;}
    return true;
}
bool TodayStore::history(TrafficHistorySnapshot& out,const std::string& period,const std::string& mode,std::time_t utc,const std::string& zone,unsigned retention){
    std::tm local{};if(!timezone_local_time(zone,utc,local)){error_="Timeline needs valid local time";return false;}
    const auto today=date_text(local);std::string oldest=today;for(unsigned i=1;i<std::clamp(retention,1u,30u);++i)oldest=prior_day(oldest);
    const auto selected=period=="today"?today:period=="yesterday"?prior_day(today):period;
    const bool rolling=period=="last24";TrafficHistorySnapshot next;next.period=rolling?"Last 24 Hours":selected;next.requested_period=period;next.mode=mode;
    std::vector<std::pair<std::time_t,std::string>> keys;if(!history_keys(files_,keys)){error_="Cannot enumerate timeline";return false;}
    if(history_buffer_&&!std::any_of(keys.begin(),keys.end(),[&](const auto& key){return key.first==history_buffer_->utc;}))keys.push_back({history_buffer_->utc,"hist-"+std::to_string(history_buffer_->utc)});
    std::sort(keys.begin(),keys.end());
    ExternalMap<std::time_t,unsigned> columns;ExternalMap<std::string,Identity> identities;std::set<std::string> dates;
    std::array<std::uint64_t,28> coverage{};
    const bool scan_dates=history_dates_zone_!=zone+":"+std::to_string(retention)||history_dates_hour_!=utc/3600;
    if(!scan_dates)for(const auto& day:history_dates_)if(day>=oldest&&day<=today)dates.insert(day);
    // Build actual local calendar hours from UTC, including repeated/missing
    // DST hours and half/quarter-hour offsets. Unobserved hours remain empty.
    const auto start_scan=rolling?utc-86400:utc-std::time_t((std::clamp(retention,1u,30u)+2)*86400);
    const auto end_scan=rolling?utc:utc+172800;
    for(std::time_t at=start_scan;at<=end_scan;at+=900){std::tm time{};std::int32_t east=0;if(!timezone_local_time(zone,at,time,&east))continue;
        if(!rolling&&date_text(time)!=selected)continue;const auto start=at-time.tm_min*60-time.tm_sec;if(columns.count(start))continue;
        if(columns.size()>=28){error_="Timeline column limit reached";return false;}const auto index=unsigned(columns.size());columns[start]=index;HistoryColumn column;column.utc=start;char label[40];std::snprintf(label,sizeof(label),"%02d:00 %c%02d:%02d",time.tm_hour,east<0?'-':'+',std::abs(east)/3600,(std::abs(east)/60)%60);column.label=label;column.complete=start+3600<=utc;next.hours.push_back(std::move(column));
    }
    for(const auto& key:keys){
        if(key.first>utc||key.first+3600<utc-std::time_t((std::clamp(retention,1u,30u)+2)*86400))continue;
        // Older dates only need validation once per UTC hour. On subsequent
        // refreshes read the chosen period, not every retained aircraft bucket.
        const bool in_period=!columns.empty()&&key.first+3600>columns.begin()->first&&key.first<columns.rbegin()->first+3600;
        if(!scan_dates&&!in_period)continue;
        HistoryBuffer disk;const HistoryBuffer* hour;
        if(history_buffer_&&history_buffer_->utc==key.first)hour=history_buffer_.get();
        else{
            if(!read_hour(store_,key.second,disk)){
                if(in_period)++next.unreadable_hours;
                continue;
            }
            hour=&disk;
        }
        if(hour->unreadable&&in_period)++next.unreadable_hours;
        std::array<int,60> mapping;mapping.fill(-1);
        for(unsigned minute=0;minute<60;++minute){const auto at=key.first+minute*60;std::tm time{};std::int32_t east=0;if(!timezone_local_time(zone,at,time,&east))continue;const auto day=date_text(time);
            if((hour->coverage&(std::uint64_t(1)<<minute))&&day>=oldest&&day<=today)dates.insert(day);
            if(at>utc||day<oldest||(rolling?at<utc-86400:day!=selected))continue;
            const std::time_t start=at-time.tm_min*60-time.tm_sec;
            auto found=columns.find(start);unsigned index;
            if(found==columns.end()){if(columns.size()>=28){error_="Timeline column limit reached";return false;}index=unsigned(columns.size());columns[start]=index;HistoryColumn column;column.utc=start;char label[40];std::snprintf(label,sizeof(label),"%02d:00 %c%02d:%02d",time.tm_hour,east<0?'-':'+',std::abs(east)/3600,(std::abs(east)/60)%60);column.label=label;column.complete=start+3600<=utc;next.hours.push_back(std::move(column));}
            else index=found->second;
            mapping[minute]=int(index);if(hour->coverage&(std::uint64_t(1)<<minute))coverage[index]|=std::uint64_t(1)<<unsigned(time.tm_min);
        }
        for(const auto& entry:hour->rows){std::uint32_t mask=0;for(unsigned minute=0;minute<60;++minute)if(mapping[minute]>=0&&(entry.second.minutes&(std::uint64_t(1)<<minute)))mask|=1u<<mapping[minute];if(!mask)continue;
            if(!identities.count(entry.first)&&identities.size()>=maximum_period_identities){error_="Timeline identity budget reached";return false;}auto& row=identities[entry.first];const auto& incoming=entry.second;
            if(!incoming.type.empty())row.type=incoming.type;if(!incoming.airline.empty())row.airline=incoming.airline;if(!incoming.registration.empty())row.registration=incoming.registration;if(!row.altitude)row.altitude=incoming.altitude;row.special|=incoming.special;row.columns|=mask;
        }
    }
    // Merge multiple ICAO24 records only where a verified common registration
    // establishes one aircraft, matching the existing daily counter's identity.
    ExternalMap<std::string,Identity> physical;
    for(const auto& entry:identities){const auto& source=entry.second;auto& row=physical[source.registration.empty()?"icao:"+entry.first:"reg:"+source.registration];row.columns|=source.columns;row.special|=source.special;if(!source.type.empty())row.type=source.type;if(!source.airline.empty())row.airline=source.airline;if(!row.altitude)row.altitude=source.altitude;}
    using Codes=std::set<std::string,std::less<std::string>,detail::PsramAllocator<std::string>>;Codes airlines,types;std::array<Codes,28> hourly_airlines,hourly_types;double altitude=0;unsigned altitude_count=0;
    for(const auto& item:physical){const auto& row=item.second;++next.aircraft;if(!row.airline.empty())airlines.insert(row.airline);if(!row.type.empty())types.insert(row.type);if(row.special)++next.special;if(row.altitude){altitude+=*row.altitude;++altitude_count;}
        for(unsigned index=0;index<next.hours.size();++index)if(row.columns&(1u<<index)){++next.hours[index].aircraft;if(!row.airline.empty())hourly_airlines[index].insert(row.airline);if(!row.type.empty())hourly_types[index].insert(row.type);}
    }
    next.airlines=airlines.size();next.types=types.size();if(altitude_count)next.average_altitude_ft=altitude/altitude_count;
    for(unsigned i=0;i<next.hours.size();++i){auto& hour=next.hours[i];hour.airlines=hourly_airlines[i].size();hour.types=hourly_types[i].size();hour.measured_minutes=bit_count(coverage[i]);if(!next.peak||hour.aircraft>next.hours[*next.peak].aircraft)next.peak=i;if(hour.complete&&hour.measured_minutes>=45&&(!next.quietest||hour.aircraft<next.hours[*next.quietest].aircraft))next.quietest=i;}
    history_dates_.assign(dates.begin(),dates.end());history_dates_zone_=zone+":"+std::to_string(retention);history_dates_hour_=utc/3600;
    next.dates.assign(dates.rbegin(),dates.rend());next.available=std::any_of(next.hours.begin(),next.hours.end(),[](const HistoryColumn& h){return h.measured_minutes>0;});next.partial=std::any_of(next.hours.begin(),next.hours.end(),[&](const HistoryColumn& h){return h.utc<=utc&&h.measured_minutes<45;});next.status=next.available?"Recorded observations · minute resolution":"Collecting observation history";
    out=std::move(next);return true;
}
}
