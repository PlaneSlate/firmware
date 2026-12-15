# Aircraft radar symbols

The Content builder captures 177 AircraftShapesSVG type outlines by ICAO. These are optional `radar_shape` point lists in the Aircraft catalog, stored on SD and retrieved by the existing indexed catalog lookup. Micro and Mini firmware include only the generic renderer and old category fallbacks. Aircraft without a matching type retain the existing eight radar categories and their classification logic. The generic-symbol user setting still selects the generic marker.

Source: https://github.com/RexKramer1/AircraftShapesSVG (RexKramer1 and contributors), supplied AircraftShapesSVG-main.zip on 2026-10-14. Original SVGs, GPL-3.0 license and attribution are in `data/aircraft-shapes/`. Changes: visible paths sampled, normalized, simplified to at most 32 points per exterior silhouette (fine interior accents omitted at radar scale), filled and colored at runtime. Hidden reference layers are excluded. Original source plus the conversion script accompanies the generated geometry; preserve these files and license when redistributing it. No Plane Watch artwork is included.

The two-tone body/tip colors follow the existing light/dark map contrast rules. Selected aircraft retain their selection ring. Special radar aircraft use orange plus a filled orange star with a dark outline on both products (Micro radius 6; Mini radius 9). Other gold stars in the UI retain their existing appearance.

Pose variants B1, TOR and V22 use the supplied slow configuration. Non-ICAO asset CVN-65 is excluded. No fuzzy matching or invented type aliases are applied. Missing types use the old category fallback.

Regeneration requires Python and `svg.path==7.1`:

    python tools/build_aircraft_shapes.py

This is a development-time conversion only. Normal firmware builds require neither SVG parsing nor extra Python packages. The generated `deploy/liveries/aircraft-radar-shapes.json`, source ZIP and SHA-256 manifest are checked in. The publication snapshot binds outlines to the captured job, preserving retry integrity. The release includes a checksum-bound `aircraft-shapes-source.zip` with original SVGs, GPL license, notice, conversion script and generated coordinates. This source archive is downloadable alongside the release and is not installed on the device. CI bundles must include it. Cached live identities hold at most 32 points each, accounted for in the existing bounded metadata cache; the renderer retains fixed 32-point scratch arrays. Older catalogs, missing SD storage and invalid point lists use the old categories.

Validation: native services/UI checks cover SD outlines, category fallback and outline priority; package tests cover point bounds, immutable capture, B744/B748 source coverage, both product streams, licensed source artifacts and server publication verification. Build and verify both `micro_360` and `mini_800` before firmware publication.
