#pragma once
#include <algorithm>
#include "planeslate/statistics_browser.hpp"
namespace planeslate {
struct StatisticsPreviewDiagnostic {std::string key,state,source;bool image=false;};
struct StatisticsPreviewMetrics {
    std::vector<StatisticsPreviewDiagnostic> pinned;
    std::size_t bytes=0,entries=0,peak_bytes=0;
    std::size_t pinned_targets=0,pinned_entries=0,pinned_images=0;
    unsigned hits=0,misses=0,negative_hits=0,loads=0,prefetched=0,evictions=0,invalidations=0;
    std::uint64_t load_us=0,max_load_us=0;
};
// Immutable, decoded thumbnails shared with snapshots. No file or network writes.
class StatisticsPreviewCache {
public:
    explicit StatisticsPreviewCache(std::size_t budget=2*1024*1024,unsigned entries=64):budget_(budget),limit_(entries){}
    bool get(const std::string&,Millis,StatisticsAsset&);
    bool contains(const std::string&,Millis)const;
    bool store(const std::string&,Millis,StatisticsAsset,bool prefetch=false);
    void pin(std::vector<std::string> keys);
    void clear();
    void loaded(std::uint64_t us,bool background){++metrics_.loads;if(background)++metrics_.prefetched;metrics_.load_us+=us;metrics_.max_load_us=std::max(metrics_.max_load_us,us);}
    const StatisticsPreviewMetrics& metrics()const{return metrics_;}
private:
    struct Entry {std::string key;StatisticsAsset asset;Millis at=0;std::uint64_t used=0;std::size_t bytes=0;};
    std::vector<Entry> entries_;std::size_t budget_;unsigned limit_;std::uint64_t sequence_=0;StatisticsPreviewMetrics metrics_;
    std::vector<std::string> pinned_;
    bool pinned(const std::string& key)const{return std::binary_search(pinned_.begin(),pinned_.end(),key);}
    void update_pinned();
    static std::size_t cost(const std::string&,const StatisticsAsset&);
    static bool valid(const Entry& e,Millis now){return bool(e.asset.image)||(now>=e.at&&now-e.at<120000);}
};
}
