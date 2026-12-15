#pragma once
#include "planeslate/aircraft_details.hpp"
#include "planeslate/airport_catalog.hpp"
namespace planeslate {
struct LiveSnapshot;
enum class NearbySort : unsigned {distance,altitude,speed};
struct StatisticsRow {
    std::string key,name,code;
    Aircraft aircraft;
    double distance=0;
    std::size_t count=0;
    std::optional<Position> airport_position;
    bool verified_airline=false;
};
using StatisticsRows=std::vector<StatisticsRow,detail::PsramAllocator<StatisticsRow>>;
struct StatisticsRequest {
    unsigned kind=0,tab=0; // 1: nearby, 2: current groups, 3: daily ranking
    std::vector<StatisticsRow> rows; // Only the five visible rows cross the worker boundary.
};
struct StatisticsAsset {
    std::string key,fingerprint,preview_state,preview_source;
    std::shared_ptr<const Image> image;
    std::shared_ptr<const DetailCatalog> catalog;
    std::shared_ptr<const Airport> airport;
};
std::string statistics_operator(const Aircraft&);
std::string statistics_operator(const StatisticsRow&);
std::string statistics_airline_code(const StatisticsRow&);
Aircraft statistics_detail_aircraft(const StatisticsRow&);
StatisticsRows nearby_rows(const LiveSnapshot&,NearbySort,unsigned filter_kind=0,const std::string& filter={});
StatisticsRows nearby_groups(const LiveSnapshot&,bool types);
StatisticsRows daily_rows(const LiveSnapshot&,unsigned tab);
StatisticsRows daily_top_rows(const LiveSnapshot&,unsigned tab);
}
