# Airport maps: generation and local catalog distribution

The authenticated Airport Catalog owns airport identity, approved map versions
and generation jobs. There is no separate airport database. R2 stores immutable
OSM sources and generated PNGs; D1 stores references and approval state.

## Admin workflow

Open **Airport Catalog → Airport Maps** on an airport.

1. **Fetch OSM Data** retrieves the mapped perimeter, then queries an adaptive
   extent. ICAO, mapped IATA, catalog coordinates and explicit OSM element IDs
   support matching. If a perimeter cannot be established, provide a bounded
   extent; no geometry is invented.
2. Adjust bounds, padding, optional facilities and the actual Plus
   viewport. **Generate Preview** runs the existing GitHub background worker.
   Fetching and rendering are separate. The source geometry remains immutable.
3. Inspect both styles and the Mini circular preview. Warnings report missing
   or invalid features. **Approve for catalog** validates every PNG and commits
   the approved version atomically. It does not start a content release.
4. The normal Admin **Publish** captures approved map references in the same D1
   transaction as the airport catalog. The existing content publisher fetches
   those exact objects, verifies them, and builds the complete release. It never
   calls Overpass while publishing a catalog.
5. Users explicitly install the matching content package using the Web Installer,
   downloaded-file upload in the local WebUI, or a manual SD copy.

**Unpublish** removes eligibility from the next catalog release, preserving the
airport record and previous immutable versions. Already installed devices change
only after the user installs another package. Failed source/render jobs do not
replace a valid approved map.

One generation job is queued globally. Source retrieval is limited to 40 airport
jobs per day, with a one-minute job cooldown and one-hour reuse for identical
lookups. Adjusted bounds may request a new source within the daily budget.
The runner uses fixed Overpass hosts, bounded responses, timeouts and backoff.

## Geometry and rendering

`tools/airport_maps.py` handles nodes, ways and multipolygon relations. Relation
ways join only at identical node IDs. Invalid, open or intersecting rings and
missing members are reported instead of repaired with guessed geometry.

EPSG:3857 projection preserves aspect ratio. Metadata includes the exact projected
rendering rectangle, image size, geographic extent, north-up orientation, source
timestamp, retrieval time and asset version. Mini fits the geometry's bounding
diagonal into its circular safe area. Generated catalog maps contain no geometry
labels; only the required OpenStreetMap attribution remains. Segmented runways
retain separate real paths and sourced references for interactive overlays. Physical runway width
comes only from OSM; missing width remains a diagram line.

The generator produces dark/light thumbnail (480×320), Mini (800×800), Plus
(1280×720 or its configured viewport), and optional master images. The existing
Jost typeface and its SIL OFL license accompany the central runner. PNGs are
ordinary RGB8 images, decoded through the existing bounded image decoder and
converted into the display's RGB565 framebuffer.

Zürich's genuine OSM data is the reference, including 10/28, 14/32 and 16/34.
The source fixture records actual OSM ways and timestamps. Validation also covers
Frankfurt, Bern and Lommis; missing apron/terminal data at Lommis remains an
explicit warning. Native/UI tests and real-data reports are under
`work/airport-maps/`; these reports are not physical touchscreen acceptance.

## Package and firmware contract

Airport maps reuse the airport catalog's existing binary PNG container convention
(also used for airport logos). `PSA3` adds per-airport map references to the hashed
airport row: one device variant, both themes, byte offsets, SHA-256, dimensions
and full geographic metadata. PNG bytes are preserved. The relative container
path comes from the single active catalog manifest; offsets address bounded PNG
substreams inside `catalog/generations/<version>/airports.bin`.

This avoids a second independent airport index and avoids duplicating images on
SD. `PSA1`/`PSA2` remain readable. Packages containing diagrams require catalog
reader 4, so older firmware rejects them safely.

The release contains:

- The common catalog without large airport images, used by Micro.
- `planeslate-catalog-mini-<version>.zip`, containing Mini dark/light maps.
- `planeslate-catalog-plus-<version>.zip`, containing Plus dark/light maps.
- The regular Micro and Mini paired content streams.
- `plus_1280-content-<version>.psu`, an additional development **asset** stream
  using the established Mini-compatible transport identity and an explicit
  `airport_variant: plus`. This does not publish production Plus firmware.
- A separate licensed airport-map source archive for source availability; raw
  OSM/GeoJSON is not installed on ESP32 devices.
- Checksums and airport map inventories for new/changed/removed/unchanged assets.

The publisher validates every referenced PNG, both themes, metadata, source
provenance and complete package before publication. It reuses unchanged approved
PNGs. Failed builds keep the last release. The existing paired library/catalog
transaction activates only after every file and the outer stream pass checksum
validation. Display variant is checked before transfer and again at activation.

The Web Installer's downloaded-file section supports Mini, Micro and development
Plus assets independently of firmware flashing. Local WebUI uploads use nonce-
protected requests and a bounded SD-owner queue with an upload-session token.
No credentials, NVS records or API keys are reset. USB and HTTP cannot write the
SD card concurrently. Interrupted uploads retain the previous active generation.

For manual SD installation, copy the matching catalog generation first, verify
its files, then replace `catalog/manifest.json` last. Preserve the existing
library generation and all unrelated user files. Never format SD for an update.

## Runtime independence

`AirportMapCache` receives only a `Files` interface. There is no HTTP transport,
remote metadata lookup, version polling, Overpass request or tile request in the
airport map loader. It resolves the selected local airport, chooses its installed
theme/variant, validates the bounded PNG substream and keeps one decoded image.
Reopening the same map reuses that image; other variants are not loaded into RAM.

Mini and Plus add a map page to Airport Detail, with a neutral unavailable state
when no compatible local map exists. Aircraft overlays use the exact saved
Mercator transform and existing radar symbols; out-of-bounds aircraft are omitted.
Runway paths are separate sourced overlay data and are never labelled active
based on wind. Manual map-style overrides and the existing night schedule choose
the installed dark/light variant offline.

The former device-facing airport-map API has been retired. Authenticated Admin
preview/source endpoints remain. Automatic PlaneSlate catalog checks and installs
are disabled; legacy preference fields remain readable for configuration
compatibility. Explicit user update/check actions still work. ADS-B, weather and
other configured independent providers remain unchanged.

## Deployment

After the existing Airport Catalog and content-publication migrations, apply:

1. `airport-maps-migration.sql`
2. `airport-maps-capture-migration.sql`

The latter adds immutable map capture and catalog revision tracking for approvals
and removals. Deploy the bundled Admin Worker and the exported central runner
(`generate-airport-map.yml`, `airport-map-job.py`, `airport_maps.py`, existing
publisher dependencies and Jost font/license). Existing server-side GitHub/R2
credentials are reused; devices receive no keys. The central job retains read-only
R2 credentials and returns a seven-day GitHub build artifact. The authenticated
Admin checks job identity, archive bounds, CRCs and file hashes, then stores the
verified outputs through its existing R2 binding. It grants no new storage access.
Set `AIRPORT_MAPS_VALIDATED=true` after
the Zürich reference validation to enable other airports.

OSM attribution is visible in the PNG and retained in installed metadata:
**© OpenStreetMap contributors**. Geographic source data is offered separately
under ODbL, with https://www.openstreetmap.org/copyright and retrieval/source
timestamps. The image does not imply that source-data obligations disappear.
