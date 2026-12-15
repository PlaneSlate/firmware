#include "planeslate/rain_radar.hpp"
#include <ArduinoJson.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace planeslate {
namespace {
constexpr std::time_t max_age=30*60;
constexpr double mercator_limit=85.05112878;

bool fresh(std::time_t time,std::time_t utc){
    return time>=1704067200&&time<=utc+60&&utc-time<=max_age;
}

Millis retry_delay(const HttpReply& reply){
    return std::clamp(reply.retry_after_seconds,60u,3600u)*1000ull;
}

bool valid_path(const std::string& path){
    constexpr std::size_t prefix_size=10;
    return path.rfind("/v2/radar/",0)==0&&path.size()>prefix_size&&path.size()<=64&&
        path.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_",prefix_size)==std::string::npos;
}

MapViewport source_viewport(const MapViewport& target,unsigned size){
    const double tile_span=size; // LibreWXR point windows span size native Mercator pixels.
    const double span=std::max(target.source_width,target.source_height)*1.15;
    const auto zoom=std::clamp(static_cast<int>(std::floor(target.zoom+std::log2(tile_span/span))),0,12);
    constexpr double pi=3.14159265358979323846;
    const auto latitude=std::clamp(target.center.latitude,-mercator_limit,mercator_limit);
    const Position center{std::round(latitude*100000)/100000,std::round(target.center.longitude*100000)/100000};
    const double world=std::ldexp(256.,zoom);
    const double x=(center.longitude+180)/360*world;
    const double y=(1-std::asinh(std::tan(center.latitude*pi/180))/pi)/2*world;
    // The public point-window API snaps the center to its nearest native pixel.
    return {center,size,size,static_cast<unsigned>(zoom),std::round(x)-tile_span/2.,std::round(y)-tile_span/2.,tile_span,tile_span};
}
bool valid_host(const std::string& host){
    if(host.rfind("https://",0)!=0||host.size()>200||host.size()<9)return false;
    return host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:",8)==std::string::npos;
}
}

bool weather_radar_request_url(const std::string& url,bool tile){
    const auto path=url.find('/',8);
    if(path==std::string::npos||!valid_host(url.substr(0,path)))return false;
    if(!tile)return url.substr(path)=="/public/weather-maps.json";
    const auto value=url.substr(path);
    return value.rfind("/v2/radar/",0)==0&&value.size()<200&&value.size()>4&&value.substr(value.size()-4)==".png"&&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/._-")==std::string::npos&&value.find("..") == std::string::npos;
}

bool RainRadarFrame::covers(const MapViewport& view,std::time_t utc) const {
    if(!fresh(generated,utc)||view.source_width<=0||view.source_height<=0)return false;
    const auto& source=layer.viewport;
    const double scale=std::ldexp(1.,int(source.zoom)-int(view.zoom));
    const double world=std::ldexp(256.,source.zoom);
    double x=view.left*scale-source.left;
    x-=std::round((x+view.source_width*scale/2-source.source_width/2)/world)*world;
    const double y=view.top*scale-source.top;
    return x>=0&&y>=0&&x+view.source_width*scale<=source.source_width&&y+view.source_height*scale<=source.source_height;
}

void RainRadar::clear(){
    frame_.reset();
    tile_.reset();
    health_.memory_bytes=0;
}
void RainRadar::load_cache(){
    if(cache_loaded_||!files_)return;
    std::vector<std::string> names;if(!files_->list(names))return;cache_loaded_=true;
    auto saved=AtomicStore(*files_).load("weather-cache",8192);
    JsonDocument doc;if(saved.status==ReadStatus::ok)deserializeJson(doc,saved.data);
    for(auto row:doc.as<JsonArrayConst>()){
        const auto key=row["key"].as<std::string>();const auto bytes=row["bytes"]|0u;
        if(cache_.size()>=16||key.size()!=64||key.find_first_not_of("0123456789abcdef")!=std::string::npos||!bytes||bytes>rain_radar_tile_limit||health_.cache_bytes+bytes>cache_limit_)continue;
        cache_.push_back({key,bytes,row["used"]|std::time_t(0)});health_.cache_bytes+=bytes;
    }
    // Reclaim only our hash-named tiles orphaned by interrupted writes.
    for(const auto& name:names)if(name.size()==68&&name.substr(64)==".png"&&name.substr(0,64).find_first_not_of("0123456789abcdef")==std::string::npos&&
        std::none_of(cache_.begin(),cache_.end(),[&](const auto& c){return name==c.key+".png";}))files_->remove(name);
    health_.cached_tiles=cache_.size();
}
void RainRadar::cache_tile(const std::string& key,const std::string& png,std::time_t utc){
    if(!files_||png.size()>cache_limit_)return;
    for(auto it=cache_.begin();it!=cache_.end();)if(it->key==key){health_.cache_bytes-=it->bytes;it=cache_.erase(it);}else ++it;
    while(!cache_.empty()&&(cache_.size()>=16||health_.cache_bytes+png.size()>cache_limit_)){
        const auto old=std::min_element(cache_.begin(),cache_.end(),[](const auto& a,const auto& b){return a.used<b.used;});
        if(!files_->remove(old->key+".png"))return;
        health_.cache_bytes-=old->bytes;cache_.erase(old);
    }
    if(!files_->write_sync(key+".png",png))return;
    cache_.push_back({key,static_cast<unsigned>(png.size()),utc});health_.cache_bytes+=png.size();health_.cached_tiles=cache_.size();
    JsonDocument doc;auto rows=doc.to<JsonArray>();for(const auto& c:cache_){auto row=rows.add<JsonObject>();row["key"]=c.key;row["bytes"]=c.bytes;row["used"]=c.used;}
    std::string body;serializeJson(doc,body);AtomicStore(*files_).save("weather-cache",body,8192);
}

void RainRadar::tick(const MapViewport& target,unsigned size,std::time_t utc,Millis now){
    if(!target.width||target.source_width<=0||target.source_height<=0||!valid_position(target.center))return;
    load_cache();
    if(!tile_&&now>=next_manifest_){
        auto reply=http_.get_background(base_+"/public/weather-maps.json",16384);
        if(reply.pending||reply.cancelled)return;
        JsonDocument doc;
        std::time_t newest=0;
        std::string path;
        if(reply.status==200&&reply.error.empty()&&
           !deserializeJson(doc,reply.body,DeserializationOption::NestingLimit(6))&&valid_host(doc["host"].as<std::string>())){
            for(JsonObjectConst item:doc["radar"]["past"].as<JsonArrayConst>()){
                const auto time=item["time"].as<std::time_t>();
                const auto candidate=item["path"].as<std::string>();
                if(time>newest&&fresh(time,utc)&&valid_path(candidate)){
                    newest=time;
                    path=candidate;
                }
            }
            health_.colors.clear();
            for(JsonObjectConst scheme:doc["radar"]["colorSchemes"].as<JsonArrayConst>()){
                const auto id=scheme["id"]|999u;const auto name=scheme["name"].as<std::string>();
                if(id<=255&&name.size()<=64&&health_.colors.size()<32)health_.colors.emplace_back(id,name);
            }
        }
        health_.last_metadata=utc;
        if(newest){manifest_failures_=0;health_.error.clear();}
        else{++health_.failures;manifest_failures_=std::min(manifest_failures_+1,6u);health_.error="LibreWXR metadata unavailable (HTTP "+std::to_string(reply.status)+")";}
        next_manifest_=now+(newest?300000ull:std::max(retry_delay(reply),std::min<Millis>(3600000,30000ull<<manifest_failures_)));
        if(newest>=generated_&&newest){
            generated_=newest;
            path_=std::move(path);
            host_=doc["host"].as<std::string>();
        }
    }
    if(!tile_){
        if(!fresh(generated_,utc)||now<next_tile_||(frame_&&frame_->generated==generated_&&frame_->color==color_&&frame_->covers(target,utc)))return;
        if(!health_.colors.empty()&&std::none_of(health_.colors.begin(),health_.colors.end(),[&](const auto& c){return c.first==color_;})){
            health_.error="Selected LibreWXR color scheme is unavailable";return;
        }
        const auto viewport=source_viewport(target,size);
        char coords[96];
        std::snprintf(coords,sizeof(coords),"/%u/%u/%.5f/%.5f/%u/1_0.png",
                      size,viewport.zoom,viewport.center.latitude,viewport.center.longitude,color_);
        tile_=TileRequest{viewport,generated_,host_+path_+coords,size,color_};
    }
    const auto key=sha256(tile_->url);
    HttpReply reply;bool cached=false;
    if(files_&&std::any_of(cache_.begin(),cache_.end(),[&](const auto& c){return c.key==key;})){
        auto blob=files_->read(key+".png",rain_radar_tile_limit);
        if(blob.status==ReadStatus::ok){reply.status=200;reply.body=std::move(blob.data);cached=true;}
    }
    if(!cached)reply=http_.get_background(tile_->url,rain_radar_tile_limit);
    if(reply.pending||reply.cancelled)return;
    std::shared_ptr<const Image> image;
    if(reply.status==200&&reply.error.empty()&&fresh(tile_->generated,utc))
        image=decode_network_tile(reply.body,tile_->size);
    if(!image){++health_.failures;tile_failures_=std::min(tile_failures_+1,6u);health_.error="LibreWXR tile unavailable or invalid (HTTP "+std::to_string(reply.status)+")";
        if(cached&&files_){files_->remove(key+".png");for(auto it=cache_.begin();it!=cache_.end();)if(it->key==key){health_.cache_bytes-=it->bytes;it=cache_.erase(it);}else ++it;health_.cached_tiles=cache_.size();}
    }
    next_tile_=now+(image?1000ull:std::max(retry_delay(reply),std::min<Millis>(3600000,30000ull<<tile_failures_)));
    if(image){
        auto result=std::make_shared<RainRadarFrame>();
        result->generated=tile_->generated;
        result->color=tile_->color;
        result->layer.viewport=tile_->viewport;
        const auto* pixels=image->pixels.get();
        if(std::any_of(pixels,pixels+image->width*image->height,[](auto px){return (px&255)!=0;}))
            result->layer.image=std::move(image);
        frame_=std::move(result);
        tile_failures_=0;health_.error.clear();health_.frame=tile_->generated;health_.last_update=utc;
        health_.memory_bytes=frame_->layer.image?frame_->layer.image->width*frame_->layer.image->height*4:0;
        if(cached){++health_.cache_hits;for(auto& c:cache_)if(c.key==key)c.used=utc;}
        else cache_tile(key,reply.body,utc);
    }
    tile_.reset();
}
}
