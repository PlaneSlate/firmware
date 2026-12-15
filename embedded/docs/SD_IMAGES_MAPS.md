# Local SD images and tracking maps — development 0.8.4

Both products now draw real livery artwork from the local versioned library. All file reads, hash checks, PNG decoding and map composition run on the data worker. The display receives immutable shared images; it performs no SD or network requests. Flight data still comes directly from providers.

Mini and Micro display airline names as text and do not load airline logos. Their production packages omit logo entries and image files; the Admin retains those assets for future larger displays. See [airline logo scope](../../docs/AIRLINE_LOGOS.md).

## Livery artwork

The existing `tools/build_livery_pack.py` now converts source artwork to non-interlaced RGBA8 PNGs, crops transparent margins and fits compact artwork within 300×88 or large artwork within 640×180. Source files are never modified. Each layout has its own prepared asset and manifest hash. Install the contents of the manual recovery archive at the SD root, preserving `library/` paths.

Runtime checks include the manifest SHA-256, exact file length, PNG chunk CRCs, dimensions, pixel format and decoded row count. RGB8/RGBA8 PNGs are supported; use the pack tool to normalize palette, interlaced or other source formats. Unsupported/corrupt artwork uses the neutral fallback. Tracking retains its last valid decoded image through sparse data or card loss, clearing it for a new session. Local Traffic binds images to the selected aircraft identity.

The decoder holds a bounded compressed snapshot (at most 4 MiB), row buffers and the resized output, rather than a full source RGBA image. Prepared artwork is much smaller. PSRAM availability, peak allocation and decode latency still require physical validation. Decoder sources and their license are pinned under `lib/png/`.

## Offline map packs

Radar and Track load the currently displayed viewport directly from `https://tile.openstreetmap.org/{z}/{x}/{y}.png`. Only an online, awake, visible map with an available SD card can trigger requests. A location change uses the new viewport; there is no bulk download or background regional prefetch. This follows the existing Raspberry demand-cache principle; Raspberry code is unchanged.

The bounded cache is stored separately at `planeslate/map-cache`. Each tile has a fetch timestamp and alternating checksum-verified records. Tiles are retained for at least seven days, including across restarts. Expired tiles are refreshed on demand; network failures retain the older image. Capacity is 256 tiles; only expired entries may be evicted. If all entries are still fresh, new downloads pause until space is available. This limit bounds storage use without violating minimum retention. No aircraft identifiers or flight trails enter this cache.

The data worker attempts at most one tile per pass, with four-second connect/read/handshake limits and a four-second body-transfer limit. Failure backoff is at least five minutes and respects longer numeric Retry-After values. HTTP errors, oversized bodies, invalid PNGs and failed SD writes cannot replace a valid cached tile. TLS certificates are checked, redirects disabled, and requests identify PlaneSlate. Map PNG decoding accepts bounded indexed palettes as well as RGB/RGBA; the livery format remains unchanged. Visible attribution is drawn on both maps. See the [OSM tile usage policy](https://operations.osmfoundation.org/policies/tiles/).

Offline packs are optional fallback/recovery data. Prepare a pack from existing, appropriately licensed XYZ PNG tiles:

```powershell
python embedded/tools/build_map_pack.py <tiles-directory> <new-output-directory> --version region-v1 --attribution "Map data attribution" --license-url https://example.com/map-license
```

Input paths are `z/x/y.png` with 256×256 pixels. Output uses `maps/manifest.json` and immutable `maps/generations/<version>/<z>/<x>/<y>.png` files, each with a byte-count/SHA-256 sidecar. The tool includes attribution, a license notice and a deterministic `manual-map-recovery.zip`. It does not acquire data or grant redistribution rights. A failed build may leave an incomplete output directory, but does not publish a manifest.

With the device powered off, extract the recovery archive at the SD root. Keep the previous pack for recovery. Install generation files before replacing the manifest if copying manually. Automated/incremental map installation is not implemented.

Track uses Web Mercator projection, longitude wrapping and polar latitude limits. Tap the Track page to cycle 25/100/500 km vertical map spans independently of the Local Traffic radius. Both maps fill the complete display circle: 360×360 on Micro and 800×800 on Mini. Both show aircraft heading and at most 128 session-only trail positions; gaps over two minutes break the trail. No trail is stored on SD.

The renderer validates tile bytes before use and bounds each composition to 30 tiles. Packs need suitable zoom levels and coverage for each chosen span. Validated parent tiles are enlarged when an exact tile is absent from the manual pack. Missing/corrupt tiles show the background and a coverage count; absent packs and unsuitable zoom levels show explicit status. Outside installed coverage, visible maps fetch geography on demand when online with SD storage. On SD loss, map refresh can show missing coverage; the tracking livery stays in memory.

The checkpoint includes a Swiss aircraft demonstration pack and an existing local Zurich tile subset at zoom 10. Screen previews use a **synthetic flight** and the 25 km span; these are regional demonstrations, not worldwide map coverage or live flight evidence.

## Validation boundary

Host tests cover transparency, corruption, cancellation, size limits, projection, dateline crossing, polar positions, map metadata, packaging and framebuffer bounds. Both complete firmware targets must compile. Raspberry is checked against the separately approved local-livery baseline and its regression suite. No Raspberry source or artwork is changed by this stage.

The Mini P4 revision 3.2 has displayed local SD liveries and live flight data. The new online map path still requires validation on the connected board after the SD card is reinserted. Micro physical testing, peak heap/PSRAM pressure and sustained operation remain pending. These are development binaries, not a hardware-validated release.

Full-circle map buffers use 518,400 bytes on Micro and 2,560,000 bytes on Mini (RGBA), plus the transient decoded tile and compressed input. Local and tracking maps are retained independently and a replacement can briefly coexist with the previously published image. Peak PSRAM pressure and rendering latency need physical testing.
