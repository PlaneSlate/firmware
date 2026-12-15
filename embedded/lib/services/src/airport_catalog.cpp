#include "planeslate/airport_catalog.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/sd_transfer.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/images.hpp"
#include <array>
#include <algorithm>
#include <cstring>
namespace planeslate {
namespace {
unsigned u32(const unsigned char* p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);}
int i32(const unsigned char* p){return static_cast<std::int32_t>(u32(p));}
bool exact(Reader& in,void* buffer,unsigned bytes){auto* p=static_cast<char*>(buffer);unsigned at=0;while(at<bytes){const auto n=in.read(p+at,bytes-at);if(n<=0||unsigned(n)>bytes-at)return false;at+=n;}return true;}
struct Record {unsigned id,offset,bytes;Position position;unsigned char type,filled;std::array<unsigned char,32> hash;};
bool record(Reader& in,unsigned i,unsigned count,unsigned total,Record& r){
    std::array<unsigned char,64> b{};if(!in.seek(16+std::size_t(i)*64)||!exact(in,b.data(),64))return false;
    r.id=u32(b.data());r.position={i32(b.data()+4)/1e6,i32(b.data()+8)/1e6};r.offset=u32(b.data()+12);r.bytes=u32(b.data()+16);r.type=b[20];r.filled=b[21];std::copy(b.begin()+24,b.begin()+56,r.hash.begin());
    return r.id&&r.id<=999999999&&valid_position(r.position)&&r.type<7&&r.filled<=1&&r.offset>=16+count*64&&r.bytes&&r.bytes<=32768&&r.offset<=total&&r.bytes<=total-r.offset;
}
std::optional<Airport> read_airport(Reader& in,const Record& r,std::string& error){
    error="seek/read";
    if(!in.seek(r.offset))return {};
    std::string raw(r.bytes,'\0');if(!exact(in,raw.data(),r.bytes))return {};
    std::array<unsigned char,32> hash{};picosha2::hash256(raw.begin(),raw.end(),hash.begin(),hash.end());
    error="checksum";
    if(hash!=r.hash)return {};
    error="JSON";
    detail::BudgetAllocator budget(131072,true);JsonDocument doc(&budget);if(!detail::parse(doc,raw))return {};
    Airport a;a.id=doc["id"].as<std::string>();a.name=doc["name"].as<std::string>();a.city=doc["city"].as<std::string>();a.country=doc["country_name"].as<std::string>();if(a.country.empty())a.country=doc["country"].as<std::string>();
    if(doc["maps"].is<JsonObjectConst>())serializeJson(doc["maps"],a.maps_json);
    a.icao=doc["icao"].as<std::string>();a.iata=doc["iata"].as<std::string>();a.position=r.position;a.type=static_cast<AirportType>(r.type);
    error="identity/text";
    if(a.id!="oa:"+std::to_string(r.id)||a.name.empty()||a.name.size()>800||a.city.size()>800||a.country.size()>800||a.icao.size()>4||a.iata.size()>3||(!a.iata.empty())!=bool(r.filled))return {};
    error="coordinates";
    // JSON may retain a coordinate at float precision; the binary index keeps
    // integer microdegrees. Allow sub-metre rounding, never use the rounded
    // JSON value for the displayed position or distance calculation.
    if(!doc["latitude"].is<double>()||!doc["longitude"].is<double>()||!valid_position({doc["latitude"].as<double>(),doc["longitude"].as<double>()})||std::abs(doc["latitude"].as<double>()-a.position.latitude)>1e-5||std::abs(doc["longitude"].as<double>()-a.position.longitude)>1e-5)return {};
    error="type/details";
    const char* types[]={"large_airport","medium_airport","small_airport","heliport","seaplane_base","balloonport","closed_airport"};if(doc["type"]!=types[r.type])return {};
    a.ident=doc["ident"].as<std::string>();a.description=doc["description"].as<std::string>();a.description_de=doc["description_de"].as<std::string>();a.description_en=doc["description_en"].as<std::string>();
    if(a.ident.size()>32||a.description.size()>2000||a.description_de.size()>2000||a.description_en.size()>2000)return {};
    const auto website=doc["website"].as<std::string>();
    if(website.rfind("https://",0)==0&&website.size()<=200&&website.find_first_of("\r\n\t \\")==std::string::npos){
        const auto host=website.substr(8,website.find_first_of("/?#",8)-8);
        if(host.find('.')!=std::string::npos&&host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.")==std::string::npos)
            a.website=website;
    }
    const auto wiki=doc["wikipedia_url"].as<std::string>();
    const auto wiki_host_end=wiki.find(".wikipedia.org/wiki/",8);
    if(wiki.rfind("https://",0)==0&&wiki_host_end!=std::string::npos&&wiki_host_end>8&&wiki.size()<=200&&
       wiki.size()>wiki_host_end+19&&wiki.find_first_not_of("abcdefghijklmnopqrstuvwxyz-",8)>=wiki_host_end&&
       wiki.find_first_of("\r\n\t \\")==std::string::npos)a.wikipedia_url=wiki;
    if(doc["gates"].is<unsigned>()){const auto gates=doc["gates"].as<unsigned>();if(gates>100000)return {};a.gates=gates;}
    if(doc["scheduled_service"].is<bool>())a.scheduled_service=doc["scheduled_service"].as<bool>();
    if(!doc["logo"].isNull()){
        const auto logo=doc["logo"];
        if(!logo["offset"].is<unsigned>()||!logo["bytes"].is<unsigned>()||!logo["width"].is<unsigned>()||!logo["height"].is<unsigned>())return {};
        a.logo.offset=logo["offset"];a.logo.bytes=logo["bytes"];a.logo.width=logo["width"];a.logo.height=logo["height"];a.logo.hash=logo["sha256"].as<std::string>();
        if(a.logo.bytes<57||a.logo.bytes>512*1024||!a.logo.width||a.logo.width>1024||!a.logo.height||a.logo.height>512||a.logo.hash.size()!=64||a.logo.hash.find_first_not_of("0123456789abcdef")!=std::string::npos)return {};
    }
    if(doc["elevation_m"].is<double>()){auto v=doc["elevation_m"].as<double>();if(!std::isfinite(v)||v < -1000||v>10000)return {};a.elevation_m=v;}
    if(doc["passengers"].is<std::uint64_t>()&&doc["passengers_year"].is<unsigned>()){auto y=doc["passengers_year"].as<unsigned>();if(y>=1900&&y<=2200&&doc["passengers"].as<std::uint64_t>()<=9007199254740991ULL){a.passengers=doc["passengers"].as<std::uint64_t>();a.passengers_year=y;}}
    if(!doc["runways"].is<JsonArrayConst>()||doc["runways"].size()>64)return {};
    for(auto row:doc["runways"].as<JsonArrayConst>()){
        AirportFacility f;f.first=row["ends"][0].as<std::string>();f.second=row["ends"][1].as<std::string>();f.surface=row["surface"].as<std::string>();if(f.first.size()>12||f.second.size()>12||f.surface.size()>80)return {};
        if(row["length_m"].is<double>())f.length_m=row["length_m"].as<double>();if(row["width_m"].is<double>())f.width_m=row["width_m"].as<double>();
        for(const auto v:{f.length_m,f.width_m})if(v&&(!std::isfinite(*v)||*v<0||*v>20000))return {};
        f.closed=row["closed"].as<bool>();f.lighted=row["lighted"].as<bool>();a.facilities.push_back(std::move(f));
    }
    error.clear();return a;
}
}
std::shared_ptr<const AirportList> AirportCatalog::nearby(Position center,double radius,const std::function<bool()>& current,const std::array<bool,7>& categories){
    error_.clear();
    const auto fail=[&](std::string reason)->std::shared_ptr<const AirportList>{error_=std::move(reason);return {};};
    if(current&&!current())return fail("Airport lookup cancelled");
    const auto active=installed_manifest(files_,"catalog");JsonDocument doc;
    if(!valid_position(center)||!std::isfinite(radius)||radius<=0||radius>20040||active.status!=ReadStatus::ok||deserializeJson(doc,active.data)||doc["airports"].isUnbound()){invalidate();return {};}
    const auto* shared_verification=files_.catalog_verification_cache();
    const bool verification_current=!shared_verification||shared_verification->verified(files_,active.data);
    if(cached_&&verification_current&&active.data==manifest_&&center.latitude==center_.latitude&&center.longitude==center_.longitude&&radius==radius_&&categories==categories_)return cached_;
    // New generations are verified once. Rows retain their own hashes for later SD corruption.
    if((active.data!=manifest_||!verification_current)&&!verify_catalog_generation(files_,active.data,&error_)){invalidate();return {};}
    const auto meta=doc["airports"];auto in=files_.open(meta["path"].as<std::string>());std::array<unsigned char,16> header{};
    if(!in||!exact(*in,header.data(),16)||(std::memcmp(header.data(),"PSA1",4)&&std::memcmp(header.data(),"PSA2",4)&&std::memcmp(header.data(),"PSA3",4)))return fail("Airport header unreadable");
    const unsigned count=u32(header.data()+4),total=meta["bytes"].as<unsigned>();
    if(count>150000||u32(header.data()+8)!=64||u32(header.data()+12)!=16+count*64||16+count*64>total)return fail("Airport header invalid");
    const double delta=radius/110.0,minimum=std::max(-90.0,center.latitude-delta),maximum=std::min(90.0,center.latitude+delta);
    unsigned lo=0,hi=count;Record r{};
    while(lo<hi){const auto mid=lo+(hi-lo)/2;if(!record(*in,mid,count,total,r))return fail("Airport index invalid");if(r.position.latitude<minimum)lo=mid+1;else hi=mid;}
    struct Candidate {double distance;Record record;};std::vector<Candidate> candidates;candidates.reserve(32);
    for(unsigned i=lo;i<count;++i){
        if(current&&!current())return {};if(!record(*in,i,count,total,r))return fail("Airport index invalid");if(r.position.latitude>maximum)break;
        if(r.type>=categories.size()||!categories[r.type])continue;
        const auto d=distance_km(center,r.position);if(d>radius)continue;
        auto at=std::lower_bound(candidates.begin(),candidates.end(),d,[](const Candidate& a,double b){return a.distance<b;});
        if(candidates.size()<32||at!=candidates.end()){candidates.insert(at,{d,r});if(candidates.size()>32)candidates.pop_back();}
    }
    auto result=std::make_shared<AirportList>();result->reserve(candidates.size());
    for(const auto& candidate:candidates){
        if(current&&!current())return {};std::string reason;auto a=read_airport(*in,candidate.record,reason);if(!a)return fail("Airport row invalid: oa:"+std::to_string(candidate.record.id)+" ("+reason+")");
        if(a->logo.bytes){if((std::memcmp(header.data(),"PSA2",4)&&std::memcmp(header.data(),"PSA3",4))||a->logo.offset<16+count*64||a->logo.offset>candidate.record.offset||a->logo.bytes>candidate.record.offset-a->logo.offset)return {};a->logo.path=meta["path"].as<std::string>();}
        if(!a->maps_json.empty()){if(std::memcmp(header.data(),"PSA3",4))return {};a->payload_path=meta["path"].as<std::string>();a->payload_start=16+count*64;a->payload_end=candidate.record.offset;}
        result->push_back(std::move(*a));
    }
    manifest_=active.data;center_=center;radius_=radius;categories_=categories;cached_=result;return result;
}
namespace {
class LogoReader final:public Reader {
    std::unique_ptr<Reader> reader_;unsigned offset_,size_,at_=0;
public:
    LogoReader(std::unique_ptr<Reader> r,unsigned offset,unsigned bytes):reader_(std::move(r)),offset_(offset),size_(bytes){}
    bool seek(std::size_t at)override{if(at>size_||!reader_->seek(std::size_t(offset_)+at))return false;at_=at;return true;}
    int read(char* p,std::size_t n)override{const auto limit=std::min<std::size_t>(n,size_-at_);if(!limit)return 0;const auto count=reader_->read(p,limit);if(count<0||unsigned(count)>limit)return -1;at_+=count;return count;}
};
class LogoFiles final:public Files {
    Files& source_;const Airport::Logo& logo_;
public:
    LogoFiles(Files& source,const Airport::Logo& logo):source_(source),logo_(logo){}
    std::unique_ptr<Reader> open(const std::string& path)override{if(path!="airport-logo.png")return {};auto r=source_.open(logo_.path);if(!r)return {};auto result=std::make_unique<LogoReader>(std::move(r),logo_.offset,logo_.bytes);if(!result->seek(0))return {};return result;}
    Blob read(const std::string&,std::size_t)override{return {ReadStatus::error,{}};}
    bool write_sync(const std::string&,const std::string&)override{return false;}
    bool remove(const std::string&)override{return false;}
    bool list(std::vector<std::string>&)override{return false;}
};
}
std::shared_ptr<const Image> airport_logo(Files& files,const Airport& a,Layout layout,const std::function<bool()>& current,unsigned max_width,unsigned max_height){
    if(!a.logo.bytes||!safe_relative_path(a.logo.path))return {};
    LogoFiles source(files,a.logo);LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="airport-logo.png";asset.hash=a.logo.hash;asset.bytes=a.logo.bytes;asset.width=a.logo.width;asset.height=a.logo.height;
    return decode_png(source,asset,max_width?std::min(max_width,480u):(layout==Layout::large?480:240),max_height?std::min(max_height,150u):(layout==Layout::large?150:75),current,true);
}
}
