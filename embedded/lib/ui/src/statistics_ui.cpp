#include "planeslate/plus_ui.hpp"
#include "planeslate/localization.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>
#include "planeslate/aircraft_interest.hpp"
namespace planeslate::ui {
unsigned StatisticsBrowser::offset()const{return screen==StatisticsScreen::daily?daily_scroll[tab]:screen==StatisticsScreen::groups?group_scroll[tab]:nearby_scroll;}
void StatisticsBrowser::scroll(int delta){auto& at=screen==StatisticsScreen::daily?daily_scroll[tab]:screen==StatisticsScreen::groups?group_scroll[tab]:nearby_scroll;at=unsigned(std::clamp(int(at)+delta,0,std::max(0,int(rows.size())-int(visible_rows))));}
void StatisticsBrowser::refresh(const LiveSnapshot& live){
    if(day!=live.today.day){day=live.today.day;daily_scroll={0,0,0};daily_tab_=3;}
    if(screen!=StatisticsScreen::daily||!live.today_available){daily_source_.clear();daily_tab_=3;}
    if(screen==StatisticsScreen::nearby)rows=nearby_rows(live,sort,filter_kind,filter);
    else if(screen==StatisticsScreen::groups)rows=nearby_groups(live,tab==1);
    else if(screen==StatisticsScreen::daily){
        if(!live.today_available)rows.clear();
        else{
            const auto& ranks=tab==0?live.today.airlines:tab==1?live.today.types:live.today.destinations;
            if(daily_tab_!=tab||!daily_source_.shares_storage(ranks)){
                rows=daily_rows(live,tab);
                daily_source_=ranks;
                daily_tab_=tab;
            }
        }
    }
    scroll(0);
}
void StatisticsBrowser::open(StatisticsScreen target,const LiveSnapshot& live,unsigned initial,bool main_entry){
    screen=target;return_screen=target==StatisticsScreen::nearby?target:StatisticsScreen::none;main=main_entry;tab=initial;filter.clear();filter_label.clear();filter_kind=0;nearby_scroll=0;
    if(target==StatisticsScreen::nearby)sort=main_entry?main_sort:static_cast<NearbySort>(std::min(2u,initial));
    if(target==StatisticsScreen::groups){tab=std::min(1u,initial);group_tab=tab;}
    if(target==StatisticsScreen::daily)tab=std::min(2u,initial);
    refresh(live);
}
void StatisticsBrowser::back(const LiveSnapshot& live){
    if(screen==StatisticsScreen::overview){screen=return_screen;return_screen=StatisticsScreen::none;refresh(live);return;}
    if(screen==StatisticsScreen::nearby&&filter_kind){screen=StatisticsScreen::groups;tab=group_tab;filter_kind=0;filter.clear();filter_label.clear();refresh(live);return;}
    screen=StatisticsScreen::none;rows.clear();daily_source_.clear();daily_tab_=3;
}
StatisticsRequest StatisticsBrowser::request()const{
    StatisticsRequest request;request.kind=screen==StatisticsScreen::nearby?1:screen==StatisticsScreen::groups?2:screen==StatisticsScreen::daily?3:0;request.tab=tab;
    if(request.kind)for(unsigned i=offset();i<rows.size()&&i<offset()+visible_rows;++i)request.rows.push_back(rows[i]);
    if(screen==StatisticsScreen::daily&&request.rows.empty())request.kind=0;return request;
}
int statistics_card_hit(int x,int y,bool empty){
    const auto hit=[&](PlusStatisticsBox b){return x>=b.x&&x<b.x+b.w&&y>=b.y&&y<b.y+b.h;};
    if(empty)for(unsigned i=0;i<3;++i)if(hit(plus_statistics_empty_boxes[i]))return i==2?5:int(i);
    for(unsigned i=empty?6:0;i<plus_statistics_boxes.size();++i)if(hit(plus_statistics_boxes[i]))return int(i);return -1;
}
bool statistics_live_current(const LiveSnapshot& live,Millis now){
    return live.traffic.last_success&&live.traffic.last_attempt_ok&&now>=*live.traffic.last_success&&now-*live.traffic.last_success<=30000;
}
const PositionedAircraft* statistics_aircraft(const LiveSnapshot& live,unsigned card){
    for(const auto& p:live.traffic.population){if(p.aircraft.vehicle)continue;
        if((card==2&&live.now.nearest_km&&p.distance==*live.now.nearest_km)||
           (card==3&&live.now.highest_ft&&p.aircraft.altitude_ft==live.now.highest_ft)||
           (card==4&&live.now.fastest_kt&&p.aircraft.speed_kt==live.now.fastest_kt))return &p;
    }return nullptr;
}
void PlusStatisticsTrend::observe(const LiveSnapshot& live,const Settings& settings,Millis now){
    const bool moved=location.has_value()!=settings.location.has_value()||(location&&settings.location&&(location->latitude!=settings.location->latitude||location->longitude!=settings.location->longitude));
    if(moved||radius!=unsigned(settings.radius)||day!=live.today.day){count=0;location=settings.location;radius=unsigned(settings.radius);day=live.today.day;}
    if(!live.traffic.last_success||!live.traffic.last_attempt_ok||now<*live.traffic.last_success||now-*live.traffic.last_success>30000)return;
    const auto at=*live.traffic.last_success;
    if(count&&(at<samples[count-1].at||at-samples[count-1].at>120000))count=0;
    if(count&&at-samples[count-1].at<10000)return;
    if(count==samples.size()){std::move(samples.begin()+1,samples.end(),samples.begin());--count;}
    samples[count++]={at,{{live.now.aircraft_count,live.now.airlines,live.now.types,live.today_available?live.today.unique_aircraft:0}}};
}
namespace {
std::string local(bool de,const char* german,const char* english){return de?german:english;}
void fit(Canvas& c,const std::shared_ptr<const Image>& image,int x,int y,int width,int height){
    if(!image||!image->width||!image->height)return;const double scale=std::min(double(width)/image->width,double(height)/image->height);const int w=std::max(1,int(image->width*scale)),h=std::max(1,int(image->height*scale));x+=(width-w)/2;y+=(height-h)/2;
    for(int yy=0;yy<h;++yy)for(int xx=0;xx<w;++xx){const auto p=image->pixels[std::min(image->height-1,unsigned(yy/scale))*image->width+std::min(image->width-1,unsigned(xx/scale))];c.pixel_alpha_raw(x+xx,y+yy,rgb(p>>24,(p>>16)&255,(p>>8)&255),p&255);}
}
std::string number(std::optional<double> value,double factor,const char* unit,unsigned precision=0){if(!value||!std::isfinite(*value))return "—";char buffer[80];std::snprintf(buffer,sizeof(buffer),"%.*f %s",int(precision),*value*factor,unit);return buffer;}
void row_star(Canvas& c,int x,int y,bool filled){
    std::array<std::pair<int,int>,10> p;for(unsigned i=0;i<10;++i){const double a=(-90+int(i)*36)*3.141592653589793/180,r=i%2?5:11;p[i]={x+int(r*std::cos(a)),y+int(r*std::sin(a))};}
    for(unsigned i=0;i<10;++i)c.line(p[i].first,p[i].second,p[(i+1)%10].first,p[(i+1)%10].second,accent);if(filled)c.circle(x,y,5,accent,true);
}
void arrow(Canvas& c,int x,int y){c.line(x,y,x+9,y+10,white);c.line(x+9,y+10,x,y+20,white);}
const StatisticsAsset* asset(const LiveSnapshot& live,const std::string& key,unsigned kind,unsigned tab){const auto prefix=std::to_string(kind)+":"+std::to_string(tab)+":";for(const auto& item:live.statistics_assets)if(item.key==key&&(item.fingerprint.empty()||item.fingerprint.compare(0,prefix.size(),prefix)==0))return &item;return nullptr;}
}
void render_statistics_browser(Canvas& c,const View& v,const StatisticsBrowser& state){
    const bool de=v.settings.language=="de",nearby=state.screen==StatisticsScreen::nearby,daily=state.screen==StatisticsScreen::daily;
    c.clear(background);c.line(31,23,18,37,white);c.line(18,37,31,51,white);
    c.text(62,18,nearby?local(de,"Flugzeuge in der Nähe","Aircraft nearby"):daily?local(de,"Tagesrangliste","Daily ranking"):local(de,"Verkehr in der Nähe","Nearby traffic"),2,white,790,false);
    const auto age=v.live.traffic.last_success&&v.now>=*v.live.traffic.last_success?std::to_string((v.now-*v.live.traffic.last_success)/1000)+" s":"—";
    const auto total=v.live.now.aircraft_count;
    auto date=v.live.today.day;if(de&&date.size()==10)date=date.substr(8,2)+"."+date.substr(5,2)+"."+date.substr(0,4);
    const auto count_label=state.screen==StatisticsScreen::groups?std::to_string(total)+local(de," Flugzeuge · "," aircraft · ")+std::to_string(state.tab==0?v.live.now.airlines:v.live.now.types)+(state.tab==0?" Airlines":local(de," Typen"," types")):state.filter_kind?std::to_string(state.rows.size())+" / "+std::to_string(total)+local(de," Flugzeuge"," aircraft"):std::to_string(total)+local(de," Flugzeuge"," aircraft");
    c.rect(900,18,370,45,background);c.text(900,24,daily?local(de,"Heute · ","Today · ")+date:count_label,0,muted,365,false);
    if(nearby){
        const char* en[]={"Distance","Altitude","Ground speed"};const char* ger[]={"Entfernung","Höhe","Geschwindigkeit"};
        for(unsigned i=0;i<3;++i){const int x=24+int(i)*410;const auto ink=unsigned(state.sort)==i?accent:muted;const std::string label=de?ger[i]:en[i];c.text(x+205,88,label,1,ink,350);const int ax=x+205+c.text_width(label,1)/2+19;c.rect(ax,92,2,21,ink);const int end=i==0?92:112,wing=i==0?99:105;c.line(ax-6,wing,ax,end,ink);c.line(ax,end,ax+6,wing,ink);c.rect(x,127,402,unsigned(state.sort)==i?4:1,unsigned(state.sort)==i?accent:grid);}
    }else{
        const unsigned tabs=daily?3:2;const char* en[]={"Airlines","Aircraft types","Destinations"};const char* ger[]={"Airlines","Flugzeugtypen","Ziele"};
        for(unsigned i=0;i<tabs;++i){const int x=24+int(i)*1232/tabs,width=1232/int(tabs);c.text(x+width/2,88,de?ger[i]:en[i],1,i==state.tab?accent:muted,width-30);c.rect(x,127,width-8,i==state.tab?4:1,i==state.tab?accent:grid);}
    }
    c.text(24,145,!state.filter_label.empty()?state.filter_label:nearby?local(de,"Aktuell erfasste Flugzeuge","Currently observed aircraft"):daily?(v.live.today_incomplete?local(de,"Erfassung unvollständig","Partial observation period"):local(de,"Lokal erfasst · heute","Locally observed today")):local(de,"Aktuell erfasste Flugzeuge je Gruppe","Currently observed aircraft per group"),0,muted,1210,false);
    if(nearby){const char* en[]={"Flight / registration","Type","Distance","Altitude","GS"};const char* ger[]={"Flug / Registration","Typ","Entfernung","Höhe","GS"};const int xs[]={278,600,733,913,1080};for(unsigned i=0;i<5;++i)c.text(xs[i],177,de?ger[i]:en[i],0,i==unsigned(state.sort)+2?accent:muted,i?160:300,false);}
    else {if(!daily)c.text(660,177,local(de,"Anteil","Share"),0,muted,300,false);c.text(24,177,state.tab==0?"Airline":state.tab==1?local(de,"Flugzeugtyp","Aircraft type"):local(de,"Zielflughafen","Destination airport"),0,muted,640,false);c.text(1082,177,daily&&state.tab==2?local(de,"Flüge","Flights"):local(de,"Flugzeuge","Aircraft"),0,muted,170,false);}
    c.line(24,201,1250,201,grid);
    const unsigned start=state.offset();
    for(unsigned i=start;i<state.rows.size()&&i<start+5;++i){const auto& row=state.rows[i];const int y=204+int(i-start)*88;const bool with_graphics=true;const auto* art=with_graphics?asset(v.live,row.key,unsigned(state.screen),state.tab):nullptr;auto name=row.name,code=row.code;
        if(art&&art->catalog){const auto& d=*art->catalog;if(state.tab==0&&!nearby&&!d.airline_name.empty())name=d.airline_name;if(state.tab==1&&!nearby&&!d.model.empty())name=d.manufacturer+" "+d.model;}
        if(name=="Unknown")name=local(de,"Unbekannt","Unknown");
        if(art&&art->airport){name=art->airport->name;code=art->airport->iata+(art->airport->iata.empty()?"":" · ")+art->airport->icao;}
        if(daily&&i==0)c.rect(14,y,1238,86,rgb(15,49,50));
        if(daily)c.text(38,y+25,std::to_string(i+1),1,i==0?accent:white,50);
        const int image_x=daily?75:24,image_w=nearby?230:state.tab==1?252:140;
        if(with_graphics){
        if(art&&art->image){
            if(!nearby&&state.tab!=1){c.rect(image_x+3,y+8,image_w-6,68,rgb(246,248,246));fit(c,art->image,image_x+8,y+12,image_w-16,60);}
            else fit(c,art->image,image_x,y+5,image_w,75);
        }
        else if(!nearby&&state.tab==2)airport_symbol(c,image_x+image_w/2,y+43,45,AirportType::large,false);
        else if(!nearby&&state.tab==0){c.circle(image_x+image_w/2,y+43,23,muted);c.text(image_x+image_w/2,y+30,code.empty()?"?":code,0,muted,image_w-8);}
        else aircraft_fallback_symbol(c,row.aircraft,image_x+image_w/2,y+43,28);
        }
        if(nearby){const auto& a=row.aircraft;c.text(278,y+12,name.empty()?a.icao24:name,1,white,240,false);if(watchlist_matches(a,v.settings.interest))row_star(c,560,y+28,true);else if(a.catalog&&!a.catalog->special_name.empty())row_star(c,560,y+28,false);c.text(278,y+49,(a.registration.empty()?std::string("—"):a.registration)+" · "+(a.catalog?a.catalog->airline_name:a.airline_icao),0,muted,305,false);c.text(600,y+27,code.empty()?"—":code,1,white,115,false);
            c.text(733,y+27,number(row.distance,v.settings.imperial?.621371:1,v.settings.imperial?"mi":"km",1),1,state.sort==NearbySort::distance?accent:white,170,false);
            c.text(913,y+27,number(a.altitude_ft,v.settings.imperial?1:.3048,v.settings.imperial?"ft":"m"),1,state.sort==NearbySort::altitude?accent:white,160,false);
            c.text(1080,y+27,number(a.speed_kt,v.settings.speed_knots?1:v.settings.imperial?1.150779:1.852,v.settings.speed_knots?"kt":v.settings.imperial?"mph":"km/h"),1,state.sort==NearbySort::speed?accent:white,148,false);
        }else{
            const int tx=!with_graphics?112:state.tab==1?(daily?348:296):(daily?230:184);const int text_end=640;c.text(tx,y+12,name.empty()?local(de,"Unbekannt","Unknown"):name,1,white,text_end-tx,false);c.text(tx,y+49,code.empty()?"—":code,0,muted,text_end-tx,false);
            const double denominator=daily?(state.rows.empty()?0:state.rows.front().count):std::accumulate(state.rows.begin(),state.rows.end(),std::size_t(0),[](std::size_t n,const auto& r){return n+r.count;});const int bar_width=daily?432:300;const int width=denominator>0?int(bar_width*std::clamp(double(row.count)/denominator,0.,1.)):0;c.rect(660,y+34,bar_width,18,grid);c.rect(660,y+34,width,18,accent);if(!daily){char share[32];std::snprintf(share,sizeof(share),"%.1f %%",denominator?100.*row.count/denominator:0.);c.text(978,y+30,share,0,accent,110,false);}c.text(1150,y+20,std::to_string(row.count),2,daily&&i==0?accent:white,90);
        }
        arrow(c,1224,y+30);c.line(24,y+86,1250,y+86,grid);
    }
    if(state.rows.empty())c.text(640,370,daily?local(de,"Noch keine Tagesdaten","No observations recorded today"):local(de,"Keine passenden Flugzeuge","No matching aircraft"),1,muted,1150);
    if(state.rows.size()>5){c.rect(1260,204,5,440,grid);const int height=std::max(30,2200/int(state.rows.size()));c.rect(1260,204+int(start)*(440-height)/std::max(1,int(state.rows.size())-5),5,height,muted);}
    
    c.line(24,658,1256,658,grid);c.text(24,675,daily?local(de,"Eintrag antippen: Details öffnen","Tap an entry to open details"):nearby?local(de,"Zeile antippen: Flugzeug öffnen","Tap an aircraft to open it"):local(de,"Gruppe antippen: Flugzeuge anzeigen","Tap a group to view aircraft"),0,muted,610,false);
    c.text(650,675,!v.notice.empty()?v.notice:daily?local(de,"Balken relativ zu Platz 1","Bars relative to first place"):local(de,"Letztes Update: ","Last update: ")+age+(!v.live.traffic.last_attempt_ok?local(de," · veraltet"," · stale"):""),0,muted,590,false);
}
}
