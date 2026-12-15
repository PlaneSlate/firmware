// Plus route detail and the shared route stroke renderer.
std::optional<PlusRouteEstimate> plus_route_estimate(const RouteOverviewSnapshot& o,Millis now){
    if(!o.route||!o.aircraft.position||o.stale||!o.contact||now<*o.contact||now-*o.contact>=60000)return {};
    const auto& a=o.aircraft;
    if(a.position_seen_seconds&&(!std::isfinite(*a.position_seen_seconds)||*a.position_seen_seconds<0||*a.position_seen_seconds>=60))return {};
    if(a.position_age_reference&&(now<*a.position_age_reference||
       double(now-*a.position_age_reference)+a.position_seen_seconds.value_or(0)*1000>=60000))return {};
    const double total=distance_km(o.route->origin_position,o.route->destination_position);
    const double remaining=distance_km(*a.position,o.route->destination_position);
    if(!std::isfinite(total)||!std::isfinite(remaining)||total<.001)return {};
    const auto metrics=route_metrics(*o.route,*a.position);if(!metrics)return {};
    const double progress=metrics->progress;
    // Even a tiny positive remainder must never display a completed route.
    const unsigned percent=std::min(remaining>0?99u:100u,unsigned(std::lround(progress*100)));
    return PlusRouteEstimate{remaining,progress,percent};
}
namespace {
std::string plus_route_code(const std::string& iata,const std::string& icao){return !iata.empty()?iata:!icao.empty()?icao:"—";}
void plus_route_code_text(Canvas& c,int cx,int y,const std::string& text){
    // Scale the project's existing Jost face; no extra typeface or global font changes.
    const int width=std::min(260,c.text_width(text,3)+4);constexpr int height=64;
    std::vector<std::uint16_t> pixels(width*height,background);Canvas small(pixels.data(),width,height);small.light=c.light;small.clear(background);
    small.text(width/2,0,text,3,white,width);
    const int w=width*3/2,h=height*3/2;
    for(int row=0;row<h;++row)for(int col=0;col<w;++col){
        const double sx=std::max(0.,(col+.5)*2/3-.5),sy=std::max(0.,(row+.5)*2/3-.5);
        const int x0=int(sx),y0=int(sy),x1=std::min(x0+1,width-1),y1=std::min(y0+1,height-1);
        const double fx=sx-x0,fy=sy-y0;unsigned color=0;
        for(const auto channel:std::array<std::pair<unsigned,unsigned>,3>{{{11,31},{5,63},{0,31}}}){
            auto value=[&](int xx,int yy){return (pixels[yy*width+xx]>>channel.first)&channel.second;};
            const double top=value(x0,y0)*(1-fx)+value(x1,y0)*fx,bottom=value(x0,y1)*(1-fx)+value(x1,y1)*fx;
            color|=unsigned(std::lround(top*(1-fy)+bottom*fy))<<channel.first;
        }
        c.pixel_raw(cx-w/2+col,y+row,std::uint16_t(color));
    }
}
[[maybe_unused]] void plus_route_approx(Canvas& c,int x,int y){
    // Approximation sign, drawn from curves because the shared embedded font lacks U+2248.
    for(int row:{0,9})for(int i=0;i<24;++i){const int yy=y+row+int(std::lround(3*std::sin(i*2*3.141592653589793/24)));
        c.line(x+i,yy,x+i,yy+2,accent);}
}
struct PlusRouteStroke {double x,y,dx,dy;bool flown;};
// Keep the dash rhythm in screen pixels, regardless of route sampling or zoom.
void plus_route_segment(std::vector<PlusRouteStroke>& strokes,PlusBox box,double x,double y,double dx,double dy,bool flown,double& distance){
    const double length=std::hypot(dx,dy);if(length<.001)return;
    double begin=0,end=1;
    auto clip=[&](double p,double delta,double lo,double hi){
        if(std::abs(delta)<.001)return p>=lo&&p<=hi;
        double a=(lo-p)/delta,b=(hi-p)/delta;if(a>b)std::swap(a,b);
        begin=std::max(begin,a);end=std::min(end,b);return begin<end;
    };
    const auto put=[&](double a,double b){if(b>a)strokes.push_back({x+a*dx,y+a*dy,(b-a)*dx,(b-a)*dy,flown});};
    if(clip(x,dx,box.x-5,box.x+box.w+5)&&clip(y,dy,box.y-5,box.y+box.h+5)){
        if(flown)put(begin,end);
        else{constexpr double dash=15,gap=13,period=dash+gap;
            double pos=begin*length;
            double start=pos-std::fmod(distance+pos,period);
            for(;start<end*length;start+=period)put(std::max(pos,start)/length,std::min(end*length,start+dash)/length);
        }
    }
    if(!flown)distance=std::fmod(distance+length,28.);
}
void plus_route_strokes(Canvas& c,PlusBox box,const std::vector<PlusRouteStroke>& strokes,unsigned flown_alpha=106){
    int top=box.y+box.h,bottom=box.y;
    for(const auto& s:strokes){
        top=std::min(top,int(std::floor(std::min(s.y,s.y+s.dy)))-3);bottom=std::max(bottom,int(std::ceil(std::max(s.y,s.y+s.dy)))+3);
        if(!s.flown)for(int dy=-4;dy<=4;++dy)for(int dx=-4;dx<=4;++dx)if(dx*dx+dy*dy<=16)
            c.clipped_line(s.x-box.x+dx,s.y-box.y+dy,s.x+s.dx-box.x+dx,s.y+s.dy-box.y+dy,box.x,box.y,box.w,box.h,background,245,245);
    }
    // Composite each covered pixel once. Overlapping samples must not turn the
    // already-flown transparent stroke opaque, and both parts use one width.
    constexpr double radius=2.45,r2=radius*radius;
    for(int y=std::max(box.y,top);y<std::min(box.y+box.h,bottom+1);++y){
        std::array<std::uint8_t,1280> covered{};int left=box.x+box.w,right=box.x-1;
        for(const auto& s:strokes){if(y<std::min(s.y,s.y+s.dy)-radius||y>std::max(s.y,s.y+s.dy)+radius)continue;
            const int first=std::max(box.x,int(std::floor(std::min(s.x,s.x+s.dx)-radius)));
            const int last=std::min(box.x+box.w-1,int(std::ceil(std::max(s.x,s.x+s.dx)+radius)));
            const double len2=s.dx*s.dx+s.dy*s.dy;
            for(int x=first;x<=last;++x){const double xx=x-s.x,yy=y-s.y,t=len2>0?std::clamp((xx*s.dx+yy*s.dy)/len2,0.,1.):0.;
                const double rx=xx-t*s.dx,ry=yy-t*s.dy;
                if(rx*rx+ry*ry<=r2){covered[x-box.x]|=s.flown?1:2;left=std::min(left,x);right=std::max(right,x);}
            }
        }
        for(int x=left;x<=right;++x)if(covered[x-box.x])c.pixel_alpha(x,y,accent,(covered[x-box.x]&2)?255:flown_alpha);
    }
}
void render_plus_route(Canvas& c,const View& v){
    const auto& o=*v.route_details;const auto& a=o.aircraft;const auto* r=o.route?&*o.route:nullptr;
    const std::string origin=r?plus_route_code(r->origin_iata,r->origin):"—",destination=r?plus_route_code(r->destination_iata,r->destination):"—";
    const auto origin_name=r&&!r->origin_name.empty()?r->origin_name:"—",destination_name=r&&!r->destination_name.empty()?r->destination_name:"—";
    for(int d=0;d<2;++d){c.line(51+d,32,38+d,46,white);c.line(38+d,46,51+d,60,white);}c.text(78,29,"Route",1,white,150,false);
    const bool track=route_track_available(a);
    if(track)draw_route_track_button(c);
    const auto identity=o.flight.empty()?plus_identity(a):o.flight;const int identity_width=std::min(220,c.text_width(identity,1));
    c.text(1252-identity_width,29,identity,1,white,220,false);c.circle(1236-identity_width,44,3,muted,true);
    const auto airline=airline_label(a);const int limit=track?1218-identity_width-489:680;
    const int airline_width=std::min(limit,c.text_width(airline,1));
    c.text(1218-identity_width-airline_width,29,airline,1,accent,limit,false);c.line(28,82,1252,82,grid);
    plus_route_code_text(c,215,96,origin);plus_route_code_text(c,1065,96,destination);
    c.text(215,185,origin_name,1,muted,350);c.text(1065,185,destination_name,1,muted,350);
    const auto estimate=plus_route_estimate(o,v.now);
    if(estimate){
        const int aircraft_x=425+int(std::lround(430*estimate->progress));
        if(aircraft_x-33>425)c.line(425,145,aircraft_x-33,145,accent);
        if(aircraft_x+33<855)for(int x=aircraft_x+33;x<855;x+=16)c.line(x,145,std::min(x+8,855),145,muted);
        plane_marker(c,aircraft_x,145,22,90,accent,true);c.text(640,98,std::to_string(estimate->percent)+(c.german?" % abgeschlossen":" % completed"),0,accent,430);
    }else c.line(425,145,855,145,muted,150);
    c.line(845,137,855,145,accent);c.line(845,153,855,145,accent);
    c.line(28,220,1252,220,grid);
    plus_card(c,{28,230,598,80});plus_card(c,{646,230,606,80});
    const auto total=r?great_circle_route(*r):std::nullopt;
    c.text(48,238,c.german?"GESAMTDISTANZ":"TOTAL DISTANCE",0,muted,554,false);c.text(48,265,total?distance_value(total->distance_km,v.settings):"—",2,white,554,false);
    c.text(666,238,c.german?"VERBLEIBENDE DISTANZ":"REMAINING DISTANCE",0,muted,566,false);c.text(666,265,estimate?distance_value(estimate->remaining_km,v.settings):"—",2,white,566,false);
    constexpr PlusBox box{28,328,1224,346};c.rect(box.x,box.y,box.w,box.h,rgb(15,37,41));
    const auto path=r?great_circle_route(*r):std::nullopt;
    const auto* map=o.map.get();
    if(map&&map->image&&map->viewport.width&&map->viewport.height){
        const auto& im=*map->image;
        const bool dark=dark_map_style(v.settings.map_style)&&!map->fallback;
        for(int row=0;row<box.h;++row)for(int col=0;col<box.w;++col){
            const auto p=im.pixels[unsigned(row)*im.height/box.h*im.width+unsigned(col)*im.width/box.w];
            if(p==0x10272bffu){c.pixel(box.x+col,box.y+row,rgb(15,37,41));continue;}
            const unsigned red=p>>24,green=(p>>16)&255,blue=(p>>8)&255,l=(54*red+183*green+19*blue)/256;
            if(c.light){
                c.pixel_raw(box.x+col,box.y+row,map->fallback||map->attribution.find("CARTO")==std::string::npos?light_map_color(red,green,blue):rgb(red,green,blue));continue;
            }
            // Keep real place labels readable on both dark tiles and the light OSM fallback.
            const unsigned tone=dark?l:255-l;
            c.pixel_raw(box.x+col,box.y+row,c.light?rgb(250-tone*45/255,252-tone*40/255,249-tone*46/255):rgb(10+tone*50/100,29+tone*50/100,33+tone*50/100));
        }
    }
    // Only draw geography against the viewport that generated the tiles.
    if(r&&map&&map->image){
        const auto& viewport=map->viewport;
        auto project=[&](Position p){auto xy=viewport.project(p);return std::pair<int,int>{box.x+int(std::lround(xy.first*box.w/viewport.width)),box.y+int(std::lround(xy.second*box.h/viewport.height))};};
        if(path){std::vector<PlusRouteStroke> strokes;strokes.reserve(path->points.size()*2);double distance=0;
            const double complete=estimate?estimate->progress*(path->points.size()-1):0.;
            for(unsigned i=1;i<path->points.size();++i){const auto p=project(path->points[i-1]),q=project(path->points[i]);
                const double dx=q.first-p.first,dy=q.second-p.second;if(std::abs(dx)>=box.w*.75)continue;
                const double fraction=std::clamp(complete-(i-1),0.,1.);
                if(fraction>0)plus_route_segment(strokes,box,p.first,p.second,dx*fraction,dy*fraction,true,distance);
                if(fraction<1)plus_route_segment(strokes,box,p.first+dx*fraction,p.second+dy*fraction,dx*(1-fraction),dy*(1-fraction),false,distance);
            }
            plus_route_strokes(c,box,strokes);
        }
        const auto aircraft=a.position&&valid_position(*a.position)?project(*a.position):std::pair<int,int>{-100,-100};
        const auto inside=[&](const std::pair<int,int>& p,int margin){return p.first>=box.x+margin&&p.first<box.x+box.w-margin&&p.second>=box.y+margin&&p.second<box.y+box.h-margin;};
        const bool aircraft_visible=inside(aircraft,25);
        std::vector<PlusBox> occupied;
        if(aircraft_visible)occupied.push_back({aircraft.first-32,aircraft.second-32,64,64});
        const Position positions[]={r->origin_position,r->destination_position};
        std::array<std::pair<int,int>,2> markers;
        std::array<bool,2> visible{};
        for(unsigned i=0;i<2;++i){markers[i]=project(positions[i]);auto& p=markers[i];const auto actual=p;
            if(!(visible[i]=inside(p,7)))continue;
            // When geography coincides, tether the airport ring away from the aircraft.
            // The tether still anchors the airport to its true coordinates.
            if(aircraft_visible&&std::hypot(p.first-aircraft.first,p.second-aircraft.second)<42){
                double dx=p.first-aircraft.first,dy=p.second-aircraft.second,length=std::hypot(dx,dy);
                if(length<1){dx=i?1:-1;dy=-1;length=std::sqrt(2.);}
                p.first=aircraft.first+int(std::lround(dx/length*48));p.second=aircraft.second+int(std::lround(dy/length*48));
                p.first=std::clamp(p.first,box.x+7,box.x+box.w-8);p.second=std::clamp(p.second,box.y+7,box.y+box.h-8);
                c.line(actual.first,actual.second,p.first,p.second,muted,160);
            }
            occupied.push_back({p.first-10,p.second-10,20,20});
            c.circle(p.first,p.second,6,background,true);c.circle(p.first,p.second,6,accent);
        }
        for(unsigned i=0;i<2;++i){if(!visible[i])continue;const auto p=markers[i];const auto& text=i?destination:origin;
            const int width=c.text_width(text,1)+12,height=34;
            // Labels stay local to their airport; reserve only the actual credits
            // height, not an arbitrary 80px band at the bottom of the map.
            const int credits_height=map->attribution.empty()?0:12+int(wrapped(c,map->attribution,0,box.w-32).size())*21;
            const int label_bottom=box.y+box.h-credits_height-10;
            std::vector<std::pair<int,int>> offsets{{{-width/2,-height-14},{-width/2,14},{20,-height/2},{-width-20,-height/2},{20,-height-14},{-width-20,-height-14},{20,14},{-width-20,14}}};
            for(int radius:{52,80,108})for(int degree=0;degree<360;degree+=45){const double angle=degree*3.141592653589793/180;offsets.push_back({int(std::lround(radius*std::cos(angle)))-width/2,int(std::lround(radius*std::sin(angle)))-height/2});}
            for(unsigned candidate=0;candidate<offsets.size();++candidate){const auto offset=offsets[candidate];
                const PlusBox label{p.first+offset.first,p.second+offset.second,width,height};
                if(label.x<box.x+12||label.x+width>box.x+box.w-12||label.y<box.y+12||label.y+height>label_bottom)continue;
                bool overlap=false;for(const auto old:occupied)overlap|=plus_overlap(label,old);if(overlap)continue;
                if(candidate>=8)c.line(p.first,p.second,label.x+width/2,label.y+height/2,muted,210);
                c.rect(label.x,label.y,width,height,rgb(10,29,33));c.text(label.x+6,label.y+2,text,1,white,width-12,false);occupied.push_back(label);break;
            }
        }
        if(aircraft_visible){
            const bool track=a.heading_degrees&&std::isfinite(*a.heading_degrees)&&*a.heading_degrees>=0&&*a.heading_degrees<360;
            if(track)plane_marker(c,aircraft.first,aircraft.second,22,*a.heading_degrees,accent,true);
            else{c.circle(aircraft.first,aircraft.second,9,background,true);c.circle(aircraft.first,aircraft.second,7,accent,true);}
        }
    }
    // Round only the four map corners; no ornamental frame.
    constexpr int radius=10;
    for(int y=0;y<radius;++y)for(int x=0;x<radius;++x)if((radius-x)*(radius-x)+(radius-y)*(radius-y)>radius*radius){
        c.pixel(box.x+x,box.y+y,background);c.pixel(box.x+box.w-1-x,box.y+y,background);
        c.pixel(box.x+x,box.y+box.h-1-y,background);c.pixel(box.x+box.w-1-x,box.y+box.h-1-y,background);}
    if(map&&!map->attribution.empty()){
        const auto credits=wrapped(c,map->attribution,0,box.w-32);const int top=box.y+box.h-12-int(credits.size())*21;
        c.rect(box.x+10,top-3,box.w-20,box.y+box.h-top-7,rgb(10,29,33));
        for(unsigned i=0;i<credits.size();++i)c.text(box.x+16,top+i*21,credits[i],0,muted,box.w-32,false);
    }
    if(!map||!map->loaded){const bool coordinates=r&&valid_position(r->origin_position)&&valid_position(r->destination_position);
        c.text(box.x+20,box.y+14,coordinates?(!map?"Map loading":"Route map unavailable"):"Route unavailable",0,white,box.w-40,false);}
    c.text(640,688,c.german?"Fortschritt basiert auf Großkreisdistanz":"Progress based on great-circle distance",0,muted,1220,true);
}
}
void draw_mini_route_path(Canvas& c,const ObservedRoutePath& path,const MapViewport& viewport){
    const PlusBox box{0,0,int(c.width),int(c.height)};
    std::vector<PlusRouteStroke> strokes;
    strokes.reserve(path.points.size()*2);
    double dash_distance=0;
    for(unsigned i=1;i<path.points.size();++i){
        const auto start=viewport.project(path.points[i-1]),end=viewport.project(path.points[i]);
        const double dx=end.first-start.first,dy=end.second-start.second;
        if(std::abs(dx)>=box.w*.8)continue;
        plus_route_segment(strokes,box,start.first,start.second,dx,dy,i<=path.split,dash_distance);
    }
    plus_route_strokes(c,box,strokes,255);
}
