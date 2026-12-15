namespace {
const char* track_text(const Canvas& c,const char* de,const char* en){return c.german?de:en;}
std::string track_route_name(const TrackingSnapshot& tracking){
    if(!tracking.route)return "—";
    const auto& r=*tracking.route;
    return plus_route_code(r.origin_iata,r.origin)+" > "+plus_route_code(r.destination_iata,r.destination);
}
std::string track_status(const Canvas& c,const View& v,bool compact=false){
    const auto& r=v.live.tracking.record;
    if(r.state==TrackingState::landed)return track_text(c,"Gelandet","Landed");
    if(r.last_contact&&v.now>=*r.last_contact){
        const bool stale=r.state==TrackingState::stale||age_warning_due(r.last_contact,v.now);
        if(compact)return std::string(stale?track_text(c,"Zuletzt ","Last "):"ADS-B ")+std::to_string((v.now-*r.last_contact)/1000)+" s";
        return std::string(stale?track_text(c,"Zuletzt gesehen vor ","Last seen "):track_text(c,"ADS-B · Signal vor ","ADS-B · Signal "))+
            std::to_string((v.now-*r.last_contact)/1000)+track_text(c," s"," s ago");
    }
    return track_text(c,"Flugsuche läuft","Searching for flight");
}
std::optional<PlusRouteEstimate> tracking_route_estimate(const TrackingSnapshot& t,Millis now){
    const auto& r=t.record;
    if(!t.route_metrics||!t.remaining_km||!r.last||!r.last_contact||
       now<*r.last_contact||now-*r.last_contact>=60000)return {};
    const auto& a=*r.last;
    if(!a.position_age_reference||now<*a.position_age_reference||
       double(now-*a.position_age_reference)+a.position_seen_seconds.value_or(0)*1000>=60000)return {};
    const auto progress=t.route_metrics->progress;
    const auto percent=std::min(*t.remaining_km>0?99u:100u,unsigned(std::lround(progress*100)));
    return PlusRouteEstimate{*t.remaining_km,progress,percent};
}
void tracking_map_switch(Canvas& c,bool near){
    const bool plus=c.width==1280,mini=c.width==800;
    const int x=plus?904:mini?212:74,y=plus?85:mini?145:67,w=plus?174:mini?188:106,h=plus?48:mini?44:29;
    const char* labels[]={track_text(c,"Gesamtroute","Full route"),track_text(c,"Umgebung","Nearby map")};
    for(int i=0;i<2;++i){
        const bool active=bool(i)==near;
        if(!mini)plus_card(c,{x+i*w,y,w-4,h});
        if(active)c.rect(x+i*w+6,y+h-5,w-16,2,accent);
        c.text(x+i*w+w/2-2,y+(mini||plus?12:5),labels[i],mini||plus?0:4,active?accent:white,w-14);
    }
}
void mini_tracking_basemap(Canvas& c,const Image& image,double left,double top,double width,double height){
    const auto base=c.color(background);
    const unsigned br=((base>>11)&31)*255/31,bg=((base>>5)&63)*255/63,bb=(base&31)*255/31;
    const int first_x=std::max(0,int(std::ceil(left))),last_x=std::min(800,int(left+width));
    const auto source_x=[&](int x){return std::min(image.width-1,unsigned((x-left)*image.width/width));};
    const bool cached=last_x-first_x<=int(image_columns.size());
    if(cached)for(int x=first_x;x<last_x;++x)image_columns[x-first_x]=source_x(x);
    const auto smooth=[](double f){f=std::clamp(f,0.,1.);return f*f*(3-2*f);};
    for(int y=std::max(0,int(std::ceil(top)));y<std::min(800,int(top+height));++y){
        const unsigned strength=std::lround((c.light?177:224)*smooth((y-154)/130.)*smooth((714-y)/150.));
        if(!strength)continue;
        const int dy=2*y+1-800;
        const int half=int(std::sqrt(800*800-dy*dy));
        const int start=std::max(first_x,(801-half)/2),end=std::min(last_x,(801+half)/2);
        const auto row=std::min(image.height-1,unsigned((y-top)*image.height/height));
        for(int x=start;x<end;++x){
            const auto p=image.pixels[row*image.width+(cached?image_columns[x-first_x]:source_x(x))];
            if(!(p&255)||p==0x10272bffu)continue;
            const unsigned r=p>>24,g=(p>>16)&255,b=(p>>8)&255,lum=(54*r+183*g+19*b)/256;
            const auto mix=[strength](unsigned ink,unsigned paper){return (ink*strength+paper*(255-strength))/255;};
            const auto red=c.light?(r+2*lum)/3:12+lum/7+r/19;
            const auto green=c.light?(g+2*lum)/3:29+lum/7+g/16;
            const auto blue=c.light?(b+2*lum)/3:32+lum/7+b/15;
            c.pixels[y*800+x]=rgb(mix(red,br),mix(green,bg),mix(blue,bb));
        }
    }
}
void tracking_map_panel(Canvas& c,const View& v,PlusBox b,const RouteOverviewSnapshot& overview,bool near,
                        const std::optional<PlusRouteEstimate>& estimate){
    const auto& tracking=v.live.tracking;const auto& a=overview.aircraft;
    const auto* map=near?tracking.map.get():overview.map.get();
    const bool micro=c.width==360,mini=c.width==800;
    const auto features=mini?PlusBox{0,206,800,407}:b;
    if(!micro&&!mini)c.rect(b.x,b.y,b.w,b.h,rgb(15,37,41));
    if(!map||!map->image||!map->viewport.width||!map->viewport.height){
        c.text(b.x+b.w/2,b.y+b.h/2-14,near||overview.route?track_text(c,"Karte wird geladen","Loading map"):track_text(c,"Route noch unbekannt","Route not yet known"),c.width==360?0:1,muted,b.w-32);
        return;
    }
    const auto& viewport=map->viewport;const auto& image=*map->image;
    // Preserve projected proportions. The near view crops around the aircraft;
    // the full view fits both endpoints in the display.
    const double sx=double(b.w)/viewport.width,sy=double(b.h)/viewport.height;
    const double scale=near?std::max(sx,sy):std::min(sx,sy);
    const double left=b.x+(b.w-viewport.width*scale)/2,top=b.y+(b.h-viewport.height*scale)/2;
    if(micro)draw_round_map_backdrop(c,v.settings,map,true);
    else if(mini)mini_tracking_basemap(c,image,left,top,viewport.width*scale,viewport.height*scale);
    else{
        const bool adjust=c.light&&(map->fallback||map->attribution.find("CARTO")==std::string::npos);
        const int x0=std::max(b.x,int(std::ceil(left))),x1=std::min(b.x+b.w,int(left+viewport.width*scale));
        const auto source_column=[&](int x){return std::min(image.width-1,unsigned((x-left)*image.width/(viewport.width*scale)));};
        const bool mapped=x1-x0<=int(image_columns.size());
        if(mapped)for(int x=x0;x<x1;++x)image_columns[x-x0]=source_column(x);
        for(int y=std::max(b.y,int(std::ceil(top)));y<std::min(b.y+b.h,int(top+viewport.height*scale));++y){
            const auto row=std::min(image.height-1,unsigned((y-top)*image.height/(viewport.height*scale)));
            for(int x=x0;x<x1;++x){
                const auto pixel=image.pixels[row*image.width+(mapped?image_columns[x-x0]:source_column(x))];
                const unsigned r=pixel>>24,g=(pixel>>16)&255,bl=(pixel>>8)&255;
                c.pixel_raw(x,y,adjust?light_map_color(r,g,bl):rgb(r,g,bl));
            }
        }
    }
    auto project=[&](Position point){const auto p=viewport.project(point);return std::pair<double,double>{left+p.first*scale,top+p.second*scale};};
    auto inside=[&](const auto& p,int pad){
        if(micro)return p.second>=133&&p.second<=250&&std::hypot(p.first-180,p.second-180)<160-pad;
        if(mini)return p.second>=features.y+pad&&p.second<=features.y+features.h-pad&&
            std::hypot(p.first-400,p.second-400)<396-pad;
        return p.first>=b.x+pad&&p.first<b.x+b.w-pad&&p.second>=b.y+pad&&p.second<b.y+b.h-pad;
    };
    if(!near&&overview.route){
        const auto& r=*overview.route;
        const auto geometry=great_circle_route(r);
        if(geometry){
            const double done=estimate?estimate->progress*(geometry->points.size()-1):0;
            std::vector<PlusRouteStroke> strokes;strokes.reserve(geometry->points.size()*2);double dash=0;
            for(unsigned i=1;i<geometry->points.size();++i){
                const auto p=project(geometry->points[i-1]),q=project(geometry->points[i]);
                const double dx=q.first-p.first,dy=q.second-p.second;
                if(std::abs(dx)>b.w*.85)continue;
                const double fraction=std::clamp(done-(i-1),0.,1.);
                if(fraction>0)plus_route_segment(strokes,features,p.first,p.second,dx*fraction,dy*fraction,true,dash);
                if(fraction<1)plus_route_segment(strokes,features,p.first+dx*fraction,p.second+dy*fraction,dx*(1-fraction),dy*(1-fraction),false,dash);
            }
            plus_route_strokes(c,features,strokes);
        }
        const std::pair<Position,std::string> endpoints[]={{r.origin_position,plus_route_code(r.origin_iata,r.origin)},{r.destination_position,plus_route_code(r.destination_iata,r.destination)}};
        for(unsigned i=0;i<2;++i)if(valid_position(endpoints[i].first)){
            const auto p=project(endpoints[i].first);
            if(!inside(p,5))continue;
            const int x=std::lround(p.first),y=std::lround(p.second),w=micro?42:65,h=micro?18:25;
            if(mini){
                const auto aircraft=a.position&&valid_position(*a.position)?project(*a.position):std::pair<double,double>{-100,-100};
                const bool close=std::hypot(aircraft.first-x,aircraft.second-y)<46;
                // Keep the airport ring visible if the aircraft is at the threshold.
                if(close){
                    const int offset=aircraft.second<=y?32:-32;
                    c.line(x,y,x,y+offset,muted,160);
                    c.circle(x,y+offset,5,background,true);c.circle(x,y+offset,5,accent);
                }else{
                    c.circle(x,y,6,background,true);c.circle(x,y,6,accent);
                }
                const int label_x=std::clamp(x,50,750);
                const int label_y=std::clamp(close?(aircraft.second<=y?y+41:y-61):(i==0?y+13:y-35),211,580);
                for(const int offset:{-1,1}){
                    c.text(label_x+offset,label_y,endpoints[i].second,0,background,100);
                    c.text(label_x,label_y+offset,endpoints[i].second,0,background,100);
                }
                c.text(label_x,label_y,endpoints[i].second,0,white,100);
                continue;
            }
            c.circle(x,y,micro?4:6,background,true);c.circle(x,y,micro?4:6,accent);
            const int label_x=std::clamp(x-w/2,b.x+4,b.x+b.w-w-4);
            const int label_y=std::clamp(y+(i==0?8:-h-8),b.y+3,b.y+b.h-h-22);
            c.rect(label_x,label_y,w,h,background);c.text(label_x+w/2,label_y+2,endpoints[i].second,micro?4:0,white,w-4);
        }
    }
    if(near&&v.settings.show_aircraft_trails&&tracking.trail){
        const auto& trail=*tracking.trail;
        for(unsigned i=1;i<trail.count;++i){
            const auto& p=trail.point(i-1);const auto& q=trail.point(i);
            if(q.starts_segment()||p.at>=q.at||q.at>v.now||v.now-p.at>=tracking_trail_lifetime)continue;
            const auto start=project(p.position()),end=project(q.position());
            if(std::abs(start.first-end.first)>b.w)continue;
            for(int d=-1;d<=1;++d)c.clipped_line(start.first-features.x,start.second-features.y+d,end.first-features.x,end.second-features.y+d,features.x,features.y,features.w,features.h,trail_color(q,v.settings.altitude_trail_colors),255,255);
        }
    }
    if(near&&v.settings.tracking_show_other_aircraft&&tracking.map_aircraft&&tracking.map_aircraft_contact&&
       v.now>=*tracking.map_aircraft_contact&&v.now-*tracking.map_aircraft_contact<90000)
        for(const auto& neighbor:*tracking.map_aircraft)if(neighbor.aircraft.icao24!=a.icao24&&neighbor.aircraft.position&&!neighbor.aircraft.on_ground.value_or(false)){
            const auto p=project(*neighbor.aircraft.position);if(inside(p,18))plane_marker(c,p.first,p.second,micro?9:14,neighbor.aircraft.heading_degrees,white);
        }
    if(a.position&&valid_position(*a.position)){
        const auto p=project(*a.position);const int radius=micro?12:24;
        if(inside(p,radius+7)){
            const int x=std::lround(p.first),y=std::lround(p.second);
            radar_focus_ring(c,x,y,radius);
            const auto color=special(a,v.settings)?rgb(255,138,0):accent;
            if(v.settings.radar_symbol_style!="generic")category_marker(c,x,y,micro?9:17,a,color,true);
            else if(a.heading_degrees)plane_marker(c,x,y,micro?9:17,a.heading_degrees,color);
            else c.circle(x,y,micro?3:5,color,true);
            const auto id=plus_identity(a);const int w=std::clamp(c.text_width(id,micro?4:0)+14,42,128),h=micro?19:25;
            const int label_x=std::clamp(x+radius+12,b.x+3,b.x+b.w-w-3);
            const int label_y=std::clamp(y-h/2,b.y+2,b.y+b.h-h-22);
            if(!mini&&label_x>x+radius+6){radar_focus_leader(c,x,y,radius+5,label_x+w/2,label_y+h/2);radar_focus_label(c,label_x,label_y,w,h);c.text(label_x+w/2,label_y+3,id,micro?4:0,radar_focus_white,w-8);}
        }
    }
    if(micro&&map->loaded&&!map->attribution.empty()){
        const auto credits=wrapped(c,map->attribution,4,204);
        const int top_credit=323-(int(credits.size())-1)*12;
        for(unsigned i=0;i<credits.size();++i)c.text(180,top_credit+int(i)*12,credits[i],4,muted,204);
    }else if(mini&&!map->attribution.empty()){
        const auto credits=wrapped(c,map->attribution,4,440);
        const int top_credit=715-int(credits.size())*13;
        for(unsigned i=0;i<credits.size();++i)c.text(400,top_credit+int(i)*13,credits[i],4,muted,440);
    }else if(!micro&&!map->attribution.empty()){
        const auto credits=wrapped(c,map->attribution,4,b.w-12);
        const int top_credit=b.y+b.h-int(credits.size())*15-2;
        c.rect(b.x,top_credit,b.w,b.y+b.h-top_credit,background);
        for(unsigned i=0;i<credits.size();++i)c.text(b.x+b.w/2,top_credit+int(i)*15,credits[i],4,muted,b.w-10);
    }
    if(!map->loaded)c.text(b.x+b.w/2,micro?179:mini?211:b.y+5,map->loading?track_text(c,"Karte wird geladen","Loading map"):track_text(c,"Karte nicht verfügbar","Map unavailable"),4,muted,b.w-10);
}
void tracking_airport_names(Canvas& c,const Route& route){
    const std::string* names[]={&route.origin_name,&route.destination_name};
    for(unsigned i=0;i<2;++i){
        const auto rows=wrapped(c,*names[i],4,137);
        for(unsigned row=0;row<std::min<std::size_t>(rows.size(),3);++row)
            c.text(i==0?101:259,102+int(row)*13,rows[row],4,white,137);
    }
}
std::string track_wind(const Canvas& c,const WeatherSnapshot& w,const Settings& s){
    if(!w.wind_direction)return plus_weather_wind(w.wind_kmh,s);
    const unsigned direction=unsigned(std::lround(*w.wind_direction))%360;
    const char* headings[]={"N","NE","E","SE","S","SW","W","NW"};
    return plus_weather_wind(w.wind_kmh,s)+track_text(c," · aus "," · from ")+headings[((direction+22)/45)%8];
}
void tracking_destination_screen(Canvas& c,const View& v){
    const bool plus=c.width==1280,mini=c.width==800;
    const int cx=c.width/2;
    const auto* airport=v.live.tracking.destination.get();const auto* w=v.live.weather.get();
    const bool matches=airport&&w&&distance_km(airport->position,w->location)<=.1;
    const bool has_weather=matches&&w->available;
    if(!airport){c.text(cx,plus?310:mini?350:161,track_text(c,"Zielflughafen noch unbekannt","Destination not yet known"),plus||mini?2:0,muted,plus?1100:mini?570:280);return;}
    const auto code=airport->iata.empty()?airport->icao:airport->iata;
    const auto name=airport->name.empty()?code:airport->name;
    const auto time=has_weather?plus_local_time(v.utc,w->timezone):"—";
    if(plus){
        c.text(30,76,code,3,accent,160,false);c.line(185,78,185,144,grid);
        c.text(210,79,name,2,white,1025,false);
        c.text(212,121,track_text(c,"Zielflughafen · Ortszeit ","Destination airport · Local time ")+time,0,muted,1025,false);
    }else{
        c.text(cx,mini?78:44,code,mini?3:2,accent,mini?530:240);
        c.text(cx,mini?148:88,name,mini?1:0,white,mini?615:280);
        c.text(cx,mini?188:110,track_text(c,"Ortszeit ","Local time ")+time,mini?0:4,muted,mini?500:235);
    }
    if(!has_weather){
        const auto message=v.setup_connected?track_text(c,"Zielwetter wird geladen","Loading destination weather"):track_text(c,"Zielwetter offline","Destination weather offline");
        c.text(cx,plus?280:mini?337:161,message,plus||mini?1:0,muted,plus?1080:mini?580:280);
        if(matches&&!w->status.empty())c.text(cx,plus?328:mini?385:192,w->status,plus||mini?0:4,muted,plus?1080:mini?580:270);
        return;
    }
    const bool stale=w->valid_at&&v.utc>w->valid_at&&v.utc-w->valid_at>60*int(v.settings.weather_update_minutes)*2;
    const std::string weather_age=(!v.setup_connected?track_text(c,"Offline · ","Offline · "):stale?track_text(c,"Ältere Werte · ","Older values · "):"")+plus_local_time(w->updated,w->timezone);
    const auto chance=weather_next_hour(*w,v.utc);
    const auto visibility=w->visibility_m?distance_value(*w->visibility_m/1000,v.settings):"—";
    const std::array<std::string,4> values{{track_wind(c,*w,v.settings),visibility,plus_weather_number(w->cloud_cover," %"),plus_weather_number(chance.probability," %")}};
    const char* labels[]={track_text(c,"Wind","Wind"),track_text(c,"Sicht","Visibility"),track_text(c,"Bewölkung","Cloud cover"),track_text(c,"Regenrisiko","Rain chance")};
    if(plus){
        plus_card(c,{24,157,1232,140});plus_weather_icon(c,104,224,49,w->code,w->day);
        c.text(185,175,plus_temperature(w->temperature,v.settings),3,white,355,false);
        c.text(187,244,weather_description(w->code,w->day),1,muted,630,false);
        c.text(824,191,track_text(c,"Modellwetter · ","Model weather · ")+weather_age,0,stale?accent:muted,405,false);
        for(int i=0;i<4;++i){const int x=24+i*311;plus_card(c,{x,309,299,84});c.text(x+16,320,labels[i],0,muted,267,false);c.text(x+16,347,values[i],1,white,267,false);}
        plus_card(c,{24,408,1232,224});
        c.text(42,418,track_text(c,"Nächste 6 Stunden · Ortszeit","Next 6 hours · Local time"),1,accent,1180,false);
    }else{
        plus_weather_icon(c,mini?270:120,mini?300:151,mini?57:24,w->code,w->day);
        c.text(mini?480:226,mini?264:130,plus_temperature(w->temperature,v.settings),mini?3:2,white,mini?300:145);
        c.text(cx,mini?373:190,weather_description(w->code,w->day),mini?1:0,muted,mini?550:275);
        if(mini){
            for(int i=0;i<4;++i){const int x=101+i*152;c.text(x+71,427,labels[i],0,muted,146);c.text(x+71,458,values[i],0,white,146);}
            c.text(cx,516,track_text(c,"Nächste 4 Stunden","Next 4 hours"),1,accent,590);
        }else{
            c.text(111,215,values[0],4,white,142);c.text(252,215,values[1]+track_text(c," Sicht"," vis."),4,white,125);
            c.text(cx,241,track_text(c,"Nächste Stunden","Next hours"),4,accent,262);
        }
    }
    const auto& hours=w->hours.empty()?w->hourly:w->hours;
    const unsigned limit=plus?6:mini?4:3;
    const int x=plus?34:mini?110:67,step=plus?202:mini?145:75;
    unsigned shown=0;
    for(const auto& hour:hours){
        if(hour.at<=v.utc)continue;
        if(shown>=limit)break;
        const int col=x+int(shown)*step,center=col+step/2;
        if(shown&&plus)c.line(col,461,col,616,grid);
        c.text(center,plus?468:mini?554:259,plus_local_time(hour.at,w->timezone),plus||mini?0:4,white,step-4);
        plus_weather_icon(c,center,plus?515:mini?590:280,plus?23:mini?17:9,hour.code,hour.day);
        c.text(center,plus?553:mini?620:287,plus_temperature(hour.temperature,v.settings),plus?1:mini?0:4,white,step-4);
        if(plus||mini)c.text(center,plus?589:647,plus_weather_number(hour.precipitation," %"),0,muted,step-4);
        ++shown;
    }
    if(plus)c.text(24,640,"Open-Meteo · CC BY 4.0",4,muted,500,false);
    else if(mini)c.text(cx,673,"Open-Meteo · "+weather_age,4,muted,535);
    else c.text(cx,330,"Open-Meteo",4,muted,163);
}
void render_tracking(Canvas& c,const View& v,bool near,std::optional<PlusAirlineTarget>* airline_target){
    const auto& t=v.live.tracking;const auto& r=t.record;
    const bool plus=c.width==1280,mini=c.width==800;
    const bool micro_map=!plus&&!mini&&v.navigation.page==1&&r.last&&r.candidates.empty();
    const int center=c.width/2;
    if(plus){
        plus_brand_header(c,track_text(c,"FLUG VERFOLGEN","TRACK A FLIGHT"));
        c.text(826,20,r.requested,1,white,170,false);
        c.text(995,24,track_status(c,v),4,muted,185,false);
        for(int y:{19,30,41})c.circle(1204,y,3,white,true);
        c.line(24,58,1256,58,grid);
    }else if(!micro_map&&!(mini&&v.navigation.page==1&&r.last&&r.candidates.empty())){
        c.text(center,mini?39:22,r.requested+" · "+track_status(c,v,!mini),4,muted,mini?520:166);
    }
    if(!r.candidates.empty()||!r.last){
        c.text(center,plus?208:mini?234:112,r.requested,plus||mini?3:2,accent,plus?1100:mini?530:265);
        if(!r.candidates.empty()){
            const auto& a=r.candidates[v.candidate_index%r.candidates.size()];
            c.text(center,plus?310:mini?346:170,plus_identity(a)+" · "+a.registration,plus||mini?2:0,white,plus?1050:mini?575:272);
            c.text(center,plus?401:mini?445:224,track_text(c,"Tippen zum Wählen · Hoch oder runter für weitere","Tap to select · Swipe up or down for more"),plus||mini?1:4,muted,plus?1100:mini?600:276);
        }else c.text(center,plus?315:mini?343:168,track_status(c,v),plus||mini?2:0,white,plus?1080:mini?580:270);
        if(r.candidates.empty()&&!v.setup_connected)c.text(center,plus?379:mini?416:206,track_text(c,"Warte auf WLAN","Waiting for Wi-Fi"),plus||mini?0:4,muted,plus?920:mini?520:258);
    }else if(v.navigation.page==2)tracking_destination_screen(c,v);
    else{
        const auto& a=*r.last;
        const auto estimate=tracking_route_estimate(t,v.now);
        const auto progress=estimate?std::to_string(estimate->percent)+" %":"—";
        const auto remaining=t.remaining_km?distance_value(*t.remaining_km,v.settings):"—";
        const bool last_known=t.remaining_km&&!estimate;
        const auto remaining_label=last_known?track_text(c,"Letzte Restdistanz","Last known distance"):track_text(c,"Restdistanz","Remaining distance");
        const auto route=track_route_name(t);
        if(v.navigation.page==1){
            RouteOverviewSnapshot overview;
            overview.aircraft=a;overview.route=t.route;
            const auto& prepared=v.live.route_overview;
            if(prepared.flight==r.requested&&prepared.aircraft.icao24==a.icao24&&prepared.route&&t.route&&
               prepared.route->origin==t.route->origin&&prepared.route->destination==t.route->destination&&
               distance_km(prepared.route->origin_position,t.route->origin_position)<.001&&
               distance_km(prepared.route->destination_position,t.route->destination_position)<.001)overview.map=prepared.map;
            const auto distance=t.route?distance_value(distance_km(t.route->origin_position,t.route->destination_position),v.settings):"—";
            if(micro_map){
                tracking_map_panel(c,v,{0,0,360,360},overview,near,estimate);
                c.text(center,22,r.requested+" · "+track_status(c,v,true),4,muted,166);
                if(t.route)tracking_airport_names(c,*t.route);
            }
            if(mini){
                tracking_map_panel(c,v,{0,0,800,800},overview,near,estimate);
                c.text(center,39,r.requested+" · "+track_status(c,v),4,muted,520);
            }
            tracking_map_switch(c,near);
            if(plus){
                c.text(24,82,route,2,white,260,false);
                const char* labels[]={track_text(c,"Fortschritt","Progress"),track_text(c,"Gesamtdistanz","Total distance"),last_known?track_text(c,"Zuletzt","Last known"):track_text(c,"Restdistanz","Remaining")};
                const std::string values[]={progress,distance,remaining};
                for(int i=0;i<3;++i){const int x=308+i*192;c.line(x-14,84,x-14,131,grid);c.text(x,81,labels[i],4,muted,174,false);c.text(x,104,values[i],1,white,174,false);}
                tracking_map_panel(c,v,{24,147,1232,476},overview,near,estimate);
                c.text(24,633,near?track_text(c,"ADS-B-Flugspur","ADS-B trail"):track_text(c,"Hell: zurückgelegt   ·   Gestrichelt: verbleibende Route   ·   Fortschritt geschätzt (Großkreis)","Light: completed   ·   Dashed: remaining route   ·   Progress estimated (great circle)"),0,muted,1210,false);
            }else{
                c.text(center,mini?90:42,route,mini?2:0,white,mini?540:220);
                const auto route_distance=last_known?remaining+track_text(c," · zuletzt"," · last known"):
                    progress+" · "+remaining+" "+track_text(c,"verbleibend","remaining");
                c.text(center,mini?632:262,route_distance,mini?1:4,white,mini?520:260);
                c.text(center,mini?670:282,near?track_text(c,"ADS-B-Flugspur","ADS-B trail"):track_text(c,"Gesamt ","Total ")+distance+track_text(c," · geschätzt"," · estimated"),4,muted,mini?500:225);
            }
        }else if(plus){
            const auto name=airline_label(a),partner=plus_airline_partner(c,a);
            const int left=plus_airline_left(a);
            const int name_width=plus_airline_width(c,name,left,plus_tracking_airline_right);
            const int arrow=left+name_width+12;
            c.text(24,72,plus_identity(a),2,white,320,false);
            c.text_scaled(left,76,name,1,accent,plus_tracking_airline_right-left,plus_airline_scale,false);
            c.line(arrow,80,arrow+7,87,muted);c.line(arrow+7,87,arrow,94,muted);
            if(!partner.empty())c.text(left,110,partner,0,muted,plus_tracking_partner_width,false);
            const auto phase=flight_phase(a);
            if(phase!=FlightPhase::unknown){
                const auto label=flight_phase_label(phase);
                const int partner_width=std::min(plus_tracking_partner_width,c.text_width(partner,0));
                const int x=plus_airline_touch_right(left,name_width,partner_width)+12;
                const int width=std::min(1256-x,c.text_width(label,0)+28);
                constexpr int top=72,height=32,radius=8;
                for(int y=0;y<height;++y){
                    const int dy=std::max({radius-y,0,y-(height-radius-1)});
                    const int inset=radius-int(std::sqrt(radius*radius-dy*dy));
                    c.line(x+inset,top+y,x+width-1-inset,top+y,accent,30);
                }
                c.text(x+14,79,label,0,accent,width-28,false);
            }
            if(airline_target)*airline_target=plus_airline_target(c,a,true);
            if(t.image)plus_fit_image(c,t.image,{70,132,1140,242});
            else category_marker(c,640,254,78,a,muted,true);
            plus_card(c,{24,388,1232,80});
            if(t.route){
                c.text(48,396,plus_route_code(t.route->origin_iata,t.route->origin),2,white,275,false);
                c.text(49,438,t.route->origin_name,0,muted,265,false);
                c.text(1090,396,plus_route_code(t.route->destination_iata,t.route->destination),2,white,142,false);
                c.text(1091,438,t.route->destination_name,0,muted,143,false);
                c.text(640,398,progress+track_text(c," der Strecke · geschätzt"," of route · estimated"),0,accent,680);
                c.line(334,442,946,442,grid);
                if(estimate){const int x=334+std::lround(612*estimate->progress);c.line(334,442,x,442,accent);plane_marker(c,x,442,13,90,accent,true);}
            }else c.text(640,410,track_text(c,"Route noch unbekannt","Route not yet known"),1,muted,1130);
            const char* labels[]={track_text(c,"Höhe","Altitude"),track_text(c,"Geschwindigkeit","Ground speed"),track_text(c,"Vertikalrate","Vertical speed"),remaining_label};
            const std::string values[]={altitude_value(a.altitude_ft,v.settings),speed_value(a.speed_kt,v.settings),plus_vertical(a,v.settings),remaining};
            Canvas metric=c;metric.light=false;
            for(int i=0;i<4;++i){
                const int x=24+i*311;plus_card(metric,{x,482,299,99},255,true);
                if(i==2)plus_vertical_arrow(metric,x+30,505,plus_vertical_state(a),13,white);
                else plus_small_icon(metric,x+30,505,i==0?3:i==1?4:2,white);
                metric.text(x+58,496,labels[i],0,white,225,false);metric.text(x+17,531,values[i],2,white,266,false);
            }
            c.text(24,613,aircraft_label(a)+" · "+a.type_icao,0,muted,550,false);
            c.text(640,613,a.registration,0,muted,240);
            c.text(1002,613,track_status(c,v),0,muted,245,false);
        }else{
            c.text(center,mini?86:42,plus_identity(a),mini?3:2,white,mini?560:242);
            c.text(center,mini?156:87,airline_label(a),mini?1:0,accent,mini?555:274);
            const auto partner=plus_airline_partner(c,a);
            if(!partner.empty())c.text(center,mini?194:111,partner,4,muted,mini?550:265);
            if(t.image)plus_fit_image(c,t.image,mini?PlusBox{93,220,614,208}:PlusBox{43,129,274,77});
            else category_marker(c,center,mini?320:167,mini?68:27,a,muted,true);
            c.text(center,mini?444:211,route+" · "+progress,mini?1:0,accent,mini?560:278);
            const int x1=mini?253:110,x2=mini?547:250;
            pair(c,x1,mini?485:235,"ALTITUDE",altitude_value(a.altitude_ft,v.settings),mini);
            pair(c,x2,mini?485:235,mini?"SPEED":track_text(c,"Tempo","Speed"),speed_value(a.speed_kt,v.settings),mini);
            if(mini){
                pair(c,x1,574,track_text(c,"Vertikalrate","Vertical speed"),plus_vertical(a,v.settings),true);
                pair(c,x2,574,remaining_label,remaining,true);
                c.text(center,667,aircraft_label(a)+" · "+a.registration,4,muted,548);
            }else c.text(center,284,plus_vertical(a,v.settings)+(last_known?track_text(c," · Zuletzt "," · Last "):track_text(c," · Rest "," · Left "))+remaining,4,muted,245);
        }
    }
    render_tracking_page_dots(c,t,v.navigation.page);
}
}
