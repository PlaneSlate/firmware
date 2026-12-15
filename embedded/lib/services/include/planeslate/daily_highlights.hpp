#pragma once

#include "planeslate/images.hpp"
#include <set>

namespace planeslate {
inline constexpr unsigned mini_today_art_width=440,mini_today_art_height=122;
inline constexpr unsigned plus_today_lead_art_width=600,plus_today_lead_art_height=188;
inline constexpr unsigned plus_today_side_art_width=464,plus_today_side_art_height=124;
enum class HighlightKind { special, rare, closest, low, heavy, unusual_operator, nearby };
const char* highlight_kind_key(HighlightKind);
struct DailyHighlight {
    HighlightKind kind=HighlightKind::closest;
    Aircraft aircraft;
    double distance_km=0;
    std::time_t closest_at=0;
    std::optional<double> height_above_observer_m;
    bool heavy=false;
    std::string airline_name,type_name,special_name,artwork_key;
    std::shared_ptr<const Image> image;
};
struct TodayHighlights {
    std::string day,scope;
    std::vector<DailyHighlight> rows;
};

std::string daily_highlight_scope(Position,Radius,const std::string& timezone);

class DailyHighlights {
public:
    explicit DailyHighlights(Files& files):store_(files){}
    void update(const std::string& scope,const std::string& day,std::time_t utc,Millis now,
                const std::vector<PositionedAircraft>* fresh,std::time_t sample_floor=0,
                std::optional<double> observer_elevation_m={});
    using PrepareHighlight=std::function<bool(DailyHighlight&,std::size_t)>;
    std::vector<DailyHighlight> selection(const PrepareHighlight& prepare={})const;
private:
    struct Pass {
        DailyHighlight closest;
        std::time_t last_seen=0;
        unsigned misses=0;
    };
    using Rows=std::map<std::string,Pass,std::less<std::string>,
        detail::PsramAllocator<std::pair<const std::string,Pass>>>;
    using Days=std::map<std::string,std::set<std::string>>;
    AtomicStore store_;
    std::string scope_,day_;
    Rows current_,completed_;
    Days days_,operators_by_day_;
    Millis next_save_=0;
    bool dirty_=false;
    void load();
    void save(Millis);
    void complete(const Pass&);
};
}
