#include "planeslate/sd_transfer.hpp"
#include "planeslate/offline_map.hpp"
#include "planeslate/json_helpers.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
namespace planeslate {
namespace {
constexpr double pi=3.14159265358979323846,limit=85.05112878;
std::pair<double,double> global(Position p,unsigned z){
    double world=256.0*std::pow(2.,z),lat=std::clamp(p.latitude,-limit,limit)*pi/180;
    return {(p.longitude+180)/360*world,(1-std::asinh(std::tan(lat))/pi)/2*world};
}
bool version_ok(const std::string& v){return !v.empty()&&v.size()<=48&&v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==std::string::npos;}
}
std::pair<double,double> MapViewport::project(Position p) const {
    auto xy=global(p,zoom),origin=global(center,zoom);double world=256.0*std::pow(2.,zoom);
    double dx=xy.first-origin.first;dx-=std::round(dx/world)*world;
    return {width/2.+dx*width/source_width,(xy.second-top)*height/source_height};
}
std::pair<double,double> MapViewport::project_mercator(double x,double y) const {
    constexpr double half_world=pi*6378137;
    const double world=256.0*std::pow(2.,zoom);
    double dx=(x+half_world)/(2*half_world)*world-(left+source_width/2);
    dx-=std::round(dx/world)*world;
    return {width/2.+dx*width/source_width,((half_world-y)/(2*half_world)*world-top)*height/source_height};
}
MapViewport map_viewport(Position p,unsigned w,unsigned h,unsigned km,unsigned minz,unsigned maxz){
    if(!valid_position(p))p={0,0};w=std::clamp(w,1u,800u);h=std::clamp(h,1u,800u);
    MapViewport v;v.center={std::clamp(p.latitude,-limit,limit),p.longitude};v.width=w;v.height=h;
    double meters0=std::cos(v.center.latitude*pi/180)*2*pi*6378137/256;
    double mpp=std::clamp(km,2u,500u)*1000./std::max(1u,h);
    maxz=std::min(maxz,16u);minz=std::min(minz,maxz);
    v.zoom=std::clamp(static_cast<int>(std::floor(std::log2(meters0/mpp))),static_cast<int>(minz),static_cast<int>(maxz));
    double scale=meters0/std::pow(2.,v.zoom);v.source_height=std::clamp(km,2u,500u)*1000/scale;
    v.source_width=v.source_height*w/std::max(1u,h);auto xy=global(v.center,v.zoom);
    v.left=xy.first-v.source_width/2;v.top=xy.second-v.source_height/2;return v;
}
std::shared_ptr<const MapFrame> OfflineMap::render(Position p,Layout layout,unsigned km,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous){
    // Local maps cover twice the configured radius; tracking has separate spans.
    const bool local_span=km%2==0&&radius_from_km(km/2).has_value();
    if(!valid_position(p)||(!local_span&&km!=25&&km!=100&&km!=500)||!current())return {};
    const unsigned w=layout==Layout::compact?360:800,h=w;
    return render_view(map_viewport(p,w,h,km),km,at,current,std::move(previous));
}
std::shared_ptr<const MapFrame> OfflineMap::render_airport(Position p,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous,bool landscape){
    if(!valid_position(p)||!current())return {};
    const unsigned height=landscape?515:800,span_km=landscape?6:10;
    return render_view(map_viewport(p,800,height,span_km),span_km,at,current,std::move(previous),false,!landscape);
}
std::optional<MapViewport> route_viewport(const Route& route,unsigned w,unsigned h,bool round_detail,std::optional<Position> observed){
    if(!w||!h||w>800||h>800)return {};
    double minx=0,maxx=0,miny=256,maxy=0;
    const auto fit=[&](const auto& points){
        double previous=global(points.front(),0).first,x=previous;
        minx=maxx=x;
        for(auto p:points){auto xy=global(p,0);double dx=xy.first-previous;dx-=std::round(dx/256)*256;x+=dx;previous=xy.first;
            minx=std::min(minx,x);maxx=std::max(maxx,x);miny=std::min(miny,xy.second);maxy=std::max(maxy,xy.second);}
    };
    const bool mini_with_position=round_detail&&w==800&&observed&&valid_position(*observed);
    if(mini_with_position){
        const auto path=observed_route_path(route,observed);if(!path)return {};
        fit(path->points);
    }else{
        const auto path=great_circle_route(route);if(!path)return {};
        fit(path->points);
    }
    if(!mini_with_position&&observed&&valid_position(*observed)){
        auto xy=global(*observed,0);xy.first+=std::round(((minx+maxx)/2-xy.first)/256)*256;
        minx=std::min(minx,xy.first);maxx=std::max(maxx,xy.first);miny=std::min(miny,xy.second);maxy=std::max(maxy,xy.second);
    }
    // Reserve room for the round display edge, airport labels and attribution.
    // Fit the entire great-circle arc inside this safe area, not just endpoints.
    const double left_margin=round_detail?.18:.16,right_margin=left_margin;
    // Mini's route detail is a full-screen map; Micro retains its compact band.
    const bool compact_detail=round_detail&&w==360;
    const double top_margin=compact_detail?.42:round_detail?.31:.23;
    const double bottom_margin=compact_detail?.35:round_detail?.28:.30;
    const double sw=std::max({(maxx-minx)/(1-left_margin-right_margin),
        (maxy-miny)*w/h/(1-top_margin-bottom_margin),.02});
    const auto zoom=static_cast<unsigned>(std::clamp(int(std::floor(std::log2(w/sw))),0,16));
    const double factor=std::pow(2.,zoom),cx=(minx+maxx)/2,cy=(miny+maxy)/2+(bottom_margin-top_margin)*.5*sw*h/w;
    MapViewport v;v.width=w;v.height=h;v.zoom=zoom;v.source_width=sw*factor;v.source_height=v.source_width*h/w;
    v.center={std::atan(std::sinh(pi*(1-2*cy/256)))*180/pi,std::remainder(cx/256*360-180,360)};
    v.left=cx*factor-v.source_width/2;v.top=cy*factor-v.source_height/2;return v;
}
std::optional<MapViewport> plus_route_viewport(const Route& route,std::optional<Position> observed){
    if(!valid_position(route.origin_position)||!valid_position(route.destination_position))return {};
    // Reuse Mini's sampled great circle, including its polar/antimeridian geometry.
    const auto path=great_circle_route(route);
    std::vector<Position> points;
    if(path)points.assign(path->points.begin(),path->points.end());
    else points={route.origin_position,route.destination_position};
    double previous=global(points.front(),0).first,x=previous,minx=x,maxx=x,miny=256,maxy=0;
    for(const auto p:points){const auto xy=global(p,0);double dx=xy.first-previous;dx-=std::round(dx/256)*256;x+=dx;previous=xy.first;
        minx=std::min(minx,x);maxx=std::max(maxx,x);miny=std::min(miny,xy.second);maxy=std::max(maxy,xy.second);}
    if(observed&&valid_position(*observed)){auto xy=global(*observed,0);xy.first+=std::round(((minx+maxx)/2-xy.first)/256)*256;
        minx=std::min(minx,xy.first);maxx=std::max(maxx,xy.first);miny=std::min(miny,xy.second);maxy=std::max(maxy,xy.second);}
    constexpr unsigned w=1008,h=285;
    // Space for endpoint labels, the real aircraft marker and readable credits.
    const double sw=std::max({(maxx-minx)/.74,(maxy-miny)*w/h/.52,.02});
    const auto zoom=unsigned(std::clamp(int(std::floor(std::log2(w/sw))),0,16));
    const double factor=std::pow(2.,zoom),cx=(minx+maxx)/2,cy=(miny+maxy)/2+.04*sw*h/w;
    MapViewport v;v.width=w;v.height=h;v.zoom=zoom;v.source_width=sw*factor;v.source_height=v.source_width*h/w;
    v.center={std::atan(std::sinh(pi*(1-2*cy/256)))*180/pi,std::remainder(cx/256*360-180,360)};
    v.left=cx*factor-v.source_width/2;v.top=cy*factor-v.source_height/2;return v;
}
std::shared_ptr<const MapFrame> OfflineMap::render_plus_route(const Route& route,std::optional<Position> observed,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous){
    const auto v=plus_route_viewport(route,observed);
    return v&&current()?render_view(*v,0,at,current,std::move(previous),true):nullptr;
}
std::optional<MapViewport> proximity_viewport(Position home,Position aircraft){
    if(!valid_position(home)||!valid_position(aircraft))return {};
    std::optional<MapViewport> view;
    if(distance_km(home,aircraft)<.001)view=map_viewport(home,800,528,2);
    else {Route extent;extent.origin_position=home;extent.destination_position=aircraft;view=plus_route_viewport(extent,aircraft);}
    if(!view)return {};
    const double cx=view->left+view->source_width/2,cy=view->top+view->source_height/2;
    const double scale=std::max(view->source_width/780,view->source_height/564);
    view->width=780;view->height=564;view->source_width=780*scale;view->source_height=564*scale;
    view->left=cx-view->source_width/2;view->top=cy-view->source_height/2;return view;
}
std::optional<MapViewport> round_proximity_viewport(Position home,Position aircraft,unsigned size){
    if((size!=360&&size!=800)||!valid_position(home)||!valid_position(aircraft))return {};
    if(distance_km(home,aircraft)<.001)return map_viewport(home,size,size,2);
    Route extent;extent.origin_position=home;extent.destination_position=aircraft;return route_viewport(extent,size,size);
}
bool mini_proximity_fits(const MapViewport& view,Position home,Position aircraft){
    if(view.width!=800||view.height!=800||view.source_width<=0||view.source_height<=0||
       !valid_position(home)||!valid_position(aircraft))return false;
    const auto inside=[&](Position position){
        const auto [x,y]=view.project(position);
        return std::hypot(x-400,y-400)<=320;
    };
    return inside(home)&&inside(aircraft);
}
std::shared_ptr<const MapFrame> OfflineMap::render_proximity(Position home,Position aircraft,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous,unsigned round_size){
    auto view=round_size?round_proximity_viewport(home,aircraft,round_size):proximity_viewport(home,aircraft);if(!view||!current())return {};
    if(previous&&previous->viewport.width==view->width&&previous->viewport.height==view->height){
        const auto h=previous->viewport.project(home),a=previous->viewport.project(aircraft);
        const auto inside=[&](const auto& p){const int margin=round_size?int(round_size*.16):32;return p.first>=margin&&p.first<=view->width-margin&&p.second>=margin&&p.second<=view->height-margin;};
        if(round_size==800?mini_proximity_fits(previous->viewport,home,aircraft):inside(h)&&inside(a)){view=previous->viewport;
            if(previous->image&&previous->loaded&&previous->loaded==previous->expected&&previous->fallback==(fallback_&&fallback_())&&(!attribution_||previous->attribution==attribution_()))return previous;
        }
    }
    const bool compact=round_size==360;
    return render_view(*view,0,at,current,std::move(previous),false,false,round_size!=0,compact);
}
bool mini_route_position_outside(const MapViewport& view,Position observed){
    if(!valid_position(observed))return false;
    const auto [x,y]=view.project(observed);
    return x<view.width*.09||x>view.width*.91||y<view.height*.20||y>view.height*.77;
}
std::shared_ptr<const MapFrame> OfflineMap::render_round_route(const Route& route,Layout layout,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous,std::optional<Position> observed){
    const unsigned size=layout==Layout::compact?360:800;
    const bool mini=size==800;
    const auto v=mini&&previous&&(!observed||!mini_route_position_outside(previous->viewport,*observed))?
        std::optional<MapViewport>{previous->viewport}:route_viewport(route,size,size,true,mini?observed:std::nullopt);
    return v&&current()?render_view(*v,0,at,current,std::move(previous),true,false,true,!mini):nullptr;
}
std::shared_ptr<const MapFrame> OfflineMap::render_route(const Route& route,Layout layout,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous,std::optional<Position> observed){
    auto v=route_viewport(route,layout==Layout::compact?360:800,layout==Layout::compact?164:365,false,observed);
    return v&&current()?render_view(*v,0,at,current,std::move(previous),true):nullptr;
}
std::shared_ptr<const MapFrame> OfflineMap::render_view(MapViewport desired,unsigned km,Millis at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous,bool route_contrast,bool sharp_osm,bool center_first,bool prefer_pack){
    const auto w=desired.width,h=desired.height;
    auto image=allocate_image(w,h,w>800);if(!image)return {};
    std::fill(image->pixels.get(),image->pixels.get()+w*h,prefer_pack?0u:0x10272bffu);
    auto frame=std::make_shared<MapFrame>();frame->image=image;frame->span_km=km;frame->position_at=at;
    frame->viewport=desired;frame->status=km?"Install offline map pack":"Map unavailable";
    auto manifest=installed_manifest(files_,"maps");
    detail::BudgetAllocator allocator(16384);JsonDocument doc(&allocator);
    bool pack=manifest.status==ReadStatus::ok&&detail::parse(doc,manifest.data)&&doc["schema"]==1;
    auto version=doc["version"].as<std::string>();
    unsigned minz=doc["min_zoom"].as<unsigned>(),maxz=doc["max_zoom"].as<unsigned>();
    auto attribution=doc["attribution"].as<std::string>();
    pack=pack&&version_ok(version)&&doc["min_zoom"].is<unsigned>()&&doc["max_zoom"].is<unsigned>()&&minz<=maxz&&maxz<=16&&!attribution.empty()&&attribution.size()<=120;
    const bool began_fallback=fallback_&&fallback_();
    frame->route_contrast=route_contrast&&!began_fallback&&attribution_&&attribution_().find("CARTO")!=std::string::npos;
    if(loader_&&attribution_&&(attribution_().find("CARTO")!=std::string::npos||attribution_().find("Stadia")!=std::string::npos)&&!began_fallback)pack=false;
    if(!pack&&!loader_)return frame;
    if(!pack){minz=0;maxz=16;}
    frame->attribution=loader_?"(c) OpenStreetMap contributors":attribution;
    if(pack&&!loader_){const auto zoom=std::clamp(desired.zoom,minz,maxz);const double scale=std::pow(2.,int(zoom)-int(desired.zoom));desired.zoom=zoom;desired.left*=scale;desired.top*=scale;desired.source_width*=scale;desired.source_height*=scale;}
    const auto source_at_start=attribution_?attribution_():frame->attribution;
    const bool native_osm=sharp_osm&&loader_&&(began_fallback||source_at_start=="(c) OpenStreetMap contributors");
    if(native_osm && desired.zoom<16 && (desired.source_width<w || desired.source_height<h)){
        // Increase tile resolution, retaining the same geographic coverage.
        ++desired.zoom;
        desired.left*=2;
        desired.top*=2;
        desired.source_width*=2;
        desired.source_height*=2;
    }
    const auto v=desired;frame->viewport=v;
    const int count=1<<v.zoom;
    int x0=std::floor(v.left/256),x1=std::floor((v.left+v.source_width)/256);
    int y0=std::floor(v.top/256),y1=std::floor((v.top+v.source_height)/256);
    const int columns=x1-x0+1;
    const int tile_count=columns*(y1-y0+1);
    if(tile_count>(native_osm?64:30)){frame->status="Map zoom unavailable";return frame;}
    std::array<int,64> tile_order{};
    std::iota(tile_order.begin(),tile_order.begin()+tile_count,0);
    if(native_osm||center_first){
        const double center_x=(v.left+v.source_width/2)/256;
        const double center_y=(v.top+v.source_height/2)/256;
        const auto distance_squared=[&](int index){
            const double dx=x0+index%columns+.5-center_x;
            const double dy=y0+index/columns+.5-center_y;
            return dx*dx+dy*dy;
        };
        // With a single download per pass, paint the center before the outskirts.
        std::sort(tile_order.begin(),tile_order.begin()+tile_count,[&](int a,int b){
            const auto da=distance_squared(a),db=distance_squared(b);
            return da==db?a<b:da<db;
        });
    }
    // Finish partial frames without decoding already painted tiles again. The
    // published image stays immutable, even when the compressed RAM cache evicts
    // tiles or the next worker pass has only one new download available.
    if(previous&&previous->image&&previous->loaded<previous->expected&&previous->span_km==km&&previous->route_contrast==frame->route_contrast&&
       previous->fallback==began_fallback&&previous->attribution==(loader_&&attribution_?attribution_():frame->attribution)){
        const auto& old=previous->viewport;
        if(old.width==v.width&&old.height==v.height&&old.zoom==v.zoom&&old.left==v.left&&old.top==v.top&&
           old.source_width==v.source_width&&old.source_height==v.source_height){
            std::copy_n(previous->image->pixels.get(),w*h,image->pixels.get());
            frame->loaded_tiles=previous->loaded_tiles;
        }
    }
    for(int i=0;i<tile_count;++i){
        if(!current())return {};
        const int index=tile_order[i],tx=x0+index%columns,ty=y0+index/columns;
        if(ty<0||ty>=count)continue;
        ++frame->expected;int wrapped=(tx%count+count)%count;
        const auto bit=std::uint64_t{1}<<index;
        if(frame->loaded_tiles&bit){++frame->loaded;continue;}
        unsigned divisor=1;
        const auto packed_tile=[&](unsigned zoom,unsigned scale)->std::shared_ptr<const Image>{
            const auto path="maps/generations/"+version+"/"+std::to_string(zoom)+"/"+std::to_string(wrapped/scale)+"/"+std::to_string(ty/scale);
            auto metadata=files_.read(path+".json",512);if(metadata.status!=ReadStatus::ok)return {};
            detail::BudgetAllocator tile_allocator(8192);JsonDocument tile(&tile_allocator);
            if(!detail::parse(tile,metadata.data)||!tile["bytes"].is<unsigned>()||!tile["sha256"].is<const char*>())return {};
            LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=path+".png";asset.width=asset.height=256;
            asset.bytes=tile["bytes"];asset.hash=tile["sha256"].as<std::string>();
            return asset.bytes<=512*1024?decode_png(files_,asset,256,256,current):nullptr;
        };
        // Use an installed tile at the requested zoom before spending a network
        // request on compact detail views. Keep lower zooms as a fallback.
        const bool pack_first=pack&&prefer_pack&&v.zoom>=minz&&v.zoom<=maxz;
        auto pixels=pack_first?packed_tile(v.zoom,1):nullptr;
        if(!current())return {};
        if(!pixels&&loader_)pixels=loader_(v.zoom,wrapped,ty);
        for(int zoom=int(v.zoom)-int(pack_first);pack&&!pixels&&zoom>=static_cast<int>(minz);--zoom){
            if(native_osm&&zoom!=int(v.zoom))break;
            if(zoom>static_cast<int>(maxz))continue;
            divisor=1u<<(v.zoom-zoom);
            pixels=packed_tile(zoom,divisor);if(pixels)break;
            if(!current())return {};
        }
        if(!pixels)continue;
        // Apply tone contrast only to the rendered route frame. Cached provider
        // PNGs stay original and can be shared with Position and Proximity.
        std::array<unsigned,256> tone{};
        if(frame->route_contrast){
            unsigned brightness=0;
            for(unsigned sy=32;sy<256;sy+=64)for(unsigned sx=32;sx<256;sx+=64){const auto c=pixels->pixels[sy*256+sx];brightness+=((c>>24)&255)+((c>>16)&255)+((c>>8)&255);}
            const double gamma=brightness<16*3*128?.65:1.6;
            for(unsigned i=0;i<256;++i)tone[i]=unsigned(std::lround(255*std::pow(i/255.,gamma)));
        }
        ++frame->loaded;
        frame->loaded_tiles|=bit;
        int left=std::max(0,static_cast<int>(std::ceil((tx*256-v.left)*w/v.source_width)));
        int right=std::min(static_cast<int>(w),static_cast<int>(std::ceil(((tx+1)*256-v.left)*w/v.source_width)));
        int top=std::max(0,static_cast<int>(std::ceil((ty*256-v.top)*h/v.source_height)));
        int bottom=std::min(static_cast<int>(h),static_cast<int>(std::ceil(((ty+1)*256-v.top)*h/v.source_height)));
        for(int y=top;y<bottom;++y)for(int x=left;x<right;++x){
            unsigned sx=std::clamp(static_cast<int>(v.left+x*v.source_width/w-tx*256),0,255);
            unsigned sy=std::clamp(static_cast<int>(v.top+y*v.source_height/h-ty*256),0,255);
            sx=((wrapped%divisor)*256+sx)/divisor;sy=((static_cast<unsigned>(ty)%divisor)*256+sy)/divisor;
            auto color=pixels->pixels[sy*256+sx];
            if(frame->route_contrast)color=(tone[(color>>24)&255]<<24)|(tone[(color>>16)&255]<<16)|(tone[(color>>8)&255]<<8)|(color&255);
            image->pixels[y*w+x]=color;
        }
    }
    frame->status=frame->loaded==frame->expected&&frame->loaded?(loader_?"Map cached on SD":"Offline map"):
        "Map coverage "+std::to_string(frame->loaded)+"/"+std::to_string(frame->expected);
    if(loader_&&attribution_){frame->attribution=attribution_();if(frame->loaded==frame->expected&&(frame->attribution.find("CARTO")!=std::string::npos||frame->attribution.find("Stadia")!=std::string::npos))frame->status="Map cached locally";}
    if(loader_&&fallback_){
        frame->fallback=fallback_();
        // A failed CARTO request switches the entire frame, rather than mixing styles.
        if(frame->fallback&&!began_fallback){frame.reset();image.reset();return render_view(desired,km,at,current,{},route_contrast,sharp_osm,center_first,prefer_pack);}
        if(frame->fallback)frame->status="OSM fallback";
    }
    frame->loading=frame->loaded<frame->expected&&can_download_&&can_download_();
    return frame;
}
}
