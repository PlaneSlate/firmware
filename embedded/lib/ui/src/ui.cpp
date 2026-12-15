#include "planeslate/rotation_raster.hpp"
#include <cstring>
#include "planeslate/ui.hpp"
#include "planeslate/local_time.hpp"
#include "planeslate/country_flags.hpp"
#include "planeslate/airport_preferences.hpp"
#include "planeslate/plus_ui.hpp"
#include "planeslate/round_details.hpp"
#include "planeslate/localization.hpp"
#include "planeslate/display_fonts.hpp"
#include <qrcodegen.h>
#include "planeslate/setup.hpp"
#include "planeslate/reference_mappings.hpp"
#include "planeslate/radar_symbol.hpp"
#include "planeslate/radar_shapes.hpp"
#include "planeslate/symbol_primitives.hpp"
#include "planeslate/special_categories.hpp"
#include "planeslate/local_time.hpp"
#include "planeslate/sky_view.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
namespace planeslate::ui {
std::string aircraft_display_identity(const Aircraft& a){
    if(!a.callsign.empty())return a.callsign;
    if(a.ogn_only())return !a.registration.empty()?a.registration:!a.ogn_competition.empty()?a.ogn_competition:
        a.position_source==AircraftSource::flarm?"FLARM":"OGN";
    return a.icao24;
}
const char* aircraft_source_label(const Aircraft& aircraft,bool german,bool distinguish_receivers){
    const bool local=aircraft.traffic_sources&traffic_local_flarm,ogn=aircraft.traffic_sources&traffic_ogn;
    if(local&&ogn)return aircraft.traffic_sources&traffic_adsb?"ADS-B + FLARM + OGN":"FLARM + OGN";
    if(local)return aircraft.traffic_sources&traffic_adsb?"ADS-B + FLARM":"FLARM";
    if(aircraft.ogn_only())return aircraft.adsb_observed_at?"ADS-B + OGN":"OGN";
    if(aircraft.ogn_position_utc)return "ADS-B + OGN";
    if(aircraft.position_source==AircraftSource::own_receiver)
        return distinguish_receivers?(german?"ADS-B · Eigener Empfänger":"ADS-B · Own receiver"):"ADS-B";
    if(aircraft.position_source==AircraftSource::external)
        return distinguish_receivers?(german?"ADS-B · Externe Quelle":"ADS-B · External source"):"ADS-B";
    return "";
}
std::string airline_label(const Aircraft& a,bool german){
    if(a.catalog&&!a.catalog->airline_name.empty())return a.catalog->airline_name;
    if(auto brand=regional_livery_brand(a))return brand->name;
    const auto entry=airline_mapping(reference::mappings,a.airline_icao);
    return entry&&entry->name[0]?entry->name:a.airline_icao.empty()?(german?"Unbekannte Airline":"Unknown airline"):a.airline_icao;
}
// Rotate the final square framebuffer in place; all screens share this transform.
bool Canvas::rotate(double degrees,std::uint16_t* scratch){
    if(!valid_screen_rotation(degrees))return false;
    degrees=std::round(degrees*10)/10;
    if(degrees==0)return true;
    if(degrees==180){std::reverse(pixels,pixels+width*height);return true;}
    if(width!=height)return false;
    if(degrees!=90&&degrees!=270){
        if(!scratch||scratch==pixels)return false;
        rotate_raster(pixels,scratch,width,degrees,color(background));
        std::memcpy(pixels,scratch,std::size_t(width)*height*sizeof(*pixels));return true;
    }
    for(unsigned y=0;y<size;++y)for(unsigned x=y+1;x<size;++x)std::swap(pixels[y*size+x],pixels[x*size+y]);
    if(degrees==90)for(unsigned y=0;y<size;++y)std::reverse(pixels+y*size,pixels+(y+1)*size);
    else for(unsigned y=0;y<size/2;++y)for(unsigned x=0;x<size;++x)std::swap(pixels[y*size+x],pixels[(size-1-y)*size+x]);
    return true;
}
std::optional<ports::TouchSample> orient_touch(std::optional<ports::TouchSample> sample,unsigned size,double degrees){
    if(!sample||!valid_screen_rotation(degrees)||sample->x<0||sample->y<0||sample->x>=int(size)||sample->y>=int(size))return sample;
    const ScreenRotation transform(size,degrees);
    auto point=[&](int& x,int& y){
        std::int32_t xx,yy;transform.map(x,y,xx,yy);
        x=int(std::lround(double(xx)/65536));y=int(std::lround(double(yy)/65536));
        if(x<0||y<0||x>=int(size)||y>=int(size)){x=y=-1;return false;}return true;
    };
    if(!point(sample->x,sample->y)){sample->pressed=false;sample->contacts=0;}
    if(sample->contacts==2&&!point(sample->x2,sample->y2))sample->contacts=1;
    return sample;
}
// User-selected preview C: mix 25% white into map pixels, before aircraft overlays.
static std::uint16_t light_map_color(unsigned r,unsigned g,unsigned b){
    return rgb((3*r+257)/4,(3*g+257)/4,(3*b+257)/4);
}
void Canvas::image(int x,int y,const Image& image,bool map,unsigned brightness){
    brightness=std::min(brightness,250u);
    for(unsigned row=0;row<image.height;++row)for(unsigned col=0;col<image.width;++col){
        auto p=image.pixels[row*image.width+col];unsigned a=p&255;
        unsigned r=p>>24,g=(p>>16)&255,b=(p>>8)&255;
        if(map&&light){if(a)pixel_raw(x+col,y+row,light_map_color(r,g,b),(a*15+127)/255);continue;}
        if(map){unsigned luminance=(54*r+183*g+19*b)/256;
            if(light){r=215+luminance*35/255;g=224+luminance*28/255;b=214+luminance*35/255;}else{r=12+luminance*35/100+r/10;g=25+luminance*35/100+g/10;b=30+luminance*35/100+b/10;}
        }else if(!map&&brightness!=100){r=std::min(255u,r*brightness/100);g=std::min(255u,g*brightness/100);b=std::min(255u,b*brightness/100);}
        if(a)pixel_raw(x+col,y+row,rgb(r,g,b),(a*15+127)/255);
    }
}
void Canvas::map_image(const MapFrame& frame,const MapViewport& view,bool soften,unsigned brightness,unsigned opacity,bool fixed_projection){
    brightness=std::min(brightness,250u);
    if(!frame.image||!frame.viewport.source_width||!frame.viewport.source_height||!view.width||!view.height)return;
    const auto& old=frame.viewport;const auto& im=*frame.image;
    if(opacity==15&&old.zoom==view.zoom&&old.left==view.left&&old.top==view.top&&old.source_width==view.source_width&&old.source_height==view.source_height){image(0,0,im,soften,brightness);return;}
    const double scale=std::pow(2.0,int(old.zoom)-int(view.zoom));
    const double world=256.0*std::pow(2.0,old.zoom);
    double left=view.left*scale-old.left;
    left-=std::round(left/world)*world;
    // Keep software double arithmetic out of the pixel loop on ESP32-P4/S3.
    // Q24 preserves substantially less than one thousandth of a source pixel.
    constexpr std::int64_t unit=1ll<<24;
    const auto first_x=std::llround(left*im.width/old.source_width*unit);
    const auto step_x=std::llround(view.source_width/view.width*scale*im.width/old.source_width*unit);
    for(unsigned y=0;y<height;++y){const int sy=std::lround((view.top*scale-old.top+y*view.source_height/view.height*scale)*im.height/old.source_height);
        if(sy<0||sy>=int(im.height))continue;
        auto source_x=first_x;
        for(unsigned x=0;x<width;++x,source_x+=step_x){const int sx=fixed_projection?static_cast<int>((source_x+(source_x>=0?unit/2:-unit/2))/unit):std::lround((left+x*view.source_width/view.width*scale)*im.width/old.source_width);
            if(sx<0||sx>=int(im.width))continue;
            const auto p=im.pixels[sy*im.width+sx];const unsigned a=p&255,r=p>>24,g=(p>>16)&255,b=(p>>8)&255,l=(54*r+183*g+19*b)/256;
            const auto alpha=(a*opacity+127)/255;
            if(!alpha)continue;
            if(soften&&light){pixel_raw(x,y,light_map_color(r,g,b),alpha);continue;}
            pixel_raw(x,y,soften?(light?rgb(215+l*35/255,224+l*28/255,214+l*35/255):rgb(12+l*35/100+r/10,25+l*35/100+g/10,30+l*35/100+b/10)):rgb(std::min(255u,r*brightness/100),std::min(255u,g*brightness/100),std::min(255u,b*brightness/100)),alpha);
        }
    }
}
void Canvas::clear(std::uint16_t c) { std::fill(pixels,pixels+width*height,color(c)); }
void Canvas::soften_map(){
    if(light)return;
    for(unsigned y=0;y<size;++y)for(unsigned x=0;x<size;++x){
        const int dx=2*int(x)+1-int(size),dy=2*int(y)+1-int(size);
        if(dx*dx+dy*dy>int(size*size))continue;
        auto& p=pixels[y*size+x];
        const unsigned r=((p>>11)&31)*255/31,g=((p>>5)&63)*255/63,b=(p&31)*255/31;
        const unsigned grey=(54*r+183*g+19*b)/256;
        // Desaturate and dim the map without hiding streets or terrain.
        p=light?rgb(215+grey*35/255,224+grey*28/255,214+grey*35/255):rgb(((35*r+65*grey)*69/10000)+1,((35*g+65*grey)*69/10000)+3,((35*b+65*grey)*69/10000)+3);
    }
}
bool look_outside_active(const Settings& settings,const LiveSnapshot& live,Millis now){
    // A selected Special Aircraft keeps its information/flight view above
    // the opportunistic Look Outside popup. Priority Off remains opt-out.
    if(settings.interest.special_enabled&&settings.interest.special_priority!=SpecialPriority::off&&live.selected_aircraft){
        const auto& a=live.selected_aircraft->aircraft;
        if(a.catalog&&!a.catalog->special_name.empty()&&!a.catalog->special_categories.empty()&&
           (settings.interest.special_all||std::any_of(a.catalog->special_categories.begin(),a.catalog->special_categories.end(),[&](const auto& id){return std::find(settings.interest.special_categories.begin(),settings.interest.special_categories.end(),id)!=settings.interest.special_categories.end();})))return false;
    }
    return settings.interest.look_outside&&live.look_outside&&live.traffic.last_success&&
        freshness(live.traffic.last_success,now,30000)==Freshness::live&&look_outside_eligible(*live.look_outside,settings.interest);
}
bool look_outside_hit(const Settings&,const LiveSnapshot&,Millis,int,int){return false;}
void Canvas::pixel(int x,int y,std::uint16_t c,unsigned alpha){pixel_raw(x,y,color(c),alpha);}
void Canvas::pixel_raw(int x,int y,std::uint16_t c,unsigned alpha) {
    if(x<0||y<0||x>=static_cast<int>(width)||y>=static_cast<int>(height))return;
    int dx=2*x+1-static_cast<int>(size),dy=2*y+1-static_cast<int>(size);
    if(round&&dx*dx+dy*dy>static_cast<int>(size*size))return;
    auto& old=pixels[y*width+x];
    if(alpha>=15){old=c;return;}
    unsigned r=(((c>>11)&31)*alpha+((old>>11)&31)*(15-alpha))/15;
    unsigned g=(((c>>5)&63)*alpha+((old>>5)&63)*(15-alpha))/15;
    unsigned b=((c&31)*alpha+(old&31)*(15-alpha))/15;old=(r<<11)|(g<<5)|b;
}
void Canvas::rect(int x,int y,int w,int h,std::uint16_t c) { for(int j=std::max(0,y);j<std::min(y+h,static_cast<int>(height));++j)for(int i=std::max(0,x);i<std::min(x+w,static_cast<int>(width));++i)pixel(i,j,c); }
void Canvas::line(int x,int y,int endx,int endy,std::uint16_t c,unsigned alpha) {
    int dx=std::abs(endx-x),sx=x<endx?1:-1,dy=-std::abs(endy-y),sy=y<endy?1:-1,err=dx+dy;
    for(;;){pixel_alpha(x,y,c,alpha);if(x==endx&&y==endy)break;int e=2*err;if(e>=dy){err+=dy;x+=sx;}if(e<=dx){err+=dx;y+=sy;}}
}
void Canvas::circle(int cx,int cy,int r,std::uint16_t c,bool fill) {
    for(int y=-r;y<=r;++y){int x=static_cast<int>(std::sqrt(std::max(0,r*r-y*y)));if(fill)line(cx-x,cy+y,cx+x,cy+y,c);else{pixel(cx-x,cy+y,c);pixel(cx+x,cy+y,c);}}
    if(!fill)for(int x=-r;x<=r;++x){int y=static_cast<int>(std::sqrt(std::max(0,r*r-x*x)));pixel(cx+x,cy-y,c);pixel(cx+x,cy+y,c);}
}
namespace {
std::vector<unsigned> characters(const std::string& s){
    std::vector<unsigned> out;
    for(std::size_t i=0;i<s.size();){unsigned c=static_cast<unsigned char>(s[i++]),n=0,min=0;
        if(c<128){out.push_back(c);continue;}
        if(c>=0xc2&&c<=0xdf){c&=31;n=1;min=128;}else if(c>=0xe0&&c<=0xef){c&=15;n=2;min=2048;}else if(c>=0xf0&&c<=0xf4){c&=7;n=3;min=65536;}else{out.push_back('?');continue;}
        bool ok=i+n<=s.size();
        for(unsigned j=0;j<n&&ok;++j){unsigned b=static_cast<unsigned char>(s[i+j]);if((b&0xc0)!=0x80)ok=false;else c=(c<<6)|(b&63);}
        if(ok){i+=n;ok=c>=min&&c<=0x10ffff&&!(c>=0xd800&&c<=0xdfff);}
        out.push_back(ok?c:'?');
    }return out;
}
unsigned glyph_index(unsigned c){auto first=std::begin(font::codepoints),last=std::end(font::codepoints);auto p=std::lower_bound(first,last,c);return p!=last&&*p==c?p-first:'?'-32;}
}
int Canvas::text_width(const std::string& s,unsigned face) const {
    int w=0;for(auto c:characters(translated(s,german)))w+=font::faces[std::min(face,4u)].glyphs[glyph_index(c)].advance;return w;
}
void Canvas::text(int x,int y,std::string s,unsigned face,std::uint16_t color,int max_width,bool centered) {
    face=std::min(face,4u);auto chars=characters(translated(s,german));const auto& f=font::faces[face];
    auto width=[&]{int w=0;for(auto cp:chars)w+=f.glyphs[glyph_index(cp)].advance;return w;};
    if(width()>max_width){const auto dots=f.glyphs[glyph_index(0x2026)].advance;while(!chars.empty()&&width()+dots>max_width)chars.pop_back();chars.push_back(0x2026);}
    if(centered)x-=width()/2;
    for(auto cp:chars){const auto& g=f.glyphs[glyph_index(cp)];
        for(unsigned j=0;j<g.height;++j)for(unsigned i=0;i<g.width;++i){unsigned n=j*g.width+i;auto v=f.pixels[g.offset+n/2];unsigned a=(n%2)?v&15:v>>4;if(a)pixel(x+i,y+j,color,a);}
        x+=g.advance;}
}
void Canvas::text_scaled(int x,int y,std::string s,unsigned face,std::uint16_t color,int max_width,unsigned percent,bool centered){
    percent=std::clamp(percent,1u,200u);if(percent==100){text(x,y,std::move(s),face,color,max_width,centered);return;}
    const auto& f=font::faces[std::min(face,4u)];auto chars=characters(translated(s,german));
    auto width=[&]{int w=0;for(auto cp:chars)w+=f.glyphs[glyph_index(cp)].advance;return w;};
    const int allowed=std::max(0,max_width)*100/int(percent),dots=f.glyphs[glyph_index(0x2026)].advance;
    if(width()>allowed){while(!chars.empty()&&width()+dots>allowed)chars.pop_back();chars.push_back(0x2026);}
    const int origin=x-(centered?width()*int(percent)/200:0);unsigned advance=0;
    for(auto cp:chars){const auto& g=f.glyphs[glyph_index(cp)];const int left=origin+advance*percent/100;for(unsigned yy=0;yy<g.height*percent/100;++yy)for(unsigned xx=0;xx<g.width*percent/100;++xx){const unsigned index=(yy*100/percent)*g.width+xx*100/percent;const auto packed=f.pixels[g.offset+index/2];const unsigned a=index%2?packed&15:packed>>4;if(a)pixel(left+xx,y+yy,color,a);}advance+=g.advance;}
}
std::optional<TouchAction> Gestures::sample(std::optional<ports::TouchSample> s,Millis now,unsigned size,int vertical_swipe_distance) {
    if(!s){if(active_&&now-last_>150)cancel();return {};}
    if(s->x<0||s->y<0||s->x>=static_cast<int>(size)||s->y>=static_cast<int>(size)){cancel();return {};}
    if(s->pressed){
        if(!active_){active_=true;emitted_=false;x_=last_x_=s->x;y_=last_y_=s->y;down_=now;max_move_=0;}
        last_=now;last_x_=s->x;last_y_=s->y;
        max_move_=std::max(max_move_,std::max(std::abs(s->x-x_),std::abs(s->y-y_)));
        if(!emitted_&&max_move_<static_cast<int>(size/30)&&now-down_>=700){emitted_=true;return TouchAction{Gesture::long_press,x_,y_};}
        return {};
    }
    if(!active_)return {};
    active_=false;if(emitted_)return {};
    const int dx=last_x_-x_,dy=last_y_-y_;
    const bool horizontal=std::abs(dx)>std::abs(dy);
    const int threshold=!horizontal&&vertical_swipe_distance?vertical_swipe_distance:int(size/10);
    if(std::max(std::abs(dx),std::abs(dy))>=threshold)return TouchAction{horizontal?(dx<0?Gesture::left:Gesture::right):(dy<0?Gesture::up:Gesture::down),last_x_,last_y_};
    if(max_move_<static_cast<int>(size/30)&&now-down_<700)return TouchAction{Gesture::tap,x_,y_};
    return {};
}
namespace {
struct Radar {int x,y,r;};
Radar radar(unsigned size){return Radar{static_cast<int>(size/2),static_cast<int>(size/2),static_cast<int>(size/2)};}
std::pair<int,int> marker(const Radar& r,Radius radius,const PositionedAircraft& a,const MapViewport* viewport,
                         const RadarMotion* motion,std::optional<Position> observer){
    const auto position=motion?motion->position(a.aircraft):a.aircraft.position;
    if(viewport&&position){const auto xy=viewport->project(*position);return {std::lround(xy.first),std::lround(xy.second)};}
    double bearing=a.bearing,distance=a.distance;
    if(motion&&position&&observer&&a.aircraft.position&&
       (position->latitude!=a.aircraft.position->latitude||position->longitude!=a.aircraft.position->longitude)){
        bearing=bearing_degrees(*observer,*position);
        distance=distance_km(*observer,*position);
    }
    const double angle=bearing*3.141592653589793/180,dist=std::min(1.0,distance/static_cast<unsigned>(radius))*r.r;
    return {r.x+std::lround(std::sin(angle)*dist),r.y-std::lround(std::cos(angle)*dist)};
}
std::string decimal(double n,const char* unit){char b[64];std::snprintf(b,sizeof(b),"%.1f %s",n,unit);return b;}
std::string integer(std::optional<double> n,const char* unit){if(!n)return "--";char b[64];std::snprintf(b,sizeof(b),"%.0f %s",*n,unit);return b;}
void pair(Canvas& c,int x,int y,const char* label,const std::string& value,bool large){c.text(x,y,label,large?1:0,muted,large?245:145);c.text(x,y+(large?33:21),value,large?2:1,white,large?245:145);}
std::string distance_value(double km,const Settings& s){return decimal(s.imperial?km/1.609344:km,s.imperial?"mi":"km");}
std::string altitude_value(std::optional<double> feet,const Settings& s){return integer(feet?std::optional<double>(*feet*(s.imperial?1:0.3048)):std::nullopt,s.imperial?"ft":"m");}
std::string speed_value(std::optional<double> knots,const Settings& s){return integer(knots?std::optional<double>(*knots*(s.speed_knots?1:s.imperial?1.150779448:1.852)):std::nullopt,s.speed_knots?"kt":s.imperial?"mph":"km/h");}
void airport_name(Canvas& c,int x,std::string name){
    for(const std::string suffix:{" International Airport"," international airport"," International airport"," Airport"," airport"}){
        auto at=name.find(suffix);if(at!=std::string::npos)name.erase(at,suffix.size());
    }
    if(name.empty())name="--";std::size_t split=std::string::npos;
    for(std::size_t i=0;i<name.size();++i)if(name[i]==' '&&c.text_width(name.substr(0,i),0)<=240)split=i;
    if(c.text_width(name,0)<=240||split==std::string::npos)c.text(x,485,name,0,muted,240);
    else{c.text(x,485,name.substr(0,split),0,muted,240);c.text(x,505,name.substr(split+1),0,muted,240);}
}
// Filled vector silhouette with a dark outline; zero degrees points north.
void plane_marker(Canvas& c,int x,int y,int radius,std::optional<double> heading,std::uint16_t color,bool outline=true){
    const std::pair<double,double> shape[]={{0,-1},{.12,-.75},{.12,-.2},{.88,.3},{.88,.47},{.13,.22},{.1,.65},{.36,.86},{.36,1},{0,.86},{-.36,1},{-.36,.86},{-.1,.65},{-.13,.22},{-.88,.47},{-.88,.3},{-.12,-.2},{-.12,-.75}};
    double angle=heading&&std::isfinite(*heading)?*heading*3.141592653589793/180:0;
    auto draw=[&](int r,std::uint16_t ink){
        std::vector<std::pair<int,int>> points;
        for(auto p:shape)points.push_back({x+std::lround(r*(p.first*std::cos(angle)-p.second*std::sin(angle))),y+std::lround(r*(p.first*std::sin(angle)+p.second*std::cos(angle)))});
        for(int yy=y-r-2;yy<=y+r+2;++yy){std::vector<int> intersections;
            for(std::size_t i=0,j=points.size()-1;i<points.size();j=i++){
                auto a=points[i],b=points[j];if((a.second>yy)!=(b.second>yy))intersections.push_back(a.first+(yy-a.second)*(b.first-a.first)/(b.second-a.second));
            }
            std::sort(intersections.begin(),intersections.end());for(std::size_t i=1;i<intersections.size();i+=2)c.line(intersections[i-1],yy,intersections[i],yy,ink);
        }
    };
    if(outline)draw(radius+5,background);draw(radius,color);
    if(!heading)c.circle(x,y,radius+6,muted); // Unknown direction is visibly distinct.
}
// Fixed-size geometry and scanline storage; the same integer primitives as the
// accepted native previews, with map-dependent markings rotated with the body.
void symbol(Canvas& c,int x,int y,int radius,const SymbolShape& shape,double angle,std::uint16_t body,std::uint16_t tips,int tip_limit=0,bool outline=false){
    const double cs=std::cos(angle),sn=std::sin(angle);
    auto transform=[&](int px,int py){return std::pair<int,int>{x+int(std::lround(radius*(px*cs-py*sn)/100)),y+int(std::lround(radius*(px*sn+py*cs)/100))};};
    for(unsigned pass=0;pass<(outline?2u:1u);++pass){
        auto pixel=[&](int px,int py){
            if(outline&&pass==0){for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)c.pixel(px+dx,py+dy,rgb(0,0,0));return;}
            const double lx=(px-x)*cs+(py-y)*sn,ly=-(px-x)*sn+(py-y)*cs;
            c.pixel(px,py,tip_limit&&(ly*100<-73*radius||std::abs(lx)*100>tip_limit*radius)?tips:body);
        };
        auto line=[&](int ax,int ay,int bx,int by){int dx=std::abs(bx-ax),sx=ax<bx?1:-1,dy=-std::abs(by-ay),sy=ay<by?1:-1,error=dx+dy;for(;;){pixel(ax,ay);if(ax==bx&&ay==by)break;int e=error*2;if(e>=dy){error+=dy;ax+=sx;}if(e<=dx){error+=dx;ay+=sy;}}};
        for(unsigned p=0;p<shape.count;++p){const auto& part=shape.parts[p];
            if(part.kind>=2){auto center=transform(part.x,part.y);const int r=radius*part.r/100;
                if(part.kind==3){for(int yy=-r;yy<=r;++yy){int w=int(std::sqrt(double(r*r-yy*yy)));line(center.first-w,center.second+yy,center.first+w,center.second+yy);}}
                else{for(int yy=-r;yy<=r;++yy){int xx=int(std::sqrt(double(std::max(0,r*r-yy*yy))));pixel(center.first-xx,center.second+yy);pixel(center.first+xx,center.second+yy);}for(int xx=-r;xx<=r;++xx){int yy=int(std::sqrt(double(std::max(0,r*r-xx*xx))));pixel(center.first+xx,center.second-yy);pixel(center.first+xx,center.second+yy);}}continue;
            }
            std::array<std::pair<int,int>,32> points{};int top=y,bottom=y;
            for(unsigned i=0;i<part.count;++i){points[i]=transform(part.points[i].x,part.points[i].y);top=std::min(top,points[i].second);bottom=std::max(bottom,points[i].second);}
            if(part.kind==1){for(unsigned i=1;i<part.count;++i)line(points[i-1].first,points[i-1].second,points[i].first,points[i].second);continue;}
            for(int yy=top;yy<=bottom;++yy){std::array<int,32> cuts{};unsigned count=0;
                for(unsigned i=0,j=part.count-1;i<part.count;j=i++){auto a=points[i],b=points[j];if((a.second>yy)!=(b.second>yy))cuts[count++]=a.first+(yy-a.second)*(b.first-a.first)/(b.second-a.second);}
                std::sort(cuts.begin(),cuts.begin()+count);for(unsigned i=1;i<count;i+=2)line(cuts[i-1],yy,cuts[i],yy);
            }
        }
    }
}
void category_marker(Canvas& c,int x,int y,int radius,const Aircraft& a,std::uint16_t color,bool dark,bool fixed=false,std::optional<double> heading_override={}){
    const auto category=radar_category(a);
    const auto heading=heading_override?heading_override:a.heading_degrees;
    // Lighter-than-air silhouettes stay upright, including SD-provided outlines.
    const double angle=fixed||category==6?0:heading.value_or(0)*3.141592653589793/180;
    if(a.catalog&&a.catalog->radar_points.size()>=3&&a.catalog->radar_points.size()<=32){
        std::array<RadarPoint,32> points{};unsigned count=0;
        for(const auto p:a.catalog->radar_points)points[count++]={p.first,p.second};
        const SymbolPrimitive part{points.data(),count,0,0,0,0};
        const auto tips=dark?(color==rgb(255,138,0)?rgb(255,201,112):rgb(168,183,190)):rgb(0,0,0);
        symbol(c,x,y,radius,{&part,1},angle,color,tips,72,true);
        if(!fixed&&!heading)c.circle(x,y,radius+6,muted);
        return;
    }
    if(category<0){plane_marker(c,x,y,radius,fixed?std::optional<double>{0}:heading,color);return;}
    const auto tips=dark?(color==rgb(255,138,0)?rgb(255,201,112):rgb(168,183,190)):rgb(0,0,0);
    symbol(c,x,y,radius,radar_symbols[category],angle,color,tips,category==4||category==6?0:category==3||category==7?55:72,true);
    if(!fixed&&!heading)c.circle(x,y,radius+6,muted);
}
void aircraft_icon(Canvas& c,int x,int y,int w){
    plane_marker(c,x,y,std::min(w/5,c.size==800?68:34),45,muted);
}
void artwork(Canvas& c,const std::shared_ptr<const Image>& image,int center,int cy,int fallback_width){
    if(image)c.image(center-static_cast<int>(image->width)/2,cy-static_cast<int>(image->height)/2,*image);
    else aircraft_icon(c,center,cy,fallback_width);
}
std::string aircraft_label(const Aircraft& a){
    if(a.ogn_only()){
        if(!a.ogn_model.empty())return a.ogn_model;
        if(a.ogn_category==1||a.ogn_category==6||a.ogn_category==7)return "Glider";
        return a.position_source==AircraftSource::flarm?"FLARM aircraft":"OGN aircraft";
    }
    if(a.catalog&&!a.catalog->aircraft_name.empty())return a.catalog->aircraft_name;
    auto entry=type_mapping(reference::mappings,a.type_icao);
    return entry&&entry->display[0]?entry->display:a.type_icao.empty()?"Unknown aircraft":a.type_icao;
}
bool special(const Aircraft& a,const Settings& s){return s.interest.special_highlights&&a.catalog&&!a.catalog->special_name.empty();}
void gold_star(Canvas& c,int x,int y,int radius){
    std::array<std::pair<int,int>,10> points{};
    for(unsigned i=0;i<points.size();++i){const double angle=i*3.141592653589793/5-3.141592653589793/2;
        const double r=i%2?radius*0.45:radius;points[i]={x+int(std::lround(std::cos(angle)*r)),y+int(std::lround(std::sin(angle)*r))};}
    for(unsigned i=0;i<points.size();++i)c.line(points[i].first,points[i].second,points[(i+1)%10].first,points[(i+1)%10].second,special_gold);
}
// Filled high-contrast radar badge, readable on the compact display too.
void radar_special_star(Canvas& c,int x,int y,int radius){
    static constexpr RadarPoint points[]{{0,-100},{26,-36},{95,-31},{43,14},{59,81},{0,45},{-59,81},{-43,14},{-95,-31},{-26,-36}};
    static constexpr SymbolPrimitive parts[]{{points,10,0,0,0,0}};
    symbol(c,x,y,radius,{parts,1},0,rgb(255,138,0),rgb(255,138,0),0,true);
}
void special_line(Canvas& c,const Aircraft& a,int y,bool include_type=false){
    const bool large=c.size==800;const auto& metadata=*a.catalog;
    const auto name=large?metadata.special_name:(metadata.special_short_name.empty()?metadata.special_name:metadata.special_short_name);
    const auto label=(include_type?aircraft_label(a)+" · ":"")+name;
    const int width=std::min(c.text_width(label,large?1:0),large?550:250);
    gold_star(c,c.size/2-width/2-14,y+(large?16:9),large?9:6);
    c.text(c.size/2+4,y,label,large?1:0,special_gold,large?550:250);
}
std::string special_category(const CatalogIdentity& profile){
    const std::pair<const char*,const char*> labels[]={{"special_livery","Special Livery"},{"historic","Historic Aircraft"},{"research","Research / Prototype"},{"rare","Rare Aircraft"},{"corporate","Corporate Aircraft"},{"government","Government Aircraft"},{"military","Military"}};
    std::string out;for(const auto& category:profile.special_categories)for(const auto& label:labels)if(category==label.first){if(!out.empty())out+=" · ";out+=label.second;}
    return out;
}
std::vector<std::string> wrapped(Canvas& c,const std::string& source,unsigned font,int width){
    std::vector<std::string> lines;std::string line;
    for(std::size_t at=0;at<source.size();){const unsigned char ch=source[at];const auto n=std::min<std::size_t>(source.size()-at,ch<128?1:ch<224?2:ch<240?3:4);
        if(ch=='\n'){lines.push_back(line);line.clear();++at;continue;}
        const auto character=source.substr(at,n);at+=n;const auto previous=line.size();line+=character;
        if(c.text_width(line,font)<=width)continue;
        const auto space=line.find_last_of(' ');
        if(space!=std::string::npos){lines.push_back(line.substr(0,space));line=line.substr(space+1);}
        else{lines.push_back(line.substr(0,previous));line=character;}
    }
    if(!line.empty()||lines.empty())lines.push_back(line);return lines;
}
// Endpoints stay fixed; aircraft centre is the clamped Raspberry-style progress.
void aircraft_route(Canvas& c,const std::optional<Route>& route,const Aircraft& aircraft){
    bool large=c.size==800;
    auto code=[](const std::string& iata,const std::string& icao){return !iata.empty()?iata:!icao.empty()?icao:"--";};
    const auto origin=route?code(route->origin_iata,route->origin):"--";
    const auto destination=route?code(route->destination_iata,route->destination):"--";
    if(!large){
        c.text(126,294,origin,1,white,92);c.text(234,294,destination,1,white,92);
        c.line(169,305,191,305,muted);c.line(185,300,191,305,muted);c.line(185,310,191,305,muted);return;
    }
    c.text(167,440,origin,2,white,135);c.text(633,440,destination,2,white,135);
    airport_name(c,157,route?route->origin_name:"");
    airport_name(c,643,route?route->destination_name:"");
    constexpr int left=250,right=550,y=472;
    c.line(left,y,right,y,muted);c.line(right-9,y-6,right,y,muted);c.line(right-9,y+6,right,y,muted);
    c.circle(left,y,4,muted,true);
    auto progress=route?route_progress(*route,aircraft.position):std::nullopt;
    if(progress){
        int x=left+std::lround((right-left)* *progress);
        for(int dy=-1;dy<=1;++dy)c.line(left,y+dy,x,y+dy,accent);
        c.circle(x,y,22,background,true);
        c.rect(x-19,y-2,35,5,accent);c.line(x+16,y-2,x+20,y,accent);c.line(x+16,y+2,x+20,y,accent);
        for(int d=0;d<17;++d){c.line(x-8,y-d,x+6-d,y-d,accent);c.line(x-8,y+d,x+6-d,y+d,accent);}
        for(int d=0;d<8;++d){c.line(x-19,y-d,x-12-d,y-d,accent);c.line(x-19,y+d,x-12-d,y+d,accent);}
        c.text(400,504,std::to_string(std::lround(*progress*100))+" %",0,accent,200);
    }else c.text(400,504,route?"Position unavailable":"Route unavailable",0,muted,350);
}
struct RouteTrackButton {int x,y,width,height;};
RouteTrackButton route_track_button(unsigned size,bool detail=false){
    if(detail)return size==800?RouteTrackButton{294,99,212,40}:
        RouteTrackButton{int(size)/2-67,int(size*.15),134,24};
    if(size==1280)return {220,21,245,50};
    if(size==800)return {280,44,240,48};
    return {int(size)/2-67,20,134,24};
}
bool route_track_available(const Aircraft& aircraft){return !aircraft.vehicle&&valid_icao24(aircraft.icao24);}
void draw_route_track_button(Canvas& c,bool detail=false){
    const auto b=route_track_button(c.width,detail);
    c.rect(b.x,b.y,b.width,b.height,grid);
    const auto font=c.width>=800?0:4;
    c.text(b.x+b.width/2,b.y+(b.height-(font==4?15:21))/2,
        c.german?"Flug verfolgen":"Track a Flight",font,accent,b.width-12);
}
void route_overview(Canvas& c,const Settings& settings,const RouteOverviewSnapshot& overview,Millis now,bool back){
    c.set_theme(settings);
    const bool large=c.size==800;const int center=c.size/2,x=0,y=large?260:117,w=c.size,h=large?365:164;
    const auto& a=overview.aircraft;
    const auto airport=[](const std::string& iata,const std::string& icao){return iata.empty()?icao:iata;};
    const std::string origin=overview.route?airport(overview.route->origin_iata,overview.route->origin):"--";
    const std::string destination=overview.route?airport(overview.route->destination_iata,overview.route->destination):"--";
    auto geometry=overview.route?great_circle_route(*overview.route):std::nullopt;
    auto metrics=overview.metrics;
    if(!overview.contact||now<*overview.contact||now-*overview.contact>=60000)metrics.reset();
    if(a.position_age_reference&&a.position_seen_seconds&&now>=*a.position_age_reference&&
       double(now-*a.position_age_reference)+double(*a.position_seen_seconds)*1000>=60000)metrics.reset();
    if(overview.stale)metrics.reset();
    if(overview.map&&overview.map->image){
        const auto& map=*overview.map;const auto& v=map.viewport;
        // Keep map contrast uniform, including the top and bottom edges.
        const auto& image=*map.image;
        for(unsigned row=0;row<image.height;++row)for(unsigned col=0;col<image.width;++col){
            const auto pixel=image.pixels[row*image.width+col];
            const unsigned r=pixel>>24,g=(pixel>>16)&255,b=(pixel>>8)&255;
            const unsigned luminance=(54*r+183*g+19*b)/256;
            if(c.light){c.pixel_raw(x+col,y+row,map.fallback||map.attribution.find("CARTO")==std::string::npos?light_map_color(r,g,b):rgb(r,g,b));continue;}
            c.pixel_raw(x+col,y+row,c.light?rgb(215+luminance*35/255,224+luminance*28/255,214+luminance*35/255):rgb(8+luminance*.16,24+luminance*.22,27+luminance*.22));
        }
        if(geometry){
            for(unsigned i=1;i<geometry->points.size();++i){
                const auto p=v.project(geometry->points[i-1]),q=v.project(geometry->points[i]);
                if(std::abs(p.first-q.first)>v.width*.75)continue;
                const auto color=metrics&&double(i)/(geometry->points.size()-1)<=metrics->progress?accent:rgb(179,202,203);
                for(int d=-1;d<(large?4:3);++d)c.clipped_line(p.first,p.second+d,q.first,q.second+d,x,y,w,h,background,180,180);
                for(int d=0;d<(large?3:2);++d)c.clipped_line(p.first,p.second+d,q.first,q.second+d,x,y,w,h,color,255,255);
            }
            const std::pair<Position,std::string> endpoints[]={{overview.route->origin_position,origin},{overview.route->destination_position,destination}};
            for(const auto& endpoint:endpoints){auto p=v.project(endpoint.first);const int px=x+std::lround(p.first),py=y+std::lround(p.second);
                c.circle(px,py,large?6:4,background,true);c.circle(px,py,large?6:4,white);
            }
            if(metrics){auto p=v.project(metrics->ideal_position);auto q=v.project(geometry->points[std::min(64u,unsigned(metrics->progress*64)+1)]);
                const double heading=std::atan2(q.first-p.first,-(q.second-p.second))*180/3.141592653589793;
                plane_marker(c,x+p.first,y+p.second,large?19:9,heading,accent,true);
            }
            // Label the actual airports instead of repeating the route above
            // the map. A small shadow keeps codes legible without a label box.
            const int label_height=large?34:23,label_width=large?130:82;
            const auto first=v.project(endpoints[0].first),second=v.project(endpoints[1].first);
            const bool close=std::abs(first.first-second.first)<label_width&&std::abs(first.second-second.second)<label_height+16;
            for(unsigned i=0;i<2;++i){
                auto p=v.project(endpoints[i].first);const int px=x+std::lround(p.first),py=y+std::lround(p.second);
                const int ly=py+((i==1&&close)?(large?12:8):-(label_height+(large?12:8)));
                c.text(px+1,ly+1,endpoints[i].second,large?1:0,background,label_width);
                c.text(px,ly,endpoints[i].second,large?1:0,white,label_width);
            }
        }
        if(!map.attribution.empty()){
            const bool carto=map.attribution.find("CARTO")!=std::string::npos,stadia=map.attribution.find("Stadia")!=std::string::npos;
            const int footer=stadia?48:carto?34:21;
            c.text(center,y+h-footer+2,"© OpenStreetMap contributors",4,muted,w-8);
            if(carto)c.text(center,y+h-17,"© CARTO",4,muted,w-8);
            if(stadia){c.text(center,y+h-32,"© Stadia Maps, © Stamen Design",4,muted,w-8);c.text(center,y+h-17,"© OpenMapTiles",4,muted,w-8);}
        }
        if(!map.loaded)c.text(center,y+h/2-10,"Map unavailable",0,white,w-40);
    }else{c.text(center,y+h/2-10,geometry?"Map loading":"Route unavailable",0,white,w-40);}
    const std::string percent=metrics?std::to_string(std::lround(metrics->progress*100))+" %":"--";
    const auto remaining=metrics?distance_value(metrics->remaining_km,settings):std::string("--");
    if(back&&route_track_available(a))draw_route_track_button(c);
    else c.text(center,large?57:26,back?"Route overview":"Track / Overview",large?0:4,muted,large?520:270);
    c.text(center,large?104:47,overview.flight.empty()?(a.callsign.empty()?a.icao24:a.callsign):overview.flight,large?2:1,white,large?550:260);
    c.text(center,large?166:75,airline_label(a),large?1:0,accent,large?540:245);
    const auto origin_name=overview.route&&!overview.route->origin_name.empty()?overview.route->origin_name:origin;
    const auto destination_name=overview.route&&!overview.route->destination_name.empty()?overview.route->destination_name:destination;
    c.text(large?230:95,large?211:95,origin_name,large?1:0,white,large?300:142);
    const int arrow_y=large?222:102,arrow_half=large?13:8,arrow_tip=large?6:4;
    c.line(center-arrow_half,arrow_y,center+arrow_half,arrow_y,muted);
    c.line(center+arrow_half-arrow_tip,arrow_y-arrow_tip,center+arrow_half,arrow_y,muted);
    c.line(center+arrow_half-arrow_tip,arrow_y+arrow_tip,center+arrow_half,arrow_y,muted);
    c.text(large?570:265,large?211:95,destination_name,large?1:0,white,large?300:142);
    const int distance_x=large?260:115,progress_x=large?540:245;
    c.text(distance_x,large?650:288,remaining,large?1:0,white,large?310:155);
    c.text(progress_x,large?650:288,percent,large?1:0,accent,large?210:95);
    c.text(distance_x,large?694:313,c.german?"Restdistanz":"Remaining",4,muted,large?310:155);
    c.text(progress_x,large?694:313,c.german?"Idealroute":"Ideal route",4,muted,large?210:95);
    const int py=large?710:328,left=large?226:102,right=large?574:258;
    c.line(left,py,right,py,grid);
    if(metrics){const int done=left+std::lround((right-left)*metrics->progress);c.line(left,py,done,py,accent);}
    if(!metrics&&overview.route)c.text(center,y+h-48,overview.stale?"Route unavailable":"Position unavailable",4,muted,large?500:250);
    if(back){const int by=large?760:342;c.line(center-(large?45:20),by-(large?10:4),center-(large?55:25),by,muted);c.line(center-(large?55:25),by,center-(large?45:20),by+(large?10:4),muted);c.text(center+(large?14:6),large?748:337,"Back",large?0:4,muted,large?100:55);}
    else render_page_dots(c,settings,Mode::tracking,0,false,large?760:342);
}
void badge(Canvas& c,int y,const std::string& text,unsigned face,int width,std::uint16_t color=white){
    int w=std::min(width,c.text_width(text,face))+12,h=face==4?18:face==0?23:34;
    c.rect(c.size/2-w/2,y-3,w,h,background);c.text(c.size/2,y,text,face,color,width);
}
std::string paint_rain_radar(Canvas& c,const View& v,const MapViewport& viewport,bool draw=true){
    if(!v.settings.rain_radar_enabled||v.navigation.mode!=Mode::local)return {};
    const auto& rain=v.live.rain_radar;
    if(rain&&v.utc-rain->generated>30*60)return c.german?"LibreWXR · Daten veraltet":"LibreWXR · stale data";
    if(!rain||!rain->covers(viewport,v.utc))
        return c.german?"Regenradar wartet auf Daten":"Rain radar awaiting data";
    if(draw&&rain->layer.image)c.map_image(rain->layer,viewport,false,100,(v.settings.rain_radar_opacity*15+50)/100,true);
    std::tm local{};char time[8]="--:--";
    if(timezone_local_time(v.settings.timezone_name,rain->generated,local))std::strftime(time,sizeof(time),"%H:%M",&local);
    return std::string("LibreWXR · ")+time;
}
void map_footer(Canvas& c,const MapFrame* map,const std::string& status,const Settings& settings,Mode mode,const std::string& weather={}){
    const bool large=c.size==800;
    const bool stadia=map&&map->attribution.find("Stadia")!=std::string::npos;
    const bool carto=map&&map->attribution.find("CARTO")!=std::string::npos;
    const int weather_y=(stadia?287:carto?303:310)-18;
    const bool weather_footer=!large&&!weather.empty();
    if(map&&!map->attribution.empty()) {
        if(stadia&&large){
            badge(c,764,"© Stadia Maps, © Stamen Design, © OpenMapTiles",4,280,white);
            badge(c,780,"© OpenStreetMap contributors",4,220,white);
        }else if(stadia){
            badge(c,287,"© OpenStreetMap contributors",4,280,white);
            badge(c,303,"© Stadia Maps, © Stamen Design",4,280,white);
            badge(c,319,"© OpenMapTiles",4,280,white);
        }else if(!carto)badge(c,large?766:310,map->attribution,4,large?320:210,muted);
        else if(large)badge(c,766,"© OpenStreetMap contributors · © CARTO",4,260,white);
        else{
            const auto split=map->attribution.find(", © CARTO");
            badge(c,303,map->attribution.substr(0,split),4,280,white);
            badge(c,319,"© CARTO",4,280,white);
        }
    }
    if(!map||!map->loaded||map->loaded!=map->expected||map->fallback)
        badge(c,weather_footer?weather_y-(status.empty()?24:48):large?221:257,map?map->status:"Install offline map pack",0,large?480:250,muted);
    if(!status.empty())badge(c,weather_footer?weather_y-24:large?247:stadia?268:281,status,0,large?470:185,accent);
    if(weather_footer){Canvas credits=c;credits.light=false;badge(credits,weather_y,weather,4,210,white);}
    if(large){
        const auto count=selected_screen_pages(settings,mode,c.width).size();
        if(count){
            const int center=c.width/2,half_span=int(count-1)*12;
            const int left=center-half_span-4,right=center+half_span+4;
            c.rect(left,736,right-left+1,21,background);
            c.circle(left,746,10,background,true);
            c.circle(right,746,10,background,true);
        }
    }else c.rect(c.size/2-35,329,70,18,background);
    render_page_dots(c,settings,mode,1);
}
constexpr auto radar_focus_green=rgb(61,97,12),radar_focus_white=rgb(252,253,248);
void radar_focus_ring(Canvas& c,int x,int y,int radius){
    for(int r=radius;r<radius+3;++r)c.circle(x,y,r,accent);
    for(int r=radius+3;r<radius+6;++r)c.circle(x,y,r,radar_focus_white);
}
void radar_focus_leader(Canvas& c,int x,int y,int radius,int label_x,int label_y){
    const double dx=label_x-x,dy=label_y-y,length=std::hypot(dx,dy);
    if(length<=radius)return;
    const int sx=x+std::lround(dx*radius/length),sy=y+std::lround(dy*radius/length);
    for(int offset=-1;offset<=1;++offset)
        c.line(sx+std::lround(-dy*offset/length),sy+std::lround(dx*offset/length),
               label_x+std::lround(-dy*offset/length),label_y+std::lround(dx*offset/length),radar_focus_white);
    c.line(sx,sy,label_x,label_y,radar_focus_green);
}
void radar_focus_label(Canvas& c,int x,int y,int w,int h){
    c.rect(x+3,y,w-6,h,radar_focus_green);
    c.rect(x,y+3,w,h-6,radar_focus_green);
}
constexpr std::array<RadarQuickFilter,5> radar_filters{{
    RadarQuickFilter::all,RadarQuickFilter::helicopter,RadarQuickFilter::military,
    RadarQuickFilter::glider,RadarQuickFilter::watchlist}};
const char* radar_filter_label(RadarQuickFilter filter,bool german){
    constexpr const char* english[]={"All","Helicopters","Military","Gliders","Watchlist"};
    constexpr const char* german_labels[]={"Alle","Helikopter","Militär","Segelflug","Watchlist"};
    const auto index=static_cast<unsigned>(filter);
    return german?german_labels[index]:english[index];
}
struct RadarFilterBox{
    int x,y,w,h;
    bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
constexpr RadarFilterBox mini_filter_trigger{326,680,148,46};
constexpr RadarFilterBox mini_filter_option(unsigned index){
    return {index==4?329:254+int(index%2)*150,mini_filter_trigger.y-152+int(index/2)*47,142,43};
}
void draw_radar_filter_button(Canvas& c,RadarFilterBox box,const char* label,bool active){
    c.rect(box.x,box.y,box.w,box.h,active?accent:grid);
    c.rect(box.x+1,box.y+1,box.w-2,box.h-2,background);
    c.text(box.x+box.w/2,box.y+(box.h-17)/2,label,0,active?accent:white,box.w-8);
}
void mini_filter_surface(Canvas& c,RadarFilterBox box,int radius,std::uint16_t color,unsigned opacity){
    for(int row=0;row<box.h;++row){
        const int dy=std::max({radius-row,0,row-(box.h-1-radius)});
        const int inset=radius-static_cast<int>(std::sqrt(radius*radius-dy*dy));
        for(int x=inset;x<box.w-inset;++x)c.pixel(box.x+x,box.y+row,color,opacity);
    }
}
void draw_mini_radar_filter(Canvas& c,const View& v){
    const auto filter=v.navigation.radar_filter;
    const bool open=v.navigation.radar_filter_open;
    const auto trigger=mini_filter_trigger;
    mini_filter_surface(c,trigger,23,background,15);
    const int icon=trigger.x+20, center=trigger.y+23;
    const auto color=filter==RadarQuickFilter::all?white:accent;
    c.line(icon-7,center-5,icon+7,center-5,color);
    c.line(icon-5,center,icon+5,center,color);
    c.line(icon-2,center+5,icon+2,center+5,color);
    c.text(trigger.x+82,trigger.y+15,filter==RadarQuickFilter::all?"Filter":radar_filter_label(filter,c.german),0,color,109);
    const int chevron=trigger.x+132,dy=open?3:-3;
    c.line(chevron-3,center+dy/2,chevron,center-dy,color);
    c.line(chevron,center-dy,chevron+3,center+dy/2,color);
    if(!open)return;
    mini_filter_surface(c,{244,trigger.y-162,312,158},18,background,14);
    for(unsigned i=0;i<radar_filters.size();++i){
        const auto option=mini_filter_option(i);
        const bool selected=filter==radar_filters[i];
        if(selected){
            mini_filter_surface(c,option,14,grid,15);
            c.circle(option.x+14,option.y+option.h/2,3,accent,true);
        }
        c.text(option.x+option.w/2,option.y+(option.h-17)/2,
               radar_filter_label(radar_filters[i],c.german),0,selected?accent:white,option.w-24);
    }
}
bool radar_visible_for_filter(const View& v,const Aircraft& aircraft){
    return v.navigation.mode!=Mode::local||radar_filter_matches(v.navigation.radar_filter,aircraft,v.settings.interest);
}
void radar_estimate_dot(Canvas& c,const View& v,const Aircraft& aircraft,int x,int y,int offset,int size){
    if(v.navigation.mode!=Mode::local||!v.radar_motion||!v.radar_motion->estimated(aircraft))return;
    c.circle(x+offset,y-offset,size+1,background,true);
    c.circle(x+offset,y-offset,size,white);
}
}
bool round_radar_filter_tap(Navigation& nav,unsigned size,int x,int y){
    if(size!=800||nav.mode!=Mode::local||nav.page!=1)return false;
    if(mini_filter_trigger.contains(x,y)){nav.radar_filter_open=!nav.radar_filter_open;return true;}
    if(!nav.radar_filter_open)return false;
    for(unsigned i=0;i<radar_filters.size();++i)if(mini_filter_option(i).contains(x,y)){
        nav.radar_filter=radar_filters[i];break;
    }
    nav.radar_filter_open=false;
    return true;
}
namespace {
const std::vector<PositionedAircraft>& round_radar_population(const View& v){
    return v.live.radar_population.empty()&&(!v.exploration||!v.exploration->exploring())?v.live.traffic.population:v.live.radar_population;
}
struct RoundRadarBackdrop {
    std::weak_ptr<const MapFrame> map;
    std::weak_ptr<const RainRadarFrame> rain;
    MapViewport viewport;
    std::string style;
    unsigned opacity=0;
    bool valid=false,light=false,weather_fresh=false;
    std::uint16_t* pixels=nullptr;
    const Image* image=nullptr;
} round_radar_backdrop;
void radar_map(Canvas& destination,const View& v){
    Canvas c=destination;if(v.live.radar_map&&v.live.radar_map->image&&dark_map_style(v.settings.map_style)&&!v.live.radar_map->fallback)c.light=false;
    bool large=c.size==800;auto r=radar(c.size);const auto* map=v.live.radar_map.get();
    const bool soften=v.settings.map_style=="osm"||!map||map->fallback;
    const auto brightness=carto_brightness(v.settings.map_style);
    MapFrame projected;const auto radius=v.exploration?v.exploration->radius():v.settings.radius;
    const auto viewport=v.exploration?v.exploration->viewport(c.size):map?map->viewport:MapViewport{};
    auto& saved=round_radar_backdrop;auto* cache=c.radar_backdrop;
    const bool cacheable=cache&&large&&v.settings.rain_radar_enabled&&map&&map->image;
    const bool fresh=v.live.rain_radar&&v.live.rain_radar->covers(viewport,v.utc);
    const bool same=cacheable&&saved.valid&&saved.pixels==cache&&saved.map.lock()==v.live.radar_map&&saved.image==map->image.get()&&saved.rain.lock()==v.live.rain_radar&&saved.weather_fresh==fresh&&saved.style==v.settings.map_style&&saved.light==c.light&&saved.opacity==v.settings.rain_radar_opacity&&saved.viewport.left==viewport.left&&saved.viewport.top==viewport.top&&saved.viewport.zoom==viewport.zoom&&saved.viewport.source_width==viewport.source_width&&saved.viewport.source_height==viewport.source_height;
    if(same)std::copy(cache,cache+c.width*c.height,c.pixels);
    else if(v.exploration){if(map)c.map_image(*map,viewport,soften,brightness);}
    else if(map&&map->image)c.image(0,0,*map->image,soften,brightness);
    const auto rain=paint_rain_radar(c,v,viewport,!same);
    if(cacheable&&!same){
        std::copy(c.pixels,c.pixels+c.width*c.height,cache);saved.map=v.live.radar_map;saved.image=map->image.get();saved.rain=v.live.rain_radar;saved.viewport=viewport;saved.style=v.settings.map_style;saved.light=c.light;saved.opacity=v.settings.rain_radar_opacity;saved.weather_fresh=fresh;saved.pixels=cache;saved.valid=true;
    }
    if(v.exploration){projected.viewport=viewport;map=&projected;}
    if(large&&v.settings.show_radar_runways&&map)draw_radar_runways(c,map->viewport);
    draw_airports(c,v.settings,v.live,map,radius);
    const auto& population=round_radar_population(v);
    const auto place_marker=[&](const PositionedAircraft& a){return marker(r,radius,a,map?&map->viewport:nullptr,v.radar_motion,v.settings.location);};
    auto visible=[&](const PositionedAircraft& a){
        if(a.aircraft.on_ground.value_or(false)||!radar_visible_for_filter(v,a.aircraft))return false;
        const auto p=place_marker(a);return std::hypot(p.first-r.x,p.second-r.y)<=r.r;
    };
    // Retain the wider history pool for aircraft entering the view, but show
    // trails only while their current marker belongs to the visible radar.
    if(v.settings.show_aircraft_trails&&map){
        for(const auto& a:population){
            if(!valid_aircraft_key(a.aircraft.icao24)||!visible(a))continue;
            draw_aircraft_trails(c,v.live.trails.get(),map->viewport,v.now,v.settings.altitude_trail_colors,false,a.aircraft.icao24);
            if(v.radar_motion)if(const auto trail=v.radar_motion->predicted_trail(a.aircraft))
                draw_predicted_radar_trail(c,map->viewport,*trail,v.settings.altitude_trail_colors);
        }
    }
    auto home=std::pair<double,double>{r.x,r.y};if(map&&v.settings.location)home=map->viewport.project(*v.settings.location);
    c.circle(home.first,home.second,large?8:6,background,true);c.circle(home.first,home.second,3,white,true);
    auto draw_marker=[&](const PositionedAircraft& a,bool chosen){
        if(a.aircraft.on_ground.value_or(false)||!radar_visible_for_filter(v,a.aircraft))return;
        const auto p=place_marker(a);
        if(std::hypot(p.first-r.x,p.second-r.y)>r.r)return;
        if(v.settings.radar_symbol_style=="generic")plane_marker(c,p.first,p.second,large?24:15,a.aircraft.heading_degrees,special(a.aircraft,v.settings)?rgb(255,138,0):chosen?accent:white);else category_marker(c,p.first,p.second,large?24:15,a.aircraft,special(a.aircraft,v.settings)?rgb(255,138,0):chosen?accent:white,!v.live.radar_map||v.live.radar_map->fallback||dark_map_style(v.settings.map_style));
        if(chosen){if(large)radar_focus_ring(c,p.first,p.second,34);else c.circle(p.first,p.second,23,accent);}
        radar_estimate_dot(c,v,a.aircraft,p.first,p.second,large?22:15,large?5:4);
        if(special(a.aircraft,v.settings))radar_special_star(c,p.first+(p.first>int(c.size)-(large?55:35)?-(large?45:29):(large?45:29)),std::clamp(p.second-(large?27:18),10,int(c.size)-10),large?9:6);
        if(large&&chosen){
            const auto& title=a.aircraft.callsign.empty()?(a.aircraft.registration.empty()?a.aircraft.icao24:a.aircraft.registration):a.aircraft.callsign;
            const int width=std::clamp(c.text_width(title,0)+26,90,156),height=28;
            const int top=p.second>644?p.second-48-height:p.second+48;
            const int edge=std::max(std::abs(top-400),std::abs(top+height-400));
            const int half=std::sqrt(std::max(0,398*398-edge*edge));
            const int centre=std::clamp(p.first,400-std::max(0,half-width/2),400+std::max(0,half-width/2));
            radar_focus_leader(c,p.first,p.second,39,centre,top+height/2);
            radar_focus_label(c,centre-width/2,top,width,height);
            c.text(centre,top+4,title,0,radar_focus_white,width-14);
        }else if(large){c.rect(p.first-60,p.second+36,120,21,background);c.text(p.first,p.second+37,a.aircraft.callsign,0,white,116);}
    };
    {
        // Match the aircraft actually displayed by the data worker, including
        // automatic/fallback selection. Navigation may still hold an old tap.
        const auto& selected=v.live.selected_icao24.empty()?v.navigation.selected_icao24:v.live.selected_icao24;
        for(const auto& a:population)if(a.aircraft.icao24!=selected)draw_marker(a,false);
        // Draw the active marker last so overlapping traffic cannot cover it.
        for(const auto& a:population)if(a.aircraft.icao24==selected)draw_marker(a,true);
    }
    const int cy=large?78:61,cx=c.size/2,tip=large?18:12;
    c.circle(cx,cy,tip+5,background,true);c.text(cx,large?32:23,"N",0,white,30);
    for(int dy=0;dy<tip;++dy){int half=dy*7/tip;c.line(cx-half,cy-tip+dy,cx,cy-tip+dy,white);c.line(cx,cy-tip+dy,cx+half,cy-tip+dy,accent);c.line(cx-half,cy+tip-dy,cx+half,cy+tip-dy,muted);}
    std::string status;
    if(age_warning_due(v.live.traffic.last_success,v.now,v.navigation.sleeping))
        status="Last update "+std::to_string((v.now>=*v.live.traffic.last_success?v.now-*v.live.traffic.last_success:0)/1000)+"s";
    if(status.empty()&&v.live.trails_unavailable&&v.settings.show_aircraft_trails)status="Aircraft trails unavailable";
    map_footer(c,v.live.radar_map.get(),status,v.settings,v.navigation.mode,large?std::string{}:rain);
    if(large&&!rain.empty())badge(destination,110,rain,4,250,muted);
    if(!large&&v.live.look_outside&&radar_visible_for_filter(v,v.live.look_outside->aircraft)&&v.live.traffic.last_success&&freshness(v.live.traffic.last_success,v.now,30000)==Freshness::live){
        const auto& p=*v.live.look_outside;
        c.rect(72,111,216,42,background);
        c.text(180,113,"Look Outside",0,accent,210);
        c.text(180,132,p.aircraft.type_icao+"  "+distance_value(p.distance,v.settings)+"  "+std::to_string(p.bearing)+"°",0,white,210);
    }
    if(!large)return;
    if(v.navigation.radar_filter!=RadarQuickFilter::all&&!v.navigation.radar_filter_open&&
       std::none_of(population.begin(),population.end(),visible))
        badge(destination,mini_filter_trigger.y-28,c.german?"Keine Treffer":"No matches",0,200,muted);
    draw_mini_radar_filter(destination,v);
}
// Mini statistics shares the quiet palette and typography of Aircraft and Weather.
void mini_statistics(Canvas& c,const View& v){
    const bool de=v.settings.language=="de";
    const bool now=v.live.traffic.last_success.has_value(),today=v.live.today_available;
    const auto& n=v.live.now;const auto& t=v.live.today;
    c.text(400,49,de?"STATISTIK":"STATISTICS",1,muted,400);
    c.text(400,126,de?"JETZT":"NOW",0,accent,300);
    c.text_scaled(400,167,now?std::to_string(n.aircraft_count):"--",3,white,480,200);
    c.text(400,296,de?"Flugzeuge in der Nähe":"Aircraft nearby",1,muted,530);
    c.line(160,358,640,358,grid);
    const std::string values[]={now?std::to_string(n.airlines):"--",
        now&&n.nearest_km?distance_value(*n.nearest_km,v.settings):"--",
        now?altitude_value(n.highest_ft,v.settings):"--",now?speed_value(n.fastest_kt,v.settings):"--"};
    const char* labels_de[]={"Airlines","Nächstes Flugzeug","Höchste Flughöhe","Höchste Geschwindigkeit"};
    const char* labels_en[]={"Airlines","Nearest aircraft","Highest altitude","Fastest aircraft"};
    for(unsigned i=0;i<4;++i){const int x=i%2?540:260,y=i<2?392:504;
        std::string value=values[i];
        if(de)std::replace(value.begin(),value.end(),'.',',');
        const auto digits=value.find_first_not_of("0123456789");
        if(digits!=std::string::npos&&digits>3&&value[digits]==' ')
            for(int pos=int(digits)-3;pos>0;pos-=3)value.insert(unsigned(pos)," ");
        const unsigned face=c.text_width(value,2)<=260?2:1;
        c.text(x,y,value,face,white,260);
        c.text(x,y+49,de?labels_de[i]:labels_en[i],0,muted,270);
    }
    c.line(160,595,640,595,grid);
    c.text(400,615,de?"HEUTE":"TODAY",0,accent,300);
    const std::size_t counts[]={t.unique_aircraft,t.unique_airlines,t.unique_types};
    const char* totals_de[]={"Flugzeuge","Airlines","Typen"};
    const char* totals_en[]={"Aircraft","Airlines","Types"};
    for(unsigned i=0;i<3;++i){const int x=240+i*160;
        c.text(x,654,today?std::to_string(counts[i]):"--",1,white,150);
        c.text(x,690,de?totals_de[i]:totals_en[i],0,muted,150);
    }
    if(!today||v.live.today_incomplete)c.text(400,717,!today?"TODAY unavailable":"Partial day: recording gaps",4,accent,510);
}
// Successful empty traffic has its own calm scene; failures retain their status view.
void mini_clear_sky(Canvas& c){
    const auto cyan=rgb(156,222,235);
    if(!c.light)for(int y=0;y<800;++y)for(int x=0;x<800;++x){
        double glow=std::max(0.0,1.0-std::hypot((x-400)/610.0,(y-528)/610.0));
        unsigned d=((x&3)*5+(y&3)*3)%8;
        c.pixel(x,y,rgb(7+15*glow+d/2,27+42*glow+d/2,39+46*glow+d/2));
    }
    c.text(400,66,"Aircraft",1,cyan,500);
    c.circle(440,264,49,rgb(51,89,104));
    for(int dy=0;dy<3;++dy){c.line(246,324+dy,317,324+dy,rgb(48,86,102));c.line(523,283+dy,577,283+dy,rgb(48,86,102));}
    c.line(263,338,307,338,rgb(48,86,102));c.line(539,296,599,296,rgb(48,86,102));
    plane_marker(c,400,290,67,36,rgb(164,228,239),false);
    c.text(400,389,"Clear skies",3,white,650);
    c.text(400,457,"No aircraft nearby",1,rgb(166,199,208),600);
    c.line(365,519,435,519,rgb(60,94,108));
    const std::string watching=translated("Watching the skies",c.german);
    int w=c.text_width(watching,0);c.circle(400-w/2-17,558,4,rgb(167,235,145),true);
    c.text(411,546,watching,0,rgb(154,189,199),580);
    auto ridge=[&](const std::vector<std::pair<int,int>>& points,std::uint16_t ink){
        for(std::size_t i=1;i<points.size();++i){auto a=points[i-1],b=points[i];
            for(int x=a.first;x<b.first;++x)c.line(x,a.second+(x-a.first)*(b.second-a.second)/(b.first-a.first),x,799,ink);}
    };
    ridge({{0,687},{65,657},{110,673},{169,628},{235,675},{285,651},{340,683},{410,640},{467,672},{529,651},{601,681},{663,635},{726,674},{800,650}},rgb(24,58,72));
    ridge({{0,723},{108,704},{190,719},{290,688},{360,707},{458,695},{548,718},{660,692},{800,718}},rgb(9,38,48));
    c.rect(538,668,17,40,rgb(6,30,40));c.rect(533,662,27,6,rgb(6,30,40));c.rect(525,700,42,8,rgb(6,30,40));
}
}
bool render_qr(Canvas& c,int cx,int y,int scale,const std::string& url){std::uint8_t temp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)],code[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
    if(!qrcodegen_encodeText(url.c_str(),temp,code,qrcodegen_Ecc_MEDIUM,1,10,qrcodegen_Mask_AUTO,true))return false;
    int n=qrcodegen_getSize(code),x=cx-(n+8)*scale/2;c.rect(x,y,(n+8)*scale,(n+8)*scale,0xffff);
    for(int j=0;j<n;++j)for(int i=0;i<n;++i)if(qrcodegen_getModule(code,i,j))c.rect(x+(i+4)*scale,y+(j+4)*scale,scale,scale,0);
    return true;
}
std::string radar_hit(unsigned size,Radius radius,const std::vector<PositionedAircraft>& population,int x,int y,const MapFrame* map,RadarQuickFilter filter,const InterestConfig* interests,const RadarMotion* motion,std::optional<Position> observer){auto r=radar(size);if(std::hypot(x-r.x,y-r.y)>r.r)return {};double best=size==360?18:30;std::string id;
    for(const auto& a:population){
        if(a.aircraft.on_ground.value_or(false)||(interests&&!radar_filter_matches(filter,a.aircraft,*interests)))continue;
        const auto p=marker(r,radius,a,map?&map->viewport:nullptr,motion,observer);
        if(std::hypot(p.first-r.x,p.second-r.y)>r.r)continue;
        const double d=std::hypot(x-p.first,y-p.second);
        if(d<best){best=d;id=a.aircraft.icao24;}
    }
    return id;
}
int menu_hit(unsigned size,int x,int y){const bool large=size==800;int top=large?160:55,row=large?45:18,left=int(size)/2-(large?215:125),width=large?430:250;
    if(x<left||x>=left+width||y<top||y>=top+row*(large?11:15))return -1;return (y-top)/row;}
namespace {
constexpr int mini_mode_left=185,mini_mode_width=430,mini_mode_height=66;
constexpr std::array<int,3> mini_mode_tops{{230,316,443}};
}
int mini_mode_hit(int x,int y){
    if(x<mini_mode_left||x>=mini_mode_left+mini_mode_width)return -1;
    for(unsigned i=0;i<mini_mode_tops.size();++i)if(y>=mini_mode_tops[i]&&y<mini_mode_tops[i]+mini_mode_height)return int(i);
    return -1;
}
void select_radar_marker(Navigation& nav,const Settings& settings,const LiveSnapshot& live,Millis now,int x,int y,unsigned size,const RadarMotion* motion){
    const auto& population=live.radar_population.empty()?live.traffic.population:live.radar_population;
    const auto id=look_outside_hit(settings,live,now,x,y)&&radar_filter_matches(nav.radar_filter,live.look_outside->aircraft,settings.interest)?live.look_outside->aircraft.icao24:
        radar_hit(size,settings.radius,population,x,y,live.radar_map.get(),nav.radar_filter,&settings.interest,motion,settings.location);
    if(!id.empty()){nav.select_marker(id,now,population);nav.select_marker(id,now,live.traffic.population);}
}
void aircraft_fallback_symbol(Canvas& c,const Aircraft& a,int x,int y,unsigned radius,std::uint16_t color){category_marker(c,x,y,radius,a,color,true);}
void prepare_aircraft_details(LiveSnapshot& live,const std::string& selected,bool fallback){
    const bool same_selection=live.selected_aircraft&&live.selected_aircraft->aircraft.icao24==selected&&live.selected_icao24==selected;
    if(selected.empty()||(same_selection&&live.image))return;
    std::optional<PositionedAircraft> chosen;
    std::optional<Millis> contact;
    for(const auto& item:live.traffic.population)if(item.aircraft.icao24==selected){chosen=item;contact=live.traffic.last_success;break;}
    if(!chosen)for(const auto& item:live.radar_population)if(item.aircraft.icao24==selected){chosen=item;break;}
    if(!chosen&&live.look_outside&&live.look_outside->aircraft.icao24==selected){chosen=live.look_outside;contact=live.traffic.last_success;}
    if(!chosen&&same_selection){chosen=live.selected_aircraft;contact=live.selected_contact;}
    if(!chosen&&fallback&&!live.traffic.population.empty()){chosen=live.traffic.population.front();contact=live.traffic.last_success;}
    live.selected_aircraft=std::move(chosen);live.selected_icao24=live.selected_aircraft?live.selected_aircraft->aircraft.icao24:selected;live.selected_contact=contact;
    if(!same_selection){live.selected_route.reset();live.airline_logo.reset();live.logo_asset={};}
    live.image.reset();live.livery={};
    if(live.selected_aircraft){const auto& chosen_aircraft=live.selected_aircraft->aircraft;
        const auto same=[&](const PreparedAircraftImage& entry){const auto& cached=entry.aircraft.aircraft;return entry.image&&cached.type_icao==chosen_aircraft.type_icao&&livery_airline(cached)==livery_airline(chosen_aircraft)&&(cached.catalog?cached.catalog->livery_filename:std::string{})==(chosen_aircraft.catalog?chosen_aircraft.catalog->livery_filename:std::string{})&&(cached.catalog?cached.catalog->version:std::string{})==(chosen_aircraft.catalog?chosen_aircraft.catalog->version:std::string{})&&(cached.catalog?cached.catalog->airline_id:std::string{})==(chosen_aircraft.catalog?chosen_aircraft.catalog->airline_id:std::string{});};
        for(const auto* entries:{&live.detail_images})for(const auto& entry:*entries)if(same(entry)){live.image=entry.image;live.livery=entry.asset;break;}
    }
    if(!live.image&&live.selected_aircraft&&live.look_outside&&live.look_outside->aircraft.icao24==selected){
        live.image=live.look_outside_image;live.livery=live.look_outside_livery;
    }
}
char keyboard_hit(unsigned size,int x,int y){
    int left=size==360?54:160,top=size==360?90:180,w=size==360?42:80,h=size==360?30:60;
    if(x>=left&&x<left+6*w&&y>=top&&y<top+6*h)return "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[((y-top)/h)*6+(x-left)/w];
    int bottom=size==360?280:570,bw=size==360?72:140;
    left=size==360?72:190;
    if(x>=left&&x<left+3*bw&&y>=bottom&&y<bottom+(size==360?32:60))return "!<>"[(x-left)/bw];
    return 0;
}
// Mini and Micro reserve the airline line for readable text.
void airline_line(Canvas& c,const Aircraft& a,int y){
    c.text(c.size/2,y,airline_label(a),c.size==800?1:0,accent,c.size==800?580:280);
}
unsigned special_detail_pages(const Aircraft& a){
    if(!a.catalog)return 1;Canvas measure(nullptr,800);
    return std::max(1u,unsigned((wrapped(measure,a.catalog->special_description,0,590).size()+13)/14));
}
namespace {
bool special_profile(const Aircraft& a){return a.catalog&&!a.catalog->special_name.empty()&&!a.catalog->special_categories.empty();}
std::pair<int,int> category_position(unsigned i,unsigned count){
    Canvas measure(nullptr,800);const int width=measure.text_width("SPECIAL AIRCRAFT",0);
    return {400-(int(count)*42+8+width)/2+21+int(i)*42,68};
}
void category_icon(Canvas& c,int x,int y,const std::string& id){
    for(const auto& item:special_symbols)if(id==item.id){symbol(c,x,y,28,item.shape,0,rgb(255,138,0),rgb(255,138,0));break;}
}
void special_header(Canvas& c,const Aircraft& a,const std::shared_ptr<const Image>& image){
    const unsigned count=std::min<std::size_t>(special_categories.size(),a.catalog->special_categories.size());
    const int width=c.text_width("SPECIAL AIRCRAFT",0);
    const int left=400-(int(count)*42+8+width)/2;
    c.text(left+int(count)*42+8+width/2,58,"SPECIAL AIRCRAFT",0,rgb(255,138,0),width+2);
    c.text(400,104,a.registration.empty()?"--":a.registration,2,white,450);
    c.text(400,159,airline_label(a),1,accent,550);
    c.text(400,196,aircraft_label(a),0,muted,480);
    for(unsigned i=0;i<count;++i){auto xy=category_position(i,count);category_icon(c,xy.first,xy.second,a.catalog->special_categories[i]);}
    artwork(c,image,400,318,640);
}
void special_pages(Canvas& c,const View& v,const Aircraft& a,const std::shared_ptr<const Image>& image,double distance,const std::optional<Route>& route){
    const SpecialViewState empty;const auto& state=v.special_view?*v.special_view:empty;const auto& meta=*a.catalog;
    const auto orange=rgb(255,138,0);const int center=c.size/2;
    for(int i=0;i<(c.size==800?3:2);++i)c.circle(center,center,center-7-i,orange);
    if(c.size==360){
        c.text(180,27,"Special Aircraft",0,muted,230);
        c.text(180,60,a.registration.empty()?(a.callsign.empty()?a.icao24:a.callsign):a.registration,1,white,270);
        airline_line(c,a,94);c.text(180,115,aircraft_label(a),0,muted,290);
        artwork(c,image,180,165,235);
        if(state.page==0){
            const auto name=wrapped(c,meta.special_short_name.empty()?meta.special_name:meta.special_short_name,0,290);
            int y=208;for(unsigned i=0;i<std::min<std::size_t>(2,name.size());++i){c.text(180,y,name[i],0,white,290);y+=18;}
            y+=9;const auto summary=wrapped(c,meta.special_summary,0,280);
            for(unsigned i=0;i<std::min<std::size_t>(4,summary.size());++i){c.text(180,y,summary[i]+(i==3&&summary.size()>4?"…":""),0,muted,280);y+=18;}
        }else{
            pair(c,103,238,"DISTANCE",std::isfinite(distance)?distance_value(distance,v.settings):"--",false);
            pair(c,257,238,"ALTITUDE",altitude_value(a.altitude_ft,v.settings),false);
            aircraft_route(c,route,a);
        }
        c.text(180,320,state.page==0?"Tap for flight details":"Tap for aircraft info",0,accent,210);
        render_page_dots(c,v.settings,v.navigation.mode,v.navigation.page,false,342);
        return;
    }
    if(state.full_text){
        c.text(400,65,"Special Aircraft",1,muted,360);c.text(400,112,a.registration,1,accent,450);
        // Mini has room for a readable 24px body face, including long descriptions.
        // Sixteen 32px rows stay inside the circular text area above the footer.
        constexpr unsigned visible_lines=16;
        const auto lines=wrapped(c,meta.special_name+"\n"+meta.special_description,1,550);const unsigned offset=std::min(state.text_offset,lines.size()>visible_lines?unsigned(lines.size()-visible_lines):0u);
        for(unsigned i=offset;i<lines.size()&&i<offset+visible_lines;++i)c.text(400,162+int(i-offset)*32,lines[i],1,white,550);
        c.text(400,710,"Swipe to scroll · Tap to go back",0,accent,410);return;
    }
    special_header(c,a,image);
    if(state.page==0){
        auto name=wrapped(c,meta.special_name,2,590);if(name.size()>2&&!meta.special_short_name.empty())name=wrapped(c,meta.special_short_name,2,590);
        int y=429;const bool long_name=name.size()>2;
        if(!long_name)for(const auto& line:name){c.text(400,y,line,2,white,590);y+=44;}
        y=std::max(y+16,534);const auto full=wrapped(c,meta.special_description,0,590);auto description=full;
        if(y+int(description.size())*25>620&&!meta.special_summary.empty())description=wrapped(c,meta.special_summary,0,590);
        const bool long_text=long_name||y+int(description.size())*25>620||description!=full;
        if(!long_name&&y+int(description.size())*25<=620)for(const auto& line:description){c.text(400,y,line,0,muted,590);y+=25;}
        c.text(400,635,special_category(meta),0,orange,590);
        if(long_text)c.text(400,678,"Read full details",0,accent,380);
        c.text(400,714,"Tap for flight details >",0,accent,360);
    }else{
        // Existing route formatting and data source, in the shared content area.
        aircraft_route(c,route,a);
        pair(c,255,548,"DISTANCE",(std::isfinite(distance)?distance_value(distance,v.settings):"--"),true);
        pair(c,545,548,"ALTITUDE",altitude_value(a.altitude_ft,v.settings),true);
        pair(c,255,645,"GROUND SPEED",speed_value(a.speed_kt,v.settings),true);
        pair(c,545,645,"REGISTRATION",a.registration.empty()?"--":a.registration,true);
        c.text(400,714,"Tap for aircraft information",0,accent,390);
    }
    render_page_dots(c,v.settings,v.navigation.mode,v.navigation.page,false,762);
    if(!state.tooltip.empty()){c.rect(150,220,500,48,background);c.text(400,230,state.tooltip,0,accent,470);}
}
}
bool special_view_touch(SpecialViewState& state,const Aircraft& a,Gesture gesture,int x,int y,unsigned display_size){
    if(!special_profile(a))return false;state.reset(a.icao24);
    if(display_size==360){if(gesture!=Gesture::tap)return false;state.page=1-state.page;return true;}
    if(state.full_text){if(gesture==Gesture::tap){state.full_text=false;state.text_offset=0;}else if(gesture==Gesture::up)state.text_offset+=5;else if(gesture==Gesture::down)state.text_offset=state.text_offset>5?state.text_offset-5:0;return true;}
    if(!state.tooltip.empty()){if(gesture==Gesture::tap)state.tooltip.clear();return true;}
    if(gesture==Gesture::tap){
        for(unsigned i=0;i<std::min<std::size_t>(special_categories.size(),a.catalog->special_categories.size());++i){auto xy=category_position(i,std::min<std::size_t>(special_categories.size(),a.catalog->special_categories.size()));if(std::abs(x-xy.first)<=22&&std::abs(y-xy.second)<=22){
            CatalogIdentity category;category.special_categories={a.catalog->special_categories[i]};state.tooltip=special_category(category);return true;
        }}
        if(state.page==0&&y>=640&&y<=695&&x>=190&&x<=610){state.full_text=true;state.text_offset=0;return true;}
        state.page=1-state.page;return true;
    }
    return false;
}
bool route_back_hit(unsigned size,int x,int y){
    if(size==1280)return x>=24&&x<204&&y>=20&&y<76;
    // The text sits near the curved bezel; include its surrounding bottom area.
    return size==800?x>=260&&x<540&&y>=720&&y<800:x>=105&&x<255&&y>=320&&y<360;
}
bool route_track_hit(unsigned size,const Aircraft& aircraft,int x,int y,bool detail){
    const auto b=route_track_button(size,detail);
    return route_track_available(aircraft)&&x>=b.x&&x<b.x+b.width&&y>=b.y&&y<b.y+b.height;
}
bool draw_detail_route_track_button(Canvas& canvas,const Aircraft& aircraft){
    if(!route_track_available(aircraft))return false;
    draw_route_track_button(canvas,true);return true;
}
bool route_link_hit(const View& v,unsigned size,int x,int y){
    if(v.setup||v.flight_entry||v.navigation.menu_open||v.navigation.mode!=Mode::local||v.navigation.page!=0||
       v.special_details||!v.live.selected_route||!v.live.selected_aircraft||
       v.live.selected_aircraft->aircraft.icao24!=v.live.selected_icao24)return false;
    if(size==1280)return x>=646&&x<945&&y>=378&&y<472&&(!v.live.selected_route->origin.empty()||!v.live.selected_route->destination.empty());
    if(special_profile(v.live.selected_aircraft->aircraft)&&(!v.special_view||v.special_view->full_text||v.special_view->page!=1))return false;
    return size==800?(x>=95&&x<=705&&y>=430&&y<=535):(x>=65&&x<=295&&y>=280&&y<=323);
}
namespace {
struct AirportMapPlacement {int x,y;double scale;};
struct AirportMapClip {
    int left,top,right,bottom;
    bool contains(int x,int y)const{return x>=left&&x<right&&y>=top&&y<bottom;}
};
AirportMapPlacement airport_map_placement(unsigned image_width,unsigned image_height,unsigned width,unsigned height){
    if(width!=1280)return {(int(width)-int(image_width))/2,(int(height)-int(image_height))/2,1.};
    const auto scale=std::min(852./std::max(1u,image_width),548./std::max(1u,image_height));
    return {24+int((852-image_width*scale)/2),74+int((548-image_height*scale)/2),scale};
}
const MapFrame* airport_basemap(const AirportMapScene& scene){
    const auto* base=scene.basemap;
    return base&&scene.airport&&base->image&&base->loaded&&base->viewport.source_width>0&&base->viewport.source_height>0&&
        distance_km(base->viewport.center,scene.airport->position)<=.1?base:nullptr;
}
const AirportMap* airport_legacy_map(const AirportMapScene& scene,const MapFrame* base,bool plus){
    const auto* chart=scene.chart;
    return chart&&scene.airport&&chart->icao==scene.airport->icao&&chart->variant==(plus?"plus":"mini")&&chart->image&&
        !chart->overlay&&(!base||!plus||scene.mode!=Mode::airport)?chart:nullptr;
}
struct AirportOverlayPlacement {double x,y,sx,sy;};
AirportOverlayPlacement airport_overlay_placement(const AirportMap& map,const MapViewport& viewport,const AirportMapPlacement& base){
    const auto [x,y]=viewport.project_mercator(map.min_x,map.max_y);
    const auto [right,bottom]=viewport.project_mercator(map.max_x,map.min_y);
    return {base.x+x*base.scale,base.y+y*base.scale,
            (right-x)*base.scale/map.width,(bottom-y)*base.scale/map.height};
}
AirportMapPlacement airport_map_fitted(const AirportMapScene& scene,unsigned image_width,unsigned image_height,unsigned width,unsigned height,const MapFrame* base){
    const auto regular=airport_map_placement(image_width,image_height,width,height);
    const auto* chart=scene.chart;
    if(width!=1280||scene.mode!=Mode::airport||!chart||!scene.airport||chart->icao!=scene.airport->icao||
       chart->variant!="plus"||!chart->image||!chart->width||!chart->height)return regular;
    const auto projected=base?airport_overlay_placement(*chart,base->viewport,{0,0,1}):AirportOverlayPlacement{0,0,1,1};
    if(!(projected.sx>0&&projected.sy>0))return regular;
    double left=image_width,top=image_height,right=0,bottom=0;
    for(const auto& runway:chart->runways)for(const auto& [x,y]:runway.points){
        const auto px=projected.x+x*projected.sx,py=projected.y+y*projected.sy;
        left=std::min(left,px);right=std::max(right,px);top=std::min(top,py);bottom=std::max(bottom,py);
    }
    if(right-left<1&&bottom-top<1)return regular;
    if(!scene.selected_icao24.empty()&&scene.traffic&&scene.traffic->airport_id==scene.airport->id){
        for(const auto& item:scene.traffic->aircraft)if(item.aircraft.icao24==scene.selected_icao24&&item.aircraft.position){
            const auto& position=*item.aircraft.position;
            const auto point=base?std::optional<std::pair<double,double>>{base->viewport.project(position)}:chart->project(position);
            if(point&&point->first>=0&&point->first<image_width&&point->second>=0&&point->second<image_height){
                left=std::min(left,point->first);right=std::max(right,point->first);
                top=std::min(top,point->second);bottom=std::max(bottom,point->second);
            }
            break;
        }
    }
    const double scale=std::clamp(std::min(750./std::max(1.,right-left),428./std::max(1.,bottom-top)),regular.scale,regular.scale*2.25);
    const auto center=[&](double focus,unsigned source,int start,int span){
        const int extent=int(source*scale);
        if(extent<span)return start+(span-extent)/2;
        return std::clamp(int(std::lround(start+span/2.-focus*scale)),start+span-extent,start);
    };
    return {center((left+right)/2,image_width,24,852),center((top+bottom)/2,image_height,74,548),scale};
}
AirportMapClip airport_map_clip(const AirportMapPlacement& place,unsigned width,unsigned height,bool plus){
    AirportMapClip clip{place.x,place.y,place.x+int(width*place.scale),place.y+int(height*place.scale)};
    if(plus){clip.left=std::max(24,clip.left);clip.top=std::max(74,clip.top);clip.right=std::min(876,clip.right);clip.bottom=std::min(622,clip.bottom);}
    return clip;
}
void draw_airport_overlay(Canvas& c,const Image& image,const AirportOverlayPlacement& overlay,
                          const AirportMapClip& clip){
    if(!(overlay.sx>0&&overlay.sy>0))return;
    const int left=std::max(clip.left,int(std::ceil(overlay.x-.5)));
    const int top=std::max(clip.top,int(std::ceil(overlay.y-.5)));
    const int right=std::min(clip.right,int(std::ceil(overlay.x+image.width*overlay.sx-.5)));
    const int bottom=std::min(clip.bottom,int(std::ceil(overlay.y+image.height*overlay.sy-.5)));
    for(int y=top;y<bottom;++y){
        const auto row=unsigned(std::clamp((y+.5-overlay.y)/overlay.sy,0.,double(image.height-1)))*image.width;
        for(int x=left;x<right;++x){
            const auto p=image.pixels[row+unsigned(std::clamp((x+.5-overlay.x)/overlay.sx,0.,double(image.width-1)))];
            // Keep the chart markings legible without washing out the basemap.
            if(p&255)c.pixel_raw(x,y,rgb(p>>24,(p>>16)&255,(p>>8)&255),((p&255)*9+127)/255);
        }
    }
}
const char* airport_motion_label(AirportMotion motion,bool de){
    switch(motion){
        case AirportMotion::ground:return de?"Am Boden":"On ground";
        case AirportMotion::stopped:return de?"Steht":"Stopped";
        case AirportMotion::taxiing:return de?"Rollt":"Taxiing";
        case AirportMotion::taking_off:return de?"Startet":"Taking off";
        case AirportMotion::landing:return de?"Landet":"Landing";
        case AirportMotion::airborne:return de?"In der Luft":"Airborne";
        default:return "—";
    }
}
}
std::vector<const AirportAircraft*> airport_map_traffic(const AirportMapScene& scene){
    std::vector<const AirportAircraft*> result;
    const auto* traffic=scene.traffic;
    if(traffic&&scene.airport&&traffic->airport_id==scene.airport->id)
        for(const auto& a:traffic->aircraft)if(traffic->shows(a,scene.now))result.push_back(&a);
    return result;
}
const AirportAircraft* airport_map_selection(const std::vector<const AirportAircraft*>& traffic,const std::string& id,bool fallback){
    const auto selected=std::find_if(traffic.begin(),traffic.end(),[&](const auto* item){return item->aircraft.icao24==id;});
    return selected!=traffic.end()?*selected:(fallback&&!traffic.empty()?traffic.front():nullptr);
}
const AirportAircraft* airport_map_row_hit(const std::vector<const AirportAircraft*>& traffic,unsigned offset,int x,int y){
    if(x<918||x>=1256||y<airport_traffic_top||y>=airport_traffic_top+int(airport_traffic_page_size)*airport_traffic_row_height)return nullptr;
    if(traffic.empty())return nullptr;
    const auto last_page=(traffic.size()-1)/airport_traffic_page_size*airport_traffic_page_size;
    const auto row=std::min(std::size_t(offset),last_page)+(y-airport_traffic_top)/airport_traffic_row_height;
    return row<traffic.size()?traffic[row]:nullptr;
}
std::string airport_map_aircraft_hit(const AirportMapScene& scene,int x,int y,unsigned screen_width){
    const bool plus=screen_width==1280;
    const auto* base=airport_basemap(scene);
    const auto* chart=airport_legacy_map(scene,base,plus);
    if(!chart&&!base)return {};
    const auto width=chart?chart->width:base->viewport.width,height=chart?chart->height:base->viewport.height;
    const auto place=airport_map_fitted(scene,width,height,screen_width,plus?720:800,chart?nullptr:base);
    const auto clip=airport_map_clip(place,width,height,plus);
    if(!clip.contains(x,y))return {};
    const AirportAircraft* closest=nullptr;
    double best=19;
    for(const auto* item:airport_map_traffic(scene))if(item->aircraft.position){
        const auto& position=*item->aircraft.position;
        const auto point=chart?chart->project(position):std::optional<std::pair<double,double>>{base->viewport.project(position)};
        if(!point||point->first<0||point->first>=width||point->second<0||point->second>=height)continue;
        const int marker_x=place.x+std::lround(point->first*place.scale),marker_y=place.y+std::lround(point->second*place.scale);
        if(!clip.contains(marker_x,marker_y)||(!plus&&std::hypot(marker_x-400,marker_y-400)>374))continue;
        const auto distance=std::hypot(x-marker_x,y-marker_y);
        if(distance<best){closest=item;best=distance;}
    }
    return closest?closest->aircraft.icao24:std::string{};
}
std::string airport_map_runway_hit(const AirportMapScene& scene,unsigned width,unsigned height,int x,int y){
    const auto* map=scene.chart;if(!map||!scene.airport||map->icao!=scene.airport->icao)return {};
    if(width==1280&&(x<24||x>=876||y<74||y>=622))return {};
    const auto* base=airport_basemap(scene);
    if(map->overlay&&!base)return {};
    const bool projected=base&&(map->overlay||(width==1280&&scene.mode==Mode::airport));
    const unsigned map_width=projected?base->viewport.width:map->width,map_height=projected?base->viewport.height:map->height;
    const auto place=airport_map_fitted(scene,map_width,map_height,width,height,projected?base:nullptr);
    if(!airport_map_clip(place,map_width,map_height,width==1280).contains(x,y))return {};
    const auto transform=projected?airport_overlay_placement(*map,base->viewport,place):AirportOverlayPlacement{double(place.x),double(place.y),place.scale,place.scale};
    if(!(transform.sx>0&&transform.sy>0))return {};
    double best=14;std::string ref;
    for(const auto& runway:map->runways)for(unsigned i=1;i<runway.points.size();++i){
        const auto a=runway.points[i-1],b=runway.points[i];
        const double ax=transform.x+a.first*transform.sx,ay=transform.y+a.second*transform.sy;
        const double dx=(b.first-a.first)*transform.sx,dy=(b.second-a.second)*transform.sy,len=dx*dx+dy*dy;
        const double t=len?std::clamp(((x-ax)*dx+(y-ay)*dy)/len,0.,1.):0.;const auto d=std::hypot(x-ax-t*dx,y-ay-t*dy);
        if(d<best){best=d;ref=runway.ref;}
    }
    return ref;
}
namespace {
constexpr int mini_airport_card_x=172,mini_airport_card_y=548,mini_airport_card_width=456,mini_airport_card_height=154;
void render_mini_airport_aircraft(Canvas& c,const View& v,const AirportAircraft& selected){
    const auto& live=selected.aircraft;
    const auto& details=v.live.airport_aircraft_details;
    const bool ready=details&&details->aircraft.icao24==live.icao24&&details->aircraft.callsign==live.callsign;
    const auto& aircraft=ready?details->aircraft:live;
    const auto& id=!aircraft.callsign.empty()?aircraft.callsign:!aircraft.registration.empty()?aircraft.registration:aircraft.icao24;
    const bool german=v.settings.language=="de";
    c.rect(mini_airport_card_x,mini_airport_card_y,mini_airport_card_width,mini_airport_card_height,grid);
    c.rect(mini_airport_card_x+1,mini_airport_card_y+1,mini_airport_card_width-2,mini_airport_card_height-2,background);
    c.text(194,560,id,2,accent,340,false);
    c.text(602,552,"×",1,muted,28);
    c.text(194,603,airline_label(aircraft,german),0,white,225,false);
    c.text(194,628,aircraft_label(aircraft),0,muted,225,false);
    if(!aircraft.registration.empty()&&aircraft.registration!=id)c.text(194,653,aircraft.registration,0,muted,225,false);
    if(ready&&details->image)c.image(522-int(details->image->width)/2,628-int(details->image->height)/2,*details->image);
    else aircraft_fallback_symbol(c,aircraft,522,628,25,muted);
    const auto motion=airport_position_within(selected,v.now,airport_movement_position_age)?
        airport_motion_label(selected.motion,german):(german?"Letzte Position":"Last position");
    c.text(522,662,motion,4,muted,175);
}
}
bool mini_airport_card_hit(int x,int y){
    return x>=mini_airport_card_x&&x<mini_airport_card_x+mini_airport_card_width&&
           y>=mini_airport_card_y&&y<mini_airport_card_y+mini_airport_card_height;
}
bool mini_airport_card_close_hit(int x,int y){
    return mini_airport_card_hit(x,y)&&x>=580&&y<590;
}
void render_airport_map(Canvas& c,const View& v){
    c.set_theme(v.settings);
    c.clear(background);const bool plus=c.width==1280;const auto* airport=v.airport_details;if(!airport)return;
    const auto scene=airport_map_scene(v);
    const auto* map=scene.chart;
    if(map&&(map->icao!=airport->icao||map->variant!=(plus?"plus":"mini")||!map->image))map=nullptr;
    const auto* basemap=airport_basemap(scene);
    if(map&&map->overlay&&!basemap)map=nullptr;
    const auto* legacy=airport_legacy_map(scene,basemap,plus);
    const auto traffic=airport_map_traffic(scene);
    const auto* selected_aircraft=plus||v.navigation.mode==Mode::airport?
        airport_map_selection(traffic,v.airport_selected_icao24,plus):nullptr;
    const bool de=v.settings.language=="de";
    if(legacy||basemap){
        const auto& image=legacy?*legacy->image:*basemap->image;
        const unsigned map_width=legacy?legacy->width:basemap->viewport.width,map_height=legacy?legacy->height:basemap->viewport.height;
        const auto placement=airport_map_fitted(scene,map_width,map_height,c.width,c.height,legacy?nullptr:basemap);
        const auto clip=airport_map_clip(placement,map_width,map_height,plus);
        const int ox=placement.x,oy=placement.y;const double scale=placement.scale;
        const auto px=[&](double x){return ox+int(std::lround(x*scale));};
        const auto py=[&](double y){return oy+int(std::lround(y*scale));};
        if(plus){
            const unsigned x_step=std::lround(65536.*image.width/map_width/scale);
            const auto x_start=unsigned(clip.left-ox)*x_step;
            for(int y=clip.top;y<clip.bottom;++y){
                const auto row=std::min(image.height-1,unsigned((y-oy)*image.height/(map_height*scale)))*image.width;
                unsigned source_x=x_start;
                for(int x=clip.left;x<clip.right;++x,source_x+=x_step){
                    const auto p=image.pixels[row+std::min(image.width-1,source_x>>16)];
                    if(p&255)c.pixel_raw(x,y,rgb(p>>24,(p>>16)&255,(p>>8)&255),((p&255)*15+127)/255);
                }
            }
        }else c.image(ox,oy,image);
        if(map){
            AirportOverlayPlacement chart{double(ox),double(oy),scale,scale};
            if(!legacy){
                chart=airport_overlay_placement(*map,basemap->viewport,placement);
                if(map->overlay)draw_airport_overlay(c,*map->image,chart,clip);
            }
            const auto chart_pixel=[&](const auto& point){
                return std::pair{int(std::lround(chart.x+point.first*chart.sx)),int(std::lround(chart.y+point.second*chart.sy))};
            };
            for(const auto& runway:map->runways)for(unsigned i=1;i<runway.points.size();++i){
                const bool selected=runway.ref==v.airport_runway;
                if(!selected&&(legacy||map->overlay))continue;
                const auto start=chart_pixel(runway.points[i-1]),end=chart_pixel(runway.points[i]);
                const auto stroke=[&](int dx,int dy,std::uint16_t ink){
                    c.clipped_line(start.first+dx-clip.left,start.second+dy-clip.top,end.first+dx-clip.left,end.second+dy-clip.top,
                        clip.left,clip.top,clip.right-clip.left,clip.bottom-clip.top,ink);
                };
                if(!legacy&&!map->overlay){
                    const auto ink=dark_map_style(v.settings.map_style)?rgb(200,218,205):rgb(32,58,62);
                    const bool vertical=std::abs(end.second-start.second)>std::abs(end.first-start.first);
                    for(int offset=-2;offset<=2;++offset)stroke(vertical?offset:0,vertical?0:offset,ink);
                }
                if(selected)stroke(0,0,accent);
            }
        }
        const auto marker=[&](const AirportAircraft* item){
            const auto& a=item->aircraft;
            if(!a.position)return;
            const auto p=legacy?legacy->project(*a.position):std::optional<std::pair<double,double>>{basemap->viewport.project(*a.position)};
            if(!p||p->first<0||p->first>=map_width||p->second<0||p->second>=map_height)return;
            const int x=px(p->first),y=py(p->second);
            if(plus&&!clip.contains(x,y))return;
            if(!plus&&std::hypot(x-400,y-400)>374)return;
            const bool selected=item==selected_aircraft||
                (!plus&&v.navigation.mode!=Mode::airport&&a.icao24==v.live.selected_icao24);
            if(item==selected_aircraft){c.circle(x,y,18,rgb(248,250,236),true);c.circle(x,y,18,accent);c.circle(x,y,17,accent);}
            category_marker(c,x,y,13,a,selected?accent:white,legacy?legacy->style=="planeslate_dark":dark_map_style(v.settings.map_style));
            if(selected&&plus){
                const auto& id=!a.callsign.empty()?a.callsign:!a.registration.empty()?a.registration:a.icao24;
                const int left=std::clamp(x+21,25,756),top=std::clamp(y-12,74,600);
                const int label_width=std::min(116,c.text_width(id,0)+12);
                c.rect(left,top,label_width,25,background);
                c.text(left+6,top+4,id,0,accent,label_width-12,false);
            }
        };
        for(const auto* item:traffic)if(item!=selected_aircraft)marker(item);
        if(selected_aircraft)marker(selected_aircraft);
    }else c.text(plus?450:c.width/2,c.height/2,de?"Flughafenkarte nicht verfügbar":"Airport map unavailable",1,muted,plus?800:c.width-120);
    c.rect(plus?0:200,plus?0:32,plus?1280:400,44,background);
    auto code=airport->iata;
    if(!airport->icao.empty())code+=(code.empty()?"":" · ")+airport->icao;
    if(code.empty())code=airport->ident.empty()?airport->name:airport->ident;
    if(plus){
        const bool airport_mode=v.navigation.mode==Mode::airport;
        if(airport_mode){c.circle(1112,28,17,accent);c.text(1112,15,"i",1,accent,28);}
        else c.text(27,19,"<",1,white,28,false);
        c.text(airport_mode?24:75,18,code+" · "+(de?"Flughafenkarte":"Airport map"),1,white,820,false);
        render_plus_airport_logo(c,v,1048);
        c.line(24,61,1256,61,grid);
        c.line(898,75,898,620,grid);
        c.rect(918,75,338,184,grid);c.rect(919,76,336,182,background);
        c.text(931,86,de?"AUSGEWÄHLTES FLUGZEUG":"SELECTED AIRCRAFT",4,accent,230,false);
        if(selected_aircraft){
            const auto& a=selected_aircraft->aircraft;
            const auto& details=v.live.airport_aircraft_details;
            const bool ready=details&&details->aircraft.icao24==a.icao24&&details->aircraft.callsign==a.callsign;
            const auto& named=ready?details->aircraft:a;
            const auto* route=ready&&details->route?&*details->route:nullptr;
            const auto id=!a.callsign.empty()?a.callsign:!a.registration.empty()?a.registration:a.icao24;
            const auto motion=selected_aircraft->motion;
            const auto status=airport_motion_label(motion,de);
            c.text(1243-c.text_width(status,4),86,status,4,muted,108,false);
            const unsigned call_scale=std::min(100,15900/std::max(1,c.text_width(id,2)));
            c.text_scaled(931,105,id,2,accent,159,call_scale,false);
            if(ready&&details->image)c.image(1243-int(details->image->width),133-int(details->image->height)/2,*details->image);
            c.text(931,148,airline_label(named),0,white,311,false);
            c.text(931,170,aircraft_label(named),0,muted,311,false);
            c.line(931,193,1242,193,grid);
            const AirportMovement* movement=nullptr;
            if(v.live.airport_movements)for(const auto& event:*v.live.airport_movements){
                const auto age=std::difftime(v.utc,event.utc);
                if(event.icao24==a.icao24&&event.callsign==a.callsign&&age>=0&&age<300){movement=&event;break;}
            }
            for(bool origin:{true,false}){
                std::string airport_code=origin?a.origin:a.destination,airport_name;
                if(route){
                    const auto& iata=origin?route->origin_iata:route->destination_iata;
                    airport_code=iata.empty()?(origin?route->origin:route->destination):iata;
                    airport_name=origin?route->origin_name:route->destination_name;
                }else if(movement&&movement->arrival==origin&&!movement->other_airport.empty()){
                    airport_code=movement->other_airport;airport_name=movement->other_airport_name;
                }
                if(!valid_airport_mode_code(airport_code))airport_code="—";
                const int y=origin?199:225;
                c.text(931,y,origin?(de?"Von":"From"):(de?"Nach":"To"),0,muted,52,false);
                c.text(991,y,airport_code+(airport_name.empty()?"":" · "+airport_name),0,white,248,false);
            }
        }else c.text(931,119,de?"Keine aktuellen Positionen":"No current positions",0,muted,310,false);
        c.text(919,270,de?"Flugzeuge":"Aircraft",1,white,270,false);
        c.text(1231,271,std::to_string(traffic.size()),1,accent,52,true);
        const unsigned last_offset=traffic.empty()?0:unsigned(traffic.size()-1)/airport_traffic_page_size*airport_traffic_page_size;
        const unsigned offset=std::min(v.airport_traffic_offset,last_offset);
        for(unsigned i=offset;i<traffic.size()&&i<offset+airport_traffic_page_size;++i){
            const auto& item=*traffic[i];const auto& a=item.aircraft;const int y=airport_traffic_top+int(i-offset)*airport_traffic_row_height;
            const auto& id=!a.callsign.empty()?a.callsign:!a.registration.empty()?a.registration:a.icao24;
            c.line(918,y,1256,y,grid);
            if(&item==selected_aircraft)c.rect(918,y+1,338,airport_traffic_row_height-1,c.light?rgb(230,237,217):rgb(29,52,44));
            c.text(927,y+5,id,1,&item==selected_aircraft?accent:white,149,false);
            auto motion=item.motion;
            if(item.transition_at&&v.now>=item.transition_at&&v.now-item.transition_at>12000)
                motion=a.on_ground.value_or(false)?AirportMotion::ground:AirportMotion::airborne;
            c.text(1084,y+11,airport_motion_label(motion,de),0,muted,171,false);
            if(v.navigation.mode==Mode::airport&&v.live.airport_movements){
                for(const auto& event:*v.live.airport_movements){
                    const auto age=std::difftime(v.utc,event.utc);
                    if(event.icao24!=a.icao24||event.callsign!=a.callsign||age<0||age>=300)continue;
                    if(!event.other_airport.empty())c.text(927,y+27,
                        std::string(event.arrival?(de?"Von ":"From "):(de?"Nach ":"To "))+event.other_airport+
                        (event.other_airport_name.empty()?"":" · "+event.other_airport_name),4,muted,310,false);
                    break;
                }
            }
        }
        if(last_offset){
            c.line(918,580,1256,580,grid);
            c.text(950,594,"<",1,offset?accent:muted,50);
            c.text(1080,595,std::to_string(offset/airport_traffic_page_size+1)+" / "+std::to_string(last_offset/airport_traffic_page_size+1),0,muted,150);
            c.text(1223,594,">",1,offset<last_offset?accent:muted,50);
        }
        c.line(24,635,1256,635,grid);
        if(!airport_mode){
            c.text(27,656,de?"<  Übersicht":"<  Overview",1,accent,235,false);
            c.text(1140,657,de?"Zurück zum Radar":"Back to Radar",0,white,228);
        }
        if(!v.airport_runway.empty())c.text(450,650,(de?"Piste ":"Runway ")+v.airport_runway,0,accent,340);
        if(legacy||basemap)c.text(airport_mode?24:450,690,legacy?"© OpenStreetMap contributors · ODbL":basemap->attribution,4,muted,350,!airport_mode);
        if(map&&map->overlay)c.text(920,690,map->source,4,muted,330,false);
        return;
    }
    c.text(c.width/2,45,(code.empty()?"—":code)+" · "+(de?"Flughafenkarte":"Airport map"),1,white,400);
    if(!v.airport_runway.empty())c.text(c.width/2,plus?55:88,(v.settings.language=="de"?"Ausgewählt: ":"Selected: ")+v.airport_runway,0,accent,400);
    if(selected_aircraft)render_mini_airport_aircraft(c,v,*selected_aircraft);
    if(basemap&&!legacy){
        const int y=selected_aircraft?708:626;
        c.rect(200,y,400,selected_aircraft?33:38,background);
        c.text(c.width/2,y+3,basemap->attribution,4,muted,390);
        if(map&&map->overlay)c.text(c.width/2,y+(selected_aircraft?17:20),map->source,4,muted,390);
    }
    if(v.navigation.mode==Mode::airport)return;
    const int back_y=plus?630:690;c.rect(plus?470:220,back_y-10,plus?340:360,44,background);
    c.text(c.width/2,back_y,v.settings.language=="de"?"Zurück zum Radar":"Back to Radar",0,accent,360);
}
namespace { void render_tracking(Canvas&,const View&,bool,std::optional<PlusAirlineTarget>* =nullptr); }
namespace {
void render_local_content(Canvas& c,const View& v){
    const bool large=c.size==800;
    const int center=c.size/2;
    const auto& pop=v.live.traffic.population;
    if(v.navigation.page==1){radar_map(c,v);return;}
    if(v.navigation.page==0&&v.live.selected_aircraft&&special_profile(v.live.selected_aircraft->aircraft)){
        special_pages(c,v,v.live.selected_aircraft->aircraft,v.live.image,v.live.selected_aircraft->distance,v.live.selected_route);return;
    }
    if(!(large&&v.navigation.page==2))
        c.text(center,large?66:27,v.navigation.screen(),large?1:0,muted,large?540:230);
    if(v.navigation.page==0){

        auto it=std::find_if(pop.begin(),pop.end(),[&](const auto& a){return a.aircraft.icao24==v.navigation.selected_icao24;});if(it==pop.end())it=pop.begin();
        const auto* selected=v.live.selected_aircraft?&*v.live.selected_aircraft:(it==pop.end()?nullptr:&*it);
        if(!selected){
            if(large&&v.setup_connected&&v.live.traffic.last_success&&v.live.traffic.last_attempt_ok&&freshness(v.live.traffic.last_success,v.now,30000)==Freshness::live)mini_clear_sky(c);
            else{c.text(center,large?290:132,v.setup_connected&&v.live.traffic.last_success&&v.live.traffic.last_attempt_ok&&freshness(v.live.traffic.last_success,v.now,30000)==Freshness::live?"CLEAR SKY":"WAITING FOR DATA",large?3:2,white,large?600:280);
            c.text(center,large?390:194,v.live.traffic_status,large?1:0,muted,large?560:270);}
        }else{
            const auto& a=selected->aircraft;
            const auto source=aircraft_source_label(a,c.german,v.settings.receiver_mode=="hybrid");
            c.text(center,large?98:47,source,4,muted,large?400:220);
            const bool unknown_ogn=a.position_source==AircraftSource::ogn&&a.callsign.empty()&&
                a.registration.empty()&&a.ogn_competition.empty();
            const auto title=unknown_ogn?"Unknown aircraft":aircraft_display_identity(a);
            c.text(center,large?128:67,title,unknown_ogn?(large?2:1):(large?3:2),white,large?600:290);
            airline_line(c,a,large?195:105);
            const bool highlight=special(a,v.settings);
            if(highlight&&!large)special_line(c,a,127,true);else c.text(center,large?231:127,aircraft_label(a),0,muted,large?580:290);
            if(highlight&&large){special_line(c,a,250);c.text(400,413,special_category(*a.catalog)+" · "+a.catalog->special_summary,0,muted,580);}
            artwork(c,v.live.selected_icao24==a.icao24?v.live.image:nullptr,center,large?342:190,large?410:235);
            // Only immutable worker-decoded pixels are used on the display task.
            pair(c,large?255:103,large?548:238,"DISTANCE",distance_value(selected->distance,v.settings),large);
            pair(c,large?545:257,large?548:238,"ALTITUDE",altitude_value(a.altitude_ft,v.settings),large);
            aircraft_route(c,v.live.selected_icao24==a.icao24?v.live.selected_route:std::nullopt,a);
            if(large){pair(c,255,645,"GROUND SPEED",speed_value(a.speed_kt,v.settings),true);pair(c,545,645,"REGISTRATION",a.registration.empty()?"--":a.registration,true);}
            if(age_warning_due(v.live.selected_contact,v.now,v.navigation.sleeping))
                c.text(center,large?714:314,"Last seen "+std::to_string((v.now-*v.live.selected_contact)/1000)+"s",0,muted,large?480:240);
        }
    }else if(large){
        mini_statistics(c,v);
    }else{
        bool today=v.navigation.statistics==StatsPage::today;
        c.text(center,large?125:66,today?"TODAY":"NOW",large?2:1,accent,large?400:180);
        bool available=today?v.live.today_available:v.live.traffic.last_success.has_value();
        c.text(center,large?217:103,available?std::to_string(today?v.live.today.unique_aircraft:v.live.now.aircraft_count):"--",large?3:2,white,large?420:180);
        c.text(center,large?295:147,today?"unique aircraft":"aircraft nearby",large?1:0,muted,large?500:220);
        auto airlines=available?std::to_string(today?v.live.today.unique_airlines:v.live.now.airlines):"--";
        if(large){pair(c,245,396,"AIRLINES",airlines,true);pair(c,555,396,today?"AIRCRAFT TYPES":"NEAREST",available?(today?std::to_string(v.live.today.unique_types):(v.live.now.nearest_km?distance_value(*v.live.now.nearest_km,v.settings):"--")):"--",true);pair(c,400,523,"TOP AIRCRAFT TYPE",available?(today?v.live.today.common_type:v.live.now.common_type):"--",true);}
        else{pair(c,103,185,"AIRLINES",airlines,false);pair(c,257,185,today?"TYPES":"NEAREST",available?(today?std::to_string(v.live.today.unique_types):(v.live.now.nearest_km?distance_value(*v.live.now.nearest_km,v.settings):"--")):"--",false);c.text(center,257,"Top type  "+(available?(today?v.live.today.common_type:v.live.now.common_type):"--"),0,white,250);}
        if(today&&(!available||v.live.today_incomplete))c.text(center,large?644:316,!available?"TODAY unavailable":"Partial day: recording gaps",4,accent,large?540:270);
    }
    if(v.navigation.mode==Mode::local && v.live.traffic.last_success && (!v.setup_connected || age_warning_due(v.live.traffic.last_success,v.now,v.navigation.sleeping))){
        auto age=(v.now>=*v.live.traffic.last_success?v.now-*v.live.traffic.last_success:0)/1000;
        const int y=large?(v.navigation.page==2?712:695):309;
        if(!v.setup_connected) {
            if(large) {
                c.rect(center-245,719,490,19,background);
                c.text(center,720,"Wi-Fi disconnected | Old data: "+std::to_string(age)+"s",0,accent,480);
            } else {
                c.rect(center-133,y-12,266,31,background);
                c.text(center,y-12,"Wi-Fi disconnected",0,accent,260);
                c.text(center,y+4,"Old data: "+std::to_string(age)+"s",0,accent,260);
            }
        } else c.text(center,y,"Last update "+std::to_string(age)+"s ago",0,accent,large?540:240);
    }
    render_page_dots(c,v.settings,v.navigation.mode,v.navigation.page);
}
}
#include "today_over_render.inc.hpp"

void render(Canvas& c,const View& v){
    c.set_theme(v.settings);
    c.german=v.settings.language=="de";
    const bool clock=!v.setup&&!v.flight_entry&&(v.navigation.night_clock()||(!v.navigation.menu_open&&v.navigation.clock_active(v.now)));
    if(!clock){c.clear(background);if(v.clock_animation)v.clock_animation->painted=false;}
    bool large=c.size==800;int center=c.size/2;
    if(v.setup){
        c.text(center,large?90:35,"PlaneSlate",large?3:2,accent,large?520:250);
        c.text(center,large?175:84,v.setup_connected?"Use the same Wi-Fi as PlaneSlate":v.setup_ap?"1. Join PLANESLATE-Setup":"Wi-Fi reconnecting...",large?1:0,white,large?620:260);
        if(v.setup_connected||v.setup_ap)render_qr(c,center,large?230:117,large?8:4,v.setup_target);
        c.text(center,large?535:268,v.setup_target.substr(v.setup_target.find("://")+3),large?1:0,white,large?520:230);
        c.text(center,large?600:296,v.location_setup?"Scan to change location":v.setup_connected?"Scan to open settings":"2. Scan to open setup",large?1:0,muted,large?540:210);return;
    }
    if(v.flight_entry){
        c.text(center,large?70:25,"Track a Flight",large?2:1,accent,large?500:220);
        c.text(center,large?120:58,v.flight_entry->empty()?"Flight number":*v.flight_entry,large?2:1,white,large?500:260);
        int left=large?160:54,top=large?180:90,w=large?80:42,h=large?60:30;
        for(int i=0;i<36;++i){int x=left+(i%6)*w,y=top+(i/6)*h;c.rect(x+1,y+1,w-2,h-2,grid);c.text(x+w/2,y+(large?12:5),std::string(1,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"[i]),large?1:0,white,w-4);}
        left=large?190:72;int y=large?570:280,bw=large?140:72;
        const char* labels[]={"Cancel","Erase","Track"};
        for(int i=0;i<3;++i){c.rect(left+i*bw+1,y,bw-2,large?60:32,grid);c.text(left+i*bw+bw/2,y+(large?14:7),labels[i],large?1:0,i==2?accent:white,bw-4);}
        if(!v.notice.empty())c.text(center,large?655:317,v.notice,0,accent,large?500:190);
        return;
    }
    if(v.navigation.night_clock()){render_clock(c,v.settings,v.clock_time,true,v.navigation.mode,v.clock_animation);return;}
    if(v.navigation.menu_open){
        if(large&&v.mini_mode_picker){
            const bool de=c.german;
            c.text(center,162,de?"Modus auswählen":"Choose mode",2,accent,520);
            const char* choices[]={de?"Lokal":"Local",de?"Flug verfolgen":"Track a Flight",de?"Zurück":"Back"};
            for(unsigned i=0;i<mini_mode_tops.size();++i){
                const int y=mini_mode_tops[i];
                const bool active=i<2&&i==unsigned(v.navigation.mode);
                c.rect(mini_mode_left,y,mini_mode_width,mini_mode_height,active?accent:grid);
                c.rect(mini_mode_left+1,y+1,mini_mode_width-2,mini_mode_height-2,background);
                c.text(center,y+21,choices[i],1,active?accent:white,mini_mode_width-50);
                if(active)c.circle(mini_mode_left+26,y+33,4,accent,true);
            }
            return;
        }
        c.text(center,large?115:28,"Quick Settings",large?2:1,accent,large?520:250);
        const bool tracking=v.navigation.mode==Mode::tracking;
        const char* current=v.navigation.mode==Mode::airport?(c.german?"Flughafenmodus":"Airport Mode"):
            tracking?(c.german?"Flug verfolgen":"Track a Flight"):(c.german?"Lokal":"Local");
        const std::string mode=large?std::string(c.german?"Modus  ":"Mode  ")+current+"  >":
            (tracking?(c.german?"Zum Lokalmodus":"Return to Local"):(c.german?"Flug verfolgen":"Track a Flight"));
        const std::string items[]={mode,"Location","Radar Range  "+std::to_string(static_cast<unsigned>(v.settings.radius))+" km",v.settings.imperial?"Units  Imperial":"Units  Metric",v.settings.speed_knots?"Speed  Knots":"Speed  System units","Brightness  "+std::to_string(v.settings.brightness)+"%","Screen Orientation  "+std::to_string(v.settings.screen_rotation).substr(0,std::to_string(v.settings.screen_rotation).find('.')+2)+"°",v.settings.auto_rotate?"Auto Rotate  On":"Auto Rotate  Off","WiFi / WebUI","Sleep Display","Done"};
        int top=large?160:55,row=large?45:18;
        const std::string prediction=std::string(c.german?"Radar-Vorhersage  ":"Radar prediction  ")+
            (v.settings.radar_prediction?(c.german?"Ein":"On"):(c.german?"Aus":"Off"));
        const std::string auto_firmware=(c.german?"Auto-Update-Prüfung  ":"Auto update checks  ")+
            std::string(v.settings.auto_firmware_checks?(c.german?"Ein":"On"):(c.german?"Aus":"Off"));
        const std::string today_over=std::string(c.german?"Heute über …  ":"Today over …  ")+
            (v.settings.today_over_enabled?(c.german?"Ein":"On"):(c.german?"Aus":"Off"));
        const int rows=large?11:15;
        for(int i=0;i<rows;++i){
            const auto text=!large&&i==10?prediction:!large&&i==11?
                (c.german?"Firmware-Update":"Firmware update"):!large&&i==12?auto_firmware:!large&&i==13?today_over:items[std::min(i,10)];
            c.text(center,top+i*row+(large?5:3),text,large?1:0,white,large?420:250);
            if(i+1<rows)c.line(center-(large?210:120),top+(i+1)*row-2,center+(large?210:120),top+(i+1)*row-2,grid);
        }
        if(!v.notice.empty())c.text(center,large?690:334,v.notice,0,accent,large?500:180);return;
    }
    if(v.navigation.clock_active(v.now)){
        render_clock(c,v.settings,v.clock_time,v.navigation.permanent_clock(),v.navigation.mode,v.clock_animation);
        return;
    }
    if(large&&v.navigation.mode==Mode::airport){
        if(!v.airport_details){
            const bool checked=v.live.mode_airport_code==v.settings.airport_mode_code&&v.live.mode_airport_checked;
            c.text(400,260,v.settings.airport_mode_code,3,accent,500);
            c.text(400,350,checked?(c.german?"Flughafen nicht gefunden":"Airport not found"):
                (c.german?"Flughafen wird gesucht":"Looking up airport"),1,muted,580);
        }else if(v.navigation.page==1)render_airport_map(c,v);
        else if(v.navigation.page==2)render_mini_airport_movements(c,v);
        else if(v.navigation.page==4)render_round_weather(c,v);
        render_page_dots(c,v.settings,v.navigation.mode,v.navigation.page,false,746);
        return;
    }
    if(v.navigation.mode==Mode::tracking){render_tracking(c,v,v.tracking_near);return;}
    if(v.round_details&&v.round_details->active()){
        if(large && v.round_details->aircraft_overview){
            auto navigation=v.navigation;
            navigation.page=0;
            View overview{v.settings,navigation,v.live,v.now,false,v.notice};
            overview.setup_connected=v.setup_connected;
            render_local_content(c,overview);
            c.line(186,86,176,96,accent);
            c.line(176,96,186,106,accent);
        }else render_round_details(c,v,*v.round_details);
        return;
    }
    if(v.navigation.page==4){render_round_weather(c,v);return;}
    if(v.route_details){route_overview(c,v.settings,*v.route_details,v.now,true);return;}
    if(v.airport_details){if(c.size==800&&v.airport_page==airport_pages(*v.airport_details,800,v.settings.language=="de")-1)render_airport_map(c,v);else render_airport(c,v.settings,*v.airport_details,v.airport_page,v.live.airport_logo_id==v.airport_details->id?v.live.airport_logo.get():nullptr);return;}
    if(v.navigation.mode==Mode::local&&v.navigation.page==today_over_page){render_today_over(c,v);return;}
    if(c.size==800&&v.navigation.page==5){render_sky_mini(c,v);render_page_dots(c,v.settings,v.navigation.mode,v.navigation.page,false,770);return;}
    if(large&&v.special_details&&special(*v.special_details,v.settings)){
        const auto& a=*v.special_details;const auto& metadata=*a.catalog;
        gold_star(c,400,69,13);int y=104;
        const int name_font=wrapped(c,metadata.special_name,1,590).size()>3?0:1;
        for(const auto& line:wrapped(c,metadata.special_name,name_font,590)){c.text(400,y,line,name_font,special_gold,590);y+=name_font?34:24;}
        y=218;for(const auto& line:wrapped(c,special_category(metadata),0,590)){c.text(400,y,line,0,accent,590);y+=24;}
        c.text(400,274,a.registration+" · "+aircraft_label(a)+" · "+airline_label(a),0,white,590);
        const auto lines=wrapped(c,metadata.special_description,0,590);const unsigned pages=std::max(1u,unsigned((lines.size()+13)/14)),page=std::min(v.special_detail_page,pages-1);
        y=301;for(unsigned i=page*14;i<lines.size()&&i<(page+1)*14;++i){c.text(105,y,lines[i],0,white,590,false);y+=25;}
        c.text(400,696,std::to_string(page+1)+" / "+std::to_string(pages),0,muted,590);
        c.text(400,727,"Swipe to read · Tap to close",0,muted,590);return;
    }
    render_local_content(c,v);
}
MapViewport plus_viewport(const MapFrame& frame){
    auto view=frame.viewport;
    if(!view.source_width||!view.source_height)return {};
    const double cropped=view.source_width*720.0/1280;
    view.top+=(view.source_height-cropped)/2;view.source_height=cropped;
    view.width=1280;view.height=720;return view;
}
namespace {
const Aircraft* plus_aircraft(const View& v){return v.navigation.mode==Mode::tracking?
    (v.live.tracking.record.last?&*v.live.tracking.record.last:nullptr):
    (v.live.selected_aircraft?&v.live.selected_aircraft->aircraft:nullptr);}
const Aircraft* plus_radar_selected(const View& v){
    const auto* selected=plus_aircraft(v);
    return selected&&radar_visible_for_filter(v,*selected)?selected:nullptr;
}
bool plus_special(const Aircraft* a){return a&&a->catalog&&!a->catalog->special_name.empty();}
const MapFrame* plus_map(const View& v){return v.navigation.mode==Mode::tracking?v.live.tracking.map.get():v.live.radar_map.get();}
const std::vector<PositionedAircraft>& plus_radar_population(const View& v){
    if(v.navigation.mode==Mode::local){
        const bool filtered_exploration=v.settings.altitude_filter.enabled&&v.exploration&&v.exploration->exploring();
        return v.live.radar_population.empty()&&!filtered_exploration?v.live.traffic.population:v.live.radar_population;
    }
    static const std::vector<PositionedAircraft> empty;
    const auto& t=v.live.tracking;
    return v.settings.tracking_show_other_aircraft&&t.map_aircraft&&t.map_aircraft_contact&&
        v.now>=*t.map_aircraft_contact&&v.now-*t.map_aircraft_contact<90000?*t.map_aircraft:empty;
}
MapViewport plus_current_viewport(const View& v,const MapFrame& map){if(v.navigation.mode==Mode::local&&v.exploration&&v.exploration->exploring()){MapFrame target;target.viewport=v.exploration->viewport(800);return plus_viewport(target);}return plus_viewport(map);}
std::pair<int,int> plus_marker(const View& v,const PositionedAircraft& a){
    const auto* map=plus_map(v);
    const auto viewport=map?plus_current_viewport(v,*map):MapViewport{};
    return marker(Radar{640,360,560},v.settings.radius,a,map?&viewport:nullptr,
                  v.navigation.mode==Mode::local?v.radar_motion:nullptr,v.settings.location);
}

}
void update_radar_motion(RadarMotion& motion,const View& v,unsigned width){
    motion.update(width==1280?plus_radar_population(v):round_radar_population(v),v.now,v.settings.radar_prediction);
}
const Aircraft* plus_visible_aircraft(const View& v){return plus_aircraft(v);}
int plus_airline_left(const Aircraft& a){Canvas measure(nullptr,1280,720);const auto id=!a.callsign.empty()?a.callsign:!a.registration.empty()?a.registration:a.icao24;return 24+std::min(320,measure.text_width(id,2))+48;}
namespace {
constexpr unsigned plus_airline_scale=128;
constexpr int plus_identity_top=64,plus_identity_bottom=114;
constexpr int plus_tracking_airline_right=970,plus_tracking_partner_width=620;
int plus_airline_width(const Canvas& c,const std::string& name,int left,int right=1126){return std::min(right-left,c.text_width(name,1)*int(plus_airline_scale)/100);}
std::string plus_airline_partner(const Canvas& c,const Aircraft& a){
    return a.catalog&&!a.catalog->flight_airline_name.empty()?(c.german?"für ":"for ")+a.catalog->flight_airline_name:"";
}
int plus_airline_touch_right(int left,int name_width,int partner_width){
    return std::min(1144,left+std::max({64,name_width+28,partner_width+12}));
}
PlusAirlineTarget plus_airline_target(const Canvas& c,const Aircraft& a,bool tracking=false){
    const int left=plus_airline_left(a);
    const int width=plus_airline_width(c,airline_label(a),left,tracking?plus_tracking_airline_right:1126);
    const auto partner=plus_airline_partner(c,a);
    const int partner_width=c.text_width(partner,0);
    const int visible_partner_width=tracking?std::min(partner_width,plus_tracking_partner_width):partner_width;
    return {a,left-12,plus_identity_top-3,plus_airline_touch_right(left,width,visible_partner_width),partner.empty()?plus_identity_bottom+4:137};
}
void plus_brand_header(Canvas& c,const char* title){render_planeslate_logo(c,122,9,196);c.line(246,14,246,46,muted);c.text(270,18,title,1,white,550,false);}
}
bool plus_airline_hit(const View& v,int x,int y){
    if(v.setup||v.flight_entry||v.navigation.menu_open||v.navigation.page!=0||y<plus_identity_top-3||y>=137)return false;
    const auto* a=plus_visible_aircraft(v);if(!a)return false;
    if(v.navigation.mode==Mode::local&&displayed_alliance(v.live,*a)&&plus_overview_alliance_badge.contains(x,y))return false;
    Canvas measure(nullptr,1280,720);measure.german=v.settings.language=="de";
    return plus_airline_target(measure,*a,v.navigation.mode==Mode::tracking).contains(x,y);
}
#include "plus_dashboard.inc.hpp"
#include "plus_weather.inc.hpp"
void weather_icon(Canvas& c,int x,int y,int radius,std::optional<unsigned> code,bool day){plus_weather_icon(c,x,y,radius,code,day);}
#include "plus_extra_screens.inc.hpp"
#include "plus_route.inc.hpp"
#include "tracking_screens.inc.hpp"
#include "plus_details.inc.hpp"
#include "alliance_render.inc.hpp"
int plus_radar_control_hit(const View& v,const PlusControls& controls,int x,int y){
    if(v.navigation.mode==Mode::local){
        for(unsigned i=0;i<radar_filters.size();++i)if(plus_filter_option(i).contains(x,y))return 20+int(i);
        if(plus_radar_range_button.contains(x,y))return 1;
        if(controls.range_menu)
            for(unsigned i=0;i<plus_radar_ranges.size();++i)
                if(plus_radar_range_option(i).contains(x,y))return 10+int(i);
    }
    if(plus_radar_selected(v)&&plus_selected_box(v).contains(x,y))return 4;
    return 0;
}
const Airport* plus_airport_hit(const View& v,int x,int y){
    if(!v.settings.show_airports||!v.live.airports||!plus_map(v))return nullptr;const auto viewport=plus_current_viewport(v,*plus_map(v));const Airport* found=nullptr;double best=32;
    for(const auto& a:*v.live.airports)if(airport_enabled(v.settings,a.type)){const auto p=viewport.project(a.position);const auto d=std::hypot(p.first-x,p.second-y);if(p.first>22&&p.first<1258&&p.second>78&&p.second<666&&d<best){found=&a;best=d;}}
    return found;
}
std::string plus_radar_hit(const View& v,int x,int y){
    if(x<0||x>=1280||y<56||y>=686)return {};
    if(v.navigation.mode==Mode::tracking&&!plus_map(v))return {};
    for(const auto& label:plus_labels(v))if(label.box.contains(x,y))return label.id;
    double best=36;std::string id;
    const auto& pop=plus_radar_population(v);
    if(v.navigation.mode==Mode::tracking)if(const auto* selected=plus_aircraft(v);selected&&selected->position){
        const auto xy=plus_marker(v,{*selected,0,0});
        if(xy.second>=56&&xy.second<686&&std::hypot(x-xy.first,y-xy.second)<best)return selected->icao24;
    }
    for(const auto& a:pop){if(!radar_visible_for_filter(v,a.aircraft))continue;auto xy=plus_marker(v,a);if(xy.second<56||xy.second>=686)continue;
        const auto d=std::hypot(x-xy.first,y-xy.second);if(d<best){best=d;id=a.aircraft.icao24;}}
    return id;
}
void invalidate_plus_map_cache(){plus_map_backdrop.valid=false;}
void render_plus(Canvas& c,const View& v,const PlusControls& controls,std::uint16_t* auxiliary,bool map_cache,
                 std::optional<PlusAirlineTarget>* airline_target){
    if(airline_target)airline_target->reset();
    c.set_theme(v.settings);
    c.german=v.settings.language=="de";
    if(!v.setup&&!v.flight_entry&&(v.navigation.night_clock()||(!v.navigation.menu_open&&v.navigation.clock_active(v.now)))){plus_map_backdrop.valid=false;
        if(v.navigation.night_clock()&&c.light){auto night=v.settings;night.display_theme="dark";render_clock(c,night,v.clock_time,true,v.navigation.mode,v.clock_animation);}
        else render_clock(c,v.settings,v.clock_time,true,v.navigation.mode,v.clock_animation);
        c.rect(0,684,1280,36,rgb(0,24,26));
        c.rect(1175,0,58,56,rgb(0,24,26));
        if(v.navigation.mode==Mode::airport&&!v.navigation.night_clock())render_plus_airport_navigation(c,v);
        else if(controls.clock_visible){render_page_dots(c,v.settings,v.navigation.mode,3,true,703);for(int y:{19,30,41})c.circle(1204,y,3,white,true);}
        if(!v.navigation.night_clock())render_plus_screen_menu(c,v,controls);
        return;}
    c.clear(background);
    if(v.navigation.menu_open&&!v.setup&&!v.flight_entry&&c.width==1280){render_plus_settings(c,v);return;}
    if(v.navigation.mode==Mode::airport&&!v.setup&&!v.flight_entry){
        plus_map_backdrop.valid=false;
        if(v.airport_mode_overview&&v.airport_details){render_plus_airport_overview(c,v);return;}
        if(!v.airport_details){
            c.text(24,18,c.german?"Flughafenmodus":"Airport Mode",1,white,450,false);
            c.text(640,235,v.settings.airport_mode_code,3,accent,900);
            const bool checked=v.live.mode_airport_code==v.settings.airport_mode_code&&v.live.mode_airport_checked;
            c.text(640,310,checked?(c.german?"Flughafen im lokalen Katalog nicht gefunden":"Airport not found in the local catalog"):
                (c.german?"Flughafen wird im lokalen Katalog gesucht":"Looking up airport in the local catalog"),1,muted,1150);
        }else if(v.navigation.page==1)render_airport_map(c,v);
        else if(v.navigation.page==2)render_plus_airport_movements(c,v);
        else if(v.navigation.page==4){plus_brand_header(c,c.german?"FLUGHAFENWETTER":"AIRPORT WEATHER");plus_weather(c,v,controls);}
        render_plus_airport_navigation(c,v);
        render_plus_screen_menu(c,v,controls);
        return;
    }
    if(v.detail&&v.detail->active()&&!v.setup&&!v.flight_entry){plus_map_backdrop.valid=false;render_plus_detail(c,v);return;}
    if(v.airport_details&&!v.setup&&!v.flight_entry&&!v.navigation.menu_open){
        plus_map_backdrop.valid=false;
        if(v.airport_page==0){render_plus_airport_overview(c,v);return;}
        if(v.airport_page==airport_pages(*v.airport_details,800,v.settings.language=="de")-1){render_airport_map(c,v);return;}
    }
    if(v.route_details&&!v.setup&&!v.flight_entry&&!v.navigation.menu_open&&!v.navigation.clock_active(v.now)&&!v.airport_details){plus_map_backdrop.valid=false;render_plus_route(c,v);return;}
    if(v.setup||v.flight_entry||v.navigation.menu_open||v.navigation.clock_active(v.now)||v.airport_details||v.route_details){
        plus_map_backdrop.valid=false;
        if(!auxiliary)return;
        Canvas square(auxiliary,800);render(square,v);
        for(unsigned y=0;y<720;++y)for(unsigned x=0;x<720;++x)c.pixels[y*c.width+x+280]=auxiliary[(y*800/720)*800+x*800/720];
        return;
    }
    if(v.navigation.mode==Mode::tracking){
        plus_map_backdrop.valid=false;
        render_tracking(c,v,v.tracking_near,airline_target);
        render_plus_screen_menu(c,v,controls);
        return;
    }
    if(controls.browser.screen!=StatisticsScreen::none&&controls.browser.screen!=StatisticsScreen::overview&&controls.browser.screen!=StatisticsScreen::timeline){render_statistics_browser(c,v,controls.browser);return;}
    if(controls.browser.screen==StatisticsScreen::timeline){render_timeline(c,v,controls);return;}
    controls.statistics_trend.observe(v.live,v.settings,v.now);
    const Aircraft* a=plus_aircraft(v);
    const bool special_page=v.navigation.page==2&&v.navigation.statistics==StatsPage::today&&plus_special(a);
    const bool radar_page=v.navigation.page==1;
    if(v.navigation.page==today_over_page){
        plus_map_backdrop.valid=false;
        render_today_over(c,v);
        for(int y:{19,30,41})c.circle(1204,y,3,white,true);
        render_plus_screen_menu(c,v,controls);
        return;
    }
    if(v.navigation.page==4){plus_weather(c,v,controls);}
    else if(v.navigation.page==5){render_sky_plus(c,v);}
    else if(v.navigation.page==6){render_statistics_browser(c,v,controls.browser);return;}
    else if(radar_page){
        plus_radar_dashboard(c,v,controls,map_cache?auxiliary:nullptr);
    }else if(a&&(v.navigation.page==0||special_page)){
        const auto image=v.live.selected_icao24==a->icao24?v.live.image:nullptr;
        if(special_page){
            plus_special_information(c,v,*a,image);
        }else{
            plus_overview(c,v,*a,image);
            if(airline_target)*airline_target=plus_airline_target(c,*a);
        }
    }else if(v.navigation.page==2){
        plus_statistics(c,v,controls);
    }else{
        const bool aircraft_present=!v.live.traffic.population.empty()||!v.live.radar_population.empty();
        const bool clear=!aircraft_present&&v.setup_connected&&v.live.traffic.last_attempt_ok&&v.live.traffic.last_success&&freshness(v.live.traffic.last_success,v.now,30000)==Freshness::live;
        c.text(640,235,aircraft_present?"Select aircraft on radar":clear?"Clear skies":"Waiting for data",3,white,1100);
        c.text(640,340,v.live.traffic_status,1,muted,1100);
    }
    if(v.navigation.page!=0||!a){
        if(radar_page){
            c.rect(0,0,1280,56,background);
            const auto range=plus_radar_range_button;
            if(statistics_live_current(v.live,v.now)){
                plane_marker(c,739,28,14,90,muted,false);
                c.text(762,19,std::to_string(v.live.now.aircraft_count)+(c.german?" Flugzeuge in der Nähe":" aircraft nearby"),0,white,range.x-762-12,false);
            }
            plus_card(c,range);
            c.text(range.x+range.w/2-9,19,plus_radar_range_text(static_cast<unsigned>(v.settings.radius),v.settings),0,white,range.w-32);
            const int arrow=range.x+range.w-20;
            c.line(arrow-4,26,arrow,30,muted);
            c.line(arrow,30,arrow+4,26,muted);
        }
        plus_brand_header(c,v.navigation.page==4?"WEATHER":radar_page?"RADAR / LOCAL":v.navigation.page==2?"STATISTICS":v.navigation.page==5?"Sky View":"AIRCRAFT");
    }
    for(int y:{19,30,41})c.circle(1204,y,3,white,true);
    if(v.navigation.page==0||special_page){const auto contact=v.live.selected_contact;
        if(contact&&age_warning_due(contact,v.now))c.text(640,674,"Last seen "+std::to_string((v.now-*contact)/1000)+"s",0,accent,1050);
    }
    const auto pages=selected_screen_pages(v.settings,v.navigation.mode,1280);
    for(unsigned i=0;i<pages.size();++i)c.circle(640+(int(i)*20-int(pages.size()-1)*10),703,4,pages[i]==v.navigation.page?accent:muted,true);
    render_plus_screen_menu(c,v,controls);
}
namespace {
struct FirmwarePopupLayout {
    int width,height;
    int x(int n)const{return width/2+(n-180)*height/360;}
    int y(int n)const{return n*height/360;}
};
}
FirmwarePopupAction firmware_popup_hit(unsigned width,unsigned height,const TouchAction& action){
    using Action=FirmwarePopupAction;
    if(action.gesture!=Gesture::tap)return Action::none;
    const FirmwarePopupLayout l{int(width),int(height)};
    if(action.y>=l.y(229)&&action.y<l.y(270)){
        if(action.x>=l.x(53)&&action.x<l.x(97))return Action::previous;
        if(action.x>=l.x(263)&&action.x<l.x(307))return Action::next;
    }
    if(action.y>=l.y(275)&&action.y<l.y(306)){
        if(action.x>=l.x(66)&&action.x<l.x(196))return Action::install;
        if(action.x>=l.x(202)&&action.x<l.x(294))return Action::later;
    }
    return Action::none;
}
unsigned render_firmware_popup(Canvas& c,const std::string& version,const std::string& notes,unsigned page,bool busy){
    const FirmwarePopupLayout l{int(c.width),int(c.height)};
    const bool large=c.height>=700;
    const int center=c.width/2,body_width=l.x(311)-l.x(49);
    const auto lines=wrapped(c,notes,large?1:0,body_width);
    constexpr unsigned rows=6;
    const unsigned pages=(lines.size()+rows-1)/rows;
    page=std::min(page,pages-1);
    auto button=[&](int left,int right,int top,int bottom,const std::string& label,bool primary){
        const int width=l.x(right)-l.x(left);
        c.rect(l.x(left),l.y(top),width,l.y(bottom)-l.y(top),primary?accent:grid);
        c.text((l.x(left)+l.x(right))/2,l.y(top)+(l.y(bottom)-l.y(top)-(large?26:17))/2,
            label,large?1:0,primary?background:white,width-8);
    };
    c.clear(background);
    c.text(center,l.y(48),c.german?"Firmware-Update":"Firmware update",large?2:1,white,l.x(301)-l.x(59));
    c.text(center,l.y(77),"Version "+version,large?1:0,accent,body_width);
    c.line(l.x(48),l.y(101),l.x(312),l.y(101),grid);
    for(unsigned i=0;i<rows&&page*rows+i<lines.size();++i)
        c.text(l.x(49),l.y(114+19*i),lines[page*rows+i],large?1:0,white,body_width,false);
    if(pages>1){
        if(page>0)button(53,97,231,264,"<",false);
        if(page+1<pages)button(263,307,231,264,">",false);
        c.text(center,l.y(241),std::to_string(page+1)+" / "+std::to_string(pages),large?1:0,muted,body_width);
    }
    button(66,196,275,306,c.german?"Jetzt installieren":"Install now",true);
    button(202,294,275,306,c.german?"Später":"Later",false);
    if(busy)c.text(center,l.y(313),c.german?"Bitte erneut versuchen":"Please try again",large?1:0,muted,l.x(272)-l.x(88));
    return pages;
}
} // namespace planeslate::ui
