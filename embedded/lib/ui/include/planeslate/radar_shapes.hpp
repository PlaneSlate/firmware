#pragma once
namespace planeslate::ui {
struct RadarPoint {short x,y;};
inline constexpr RadarPoint radar_polygon_0[]{{8,-92},{9,-24},{78,22},{80,38},{10,5},{7,64},{32,83},{32,94},{0,82},{-32,94},{-32,83},{-7,64},{-10,5},{-80,38},{-78,22},{-9,-24},{-8,-92}};
inline constexpr RadarPoint radar_polygon_1[]{{14,-86},{15,-20},{94,15},{96,33},{17,7},{12,57},{42,79},{42,95},{0,79},{-42,95},{-42,79},{-12,57},{-17,7},{-96,33},{-94,15},{-15,-20},{-14,-86}};
inline constexpr RadarPoint radar_polygon_2[]{{8,-83},{8,-25},{83,-22},{83,-6},{8,-7},{6,51},{34,57},{34,72},{0,63},{-34,72},{-34,57},{-6,51},{-8,-7},{-83,-6},{-83,-22},{-8,-25},{-8,-83}};
inline constexpr RadarPoint radar_polygon_3[]{{7,-93},{8,-21},{67,29},{68,43},{9,11},{7,60},{36,87},{36,98},{0,85},{-36,98},{-36,87},{-7,60},{-9,11},{-68,43},{-67,29},{-8,-21},{-7,-93}};
inline constexpr RadarPoint radar_polygon_4[]{{0,-95},{7,-84},{7,-16},{19,-7},{82,-82},{93,-71},{23,0},{21,15},{8,30},{8,75},{42,78},{42,91},{-42,91},{-42,78},{-8,75},{-8,30},{-21,15},{-23,0},{-93,-71},{-82,-82},{-19,-7},{-7,-16},{-7,-84}};
inline constexpr RadarPoint radar_polygon_5[]{{4,-88},{5,-20},{98,-8},{99,0},{5,-7},{3,60},{28,71},{28,80},{0,70},{-28,80},{-28,71},{-3,60},{-5,-7},{-99,0},{-98,-8},{-5,-20},{-4,-88}};
inline constexpr RadarPoint radar_polygon_6[]{{0,-100},{40,-92},{65,-62},{70,-25},{56,10},{30,45},{15,62},{15,78},{25,78},{25,100},{-25,100},{-25,78},{-15,78},{-15,62},{-30,45},{-56,10},{-70,-25},{-65,-62},{-40,-92}};
inline constexpr RadarPoint radar_polygon_7[]{{0,-100},{6,-70},{14,-25},{64,30},{64,44},{21,22},{17,58},{37,88},{37,99},{8,82},{0,95},{-8,82},{-37,99},{-37,88},{-17,58},{-21,22},{-64,44},{-64,30},{-14,-25},{-6,-70}};
struct RadarShape {const RadarPoint* points;unsigned count;};
inline constexpr RadarShape radar_shapes[]{{radar_polygon_0,sizeof(radar_polygon_0)/sizeof(RadarPoint)},{radar_polygon_1,sizeof(radar_polygon_1)/sizeof(RadarPoint)},{radar_polygon_2,sizeof(radar_polygon_2)/sizeof(RadarPoint)},{radar_polygon_3,sizeof(radar_polygon_3)/sizeof(RadarPoint)},{radar_polygon_4,sizeof(radar_polygon_4)/sizeof(RadarPoint)},{radar_polygon_5,sizeof(radar_polygon_5)/sizeof(RadarPoint)},{radar_polygon_6,sizeof(radar_polygon_6)/sizeof(RadarPoint)},{radar_polygon_7,sizeof(radar_polygon_7)/sizeof(RadarPoint)}};
}
