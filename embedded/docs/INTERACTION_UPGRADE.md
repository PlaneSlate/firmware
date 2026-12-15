# Mini and Micro interaction upgrade

Development implementation, 2026-10-08. Existing round maps, fonts, colours,
screens, local artwork, quick menu and tracking are retained. Mini was flashed
via COM7 on 2026-10-08, including the approved Look Outside refinement; written
hashes were verified and the device reset. Physical gesture validation remains
outstanding. Micro was built but not flashed.

## Architecture

`MapExploration` holds the temporary centre/radius on the display task. It never
writes Settings or changes the configured observation location. `MapGestures`
recognises two contacts, drag, delayed single tap, double tap and long press.
Mini's existing GT9271 adapter reads two contact records, ordered by contact ID.
Rotation applies to both contacts. Micro retains its single-contact adapter.

During movement, the display resamples the last map into the desired viewport
with the existing colour treatment. Drawing and hit testing share that viewport.
Uncached areas remain blank until tiles arrive. Interaction redraws are capped
at 20 frames/s; actual hardware throughput may be lower.

The existing worker, renderer and map cache remain authoritative. Exploration
traffic is separate from the home population, fetched after 750 ms without
centre/radius changes. A global five-second minimum limits exploration attempts;
an unchanged view retains the existing 30-second polling/backoff. Changed map
contexts cannot publish old exploration responses. Home queries continue, and
only home observations feed NOW/TODAY. Aircraft detail distances remain relative
to home, including aircraft selected outside the home area.

Local livery/route lookup resolves either population. After returning home,
an outside aircraft's details may remain for up to 60 seconds from its last
observation, with a last-seen label after 30 seconds, then fall back to home
traffic. Double tap seeds the existing Track-a-Flight state machine with the
aircraft/ICAO24. Refreshes reuse hex lookup, routes, landing, maps and local
livery resolution; no separate tracking engine or external artwork is added.

`ObservationStatistics`, `aircraft_interest`, `AircraftSelector`,
`look_outside_candidate`, map state/gestures and seeded tracking are reusable
hardware-neutral components for future Wall/Spotlight work. Existing
distance/bearing functions are reused. No Wall product or screen is implemented.

## Configuration

Existing schema 1/2 configurations remain readable. Missing fields use these
defaults; old setup clients preserve previously saved interaction preferences.
The existing SettingsStore, setup API and WebUI save the new fields.

| Key | Default | Meaning / accepted values |
| --- | --- | --- |
| `map_touch_enabled` | `true` | Mini map gestures; does not add manipulation to Micro |
| `map_return_seconds` | `10` | 3–120 seconds of map inactivity |
| `aircraft_selection` | `closest` | Micro: `closest` or `interesting` |
| `interest_enabled` | `true` | Disable scoring to make Interesting fall back to Closest |
| `look_outside_enabled` | `true` | Visibility suggestions |
| `look_outside_distance_km` | `8` | 0.5–100 km from configured location |
| `look_outside_altitude_m` | `3000` | 100–15000 m above sea level |

Existing `radius_km` accepts 1, 2, 5, 10, 20, 30, 40, 50, 75 and 100.
Legacy configured/default 25 km remains supported. Pinch/Auto Fit resolve to the
ten requested steps; Return Home restores the configured radius, including 25.
The existing quick menu's 10/25/50 cycle remains; WebUI offers all steps.

## Gestures

Mini local Radar with gestures enabled:

- Pinch: temporary discrete zoom. Drag: temporary pan.
- Single tap aircraft: existing Aircraft/Livery screen. Hit radius is 30 pixels;
  overlapping targets resolve to the closest marker.
- Double tap aircraft within 300 ms: existing tracking screens, seeded by ICAO24.
- Double tap empty map: Auto Fit around home, smallest step covering current
  aircraft plus 10% margin, capped at 100 km. Empty traffic uses 1 km. Aircraft
  farther than the maximum cannot all fit.
- Long press: existing quick menu. Bottom page indicators navigate to Aircraft
  or Statistics, so panning does not remove access to other screens.
- Tap Look Outside: select its aircraft in existing details.
- Return Home appears halfway through the inactivity timeout (five seconds by
  default). Tap it, or wait for automatic restoration at ten seconds by default.

Single taps wait 300 ms to distinguish tracking double taps. Drag, pinch,
long press, malformed contacts and interrupted input cannot become stray taps.
Menus and wake-up cancel gesture state. Disabled map gestures retain existing
single-touch navigation.

Micro:

- Tap Aircraft/Radar: cycle screens. Tap Statistics: existing NOW/TODAY action.
- Swipe left/right or up/down: navigate primary screens.
- Long press: existing quick menu. Existing setup/menu/tracking actions retain
  their context-specific meanings.
- No pinch, free pan, tiny selectable map markers or additional dense menus.
  Closest/Interesting are selected in the existing WebUI settings structure.

## Interest Score

Eligible non-vehicle aircraft need a finite nonnegative distance and valid
ICAO24 for automatic selection. Missing optional fields contribute no bonus.

| Factor | Points |
| --- | --- |
| Distance `d`, km | `30 / (1 + d / 5)` |
| Known altitude `h`, metres | `10 / (1 + max(0,h) / 2000)` |
| Known type, recent distinct frequency `n` | `15 / (1 + n)` |
| Known airline, recent distinct frequency `n` | `10 / (1 + n)` |
| Shared personal interest profile match | +100 |
| Within 2 km | +10 |
| Potentially visible (physical checks only) | +10 |
| Known on ground | −30 |
| Already shown within five minutes | −8 |

The fixed heavy/special bonuses have been removed. The same personal profile is
used for both ranking and Look Outside filtering. `personal_interest_matches`
ignores Look Outside mode: a favorite still gets its bonus when Look Outside is
set to all or disabled. Its categories/types/airlines use the same OR within a
field and AND between filled fields. Empty profiles match nothing for the bonus.
No duplicate profile is stored; existing look-prefixed storage/API keys retain
compatibility and all previously saved favorites remain available.

Potential visibility depends on position, age, airborne state, distance and
altitude, independently of Look Outside enablement or profile mode. The generic
score has an 85-point maximum. A +100 match bonus prioritises airborne favorites;
known-ground and recently-shown penalties still apply. Within preferred traffic,
proximity, visibility and local rarity determine ranking. No matching traffic
falls back to general scoring rather than an empty display. Closest remains
unaffected. The WebUI calls the switch "Prefer my interests" and keeps the central
"My interests" editor visible for either Look Outside mode.

Closest chooses the nearest suitable aircraft. Interesting uses the highest
score, deterministic ICAO24 tie-breaking, a 20-second minimum display time
while the current aircraft remains present, then a 12-point improvement needed
to replace it. A disappeared aircraft is replaced immediately. Similar scores
may retain the same aircraft longer than 20 seconds.

Interest statistics are session-only RAM: at most 256 identities and 32 recently
shown identities, with oldest-entry eviction. Registration normalisation ignores
case, spaces and hyphens; ICAO24 is the fallback. Registration enrichment
replaces the same ICAO fallback. Frequencies count distinct identities seen in
the preceding ten minutes, rather than adding every refresh. Restart clears
interest history. There are no extra SD writes; persisted TODAY is separate.

## Look Outside

Personal interests are configured in the local WebUI. The two choices are `all`
and `custom`. Within each field choices use OR; non-empty Categories, Aircraft
types (individual types OR families) and Airlines fields are combined with AND.
Empty fields impose no restriction; an entirely empty custom selection never
falls back to all traffic. Existing distance, altitude and freshness checks apply.
Saved former `any`/`type_airline` modes load as `custom`, retaining all favorite
codes. The previous OR behavior across fields changes to the user-requested AND.
Airline matching uses the provider-resolved operator ICAO, rather than the painted
livery brand. Missing type metadata can match an airline-only selection.

Categories are explicit PlaneSlate lists in `data/look_categories.json`, not ADS-B
emitter categories or official classifications of interest/rarity. The same source
builds `look_categories.hpp` and the WebUI explanations, so users can inspect the
exact membership under "How are categories defined?". Helicopters use known
rotorcraft type codes; E145 (ERJ145) and CLON (gyrocopter) are excluded. Hot air
balloons use the existing BALL catalog code, excluding airships. These categories
cannot create traffic absent from the provider or infer missing type metadata.

The offline browser catalog contains all 5,955 usable airline ICAOs and 272 usable
type ICAOs from the authoritative repository mappings, plus 12 aircraft families and five curated categories.
Search accepts names, models, ICAO/IATA and country, ranks exact codes first and
renders at most 20 results. Browser favorites are removable; settings store only
codes (up to 64 airlines, 64 types, 16 families), surviving restart. Failed catalog
loads preserve current selections and allow a retry. Categories use explicit type
lists, so they do not infer military operations or rare paint schemes.

Regenerate with `tools/build_look_catalog.py` after changing mapping catalogs,
then `tools/build_setup_assets.py --web-only`. Provenance verifies the catalog,
source mappings, curated category data and generated membership headers. No cloud search or
additional observation/SD writes are introduced. WebUI search, add/remove,
language change, the 20-result limit and save/reload were verified against the actual native API
using the local radio simulation. Production favorites have not been chosen
on the user's behalf.


Requires enabled suggestions, a valid position, a non-vehicle aircraft, no known
ground flag, distance within the configured maximum, known nonnegative altitude
below the configured ceiling, and known provider age of at most 30 seconds.
The home population must also be fresh, with Wi-Fi and valid network time.
The highest-scoring eligible aircraft is suggested. With scoring disabled, an
eligible candidate can still be shown.

Mini shows the approved rounded focus card in this order: Look Outside, local
livery, flight/type, distance/altitude. Its right column shows a direction arrow
and compass direction from the configured location even while panned. A missing
exact livery is explicitly labelled instead of showing another aircraft's image.
The SD worker independently resolves and verifies a bounded 360x98 preview;
it does not reuse the currently selected aircraft's image. Cached previews are
released when disabled, stale, offline or without SD. The one bounded preview
is prepared on other pages too, so returning to Radar reuses its decoded pixels.
Fresh Look Outside candidates and their local artwork are resolved before any
map-tile loading. During map HTTPS waits, the worker publishes the card together
with its matching traffic freshness, so tile delays cannot hold back the popup.
The map is softly desaturated/dimmed before drawing the highlighted aircraft;
roads/terrain remain visible and cached tile pixels are not modified. Other
aircraft markers and their hit targets are suppressed only during active focus.
No eligible fresh candidate or disabling Look Outside restores normal Radar.
The existing WebUI switch now reads Enable Look Outside (Look Outside aktivieren)
and retains the configurable distance/altitude thresholds and stored defaults.
Micro has a compact Radar suggestion
with type, distance and bearing. Altitude is ADS-B altitude above sea level,
not height above terrain. Weather, terrain and buildings are unknown; visibility
is a suggestion, not a guarantee.

## Validation

Native tests cover discrete/legacy radii, accumulated pinch, drag, delayed
single/double tap, long press, interrupted/malformed contacts, two-contact
rotation, Auto Fit, home timing, projected/overlapping hit targets, seeded
tracking, score ordering, missing fields, visibility, distinct frequencies,
selection/hysteresis, API validation and settings persistence/defaults.
Integration tests exclude exploration aircraft from TODAY and check their
home-relative distance and retained detail record. Host-rendered frames exercise
existing layouts and the new Mini overlay.

Final results: all five native suites pass (20,333 checks): domain 13,517,
services 1,960, setup 4,591, UI 264 and the missing-report suite. The new checks
cover independent preview selection, toggle/SD/stale cleanup, focus hit bounds,
hidden markers and visible map contrast without mutating cached map pixels. Source/product
boundary, offline asset checks and JavaScript syntax checks pass.
Both `micro_360` and `mini_800` firmware builds pass.
Micro uses about 95.7% of its application partition, Mini about 48.2%.
Build RAM figures are static allocation only, not measurements of runtime heap.
Four additional catalog tests verify complete source coverage, family variants
and searchable identity fields (`tests/test_look_catalog.py`).

Shared catalog and two-product package checks replace Raspberry runtime regression
checks following the user's decision to retire Raspberry/eInk.

The earlier Raspberry regression failure is no longer applicable: that runtime
and its tests have been removed. Its catalog and normalization rules were
extracted into `shared/catalog/` before removal; Embedded conformance tests
continue to validate them.

## Physical hardware checklist

Mini:

- Check two-contact reports, contact ordering, finger lift and third-finger
  rejection with screen rotation 0/90/180/270°.
- Pinch all ten steps; drag both axes; verify tiles/markers/hit targets align.
- Stop movement: Return Home appears halfway through timeout, can be tapped,
  and automatic return restores the exact configured centre/radius.
- Restart after exploring: configured location/radius remain unchanged.
- Tap nearby/overlapping aircraft and confirm the correct local livery.
  Double tap and verify ongoing tracking of the same ICAO24.
- Auto Fit empty/clustered/distant traffic. Tap Look Outside and compare its
  bearing with the configured home location.
- Use page indicators, menu, setup and sleep/wake; ensure no gesture leaks.
- Explore beyond home while refreshes continue; verify NOW/TODAY remain scoped
  to home, including repeated registrations and restart persistence.
- Measure gesture latency/frame rate and memory during extended use, SD cache
  misses, Wi-Fi loss and provider failures/backoff.

Micro:

- Tap/swipe primary screens, Statistics NOW/TODAY and long-press menu, including
  sleep/wake and all four rotations.
- Confirm two fingers cannot pan/zoom or accidentally select tiny markers.
- Save/restart Closest and Interesting; verify mode/default preservation.
- Compare a nearby ordinary aircraft with a more distant heavy/special aircraft;
  verify hold time/margin and immediate replacement when it disappears.
- Check compact labels, local artwork/routes and Look Outside.
- Test no traffic, missing fields, network loss and recovery.

Unverified without hardware: controller timing/stability, ergonomics, physical
rotation, actual frame rate, long-run heap/stack, network/SD latency and visibility.
Mini upload passed with verified flash hashes. The interest-filter upload is recorded in `build/mini-shared-interests-flash.log`.

## Changed files

All paths below are relative to `embedded/`.

- Domain: `lib/domain/include/planeslate/domain.hpp`,
  `lib/domain/include/planeslate/ports.hpp`, `lib/domain/src/domain.cpp`.
- New shared services: `lib/services/include/planeslate/aircraft_interest.hpp`,
  `lib/services/src/aircraft_interest.cpp`,
  `lib/services/include/planeslate/map_interaction.hpp`,
  `lib/services/src/map_interaction.cpp`.
- Existing services: `lib/services/include/planeslate/services.hpp`,
  `lib/services/include/planeslate/live_data.hpp`, `lib/services/src/live_data.cpp`,
  `lib/services/src/storage.cpp`,
  `lib/services/include/planeslate/tracking_service.hpp`,
  `lib/services/src/tracking_service.cpp`.
- UI: `lib/ui/include/planeslate/ui.hpp`, `lib/ui/src/ui.cpp`,
  `lib/ui/include/planeslate/localization.hpp`.
- Device integration: `include/esp_live.hpp`, `include/esp_ui.hpp`,
  `src/esp_board.cpp`, `src/esp_live.cpp`, `src/esp_ui.cpp`, `src/main.cpp`.
- Settings UI/API: `lib/setup/src/setup.cpp`, `web/app.js`, `web/index.html`,
  generated `web/app.js.gz`, `web/index.html.gz`, `web/style.css.gz`,
  `web/provenance.json`.
- Tests: `tests/services_tests.cpp`, `tests/setup_tests.cpp`, `tests/ui_tests.cpp`.
- Documentation: this document and `README.md`.

Other pre-existing working-tree edits are outside this upgrade's file list.


## PS-055 / PS-056: Look Outside artwork and normal Radar selection

Normal Radar highlights the aircraft resolved in the current local-data snapshot
with the existing accent marker and circle on both Micro and Mini. A pending or
departed navigation selection cannot hide the active highlight. Before the first
resolved snapshot, navigation remains the fallback. The selected marker is drawn
last so overlapping traffic cannot cover it. Look Outside focus retains its own
candidate highlight and existing suppression of other markers.

Mini prepares its single 360x98 Look Outside image from SD before map downloads,
even on other Local pages. Entering Radar reuses that image without decoding it
again. The HTTP-wait callback publishes matching fresh traffic and the prepared
card under the existing snapshot mutex. This adds no service, network artwork,
SD writer or second preview cache. A changed candidate with missing artwork never
inherits the prior candidate's image. Missing/corrupt artwork still uses the
existing unavailable indication; a first cold SD decode must finish before its
pixels can be shown. Micro retains its text-only Look Outside presentation.

The online backlog was read before implementation: PS-055 was Idea, PS-056 was
In Progress, and both had no dependencies. This implementation does not claim
hardware validation or change those online workflow statuses. New native tests
reproduced both defects before the fix. Regression coverage includes snapshot
versus navigation selection, overlapping markers, preloading while off Radar,
reuse on entry, readiness before tile loading, disabling, stale traffic and SD
loss. Build/simulator results are distinct from physical device checks.


Mini USB follow-up, 2026-10-09: the PS-055/PS-056 build was flashed to the
connected Mini on COM7 after checking ESP32-P4 revision 3.2, 32 MB flash and
partition compatibility. Written segment hashes were verified, the NVS settings
checksum was unchanged, and the board was reset. Its application responded over
USB with SD ready and library 1.0.14. This confirms flashing and application
startup; actual Radar highlighting and popup timing still need visual device
validation. Micro was not flashed. Local flash evidence is recorded in
`work/mini-flash-ps055-ps056-result.json` and the matching log.
