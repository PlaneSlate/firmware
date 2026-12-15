# Offline place search and timezone suggestions

## Current implementation — 14 October 2026

Both the native WebUI and the installer first search Photon from the browser.
Only the typed query is sent, without device coordinates, credentials or referrer.
Requests wait for 400 ms of typing inactivity, have a 3.5-second timeout, are
limited to one outgoing request per second per search instance and cache 32
successful queries. Network errors, malformed/empty results and timeouts fall
back to the existing local lookup. A failure pauses online requests for 30 seconds.
Exact IATA/ICAO codes use the local airport catalog first. Source links are visible.

The browser computes a **suggested**, approximate IANA timezone using the pinned
CC0 `@photostructure/tz-lookup` source in `web/vendor/`. Manual timezone choices
are retained; unsupported suggestions require manual selection. Rules for daylight
saving remain the existing local settings/timezone implementation. No timezone
API, additional device TLS connection or device-side geometry lookup is needed.

The airport gzip remains embedded. The 3,128,968-byte city gzip and the former
Mini-only index are no longer embedded. New catalog packages include the city
file as an optional, checksum-bound ninth file and declare `catalog_reader: 2`.
Updated firmware accepts old eight-file packages (`catalog_reader: 1`) and the
new extension. Older firmware rejects reader 2. The existing Content transaction
installs and verifies the city file with the catalog before activation; there is
no separate unchecked database download. New SD fallback uses a 16 KiB input
buffer and the existing incremental gzip engine, not a multi-megabyte RAM cache.

**Delivery:** Firmware 0.9.36 (sequence 28) and Content 1.0.21 (sequence 6)
are published. The Micro was flashed and the new Content package was installed,
verified and activated on its SD card. Devices with Content 1.0.20 need the new
Content package before their city fallback is available with this firmware.
Airport lookup and manual coordinates remain available without it. The installer keeps
its existing website-hosted local city data as its offline fallback. New SD-stream
results are covered by native equivalence/error tests; physical SD timings remain
to be measured: local airport requests timed out during the Wi-Fi investigation.
The previous cache benchmark is not evidence of SD-stream timing. Native checks
alone do not establish the interactive timing on a real device.

## Historical implementation (before the hybrid search)

Place and airport databases are embedded in both firmware images and are installed
when flashed. Previously the first WebUI search transferred and parsed the complete
3.6 MB gzip catalogs in the browser. The WebUI now uses authenticated local
`POST /api/places` and receives at most 20 matching rows. No online place service,
SD preparation or separate database download is needed.

The device searches the existing flash gzip data incrementally. It reuses the
pinned PNGdec inflater with caller-owned state and a 32 KiB sliding window, rather
than allocating the full expanded database. Each setup tick processes approximately
20 ms of work before returning to touch, USB and networking. Periodic framebuffer
redraws are deferred while a place query is pending; user-triggered redraws remain
available. A single bounded folding buffer is reused across candidate rows, rather
than allocating a new string for each of the 235,684 bundled city rows. Search supports
multiple words, Unicode names with accent folding, country, airport names, IATA and
ICAO. It validates the Host, Origin, request nonce, content type and a bounded query
through the existing SetupApi. Cancelled connections release the search buffers.
The browser aborts outdated searches and ignores stale replies.
Exact airport-code matches finish after the airport catalog and skip the city
catalog; normal ASCII characters use a direct comparison/folding path.

Selecting a place suggests its bundled GeoNames IANA timezone. Airport suggestions
use the closest bundled place in the same country within 50 km, or the sole
represented timezone for that country. These are suggestions, especially near
timezone boundaries. Where no suggestion exists, explicit selection remains
required. Users can override the timezone; a manual selection is preserved when
another location is selected, and clearing it restores automatic suggestions.
The normal settings-save path persists the timezone and handles daylight saving.

`tools/prepare_place_search.py` regenerates the folding table and airport suggestions
from the already bundled data and records their provenance. Run it again after
regenerating either catalog, then `tools/build_setup_assets.py --web-only` to package
WebUI changes. The catalogs stay embedded through the existing PlatformIO assets.

Checks include native searches against both complete gzip databases, result limits,
Unicode names, incremental processing, cancellation, corrupt gzip, request validation,
Host/Origin/nonce authorization, WebUI selection, stale responses and manual timezone
overrides. Both production builds remain within their existing A/B partitions.
Native host timings are not physical device timings.

Physical Mini validation with firmware 0.9.11: flash hash verification, preserved
settings, USB health and SD mounting passed. Local HTTP searches returned ZRH in
1.094 s (83 bytes), LHR in 1.110 s (90 bytes), and Zürich CH in 2.359 s (1,402 bytes).
A deliberately nonexistent term required a full scan and took 16.546 s. Thus the
initial database transfer is removed, but exhaustive searches are not instant.
Micro has build/native validation only; no physical Micro flash was performed.

Follow-up measured on Mini 0.9.19: `roggwi` took 19.531 seconds and returned both
Roggwil entries; `zrh` took 2.844 seconds. These measurements confirm device-side
scan latency, not an initial database download. The above scheduling/buffer
optimization is installed as unpublished candidate 0.9.20 (sequence 12) on Mini.
Written flash segment hashes and preserved NVS were verified; restarted USB
health confirms SD and unchanged Content 1.0.18. Comparative local HTTP timings:

| Query | 0.9.19 | Candidate 0.9.20 | Matches |
| --- | ---: | ---: | ---: |
| roggwi | 19.531 s | 6.188 s | 2 |
| zrh | 2.844 s | 0.859 s | 1 |
| impossibleplace123 | not measured in this baseline | 5.703 s | 0 |

This is about a threefold improvement for the two repeated queries, not instant
autocomplete. Rare/nonexistent place terms still scan the complete flash data.
The HTTP requests were measured on actual Mini hardware; simultaneous physical
touch responsiveness during a search was not validated. Micro has build/native
validation only. Both production builds passed source/assets/OTA guards (Micro
6,515,872 / 6,553,600 bytes; Mini 6,751,056 / 13,107,200 bytes), with 21,578 native
checks including real full-database Roggwil, Unicode, cancellation, validation
and authorization cases. Evidence and immutable candidate files are in
`work/location-search/`. No public 0.9.20 release has been created.

Changed files: `lib/setup/src/place_search.cpp`, `src/esp_setup.cpp`,
`include/esp_setup.hpp`, `src/esp_ui.cpp`, the firmware identity header and
`tests/setup_tests.cpp`. No database rows, timezone behavior or request security
were changed.

## Prepared Mini index

Candidate 0.9.21 adds a build-time sorted search index. Run
`tools/build_place_index.py` after updating either bundled place catalog. The
generator preserves the original JSON rows, folds searchable fields once, adds
airport-code keys, and records SHA-256 provenance. The setup asset check rejects
an index generated from different catalogs.

Mini embeds the 3,095,916-byte compressed index and prepares the index and both
expanded catalogs incrementally in PSRAM at boot. The prepared data uses
21,358,543 bytes. Allocation requires at least 26 MiB free PSRAM; allocation,
gzip, bounds, sorted-key or source-digest failure retains streaming search.
Micro keeps streaming search and does not embed this index. Queries arriving
during warm-up wait for preparation. Touch, USB and network processing continue
between work slices; periodic display redraws are deferred during preparation.

Airport codes use a binary-search range, name prefixes precede substring matches,
and at most 20 original rows are returned. A bounded last-query cache permits
safe narrowing only after an exhaustive result with fewer than 20 matches.
Neither truncated results nor airport-code shortcuts can exclude valid matches
from a later narrowed query. Request authorization and timezone behavior remain
unchanged.

Physical Mini candidate 0.9.21 reported `place_search_mode=indexed` and the exact
21,358,543-byte allocation. Local HTTP measurements after preparation:

| Query | Time | Matches |
| --- | ---: | ---: |
| roggwi | 0.703 s | 2 |
| roggwil ch (cached narrowing) | 0.063 s | 2 |
| zrh | 0.047 s | 1 |
| Zürich CH | 0.047 s | 20 |
| impossibleplace123 | 0.921 s | 0 |

`roggwi` is approximately 28 times faster than the 0.9.19 baseline. These are
warm-device HTTP timings; browser debounce and boot preparation are additional.
Cold boot preparation duration and physical touch response during a query were
not measured. All 25,454 native checks and both product builds passed. Flash
hashes, unchanged NVS, SD mounting and Content 1.0.18 were verified. Immutable
candidate artifacts and measurement evidence are in `work/location-index/`.
No public 0.9.21 release was created.

Candidate 0.9.22 additionally preserves CARTO display colors. It is installed on
Mini with verified flash hashes, unchanged NVS, SD and Content 1.0.18. Repeated
HTTP measurements returned `roggwi` in 0.594 s, narrowed `roggwil ch` in 0.031 s,
`zrh` in 0.063 s and `impossibleplace123` in 0.546 s. Prepared index size and mode
were unchanged. The updated UI suite passed 477 checks; both production builds
passed (Micro OTA 6,524,080 bytes, Mini OTA 9,859,936 bytes). Neither 0.9.21 nor
0.9.22 has been publicly released; Micro remains unflashed.

Candidate 0.9.23 exposed a cold-boot failure in the original index checksum
verification: PicoSHA2 copies its entire process() input range into a vector
before hashing. Passing a complete compressed catalog could request several
additional megabytes and throw bad_alloc on Mini. A physical USB crash trace
resolved to PicoSHA2 process(), PlaceIndex::warm_step(), and tick_setup().

Candidate 0.9.24 verifies source digests incrementally, feeding at most 1 KiB to
PicoSHA2 per call and sharing the warm-up work budget. A native allocation
observer now limits transient C++ allocations during full-data index warm-up to
8 KiB; the updated setup suite passed 8,871 checks. Source digest verification,
gzip checks, prepared data size and streaming fallback remain intact.

0.9.24 is installed on Mini with verified flash hashes and unchanged NVS/SD
Content 1.0.18. After preparation the device was reachable over WLAN and reported
`indexed`, 21,358,543 prepared bytes and fresh traffic. A 25-second passive USB
observation showed no repeated boot or abort messages. Neither 0.9.23 nor
0.9.24 has been published. Micro remains build-tested only.


## 0.9.42: browser search and repaired SD fallback

Published firmware 0.9.42 (sequence 34) and installed it on Micro over WLAN.
Both product builds and 28,156 native checks pass, as do nine shared browser
search tests, the WebUI integration test, 25 installer checks and four release
pipeline tests. Mini was built but was not updated in this task.

The 3.5-second Photon timeout was shorter than measured successful replies
(Roggwil 4.651 seconds, New York 3.849 seconds). The budget is now 12 seconds;
transient failures no longer suppress online requests for the next 30 seconds.
Only HTTP 429 starts the rate-limit cooldown. Airport preflight is bounded,
obsolete queries cancel promptly and cannot replace newer results.

The WebUI downloads each local airport/city catalog once per open page and
searches it in the browser. The SD owner reads the city catalog into one temporary
PSRAM allocation, checks the complete length and SHA-256 and hands ownership to
HTTP. The buffer is freed on completion/disconnect. No file access is performed
by the HTTP task for this download. Allocation, truncation, extra data and digest
failure tests reject partial downloads. Normal host validation remains enforced.
The older streaming POST endpoints remain available but are no longer used by
the WebUI search; their old Micro timing was not resolved in this task.

Physical Micro results: 15,937 airports (495,855 compressed bytes) transferred
in 0.922 seconds; 235,684 cities (3,128,968 compressed bytes) transferred in
15.281 seconds. Both hashes exactly match the original compressed catalogs.
An untrusted Host is rejected with HTTP 403. A browser test using the actual
Micro SD catalog returned two Roggwil matches with Europe/Zurich after an initial
16.285-second load, New York in 14 milliseconds thereafter, and ZRH/LSZH in
1 millisecond. Offline cold load remains noticeable and happens again after
closing/reloading the page; it is not persistent browser storage. Online results
and timezone suggestions were confirmed in the actual Micro WebUI.

Evidence: `work/sd-place-speed/release-0.9.42/search-verification.json`,
`catalog-transfer-micro.json` and the firmware/native build receipts. Short device
checks confirm current traffic; this does not complete the long-term stability
acceptance or the remaining release-1.0 audit items.
