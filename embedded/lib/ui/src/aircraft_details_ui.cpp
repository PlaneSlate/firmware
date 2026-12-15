#include "planeslate/plus_ui.hpp"
#include <qrcodegen.h>
#include <algorithm>
namespace planeslate::ui {
void PlusDetailState::open(DetailKind target,const Aircraft& a,const LiveSnapshot& live,const Settings&,unsigned start_tab){
    *this={};kind=target;aircraft=a;tab=start_tab;
    if(target==DetailKind::alliance){if(!open_alliance(live,DetailKind::none))*this={};return;}
    if(live.selected_icao24==a.icao24){contact=live.selected_contact;image=live.image;logo=live.airline_logo;}
    if(live.tracking.record.last&&live.tracking.record.last->icao24==a.icao24){contact=live.tracking.record.last_contact;image=live.tracking.image;logo=live.tracking.airline_logo;}
    if(target==DetailKind::airline&&(!a.catalog||a.catalog->airline_unverified))logo.reset();
    refresh(live);
}
void PlusDetailState::refresh(const LiveSnapshot& live){
    if(!active())return;
    if(aircraft.ogn_only()){
        auto current=std::find_if(live.traffic.population.begin(),live.traffic.population.end(),[&](const auto& p){
            return p.aircraft.icao24==aircraft.icao24;
        });
        if(current==live.traffic.population.end()){*this={};return;}
        aircraft=current->aircraft;contact=aircraft.observed_at;
    }
    if(live.selected_icao24==aircraft.icao24&&live.selected_aircraft&&live.selected_aircraft->aircraft.icao24==aircraft.icao24){
        aircraft=live.selected_aircraft->aircraft;contact=live.selected_contact;
        if(live.image)image=live.image;provider=live.provider_name;
        if(live.detail_catalog&&live.detail_catalog->key==aircraft.type_icao+":"+(aircraft.catalog?aircraft.catalog->airline_id:""))catalog=live.detail_catalog;
        if(aircraft.catalog&&catalog&&catalog->airline_id==aircraft.catalog->airline_id)airline_day=live.airline_day;
        if(live.detail_image_id==aircraft.icao24){if(live.detail_livery)image=live.detail_livery;if(live.detail_neutral)neutral=live.detail_neutral;if(live.detail_logo)logo=live.detail_logo;}
        if(live.detail_map&&live.detail_image_id==aircraft.icao24)map=live.detail_map;
    }
    if(live.detail_catalog&&live.detail_catalog->key==aircraft.type_icao+":"+(aircraft.catalog?aircraft.catalog->airline_id:"")){
        catalog=live.detail_catalog;if(live.detail_image_id==aircraft.icao24){neutral=live.detail_neutral;logo=live.detail_logo;airline_day=live.airline_day;if(live.detail_livery)image=live.detail_livery;provider=live.provider_name;}
    }
    if(live.tracking.record.last&&live.tracking.record.last->icao24==aircraft.icao24&&live.tracking.record.last_contact&&(!contact||*live.tracking.record.last_contact>=*contact)){aircraft=*live.tracking.record.last;contact=live.tracking.record.last_contact;image=live.tracking.image;logo=live.tracking.airline_logo;}
    if(aircraft.ogn_only()||aircraft.ogn_position_utc||aircraft.flarm_radio_source)provider=aircraft_source_label(aircraft);
    if(kind==DetailKind::airline&&(!aircraft.catalog||aircraft.catalog->airline_unverified))logo.reset();
}
bool PlusDetailState::back(){
    if(kind==DetailKind::alliance){
        if(!alliance_url.empty()){alliance_url.clear();return false;}
        if(alliance_return!=DetailKind::none){kind=alliance_return;alliance.reset();return false;}
    }
    if(kind==DetailKind::qr||kind==DetailKind::sources||kind==DetailKind::description){kind=parent;parent=DetailKind::none;offset=0;return false;}
    if(kind==DetailKind::squawks){kind=DetailKind::identification;offset=0;return false;}
    if(alliance_parent){auto saved=alliance_parent;*this=std::move(*saved);return false;}
    *this={};return true;
}
const AirlineAlliance* displayed_alliance(const LiveSnapshot& live,const Aircraft& aircraft){
    const auto& identity=aircraft.catalog;
    return identity&&!identity->airline_unverified&&!identity->airline_id.empty()&&
        identity->role!=ServiceRole::unknown&&identity->role==live.alliance_role&&
        identity->airline_id==live.alliance_airline?live.alliance.get():nullptr;
}
bool PlusDetailState::open_alliance(const LiveSnapshot& live,DetailKind previous){
    if(alliance_parent){
        auto saved=alliance_parent;*this=std::move(*saved);return true;
    }
    if(!displayed_alliance(live,aircraft))return false;
    kind=DetailKind::alliance;alliance=live.alliance;alliance_return=previous;
    alliance_offset=alliance_text_offset=0;alliance_members=false;alliance_url.clear();
    return true;
}
DetailKind plus_detail_hit(const View& v,int x,int y,unsigned& tab){
    tab=0;
    if(plus_overview_alliance_badge.contains(x,y)&&!v.setup&&!v.flight_entry&&!v.navigation.menu_open&&
       v.navigation.mode==Mode::local&&v.navigation.page==0){
        const auto* aircraft=plus_visible_aircraft(v);
        if(aircraft&&displayed_alliance(v.live,*aircraft))return DetailKind::alliance;
    }
    if(plus_airline_hit(v,x,y))return DetailKind::airline;
    if(v.setup||v.flight_entry||v.navigation.menu_open||v.navigation.page!=0||v.navigation.mode!=Mode::local||!v.live.selected_aircraft||v.live.selected_aircraft->aircraft.icao24!=v.live.selected_icao24)return DetailKind::none;
    // Plus no longer has a registration/livery detail destination.
    if(x>=24&&x<1256&&y>=82&&y<362)return DetailKind::none;
    if(x>=24&&x<1256&&y>=378&&y<472){const int col=(x-24)/311;if((x-24)%311>=299)return DetailKind::none;return col==0?DetailKind::none:col==1?DetailKind::type:col==3?DetailKind::proximity:DetailKind::none;}
    if(x>=24&&x<1256&&y>=594&&y<666)return x<520?DetailKind::identification:DetailKind::proximity;
    if(y>=488&&y<576&&x>=24&&x<1256){const unsigned column=(x-24)/311;if((x-24)%311>=299)return DetailKind::none;if(column==2)return DetailKind::proximity;tab=column==3?2:column;return DetailKind::history;}
    return DetailKind::none;
}
namespace {
std::string watch_key(const Aircraft& a,bool airline){
    if(airline)return a.catalog&&!a.catalog->airline_unverified?a.catalog->airline_id:std::string{};
    std::string key;for(char c:a.registration){if(c=='-'||c==' '||c=='\t')continue;key+=c>='a'&&c<='z'?c-32:c;}
    return key;
}
}
bool detail_watchlisted(const Settings& settings,const Aircraft& a,bool airline){
    const auto key=watch_key(a,airline);if(key.empty())return false;
    for(const auto& entry:settings.interest.watchlist)if(entry.kind==(airline?"airline":"registration")&&entry.key==key)return true;return false;
}
bool detail_add_watchlist(Settings& settings,const Aircraft& a,bool airline){
    if(detail_watchlisted(settings,a,airline))return true;const auto key=watch_key(a,airline);if(key.empty()||settings.interest.watchlist.size()>=64)return false;
    auto changed=settings;const auto label=airline?a.catalog->airline_name:a.registration;changed.interest.watchlist.push_back({airline?"airline":"registration",key,label.size()<=120?label:key});
    if(!valid_look_preferences(changed.interest))return false;settings=std::move(changed);return true;
}
bool detail_toggle_watchlist(Settings& settings,const Aircraft& a,bool airline){
    const auto key=watch_key(a,airline);if(key.empty())return false;
    auto& entries=settings.interest.watchlist;
    const auto at=std::find_if(entries.begin(),entries.end(),[&](const auto& e){return e.kind==(airline?"airline":"registration")&&e.key==key;});
    if(at!=entries.end()){entries.erase(at);return true;}return detail_add_watchlist(settings,a,airline);
}
bool plus_detail_touch(PlusDetailState& state,Settings& settings,Gesture gesture,int x,int y,const LiveSnapshot* live){
    if(!state.active())return false;
    if(state.kind==DetailKind::alliance)return alliance_detail_touch(state,settings,gesture,x,y,false);
    if(live&&state.kind==DetailKind::airline&&gesture==Gesture::tap&&plus_alliance_badge.contains(x,y)&&
       state.open_alliance(*live,DetailKind::airline))return true;
    if(gesture==Gesture::right||(gesture==Gesture::tap&&x<210&&y<80)){state.back();return true;}
    if(plus_detail_reading_touch(state,settings,gesture,x,y))return true;
    if(gesture==Gesture::up||gesture==Gesture::left){state.offset+=5;return true;}
    if(gesture==Gesture::down){state.offset=state.offset>5?state.offset-5:0;return true;}
    if(gesture!=Gesture::tap)return true;
    if(state.kind==DetailKind::history){if(y>=92&&y<154&&x>=28&&x<1252){state.tab=std::min(2,(x-28)/408);state.offset=0;}return true;}
    if(state.kind==DetailKind::proximity)return true;
    if(state.kind==DetailKind::identification&&x>=28&&x<740&&y>=580&&y<664){state.kind=DetailKind::squawks;state.offset=0;return true;}
    if(state.kind==DetailKind::squawks){
        if(x>=980&&y>=170&&y<410){state.parent=state.kind;state.kind=DetailKind::qr;state.url="https://en.wikipedia.org/wiki/List_of_transponder_codes";}
        else if(x>=980&&y>=470){state.source_text.clear();for(const auto& rule:squawk_rules())state.source_text+=squawk_text(std::uint16_t(rule.first))+" · "+rule.scope+" · "+rule.status+"\n"+rule.source+"\n"+rule.checked+"\n\n";state.parent=state.kind;state.kind=DetailKind::sources;state.offset=0;}
        return true;
    }
    if(state.kind==DetailKind::airline&&x>=590&&x<710&&y>=180&&y<256){detail_toggle_watchlist(settings,state.aircraft,true);return true;}
    if(state.kind==DetailKind::airline&&x>=758&&x<1252&&y>=420&&y<492){state.back();return true;}
    if((state.kind==DetailKind::type||state.kind==DetailKind::airline)&&state.catalog){const bool airline=state.kind==DetailKind::airline;const auto& catalog=*state.catalog;
        if((x>=758&&x<950&&y>=510&&y<670)){bool fallback=false;const auto url=detail_article(airline?catalog.airline_wikipedia_de:catalog.wikipedia_de,airline?catalog.airline_wikipedia_en:catalog.wikipedia_en,settings.language=="de",fallback);if(!url.empty()){state.url=url;state.parent=state.kind;state.kind=DetailKind::qr;}return true;}
        if(y>=600&&y<674&&x>=960&&x<1256){const bool de=settings.language=="de";
            state.source_text=airline?catalog.airline_name:catalog.manufacturer+" "+catalog.model;
            const auto& sources=airline?(de&&!catalog.airline_sources_de.empty()?catalog.airline_sources_de:catalog.airline_sources):(de&&!catalog.sources_de.empty()?catalog.sources_de:catalog.sources);
            if(!sources.empty())state.source_text+="\n\n"+sources;
            if(!airline&&!catalog.variant.empty())state.source_text+=std::string("\n\n")+(de?"Variantenhinweise: ":"Variant notes: ")+catalog.variant;
            if(!airline&&!catalog.range_definition.empty()){
                auto range=catalog.range_definition;
                if(range=="maximum")range=de?"Maximale Reichweite":"Maximum range";
                else if(range=="typical")range=de?"Typische Reichweite":"Typical range";
                state.source_text+=std::string("\n\n")+(de?"Reichweitenangabe: ":"Range definition: ")+range;
            }state.parent=state.kind;state.kind=DetailKind::sources;state.offset=0;return true;}
    }return true;
}
void render_detail_qr(Canvas& c,const std::string& url,int x,int y,int extent){
    static std::string cached;
    static std::array<std::uint8_t,qrcodegen_BUFFER_LEN_MAX> encoded{},scratch{};
    static bool valid=false;
    if(!valid_article_url(url))return;
    if(cached!=url){cached=url;valid=qrcodegen_encodeText(url.c_str(),scratch.data(),encoded.data(),qrcodegen_Ecc_MEDIUM,qrcodegen_VERSION_MIN,qrcodegen_VERSION_MAX,qrcodegen_Mask_AUTO,true);}
    if(!valid)return;const int modules=qrcodegen_getSize(encoded.data()),scale=extent/(modules+8);if(scale<1)return;
    const int size=(modules+8)*scale,ox=x+(extent-size)/2,oy=y+(extent-size)/2;c.rect(ox,oy,size,size,rgb(255,255,255));
    for(int row=0;row<modules;++row)for(int col=0;col<modules;++col)if(qrcodegen_getModule(encoded.data(),col,row))c.rect(ox+(col+4)*scale,oy+(row+4)*scale,scale,scale,0);
}
}

namespace planeslate::ui {
bool plus_cycle_aircraft(Navigation& nav,LiveSnapshot& live,Gesture gesture,Millis now,std::optional<PositionedAircraft>* pinned){
    if(nav.mode!=Mode::local||nav.page!=0||nav.menu_open||nav.display_sleeping()||(gesture!=Gesture::up&&gesture!=Gesture::down))return false;
    if(!nav.manual_selection(now)&&live.selected_aircraft)nav.selected_icao24=live.selected_aircraft->aircraft.icao24;
    const auto contains=[&](const auto& rows){return std::any_of(rows.begin(),rows.end(),[&](const auto& row){return row.aircraft.icao24==nav.selected_icao24;});};
    const auto& rows=live.traffic.population.empty()||(!contains(live.traffic.population)&&contains(live.radar_population))?live.radar_population:live.traffic.population;
    if(rows.empty())return false;
    nav.interact(gesture,now,rows);prepare_aircraft_details(live,nav.selected_icao24,true);
    if(pinned)*pinned=live.selected_aircraft;return true;
}
}
