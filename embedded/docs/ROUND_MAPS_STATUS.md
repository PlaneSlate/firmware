# Full-circle maps and flight status — development 0.8.0

Radar and Track now draw SD map geography across the entire circular screen: 360×360 on Micro and 800×800 on Mini. Small labels overlay the map; the former rectangular map area and separate map-page header are removed. Circular clipping, attribution, map-coverage indications and three page dots remain.

Local Radar is centered on the configured location. Its vertical map span is twice the selected radius (20/50/100 km for the existing 10/25/50 km choices). Range rings remain over the geography. Aircraft coordinates use the map projection for both drawing and touch selection. The local map refreshes on location/radius changes, storage state changes and periodically in the data worker; rendering performs no SD/network access. Track remains aircraft-centered with the session trail and 25/100/500 km zoom.

Maps still require installed local tile coverage. Missing tiles are shown as background with coverage information; this is not an online map downloader. The existing Zurich demonstration pack is incomplete at the Radar's default 25 km radius. This change expands the renderer, not the geographical extent of that pack.

Tracking Flight Info now includes flight status. The shared domain function ports the thresholds from `planeslate/render/renderer.py`: explicit ground state, or altitude below 100 ft and speed below 60 kt, means On ground; absent altitude and speed means unknown; vertical rate above 500 fpm means Start / Climb; below −500 fpm means Descent / Landing; otherwise Cruising. Nonfinite observations are treated as missing. A confirmed tracking landing displays Landed. The existing multi-observation landing confirmation and automatic return logic are unchanged.

The combined climb/descent labels describe observed phase, not proof of departure or final approach. A high-altitude descent can also show Descent / Landing. Status from retained telemetry remains accompanied by the tracking freshness indicator.

Map buffers are bounded but larger than before; memory sizes and physical-validation limits are recorded in SD_IMAGES_MAPS.md. Tests cover all radius spans, full-circle edge pixels, outside-circle clipping, projected hit targets, map corruption, phase boundaries and missing telemetry. Both firmware targets and the unaffected Raspberry regression suite are required. Raspberry source is unchanged. No hardware testing has been performed.
