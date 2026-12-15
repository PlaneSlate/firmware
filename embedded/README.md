# PlaneSlate 2 Embedded

Mini map gestures, temporary exploration, Micro Closest/Interesting selection,
Look Outside, settings and hardware checks are described in
[Interaction upgrade](docs/INTERACTION_UPGRADE.md).

Firmware OTA, measured livery streaming, offline airport search and the shared
future desktop-flasher release format are described in
[Updates and recovery](docs/UPDATES_AND_RECOVERY.md). New OTA behaviour still
requires hardware power-cut/rollback validation before a production release.

Status: **SD artwork and demand-loaded maps development (0.8.9-dev); not hardware-validated release firmware**.

This is a new local-first codebase with two build identities:

| Build | Product | Hardware | Layout |
|---|---|---|---|
| `micro_360` | PlaneSlate Micro | Waveshare ESP32-S3-Touch-LCD-1.85, 360×360 | Compact |
| `mini_800` | PlaneSlate Mini | Waveshare ESP32-P4-WIFI6-Touch-LCD-3.4C, 800×800, SKU 31523 | Large |

The current boot program loads local flash settings, starts Wi-Fi/setup and network time, and runs a separate SD/local-data worker. That worker fetches direct provider traffic, stores TODAY on the card and resolves the selected aircraft's local livery. The local maintenance page reports their status. Board display/touch adapters now render Local Traffic, setup QR and Quick Settings. The touch keyboard and tracking worker now support worldwide searches, candidate choice, aircraft lock/reacquisition, session livery handles and automatic return after landing. Livery artwork decoding and detailed tracking maps remain unfinished; no device has been flashed or physically tested. See [tracking integration](docs/TRACKING.md). See [live data integration](docs/LIVE_DATA.md) for ownership, pin evidence and limitations.

## Implemented and tested

- Hardware-independent C++17 domain library, used by both processor builds.
- Airline and aircraft-type tables generated from the existing authoritative Python mappings, with recorded source hashes and a stale-export check.
- Flight-number normalization and IATA/ICAO callsign candidates checked against the Python implementation across the mapping catalog.
- Worldwide tracking orchestration through provider/route interfaces: callsign queries, route-assisted operational-callsign search, ambiguous candidate choice, aircraft HEX lock, loss/reacquisition, sparse identity preservation and retained livery handles.
- Landing confirmation preserves sparse ground records and uses a five-minute Embedded hold. It does not alter Raspberry's ten-minute policy.
- Explicit 10/25/50 km circular selection, vehicle/ground filtering, stable identity selection, NOW statistics, geometry and basic freshness thresholds.
- Local Traffic and Track a Flight screen sequences, horizontal page navigation, Local Traffic vertical selection, marker selection, NOW/TODAY toggle state, long-press menu state, default 8/6/6 rotation, 30-second interaction pause, menu pause and display-sleep wake state.
- Hardware-neutral display, input, storage, network and clock interface definitions. Display and touch now have board adapters; the other interfaces remain available as contracts.
- Product-specific compile definitions and flash/processor board descriptions. No runtime hardware/profile selector.
- Direct ADS-B.lol provider adapter: bounded JSON parsing, worldwide callsign/HEX queries, explicit local-radius queries, optional telemetry and local airline mapping. The HTTPS adapter uses the SDK certificate bundle, requires a valid clock, rejects redirects, and bounds received bytes. Local polling retains last good data on failure, honors numeric Retry-After, backs off and reduces activity during sleep.
- Local settings schema and atomic alternating records; ESP NVS backend loaded during boot. Missing and corrupt storage are distinct states. No credentials are printed or uploaded.
- Durable current-day statistics with deduplicated ICAO24 identities, local-date rollover, metadata enrichment and derived aggregates. Tests cover restart, a full 4,096-identity shard, interrupted writes and interrupted rollover. The caller must supply a trusted local date and only fresh Local Traffic observations.
- Local versioned livery manifest/index lookup with streamed SHA-256 and PNG header/dimension validation, exact and silhouette results, separate compact/large artwork entries, and explicit missing/corrupt/unavailable states. A deterministic manual recovery pack builder validates keys and preserves source artwork.
- Portable directory storage adapter for an already-mounted SD/VFS root, exercised against actual desktop files and fault-injected storage. Details and integration boundaries: [data services](docs/DATA_SERVICES.md).
- `PLANESLATE-Setup` fallback hotspot, product-specific local DNS/mDNS (`planeslate-mini.local` / `planeslate-micro.local`, IP fallback), bounded local HTTP service, save-before-connect behavior, connection recovery and delayed restart/settings reset. Read-only status never returns saved passwords. Persistent collision fallback, custom names and permanent NFC aliases are described in [local hostnames](../docs/LOCAL_HOSTNAMES.md).
- Phone-friendly local setup page with offline GeoNames search (235,684 places), manual coordinates, 395 timezone choices with explicit clock transitions, ADS-B.lol provider information and honest SD/display diagnostics. QR instructions render on both round-panel layouts. See [setup stage](docs/LOCAL_SETUP.md).

## Still required before product use

Physical display/touch/SD/Wi-Fi validation, the Mini C6 companion and chip revision, complete metadata/route enrichment, remaining settings fields, scheduled sleep, incremental update installation, firmware installer, opt-in reporting and server reconciliation remain work before product use. The worker, NOW/TODAY display, touch controls and tracking are connected in the development builds; compiling them does not establish real hardware connectivity or durability.

The tracking screen now draws an SD geographic basemap, an aircraft marker and a bounded in-memory trail. Visible Radar/Track views load missing OpenStreetMap tiles directly and cache them on SD; manual offline packs remain a fallback. New locations no longer require computer-side map installation. Worldwide provider tracking remains independent of map availability. Route-assisted search preserves verified ICAO airport pairs; general route enrichment for direct callsign matches remains pending. Session livery images are decoded locally and retained through missing telemetry or SD failures. Recovery hysteresis and full reconnect presentation also remain integration work.

## Build and test

The user-requested PlaneSlate Plus development target (`plus_1280`, Waveshare
LCD-5 SKU 33762) is built explicitly with `-e plus_1280`. It is not part of the
Micro/Mini production release feed. See [Plus display and first flash](docs/PLUS_DISPLAY.md)
for landscape views, package preparation, supported silicon and remaining
physical acceptance checks.

Optional CARTO Dark Matter, Positron and Voyager are available alongside the unchanged OpenStreetMap default on both products. Configuration, session-only keys, caching, fallback and provider requirements: [CARTO maps](docs/CARTO_MAPS.md).

Run from the application root with its Python dependencies available:

```powershell
python embedded/tools/export_reference.py --check
python embedded/tools/check_sources.py
python embedded/tools/build_setup_assets.py --check
python embedded/tools/test_native.py --compiler <path-to-zig.exe-or-c++-compiler>
python embedded/tests/test_livery_pack.py --native embedded/build/native/services_tests.exe
python -m platformio run -d embedded -e micro_360 -e mini_800
```

Use `python embedded/tools/export_reference.py` to regenerate mappings and conformance fixtures after intentional changes to authoritative data. Do not edit generated files manually. The native runner writes its result and source hashes to `build/native/results.json`. It accepts Zig 0.13.0 or a compatible Clang/GCC-style compiler. PlatformIO output is under `.pio/build/<product>/`; these are development binaries, not release packages or published updates.

The checked-in configuration pins pioarduino 55.03.312, Arduino 3.3.12 / ESP-IDF 5.5.5 and the release's compiler dependencies. [Pinned toolchain release](https://github.com/pioarduino/platform-espressif32/releases/tag/55.03.312).

For this stage, Arduino supplies the existing processor startup/runtime so the shared code can be cross-compiled. The domain and port interfaces contain no Arduino headers. The assessment's ESP-IDF/LVGL production direction remains the board-integration plan; this compile baseline does not establish that Arduino supports every required P4 peripheral.

## Hardware evidence and limits

The Micro board has an ST77916 LCD, CST816 touch and GPIO-expander-controlled reset/SD signals. The BSP must follow the exact original touch model. [Micro documentation](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85).

The user's linked Mini is [SKU 31523](https://www.waveshare.com/esp32-p4-wifi6-touch-lcd-3.4c.htm?sku=31523). Waveshare's [XC documentation](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-XC) identifies it as the 800×800 model, with 32 MB flash/PSRAM and an ESP32-C6 wireless companion. Its [hardware audit](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-XC/blob/main/docs/HARDWARE.md) describes the MIPI-DSI display, polling touch and SDMMC contracts.

**Mini hardware identified on 2026-10-03:** USB readout reports ESP32-P4 revision 3.2 and 32 MB flash. The Mini board configuration now uses `esp32p4` (the installed SDK supports revision 3.1-3.99), replacing the earlier `esp32p4_es` development assumption. The earlier configuration and original P4 flash are preserved under `outputs/mini-hardware-20261003` in the workspace. This identifies silicon compatibility only; display, touch, SD, PSRAM behavior and the C6 companion still need physical validation. The P4 flash backup does not include the separate C6 flash.

On 2026-10-03 the revision-3 Mini build was flashed and verified after a full P4 backup. The user confirmed the PlaneSlate setup screen and QR code. The CPU profile was then corrected to the SDK default of 400 MHz and the application was reflashed and verified. Touch, SD, WLAN/C6 compatibility and sustained operation remain pending. Compilation and host simulation cannot validate wiring, peripheral initialization, PSRAM reliability, touch accuracy or rendering performance.

## Shared catalog boundary

Mini and Micro are the active products. Raspberry/eInk runtime, deployment and installer have been removed at the user's request. Generated fixtures and livery conversion use the retained hardware-independent references in `shared/catalog/`. Livery publication produces only Mini and Micro packages.

The display/touch baseline is documented in [display integration](docs/DISPLAY_TOUCH.md). Interactive tracking is documented in [tracking integration](docs/TRACKING.md). Local artwork and offline following maps are documented in [SD images and maps](docs/SD_IMAGES_MAPS.md). Setup networking still needs physical validation on both boards. No production release is permitted until both complete builds and physical board checks pass.

Aircraft routes (0.8.0): Micro shows compact airport codes; Mini shows a route arrow with an aircraft at the Raspberry-style distance progress. The worker queries the existing direct ADSBdb adapter for the selected Local Traffic callsign, using its bounded session cache. IATA codes are preferred, ICAO is the fallback; missing routes/positions do not display a fabricated progress value. See [Aircraft routes](docs/AIRCRAFT_ROUTES.md).

Development 0.8.0: Radar and Track use full-circle SD maps, with small information overlays and map-aligned touch targets. Tracking Flight Info includes Raspberry-derived flight phase; see [round maps and status](docs/ROUND_MAPS_STATUS.md).

Setup 0.8.1 adds asynchronous Wi-Fi network selection and a QR for the fixed setup AP address, with explicit join-first instructions. See docs/LOCAL_SETUP.md.

Hardware follow-up 0.8.3: local status now separates verified files from decoded livery images and exposes provider data age and last-attempt success. A secondary DNS resolver (1.1.1.1) is used only when DHCP leaves the backup DNS empty; the router remains primary. Actual installed library images were decoded successfully on the host (1502 unique files). The 32 KiB data-worker stack correction is retained. Repeated physical provider updates are recorded in outputs/mini-livery-display-20261003. Missing aircraft/operator artwork remains missing; no generic airline image is substituted.

Mini statistics now presents NOW and TODAY together, with current highest altitude (m), fastest speed (km/h), current unique types and PlaneSlate type names. Missing telemetry remains unavailable, not zero. Radar and Track use a muted map palette with larger outlined heading markers; local livery colors remain unchanged.

Quick Settings now offers Metric/Imperial units, separate Knots/System speed, and a Location QR shortcut to the local web page. Online QR uses the current LAN IP, with same-Wi-Fi instructions; initial setup retains the access-point URL. Location-only saves preserve the current Wi-Fi connection. Airport labels omit Airport/International Airport suffixes, wrap at word boundaries, and render Latin Unicode accents and punctuation. Radar uses a north compass without title/radius/range rings; attribution remains readable at the lower edge.

Screen Orientation in Quick Settings and the WebUI supports 0/90/180/270 degrees clockwise. Orientation is stored atomically with existing settings; older settings default to zero. The final square framebuffer is rotated in place without another frame allocation, and raw touch coordinates use the inverse transform before gesture detection. Auto Rotate controls page changes independently, with separate screen choices and durations for Local and tracking in the WebUI. All render paths, including setup, menus and the tracking keyboard, share this orientation.

## Radar and Special Aircraft development

The unreleased eight-category radar, catalog assignment imports, weighted interests, Watchlist and Mini two-page Special Aircraft changes are documented in [RADAR_SELECTION.md](../docs/RADAR_SELECTION.md). That report includes the supplied-workbook assignments, real software-rendered previews, build/test evidence and pending online migration/deployment steps.

Aircraft-specific radar artwork and fallback behavior: [Aircraft symbols](docs/AIRCRAFT_SYMBOLS.md). Third-party artwork sources and GPL-3.0 notices: [AircraftShapesSVG attribution](data/aircraft-shapes/NOTICE.txt).
