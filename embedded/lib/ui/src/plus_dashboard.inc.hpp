// Private Plus layouts; included by ui.cpp to reuse its established UI helpers.
namespace {
#if defined(PLANESLATE_MICRO)
constexpr unsigned image_column_capacity=360;
#elif defined(PLANESLATE_MINI)
constexpr unsigned image_column_capacity=800;
#else
constexpr unsigned image_column_capacity=1280;
#endif
// Image and map rendering run on the same display task and use this in turn.
std::array<std::uint16_t,image_column_capacity> image_columns;
struct PlusBox {int x,y,w,h;bool contains(int xx,int yy)const{return xx>=x&&xx<x+w&&yy>=y&&yy<y+h;}};
constexpr RadarFilterBox plus_filter_option(unsigned index){return {24+int(index)*132,62,128,46};}
constexpr PlusBox plus_filter_obstacle{24,62,656,46};
constexpr PlusBox plus_radar_range_button{1044,7,128,42};
constexpr std::array<unsigned,3> plus_radar_ranges{{10,25,50}};
PlusBox plus_radar_range_option(unsigned index){
    return {plus_radar_range_button.x,60+int(index)*48,plus_radar_range_button.w,44};
}
std::string plus_radar_range_text(unsigned km,const Settings& settings){
    return settings.imperial?distance_value(km,settings):std::to_string(km)+" km";
}
bool plus_overlap(const PlusBox& a,const PlusBox& b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
void plus_card(Canvas& c,PlusBox b,unsigned alpha=255,bool metric=false){
    const auto fill=metric?rgb(51,87,78):rgb(7,25,30),border=rgb(43,78,87);constexpr int r=10;
    for(int y=0;y<b.h;++y){const int dy=y<r?r-y:y>=b.h-r?y-(b.h-r-1):0;const int inset=dy?r-int(std::sqrt(std::max(0,r*r-dy*dy))):0;
        if(!c.round&&alpha==255&&b.y+y>=0&&b.y+y<int(c.height)){
            const int left=std::clamp(b.x+inset,0,int(c.width)),right=std::clamp(b.x+b.w-inset,0,int(c.width));
            if(right>left)std::fill(c.pixels+(b.y+y)*c.width+left,c.pixels+(b.y+y)*c.width+right,c.color(fill));
        }else for(int x=inset;x<b.w-inset;++x)c.pixel_alpha(b.x+x,b.y+y,fill,alpha);
        c.pixel(b.x+inset,b.y+y,border);c.pixel(b.x+b.w-inset-1,b.y+y,border);
    }
    c.line(b.x+r,b.y,b.x+b.w-r,b.y,border);c.line(b.x+r,b.y+b.h-1,b.x+b.w-r,b.y+b.h-1,border);
}
struct PlusBounds {std::weak_ptr<const Image> image;unsigned x=0,y=0,w=0,h=0;};
bool plus_fit_image(Canvas& c,const std::shared_ptr<const Image>& image,PlusBox box,const PlusBox* text_box=nullptr){
    if(!image||!image->pixels||!image->width||!image->height)return false;
    // Four small weak entries retain alpha bounds without retaining image buffers.
    static std::array<PlusBounds,4> cache;static unsigned next=0;PlusBounds* bounds=nullptr;
    for(auto& entry:cache)if(entry.image.lock()==image){bounds=&entry;break;}
    if(!bounds){bounds=&cache[next++%cache.size()];*bounds={image,image->width,image->height,0,0};unsigned right=0,bottom=0;
        for(unsigned y=0;y<image->height;++y)for(unsigned x=0;x<image->width;++x)if(image->pixels[y*image->width+x]&255){bounds->x=std::min(bounds->x,x);bounds->y=std::min(bounds->y,y);right=std::max(right,x+1);bottom=std::max(bottom,y+1);}
        if(right&&bottom){bounds->w=right-bounds->x;bounds->h=bottom-bounds->y;}
    }
    if(!bounds->w||!bounds->h)return false;
    if(box.w<=0||box.h<=0)return false;
    int w,h;
    if(std::uint64_t(box.w)*bounds->h<=std::uint64_t(box.h)*bounds->w){w=box.w;h=std::max(1,int(std::uint64_t(bounds->h)*w/bounds->w));}
    else {h=box.h;w=std::max(1,int(std::uint64_t(bounds->w)*h/bounds->h));}
    const int left=box.x+(box.w-w)/2,top=box.y+(box.h-h)/2;
    // Resolve source columns once: no floating-point division in the pixel loop.
    const auto source_column=[&](int x){return bounds->x+unsigned(std::uint64_t(x)*bounds->w/w);};
    const bool mapped=w<=int(image_columns.size());
    if(mapped)for(int x=0;x<w;++x)image_columns[x]=source_column(x);
    auto source_x=[&](int x){return mapped?image_columns[x]:source_column(x);};
    bool intersects=false;
    if(text_box&&plus_overlap({left,top,w,h},*text_box)){
        for(int y=std::max(0,text_box->y-top);!intersects&&y<std::min(h,text_box->y+text_box->h-top);++y){
            const auto* row=image->pixels.get()+(bounds->y+unsigned(std::uint64_t(y)*bounds->h/h))*image->width;
            for(int x=std::max(0,text_box->x-left);x<std::min(w,text_box->x+text_box->w-left);++x)if((row[source_x(x)]&255)>16){intersects=true;break;}
        }
    }
    for(int y=0;y<h;++y){const unsigned sy=bounds->y+unsigned(std::uint64_t(y)*bounds->h/h);const auto* row=image->pixels.get()+sy*image->width;
        for(int x=0;x<w;++x){const auto p=row[source_x(x)];if(p&255)c.pixel_alpha_raw(left+x,top+y,rgb(p>>24,(p>>16)&255,(p>>8)&255),p&255);}
    }
    return intersects;
}
std::string plus_identity(const Aircraft& a){return a.ogn_only()?aircraft_display_identity(a):!a.callsign.empty()?a.callsign:!a.registration.empty()?a.registration:a.icao24;}
std::string plus_vertical(const Aircraft& a,const Settings& s){
    if(!a.vertical_rate_fpm||!std::isfinite(*a.vertical_rate_fpm))return "—";
    const auto value=std::lround(*a.vertical_rate_fpm*(s.imperial?1.0:.3048));
    return (value>0?"+":"")+std::to_string(value)+(s.imperial?" ft/min":" m/min");
}
std::string plus_vertical_state(const Aircraft& a){
    if(!a.vertical_rate_fpm||!std::isfinite(*a.vertical_rate_fpm))return "UNKNOWN";
    // Bounded per-aircraft Schmitt trigger, shared by overview and sky view.
    struct State {std::string id;int direction=0;};static std::array<State,16> states;static unsigned next=0;
    State* state=nullptr;for(auto& entry:states)if(entry.id==a.icao24){state=&entry;break;}
    if(!state){state=&states[next++%states.size()];*state={a.icao24,0};}
    const double rate=*a.vertical_rate_fpm*.3048;
    if(rate>30)state->direction=1;else if(rate< -30)state->direction=-1;
    else if(std::abs(rate)<20)state->direction=0;
    return state->direction>0?"CLIMBING":state->direction<0?"DESCENDING":"LEVEL";
}
std::string plus_vertical_mark(const Aircraft& a){return !a.vertical_rate_fpm||!std::isfinite(*a.vertical_rate_fpm)?"":*a.vertical_rate_fpm>0?"+ ":*a.vertical_rate_fpm<0?"- ":"";}
std::string plus_heading(const Aircraft& a,bool cardinal=true){
    if(!a.heading_degrees||!std::isfinite(*a.heading_degrees))return "—";
    const auto heading=unsigned(std::lround(std::fmod(*a.heading_degrees+360,360)))%360;
    const char* names[]={"N","NE","E","SE","S","SW","W","NW"};
    return std::to_string(heading)+"°"+(cardinal?std::string(" · ")+names[((heading+22)/45)%8]:std::string{});
}
std::optional<double> plus_distance(const View& v,const Aircraft& a){
    if(v.settings.location&&a.position)return distance_km(*v.settings.location,*a.position);
    if(v.navigation.mode==Mode::local&&v.live.selected_aircraft)return v.live.selected_aircraft->distance;
    return {};
}
void plus_small_icon(Canvas& c,int x,int y,unsigned kind,std::uint16_t color=muted){
    if(kind==0||kind==5){Aircraft a;a.heading_degrees=90;plane_marker(c,x,y,kind==5?14:19,a.heading_degrees,color,false);if(kind==5){plane_marker(c,x-23,y,10,90,color,false);plane_marker(c,x+23,y,10,90,color,false);}}
    else if(kind==1){c.line(x-14,y-18,x-9,y+15,color);c.line(x-9,y+15,x+17,y+15,color);c.line(x+17,y+15,x-4,y-18,color);c.line(x-4,y-18,x-14,y-18,color);}
    else if(kind==2){c.circle(x,y-5,12,color,true);c.circle(x,y-5,4,background,true);for(int i=0;i<15;++i)c.line(x-9+i/2,y+3+i,x+9-i/2,y+3+i,color);}
    else if(kind==3){for(int i=0;i<30;++i){const int half=i*22/30;c.line(x-half,y-15+i,x+half,y-15+i,color);}}
    else {for(int angle=200;angle<=340;angle+=4){const double a=angle*3.141592653589793/180;c.circle(x+std::lround(19*std::cos(a)),y+8+std::lround(19*std::sin(a)),1,color,true);}c.line(x,y+8,x+12,y-10,color);}
}
void plus_vertical_arrow(Canvas& c,int x,int y,const std::string& state,int r,std::uint16_t ink){
    const int dx=state=="LEVEL"?1:0,dy=state=="CLIMBING"?-1:state=="DESCENDING"?1:0;
    if(!dx&&!dy){c.line(x-r/2,y,x+r/2,y,ink);return;}
    const int h=std::max(4,r*3/5),tx=x+dx*r,ty=y+dy*r;
    c.line(x-dx*r,y-dy*r,tx,ty,ink);
    for(int sign:{-1,1})c.line(tx,ty,tx-dx*h+sign*dy*h,ty-dy*h+sign*dx*h,ink);
}
void plus_feed_status(Canvas& c,const View& v,int x,int y,int width){
    const bool live=v.setup_connected&&statistics_live_current(v.live,v.now);
    const auto stamp=v.live.traffic.last_success;
    const auto age=stamp&&v.now>=*stamp?std::optional<Millis>{(v.now-*stamp)/1000}:std::nullopt;
    const auto text=live?std::string("ADS-B Live"):v.live.traffic_status;
    const auto suffix=!age?std::string{}:c.german?" · Vor "+std::to_string(*age)+" s aktualisiert":" · Updated "+std::to_string(*age)+" s ago";
    c.circle(x+5,y+9,4,live?accent:muted,true);c.text(x+19,y,text+suffix,4,live?white:muted,width-19,false);
}
void plus_country(Canvas& c,const std::string& code,int x,int y){
    for(const auto& flag:country_flags)if(code==flag.code){unsigned at=0;for(unsigned i=0;i<flag.count;++i){const auto run=flag.runs[i];const unsigned count=run>>17;for(unsigned n=0;n<count&&at<46*30;++n,++at)if(run&(1u<<16))c.pixel(x+at%46,y+at/46,std::uint16_t(run));}return;}
}
void detail_star(Canvas&,int,int,bool);
void plus_overview(Canvas& c,const View& v,const Aircraft& a,const std::shared_ptr<const Image>& image){
    const auto* alliance=displayed_alliance(v.live,a);
    const int airline_right=alliance?plus_overview_alliance_badge.x-36:1126;
    const int airline_x=plus_airline_left(a);const auto name=airline_label(a);const int name_width=plus_airline_width(c,name,airline_x,airline_right);
    const int arrow=airline_x+name_width+12;
    const std::string source=aircraft_source_label(a,c.german,v.settings.receiver_mode=="hybrid");
    const auto partner=plus_airline_partner(c,a);
    const int partner_width=std::min(airline_right-airline_x,c.text_width(partner,0));
    const PlusBox identity_box{16,plus_identity_top-3,std::max({arrow+14,24+c.text_width(source,4)+8,airline_x+partner_width+8})-16,source.empty()&&partner.empty()?55:73};
    if(image){if(plus_fit_image(c,image,{24,82,1232,280},&identity_box)){
        c.rect(identity_box.x,identity_box.y,identity_box.w,identity_box.h,background);
        Canvas frame=c;frame.light=false;const auto ink=rgb(255,255,255);const int right=identity_box.x+identity_box.w-1,bottom=identity_box.y+identity_box.h-1;
        frame.line(identity_box.x,identity_box.y,right,identity_box.y,ink);frame.line(identity_box.x,bottom,right,bottom,ink);
        frame.line(identity_box.x,identity_box.y,identity_box.x,bottom,ink);frame.line(right,identity_box.y,right,bottom,ink);
    }}else category_marker(c,640,225,100,a,muted,true);
    plus_brand_header(c,c.german?"FLUGZEUG":"AIRCRAFT");
    c.text(24,67,plus_identity(a),2,white,320,false);c.line(airline_x-24,68,airline_x-24,104,grid);
    c.text_scaled(airline_x,72,name,1,accent,airline_right-airline_x,plus_airline_scale,false);
    c.line(arrow,78,arrow+8,86,muted);c.line(arrow+8,86,arrow,94,muted);
    if(!partner.empty())c.text(airline_x,108,partner,0,muted,airline_right-airline_x,false);
    if(alliance)draw_alliance_badge(c,plus_overview_alliance_badge,*alliance);
    if(!source.empty())c.text(24,108,source,4,muted,500,false);
    const auto route=v.navigation.mode==Mode::tracking?v.live.tracking.route:(v.live.selected_icao24==a.icao24?v.live.selected_route:std::nullopt);
    std::string route_text="—",progress;
    if(route){route_text=(route->origin_iata.empty()?route->origin:route->origin_iata)+" > "+(route->destination_iata.empty()?route->destination:route->destination_iata);if(auto value=route_progress(*route,a.position))progress=std::to_string(std::lround(*value*100))+" %";}
    const std::array<std::string,4> names{{"REGISTRATION","AIRCRAFT TYPE","ROUTE","FLIGHT DIRECTION"}};
    const std::array<std::string,4> identity{{a.registration.empty()?"—":a.registration,aircraft_label(a),route_text,plus_heading(a)}};
    for(int i=0;i<4;++i){const int x=24+i*311;plus_card(c,{x,378,299,94});c.text(x+16,389,names[i],0,muted,265,false);c.text(x+16,418,identity[i],1,white,i==0?160:265,false);if(i)c.text(x+278,442,">",0,muted,18);else detail_star(c,288,444,detail_watchlisted(v.settings,a,false));if(i==1)c.text(x+16,448,a.type_icao,0,muted,245,false);if(i==2)c.text(x+248,448,progress,0,muted,65);}
    if(route)if(auto value=route_progress(*route,a.position)){c.line(675,459,850,459,grid);plane_marker(c,675+int(175* *value),459,9,90.,accent,false);}
    plus_country(c,registration_country_code(a),210,416);
    const auto distance=plus_distance(v,a);
    const std::array<std::string,4> values{{altitude_value(a.altitude_ft,v.settings),speed_value(a.speed_kt,v.settings),distance?distance_value(*distance,v.settings):"—",plus_vertical(a,v.settings)}};
    const std::array<std::string,4> labels{{"ALTITUDE","GROUND SPEED","DISTANCE",plus_vertical_state(a)}};
    Canvas metric=c;metric.light=false;
    for(int i=0;i<4;++i){
        const int x=24+i*311;
        constexpr int icon_x=36,icon_y=532,text_x=76,text_width=207;
        plus_card(metric,{x,488,299,88},255,true);
        if(i<3)plus_small_icon(metric,x+icon_x,icon_y,i==0?3:i==1?4:2,white);
        else plus_vertical_arrow(metric,x+icon_x,icon_y,labels[i],16,white);
        const auto value_font=metric.text_width(values[i],2)<=text_width?2:1;
        metric.text(x+text_x,500,labels[i],0,white,text_width,false);
        metric.text(x+text_x,value_font==2?522:529,values[i],value_font,white,text_width,false);
    }
    plus_card(c,{24,594,1232,72});
    char squawk[5]="—";if(a.squawk)std::snprintf(squawk,sizeof(squawk),"%04u",unsigned(*a.squawk));
    auto id=a.icao24;for(char& ch:id)if(ch>='a'&&ch<='f')ch-=32;
    const auto reference=a.position_age_reference;const auto age=reference&&a.position_seen_seconds&&v.now>=*reference?std::optional<double>{*a.position_seen_seconds+(v.now-*reference)/1000.}:std::nullopt;
    std::string trend="Unknown";
    if(v.settings.location){const auto estimate=proximity_estimate(detail_trail(v.live.trails.get(),a.icao24),*v.settings.location,v.now);if(estimate.trend_known)trend=estimate.trend<0?"Approaching":estimate.trend>0?"Moving away":"Stable";}
    std::optional<Millis> first;
    if(v.navigation.mode==Mode::tracking){const auto* trail=v.live.tracking.trail.get();if(trail&&trail->key&&trail->count)first=trail->first_seen;}
    else if(const auto* trail=detail_trail(v.live.trails.get(),a.icao24))first=trail->first_seen;
    const std::string tracked=first&&v.now>=*first?((v.now-*first)<60000?std::to_string((v.now-*first)/1000)+" s":std::to_string((v.now-*first)/60000)+" min"):"—";
    const std::array<std::string,5> tracking{{squawk,id,age?std::to_string(unsigned(*age))+" s":"—",tracked,trend}};
    const char* tracking_labels[]={"SQUAWK","ICAO24","LAST UPDATE","TRACKED FOR","DISTANCE TREND"};
    for(int i=0;i<5;++i){const int x=40+i*246;if(i)c.line(x-12,610,x-12,650,grid);c.text(x,603,tracking_labels[i],0,muted,224,false);c.text(x,633,tracking[i],0,white,224,false);}
}
// A native landscape information view; the livery stays transparent and proportional.
void plus_special_information(Canvas& c,const View& v,const Aircraft& a,const std::shared_ptr<const Image>& image){
    const auto orange=rgb(255,138,0);const auto& meta=*a.catalog;
    c.rect(20,76,738,2,orange);
    c.text(32,96,a.registration.empty()?a.icao24:a.registration,3,white,710,false);
    c.text(34,181,airline_label(a),1,muted,700,false);
    c.text(34,224,aircraft_label(a)+(a.type_icao.empty()?"":" · "+a.type_icao),0,muted,700,false);
    if(image)plus_fit_image(c,image,{30,278,714,210});else category_marker(c,380,378,85,a,muted,true);
    c.text(34,501,plus_identity(a),0,orange,700,false);
    plus_card(c,{784,76,472,452});
    c.text(808,96,"SPECIAL AIRCRAFT",0,orange,424,false);
    auto name=wrapped(c,meta.special_name,2,424);
    if(name.size()>2&&!meta.special_short_name.empty())name=wrapped(c,meta.special_short_name,2,424);
    for(unsigned i=0;i<std::min(2u,unsigned(name.size()));++i)c.text(808,136+i*48,name[i],2,white,424,false);
    auto categories=wrapped(c,special_category(meta),0,424);
    for(unsigned i=0;i<std::min(2u,unsigned(categories.size()));++i)c.text(808,244+i*27,categories[i],0,orange,424,false);
    c.line(808,306,1232,306,grid);
    const auto text=meta.special_description.empty()?meta.special_summary:meta.special_description;
    auto lines=wrapped(c,text.empty()?"No description available.":text,0,424);
    if(lines.size()>7){lines.resize(7);auto& last=lines.back();while(!last.empty()&&c.text_width(last+"…",0)>424)last=last.substr(0,last.find_last_of(" ")==std::string::npos?0:last.find_last_of(" "));last+="…";}
    for(unsigned i=0;i<lines.size();++i)c.text(808,326+i*26,lines[i],0,muted,424,false);
    const auto distance=plus_distance(v,a);
    const std::array<std::string,4> values{{altitude_value(a.altitude_ft,v.settings),speed_value(a.speed_kt,v.settings),distance?distance_value(*distance,v.settings):"—",plus_heading(a)}};
    const char* labels[]={"ALTITUDE","GROUND SPEED","DISTANCE","HEADING"};
    for(int i=0;i<4;++i){const int x=24+i*311;plus_card(c,{x,548,299,116});c.text(x+20,565,labels[i],0,muted,259,false);c.text(x+20,603,values[i],values[i].size()>12?1:2,white,259,false);}
}
#include "plus_statistics.inc.hpp"
struct PlusLabel {PlusBox box;std::pair<int,int> marker;std::string id,title,altitude,details;bool selected=false;};
PlusBox plus_selected_box(const View& v){
    auto box=v.settings.selected_card_expanded?PlusBox{24,500,704,180}:PlusBox{24,588,500,92};
    const auto* selected=plus_aircraft(v);if(!selected)return box;
    PositionedAircraft positioned{*selected,0,0};
    if(v.navigation.mode==Mode::local&&v.live.selected_aircraft)positioned=*v.live.selected_aircraft;
    const auto xy=plus_marker(v,positioned);
    // Keep the complete selected symbol and its selection ring clear of the card.
    // The alternative anchor stays below the header and left of the range menu.
    constexpr int margin=40;
    if(xy.first>=box.x-margin&&xy.first<=box.x+box.w+margin&&xy.second>=box.y-margin&&xy.second<=box.y+box.h+margin)box.y=v.navigation.mode==Mode::local?120:76;
    return box;
}
std::vector<PlusLabel> plus_labels(const View& v){
    std::vector<PlusLabel> result;
    if(v.navigation.mode==Mode::tracking&&!plus_map(v))return result;
    const auto& population=plus_radar_population(v);
    const auto* selected=plus_radar_selected(v);const auto card=plus_selected_box(v);
    PlusBox selected_ring{0,0,0,0};
    const std::array<PlusBox,2> obstacles{{selected?card:PlusBox{0,0,0,0},v.navigation.mode==Mode::local?plus_filter_obstacle:PlusBox{0,0,0,0}}};
    auto place=[&](const PositionedAircraft& item){if(!radar_visible_for_filter(v,item.aircraft))return;const auto xy=plus_marker(v,item);if(xy.first<8||xy.first>1272||xy.second<65||xy.second>678)return;
        const bool chosen=selected&&item.aircraft.icao24==selected->icao24;if(!chosen&&(!v.settings.show_aircraft_labels||v.settings.radar_label_mode=="minimal"))return;const bool detailed=v.settings.radar_label_mode=="detailed";const int w=detailed?208:156,h=detailed?66:v.settings.show_label_altitude?44:26;
        if(chosen)selected_ring={xy.first-35,xy.second-35,71,71};
        const std::array<std::pair<int,int>,6> positions{{
            {xy.first+40,xy.second-37},{xy.first-w-40,xy.second-37},
            {xy.first+40,xy.second+20},{xy.first-w-40,xy.second+20},
            {xy.first-w/2,xy.second-h-40},{xy.first-w/2,xy.second+40}}};
        for(const auto p:positions){PlusBox box{p.first,p.second,w,h};if(box.x<4||box.x+box.w>1276||box.y<60||box.y+box.h>682)continue;bool blocked=!chosen&&plus_overlap(box,selected_ring);
            for(const auto& obstacle:obstacles)blocked|=plus_overlap(box,obstacle);for(const auto& label:result)blocked|=plus_overlap(box,label.box);
            if(blocked)continue;result.push_back({box,xy,item.aircraft.icao24,plus_identity(item.aircraft),plus_vertical_mark(item.aircraft)+altitude_value(item.aircraft.altitude_ft,v.settings),detailed?(item.aircraft.type_icao.empty()?"—":item.aircraft.type_icao)+" · "+speed_value(item.aircraft.speed_kt,v.settings):std::string{},chosen});return;
        }
    };
    if(selected&&v.navigation.mode==Mode::tracking){if(selected->position)place({*selected,0,0});}
    else for(const auto& item:population)if(selected&&item.aircraft.icao24==selected->icao24)place(item);
    // Keep Watchlist and special-aircraft labels ahead of ordinary targets.
    for(unsigned priority=0;priority<4;++priority)for(const auto& item:population){
        if(selected&&item.aircraft.icao24==selected->icao24)continue;
        const unsigned rank=detail_watchlisted(v.settings,item.aircraft,false)||detail_watchlisted(v.settings,item.aircraft,true)?0:plus_special(&item.aircraft)?1:personal_interest_matches(item.aircraft,v.settings.interest)?2:3;
        if(rank==priority&&result.size()<48)place(item);
    }
    return result;
}
Position plus_ring_position(Position center,double km,double angle){
    constexpr double rad=3.141592653589793/180;const double lat=center.latitude*rad,lon=center.longitude*rad,d=km/6371.0,bearing=angle*rad;
    const double yy=std::asin(std::sin(lat)*std::cos(d)+std::cos(lat)*std::sin(d)*std::cos(bearing));
    return {yy/rad,std::remainder((lon+std::atan2(std::sin(bearing)*std::sin(d)*std::cos(lat),std::cos(d)-std::sin(lat)*std::sin(yy)))/rad,360.0)};
}
void plus_rings(Canvas& c,const View& v,const MapViewport& viewport){
    if(!v.settings.show_radar_rings||!v.settings.location)return;
    const auto radius=static_cast<unsigned>(v.settings.radius);const std::array<double,3> rings=radius<=10?std::array<double,3>{{2,5,10}}:radius<=25?std::array<double,3>{{5,10,25}}:std::array<double,3>{{10,25,50}};
    for(double km:rings){for(unsigned angle=0;angle<360;angle+=4){const auto a=viewport.project(plus_ring_position(*v.settings.location,km,angle)),b=viewport.project(plus_ring_position(*v.settings.location,km,angle+2));c.clipped_line(a.first,a.second-56,b.first,b.second-56,0,56,1280,664,muted,95,95);}
        const auto top=viewport.project(plus_ring_position(*v.settings.location,km,0));if(top.second>70&&top.second<650)c.text(std::lround(top.first),std::lround(top.second)+4,distance_value(km,v.settings),0,muted,110);
    }
}
void plus_selected_card(Canvas& c,const View& v,const Aircraft& a){
    const auto contact=v.navigation.mode==Mode::tracking?v.live.tracking.record.last_contact:v.live.selected_contact;
    if(!contact||age_warning_due(contact,v.now))return;
    const auto b=plus_selected_box(v);plus_card(c,b,240);const auto image=v.navigation.mode==Mode::tracking?v.live.tracking.image:(v.live.selected_icao24==a.icao24?v.live.image:nullptr);
    const auto distance=plus_distance(v,a);
    if(!v.settings.selected_card_expanded){c.text(b.x+16,b.y+11,plus_identity(a),1,accent,245,false);c.text(b.x+16,b.y+48,(a.type_icao.empty()?"—":a.type_icao)+" · "+(distance?distance_value(*distance,v.settings):"—"),0,muted,260,false);if(image)plus_fit_image(c,image,{b.x+278,b.y+14,206,65});else category_marker(c,b.x+380,b.y+44,27,a,muted,true);return;}
    c.text(b.x+18,b.y+12,plus_identity(a),2,accent,250,false);
    c.text(b.x+18,b.y+57,airline_label(a),0,white,250,false);
    if(image)plus_fit_image(c,image,{b.x+280,b.y+10,400,104});else category_marker(c,b.x+480,b.y+60,30,a,muted,true);
    c.line(b.x+16,b.y+120,b.x+b.w-16,b.y+120,grid);
    const std::array<std::string,4> values{{a.type_icao.empty()?"—":a.type_icao,distance?distance_value(*distance,v.settings):"—",altitude_value(a.altitude_ft,v.settings),speed_value(a.speed_kt,v.settings)}};
    for(int i=0;i<4;++i)c.text(b.x+18+i*169,b.y+139,values[i],0,white,160,false);

}
struct PlusMapBackdrop {std::weak_ptr<const MapFrame> map;std::weak_ptr<const RainRadarFrame> rain;const Image* image=nullptr;MapViewport viewport;std::string style;unsigned opacity=0;bool weather=false,fresh=false,soften=false,valid=false,light=false;std::uint16_t* pixels=nullptr;};
PlusMapBackdrop plus_map_backdrop;
void plus_radar_dashboard(Canvas& c,const View& v,const PlusControls& controls,std::uint16_t* cache){
    const auto* map=plus_map(v);const auto* selected=plus_radar_selected(v);const auto viewport=map?plus_current_viewport(v,*map):MapViewport{};
    const bool weather=v.navigation.mode==Mode::local&&v.settings.rain_radar_enabled;
    const bool fresh=weather&&v.live.rain_radar&&v.live.rain_radar->covers(viewport,v.utc);
    bool backdrop_same=false;
    if(map&&map->image){const bool soften=v.settings.map_style=="osm"||map->fallback;auto& saved=plus_map_backdrop;
        const bool same=cache&&saved.valid&&saved.light==c.light&&saved.pixels==cache&&saved.map.lock().get()==map&&saved.image==map->image.get()&&saved.style==v.settings.map_style&&saved.soften==soften&&saved.viewport.left==viewport.left&&saved.viewport.top==viewport.top&&saved.viewport.source_width==viewport.source_width&&saved.viewport.source_height==viewport.source_height&&saved.viewport.zoom==viewport.zoom&&saved.weather==weather&&saved.fresh==fresh&&saved.rain.lock()==v.live.rain_radar&&saved.opacity==v.settings.rain_radar_opacity;
        backdrop_same=same;
        if(same)std::copy(cache,cache+1280*720,c.pixels);
        else{c.map_image(*map,viewport,soften,carto_brightness(v.settings.map_style));if(cache){std::copy(c.pixels,c.pixels+1280*720,cache);saved.map=v.navigation.mode==Mode::tracking?v.live.tracking.map:v.live.radar_map;saved.image=map->image.get();saved.viewport=viewport;saved.style=v.settings.map_style;saved.soften=soften;saved.valid=true;saved.light=c.light;saved.pixels=cache;}}
    }
    else c.text(640,280,"Waiting for map",1,muted,700);
    Canvas overlay=c;if(map&&map->image&&dark_map_style(v.settings.map_style)&&!map->fallback)overlay.light=false;
    const auto rain=paint_rain_radar(overlay,v,viewport,!backdrop_same);
    if(cache&&map&&map->image&&!backdrop_same){
        std::copy(c.pixels,c.pixels+1280*720,cache);auto& saved=plus_map_backdrop;saved.rain=v.live.rain_radar;saved.opacity=v.settings.rain_radar_opacity;saved.weather=weather;saved.fresh=fresh;
    }
    const auto& population=plus_radar_population(v);
    if(map){
        if(v.navigation.mode==Mode::local&&v.settings.show_radar_runways)draw_radar_runways(overlay,viewport);
        plus_rings(overlay,v,viewport);
        if(v.navigation.mode==Mode::tracking)draw_tracking_trail(overlay,v.live.tracking.trail.get(),viewport,v.now,v.settings.altitude_trail_colors);
        else if(v.settings.show_aircraft_trails){
            draw_plus_aircraft_trails(overlay,v.live.trails.get(),viewport,v.now,v.settings.altitude_trail_colors,false,
                selected?selected->icao24:std::string{},v.settings.altitude_filter.enabled||v.navigation.radar_filter!=RadarQuickFilter::all?&population:nullptr,
                v.navigation.radar_filter,&v.settings.interest);
            if(v.radar_motion)for(const auto& a:population){
                if(!radar_visible_for_filter(v,a.aircraft))continue;
                if(const auto trail=v.radar_motion->predicted_trail(a.aircraft))
                    draw_predicted_radar_trail(overlay,viewport,*trail,v.settings.altitude_trail_colors);
            }
        }
        if(v.settings.show_airports&&v.live.airports)for(const auto& airport:*v.live.airports)if(airport_enabled(v.settings,airport.type)){const auto xy=viewport.project(airport.position);if(xy.first>22&&xy.first<1258&&xy.second>78&&xy.second<666)airport_symbol(overlay,std::lround(xy.first),std::lround(xy.second),40,airport.type,!airport.iata.empty());}
    }
    auto draw_marker=[&](const PositionedAircraft& item,bool chosen){if(!radar_visible_for_filter(v,item.aircraft))return;const auto xy=plus_marker(v,item);if(xy.first<8||xy.first>1272||xy.second<64||xy.second>680)return;
        const auto color=chosen?accent:white;
        if(chosen)radar_focus_ring(overlay,xy.first,xy.second,29);
        if(v.settings.radar_symbol_style=="generic")plane_marker(overlay,xy.first,xy.second,22,item.aircraft.heading_degrees,color);else category_marker(overlay,xy.first,xy.second,22,item.aircraft,color,true);
        radar_estimate_dot(overlay,v,item.aircraft,xy.first,xy.second,20,5);
    };
    for(const auto& item:population)if(!selected||item.aircraft.icao24!=selected->icao24)draw_marker(item,false);
    if(selected&&v.navigation.mode==Mode::tracking){if(map&&selected->position)draw_marker({*selected,0,0},true);}
    else for(const auto& item:population)if(selected&&item.aircraft.icao24==selected->icao24)draw_marker(item,true);
    const auto labels=plus_labels(v);
    for(auto it=labels.rbegin();it!=labels.rend();++it){
        const auto& label=*it;const auto b=label.box;
        if(label.selected){
            const int anchor=std::clamp(label.marker.second,b.y+5,b.y+20);
            radar_focus_leader(c,label.marker.first,label.marker.second,34,b.x+b.w/2,anchor);
            if(b.h>26)plus_card(c,b,245);
            radar_focus_label(c,b.x,b.y,b.w,26);
        }else plus_card(c,b,230);
        c.text(b.x+8,b.y+3,label.title,0,label.selected?radar_focus_white:white,b.w-16,false);
        if(v.settings.show_label_altitude||!label.details.empty())c.text(b.x+8,b.y+(label.selected?26:23),label.altitude,0,muted,b.w-16,false);
        if(!label.details.empty())c.text(b.x+8,b.y+46,label.details,0,muted,b.w-16,false);
    }
    if(selected)plus_selected_card(c,v,*selected);
    if(v.navigation.mode==Mode::local)
        for(unsigned i=0;i<radar_filters.size();++i)
            draw_radar_filter_button(c,plus_filter_option(i),radar_filter_label(radar_filters[i],c.german),v.navigation.radar_filter==radar_filters[i]);
    if(v.navigation.mode==Mode::local&&v.navigation.radar_filter!=RadarQuickFilter::all&&
       std::none_of(population.begin(),population.end(),[&](const auto& item){
           const auto xy=plus_marker(v,item);
           return xy.first>=8&&xy.first<=1272&&xy.second>=64&&xy.second<=680&&radar_visible_for_filter(v,item.aircraft);
       })){
        plus_card(c,{535,116,210,34});
        c.text(640,123,c.german?"Keine Treffer":"No matches",0,muted,194);
    }
    if(controls.range_menu&&v.navigation.mode==Mode::local){
        for(unsigned i=0;i<plus_radar_ranges.size();++i){
            const auto option=plus_radar_range_option(i);
            plus_card(c,option);
            const bool active=plus_radar_ranges[i]==static_cast<unsigned>(v.settings.radius);
            c.text(option.x+option.w/2,option.y+12,plus_radar_range_text(plus_radar_ranges[i],v.settings),0,active?accent:white,option.w-16);
        }
    }
    c.rect(0,686,1280,34,background);
    if(map)c.text(1024,697,map->attribution,0,muted,440);
    if(!rain.empty())c.text(782,697,rain,0,muted,191);
    plus_feed_status(c,v,28,696,505);
}
}
