# Sky View – Plus and Mini

Implemented on 2026-11-03 in the existing local firmware.

## Direction and settings

Mini hardware follow-up (2026-11-04): drag sensitivity increases from 2 to 4.
The 660 × 276 backdrop now computes a small integer edge palette per scanline,
instead of floating-point colours per pixel. The original on-device Sky frame
took 1.43–1.49 seconds. On installed Mini 0.9.70 the repeat samples measured
0.175–0.200 seconds, including display flush, and the user confirmed rotation
now feels sufficiently responsive. Persisted viewing direction was unchanged.

`sky_bearing` remains the device-local persisted WebUI setting (0–359°).
Opening Sky View initializes the session direction from this value. Horizontal
press/move/release input rotates only the session direction. The shared
`MapGestures` input distinguishes taps and drags and consumes sky drags before
main-page navigation. The direction resets on re-entry or the reset control;
selection, aircraft updates and detail-card taps never change it. The native
pointer tests use the same single-contact stream for touch and mouse-style
input. The physical boards retain their existing touch adapter; this change
adds no USB mouse driver or remotely controlled display.

## Shared behavior

- Existing `sky_position` and `sky_projection` provide bearing, approximate
  elevation (including observer height) and normalized projection. Missing
  height never produces a fabricated sky marker. Invalid bounds are rejected.
- `AircraftSelector` accepts an optional saved bearing. Only Sky View supplies
  it; manual rotation never reaches the selector. The direction bonus is
  `30 × (1 − |remainder(bearing − preset, 360)| / 180)` and is added to the
  existing closest/interest score. It is a preference, not a visibility filter.
  Watchlist precedence, manual selection, dwell times and switch margins remain.
  Directional selection does not force the periodic alternate-aircraft switch.
- One viewport description per device drives rendering and hit testing. Plus:
  60° elevation, Mini: 45°. Horizontal extent uses the saved field of view.
- Selected-first label placement tries bounded candidate rectangles, keeps
  symbols at the projected position, avoids other labels and symbol footprints,
  and draws leader lines. Mini rectangles must fit a 376-pixel safe radius.
  Nonselected labels are omitted when none of the candidates fits.
- Overlapping touch targets form bounded connected groups. Badges and covered
  targets are merged to keep their hit areas unambiguous. Tapping opens a
  four-row local selection list with paging; choosing a fresh identity closes
  it and updates the existing detail/livery pipeline. All Mini picker controls
  fit inside the circular safe area.
- Selected offscreen aircraft retain their card and get horizontal/vertical
  arrows or a range indication. Outdated provider/position data is excluded
  from sky markers and marked on the retained card.

## Layouts and data

The approved Mini design B (2026-11-04) uses a 660 × 276 sky area at (70,214),
with a softly blended background, subdued elevation guides and compass below.
The selected livery sits beside the fitted flight identity; bearing, angle and
distance use three wider columns below. The old double-arrow decoration is
removed. Marker projection, hit tests and drag sensitivity use the enlarged
viewport. The Plus layout remains unchanged.

Plus has a dedicated direction header, moving compass, reset button, sky and
six-value detail card. Mini has a circular-safe header, separate sky/compass,
compact identity/livery card and exactly three metrics (bearing, angle,
distance). The horizon is emphasized; no terrain silhouette is drawn. Ordered
RGB565 dithering softens the continuous gradient without broad color bands.
Reset, direction and gesture symbols use drawing primitives, so unsupported
Unicode glyphs cannot become question marks.

Both layouts use the existing category symbols (including fixed lighter-than-
air orientation), local image lookup, proportional image fitting, fallback,
units and translation mechanism. Bearing is observer-to-aircraft, independent
of aircraft heading. Elevation is explicitly approximate. Barometric altitude
is labeled BARO and uses that same height value; fallback height is marked as
estimated. Missing values use an em dash. No new network requests, cloud
services, asset sources, settings migrations or NVS changes are introduced.

## Validation

Relevant native suites: domain, UI, history/selection, services and setup.
`tests/sky_view_cases.hpp` adds device-size render fixtures and interaction
checks; `history_tests.cpp` covers circular preference, soft fallback,
hysteresis and Watchlist priority. Existing Sky WebUI and persistence tests
remain applicable. Native images are rendered at actual 800×800/1280×720 sizes.

Build both `mini_800` and `plus_1280` with the pinned PlatformIO environment.
A successful host test/build does not establish physical display/touch
acceptance. Verify real brightness, legibility, touch responsiveness and
hardware memory/timing on both devices before release. Plus remains a
nonproduction development target. No firmware is flashed by this change.
