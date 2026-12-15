#include "planeslate/round_details.hpp"
#include "planeslate/sky_view.hpp"
#include "planeslate/map_style.hpp"
#include "planeslate/local_time.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace planeslate::ui {
void draw_round_map_backdrop(Canvas& canvas,const Settings& settings,const MapFrame* map,bool route){
    const int size=canvas.size;
    if(map&&map->image){canvas.map_image(*map,map->viewport,settings.map_style=="osm"||map->fallback,dark_map_style(settings.map_style)?100:85);}
    if(route&&size==800)return;
    for(int y=0;y<size;++y){
        const double f=double(y)/size;
        auto smooth=[](double x){x=std::clamp(x,0.,1.);return x*x*(3-2*x);};
        // Keep the map visible behind the labels on both round displays.
        // Broad curves and full alpha precision avoid horizontal bands on Micro.
        const double route_opacity=std::max(.10,std::max(.68*(1-smooth((f-.08)/.34)),.72*smooth((f-.68)/.28)));
        const double proximity_opacity=std::max(.08,std::max(.68*(1-smooth((f-.06)/.38)),.78*smooth((f-.57)/.38)));
        const double opacity=route?route_opacity:proximity_opacity;
        const auto alpha=unsigned(std::clamp(opacity,0.,1.)*255);
        for(int x=0;x<size;++x){
            canvas.pixel_alpha(x,y,background,alpha,size==360);
        }
    }
}
namespace {
bool back_hit(unsigned n,int x,int y){return x>=int(n*.12)&&x<int(n*.32)&&y>=int(n*.02)&&y<int(n*.17);}
unsigned visible(unsigned n){return n==800?4:3;}
std::string local(bool de,const char* a,const char* b){return de?a:b;}
std::string numeric(std::optional<double> v,double factor=1,const char* unit="",unsigned digits=0){if(!v||!std::isfinite(*v))return "—";char text[80];std::snprintf(text,sizeof(text),"%.*f%s%s",int(digits),*v*factor,*unit?" ":"",unit);return text;}
std::string age(std::optional<Millis> at,Millis now){return at&&now>=*at?std::to_string((now-*at)/1000)+" s":"—";}
unsigned tabs(const RoundDetails& s){return s.statistics==RoundStatistics::mix?2:s.statistics==RoundStatistics::nearby||s.statistics==RoundStatistics::daily||s.statistics==RoundStatistics::timeline?3:0;}
unsigned active_tab(const RoundDetails& s){return s.statistics==RoundStatistics::nearby?unsigned(s.browser.sort):s.browser.tab;}
void open_row(RoundDetails& state,const StatisticsRow& row,const LiveSnapshot& live,const Settings& settings){
    if(state.statistics==RoundStatistics::nearby){state.aircraft.open(DetailKind::livery,row.aircraft,live,settings);state.aircraft_overview=true;return;}
    if(state.browser.tab==2){
        for(const auto& asset:live.statistics_assets)if(asset.key==row.key&&asset.airport){state.destination=*asset.airport;return;}
        Airport airport;airport.id=row.key;airport.name=row.name;airport.iata=row.code;state.destination=std::move(airport);return;
    }
    state.aircraft.open(state.browser.tab==0?DetailKind::airline:DetailKind::type,statistics_detail_aircraft(row),live,settings);
    for(const auto& asset:live.statistics_assets)if(asset.key==row.key){state.aircraft.catalog=asset.catalog;if(state.browser.tab==0)state.aircraft.logo=asset.image;else state.aircraft.neutral=asset.image;}
}
struct LayoutRound {
    Canvas& c;bool de,mini;int n;
    int p(double f)const{return std::lround(n*f);}
    unsigned small()const{return mini?1:4;}unsigned normal()const{return mini?2:0;}unsigned big()const{return mini?3:2;}
    void text(double x,double y,const std::string& s,unsigned font,std::uint16_t ink,double width=0.65,bool centered=true){c.text_scaled(p(x),p(y),s,font,ink,p(width),mini&&font==3?150:100,centered);}
    void fitted_text(double x,double y,const std::string& s,unsigned font,std::uint16_t ink,double width=.65){
        const int measured=c.text_width(s,font),available=p(width);
        unsigned scale=mini&&font==3?150:100;
        if(measured>0)scale=std::min(scale,std::max(1u,unsigned(available*100/measured)));
        c.text_scaled(p(x),p(y),s,font,ink,available,scale);
    }
    void header(const std::string& title){text(.5,.08,title,small(),muted,.55);const int x=p(.22),y=p(.12),r=p(.012);c.line(x+r,y-r,x,y,accent);c.line(x,y,x+r,y+r,accent);}
    void field(double x,double y,const std::string& label,const std::string& value,double width=.3){text(x,y,value,normal(),white,width);text(x,y+.055,label,small(),muted,width);}
    std::vector<std::string> wrap(const std::string& input,double fraction=.58){
        std::vector<std::string> wrapped;std::string rest=input;const int width=p(fraction);const unsigned font=small();
        auto previous=[](const std::string& text,std::size_t at){if(!at)return std::size_t(0);--at;while(at&&(static_cast<unsigned char>(text[at])&0xc0)==0x80)--at;return at;};
        while(!rest.empty()&&wrapped.size()<2048){auto newline=rest.find('\n');std::size_t count=newline==std::string::npos?rest.size():newline;
            const auto boundary=count;std::size_t low=0,high=count;
            while(low<high){auto middle=(low+high+1)/2;while(middle<high&&(static_cast<unsigned char>(rest[middle])&0xc0)==0x80)++middle;
                if(c.text_width(rest.substr(0,middle),font)<=width)low=middle;else high=previous(rest,middle);}
            count=low;
            if(count&&count<boundary){auto space=rest.rfind(' ',count);if(space!=std::string::npos&&space>0)count=space;}
            if(!count){if(!rest.empty()&&rest[0]=='\n'){wrapped.push_back({});rest.erase(0,1);continue;}break;}
            wrapped.push_back(rest.substr(0,count));rest.erase(0,count);if(!rest.empty()&&rest.front()=='\n')rest.erase(0,1);while(!rest.empty()&&rest.front()==' ')rest.erase(0,1);
        }
        return wrapped;
    }
    void paragraph(double y,const std::string& input,unsigned lines=2,unsigned offset=0){
        const auto wrapped=wrap(input);const unsigned font=small();const int width=p(.58);
        const unsigned first=std::min(offset,wrapped.size()>lines?unsigned(wrapped.size())-lines:0u);const int line=mini?34:17;
        for(unsigned i=first;i<wrapped.size()&&i<first+lines;++i)c.text(n/2,p(y)+int(i-first)*line,wrapped[i],font,muted,width);
    }
};
std::string description_text(const PlusDetailState& s,bool de){
    if(!s.catalog)return {};
    const bool airline=s.kind==DetailKind::airline;
    const auto& preferred=airline?(de?s.catalog->airline_description_de:s.catalog->airline_description_en):(de?s.catalog->description_de:s.catalog->description_en);
    if(!preferred.empty())return preferred;
    return airline?(de?s.catalog->airline_description_en:s.catalog->airline_description_de):(de?s.catalog->description_en:s.catalog->description_de);
}
constexpr unsigned description_rows=11;
void fit_image(Canvas& c,const std::shared_ptr<const Image>& image,int x,int y,int w,int h){if(!image||!image->width||!image->height)return;double scale=std::min(double(w)/image->width,double(h)/image->height);int width=image->width*scale,height=image->height*scale;x+=(w-width)/2;y+=(h-height)/2;for(int yy=0;yy<height;++yy)for(int xx=0;xx<width;++xx){auto pixel=image->pixels[std::min(image->height-1,unsigned(yy/scale))*image->width+std::min(image->width-1,unsigned(xx/scale))];c.pixel_alpha_raw(x+xx,y+yy,rgb(pixel>>24,(pixel>>16)&255,(pixel>>8)&255),pixel&255);}}
void map_attribution(LayoutRound& r,const MapFrame* map,bool requested,bool route=false){
    const auto text=map?map->attribution:std::string{};const bool stadia=text.find("Stadia")!=std::string::npos;
    const auto font=r.mini?0u:4u;const double first=route&&stadia?(r.mini?.88:.86):stadia?.85:.89,step=r.mini?.04:.045;
    if(!map||!map->loaded){
        if(requested)r.text(.5,.89,!map||map->loading?local(r.de,"Karte wird geladen","Loading map"):local(r.de,"Karte nicht verfügbar","Map unavailable"),font,muted,.65);
        return;
    }
    if(text.find("OpenStreetMap")!=std::string::npos){r.text(.5,first,"© OpenStreetMap contributors",font,muted,.68);if(stadia){r.text(.5,first+step,"© Stadia Maps / Stamen",font,muted,.6);r.text(.5,first+2*step,"© OpenMapTiles",font,muted,.4);}else if(text.find("CARTO")!=std::string::npos)r.text(.5,first+step,"© CARTO",font,muted,.35);}
    else if(!text.empty())r.text(.5,.89,text,font,muted,.65);
}
void history_chart(LayoutRound& r,const View& v,const PlusDetailState& s){
    const bool imperial=v.settings.imperial,knots=v.settings.speed_knots;
    const auto value=[&](const AircraftTrail::Measurement& p)->std::optional<double>{if(s.tab==0)return p.flags&1?std::optional<double>{p.altitude_ft*(imperial?1:.3048)}:std::nullopt;if(s.tab==1)return p.flags&4?std::optional<double>{p.speed_kt*(knots?1:v.settings.imperial?1.150779:1.852)}:std::nullopt;return p.flags&8?std::optional<double>{p.vertical_fpm*(imperial?1:.3048)}:std::nullopt;};
    AircraftTrail::Measurement current;const auto& a=s.aircraft;if(a.barometric_altitude_ft){current.altitude_ft=*a.barometric_altitude_ft;current.flags|=1;}else if(a.geometric_altitude_ft){current.altitude_ft=*a.geometric_altitude_ft;current.flags|=3;}if(a.speed_kt){current.speed_kt=*a.speed_kt;current.flags|=4;}if(a.vertical_rate_fpm){current.vertical_fpm=*a.vertical_rate_fpm;current.flags|=8;if(a.vertical_rate_geometric)current.flags|=16;}
    const auto unit=s.tab==0?(imperial?"ft":"m"):s.tab==1?(knots?"kt":v.settings.imperial?"mph":"km/h"):(imperial?"ft/min":"m/min");
    r.text(.5,.33,numeric(value(current),1,unit),r.big(),white,.75);
    r.text(.5,.46,s.tab==0?local(r.de,current.flags&2?"Geometrische Höhe":"Barometrische Höhe",current.flags&2?"Geometric altitude":"Barometric altitude"):s.tab==1?local(r.de,"Geschwindigkeit über Grund","Ground speed"):local(r.de,"Vertikalrate","Vertical speed"),r.small(),muted,.72);
    const auto* track=detail_trail(v.live.trails.get(),a.icao24);double low=0,high=0;bool found=false;
    if(track)for(unsigned i=0;i<track->measurement_count;++i){const auto& p=track->measurement(i);if(v.now<p.at||v.now-p.at>=trail_lifetime)continue;if(auto val=value(p)){if(!found){low=high=*val;found=true;}low=std::min(low,*val);high=std::max(high,*val);}}
    if(found){if(s.tab==2){low=std::min(0.,low);high=std::max(0.,high);}double pad=std::max(1.,(high-low)*.1);low-=pad;high+=pad;const int left=r.p(.28),right=r.p(.85),top=r.p(.54),bottom=r.p(.74);r.c.line(left,top,right,top,grid);r.c.line(left,bottom,right,bottom,grid);r.text(.25,.53,numeric(high),r.small(),muted,.22);r.text(.25,.72,numeric(low),r.small(),muted,.22);
        bool previous=false;int px=0,py=0;Millis at=0;unsigned flags=0;for(unsigned i=0;i<track->measurement_count;++i){const auto& p=track->measurement(i);if(v.now<p.at||v.now-p.at>=trail_lifetime)continue;const auto val=value(p);if(!val){previous=false;continue;}const int x=right-int(double(v.now-p.at)*(right-left)/trail_lifetime),y=bottom-int((*val-low)*(bottom-top)/(high-low));const unsigned source=s.tab==0?2:s.tab==2?16:0;
            if(previous&&p.at>at&&p.at-at<=75000&&!(p.flags&32)&&!(source&&(flags^p.flags)&source)){
                if(r.mini)draw_filled_history_segment(r.c,px,py,x,y,s.tab==2?bottom-int((0-low)*(bottom-top)/(high-low)):bottom,accent);
                else r.c.line(px,py,x,y,accent);
            }
            r.c.circle(x,y,r.mini?3:2,accent,true);previous=true;px=x;py=y;at=p.at;flags=p.flags;}
        r.text(.28,.76,"-5 min",r.small(),muted,.2);r.text(.82,.76,local(r.de,"Jetzt","Now"),r.small(),muted,.2);
    }else r.paragraph(.61,local(r.de,"Messverlauf wird gesammelt","Collecting received measurements"));
    r.text(.5,.82,local(r.de,"Nur empfangene Werte","Received measurements only"),r.small(),muted,.68);
}
}
void RoundDetails::open_statistics(RoundStatistics target,const LiveSnapshot& live,unsigned tab){statistics=target;statistics_parent=RoundStatistics::none;description_open=false;description_offset=0;description_lines.clear();aircraft={};aircraft_overview=detail_from_overview=false;destination.reset();const auto screen=target==RoundStatistics::nearby?StatisticsScreen::nearby:target==RoundStatistics::mix?StatisticsScreen::groups:target==RoundStatistics::daily?StatisticsScreen::daily:StatisticsScreen::none;browser.open(screen,live,tab);browser.visible_rows=visible(display_size);if(target==RoundStatistics::timeline){browser.tab=0;history_mode="aircraft";}period="today";history_mode="aircraft";hour=~0u;}
void RoundDetails::refresh(const LiveSnapshot& live){aircraft.refresh(live);if(statistics==RoundStatistics::nearby||statistics==RoundStatistics::mix||statistics==RoundStatistics::daily)browser.refresh(live);}
DetailKind round_aircraft_hit(const View& v,unsigned n,int x,int y,unsigned& tab){
    tab=0;if(v.setup||v.flight_entry||v.navigation.menu_open||v.navigation.mode!=Mode::local||v.navigation.page!=0||!v.live.selected_aircraft)return DetailKind::none;
    if(n==800){if(y>=100&&y<250)return DetailKind::airline;if(y>=280&&y<414)return DetailKind::livery;if(y>=440&&y<535)return DetailKind::route;if(y>=545&&y<620)return x<400?DetailKind::proximity:DetailKind::history;if(y>=635&&y<710){tab=1;return x<400?DetailKind::history:DetailKind::identification;}}
    else {if(y>=60&&y<148)return DetailKind::airline;if(y>=148&&y<232)return DetailKind::livery;if(y>=238&&y<285)return x<180?DetailKind::proximity:DetailKind::history;if(y>=290&&y<327)return DetailKind::route;}
    return DetailKind::none;
}
bool round_statistics_hit(RoundDetails& s,Navigation& nav,const LiveSnapshot& live,unsigned n,int x,int y){
    if(nav.mode!=Mode::local||nav.page!=2)return false;
    if(n==800){
        if(x<130||x>670)return false;
        s.display_size=n;
        if(y>=126&&y<336)s.open_statistics(RoundStatistics::nearby,live);
        else if(y>=376&&y<480)s.open_statistics(x<400?RoundStatistics::mix:RoundStatistics::nearby,live);
        else if(y>=488&&y<580)s.open_statistics(RoundStatistics::nearby,live,x<400?1:2);
        else if(y>=606&&y<644)s.open_statistics(RoundStatistics::timeline,live);
        else if(y>=648&&y<712)s.open_statistics(x<320?RoundStatistics::timeline:RoundStatistics::daily,live,x>=480?1:0);
        else return false;
    }
    else {if(y>=55&&y<95){nav.statistics=nav.statistics==StatsPage::now?StatsPage::today:StatsPage::now;return true;}const bool today=nav.statistics==StatsPage::today;if(y>=100&&y<178)s.open_statistics(today?RoundStatistics::timeline:RoundStatistics::nearby,live);else if(y>=183&&y<240)s.open_statistics(today?RoundStatistics::daily:x<180?RoundStatistics::mix:RoundStatistics::nearby,live,today&&x>=180?1:0);else if(y>=250&&y<278)s.open_statistics(today?RoundStatistics::daily:RoundStatistics::mix,live,1);else return false;}
    return true;
}
bool RoundDetails::touch(Settings& settings,Navigation& nav,const LiveSnapshot& live,Millis now,Gesture gesture,int x,int y,unsigned n){
    if(!active())return false;nav.touch_activity(now);display_size=n;
    if(aircraft.kind==DetailKind::alliance)return alliance_detail_touch(aircraft,settings,gesture,x,y,true);
    if(description_open){
        if(gesture==Gesture::right||(gesture==Gesture::tap&&back_hit(n,x,y))){description_open=false;description_offset=0;description_lines.clear();return true;}
        const auto maximum=description_lines.size()>description_rows?unsigned(description_lines.size())-description_rows:0u;
        description_offset=std::min(description_offset,maximum);
        const bool footer=gesture==Gesture::tap&&y>=int(n*.82)&&y<int(n*.92)&&x>=int(n*.25)&&x<int(n*.75);
        if(gesture==Gesture::up||(footer&&x>=int(n/2)))description_offset=std::min(maximum,description_offset+4);
        else if(gesture==Gesture::down||footer)description_offset=description_offset>4?description_offset-4:0;
        return true;
    }
    if(gesture==Gesture::right||(gesture==Gesture::tap&&back_hit(n,x,y))){if(destination)destination.reset();else if(aircraft.active()){if(aircraft.kind==DetailKind::sources||aircraft.alliance_parent)aircraft.back();else if(detail_from_overview){aircraft.kind=DetailKind::livery;aircraft_overview=true;detail_from_overview=false;}else{aircraft.back();aircraft_overview=false;}}else{statistics=statistics_parent;statistics_parent=RoundStatistics::none;browser={};}return true;}
    if(destination)return true;
    if(aircraft_overview){if(gesture==Gesture::tap){auto local_nav=nav;local_nav.page=0;View hit{settings,local_nav,live,now,false,{}};unsigned tab=0;auto kind=round_aircraft_hit(hit,n,x,y,tab);if(kind!=DetailKind::none){const auto a=aircraft.aircraft;aircraft.open(kind,a,live,settings,tab);aircraft_overview=false;detail_from_overview=true;}}return true;}
    if(aircraft.active()){
        auto& s=aircraft;
        if(s.kind==DetailKind::sources){if(gesture==Gesture::up)s.offset+=3;else if(gesture==Gesture::down)s.offset=s.offset>3?s.offset-3:0;return true;}
        if(gesture!=Gesture::tap)return true;
        if(n==800&&s.kind==DetailKind::airline&&mini_alliance_badge.contains(x,y)&&s.open_alliance(live,DetailKind::airline))return true;
        const double fy=double(y)/n,fx=double(x)/n;
        if(n==800&&fx>=.2&&fx<.8&&((s.kind==DetailKind::airline&&fy>=.75&&fy<.805)||(s.kind==DetailKind::type&&fy>=.785&&fy<.865))&&!description_text(s,settings.language=="de").empty()){
            Canvas measure(nullptr,n);LayoutRound layout{measure,settings.language=="de",true,int(n)};
            measure.german=layout.de;description_lines=layout.wrap(description_text(s,layout.de),.68);description_open=true;description_offset=0;return true;
        }
        if((s.kind==DetailKind::airline||s.kind==DetailKind::type)&&fy>=.16&&fy<.27&&fx>=.15&&fx<.85){const auto kind=fx<.5?DetailKind::airline:DetailKind::type;if(kind!=s.kind){const auto a=s.aircraft;s.open(kind,a,live,settings);}return true;}
        if(s.kind==DetailKind::livery&&fy>=.86&&fx>.25&&fx<.75){const auto a=s.aircraft;s.open(DetailKind::identification,a,live,settings);return true;}
        if(s.kind==DetailKind::history){if(fy>=.18&&fy<.3&&fx>=.14&&fx<.86)s.tab=std::min(2u,unsigned((fx-.14)/.24));}
        if(((s.kind==DetailKind::livery&&fy>=.72&&fy<.86)||(s.kind==DetailKind::airline&&fy>=(n==800?.81:.78)&&fy<.89))&&fx>.2&&fx<.8)detail_add_watchlist(settings,s.aircraft,s.kind==DetailKind::airline);
        if((s.kind==DetailKind::type||s.kind==DetailKind::airline||s.kind==DetailKind::identification)&&fy>=.89&&fx>.25&&fx<.75){s.source_text=s.kind==DetailKind::identification?squawk_explanation(s.aircraft.squawk,settings.language=="de"):s.catalog?(s.kind==DetailKind::airline?s.catalog->airline_sources:s.catalog->sources+"\n"+s.catalog->variant+"\n"+s.catalog->range_definition):std::string{};s.parent=s.kind;s.kind=DetailKind::sources;s.offset=0;}
        return true;
    }
    const auto count=visible(n);const auto maximum=browser.rows.size()>count?unsigned(browser.rows.size())-count:0;
    if(gesture==Gesture::up||gesture==Gesture::down){if(statistics==RoundStatistics::nearby||statistics==RoundStatistics::mix||statistics==RoundStatistics::daily){const int delta=gesture==Gesture::up?1:-1;auto& offset=browser.screen==StatisticsScreen::daily?browser.daily_scroll[browser.tab]:browser.screen==StatisticsScreen::groups?browser.group_scroll[browser.tab]:browser.nearby_scroll;offset=unsigned(std::clamp(int(offset)+delta,0,int(maximum)));}return true;}
    if(gesture!=Gesture::tap)return true;const double fy=double(y)/n,fx=double(x)/n;
    if(statistics==RoundStatistics::overview&&fy>=.63&&fy<.78&&fx>.17&&fx<.83){open_statistics(fx<.5?RoundStatistics::timeline:RoundStatistics::coverage,live);statistics_parent=RoundStatistics::overview;return true;}
    if(statistics==RoundStatistics::timeline){if(fy>=.14&&fy<.24){period=period=="today"?"yesterday":period=="yesterday"?"last24":"today";hour=~0u;return true;}if(fy>=.24&&fy<.37&&fx>.15&&fx<.85){browser.tab=std::min(2u,unsigned((fx-.15)/(.7/3)));history_mode=browser.tab==1?"airlines":browser.tab==2?"types":"aircraft";}if(fy>=.5&&fy<.8&&live.history&&!live.history->hours.empty())hour=std::min(unsigned(live.history->hours.size()-1),unsigned(std::max(0.,(fx-.22)/.63)*live.history->hours.size()));return true;}
    if(tabs(*this)&&fy>=.18&&fy<.3&&fx>.15&&fx<.85){const auto tab=std::min(tabs(*this)-1,unsigned((fx-.15)/(.7/tabs(*this))));const auto target=statistics;open_statistics(target,live,tab);return true;}
    if(tabs(*this)&&fy>=.36&&fy<.82){const unsigned index=browser.offset()+unsigned((y-int(n*.36))/(n==800?88:44));if(index<browser.rows.size())open_row(*this,browser.rows[index],live,settings);}
    return true;
}
RoundRouteValues round_route_values(const RouteOverviewSnapshot& frame,const PlusDetailState& detail,Millis now){
    RoundRouteValues out;
    if(!frame.route||frame.aircraft.icao24!=detail.aircraft.icao24)return out;
    const auto& route=*frame.route;
    if(!valid_position(route.origin_position)||!valid_position(route.destination_position))return out;
    const auto total=distance_km(route.origin_position,route.destination_position);
    if(!std::isfinite(total)||total<.001)return out;
    out.total_km=total;
    // Worker map preparation can outlive an ADS-B refresh. Use the freshest
    // pinned observation for live values; the route alone determines total.
    RouteOverviewSnapshot current;current.route=route;current.aircraft=detail.aircraft;
    current.contact=detail.contact;current.stale=frame.stale;
    out.estimate=plus_route_estimate(current,now);
    return out;
}
const MapFrame* mini_proximity_map(const View& v,const PlusDetailState& s){
    const auto* detail=v.live.detail_image_id==s.aircraft.icao24?v.live.detail_map.get():nullptr;
    if(detail&&detail->loaded&&detail->loaded==detail->expected)return detail;
    const auto* radar=v.live.radar_map.get();
    if(radar&&radar->image&&radar->loaded&&radar->loaded==radar->expected&&v.settings.location&&
       s.aircraft.position&&mini_proximity_fits(radar->viewport,*v.settings.location,*s.aircraft.position))return radar;
    return detail;
}
#include "round_render.inc.hpp"
} // namespace planeslate::ui
