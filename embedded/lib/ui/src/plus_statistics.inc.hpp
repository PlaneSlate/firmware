// Private Plus statistics drawing, in ui.cpp's existing helper namespace.
void plus_stat_stroke(Canvas& c,int x,int y,int xx,int yy,std::uint16_t color=muted){
    c.line(x,y,xx,yy,color);c.line(x+1,y,xx+1,yy,color);c.line(x,y+1,xx,yy+1,color);
}
void plus_stat_triangle(Canvas& c,int x,int y,int half,int height,std::uint16_t color){
    for(int i=0;i<height;++i){const int w=half*i/height;c.line(x-w,y+i,x+w,y+i,color);}
}
void plus_stat_icon(Canvas& c,int x,int y,unsigned kind){
    auto line=[&](int a,int b,int d,int e){plus_stat_stroke(c,x+a,y+b,x+d,y+e);};
    if(kind==0||kind==8){plane_marker(c,x,y,kind==0?23:25,kind==0?90:0,muted,false);}
    else if(kind==1){line(-16,-20,-8,17);line(-8,17,21,17);line(21,17,-3,-20);line(-3,-20,-16,-20);}
    else if(kind==2){c.circle(x,y-7,14,muted,true);for(int i=0;i<23;++i)c.line(x-13+i*13/23,y+i,x+13-i*13/23,y+i,muted);c.circle(x,y-7,5,background,true);}
    else if(kind==3){plus_stat_triangle(c,x-7,y-22,21,39,muted);plus_stat_triangle(c,x+13,y-9,16,26,accent);}
    else if(kind==4){for(int a=180;a<=360;a+=3){const auto r=a*3.141592653589793/180;const int xx=x+int(21*std::cos(r)),yy=y+10+int(21*std::sin(r));c.circle(xx,yy,1,muted,true);}for(int a=200;a<=340;a+=35){const auto r=a*3.141592653589793/180;line(int(17*std::cos(r)),10+int(17*std::sin(r)),int(21*std::cos(r)),10+int(21*std::sin(r)));}line(0,10,12,-8);c.circle(x,y+10,3,muted,true);}
    else if(kind==5){symbol(c,x-11,y-6,15,radar_symbols[0],0,muted,muted);symbol(c,x+12,y+8,12,radar_symbols[2],0,muted,muted);}
    else if(kind==6){line(-18,-17,18,-17);line(-18,-17,-18,20);line(18,-17,18,20);line(-18,20,18,20);line(-18,-7,18,-7);line(-9,-23,-9,-12);line(9,-23,9,-12);for(int yy=0;yy<=12;yy+=10)for(int xx=-9;xx<=10;xx+=9)c.rect(x+xx,y+yy,3,3,muted);}
    else if(kind==7){c.circle(x,y-4,17,muted);c.circle(x,y-4,16,muted);detail_star(c,x,y-4,true);line(-12,9,-18,28);line(-18,28,-10,24);line(-10,24,-5,29);line(-5,29,0,14);line(6,12,10,28);line(10,28,17,24);line(17,24,21,26);line(21,26,14,9);}
    else {line(-19,-14,19,-14);line(-19,-14,-12,5);line(19,-14,12,5);line(-12,5,12,5);line(-6,5,-6,29);line(6,5,6,29);line(-6,29,6,29);line(-22,-6,22,-6);line(-12,-14,-9,4);line(12,-14,9,4);line(-2,-14,-2,4);line(5,-14,5,4);line(-5,-14,-5,-23);line(5,-14,5,-23);line(-5,-23,5,-23);}
}
void plus_stat_chart(Canvas& c,const PlusStatisticsTrend& history,unsigned metric,PlusBox b,bool bars=false){
    if(history.count<(bars?3u:2u))return;
    const unsigned shown=bars?std::min(12u,history.count):history.count,first=history.count-shown;
    std::size_t low=history.samples[first].counts[metric],high=low;
    for(unsigned i=first+1;i<history.count;++i){low=std::min(low,history.samples[i].counts[metric]);high=std::max(high,history.samples[i].counts[metric]);}
    const double span=std::max<std::size_t>(2,high-low+2);int px=0,py=0;
    for(unsigned i=0;i<shown;++i){const int x=b.x+int(i)*b.w/int(shown-1),y=b.y+b.h-int((history.samples[first+i].counts[metric]-low+1)*b.h/span);
        if(bars){const int slot=b.w/int(shown),width=std::min(17,std::max(2,slot-3));c.rect(b.x+int(i)*slot+(slot-width)/2,y,width,b.y+b.h-y,muted);}
        else if(i){for(int xx=px;xx<=x;++xx){const int yy=py+(y-py)*(xx-px)/std::max(1,x-px);for(int fill=yy;fill<b.y+b.h;++fill)c.pixel_alpha(xx,fill,accent,28);}c.line(px,py,x,y,accent);}
        px=x;py=y;
    }
}
void plus_stat_change(Canvas& c,const PlusStatisticsTrend& history,unsigned metric,int right,int top){
    if(history.count<2)return;
    const auto delta=static_cast<long long>(history.samples[history.count-1].counts[metric])-static_cast<long long>(history.samples[0].counts[metric]);
    const std::string text=(delta>0?"+":"")+std::to_string(delta);
    const int icon=delta?17:0,width=c.text_width(text,0)+16+icon;
    for(int yy=0;yy<27;++yy)c.line(right-width,top+yy,right,top+yy,delta?accent:muted,30);
    if(delta)plus_vertical_arrow(c,right-width+11,top+13,delta>0?"CLIMBING":"DESCENDING",6,accent);
    c.text(right-width+8+icon,top+3,text,0,delta?accent:muted,width-12-icon,false);
}
void plus_statistics(Canvas& c,const View& v,const PlusControls& controls){
    const bool de=v.settings.language=="de";
    plus_card(c,{18,82,708,546});plus_card(c,{736,82,528,546});
    c.text(38,91,de?"JETZT":"NOW",2,accent,160,false);c.line(159,97,159,126,muted);
    c.text(180,101,de?"LIVE IN DEINER NÄHE":"LIVE AROUND YOU",1,muted,510,false);
    c.text(752,87,de?"HÖHEPUNKTE DES TAGES":"TODAY'S HIGHLIGHTS",de?1:2,accent,494,false);
    const bool current=statistics_live_current(v.live,v.now);
    const auto& n=v.live.now;const auto& trend=controls.statistics_trend;
    const std::array<std::string,6> values{{current?std::to_string(n.aircraft_count):"—",current?std::to_string(n.airlines):"—",current&&n.nearest_km?distance_value(*n.nearest_km,v.settings):"—",current?altitude_value(n.highest_ft,v.settings):"—",current?speed_value(n.fastest_kt,v.settings):"—",current?std::to_string(n.types):"—"}};
    const std::array<std::string,6> labels{{de?"FLUGZEUGE IN DER NÄHE":"AIRCRAFT NEARBY",de?"AIRLINES IN DER NÄHE":"AIRLINES NEARBY",de?"NÄCHSTES":"NEAREST",de?"HÖCHSTES":"HIGHEST",de?"SCHNELLSTES":"FASTEST",de?"TYPEN IN DER NÄHE":"TYPES NEARBY"}};
    const bool empty=current&&!n.aircraft_count;
    if(!empty)for(unsigned i=0;i<6;++i){const auto r=plus_statistics_boxes[i];PlusBox b{r.x,r.y,r.w,r.h};plus_card(c,b);plus_stat_icon(c,b.x+40,b.y+38,i);
        const auto lines=wrapped(c,labels[i],0,224);for(unsigned j=0;j<std::min(2u,unsigned(lines.size()));++j)c.text(b.x+80,b.y+18+int(j)*21,lines[j],0,white,224,false);
        const bool split=i>=2&&i<=4;const int value_width=split?208:135;
        const unsigned font=split?(c.text_width(values[i],2)<=value_width?2:1):3;
        c.text(b.x+16,b.y+(split?70:78),values[i],font,white,value_width,false);
        if(!split&&current){const auto metric=i==5?2:i;plus_stat_change(c,trend,metric,b.x+b.w-13,b.y+30);plus_stat_chart(c,trend,metric,{b.x+174,b.y+b.h-66,b.w-196,47});
            if(i==5&&trend.count>=2)c.text(b.x+174,b.y+b.h-86,de?"Typenverlauf":"Recent counts",4,muted,b.w-196,false);}
        if(split&&current)if(const auto* target=statistics_aircraft(v.live,i)){const auto& a=target->aircraft;c.line(b.x+211,b.y+66,b.x+211,b.y+b.h-18,grid);plane_marker(c,b.x+235,b.y+78,9,90,muted,false);c.text(b.x+252,b.y+66,plus_identity(a),0,white,b.w-264,false);
            c.text(b.x+230,b.y+99,a.type_icao,0,muted,b.w-243,false);}
    }
    // An empty valid feed retains a compact explanation, rather than stale metrics.
    if(empty){for(unsigned i=0;i<3;++i){const auto b=plus_statistics_empty_boxes[i];const unsigned index=i==2?5:i;plus_card(c,{b.x,b.y,b.w,b.h});plus_stat_icon(c,b.x+30,b.y+27,index);c.text(b.x+60,b.y+14,labels[index],4,white,b.w-72,false);c.text(b.x+20,b.y+62,values[index],2,white,b.w-40,false);}
        plus_card(c,{28,288,688,322});for(int r:{17,28,39})c.circle(372,378,r,muted);c.line(372,378,400,350,accent);c.circle(372,378,4,accent,true);c.text(372,439,de?"Keine Flugzeuge in der Nähe":"No aircraft nearby",2,white,640);c.text(372,499,de?"Neue Flugdaten erscheinen automatisch":"Live traffic will appear here automatically",0,muted,640);}
    const auto& today=v.live.today;const bool available=v.live.today_available;
    for(unsigned i=6;i<10;++i){const auto b=plus_statistics_boxes[i];plus_card(c,{b.x,b.y,b.w,b.h});plus_stat_icon(c,b.x+40,b.y+b.h/2,i);const int xx=b.x+b.w-20,yy=b.y+b.h/2;plus_stat_stroke(c,xx-7,yy-9,xx,yy,white);plus_stat_stroke(c,xx,yy,xx-7,yy+9,white);}
    c.text(824,151,de?"FLUGZEUGE HEUTE":"AIRCRAFT TODAY",0,white,370,false);c.text(824,174,available?std::to_string(today.unique_aircraft):"—",3,white,235,false);c.line(1076,157,1076,220,grid);if(available)plus_stat_chart(c,trend,3,{1114,165,93,52},true);
    const auto airline=available&&!today.airlines.empty()?&today.airlines.front():nullptr;
    c.text(824,263,"TOP AIRLINE",0,white,300,false);c.text(824,290,airline?(airline->name.empty()?airline->code:airline->name):"—",1,white,246,false);c.text(824,326,airline?std::to_string(airline->count)+(de?" Flugzeuge":" aircraft"):"—",0,muted,250,false);if(airline)plus_fit_image(c,v.live.today_airline_tail,{1084,284,142,56});
    const auto type=available&&!today.types.empty()?&today.types.front():nullptr;
    c.text(824,383,de?"HÄUFIGSTER FLUGZEUGTYP":"TOP AIRCRAFT TYPE",0,white,386,false);c.text(824,410,type?(type->name.empty()?type->code:type->name):"—",1,white,246,false);c.text(824,449,type?std::to_string(type->count)+(de?" Flugzeuge":" aircraft"):"—",0,muted,250,false);if(type)plus_fit_image(c,v.live.today_type_image,{1080,412,146,57});
    const auto destination=available&&!today.destinations.empty()?&today.destinations.front():nullptr;
    c.text(824,507,de?"HÄUFIGSTES ZIEL":"TOP DESTINATION",0,white,370,false);c.text(824,534,destination?destination->code+(destination->name.empty()?"":" · "+destination->name):"—",1,white,270,false);c.text(824,574,destination?std::to_string(destination->count)+(de?" Flüge":" flights"):"—",0,muted,250,false);if(destination)plus_fit_image(c,v.live.today_destination_logo,{1106,525,112,55});
    if(v.settings.exclude_nearest_airport&&!v.live.nearest_airport.empty())c.text(1219,590,(de?"Ohne ":"Excl. ")+v.live.nearest_airport,4,muted,140);
    const bool good=v.setup_connected&&current;const auto color=good?accent:muted;constexpr int sx=58,sy=660;
    c.circle(sx,sy,3,color,true);for(int r:{9,15})for(int angle=-65;angle<=65;angle+=5){const auto a=angle*3.141592653589793/180;c.pixel(sx+int(r*std::cos(a)),sy+int(r*std::sin(a)),color);c.pixel(sx-int(r*std::cos(a)),sy+int(r*std::sin(a)),color);}
    c.text(86,649,good?"ADS-B Live":v.live.traffic_status,0,color,292,false);c.line(303,649,303,674,muted);
    const auto age=v.live.traffic.last_success&&v.now>=*v.live.traffic.last_success?std::to_string((v.now-*v.live.traffic.last_success)/1000):"—";
    c.text(328,649,de?"Vor "+age+" s aktualisiert":"Updated "+age+" s ago",0,muted,700,false);
}
