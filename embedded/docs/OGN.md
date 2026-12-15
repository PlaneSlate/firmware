# FLARM and Open Glider Network

In the local WebUI, open Flight data and select ADS-B, FLARM or Both. Each
enabled source has its own External sources, Own receiver and Hybrid setting.
Both lets you choose the preferred source for a recent position and whether to
merge matching contacts. Existing installations keep their ADS-B and OGN settings.

The FLARM tracking radius defines the APRS subscription around the configured
home location and limits local FLARM contacts. The PlaneSlate display range
also limits the nearby views.

| FLARM receiver | Address in the WebUI |
| --- | --- |
| FLARM Hub REST API | Base URL, for example `http://flarm-hub.local` |
| FLARM NMEA TCP | Receiver address and port, for example `flarm.local:2000` |
| FLARM NMEA UDP | PlaneSlate listening port. Configure the receiver to send to that port on PlaneSlate. |
| Local OGN APRS TCP | Address and port of the receiver's raw APRS stream |

Hub support uses the [FLARM Hub REST API v1.85](https://www.flarm.com/wp-content/uploads/2026/09/FTD-068-Hub-REST-API-v1.85.html)
navigation and aircraft endpoints. NMEA support uses GGA or RMC for the GPS
fix, PFLAU for receiver status, and PFLAA for contacts. Local contacts use the
receiver's current GPS fix to resolve relative positions. Refer to the
[FLARM Data Port protocol](https://www.flarm.com/wp-content/uploads/2024/04/FTD-012-Data-Port-Interface-Control-Document-ICD.pdf).

Compatible [Stratux builds](https://github.com/stratux/stratux/blob/master/docs/integration/README.md)
can use the NMEA adapter if they output both a GPS fix and PFLAA contacts.
The Stratux traffic WebSocket is a separate interface. A readsb bridge can
continue using ADS-B JSON mode if it exposes a compatible `aircraft.json`.
PlaneSlate keeps the message type as supplied by the receiver. A bridge
that emits a generic readsb message type may omit the original radio protocol.

A dedicated task opens a receive-only TCP subscription to the optional public
`aprs.glidernet.org:14580` server. It assembles bounded lines, checks login
and traffic separately, and retries with exponential backoff. The same task
streams the official HTTPS device directory into a bounded PSRAM index. A
fully validated replacement becomes active at once. The refresh interval is
12 hours and a directory expires after 24 hours. No directory is bundled or
written to disk. During the first download and after expiry, ADS-B continues.

PlaneSlate checks each contact against the current device directory and the
configured radius. FLARM contacts without a directory entry appear anonymously,
as described by [OGN](https://wiki.glidernet.org/opt-in-opt-out). A tracking opt-out in the directory or the packet
suppresses the contact. Anonymous contacts use an opaque session key and
show their live position and category without identifying metadata.
The merger requires an OGN ICAO namespace, permission to identify,
and an exact ICAO24 match. Conflicting registrations remain separate.
The preferred source supplies the position while its fix is fresh. A fresh
position from the other source can replace a stale fix. APRS positions received without the documented UTC format or
with a privacy flag set are excluded. The APRS geoid height is treated as
geometric feet. Speed stays in knots and climb rate in feet per minute.

## Retention

Positions use the existing five-minute RAM trails. Local FLARM Hub and NMEA
sightings remain in RAM. On SD, the current day
stores at most 512 identified, permitted sighting keys and timestamps in
`ogn-today`. It contains no coordinates, callsigns, registrations or
movement history. Anonymous sightings contribute to today's RAM total.
On restart, the saved identified observations are restored only after a
successful current permission lookup. Older local-day files are purged when
the clock and SD are available. Records older than 24 hours are excluded.
OGN positions are excluded from the existing SD traffic history, reporting
and long-term logbook paths.

Attribution and terms: [Open Glider Network data usage](https://www.glidernet.org/ogn-data-usage/)
and [OGN APRS protocol](https://github.com/glidernet/ogn-aprs-protocol).
Data is provided under ODbL. This is an observational display.

## Device verification

On each device, use a build with settings preserved. Verify that ADS-B still
updates with OGN off. Enable OGN and check the connection and directory status
in System Health. With live traffic available, compare Radar, Nearby, source
details, Today and, where present, Sky View. Check the Glider symbol, reboot
to check today's saved totals, and toggle OGN off. Verify that ADS-B and touch
continue during an OGN outage and that no previous-day OGN data is offered.

## Files

- New protocol and device integration: `lib/services/include/planeslate/ogn.hpp`,
  `lib/services/src/ogn.cpp`, `include/esp_ogn.hpp` and `src/esp_ogn.cpp`.
- Shared data and rendering: `domain.hpp`, `domain.cpp`, `radar_symbol.cpp`,
  `live_data.hpp`, `live_data.cpp`, `esp_live.cpp`, `aircraft_interest.cpp`,
  `aircraft_details.cpp`, `aircraft_trails.hpp`, `aircraft_trails.cpp`,
  `catalog_library.cpp`, `statistics_browser.cpp`, `ui.hpp`, `ui.cpp`,
  `aircraft_details_ui.cpp`, `round_render.inc.hpp`, `plus_details.inc.hpp`,
  `plus_dashboard.inc.hpp`, `plus_extra_screens.inc.hpp`, `trail_render.cpp`
  and `esp_ui.cpp`.
- Setup and diagnostics: `services.hpp`, `storage.cpp`, `setup.hpp`,
  `setup.cpp`, `system_health.hpp`, `system_health.cpp`, WebUI
  `index.html`, `app.js`, `health-ui.js` and their generated assets and
  provenance.
- Tests: new `tests/ogn_cases.hpp` and the existing
  `tests/services_tests.cpp` and `tests/details_ui_tests.cpp` runners.
