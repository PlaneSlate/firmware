// Dashboard geometry is specific to the 1280x720 Plus display.
void plus_wind_flow(Canvas& c,int x,int y,double from,int length,int shaft,int head,std::uint16_t color){
    // Weather reports where the wind comes from. The arrow shows where it blows.
    const double angle=(from+180.)*3.141592653589793/180.;
    const double dx=std::sin(angle),dy=-std::cos(angle),nx=-dy,ny=dx;
    const int tip_length=std::max(4,length*5/9);
    for(int at=-length;at<=length;++at){
        const int half=at<length-tip_length?shaft:head*(length-at)/tip_length;
        const double xx=x+at*dx,yy=y+at*dy;
        c.line(std::lround(xx-half*nx),std::lround(yy-half*ny),std::lround(xx+half*nx),std::lround(yy+half*ny),color);
    }
}
void plus_weather_dashboard(Canvas& c,const View& v,const WeatherSnapshot& w,const std::string& zone,std::time_t now){
    weather_frame(c,18,130,1244,138);
    const auto daylight=w.day_valid?std::optional<bool>{w.day}:weather_daylight(w,w.valid_at);
    plus_weather_icon(c,106,209,66,w.code&&(*w.code>=3||daylight)?w.code:std::nullopt,daylight.value_or(true));
    c.line(205,148,205,250,grid);c.text(237,142,plus_temperature(w.temperature,v.settings),3,white,188,false);
    c.text(237,204,weather_description(w.code,w.day),1,white,188,false);c.text(237,239,"Feels like "+plus_temperature(w.feels_like,v.settings),0,muted,194,false);c.line(444,148,444,250,grid);
    const auto pressure=w.pressure_hpa?std::optional<double>{*w.pressure_hpa*(v.settings.imperial?.029529983:1)}:std::nullopt;
    const std::array<std::string,4> values{{plus_weather_number(w.humidity," %"),plus_weather_number(pressure,v.settings.imperial?" inHg":" hPa",v.settings.imperial?2:0),w.visibility_m?distance_value(*w.visibility_m/1000,v.settings):"—",plus_temperature(w.dew_point,v.settings)}};
    const char* labels[]={"HUMIDITY","PRESSURE (MSL)","VISIBILITY","DEW POINT"};
    for(unsigned i=0;i<4;++i){const int y=144+int(i)*28;c.text(465,y,labels[i],0,muted,170,false);c.text(640,y,values[i],1,white,146,false);}
    c.line(799,148,799,250,grid);constexpr int cx=888,cy=199,r=58;
    c.circle(cx,cy,r,muted);for(int degree=0;degree<360;degree+=30){const double angle=degree*3.141592653589793/180;c.line(cx+int(52*std::sin(angle)),cy-int(52*std::cos(angle)),cx+int(57*std::sin(angle)),cy-int(57*std::cos(angle)),muted);}
    c.text(cx,148,"N",0,white,30);c.text(cx+47,190,"E",0,white,25);c.text(cx,232,"S",0,white,30);c.text(cx-47,190,"W",0,white,25);
    const bool calm=w.wind_kmh&&*w.wind_kmh<.5;std::string direction=calm?"CALM":"Direction unavailable";
    if(!calm&&w.wind_direction&&std::isfinite(*w.wind_direction)){const double degrees=std::fmod(*w.wind_direction+360.,360.);
        plus_wind_flow(c,cx,cy,degrees,33,3,11,accent);
        const char* sectors[]={"N","NE","E","SE","S","SW","W","NW"};char text[60];std::snprintf(text,sizeof(text),"From %s · %03u°",sectors[unsigned((degrees+22.5)/45)%8],unsigned(std::lround(degrees))%360);direction=text;}
    c.line(979,148,979,250,grid);c.text(1004,148,plus_weather_wind(w.wind_kmh,v.settings),2,white,236,false);c.text(1004,199,direction,0,muted,236,false);c.text(1004,230,"Gusts "+plus_weather_wind(w.gust_kmh,v.settings),0,muted,236,false);
    for(unsigned i=0;i<4;++i)weather_frame(c,18+int(i)*313,278,305,82);
    const auto chance=weather_next_hour(w,now);plus_weather_icon(c,56,316,23,61,true);c.text(111,286,"RAIN CHANCE",0,muted,201,false);c.text(111,308,plus_weather_number(chance.probability," %"),2,white,201,false);c.text(111,342,"Next hour",4,muted,201,false);
    plus_weather_icon(c,369,316,23,3,true);c.text(424,286,"CLOUD COVER",0,muted,201,false);c.text(424,315,plus_weather_number(w.cloud_cover," %"),2,white,201,false);
    // A thermometer rather than another weather condition symbol.
    c.circle(679,332,7,muted);c.line(674,329,674,298,muted);c.line(684,329,684,298,muted);c.circle(679,298,5,muted);c.line(679,306,679,332,muted);c.circle(679,332,3,muted,true);
    const auto* today=weather_local_day(w,now);c.text(716,286,"TODAY MIN / MAX",0,muted,221,false);const auto extrema=plus_temperature(today?today->minimum:std::nullopt,v.settings)+" / "+plus_temperature(today?today->maximum:std::nullopt,v.settings);c.text(716,317,extrema,c.text_width(extrema,2)<=221?2:1,white,221,false);
    const auto yellow=rgb(246,207,76);for(int xx=-20;xx<=20;++xx){const int h=int(std::sqrt(400-xx*xx));c.line(991+xx,321-h,991+xx,321,yellow);}c.line(962,324,1020,324,muted);c.line(970,331,1012,331,muted);c.line(979,338,1003,338,muted);
    c.text(1042,286,"SUNRISE / SUNSET",0,muted,207,false);c.text(1042,319,!v.settings.weather_sun?"Disabled":today?plus_local_time(today->sunrise,zone)+" / "+plus_local_time(today->sunset,zone):"—",1,white,207,false);
    weather_frame(c,18,373,1244,308);c.text(38,382,"NEXT 24 HOURS",1,accent,320,false);c.line(240,383,240,405,grid);c.text(258,386,"3-hour steps",0,muted,300,false);
    const auto forecast=weather_forecast(w,now);constexpr int left=126,column=140,chart_top=529,chart_bottom=610;double lo=0,hi=0;bool found=false;
    if(v.settings.weather_hourly)for(const auto* h:forecast)if(h&&h->temperature){if(!found)lo=hi=*h->temperature;lo=std::min(lo,*h->temperature);hi=std::max(hi,*h->temperature);found=true;}
    const double padding=std::max(2.,(hi-lo)*.2);lo-=padding;hi+=padding;
    // Round the actual range to readable steps in the selected temperature unit.
    const double factor=v.settings.temperature_fahrenheit?1.8:1.,offset=v.settings.temperature_fahrenheit?32:0;
    const double step=(hi-lo)*factor>24?10:(hi-lo)*factor>8?5:2;
    const double axis_low=std::floor((lo*factor+offset)/step)*step,axis_high=std::ceil((hi*factor+offset)/step)*step;
    for(double t=axis_low;t<=axis_high;t+=step){const int y=chart_bottom-int((t-axis_low)/(axis_high-axis_low)*(chart_bottom-chart_top));for(int x=116;x<1246;x+=12)c.line(x,y,x+5,y,grid,130);if(found)c.text(42,y-8,plus_weather_number(t,v.settings.temperature_fahrenheit?"°F":"°C"),4,muted,70,false);}
    bool previous=false;int px=0,py=0;
    for(unsigned i=0;i<8;++i){const auto* h=v.settings.weather_hourly?forecast[i]:nullptr;const int x=left+int(i)*column,centre=x+column/2;const auto group=h?weather_day_label(zone,h->at,now):"";const auto prior=i&&forecast[i-1]?weather_day_label(zone,forecast[i-1]->at,now):"";
        if(h&&(i==0||group!=prior)){unsigned last=i;while(last+1<8&&forecast[last+1]&&weather_day_label(zone,forecast[last+1]->at,now)==group)++last;c.text((x+left+int(last+1)*column)/2,413,group,4,muted,int(last-i+1)*column-14);}
        if(i)c.line(x,441,x,667,grid,100);if(h&&i&&group!=prior)for(int y=441;y<668;y+=8)c.line(x,y,x,std::min(y+3,668),muted,160);
        c.text(centre,440,h?plus_local_time(h->at,zone):"—",0,white,130);const auto day=h?(h->day_valid?std::optional<bool>{h->day}:weather_daylight(w,h->at)):std::nullopt;
        plus_weather_icon(c,centre,482,19,h&&((h->code&&*h->code>=3)||day)?h->code:std::nullopt,day.value_or(true));c.text(centre,498,plus_temperature(h?h->temperature:std::nullopt,v.settings),1,white,130);
        if(h&&h->temperature){const auto t=*h->temperature*factor+offset;const int y=chart_bottom-int(std::lround((t-axis_low)/(axis_high-axis_low)*(chart_bottom-chart_top)));
            if(previous){for(int xx=px;xx<=centre;++xx){const int yy=py+(y-py)*(xx-px)/std::max(1,centre-px);for(int fill=yy;fill<chart_bottom;++fill)c.pixel_alpha(xx,fill,accent,24);}c.line(px,py,centre,y,accent);c.line(px,py+1,centre,y+1,accent);}c.circle(centre,y,4,accent,true);px=centre;py=y;previous=true;
        }else previous=false;
        if(h&&h->direction&&std::isfinite(*h->direction)&&(!h->wind_kmh||*h->wind_kmh>=.5))plus_wind_flow(c,centre-48,635,*h->direction,8,1,4,muted);
        c.text(centre+10,626,plus_weather_wind(h?h->wind_kmh:std::nullopt,v.settings),0,muted,116);
        c.text(centre,654,plus_weather_number(h&&h->amount_mm?std::optional<double>{*h->amount_mm*(v.settings.imperial?1/25.4:1)}:std::nullopt,v.settings.imperial?" in":" mm",1),0,muted,130);
    }
    c.text(40,627,"WIND",4,muted,76,false);c.text(40,655,"PRECIP.",4,muted,76,false);c.line(116,649,1247,649,grid);
    if(!v.settings.weather_hourly)c.text(640,466,"Hourly forecast disabled",0,muted,1100);
    c.text(24,691,"Open-Meteo · Model forecast · CC BY 4.0",0,muted,565,false);
}
