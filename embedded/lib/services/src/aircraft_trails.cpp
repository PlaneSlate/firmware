#include "planeslate/aircraft_trails.hpp"
#include <algorithm>
#include <cmath>

namespace planeslate {
namespace {
constexpr std::uint16_t break_pending=1;
std::uint32_t key(const std::string& id){
    return aircraft_trail_key(id);
}
// Both policies accept exactly the same real, timestamped observations.
std::optional<Millis> observation_time(const Aircraft& a,Millis now){
    if(!a.position||!valid_position(*a.position)||!a.position_age_reference||
       *a.position_age_reference>now||!a.position_seen_seconds||!std::isfinite(*a.position_seen_seconds)||
       *a.position_seen_seconds<0||*a.position_seen_seconds>=300)return {};
    const auto age=static_cast<Millis>(std::ceil(double(*a.position_seen_seconds)*1000));
    if(age>*a.position_age_reference)return {};
    const auto at=*a.position_age_reference-age;
    if(now-at>=trail_lifetime)return {};
    return at;
}
template<class Track> bool append_observation(Track& track,const Aircraft& a,Millis at){
    bool start=true;
    if(track.count){
        if(at<=track.last_seen)return false;
        const auto& previous=track.point(track.count-1);
        const auto distance=distance_km(previous.position(),*a.position);
        if(distance<0.001){track.last_seen=at;return false;}
        const auto elapsed=at-previous.at;
        start=elapsed>trail_gap||(track.flags&break_pending);
        const bool both_ground=(previous.flags&trail_on_ground)&&a.on_ground.value_or(false);
        const double maximum_km=(both_ground?0.15:0.3)+(both_ground?0.10:1.20)*elapsed/1000.0;
        if(elapsed<=trail_gap&&distance>maximum_km){track.flags|=break_pending;return false;}
    }
    TrailPoint point;
    point.at=at;point.latitude_e7=std::lround(a.position->latitude*1e7);point.longitude_e7=std::lround(a.position->longitude*1e7);
    if(a.barometric_altitude_ft){point.barometric_ft=*a.barometric_altitude_ft;point.flags|=trail_height_known;}
    else if(a.ogn_only()&&a.geometric_altitude_ft){point.barometric_ft=std::lround(*a.geometric_altitude_ft);point.flags|=trail_height_known;}
    if(a.on_ground){point.flags|=trail_ground_known;if(*a.on_ground)point.flags|=trail_on_ground;}
    if(start)point.flags|=trail_break_before;
    bool replace=track.count>=2&&!start&&track.point(track.count-1).at/trail_bucket==at/trail_bucket&&
        !track.point(track.count-1).starts_segment();
    if(replace)track.points[(track.first+track.count-1)%track.points.size()]=point;
    else{
        if(track.count==track.points.size()){track.first=(track.first+1)%track.points.size();--track.count;}
        track.points[(track.first+track.count)%track.points.size()]=point;++track.count;
    }
    track.last_seen=at;track.flags=0;return true;
}
void reset_tracking(TrackingTrail& trail,std::uint32_t identity){
    trail.key=identity;trail.first=trail.count=trail.flags=0;trail.last_seen=trail.first_seen=0;
    trail.points.fill(TrailPoint{});
}
}
void AircraftTrails::prune_ogn(const std::vector<PositionedAircraft>& population){
    if(!storage_)return;
    for(auto& trail:storage_->aircraft)if(trail.key>0x1000000&&std::none_of(population.begin(),population.end(),[&](const auto& p){
        return p.aircraft.ogn_only()&&aircraft_trail_key(p.aircraft.icao24)==trail.key;
    })){trail=AircraftTrail{};++revision_;}
}
void AircraftTrails::clear(){
    if(storage_)for(auto& aircraft:storage_->aircraft)aircraft={};
    clock_=0;
    ++revision_;++epoch_;
}
void AircraftTrails::expire(Millis now){
    if(!storage_)return;
    if(now==clock_)return;
    if(now<clock_)clear(); // Monotonic clock epoch changed; never retain future points.
    clock_=now;
    for(auto& track:storage_->aircraft){
        while(track.count){
            const auto at=track.point(0).at;
            if(now>=at&&now-at<trail_lifetime)break;
            track.first=(track.first+1)%track.points.size();--track.count;++revision_;
        }
        while(track.measurement_count){const auto at=track.measurement(0).at;if(now>=at&&now-at<trail_lifetime)break;track.measurement_first=(track.measurement_first+1)%track.measurements.size();--track.measurement_count;++revision_;}
        if(!track.count&&!track.measurement_count&&(!track.last_seen||now<track.last_seen||now-track.last_seen>=trail_lifetime))track={};
    }
}
void AircraftTrails::measurement_gap(const std::vector<Aircraft>* received){
    if(!storage_||!detail_measurements_enabled)return;
    for(auto& track:storage_->aircraft)if(track.key){
        bool found=false;if(received)for(const auto& a:*received)if(key(a.icao24)==track.key&&a.seen_seconds&&std::isfinite(*a.seen_seconds)&&*a.seen_seconds>=0&&*a.seen_seconds<300){found=true;break;}
        if(!found)track.measurement_break_pending=true;
    }
}
bool AircraftTrails::observe(const Aircraft& a,Millis now){
    expire(now);
    const auto identity=key(a.icao24);
    const auto at=observation_time(a,now);
    if(!storage_||!identity)return false;
    std::optional<Millis> measured;
    if(detail_measurements_enabled&&a.seen_seconds&&std::isfinite(*a.seen_seconds)&&*a.seen_seconds>=0&&*a.seen_seconds<300){
        const auto reference=a.observed_at.value_or(a.position_age_reference.value_or(now));
        const auto age=Millis(std::ceil(*a.seen_seconds*1000));if(reference<=now&&age<=reference&&now-(reference-age)<trail_lifetime)measured=reference-age;
    }
    if(!at&&!measured)return false;
    AircraftTrail* track=nullptr;
    for(auto& item:storage_->aircraft)if(item.key==identity){track=&item;break;}
    if(!track){
        for(auto& item:storage_->aircraft)if(!item.key){track=&item;break;}
        if(!track)track=&*std::min_element(storage_->aircraft.begin(),storage_->aircraft.end(),
            [](const auto& left,const auto& right){return left.last_seen<right.last_seen;});
        *track={};track->key=identity;track->first_seen=at?*at:*measured;
    }
    bool changed=false;
    if(measured){
        AircraftTrail::Measurement point;point.at=*measured;
        if(a.barometric_altitude_ft){point.altitude_ft=float(*a.barometric_altitude_ft);point.flags|=1;}
        else if(a.geometric_altitude_ft&&std::isfinite(*a.geometric_altitude_ft)){point.altitude_ft=float(*a.geometric_altitude_ft);point.flags|=3;}
        if(a.speed_kt&&std::isfinite(*a.speed_kt)){point.speed_kt=float(*a.speed_kt);point.flags|=4;}
        if(a.vertical_rate_fpm&&std::isfinite(*a.vertical_rate_fpm)){point.vertical_fpm=float(*a.vertical_rate_fpm);point.flags|=8;if(a.vertical_rate_geometric)point.flags|=16;}
        if(!point.flags)track->measurement_break_pending=true;
        if(point.flags&&track->measurement_break_pending)point.flags|=32;
        const auto* previous=track->measurement_count?&track->measurement(track->measurement_count-1):nullptr;
        // A repeated unchanged source sample is not a new measurement.
        const bool duplicate=previous&&point.at<=previous->at+1000&&(point.flags&31)==(previous->flags&31)&&point.altitude_ft==previous->altitude_ft&&point.speed_kt==previous->speed_kt&&point.vertical_fpm==previous->vertical_fpm;
        if(point.flags&&(!previous||point.at>previous->at)&&!duplicate){
            const bool replace=previous&&previous->at/10000==point.at/10000;
            if(replace){point.flags|=previous->flags&32;track->measurements[(track->measurement_first+track->measurement_count-1)%track->measurements.size()]=point;}
            else{if(track->measurement_count==track->measurements.size()){track->measurement_first=(track->measurement_first+1)%track->measurements.size();--track->measurement_count;}track->measurements[(track->measurement_first+track->measurement_count)%track->measurements.size()]=point;++track->measurement_count;}
            changed=true;
            track->measurement_break_pending=false;
        }
    }
    if(at)changed=append_observation(*track,a,*at)||changed;
    if(changed)++revision_;return changed;
}
void TrackingHistory::select(std::uint64_t session,const std::string& id){
    const auto identity=key(id);
    if(storage_&&(session!=session_||identity!=storage_->key)){
        reset_tracking(*storage_,identity);clock_=0;++revision_;++epoch_;
    }
    session_=session;
}
void TrackingHistory::expire(Millis now){
    if(!storage_)return;
    if(now<clock_){reset_tracking(*storage_,storage_->key);++revision_;++epoch_;}
    clock_=now;
    while(storage_->count){
        const auto at=storage_->point(0).at;
        if(now>=at&&now-at<tracking_trail_lifetime)break;
        storage_->first=(storage_->first+1)%storage_->points.size();--storage_->count;++revision_;
    }
    if(!storage_->count){storage_->first=storage_->flags=0;storage_->last_seen=0;}
}
bool TrackingHistory::observe(const Aircraft& a,Millis now){
    expire(now);const auto at=observation_time(a,now);
    if(!storage_||!storage_->key||storage_->key!=key(a.icao24)||!at)return false;
    if(!storage_->count&&!storage_->last_seen)storage_->first_seen=*at;
    if(!append_observation(*storage_,a,*at))return false;
    ++revision_;return true;
}
const AircraftTrail* AircraftTrails::find(const std::string& id)const{
    const auto identity=key(id);if(storage_&&identity)for(const auto& track:storage_->aircraft)if(track.key==identity)return &track;
    return nullptr;
}
std::size_t AircraftTrails::aircraft_count()const{
    std::size_t count=0;if(storage_)for(const auto& track:storage_->aircraft)if(track.key)++count;return count;
}
std::size_t AircraftTrails::point_count()const{
    std::size_t count=0;if(storage_)for(const auto& track:storage_->aircraft)count+=track.count;return count;
}
void AircraftTrails::copy_to(TrailStorage& destination)const{
    if(storage_)destination=*storage_;
    else for(auto& track:destination.aircraft)track={};
}
TrailSnapshots::TrailSnapshots(const Allocate& allocate){
    if(allocate){buffers_[0]=allocate();buffers_[1]=allocate();}
    if(!available()){buffers_[0].reset();buffers_[1].reset();}
}
std::shared_ptr<const TrailStorage> TrailSnapshots::publish(const AircraftTrails& trails){
    if(!available()||!trails.available())return {};
    if(epoch_!=trails.epoch()){latest_.reset();revision_=0;epoch_=trails.epoch();}
    if(latest_&&revision_==trails.revision())return latest_;
    for(auto& buffer:buffers_)if(buffer.use_count()==1){
        trails.copy_to(*buffer);latest_=buffer;revision_=trails.revision();return latest_;
    }
    return latest_;
}
TrackingTrailSnapshots::TrackingTrailSnapshots(const Allocate& allocate){
    if(allocate){buffers_[0]=allocate();buffers_[1]=allocate();}
    if(!available()){buffers_[0].reset();buffers_[1].reset();}
}
std::shared_ptr<const TrackingTrail> TrackingTrailSnapshots::publish(const TrackingHistory& history){
    if(!available()||!history.available())return {};
    if(epoch_!=history.epoch()){latest_.reset();revision_=0;epoch_=history.epoch();}
    if(latest_&&revision_==history.revision())return latest_;
    for(auto& buffer:buffers_)if(buffer.use_count()==1){
        history.copy_to(*buffer);latest_=buffer;revision_=history.revision();return latest_;
    }
    return latest_;
}
}
