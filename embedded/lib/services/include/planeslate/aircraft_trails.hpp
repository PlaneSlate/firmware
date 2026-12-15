#pragma once
#include "planeslate/domain.hpp"
#include <functional>

namespace planeslate {
constexpr Millis trail_lifetime=300000,trail_bucket=30000,trail_gap=120000;
constexpr std::size_t trail_points_per_aircraft=12;
inline constexpr bool detail_measurements_enabled=true;
inline constexpr unsigned detail_measurement_slots=32;
enum TrailPointFlag : std::uint8_t {
    trail_height_known=1,trail_ground_known=2,trail_on_ground=4,trail_break_before=8
};
struct TrailPoint {
    Millis at=0;
    std::int32_t latitude_e7=0,longitude_e7=0,barometric_ft=0;
    std::uint8_t flags=0;
    Position position()const{return {latitude_e7/1e7,longitude_e7/1e7};}
    bool starts_segment()const{return flags&trail_break_before;}
};
struct AircraftTrail {
    std::uint32_t key=0; // ICAO24 + 1; zero is an unused slot, including 000000.
    std::uint8_t first=0,count=0;
    std::uint16_t flags=0;
    Millis last_seen=0,first_seen=0;
    std::array<TrailPoint,trail_points_per_aircraft> points{};
    struct Measurement {Millis at=0;float altitude_ft=0,speed_kt=0,vertical_fpm=0;std::uint8_t flags=0;};
    // 10-second buckets, at most five minutes; flags: altitude, geometric,
    // speed, vertical rate, geometric vertical rate. Missing is never zero.
    std::array<Measurement,detail_measurement_slots> measurements{};
    std::uint8_t measurement_first=0,measurement_count=0;
    bool measurement_break_pending=false;
    const Measurement& measurement(unsigned i)const{return measurements[(measurement_first+i)%measurements.size()];}
    const TrailPoint& point(std::size_t index)const{return points[(first+index)%points.size()];}
};
struct TrailStorage {std::array<AircraftTrail,max_aircraft> aircraft{};};
constexpr Millis tracking_trail_lifetime=3600000;
constexpr std::size_t tracking_trail_points=300;
struct TrackingTrail {
    std::uint32_t key=0;
    std::uint16_t first=0,count=0,flags=0;
    Millis last_seen=0,first_seen=0;
    std::array<TrailPoint,tracking_trail_points> points{};
    const TrailPoint& point(std::size_t i)const{return points[(first+i)%points.size()];}
};
// Exactly one tracked identity per session, independent of the home radar pool.
class TrackingHistory {
public:
    explicit TrackingHistory(TrackingTrail* storage):storage_(storage){
        if(storage_){storage_->key=0;storage_->first=storage_->count=storage_->flags=0;storage_->last_seen=storage_->first_seen=0;storage_->points.fill(TrailPoint{});}
    }
    bool available()const{return storage_!=nullptr;}
    void select(std::uint64_t session,const std::string& icao24);
    bool observe(const Aircraft&,Millis);
    void expire(Millis);
    void copy_to(TrackingTrail& out)const{if(storage_)out=*storage_;else out={};}
    std::uint64_t revision()const{return revision_;}
    std::uint64_t epoch()const{return epoch_;}
    const TrackingTrail* trail()const{return storage_;}
private:
    TrackingTrail* storage_;
    std::uint64_t session_=0,revision_=0,epoch_=0;
    Millis clock_=0;
};
class TrackingTrailSnapshots {
public:
    using Allocate=std::function<std::shared_ptr<TrackingTrail>()>;
    explicit TrackingTrailSnapshots(const Allocate&);
    bool available()const{return buffers_[0]&&buffers_[1];}
    std::shared_ptr<const TrackingTrail> publish(const TrackingHistory&);
private:
    std::array<std::shared_ptr<TrackingTrail>,2> buffers_;
    std::shared_ptr<const TrackingTrail> latest_;
    std::uint64_t revision_=0,epoch_=0;
};
// Single data-worker owner. The caller supplies a bounded pool (PSRAM on ESP),
// never a task-stack buffer. There are no allocations or storage/network calls.
// Renderer publication uses the bounded immutable TrailSnapshots below.
class AircraftTrails {
public:
    explicit AircraftTrails(TrailStorage* storage):storage_(storage){clear();}
    bool available()const{return storage_!=nullptr;}
    bool observe(const Aircraft&,Millis now);
    // Mark failed/absent observations without fabricating a zero sample.
    void measurement_gap(const std::vector<Aircraft>* received=nullptr);
    void prune_ogn(const std::vector<PositionedAircraft>&);
    void expire(Millis now);
    void clear();
    const AircraftTrail* find(const std::string& icao24)const;
    std::size_t aircraft_count()const;
    std::size_t point_count()const;
    void copy_to(TrailStorage& destination)const;
    std::uint64_t revision()const{return revision_;}
    std::uint64_t epoch()const{return epoch_;}
private:
    TrailStorage* storage_;
    Millis clock_=0;
    std::uint64_t revision_=0;
    std::uint64_t epoch_=0;
};
// Two immutable render buffers plus the collector; busy readers delay a copy
// instead of allocating another pool. Access to the publisher is worker-only.
class TrailSnapshots {
public:
    using Allocate=std::function<std::shared_ptr<TrailStorage>()>;
    explicit TrailSnapshots(const Allocate&);
    bool available()const{return buffers_[0]&&buffers_[1];}
    std::shared_ptr<const TrailStorage> publish(const AircraftTrails&);
private:
    std::array<std::shared_ptr<TrailStorage>,2> buffers_;
    std::shared_ptr<const TrailStorage> latest_;
    std::uint64_t revision_=0;
    std::uint64_t epoch_=0;
};
static_assert(sizeof(TrailPoint)==24,"Keep the trail pool compact on both targets");
static_assert(sizeof(TrailStorage)<=280*1024,"Trail storage exceeds its fixed PSRAM budget");
static_assert(sizeof(TrackingTrail)<=7300,"Keep a single tracking ring within its PSRAM budget");
}
