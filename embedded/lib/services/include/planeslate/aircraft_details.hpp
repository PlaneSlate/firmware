#pragma once
#include "planeslate/catalog_library.hpp"
#include "planeslate/aircraft_trails.hpp"
namespace planeslate {
struct DetailCatalog {
    std::string key,status,manufacturer,model,description_de,description_en,wikipedia_de,wikipedia_en,sources,sources_de,variant,range_definition;
    std::optional<double> length_m,span_m,height_m,range_km,mtow_kg;
    std::optional<unsigned> seats_min,seats_max;
    std::string typical_seats,engine_type,engine_count,wake_category;
    std::string airline_id,airline_name,full_name,country,country_code,iata,icao,callsign;
    std::string airline_description_de,airline_description_en,airline_wikipedia_de,airline_wikipedia_en,airline_sources,airline_sources_de;
};
DetailCatalog load_detail_catalog(CatalogLibrary&,const Aircraft&);
bool valid_article_url(const std::string&);
std::string detail_article(const std::string& de,const std::string& en,bool german,bool& fallback);
std::string squawk_text(std::optional<std::uint16_t>);
struct SquawkRule {unsigned first,last;const char *scope,*title_de,*title_en,*description_de,*description_en,*category,*status,*source,*checked;};
inline constexpr const char* squawk_reference_version="2026-11-03.1";
const std::vector<SquawkRule>& squawk_rules();
const SquawkRule* international_squawk(std::optional<std::uint16_t>);
std::string squawk_meaning(std::optional<std::uint16_t>,bool german);
std::string squawk_explanation(std::optional<std::uint16_t>,bool german);
const AircraftTrail* detail_trail(const TrailStorage*,const std::string&);
struct ProximityEstimate {std::optional<double> minimum_km;int trend=0;bool trend_known=false;};
ProximityEstimate proximity_estimate(const AircraftTrail*,Position,Millis);
struct AirlineDaySummary {bool available=false,partial=true;std::string day;unsigned encounters=0,aircraft=0;std::vector<TodayRank> types;};
// One conservative encounter per ICAO24 and operator per local calendar day.
// Callsign changes and restarts cannot create additional encounters.
class AirlineDayStore {
public:
    explicit AirlineDayStore(Files& files):store_(files){}
    bool observe(const std::string& day,const std::vector<PositionedAircraft>&);
    AirlineDaySummary summary(const std::string& id)const;
private:
    struct Row {std::string id,airline,type;};
    AtomicStore store_;std::string day_;bool ready_=false,partial_=true;
    std::vector<Row,detail::PsramAllocator<Row>> rows_;
};
}
