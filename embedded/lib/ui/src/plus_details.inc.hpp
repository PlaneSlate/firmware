// Plus details reuse the dashboard's fonts, image fitting, symbols and palette.
namespace {
std::string detail_local(bool de,const char* german,const char* english){return de?german:english;}
std::string detail_number(std::optional<double> value,double factor,const char* unit,unsigned digits=1){
    if(!value||!std::isfinite(*value))return "—";const double n=*value*factor;char text[64];std::snprintf(text,sizeof(text),"%.*f",int(digits),n);
    std::string result=text;if(result.size()>2&&result.substr(result.size()-2)==".0")result.resize(result.size()-2);
    auto end=result.find('.');if(end==std::string::npos)end=result.size();for(int at=int(end)-3;at>0;at-=3)result.insert(unsigned(at),"'");return result+" "+unit;
}
std::string detail_age(const Aircraft& a,Millis now,bool position){
    const auto reference=a.position_age_reference?a.position_age_reference:(position?std::nullopt:a.observed_at);
    const std::optional<double> age=position?(a.position_seen_seconds?std::optional<double>(*a.position_seen_seconds):std::nullopt):a.seen_seconds;
    if(!reference||!age||!std::isfinite(*age)||*age<0||now<*reference)return "—";
    const auto seconds=std::uint64_t(*age)+(now-*reference)/1000;
    return seconds<60?std::to_string(seconds)+" s":std::to_string(seconds/60)+" min";
}
void detail_paragraph(Canvas& c,int x,int y,int width,int height,const std::string& text,unsigned offset=0,unsigned font=1){
    const auto lines=wrapped(c,text.empty()?"—":text,font,width);const int line_height=font?32:23;const unsigned available=std::max(1,(height-(int(lines.size())*line_height>height?24:0))/line_height);
    const unsigned first=std::min(offset,lines.size()>available?unsigned(lines.size())-available:0);
    for(unsigned i=first;i<lines.size()&&i<first+available;++i)c.text(x,y+int(i-first)*(font?32:23),lines[i],font,white,width,false);
    if(lines.size()>available)c.text(x+width-130,y+height-22,c.german?"Mehr: wischen":"More: swipe",0,muted,130,false);
}
constexpr PlusBox description_link{512,568,184,36};
constexpr PlusBox squawk_previous{28,618,190,48},squawk_next{740,618,190,48};
constexpr unsigned squawk_page_rows=3;
constexpr int description_width=1128,description_line_height=34;
constexpr unsigned description_font=1,description_page_lines=16;
struct DescriptionPreview {int x,y,width;unsigned rows;};
DescriptionPreview description_preview(DetailKind kind){
    return kind==DetailKind::airline?DescriptionPreview{44,452,652,5}:DescriptionPreview{36,418,668,6};
}
std::string description_text(const PlusDetailState& state,bool german){
    if(!state.catalog)return {};
    const auto& catalog=*state.catalog;
    const bool airline=state.kind==DetailKind::airline;
    const auto& de=airline?catalog.airline_description_de:catalog.description_de;
    const auto& en=airline?catalog.airline_description_en:catalog.description_en;
    return german?(de.empty()?en:de):(en.empty()?de:en);
}
void detail_description_preview(Canvas& c,const PlusDetailState& state){
    const auto p=description_preview(state.kind);
    const auto text=description_text(state,c.german);
    const auto lines=wrapped(c,text.empty()?"—":text,0,p.width);
    for(unsigned i=0;i<std::min<std::size_t>(p.rows,lines.size());++i)
        c.text(p.x,p.y+int(i)*23,lines[i],0,white,p.width,false);
    if(lines.size()>p.rows){
        plus_card(c,description_link);
        c.text(description_link.x+description_link.w/2,description_link.y+9,
               detail_local(c.german,"Weiterlesen >","Read more >"),0,accent,description_link.w-16);
    }
}
auto description_lines(Canvas& c,const std::string& text){
    return wrapped(c,text.empty()?detail_local(c.german,"Keine Beschreibung im Katalog vorhanden.","No description available in the catalog."):text,
                   description_font,description_width);
}
unsigned detail_pages(std::size_t items,unsigned rows){return std::max(1u,unsigned((items+rows-1)/rows));}
unsigned detail_step_page(unsigned offset,unsigned pages,bool forward){
    const auto page=std::min(offset,pages-1);
    if(forward)return std::min(page+1,pages-1);
    return page?page-1:0;
}
void detail_description(Canvas& c,const PlusDetailState& state){
    const auto lines=description_lines(c,state.source_text);
    const auto pages=detail_pages(lines.size(),description_page_lines);
    const auto page=std::min(state.offset,pages-1);
    const auto first=page*description_page_lines;
    for(unsigned i=0;i<description_page_lines&&first+i<lines.size();++i)
        c.text(76,112+int(i)*description_line_height,lines[first+i],description_font,white,description_width,false);
    if(pages>1)c.text(640,668,std::to_string(page+1)+" / "+std::to_string(pages)+
                      detail_local(c.german," · Wischen"," · Swipe"),0,muted,450);
}
void detail_info_link(Canvas& c,int x,int y,const std::string& text){
    c.circle(x+12,y+13,11,muted);c.text(x+12,y+1,"i",0,muted,20);c.text(x+32,y+1,text,0,muted,190,false);
}
void detail_header(Canvas& c,const PlusDetailState& state,const View&,const std::string& title){
    for(int d=0;d<2;++d){c.line(48+d,27,34+d,43,white);c.line(34+d,43,48+d,59,white);}
    c.text(78,state.kind==DetailKind::livery?18:25,title,state.kind==DetailKind::livery?2:1,white,590,false);
    // Identity is right aligned independently of the screen title.
    c.rect(680,14,600,60,background);c.text(970,25,state.kind==DetailKind::livery?airline_label(state.aircraft)+" · "+aircraft_label(state.aircraft):plus_identity(state.aircraft)+" · "+(state.aircraft.registration.empty()?"—":state.aircraft.registration),1,accent,560);
    c.line(28,80,1252,80,grid);

}
void detail_star(Canvas& c,int x,int y,bool fill){
    std::array<std::pair<int,int>,10> points;for(unsigned i=0;i<10;++i){const double angle=(-90+int(i)*36)*3.141592653589793/180,r=i%2?7:17;points[i]={x+int(std::lround(r*std::cos(angle))),y+int(std::lround(r*std::sin(angle)))};}
    for(unsigned i=0;i<10;++i)c.line(points[i].first,points[i].second,points[(i+1)%10].first,points[(i+1)%10].second,accent);
    if(fill)for(int row=y-17;row<=y+17;++row){std::array<int,10> crossings{};unsigned count=0;
        for(unsigned i=0,j=9;i<10;j=i++){const auto a=points[i],b=points[j];if((a.second>row)!=(b.second>row))crossings[count++]=a.first+(row-a.second)*(b.first-a.first)/(b.second-a.second);}
        std::sort(crossings.begin(),crossings.begin()+count);for(unsigned i=1;i<count;i+=2)c.line(crossings[i-1],row,crossings[i],row,accent);
    }
}
void detail_inline_qr(Canvas& c,const View& v,const PlusDetailState& s,bool airline){
    plus_card(c,{746,510,506,164});if(!s.catalog)return;const auto& d=*s.catalog;bool fallback=false;
    const auto url=detail_article(airline?d.airline_wikipedia_de:d.wikipedia_de,airline?d.airline_wikipedia_en:d.wikipedia_en,v.settings.language=="de",fallback);
    if(!url.empty()){render_detail_qr(c,url,758,518,148);c.text(950,539,"Wikipedia >",1,accent,280,false);}
    else c.text(770,540,detail_local(c.german,"Kein Artikellink","No article link"),0,muted,190,false);
    c.text(950,575,fallback?detail_local(c.german,"Andere Artikelsprache","Alternate article language"):detail_local(c.german,"Mit Smartphone scannen","Scan with your phone"),0,muted,285,false);
    detail_info_link(c,950,626,detail_local(c.german,"Quellen & Hinweise","Sources & notes"));
}
void detail_type(Canvas& c,const View& v,const PlusDetailState& s){
    const bool de=v.settings.language=="de";const auto* d=s.catalog.get();
    c.text(36,100,d&&!d->manufacturer.empty()?d->manufacturer:"—",1,muted,670,false);
    c.text(36,134,d&&!d->model.empty()?d->model:aircraft_label(s.aircraft),3,white,670,false);
    c.text(36,199,"ICAO: "+(s.aircraft.type_icao.empty()?std::string("—"):s.aircraft.type_icao),1,accent,670,false);
    if(s.neutral)plus_fit_image(c,s.neutral,{36,238,668,166});else {Aircraft neutral;neutral.type_icao=s.aircraft.type_icao;category_marker(c,370,320,70,neutral,muted,true);}
    detail_description_preview(c,s);
    plus_card(c,{28,612,688,62});
    const std::array<std::string,3> classification{{d&&!d->engine_type.empty()?d->engine_type:"—",d&&!d->engine_count.empty()?d->engine_count:"—",d&&!d->wake_category.empty()?d->wake_category:"—"}};
    const char* labels[]={"Engine type","Engines","Wake category"};const char* german[]={"Triebwerkstyp","Triebwerke","Wirbelschleppe"};
    for(unsigned i=0;i<3;++i){const int x=44+i*224;if(i)c.line(x-12,622,x-12,664,grid);c.text(x,619,de?german[i]:labels[i],0,muted,210,false);c.text(x,645,classification[i],0,white,210,false);}
    plus_card(c,{746,96,506,400});c.text(766,111,detail_local(de,"FLUGZEUGTYPDATEN","AIRCRAFT TYPE DATA"),1,accent,466,false);
    const char* labels_de[]={"Länge","Spannweite","Gesamthöhe","Sitzplätze (typisch)","Max. Reichweite","MTOM"};
    const char* labels_en[]={"Length","Wingspan","Overall height","Typical seating","Max range","MTOM"};
    const auto dimension=[&](std::optional<double> n){return detail_number(n,v.settings.imperial?3.28084:1,v.settings.imperial?"ft":"m");};
    auto seats=d?d->typical_seats:std::string{};for(std::size_t at=0;(at=seats.find('-',at))!=std::string::npos;at+=3)seats.replace(at,1,"–");
    const std::array<std::string,6> values{{dimension(d?d->length_m:std::nullopt),dimension(d?d->span_m:std::nullopt),dimension(d?d->height_m:std::nullopt),!seats.empty()?seats:d&&d->seats_min&&d->seats_max?std::to_string(*d->seats_min)+"–"+std::to_string(*d->seats_max):"—",detail_number(d?d->range_km:std::nullopt,v.settings.imperial?.621371:1,v.settings.imperial?"mi":"km",0),detail_number(d?d->mtow_kg:std::nullopt,v.settings.imperial?2.20462:.001,v.settings.imperial?"lb":"t",0)}};
    for(unsigned i=0;i<6;++i){const int x=762+(i%2)*242,y=155+(i/2)*88;plus_card(c,{x,y,230,78});c.text(x+14,y+9,de?labels_de[i]:labels_en[i],0,muted,202,false);c.text(x+14,y+37,values[i],c.text_width(values[i],2)>202?1:2,white,202,false);}
    detail_paragraph(c,766,432,466,55,detail_local(de,"Typische Typdaten · nicht die beobachtete Konfiguration","Typical aircraft type specifications · Not the observed configuration"),0,0);
    detail_inline_qr(c,v,s,false);
}
void detail_airline(Canvas& c,const View& v,const PlusDetailState& s){
    const bool de=v.settings.language=="de";const auto* d=s.catalog.get();plus_card(c,{28,96,688,578});
    if(s.logo)plus_fit_image(c,s.logo,{44,110,std::min(400,int(s.logo->width)*2),78});
    if(const auto* group=displayed_alliance(v.live,s.aircraft))draw_alliance_badge(c,plus_alliance_badge,*group);
    else if(s.alliance_parent&&s.alliance_parent->alliance)draw_alliance_badge(c,plus_alliance_badge,*s.alliance_parent->alliance);
    c.text(44,202,d&&!d->airline_name.empty()?d->airline_name:detail_local(de,"Unbekannter Betreiber","Unknown operator"),3,white,540,false);
    detail_star(c,646,225,detail_watchlisted(v.settings,s.aircraft,true));
    c.text(44,271,d&&!d->full_name.empty()?d->full_name:"—",1,muted,650,false);
    if(d){plus_country(c,d->country_code,44,313);c.text(102,314,d->country.empty()?"—":d->country,0,muted,590,false);}
    plus_card(c,{44,360,652,74});const char* labels[]={"IATA","ICAO","CALLSIGN"};
    const std::array<std::string,3> ids{{d&&!d->iata.empty()?d->iata:"—",d&&!d->icao.empty()?d->icao:"—",d&&!d->callsign.empty()?d->callsign:"—"}};
    for(unsigned i=0;i<3;++i){const int x=60+i*214;if(i)c.line(x-10,370,x-10,424,grid);c.text(x,368,labels[i],0,muted,195,false);c.text(x,394,ids[i],1,white,195,false);}
    detail_description_preview(c,s);
    c.text(44,632,detail_local(de,"Lokale Kataloginformationen","Local catalog information"),0,muted,650,false);
    plus_card(c,{746,96,506,400});c.text(762,110,detail_local(de,"Lokal beobachtet · heute","Locally observed · today"),1,accent,474,false);
    const auto& stats=s.airline_day;const bool available=stats.available&&d&&!d->airline_id.empty();
    const char* labels_de[]={"Tagesbegegnungen","Eindeutige Flugzeuge"};const char* labels_en[]={"Daily encounters","Unique aircraft"};
    for(unsigned i=0;i<2;++i){const int x=762+i*242;plus_card(c,{x,154,230,91});c.text(x+12,164,de?labels_de[i]:labels_en[i],0,muted,206,false);c.text(x+12,192,available?std::to_string(i?stats.aircraft:stats.encounters):"—",2,white,206,false);}
    c.text(762,258,detail_local(de,"Top-Typen · eindeutige Flugzeuge","Top types · unique aircraft"),0,accent,474,false);
    for(unsigned i=0;available&&i<std::min(std::size_t(3),stats.types.size());++i){const auto& t=stats.types[i];const int y=289+int(i)*39;const double share=stats.aircraft?double(t.count)/stats.aircraft:0;char text[64];std::snprintf(text,sizeof(text),"%u · %.0f %%",unsigned(t.count),100*share);c.text(762,y,t.code,0,white,150,false);c.text(1000,y,text,0,muted,225,false);c.rect(762,y+27,470,5,grid);c.rect(762,y+27,int(470*std::clamp(share,0.,1.)),5,accent);}
    if(!available||stats.types.empty())c.text(762,305,detail_local(de,"Keine lokalen Beobachtungen","No local observations"),0,muted,470,false);
    c.text(762,416,detail_local(de,"Ausgewähltes Flugzeug","Selected aircraft"),0,accent,470,false);
    if(valid_aircraft_key(s.aircraft.icao24)){c.text(762,449,plus_identity(s.aircraft),1,white,215,false);c.text(985,444,s.aircraft.registration.empty()?"—":s.aircraft.registration,0,white,235,false);c.text(985,469,aircraft_label(s.aircraft)+" >",0,muted,235,false);}else c.text(762,452,detail_local(de,"Kein Flugzeug ausgewählt","No aircraft selected"),0,muted,470,false);
    detail_inline_qr(c,v,s,true);c.text(950,602,detail_local(de,"Erfassung unvollständig","Partial observation period"),0,muted,285,false);
}
std::optional<double> detail_measurement(const AircraftTrail::Measurement& p,unsigned tab,const Settings& settings){
    if(tab==0){if(!(p.flags&1))return {};return p.altitude_ft*(settings.imperial?1:.3048);}
    if(tab==1){if(!(p.flags&4))return {};const bool knots=settings.speed_knots;return p.speed_kt*(knots?1:settings.imperial?1.150779:1.852);}
    if(!(p.flags&8))return {};return p.vertical_fpm*(settings.imperial?1:.3048);
}
void detail_history(Canvas& c,const View& v,const PlusDetailState& s){
    const bool de=v.settings.language=="de";const char* tabs_de[]={"Höhe","Geschwindigkeit","Steigen / Sinken"};const char* tabs_en[]={"Altitude","Ground speed","Climb / descent"};
    for(unsigned i=0;i<3;++i){const int x=28+int(i)*408;c.text(x+204,105,de?tabs_de[i]:tabs_en[i],1,i==s.tab?accent:muted,390);c.rect(x,151,408,i==s.tab?3:1,i==s.tab?accent:grid);}
    const auto* trail=detail_trail(v.live.trails.get(),s.aircraft.icao24);double low=0,high=0;bool found=false;const AircraftTrail::Measurement* latest=nullptr;
    const unsigned source=s.tab==0?2:s.tab==2?16:0;
    bool barometric_seen=false,geometric_seen=false;
    if(trail)for(unsigned i=0;i<trail->measurement_count;++i){const auto& p=trail->measurement(i);if(v.now<p.at||v.now-p.at>=trail_lifetime)continue;const auto value=detail_measurement(p,s.tab,v.settings);if(!value||!std::isfinite(*value))continue;if(!found){low=high=*value;found=true;}low=std::min(low,*value);high=std::max(high,*value);latest=&p;
        if(source&&(p.flags&source))geometric_seen=true;
        else if(source)barometric_seen=true;
    }
    const bool imperial=v.settings.imperial,knots=v.settings.speed_knots;
    const std::string unit=s.tab==0?(imperial?"ft":"m"):s.tab==1?(knots?"kt":v.settings.imperial?"mph":"km/h"):(imperial?"ft/min":"m/min");
    auto format=[&](double value){return std::to_string(std::lround(value))+" "+unit;};
    const std::array<std::string,3> values{{latest?format(*detail_measurement(*latest,s.tab,v.settings)):"—",found?format(low):"—",found?format(high):"—"}};
    for(unsigned i=0;i<3;++i){const int x=28+i*416;plus_card(c,{x,178,392,108});c.text(x+18,190,i==0?detail_local(de,"Letzter Messwert","Latest measurement"):i==1?"Min · 5 min":"Max · 5 min",0,muted,356,false);c.text(x+18,223,values[i],2,white,356,false);}
    plus_card(c,{28,308,1224,344});c.text(48,321,std::string(de?tabs_de[s.tab]:tabs_en[s.tab])+detail_local(de," · letzte 5 Minuten"," · last 5 minutes"),1,white,1100,false);
    if(s.tab==2){low=std::min(0.,low);high=std::max(0.,high);}const double pad=std::max(s.tab==0?10.:1.,(high-low)*.12);low-=pad;high+=pad;
    constexpr int left=112,top=382,width=1100,height=192;auto y_value=[&](double val){return top+height-int(std::lround((val-low)/(high-low)*height));};
    for(unsigned i=0;i<5;++i){const int y=top+int(i)*height/4;c.line(left,y,left+width,y,grid);c.text(42,y-10,std::to_string(std::lround(high-(high-low)*i/4)),0,muted,64,false);}
    if(s.tab==2)c.line(left,y_value(0),left+width,y_value(0),muted);
    bool previous=false;int px=0,py=0;Millis at=0;unsigned flags=0;
    if(trail)for(unsigned i=0;i<trail->measurement_count;++i){const auto& p=trail->measurement(i);if(v.now<p.at||v.now-p.at>=trail_lifetime)continue;const auto value=detail_measurement(p,s.tab,v.settings);if(!value||!std::isfinite(*value)){previous=false;continue;}
        const int x=left+width-int((v.now-p.at)*width/trail_lifetime),y=y_value(*value);const auto ink=source&&(p.flags&source)?muted:accent;
        if(previous&&p.at>=at&&p.at-at<=75000&&!(p.flags&32)&&(!source||((flags^p.flags)&source)==0))
            draw_filled_history_segment(c,px,py,x,y,s.tab==2?y_value(0):top+height,ink);
        c.circle(x,y,latest==&p?6:4,ink,true);px=x;py=y;at=p.at;flags=p.flags;previous=true;
    }
    for(unsigned i=0;i<6;++i)c.text(left+int(i)*width/5,588,i==5?detail_local(de,"Jetzt","Now"):"-"+std::to_string(5-i)+" min",0,muted,110);
    if(!found)c.text(650,460,detail_local(de,"Noch keine Messwerte","No measurements yet"),1,muted,900);
    if(s.tab==1)c.text(640,623,detail_local(de,"Geschwindigkeit über Grund","Speed over ground"),0,muted,1120);
    else if(barometric_seen&&geometric_seen)
        c.text(640,623,detail_local(de,"Grün: barometrisch · Grau: geometrisch","Green: barometric · Gray: geometric"),0,muted,1120);
    else if(barometric_seen||geometric_seen)
        c.text(640,623,barometric_seen?detail_local(de,"Grün: barometrisch","Green: barometric"):
            detail_local(de,"Grau: geometrisch","Gray: geometric"),0,muted,1120);
    c.text(28,676,detail_local(de,"Letzte Messung · ","Latest measurement · ")+(latest?std::to_string((v.now-latest->at)/1000)+" s":"—"),0,muted,460,false);
    c.text(530,676,detail_local(de,"Empfangene Werte · Lücken bleiben sichtbar","Received values · gaps remain visible"),0,muted,550,false);
}
void detail_proximity(Canvas& c,const View& v,const PlusDetailState& s){
    const bool de=v.settings.language=="de";const auto home=v.settings.location;const auto pos=s.aircraft.position;
    constexpr PlusBox box{28,110,780,564};c.rect(box.x,box.y,box.w,box.h,rgb(15,37,41));const auto map=s.map;
    if(map&&map->image&&map->viewport.width&&map->viewport.height){
        const bool soften=v.settings.map_style=="osm"||map->fallback;
        const unsigned brightness=carto_brightness(v.settings.map_style);
        const auto& image=*map->image;
        if(image.width==unsigned(box.w)&&image.height==unsigned(box.h))c.image(box.x,box.y,image,soften,brightness);
        else for(int y=0;y<box.h;++y)for(int x=0;x<box.w;++x){
            const auto p=image.pixels[unsigned(y)*image.height/box.h*image.width+unsigned(x)*image.width/box.w];
            const unsigned r=p>>24,g=(p>>16)&255,b=(p>>8)&255,l=(54*r+183*g+19*b)/256;
            if(soften&&c.light){c.pixel_raw(box.x+x,box.y+y,light_map_color(r,g,b),((p&255)*15+127)/255);continue;}
            c.pixel_raw(box.x+x,box.y+y,soften?(c.light?rgb(215+l*35/255,224+l*28/255,214+l*35/255):rgb(12+l*35/100+r/10,25+l*35/100+g/10,30+l*35/100+b/10)):rgb(std::min(255u,r*brightness/100),std::min(255u,g*brightness/100),std::min(255u,b*brightness/100)),((p&255)*15+127)/255);
        }
        const auto project=[&](Position p){const auto xy=map->viewport.project(p);return std::pair<int,int>{box.x+int(std::lround(xy.first*box.w/map->viewport.width)),box.y+int(std::lround(xy.second*box.h/map->viewport.height))};};
        const auto clipped=[&](std::pair<int,int> a,std::pair<int,int> b,std::uint16_t ink){c.clipped_line(a.first-box.x,a.second-box.y,b.first-box.x,b.second-box.y,box.x,box.y,box.w,box.h,ink);};
        if(home&&pos&&valid_position(*home)&&valid_position(*pos)){
            const auto h=project(*home),p=project(*pos);
            const auto* trail=detail_trail(v.live.trails.get(),s.aircraft.icao24);if(trail)for(unsigned i=1;i<trail->count;++i){const auto& p0=trail->point(i-1);const auto& p1=trail->point(i);if(v.now>=p0.at&&v.now-p0.at<trail_lifetime&&!p1.starts_segment())clipped(project(p0.position()),project(p1.position()),accent);}
            clipped(h,p,white);c.circle(h.first,h.second,9,accent,true);c.circle(h.first,h.second,14,white);
            c.text(std::clamp(h.first+22,box.x+10,box.x+box.w-120),std::clamp(h.second-20,box.y+10,box.y+box.h-60),"HOME",0,white,110,false);
            c.text(std::clamp(p.first+25,box.x+10,box.x+box.w-180),std::clamp(p.second-30,box.y+10,box.y+box.h-60),plus_identity(s.aircraft),0,white,170,false);
            category_marker(c,p.first,p.second,24,s.aircraft,accent,true);c.line(box.x+52,box.y+39,box.x+52,box.y+19,white);c.line(box.x+46,box.y+26,box.x+52,box.y+19,white);c.line(box.x+58,box.y+26,box.x+52,box.y+19,white);
        }
        c.rect(box.x,box.y+box.h-27,box.w,27,background);c.text(box.x+10,box.y+box.h-23,map->attribution,0,muted,box.w-20,false);
        if(!map->loaded)c.text(448,box.y+box.h-64,detail_local(de,"Karte wird geladen / nicht verfügbar","Map loading / unavailable"),0,muted,790);
    }else c.text(448,350,detail_local(de,"Karte wird geladen / nicht verfügbar","Map loading / unavailable"),1,muted,790);
    plus_card(c,{828,110,424,94});plus_card(c,{828,218,424,100});plus_card(c,{828,332,424,76});plus_card(c,{828,422,424,208});
    if(home&&pos&&valid_position(*home)&&valid_position(*pos)){
        const double current=distance_km(*home,*pos);c.text(846,120,detail_local(de,"DISTANZ ZUM STANDORT","DISTANCE TO HOME"),0,muted,388,false);c.text(846,150,distance_value(current,v.settings),2,white,388,false);
        const auto bearing=bearing_degrees(*home,*pos);const char* directions[]={"N","NE","E","SE","S","SW","W","NW"};
        c.text(846,228,detail_local(de,"PEILUNG","BEARING"),0,muted,184,false);c.text(846,262,std::to_string(bearing)+"° · "+directions[((bearing+22)/45)%8],1,white,184,false);
        const auto* trail=detail_trail(v.live.trails.get(),s.aircraft.icao24);const auto estimate=proximity_estimate(trail,*home,v.now);
        c.text(1044,228,detail_local(de,"MIN. BEOBACHTET","MIN. OBSERVED"),0,muted,190,false);c.text(1044,262,estimate.minimum_km?distance_value(*estimate.minimum_km,v.settings):"—",1,white,190,false);c.text(1044,295,"5 min",0,muted,190,false);
        unsigned samples=0;double low=0,high=0;
        if(trail)for(unsigned i=0;i<trail->count;++i){const auto& p=trail->point(i);if(v.now<p.at||v.now-p.at>=trail_lifetime)continue;const auto distance=distance_km(*home,p.position());if(!samples){low=high=distance;}low=std::min(low,distance);high=std::max(high,distance);++samples;}
        c.text(846,341,!estimate.trend_known?detail_local(de,"Trend unbekannt","Trend unknown"):estimate.trend<0?detail_local(de,"Nähert sich","Approaching"):estimate.trend>0?detail_local(de,"Entfernt sich","Moving away"):detail_local(de,"Stabil","Stable"),1,accent,388,false);
        if(estimate.minimum_km&&samples>1)c.text(846,378,"+"+distance_value(std::max(0.,current-*estimate.minimum_km),v.settings)+detail_local(de," seit Minimum"," since minimum"),0,muted,388,false);
        c.text(846,433,detail_local(de,"DISTANZVERLAUF · 5 MIN","DISTANCE HISTORY · 5 MIN"),0,white,388,false);
        constexpr int left=890,top=475,width=340,height=107;const double pad=std::max(.2,(high-low)*.15);low-=pad;high+=pad;
        for(unsigned i=0;i<3;++i){const int y=top+int(i)*height/2;c.line(left,y,left+width,y,grid);c.text(836,y-10,distance_value(high-(high-low)*i/2,v.settings),4,muted,52,false);}
        bool previous=false;int px=0,py=0;Millis at=0;int minx=0,miny=0,lastx=0,lasty=0;double minimum=1e100;
        if(trail)for(unsigned i=0;i<trail->count;++i){const auto& p=trail->point(i);if(v.now<p.at||v.now-p.at>=trail_lifetime)continue;const auto distance=distance_km(*home,p.position());const int x=left+width-int((v.now-p.at)*width/trail_lifetime),y=top+height-int((distance-low)*height/(high-low));
            if(previous&&p.at>=at&&p.at-at<=75000&&!p.starts_segment()){for(int xx=px+1;xx<x;++xx){const int yy=py+(y-py)*(xx-px)/std::max(1,x-px);c.line(xx,yy,xx,top+height,accent,22);}c.line(px,py,x,y,accent);}
            c.circle(x,y,2,accent,true);if(distance<minimum){minimum=distance;minx=x;miny=y;}lastx=x;lasty=y;px=x;py=y;at=p.at;previous=true;
        }
        if(samples){c.circle(minx,miny,5,accent);c.circle(lastx,lasty,5,accent,true);}else c.text(1040,516,detail_local(de,"Keine Positionshistorie","No position history"),0,muted,370);
        c.text(846,603,"-5 min",0,muted,120,false);c.text(1140,603,detail_local(de,"Jetzt","Now"),0,muted,92,false);
    }else c.text(1040,151,!home?detail_local(de,"Standort fehlt","Home unavailable"):detail_local(de,"Position fehlt","No position"),1,muted,388);
    c.text(828,651,detail_local(de,"Letzte bekannte Position · ","Last known position · ")+detail_age(s.aircraft,v.now,true),0,muted,424,false);
}

void detail_identification(Canvas& c,const View& v,const PlusDetailState& s){
    const bool de=v.settings.language=="de";const auto& a=s.aircraft;
    if(a.ogn_only()){
        plus_card(c,{28,102,598,250});plus_card(c,{646,102,606,250});
        c.text(52,127,detail_local(de,"REGISTRIERUNG","REGISTRATION"),1,muted,550,false);
        c.text(52,179,a.registration.empty()?"—":a.registration,3,white,550,false);
        c.text(52,269,aircraft_label(a),1,accent,550,false);
        c.text(672,127,detail_local(de,"WETTBEWERBSKENNZEICHEN","COMPETITION NUMBER"),1,muted,550,false);
        c.text(672,179,a.ogn_competition.empty()?"—":a.ogn_competition,3,white,550,false);
        c.text(672,269,detail_local(de,"Positionsalter · ","Position age · ")+detail_age(a,v.now,true),1,accent,550,false);
        c.text(52,406,"Open Glider Network · ODbL",1,muted,1100,false);
        return;
    }
    plus_card(c,{28,102,598,250});plus_card(c,{646,102,606,250});plus_card(c,{28,372,598,190});plus_card(c,{646,372,606,302});
    plus_small_icon(c,65,138,2,accent);c.text(102,119,"SQUAWK",1,white,480,false);c.text(102,157,squawk_text(a.squawk),3,white,480,false);c.text(50,229,squawk_meaning(a.squawk,de),1,accent,554,false);
    detail_paragraph(c,50,274,554,69,squawk_explanation(a.squawk,de),0,0);
    auto hex=a.icao24;for(auto& ch:hex)if(ch>='a'&&ch<='f')ch-=32;
    c.text(672,119,"ICAO24",1,muted,550,false);c.text(672,172,valid_icao24(hex)?hex:"—",3,white,550,false);detail_paragraph(c,672,263,550,70,detail_local(de,"Sechsstellige hexadezimale 24-Bit-Adresse des Flugzeugs.","Six-digit hexadecimal 24-bit aircraft address."),0,0);
    c.text(50,391,detail_local(de,"ÜBER SQUAWK-CODES","ABOUT SQUAWK CODES"),1,white,554,false);
    detail_paragraph(c,50,439,554,115,detail_local(de,"Ein Squawk ist ein vierstelliger Mode-A-Code mit Ziffern von 0 bis 7. Er hilft der Flugsicherung bei der Zuordnung. Die Bedeutung hängt von Region und Zuweisung ab.","A squawk is a four-digit Mode A code using digits 0 to 7. It helps air traffic control identify traffic. The meaning depends on region and assignment."),0,0);
    plus_card(c,{28,582,598,92});c.text(50,595,detail_local(de,"Squawk-Code-Referenz >","Squawk Code Reference >"),1,accent,554,false);c.text(50,637,detail_local(de,"Häufige und besondere Transpondercodes","Common and special transponder codes"),0,muted,554,false);
    c.text(672,391,detail_local(de,"DATENEMPFANG","DATA RECEPTION"),1,white,550,false);
    c.text(672,438,s.provider.empty()?detail_local(de,"Quelle unbekannt","Source unavailable"):s.provider,1,accent,550,false);c.line(672,480,1226,480,grid);
    c.text(672,496,detail_local(de,"LETZTER ABRUF","LAST FETCH"),0,muted,265,false);c.text(960,496,detail_local(de,"POSITIONSALTER","POSITION AGE"),0,muted,265,false);
    c.text(672,529,v.live.traffic.last_success&&v.now>=*v.live.traffic.last_success?std::to_string((v.now-*v.live.traffic.last_success)/1000)+" s":"—",2,white,265,false);c.text(960,529,detail_age(a,v.now,true),2,white,265,false);
    const auto age=a.position_age_reference&&a.position_seen_seconds&&v.now>=*a.position_age_reference?std::optional<double>(*a.position_seen_seconds+(v.now-*a.position_age_reference)/1000.):std::nullopt;
    const bool position=a.position&&valid_position(*a.position);const bool fresh=position&&age&&std::isfinite(*age)&&*age>=0&&*age<60;
    c.text(672,613,!position?detail_local(de,"Keine Position verfügbar","No position available"):fresh?detail_local(de,"Aktuelle Position","Live position"):detail_local(de,"Letzte bekannte Position","Last known position"),1,accent,550,false);
}
void render_plus_detail(Canvas& c,const View& v){
    const auto& s=*v.detail;const bool de=v.settings.language=="de";
    if(s.kind==DetailKind::alliance){render_alliance_detail(c,v,s);return;}
    const char* names_de[]={"","Livery","Flugzeugtyp","Airline","Flugverlauf","Position & Nähe","Identifikation & Empfang","Squawk-Codes erklärt","Wikipedia","Quellen & Lizenz","Route","Beschreibung"};
    const char* names_en[]={"","Livery","Aircraft type","Airline","Flight history","Position & proximity","Identification & reception","Squawk codes explained","Wikipedia","Sources & licence","Route","Description"};
    detail_header(c,s,v,s.kind==DetailKind::livery&&!s.aircraft.registration.empty()?s.aircraft.registration:de?names_de[unsigned(s.kind)]:names_en[unsigned(s.kind)]);
    switch(s.kind){
    case DetailKind::livery:
        c.text(640,360,detail_local(de,"Zurück zur Flugzeugübersicht","Return to Aircraft Overview"),1,muted,1100);break;
    case DetailKind::type:detail_type(c,v,s);break;
    case DetailKind::airline:detail_airline(c,v,s);break;
    case DetailKind::history:detail_history(c,v,s);break;
    case DetailKind::proximity:detail_proximity(c,v,s);break;
    case DetailKind::identification:detail_identification(c,v,s);break;
    case DetailKind::squawks:{
        const auto& rules=squawk_rules();
        const auto pages=detail_pages(rules.size(),squawk_page_rows),page=std::min(s.offset,pages-1);
        const auto first=page*squawk_page_rows;
        for(unsigned i=first;i<rules.size()&&i<first+squawk_page_rows;++i){const auto& r=rules[i];const int y=108+int(i-first)*164;c.text(28,y,squawk_text(std::uint16_t(r.first))+" · "+r.scope+" · "+(de?r.title_de:r.title_en),1,s.aircraft.squawk&&*s.aircraft.squawk==r.first?accent:white,900,false);detail_paragraph(c,28,y+44,900,75,de?r.description_de:r.description_en,0,0);c.text(28,y+121,std::string(r.status)+" · "+r.checked,0,muted,900,false);c.line(28,y+153,930,y+153,grid);}
        if(page){plus_card(c,squawk_previous);c.text(123,632,detail_local(de,"< Vorherige","< Previous"),0,accent,174);}
        if(page+1<pages){plus_card(c,squawk_next);c.text(835,632,detail_local(de,"Weitere >","Next >"),0,accent,174);}
        c.text(479,632,std::to_string(page+1)+" / "+std::to_string(pages)+detail_local(de," · Hoch / runter wischen"," · Swipe up / down"),0,muted,488);
        c.text(479,675,detail_local(de,"Regionale Regeln nur als Referenz","Regional rules are reference only"),0,muted,488);
        render_detail_qr(c,"https://en.wikipedia.org/wiki/List_of_transponder_codes",980,170,272);c.text(1116,445,"Wikipedia >",0,muted,270);detail_info_link(c,980,490,de?"Quellen":"Sources");break;}
    case DetailKind::qr:render_detail_qr(c,s.url,384,110,512);c.text(640,642,detail_local(de,"Mit der Smartphone-Kamera scannen","Scan with your phone camera"),1,muted,1100);break;
    case DetailKind::description:detail_description(c,s);break;
    case DetailKind::sources:detail_paragraph(c,28,108,1224,530,s.source_text.empty()?detail_local(de,"Keine Quellenangaben im Katalog vorhanden.","No source metadata available in the catalog."):s.source_text,s.offset,0);break;
    default:break;
    }
}
}
bool plus_detail_reading_touch(PlusDetailState& state,const Settings& settings,Gesture gesture,int x,int y){
    if(state.kind==DetailKind::squawks){
        const bool previous=gesture==Gesture::down||(gesture==Gesture::tap&&squawk_previous.contains(x,y));
        const bool next=gesture==Gesture::up||gesture==Gesture::left||(gesture==Gesture::tap&&squawk_next.contains(x,y));
        if(!previous&&!next)return false;
        state.offset=detail_step_page(state.offset,detail_pages(squawk_rules().size(),squawk_page_rows),next);
        return true;
    }
    if(state.kind==DetailKind::description){
        if(gesture==Gesture::up||gesture==Gesture::left||gesture==Gesture::down){
            Canvas measure(nullptr,1280,720);measure.german=settings.language=="de";
            const auto pages=detail_pages(description_lines(measure,state.source_text).size(),description_page_lines);
            state.offset=detail_step_page(state.offset,pages,gesture!=Gesture::down);
        }
        return true;
    }
    if(gesture!=Gesture::tap||!description_link.contains(x,y)||
       (state.kind!=DetailKind::type&&state.kind!=DetailKind::airline))return false;
    Canvas measure(nullptr,1280,720);measure.german=settings.language=="de";
    auto text=description_text(state,measure.german);
    const auto preview=description_preview(state.kind);
    if(wrapped(measure,text,0,preview.width).size()<=preview.rows)return false;
    state.source_text=std::move(text);
    state.parent=state.kind;
    state.kind=DetailKind::description;
    state.offset=0;
    return true;
}
