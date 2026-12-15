# Plus aircraft details

The 1280 × 720 Plus aircraft overview opens Livery, Aircraft Type, Airline,
Flight History, Position & Proximity, Route, and Identification & Reception.
Mini and Micro retain their screen layouts. All data work stays with the existing
worker; touch and rendering do not read SD or request flight data.

## Navigation and identity

The aircraft image and registration open the livery. The type name and type card
open aircraft type data. The operator name/logo opens airline details. Altitude,
ground speed, and vertical speed select their respective history tabs. Distance
and direction share proximity details; squawk and ICAO24 share identification.
The existing route hit area and route detail implementation remain in use.

`PlusDetailState` owns the tapped aircraft and retains images and catalog details.
It accepts updates only for that ICAO24. While open, the main task pins selection
and pauses rotation. An aircraft lost from the feed retains its last known state;
message/position ages continue to increase and stale data is labelled. Back
returns to that overview context. Squawk references return to identification;
QR enlargement and sources return to their parent details.

Watchlist buttons append through existing `SettingsStore` persistence and validate
the existing 64-entry limit. Repeated taps are idempotent. Aircraft use normalized
registration keys; an absent registration disables the action. Airline entries
use the resolved stable catalog ID, including `named:` IDs. Unknown/ambiguous
operators cannot be added by guessing an ICAO brand.

## Catalog and images

`load_detail_catalog` uses the existing bounded, indexed, hash-checked SD catalog.
Only the selected detail catalog is retained; unchanged data is reused for one
minute, and the normal catalog generation identity invalidates artwork. Missing
optional fields remain unknown. No Wikipedia content is fetched by firmware.

Aircraft rows use the existing optional `type_data` extension:

| Field | Meaning |
| --- | --- |
| `length_m`, `wingspan_m`, `height_m` | Overall dimensions; height never falls back to fuselage height |
| `typical_seats` | Published typical seating text, not the observed configuration |
| `typical_seating_min`, `typical_seating_max` | Legacy numeric interval, used if seating text is absent |
| `range_km`, `range_kind` | Published range and its definition |
| `mtow_kg`, `variant_notes` | Type mass limit and variant qualifications |
| `description_de`, `description_en` | Local catalog descriptions |
| `wikipedia_url` | Existing article URL; DE/EN host chooses its language |
| `wikipedia.de/en.url` | Language-specific article URLs from imported attribution |
| `sources`, `wikipedia` | Field definitions, original sources, revisions, licensing, adaptations |

Airline rows use the existing optional `full_name`, `country_code`, `callsign`,
`description_de/en`, `wikipedia_url_de/en`, and `sources` fields. `registered_in`
supplies the country text. Names, sources, variants, and licences have a scrollable
detail page. Optional descriptions also scroll independently of the fixed cards.

Catalog/content exports now add a boolean `icao_ambiguous` marker to every
operator; it is true when the ICAO code occurs more than once. The resolver refuses that code-only inference. Explicit
registration mappings and unambiguous aliases still resolve stable IDs. An older
catalog remains readable. For legacy rows without the marker, a bounded local
scan establishes ICAO uniqueness once per catalog generation using 17,576 bytes
of saturating counters. Duplicate codes remain unverified and excluded from
the airline portrait, watchlist matching, and airline statistics. Explicit
registration mappings and unique aliases remain usable with older catalogs.

Type imagery explicitly requires `<master>_unknown.png` via the existing asset
index. A wildcard airline row alone is insufficient evidence: old packages can
tag registration artwork as generic. If the actual unknown asset is absent, the
existing neutral aircraft symbol is rendered. Livery details decode the existing
aircraft artwork at up to 1200 × 410 and fit its visible alpha bounds uniformly.
Airline details request the existing logo for the stable ID; a missing logo is
not replaced with another operator sharing its code. Existing asset packages only
support three-letter logo keys, so named operators without their own supported
logo remain text-only until the asset format supplies their logo.

## QR component

The shared detail QR component accepts bounded HTTPS DE/EN Wikipedia article URLs,
prefers the configured language, and explicitly labels the alternate language.
The URL is the encoding cache key. Nayuki QR encoding uses medium error correction
with integer module scaling, black on white, and a four-module quiet zone. A tap
opens a 512-pixel panel with scanning instructions. Missing/invalid URLs produce
no QR. Sources remain accessible locally without the external article.

`tools/verify_detail_qr.py` decodes actual rendered framebuffers with zxing-cpp.
It checks four URL lengths at both inline and enlarged sizes and the actual
aircraft/airline inline QR panels. QA dependencies are local tooling, not firmware
or production dependencies. Camera scanning on the physical panel is still a
hardware acceptance check.

## Shared five-minute measurement history

The existing `AircraftTrail` ring gains up to 32 measurement records in the same
bounded `TrailStorage` and the same two immutable snapshot buffers. Each record
stores message measurement time, altitude, ground speed, vertical speed, and
presence/source flags. Existing geographic trail points retain their independent
position timestamps and barometric evidence. A missing position does not prevent
collecting valid measurements.

Measurements use feed `seen` and the conservative local age reference. Duplicate
timestamps and unchanged samples with at most one second of timestamp jitter are
rejected. A genuinely newer message with constant values remains a valid sample.
Within a ten-second bucket the last real sample replaces the prior sample. The
32 slots cover five minutes; expired records are removed even during quiet ticks.
This is message-level evidence: the provider does not give independent timestamps
for every individual metric. No history is synthesized or extrapolated.

Native/Plus sizes are 24 bytes per measurement, 1,080 bytes per aircraft slot,
276,480 bytes per pool, and 829,440 bytes for the collector and two publishers.
There are at most 256 aircraft, with deterministic oldest-track eviction. Busy
readers delay publication rather than allocate more pools. Failure to allocate
the fixed pools disables history; existing missing-history states remain usable.
Mini/Micro do not collect measurements and compile only one inactive measurement
slot per aircraft, rather than allocating the full Plus history.

History charts show only existing samples in the last five minutes. Missing
values, source changes, and gaps over 75 seconds interrupt lines. This permits
the normal 30-second polling interval plus request latency. Failed polls,
offline periods and absent aircraft explicitly mark a break before the next
sample, including when it replaces a sample in the same bucket. Barometric and
geometric points use distinct colours with a legend. The vertical chart includes
zero; constant, near-zero, and negative values receive a nonzero axis span. Units
start from settings and can be switched in the detail view. Barometric altitude
is explicitly distinguished from height above ground.

## Local airline statistics

`AirlineDayStore` reuses the existing atomic alternating-slot storage mechanism
under `airline-day`. It keeps at most 2,048 `(ICAO24, stable operator ID, type)` rows
for the configured local date, with a 256 KiB serialized limit and bounded parsing.
The date is supplied by the existing device timezone conversion. No updates occur
without valid time/storage. Old-day summaries are hidden after midnight until
the new date has observations. Low PSRAM skips the optional summary before its
large allocations; it does not expand the trail pool.

The displayed **daily encounter** is deliberately conservative: one encounter
per aircraft and operator per local day. Callsign changes, repeated polls,
disappearance/reappearance, and device restarts cannot increment it. Distinct
rotations of the same aircraft on the same day are therefore not counted as
separate flights. This is labelled “Daily encounters”, never flight movements,
global fleet size, or an inferred flight count. Unique aircraft and top types use
ICAO24 sets. Top types count unique aircraft per type. Unknown operator identities
are excluded. Observation coverage is always marked partial; capacity limits can
under-count rather than cause uncontrolled growth.

## Position and reception

Proximity uses existing map tiles/attribution and the route viewport fitting
geometry for home and aircraft. The 840 × 528 map uses the Radar map styling,
brightness and tile-download policy, with a stable viewport while both points
fit inside its margin. The map is north-up, with the home-to-aircraft line and
only collected trail points; concentric radar rings are omitted. The marker uses
the existing category/track policy, retaining balloon/airship rotation exceptions.
Distance choices are km, NM, and mi. Bearing is from home to aircraft and is
separate from aircraft track.

The minimum distance is the minimum of retained position observations in the
last five minutes. Trend needs three points in the last minute, at least twenty
seconds of span, a final point younger than thirty seconds, and a change greater
than 0.3 km. Otherwise it is unknown. Map errors, absent coordinates/home, and
stale data have explicit states. No closest-approach prediction is displayed.

Identification preserves all four octal squawk digits and all six hexadecimal
ICAO24 digits. Missing codes are unknown, never `0000`. The data provider and age
of the last successful device fetch are separated from feed message/position
ages. No radio range, signal strength, or event narrative is inferred.

## Squawk reference

The compiled structured table has version `2026-11-03.1` and fields for code/range,
scope, DE/EN title and explanation, category, current/historical status, primary
source URL, and verification date. Wikipedia's list was used as the requested
starting point; only independently verified entries were included.

Primary checks on 2026-11-03:

- [FAA AIM 4-1-20](https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap4_section_1.html)
- [UK CAA SERA.13005](https://regulatorylibrary.caa.co.uk/923-2012/Content/Regs/03000_SERA13005_SSR_transponder_Mode_A_code_setting.htm)
- [Requested Wikipedia reference](https://en.wikipedia.org/wiki/List_of_transponder_codes)

International special codes may receive the corresponding neutral explanation.
Regional entries appear only in the reference overview, with their scope and
operational qualifications. There is currently no reliable geographic region
resolver in this firmware, so regional entries are never applied automatically
to the received code. Unverified/historical meanings are excluded, and `1140`
receives no invented individual interpretation. All source URLs are accessible
from the scrollable sources panel; the reference article uses the same QR viewer.
Identification directly explains the current code. Ordinary codes such as
3055 receive a general ATC identification explanation with the actual code;
no regional special meaning is inferred. Sources, variants and licensing open
through small muted information links instead of prominent outlined buttons.

## Publication status

The aircraft-type and airline publishing paths are implemented and deployment
receipts verify their provision. Those receipts explicitly record that catalog
publication has not started. The aircraft enrichment receipt records zero
technical values applied. Empty technical fields therefore require actual data
import, catalog publication and device installation; the firmware does not
invent those values. A basic type row displays this content limitation.

## Validation and delivery limits

The dedicated native `details` suite covers old/extended catalog rows, ambiguous
operator resolution, optional technical fields, stable IDs, daily deduplication
across reboot/date changes, source flags, constant and missing measurements,
five-minute expiry, and proximity trend freshness. Native UI tests cover all hit
areas and tabs, watchlist duplicates, pinned identity, nested back navigation,
missing/long text, guarded framebuffers, and generated QR images. Screens are
rendered at 1280 × 720; artwork used for QA is extracted with hash verification
from an existing local content package, not copied into production defaults.

Build and rendering results are recorded in the task output directory
`embedded/build/plus-aircraft-details`. Physical touch, camera scanability,
provider-field age limitations, and extended device soak testing remain hardware
acceptance items. This change does not flash a device, erase NVS, alter WLAN
settings, deploy the backend, or publish a production release. Catalog fields
and actual `_unknown.png` assets become available through the normal catalog and
asset publication/installation mechanisms; absent content remains explicitly
unavailable.

Final local verification on 2026-11-03: 53 focused detail-data checks, 39 focused
detail-UI checks, 11,164 complete service checks, 3,724 complete UI checks, ten
catalog-package unit tests, and ten framebuffer QR decode checks passed. All
three firmware environments built successfully; the Plus application binary is
4,815,744 bytes and passed its OTA size verification. Reports are saved as
`detail-validation.json`, `partial-results.json` (complete UI), and
`qr-validation.json` in the output directory. Firmware build output is in
`build-plus-details-final.log` at the repository root.

Follow-up feedback verification on 2026-11-03: 74 focused detail-data checks,
51 focused detail-UI checks, 11,185 complete service checks, 3,743 complete UI
checks and ten framebuffer QR decodes passed. The updated rendered views and
`feedback-validation.json` are in `embedded/build/plus-feedback-fix`; the
complete UI report is in `embedded/build/plus-feedback-ui`. The overview no
longer draws an additional airline tail logo above the livery.
The follow-up Plus firmware build also passed, including its OTA size check;
build output is recorded in `build-plus-feedback-fix.log`. No device was flashed.

The separate backend `content-capture-immutable-check.mjs` fixture still uses an
older airport publication schema and fails on the missing `map_manifest_json`
column. That fixture was not altered by this feature. Backend deployment and
end-to-end content publication are not confirmed by the local firmware checks.
