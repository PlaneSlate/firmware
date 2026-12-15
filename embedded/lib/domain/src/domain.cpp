#include "planeslate/domain.hpp"
#include "planeslate/regional_liveries.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string_view>

namespace planeslate {
std::optional<LiveryBrand> regional_livery_brand(const Aircraft& aircraft) {
    std::string registration;
    for(char c:aircraft.registration){
        if(c==' '||c=='\t'||c=='\r'||c=='\n')continue;
        registration+=c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;
    }
    std::optional<LiveryBrand> sole_partner;
    for(const auto& entry:reference::regional_liveries){
        if(aircraft.airline_icao!=entry.operating&&std::string(entry.operating)!="*")continue;
        if(!entry.registration[0])sole_partner=LiveryBrand{entry.icao,entry.name};
        else if(registration==entry.registration)return LiveryBrand{entry.icao,entry.name};
    }
    return sole_partner;
}
std::string livery_airline(const Aircraft& aircraft){
    if(aircraft.ogn_only())return {};
    if(aircraft.catalog&&!aircraft.catalog->airline_id.empty())return aircraft.catalog->airline_icao;
    auto brand=regional_livery_brand(aircraft);
    return brand?std::string(brand->icao):aircraft.airline_icao;
}
// Port of Raspberry renderer tracking phase thresholds; not landing confirmation.
FlightPhase flight_phase(const Aircraft& a){
    bool altitude=a.altitude_ft&&std::isfinite(*a.altitude_ft),speed=a.speed_kt&&std::isfinite(*a.speed_kt);
    if(a.on_ground.value_or(false)||(altitude&&speed&&*a.altitude_ft<100&&*a.speed_kt<60))return FlightPhase::ground;
    if(!altitude&&!speed)return FlightPhase::unknown;
    if(a.vertical_rate_fpm&&std::isfinite(*a.vertical_rate_fpm)){
        if(*a.vertical_rate_fpm>500)return FlightPhase::climb;
        if(*a.vertical_rate_fpm< -500)return FlightPhase::descent;
    }
    return FlightPhase::cruise;
}
const char* flight_phase_label(FlightPhase phase){
    switch(phase){case FlightPhase::ground:return "On ground";case FlightPhase::climb:return "Start / Climb";
    case FlightPhase::cruise:return "Cruising";case FlightPhase::descent:return "Descent / Landing";default:return "--";}
}

std::optional<double> route_progress(const Route& route, std::optional<Position> position) {
    auto metrics=position?route_metrics(route,*position):std::nullopt;
    return metrics?std::optional<double>(metrics->progress):std::nullopt;
}

namespace {
constexpr double pi = 3.14159265358979323846;
double radians(double value) { return value * pi / 180.; }
bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) { return c >= 'A' && c <= 'Z'; }
bool extended_operating_callsign(const std::string& value) {
    return value.size() >= 6 && value.size() <= 8 && letter(value[0]) &&
        letter(value[1]) && letter(value[2]) && digit(value[3]) &&
        std::any_of(value.begin() + 4, value.end() - 1, letter);
}
std::string upper(std::string value) {
    for (auto& c : value) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    return value;
}
std::string lower(std::string value) {
    for (auto& c : value) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return value;
}
Millis elapsed(Millis now, Millis before) { return now >= before ? now - before : 0; }
void unique_push(std::vector<std::string>& values, const std::string& value) {
    if (std::find(values.begin(), values.end(), value) == values.end()) values.push_back(value);
}
} // namespace

const AirlineMapping* airline_mapping(const MappingView& mappings, const std::string& code) {
    const auto key = upper(code);
    for (std::size_t i = 0; i < mappings.airline_count; ++i)
        if (key == mappings.airlines[i].icao) return &mappings.airlines[i];
    return nullptr;
}
const TypeMapping* type_mapping(const MappingView& mappings, const std::string& code) {
    const auto key = upper(code);
    for (std::size_t i = 0; i < mappings.type_count; ++i)
        if (key == mappings.types[i].icao) return &mappings.types[i];
    return nullptr;
}

std::string normalize_flight_number(const std::string& input) {
    if (input.size() > 64) return {};
    std::string value;
    for (char c : upper(input)) {
        if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (!letter(c) && !digit(c)) return {};
        value += c;
    }
    // An operating callsign can have several letters in its flight identifier.
    if (extended_operating_callsign(value)) return value;
    // Published flight numbers may use a two-character airline code.
    for (std::size_t prefix : {std::size_t(3), std::size_t(2)}) {
        if (value.size() <= prefix) continue;
        auto end = value.size();
        if (letter(value.back())) --end;
        if (end <= prefix || end - prefix > 4) continue;
        if (std::all_of(value.begin() + prefix, value.begin() + end, digit)) return value;
    }
    return {};
}

std::vector<std::string> callsign_candidates(const std::string& input, const MappingView& mappings) {
    const auto normalized = normalize_flight_number(input);
    if (normalized.empty()) return {};
    if (extended_operating_callsign(normalized)) return {normalized};
    const std::size_t prefix_length = normalized.size() >= 4 && digit(normalized[3]) &&
        airline_mapping(mappings, normalized.substr(0, 3)) ? 3 : 2;
    const auto prefix = normalized.substr(0, prefix_length);
    const auto number = normalized.substr(prefix_length);
    auto stripped = number;
    const auto digit_count = number.size() - (!number.empty() && letter(number.back()) ? 1 : 0);
    if (digit_count >= 1 && digit_count <= 4 && std::all_of(number.begin(), number.begin() + digit_count, digit))
        while (stripped.size() > 1 && stripped[0] == '0' && digit(stripped[1])) stripped.erase(0, 1);
    std::vector<std::string> candidates{normalized};
    // Preserve Python mapping iteration/prepend order, including shared IATA codes.
    for (std::size_t i = 0; i < mappings.airline_count; ++i) {
        const auto& airline = mappings.airlines[i];
        if (prefix != airline.iata || prefix.empty()) continue;
        candidates.insert(candidates.begin(), std::string(airline.icao) + number);
        if (stripped != number) candidates.insert(candidates.begin(), std::string(airline.icao) + stripped);
    }
    if (stripped != number) candidates.push_back(prefix + stripped);
    std::vector<std::string> result;
    for (const auto& candidate : candidates) unique_push(result, candidate);
    return result;
}

bool valid_position(Position p) {
    return std::isfinite(p.latitude) && std::isfinite(p.longitude) &&
        std::abs(p.latitude) <= 90 && std::abs(p.longitude) <= 180;
}
double distance_km(Position a, Position b) {
    if (!valid_position(a) || !valid_position(b)) return NAN;
    const double dlat = radians(b.latitude - a.latitude), dlon = radians(b.longitude - a.longitude);
    const double term = std::pow(std::sin(dlat / 2), 2) + std::cos(radians(a.latitude)) *
        std::cos(radians(b.latitude)) * std::pow(std::sin(dlon / 2), 2);
    return 2 * 6371.0088 * std::asin(std::sqrt(std::clamp(term, 0., 1.)));
}
unsigned bearing_degrees(Position a, Position b) {
    const double delta = radians(b.longitude - a.longitude);
    const double y = std::sin(delta) * std::cos(radians(b.latitude));
    const double x = std::cos(radians(a.latitude)) * std::sin(radians(b.latitude)) -
        std::sin(radians(a.latitude)) * std::cos(radians(b.latitude)) * std::cos(delta);
    return static_cast<unsigned>(std::nearbyint(std::fmod(std::atan2(y, x) * 180 / pi + 360, 360)));
}
bool valid_icao24(const std::string& value) {
    if (value.size() != 6) return false;
    return std::all_of(value.begin(), value.end(), [](char c) {
        return digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    });
}
bool valid_aircraft_key(const std::string& id){return aircraft_trail_key(id)!=0;}
std::uint32_t aircraft_trail_key(const std::string& id){
    if(valid_icao24(id)){
        std::uint32_t value=0;
        for(char c:id){if(c>='A'&&c<='F')c+=32;value=value*16+(c<='9'?c-'0':c-'a'+10);}
        return value+1;
    }
    constexpr const char* prefixes[]={"ogn-flarm:","ogn-icao:","ogn-tracker:","ogn-anon:","flarm-random:","receiver-nonicao:"};
    for(unsigned i=0;i<sizeof(prefixes)/sizeof(*prefixes);++i){
        const std::string_view prefix=prefixes[i];
        if(id.compare(0,prefix.size(),prefix)!=0)continue;
        auto suffix=id.substr(prefix.size());
        if(i==3){
            if(suffix.size()!=8||suffix.substr(0,2)!="00")return 0;
            suffix.erase(0,2);
        }
        if(!valid_icao24(suffix))return 0;
        return ((i+2)<<24)+aircraft_trail_key(suffix);
    }
    return 0;
}
std::optional<Radius> radius_from_km(unsigned value) {
    if (value == 25 || std::find(map_radius_steps.begin(),map_radius_steps.end(),value)!=map_radius_steps.end()) return static_cast<Radius>(value);
    return std::nullopt;
}
std::vector<PositionedAircraft> local_population(const std::vector<Aircraft>& input, Position center, Radius radius, bool show_ground) {
    std::map<std::string, Aircraft> identities;
    for (const auto& aircraft : input) {
        if (!valid_icao24(aircraft.icao24)&&
            !(aircraft.position_source==AircraftSource::own_receiver&&aircraft.icao24.rfind("receiver-nonicao:",0)==0&&valid_aircraft_key(aircraft.icao24))) continue;
        auto copy = aircraft;
        copy.icao24 = lower(copy.icao24);
        identities[copy.icao24] = copy;
    }
    std::vector<PositionedAircraft> result;
    for (const auto& entry : identities) {
        const auto& aircraft = entry.second;
        if (aircraft.vehicle || (!show_ground && aircraft.on_ground.value_or(false)) || !aircraft.position) continue;
        const double distance = distance_km(center, *aircraft.position);
        if (std::isfinite(distance) && distance <= static_cast<unsigned>(radius))
            result.push_back({aircraft, distance, bearing_degrees(center, *aircraft.position)});
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        return a.distance == b.distance ? a.aircraft.icao24 < b.aircraft.icao24 : a.distance < b.distance;
    });
    return result;
}

const char* Navigation::screen() const {
    if(mode==Mode::airport&&page<3)return page==2?"Airport Movements":"Airport Map";
    if(page==today_over_page)return "Today over";
    if(page==4)return "Weather";
    if(page==5)return "Sky View";if(page==6)return "Aircraft Nearby";if(page==7)return "Traffic Timeline";
    if(page==3)return "Clock";
    static constexpr const char* local[] = {"Aircraft", "Radar", "Statistics"};
    static constexpr const char* tracking[] = {"Flight", "Track", "Flight Info"};
    return (mode == Mode::local ? local : tracking)[page % 3];
}
void Navigation::pause(Millis now) { if(!clock_hold_&&!night_blocks())paused_until_ = now + 30000; }
bool Navigation::set_duration(unsigned index, unsigned seconds) {
    if (index >= 3 || seconds < 1 || seconds > 120) return false;
    durations_[index] = Millis(seconds) * 1000;
    return true;
}
void Navigation::change_mode(Mode next, Millis now) {
    radar_filter_open=false;
    if(clock_hold_){finish_clock(now);if(clock_permanent_){clock_started_=now;clock_hold_=true;}}
    mode = next; page = next==Mode::airport?airport_rotation_pages.front():0; menu_open = false; changed_at_ = now;
    clock_return_page_=0;clock_return_remaining_=durations_[0];
}
void Navigation::configure_airport(const std::array<bool,4>& enabled,const std::array<unsigned,4>& seconds,Millis now){
    airport_enabled_=enabled;airport_seconds_=seconds;
    if(mode!=Mode::airport)return;
    const auto current=std::find(airport_rotation_pages.begin(),airport_rotation_pages.end(),page);
    if(current==airport_rotation_pages.end()||!enabled[current-airport_rotation_pages.begin()]){
        const auto first=std::find(enabled.begin(),enabled.end(),true);
        if(first!=enabled.end()){page=airport_rotation_pages[first-enabled.begin()];changed_at_=now;}
    }
}
void Navigation::step_airport(bool forward,Millis now){
    const auto current=std::find(airport_rotation_pages.begin(),airport_rotation_pages.end(),page);
    const auto index=unsigned(current-airport_rotation_pages.begin())%airport_rotation_pages.size();
    for(unsigned offset=1;offset<=airport_rotation_pages.size();++offset){
        const auto next=(index+(forward?offset:airport_rotation_pages.size()-offset))%airport_rotation_pages.size();
        if(airport_enabled_[next]){page=airport_rotation_pages[next];changed_at_=now;return;}
    }
}
void Navigation::reconcile_selection(const std::vector<PositionedAircraft>& population) {
    if (population.empty()) { selected_icao24.clear(); return; }
    if (std::none_of(population.begin(), population.end(), [&](const auto& a) { return a.aircraft.icao24 == selected_icao24; }))
        selected_icao24 = population.front().aircraft.icao24;
}
bool Navigation::screen_enabled(unsigned index)const {
    if(index<3)return enabled_[index];
    if(index==3)return clock_enabled_;
    const auto extra=index-4;
    return extra<extra_enabled_.size()&&extra_enabled_[extra]&&extra_rotate_[extra];
}
void Navigation::step_screen(bool forward,Millis now){
    const auto count=4+extra_enabled_.size();
    for(unsigned offset=1;offset<=count;++offset){
        const auto next=(page+(forward?offset:count-offset))%count;
        if(!screen_enabled(next))continue;
        if(next==3&&page!=3)remember_clock_return(now);
        page=next;changed_at_=now;
        return;
    }
}
void Navigation::interact(Gesture gesture, Millis now, const std::vector<PositionedAircraft>& population) {
    pause(now);
    if (sleeping) { sleeping = false;if(!clock_hold_)changed_at_ = now;return; }
    if (menu_open) return;
    if (gesture == Gesture::long_press) { menu_open = true; return; }
    if (gesture == Gesture::left || gesture == Gesture::right) {
        if(mode==Mode::airport){step_airport(gesture==Gesture::left,now);return;}
        step_screen(gesture==Gesture::left,now);
    } else if (gesture == Gesture::tap && mode == Mode::local && page == 2) {
        statistics = statistics == StatsPage::now ? StatsPage::today : StatsPage::now;
    } else if (mode == Mode::local && (gesture == Gesture::up || gesture == Gesture::down) && !population.empty()) {
        reconcile_selection(population);
        const auto found = std::find_if(population.begin(), population.end(), [&](const auto& a) { return a.aircraft.icao24 == selected_icao24; });
        const std::size_t index = static_cast<std::size_t>(found - population.begin());
        const auto offset = gesture == Gesture::up ? 1 : population.size() - 1;
        selected_icao24 = population[(index + offset) % population.size()].aircraft.icao24;
        manual_until_=now+30000;
    }
}
void Navigation::select_marker(const std::string& id, Millis now, const std::vector<PositionedAircraft>& population) {
    pause(now);
    if (mode != Mode::local || menu_open || sleeping) return;
    for (const auto& value : population) if (value.aircraft.icao24 == id) {
        manual_until_=now+30000;selected_icao24 = id; page = 0; changed_at_ = now; return;
    }
}
void Navigation::touch_activity(Millis now) { if(clock_hold_||night_blocks())return;pause(now);if(!selected_icao24.empty())manual_until_=now+30000; }
void Navigation::close_menu(Millis now) { menu_open = false;if(!clock_hold_)changed_at_ = now;pause(now); }
void Navigation::sleep(Millis now) { sleeping = true;if(!clock_hold_)changed_at_ = now; }
void Navigation::tick(Millis now) {
    if(night_blocks())return;
    if(clock_hold_){if(clock_permanent_||now<clock_until_)return;finish_clock(now);}
    if (!auto_rotate || sleeping || menu_open || now < paused_until_) return;
    if(mode==Mode::airport){
        const auto current=std::find(airport_rotation_pages.begin(),airport_rotation_pages.end(),page);
        if(current!=airport_rotation_pages.end()&&elapsed(now,changed_at_)>=Millis(airport_seconds_[current-airport_rotation_pages.begin()])*1000)
            step_airport(true,now);
        return;
    }
    if(elapsed(now,changed_at_)>=page_duration(page))step_screen(true,now);
}

void Navigation::finish_clock(Millis now){
    if(!clock_hold_)return;
    if(night_blocks())now=std::min(now,night_started_);
    const auto duration=now>=clock_started_?now-clock_started_:0;
    changed_at_+=duration;
    if(paused_until_>clock_started_)paused_until_+=duration;
    if(manual_until_>clock_started_)manual_until_+=duration;
    clock_hold_=false;clock_until_=0;
}
void Navigation::configure_clock(bool enabled,unsigned seconds,bool permanent,Millis now){
    clock_enabled_=enabled;if(seconds>=1&&seconds<=120)clock_duration_=Millis(seconds)*1000;
    if(!enabled&&page==3)dismiss_clock(now);
    if(permanent!=clock_permanent_){
        clock_permanent_=permanent;
        if(permanent){if(!clock_hold_){clock_started_=now;clock_hold_=true;}clock_until_=0;}
        else finish_clock(now);
    }
}
void Navigation::show_clock(Millis now){
    if(clock_permanent_||page==3)return;
    if(!clock_hold_){clock_started_=now;clock_hold_=true;}
    clock_until_=now+10000;
}
void Navigation::remember_clock_return(Millis now){
    clock_return_page_=page;
    const auto used=elapsed(now,changed_at_);
    const auto duration=page_duration(page);clock_return_remaining_=used<duration?duration-used:duration;
}
bool Navigation::dismiss_clock(Millis now){
    if(!clock_permanent_&&!clock_hold_&&page!=3)return false;
    clock_permanent_=false;finish_clock(now);
    if(page==3){
        page=clock_return_page_;
        const auto duration=page_duration(page);const auto remaining=std::min(clock_return_remaining_,duration);
        const auto used=duration-remaining;
        changed_at_=now>=used?now-used:0;
    }
    return true;
}

bool Tracking::start(const std::string& input, const MappingView& mappings) {
    const auto requested = normalize_flight_number(input);
    if (requested.empty()) return false;
    record_ = {};
    record_.requested = requested;
    record_.callsigns = callsign_candidates(requested, mappings);
    record_.state = TrackingState::searching;
    return true;
}
bool Tracking::start_aircraft(Aircraft aircraft,Millis now){
    if(!valid_icao24(aircraft.icao24)||aircraft.vehicle)return false;
    stop();aircraft.icao24=lower(aircraft.icao24);
    record_.requested=aircraft.callsign.empty()?(aircraft.registration.empty()?aircraft.icao24:aircraft.registration):aircraft.callsign;
    observe(std::move(aircraft),now);return true;
}
void Tracking::stop() { record_ = {}; }
void Tracking::missing() {
    if (record_.state == TrackingState::idle || record_.state == TrackingState::landed) return;
    record_.candidates.clear();
    record_.state = record_.icao24.empty() ? TrackingState::searching : TrackingState::stale;
}
void Tracking::accept(const std::vector<Aircraft>& observations, Millis now, bool complete) {
    tick(now);
    if (record_.state == TrackingState::idle || record_.state == TrackingState::landed) return;
    std::map<std::string, Aircraft> matches;
    for (auto aircraft : observations) {
        if (!valid_icao24(aircraft.icao24)) continue;
        aircraft.icao24 = lower(aircraft.icao24);
        if (record_.icao24.empty() || record_.icao24 == aircraft.icao24) matches[aircraft.icao24] = aircraft;
    }
    if (matches.empty()) { missing(); return; }
    if (matches.size() > max_aircraft) { missing(); return; }
    if (record_.icao24.empty() && (matches.size() > 1 || !complete)) {
        record_.candidates.clear();
        for (const auto& match : matches) record_.candidates.push_back(match.second);
        record_.state = TrackingState::searching;
        return;
    }
    observe(matches.begin()->second, now);
}
bool Tracking::choose(const std::string& id, Millis now) {
    for (const auto& candidate : record_.candidates) if (candidate.icao24 == lower(id)) {
        const auto copy = candidate;
        observe(copy, now);
        return true;
    }
    return false;
}
void Tracking::observe(Aircraft aircraft, Millis now) {
    if (record_.last) {
        if (aircraft.registration.empty()) aircraft.registration = record_.last->registration;
        if (aircraft.type_icao.empty()) aircraft.type_icao = record_.last->type_icao;
        if (aircraft.airline_icao.empty()) aircraft.airline_icao = record_.last->airline_icao;
        if (aircraft.airline_icao_hint.empty()) aircraft.airline_icao_hint=record_.last->airline_icao_hint;
        if (aircraft.airline_iata.empty()) aircraft.airline_iata=record_.last->airline_iata;
        if (aircraft.registration_country.empty()) aircraft.registration_country=record_.last->registration_country;
        if (aircraft.origin.empty()) aircraft.origin = record_.last->origin;
        if (aircraft.destination.empty()) aircraft.destination = record_.last->destination;
    }
    record_.icao24 = aircraft.icao24;
    record_.last = aircraft;
    record_.last_contact = now;
    record_.candidates.clear();
    record_.state = TrackingState::tracking;
    const bool speed_known = aircraft.speed_kt && std::isfinite(*aircraft.speed_kt);
    const bool altitude_known = aircraft.altitude_ft && std::isfinite(*aircraft.altitude_ft);
    const bool landing = aircraft.on_ground.value_or(false) ||
        (speed_known && altitude_known && *aircraft.speed_kt <= 35 && *aircraft.altitude_ft <= 500);
    if (!landing) {
        if (record_.landing_candidate_since && !speed_known && !altitude_known) return;
        record_.landing_candidate_since.reset(); record_.landing_points = 0; return;
    }
    if (!record_.landing_candidate_since) record_.landing_candidate_since = now;
    ++record_.landing_points;
    if (record_.landing_points >= 3 && elapsed(now, *record_.landing_candidate_since) >= 120000) {
        record_.state = TrackingState::landed; record_.landed_at = now;
    }
}
void Tracking::retain_livery(const std::string& asset, bool exact) {
    if (record_.icao24.empty() || asset.empty() || record_.state == TrackingState::landed) return;
    if (exact || record_.livery.empty()) record_.livery = asset;
}
void Tracking::tick(Millis now) {
    if (record_.state == TrackingState::landed && record_.landed_at && elapsed(now, *record_.landed_at) >= landed_hold_ms) stop();
}
Millis Tracking::age(Millis now) const { return record_.last_contact ? elapsed(now, *record_.last_contact) : 0; }

bool refresh_tracking(Tracking& tracking, TrackingProvider& provider, RouteLookup& routes, Millis now) {
    tracking.tick(now);
    const auto state = tracking.record();
    if (state.state == TrackingState::idle || state.state == TrackingState::landed) return true;
    if (!state.icao24.empty()) {
        auto result = provider.by_hex(state.icao24);
        if (!result.ok || result.aircraft.size() > max_aircraft) { tracking.missing(); return false; }
        tracking.accept(result.aircraft, now); return true;
    }
    std::map<std::string, Aircraft> matches;
    auto append = [&](const FetchResult& result) {
        if (!result.ok || result.aircraft.size() > max_aircraft) return false;
        for (const auto& aircraft : result.aircraft)
            if (valid_icao24(aircraft.icao24)) matches[lower(aircraft.icao24)] = aircraft;
        return matches.size() <= max_aircraft;
    };
    for (const auto& callsign : state.callsigns) {
        if (!append(provider.by_callsign(callsign))) { tracking.missing(); return false; }
    }
    if (matches.empty()) {
        const auto route = routes.lookup(state.requested);
        if (route && !route->origin.empty() && !route->destination.empty() && valid_position(route->origin_position) && valid_position(route->destination_position)) {
            std::string operator_icao;
            for (const auto& candidate : state.callsigns) {
                if (candidate.size() > 3 && std::all_of(candidate.begin(), candidate.begin() + 3, letter)) {
                    operator_icao = candidate.substr(0, 3); break;
                }
            }
            for (const auto position : {route->origin_position, route->destination_position}) {
                const auto result = provider.by_point(position, 250);
                if (!result.ok || result.aircraft.size() > max_aircraft) { tracking.missing(); return false; }
                for (const auto& aircraft : result.aircraft) {
                    const auto callsign = upper(aircraft.callsign);
                    if (!valid_icao24(aircraft.icao24) || (!operator_icao.empty() && callsign.substr(0, 3) != operator_icao)) continue;
                    const auto candidate = routes.lookup(callsign);
                    // RouteLookup canonicalizes IATA/ICAO airport aliases before returning.
                    if (candidate && candidate->origin == route->origin && candidate->destination == route->destination) {
                        auto enriched = aircraft;
                        enriched.origin = candidate->origin; enriched.destination = candidate->destination;
                        matches[lower(aircraft.icao24)] = std::move(enriched);
                    }
                    if (matches.size() > max_aircraft) { tracking.missing(); return false; }
                }
            }
        }
    }
    std::vector<Aircraft> result;
    for (const auto& entry : matches) result.push_back(entry.second);
    // Verified operational-call-sign matches remain visible while other routes
    // are pending. Do not infer a unique match from an incomplete search.
    tracking.accept(result, now, !routes.incomplete());
    return true;
}
Freshness freshness(std::optional<Millis> last, Millis now, Millis interval) {
    if (!last) return Freshness::stale;
    const auto age = elapsed(now, *last);
    const auto period = std::max<Millis>(1000, interval);
    if (static_cast<double>(age) > 2. * period) return Freshness::stale;
    if (static_cast<double>(age) > 1.25 * period) return Freshness::delayed;
    return Freshness::live;
}
NowStatistics now_statistics(const std::vector<PositionedAircraft>& population) {
    NowStatistics result;
    std::set<std::string> seen;
    std::set<std::string> airlines;
    std::map<std::string, unsigned> types;
    for (const auto& entry : population) {
        auto id=entry.aircraft.icao24;for(char& c:id)if(c>='A'&&c<='F')c+=32;
        if(entry.aircraft.vehicle||(valid_aircraft_key(id)&&!seen.insert(id).second))continue;
        ++result.aircraft_count;
        if (!result.nearest_km || entry.distance < *result.nearest_km) result.nearest_km = entry.distance;
        const auto& a=entry.aircraft;
        if(a.altitude_ft&&std::isfinite(*a.altitude_ft)&&(!result.highest_ft||*a.altitude_ft>*result.highest_ft))result.highest_ft=a.altitude_ft;
        if(a.speed_kt&&std::isfinite(*a.speed_kt)&&*a.speed_kt>=0&&(!result.fastest_kt||*a.speed_kt>*result.fastest_kt))result.fastest_kt=a.speed_kt;
        if (!entry.aircraft.airline_icao.empty()) airlines.insert(entry.aircraft.airline_icao);
        const auto& type=a.type_icao.empty()&&a.ogn_only()?a.ogn_model:a.type_icao;
        if(!type.empty())++types[type];
    }
    result.airlines = airlines.size();result.types=types.size();
    unsigned count = 0;
    for (const auto& entry : types) if (entry.second > count) { result.common_type = entry.first; count = entry.second; }
    return result;
}
} // namespace planeslate
