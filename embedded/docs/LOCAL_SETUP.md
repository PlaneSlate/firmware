# Local setup stage

This stage connects setup to firmware startup. It does not complete the display product. Both builds use the shared portable controller and API in `lib/setup`; Arduino/ESP networking is confined to `src/esp_setup.cpp`. Raspberry provisioning was inspected for its save-before-connect and secret-free-status behavior; none of its files were changed.

## Device behavior

System provides one **Update Liveries & Catalogs** card with a manual check, exact per-installed-version change counts (when available), download size and one paired install. One saved automatic switch controls daily content updates. Firmware remains in its own manual card. The common update mechanism was released in firmware 0.9.13; this five-tab WebUI refactor has local build/browser validation and was flashed to the connected Mini on 2026-10-11. Written hashes and saved settings were verified, and the rebooted application recognized its SD card. This refactor has not been published as a new online release or flashed to Micro.


The WebUI uses five tabs in this order: **Location → Aircraft → Display → Connection → System**.
Location also provides **Use current location**: after browser permission it fills a
draft with coordinates and suggests the browser timezone, while retaining manual
timezone overrides. Save is still required. Browser geolocation requires HTTPS or
localhost; ordinary device HTTP addresses use the existing offline search/manual
coordinates instead. No online geocoding dependency is added.
They share one settings form; changing tabs preserves unsaved inputs. Location
contains offline place/airport search, coordinates, timezone and radar radius. Aircraft
contains Local/Track a Flight (with flight number), selection, Special Aircraft, My Interests
and Look Outside. Display contains language, units, speed units, brightness, map appearance,
Screen Orientation and Auto Rotate. Connection contains Wi-Fi, provider and copyable local URLs.
System contains device information, updates, voluntary reporting and collapsed diagnostics/maintenance.
The sticky Save Bar appears only for changed or unconfirmed settings. Returning to the
original values clears it. One validated POST saves all tabs; failed responses retain the draft,
and a pending request blocks duplicate submission. Local and tracking each have three screen
choices with independent 1–120 second durations. Each mode must retain at least
one enabled screen. These choices affect automatic rotation only; touch navigation
still reaches every screen and pauses rotation for 30 seconds. Older settings
retain their Local durations and default to all screens enabled. Display settings
take effect without reconnecting unchanged Wi-Fi. Mode changes from device touch
are saved as well, so reopening the WebUI shows the current mode.

With no saved network, startup opens the open `PLANESLATE-Setup` hotspot. Corrupt settings also open setup, but saving over unreadable records is blocked until an explicit settings reset. With a saved network, startup first attempts a station connection. A 45-second unsuccessful attempt exposes setup; retries happen at one-minute intervals without erasing credentials. New settings are committed before any connection attempt and radio changes are deferred so the HTTP acknowledgement can leave first.

An existing setup hotspot stays up during connection attempts. After a successful connection with an assigned IP, it stays available for a one-minute grace period, then closes. A later connection loss retries and restores setup if connection recovery fails. An AP start failure reports a network error and retries; it never claims an AP exists when creation failed. These state transitions have deterministic host tests. Real phone reconnection/channel-switch behavior still requires boards.

The local page is available through `http://planeslate-mini.local/` or `http://planeslate-micro.local/`, with `http://192.168.4.1/` while the setup hotspot is active and the assigned LAN address once connected. Wildcard AP DNS and mDNS are included. Captive-portal probes redirect to the setup address, but mobile OS captive-portal detection varies and is not a substitute for the explicit URL/QR instructions. No Internet dependency is required to load the page or search for a location. See [local hostnames](../../docs/LOCAL_HOSTNAMES.md) for persistent conflict handling, custom names and permanent NFC aliases.

The QR encoder uses pinned MIT-licensed Nayuki code, generates `http://192.168.4.1/` for AP onboarding and includes the standard quiet zone. Panel and WebUI expose the setup instructions. Join the setup hotspot before scanning this QR. For NFC stickers use the separate permanent NFC URL in the WebUI.

## Small Web UI

The page handles Wi-Fi name/password, offline city search, manual coordinates, timezone, current provider information, diagnostics, restart and factory reset of device settings. ADS-B.lol is currently the only implemented provider and needs no credentials. The page does not offer nonfunctional alternative providers, remote rendering or a hardware/profile selector. Future credentialed providers can extend the shared provider interface and schema when actually implemented.

Blank password means retain the saved password only for the same SSID. Changing SSID requires a new password or explicit open-network selection. The page never reads back a password, and clears the entered value after saving. Password lengths/PSK format, byte-length bounds, coordinates, timezone name/rule pairing and unknown fields are checked on the device. Schema 1 settings migrate in memory without losing pre-existing options; schema 2 adds location and timezone information. Saving setup preserves brightness, radar radius and the other existing device options.

Restart and reset are POST actions with confirmation in the UI and a delay before restart. Reset removes both saved settings slots. **It does not erase the SD library or daily statistics on the card**, as stated in the UI. Full SD-backed personal-data cleanup needs integration with the pending SD driver. SD/livery diagnostics currently say the board SD driver is not connected; no working card or installed library is fabricated.

## Offline location and time

`tools/build_setup_assets.py` derives the catalog from the existing `assets/geodata/cities500.zip`, leaving it untouched. The catalog contains 235,684 places, with names, country codes, coordinates and timezone identifiers. The approximately 3.1 MB gzip asset is embedded in flash and sent in small chunks. It is decompressed/searched in the phone/computer browser, never loaded as a full document into the ESP heap. The search loads only when requested. Manual coordinates cover absent/renamed places. GeoNames CC BY 4.0 attribution is visible in the page and recorded with source hashes.

The exporter derives 395 timezone choices from the installed Python `tzdata` package and records its version. It preserves explicit IANA UTC-offset transitions from 2020 onward plus each zone's preceding transition, as well as the recurring POSIX footer. The runtime uses explicit offsets inside that interval and the footer beyond it. This handles irregular changes such as Morocco's Ramadan suspension, which a single recurring rule misses. Generated transition order and boundaries are tested, including representative irregular offsets. Firmware data should be regenerated when timezone laws change; future changes cannot be predicted from a pinned dataset.

The SDK requests time from `pool.ntp.org` and `time.cloudflare.com` after a connection. Local timezone application updates when the UTC second or selected timezone changes, including after clock correction. A valid UTC clock is still required before the later TODAY worker records a local day or HTTPS flight requests proceed. No browser geolocation permission or remote geocoder is used.

## HTTP and network boundary

The custom small HTTP parser bounds headers to 4 KiB, JSON bodies to 4 KiB, header count to 24, and request targets to 256 bytes. It rejects ambiguous duplicate headers, chunked requests, control characters and pipelined trailing data. The JSON allocator is bounded and trailing garbage is rejected. The board adapter serves one client at a time, sends at most 4 KiB of body per loop using nonblocking socket sends, and closes inactive/overlong requests. The large catalog remains a flash pointer, not a heap copy. Throughput and responsiveness need physical measurement.

Mutations require same-origin JSON requests and an unpredictable per-boot request key. Host validation rejects DNS-rebinding names. Responses disable caching and cross-origin embedding and restrict scripts/assets to the device. There are no accounts, activation keys, persistent analytics identifiers or cloud registration tokens; the request key is only a local browser CSRF measure. The UI and DNS operate on the local network and open setup AP; this is a trusted-local-network management interface, not an Internet-facing authenticated service. No port forwarding or remote access is configured.

Micro uses Arduino's S3 Wi-Fi support. Mini uses the pinned Arduino P4 ESP-Hosted/C6 transport. The SDK configuration includes SoftAP support, and the official [Waveshare Arduino Wi-Fi example](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-XC/blob/main/examples/arduino/examples/05_GFX_ESPWiFiAnalyzer/05_GFX_ESPWiFiAnalyzer.ino) also uses the standard WiFi interface. The current variant declares SDIO CLK18/CMD19/D0–D3 14–17/reset54. This stage does not establish that a shipped C6 companion image matches the host protocol; the installed firmware, AP/STA operation and exact board/silicon compatibility must be checked physically. The existing pre-revision-300 Mini compile profile remains unconfirmed for a physical unit. No board has been flashed.

## Validation and preview

Run the normal native suite, which now includes `setup_tests`, both firmware builds and Raspberry regression checks. The source guard verifies QR dependency hashes and all offline asset provenance hashes. Rebuild assets with the repository validation Python environment (it supplies `tzdata`):

```powershell
.venv-validation/Scripts/python.exe embedded/tools/build_setup_assets.py
python embedded/tools/check_sources.py
python embedded/tools/test_native.py --compiler <compiler>
python embedded/tools/setup_preview.py --native embedded/build/native/setup_tests.exe
```

The preview binds only to `127.0.0.1:8765` and uses the actual C++ API/controller, an isolated temporary settings directory and a simulated radio. It changes neither the computer's Wi-Fi nor any real device. It visibly identifies itself as a simulation. Desktop and phone-width browser checks cover city search, timezone selection, a settings save, connection status, password masking after reload and horizontal overflow. Preview restart/reset do not restart the host computer. The native test cases cover bad requests, cross-origin/host rejection, failed storage, old-schema migration, connection timeout/recovery, AP startup failure and reset handling.

Next: SD initialization and a data worker connecting provider results, current-day statistics and local artwork to the domain; then LCD/touch drivers and separate compact/large rendering. Setup page tests and successful cross-compilation do not validate physical networking, display or storage.


## Hardware feedback update: 0.8.1

First join PLANESLATE-Setup on the phone. The display and setup SVG QR encode http://192.168.4.1/ and explicitly say to scan after joining. This local AP address works before home-network credentials are entered. Product-specific mDNS addresses are available after joining the home network; onboarding does not depend on mDNS. The old shared planeslate.local name is no longer advertised.

The Web UI starts a nearby-network search automatically and offers a selectable list with signal quality and open/secured labels. A Search again button retries; manual SSID entry remains for hidden networks or scan failures. Results never overwrite a manually entered/saved SSID until a network is selected. Network names are rendered as text. Selecting another network clears an unsaved password.

The existing protected POST API exposes /api/wifi-scan with a boolean start field. The ESP adapter uses asynchronous radio scans without stopping the setup AP, coalesces running requests, caches results with a 15-second start interval and releases driver result buffers. At most 32 driver entries are considered; hidden/invalid/setup SSIDs are excluded, duplicate SSIDs retain the strongest result and at most 32 choices are returned. No network list is persisted or sent to a server. The current scan/connection coordination is described below. Phone usability requires physical confirmation.


### Scan diagnostics correction (0.8.2)

The ESP adapter now starts the IDF scan directly and uses the scan-done event only to record completion atomically. It reads the bounded list of at most 32 radio records from the main task and checks both count and record-fetch errors explicitly. This avoids the Arduino convenience wrapper collapsing some result-read errors into a zero count. Active scan dwell is 100–300 ms per channel. Timeout is 30 seconds. All error states include a message for the Web UI; an empty successful scan stays distinct from a failed one. The AP remains active.

USB serial command `s` requests the same scan through provisioning; `n` reports connection state. Its log includes start/error codes and event/RPC/visible network counts, never SSIDs or passwords. The controller polls an outstanding scan even if the browser closes. C6 firmware is unchanged.


Physical diagnosis on 2026-10-03 returned ESP_ERR_WIFI_STATE when provisioning already reported setup: the radio was still attempting the saved connection. Provisioning now cancels timed-out attempts; Arduino automatic reconnect is disabled because the controller owns retry timing. User-requested offline scans cancel a pending connection and defer automatic retries for 60 seconds. Active scans finish before queued connections start; online scans retain the existing connection. Tests cover timeout cancellation, scan priority, queued connection deferral and preserving online state. Mini USB serial uses the native USB-Serial/JTAG interface (ARDUINO_USB_MODE=1).

After the correction was flashed and verified, the connected Mini returned ESP_OK, 7 radio records and 3 visible unique network names. This validates scanning on this board; phone dropdown and home-network association remain to be confirmed.

### Airport symbol categories

In Radar settings, enabling **Show Airport Symbols** reveals seven independent choices: large airports, medium airports, small airfields, heliports, seaplane bases, balloonports and closed airports. Save settings to apply. Airport symbols start enabled, with only Large and Medium airports selected. Existing category selections are retained. Turning symbols off hides the choices without clearing them; choosing none is also valid. The selection is stored locally and restored after restart. Deselected categories are excluded before the nearest-32 airport limit, are not drawn and cannot open airport details when tapped.

## Own ADS-B receiver

Connection → ADS-B source offers External sources (existing default), Only own
ADS-B receiver, and Hybrid: own receiver + external sources. For either receiver
mode enter the full PiAware/dump1090-fa or readsb aircraft.json URL, for example
`http://192.168.1.50/skyaware/data/aircraft.json` or
`http://192.168.1.50:8080/data/aircraft.json`, then save. Reserve the Pi address in
the router; both devices must be reachable on the same network. HTTP is supported
for the receiver; HTTPS requires a trusted certificate. URLs with credentials,
query strings, fragments, or redirects are unsupported. No router port forwarding
is needed. The address is saved locally and visible in the owner's settings.

Only own receiver makes no external aircraft queries, including tracking searches.
Hybrid queries the configured receiver and the existing ADSB.lol/adsb.fi fallback
chain, deduplicates by ICAO24 and gives own dynamic observations priority. Missing
registration/type may be supplemented by the external duplicate. External aircraft
are added within the requested area; normal visible-radius and ground filters
still apply. Own observations have priority even at the combined capacity limit.
If one source fails, Hybrid uses the successful source; the active source label
reflects the sources that returned data. A valid empty receiver snapshot is not an
error. If both fail, normal delayed/stale handling applies. Receiver-only mode never
falls back to an external aircraft source. Changing source or URL invalidates the
previous observation context and restarts tracking acquisition.

Receiver JSON must include `now` (Unix seconds) and `aircraft`. Snapshots more than
60 seconds old or ahead of device time are rejected. Rows need a valid ICAO24,
position, message age (`seen`) and position age (`seen_pos`), each age at most 30
seconds after accounting for snapshot age. Response size and aircraft count remain
bounded by the firmware limits. Own/Hybrid traffic polls every 1 second (soft
real-time, plus HTTP/processing time); external-only traffic retains 30 seconds.
Hybrid external lookups run asynchronously and use a separate 30-second cache per
query. Cached external ages advance normally and snapshots expire after 60 seconds;
reusing the cache never makes old positions fresh. Sleeping and receiver failures
retain bounded backoff. The own HTTP lane runs separately from external HTTPS;
HTTPS receiver URLs share the HTTPS lane to avoid concurrent TLS allocations.
Local observations also refresh during ordinary map/route network waits, including
panned radar views. Neither the external 30-second gate nor its HTTP timeout is a
position-refresh gate for the normal local HTTP receiver.

SkyAware metadata is optional: for URLs ending in `/data/aircraft.json`, PlaneSlate
reads the same server's sibling `/db/<HEX-prefix>.json` files, following bounded
`children` entries and uppercase hex keys. It fills only missing registration/type
fields, never overwrites live positions or explicit feed metadata, and then uses
the existing catalog/livery resolution. Two block requests per pass and a bounded
128-identity cache keep memory/network work finite. Positive metadata lasts six
hours; absent/failed database lookups retry after five minutes. Changing receiver
mode or URL clears both receiver metadata and hybrid external caches. Missing,
malformed, oversized or unreachable metadata does not fail the aircraft feed.
Compatible readsb/dump1090 feeds with `r`/`t` fields need no SkyAware database;
other metadata database formats are not automatically decoded.
SD metadata can supply static identity; routes, maps, weather, content updates and
other enabled online features may still use the Internet in receiver-only mode.
The Pi supplies observations; rendering and selection continue on the ESP32.


### Persistent map cache

OpenStreetMap and the selectable CARTO styles Voyager, Positron and Dark Matter
reuse downloaded tiles on SD in `planeslate/map-cache`. Position and Proximity
use the same cache at their required zoom levels. Only displayed viewports are
requested; this is not a region bulk download. CARTO records include creation
and expiry times and are isolated by style and a hash of the configured key.
No API key is stored in tile filenames or tile records. Fresh, validated SD
tiles can render without network permission or HTTP requests after restart,
once system time is available. Missing tiles load with the existing one-request
budget; failed SD writes still allow the fresh image and bounded RAM cache.

Provider HTTP cache headers and Age are respected, capped at seven days.
Expired, malformed or checksum-damaged entries are rejected. CARTO storage is
limited to 128 tile records, with old records evicted when full. OSM retains its
existing separate demand-only cache and retention rules. Diagnostic status
fields `map_sd_cache_hits` and `map_sd_cache_writes` count CARTO SD activity.

CARTO route-detail frames apply a display-only tone curve to increase contrast:
light map tiles darken intermediate tones, dark tiles lift them. Original SD/RAM
PNG tiles remain unchanged. Position and Proximity retain the provider colors;
partial route frames never apply the curve twice.


Hybrid aircraft show the origin of their position (own receiver or external).
Supplementary aircraft metadata never changes this provenance. The last composed
Proximity frame survives closing/reopening the same aircraft's details; a source,
location or aircraft change invalidates the appropriate map. CARTO route maps in
the light theme preserve their tile colors instead of applying the previous
near-white compression.

Livery indexes up to 8 MiB / 32768 rows support a bounded in-memory row directory.
Small indexes retain text; larger indexes retain offsets, types and SHA-256 row
hashes. After the initial full validation only matching rows are read, and their
hashes are checked. Statistics logos use the verified operator ICAO rather than
the catalog's stable identity string. UI health consumers read a locked published
snapshot. Shared catalog identities keep their reference-count blocks in internal
RAM. Plus samples GT911 touch on a dedicated task and replays buffered input with
its original timestamps while rendering remains on the UI task.

Selected-aircraft liveries are prepared immediately after fresh traffic, and
published before statistics, secondary aircraft previews or map work. Closing
the statistics page stops its foreground preview request. Background prefetch
remains separate from the selected-aircraft preparation callback.
