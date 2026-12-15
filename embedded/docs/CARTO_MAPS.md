# CARTO maps on Micro and Mini

Implemented for `micro_360` (ESP32-S3, 360×360) and `mini_800` (ESP32-P4, 800×800). The retired runtimes are not changed. Both active products share the local raster loader; this is not a browser map or a server-rendered map.

## Configuration

Open the local WebUI, choose **Display → Appearance → Map style**, and select OpenStreetMap, CARTO Dark Matter, CARTO Positron or CARTO Voyager. Save settings as usual. New installations and existing records with no `map_style` field use `osm`; saving unrelated settings does not change the selected style. No settings schema reset is required.

Obtain your own [CARTO Basemaps key](https://carto.com/basemaps/apikey/). This is a user action involving acceptance of CARTO's terms; PlaneSlate does not request keys, open subscriptions or upgrade accounts. Enter the key in the local WebUI. Blank input keeps the saved key; “Remove saved CARTO key when saving” clears it for subsequent use. Without a key the selection remains saved and the device uses OSM.

**Local key storage (firmware 0.9.15):** the key is saved with the existing atomic NVS settings, alongside Wi-Fi credentials. It survives restarts and normal firmware updates that preserve NVS; factory reset clears it. Existing records without the field remain compatible. This is local unencrypted storage, and the configuration WebUI uses local HTTP: use a trusted private network. Status replies, application logs, browser storage and SD content packages never contain the key. TLS and certificate verification apply to device-to-provider requests. No encrypted-flash provisioning or security eFuse changes are introduced.

The preview button requests one actual PNG tile at the configured location (Zurich before location setup). Preview requires a key in the input field, even when the device already has a saved key: the device never returns its key to the browser. Changing selection cancels pending previews. CARTO failures fall back to OSM in the preview; missing preview keys show an explicit instruction. There is no preview polling or prefetch. CARTO previews bypass the browser disk cache and revoke their object URL at the provider freshness limit or after one hour, whichever comes first.

## Loading, caching and fallback

Raster endpoints use `basemaps.cartocdn.com/rastertiles/{variant}/{z}/{x}/{y}.png?key=…`: `dark_all`, `light_all`, `voyager`. Geometry stays 256 px, zoom 0–16, matching the existing renderer and viewport. Host, variants, coordinates and credential characters are validated; redirects are disabled.

CARTO PNGs are held in a separate RAM LRU, capped at 32 tiles and 1 MiB of encoded content. This is additional to existing decoded display frames and temporary decoding buffers. No CARTO content is put in the SD cache or offline map packs. Cache-Control max-age minus Age is respected, or Expires when present, with a seven-day maximum. Expired tiles are removed; clock rollback clears this cache. Non-cacheable or expired responses cause OSM fallback rather than retaining forbidden content. Switching styles/keys or leaving CARTO clears the RAM cache. Cached visible tiles are reused across 30-second aircraft observations; moving the viewport, eviction, restart, expiry or changing style can require new tiles.

Only visible, awake maps with valid time and Wi-Fi may request tiles. Each loader pass has one network request budget. Failure (including unauthorized, rate-limited, malformed PNG or TLS failure) spends that budget, immediately permits existing OSM cache use and allows missing OSM tiles on subsequent passes. Retry waits at least five minutes and honors numeric Retry-After up to one hour. There is no automatic paid upgrade. Existing OSM demand-loading, SD retention and manual-pack fallback are retained. Without usable OSM SD storage/pack or network, an unavailable map remains explicitly incomplete; flight tracking still runs independently.

Style/key revisions invalidate both Radar and Track maps, including requests already in flight. A CARTO failure rebuilds the frame as OSM instead of displaying a completed map with mixed styles. While CARTO is active, manual OSM packs do not fill CARTO gaps. Both display layouts carry legible OpenStreetMap/CARTO attribution, with a two-line footer on the round displays. The device shows “OSM fallback” without silently overwriting the saved style.

## Display colors

The selected treatment from candidate 0.9.23 is 80% RGB channel brightness for
Positron and Voyager, without further desaturation. Dark Matter remains at 100%.
Only map pixels are scaled, before RGB565 conversion; markers, text and livery
artwork remain unchanged. Radar, Track and reprojection use the same factors.
Look Outside adds no extra dimming to CARTO; OSM and OSM fallback retain their
existing treatment. The preceding 0.9.22 behavior below is historical.

The selected treatment is installed on Mini in unpublished candidate 0.9.24,
with verified flash hashes and preserved NVS/Content 1.0.18. Both production
builds pass; UI pixel checks cover 80% Positron/Voyager and unchanged Dark
Matter. Micro remains unflashed. The shared 0.9.23 suite passed 25,478 checks;
after the index-memory correction the setup suite passed 8,871 checks.

Candidate 0.9.22 preserves the original RGB colors and brightness of Positron,
Voyager and Dark Matter on Radar and Track, including reprojected maps and active
Look Outside overlays. Conversion to the display's RGB565 format still applies.
OSM and OSM fallback retain the existing desaturation/dimming. Styling never
changes cached tile pixels. Both product layouts have pixel checks for original
CARTO colors, OSM fallback, reprojection and Mini Look Outside.

Both product builds and the 477-check UI suite passed. Candidate 0.9.22 is
installed on Mini with verified flash hashes, preserved settings and unchanged
Content 1.0.18. Micro has build/native validation only. This candidate has not
been publicly released; the physical display colors still require user review.

## Provider requirements checked 11 October 2026

[CARTO Basemaps](https://www.carto.com/basemaps/) and [terms updated 29 September 2026](https://www.carto.com/legal/basemap-terms/) require the customer's own key and conspicuous OpenStreetMap/CARTO attribution. They permit direct delivery to end devices, prohibit server caching/proxying and bulk redistribution, limit device/browser cache retention to 30 days, and require deletion when use ends. This implementation uses RAM only and a shorter cap.

The free limits are 5 million monthly requests for non-commercial use or 1 million for commercial use, aggregated across an account's keys in UTC calendar months. Exceeding the commercial allowance requires a paid agreement. Monitor usage and apply appropriate key restrictions in CARTO's dashboard. Website Referer restrictions generally do not fit native firmware requests; do not forge a Referer. The terms also restrict use on moving vehicles and for navigation/aircraft control; this integration is intended for a stationary flight display. Provider requests disclose request metadata and the requested map area; review the linked terms and privacy provisions for your deployment.

## Verification and remaining live checks

Validation on 11 October 2026 passed: the complete native suite (21,346 checks), then 2,923 service checks after the final expiry/revision cases; 17 Python package/publishing tests plus three subtests; the CARTO, firmware, livery, shared-content and place-search JavaScript checks; and the two-product source/assets guard. Final builds passed for both products. OTA images are 6,465,744 bytes for Micro (87,856 bytes remaining) and 6,700,640 bytes for Mini. The Micro flash margin is small; the runtime RAM cache is separate from this flash measurement.

Native service tests cover all endpoints, settings migration/persistence, credential exclusion, cache freshness and memory bounds, style/key invalidation, 30-second update reuse, failure/retry and rendering geometry for both sizes. Setup API tests cover both products, omission/preservation and explicit key clearing, invalid inputs and redacted status. UI tests render both attribution/fallback footers. Browser and JavaScript checks cover the WebUI selection, German text and demand-only preview behavior. Firmware builds and the two-product source boundary are required on both targets.

No real customer key is bundled or used in these tests. Real CARTO style appearance, end-to-end key restrictions/quota behavior and physical-device heap/performance remain live acceptance checks with a user-issued key. A provider watermark returned as an otherwise valid HTTP 200 PNG cannot be detected by this PNG loader; inspect the real-key preview before use. The framebuffer shows static credit text; linked credits are available in the local WebUI and browser preview. No hardware has been flashed and no service account or paid plan has been created.
