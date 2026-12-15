#include "planeslate/ui.hpp"
#include "planeslate/airport_icons.hpp"
#include "planeslate/plus_ui.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>
#include "planeslate/display_fonts.hpp"
#include "planeslate/local_time.hpp"
namespace planeslate::ui {
namespace {
constexpr auto airport_blue=rgb(157,216,255),airport_dark=rgb(12,20,32);
std::pair<int,int> point(unsigned size,const Settings& settings,const Airport& a,const MapFrame* map,Radius radius){
    if(map&&map->viewport.width){const auto p=map->viewport.project(a.position);return {std::lround(p.first),std::lround(p.second)};}
    if(!settings.location)return {-1000,-1000};
    const auto angle=bearing_degrees(*settings.location,a.position)*3.141592653589793/180;
    const auto distance=distance_km(*settings.location,a.position)/static_cast<unsigned>(radius)*size/2;
    return {int(size/2)+std::lround(std::sin(angle)*distance),int(size/2)-std::lround(std::cos(angle)*distance)};
}
bool visible(unsigned size,int x,int y){return std::hypot(x-int(size/2),y-int(size/2))<=int(size/2)-(size==800?20:13);}
const char* type_name(AirportType t,bool de){
    const char* en[]={"Large airport","Medium airport","Small airfield","Heliport","Seaplane base","Balloonport","Closed airport"};
    const char* german[]={"Grosser Flughafen","Mittlerer Flughafen","Kleiner Flugplatz","Heliport","Wasserflugplatz","Ballonstartplatz","Geschlossen"};
    return (de?german:en)[std::min(unsigned(t),6u)];
}
std::vector<const AirportFacility*> facilities(const Airport& a){
    std::vector<const AirportFacility*> out;
    for(const auto& f:a.facilities){
        if(a.type==AirportType::closed||!f.closed){
            if((a.type==AirportType::large||a.type==AirportType::medium||a.type==AirportType::small)&& (f.helipad()||f.surface=="WATER"))continue;
            out.push_back(&f);
        }
    }
    return out;
}
std::string number(std::optional<double> value,const char* unit){if(!value)return "—";char b[48];std::snprintf(b,sizeof(b),"%.0f%s",*value,unit);return b;}
std::string passengers(const Airport& a,bool de){
    if(!a.passengers||!a.passengers_year)return "—";
    if(*a.passengers<1000000)return std::to_string(*a.passengers);
    char b[64];std::snprintf(b,sizeof(b),"%.1f %s",*a.passengers/1e6,de?"Mio.":"million");std::string value=b;const auto dot=value.find('.');if(de&&dot!=std::string::npos)value[dot]=',';return value;
}
const char* surface(const std::string& s,bool de){
    if(s=="CON"||s=="CONCRETE")return de?"Beton":"Concrete";
    if(s=="ASP"||s=="ASPH"||s=="ASPHALT")return de?"Asphalt":"Asphalt";
    if(s=="GRASS"||s=="TURF")return de?"Gras":"Grass";
    if(s=="WATER")return de?"Wasser":"Water";
    return nullptr;
}
}
void airport_symbol(Canvas& c,int x,int y,unsigned diameter,AirportType type,bool filled){
    const auto radius=int(diameter/2)-1;
    c.circle(x,y,radius,airport_dark,true);
    if(filled)c.circle(x,y,radius,airport_blue,true);
    else {c.circle(x,y,radius,airport_blue);if(diameter>=48)c.circle(x,y,radius-1,airport_blue);}
    const auto& mask=airport_masks[std::min(unsigned(type),6u)];
    for(unsigned row=0;row<diameter;++row)for(unsigned col=0;col<diameter;++col){
        const unsigned sx=col*64/diameter,sy=row*64/diameter;
        if(mask[sy*8+sx/8]&(1u<<(sx%8)))c.pixel(x-int(diameter/2)+col,y-int(diameter/2)+row,filled?airport_dark:airport_blue);
    }
}
void draw_airports(Canvas& c,const Settings& settings,const LiveSnapshot& live,const MapFrame* map,Radius radius){
    if(!settings.show_airports||!live.airports)return;
    for(const auto& a:*live.airports){if(!airport_enabled(settings,a.type))continue;const auto p=point(c.size,settings,a,map,radius);if(visible(c.size,p.first,p.second))airport_symbol(c,p.first,p.second,c.size==800?36:24,a.type,!a.iata.empty());}
}
const Airport* airport_hit(unsigned size,const Settings& settings,const LiveSnapshot& live,int x,int y,const MapFrame* projected){
    const auto* map=projected?projected:live.radar_map.get();
    const auto& population=live.radar_population.empty()?live.traffic.population:live.radar_population;
    // Aircraft are painted above airports and retain tap priority where targets overlap.
    if(!settings.show_airports)return nullptr;
    if(!radar_hit(size,settings.radius,population,x,y,map).empty()||!live.airports||std::hypot(x-int(size/2),y-int(size/2))>size/2)return nullptr;
    const Airport* found=nullptr;double best=size==800?25:22;
    for(const auto& a:*live.airports){if(!airport_enabled(settings,a.type))continue;const auto p=point(size,settings,a,map,settings.radius);const auto d=std::hypot(x-p.first,y-p.second);if(visible(size,p.first,p.second)&&d<best){best=d;found=&a;}}
    return found;
}
namespace {
std::string airport_code(const Airport& a,bool combined){
    std::string code=a.iata;
    if(!a.icao.empty()&&(combined||code.empty()))code+=(code.empty()?"":" · ")+a.icao;
    if(code.empty())code=a.ident.empty()?a.name:a.ident;
    return code.empty()?"—":code;
}
std::string description(const Airport& a,bool de){
    if(de&&!a.description_de.empty())return a.description_de;
    if(!de&&!a.description_en.empty())return a.description_en;
    if(!a.description.empty())return a.description;
    return de?a.description_en:a.description_de;
}
std::vector<std::string> lines(Canvas& c,const std::string& value,unsigned face,int width){
    std::vector<std::string> result;std::istringstream words(value);std::string word,line;
    while(words>>word){auto next=line.empty()?word:line+" "+word;if(!line.empty()&&c.text_width(next,face)>width){result.push_back(line);line=word;}else line=next;}
    if(!line.empty())result.push_back(line);return result;
}
const char* facility_heading(AirportType t,bool de,bool singular=false){
    if(t==AirportType::heliport)return de?(singular?"Landeplatz":"Landeplätze"):(singular?"Helipad":"Helipads");
    if(t==AirportType::seaplane)return de?(singular?"Wasserfläche":"Wasserflächen"):(singular?"Water area":"Water areas");
    if(t==AirportType::balloon)return de?(singular?"Startfläche":"Startflächen"):(singular?"Launch area":"Launch areas");
    return de?(singular?"Piste":"Pisten"):(singular?"Runway":"Runways");
}
std::string dimension(std::optional<double> v,const Settings& s,bool suffix=true){return number(v?std::optional<double>(*v*(s.imperial?3.280839895:1)):std::nullopt,suffix?(s.imperial?" ft":" m"):"");}
std::string material(const std::string& raw,bool de){auto s=raw;for(auto& c:s)if(c>='a'&&c<='z')c-=32;const auto* label=surface(s,de);return label?label:s.empty()?"—":raw;}
struct Metric {std::string label,value;};
std::array<Metric,4> airport_metrics(const Airport& a,const Settings& s,const std::vector<const AirportFacility*>& rows){
    const bool de=s.language=="de";std::optional<double> longest;const AirportFacility* biggest=nullptr;double area=-1;
    for(const auto* f:rows){if(f->length_m&&(!longest||*f->length_m>*longest))longest=f->length_m;if(f->length_m&&f->width_m&&(*f->length_m) * (*f->width_m)>area){area=(*f->length_m) * (*f->width_m);biggest=f;}}
    const auto count=a.facilities.empty()?"—":std::to_string(rows.size());
    std::string belag="—";
    for(const auto* f:rows){const auto v=material(f->surface,de);if(belag=="—")belag=v;else if(v!="—"&&v!=belag){belag=de?"Gemischt":"Mixed";break;}}
    const Metric count_m{facility_heading(a.type,de),count};
    const Metric longest_m{de?(a.type==AirportType::seaplane?"LÄNGSTE FLÄCHE":"LÄNGSTE PISTE"):"LONGEST",dimension(longest,s)};
    const Metric area_m{de?"GRÖSSTE FLÄCHE":"LARGEST AREA",biggest?dimension(biggest->length_m,s,false)+" × "+dimension(biggest->width_m,s):"—"};
    const Metric surface_m{de?"BELAG":"SURFACE",belag};
    const Metric height_m{de?"HÖHE":"ELEVATION",dimension(a.elevation_m,s)};
    const Metric scheduled{de?"LINIENVERKEHR":"SCHEDULED",a.scheduled_service?(*a.scheduled_service?(de?"Ja":"Yes"):(de?"Nein":"No")):"—"};
    const Metric pax{a.passengers&&a.passengers_year?(de?"PASSAGIERE · ":"PASSENGERS · ")+std::to_string(a.passengers_year):(de?"PASSAGIERE / JAHR":"PASSENGERS / YEAR"),passengers(a,de)};
    if(a.type==AirportType::large)return {{{de?"GATES":"GATES",a.gates?std::to_string(*a.gates):"—"},pax,count_m,longest_m}};
    if(a.type==AirportType::medium)return {{scheduled,pax,count_m,longest_m}};
    if(a.type==AirportType::seaplane)return {{count_m,longest_m,scheduled,height_m}};
    if(a.type==AirportType::heliport||a.type==AirportType::balloon)return {{count_m,area_m,surface_m,height_m}};
    return {{count_m,longest_m,surface_m,height_m}};
}
void metric(Canvas& c,int x,int y,const Metric& m,bool large){
    auto label=m.label;for(auto& ch:label)if(ch>='a'&&ch<='z')ch-=32;
    c.text(x,y,label,large?0:4,muted,large?265:155);
    c.text(x,y+(large?31:23),m.value,large?2:1,white,large?265:155);
}
void hero(Canvas& c,const std::string& code){
    if(c.size!=800||c.text_width(code,3)>280||code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789- .:")!=std::string::npos){c.text(c.size/2,c.size==800?174:72,code,3,white,c.size==800?560:280);return;}
    const auto& f=font::faces[3];int x=400-c.text_width(code,3);
    for(unsigned char ch:code){const auto* end=std::end(font::codepoints);const auto* p=std::lower_bound(std::begin(font::codepoints),end,ch);const auto index=p==end||*p!=ch?'?'-32:p-std::begin(font::codepoints);const auto& g=f.glyphs[index];
        for(unsigned row=0;row<g.height;++row)for(unsigned col=0;col<g.width;++col){const unsigned n=row*g.width+col,v=f.pixels[g.offset+n/2],alpha=n%2?v&15:v>>4;if(alpha)for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx)c.pixel(x+2*col+dx,145+2*row+dy,white,alpha);}x+=2*g.advance;}
}
}
unsigned airport_pages(const Airport& a,unsigned size,bool de){
    Canvas measure(nullptr,size);const auto text=lines(measure,description(a,de),size==800?1:0,size==800?560:285);
    return 1+std::max(1u,unsigned((facilities(a).size()+2)/3))+std::max(1u,unsigned((text.size()+(size==800?4:3))/(size==800?5:4)))+(size==800?1:0);
}
bool airport_back_hit(unsigned size,int x,int y){return x>=int(size/2)-(size==800?190:115)&&x<=int(size/2)+(size==800?190:115)&&y>=(size==800?675:299)&&y<=(size==800?730:332);}
static void airport_card(Canvas& c,int x,int y,int w,int h){
    constexpr int radius=9;
    for(int row=0;row<h;++row){
        const int dy=std::max({0,radius-row,row-(h-radius-1)});
        const int inset=radius-int(std::sqrt(radius*radius-dy*dy));
        c.pixel(x+inset,y+row,grid);c.pixel(x+w-1-inset,y+row,grid);
    }
    c.line(x+radius,y,x+w-1-radius,y,grid);c.line(x+radius,y+h-1,x+w-1-radius,y+h-1,grid);
}
static std::string short_profile(const Airport& airport,bool de){
    constexpr unsigned limit=160;
    std::istringstream input(description(airport,de));std::string word,text;
    while(input>>word){if(!text.empty())text+=' ';text+=word;}
    unsigned chars=0;std::size_t cut=0;
    for(std::size_t i=0;i<text.size();++i)if((static_cast<unsigned char>(text[i])&0xc0)!=0x80){
        if(++chars==limit)cut=i;
        if(chars>limit){text.resize(cut);while(!text.empty()&&text.back()==' ')text.pop_back();text+="…";break;}
    }
    return text;
}
void render_plus_airport_overview(Canvas& c,const View& v){
    const auto& a=*v.airport_details;const bool de=v.settings.language=="de";
    const auto rows=facilities(a);
    c.text(27,19,"<",1,white,28,false);
    c.text(75,18,de?"Flughafen":"Airport",1,white,330,false);
    c.text(1248-c.text_width(airport_code(a,true),1),18,airport_code(a,true),1,accent,360,false);
    c.line(24,61,1256,61,grid);
    c.text(28,79,a.name,3,white,1180,false);
    c.text(28,138,a.city.empty()?a.country:a.city+" · "+a.country,1,muted,900,false);
    const auto metrics=airport_metrics(a,v.settings,rows);
    for(unsigned i=0;i<metrics.size();++i){
        const int x=24+int(i)*311;
        airport_card(c,x,185,299,91);
        auto label=metrics[i].label;for(auto& ch:label)if(ch>='a'&&ch<='z')ch-=32;
        c.text(x+16,198,label,0,muted,267,false);
        c.text(x+16,224,metrics[i].value,2,white,267,false);
    }
    airport_card(c,24,294,576,310);
    airport_card(c,616,294,640,310);
    c.text(44,312,facility_heading(a.type,de),1,white,540,false);
    if(rows.empty())c.text(44,369,de?"Keine Pistenangaben vorhanden":"No runway details available",0,muted,535,false);
    for(unsigned i=0;i<std::min(5u,unsigned(rows.size()));++i){
        const auto& f=*rows[i];const int y=352+int(i)*43;
        c.line(44,y,579,y,grid);
        c.text(44,y+10,f.first+(f.second.empty()?"":" / "+f.second),1,white,128,false);
        c.text(180,y+12,dimension(f.length_m,v.settings,false)+" × "+dimension(f.width_m,v.settings),0,white,162,false);
        c.text(352,y+12,material(f.surface,de)+" · "+(f.lighted?(de?"beleuchtet":"lighted"):(de?"unbeleuchtet":"unlighted")),0,muted,219,false);
    }
    if(rows.size()>5)c.text(44,573,v.navigation.mode==Mode::airport?
        (de?"5 von ":"5 of ")+std::to_string(rows.size()):(de?"Weitere Pisten auf der nächsten Seite":"More runways on the next page"),0,muted,535,false);
    c.text(636,312,de?"Kurzprofil":"Airport profile",1,white,600,false);
    const auto profile=lines(c,short_profile(a,de),0,596);
    for(unsigned i=0;i<std::min(4u,unsigned(profile.size()));++i){
        auto line=profile[i];if(i==3&&profile.size()>4)line+=" …";
        c.text(636,356+i*25,line,0,muted,600,false);
    }
    if(profile.empty())c.text(636,356,de?"Keine Kurzbeschreibung hinterlegt":"No short description available",0,muted,596,false);
    const auto& link=a.website.empty()?a.wikipedia_url:a.website;
    if(!link.empty()&&render_qr(c,696,475,2,link)){
        c.text(770,493,a.website.empty()?"Wikipedia":de?"Flughafen-Website":"Airport website",1,accent,455,false);
        c.text(770,526,de?"Mit dem Handy öffnen":"Scan to open",0,muted,455,false);
    }
    if(v.navigation.mode==Mode::airport){
        airport_card(c,24,626,276,56);
        c.text(162,643,de?"Zurück zur Karte":"Back to map",1,accent,250);
        return;
    }
    airport_card(c,24,626,276,56);
    c.text(162,643,de?"Zurück zum Radar":"Back to Radar",1,white,250);
    airport_card(c,328,626,392,56);
    c.text(524,643,de?"Flughafenkarte öffnen  >":"Open airport map  >",1,accent,365);
    if(v.settings.weather_enabled){
        airport_card(c,1030,626,226,56);
        c.text(1143,643,de?"Wetter  >":"Weather  >",1,white,200);
    }
}
void render_plus_airport_navigation(Canvas& c,const View& v){
    if(v.navigation.page==3){
        std::tm time{};
        const auto* weather=v.live.weather.get();
        if(!weather||!v.airport_details||distance_km(weather->location,v.airport_details->position)>=.1||!timezone_local_time(weather->timezone,v.utc,time))
            c.text(24,18,"UTC",0,muted,130,false);
    }
    render_page_dots(c,v.settings,Mode::airport,v.navigation.page,false,703);
    c.rect(1175,0,58,56,background);
    for(int y:{19,30,41})c.circle(1204,y,3,white,true);
}
void render_plus_airport_logo(Canvas& c,const View& v,int right){
    if(!v.airport_details||v.live.airport_logo_id!=v.airport_details->id||!v.live.airport_logo)return;
    const auto& image=*v.live.airport_logo;
    const double scale=std::min({1.,135./image.width,34./image.height});
    const unsigned width=std::max(1u,unsigned(image.width*scale)),height=std::max(1u,unsigned(image.height*scale));
    const int x=right-int(width),y=28-int(height)/2;
    if(!c.light)c.rect(x-6,y-4,width+12,height+8,rgb(244,246,239));
    for(unsigned row=0;row<height;++row)for(unsigned col=0;col<width;++col){
        const auto p=image.pixels[(row*image.height/height)*image.width+col*image.width/width];
        if(p&255)c.pixel_alpha_raw(x+col,y+row,rgb(p>>24,(p>>16)&255,(p>>8)&255),p&255);
    }
}
void render_plus_airport_movements(Canvas& c,const View& v){
    const bool de=v.settings.language=="de",arrivals=v.airport_board_arrivals;
    c.text(24,18,de?"Beobachtete Bewegungen":"Observed movements",1,white,650,false);
    if(v.airport_details)c.text(687,19,airport_code(*v.airport_details,true),1,accent,185,false);
    render_plus_airport_logo(c,v,1048);
    c.line(24,61,1256,61,grid);
    for(int tab:{0,1}){
        const int x=airport_board_tabs_x+tab*(airport_board_tab_width+airport_board_tab_gap);
        const bool active=arrivals==(tab==0);
        airport_card(c,x,airport_board_tabs_y,airport_board_tab_width,airport_board_tab_height);
        if(active)c.rect(x+12,airport_board_tabs_y+airport_board_tab_height-3,airport_board_tab_width-24,3,accent);
        c.text(x+airport_board_tab_width/2,airport_board_tabs_y+10,
            tab==0?(de?"Landungen":"Arrivals"):(de?"Starts":"Departures"),1,active?accent:muted,airport_board_tab_width-20);
    }
    constexpr int heading_y=146,first_row_y=175,row_height=66;
    constexpr int time_x=40,flight_x=162,airport_x=468,livery_center=1008,runway_center=1182;
    c.text(time_x,heading_y,de?"Zeit":"Time",0,muted,104,false);
    c.text(flight_x,heading_y,de?"Flug · Airline":"Flight · Airline",0,muted,280,false);
    c.text(airport_x,heading_y,arrivals?(de?"Herkunft":"Origin"):(de?"Ziel":"Destination"),0,muted,425,false);
    c.text(livery_center,heading_y,"Livery",0,muted,180);
    c.text(runway_center,heading_y,de?"Landebahn":"Runway",0,muted,133);
    const auto* weather=v.live.weather.get();
    const std::string zone=weather&&v.airport_details&&distance_km(weather->location,v.airport_details->position)<.1?weather->timezone:std::string{};
    std::array<const AirportMovement*,airport_board_rows> rows{};unsigned count=0;
    if(v.live.airport_movements)for(const auto& row:*v.live.airport_movements)if(row.arrival==arrivals){
        rows[count++]=&row;if(count==rows.size())break;
    }
    for(unsigned row=0;row<rows.size();++row){
        const int y=first_row_y+int(row)*row_height;
        c.line(24,y,1256,y,grid);
        const auto* entry=rows[row];
        if(!entry)continue;
        std::tm time{};char clock[6]{};
        if(!zone.empty()&&timezone_local_time(zone,entry->utc,time))std::strftime(clock,sizeof(clock),"%H:%M",&time);
        else if(const auto* utc=std::gmtime(&entry->utc))std::strftime(clock,sizeof(clock),"%H:%M",utc);
        c.text(time_x,y+21,clock,1,muted,104,false);
        c.text(flight_x,y+9,entry->flight,1,white,280,false);
        if(entry->aircraft)c.text(flight_x,y+38,airline_label(*entry->aircraft,de),0,muted,280,false);
        const auto& name=entry->other_airport_name;
        const auto airport_lines=name==entry->other_airport?std::vector<std::string>{}:lines(c,name,1,435);
        if(!airport_lines.empty()){
            c.text(airport_x,y+(airport_lines.size()>1?9:21),airport_lines.front(),1,white,435,false);
            if(airport_lines.size()>1)c.text(airport_x,y+36,airport_lines[1]+(airport_lines.size()>2?" …":""),1,white,435,false);
        }
        if(const auto& image=entry->livery)c.image(livery_center-int(image->width)/2,y+(row_height-int(image->height))/2,*image);
        const auto& runway=entry->runway;
        const bool directional=(runway.size()==2||runway.size()==3)&&runway[0]>='0'&&runway[0]<='3'&&runway[1]>='0'&&runway[1]<='9'&&
            (runway[0]!='0'||runway[1]!='0')&&(runway[0]!='3'||runway[1]<='6')&&
            (runway.size()==2||runway[2]=='L'||runway[2]=='R'||runway[2]=='C');
        if(directional)c.text(runway_center,y+21,runway,1,accent,133);
    }
    c.line(24,first_row_y+airport_board_rows*row_height,1256,first_row_y+airport_board_rows*row_height,grid);
    if(!count)c.text(640,first_row_y+3*row_height+22,
        arrivals?(de?"Noch keine Landungen beobachtet":"No arrivals observed yet"):
            (de?"Noch keine Starts beobachtet":"No departures observed yet"),1,muted,940);
    c.text(24,654,zone.empty()?"ADS-B · UTC":de?"ADS-B · Ortszeit":"ADS-B · Local time",0,muted,940,false);
}
void render_mini_airport_movements(Canvas& c,const View& v){
    const bool de=v.settings.language=="de",arrivals=v.airport_board_arrivals;
    c.text(400,76,airport_code(*v.airport_details,true),1,muted,500);
    c.rect(182,137,436,65,grid);c.rect(183,138,434,63,background);
    c.text(400,146,arrivals?(de?"Landungen":"Arrivals"):(de?"Starts":"Departures"),1,accent,380);
    c.text(400,173,arrivals?(de?"Starts anzeigen":"Show departures"):(de?"Landungen anzeigen":"Show arrivals"),4,muted,380);
    c.text(116,229,de?"Zeit":"Time",0,muted,80,false);
    c.text(206,229,de?"Flug":"Flight",0,muted,120,false);
    c.text(345,229,arrivals?(de?"Herkunft":"Origin"):(de?"Ziel":"Destination"),0,muted,255,false);
    c.text(639,229,de?"Piste":"Runway",0,muted,75,false);
    const auto* weather=v.live.weather.get();
    const auto zone=weather&&distance_km(weather->location,v.airport_details->position)<.1?weather->timezone:std::string{};
    unsigned count=0;
    if(v.live.airport_movements)for(const auto& entry:*v.live.airport_movements)if(entry.arrival==arrivals){
        const int y=260+int(count)*60;
        std::tm local{};char time[6]{};
        if(!zone.empty()&&timezone_local_time(zone,entry.utc,local))std::strftime(time,sizeof(time),"%H:%M",&local);
        else if(const auto* utc=std::gmtime(&entry.utc))std::strftime(time,sizeof(time),"%H:%M",utc);
        c.line(116,y,684,y,grid);
        c.text(116,y+17,time,0,muted,80,false);
        c.text(206,y+14,entry.flight,1,white,130,false);
        c.text(345,y+17,entry.other_airport_name==entry.other_airport?"":entry.other_airport_name,0,white,270,false);
        if(entry.runway.size()<=3)c.text(639,y+17,entry.runway,0,accent,72,false);
        if(++count==6)break;
    }
    if(!count)c.text(400,360,de?"Noch keine Bewegungen beobachtet":"No movements observed yet",1,muted,550);
    else c.text(400,693,zone.empty()?"ADS-B · UTC":de?"ADS-B · Ortszeit":"ADS-B · Local time",0,muted,420);
}
void render_airport(Canvas& c,const Settings& settings,const Airport& a,unsigned requested_page,const Image* logo){
    const bool large=c.size==800,de=settings.language=="de";c.set_theme(settings);c.german=de;c.clear(background);
    const int center=c.size/2;const auto rows=facilities(a);const unsigned facility_pages=std::max(1u,unsigned((rows.size()+2)/3));
    const unsigned pages=airport_pages(a,c.size,de),page=std::min(requested_page,pages-1);const bool profile=page>facility_pages;
    const std::string heading=facility_heading(a.type,de);
    c.text(center,large?66:25,profile?(de?"Kurzprofil":"Airport profile"):page?heading:(de?"Flughafen":"Airport"),large?1:0,muted,large?540:230);
    if(!page){
        airport_symbol(c,center,large?160:73,large?72:36,a.type,!a.iata.empty());
        c.text(center,large?216:98,airport_code(a,true),large?3:2,white,large?560:290);
        const auto name_lines=lines(c,a.name,large?2:0,large?580:300);const bool long_name=c.text_width(a.name,large?2:1)>(large?580:300);
        if(long_name){for(unsigned i=0;i<std::min(2u,unsigned(name_lines.size()));++i)c.text(center,(large?294:148)+i*(large?40:22),name_lines[i],large?2:0,white,large?580:300);}
        else c.text(center,large?294:148,a.name,large?2:1,white,large?580:300);
        c.text(center,large?(long_name?383:351):(long_name?197:182),(a.city.empty()?"":a.city+" · ")+a.country,large?1:(long_name?4:0),muted,large?560:290);
        c.text(center,large?(long_name?418:392):(long_name?218:208),type_name(a.type,de),long_name?4:0,a.type==AirportType::closed?special_gold:accent,large?500:290);
        const auto metrics=airport_metrics(a,settings,rows);
        for(unsigned i=0;i<(large?4u:2u);++i)metric(c,large?(i%2?545:255):(i?257:103),large?(i<2?463:578):247,metrics[i],large);
        if(large)c.text(center,648,de?"Flughafenkarte öffnen  >":"Open airport map  >",0,accent,400);
    }else if(profile){
        if(logo)c.image(center-int(logo->width)/2,(large?206:108)-int(logo->height)/2,*logo);else hero(c,airport_code(a,false));
        c.text(center,large?300:logo?159:147,a.name,large?2:1,white,large?580:300);
        const auto body=description(a,de);const auto text=lines(c,body,large?1:0,large?560:285);const unsigned per_page=large?5:4,offset=(page-facility_pages-1)*per_page;
        if(text.empty())c.text(center,large?410:205,de?"Keine Kurzbeschreibung hinterlegt":"No short description available",0,muted,large?560:285);
        for(unsigned i=offset;i<text.size()&&i<offset+per_page;++i)c.text(center,(large?405:201)+(i-offset)*(large?34:24),text[i],large?1:0,white,large?560:285);
        if(large)c.text(center,620,type_name(a.type,de)+std::string(" · ")+a.country,0,muted,560);
    }else{
        c.text(center,large?125:59,airport_code(a,true),large?2:1,white,large?500:270);
        auto summary=(a.facilities.empty()?std::string("—"):std::to_string(rows.size()))+" "+facility_heading(a.type,de,rows.size()==1);
        if(a.type==AirportType::large||a.type==AirportType::medium||a.type==AirportType::small||a.type==AirportType::seaplane){std::optional<double> longest;for(const auto* f:rows)if(f->length_m&&(!longest||*f->length_m>*longest))longest=f->length_m;if(longest)summary+=" · max. "+dimension(longest,settings);}
        c.text(center,large?187:96,summary,large?1:0,accent,large?570:295);
        if(rows.empty())c.text(center,large?330:166,de?"Keine Flächenangaben vorhanden":"No facility details available",large?1:0,muted,large?560:285);
        for(unsigned i=0;i<3&&3*(page-1)+i<rows.size();++i){
            const auto& f=*rows[3*(page-1)+i];const int y=(large?265:142)+i*(large?111:48);
            auto ends=f.first+(f.second.empty()?"":" / ")+f.second;if(ends.empty())ends="—";
            c.text(large?215:89,y,ends,large?2:0,white,large?190:105);
            c.text(large?494:230,y,dimension(f.length_m,settings,false)+" × "+dimension(f.width_m,settings),large?1:0,white,large?340:170);
            const auto detail=material(f.surface,de)+" · "+(f.closed?(de?"geschlossen":"closed"):f.lighted?(de?"beleuchtet":"lighted"):(de?"unbeleuchtet":"unlighted"));
            c.text(large?494:230,y+(large?37:21),detail,large?0:4,muted,large?340:170);
            if(large&&i+1<rows.size()&&i<2)c.line(135,y+80,665,y+80,grid);
        }
        if(rows.size()==1){const auto& f=*rows.front();metric(c,large?255:103,large?455:223,{de?"BELAG":"SURFACE",material(f.surface,de)},large);
            const auto last=a.type==AirportType::seaplane?airport_metrics(a,settings,rows)[2]:airport_metrics(a,settings,rows)[3];metric(c,large?545:257,large?455:223,last,large);}
        if(large){char coordinates[80];std::snprintf(coordinates,sizeof(coordinates),"%.6f° %s · %.6f° %s",std::abs(a.position.latitude),a.position.latitude<0?"S":"N",std::abs(a.position.longitude),a.position.longitude<0?"W":"E");c.text(center,626,coordinates,0,muted,550);}
    }
    c.text(center,large?695:307,de?"Zurück zum Radar":"Back to Radar",0,accent,large?400:230);
    const unsigned shown=std::min(pages,7u),start=page>=shown?page-shown+1:0;for(unsigned i=0;i<shown;++i)c.circle(center+(int(i)*2-int(shown)+1)*(large?12:8),large?746:338,large?5:3,i+start==page?accent:grid,true);
}
}
