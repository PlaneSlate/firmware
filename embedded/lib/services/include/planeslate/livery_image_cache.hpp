#pragma once
#include "planeslate/images.hpp"
#include <algorithm>
#include <vector>
namespace planeslate {
struct LiveryCacheMetrics {std::size_t bytes=0,entries=0;unsigned hits=0,misses=0,evictions=0,prefetched=0,ui_ready=0;};
// Data-worker owned. Published images remain immutable and use shared PSRAM pixels.
class LiveryImageCache {
public:
    struct Entry {std::string key;LiveryResult asset;std::shared_ptr<const Image> image;Millis prepared=0;};
    static constexpr std::size_t plus_budget=4*1024*1024,plus_entries=16;
    void configure(bool plus){if(plus_!=plus){clear();plus_=plus;}}
    void clear(){entries_.clear();measure();}
    bool contains(const std::string& key,Millis now)const{return std::any_of(entries_.begin(),entries_.end(),[&](const auto& e){return e.key==key&&valid(e,now);});}
    const Entry* get(const std::string& key,Millis now){
        auto found=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.key==key&&valid(e,now);});
        if(found==entries_.end()){++metrics_.misses;return nullptr;}
        ++metrics_.hits;std::rotate(found,found+1,entries_.end());return &entries_.back();
    }
    void store(Entry entry,const std::string& pinned={},bool background=false){
        entries_.erase(std::remove_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.key==entry.key;}),entries_.end());measure();
        if(plus_&&cost(entry)>plus_budget)return;
        while(!entries_.empty()&&(entries_.size()>=(plus_?plus_entries:2)|| (plus_&&metrics_.bytes+cost(entry)>plus_budget))){
            auto victim=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.key!=pinned;});
            if(victim==entries_.end())return;
            entries_.erase(victim);++metrics_.evictions;measure();
        }
        entries_.push_back(std::move(entry));if(background)++metrics_.prefetched;measure();
    }
    const std::vector<Entry>& entries()const{return entries_;}
    const LiveryCacheMetrics& metrics()const{return metrics_;}
private:
    bool plus_=false;std::vector<Entry> entries_;LiveryCacheMetrics metrics_;
    bool valid(const Entry& e,Millis now)const{return now>=e.prepared&&((plus_&&bool(e.image))||now-e.prepared<60000);}
    static std::size_t cost(const Entry& e){return sizeof(Entry)+e.key.size()+e.asset.path.size()+e.asset.hash.size()+e.asset.version.size()+(e.image?std::size_t(e.image->width)*e.image->height*4:0);}
    void measure(){metrics_.bytes=0;metrics_.entries=entries_.size();for(const auto& e:entries_)metrics_.bytes+=cost(e);}
};
}
