namespace {
std::optional<double> sky_observer_height(const View& v){
    if(v.settings.observer_elevation_m)return v.settings.observer_elevation_m;
    if(v.live.weather&&v.live.weather->available&&v.settings.location&&v.live.weather->location.latitude==v.settings.location->latitude&&v.live.weather->location.longitude==v.settings.location->longitude)return v.live.weather->terrain_elevation_m;
    return {};
}
struct SkyArea {int left,top,width,height;double maximum;};
SkyArea sky_area(unsigned size,unsigned elevation=60){return size==800?SkyArea{70,214,660,276,45}:SkyArea{64,164,1152,236,double(elevation)};}
double sky_centre(const View& v){return v.sky_center>=0?v.sky_center:v.settings.sky_bearing;}
bool sky_changed(const View& v){return std::abs(std::remainder(sky_centre(v)-v.settings.sky_bearing,360.0))>=.5;}
std::string sky_direction(double bearing,bool german){
    const char* en[]={"N","NE","E","SE","S","SW","W","NW"};const char* de[]={"N","NO","O","SO","S","SW","W","NW"};
    const auto angle=unsigned(std::lround(std::fmod(std::fmod(bearing,360)+360,360)))%360;
    return std::string((german?de:en)[unsigned(std::lround(angle/45.0))%8])+" · "+std::to_string(angle)+"°";
}
bool sky_box_safe(const PlusBox& b,unsigned size){
    if(size!=800)return b.x>=32&&b.y>=140&&b.x+b.w<=1248&&b.y+b.h<=410;
    for(int x:{b.x,b.x+b.w})for(int y:{b.y,b.y+b.h})if(std::hypot(x-400,y-400)>376)return false;
    return b.y>=195&&b.y+b.h<=515;
}
bool sky_fresh(const View& v,const Aircraft& a){
    if(!a.ogn_only()&&(!v.live.traffic.last_success||freshness(v.live.traffic.last_success,v.now,30000)==Freshness::stale))return false;
    if(a.ogn_only()&&(!a.observed_at||v.now<*a.observed_at||v.now-*a.observed_at>=ogn_fresh))return false;
    const double elapsed=!a.ogn_only()&&a.observed_at&&v.now>=*a.observed_at?double(v.now-*a.observed_at)/1000:0;
    if(a.seen_seconds&&(!std::isfinite(*a.seen_seconds)||*a.seen_seconds<0||*a.seen_seconds+elapsed>30))return false;
    const double position_elapsed=a.position_age_reference&&v.now>=*a.position_age_reference?double(v.now-*a.position_age_reference)/1000:elapsed;
    if(a.position_seen_seconds&&(!std::isfinite(*a.position_seen_seconds)||*a.position_seen_seconds<0||*a.position_seen_seconds+position_elapsed>30))return false;
    return !a.position_age_reference||v.now<*a.position_age_reference||v.now-*a.position_age_reference<=30000;
}
std::optional<SkyFlyby> sky_aircraft_flyby(const View& v,const Aircraft* aircraft){
    if(!aircraft||!aircraft->position||!v.settings.location||!v.live.trails||!sky_fresh(v,*aircraft))return {};
    const auto key=aircraft_trail_key(aircraft->icao24);
    if(!key)return {};
    const auto& aircraft_trails=v.live.trails->aircraft;
    const auto trail=std::find_if(aircraft_trails.begin(),aircraft_trails.end(),[key](const auto& t){return t.key==key;});
    if(trail==aircraft_trails.end()||trail->count<2||trail->flags)return {};
    auto index=trail->count-1;
    const auto& latest=trail->point(index);
    // The same observation can already be present in the published trail.
    if(distance_km(latest.position(),*aircraft->position)<.001){
        if(latest.starts_segment())return {};
        --index;
    }
    if(!index||trail->point(index).starts_segment())return {};
    const auto& earlier=trail->point(index-1);
    const auto& recent=trail->point(index);
    return sky_flyby(*v.settings.location,*aircraft,v.now,
        {{{earlier.position(),earlier.at},{recent.position(),recent.at}}});
}
std::string sky_countdown(double eta){
    // Coarse countdown avoids implying precision beyond the incoming positions.
    const unsigned seconds=5*unsigned(std::ceil(eta/5));
    char time[16];std::snprintf(time,sizeof(time),"~%u:%02u",seconds/60,seconds%60);
    return time;
}
std::string sky_flyby_direction(const SkyFlyby& forecast,bool german){
    return forecast.bearing?sky_direction(*forecast.bearing,german):german?"Über dir":"Overhead";
}
void sky_flyby_card(Canvas& c,const Settings& settings,const SkyFlyby& forecast,PlusBox box){
    plus_card(c,box);
    const int column=box.w/3;
    c.text(box.x+box.w/2,box.y+8,c.german?"VORBEIFLUG IN":"FLYBY IN",4,muted,box.w-24);
    for(int x:{box.x+column,box.x+2*column})c.line(x,box.y+31,x,box.y+box.h-10,grid);
    c.text(box.x+column/2,box.y+29,sky_countdown(forecast.seconds),1,accent,column-14);
    c.text(box.x+column+column/2,box.y+32,sky_flyby_direction(forecast,c.german),0,white,column-14);
    c.text(box.x+2*column+column/2,box.y+32,distance_value(forecast.distance_km,settings),0,white,column-14);
}
struct SkyMarker {const Aircraft* aircraft;SkyPosition sky;int x,y;};
std::optional<SkyMarker> sky_marker(const View& v,const Aircraft& aircraft,const SkyArea& area,double height){
    if(aircraft.vehicle)return {};
    const auto sky=sky_position(*v.settings.location,height,aircraft);
    if(!sky||sky->distance_km>v.settings.sky_distance_km)return {};
    const auto projected=sky_projection(*sky,sky_centre(v),v.settings.sky_fov,area.maximum);
    if(!projected)return {};
    return SkyMarker{&aircraft,*sky,int(std::lround(area.left+projected->first*area.width)),
        int(std::lround(area.top+projected->second*area.height))};
}
std::vector<SkyMarker> sky_markers(const View& v,unsigned size){
    std::vector<SkyMarker> result;if(!v.settings.location)return result;
    const auto height=sky_observer_height(v);if(!height)return result;
    const auto area=sky_area(size,v.settings.sky_elevation);
    for(const auto& item:v.live.traffic.population){if(!sky_fresh(v,item.aircraft))continue;
        if(const auto marker=sky_marker(v,item.aircraft,area,*height))result.push_back(*marker);
        if(result.size()==max_aircraft)break;
    }
    const auto selected=v.live.selected_icao24;
    std::stable_sort(result.begin(),result.end(),[&](const auto& a,const auto& b){return (a.aircraft->icao24==selected)>(b.aircraft->icao24==selected);});
    return result;
}
// Connected components group targets whose touch discs cannot be distinguished.
// At most 256 markers; no allocation or pair scans per pixel.
struct SkyGroup {std::vector<unsigned> members;int x,y;};
std::vector<SkyGroup> sky_groups(const std::vector<SkyMarker>& markers,unsigned size){
    std::vector<SkyGroup> groups;std::vector<unsigned> parent(markers.size());for(unsigned i=0;i<parent.size();++i)parent[i]=i;
    auto root=[&](unsigned i){while(parent[i]!=i){parent[i]=parent[parent[i]];i=parent[i];}return i;};
    for(unsigned i=0;i<markers.size();++i)for(unsigned j=0;j<i;++j)if(std::hypot(markers[i].x-markers[j].x,markers[i].y-markers[j].y)<52)parent[root(i)]=root(j);
    for(unsigned i=0;i<markers.size();++i){const auto r=root(i);auto it=std::find_if(groups.begin(),groups.end(),[&](const auto& g){return root(g.members.front())==r;});
        if(it==groups.end())groups.push_back({{i},markers[i].x,markers[i].y});else it->members.push_back(i);}
    for(auto& g:groups){g.x=0;g.y=0;for(auto i:g.members){g.x+=markers[i].x;g.y+=markers[i].y;}g.x/=g.members.size();g.y/=g.members.size();if(g.members.size()>1)g.y-=55;
        g.x=std::clamp(g.x,size==800?160:150,size==800?640:1130);g.y=std::clamp(g.y,size==800?242:164,size==800?459:380);}
    auto box=[&](const SkyGroup& g){if(g.members.size()>1)return PlusBox{g.x-84,g.y-22,168,44};const auto& m=markers[g.members.front()];return PlusBox{m.x-26,m.y-26,52,52};};
    bool merged=true;while(merged){merged=false;for(unsigned i=0;i<groups.size()&&!merged;++i)for(unsigned j=i+1;j<groups.size();++j){
        if((groups[i].members.size()>1||groups[j].members.size()>1)&&plus_overlap(box(groups[i]),box(groups[j]))){
            if(groups[i].members.size()==1){groups[i].x=groups[j].x;groups[i].y=groups[j].y;}
            groups[i].members.insert(groups[i].members.end(),groups[j].members.begin(),groups[j].members.end());groups.erase(groups.begin()+j);merged=true;break;}}}
    return groups;
}
std::string sky_angle(const std::optional<SkyPosition>& p){return p?"~"+std::to_string(std::lround(p->elevation))+"°":"—";}
void sky_reset(Canvas& c,const View& v,unsigned size){
    const auto color=sky_changed(v)?white:muted;
    if(size==800){
        constexpr int x=638,y=173;
        const auto needle=sky_changed(v)?accent:muted;
        c.circle(x,y,27,grid);
        c.line(x+10,y-14,x-4,y-4,needle);
        c.line(x-4,y-4,x-10,y+14,needle);
        c.line(x-10,y+14,x+4,y+4,needle);
        c.line(x+4,y+4,x+10,y-14,needle);
        c.line(x-4,y-4,x+4,y+4,needle);
        return;
    }
    plus_card(c,{1000,76,256,54});c.text(1140,92,c.german?"Zur Ausgangsrichtung":"Reset direction",0,color,215);
    constexpr int x=1025,y=103,r=15;
    for(int degree=45;degree<320;degree+=8){const double a=degree*3.141592653589793/180,b=(degree+8)*3.141592653589793/180;c.line(x+int(r*std::cos(a)),y+int(r*std::sin(a)),x+int(r*std::cos(b)),y+int(r*std::sin(b)),color);}
    c.line(x+11,y-13,x+2,y-13,color);c.line(x+11,y-13,x+11,y-22,color);
}
void sky_compass(Canvas& c,const View& v,unsigned size){
    if(!v.settings.sky_compass)return;const bool mini=size==800;const auto area=sky_area(size,v.settings.sky_elevation);const int y=mini?area.top+area.height+26:435;
    c.line(area.left,y,area.left+area.width,y,grid);int last=-10000;
    // Traverse the visible interval, including both sides of North and a 360° field.
    const double centre=sky_centre(v),fov=v.settings.sky_fov;
    const int first=int(std::ceil((centre-fov/2)/15))*15;
    for(int raw=first;raw<=centre+fov/2;raw+=15){const int x=area.left+int((raw-centre+fov/2)/fov*area.width);c.line(x,y-4,x,y+5,muted);
        const auto bearing=(raw%360+360)%360;const auto label=sky_direction(bearing,c.german);const int w=c.text_width(label,0);
        if(bearing%45==0&&(mini||std::abs(x-int(size/2))>112)&&x-w/2>=area.left&&x+w/2<=area.left+area.width&&x-w/2>=last+14){c.text(x,y+9,label,0,muted,w);last=x+w/2;}}
    c.line(size/2,y-9,size/2,y+6,accent);c.line(size/2-4,y-5,size/2,y-9,accent);c.line(size/2+4,y-5,size/2,y-9,accent);
    if(!mini){c.text(size/2,y+9,sky_direction(centre,c.german),0,white,190);if(sky_changed(v)){const double delta=std::remainder(double(v.settings.sky_bearing)-centre,360.0);if(std::abs(delta)<=fov/2){const int x=area.left+int((.5+delta/fov)*area.width);c.circle(x,y,3,muted);}}}
}
void sky_grid(Canvas& c,const View& v,unsigned size){
    const auto area=sky_area(size,v.settings.sky_elevation);
    if(c.light&&v.settings.sky_background)c.rect(area.left,area.top,area.width+1,area.height+1,rgb(234,241,231));
    if(!c.light&&v.settings.sky_background){
        // Ordered RGB565 dithering avoids broad quantization bands on the panel.
        constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
        std::array<std::array<std::uint16_t,61>,4> mini_colors{};
        for(int y=area.top;y<=area.top+area.height;++y){std::array<std::uint16_t,4> colors{};const double t=double(y-area.top)/area.height;
            for(unsigned i=0;i<4;++i){const double d=(bayer[y%4][i]+.5)/16;const auto r=unsigned((7+4*t)/8+d),g=unsigned((25+12*t)/4+d),b=unsigned((34+12*t)/8+d);colors[i]=(r<<11)|(g<<5)|b;}
            if(size==800){
                // Compute the edge palette once per row. Floating-point colour
                // calculations per pixel made touch rotation take over a second.
                const unsigned height=(y-area.top)*255/area.height,vertical=std::min(255,(y-area.top)*255/45);
                for(unsigned phase=0;phase<4;++phase)for(unsigned edge=0;edge<=60;++edge){
                    const unsigned fade=vertical*edge/60,threshold=2*bayer[y%4][phase]+1;
                    const unsigned red=8*256+2*height*fade/255,green=24*256+(8*256+10*height)*fade/255,blue=27*256+(16*256+9*height)*fade/255;
                    mini_colors[phase][edge]=((red+threshold*64)/2048<<11)|((green+threshold*32)/1024<<5)|(blue+threshold*64)/2048;
                }
            }
            for(int x=area.left;x<=area.left+area.width;++x){
                const auto color=size==800?mini_colors[x%4][std::min({x-area.left,area.left+area.width-x,60})]:colors[x%4];
                c.pixel(x,y,color);
            }}
    }
    if(v.settings.sky_guides)for(unsigned a=0;a<=unsigned(area.maximum);a+=(size==800||area.maximum>=60?15:area.maximum>=30?10:5)){const int y=area.top+area.height-int(a*area.height/area.maximum);
        if(!a)c.line(area.left+(size==800?8:0),y,area.left+area.width-(size==800?8:0),y,muted,size==800?110:255);
        else for(int x=area.left+(size==800?8:0);x<area.left+area.width-(size==800?8:0);x+=size==800?22:18)c.line(x,y,std::min(x+(size==800?5:8),area.left+area.width-(size==800?8:0)),y,size==800?muted:grid,size==800?40:255);
        c.text(area.left+(size==800?16:5),y-21,std::to_string(a)+"°",size==800?4:0,muted,60,false);}
}
void sky_offscreen(Canvas& c,const View& v,unsigned size,const Aircraft* selected){
    if(!selected||!v.settings.location||!sky_fresh(v,*selected))return;
    const auto p=sky_position(*v.settings.location,sky_observer_height(v),*selected);if(!p)return;
    const auto area=sky_area(size,v.settings.sky_elevation);const double delta=std::remainder(p->bearing-sky_centre(v),360.0);
    const bool side=std::abs(delta)>v.settings.sky_fov/2,up=p->elevation>area.maximum,down=p->elevation<0,far=p->distance_km>v.settings.sky_distance_km;
    if(!side&&!up&&!down&&!far)return;
    
    const int x=side?(delta<0?area.left+85:area.left+area.width-85):size/2;
    const int y=up?area.top+9:down?area.top+area.height-30:area.top+area.height/2;
    
    const int ax=x-65,ay=y+10,dx=side?(delta<0?-1:1):0,dy=up?-1:down?1:0;
    c.line(ax-dx*8,ay-dy*8,ax+dx*8,ay+dy*8,accent);c.line(ax+dx*8,ay+dy*8,ax+dx*2-dy*5,ay+dy*2+dx*5,accent);c.line(ax+dx*8,ay+dy*8,ax+dx*2+dy*5,ay+dy*2-dx*5,accent);
    c.text(x+12,y,plus_identity(*selected)+(far?(c.german?" · Reichweite":" · Range"):""),0,accent,120);
}
void sky_targets(Canvas& c,const View& v,unsigned size){
    const auto markers=sky_markers(v,size);const auto groups=sky_groups(markers,size);const bool mini=size==800;
    std::vector<PlusBox> occupied;for(const auto& m:markers)occupied.push_back({m.x-23,m.y-23,46,46});
    for(const auto& g:groups)if(g.members.size()>1){const PlusBox b{g.x-84,g.y-22,168,44};occupied.push_back(b);}
    const auto* selected_aircraft=plus_aircraft(v);
    const auto height=sky_observer_height(v);
    std::optional<SkyMarker> stale_marker;
    if(selected_aircraft&&v.settings.location&&height&&!sky_fresh(v,*selected_aircraft)&&
       std::none_of(v.live.traffic.population.begin(),v.live.traffic.population.end(),[&](const auto& item){
           return item.aircraft.icao24==selected_aircraft->icao24&&sky_fresh(v,item.aircraft);
       }))stale_marker=sky_marker(v,*selected_aircraft,sky_area(size,v.settings.sky_elevation),*height);
    if(stale_marker){
        const auto& m=*stale_marker;
        category_marker(c,m.x,m.y,mini?17:20,*m.aircraft,muted,true,false,
            sky_symbol_heading(m.aircraft->heading_degrees,sky_centre(v)));
        c.circle(m.x,m.y,mini?25:28,muted);
        occupied.push_back({m.x-28,m.y-28,56,56});
    }
    for(unsigned i=0;i<markers.size();++i){const auto& m=markers[i];const auto& a=*m.aircraft;const bool selected=a.icao24==v.live.selected_icao24;
        category_marker(c,m.x,m.y,mini?17:20,a,selected?accent:white,true,false,sky_symbol_heading(a.heading_degrees,sky_centre(v)));if(selected)c.circle(m.x,m.y,mini?25:28,accent);
        bool grouped=false;for(const auto& g:groups)if(g.members.size()>1&&std::find(g.members.begin(),g.members.end(),i)!=g.members.end())grouped=true;
        if(!v.settings.sky_labels||(!selected&&grouped))continue;
        const int width=std::clamp(c.text_width(plus_identity(a),0)+4,100,mini?180:210),height=mini?25:46;
        bool placed=false;
        for(int dy:{-54,-85,-116,8,40,72}){if(placed)break;for(int dx:{30,-width-30,-width/2}){
            PlusBox b{m.x+dx,m.y+dy,width,height};if(!sky_box_safe(b,size))continue;bool overlap=false;
            for(const auto& old:occupied)if(plus_overlap(b,old)){overlap=true;break;}if(overlap)continue;
            c.line(m.x,m.y,std::clamp(m.x,b.x,b.x+b.w),std::clamp(m.y,b.y,b.y+b.h),selected?accent:muted,150);
            c.text(b.x,b.y,plus_identity(a),0,selected?accent:white,b.w,false);
            if(!mini)c.text(b.x,b.y+23,distance_value(m.sky.distance_km,v.settings)+" · "+sky_angle(m.sky),0,muted,b.w,false);
            occupied.push_back(b);placed=true;break;}}
    }
    for(const auto& g:groups)if(g.members.size()>1){bool selected=false;for(auto i:g.members)selected|=markers[i].aircraft->icao24==v.live.selected_icao24;
        c.rect(g.x-84,g.y-22,168,44,background);c.text(g.x,g.y-10,std::to_string(g.members.size())+(c.german?" Flugzeuge":" aircraft"),0,selected?accent:white,160);}
    sky_offscreen(c,v,size,plus_aircraft(v));
    if(markers.empty()&&!stale_marker){
        const char* reason=!v.settings.location?"Set your observer location":!sky_observer_height(v)?"Loading terrain height":"No aircraft in this viewing direction";
        if(!v.live.traffic.last_success||freshness(v.live.traffic.last_success,v.now,30000)==Freshness::stale)reason="Waiting for fresh aircraft positions";
        const auto area=sky_area(size,v.settings.sky_elevation);c.text(size/2,mini?area.top+area.height/2-10:270,reason,0,muted,mini?480:1000);
    }
}
void sky_choices(Canvas& c,const View& v,unsigned size){
    if(!v.sky_interaction||v.sky_interaction->candidates.empty())return;const auto& state=*v.sky_interaction;
    const int x=size==800?190:430,y=size==800?255:160,w=420;plus_card(c,{x,y,w,280});
    c.text(x+w/2,y+12,"Choose aircraft",1,white,w-32);
    for(unsigned row=0;row<4&&state.offset+row<state.candidates.size();++row){const auto& id=state.candidates[state.offset+row];std::string name=id;
        for(const auto& a:v.live.traffic.population)if(a.aircraft.icao24==id){name=plus_identity(a.aircraft);break;}
        c.text(x+w/2,y+55+row*45,name,0,white,w-40);}
    c.text(x+90,y+244,"Cancel",0,muted,160);if(state.candidates.size()>4)c.text(x+320,y+244,">",0,white,100);
}
void sky_selected_panel(Canvas& c,const View& v,const Aircraft* selected){
    plus_card(c,{24,486,1232,190});if(!selected){c.text(640,560,"No aircraft selected",1,muted,1100);return;}
    const auto& a=*selected;c.text(42,498,plus_identity(a),2,accent,235,false);c.text(290,500,airline_label(a),0,white,240,false);c.text(290,527,aircraft_label(a)+(a.registration.empty()?"":" · "+a.registration),0,muted,240,false);
    const auto flyby=sky_aircraft_flyby(v,selected);
    const auto image=v.live.selected_icao24==a.icao24?v.live.image:nullptr;
    if(image)plus_fit_image(c,image,{42,552,480,flyby?44:112});
    else category_marker(c,282,flyby?571:608,flyby?19:31,a,muted,true);
    if(flyby)sky_flyby_card(c,v.settings,*flyby,{42,602,480,63});
    const auto sky=v.settings.location?sky_position(*v.settings.location,sky_observer_height(v),a):std::nullopt;
    const auto distance=plus_distance(v,a);
    const std::array<std::string,6> values{{a.position&&v.settings.location?sky_direction(bearing_degrees(*v.settings.location,*a.position),c.german):"—",sky_angle(sky),distance?distance_value(*distance,v.settings):"—",altitude_value(a.barometric_altitude_ft?std::optional<double>{double(*a.barometric_altitude_ft)}:a.altitude_ft,v.settings),speed_value(a.speed_kt,v.settings),plus_vertical(a,v.settings)}};
    const auto vertical_state=plus_vertical_state(a);
    const char* labels[]={"BEARING","ELEVATION (EST.)","DISTANCE",a.barometric_altitude_ft?"ALTITUDE (BARO)":"ALTITUDE (EST.)","GROUND SPEED",vertical_state.c_str()};
    c.line(550,574,1230,574,grid);for(int x:{780,1010})c.line(x,503,x,656,grid);
    for(unsigned i=0;i<6;++i){const int x=550+(i%3)*230,y=498+(i/3)*85;c.text(x+14,y+10,labels[i],0,muted,188,false);if(i==5)plus_vertical_arrow(c,x+23,y+47,vertical_state,10,muted);c.text(x+(i==5?44:14),y+34,values[i],values[i].size()>12?0:1,white,i==5?165:188,false);}
    if(!sky_fresh(v,a))c.text(282,650,"Stale data",0,muted,230);
}
namespace {
constexpr PlusBox flybys_button{978,439,278,42}, flybys_back{1020,77,236,46};
constexpr std::size_t flyby_rows=5;
struct UpcomingFlyby {const Aircraft* aircraft; SkyFlyby forecast;};
void render_upcoming_flybys(Canvas& c,const View& v){
    const bool de=c.german;
    c.text(32,78,de?"Nächste Vorbeiflüge":"Upcoming flybys",2,white,730,false);
    c.text(34,126,de?"Prognose für die nächsten 5 Minuten":"Forecast for the next 5 minutes",0,muted,730,false);
    plus_card(c,flybys_back);
    c.text(1138,90,de?"< Zurück zur Ansicht":"< Back to panorama",0,white,208);
    std::vector<UpcomingFlyby> rows;
    for(const auto& item:v.live.traffic.population){
        const auto& aircraft=item.aircraft;
        if(const auto forecast=sky_aircraft_flyby(v,&aircraft);forecast&&forecast->distance_km<=v.settings.sky_distance_km)
            rows.push_back({&aircraft,*forecast});
    }
    const auto count=std::min(flyby_rows,rows.size());
    std::partial_sort(rows.begin(),rows.begin()+count,rows.end(),[](const auto& a,const auto& b){
        if(a.forecast.seconds==b.forecast.seconds)return a.aircraft->icao24<b.aircraft->icao24;
        return a.forecast.seconds<b.forecast.seconds;
    });
    if(!count){
        plus_card(c,{24,177,1232,430});
        c.text(640,373,de?"Keine verlässlichen Vorbeiflüge erwartet":"No reliable flyby estimates yet",1,muted,900);
        return;
    }
    c.text(110,180,de?"FLUGZEUG":"AIRCRAFT",0,muted,490,false);
    c.text(721,180,de?"VORBEIFLUG IN":"FLYBY IN",0,muted,220);
    c.text(945,180,de?"BLICKRICHTUNG":"LOOK TOWARD",0,muted,220);
    c.text(1146,180,de?"ENTFERNUNG":"DISTANCE",0,muted,170);
    for(std::size_t i=0;i<count;++i){
        const auto& row=rows[i];const auto& aircraft=*row.aircraft;
        const int y=210+83*int(i);
        plus_card(c,{24,y,1232,73});
        if(i==0)c.line(26,y+18,26,y+54,accent);
        category_marker(c,68,y+37,20,aircraft,i==0?accent:muted,true,true);
        c.text(110,y+9,plus_identity(aircraft),1,white,470,false);
        c.text(110,y+39,airline_label(aircraft,de)+" · "+aircraft_label(aircraft),0,muted,470,false);
        c.text(721,y+16,sky_countdown(row.forecast.seconds),2,i==0?accent:white,190);
        c.text(945,y+23,sky_flyby_direction(row.forecast,de),1,white,185);
        c.text(1146,y+23,distance_value(row.forecast.distance_km,v.settings),1,white,174);
    }
}
}
void render_sky_plus(Canvas& c,const View& v){
    if(v.sky_interaction&&v.sky_interaction->upcoming_flybys){
        render_upcoming_flybys(c,v);plus_feed_status(c,v,28,695,550);return;
    }
    c.text(40,65,"Viewing direction",0,muted,230,false);c.text(40,88,sky_direction(sky_centre(v),c.german),2,white,380,false);
    plus_card(c,{400,76,270,54});c.text(535,92,(c.german?"Umkreis ":"Range ")+distance_value(v.settings.sky_distance_km,v.settings),0,muted,250);
    plus_card(c,{686,76,300,54});c.text(836,92,"Elevation 0 - "+std::to_string(v.settings.sky_elevation)+"°",0,white,280);
    sky_reset(c,v,1280);sky_grid(c,v,1280);sky_targets(c,v,1280);sky_compass(c,v,1280);
    c.text(640,465,"Drag to turn",0,muted,350);
    plus_card(c,flybys_button);
    c.text(1117,451,c.german?"Nächste Vorbeiflüge  >":"Upcoming flybys  >",0,white,250);
    sky_selected_panel(c,v,plus_aircraft(v));plus_feed_status(c,v,28,695,550);sky_choices(c,v,1280);
}
void render_timeline(Canvas& c,const View& v,const PlusControls& controls){
    const auto* h=v.live.history.get();const auto mode=controls.timeline_mode.empty()?v.settings.timeline_mode:controls.timeline_mode;const auto period=controls.timeline_period.empty()?v.settings.timeline_period:controls.timeline_period;
    char today[16]{};
    std::tm local{};
    if(period=="today"&&timezone_local_time(v.settings.timezone_name,v.utc,local))
        std::strftime(today,sizeof(today),"%Y-%m-%d",&local);
    const bool matching=h&&period==h->requested_period&&h->mode==mode&&
        (!today[0]||h->period.empty()||h->period==today);const bool available=matching&&h->available;const bool de=c.german;
    c.line(36,22,22,37,white);c.line(22,37,36,52,white);c.text(64,20,de?"Verkehrsverlauf":"Traffic Timeline",2,white,730,false);
    plus_card(c,{970,12,282,48});c.text(986,22,"<",1,white,35,false);c.text(1110,24,matching&&!h->period.empty()?h->period:period=="today"?v.live.today.day:period,0,white,200);c.text(1220,22,matching&&h->period<v.live.today.day?">":"",1,white,30,false);
    const HistoryColumn* peak=nullptr;const HistoryColumn* quiet=nullptr;unsigned observed=0,partial=0,missing=0,future=0,minutes=0;std::size_t maximum=1;
    auto count=[&](const HistoryColumn& hour){return mode=="airlines"?hour.airlines:mode=="types"?hour.types:hour.aircraft;};
    // A closed hour needs 45 recorded minutes. For the current partial hour,
    // require 75% of elapsed minutes; an observed zero remains a valid value.
    auto state=[&](const HistoryColumn& hour){if(v.utc>0&&hour.utc>v.utc)return 2;const auto elapsed=v.utc>0&&hour.utc>0?unsigned(std::clamp<std::time_t>((v.utc-hour.utc)/60+1,1,60)):60u;return hour.measured_minutes>=std::max(1u,(elapsed*3+3)/4)?0:1;};
    if(matching)for(const auto& hour:h->hours){const int status=state(hour);minutes+=hour.measured_minutes;if(status==2){++future;continue;}maximum=std::max(maximum,count(hour));if(status==1){if(hour.measured_minutes)++partial;else ++missing;continue;}++observed;if(!peak||count(hour)>count(*peak))peak=&hour;if(!quiet||count(hour)<count(*quiet))quiet=&hour;}
    auto interval=[](const HistoryColumn* hour){if(!hour)return std::string("—");const auto label=hour->label.substr(0,5);const int next=(std::atoi(label.c_str())+1)%24;char end[12];std::snprintf(end,sizeof(end),"%02d:00",next);return label+"–"+end;};
    const std::array<std::string,4> values{{available?std::to_string(h->aircraft):"—",available?std::to_string(h->types):"—",available?std::to_string(h->airlines):"—",peak?std::to_string(count(*peak)):"—"}};
    const char* labels[]={"TOTAL AIRCRAFT","UNIQUE TYPES","AIRLINES","PEAK HOUR"};const char* german[]={"FLUGZEUGE GESAMT","EINDEUTIGE TYPEN","AIRLINES","SPITZENSTUNDE"};
    for(unsigned i=0;i<4;++i){const int x=24+i*311;plus_card(c,{x,76,299,104});c.text(x+16,88,de?german[i]:labels[i],0,muted,267,false);c.text(x+16,116,values[i],2,white,267,false);if(i==3)c.text(x+16,153,interval(peak),0,muted,267,false);}
    plus_card(c,{24,194,1232,304});c.text(44,207,mode=="airlines"?(de?"Eindeutige Airlines pro Stunde":"Unique airlines per hour"):mode=="types"?(de?"Eindeutige Typen pro Stunde":"Unique aircraft types per hour"):(de?"Flugzeuge pro Stunde":"Aircraft per hour"),1,white,750,false);
    c.text(1230,212,de?"Lokaler Kalendertag":"Local calendar day",0,muted,380,true);
    const unsigned step=std::max(1u,unsigned((maximum+3)/4)),scale=step*4;constexpr int left=86,top=274,bottom=428,width=1144;
    for(unsigned i=0;i<=4;++i){const int y=bottom-int(i)*154/4;c.line(left,y,left+width,y,grid);c.text(38,y-10,std::to_string(step*i),0,muted,42,false);}
    if(matching&&!h->hours.empty()){const double stride=double(width)/h->hours.size();for(unsigned i=0;i<h->hours.size();++i){const auto& hour=h->hours[i];const int x=left+int(i*stride)+3,w=std::max(2,int(stride)-6),status=state(hour);
        if(status==0||(status==1&&hour.measured_minutes)){const int height=count(hour)?std::max(3,int(count(hour)*154/scale)):1;const auto ink=status==1?muted:&hour==peak?accent:rgb(116,151,57);c.rect(x,bottom-height+3,w,std::max(0,height-3),ink);if(height>3){c.rect(x+3,bottom-height,w-6,3,ink);c.circle(x+3,bottom-height+3,3,ink,true);c.circle(x+w-4,bottom-height+3,3,ink,true);}if(count(hour))c.text(x+w/2,bottom-height-21,std::to_string(count(hour)),4,white,w+4);else c.text(x+w/2,bottom-20,"0",4,muted,w);}
        else if(status==1){for(int y=top;y<bottom;++y)for(int xx=0;xx<w;++xx)if((xx+y)%12<2)c.pixel(x+xx,y,grid);}
        else{c.line(x,bottom-10,x+w,bottom-10,grid);c.line(x,bottom,x+w,bottom,grid);}
        if(i%2==0||h->hours.size()<13)c.text(x+w/2,440,hour.label.substr(0,5),4,muted,std::max(40,int(stride)*2));
    }}
    if(!available){
        const bool read_failed=matching&&(h->unreadable_hours||(!h->status.empty()&&h->hours.empty()));
        c.text(640,342,read_failed?(de?"Lokaler Verlauf konnte nicht gelesen werden":"Local history could not be read"):
            matching?(de?"Noch keine Beobachtungen":"No observations recorded yet"):
                (de?"Verlauf wird geladen":"Loading traffic history"),1,muted,1050);
    }
    c.text(640,472,(de?"Erfasst ":"Observed ")+std::to_string(observed)+" h   /   "+(de?"Teilweise ":"Partial ")+std::to_string(partial)+" h   /   "+(de?"Keine Daten ":"No data ")+std::to_string(missing)+" h   /   "+(de?"Zukünftig ":"Future ")+std::to_string(future)+" h",0,muted,1100);
    const std::array<std::string,4> lower{{matching?std::to_string(observed)+" / "+std::to_string(h->hours.size())+" h":"—",interval(quiet),available?altitude_value(h->average_altitude_ft,v.settings):"—",available?std::to_string(h->special):"—"}};
    const char* bottom_labels[]={"HOURS OBSERVED","QUIETEST HOUR","AVG. ALTITUDE","SPECIAL AIRCRAFT"};const char* bottom_de[]={"ERFASSTE STUNDEN","RUHIGSTE STUNDE","MITTLERE HÖHE","BESONDERE FLUGZEUGE"};
    for(unsigned i=0;i<4;++i){const int x=24+i*311;plus_card(c,{x,512,299,108});c.text(x+16,525,de?bottom_de[i]:bottom_labels[i],0,muted,267,false);c.text(x+16,557,lower[i],1,white,267,false);if(i==1&&quiet)c.text(x+16,590,std::to_string(count(*quiet))+" "+mode,0,muted,267,false);}
    const char* modes[]={"aircraft","airlines","types"};const char* names[]={"Aircraft","Airlines","Types"};const char* names_de[]={"Flugzeuge","Airlines","Typen"};
    for(unsigned i=0;i<3;++i){const int x=24+i*166;plus_card(c,{x,642,158,44});if(mode==modes[i])c.rect(x+7,648,144,31,accent);c.text(x+79,653,de?names_de[i]:names[i],0,mode==modes[i]?background:white,144);}
    c.text(540,638,de?"Fehlende Zeiträume zählen nicht als Null":"Missing periods are excluded from rankings",0,muted,705,false);
    if(matching&&!h->hours.empty()){const unsigned coverage=unsigned(std::lround(100.*minutes/(h->hours.size()*60)));c.text(540,669,(de?"Erfassung: ":"Coverage: ")+std::to_string(coverage)+" % · "+(h->unreadable_hours?(de?"Stunden nicht lesbar":"Unreadable hours"):missing||partial?(de?"Teilerfassung":"Partial coverage"):(de?"Erfasste Minuten / lokaler Tag":"Recorded minutes / local day")),0,muted,705,false);}
}

}
bool sky_flybys_toggle_hit(int x,int y,bool open){return (open?flybys_back:flybys_button).contains(x,y);}
bool sky_reset_hit(unsigned size,int x,int y){return size==800?std::hypot(x-638,y-173)<=29:x>=1000&&x<1256&&y>=76&&y<130;}
bool sky_pan_hit(unsigned size,int x,int y){const auto a=sky_area(size);return x>=a.left&&x<=a.left+a.width&&y>=a.top&&y<=a.top+a.height;}
std::string sky_aircraft_hit(const View& v,unsigned size,int x,int y){double best=size==800?30:34;std::string selected;for(const auto& marker:sky_markers(v,size)){const double d=std::hypot(x-marker.x,y-marker.y);if(d<best){selected=marker.aircraft->icao24;best=d;}}return selected;}
std::string sky_tap(const View& v,unsigned size,int x,int y,SkyInteraction& state){
    if(!state.candidates.empty()){
        const int left=size==800?190:430,top=size==800?255:160;
        if(x>=left&&x<left+420&&y>=top+45&&y<top+225){const unsigned row=(y-top-45)/45,index=state.offset+row;
            if(index<state.candidates.size()){const auto id=state.candidates[index];state={};for(const auto& a:v.live.traffic.population)if(a.aircraft.icao24==id&&sky_fresh(v,a.aircraft))return id;return {};}}
        if(x>=left+220&&x<left+420&&y>=top+230&&y<top+280&&state.candidates.size()>4){state.offset=(state.offset+4)%state.candidates.size();return {};}
        state={};return {};
    }
    const auto markers=sky_markers(v,size);
    for(const auto& g:sky_groups(markers,size))if(g.members.size()>1&&std::abs(x-g.x)<=84&&std::abs(y-g.y)<=22){for(auto i:g.members)state.candidates.push_back(markers[i].aircraft->icao24);state.offset=0;return {};}
    return sky_aircraft_hit(v,size,x,y);
}
void render_sky_mini(Canvas& c,const View& v){
    c.set_theme(v.settings);
    c.clear(background);const auto* selected=plus_aircraft(v);
    c.text(400,48,"SKY VIEW",1,muted,280);c.text(400,97,"Viewing direction",0,muted,340);c.text(400,126,sky_direction(sky_centre(v),c.german),2,white,420);
    c.text(187,178,distance_value(v.settings.sky_distance_km,v.settings),0,muted,170);
    if(sky_changed(v))c.text(400,177,(c.german?"Vorgabe ":"Preset ")+sky_direction(v.settings.sky_bearing,c.german),0,muted,285);
    sky_reset(c,v,800);sky_grid(c,v,800);sky_targets(c,v,800);sky_compass(c,v,800);
    if(selected){const auto& a=*selected;
        const auto flyby=sky_aircraft_flyby(v,selected);
        const auto identity=plus_identity(a);const int measured=c.text_width(identity,2);
        c.text_scaled(533,flyby?550:566,identity,2,accent,290,measured?std::min(100u,std::max(1u,unsigned(29000/measured))):100);
        c.text(533,flyby?592:610,airline_label(a)+" · "+aircraft_label(a),0,muted,286);
        if(v.live.selected_icao24==a.icao24&&v.live.image)plus_fit_image(c,v.live.image,{140,flyby?550:576,285,flyby?62:82});
        else category_marker(c,282,flyby?583:617,28,a,muted,true);
        if(flyby)sky_flyby_card(c,v.settings,*flyby,{170,620,460,63});
        else c.line(240,666,560,666,muted,45);
        const auto sky=v.settings.location?sky_position(*v.settings.location,sky_observer_height(v),a):std::nullopt;const auto distance=plus_distance(v,a);
        const auto vertical_state=plus_vertical_state(a);
    const char* labels[]={"BEARING","ANGLE","DISTANCE"};const std::array<std::string,3> values{{v.settings.location&&a.position?sky_direction(bearing_degrees(*v.settings.location,*a.position),c.german):"—",sky_angle(sky),distance?distance_value(*distance,v.settings):"—"}};
        for(int i=0;i<3;++i){c.text(260+i*140,flyby?697:685,labels[i],4,muted,135);c.text(260+i*140,flyby?716:710,values[i],1,white,135);}
        if(!flyby&&!sky_fresh(v,a))c.text(533,642,"Stale data",4,muted,250);
    }else c.text(400,600,"No aircraft selected",1,muted,530);
    sky_choices(c,v,800);
}
