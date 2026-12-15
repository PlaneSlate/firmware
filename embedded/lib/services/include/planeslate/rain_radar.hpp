#pragma once
#include "planeslate/offline_map.hpp"

namespace planeslate {
inline constexpr auto rain_radar_manifest_url = "https://api.librewxr.net/public/weather-maps.json";
inline constexpr auto rain_radar_tile_host = "https://api.librewxr.net";
inline constexpr std::size_t rain_radar_tile_limit = 512 * 1024;
bool weather_radar_request_url(const std::string&,bool tile);

struct RainRadarFrame {
    MapFrame layer;
    std::time_t generated=0;
    unsigned color=2;
    bool covers(const MapViewport&,std::time_t utc) const;
};
struct RainRadarHealth {
    std::time_t frame=0,last_update=0,last_metadata=0;
    unsigned cached_tiles=0,cache_bytes=0,failures=0,memory_bytes=0,cache_hits=0;
    std::string error;
    std::vector<std::pair<unsigned,std::string>> colors;
};

class RainRadar {
public:
    explicit RainRadar(HttpTransport& http,Files* cache=nullptr,std::size_t cache_bytes=4*1024*1024,std::string base=rain_radar_tile_host)
        :http_(http),files_(cache),cache_limit_(cache_bytes),base_(std::move(base)){}
    void configure(unsigned color){color_=color;}
    // Called on the data task; the transport owns the asynchronous requests.
    void tick(const MapViewport&,unsigned tile_size,std::time_t utc,Millis now);
    void clear();
    std::shared_ptr<const RainRadarFrame> frame() const {return frame_;}
    const RainRadarHealth& health()const{return health_;}
private:
    struct TileRequest {
        MapViewport viewport;
        std::time_t generated;
        std::string url;
        unsigned size;
        unsigned color;
    };
    HttpTransport& http_;
    std::shared_ptr<const RainRadarFrame> frame_;
    std::optional<TileRequest> tile_;
    std::time_t generated_=0;
    std::string path_,host_;
    Millis next_manifest_=0,next_tile_=0;
    unsigned color_=2,manifest_failures_=0,tile_failures_=0;
    Files* files_;
    std::size_t cache_limit_;
    std::string base_;
    RainRadarHealth health_;
    struct Cached {std::string key;unsigned bytes;std::time_t used;};
    std::vector<Cached> cache_;
    bool cache_loaded_=false;
    void load_cache();
    void cache_tile(const std::string&,const std::string&,std::time_t);
};
}
