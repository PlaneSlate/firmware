# Interactive worldwide tracking — development 0.7.0

## Local update, 22 October 2026

The local, unpublished candidate adds altitude and speed to the tracking map,
using the configured units. Flight Info now includes flight number, airline,
callsign, type, registration, ICAO24 and phase; altitude, ground speed, ground
track, vertical rate, four-digit squawk and signal age; resolved origin and
destination, ideal total/remaining distance and progress. Unknown values remain
dashes. ETA and time remaining have no operational source and remain explicitly
unknown, rather than extrapolating an arrival promise from instantaneous speed.
Stale route metrics are not displayed as current.

Mini shows these fields together. Micro retains three rotation screens and
divides Flight Info into three readable sections (Flight, Live Data, Route).
Tap the labelled footer to cycle those sections; the page dots retain their
screen-navigation/clock meaning. Ordinary swipes keep existing navigation.
The section is remembered while switching screens and resets for a new requested
flight. Both sizes have local renderer coverage; physical touch/layout testing
is pending. The following sections describe the original development baseline.

## Operation

Long-press to open Quick Settings, then choose Track a flight. The dedicated keyboard supports A–Z, 0–9, erase, Track and Cancel. It accepts normalized flight numbers such as LX2806, up to eight characters. Text entry keeps navigation paused. Flight, Track and Flight Info retain three-dot navigation and the normal interaction pause. Quick Settings provides Stop tracking throughout an active session. Ambiguous results offer Select this aircraft and Next; a chosen identity is subsequently queried by HEX, independent of Local Traffic radius.

The existing portable tracking domain is now connected to the ESP data worker. Callsign/IATA–ICAO mapping, operational-callsign route search, identity lock, loss/reacquisition, sparse identity retention and landing behavior are reused. Three landing observations spanning two minutes confirm landing; a five-minute hold then returns to Local Traffic. Tracking observations never enter TODAY and no session history is persisted.

## Direct providers and limits

ADS-B.lol remains the live-position provider. ADSBdb route lookup uses https://api.adsbdb.com/v0/callsign/ directly, following the response structure already consumed by Raspberry's route_enricher.py. TLS uses the SDK trust bundle, a valid clock, bounded responses and no redirects. Nothing here depends on PlaneSlate Cloud.

Route replies have a 16 KiB body limit and 48 KiB JSON allocation budget. The queried identifier must match a returned callsign alias. Both endpoints need valid coordinates and four-character ICAO airport identities. ICAO comparison avoids mixing IATA/ICAO aliases. Successful and 404 results are cached in RAM for 30 minutes, with at most 1,024 entries; starting a new session clears the cache. Provider errors are not cached as absent routes and honor numeric Retry-After up to one hour.

At most four uncached route lookups run per pass. Unfinished route checks cannot commit a partial aircraft match. Cached checks allow subsequent passes to progress; budget-only passes retry after five seconds while awake. Other failures back off. Normal tracking polls every 30 seconds, sleeping every five minutes; waking brings the next poll forward. Existing position response limits remain 256 KiB / 256 aircraft. Dense airport route searches can exceed this limit and fail closed; additional provider/pagination work may be needed.

Session and choice revisions guard the worker boundary. The transport checks cancellation before each request; a request already in progress finishes or times out, and its result is discarded if the session changed. The UI never performs provider or card I/O. Local Traffic continues on the same worker, so lengthy network timeouts can delay its next refresh; the touch task remains independent.

## Liveries and display limits

Each session resolves its local manifest entry on the worker and retains the last validated livery handle through missing telemetry or card failures. New sessions clear it. The worker decodes bounded, hash-validated local PNG images and retains them for the session. Route-assisted matches preserve the verified airport pair, including through sparse HEX updates. Direct callsign matches still need general route enrichment, so unknown origin/destination remain dashes.

Track shows an aircraft-centered basemap with heading-oriented aircraft symbols and a RAM-only trail. Visible views demand-load OSM tiles into the SD cache; validated manual map packs remain a fallback. Tap the Track screen to cycle 25/100/500 km map spans. The 800-pixel Flight page includes additional registration information; compact content fits the 360-pixel circle. These are development layouts, not the finished visual treatment.

## Verification

Native tests cover route validation/cancellation/cache/budget, prevention of premature lock, polling, stale/reacquisition, sleep/wake, search replacement, candidate selection, retained livery handles, landing and automatic session completion. All keyboard keys are hit-tested on both layouts and framebuffer bounds are checked. Native previews use synthetic flight data, not a live flight or physical panel capture.

Both production identities must cross-compile and selected Raspberry regression tests must remain green. No Raspberry implementation, cloud deployment or billing configuration is changed. No board is available; no firmware is flashed, published or declared hardware validated.

## Next stages

Validate SD image/map rendering on physical boards; then complete reliable direct-match route enrichment and remaining settings. Firmware/livery update distribution and optional Missing Livery reporting remain separate planned stages.
