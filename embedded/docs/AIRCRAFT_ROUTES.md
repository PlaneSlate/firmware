# Aircraft routes — development 0.7.1

## Route plausibility (Micro and Mini)

Local Traffic, Track a Flight and Route Overview share `route_plausible`.
An observed position farther from the finite great-circle route than 12% of
its length (minimum 100 km, maximum 600 km) suppresses that route. Distance
to the finite arc includes overshooting either endpoint. A ground track more
than 120 degrees away from the bearing to destination also suppresses it,
but only at 180 knots or faster and at least 150 km from both airports.
Terminal manoeuvres, ground movement and missing/invalid course evidence
therefore do not trigger the direction rule. Missing position is inconclusive.

Only route presentation is suppressed: aircraft discovery, selection, telemetry
and tracking continue. Rejected routes remain in the bounded provider cache and
are re-evaluated as observations change without extra HTTP requests. Route maps,
progress and tracking-detail airport fallbacks must not expose a rejected route.
Checks include the synthetic Doha–Melbourne/Reykjavik mismatch, opposite track,
terminal and slow movement, missing fields, dateline crossing, cached recovery
and both supported layouts. Physical device verification remains separate.

Micro's Local Traffic Aircraft screen shows a compact origin → destination pair below distance and altitude. Mini adds an airport-to-airport line, a direction arrow, a progress aircraft and percentage between the livery and telemetry. Remaining telemetry and the three page indicators stay visible.

The direct ADSBdb route adapter is reused for the selected Local Traffic callsign. It runs on the existing data worker, with a separate bounded in-memory cache, a 30-minute cache lifetime and existing request/error backoff. Only the selected aircraft is enriched, not the entire nearby population. Local enrichment pauses while asleep, offline or waiting for secure network time. No new server, persistent flight history, or livery-network dependency is introduced.

IATA airport codes are preferred; missing IATA codes fall back to verified ICAO codes. Missing routes show `--` endpoints; Mini additionally says `Route unavailable`. A known route without a valid aircraft position shows no progress aircraft or percentage. Changing aircraft/callsign clears the previous route before lookup. The renderer also checks the selected aircraft identity before using a worker route.

`route_progress` ports the distance ratio from Raspberry's `RouteEnricher._apply`: great-circle distance from origin to current position divided by origin-to-destination distance, clamped to 0–1. This is a geographic estimate, not timetable progress or a reconstruction of the flown path. Invalid coordinates and coincident endpoints yield no progress. The existing Raspberry implementation and files remain untouched.

The Mini aircraft's centre corresponds to 0% at the departure endpoint and 100% at arrival. The route line is highlighted up to this point. The preview's ZRH–FRA flight and 41% position are synthetic layout examples; actual devices depend on available provider route data. Tracking screens are unchanged by this layout request.

Validation covers start/midpoint/end/overshoot, missing positions, zero-distance routes and dateline crossing; provider IATA parsing, cache and selected-route lifecycle; and both layout framebuffers. Both complete firmware builds and Raspberry regressions are required. Physical hardware testing remains pending.
