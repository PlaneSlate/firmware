#include "planeslate/radar_motion.hpp"
#include <algorithm>
#include <cmath>

namespace planeslate::ui {
namespace {
constexpr Millis transition=1200;
constexpr Millis stale_after=30000;
constexpr Millis maximum_forecast=60000;

std::optional<double> fix_time(const Aircraft& aircraft,Millis now){
    const auto reference=aircraft.position_age_reference?aircraft.position_age_reference:aircraft.observed_at;
    const double seconds=aircraft.position_seen_seconds.value_or(0);
    if(!reference||!std::isfinite(seconds)||seconds<0)return {};
    // A worker may publish a new fix after the display loop samples its clock.
    if(*reference>now&&*reference-now>RadarMotion::frame_interval)return {};
    return double(std::min(*reference,now))-std::ceil(seconds*1000);
}

bool same_position(Position a,Position b){
    return a.latitude==b.latitude&&a.longitude==b.longitude;
}
Position blend(Position from,Position to,double progress){
    return {from.latitude+(to.latitude-from.latitude)*progress,
            std::remainder(from.longitude+std::remainder(to.longitude-from.longitude,360.)*progress,360.)};
}

Position project(Position position,double heading,double knots,Millis elapsed){
    constexpr double radians=3.14159265358979323846/180.;
    const double bearing=heading*radians, latitude=position.latitude*radians;
    const double distance=knots*1.852*elapsed/(3600000.*6371.0088);
    const double end=std::asin(std::clamp(std::sin(latitude)*std::cos(distance)+
        std::cos(latitude)*std::sin(distance)*std::cos(bearing),-1.,1.));
    const double longitude=std::atan2(std::sin(bearing)*std::sin(distance)*std::cos(latitude),
        std::cos(distance)-std::sin(latitude)*std::sin(end));
    return {end/radians,std::remainder(position.longitude+longitude/radians,360.)};
}
}

Position RadarMotion::displayed(const Track& track,Millis now){
    if(track.sliding&&now>=track.started&&now<track.fresh_until&&now-track.started<transition)
        return blend(track.from,track.target,double(now-track.started)/transition);
    const auto departure=track.forecast_from;
    if(track.forecast_until<=departure||now<=departure||now>=track.forecast_until+transition)return track.target;
    const auto elapsed=std::min(now,track.forecast_until)-departure;
    const auto predicted=project(track.target,track.heading,track.speed,std::min(elapsed,track.landing_limit.value_or(elapsed)));
    return now<=track.forecast_until?predicted:blend(predicted,track.target,double(now-track.forecast_until)/transition);
}

bool RadarMotion::estimated(const Track& track,Millis now){
    if(track.correction_from_estimate&&track.sliding&&now>=track.started&&now<track.fresh_until&&now-track.started<transition)return true;
    return track.landing_limit.value_or(1)>0&&track.forecast_until>track.forecast_from&&
        now>track.forecast_from&&now<track.forecast_until+transition;
}

void RadarMotion::update(const std::vector<PositionedAircraft>& population,Millis now,bool prediction){
    for(auto& entry:tracks_)entry.second.present=false;
    moving_=false;
    const bool enabled_now=prediction&&!prediction_enabled_;
    prediction_enabled_=prediction;
    for(const auto& item:population){
        const auto& aircraft=item.aircraft;
        if(aircraft.icao24.empty()||!aircraft.position||!valid_position(*aircraft.position))continue;
        const auto target=*aircraft.position;
        const auto observed=fix_time(aircraft,now);
        const auto deadline=static_cast<Millis>(std::max(double(now),observed.value_or(double(now)-stale_after)+stale_after));
        auto [entry,inserted]=tracks_.try_emplace(aircraft.icao24,Track{target,target,now,deadline,observed,aircraft.position_source,true,false});
        auto& track=entry->second;
        track.present=true;
        if(!prediction){track.forecast_until=0;track.correction_from_estimate=false;}
        const bool changed=!same_position(track.target,target);
        const bool same_source=track.source==aircraft.position_source&&now>=frame_at_;
        const bool new_fix=inserted||!same_source||(observed&&(!track.fix_time||*observed>*track.fix_time+(changed?0:750)));
        if(!inserted){
            // A delayed report from the same source must not pull the marker back.
            if(now>=frame_at_&&track.source==aircraft.position_source&&observed&&track.fix_time&&
               *observed+1000<*track.fix_time){
                track.sliding=track.sliding&&now<track.fresh_until&&now-track.started<transition;
                moving_|=track.sliding||estimated(track,now);
                continue;
            }
            if(now>=deadline||!same_source){
                track.sliding=false;
            }else if(changed||(prediction&&new_fix&&estimated(track,now))){
                track.correction_from_estimate=estimated(track,now);
                track.from=displayed(track,now);
                track.started=now;
                track.sliding=!same_position(track.from,target);
            }else if(now>=track.fresh_until||now-track.started>=transition){
                track.sliding=false;
            }
            track.target=target;
            track.fresh_until=deadline;
            track.source=aircraft.position_source;
        }
        if((changed&&!new_fix)||aircraft.on_ground.value_or(false))track.forecast_until=0;
        if(prediction&&(new_fix||enabled_now)){
            const double heading=aircraft.heading_degrees.value_or(-1),speed=aircraft.speed_kt.value_or(0);
            const bool course=observed&&now<deadline&&!aircraft.on_ground.value_or(false)&&
                heading>=0&&heading<=360&&speed>=35&&speed<=750;
            track.forecast_from=track.sliding?std::max(now,track.started+transition):now;
            track.forecast_until=course?static_cast<Millis>(*observed+maximum_forecast):0;
            track.heading=heading;track.speed=speed;
            const auto barometric=aircraft.barometric_altitude_ft?std::optional<double>(*aircraft.barometric_altitude_ft):std::nullopt;
            const auto matching_height=aircraft.vertical_rate_geometric||aircraft.ogn_only()?aircraft.geometric_altitude_ft:barometric;
            track.altitude_ft=matching_height?matching_height:aircraft.altitude_ft;
            if(track.altitude_ft&&(!std::isfinite(*track.altitude_ft)||*track.altitude_ft < -2000||*track.altitude_ft>100000))track.altitude_ft.reset();
            const double vertical=aircraft.vertical_rate_fpm.value_or(0);
            track.vertical_fpm=matching_height&&std::isfinite(vertical)&&std::abs(vertical)<=12000?vertical:0;
            track.landing_limit=course&&track.altitude_ft?
                landing_prediction_limit(target,heading,speed,*track.altitude_ft,track.vertical_fpm):std::nullopt;
        }
        if(new_fix||!prediction)track.fix_time=observed;
        const bool predicting=track.forecast_until>track.forecast_from&&track.landing_limit.value_or(1)>0;
        const bool at_threshold=track.landing_limit&&now>=track.forecast_from+*track.landing_limit&&now<track.forecast_until;
        moving_|=track.sliding||(predicting&&!at_threshold&&now<track.forecast_until+transition);
    }
    for(auto it=tracks_.begin();it!=tracks_.end();){
        if(it->second.present)++it;
        else it=tracks_.erase(it);
    }
    frame_at_=now;
}

bool RadarMotion::estimated(const Aircraft& aircraft)const{
    const auto found=tracks_.find(aircraft.icao24);
    return found!=tracks_.end()&&found->second.source==aircraft.position_source&&estimated(found->second,frame_at_);
}

std::optional<PredictedRadarTrail> RadarMotion::predicted_trail(const Aircraft& aircraft)const{
    const auto found=tracks_.find(aircraft.icao24);
    if(found==tracks_.end()||found->second.source!=aircraft.position_source)return {};
    const auto& track=found->second;
    if(track.forecast_until<=track.forecast_from||frame_at_<=track.forecast_from||frame_at_>=track.forecast_until+transition)return {};
    double elapsed=std::min(frame_at_,track.forecast_until)-track.forecast_from;
    if(track.landing_limit)elapsed=std::min(elapsed,double(*track.landing_limit));
    if(elapsed<=0)return {};
    if(frame_at_>track.forecast_until)elapsed*=1.-double(frame_at_-track.forecast_until)/transition;
    return PredictedRadarTrail{track.target,displayed(track,frame_at_),track.altitude_ft,track.vertical_fpm*elapsed/60000.};
}

std::optional<Position> RadarMotion::position(const Aircraft& aircraft)const{
    if(!aircraft.position)return {};
    const auto found=tracks_.find(aircraft.icao24);
    if(found==tracks_.end()||found->second.source!=aircraft.position_source)return aircraft.position;
    return displayed(found->second,frame_at_);
}

bool RadarMotion::intermediate_frame()const{
    if(!moving_)return false;
    return std::any_of(tracks_.begin(),tracks_.end(),[this](const auto& entry){
        const auto& track=entry.second;
        return track.sliding&&frame_at_>track.started&&frame_at_<track.fresh_until&&frame_at_-track.started<transition;
    });
}
}
