namespace {
const char* today_reason(HighlightKind kind,bool de){
    if(kind==HighlightKind::special)return de?"Besonderes Flugzeug":"Special Aircraft";
    if(kind==HighlightKind::rare)return de?"Seltener Gast":"Rare Visitor";
    if(kind==HighlightKind::closest)return de?"Nächster Vorbeiflug":"Closest Flyby";
    if(kind==HighlightKind::low)return de?"Tiefer Überflug":"Low Flyby";
    if(kind==HighlightKind::heavy)return de?"Schweres Flugzeug":"Heavy Aircraft";
    if(kind==HighlightKind::unusual_operator)return de?"Seltener Betreiber":"Unusual Operator";
    return de?"Naher Vorbeiflug":"Close Flyby";
}
std::string today_aircraft(const DailyHighlight& row){
    const auto& a=row.aircraft;
    const auto& airline=row.airline_name.empty()?a.airline_icao:row.airline_name;
    const auto& type=a.type_icao.empty()?a.registration:a.type_icao;
    return airline.empty()?(type.empty()?a.icao24:type):type.empty()?airline:airline+" · "+type;
}
std::string today_observation(const DailyHighlight& row,const Settings& settings){
    char distance[24];
    std::snprintf(distance,sizeof(distance),"%.1f %s",row.distance_km/(settings.imperial?1.609344:1),settings.imperial?"mi":"km");
    std::tm local{};
    if(!timezone_local_time(settings.timezone_name,row.closest_at,local))return distance;
    char time[10];
    std::strftime(time,sizeof(time),"%H:%M",&local);
    return std::string(time)+"  ·  "+distance;
}
void today_picture(Canvas& c,const DailyHighlight& row,int center,int y){
    if(row.image)c.image(center-int(row.image->width)/2,y-int(row.image->height)/2,*row.image);
    else{
        const auto& a=row.aircraft;
        c.text(center,y-10,a.callsign.empty()?(a.registration.empty()?a.icao24:a.registration):a.callsign,1,muted,235);
    }
}
void render_today_over(Canvas& c,const View& v){
    const int w=int(c.width);
    const bool plus=w==1280,mini=w==800,de=c.german;
    const auto* highlights=v.live.today_highlights.get();
    if(highlights&&(!v.settings.location||highlights->scope!=daily_highlight_scope(*v.settings.location,v.settings.radius,v.settings.timezone_name)))highlights=nullptr;
    const auto title=std::string(de?"Heute über ":"Today over ")+v.settings.location_name;
    c.clear(background);
    c.text(w/2,plus?64:mini?94:64,title,plus?3:mini?2:1,white,plus?1040:mini?540:260);
    if(highlights&&(plus||mini))c.text(w/2,plus?138:mini?155:0,highlights->day,0,muted,280);
    const auto count=highlights?highlights->rows.size():0;
    if(!count){
        c.text(w/2,plus?330:mini?355:168,de?"Sammle Vorbeiflüge …":"Collecting flybys …",mini||plus?1:0,muted,w*2/3);
    }else if(plus){
        const auto& featured=highlights->rows.front();
        const int lead=count==1?w/2:350;
        c.text(lead,226,today_reason(featured.kind,de),1,accent,600);
        today_picture(c,featured,lead,369);
        c.text(lead,482,today_aircraft(featured),1,white,600);
        if(featured.kind==HighlightKind::special&&!featured.special_name.empty())c.text(lead,525,featured.special_name,0,muted,600);
        c.text(lead,569,today_observation(featured,v.settings),1,muted,600);
        if(count>1)c.line(685,206,685,651,grid);
        for(unsigned i=1;i<count;++i){
            const auto& row=highlights->rows[i];
            const int center=970,y=count==2?369:300+int(i-1)*211;
            c.text(center,y-89,today_reason(row.kind,de),0,accent,500);
            today_picture(c,row,center,y);
            c.text(center,y+67,today_aircraft(row),0,white,500);
            c.text(center,y+94,today_observation(row,v.settings),0,muted,500);
        }
    }else if(mini){
        for(unsigned i=0;i<count;++i){
            const auto& row=highlights->rows[i];
            const int y=278+int(i)*174;
            c.text(w/2,y-86,today_reason(row.kind,de),0,accent,440);
            today_picture(c,row,w/2,y);
            c.text(w/2,y+64,today_aircraft(row)+"   ·   "+today_observation(row,v.settings),0,white,500);
        }
    }else{
        const auto index=v.today_highlight_index%count;
        const auto& row=highlights->rows[index];const int center=w/2;
        c.text(center,111,today_reason(row.kind,de),0,accent,225);
        today_picture(c,row,center,177);
        c.text(center,234,today_aircraft(row),0,white,252);
        c.text(center,262,today_observation(row,v.settings),0,muted,214);
        if(count>1){
            for(unsigned i=0;i<count;++i)c.circle(center+(int(i)*2-int(count)+1)*9,302,3,i==index?accent:muted,true);
            c.text(center-57,289,"<",0,accent,22);
            c.text(center+57,289,">",0,accent,22);
        }
    }
    render_page_dots(c,v.settings,v.navigation.mode,today_over_page,false,plus?703:mini?746:338);
}
}
