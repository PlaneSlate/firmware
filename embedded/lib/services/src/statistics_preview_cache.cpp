#include "planeslate/statistics_preview_cache.hpp"
#include "planeslate/images.hpp"
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_memory_utils.h>
#endif
namespace planeslate {
std::size_t StatisticsPreviewCache::cost(const std::string& key,const StatisticsAsset& a){
    std::size_t bytes=sizeof(Entry)+key.capacity()+a.key.capacity()+a.fingerprint.capacity()+a.preview_state.capacity()+a.preview_source.capacity();
    if(a.image)bytes+=sizeof(Image)+std::size_t(a.image->width)*a.image->height*sizeof(std::uint32_t);
    if(a.catalog)bytes+=sizeof(DetailCatalog)+a.catalog->manufacturer.capacity()+a.catalog->model.capacity()+a.catalog->airline_name.capacity();
    if(a.airport)bytes+=sizeof(Airport)+a.airport->id.capacity()+a.airport->name.capacity()+a.airport->icao.capacity()+a.airport->iata.capacity();
    return bytes;
}
bool StatisticsPreviewCache::contains(const std::string& key,Millis now)const{
    for(const auto& e:entries_)if(e.key==key&&valid(e,now))return true;return false;
}
bool StatisticsPreviewCache::get(const std::string& key,Millis now,StatisticsAsset& asset){
    for(auto it=entries_.begin();it!=entries_.end();++it)if(it->key==key){
        if(!valid(*it,now)){metrics_.bytes-=it->bytes;entries_.erase(it);update_pinned();break;}
        it->used=++sequence_;asset=it->asset;++metrics_.hits;if(!asset.image)++metrics_.negative_hits;return true;
    }
    ++metrics_.misses;return false;
}
bool StatisticsPreviewCache::store(const std::string& key,Millis now,StatisticsAsset asset,bool prefetch){
#if defined(ARDUINO_ARCH_ESP32)
    // Never retain thumbnail pixels in scarce internal RAM.
    if(asset.image&&!esp_ptr_external_ram(asset.image->pixels.get()))return false;
#endif
    const auto bytes=cost(key,asset);if(!limit_||bytes>budget_)return false;
    const auto existing=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.key==key;});
    const auto old_bytes=existing==entries_.end()?0:existing->bytes;
    const auto old_count=existing==entries_.end()?0u:1u;
    const auto full=[&]{return entries_.size()+1-old_count>limit_||metrics_.bytes+bytes-old_bytes>budget_;};
    // The day's top-five previews may evict ordinary previews. No request can
    // evict a pinned entry, including a visible row from a different view.
    if(prefetch&&!pinned(key)&&full())return false;
    while(full()){
        auto oldest=entries_.end();
        for(auto it=entries_.begin();it!=entries_.end();++it)if(it->key!=key&&!pinned(it->key)&&(oldest==entries_.end()||it->used<oldest->used))oldest=it;
        if(oldest==entries_.end()){update_pinned();return false;}
        metrics_.bytes-=oldest->bytes;entries_.erase(oldest);++metrics_.evictions;
    }
    for(auto it=entries_.begin();it!=entries_.end();++it)if(it->key==key){metrics_.bytes-=it->bytes;entries_.erase(it);break;}
    entries_.push_back({key,std::move(asset),now,++sequence_,bytes});metrics_.bytes+=bytes;metrics_.entries=entries_.size();metrics_.peak_bytes=std::max(metrics_.peak_bytes,metrics_.bytes);update_pinned();return true;
}
void StatisticsPreviewCache::update_pinned(){
    metrics_.entries=entries_.size();metrics_.pinned_targets=pinned_.size();metrics_.pinned_entries=metrics_.pinned_images=0;
    metrics_.pinned.clear();metrics_.pinned.reserve(pinned_.size());
    for(const auto& key:pinned_){StatisticsPreviewDiagnostic d;d.key=key;d.state="pending";
        for(const auto& e:entries_)if(e.key==key){++metrics_.pinned_entries;d.image=bool(e.asset.image);if(d.image)++metrics_.pinned_images;d.state=e.asset.preview_state.empty()?(d.image?"ready":"image_unresolved"):e.asset.preview_state;d.source=e.asset.preview_source;break;}
        metrics_.pinned.push_back(std::move(d));}

}
void StatisticsPreviewCache::pin(std::vector<std::string> keys){
    std::sort(keys.begin(),keys.end());keys.erase(std::unique(keys.begin(),keys.end()),keys.end());
    if(keys.size()>15)keys.resize(15);pinned_=std::move(keys);update_pinned();
}
void StatisticsPreviewCache::clear(){entries_.clear();pinned_.clear();metrics_.bytes=metrics_.entries=0;update_pinned();++metrics_.invalidations;}
}
