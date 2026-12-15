namespace {
std::string round_distance(std::optional<double> km,const Settings& s,unsigned precision=0){return numeric(km,s.imperial?1/1.852:1,s.imperial?"NM":"km",precision);}
std::string round_temperature(std::optional<double> c,const Settings& s){return c?numeric(s.temperature_fahrenheit?*c*1.8+32:*c,1,s.temperature_fahrenheit?"°F":"°C"):"—";}
std::string round_time(std::time_t at,const std::string& zone){std::tm t{};if(!at||!timezone_local_time(zone,at,t))return "—";char b[12];std::strftime(b,sizeof(b),"%H:%M",&t);return b;}
std::string round_prior_date(const std::string& day){int y=0,m=0,d=0;if(std::sscanf(day.c_str(),"%d-%d-%d",&y,&m,&d)!=3||m<1||m>12||d<1)return {};if(--d==0){if(--m==0){m=12;--y;}const unsigned lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};d=lengths[m-1]+(m==2&&y%4==0&&(y%100!=0||y%400==0));}char value[16];std::snprintf(value,sizeof(value),"%04d-%02d-%02d",y,m,d);return value;}
void round_tabbar(LayoutRound& r,const char* const* labels,unsigned count,unsigned selected,double y=.2){for(unsigned i=0;i<count;++i){double x=.15+i*.7/count;r.text(x+.35/count,y,labels[i],r.small(),selected==i?white:muted,.7/count-.015);r.c.line(r.p(x),r.p(y+.09),r.p(x+.7/count-.015),r.p(y+.09),selected==i?accent:grid);}}
struct MiniRouteBox {int left,top,right,bottom;};
MiniRouteBox mini_route_box(const LayoutRound& r,double left,double top,double right,double bottom){
    return {r.p(left),r.p(top),r.p(right),r.p(bottom)};
}
void mini_route_overlay(LayoutRound& r,MiniRouteBox box){
    const auto [x0,y0,x1,y1]=box;
    const int radius=std::min({r.p(.032),(x1-x0-1)/2,(y1-y0-1)/2});
    for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
        const int dx=x-std::clamp(x,x0+radius,x1-1-radius);
        const int dy=y-std::clamp(y,y0+radius,y1-1-radius);
        if(dx*dx+dy*dy<=radius*radius)r.c.pixel_alpha(x,y,background,180);
    }
}
void mini_route_airports(LayoutRound& r,const Route& route,const ObservedRoutePath& path,const MapViewport& view,
                         const std::optional<Position>& aircraft,std::array<MiniRouteBox,3> panels){
    using Point=std::pair<double,double>;
    std::vector<Point> projected;
    projected.reserve(path.points.size());
    for(const auto p:path.points)projected.push_back(view.project(p));
    std::array<MiniRouteBox,6> occupied{};
    std::copy(panels.begin(),panels.end(),occupied.begin());
    unsigned count=panels.size();
    if(aircraft&&valid_position(*aircraft)){
        const auto [x,y]=view.project(*aircraft);
        const int cx=std::lround(x),cy=std::lround(y);
        occupied[count++]={cx-25,cy-25,cx+26,cy+26};
    }
    const auto overlap=[](MiniRouteBox a,MiniRouteBox b){
        return a.left<b.right&&b.left<a.right&&a.top<b.bottom&&b.top<a.bottom;
    };
    const auto clear=[&](MiniRouteBox box){
        const double center=r.n/2.;
        const double dx=std::max(std::abs(box.left-center),std::abs(box.right-center));
        const double dy=std::max(std::abs(box.top-center),std::abs(box.bottom-center));
        if(dx*dx+dy*dy>(center-10)*(center-10))return false;
        for(unsigned i=0;i<count;++i)if(overlap(box,occupied[i]))return false;
        for(unsigned i=1;i<projected.size();++i){
            const auto [x0,y0]=projected[i-1];
            const auto [x1,y1]=projected[i];
            if(std::abs(x1-x0)>=r.n*.8)continue;
            const MiniRouteBox stroke{int(std::floor(std::min(x0,x1)))-7,int(std::floor(std::min(y0,y1)))-7,
                                      int(std::ceil(std::max(x0,x1)))+8,int(std::ceil(std::max(y0,y1)))+8};
            if(overlap(box,stroke))return false;
        }
        return true;
    };
    const auto label=[&](Point marker,const std::string& text){
        if(text.empty())return;
        const int x=std::lround(marker.first),y=std::lround(marker.second);
        const unsigned face=r.small();
        constexpr unsigned scale=120;
        constexpr int line_height=34;
        const auto lines=r.wrap(text,.28);
        if(lines.empty())return;
        const int height=int(lines.size())*line_height+16;
        int width=105;
        for(const auto& line:lines)width=std::max(width,(r.c.text_width(line,face)*int(scale)+99)/100+22);
        constexpr std::array<std::pair<int,int>,8> directions{{{0,-1},{0,1},{1,0},{-1,0},{1,-1},{-1,-1},{1,1},{-1,1}}};
        for(int gap:{15,32,56,90,130})for(const auto& [dx,dy]:directions){
            const int cx=x+dx*(width/2+gap),cy=y+dy*(height/2+gap);
            const MiniRouteBox box{cx-width/2,cy-height/2,cx-width/2+width,cy+height/2};
            if(!clear(box))continue;
            mini_route_overlay(r,box);
            for(unsigned i=0;i<lines.size();++i)
                r.c.text_scaled(cx,box.top+7+int(i)*line_height,lines[i],face,white,width-20,scale);
            occupied[count++]=box;
            return;
        }
    };
    label(projected.front(),!route.origin_name.empty()?route.origin_name:route.origin_iata.empty()?route.origin:route.origin_iata);
    label(projected.back(),!route.destination_name.empty()?route.destination_name:route.destination_iata.empty()?route.destination:route.destination_iata);
}
void round_route(LayoutRound& r,const View& v,const PlusDetailState& s){
    const auto& published=v.live.route_overview;
    const bool same=published.aircraft.icao24==s.aircraft.icao24;
    RouteOverviewSnapshot preview;
    if((!same||!published.route)&&v.live.selected_icao24==s.aircraft.icao24&&
       v.live.selected_route&&route_plausible(*v.live.selected_route,s.aircraft)){
        preview.aircraft=s.aircraft;
        preview.route=v.live.selected_route;
    }
    const auto& frame=preview.route?preview:published;
    const auto* map=same?frame.map.get():nullptr;
    if(!r.mini||(map&&map->loaded))draw_round_map_backdrop(r.c,v.settings,map,true);
    const auto title=[&]{
        r.header(local(r.de,"Route","Route"));
        if(v.navigation.mode==Mode::tracking||!draw_detail_route_track_button(r.c,s.aircraft))
            r.text(.5,r.mini?.127:.16,s.aircraft.callsign,r.small(),muted);
    };
    if(!r.mini)title();
    if((same||preview.route)&&frame.route){
        const auto& route=*frame.route;
        const auto observed=r.mini&&route_plausible(route,s.aircraft)?s.aircraft.position:std::nullopt;
        const auto preview_view=!map?route_viewport(route,r.n,r.n,true,observed):std::nullopt;
        const auto* viewport=map?&map->viewport:preview_view?&*preview_view:nullptr;
        const auto values=round_route_values(frame,s,v.now);
        const auto& m=values.estimate;
        const auto mini_path=r.mini?observed_route_path(route,observed):std::nullopt;
        const auto total_km=mini_path?std::optional<double>{mini_path->travelled_km+mini_path->remaining_km}:values.total_km;
        const auto draw_geometry=[&]{
            if(viewport){
                if(mini_path)draw_mini_route_path(r.c,*mini_path,*viewport);
                if(!r.mini)if(const auto path=great_circle_route(route)){
                    for(unsigned i=1;i<path->points.size();++i){
                        const auto a=viewport->project(path->points[i-1]),b=viewport->project(path->points[i]);
                        if(std::abs(a.first-b.first)<r.n*.8)r.c.line(a.first,a.second,b.first,b.second,accent);
                    }
                }
                for(const auto p:{route.origin_position,route.destination_position}){
                    const auto xy=viewport->project(p);r.c.circle(xy.first,xy.second,r.mini?5:3,white,true);
                }
                if(s.aircraft.position){
                    const auto xy=viewport->project(*s.aircraft.position);
                    aircraft_fallback_symbol(r.c,s.aircraft,xy.first,xy.second,r.mini?18:10,accent);
                }
            }
        };
        if(r.mini){
            draw_geometry();
            const bool extra_credits=map&&map->attribution.find("Stadia")!=std::string::npos;
            const std::array<MiniRouteBox,3> panels{{
                mini_route_box(r,.365,.063,.635,.165),
                mini_route_box(r,.183,.083,.275,.161),
                mini_route_box(r,.16,.727,.84,extra_credits?.978:.945)
            }};
            for(const auto panel:panels)mini_route_overlay(r,panel);
            title();
            if(mini_path&&viewport)mini_route_airports(r,route,*mini_path,*viewport,s.aircraft.position,panels);
        }else{
            r.text(.29,.23,route.origin_iata.empty()?route.origin:route.origin_iata,r.big(),white,.25);
            r.text(.71,.23,route.destination_iata.empty()?route.destination:route.destination_iata,r.big(),white,.25);
            r.text(.29,.36,route.origin_name,r.small(),muted,.3);
            r.text(.71,.36,route.destination_name,r.small(),muted,.3);
            draw_geometry();
        }
        if(!m)r.text(.5,r.mini?.73:.69,local(r.de,"Position veraltet / fehlt","Position stale / unavailable"),r.small(),muted,.68);
        const double field_y=r.mini?.78:.75;
        unsigned percent=m?m->percent:0;
        if(m&&mini_path&&total_km&&*total_km>0)
            percent=std::min(mini_path->remaining_km>=.001?99u:100u,unsigned(std::lround(100*mini_path->travelled_km/ *total_km)));
        r.field(r.mini?.275:.26,field_y,r.mini?local(r.de,"Fortschritt","Progress"):local(r.de,"Idealroute","Ideal route"),m?std::to_string(percent)+" %":"—",.2);
        r.field(.5,field_y,local(r.de,"Reststrecke","Remaining"),m?round_distance(mini_path?mini_path->remaining_km:m->remaining_km,v.settings):"—",.25);
        r.field(r.mini?.725:.74,field_y,local(r.de,"Gesamt","Total"),round_distance(total_km,v.settings),.25);
    }else{
        if(r.mini){
            mini_route_overlay(r,mini_route_box(r,.365,.063,.635,.165));
            mini_route_overlay(r,mini_route_box(r,.183,.083,.275,.161));
            mini_route_overlay(r,mini_route_box(r,.20,.444,.80,.535));
            title();
        }
        r.paragraph(.46,local(r.de,"Route wird geladen / nicht verfügbar","Route loading / unavailable"));
    }
    map_attribution(r,map,(same||preview.route)&&frame.route.has_value(),true);
}
void round_proximity(LayoutRound& r,const View& v,const PlusDetailState& s){
    const auto* map=r.mini?mini_proximity_map(v,s):s.map.get();
    draw_round_map_backdrop(r.c,v.settings,map,false);r.header(local(r.de,"Position & Nähe","Position & proximity"));const auto& a=s.aircraft;if(v.settings.location&&a.position){auto home=*v.settings.location;const unsigned b=bearing_degrees(home,*a.position);if(map){auto h=map->viewport.project(home),p=map->viewport.project(*a.position);r.c.line(h.first,h.second,p.first,p.second,accent);r.c.circle(h.first,h.second,r.mini?8:4,white,true);draw_aircraft_trails(r.c,v.live.trails.get(),map->viewport,v.now,v.settings.altitude_trail_colors,false,a.icao24);aircraft_fallback_symbol(r.c,a,p.first,p.second,r.mini?18:10,accent);}const char* direction[]={"N","NE","E","SE","S","SW","W","NW"};r.field(.35,map&&map->attribution.find("Stadia")!=std::string::npos?.69:.75,local(r.de,"Entfernung","Distance"),round_distance(distance_km(home,*a.position),v.settings,1),.35);r.field(.65,map&&map->attribution.find("Stadia")!=std::string::npos?.69:.75,local(r.de,"Peilung","Bearing"),std::to_string(b)+"° · "+direction[((b+22)/45)%8],.35);auto estimate=proximity_estimate(detail_trail(v.live.trails.get(),a.icao24),home,v.now);r.text(.5,map&&map->attribution.find("Stadia")!=std::string::npos?.8:.86,"Min. "+round_distance(estimate.minimum_km,v.settings,1),r.small(),muted,.65);}else r.paragraph(.45,local(r.de,"Standort oder Position fehlt","Home or aircraft position missing"));map_attribution(r,map,v.settings.location.has_value()&&a.position.has_value());
}
void round_aircraft(LayoutRound& r,const View& v,const PlusDetailState& s){
    const auto& a=s.aircraft;const auto* d=s.catalog.get();
    if(s.kind==DetailKind::route){round_route(r,v,s);return;}if(s.kind==DetailKind::proximity){round_proximity(r,v,s);return;}
    if(s.kind==DetailKind::history){r.header(local(r.de,"Flugverlauf","Flight history"));const char* de[]={"Höhe","Tempo","Steigen"};const char* en[]={"Altitude","Speed","Climb"};round_tabbar(r,r.de?de:en,3,s.tab);history_chart(r,v,s);return;}
    if(s.kind==DetailKind::sources){r.header(local(r.de,"Quellen & Hinweise","Sources & notes"));r.paragraph(.25,s.source_text.empty()?local(r.de,"Keine Quellenangaben im Katalog","No source metadata in catalog"):s.source_text,r.mini?14:9,s.offset);return;}
    if(s.kind==DetailKind::livery){r.header("Livery");r.text(.5,.23,a.registration.empty()?aircraft_display_identity(a):a.registration,r.big(),white);r.text(.5,r.mini?.36:.34,(a.catalog?a.catalog->airline_name:a.airline_icao)+" · "+(a.catalog?a.catalog->aircraft_name:a.type_icao),r.small(),muted,.7);if(s.image)fit_image(r.c,s.image,r.p(.05),r.p(.39),r.p(.9),r.p(.28));else aircraft_fallback_symbol(r.c,a,r.n/2,r.p(.52),r.p(.12));r.text(.5,.75,detail_watchlisted(v.settings,a,false)?local(r.de,"Auf der Watchlist","On watchlist"):local(r.de,"+ Zur Watchlist","+ Add to watchlist"),r.normal(),accent);r.text(.5,.89,local(r.de,"Squawk & Empfang >","Identification >"),r.small(),muted,.65);return;}
    if(s.kind==DetailKind::type||s.kind==DetailKind::airline){r.header(local(r.de,"Airline & Flugzeugtyp","Airline & aircraft type"));const char* de[]={"Airline","Flugzeugtyp"};const char* en[]={"Airline","Aircraft type"};round_tabbar(r,r.de?de:en,2,s.kind==DetailKind::type?1:0,.17);}
    if(s.kind==DetailKind::type){
        r.text(.5,.3,d&&!d->model.empty()?d->manufacturer+" "+d->model:a.catalog?a.catalog->aircraft_name:a.type_icao,r.normal(),white,.68);
        r.text(.5,.38,a.type_icao,r.small(),accent);
        std::string seats=d?d->typical_seats:std::string{};
        if(seats.empty()&&d&&d->seats_min)seats=std::to_string(*d->seats_min)+(d->seats_max?"–"+std::to_string(*d->seats_max):"");
        if(seats.empty())seats="—";
        const bool imperial=v.settings.imperial;
        const auto dimension=[&](std::optional<double> value){
            return numeric(value,imperial?3.28084:1,imperial?"ft":"m",2);
        };
        const auto range=numeric(d?d->range_km:std::nullopt,imperial?.621371:1,imperial?"mi":"km");
        r.field(.34,.46,local(r.de,"Länge","Length"),dimension(d?d->length_m:std::nullopt));
        r.field(.66,.46,local(r.de,"Spannweite","Wingspan"),dimension(d?d->span_m:std::nullopt));
        if(r.mini){
            r.field(.34,.57,local(r.de,"Höhe","Height"),dimension(d?d->height_m:std::nullopt));
            r.field(.66,.57,local(r.de,"Sitze (typisch)","Seats (typical)"),seats);
            r.field(.34,.68,local(r.de,"Reichweite","Range"),range);
            r.field(.66,.68,"MTOW",numeric(d?d->mtow_kg:std::nullopt,imperial?2.20462:.001,imperial?"lb":"t"));
            if(!description_text(s,r.de).empty())r.text(.5,.805,local(r.de,"Beschreibung lesen >","Read description >"),r.small(),accent,.65);
        }else{
            r.field(.34,.65,local(r.de,"Sitze (typisch)","Seats (typical)"),seats);
            r.field(.66,.65,local(r.de,"Reichweite","Range"),range);
        }
        r.text(.5,.91,local(r.de,"Info: Quellen","Info: sources"),r.small(),muted,.5);
        return;
    }
    if(s.kind==DetailKind::airline){const bool known=a.catalog&&!a.catalog->airline_unverified;
        const auto* group=r.mini?displayed_alliance(v.live,a):nullptr;
        if(r.mini&&!group&&s.alliance_parent)group=s.alliance_parent->alliance.get();
        r.fitted_text(.5,group?.27:.3,known?a.catalog->airline_name:local(r.de,"Nicht aufgelöst","Not resolved"),r.big(),white);
        if(group)draw_alliance_badge(r.c,mini_alliance_badge,*group);
        if(r.mini&&d)r.fitted_text(.5,.43,d->full_name,r.small(),muted,.68);r.text(.5,r.mini?.48:.44,d?d->country:std::string{},r.small(),muted);r.text(.5,r.mini?.53:.51,d?d->iata+" · "+d->icao:std::string{},r.small(),muted);r.text(.5,.59,local(r.de,"Lokal heute · unvollständig","Locally today · partial"),r.small(),muted,.75);r.field(.35,.66,local(r.de,"Begegnungen","Encounters"),s.airline_day.available?std::to_string(s.airline_day.encounters):"—");r.field(.65,.66,local(r.de,"Flugzeuge","Aircraft"),s.airline_day.available?std::to_string(s.airline_day.aircraft):"—");if(r.mini&&!description_text(s,r.de).empty())r.text(.5,.765,local(r.de,"Beschreibung lesen >","Read description >"),r.small(),accent,.65);r.text(.5,r.mini?.835:.81,detail_watchlisted(v.settings,a,true)?local(r.de,"Auf der Watchlist","On watchlist"):local(r.de,"+ Zur Watchlist","+ Add to watchlist"),r.normal(),known?accent:muted);r.text(.5,.91,local(r.de,"Info: Quellen","Info: sources"),r.small(),muted);return;}
    if(a.ogn_only()){
        r.header(local(r.de,"Empfang","Reception"));
        r.text(.5,.25,aircraft_source_label(a),r.normal(),accent,.75);
        const auto model=a.ogn_model.empty()?(a.ogn_category==1||a.ogn_category==6||a.ogn_category==7?local(r.de,"Segelflugzeug","Glider"):local(r.de,"Flugzeug","Aircraft")):a.ogn_model;
        r.fitted_text(.5,.41,model,r.normal(),white,.7);
        r.field(.35,.57,local(r.de,"Registrierung","Registration"),a.registration.empty()?"—":a.registration);
        r.field(.65,.57,local(r.de,"Wettbewerb","Competition"),a.ogn_competition.empty()?"—":a.ogn_competition);
        r.field(.5,.72,local(r.de,"Positionsalter","Position age"),age(a.observed_at,v.now));
        if((a.traffic_sources&traffic_ogn)||a.position_source==AircraftSource::ogn)
            r.text(.5,.85,"Open Glider Network · ODbL",r.small(),muted,.7);
        return;
    }
    r.header(local(r.de,"Squawk & Empfang","Identification"));r.text(.5,.25,squawk_text(a.squawk),r.big(),white);r.text(.5,.44,squawk_meaning(a.squawk,r.de),r.small(),accent,.75);std::string hex=valid_icao24(a.icao24)?a.icao24:"—";for(char& ch:hex)if(ch>='a'&&ch<='f')ch-=32;r.text(.5,.52,international_squawk(a.squawk)?local(r.de,"Code allein bestätigt kein Ereignis","Code alone does not confirm an event"):a.squawk?local(r.de,"Keine verifizierte Sonderbedeutung","No verified special meaning"):local(r.de,"Kein Code empfangen","No code received"),r.small(),muted,.76);r.field(.35,.61,"ICAO24",hex);r.field(.65,.61,local(r.de,"Datenquelle","Source"),s.provider.empty()?"—":s.provider);r.field(.35,.74,local(r.de,"Meldung","Message"),age(s.contact,v.now));r.field(.65,.74,local(r.de,"Position","Position"),a.position_seen_seconds&&a.position_age_reference&&v.now>=*a.position_age_reference?numeric(*a.position_seen_seconds+(v.now-*a.position_age_reference)/1000.,1,"s"):"—");r.text(.5,.89,local(r.de,"Info: Bedeutung & Quellen","Info: meaning & sources"),r.small(),muted,.7);
}
}
void render_round_details(Canvas& c,const View& v,const RoundDetails& state){
    if(state.aircraft.kind==DetailKind::alliance){render_alliance_detail(c,v,state.aircraft);return;}
    c.clear(background);c.german=v.settings.language=="de";LayoutRound r{c,c.german,c.size==800,int(c.size)};
    if(state.description_open&&state.aircraft.active()){
        const auto& s=state.aircraft;const bool airline=s.kind==DetailKind::airline;
        r.header(local(r.de,"Beschreibung","Description"));
        const auto name=airline?(s.aircraft.catalog?s.aircraft.catalog->airline_name:s.aircraft.airline_icao):s.catalog?s.catalog->manufacturer+" "+s.catalog->model:s.aircraft.type_icao;
        r.fitted_text(.5,.18,name,r.normal(),white,.66);
        c.line(r.p(.18),r.p(.25),r.p(.82),r.p(.25),grid);
        const auto& lines=state.description_lines;
        const unsigned maximum=lines.size()>description_rows?unsigned(lines.size())-description_rows:0;
        const unsigned first=std::min(state.description_offset,maximum),last=std::min(unsigned(lines.size()),first+description_rows);
        for(unsigned i=first;i<last;++i)c.text(r.p(.16),r.p(.29)+int(i-first)*36,lines[i],r.small(),white,r.p(.68),false);
        if(lines.empty())r.paragraph(.42,local(r.de,"Keine Beschreibung verfügbar","No description available"));
        if(maximum){const int top=r.p(.29),height=36*description_rows,thumb=std::max(24,int(height*description_rows/lines.size()));c.rect(r.p(.865),top,3,height,grid);c.rect(r.p(.865),top+int((height-thumb)*first/maximum),3,thumb,accent);}
        r.text(.5,.825,lines.empty()?"—":std::to_string(first+1)+"–"+std::to_string(last)+" / "+std::to_string(lines.size()),r.small(),muted,.5);
        const int arrow_y=r.p(.885),arrow_size=r.p(.012);
        for(unsigned i=0;i<2;++i){const int x=r.p(i?.65:.35),direction=i?1:-1;const auto ink=(i?first<maximum:first>0)?accent:grid;
            c.line(x-arrow_size,arrow_y-direction*arrow_size/2,x,arrow_y+direction*arrow_size/2,ink);
            c.line(x,arrow_y+direction*arrow_size/2,x+arrow_size,arrow_y-direction*arrow_size/2,ink);}
        return;
    }
    if(state.destination){const auto& a=*state.destination;r.header(local(r.de,"Zielflughafen","Destination"));r.text(.5,.24,a.iata.empty()?a.icao:a.iata,r.big(),white);r.paragraph(.43,a.name,3);r.text(.5,.65,a.icao,r.normal(),accent);r.paragraph(.8,local(r.de,"Nur aus bekannten Routen ermittelt","Based on known routes only"));return;}
    if(state.aircraft_overview){auto nav=v.navigation;nav.page=0;View overview{v.settings,nav,v.live,v.now,false,v.notice};overview.setup_connected=v.setup_connected;render(c,overview);const int x=r.p(.22),y=r.p(.12),radius=r.p(.012);c.line(x+radius,y-radius,x,y,accent);c.line(x,y,x+radius,y+radius,accent);return;}
    if(state.aircraft.active()){round_aircraft(r,v,state.aircraft);return;}
    const auto stats=state.statistics;const bool listing=stats==RoundStatistics::nearby||stats==RoundStatistics::mix||stats==RoundStatistics::daily;
    r.header(stats==RoundStatistics::nearby?local(r.de,"Flugzeuge in der Nähe","Aircraft nearby"):stats==RoundStatistics::mix?local(r.de,"Verkehrsmix","Traffic mix"):stats==RoundStatistics::daily?local(r.de,"Tagesrangliste","Daily rankings"):stats==RoundStatistics::overview?local(r.de,"Heute im Überblick","Today at a glance"):stats==RoundStatistics::timeline?local(r.de,"Verkehrsverlauf","Traffic timeline"):local(r.de,"Erfassung & Daten","Coverage & data"));
    if(listing){const auto tab=active_tab(state);const char* de[]={"Airlines","Typen","Ziele"};const char* en[]={"Airlines","Types","Destinations"};const char* nde[]={"Nähe","Höhe","Tempo"};const char* nen[]={"Distance","Altitude","Speed"};const bool flight=stats==RoundStatistics::nearby,daily=stats==RoundStatistics::daily;round_tabbar(r,flight?(r.de?nde:nen):(r.de?de:en),tabs(state),tab);
        r.text(.5,.31,daily?(tab==2?local(r.de,"Heute · bekannte Routen","Today · known routes"):local(r.de,"Heute · eindeutige Flugzeuge","Today · unique aircraft")):std::to_string(v.live.now.aircraft_count)+local(r.de," Flugzeuge · "," aircraft · ")+age(v.live.traffic.last_success,v.now)+(!v.live.traffic.last_attempt_ok?local(r.de," · veraltet"," · stale"):""),r.small(),muted,.76);
        const auto& rows=state.browser.rows;const unsigned start=std::min(state.browser.offset(),unsigned(rows.size())),count=visible(c.size);const int h=r.mini?88:44;
        const bool airline_mix=r.mini&&stats==RoundStatistics::mix&&tab==0;
        for(unsigned i=start;i<rows.size()&&i<start+count;++i){const auto& row=rows[i];const int y=r.p(.37)+int(i-start)*h;auto name=row.name.empty()?row.key:row.name;if(name=="Unknown")name=local(r.de,"Unbekannt","Unknown");std::string code=row.code,value=std::to_string(row.count);if(flight){value=tab==0?round_distance(row.distance,v.settings,1):tab==1?numeric(row.aircraft.altitude_ft,v.settings.imperial?1:.3048,v.settings.imperial?"ft":"m"):numeric(row.aircraft.speed_kt,v.settings.speed_knots?1:v.settings.imperial?1.150779:1.852,v.settings.speed_knots?"kt":v.settings.imperial?"mph":"km/h");if(!row.aircraft.registration.empty())code=row.aircraft.registration+" · "+code;}
            const Image* image=nullptr;
            if(r.mini&&(flight||tab==1||v.settings.statistics_logos_enabled)){
                const auto prefix=std::to_string(flight?1:daily?3:2)+":"+std::to_string(tab)+":";
                for(const auto& asset:v.live.statistics_assets)if(asset.key==row.key&&asset.image&&asset.fingerprint.compare(0,prefix.size(),prefix)==0){image=asset.image.get();break;}
            }
            const int name_width=r.p(airline_mix?.56:image?.29:flight?.38:.46);
            const unsigned name_font=airline_mix&&c.text_width(name,r.normal())>name_width?r.small():r.normal();
            c.text(r.p(.17),y,name,name_font,white,name_width,false);
            c.text(r.p(.17),y+(r.mini?46:20),code,r.small(),muted,r.p(airline_mix?.34:image?.29:.46),false);
            c.text(r.p(.8),y+6,value,r.normal(),white,r.p(.28));
            if(image){
                const double scale=std::min({1.,(airline_mix?150.:184.)/image->width,(airline_mix?34.:48.)/image->height});
                const unsigned w=std::max(1u,unsigned(image->width*scale)),h=std::max(1u,unsigned(image->height*scale));
                const int image_x=(airline_mix?r.p(.635):471)-int(w)/2;
                const int image_y=y+(airline_mix?54:35)-int(h)/2;
                for(unsigned iy=0;iy<h;++iy)for(unsigned ix=0;ix<w;++ix){
                    const auto p=image->pixels[(iy*image->height/h)*image->width+ix*image->width/w];
                    if(p&255)c.pixel_alpha_raw(image_x+ix,image_y+iy,rgb(p>>24,(p>>16)&255,(p>>8)&255),p&255);
                }
            }
            if(!flight){const double denominator=daily?(rows.empty()?0:rows.front().count):v.live.now.aircraft_count;const int width=r.p(.47);c.rect(r.p(.17),y+h-(r.mini?13:6),width,r.mini?5:2,grid);if(denominator>0)c.rect(r.p(.17),y+h-(r.mini?13:6),width*std::clamp(row.count/denominator,0.,1.),r.mini?5:2,accent);}
            c.line(r.p(.17),y+h-1,r.p(.84),y+h-1,grid);}
        if(rows.empty())r.paragraph(.48,daily?(state.browser.tab==2&&!v.live.today.destinations_available?local(r.de,"Ziele nicht verfügbar","Destinations unavailable"):local(r.de,"Noch keine Tagesdaten","No daily observations yet")):local(r.de,"Keine passenden Flugzeuge","No matching aircraft"));r.text(.5,.85,rows.empty()?"—":std::to_string(start+1)+"–"+std::to_string(std::min(unsigned(rows.size()),start+count))+" / "+std::to_string(rows.size())+local(r.de," · Wischen"," · Swipe"),r.small(),muted,.65);if(daily&&v.live.today_incomplete)r.text(.5,.91,local(r.de,"Erfassung unvollständig","Partial coverage"),r.small(),muted,.7);return;
    }
    auto history=v.live.history.get();const std::string expected_period=stats==RoundStatistics::timeline?(state.period=="today"?v.live.today.day:state.period=="yesterday"?round_prior_date(v.live.today.day):"Last 24 Hours"):v.live.today.day;if(history&&(history->period!=expected_period||(!r.mini&&history->mode!=(stats==RoundStatistics::timeline?state.history_mode:"aircraft"))))history=nullptr;unsigned minutes=0;const HistoryColumn* first=nullptr;const HistoryColumn* peak=nullptr;if(history&&history->available){for(const auto& h:history->hours)if(h.measured_minutes){minutes+=h.measured_minutes;if(!first)first=&h;}if(history->peak&&*history->peak<history->hours.size())peak=&history->hours[*history->peak];}const auto duration=minutes?std::to_string(minutes/60)+"h "+std::to_string(minutes%60)+"m":"—";
    if(stats==RoundStatistics::overview){r.text(.5,.25,v.live.today_available?std::to_string(v.live.today.unique_aircraft):"—",r.big(),white);r.text(.5,.4,local(r.de,"Eindeutige Flugzeuge heute","Unique aircraft today"),r.small(),muted,.72);r.field(.34,.52,"Airlines",v.live.today_available?std::to_string(v.live.today.unique_airlines):"—");r.field(.66,.52,local(r.de,"Typen","Types"),v.live.today_available?std::to_string(v.live.today.unique_types):"—");r.field(.34,.67,local(r.de,"Stärkste Stunde","Peak hour"),peak?peak->label.substr(0,5):"—");r.field(.66,.67,local(r.de,"Erfasste Zeit","Coverage"),duration);r.paragraph(.83,local(r.de,"Lokal beobachtet. Keine Zahl der Flugbewegungen.","Locally observed. Not a flight movement count."));return;}
    if(stats==RoundStatistics::coverage){r.text(.5,.24,!v.live.traffic.last_success?local(r.de,"Noch keine Daten","No data yet"):v.live.traffic.last_attempt_ok?local(r.de,"Empfang läuft","Receiving traffic"):local(r.de,"Daten verzögert","Data delayed"),r.normal(),accent,.7);r.text(.5,.35,v.live.provider_name,r.small(),muted);r.field(.34,.47,local(r.de,"Letztes Update","Last update"),age(v.live.traffic.last_success,v.now));r.field(.66,.47,local(r.de,"Erfasst heute","Observed today"),duration);r.field(.34,.64,local(r.de,"Erste Stunde","First hour"),first?first->label.substr(0,5):"—");r.field(.66,.64,local(r.de,"Tagesspeicher","Daily storage"),v.live.today_available?"SD":"—");r.paragraph(.81,local(r.de,"Unbeobachtete Zeit zählt nicht als null Verkehr.","Unobserved periods do not mean zero traffic."));return;}
    if(stats==RoundStatistics::timeline){const auto tab=std::min(state.browser.tab,2u);const char* de[]={"Flugzeuge","Airlines","Typen"};const char* en[]={"Aircraft","Airlines","Types"};r.text(.5,.17,state.period=="today"?local(r.de,"Heute >","Today >"):state.period=="yesterday"?local(r.de,"Gestern >","Yesterday >"):"24 h >",r.small(),accent,.45);round_tabbar(r,r.de?de:en,3,tab,.27);if(!history||!history->available||history->hours.empty()){r.paragraph(.49,local(r.de,"Verlauf wird geladen","Loading traffic history"));return;}const auto total=tab==0?history->aircraft:tab==1?history->airlines:history->types;r.text(.5,.42,std::to_string(total)+" "+local(r.de,"eindeutige ","unique ")+(r.de?de[tab]:en[tab]),r.small(),muted,.75);auto future=[&](const HistoryColumn& h){return h.utc>0&&v.utc>0&&h.utc>v.utc;};auto count=[&](const HistoryColumn& h){return future(h)?std::size_t(0):tab==0?h.aircraft:tab==1?h.airlines:h.types;};std::size_t max=1;for(const auto& h:history->hours)max=std::max(max,count(h));const int left=r.p(.24),right=r.p(.85),top=r.p(.52),bottom=r.p(.74);const double width=double(right-left)/history->hours.size();c.line(left,bottom,right,bottom,grid);r.text(.18,.51,std::to_string(max),r.small(),muted,.12);r.text(.18,.72,"0",r.small(),muted,.12);const auto last_hour=unsigned(history->hours.size()-1);const unsigned selected_hour=state.hour<=last_hour?state.hour:std::min(history->peak.value_or(last_hour),last_hour);for(unsigned i=0;i<history->hours.size();++i){const auto& h=history->hours[i];int x=left+i*width,w=std::max(1,int(width)-2);if(future(h)){/* Future hours stay on the zero baseline. */}else if(!h.measured_minutes)c.rect(x,top,w,bottom-top,grid);else{int height=std::max(1,int(count(h)*(bottom-top)/max));c.rect(x,bottom-height,w,height,i==selected_hour?white:accent);}if(i%8==0||i+1==history->hours.size())c.text(x+w/2,bottom+r.p(.012),h.label.substr(0,2),r.small(),muted,r.p(.12));}const auto& h=history->hours[selected_hour];r.text(.5,.83,h.label.substr(0,5)+" · "+(future(h)?local(r.de,"zukünftige Stunde · 0","upcoming hour · 0"):h.measured_minutes?std::to_string(count(h))+" "+(r.de?de[tab]:en[tab]):local(r.de,"keine Erfassung","no observations")),r.small(),white,.75);r.text(.5,.92,local(r.de,"Lücken = keine Erfassung","Gaps = no observations"),r.small(),muted,.72);}
}
void render_mini_weather(LayoutRound& r,const View& v){
    auto& c=r.c;const auto* w=v.live.weather.get();
    const auto location=v.weather_airport?std::optional<Position>{v.weather_airport->position}:v.settings.location;
    if(w&&location&&distance_km(w->location,*location)>.1)w=nullptr;
    c.text(400,58,r.de?"WETTER":"WEATHER",1,muted,330);
    r.fitted_text(.5,106./800,v.weather_airport?v.weather_airport->name:v.settings.location_name.empty()?local(r.de,"Aktueller Standort","Current location"):v.settings.location_name,2,white,550./800);
    c.text(400,v.weather_airport?715:746,"Open-Meteo · CC BY 4.0",4,muted,350);
    if(v.navigation.mode!=Mode::airport)render_page_dots(c,v.settings,v.navigation.mode,4,false,770);
    if(!w||!w->available){r.paragraph(.43,local(r.de,"Wetter wird geladen / nicht verfügbar","Weather loading / unavailable"));return;}
    const auto& zone=w->timezone.empty()?v.settings.timezone_name:w->timezone;
    const bool stale=!v.setup_connected||!w->valid_at||v.utc<w->valid_at||v.utc-w->valid_at>std::time_t(v.settings.weather_update_minutes*120);
    c.text(400,157,(stale?local(r.de,"Veraltet · ","Stale · "):local(r.de,"Aktualisiert ","Updated "))+round_time(w->updated,zone),0,stale?accent:muted,550);
    const auto temperature=round_temperature(w->temperature,v.settings);const int width=c.text_width(temperature,3);
    c.text_scaled(481,216,temperature,3,white,290,width?std::min(185u,std::max(1u,unsigned(29000/width))):185);
    const auto daylight=w->day_valid?std::optional<bool>{w->day}:weather_daylight(*w,w->valid_at);
    auto icon=w->code;if(icon&&*icon<=2&&!daylight)icon.reset();
    weather_icon(c,260,270,43,icon,daylight.value_or(true));
    c.text(400,338,weather_description(w->code,w->day),1,white,560);
    c.text(400,378,local(r.de,"Gefühlt ","Feels like ")+round_temperature(w->feels_like,v.settings),0,muted,500);
    const auto* today=weather_local_day(*w,v.utc);const auto lo=today?today->minimum:w->minimum,hi=today?today->maximum:w->maximum;
    const auto chance=weather_next_hour(*w,v.utc);const unsigned sector=w->wind_direction?unsigned(std::lround(*w->wind_direction/45))%8:0;
    const char* en[]={"N","NE","E","SE","S","SW","W","NW"};const char* de[]={"N","NO","O","SO","S","SW","W","NW"};
    const auto speed=[&](std::optional<double> kmh){return numeric(kmh,v.settings.speed_knots?1/1.852:v.settings.imperial?.621371:1,v.settings.speed_knots?"kt":v.settings.imperial?"mph":"km/h");};
    c.text(270,438,speed(w->wind_kmh),2,white,250);c.text(530,438,numeric(chance.probability,1,"%"),2,white,220);
    c.text(270,482,local(r.de,"Wind aus ","Wind from ")+(w->wind_direction?(r.de?de:en)[sector]:"—"),0,muted,250);
    c.text(530,482,local(r.de,"Regen · nächste Stunde","Rain · next hour"),0,muted,280);
    c.text(270,514,local(r.de,"Böen ","Gusts ")+speed(w->gust_kmh),0,muted,265);
    r.fitted_text(530./800,514./800,round_temperature(lo,v.settings)+" min · "+round_temperature(hi,v.settings)+" max",0,muted,280./800);
    if(v.settings.weather_hourly){
        c.line(240,558,560,558,muted,45);const auto forecast=weather_forecast(*w,v.utc);
        for(unsigned i=0;i<3;++i){const auto* h=forecast[i];const int x=245+int(i)*155;
            c.text(x,589,h?round_time(h->at,zone):"—",0,muted,140);
            const auto day=h&&h->day_valid?std::optional<bool>{h->day}:h?weather_daylight(*w,h->at):std::nullopt;auto code=h?h->code:std::nullopt;
            if(code&&*code<=2&&!day)code.reset();weather_icon(c,x,634,17,code,day.value_or(true));
            c.text(x,656,round_temperature(h?h->temperature:std::nullopt,v.settings),1,white,140);
        }
    }
    if(v.settings.weather_sun){const auto sun=weather_next_sun(*w,v.utc);c.text(400,692,local(r.de,sun.rise?"Sonnenaufgang ":"Sonnenuntergang ",sun.rise?"Sunrise ":"Sunset ")+round_time(sun.at,zone),0,muted,440);}
}
void render_round_weather(Canvas& c,const View& v){
    c.clear(background);c.german=v.settings.language=="de";LayoutRound r{c,c.german,c.size==800,int(c.size)};if(r.mini){render_mini_weather(r,v);return;}r.text(.5,.08,local(r.de,"Wetter","Weather"),r.normal(),muted);r.text(.5,.16,v.settings.location_name.empty()?local(r.de,"Aktueller Standort","Current location"):v.settings.location_name,r.normal(),white,.65);const auto* w=v.live.weather.get();if(w&&v.settings.location&&distance_km(w->location,*v.settings.location)>.1)w=nullptr;
    r.text(.5,.92,"Open-Meteo · CC BY 4.0",r.mini?0:4,muted,.65);render_page_dots(c,v.settings,v.navigation.mode,4,false,r.mini?780:350);if(!w||!w->available){r.paragraph(.43,local(r.de,"Wetter wird geladen / nicht verfügbar","Weather loading / unavailable"));return;}const auto& zone=w->timezone.empty()?v.settings.timezone_name:w->timezone;const bool stale=!v.setup_connected||!w->valid_at||v.utc<w->valid_at||v.utc-w->valid_at>std::time_t(v.settings.weather_update_minutes*120);r.text(.5,.24,(stale?local(r.de,"Veraltet · ","Stale · "):local(r.de,"Aktualisiert ","Updated "))+round_time(w->updated,zone),r.small(),stale?accent:muted,.72);
    // Temperature is display-only; the WebUI owns the persisted unit selection.
    r.text(.64,.29,round_temperature(w->temperature,v.settings),r.big(),white,.42);const auto daylight=w->day_valid?std::optional<bool>{w->day}:weather_daylight(*w,w->valid_at);auto icon_code=w->code;if(icon_code&&*icon_code<=2&&!daylight)icon_code.reset();weather_icon(c,r.p(.31),r.p(.36),r.p(.08),icon_code,daylight.value_or(true));
    r.text(.5,.44,weather_description(w->code,w->day),r.small(),white,.72);const auto* today=weather_local_day(*w,v.utc);const auto lo=today?today->minimum:w->minimum,hi=today?today->maximum:w->maximum;r.text(.5,.5,local(r.de,"Gefühlt ","Feels like ")+round_temperature(w->feels_like,v.settings)+(!r.mini?" · "+round_temperature(lo,v.settings)+" / "+round_temperature(hi,v.settings):""),r.small(),muted,.8);const auto chance=weather_next_hour(*w,v.utc);const unsigned sector=w->wind_direction?unsigned(std::lround(*w->wind_direction/45))%8:0;const char* sectors[]={"N","NE","E","SE","S","SW","W","NW"};const auto wind=w->wind_kmh?numeric(*w->wind_kmh*(v.settings.speed_knots?1/1.852:v.settings.imperial?.621371:1),1,v.settings.speed_knots?"kt":v.settings.imperial?"mph":"km/h"):"—";r.field(.34,.57,local(r.de,"Wind aus ","Wind from ")+(w->wind_direction?sectors[sector]:"—"),wind);r.field(.66,.57,local(r.de,"Regen (1 h)","Rain (1 h)"),numeric(chance.probability,1,"%"));if(r.mini){r.field(.34,.67,local(r.de,"Böen","Gusts"),w->gust_kmh?numeric(*w->gust_kmh*(v.settings.speed_knots?1/1.852:v.settings.imperial?.621371:1),1,v.settings.speed_knots?"kt":v.settings.imperial?"mph":"km/h"):"—");r.field(.66,.67,local(r.de,"Min. / Max.","Min. / Max."),round_temperature(lo,v.settings)+" / "+round_temperature(hi,v.settings));}
    const auto forecast=weather_forecast(*w,v.utc);if(v.settings.weather_hourly)for(unsigned i=0;i<3;++i){const auto* h=forecast[i];r.text(.29+i*.21,r.mini?.78:.75,h?round_time(h->at,zone):"—",r.small(),muted,.2);r.text(.29+i*.21,r.mini?.82:.8,round_temperature(h?h->temperature:std::nullopt,v.settings),r.small(),white,.21);}if(v.settings.weather_sun){const auto sun=weather_next_sun(*w,v.utc);r.text(.5,r.mini?.87:.87,local(r.de,sun.rise?"Sonnenaufgang ":"Sonnenuntergang ",sun.rise?"Sunrise ":"Sunset ")+round_time(sun.at,zone),r.small(),muted,.72);}
}
