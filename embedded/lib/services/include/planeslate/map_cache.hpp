#pragma once
#include "planeslate/offline_map.hpp"
namespace planeslate {
unsigned map_tile_lifetime(const HttpReply&,std::uint64_t utc);
// Demand-only OSM/CARTO SD caches, isolated from manual packs.
class MapCache {
public:
    MapCache(Files& files,HttpTransport& http):files_(files),store_(files),http_(http){}
    unsigned downloaded() const { return downloaded_; }
    unsigned sd_hits() const { return sd_hits_; }
    unsigned sd_writes() const { return sd_writes_; }
    void configure(const std::string& style,const std::string& key);
    std::string attribution() const { return style_=="osm"||fallback()?"(c) OpenStreetMap contributors":stadia_style(style_)?"© OpenStreetMap contributors, © Stadia Maps, © Stamen Design, © OpenMapTiles":"© OpenStreetMap contributors, © CARTO"; }
    bool fallback() const { return style_!="osm"&&(key_.empty()||now_<carto_retry_); }
    const std::string& last_error() const { return error_; }
    bool can_download() const {
        const bool osm=style_=="osm"||fallback();
        return (!osm||(storage_&&now_>=retry_))&&utc_>=1704067200&&visible_&&visible_();
    }
    std::size_t memory_bytes() const { return memory_bytes_; }
    struct CartoTiming { unsigned samples=0, http=0, request_ms=0, process_ms=0; };
    CartoTiming carto_timing() const { return carto_timing_; }
    // Normally one network request per pass. A visible CARTO map can take
    // one more tile if the first request and cache write were quick.
    void begin(std::uint64_t utc,Millis now,bool storage,std::function<bool()> visible,bool background=false,
               bool fast_carto=false);
    void begin_cached(std::uint64_t utc,Millis now,bool storage);
    std::shared_ptr<const Image> tile(unsigned z,unsigned x,unsigned y);
private:
    HttpReply request_tile(const std::string& url);
    bool room(const std::string& key);
    bool provider_room(const std::string& key);
    void remember(const std::string& id,std::string png,std::uint64_t expires);
    std::shared_ptr<const Image> osm_tile(unsigned z,unsigned x,unsigned y);
    struct Entry { std::string png;std::uint64_t expires=0;Millis used=0; };
    std::map<std::string,Entry> memory_;
    std::size_t memory_bytes_=0;
    std::string style_="osm",key_;
    std::string provider_namespace_;
    std::string error_;
    Millis carto_retry_=0;
    Files& files_;AtomicStore store_;HttpTransport& http_;
    std::uint64_t utc_=0;Millis now_=0,retry_=0;
    bool storage_=false,background_=false,cache_only_=false;unsigned budget_=0,downloaded_=0;
    unsigned sd_hits_=0,sd_writes_=0;
    CartoTiming carto_timing_;
    std::function<bool()> visible_;
};
} // namespace planeslate
