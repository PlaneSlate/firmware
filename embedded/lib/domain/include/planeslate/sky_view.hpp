#pragma once
#include "planeslate/domain.hpp"
namespace planeslate {
struct SkyPosition {double bearing=0,distance_km=0,elevation=0;bool approximate=true;};
struct SkyObservation {Position position; Millis at;};
struct SkyFlyby {double seconds, distance_km; std::optional<unsigned> bearing;};
std::optional<SkyFlyby> sky_flyby(Position observer,const Aircraft&,Millis now,
                                const std::array<SkyObservation,2>& history);
double sky_pan(double centre,double horizontal_pixels,double field_of_view,double panorama_width,double sensitivity=1);
// Schematic top view, with the panorama's viewing direction at the top.
std::optional<double> sky_symbol_heading(std::optional<double> heading,double viewing_direction);
std::optional<SkyPosition> sky_position(Position observer,std::optional<double> observer_msl_m,const Aircraft&);
std::optional<std::pair<double,double>> sky_projection(const SkyPosition&,double centre,double field_of_view,double maximum_elevation=60);
}
