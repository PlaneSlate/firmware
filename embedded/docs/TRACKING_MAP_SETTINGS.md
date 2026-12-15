# Track a Flight map settings

Included in the combined clock/tracking release 0.9.64 / sequence 57, published
20 October 2026. Device installation and physical validation remain pending.

In WebUI, Aircraft → Mode → Track a Flight exposes a Tracking map fieldset:

- Tracking map radius (km): 1, 2, 5, 10, 20, 25, 30, 40, 50, 75 or 100;
  default 50 km. Stored independently of the home radar radius.
- Show other aircraft: off by default. Shows nearby airborne aircraft around
  the tracked aircraft, with the tracked marker drawn last. This does not add
  neighboring aircraft to the separate tracking history or TODAY statistics.

API/NVS fields are `tracking_radius_km` and `tracking_show_other_aircraft`.
Older settings without either field use 50 km / false. Invalid radii and
non-boolean toggle values are rejected without saving. Existing atomic NVS
storage handles the new fields; no SD content or credentials are modified.

The map span is twice the chosen radius. The on-screen distance now describes
radius instead of full map width. Starting another tracking session restores
the configured radius. Tapping the map cycles temporary radii 10/25/50/100 km;
it does not overwrite the saved setting. A WebUI radius change takes effect
within the current session without stopping the tracked flight.

Optional surroundings are requested only with a visible tracking map, fresh
tracked position, valid network time, online connection and no display sleep.
Successful refreshes have an independent 30-second cadence; moving the map
center or rotating away/back cannot bypass that cadence. Radius/toggle/session
changes reset that optional view. Provider Retry-After and bounded exponential
failure backoff apply. Existing response-size and 256-aircraft parser limits
remain unchanged. Old neighbors expire after 90 seconds; stale/unlocked/landed
tracking clears the optional population. The tracked aircraft is excluded from
that population so its current marker is never duplicated.

An immutable shared population crosses worker/render snapshots; render snapshots
do not copy the full neighbor list. Request-context comparisons include the
toggle and radius; obsolete responses cannot overwrite a replacement context.
Settings switching off the population immediately hides it during worker I/O.
The existing radar map style/key, units, model symbol fallback and track-history
settings continue to apply. Optional neighbors do not receive separate trails.

Validation covers API/store roundtrip, legacy defaults, invalid input, radius
independence, demand-only fetches, cadence/backoff, radius changes, stale expiry,
sleep/offline, cancellation and retained immutable snapshots. Both render sizes
cover optional visibility, duplicate tracked identities, ground/outside filtering
and future-timestamp rejection. Physical device performance remains to be tested.
