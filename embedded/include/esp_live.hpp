#pragma once
#include "planeslate/live_data.hpp"
#include "planeslate/route_enrichment.hpp"
namespace planeslate {struct SetupResponse;struct PlacesCatalog;}
namespace planeslate::esp {
bool start_live_data();
SetupResponse start_map_preview(const std::string& style,const std::string& key,unsigned z,unsigned x,unsigned y);
SetupResponse read_map_preview(unsigned id);
void expire_map_preview(Millis now);
bool request_tracking(const std::string& flight, TrackingSnapshot& initial);
bool request_tracking(const Aircraft& aircraft,TrackingSnapshot& initial);
void stop_tracking();
void choose_tracking(const std::string& icao24);
bool read_live_snapshot(LiveSnapshot&);
std::shared_ptr<const TodayHighlights> read_today_highlights();
bool read_statistics_preview_metrics(StatisticsPreviewMetrics&);
bool read_enrichment_health(RouteEnrichmentHealth&,RainRadarHealth&);
bool read_livery_cache_metrics(LiveryCacheMetrics&);
void show_route_overview(const Aircraft&,const Route&,std::optional<Millis> contact);
void close_route_overview();
SetupResponse livery_profile_action(const std::string&);
SetupResponse route_profile_action(const std::string&);
bool request_places_download();
bool read_places_download(PlacesCatalog&);
void cancel_places_download();
// Main-task only. The caller has already applied the configured local timezone.
void tick_live_data(const Settings&, const Navigation&, Product, Millis, std::optional<Position> map_center={}, Radius map_radius=Radius::normal,const std::string& airport_id={});
} // namespace planeslate::esp
