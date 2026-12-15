#include "planeslate/ui.hpp"
#include <algorithm>
#include <cmath>
namespace planeslate::ui {
void draw_filled_history_segment(Canvas& c,int x0,int y0,int x1,int y1,int baseline,std::uint16_t ink){
    for(int x=x0+1;x<x1;++x){
        const int y=y0+(y1-y0)*(x-x0)/(x1-x0);
        c.line(x,y,x,baseline,ink,18);
    }
    c.line(x0,y0,x1,y1,ink);c.line(x0,y0+1,x1,y1+1,ink);
}
void Canvas::pixel_alpha(int x,int y,std::uint16_t ink,unsigned alpha,bool dither){pixel_alpha_raw(x,y,color(ink),alpha,dither);}
void Canvas::pixel_alpha_raw(int x,int y,std::uint16_t color,unsigned alpha,bool dither){
    if(!alpha||x<0||y<0||x>=int(width)||y>=int(height))return;
    const int dx=2*x+1-int(size),dy=2*y+1-int(size);
    if(round&&dx*dx+dy*dy>int(size*size))return;
    auto& old=pixels[y*width+x];
    if(alpha>=255){old=color;return;}
    // Ordered rounding spreads RGB565 quantization across pixels, avoiding
    // wide horizontal color steps in low-contrast map gradients.
    constexpr unsigned bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
    const unsigned rounding=dither?8+16*bayer[y%4][x%4]:127;
    const unsigned r=(((color>>11)&31)*alpha+((old>>11)&31)*(255-alpha)+rounding)/255;
    const unsigned g=(((color>>5)&63)*alpha+((old>>5)&63)*(255-alpha)+rounding)/255;
    const unsigned b=((color&31)*alpha+(old&31)*(255-alpha)+rounding)/255;
    old=(r<<11)|(g<<5)|b;
}
void Canvas::clipped_line(double x,double y,double xx,double yy,int left,int top,int width,int height,std::uint16_t color,double alpha0,double alpha1){
    if(width<=0||height<=0||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(xx)||!std::isfinite(yy))return;
    const double dx=xx-x,dy=yy-y;double t0=0,t1=1;
    auto clip=[&](double p,double q){if(p==0)return q>=0;const auto r=q/p;if(p<0){if(r>t1)return false;t0=std::max(t0,r);}else{if(r<t0)return false;t1=std::min(t1,r);}return true;};
    if(!clip(-dx,x)||!clip(dx,width-1-x)||!clip(-dy,y)||!clip(dy,height-1-y))return;
    int ax=left+std::lround(x+t0*dx),ay=top+std::lround(y+t0*dy);
    const int bx=left+std::lround(x+t1*dx),by=top+std::lround(y+t1*dy);
    const int steps=std::max(std::abs(bx-ax),std::abs(by-ay));
    const int ddx=std::abs(bx-ax),sx=ax<bx?1:-1,ddy=-std::abs(by-ay),sy=ay<by?1:-1;int error=ddx+ddy,index=0;
    for(;;){
        const double fraction=t0+(t1-t0)*(steps?double(index)/steps:0);
        const auto alpha=static_cast<unsigned>(std::lround(std::clamp(alpha0+(alpha1-alpha0)*fraction,0.0,255.0)));
        pixel_alpha(ax,ay,color,alpha);
        if(ax==bx&&ay==by)break;
        const int twice=2*error;if(twice>=ddy){error+=ddy;ax+=sx;}if(twice<=ddx){error+=ddx;ay+=sy;}++index;
    }
}
std::uint16_t trail_color(const TrailPoint& point,bool altitude_colors){
    if(!altitude_colors)return accent;
    if((point.flags&trail_on_ground)||!(point.flags&trail_height_known))return rgb(140,150,155);
    struct Stop {int feet,r,g,b;};
    constexpr Stop colors[]={{2000,255,153,0},{8000,192,255,0},{11000,0,255,0},{20000,0,220,200},{30000,0,100,255},{40000,255,0,255},{51000,255,0,0}};
    if(point.barometric_ft<=colors[0].feet)return rgb(colors[0].r,colors[0].g,colors[0].b);
    for(unsigned i=1;i<7;++i)if(point.barometric_ft<=colors[i].feet){
        const auto& a=colors[i-1];const auto& b=colors[i];const double f=double(point.barometric_ft-a.feet)/(b.feet-a.feet);
        return rgb(std::lround(a.r+(b.r-a.r)*f),std::lround(a.g+(b.g-a.g)*f),std::lround(a.b+(b.b-a.b)*f));
    }
    return rgb(255,0,0);
}
void draw_predicted_radar_trail(Canvas& canvas,const MapViewport& view,const PredictedRadarTrail& trail,bool colors){
    if(!view.width||!view.height)return;
    const auto [x,y]=view.project(trail.from);
    const auto [end_x,end_y]=view.project(trail.to);
    const double dx=end_x-x,dy=end_y-y,length=std::hypot(dx,dy);
    if(!std::isfinite(length)||length<2||length>2.*std::max(view.width,view.height))return;
    const double dash=canvas.size==360?6:9,gap=canvas.size==360?4:6;
    for(double start=0;start<length;start+=dash+gap){
        const double a=start/length,b=std::min(start+dash,length)/length;
        TrailPoint point;
        if(trail.altitude_ft){
            point.flags=trail_height_known;
            point.barometric_ft=std::lround(std::clamp(*trail.altitude_ft+trail.altitude_change_ft*(a+b)/2.,-2000.,100000.));
        }
        const auto ink=trail_color(point,colors);
        canvas.clipped_line(x+dx*a,y+dy*a,x+dx*b,y+dy*b,0,0,view.width,view.height,ink,210,210);
        if(canvas.size>=800){
            const bool horizontal=std::abs(dx)>=std::abs(dy);
            const int ox=horizontal?0:1,oy=horizontal?1:0;
            canvas.clipped_line(x+dx*a+ox,y+dy*a+oy,x+dx*b+ox,y+dy*b+oy,0,0,view.width,view.height,ink,210,210);
        }
    }
}
namespace {
template<class Track> void draw_trail(Canvas& canvas,const Track& trail,const MapViewport& view,Millis now,bool colors,bool show_ground,Millis lifetime,bool fade,std::optional<std::uint16_t> fixed={},unsigned thickness=2){
    if(!trail.key||!view.width||!view.height)return;
        for(unsigned i=1;i<trail.count;++i){
            const auto& a=trail.point(i-1);const auto& b=trail.point(i);
            if(b.starts_segment()||b.at<=a.at||b.at>now||now-a.at>=lifetime||
               (!show_ground&&((a.flags|b.flags)&trail_on_ground)))continue;
            const auto start=view.project(a.position()),end=view.project(b.position());
            if(std::abs(double(a.longitude_e7)-b.longitude_e7)>180e7&&std::abs(start.first-end.first)>view.width)continue;
            const double alpha0=fade?255*(1-double(now-a.at)/lifetime):255,alpha1=fade?255*(1-double(now-b.at)/lifetime):255;
            const auto color=fixed.value_or(trail_color(b,colors));
            canvas.clipped_line(start.first,start.second,end.first,end.second,0,0,view.width,view.height,color,alpha0,alpha1);
            if(canvas.size>=800&&thickness>1){
                const bool horizontal=std::abs(end.first-start.first)>=std::abs(end.second-start.second);
                const double ox=horizontal?0:1,oy=horizontal?1:0;
                canvas.clipped_line(start.first+ox,start.second+oy,end.first+ox,end.second+oy,0,0,view.width,view.height,color,alpha0,alpha1);
            }
        }
}
}
void draw_aircraft_trails(Canvas& canvas,const TrailStorage* storage,const MapViewport& view,Millis now,bool colors,bool show_ground,const std::string& only){
    if(!storage)return;
    const auto identity=aircraft_trail_key(only);
    if(!only.empty()&&!identity)return;
    for(const auto& trail:storage->aircraft)if(!identity||trail.key==identity)
        draw_trail(canvas,trail,view,now,colors,show_ground,trail_lifetime,false);
}
void draw_tracking_trail(Canvas& canvas,const TrackingTrail* trail,const MapViewport& view,Millis now,bool colors){
    if(trail)draw_trail(canvas,*trail,view,now,colors,true,tracking_trail_lifetime,true);
}
void draw_plus_aircraft_trails(Canvas& canvas,const TrailStorage* storage,const MapViewport& view,Millis now,bool colors,bool show_ground,const std::string& selected,const std::vector<PositionedAircraft>* visible,
                              RadarQuickFilter filter,const InterestConfig* interests){
    if(!storage)return;const auto identity=aircraft_trail_key(selected);
    for(const auto& trail:storage->aircraft){
        if(visible&&std::none_of(visible->begin(),visible->end(),[&](const auto& item){
            return trail.key==aircraft_trail_key(item.aircraft.icao24)&&(!interests||radar_filter_matches(filter,item.aircraft,*interests));
        }))continue;
        const bool chosen=identity&&trail.key==identity;
        draw_trail(canvas,trail,view,now,colors,show_ground,trail_lifetime,true,colors?std::nullopt:std::optional<std::uint16_t>{chosen?accent:rgb(125,180,209)},chosen?2:1);
    }
}
}
