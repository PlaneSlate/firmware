# Phase 8 — radar symbol evaluation, 21 October 2026

Evaluation only. No firmware, catalog assignments or device settings changed.

## Local follow-up — six contour proposals

21 October 2026: A319, E190, E290, E295, AT72 and AT76 SVG/outline proposals
added locally; registry now 183, previous 177 point arrays unchanged. Derived
source metadata and GPL notice remain in the source archive. AT72/AT76 share a
simplified exterior. E2 proportions were checked against the Embraer APM's
external-dimensions section. Minor features remain radar-scale approximations.
Production `ui::render` generated original-size and enlarged before/after
previews on both native sizes, light/dark colors and three headings. UI style
renamed locally to “Aircraft silhouettes” / “Flugzeugsilhouetten”, retaining
the `categories` settings ID and adding a fallback explanation.

Evidence and visuals: `work/radar-contours-20261021/REVIEW.md`. Native UI
regressions: 1,487 passed; preview checks: 291; SVG Admin/UI and WebUI checks
passed. No live assignments, releases or device installs performed. Awaiting
user review of the six contour proposals.

User approved all six on 21 October 2026. The live registries were extended
from 177 to 183 without changing existing point arrays; complete reproducible
GPL sources were published to the content publisher. Common content 1.0.25
is published for both products (sequence 10). The public feed and downloaded
product streams were verified against GitHub SHA-256, including every file,
all six approved contours and native stream-reader checks. The catalog now
has 134 contour-bearing rows out of 471; all previous 128 published contours
remain unchanged. Release: https://github.com/PlaneSlate/liveries/releases/tag/content-1.0.25. No device installation was initiated.
WebUI wording remains prepared locally for the next firmware release.

## Existing path

- 182 local SVG files produce 177 normalized ICAO/source-ID outlines. Variant
  poses account for some extra SVG files. Generated outlines contain 3–32
  bounded integer points; no SVG parsing occurs on the devices.
- All 177 manifest source hashes match; every outline passes point bounds.
  The bundled aircraft-shapes-source.zip matches the generated shape JSON.
  Local NOTICE attributes AircraftShapesSVG / RexKramer1 and contributors;
  GPL-3.0 LICENSE and NOTICE are included in the source archive. Uploaded
  originals/source notes follow a separate capture path.
- Admin supports per-ICAO built-in/custom SVG assignment and upload. Content
  capture freezes the selected contour; catalog packaging validates it; SD
  lookup reads it into CatalogIdentity.radar_points. Both radar and tracking
  markers prefer this outline, then category, then generic fallback.
- Generic WebUI style deliberately bypasses model outlines. The style named
  `categories` enables both model contours and category fallback. The visible
  label “Aircraft categories” therefore understates the existing behavior.
- Balloon/airship orientation stays upright for both SD outlines and category
  symbols, implemented in firmware 0.9.67.

## Published and installed coverage

The device content feed advertises 1.0.24. Its catalog ZIP was downloaded and
matched to the GitHub asset SHA-256:
`6a32df86b94b6abcda69d82719225bc749af2130eac33627dda18bbcbc6d3e6e`.
Both devices report firmware 0.9.68, catalog/assets 1.0.24 and `categories` style.

| Item | Count |
|---|---:|
| Aircraft catalog rows | 461 |
| Rows containing an outline | 128 |
| Rows without an outline | 333 |
| Available built-in source IDs matching catalog rows but missing an outline | 0 |
| Built-in source IDs without a same-named catalog entry | 49 |

The 49 unmatched IDs include source-specific variants/designations. They do
not establish 49 missing real aircraft models or justify automatic assignment.
The 333 rows without contours include seven without an explicit category;
metadata/emitter heuristics and the generic marker remain the final fallback.

Important existing contours: A320/A321, A19N/A20N/A21N, A359/A388,
B738/B38M/B744/B748/B77W/B789, E170/E195, C172, PC12, BALL and EC45.
EC45 is the published H145 model; absence of an H145 code is not a coverage gap.

## Recommended next changes

1. Rename the enabled silhouette style to explain that it includes ICAO
   contours and category fallback, retaining the persisted `categories` ID.
2. Prioritize missing contours for A319, E190, E290, E295, AT72 and AT76.
   Their catalog rows already exist; geometry is the gap. SHIP also currently
   uses the balloon category fallback rather than a distinct airship outline.
3. Check real source geometry/model suitability before reuse. Similar family
   members should not silently be presented as exact model geometry.
4. Render candidate contours at actual Micro and Mini marker sizes, including
   light/dark maps and heading changes; preserve upright lighter-than-air art.
5. Apply verified assignments through the existing Admin/content path. Publish
   a content update for geometry changes; a firmware release is needed for UI
   wording or rendering changes only.

## Checks and evidence

Admin SVG API/SQLite capture tests, SVG UI tests and category/import tests pass.
They exercise assignments, custom uploads, invalid input, edit conflicts,
immutable publication snapshots and preservation of unrelated catalog fields.

Audit scripts and machine-readable results:
`work/radar-phase8-20261021/{inventory.json,coverage.json,devices.json}`.
The GitHub repository's generic latest release is the older liveries-1.0.15;
coverage was deliberately taken from the active device content feed and its
content-1.0.24 tag instead. The separate legacy catalog feed returned 503;
this did not prevent verification of the current combined content package.
