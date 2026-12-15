# PlaneSlate Plus development firmware

Version `0.9.68-plus.43`, sequence 103, for Waveshare LCD-5 SKU 33762 only.
Micro and Mini remain the production publishing targets. No production feed is changed.

The development build places the content download buffer in PSRAM, logs update
phases and caches single-sector SD reads in 2 MiB of PSRAM. Writes remain
synchronous and invalidate cached sectors first. The .23 hardware test installed
and activated the full 217,792,982-byte Content 1.0.32 package in approximately
11.5 minutes, with no recorded WLAN disconnect or crash during installation.
Content 1.0.32 survived a controlled reboot and WLAN initially returned. A later
USB observation after roughly 9.4 hours of uptime reported connecting and failed
traffic requests; the original long-term WLAN problem is not considered resolved.
See `docs/PLUS_CONTENT_WIFI_INVESTIGATION_20261103.md` in the repository root.

## Screens and controls

- Aircraft: large original SD livery, identity, verified route, registration-country flag,
  heading, squawk, ICAO24 and altitude/speed/distance/vertical-speed cards.
  Tap an available route to open its existing route-map overview; Back or a right
  swipe returns. Selection and automatic rotation pause while details are open.
- Radar: shared map colors, actual fading trails, geodesic rings, aircraft labels,
  airport details and a compact/expanded selected-aircraft card. Map zoom and
  reception radius are separate. Drag/pinch explores the map; Home restores it.
- Statistics: six NOW tiles and four TODAY highlights. Daily counters deduplicate
  physical aircraft; destination counts use verified cached flights. Exclude only
  the geographically nearest airport by its exact ICAO/IATA codes, configurable.
  The Top Airline card uses its verified tail; Top Aircraft Type uses only the
  neutral Unknown Airline artwork for that type. Missing neutral artwork remains
  a category placeholder, with space reserved for future catalog additions.
  Statistics customization selects a Tail or standard airline logo for Top
  Airline; Tail remains the default. Missing selected assets never substitute
  another airline or silently switch the chosen logo family.
  Tap Top Airline, Top Aircraft Type or Top Destination for the complete daily
  ranking, ten rows per page. Swipe or use Previous/Next; Back restores the
  dashboard. Automatic screen rotation pauses while a ranking is open.
- Weather: current model forecast, wind-from compass, eight forecast points and
  Sun times. Automatic terrain height comes from the same response at the saved
  coordinates. Refresh defaults to 30 minutes, with bounded backoff and cached
  offline values. No model pressure is advertised as measured airport QNH.
- Sky View: shared observer-to-aircraft geographic bearing and WGS84 ECEF/ENU
  elevation, including curvature. Geometric altitude takes priority. All elevation
  angles show an estimate marker because MSL, barometric and GNSS reference systems
  are not interchangeable. Missing altitude/observer height remains unavailable.
- Gallery: six real current-aircraft liveries, existing interest priorities,
  configurable ordering and manual/automatic pages. Missing assets use category
  symbols and never an unrelated airline/type image.
- Timeline: observed unique aircraft, types and airlines per actual local hour;
  23/25-hour DST days, available dates and rolling 24 hours. Quietest hour requires
  measured coverage. Gaps remain gaps. Average altitude uses the first valid
  altitude sample per unique aircraft in the period. No invented arrival counts.

Tap the top-right menu for screen shortcuts, Hold and Settings. The menu closes
six seconds later. Horizontal swipes change screens; on Radar and Sky View,
use the header/footer to navigate while the main area controls the map/panorama.
A touch pauses automatic rotation under the existing interaction rules.

Sky View on Mini has its own circular 800x800 layout; Plus uses 1280x720.
The touch panorama now uses 2x pan sensitivity; a valid contact survives a slow
render without being reset. The WebUI Display tab offers direction, interactive compass/slider, FOV 90/120/180
(default 120), optional 360 overview and display options. Sky View has its own maximum distance (default 30 km; presets 20/30/50 km
and custom 0.5–100 km, displayed in the selected units). The receiver radius
still bounds available traffic; no additional ADS-B requests are introduced.
Mini and Plus no longer display the old Look Outside popup or use its filters.
Micro retains its existing Look Outside function and settings. Drag left increases the temporary bearing; drag
right decreases it. Reset View restores the saved default. Dragging never writes
preferences. The scale and aircraft share an equidistant angular projection;
0–60 degrees is the vertical display range. Aircraft symbols rotate by reported
flight direction relative to the viewing direction. They remain schematic top
views; missing heading is indicated rather than fabricated. The horizon is decorative.

The Display tab uses the same order on all three products: preview, Units,
Brightness/Orientation, Night Mode, Screen Rotation, then selected-screen cards.
Plus offers Aircraft, Radar, Statistics, Sky View, Gallery, Timeline, Clock and
Weather. Mini offers its three core screens, Sky View and Clock; Micro its three
core screens and Clock. Deselection hides customization without clearing values.
The nearest-airport destination exclusion is in Statistics. System Health accepts
all three device identities, including Plus.

Weather/Sky View use the existing network worker and current ADS-B population;
no extra ADS-B polling is introduced. Livery PNGs are decoded on the SD worker.
History uses bounded PSRAM identity sets and atomic SD buckets, flushed at most
once per five minutes or on hour/day change; a power loss can lose that final
unflushed interval. Retention defaults to seven days (configurable 1–30).
IANA offsets are immutable and safe for concurrent readers; generated tzdata
2026.3 covers 2024-01-01 through 2050-12-31. Regenerate with
`embedded/tools/build_timezone_offsets.py` when updating tzdata.

Open-Meteo model data is attributed CC BY 4.0. Eligible non-commercial use can
use its free endpoint; the connection settings accept a user's subscription key
for commercial use. The key remains private and is never returned in status.

## SD content and settings

The user explicitly authorized full SD deletion. The card was formatted once,
then shared Mini-compatible content `1.0.31`, sequence 16 (168,509,495 bytes), was
installed and activated successfully. Do not repeat the format during updates.
Plus firmware and network identity remain distinct from Mini content identity.

Preserve all WLAN/settings on subsequent updates: application-only at `0x10000`.
Never erase NVS `0x9000–0xDFFF`, reset preferences or overwrite the card to update
firmware. The original full 32 MB factory backup remains outside the ZIP.
`work/plus-1280/flash_plus_app.py` verifies that backup, the exact product/revision,
application bounds and written flash. Physical device: P4 rev3.2. USB port numbers
are not product identity; both Mini and Plus use P4 rev3.2.

On 2026-11-06 the user physically isolated Plus from Mini. Plus was confirmed by
its running `/api/status` product `plus_1280` on COM4, base MAC
`e8:f6:0a:e9:7e:7f`; COM7 (`e8:f6:0a:e9:84:20`) was Mini. The stale COM3 CH343
entry failed with Windows device error 31. Do not select a flash target by MCU
revision or COM number alone. An interrupted read on Mini wrote no firmware.
Plus application `0.9.68-plus.33`, sequence 93, was written at `0x10000` and
verified against the build. NVS `0x9000–0xDFFF` was byte-identical before/after;
the running device confirmed the new firmware, saved preferences and Wi-Fi.
Evidence: `work/plus-1280/flash-0.9.68-plus.33.json` and
`work/plus-1280/plus33-postflash-verification.json`.

## Tail assets

`C:/PlaneSlate/Exports/planeslate-plus-tail-logos.zip` contains 671 unambiguous
matches from existing master tails. PNG bytes remain unchanged; missing or
ambiguous names are never assigned speculatively. Optional extraction at the SD
root supplies `/tail-logos/ICAO.json` and `.png`. The fixed Plus USB importer stages each original PNG, verifies its full hash,
dimensions and decodability, then activates bounded ICAO metadata. Import status
is recorded in `work/plus-1280/tail-install-result.json`. Missing tails leave
neutral content; the SD card is not formatted again.

Admin common-content publication now captures explicitly saved independent tails
or active standardized tail variants with immutable object hashes. The existing
large Mini-compatible stream contains a separate TAIL family for Plus; Micro's
compact stream is unchanged and Mini does not display these assets. Counts come
from the distributed files. The existing paired library/catalog activation and
checksums cover tail installation and removal as part of the WebUI content update.
Managed tail generations take precedence over old USB files; removed managed
tails do not revive those files. Cleared standard airline logos are also included
as a separate large LOGO family, enabling the Statistics choice. The general logo
journal is retained because only the device variants, not whole logo sets, are
distributed. Deployment evidence is recorded separately in
`work/plus-1280/publisher-deployment/result.json`; a publisher deployment alone
does not create a content release or change the installed SD generation.

## Build and verification

Build with `platformio run -d embedded -e plus_1280` (Mini/Micro builds remain
separate). Package with `embedded/tools/build_plus_development.py`; first-flash
packages include bounded bootloader/partition/application segments and hashes,
not NVS. Configured devices should use the application-only update described above.

Validation evidence is under `work/plus-1280/`: native results, WebUI tests,
real renderer previews, verified flash record, retained-settings comparison,
content activation report and redacted device health/captures. Touch gestures on
physical Mini and Plus still require user acceptance; native tests and successful
framebuffer capture cannot prove physical corner alignment.

## Hardware

Waveshare ESP32-P4-WIFI6-Touch-LCD-5, SKU 33762: HX8394, 2-lane DSI at 700 Mbps,
58 MHz DPI, 720×1280, H sync/back/front 20/20/40, V 4/10/24. Reset GPIO27 is
active-high (release LOW), unlike Mini;
backlight GPIO26, active-high 5 kHz 10-bit PWM. GT911 is polled on SDA7/SCL8,
probing 0x5D/0x14 without driving reset/interrupt pins. Native portrait touch is
transformed by the inverse of the landscape scanout rotation. SDMMC uses the
P4 board slot-0 mapping CLK43/CMD44/D0–D3 39–42.

The HX8394 initialization bytes are transcribed from Waveshare's Arduino
`examples/arduino/libraries/displays/displays_config.h`; the retrieved source,
Git tree and hashes are retained in `work/plus-1280/` for review. Upstream code
is Apache-2.0. Sources:

- [Waveshare LCD-5 display configuration](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-5/blob/main/examples/arduino/libraries/displays/displays_config.h)
- [Board I/O evidence](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-5/blob/main/docs/IO.md)
- [LCD-5 BSP reset polarity](https://github.com/waveshareteam/Waveshare-ESP32-components/blob/master/bsp/esp32_p4_wifi6_touch_lcd_5/esp32_p4_wifi6_touch_lcd_5.c)
- [Upstream Apache-2.0 license](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-5/blob/main/LICENSE.txt)
- [P4/C6 hosted Wi-Fi compatibility](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-5/blob/main/docs/P4_C6_HOSTED_WIFI.md)

The build uses the installed Arduino 3.3.12 / ESP-IDF 5.5.5 rev3.x toolchain,
with conservative 200 MHz PSRAM. Its package is limited to silicon revision
3.1–3.99 and 32 MB flash. Older rev1.x P4 boards require a separately built SDK
profile; this package must not be forced onto them. The user confirmed visible display output and WLAN. SD content, maps and live
data were subsequently verified over the local device API. Physical corner-touch
alignment and long-duration acceptance remain pending. The C6 is not flashed by this package.


Country flags use the existing master SVG family, compiled as bounded RGB565
runs. Country metadata takes precedence, with factual ICAO allocation fallback.
Provenance is retained under `embedded/data/aircraft-country-ranges.provenance.json`
and `country-flags.provenance.json`; operator country is never substituted.

Missing static aircraft type/registration fields retain a recent observed value
only for the same ICAO24 and compatible registration, never live position,
altitude or speed. Prepared large images and Gallery thumbnails can be reused
immediately during a touch selection.

## Receiver investigation — 2026-11-06, Plus .38

Application-only firmware 0.9.68-plus.38 (sequence 98) was written to the
physically identified Plus, COM4, MAC e8:f6:0a:e9:7e:7f. Flash verification
passed and NVS 0x9000–0xDFFF was byte-identical before/after. Mini was not
written. Record: work/plus-1280/flash-0.9.68-plus.38.json.

The .37 reset was decoded to ArduinoJson StringPool comparisons while retaining
an entire SkyAware database block. .38 filters database JSON to requested hex
suffixes and children, with bounded allocations. Native services/setup checks:
13251 + 9644 passed. Micro, Mini and Plus builds passed.

Runtime .38: map reached 9/9 tiles. Receiver-only mode resolved HB-IHF, A359,
EDW, with the local livery image ready. Some SkyAware entries genuinely omit r:
3C64AF resolves via db/3C.json to type A21N only. Do not invent registration.
Receiver-only cadence after warmup measured median 2.919 seconds, maximum
7.562 seconds in a 25-second observation; no external traffic calls.
Hybrid cadence verification FAILED (one observed sample over 25 seconds during
mode-change/loading). The test restores receiver-only in finally. This is NOT
hardware acceptance of 1-second own updates in hybrid. Initial SD/catalog work
also caused long startup delays. Further work remains to isolate live receiver
updates from all slow SD/catalog operations, not just external HTTP waits.
Current settings retain radius 50 km and airports enabled; the earliest .33
snapshot had radius 25 km and is not the correct radius baseline.

Map-cache inspection for the follow-up request: OSM is already stored on SD;
CARTO/Stadia styles are currently bounded RAM-only caches. Position/proximity
views share MapCache but use differing viewports/zoom levels. No persistent
CARTO/Stadia cache or region pre-download has been implemented yet.


## Map cache, rendering and selection update — 2026-11-06

Brightness preview C is now shared by Micro, Mini and Plus for OSM/fallback
light-theme maps: 25% white is mixed into original map pixels, before overlays.
This includes map reprojection and the separate Plus Proximity and route
renderers. Existing CARTO treatment and dark-theme rendering are preserved.
709829 native UI checks passed, including direct and shifted map draws at all
three display sizes and unchanged artwork pixels. Plus .46 / sequence 106 and
Micro .83 / sequence 76 are the corresponding build targets; only Plus is
authorized for flashing in this update.
Both builds passed. Plus .46 was application-only flashed on COM4 after exact
MAC verification; flash read-back passed and NVS matched byte-for-byte. Plus
image SHA-256: `5756c45d4433a2660614747265590f5f9840c51f78fe9deeb7b5a6e437881046`.
Micro .83 was built but not flashed; its image SHA-256 is
`e803a9ac26060fa2ca5cb1fb38c54b9c2d1b2258876babd8d7304dbffb0d5560`.
Mini was not accessed or flashed during this update.

The user selected brightness preview C: Mini OSM light-theme map pixels now
mix 25% white into original RGB before aircraft and labels are drawn. This
also applies to panned/zoomed maps and OSM route maps. Cached source pixels,
artwork and dark-theme rendering remain unchanged. Mini 0.9.79 / sequence 72
build and 709805 native UI checks passed. SHA-256:
`3163dd59d52f94c52d63f850950d4b74a709cb953804a6cafca4e8a91a840c47`.
After reconnecting the Mini, application-only flashing on COM7 passed guarded
MAC identification and read-back verification. NVS was byte-identical before
and after the update; the Plus was not flashed.

Mini light-map follow-up: 0.9.78 / sequence 71 preserves original OSM colors
instead of compressing streets and labels into a near-white palette. The same
rule applies while panning/zooming, in round details and in route overview;
dark-theme styling and cached source pixels remain unchanged. The Mini build
and 709804 native UI checks passed. Application-only flash on the guarded Mini
COM7 passed read-back verification; NVS matched byte-for-byte. SHA-256:
`ba1f2f9c503391b952159a366058d4d6fe8711c346d2a221a5a1ad99a8fe7b5d`.
Post-boot version and original Roggwil coordinates were confirmed.

Plus development .43 / sequence 103 was application-only flashed on the guarded
Plus MAC e8:f6:0a:e9:7e:7f (COM4). Application SHA-256:
`aff67e135b0188351d52370a9614e04b0f3f74a06b2dfb60a930f2f6289b1899`.
Flash read-back passed; NVS 0x9000–0xDFFF matched byte-for-byte immediately
before and after the update. After replacing the USB cable, Mini .77 / sequence
70 was application-only flashed at 0x10000 on the guarded Mini MAC
e8:f6:0a:e9:84:20 (COM7). Read-back verification passed and NVS was byte-identical.
Mini boot status confirmed version 0.9.77, online WLAN, and unchanged settings.
The first boot sample reported "Set a location", but the subsequent status
confirmed the original Roggwil coordinates (47.241147, 7.8230774) and
"Receiving local traffic". The initial traffic message did not mean that the
saved location was lost. Application SHA-256:
`3d34779c9fb3ccc38235e821f25e9f857e237ce587a57cfbcfca2740ddf6b420`.

OSM retains its SD cache. Voyager, Positron and Dark Matter now share a bounded,
style/key-isolated CARTO SD cache for displayed viewports at each required zoom.
Native tests reconstructed Position and Proximity without surviving RAM state
or network access. On .42 hardware all nine visible tiles were read from SD
with zero new cache writes during the observation. Proximity retains its last
composed frame across close/reopen for the same aircraft and context.

The route light-theme renderer no longer compresses CARTO pixels into a nearly
white 45-level range. Provider tile pixels remain intact on SD; route frames
apply their display tone contrast once. Hybrid aircraft show own/external
position provenance; supplementary type/registration data does not change it.

Livery indexes over 1 MiB now retain a compact verified row directory rather
than rescanning all JSON on every search. Hardware measurement for B38M on .42:
lookup 3,550,874 us without indexing, 136,919 us indexed; indexed decode 230,965 us.
The pixel output was identical. Actual .42 cache footprint measured 183,984 B.
The .43 selected-art callback publishes the ready selected aircraft before
background statistics or map work. Hidden statistics pages stop foreground
preview requests; their decoded images stay cached. The retired secondary
Look Outside preparation is no longer scheduled.

A .41 panic was preserved and decoded with its exact ELF. The stack passed
through StatisticsBrowser::refresh/daily row destruction and CatalogIdentity
reference-count teardown. The user reproduced it while switching Today tabs
Aircraft / Airlines / Destinations. .42 publishes UI-health snapshots under a
mutex and keeps shared catalog-identity control blocks in internal RAM. The
user confirmed smoother, stable tab switching on .42. A 180-second .42 runtime
observation recorded one boot (216), unchanged crash count (99), own/external
sources, loaded liveries and nine SD cache hits. Long-duration acceptance is
still separate from that bounded observation.

Statistics logos now pass verified ICAO codes to the image loader rather than
internal catalog IDs. Plus collects GT911 input on its own task and replays
buffered samples using acquisition timestamps during slow frame rendering.
Final native evidence: 13,448 service checks (including cache reopen without a
reload), 9,644 setup checks and 709,798 UI checks passed. Both production build
targets and the Plus development target compiled. No production feed changed.

The final .43 post-flash observation recorded 69 status samples and six health
samples over 90 seconds, boot 217 with unchanged crash count 99, matching liveries
for several selected aircraft, and nine SD cache hits with zero cache writes.
The user had already confirmed improved, stable Today-tab switching on .42;
.43 additionally prioritizes Overview liveries. The explicit statistics
close/reopen test reused the same image pointer without increasing cache loads.
