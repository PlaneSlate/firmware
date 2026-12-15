#include "planeslate/tracking_service.hpp"
#include "planeslate/airport_catalog.hpp"
#include "planeslate/airline_tail.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
#include <chrono>
namespace planeslate {
std::optional<Route> parse_route_response(const std::string& body,const std::string& identifier) {
    if(body.size()>16384)return {};
    detail::BudgetAllocator allocator(49152,true);JsonDocument doc(&allocator);
    if(!detail::parse(doc,body))return {};
    auto route=doc["response"]["flightroute"];
    bool matches=false;
    for(const auto* key:{"callsign","callsign_iata","callsign_icao"})
        if(detail::text(route[key],12)==identifier)matches=true;
    if(!matches)return {};
    auto airport=[](JsonVariantConst a,std::string& code,Position& p){
        code=detail::text(a["icao_code"],4);
        auto lat=detail::number(a["latitude"]),lon=detail::number(a["longitude"]);
        if(!detail::code(code,4,4)||!lat||!lon)return false;
        p={*lat,*lon};return valid_position(p);
    };
    Route out;
    if(!airport(route["origin"],out.origin,out.origin_position)||
       !airport(route["destination"],out.destination,out.destination_position)||out.origin==out.destination)return {};
    auto iata=[](JsonVariantConst airport){auto code=detail::text(airport["iata_code"],3);
        return code.size()==3&&code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos?code:std::string{};};
    out.origin_iata=iata(route["origin"]);out.destination_iata=iata(route["destination"]);
    auto name=[](JsonVariantConst value){
        if(!value.is<const char*>())return std::string{};
        auto text=value.as<std::string>();if(text.size()>120)return std::string{};
        for(unsigned char c:text)if(c<32||c==127)return std::string{};
        const auto first=text.find_first_not_of(' ');
        return first==std::string::npos?std::string{}:text.substr(first,text.find_last_not_of(' ')-first+1);
    };
    // A recognisable destination is more useful on the round display than an
    // airport's honorary name. ICAO overrides also avoid suburban municipality
    // names (Hounslow, for example) and distinguish London's airports.
    auto label=[&](JsonVariantConst airport,const std::string& icao){
        const std::pair<const char*,const char*> familiar[]={
            {"LGKR","Corfu"},{"LEMD","Madrid"},{"KJFK","New York"},
            {"EGLL","London Heathrow"},{"EGKK","London Gatwick"},
            {"EGSS","London Stansted"},{"EGGW","London Luton"},
            {"EGLC","London City"},{"EGMC","London Southend"}
        };
        for(const auto& item:familiar)if(icao==item.first)return std::string(item.second);
        auto city=name(airport["municipality"]);
        return city.empty()?name(airport["name"]):city;
    };
    out.origin_name=label(route["origin"],out.origin);out.destination_name=label(route["destination"],out.destination);
    return out;
}
void AdsbDbRoutes::begin(Millis now,std::function<bool()> current) {
    now_=now;current_=std::move(current);remaining_=4;incomplete_=false;exhausted_=false;pending_=false;
    for(auto it=cache_.begin();it!=cache_.end();)if(it->second.expires<=now_)it=cache_.erase(it);else ++it;
}
std::optional<Route> AdsbDbRoutes::lookup(const std::string& id) {
    pending_=false;
    if(preferred_)if(auto route=preferred_->cached(id,now_))return route;
    if(!detail::code(id,2,12))return {};
    if(current_&&!current_()){incomplete_=true;return {};}
    auto found=cache_.find(id);if(found!=cache_.end())return found->second.route;
    if(now_<retry_after_){incomplete_=true;return {};}
    const bool continuing=background_&&background_pending_.count(id);
    if(!remaining_&&!continuing){incomplete_=exhausted_=true;return {};}
    if(!continuing)--remaining_;
    const auto url="https://api.adsbdb.com/v0/callsign/"+id;
    auto reply=background_?http_.get_background(url,16384):http_.get(url,16384);
    if(reply.pending){
        if(background_pending_.size()>=4&&!background_pending_.count(id))background_pending_.erase(background_pending_.begin());
        background_pending_.insert(id);pending_=true;return {};
    }
    background_pending_.erase(id);
    if(reply.cancelled){incomplete_=true;return {};}
    if(current_&&!current_()){incomplete_=true;return {};}
    if(!reply.error.empty()||(reply.status!=200&&reply.status!=404)){incomplete_=true;retry_after_=now_+std::max(30000ULL,static_cast<unsigned long long>(std::min(reply.retry_after_seconds,3600u))*1000);return {};}
    if(id==selected_id_&&reply.request_started_at&&*reply.request_started_at>=selected_at_)reply.route_timing.selection_ms=*reply.request_started_at-selected_at_;
    const auto parse_started=std::chrono::steady_clock::now();
    auto result=reply.status==200?parse_route_response(reply.body,id):std::nullopt;
    http_.route_observed(reply,std::uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-parse_started).count()));
    // Malformed successful replies must not resolve an ambiguous search by omission.
    if(reply.status==200&&!result){incomplete_=true;return {};}
    if(cache_.size()>=cache_limit_){
        auto oldest=std::min_element(cache_.begin(),cache_.end(),[](const auto& a,const auto& b){return a.second.expires<b.second.expires;});
        cache_.erase(oldest);
    }
    cache_[id]={result,now_+1800000};
    return result;
}
std::optional<Route> AdsbDbRoutes::cached(const std::string& id,Millis now)const{
    if(preferred_)if(auto route=preferred_->cached(id,now))return route;
    auto found=cache_.find(id);
    return found!=cache_.end()&&now<found->second.expires?found->second.route:std::nullopt;
}
std::optional<Millis> AdsbDbRoutes::expires_at(const std::string& id)const{
    auto found=cache_.find(id);
    return found!=cache_.end()?std::optional<Millis>(found->second.expires):std::nullopt;
}
TrackingService::TrackingService(AdsbLolProvider& p,AdsbDbRoutes& r,Files& files,MappingView m,TileLoader loader,std::size_t catalog_limit,AircraftTrails* trails,TrackingHistory* history)
    :provider_(p),trails_(trails),history_(history),routes_(r),library_(files),catalog_(files,catalog_limit),files_(files),map_(files,std::move(loader)),mappings_(m) {}
void TrackingService::tick(const TrackingRequest& request,bool online,bool clock,bool sleeping,
                           bool storage,Layout layout,Millis now,const std::function<bool()>& current) {
    catalog_.refresh(storage);
    const bool source_changed=receiver_revision_!=provider_.receiver_revision();
    receiver_revision_=provider_.receiver_revision();
    if(source_changed||request.session!=snapshot_.session){
        if(history_)history_->select(request.session,{});
        tracking_.stop();snapshot_={};snapshot_.session=request.session;routes_.clear();
        choice_=0;next_poll_=next_livery_=next_map_=next_logo_=next_route_=0;route_identifier_.clear();logo_key_.clear();failures_=0;mapped_contact_.reset();map_span_=request.map_span_km;
        next_neighbors_=0;neighbor_failures_=0;neighbors_enabled_=false;
        if(request.aircraft){if(!tracking_.start_aircraft(*request.aircraft,now))snapshot_.status="Invalid aircraft";}
        else if(!request.flight.empty()&&!tracking_.start(request.flight,mappings_))snapshot_.status="Invalid flight number";
    }
    if(request.map_revision!=map_revision_){map_revision_=request.map_revision;snapshot_.map.reset();next_map_=0;}
    if(request.map_visible&&!was_map_visible_)next_map_=0;
    was_map_visible_=request.map_visible;
    if(neighbors_enabled_!=request.show_other_aircraft||neighbors_span_!=request.map_span_km){
        neighbors_enabled_=request.show_other_aircraft;neighbors_span_=request.map_span_km;
        snapshot_.map_aircraft.reset();snapshot_.map_aircraft_contact.reset();next_neighbors_=0;neighbor_failures_=0;
    }
    if(snapshot_.map_aircraft_contact&&(now<*snapshot_.map_aircraft_contact||now-*snapshot_.map_aircraft_contact>=90000)){
        snapshot_.map_aircraft.reset();snapshot_.map_aircraft_contact.reset();
    }
    tracking_.tick(now);
    if(request.choice_revision!=choice_){choice_=request.choice_revision;
        if(tracking_.choose(request.chosen_icao24,now))next_poll_=0;
    }
    if(was_sleeping_&&!sleeping)next_poll_=std::min(next_poll_,now);
    was_sleeping_=sleeping;
    auto state=tracking_.record().state;
    if(history_){history_->select(request.session,tracking_.record().icao24);history_->expire(now);}
    if(state==TrackingState::idle){snapshot_.record=tracking_.record();snapshot_.livery={};snapshot_.image.reset();snapshot_.airline_logo.reset();logo_key_.clear();snapshot_.map.reset();snapshot_.route.reset();snapshot_.destination.reset();snapshot_.route_metrics.reset();snapshot_.remaining_km.reset();snapshot_.route_expires_at.reset();snapshot_.route_stale=false;route_identifier_.clear();next_route_=0;return;}
    bool route_budget_open=false;
    if(state==TrackingState::landed)snapshot_.status="LANDED";
    else if(!online||!clock){tracking_.missing();snapshot_.status=online?"Waiting for secure network time":"Offline; last data retained";}
    else if(now>=next_poll_){
        auto candidate=tracking_;routes_.begin(now,current);route_budget_open=true;
        provider_.observe_time(now);
        bool ok=refresh_tracking(candidate,provider_,routes_,now);
        if(provider_.cancelled())return;
        if(!current())return; // Never publish a response from a replaced/stopped session.
        bool partial=routes_.incomplete();
        // Route enrichment may fail or exhaust its budget independently of
        // live ADS-B. Keep confirmed hits and selectable fallback candidates.
        if(ok){tracking_=std::move(candidate);failures_=0;}
        else {tracking_.missing();failures_=std::min(4u,failures_+1);}
        Millis interval=sleeping?300000:provider_.poll_interval();
        if(!ok)interval=std::max(interval,std::min<Millis>(300000,15000ULL<<failures_));
        if(ok&&partial&&routes_.budget_exhausted()&&tracking_.record().icao24.empty()&&!sleeping)interval=5000;
        interval=std::max(interval,static_cast<Millis>(provider_.retry_after_seconds())*1000);
        next_poll_=std::max(now,provider_.completed_at())+interval;
        snapshot_.status=ok&&partial&&tracking_.record().icao24.empty()&&tracking_.record().candidates.empty()?"Checking flight routes":!ok?"Provider unavailable; retrying":
            tracking_.record().state==TrackingState::searching?"SEARCHING":
            tracking_.record().state==TrackingState::stale?"STALE / LAST SEEN":
            tracking_.record().state==TrackingState::landed?"LANDED":"TRACKING";
    }
    auto record=tracking_.record();
    if(record.icao24!=snapshot_.record.icao24){snapshot_.map_aircraft.reset();snapshot_.map_aircraft_contact.reset();next_neighbors_=0;neighbor_failures_=0;}
    if(history_){history_->select(request.session,record.icao24);history_->expire(std::max(now,provider_.completed_at()));}
    if(record.last){record.last->observed_at=record.last_contact;catalog_.enrich(*record.last);}
    for(auto& candidate:record.candidates)catalog_.enrich(candidate);
    // Operational callsigns identify the actual locked aircraft's route. Never
    // substitute the requested flight's route for a different callsign.
    const auto route_id=record.last&&!record.last->callsign.empty()?record.last->callsign:
        !record.icao24.empty()&&!request.flight.empty()?record.requested:std::string{};
    if(route_id!=route_identifier_){
        route_identifier_=route_id;next_route_=0;snapshot_.route.reset();snapshot_.route_expires_at.reset();snapshot_.route_metrics.reset();snapshot_.remaining_km.reset();snapshot_.route_stale=false;
    }
    if(!route_id.empty()&&online&&clock&&!sleeping&&record.state!=TrackingState::landed&&now>=next_route_){
        if(!route_budget_open)routes_.begin(now,current);
        auto route=routes_.lookup(route_id);
        if(!current())return;
        if(route){
            if(!snapshot_.route||snapshot_.route->destination!=route->destination||
               snapshot_.route->destination_position.latitude!=route->destination_position.latitude||
               snapshot_.route->destination_position.longitude!=route->destination_position.longitude)
                snapshot_.remaining_km.reset();
            snapshot_.route=std::move(route);snapshot_.route_expires_at=routes_.expires_at(route_id);
            next_route_=snapshot_.route_expires_at.value_or(now+1800000);
        }else if(!routes_.incomplete()){
            // A definitive not-found clears the route; network failures retain
            // the previous route with its original expiry, without freshening it.
            snapshot_.route.reset();snapshot_.route_expires_at.reset();
            next_route_=routes_.expires_at(route_id).value_or(now+1800000);
        }else next_route_=now+60000;
    }
    const auto at=std::max(now,provider_.completed_at());
    // Keep the provider cache intact: a later observation may be plausible
    // again without another network request or interrupting flight tracking.
    if(!snapshot_.route&&!route_id.empty()){
        snapshot_.route=routes_.cached(route_id,at);
        if(snapshot_.route)snapshot_.route_expires_at=routes_.expires_at(route_id);
    }
    snapshot_.route_rejected=snapshot_.route&&record.last&&!route_plausible(*snapshot_.route,*record.last);
    if(snapshot_.route_rejected)snapshot_.route.reset();
    snapshot_.route_stale=snapshot_.route&&(!snapshot_.route_expires_at||at>=*snapshot_.route_expires_at);
    if(!snapshot_.route||snapshot_.route_stale||!valid_position(snapshot_.route->destination_position)){
        snapshot_.destination.reset();
    }else{
        const auto& route=*snapshot_.route;
        if(!snapshot_.destination||snapshot_.destination->icao!=route.destination||
           snapshot_.destination->iata!=route.destination_iata||snapshot_.destination->name!=route.destination_name||
           distance_km(snapshot_.destination->position,route.destination_position)>.001){
            auto airport=std::make_shared<Airport>();airport->icao=route.destination;airport->iata=route.destination_iata;
            airport->name=route.destination_name;airport->position=route.destination_position;
            snapshot_.destination=std::move(airport);
        }
    }
    snapshot_.route_metrics.reset();
    if(!snapshot_.route||snapshot_.route_stale||record.state==TrackingState::landed)
        snapshot_.remaining_km.reset();
    if(snapshot_.route&&!snapshot_.route_stale&&record.last&&record.state==TrackingState::tracking){
        const auto& a=*record.last;
        // Position age, not merely a successful HTTP exchange, gates metrics.
        if(a.position&&a.position_age_reference&&at>=*a.position_age_reference&&a.position_seen_seconds&&
           std::isfinite(*a.position_seen_seconds)&&*a.position_seen_seconds>=0&&
           double(at-*a.position_age_reference)+double(*a.position_seen_seconds)*1000<60000){
            snapshot_.route_metrics=planeslate::route_metrics(*snapshot_.route,*a.position);
            if(snapshot_.route_metrics)
                snapshot_.remaining_km=distance_km(*a.position,snapshot_.route->destination_position);
        }
    }
    const auto identity_key=record.last?record.last->type_icao+":"+record.last->registration+":"+livery_airline(*record.last)+
        (record.last->catalog?":"+record.last->catalog->version+":"+record.last->catalog->airline_id+":"+record.last->catalog->livery_filename:"")+
        (layout==Layout::large?":large":":compact")+(request.special_highlights?":highlights":":plain"):std::string{};
    if(identity_key!=livery_key_){next_livery_=0;snapshot_.livery={};snapshot_.image.reset();livery_key_=identity_key;}
    if(record.last&&storage&&now>=next_livery_){
        auto result=library_.aircraft(*record.last,layout);
        if(!current())return;
        if(result.status==LiveryStatus::exact||
           (result.status==LiveryStatus::silhouette&&snapshot_.livery.path.empty())){
            auto image=snapshot_.image&&snapshot_.livery.hash==result.hash?snapshot_.image:
                decode_livery(files_,library_,*record.last,layout,result,layout==Layout::compact?300:640,(layout==Layout::compact||request.special_highlights)&&record.last->catalog&&!record.last->catalog->special_name.empty()?(layout==Layout::compact?70:110):(layout==Layout::compact?88:180),current);
            if(!current())return;
            // Keep a session image if a replacement fails decoding or the SD disappears.
            if(image){snapshot_.image=std::move(image);snapshot_.livery=result;tracking_.retain_livery(result.path,result.status==LiveryStatus::exact);}
            else if(!snapshot_.image){snapshot_.livery=result;tracking_.retain_livery(result.path,result.status==LiveryStatus::exact);}
        }
        next_livery_=now+60000;
    }
    if(request.airline_tails&&storage&&record.last){
        const auto key=livery_airline(*record.last);
        if(key!=logo_key_||now>=next_logo_){LiveryResult asset;auto image=load_airline_tail(files_,key,asset,current);
            if(!current())return;
            snapshot_.airline_logo=std::move(image);snapshot_.logo_asset=std::move(asset);logo_key_=key;next_logo_=now+60000;
        }
    }else{snapshot_.airline_logo.reset();snapshot_.logo_asset={};logo_key_.clear();}
    if(record.last&&record.last->position){
        if(trails_)trails_->observe(*record.last,std::max(now,provider_.completed_at()));
        if(history_)history_->observe(*record.last,std::max(now,provider_.completed_at()));
        bool fresh=mapped_contact_!=record.last_contact;
        if(fresh||map_span_!=request.map_span_km||now>=next_map_){
            auto frame=map_.render(*record.last->position,layout,request.map_span_km,record.last_contact.value_or(now),current,snapshot_.map);
            if(!current())return;
            if(frame)snapshot_.map=std::move(frame);
            mapped_contact_=record.last_contact;map_span_=request.map_span_km;next_map_=now+(sleeping?300000:request.map_visible?2000:60000);
        }
    }
    // Optional surroundings have their own bounded cadence, independent of the
    // moving map center. Never query for a hidden map, stale position or sleep.
    const auto neighbor_radius=radius_from_km(request.map_span_km/2);
    const bool positioned=record.last&&record.last->position&&record.last->position_age_reference&&
        at>=*record.last->position_age_reference&&record.last->position_seen_seconds&&
        std::isfinite(*record.last->position_seen_seconds)&&*record.last->position_seen_seconds>=0&&
        double(at-*record.last->position_age_reference)+double(*record.last->position_seen_seconds)*1000<60000;
    if(record.state!=TrackingState::tracking){snapshot_.map_aircraft.reset();snapshot_.map_aircraft_contact.reset();}
    if(request.show_other_aircraft&&request.map_visible&&online&&clock&&!sleeping&&
       record.state==TrackingState::tracking&&positioned&&neighbor_radius&&now>=next_neighbors_){
        provider_.observe_time(now);
        auto result=provider_.local(*record.last->position,*neighbor_radius);
        if(provider_.cancelled()||!current())return;
        Millis interval=provider_.poll_interval();
        if(result.ok){
            auto population=local_population(result.aircraft,*record.last->position,*neighbor_radius,false);
            population.erase(std::remove_if(population.begin(),population.end(),[&](const auto& a){return a.aircraft.icao24==record.icao24;}),population.end());
            for(auto& a:population)catalog_.enrich(a.aircraft);
            snapshot_.map_aircraft=std::make_shared<const std::vector<PositionedAircraft>>(std::move(population));snapshot_.map_aircraft_contact=std::max(now,provider_.completed_at());neighbor_failures_=0;
        }else{
            neighbor_failures_=std::min(4u,neighbor_failures_+1);
            interval=std::max<Millis>(interval,std::min<Millis>(300000,15000ULL<<neighbor_failures_));
        }
        interval=std::max(interval,static_cast<Millis>(provider_.retry_after_seconds())*1000);
        next_neighbors_=std::max(now,provider_.completed_at())+interval;
    }
    // retain_livery updates the internal record after the enriched copy above.
    record.livery=tracking_.record().livery;snapshot_.record=std::move(record);
}
}
