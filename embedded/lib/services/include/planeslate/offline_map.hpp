#pragma once
#include "planeslate/images.hpp"
namespace planeslate {
struct MapViewport {
    Position center;
    unsigned width=0,height=0,zoom=0;
    double left=0,top=0,source_width=0,source_height=0;
    std::pair<double,double> project(Position) const;
    std::pair<double,double> project_mercator(double x,double y) const;
};
MapViewport map_viewport(Position,unsigned width,unsigned height,unsigned span_km,unsigned min_zoom=0,unsigned max_zoom=16);
std::optional<MapViewport> route_viewport(const Route&,unsigned width,unsigned height,bool round_detail=false,std::optional<Position> observed={});
bool mini_route_position_outside(const MapViewport&,Position);
// Plus detail map: the existing great-circle arc plus the observed position.
std::optional<MapViewport> plus_route_viewport(const Route&,std::optional<Position>);
std::optional<MapViewport> proximity_viewport(Position home,Position aircraft);
std::optional<MapViewport> round_proximity_viewport(Position home,Position aircraft,unsigned size);
struct MapFrame {
    MapViewport viewport;
    std::shared_ptr<const Image> image;
    std::string attribution,status;
    unsigned loaded=0,expected=0,span_km=100;
    Millis position_at=0;
    bool fallback=false;
    bool route_contrast=false;
    bool loading=false;
    std::uint64_t loaded_tiles=0;
};
bool mini_proximity_fits(const MapViewport&,Position home,Position aircraft);
using TileLoader = std::function<std::shared_ptr<const Image>(unsigned,unsigned,unsigned)>;
class OfflineMap {
public:
    explicit OfflineMap(Files& files,TileLoader loader={}):files_(files),loader_(std::move(loader)){}
    std::shared_ptr<const MapFrame> render(Position,Layout,unsigned span_km,Millis position_at,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous={});
    std::shared_ptr<const MapFrame> render_airport(Position,Millis,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous={},bool landscape=false);
    std::shared_ptr<const MapFrame> render_round_route(const Route&,Layout,Millis,const std::function<bool()>&,std::shared_ptr<const MapFrame> previous={},std::optional<Position> observed={});
    std::shared_ptr<const MapFrame> render_route(const Route&,Layout,Millis,const std::function<bool()>& current,std::shared_ptr<const MapFrame> previous={},std::optional<Position> observed={});
    std::shared_ptr<const MapFrame> render_plus_route(const Route&,std::optional<Position>,Millis,const std::function<bool()>&,std::shared_ptr<const MapFrame> previous={});
    std::shared_ptr<const MapFrame> render_proximity(Position,Position,Millis,const std::function<bool()>&,std::shared_ptr<const MapFrame> previous={},unsigned round_size=0);
    void source(std::function<std::string()> attribution,std::function<bool()> fallback,std::function<bool()> can_download={}) { attribution_=std::move(attribution);fallback_=std::move(fallback);can_download_=std::move(can_download); }
private:
    Files& files_;
    TileLoader loader_;
    std::function<std::string()> attribution_;
    std::function<bool()> fallback_;
    std::function<bool()> can_download_;
    std::shared_ptr<const MapFrame> render_view(MapViewport,unsigned span_km,Millis,const std::function<bool()>&,std::shared_ptr<const MapFrame> previous={},bool route_contrast=false,bool sharp_osm=false,bool center_first=false,bool prefer_pack=false);
};
}
