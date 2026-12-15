#include "planeslate/map_cache.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <set>
#include <cctype>
#include <cstdio>
#include <limits>
namespace planeslate {
namespace {
constexpr std::size_t maximum=512*1024, record_limit=maximum+32;
constexpr std::uint64_t lifetime=7*24*60*60;
class Bytes final:public Files {
    const std::string& bytes_;
    class Input final:public Reader {
        const std::string& bytes_;std::size_t offset_=0;
    public:
        explicit Input(const std::string& b):bytes_(b){}
        int read(char* out,std::size_t n)override{n=std::min(n,bytes_.size()-offset_);std::memcpy(out,bytes_.data()+offset_,n);offset_+=n;return n;}
    };
public:
    explicit Bytes(const std::string& b):bytes_(b){}
    Blob read(const std::string&,std::size_t n)override{return bytes_.size()<=n?Blob{ReadStatus::ok,bytes_}:Blob{ReadStatus::error,{}};}
    std::unique_ptr<Reader> open(const std::string&)override{return std::make_unique<Input>(bytes_);}
    bool write_sync(const std::string&,const std::string&)override{return false;}
    bool remove(const std::string&)override{return false;}
    bool list(std::vector<std::string>&)override{return false;}
};
std::shared_ptr<const Image> decode(const std::string& bytes){
    if(bytes.size()>maximum)return {};
    Bytes files(bytes);LiveryResult a;a.status=LiveryStatus::exact;a.path="tile.png";
    a.bytes=bytes.size();a.width=a.height=256;a.hash=sha256(bytes);
    return decode_png(files,a,256,256,{},true);
}
std::uint64_t timestamp(const SavedBlob& b,std::size_t& end){
    if(b.status!=ReadStatus::ok)return 0;
    end=b.data.find('\n');if(end!=10)return 0;
    std::uint64_t value=0;for(std::size_t i=0;i<end;++i){char c=b.data[i];if(c<'0'||c>'9')return 0;value=value*10+c-'0';}
    return value;
}
bool tile_key(const std::string& key){return key.compare(0,5,"tile-")==0&&key.size()<40&&key.find_first_not_of("0123456789-",5)==std::string::npos;}
bool provider_key(const std::string& key){return key.compare(0,6,"cart1-")==0&&key.size()<64&&key.find_first_not_of("0123456789abcdef-",6)==std::string::npos;}
bool provider_record(const SavedBlob& saved,std::uint64_t& created,std::uint64_t& expires){
    std::size_t end=0;created=timestamp(saved,end);expires=0;
    if(created<1704067200||saved.data.size()<=22||saved.data[21]!='\n')return false;
    for(unsigned i=11;i<21;++i){const char c=saved.data[i];if(c<'0'||c>'9')return false;expires=expires*10+c-'0';}
    return expires>created&&expires-created<=lifetime;
}
// Respect provider freshness, capped at seven days (below CARTO's 30-day ceiling).
unsigned carto_lifetime(const HttpReply& reply,std::uint64_t utc){
    auto control=reply.cache_control;
    std::transform(control.begin(),control.end(),control.begin(),[](unsigned char c){return std::tolower(c);});
    if(control.find("no-store")!=std::string::npos||control.find("no-cache")!=std::string::npos)return 0;
    unsigned ttl=static_cast<unsigned>(lifetime);
    auto at=control.find("max-age=");
    if(at!=std::string::npos){
        at+=8;ttl=0;if(at<control.size()&&control[at]=='"')++at;
        if(at==control.size()||!std::isdigit(static_cast<unsigned char>(control[at])))return 0;
        while(at<control.size()&&std::isdigit(static_cast<unsigned char>(control[at]))) {
            ttl=static_cast<unsigned>(std::min<std::uint64_t>(std::numeric_limits<unsigned>::max(),static_cast<std::uint64_t>(ttl)*10+static_cast<unsigned>(control[at++]-'0')));
        }
    }else if(!reply.expires.empty()) {
        // IMF-fixdate in GMT, without the process-wide local timezone.
        unsigned day=0,year=0,hour=0,minute=0,second=0;char month[4]{},zone[4]{};int consumed=0;
        if(std::sscanf(reply.expires.c_str(),"%*3s, %u %3s %u %u:%u:%u %3s%n",&day,month,&year,&hour,&minute,&second,zone,&consumed)!=7||
           consumed!=static_cast<int>(reply.expires.size())||std::string(zone)!="GMT"||year<1970||year>9999||day<1||day>31||hour>23||minute>59||second>59)return 0;
        const std::string months="JanFebMarAprMayJunJulAugSepOctNovDec";const auto pos=months.find(month);
        if(pos==std::string::npos||pos%3)return 0;
        const unsigned m=pos/3+1;int y=year-(m<=2);const int era=y/400;
        const unsigned yo=y-era*400, doy=(153*(m>2?m-3:m+9)+2)/5+day-1;
        const auto days=static_cast<std::int64_t>(era)*146097+yo*365+yo/4-yo/100+doy-719468;
        const auto expires=days*86400+hour*3600+minute*60+second;
        if(expires<=static_cast<std::int64_t>(utc))return 0;
        return static_cast<unsigned>(std::min<std::uint64_t>(lifetime,expires-utc));
    }
    // Age belongs to the provider's full max-age, not our shorter retention cap.
    // A 30-day CDN tile aged 10 days is fresh; keep it at most another 7 days.
    return reply.age_seconds>=ttl?0:static_cast<unsigned>(std::min<std::uint64_t>(lifetime,ttl-reply.age_seconds));
}
}
unsigned map_tile_lifetime(const HttpReply& reply,std::uint64_t utc){return carto_lifetime(reply,utc);}
void MapCache::configure(const std::string& style,const std::string& key){
    const auto selected=valid_map_style(style)?style:"osm";
    const auto credential=valid_carto_key(key)?key:std::string{};
    if(selected==style_&&credential==key_)return;
    // Do not retain tiles or credentials from a previous service session.
    memory_.clear();memory_bytes_=0;carto_retry_=retry_=0;
    error_.clear();
    style_=selected;key_=credential;
    // Do not put API credentials in tile filenames or persisted records.
    provider_namespace_=style_!="osm"&&!stadia_style(style_)&&!key_.empty()?"cart1-"+sha256(style_+":"+key_).substr(0,16)+"-":std::string{};
}
void MapCache::begin(std::uint64_t utc,Millis now,bool storage,std::function<bool()> visible,bool background,
                     bool fast_carto){
    if(utc<utc_){memory_.clear();memory_bytes_=0;}
    utc_=utc;now_=now;storage_=storage;visible_=std::move(visible);budget_=fast_carto&&style_!="osm"&&!stadia_style(style_)&&!fallback()?2:1;background_=background;cache_only_=false;
    for(auto it=memory_.begin();it!=memory_.end();) {
        if(utc_<1704067200||utc_>=it->second.expires){memory_bytes_-=it->second.png.size();it=memory_.erase(it);}else ++it;
    }
}
void MapCache::begin_cached(std::uint64_t utc,Millis now,bool storage){
    begin(utc,now,storage,{});
    cache_only_=true;
}
HttpReply MapCache::request_tile(const std::string& url){
    return background_?http_.get_background(url,maximum):http_.get(url,maximum);
}
bool MapCache::room(const std::string& key){
    std::vector<std::string> names;if(!files_.list(names))return false;
    std::set<std::string> keys;
    for(const auto& name:names)if(name.size()>2&&(name.substr(name.size()-2)==".a"||name.substr(name.size()-2)==".b")){
        auto k=name.substr(0,name.size()-2);if(tile_key(k))keys.insert(k);
    }
    if(keys.count(key)||keys.size()<256)return true;
    // Never evict a tile before its minimum seven-day retention has elapsed.
    for(const auto& k:keys){auto b=store_.load(k,record_limit);std::size_t end=0;auto t=timestamp(b,end);
        if(t&&utc_>=t&&utc_-t>=lifetime)return store_.erase(k);
    }
    return false;
}
std::shared_ptr<const Image> MapCache::tile(unsigned z,unsigned x,unsigned y){
    if(z>16||x>=(1u<<z)||y>=(1u<<z))return {};
    if(style_=="osm"||key_.empty())return osm_tile(z,x,y);
    const auto id=std::to_string(z)+"-"+std::to_string(x)+"-"+std::to_string(y);
    auto it=memory_.find(id);
    if(it!=memory_.end()) { it->second.used=now_;return decode(it->second.png); }
    const auto disk_key=provider_namespace_+id;
    if(storage_&&!provider_namespace_.empty()&&utc_>=1704067200){
        const auto saved=store_.load(disk_key,record_limit);std::uint64_t created=0,expires=0;
        if(provider_record(saved,created,expires)&&utc_>=created&&utc_<expires){
            auto png=saved.data.substr(22);auto image=decode(png);
            if(image){if(!cache_only_)remember(id,std::move(png),expires);++sd_hits_;return image;}
        }
        if(!cache_only_&&saved.status!=ReadStatus::missing)store_.erase(disk_key);
    }
    if(now_<carto_retry_)return osm_tile(z,x,y);
    if(!budget_||utc_<1704067200||!visible_||!visible_())return {};
    --budget_;
    const bool stadia=stadia_style(style_);
    using Clock=std::chrono::steady_clock;
    const auto started=Clock::now();
    auto reply=request_tile((stadia?std::string("https://tiles.stadiamaps.com/tiles/")+stadia_tiles(style_):std::string("https://basemaps.cartocdn.com/rastertiles/")+carto_tiles(style_))+"/"+
        std::to_string(z)+"/"+std::to_string(x)+"/"+std::to_string(y)+".png"+(stadia?"?api_key=":"?key=")+key_);
    const auto received=Clock::now();
    if(reply.cancelled||reply.pending)return {};
    const auto elapsed_ms=[](auto duration){
        return static_cast<unsigned>(std::chrono::duration_cast<std::chrono::milliseconds>(duration).count());
    };
    const auto request_ms=reply.request_started_at&&now_>=*reply.request_started_at?
        static_cast<unsigned>(now_-*reply.request_started_at)+elapsed_ms(received-started):elapsed_ms(received-started);
    if(!stadia)carto_timing_={carto_timing_.samples+1,static_cast<unsigned>(std::max(0,reply.status)),request_ms,0};
    auto fresh=reply.status==200&&reply.error.empty()?decode(reply.body):nullptr;
    const auto ttl=carto_lifetime(reply,utc_);
    if(!fresh||!ttl){
        budget_=0;
        // Status and fixed reason only: never expose provider URLs or credentials.
        const std::string provider=stadia?"Stadia":"CARTO";
        error_=provider+(reply.status!=200?" HTTP "+std::to_string(reply.status):
            !reply.error.empty()?" incomplete response":!fresh?" PNG decode failed":" response freshness rejected");
        carto_retry_=now_+std::max<Millis>(300000,static_cast<Millis>(std::min(reply.retry_after_seconds,3600u))*1000);
        // The shared request budget stays spent; cached OSM may be used immediately.
        return osm_tile(z,x,y);
    }
    error_.clear();
    if(storage_&&!provider_namespace_.empty()&&provider_room(disk_key)){
        if(store_.save(disk_key,std::to_string(utc_)+"\n"+std::to_string(utc_+ttl)+"\n"+reply.body,record_limit))++sd_writes_;
    }
    remember(id,std::move(reply.body),utc_+ttl);
    const auto processed=Clock::now();
    if(!stadia)carto_timing_.process_ms=elapsed_ms(processed-received);
    if(processed-started>=std::chrono::milliseconds(500))budget_=0;
    ++downloaded_;return fresh;
}
void MapCache::remember(const std::string& id,std::string png,std::uint64_t expires){
    constexpr std::size_t capacity=1024*1024;
    while(!memory_.empty()&&(memory_.size()>=32||memory_bytes_+png.size()>capacity)){
        auto oldest=std::min_element(memory_.begin(),memory_.end(),[](const auto& a,const auto& b){return a.second.used<b.second.used;});
        memory_bytes_-=oldest->second.png.size();memory_.erase(oldest);
    }
    memory_bytes_+=png.size();memory_[id]={std::move(png),expires,now_};
}
bool MapCache::provider_room(const std::string& key){
    std::vector<std::string> names;if(!files_.list(names))return false;
    std::set<std::string> keys;
    for(const auto& name:names)if(name.size()>2&&(name.substr(name.size()-2)==".a"||name.substr(name.size()-2)==".b")){
        const auto k=name.substr(0,name.size()-2);if(provider_key(k))keys.insert(k);
    }
    if(keys.count(key)||keys.size()<128)return true;
    std::string oldest;std::uint64_t oldest_time=std::numeric_limits<std::uint64_t>::max();
    for(const auto& k:keys){std::uint64_t created=0,expires=0;
        if(!provider_record(store_.load(k,record_limit),created,expires)||utc_>=expires)return store_.erase(k);
        if(created<oldest_time){oldest_time=created;oldest=k;}
    }
    return !oldest.empty()&&store_.erase(oldest);
}
std::shared_ptr<const Image> MapCache::osm_tile(unsigned z,unsigned x,unsigned y){
    if(!storage_||z>16||x>=(1u<<z)||y>=(1u<<z))return {};
    const auto key="tile-"+std::to_string(z)+"-"+std::to_string(x)+"-"+std::to_string(y);
    auto saved=store_.load(key,record_limit);std::size_t end=0;auto stamp=timestamp(saved,end);
    auto image=stamp?decode(saved.data.substr(end+1)):nullptr;
    if(image)++sd_hits_;
    if(image&&(utc_<stamp||utc_-stamp<lifetime))return image;
    if(!budget_||utc_<1704067200||now_<retry_||!visible_||!visible_())return image;
    if(!room(key)){
        if(style_=="osm")error_="OSM tile cache full or unavailable";
        retry_=now_+300000;
        return image;
    }
    --budget_;
    auto reply=request_tile("https://tile.openstreetmap.org/"+std::to_string(z)+"/"+std::to_string(x)+"/"+std::to_string(y)+".png");
    if(reply.cancelled||reply.pending)return image;
    auto fresh=reply.status==200&&reply.error.empty()?decode(reply.body):nullptr;
    if(!fresh){
        if(style_=="osm")error_=reply.status&&reply.status!=200?"OSM HTTP "+std::to_string(reply.status):
            !reply.error.empty()||!reply.status?"OSM incomplete response":"OSM PNG decode failed";
        retry_=now_+std::max<Millis>(300000,static_cast<Millis>(std::min(reply.retry_after_seconds,3600u))*1000);
        return image;
    }
    if(saved.status==ReadStatus::error&&!store_.erase(key)){retry_=now_+300000;return image;}
    if(!store_.save(key,std::to_string(utc_)+"\n"+reply.body,record_limit)){retry_=now_+300000;return image;}
    if(style_=="osm")error_.clear();
    ++sd_writes_;++downloaded_;return fresh;
}
} // namespace planeslate
