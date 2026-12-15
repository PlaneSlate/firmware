#include "planeslate/live_data.hpp"
#include "planeslate/airline_tail.hpp"
#include "planeslate/reference_mappings.hpp"
#include <algorithm>
#include <chrono>
#include <charconv>

namespace planeslate {
namespace {
std::string selection_livery_key(const Aircraft& a,const LiveInput& input){const auto painted_airline=livery_airline(a);return a.type_icao + ":" + painted_airline + ":" + a.registration + (a.catalog?":"+a.catalog->version+":"+a.catalog->airline_id+":"+a.catalog->livery_filename:"") + (input.layout == Layout::compact ? ":compact" : ":large")+(input.layout==Layout::large?":mini-detail":input.interest.special_highlights?":highlights":":plain");}
bool same_area(const LiveInput& a, const LiveInput& b) {
    return a.receiver_mode==b.receiver_mode&&a.receiver_url==b.receiver_url&&a.location.has_value() == b.location.has_value() &&
        (!a.location || (a.location->latitude == b.location->latitude && a.location->longitude == b.location->longitude)) &&
        a.radius == b.radius;
}
}
bool same_observation_context(const LiveInput& a, const LiveInput& b) {
    return same_area(a, b) && a.local_day == b.local_day && a.timezone_name == b.timezone_name &&
        a.clock_valid == b.clock_valid;
}
bool same_map_context(const LiveInput& a,const LiveInput& b){
    return same_observation_context(a,b)&&a.layout==b.layout&&a.map_radius==b.map_radius&&a.map_revision==b.map_revision&&a.map_style==b.map_style&&a.airport_id==b.airport_id&&a.airport_mode_code==b.airport_mode_code&&a.airport_map_dark==b.airport_map_dark&&
        a.map_center.has_value()==b.map_center.has_value()&&(!a.map_center||
        (a.map_center->latitude==b.map_center->latitude&&a.map_center->longitude==b.map_center->longitude));
}
LiveData::LiveData(AdsbLolProvider& provider, Files& daily, Files& library, RouteLookup* routes, TileLoader loader,std::size_t catalog_limit,AircraftTrails* trails)
    : provider_(provider),trails_(trails), daily_(daily),daily_highlights_(daily),detail_library_(library),airline_days_(daily), library_(library,true), catalog_(library,catalog_limit), library_files_(library), airports_(library), traffic_(std::make_unique<LocalTraffic>(provider,true)), map_(library,std::move(loader)), routes_(routes) {}
void LiveData::refresh_today_highlights(const LiveInput& input,Millis now,bool fresh,const std::function<bool()>& current){
    if(!input.today_over_enabled||!input.location||!input.clock_valid||!input.storage_ready||input.local_day.empty()){
        snapshot_.today_highlights.reset();
        return;
    }
    const auto scope=daily_highlight_scope(*input.location,input.radius,input.timezone_name);
    const auto previous=snapshot_.today_highlights;
    if(!current())return;
    daily_highlights_.update(scope,input.local_day,input.utc,now,fresh?&snapshot_.traffic.population:nullptr,
                             input.today_sample_floor,input.today_observer_elevation_m);
    if(!fresh&&previous&&previous->day==input.local_day&&previous->scope==scope)return;
    auto next=std::make_shared<TodayHighlights>();
    next->day=input.local_day;next->scope=scope;
    next->rows=daily_highlights_.selection([&](DailyHighlight& row,std::size_t i){
        // A busy day can require checking many candidates without a livery.
        // Give the device scheduler/foreground work a boundary for every one.
        if(progress)progress("today-candidate");
        if(!current())return false;
        const bool mini=input.layout==Layout::large&&!input.plus_dashboard;
        const unsigned width=input.plus_dashboard?(i?plus_today_side_art_width:plus_today_lead_art_width):mini?mini_today_art_width:284;
        const unsigned height=input.plus_dashboard?(i?plus_today_side_art_height:plus_today_lead_art_height):mini?mini_today_art_height:105;
        auto& aircraft=row.aircraft;
        catalog_.enrich(aircraft);
        row.artwork_key=selection_livery_key(aircraft,input)+":"+std::to_string(width);
        if(aircraft.catalog){
            if(row.airline_name.empty())row.airline_name=aircraft.catalog->airline_name;
            if(row.type_name.empty())row.type_name=aircraft.catalog->aircraft_name;
        }
        if(previous)for(const auto& old:previous->rows){
            if(old.aircraft.icao24!=aircraft.icao24||old.artwork_key!=row.artwork_key||!old.image)continue;
            row.image=old.image;
            return true;
        }
        auto asset=library_.aircraft(aircraft,input.layout);
        row.image=decode_livery(library_files_,library_,aircraft,input.layout,asset,width,height,current,LiveryArtwork::exact_only);
        return bool(row.image);
    });
    if(current())snapshot_.today_highlights=std::move(next);
}

void LiveData::refresh_airport_logo(const LiveInput& input,const std::function<bool()>& current){
    const Airport* selected=input.airport_target.get();
    if(!input.airport_mode_code.empty())selected=snapshot_.mode_airport_code==input.airport_mode_code?snapshot_.mode_airport.get():nullptr;
    else if(!selected&&input.show_airports&&input.storage_ready&&!input.airport_id.empty()&&snapshot_.airports)for(const auto& a:*snapshot_.airports)if(a.id==input.airport_id&&static_cast<unsigned>(a.type)<input.airport_categories.size()&&input.airport_categories[static_cast<unsigned>(a.type)]){selected=&a;break;}
    const auto key=selected?selected->id+":"+selected->logo.path+":"+selected->logo.hash+":"+std::to_string(unsigned(input.layout)):std::string{};
    if(key==airport_logo_key_)return;
    snapshot_.airport_logo.reset();snapshot_.airport_logo_id.clear();airport_logo_key_.clear();
    if(!selected)return;
    auto image=airport_logo(library_files_,*selected,input.layout,current);
    if(current&&!current())return;
    airport_logo_key_=key;snapshot_.airport_logo_id=selected->id;
    if(image){bool visible=false;for(unsigned i=0;i<image->width*image->height&&!visible;++i)visible=(image->pixels[i]&255)>0;if(visible)snapshot_.airport_logo=std::move(image);}
}
void LiveData::refresh_airport_traffic(const LiveInput& input,Millis now,const std::function<bool()>& current){
    if(input.layout!=Layout::large||input.airport_id.empty()){
        airport_traffic_.reset();airport_runways_.reset();airport_traffic_id_.clear();snapshot_.airport_traffic.reset();snapshot_.airport_movements.reset();return;
    }
    const Airport* airport=input.airport_target.get();
    if(!airport&&snapshot_.airports)for(const auto& item:*snapshot_.airports)if(item.id==input.airport_id){airport=&item;break;}
    if(!airport||airport->id!=input.airport_id)return;
    const bool airport_mode=!input.airport_mode_code.empty();
    const bool mini_board=!input.plus_dashboard&&airport_mode;
    if(airport_traffic_id_!=airport->id){
        airport_traffic_id_=airport->id;snapshot_.airport_traffic.reset();snapshot_.airport_movements.reset();
        airport_traffic_=std::make_unique<LocalTraffic>(provider_);
        airport_runways_=airport_runway_geometry(*airport);
    }
    if(!input.online||!input.clock_valid||input.sleeping||provider_.busy()||!current())return;
    if(!airport_traffic_->poll(airport->position,Radius::near,true,false,now)||!current())return;
    const auto& state=airport_traffic_->state();
    const auto* map=snapshot_.airport_map.get();
    if(map&&map->icao!=airport->icao)map=nullptr;
    const bool use_runway_catalog=airport_mode&&(!map||map->runways.empty());
    const auto* runway_map=use_runway_catalog?airport_runways_.get():map;
    const bool sparse_samples=mini_board||use_runway_catalog;
    auto traffic=std::make_shared<AirportTraffic>();
    traffic->airport_id=airport->id;traffic->updated=std::max(now,provider_.completed_at());
    // External airport snapshots can be 30 seconds apart before transport time.
    traffic->extend_external_display=mini_board;
    std::shared_ptr<std::vector<AirportMovement>> movements;
    for(const auto& item:state.population){
        if((!sparse_samples&&map)?!map->project(*item.aircraft.position):item.distance>5.)continue;
        const AirportAircraft* prior=nullptr;
        if(snapshot_.airport_traffic)for(const auto& last:snapshot_.airport_traffic->aircraft)
            if(last.aircraft.icao24==item.aircraft.icao24&&
               (!mini_board||airport_position_within(last,snapshot_.airport_traffic->updated,airport_movement_position_age))){
                prior=&last;break;
            }
        auto next=airport_aircraft(item.aircraft,prior,runway_map,traffic->updated,sparse_samples);
        if(airport_mode&&next.transition_at&&(!prior||prior->transition_at!=next.transition_at)){
            const auto& a=next.aircraft;const bool arrival=next.motion==AirportMotion::landing;
            if(!movements)movements=snapshot_.airport_movements?std::make_shared<std::vector<AirportMovement>>(*snapshot_.airport_movements):std::make_shared<std::vector<AirportMovement>>();
            const auto utc=input.utc-static_cast<std::time_t>(next.transition_at<now?(now-next.transition_at)/1000:0);
            if(std::none_of(movements->begin(),movements->end(),[&](const auto& entry){
                return entry.icao24==a.icao24&&entry.arrival==arrival&&std::abs(std::difftime(entry.utc,utc))<60;
            })){
                const auto& reported=arrival?a.origin:a.destination;
                AirportMovement movement{a.icao24,a.callsign.empty()?(a.registration.empty()?a.icao24:a.registration):a.callsign,
                    valid_airport_mode_code(reported)?reported:std::string{},next.runway,utc,arrival,a.callsign,{},false};
                if(input.plus_dashboard)movement.aircraft=detail::make_psram_shared<Aircraft>(a);
                movements->insert(movements->begin(),std::move(movement));
                if(movements->size()>80)movements->pop_back();
            }
        }
        if(traffic->shows(next,traffic->updated))traffic->aircraft.push_back(std::move(next));
    }
    if(mini_board&&snapshot_.airport_traffic){
        // A single provider response may omit an aircraft whose last fix is still fresh.
        // Retain that fix without refreshing its age or recording a movement.
        for(const auto& last:snapshot_.airport_traffic->aircraft){
            if(!traffic->shows(last,traffic->updated))continue;
            const auto reported=std::any_of(state.population.begin(),state.population.end(),[&](const auto& item){
                return item.aircraft.icao24==last.aircraft.icao24;
            });
            if(!reported)traffic->aircraft.push_back(last);
        }
    }
    snapshot_.airport_traffic=std::move(traffic);
    if(movements){
        // Older events remain available for map and route lookups without holding thumbnails.
        if(input.plus_dashboard){
            std::array<unsigned,2> counts{};
            for(auto& movement:*movements){
                if(++counts[movement.arrival]>airport_board_rows){
                    movement.aircraft.reset();
                    movement.livery.reset();
                }
            }
        }
        snapshot_.airport_movements=std::move(movements);
    }
}
void LiveData::refresh_airport_movement_artwork(const LiveInput& input,const std::function<bool()>& current){
    if(!input.plus_dashboard||!input.storage_ready||input.sleeping||!snapshot_.airport_movements||!current())return;
    const auto& rows=*snapshot_.airport_movements;
    const auto pending=std::find_if(rows.begin(),rows.end(),[](const auto& movement){
        return movement.aircraft&&!movement.artwork_checked;
    });
    if(pending==rows.end())return;
    auto aircraft=detail::make_psram_shared<Aircraft>(*pending->aircraft);
    catalog_.enrich(*aircraft);
    std::shared_ptr<const Image> image;
    if(!aircraft->type_icao.empty()){
        auto asset=library_.aircraft(*aircraft,input.layout);
        image=decode_livery(library_files_,library_,*aircraft,input.layout,asset,180,48,current);
    }
    if(!current())return;
    auto updated=std::make_shared<std::vector<AirportMovement>>(rows);
    auto& movement=(*updated)[pending-rows.begin()];
    movement.aircraft=std::move(aircraft);
    movement.livery=std::move(image);
    movement.artwork_checked=true;
    snapshot_.airport_movements=std::move(updated);
}
void LiveData::refresh_airport_routes(const LiveInput& input,Millis now,const std::function<bool()>& current){
    if(input.airport_mode_code.empty()||!input.airport_target||!routes_||!input.online||input.sleeping||
       now<next_airport_route_||!snapshot_.airport_movements||!current())return;
    const auto& rows=*snapshot_.airport_movements;
    const auto item=std::find_if(rows.begin(),rows.end(),[&](const auto& row){
        return !row.route_checked&&!row.callsign.empty()&&std::difftime(input.utc,row.utc)<600;
    });
    if(item==rows.end())return;
    const auto route=routes_->lookup(item->callsign);
    next_airport_route_=now+(routes_->pending()?300:routes_->incomplete()?5000:2000);
    if(!current()||routes_->pending()||routes_->incomplete())return;
    auto updated=std::make_shared<std::vector<AirportMovement>>(rows);
    auto& movement=(*updated)[item-rows.begin()];
    movement.route_checked=true;
    if(route)fill_airport_movement_route(movement,*route,*input.airport_target);
    if(input.storage_ready&&airport_mode_position_&&!movement.other_airport.empty()){
        if(const auto position=airport_mode_position_(movement.other_airport)){
            const auto candidates=airports_.nearby(*position,8,current);
            if(candidates)for(const auto& airport:*candidates)if(airport.iata==movement.other_airport||airport.icao==movement.other_airport){
                if(!airport.name.empty())movement.other_airport_name=airport.name;
                break;
            }
        }
    }
    if(!current())return;
    snapshot_.airport_movements=std::move(updated);
}
void LiveData::refresh_airport_aircraft_details(const LiveInput& input,Millis now,const std::function<bool()>& current){
    auto& details=snapshot_.airport_aircraft_details;
    const bool mini_airport=!input.plus_dashboard&&input.layout==Layout::large&&!input.airport_mode_code.empty();
    if((!input.plus_dashboard&&!mini_airport)||input.airport_id.empty()||input.airport_selected_icao24.empty()){
        details.reset();next_airport_aircraft_route_=0;return;
    }
    if(!input.airport_map_visible||!snapshot_.airport_traffic||snapshot_.airport_traffic->airport_id!=input.airport_id||!current())return;
    const auto& traffic=snapshot_.airport_traffic->aircraft;
    const auto selected=std::find_if(traffic.begin(),traffic.end(),[&](const auto& item){return item.aircraft.icao24==input.airport_selected_icao24;});
    if(selected==traffic.end()||(mini_airport&&!snapshot_.airport_traffic->shows(*selected,now)))return;
    const auto& aircraft=selected->aircraft;
    const auto key=aircraft.icao24+":"+aircraft.callsign+":"+aircraft.registration+":"+aircraft.type_icao+":"+aircraft.airline_icao+":"+(input.storage_ready?"sd":"");
    if(!details||details->key!=key){
        auto pending=std::make_shared<AirportAircraftDetails>();pending->aircraft=aircraft;pending->key=key;
        catalog_.enrich(pending->aircraft);
        if(input.storage_ready){
            auto asset=library_.aircraft(pending->aircraft,input.layout);
            pending->image=decode_livery(library_files_,library_,pending->aircraft,input.layout,asset,
                                         mini_airport?176:145,mini_airport?50:40,current);
        }
        if(!current())return;
        details=std::move(pending);next_airport_aircraft_route_=0;
    }
    if(mini_airport||!routes_||!input.online||!input.clock_valid||aircraft.callsign.empty()||now<next_airport_aircraft_route_)return;
    const auto route=routes_->lookup(aircraft.callsign);
    next_airport_aircraft_route_=now+(routes_->pending()?350:routes_->incomplete()?5000:300000);
    if(!current()||!route)return;
    const auto& airport=*input.airport_target;
    if(route->origin!=airport.icao&&route->destination!=airport.icao&&
       (airport.iata.empty()||(route->origin_iata!=airport.iata&&route->destination_iata!=airport.iata)))return;
    auto updated=std::make_shared<AirportAircraftDetails>(*details);updated->route=route;details=std::move(updated);
}
void LiveData::refresh_ogn(const LiveInput& input,Millis now){
    if(!input.ogn.enabled&&!ogn_applied_)return;
    auto& population=snapshot_.traffic.population;
    std::vector<PositionedAircraft> replaced_adsb;
    if(traffic_&&snapshot_.adsb_last_success==traffic_->state().last_success){
        for(const auto& p:population)if(p.aircraft.ogn_only()&&p.aircraft.adsb_observed_at){
            const auto& adsb=traffic_->state().population;
            const auto old=std::find_if(adsb.begin(),adsb.end(),[&](const auto& row){return row.aircraft.icao24==p.aircraft.ogn_verified_icao;});
            if(old!=adsb.end()){
                replaced_adsb.push_back(*old);
                replaced_adsb.back().aircraft.observed_at=snapshot_.adsb_last_success;
                catalog_.enrich(replaced_adsb.back().aircraft);
            }
        }
    }
    population.erase(std::remove_if(population.begin(),population.end(),[](const auto& p){return p.aircraft.ogn_only();}),population.end());
    population.insert(population.end(),std::make_move_iterator(replaced_adsb.begin()),std::make_move_iterator(replaced_adsb.end()));
    for(auto& item:population){
        auto& a=item.aircraft;
        a.ogn_position_utc.reset();a.adsb_observed_at.reset();
        a.traffic_sources&=traffic_adsb;
        a.flarm_alarm.reset();a.flarm_radio_source.reset();a.flarm_rssi.reset();a.flarm_no_track.reset();
    }
    snapshot_.traffic.last_success=snapshot_.adsb_last_success;
    const auto revision=input.ogn.enabled&&ogn_directory_revision?ogn_directory_revision():std::nullopt;
    snapshot_.ogn_generation=revision;
    if(input.local_day!=ogn_day_||revision!=ogn_day_revision_||!input.ogn.enabled){
        ogn_today_.clear();ogn_day_=input.local_day;ogn_day_revision_=revision;
    }
    auto aircraft=input.ogn.enabled&&input.location&&ogn_aircraft?ogn_aircraft(input):nullptr;
    if(aircraft){
        merge_ogn(population,*aircraft,*input.location,static_cast<unsigned>(input.radius),input.ogn.merge,now,input.ogn.prefer_flarm);
        for(auto& item:population)if(item.aircraft.ogn_only()){
            auto& a=item.aircraft;
            catalog_.enrich(a);
            if(a.observed_at&&(!snapshot_.traffic.last_success||*a.observed_at>*snapshot_.traffic.last_success))snapshot_.traffic.last_success=a.observed_at;
        }
        if(!input.local_day.empty())for(const auto& item:population){
            const auto& a=item.aircraft;
            if(!a.ogn_only()){
                if(a.ogn_position_utc)for(auto it=ogn_today_.begin();it!=ogn_today_.end();){
                    if(it->second.icao==a.icao24){it=ogn_today_.erase(it);ogn_day_dirty_=true;}
                    else ++it;
                }
                continue;
            }
            if(!a.adsb_observed_at&&a.observed_at&&now>=*a.observed_at&&now-*a.observed_at<ogn_fresh&&ogn_today_.size()<512){
                const bool persist=ogn_directory_key(a.icao24)&&((a.traffic_sources&traffic_ogn)!=0||
                    (!a.traffic_sources&&a.position_source==AircraftSource::ogn));
                const auto added=ogn_today_.emplace(a.icao24,OgnDayEntry{a.ogn_model,a.ogn_verified_icao,a.ogn_position_utc.value_or(0),persist}).second;
                ogn_day_dirty_|=added&&persist;
            }
        }
    }
    if(trails_){
        trails_->prune_ogn(population);
        for(const auto& p:population)if(p.aircraft.ogn_only())trails_->observe(p.aircraft,now);
    }
    if(snapshot_.selected_aircraft&&snapshot_.selected_aircraft->aircraft.ogn_only()&&
       std::none_of(population.begin(),population.end(),[&](const auto& p){return p.aircraft.icao24==snapshot_.selected_icao24;})){
        snapshot_.selected_aircraft.reset();snapshot_.selected_icao24.clear();snapshot_.selected_contact.reset();
        snapshot_.selected_route.reset();snapshot_.image.reset();snapshot_.detail_image_id.clear();
    }
    if(!input.map_center)snapshot_.radar_population=population;
    else if(!input.ogn.enabled){
        auto& radar=snapshot_.radar_population;
        radar.erase(std::remove_if(radar.begin(),radar.end(),[](const auto& p){return p.aircraft.ogn_only();}),radar.end());
        for(auto& item:radar)item.aircraft.ogn_position_utc.reset();
    }
    snapshot_.now=now_statistics(population);
    if(!population.empty()&&aircraft)snapshot_.traffic_status="Receiving local traffic";
    ogn_applied_=input.ogn.enabled;
    if(!ogn_applied_&&snapshot_.today.day==adsb_today_.day){snapshot_.today=adsb_today_;snapshot_.today_available=bool(today_)&&!adsb_today_.day.empty();}
}
void LiveData::sync_ogn_day(const LiveInput& input,Millis now){
    if(!input.storage_ready||!input.clock_valid||input.local_day.size()!=10||input.utc<1704067200)return;
    constexpr auto key="ogn-today";
    constexpr auto maximum=32768;
    AtomicStore store(daily_);
    if(ogn_disk_day_!=input.local_day){
        auto old=store.load(key,maximum);
        if(old.status==ReadStatus::ok&&old.data.substr(0,11)!=input.local_day+"\n")store.erase(key);
        ogn_disk_day_=input.local_day;
        ogn_disk_revision_.reset();
    }
    if(!input.ogn.enabled||!ogn_day_revision_||!ogn_day_identity)return;
    for(auto it=ogn_today_.begin();it!=ogn_today_.end();){
        if(it->second.utc>input.utc+5||input.utc-it->second.utc>=86400){it=ogn_today_.erase(it);ogn_day_dirty_=true;}
        else ++it;
    }
    if(ogn_disk_revision_!=ogn_day_revision_){
        auto saved=store.load(key,maximum);
        bool prune=false;
        if(saved.status==ReadStatus::ok){
            std::string_view rows=saved.data;
            if(rows.size()<11||rows.substr(0,11)!=input.local_day+"\n")prune=true;
            else {
                rows.remove_prefix(11);
                while(!rows.empty()){
                    const auto end=rows.find('\n');
                    if(end==std::string_view::npos){prune=true;break;}
                    const auto row=rows.substr(0,end);
                    rows.remove_prefix(end+1);
                    const auto separator=row.find('\t');
                    if(separator==std::string_view::npos){prune=true;continue;}
                    const auto identity=row.substr(0,separator),date=row.substr(separator+1);
                    std::int64_t at=0;
                    const auto decoded=std::from_chars(date.data(),date.data()+date.size(),at);
                    if(decoded.ec!=std::errc{}||decoded.ptr!=date.data()+date.size()||at<1704067200||
                       at>input.utc+5||input.utc-at>=86400){prune=true;continue;}
                    const auto allowed=ogn_day_identity(identity);
                    if(!allowed||ogn_today_.size()>=512){prune=true;continue;}
                    ogn_today_.emplace(std::string(identity),OgnDayEntry{allowed->ogn_model,allowed->ogn_verified_icao,at});
                }
            }
        }
        if(prune){store.erase(key);ogn_day_dirty_=true;next_ogn_save_=0;}
        ogn_disk_revision_=ogn_day_revision_;
    }
    if(input.ogn.merge)for(const auto& p:snapshot_.traffic.population)if(!p.aircraft.ogn_only()){
        for(auto it=ogn_today_.begin();it!=ogn_today_.end();){
            if(it->second.icao==p.aircraft.icao24){it=ogn_today_.erase(it);ogn_day_dirty_=true;}
            else ++it;
        }
    }
    if(!ogn_day_dirty_||now<next_ogn_save_)return;
    next_ogn_save_=now+15000;
    std::string saved=input.local_day+"\n";
    for(const auto& item:ogn_today_){
        if(!item.second.persist||!ogn_directory_key(item.first)||!ogn_day_identity(item.first)||
           item.second.utc<1704067200||item.second.utc>input.utc+5||input.utc-item.second.utc>=86400)continue;
        saved+=item.first+"\t"+std::to_string(item.second.utc)+"\n";
    }
    ogn_day_dirty_=!store.save(key,saved,maximum);
}
void LiveData::update_ogn_summary(const LiveInput& input){
    if(!input.ogn.enabled&&!ogn_applied_&&ogn_today_.empty())return;
    auto& summary=snapshot_.today;
    if(!snapshot_.today_available){
        summary={};
        summary.day=input.local_day;
        if(ogn_today_.empty())return;
        snapshot_.today_available=true;
        snapshot_.today_status="OGN today in memory";
    }
    summary.unique_aircraft+=ogn_today_.size();
    std::map<std::string,std::size_t> types;
    for(const auto& item:ogn_today_)if(!item.second.model.empty())++types[item.second.model];
    for(const auto& type:types){
        auto known=std::find_if(summary.types.begin(),summary.types.end(),[&](const auto& r){return r.code==type.first||r.name==type.first;});
        if(known==summary.types.end()){
            summary.types.push_back({type.first,type.first,{},type.second});++summary.unique_types;
        }else known->count+=type.second;
    }
    if(!types.empty()){
        std::sort(summary.types.begin(),summary.types.end(),[](const auto& a,const auto& b){return a.count!=b.count?a.count>b.count:a.code<b.code;});
        summary.common_type=summary.types.front().code;
    }
}
bool LiveData::poll_traffic(const LiveInput& input,Millis now,const std::function<bool()>& still_current){
    if(traffic_polling_)return false;
    struct Guard{bool& value;explicit Guard(bool& v):value(v){value=true;}~Guard(){value=false;}} guard(traffic_polling_);
        bool fresh = traffic_->poll(*input.location, input.radius, false, input.sleeping, now,
            [&](const std::vector<Aircraft>& aircraft,Millis at){
                if(trails_&&still_current()){trails_->measurement_gap(&aircraft);for(const auto& a:aircraft)trails_->observe(a,at);}
            });
        if(progress)progress("traffic-polled");
        if (!still_current()) {
            // An area/timezone/date edit during HTTPS cannot enter the new day's totals.
            traffic_ = std::make_unique<LocalTraffic>(provider_,true);
            previous_.reset(); snapshot_ = {}; snapshot_.traffic_status = "Settings changed; refreshing";
            return false;
        }
        const bool first_micro_sample=input.round_details&&input.layout==Layout::compact&&!snapshot_.traffic.last_success;
        snapshot_.traffic = traffic_->state();
        snapshot_.adsb_last_success=snapshot_.traffic.last_success;
        if(trails_&&!snapshot_.traffic.last_attempt_ok)trails_->measurement_gap();
        snapshot_.provider_name=provider_.active_provider();
        for(auto& item:snapshot_.traffic.population)item.aircraft.observed_at=snapshot_.traffic.last_success;
        if(fresh&&(input.plus_dashboard||first_micro_sample)&&traffic_ready){
            snapshot_.now=now_statistics(snapshot_.traffic.population);
            snapshot_.traffic_status=snapshot_.traffic.population.empty()?"Clear sky":"Receiving local traffic";
            traffic_ready(input);
        }
        for(auto& item:snapshot_.traffic.population)catalog_.enrich(item.aircraft);
        refresh_ogn(input,std::max(now,provider_.completed_at()));
        snapshot_.now = now_statistics(snapshot_.traffic.population);
        if((input.plus_dashboard||input.round_details)){const auto groups=nearby_groups(snapshot_,false);snapshot_.now.airlines=std::count_if(groups.begin(),groups.end(),[](const auto& row){return !row.key.empty();});}
        snapshot_.traffic_status = snapshot_.traffic.last_attempt_ok ?
            (snapshot_.traffic.population.empty() ? "Clear sky" : "Receiving local traffic") : snapshot_.traffic.error;
        if(!snapshot_.traffic.population.empty()&&input.ogn.enabled&&std::any_of(snapshot_.traffic.population.begin(),snapshot_.traffic.population.end(),[](const auto& p){return p.aircraft.ogn_only();}))snapshot_.traffic_status="Receiving local traffic";
        if(progress)progress("traffic-enriched");
        // Micro can display fresh traffic while the SD updates its daily totals.
        if(fresh&&input.round_details&&input.layout==Layout::compact&&traffic_ready)traffic_ready(input);
        if(fresh&&(input.plus_dashboard||input.round_details)&&input.clock_valid&&input.storage_ready)airline_days_.observe(input.local_day,snapshot_.traffic.population);

        if(fresh)selector_.observe(snapshot_.traffic.population,now);
        return fresh;
}
void LiveData::refresh_receiver(const LiveInput& input,Millis now,const std::function<bool()>& current){
    if(input.receiver_mode=="external"||input.receiver_mode=="disabled"||provider_.busy()||traffic_polling_||!previous_||!same_observation_context(*previous_,input)||
       !input.online||!input.clock_valid||input.sleeping||!input.location||!current())return;
    const bool fresh=poll_traffic(input,now,current);receiver_fresh_=receiver_fresh_||fresh;
    if(!previous_||!current())return;
    if(fresh&&!input.map_center){snapshot_.radar_population=snapshot_.traffic.population;radar_contact_=snapshot_.traffic.last_success;}
    if(input.map_center&&exploration_&&input.radar_visible&&same_map_context(*previous_,input)&&
       exploration_->poll(*input.map_center,input.map_radius,false,false,now)&&current()){
        snapshot_.radar_population=exploration_->state().population;
        for(auto& item:snapshot_.radar_population){
            item.aircraft.observed_at=exploration_->state().last_success;catalog_.enrich(item.aircraft);
            item.distance=distance_km(*input.location,*item.aircraft.position);item.bearing=bearing_degrees(*input.location,*item.aircraft.position);
            if(trails_)trails_->observe(item.aircraft,now);
        }
        radar_contact_=exploration_->state().last_success;
    }
}
void LiveData::refresh_radar_map(const LiveInput& input,Millis now,const std::function<bool()>& current) {
    if(input.airport_map_visible||!input.airport_mode_code.empty()||input.detail_kind==5||
       !input.location||!valid_position(*input.location)||now<next_map_||!current())return;
    const auto center=input.map_center.value_or(*input.location);
    const auto radius=input.map_center?input.map_radius:input.radius;
    const auto loaded=snapshot_.radar_map?snapshot_.radar_map->loaded:0;
    auto map=map_.render(center,input.layout,2*static_cast<unsigned>(radius),now,current,snapshot_.radar_map);
    if(!current())return;
    if(map)snapshot_.radar_map=std::move(map);
    const auto& ready=snapshot_.radar_map;
    const bool complete=ready&&ready->loaded&&ready->loaded==ready->expected;
    const bool unfinished=ready&&ready->loaded&&ready->loaded<ready->expected;
    const bool foreground=mini_foreground_carto(input)&&input.radar_visible;
    const bool advanced=foreground&&unfinished&&ready->loaded>loaded;
    next_map_=now+(input.sleeping||complete?300000:advanced?250:input.radar_visible||unfinished?2000:60000);
    if(foreground&&radar_ready&&ready&&ready->loaded)radar_ready(input);
}

void LiveData::tick(const LiveInput& input, Millis now, const std::function<bool()>& still_current,const std::function<bool()>& map_current) {
    if(progress)progress(input.clock_valid?"secure-begin":"begin");
    provider_.configure_receiver(input.receiver_mode,input.receiver_url);
    selector_.expire(now); // Runs even without a fresh provider response or automatic selection.
    if(trails_){
        if(trail_location_.has_value()!=input.location.has_value()||(trail_location_&&input.location&&
           (trail_location_->latitude!=input.location->latitude||trail_location_->longitude!=input.location->longitude)))trails_->clear();
        trail_location_=input.location;trails_->expire(std::max(now,provider_.completed_at()));
        if(!input.online||input.sleeping)trails_->measurement_gap();
    }
    catalog_.refresh(input.storage_ready);
    if(progress)progress(input.clock_valid?"secure-catalog-ready":"catalog-ready");
    const auto current_map=[&]{return still_current()&&(!map_current||map_current());};
    if(!input.show_airports||!input.storage_ready||!input.location){snapshot_.airports.reset();airports_.invalidate();}
    else if(input.radar_visible){
        const auto center=input.map_center.value_or(*input.location);
        const auto radius=input.map_center?input.map_radius:input.radius;
        auto airports=airports_.nearby(center,static_cast<unsigned>(radius)*1.5,current_map,input.airport_categories);
        if(current_map())snapshot_.airports=std::move(airports);
    }
    auto airport_input=input;
    if(input.airport_mode_code!=snapshot_.mode_airport_code){
        snapshot_.mode_airport.reset();snapshot_.airport_movements.reset();snapshot_.airport_basemap.reset();
        snapshot_.airport_aircraft_details.reset();
        snapshot_.mode_airport_code=input.airport_mode_code;snapshot_.mode_airport_checked=false;next_airport_basemap_=next_airport_route_=0;
    }
    if(!input.storage_ready)snapshot_.mode_airport.reset();
    if(!input.airport_mode_code.empty()){
        if(input.storage_ready&&!snapshot_.mode_airport&&airport_mode_position_){
            if(const auto position=airport_mode_position_(input.airport_mode_code)){
                const auto candidates=airports_.nearby(*position,8,current_map);
                if(candidates&&current_map())for(const auto& airport:*candidates)
                    if(airport.iata==input.airport_mode_code||airport.icao==input.airport_mode_code){snapshot_.mode_airport=std::make_shared<Airport>(airport);break;}
            }
            if(current_map())snapshot_.mode_airport_checked=true;
        }
        airport_input.airport_target=snapshot_.mode_airport;
        airport_input.airport_id=snapshot_.mode_airport?snapshot_.mode_airport->id:std::string{};
    }
    refresh_airport_logo(airport_input,current_map);
    if(airport_input.airport_id.empty()||input.layout!=Layout::large||!input.storage_ready)snapshot_.airport_map.reset();
    else if(airport_maps_&&airport_input.airport_target){auto map=airport_maps_->get(*airport_input.airport_target,input.plus_dashboard,input.airport_map_dark,current_map);if(current_map())snapshot_.airport_map=std::move(map);}
    else if(airport_maps_&&snapshot_.airports){
        const auto a=std::find_if(snapshot_.airports->begin(),snapshot_.airports->end(),[&](const Airport& a){return a.id==input.airport_id;});
        if(a!=snapshot_.airports->end()){auto map=airport_maps_->get(*a,input.plus_dashboard,input.airport_map_dark,current_map);if(current_map())snapshot_.airport_map=std::move(map);}else snapshot_.airport_map.reset();
    }
    if(!airport_input.airport_target||airport_input.airport_target->id!=airport_basemap_id_){
        snapshot_.airport_basemap.reset();next_airport_basemap_=0;
        airport_basemap_id_=airport_input.airport_target?airport_input.airport_target->id:std::string{};
    }
    if(previous_&&(previous_->map_style!=input.map_style||previous_->map_revision!=input.map_revision)) {
        snapshot_.radar_map.reset();snapshot_.detail_map.reset();snapshot_.airport_basemap.reset();next_map_=next_detail_map_=next_airport_basemap_=0;
    }
    if(previous_&&(previous_->map_center.has_value()!=input.map_center.has_value()||previous_->map_radius!=input.map_radius||
       (input.map_center&&previous_->map_center&&(input.map_center->latitude!=previous_->map_center->latitude||input.map_center->longitude!=previous_->map_center->longitude))))next_map_=input.map_center?now+750:0;
    if (!previous_ || !same_area(*previous_, input)) {
        receiver_fresh_=false;statistics_airports_.reset();statistics_radius_=10;
        snapshot_.radar_map.reset();snapshot_.detail_map.reset();next_map_=next_detail_map_=0;
        traffic_ = std::make_unique<LocalTraffic>(provider_,true);
        snapshot_.traffic = {}; snapshot_.adsb_last_success.reset(); snapshot_.now = {}; snapshot_.selected_icao24.clear(); snapshot_.selected_route.reset(); route_key_.clear();
        snapshot_.livery = {}; snapshot_.image.reset(); snapshot_.airline_logo.reset(); logo_key_.clear(); livery_key_.clear();
        selector_.reset();exploration_.reset();exploration_center_.reset();snapshot_.radar_population.clear();snapshot_.selected_aircraft.reset();snapshot_.selected_contact.reset();radar_contact_.reset();next_exploration_request_=0;
    }
    if (!previous_ || previous_->storage_ready != input.storage_ready) {
        prepared_liveries_.clear();
        library_.invalidate_index();
        next_map_=0;
        today_.reset(); day_.clear(); retry_today_ = retry_livery_ = 0; livery_key_.clear(); snapshot_.livery = {}; snapshot_.image.reset();
    }
    if (previous_ && previous_->local_day != input.local_day) snapshot_.today_incomplete = false;
    if(input.radar_visible&&(!previous_||!previous_->radar_visible)&&
       (!snapshot_.radar_map||snapshot_.radar_map->loaded<snapshot_.radar_map->expected))next_map_=0;
    const bool compact_details=input.round_details&&input.layout==Layout::compact;
    const bool mini_details=input.round_details&&input.layout==Layout::large;
    if(input.round_details&&input.detail_kind==5&&(!previous_||previous_->detail_kind!=5))next_detail_map_=0;
    previous_ = input;
    if(now>=next_ogn_refresh_){refresh_ogn(input,now);next_ogn_refresh_=now+750;}
    const bool foreground_radar=mini_foreground_carto(input)&&input.radar_visible;
    if(foreground_radar)refresh_radar_map(input,now,current_map);
    if(!still_current())return;
    if(mini_details&&input.detail_target)refresh_detail_map(input,now,current_map);
    if(progress)progress(input.clock_valid?"secure-selection":"selection");
    refresh_selection(input,now,still_current);
    if(progress)progress(input.clock_valid?"secure-selection-ready":"selection-ready");
    if(mini_details&&!input.detail_target)refresh_detail_map(input,now,current_map);
    bool fresh = receiver_fresh_;receiver_fresh_=false;
    if (!input.location || !valid_position(*input.location)) snapshot_.traffic_status = "Set a location";
    else if(input.receiver_mode=="disabled")snapshot_.traffic_status=snapshot_.traffic.population.empty()?"Waiting for FLARM traffic":"Receiving local traffic";
    else if (!input.online) snapshot_.traffic_status = "Offline; waiting for Wi-Fi";
    else if (!input.clock_valid) snapshot_.traffic_status = "Waiting for secure network time";
    else {
        if(progress)progress("traffic-request");
        fresh = poll_traffic(input,now,still_current)||fresh;
        if(progress)progress("traffic-ready");
        if(!still_current())return;
        refresh_selection(input,now,still_current);
        prepare_next_livery(input,now,still_current);
    }
    if(routes_){
        const auto& population=snapshot_.radar_population.empty()?snapshot_.traffic.population:snapshot_.radar_population;
        auto selected=snapshot_.selected_aircraft?snapshot_.selected_aircraft->aircraft.callsign:std::string{};
        if(!input.selected_icao24.empty())for(const auto& item:population)if(item.aircraft.icao24==input.selected_icao24){selected=item.aircraft.callsign;break;}
        routes_->selected(selected,now);
        routes_->observe(population,now,input.utc,input.online&&input.clock_valid&&!input.sleeping);
        for(auto& item:snapshot_.traffic.population)if(auto route=routes_->cached(item.aircraft.callsign,now)){
            if(route_plausible(*route,item.aircraft)){item.aircraft.origin=route->origin;item.aircraft.destination=route->destination;}
        }
        if(routes_->session_scoped())refresh_route(input,now,still_current);
    }
    if(compact_details)refresh_detail_map(input,now,current_map);
    refresh_airport_traffic(airport_input,now,current_map);
    refresh_airport_routes(airport_input,now,current_map);
    refresh_airport_movement_artwork(airport_input,current_map);
    if(!input.online||!input.clock_valid)for(auto& item:snapshot_.traffic.population)catalog_.enrich(item.aircraft);
    // A retained RTC can be valid before Wi-Fi reconnects. Give the Micro's
    // first live request priority over scanning the SD's daily records.
    const bool defer_daily=input.round_details&&input.layout==Layout::compact&&input.location&&
        !snapshot_.traffic.last_success&&now<30000;
    if (!input.storage_ready || !input.clock_valid || input.local_day.empty() || defer_daily) {
        snapshot_.today_available = false; snapshot_.today = {};
        snapshot_.today_status = !input.storage_ready ? "SD unavailable; TODAY cannot be saved" :
            defer_daily&&input.clock_valid&&!input.local_day.empty()?"Waiting for first traffic update":"Waiting for local date";
        if (fresh && !snapshot_.traffic.population.empty()) snapshot_.today_incomplete = true;
        today_.reset(); day_.clear();
    } else {
        std::string excluded;
        if((input.plus_dashboard||input.round_details)&&input.location){
            if(!statistics_airports_)statistics_airports_=std::make_unique<AirportCatalog>(library_files_);
            // Expand until the nearest airport is known, independently of
            // the radar radius or airport-icon preferences.
            auto nearest=statistics_airports_->nearby(*input.location,statistics_radius_,still_current,{{true,true,true,true,true,true,false}});
            while(nearest&&nearest->empty()&&statistics_radius_<20040){statistics_radius_=std::min(20040.0,statistics_radius_*10);nearest=statistics_airports_->nearby(*input.location,statistics_radius_,still_current,{{true,true,true,true,true,true,false}});}
            snapshot_.nearest_airport=nearest&&!nearest->empty()?(!nearest->front().iata.empty()?nearest->front().iata:nearest->front().icao):std::string{};
            if(input.exclude_nearest_airport&&nearest&&!nearest->empty())excluded=nearest->front().icao+"|"+nearest->front().iata;
        }
        if(progress)progress("daily-airports-ready");
        if(input.ogn.enabled){snapshot_.today=adsb_today_;snapshot_.today_available=bool(today_)&&!adsb_today_.day.empty();}
        bool refresh_summary = fresh||excluded!=excluded_destination_;
        excluded_destination_=excluded;
        if (day_ != input.local_day) { today_.reset(); retry_today_ = 0; day_ = input.local_day; snapshot_.today = {}; snapshot_.today_available = false; }
        if (!today_ && now >= retry_today_) {
            auto candidate = std::make_unique<TodayStore>(daily_);
            if (candidate->begin_day(input.local_day)) { today_ = std::move(candidate); day_ = input.local_day; refresh_summary = true; }
            else { snapshot_.today_status = candidate->error(); retry_today_ = now + 30000; }
        }
        if(progress)progress("daily-store-ready");
        if (today_ && refresh_summary) {
            std::string route_warning;
            bool ok = !fresh || today_->observe(snapshot_.traffic.population);
            if(ok&&fresh&&(input.plus_dashboard||input.round_details))ok=today_->observe_history(snapshot_.traffic.population,input.utc,input.timezone_name,input.history_days,now);
            if(ok&&fresh&&(input.plus_dashboard||input.round_details)&&routes_){
                std::vector<DailyFlight> flights;
                for(const auto& item:snapshot_.traffic.population){const auto& a=item.aircraft;
                    const auto route=routes_->cached(a.callsign,now);
                    if(route&&route_plausible(*route,a)&&!route->destination.empty())flights.push_back({a.icao24,a.callsign,route->origin,route->destination,route->destination_iata,route->destination_name,route->destination_position});
                }
                if(!today_->observe_routes(flights))route_warning=today_->error();
            }
            if (ok) ok = today_->summary(snapshot_.today,excluded);
            if(ok&&(input.plus_dashboard||input.round_details)){
                // Enrich names from local SD once per summary, without new network calls.
                for(unsigned kind=0;kind<2;++kind){auto& ranks=kind?snapshot_.today.types:snapshot_.today.airlines;
                    for(unsigned i=0;i<ranks.size()&&i<100&&still_current();++i){if(!kind&&!ranks[i].identity.empty())continue;Aircraft item;if(kind)item.type_icao=ranks[i].code;else item.airline_icao=ranks[i].code;catalog_.enrich(item);
                        if(item.catalog)ranks[i].name=kind?item.catalog->aircraft_name:item.catalog->airline_name;
                    }
                }
            }
            snapshot_.today_available = ok;
            if(ok&&!route_warning.empty()){
                snapshot_.today.destinations.clear();snapshot_.today.destinations_available=false;
                snapshot_.today.destination_status=route_warning;
            }
            snapshot_.today_status = ok ? (snapshot_.today.destinations_available?"Saved on SD":"Saved on SD; destinations unavailable: "+snapshot_.today.destination_status) : today_->error();
            if(ok)adsb_today_=snapshot_.today;
            if (!ok) { today_.reset(); retry_today_ = now + 30000; }
        }
        if (fresh && !snapshot_.today_available && !snapshot_.traffic.population.empty()) snapshot_.today_incomplete = true;
        // The Mini timeline switches between series already present in one history snapshot.
        const auto history_mode=input.round_details&&input.layout==Layout::large?"aircraft":input.timeline_mode;
        const auto selection=input.timeline_period+":"+history_mode+":"+input.timezone_name+":"+input.local_day;
        if((input.plus_dashboard||input.round_details)&&input.timeline_visible&&today_&&(now>=next_history_||selection!=history_selection_)){
            auto history=std::make_shared<TrafficHistorySnapshot>();
            if(today_->history(*history,input.timeline_period,history_mode,input.utc,input.timezone_name,input.history_days))snapshot_.history=std::move(history);
            else{history->requested_period=input.timeline_period;history->mode=history_mode;history->status=today_->error();snapshot_.history=std::move(history);}
            history_selection_=selection;next_history_=now+30000;
        }
    }
    refresh_today_highlights(input,now,fresh,still_current);
    sync_ogn_day(input,now);
    snapshot_.adsb_today=adsb_today_;
    update_ogn_summary(input);
    if(progress)progress("daily-ready");
    refresh_highlights(input,now,still_current);

    refresh_statistics(input,now,still_current,true);
    // Retired feature: old saved preferences must not schedule secondary art.
    snapshot_.look_outside.reset();snapshot_.look_outside_image.reset();snapshot_.look_outside_livery={};
    if(input.detail_target)refresh_details(input,now,still_current);
    const bool airport_dashboard=input.plus_dashboard&&!input.airport_mode_code.empty();
    const bool finish_airport_basemap=mini_airport_map_unfinished(input,snapshot_.airport_basemap.get());
    if((input.airport_map_visible||finish_airport_basemap)&&airport_input.airport_target&&
       (airport_dashboard||!snapshot_.airport_map||snapshot_.airport_map->overlay)&&now>=next_airport_basemap_){
        const auto center=airport_input.airport_target->position;
        auto frame=map_.render_airport(center,now,current_map,snapshot_.airport_basemap,airport_dashboard);
        if(!still_current())return;
        if(frame&&current_map())snapshot_.airport_basemap=std::move(frame);
        const auto& ready=snapshot_.airport_basemap;
        next_airport_basemap_=now+(ready&&ready->loaded&&ready->loaded==ready->expected?300000:2000);
    }
    if(airport_input.airport_target)refresh_airport_aircraft_details(airport_input,now,current_map);
    else snapshot_.airport_aircraft_details.reset();
    if(!foreground_radar)refresh_radar_map(input,now,current_map);
    if(!still_current())return;
    if(input.map_center){
        const auto center=*input.map_center;
        if(!exploration_center_||center.latitude!=exploration_center_->latitude||center.longitude!=exploration_center_->longitude||input.map_radius!=exploration_radius_){
            exploration_center_=center;exploration_radius_=input.map_radius;exploration_changed_=now;exploration_=std::make_unique<LocalTraffic>(provider_,true);
        }
        // Settle the gesture first; exploration never contributes to TODAY.
        if(input.radar_visible&&now>=exploration_changed_+750&&now>=next_exploration_request_&&input.online&&input.clock_valid&&!input.sleeping){
            next_exploration_request_=now+std::min<Millis>(5000,provider_.poll_interval());
            if(exploration_->poll(center,input.map_radius,false,false,now,
                [&](const std::vector<Aircraft>& aircraft,Millis at){
                    if(trails_&&current_map())for(const auto& a:aircraft)trails_->observe(a,at);
                })&&current_map()){
                snapshot_.radar_population=exploration_->state().population;
                for(auto& item:snapshot_.radar_population){
                    item.aircraft.observed_at=exploration_->state().last_success;
                    catalog_.enrich(item.aircraft);
                }
                radar_contact_=exploration_->state().last_success;
                for(auto& p:snapshot_.radar_population){p.distance=distance_km(*input.location,*p.aircraft.position);p.bearing=bearing_degrees(*input.location,*p.aircraft.position);}
            }
        }
        if(input.ogn.enabled&&input.location&&ogn_aircraft){
            auto& radar=snapshot_.radar_population;
            radar.erase(std::remove_if(radar.begin(),radar.end(),[](const auto& p){return p.aircraft.ogn_only();}),radar.end());
            if(auto extra=ogn_aircraft(input)){
                merge_ogn(radar,*extra,*input.map_center,static_cast<unsigned>(input.map_radius),input.ogn.merge,now,input.ogn.prefer_flarm);
                for(auto& p:radar)if(p.aircraft.ogn_only()){
                    p.distance=distance_km(*input.location,*p.aircraft.position);
                    p.bearing=bearing_degrees(*input.location,*p.aircraft.position);
                }
            }
        }
    }else{exploration_.reset();exploration_center_.reset();snapshot_.radar_population=snapshot_.traffic.population;radar_contact_=snapshot_.traffic.last_success;}
    refresh_selection(input,now,still_current);
    prepare_next_livery(input,now,still_current);
    if(!input.round_details)refresh_detail_map(input,now,current_map);
    refresh_route(input,now,still_current);
}
void LiveData::refresh_route(const LiveInput& input,Millis now,const std::function<bool()>& still_current){
    if(!snapshot_.selected_aircraft)return;
    const auto a=snapshot_.selected_aircraft->aircraft;
    const auto route_key=a.icao24+":"+a.callsign;
    if(route_key!=route_key_){snapshot_.selected_route.reset();route_key_=route_key;next_route_=0;}
    if(routes_&&routes_->session_scoped()){
        auto route=routes_->cached(a.callsign,now);
        snapshot_.selected_route=route&&route_plausible(*route,a)?std::move(route):std::nullopt;
        return;
    }
    if(routes_&&input.online&&input.clock_valid&&!input.sleeping&&!a.callsign.empty()&&now>=next_route_){
        auto route=routes_->lookup(a.callsign);
        if(!still_current()){snapshot_.selected_route.reset();route_key_.clear();return;}
        // A touch selection can change while HTTPS is in progress.
        if(snapshot_.selected_icao24==a.icao24){snapshot_.selected_route=route&&route_plausible(*route,a)?std::move(route):std::nullopt;next_route_=now+(routes_->pending()?100:30000);}
    }
}
void LiveData::refresh_selection(const LiveInput& input,Millis now,const std::function<bool()>& still_current){
    prepared_liveries_.configure(input.layout==Layout::large);snapshot_.livery_cache_metrics=prepared_liveries_.metrics();if(input.layout==Layout::large)snapshot_.livery_cache_metrics.ui_ready=snapshot_.detail_images.size();
    if(progress)progress(input.clock_valid?"secure-selection-logo":"selection-logo");
    refresh_airport_logo(input,still_current);
    if(progress)progress(input.clock_valid?"secure-selection-context":"selection-context");
    if(!previous_||!same_observation_context(*previous_,input)||!still_current())return;
    if(progress)progress(input.clock_valid?"secure-selection-statistics":"selection-statistics");
    if(statistics_previews_enabled(input) && (input.statistics_request.kind || !snapshot_.statistics_assets.empty()))
        refresh_statistics(input,now,still_current);
    if(progress)progress(input.clock_valid?"secure-selection-look":"selection-look");
    if(progress)progress(input.clock_valid?"secure-selection-choose":"selection-choose");
    const auto previous_selection=snapshot_.selected_icao24;const auto previous_image=snapshot_.image;const bool previous_route=bool(snapshot_.selected_route);
    const auto publish_selection=[&]{if(selection_ready&&still_current()&&(snapshot_.selected_icao24!=previous_selection||snapshot_.image!=previous_image||bool(snapshot_.selected_route)!=previous_route))selection_ready(input);};
    const auto visible=[&](const auto& item){return input.altitude_filter.allows(item.aircraft);};
    const auto wanted=input.selected_icao24.empty()
        ?selector_.select(snapshot_.traffic.population,input.aircraft_selection,input.interest,now,input.sky_visible?std::optional<double>{input.sky_bearing}:std::nullopt,input.altitude_filter):input.selected_icao24;
    auto selected=std::find_if(snapshot_.traffic.population.begin(),snapshot_.traffic.population.end(),
        [&](const auto& item){return item.aircraft.icao24==wanted&&visible(item);});
    const PositionedAircraft* chosen=selected==snapshot_.traffic.population.end()?nullptr:&*selected;
    if(chosen)snapshot_.selected_contact=chosen->aircraft.ogn_only()?chosen->aircraft.observed_at:snapshot_.adsb_last_success;
    if(!chosen&&!wanted.empty())for(const auto& item:snapshot_.radar_population)if(item.aircraft.icao24==wanted&&visible(item)){chosen=&item;snapshot_.selected_contact=radar_contact_;break;}
    // Keep the tapped exploration aircraft on its detail page after returning home.
    if(!chosen&&!input.radar_visible&&snapshot_.selected_aircraft&&visible(*snapshot_.selected_aircraft)&&snapshot_.selected_aircraft->aircraft.icao24==wanted&&
       (input.detail_kind||((input.plus_dashboard||input.round_details)&&!input.selected_icao24.empty())||(snapshot_.selected_contact&&now>=*snapshot_.selected_contact&&now-*snapshot_.selected_contact<=60000)))chosen=&*snapshot_.selected_aircraft;
    if(!chosen)selected=std::find_if(snapshot_.traffic.population.begin(),snapshot_.traffic.population.end(),visible);
    if(!chosen&&selected!=snapshot_.traffic.population.end()){chosen=&*selected;snapshot_.selected_contact=chosen->aircraft.ogn_only()?chosen->aircraft.observed_at:snapshot_.adsb_last_success;}
    if(!chosen){snapshot_.selected_aircraft.reset();snapshot_.selected_icao24.clear();snapshot_.selected_contact.reset();snapshot_.selected_route.reset();snapshot_.livery={};snapshot_.image.reset();snapshot_.airline_logo.reset();logo_key_.clear();livery_key_.clear();publish_selection();return;}
    snapshot_.selected_aircraft=*chosen;
    catalog_.enrich(snapshot_.selected_aircraft->aircraft);
    const auto& a=snapshot_.selected_aircraft->aircraft;
    if(snapshot_.selected_icao24!=a.icao24){
        snapshot_.selected_route.reset();route_key_.clear();next_route_=0;
        if(routes_)snapshot_.selected_route=routes_->cached(a.callsign,now);
    }
    snapshot_.selected_icao24=a.icao24;
    if(routes_)routes_->selected(a.callsign,now);
    // Plus route transport only enqueues or collects a completed reply here.
    // Run it before SD/tile work and during cooperative HTTPS waits.
    if(input.plus_dashboard&&routes_&&routes_->nonblocking()){
        refresh_route(input,now,still_current);
        if(!still_current())return;
    }
    if(!snapshot_.selected_route&&routes_)snapshot_.selected_route=routes_->cached(a.callsign,now);
    if(snapshot_.selected_route&&!route_plausible(*snapshot_.selected_route,a))snapshot_.selected_route.reset();
    const auto painted_airline=livery_airline(a);
    // Publish the aircraft image before the independent tail SD lookup.
    if(logo_key_!=painted_airline){snapshot_.airline_logo.reset();snapshot_.logo_asset={};}
    const auto refresh_tail=[&]{
    // Plus uses a separate hash-verified tail family; legacy wordmarks remain off.
    if(input.airline_tails&&input.storage_ready){
        if(logo_key_!=painted_airline||now>=retry_logo_){
            LiveryResult asset;auto image=load_airline_tail(library_files_,painted_airline,asset,still_current,&library_);
            if(!still_current())return;
            snapshot_.airline_logo=std::move(image);snapshot_.logo_asset=std::move(asset);logo_key_=painted_airline;retry_logo_=now+60000;
        }
    }else{snapshot_.airline_logo.reset();snapshot_.logo_asset={};logo_key_.clear();}
    };
    const auto key = selection_livery_key(a,input);
    if (!input.storage_ready) { snapshot_.livery = {}; snapshot_.image.reset(); snapshot_.airline_logo.reset(); logo_key_.clear(); livery_key_.clear(); prepared_liveries_.clear(); }
    else if (key != livery_key_ || now >= retry_livery_) {
        if(input.plus_dashboard||key!=livery_key_){
            if(const auto* prepared=prepared_liveries_.get(key,now)){
                snapshot_.livery=prepared->asset;snapshot_.image=prepared->image;livery_key_=key;retry_livery_=now+60000;
                snapshot_.livery_cache_metrics=prepared_liveries_.metrics();publish_prepared_liveries(input);publish_selection();refresh_details(input,now,still_current);refresh_tail();return;
            }
        }
        auto asset=library_.aircraft(a,input.layout);
        auto image=snapshot_.image;
        if(!image||snapshot_.livery.hash!=asset.hash||key!=livery_key_)
            image=decode_livery(library_files_,library_,a,input.layout,asset,input.layout==Layout::compact?300:640,input.layout==Layout::compact&&a.catalog&&!a.catalog->special_name.empty()?70:(input.layout==Layout::compact?88:180),still_current);
        if(!still_current()){
            snapshot_.livery={};snapshot_.image.reset();snapshot_.airline_logo.reset();logo_key_.clear();livery_key_.clear();return;
        }
        snapshot_.livery=std::move(asset);snapshot_.image=std::move(image);
        livery_key_ = key; retry_livery_ = now + 60000;
        if(snapshot_.image){
            prepared_liveries_.store({key,snapshot_.livery,snapshot_.image,now});
            snapshot_.livery_cache_metrics=prepared_liveries_.metrics();
            if(input.layout==Layout::large)publish_prepared_liveries(input);
            else{auto& details=snapshot_.detail_images;details.erase(std::remove_if(details.begin(),details.end(),[&](const auto& entry){return entry.key==key;}),details.end());if(details.size()>=3)details.erase(details.begin());details.push_back({*snapshot_.selected_aircraft,snapshot_.livery,snapshot_.image,key});}
        }
    }


    publish_selection();
    // Display the selected aircraft image before descriptions, alliance and
    // airline-day SD lookups. A ready preview must not wait for metadata.
    refresh_details(input,now,still_current);
    refresh_tail();
}
void LiveData::prepare_next_livery(const LiveInput& input,Millis now,const std::function<bool()>& current){
    if((!input.plus_dashboard&&!input.round_details)||input.layout!=Layout::large||!input.storage_ready||input.sleeping||input.detail_kind||now<next_livery_prefetch_||!current())return;
    const auto& population=input.radar_visible&&!snapshot_.radar_population.empty()?snapshot_.radar_population:snapshot_.traffic.population;
    auto selected=std::find_if(population.begin(),population.end(),[&](const auto& item){return item.aircraft.icao24==snapshot_.selected_icao24;});
    if(selected==population.end()||population.size()<2)return;
    const auto index=std::size_t(selected-population.begin());
    // Prepare immediate neighbours first. At most one image per second, after
    // publishing the selected aircraft; never change selection or request traffic.
    for(std::size_t distance=1;distance<=3&&distance<population.size();++distance)for(bool backwards:{false,true}){
        auto a=population[(index+(backwards?population.size()-distance:distance))%population.size()].aircraft;
        catalog_.enrich(a);if(!current())return;
        const auto key=selection_livery_key(a,input);if(prepared_liveries_.contains(key,now))continue;
        next_livery_prefetch_=now+1000;
        auto asset=library_.aircraft(a,input.layout);auto image=decode_livery(library_files_,library_,a,input.layout,asset,640,180,current);
        if(!current())return;
        prepared_liveries_.store({key,std::move(asset),std::move(image),now},livery_key_,true);
        snapshot_.livery_cache_metrics=prepared_liveries_.metrics();publish_prepared_liveries(input);
        if(selection_ready&&current())selection_ready(input);
        return;
    }
}
void LiveData::publish_prepared_liveries(const LiveInput& input){
    if(input.layout!=Layout::large||(!input.plus_dashboard&&!input.round_details))return;
    snapshot_.detail_images.clear();
    for(const auto& cached:prepared_liveries_.entries()){
        if(!cached.image)continue;
        const PositionedAircraft* match=nullptr;
        for(const auto& item:snapshot_.traffic.population)if(selection_livery_key(item.aircraft,input)==cached.key){match=&item;break;}
        if(!match)for(const auto& item:snapshot_.radar_population)if(selection_livery_key(item.aircraft,input)==cached.key){match=&item;break;}
        if(match)snapshot_.detail_images.push_back({*match,cached.asset,cached.image,cached.key});
    }
    snapshot_.livery_cache_metrics=prepared_liveries_.metrics();snapshot_.livery_cache_metrics.ui_ready=snapshot_.detail_images.size();
}
void LiveData::refresh_alliance(const LiveInput& input,Millis now,const std::function<bool()>& current){
    const auto* aircraft=input.detail_target?&*input.detail_target:
        snapshot_.selected_aircraft?&snapshot_.selected_aircraft->aircraft:nullptr;
    const bool show=input.storage_ready&&(input.plus_dashboard||
        (input.round_details&&input.layout==Layout::large&&input.detail_kind!=0));
    const auto* identity=aircraft&&aircraft->catalog&&!aircraft->catalog->airline_unverified?aircraft->catalog.get():nullptr;
    if(!show||!identity||identity->airline_id.empty()||identity->role==ServiceRole::unknown){
        snapshot_.alliance.reset();snapshot_.alliance_airline.clear();snapshot_.alliance_role=ServiceRole::unknown;alliance_lookup_key_.clear();
        snapshot_.alliance_member_logos={};snapshot_.alliance_logo_group.clear();alliance_logos_key_.clear();
        return;
    }
    const auto key=identity->version+":"+identity->airline_id+":"+std::to_string(static_cast<int>(identity->role));
    if(key!=alliance_lookup_key_||now>=next_alliance_lookup_){
        auto group=detail_library_.alliance_for(identity->airline_id,identity->role);
        if(!current())return;
        snapshot_.alliance=std::move(group);snapshot_.alliance_airline=identity->airline_id;snapshot_.alliance_role=identity->role;
        alliance_lookup_key_=key;next_alliance_lookup_=now+60000;
    }
    auto group=snapshot_.alliance;
    if(!input.plus_dashboard||input.detail_kind!=alliance_detail_kind||!group){
        snapshot_.alliance_member_logos={};snapshot_.alliance_logo_group.clear();alliance_logos_key_.clear();
        return;
    }
    const auto logo_key=key+":"+group->id+":"+std::to_string(input.alliance_offset);
    if(logo_key==alliance_logos_key_)return;
    decltype(snapshot_.alliance_member_logos) logos;
    for(unsigned i=0;i<logos.size()&&std::size_t(input.alliance_offset)+i<group->members.size();++i){
        if(!current())return;
        const auto asset=library_.logo(group->members[input.alliance_offset+i].id,Layout::large);
        logos[i]=decode_png(library_files_,asset,100,30,current,true);
    }
    if(!current())return;
    snapshot_.alliance_member_logos=std::move(logos);snapshot_.alliance_logo_group=group->id;
    snapshot_.alliance_logo_offset=input.alliance_offset;alliance_logos_key_=logo_key;
}
void LiveData::refresh_details(const LiveInput& input,Millis now,const std::function<bool()>& current){
    refresh_alliance(input,now,current);
    if(!(input.plus_dashboard||input.round_details)||!input.detail_kind||(!snapshot_.selected_aircraft&&!input.detail_target)){snapshot_.detail_livery.reset();snapshot_.detail_neutral.reset();snapshot_.detail_logo.reset();detail_asset_key_.clear();return;}
    if(input.detail_kind==alliance_detail_kind)return;
    const auto& a=input.detail_target?*input.detail_target:snapshot_.selected_aircraft->aircraft;
    // Keep the last composed map across Back/reopen. Proximity needs positions,
    // not catalog articles or airline-day SD queries. Identity/context changes
    // still invalidate it, and render_proximity refits if the aircraft moves out.
    if(input.detail_kind==5){
        if(snapshot_.detail_image_id!=a.icao24){snapshot_.detail_map.reset();next_detail_map_=0;}
        snapshot_.detail_image_id=a.icao24;
        return;
    }
    const auto catalog_key=a.type_icao+":"+(a.catalog?a.catalog->airline_id:"");
    if(input.storage_ready&&(!snapshot_.detail_catalog||snapshot_.detail_catalog->key!=catalog_key||now>=next_detail_catalog_)){
        auto data=std::make_shared<DetailCatalog>(load_detail_catalog(detail_library_,a));if(!current())return;snapshot_.detail_catalog=std::move(data);next_detail_catalog_=now+60000;
    }
    snapshot_.airline_day=airline_days_.summary(a.catalog&&!a.catalog->airline_unverified?a.catalog->airline_id:"");
    if(!input.clock_valid||snapshot_.airline_day.day!=input.local_day)snapshot_.airline_day.available=false;
    if(!input.storage_ready){snapshot_.detail_catalog.reset();snapshot_.detail_neutral.reset();snapshot_.detail_livery.reset();snapshot_.detail_logo.reset();detail_asset_key_.clear();return;}
    const auto key=a.icao24+":"+a.registration+":"+catalog_key+":"+(a.catalog?a.catalog->version:"")+":"+std::to_string(input.detail_kind);
    if(key!=detail_asset_key_){
        if(snapshot_.detail_image_id!=a.icao24){snapshot_.detail_map.reset();next_detail_map_=0;}
        snapshot_.detail_neutral.reset();snapshot_.detail_livery.reset();snapshot_.detail_logo.reset();
        if(input.detail_kind==1){auto asset=library_.aircraft(a,input.layout);const unsigned width=input.round_details?(input.layout==Layout::compact?340:760):1200;snapshot_.detail_livery=decode_livery(library_files_,library_,a,input.layout,asset,width,input.round_details?width/3:410,current);}
        if(input.detail_kind==2){
            auto master=a.catalog?a.catalog->master_name:std::string{};if(master.empty())if(const auto* type=type_mapping(reference::mappings,a.type_icao))master=type->artwork;
            // An index row marked '*' can still refer to registration artwork.
            // Require the actual neutral filename; otherwise use the UI symbol.
            if(!master.empty()){auto asset=library_.lookup(a.type_icao,{},Layout::large,false,master+"_unknown.png");snapshot_.detail_neutral=decode_png(library_files_,asset,680,235,current,true);}
        }
        if(input.detail_kind==3&&a.catalog&&!a.catalog->airline_unverified&&!a.catalog->airline_id.empty()){auto asset=library_.logo(a.catalog->airline_id,Layout::large);snapshot_.detail_logo=decode_png(library_files_,asset,500,140,current,true);}
        if(!current())return;snapshot_.detail_image_id=a.icao24;detail_asset_key_=key;
    }
}
void LiveData::refresh_detail_map(const LiveInput& input,Millis now,const std::function<bool()>& current){
    // Network-capable tile work must never run from refresh_selection: that
    // function also executes as the transport's cooperative waiting callback.
    if(!(input.plus_dashboard||input.round_details)||input.detail_kind!=5||!current())return;
    const unsigned size=input.round_details?(input.layout==Layout::compact?360:800):0;
    const bool mini=size==800;
    const auto* live=snapshot_.selected_aircraft?&snapshot_.selected_aircraft->aircraft:nullptr;
    const auto* pinned=input.detail_target?&*input.detail_target:nullptr;
    const auto* aircraft=mini&&pinned?pinned:live;
    if(!aircraft)return;
    const auto id=aircraft->icao24;
    if(size){
        if(!mini&&pinned&&pinned->icao24!=id)return;
        if(snapshot_.detail_image_id!=id){snapshot_.detail_map.reset();next_detail_map_=0;}
        snapshot_.detail_image_id=id;
    }
    auto aircraft_position=aircraft->position;
    if(mini&&live&&live->icao24==id&&live->position&&valid_position(*live->position))
        aircraft_position=live->position;
    if(input.location&&aircraft_position&&valid_position(*aircraft_position)&&now>=next_detail_map_){
        const auto selected=[&]{return current()&&(mini||snapshot_.selected_icao24==id);};
        const auto& radar=snapshot_.radar_map;
        const auto home=*input.location, position=*aircraft_position;
        const auto& previous=snapshot_.detail_map;
        if(mini&&(!previous||!previous->loaded||previous->loaded<previous->expected)&&radar&&radar->image&&radar->loaded&&
           radar->loaded==radar->expected&&mini_proximity_fits(radar->viewport,home,position)&&
           (!pinned||!pinned->position||mini_proximity_fits(radar->viewport,home,*pinned->position)))return;
        const auto render=[&]{return map_.render_proximity(home,position,now,selected,snapshot_.detail_map,size);};
        const auto publish=[&](std::shared_ptr<const MapFrame> map){
            if(!selected())return;
            if(map)snapshot_.detail_map=std::move(map);
            if(size&&selection_ready)selection_ready(input);
        };
        if(mini&&proximity_cache_pass&&(!previous||!previous->loaded)){
            proximity_cache_pass(true);
            auto cached=render();
            proximity_cache_pass(false);
            if(cached&&cached->loaded)publish(std::move(cached));
        }
        const auto loaded=previous?previous->loaded:0;
        if(!mini||!previous||!previous->loaded||previous->loaded<previous->expected||
           !mini_proximity_fits(previous->viewport,home,position))publish(render());
        const auto& ready=snapshot_.detail_map;
        if(ready&&ready->loaded<ready->expected)
            next_detail_map_=now+(mini&&ready->loaded>loaded?250:size==360&&ready->loading?500:2000);
        else next_detail_map_=now+(mini&&(!ready||!ready->loaded)?2000:10000);
    }
}
namespace {
std::string preview_key(unsigned kind,unsigned tab,const StatisticsRow& row,bool tails){
    if(kind!=1&&tab==0)return "airline:"+statistics_operator(row)+":"+statistics_airline_code(row)+(tails?":tail":":logo");
    if(kind!=1&&tab==1)return "type:"+row.aircraft.type_icao;
    if(kind!=1&&tab==2)return "airport:"+row.key;
    return "aircraft:"+row.key+":"+row.aircraft.type_icao+":"+statistics_operator(row.aircraft)+":"+(row.aircraft.catalog?row.aircraft.catalog->version+":"+row.aircraft.catalog->livery_filename:"");
}
bool preview_memory_available(){
#if defined(ARDUINO_ARCH_ESP32)
    return heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)>=512*1024&&heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)>=48*1024;
#else
    return true;
#endif
}
}
StatisticsAsset LiveData::load_statistics_asset(const LiveInput& input,unsigned kind,unsigned tab,const StatisticsRow& row,const std::function<bool()>& current){
    StatisticsAsset result;Aircraft a=row.aircraft;result.preview_state="image_unresolved";
    const auto describe=[&](const LiveryResult& asset){const char* states[]={"asset_exact","asset_silhouette","asset_missing","library_unavailable","asset_invalid"};result.preview_state=states[unsigned(asset.status)];result.preview_source=asset.path;};
    if(kind==1||tab==1)catalog_.enrich(a);
    if(kind==1){auto asset=library_.aircraft(a,Layout::large);result.image=decode_livery(library_files_,library_,a,Layout::large,asset,245,76,current);describe(asset);}
    else if(tab==0||tab==1){
        // Ranking names already come from compact catalog identities/day rows.
        // Loading full articles here delayed every image and is unnecessary.
        auto compact=std::make_shared<DetailCatalog>();
        if(tab==0)compact->airline_name=a.catalog&&!a.catalog->airline_name.empty()?a.catalog->airline_name:row.name;
        else compact->model=!row.name.empty()?row.name:(a.catalog?a.catalog->aircraft_name:std::string{});
        result.catalog=std::move(compact);
        if(tab==1){auto master=a.catalog?a.catalog->master_name:std::string{};if(master.empty())if(const auto* mapping=type_mapping(reference::mappings,a.type_icao))master=mapping->artwork;
            if(!master.empty()){const auto asset=library_.lookup(a.type_icao,{},Layout::large,false,master+"_unknown.png");describe(asset);if(result.preview_source.empty())result.preview_source=master+"_unknown.png";result.image=decode_png(library_files_,asset,260,76,current,true);}
            else result.preview_state="type_master_missing";
        }else if(!input.statistics_logos_enabled)result.preview_state="logo_disabled";
        else if(const auto code=statistics_airline_code(row);!statistics_operator(row).empty() && !code.empty()){
            LiveryResult asset;
            if(input.statistics_tail_logo)result.image=load_airline_tail(library_files_,code,asset,current,&library_);
            if(!result.image){asset=library_.logo(code,Layout::large);result.image=decode_png(library_files_,asset,140,76,current,true);}
            describe(asset);
        }
        else result.preview_state="airline_identity_missing";
    }else if(tab==2){
        result.preview_state="airport_not_resolved";
        auto position=row.airport_position;if(!position&&statistics_airport_position_)position=statistics_airport_position_(row.key);
        std::shared_ptr<const Airport> selected;
        if(position){auto list=airports_.nearby(*position,3,current);if(list)for(const auto& airport:*list)if(airport.icao==row.key||airport.iata==row.key||airport.ident==row.key||airport.id==row.key){selected=std::make_shared<Airport>(airport);break;}}
        if(!selected&&snapshot_.airports)for(const auto& airport:*snapshot_.airports)if(airport.icao==row.key||airport.iata==row.key||airport.id==row.key){selected=std::make_shared<Airport>(airport);break;}
        if(!selected&&!airports_.error().empty())result.preview_state=airports_.error();
        if(selected){result.preview_source=selected->logo.path;result.preview_state=selected->logo.bytes?"png_decode_failed":"airport_logo_unassigned";if(input.statistics_logos_enabled)result.image=airport_logo(library_files_,*selected,Layout::large,current,140,76);
            else result.preview_state="logo_disabled";
            auto compact=std::make_shared<Airport>();compact->id=selected->id;compact->name=selected->name;compact->icao=selected->icao;compact->iata=selected->iata;compact->position=selected->position;result.airport=std::move(compact);}
    }
    if(result.image)result.preview_state="ready";else if(result.preview_state=="asset_exact"||result.preview_state=="asset_silhouette")result.preview_state="png_decode_failed";
    return result;
}
void LiveData::refresh_statistics(const LiveInput& input,Millis now,const std::function<bool()>& current,bool background){
    if(!statistics_previews_enabled(input)){refresh_statistics_legacy(input,now,current);return;}
    if(statistics_logos_enabled_!=input.statistics_logos_enabled){
        statistics_logos_enabled_=input.statistics_logos_enabled;
        statistics_previews_.clear();
        statistics_daily_signature_=0;
        statistics_asset_key_.clear();
        next_statistics_work_=0;
    }
    if(!input.storage_ready){statistics_previews_.clear();statistics_daily_signature_=0;statistics_daily_top_={};statistics_asset_key_.clear();next_statistics_work_=0;}
    if(statistics_preview_day_!=input.local_day){statistics_previews_.clear();statistics_preview_day_=input.local_day;statistics_daily_signature_=0;statistics_daily_top_={};statistics_prefetch_cursor_=0;statistics_asset_key_.clear();next_statistics_work_=0;}
    if(input.storage_ready&&snapshot_.today_available&&(background||statistics_daily_signature_==0)){
        std::uint64_t signature=1469598103934665603ULL;
        const auto mix=[&](const std::string& text){for(unsigned char ch:text){signature^=ch;signature*=1099511628211ULL;}signature^=255;signature*=1099511628211ULL;};
        mix(input.local_day);signature^=input.statistics_tail_logo;
        for(unsigned tab=0;tab<3;++tab){const auto& ranks=tab==0?snapshot_.today.airlines:tab==1?snapshot_.today.types:snapshot_.today.destinations;
            signature^=tab;signature*=1099511628211ULL;
            for(const auto& rank:ranks){mix(rank.identity);mix(rank.code);mix(rank.name);signature^=rank.count;signature*=1099511628211ULL;}}
        if(!signature)signature=1;
        if(signature!=statistics_daily_signature_){
            std::vector<std::string> pins;pins.reserve(15);
            for(unsigned tab=0;tab<3;++tab){statistics_daily_top_[tab]=daily_top_rows(snapshot_,tab);for(const auto& row:statistics_daily_top_[tab])pins.push_back(preview_key(3,tab,row,input.statistics_tail_logo));}
            statistics_previews_.pin(std::move(pins));statistics_daily_signature_=std::move(signature);statistics_prefetch_cursor_=0;
        }
    }
    const auto& request=input.statistics_request;
    const auto publish=[&](std::vector<StatisticsAsset> assets){
        bool changed=assets.size()!=snapshot_.statistics_assets.size();
        if(!changed)for(unsigned i=0;i<assets.size();++i){const auto& a=assets[i];const auto& b=snapshot_.statistics_assets[i];if(a.key!=b.key||a.fingerprint!=b.fingerprint||a.image!=b.image||a.catalog!=b.catalog||a.airport!=b.airport){changed=true;break;}}
        if(changed){snapshot_.statistics_assets=std::move(assets);++snapshot_.statistics_assets_revision;}
        snapshot_.statistics_preview_metrics=statistics_previews_.metrics();
    };
    const auto load=[&](unsigned kind,unsigned tab,const StatisticsRow& row,bool prefetch){
        const auto start=std::chrono::steady_clock::now();auto result=load_statistics_asset(input,kind,tab,row,current);
        const auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count();
        statistics_previews_.loaded(std::uint64_t(std::max<std::int64_t>(0,us)),prefetch);
        if(current())statistics_previews_.store(preview_key(kind,tab,row,input.statistics_tail_logo),now,result,prefetch);
        next_statistics_work_=now+50;return result;
    };
    bool loaded=false,complete=true;
    std::string key=std::to_string(request.kind)+":"+std::to_string(request.tab)+(input.statistics_tail_logo?":tail":":logo");
    for(const auto& row:request.rows)key+=":"+row.key+":"+preview_key(request.kind,request.tab,row,input.statistics_tail_logo);
    if(!input.storage_ready||!request.kind){if(!snapshot_.statistics_assets.empty())publish({});statistics_asset_key_.clear();}
    else if(key!=statistics_asset_key_||now>=next_statistics_retry_){
        std::vector<StatisticsAsset> assets;assets.reserve(5);
        for(unsigned i=0;i<request.rows.size()&&i<5;++i){if(!current())return;const auto& row=request.rows[i];StatisticsAsset asset;
            const auto cache_key=preview_key(request.kind,request.tab,row,input.statistics_tail_logo);
            bool ready=statistics_previews_.get(cache_key,now,asset);
            if(!ready&&!loaded&&now>=next_statistics_work_&&preview_memory_available()){asset=load(request.kind,request.tab,row,false);loaded=true;ready=true;}
            if(!ready)complete=false;
            asset.key=row.key;asset.fingerprint=std::to_string(request.kind)+":"+std::to_string(request.tab)+":"+cache_key;assets.push_back(std::move(asset));
        }
        if(!current())return;publish(std::move(assets));
        if(complete){statistics_asset_key_=key;next_statistics_retry_=now+60000;}
    }
    // Prepare only the top five of each tab, fairly interleaved. These entries
    // stay pinned across other views and background/foreground cache pressure.
    if(background&&complete&&!loaded&&input.storage_ready&&input.clock_valid&&!input.sleeping&&snapshot_.today_available&&now>=next_statistics_work_&&preview_memory_available()){
        for(unsigned probes=0;probes<15;++probes){const auto slot=statistics_prefetch_cursor_++%15;const unsigned tab=slot%3,index=slot/3;
            if(!input.statistics_logos_enabled&&tab!=1)continue;
            const auto& rows=statistics_daily_top_[tab];if(index>=rows.size())continue;const auto& row=rows[index];
            if(statistics_previews_.contains(preview_key(3,tab,row,input.statistics_tail_logo),now))continue;
            if(!current())return;load(3,tab,row,true);break;
        }
    }
    snapshot_.statistics_preview_metrics=statistics_previews_.metrics();
}
void LiveData::refresh_statistics_legacy(const LiveInput& input,Millis,const std::function<bool()>& current){
    const auto& request=input.statistics_request;
    if(!(input.plus_dashboard||input.round_details)||!request.kind||!input.storage_ready){snapshot_.statistics_assets.clear();statistics_asset_key_.clear();return;}
    std::string key=detail_library_.version()+":"+snapshot_.today.day+":"+std::to_string(request.kind)+":"+std::to_string(request.tab)+(input.statistics_tail_logo?":tail":":logo");
    for(const auto& row:request.rows)key+=":"+row.key+":"+row.aircraft.type_icao+":"+statistics_operator(row)+":"+(row.aircraft.catalog?row.aircraft.catalog->livery_filename:"")+(row.airport_position?":"+std::to_string(row.airport_position->latitude)+":"+std::to_string(row.airport_position->longitude):"");
    if(key==statistics_asset_key_)return;
    std::vector<StatisticsAsset> assets;assets.reserve(5);
    for(unsigned i=0;i<request.rows.size()&&i<5;++i){const auto& row=request.rows[i];if(!current())return;StatisticsAsset result;result.key=row.key;Aircraft a=statistics_detail_aircraft(row);
        result.fingerprint=std::to_string(request.kind)+":"+std::to_string(request.tab)+":"+row.key+":"+a.type_icao+":"+statistics_operator(a)+":"+(a.catalog?a.catalog->livery_filename:"")+":"+detail_library_.version()+(input.statistics_tail_logo?":tail":":logo")+(row.airport_position?":"+std::to_string(row.airport_position->latitude)+":"+std::to_string(row.airport_position->longitude):"");
        bool reused=false;for(const auto& cached:snapshot_.statistics_assets)if(cached.fingerprint==result.fingerprint){assets.push_back(cached);reused=true;break;}if(reused)continue;
        const bool type=request.kind!=1&&request.tab==1,airline=request.kind!=1&&request.tab==0;
        if(type||request.kind==1)catalog_.enrich(a);
        if(request.kind==1){auto asset=library_.aircraft(a,Layout::large);result.image=decode_livery(library_files_,library_,a,Layout::large,asset,245,76,current);}
        else if(type){
            result.catalog=std::make_shared<DetailCatalog>(load_detail_catalog(detail_library_,a));
            auto master=a.catalog?a.catalog->master_name:std::string{};if(master.empty())if(const auto* mapping=type_mapping(reference::mappings,a.type_icao))master=mapping->artwork;
            if(!master.empty()){const auto asset=library_.lookup(a.type_icao,{},Layout::large,false,master+"_unknown.png");result.image=decode_png(library_files_,asset,260,76,current,true);}
        }else if(airline&&!statistics_operator(a).empty()&&(a.catalog?!a.catalog->airline_icao.empty():!a.airline_icao.empty())){
            result.catalog=std::make_shared<DetailCatalog>(load_detail_catalog(detail_library_,a));LiveryResult asset;
            if(input.statistics_tail_logo)result.image=load_airline_tail(library_files_,a.catalog?a.catalog->airline_icao:a.airline_icao,asset,current,&library_);
            if(!result.image){asset=library_.logo(a.catalog?a.catalog->airline_icao:a.airline_icao,Layout::large);result.image=decode_png(library_files_,asset,140,76,current,true);}
        }else if(request.tab==2){
            if(row.airport_position){auto list=airports_.nearby(*row.airport_position,3,current);if(list)for(const auto& airport:*list)if(airport.icao==row.key||airport.iata==row.key||airport.ident==row.key){result.airport=std::make_shared<Airport>(airport);break;}}
            if(!result.airport&&snapshot_.airports)for(const auto& airport:*snapshot_.airports)if(airport.icao==row.key||airport.iata==row.key||airport.id==row.key){result.airport=std::make_shared<Airport>(airport);break;}
            if(result.airport)result.image=airport_logo(library_files_,*result.airport,Layout::large,current);
        }
        if(!current())return;assets.push_back(std::move(result));
    }
    snapshot_.statistics_assets=std::move(assets);statistics_asset_key_=std::move(key);
}
void LiveData::refresh_highlights(const LiveInput& input,Millis now,const std::function<bool()>& current){
    if(!(input.plus_dashboard||input.round_details)||!input.storage_ready||!snapshot_.today_available){
        snapshot_.today_airline_tail.reset();snapshot_.today_type_image.reset();snapshot_.today_destination_logo.reset();highlights_key_.clear();return;
    }
    if(rank_names_version_!=detail_library_.version()){rank_labels_.clear();rank_names_version_=detail_library_.version();}
    unsigned reads=0;
    for(unsigned tab=0;tab<2;++tab){auto& ranks=tab==0?snapshot_.today.airlines:snapshot_.today.types;
        if(tab==0){
            for(auto& rank:ranks)if(rank.identity.empty()&&!rank.code.empty()){Aircraft a;a.airline_icao=rank.code;catalog_.enrich(a);if(a.catalog&&!a.catalog->airline_unverified){rank.identity=a.catalog->airline_id;rank.name=a.catalog->airline_name;}}
            // Old code-only buckets can join a stable identity only when the
            // installed catalog proved that code unambiguous. Counts retain the
            // existing global registration/ICAO24 deduplication.
            for(unsigned i=0;i<ranks.size();++i){if(ranks[i].identity.empty())continue;for(unsigned j=i+1;j<ranks.size();){if(ranks[j].identity==ranks[i].identity){ranks[i].count+=ranks[j].count;ranks.erase(ranks.begin()+j);}else ++j;}}
        }

        for(auto& rank:ranks){const auto id=tab==0?rank.identity:rank.code;if(id.empty())continue;const auto cache_key=std::to_string(tab)+":"+id;auto found=rank_labels_.find(cache_key);
            // The persisted code describes the observed flight. A known operator's
            // name, code and graphic must all come from the same catalog row.
            if(tab==0)rank.code.clear();
            if(found==rank_labels_.end()){
                if(reads>=8||rank_labels_.size()>=1024)continue;Aircraft a;if(tab==0){auto c=detail::make_psram_shared<CatalogIdentity>();c->airline_id=id;a.catalog=c;}else a.type_icao=id;
                const auto d=load_detail_catalog(detail_library_,a);if(!current())return;
                auto icao=tab==0&&d.icao.size()==3&&d.icao.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos?d.icao:std::string{};
                auto name=tab==0?d.airline_name:d.manufacturer+(d.manufacturer.empty()?"":" ")+d.model;
                found=rank_labels_.emplace(cache_key,RankLabel{std::move(name),std::move(icao)}).first;++reads;
            }
            if(!found->second.name.empty())rank.name=found->second.name;
            if(tab==0)rank.code=found->second.icao;
        }
        std::sort(ranks.begin(),ranks.end(),[](const auto& a,const auto& b){return a.count!=b.count?a.count>b.count:a.name!=b.name?a.name<b.name:a.code<b.code;});
    }
    Aircraft type_sample;std::string version;
    if(!snapshot_.today.types.empty()){auto& rank=snapshot_.today.types.front();type_sample.type_icao=rank.code;catalog_.enrich(type_sample);rank.name=type_sample.catalog?type_sample.catalog->aircraft_name:std::string{};version=type_sample.catalog?type_sample.catalog->version:std::string{};}
    const auto* top_airline=snapshot_.today.airlines.empty()?nullptr:&snapshot_.today.airlines.front();
    const auto airline=input.statistics_logos_enabled&&top_airline&&!top_airline->identity.empty()?top_airline->code:std::string{};
    const auto destination=!input.plus_dashboard||snapshot_.today.destinations.empty()?std::string{}:snapshot_.today.destinations.front().code;
    const auto key=snapshot_.today.day+":"+(top_airline?top_airline->identity:"")+":"+airline+":"+type_sample.type_icao+":neutral:"+version+(input.statistics_tail_logo?":tail":":standard")+":"+destination;
    if(key==highlights_key_&&now<next_highlights_)return;
    LiveryResult tail_asset;std::shared_ptr<const Image> tail;
    if(!airline.empty()){
        if(input.statistics_tail_logo)tail=load_airline_tail(library_files_,airline,tail_asset,current,&library_);
        if(!tail){tail_asset=library_.logo(airline,Layout::large);tail=decode_png(library_files_,tail_asset,150,112,current,true);}
    }
    if(!current())return;
    auto image=snapshot_.today_type_image;
    if(key!=highlights_key_||!image){
        LiveryResult asset;
        const auto master=type_sample.catalog?type_sample.catalog->master_name:std::string{};
        if(!master.empty())asset=library_.lookup(type_sample.type_icao,{},Layout::large,false,master+"_unknown.png");
        image=type_sample.type_icao.empty()?nullptr:decode_png(library_files_,asset,500,150,current,true);
    }
    if(!current())return;
    auto destination_logo=snapshot_.today_destination_logo;
    if(input.plus_dashboard&&key!=highlights_key_){
        destination_logo.reset();std::optional<Airport> selected;
        if(!destination.empty()&&snapshot_.airports)for(const auto& a:*snapshot_.airports)if(a.icao==destination||a.iata==destination||a.id==destination){selected=a;break;}
        if(!selected&&!snapshot_.today.destinations.empty()&&snapshot_.today.destinations.front().position){auto list=airports_.nearby(*snapshot_.today.destinations.front().position,3,current);if(list)for(const auto& a:*list)if(a.icao==destination||a.iata==destination||a.id==destination){selected=a;break;}}
        if(selected)destination_logo=airport_logo(library_files_,*selected,Layout::large,current,140,76);
    }
    if(!current())return;
    snapshot_.today_airline_tail=std::move(tail);snapshot_.today_type_image=std::move(image);snapshot_.today_destination_logo=std::move(destination_logo);highlights_key_=key;next_highlights_=now+60000;
}

} // namespace planeslate
