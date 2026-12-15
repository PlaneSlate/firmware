# Device WebUI refactor

## Phase 1: inventory and baseline

This concerns the local device setup page, not the online Cloudflare Admin. Exactly two products share `web/index.html`, `web/app.js`, `web/style.css` and their deterministic gzip assets. `web/provenance.json` verifies assets; `tools/build_setup_assets.py --web-only` regenerates them. `src/esp_setup.cpp` serves assets and passes requests to `lib/setup/src/setup.cpp`. Existing dirty repository work is preserved; pre-change files and hashes are saved in `work/webui-refactor/`.

Existing navigation: Device (display/mode, language, location, device name/URLs), Aircraft (ground/radius, interactions, selection, Special Aircraft, interests, Look Outside), Connection (Wi-Fi, ADS-B.lol), Updates & status (reporting, automatic/manual content updates, firmware, diagnostics, maintenance).

| Existing controls / settings | New destination |
| --- | --- |
| Place/airport search, selected location, manual name/latitude/longitude, timezone name/rule, radar radius | Location |
| Local / Track a Flight mode, flight number, ground aircraft, Closest / Interesting selection | Aircraft → Aircraft Selection |
| Special Aircraft highlights and priority | Aircraft → Aircraft Selection |
| Prefer my interests, categories, aircraft types, families, airlines, catalog retry and category help | Aircraft → My Interests |
| Enable Look Outside, All / Custom, maximum distance/altitude | Aircraft → Look Outside |
| Language, metric/imperial, knots/system speed | Display → General Display |
| Brightness, airline logos, Mini map gestures and return-home timeout | Display → Appearance |
| Concurrent map-style work: OSM/CARTO style, session key/removal and map preview | Display → Appearance |
| Screen orientation | Display → Screen Orientation |
| Auto Rotate, separate Local / Tracking enabled screens and three durations each | Display → Screen Rotation |
| Network scanning/picker, hidden SSID, password reveal, open-network choice | Connection → Wi-Fi |
| ADS-B.lol provider (fixed, no key/account) | Connection → Flight data |
| Device name, local WebUI, permanent NFC URL, IP URL, mDNS state | Connection → Local access |
| Product/firmware/SD/library/traffic/TODAY state | System → device information / collapsed diagnostics |
| Automatic common updates, manual content check/install, counts/progress/version/last success | System → Liveries & Catalogs |
| Manual firmware check/install, version/progress/errors/reboot lock | System → Firmware |
| Voluntary missing reporting, restart, confirmed reset | System → reporting / maintenance |
| Shared save feedback and Save settings | Shared conditional sticky Save Bar |
| Setup hotspot instructions, QR and GeoNames attribution | Shared footer |

All serialized keys retain their existing meaning. `/api/settings` accepts the complete settings object; validation and atomic `SettingsStore` remain authoritative. Settings use bounded JSON and alternating checksum-protected NVS records (`settings.a` / `settings.b`) on hardware. No new persistence layer is needed. Password omission preserves the saved password for the same SSID; a changed SSID requires valid credentials or explicit open-network selection. Local mode still needs a valid location/timezone; tracking keeps its existing flight and separate screen rules. Interests remain OR within fields / AND across fields, with the existing Special Aircraft scoring. Firmware/content actions retain their separate endpoints and mutual exclusion.

Routes: GET `/api/status` and local assets `/`, `/app.js`, `/style.css`, `/timezones.json`, `/cities.json`, `/airports.json`, `/look-catalog.json`, `/setup-qr.svg`; protected POST `/api/settings`, `/api/places`, `/api/wifi-scan`, `/api/restart`, `/api/reset`, `/api/firmware-update`, `/api/content-update`. Existing compatibility `/api/livery-update`, `/api/catalog-update`, `/api/update-all` remain backend-only. Nonce, Origin and request size checks remain unchanged. All search datasets and saved settings remain local.

Baseline builds: both pass. Micro RAM 68,768; ELF flash 6,425,214; actual binary 6,451,696 / 6,553,600. Mini RAM 51,936; ELF flash 6,539,634; binary 6,684,352 / 13,107,200. Exact raw/gzip asset sizes and hashes are recorded in `work/webui-refactor/baseline.json`. Existing four WebUI VM suites pass. Native setup/domain/services/UI/report suites, package tests, asset provenance and production build guards remain available.

Gate: every existing field and action has a destination above. All implementation phases must be validated in order. Hardware connection transitions, display/touch and physical SD/power-loss recovery require separate device tests; a local setup preview simulates radio/device actions while using the real C++ setup API.

## Phases 2–7: implementation and gate evidence

Navigation is Location → Aircraft → Display → Connection → System in both languages. Existing controls are moved into five panels inside the original form, retaining their IDs and payload keys. Keyboard arrows/Home/End operate the tabs. Phone navigation wraps into two rows so all tabs remain visible. The inventory test checks every input destination, unique IDs, the single form, navigation order and existing endpoints.

Location retains the local `/api/places` search and manual coordinates. Browser tests selected LSZH and checked Zurich coordinates and the timezone; the search regression covers names, IATA/ICAO, stale results and manual timezone override. The additional **Use current location** action requests browser geolocation only on a click, with a 15-second timeout. It fills coordinates, a generic location name and, when available, a supported browser timezone. This timezone is explicitly described as a browser suggestion, not a geographic boundary lookup. Manual timezone overrides survive. Coordinates remain a draft until Save. Denial, timeout, unavailable/insecure browsers and edits made during lookup retain existing inputs. Device HTTP origins normally cannot use browser geolocation; the page explains the HTTPS/localhost requirement and keeps offline/manual selection available. No reverse-geocoding service or new cloud endpoint is added.

Aircraft separates selection, interests and Look Outside; product visibility and all scoring/filtering code remain unchanged. Display groups language/units, appearance, orientation and compact rotation rows. Separate Local/tracking screen flags and durations retain their validation and serialization. Browser checks confirmed Mini-only gestures, Micro-only selection and save/reload persistence. Connection retains Wi-Fi/provider configuration and adds URL copy with Clipboard API and a local HTTP fallback. System groups information, paired content updates, separate firmware, reporting and initially collapsed diagnostics. Missing content versions have meaningful fallback text even before a successful status response.

The shared Save Bar compares the current draft with the last acknowledged submission. Search inputs are transient, favorite sets are sorted and equivalent numeric values do not create changes. Tab navigation and status polling keep the draft. Reverting changes hides the bar. Full-form validation opens the appropriate tab/section; one existing settings POST saves all fields. Busy state blocks duplicates. Validation failures keep inputs; interrupted/unconfirmed responses retain the draft and permit retry. Edits made during an in-flight save remain dirty afterward. Submitted Wi-Fi/CARTO secrets are cleared only if those inputs still match the submitted values. A status refresh failure no longer references an out-of-scope response variable.

New labels and feedback use the existing English/German translation dictionary. Browser checks cover 320, 390, 820 and 1280 pixel layouts, no horizontal overflow, at least 44 pixel action targets, keyboard tab navigation and a visible input above the sticky Save Bar. Final phone screenshots show the wrapped navigation; viewport overrides were reset after testing.

## Phase 8: final verification and resources

All shared native suites pass: **21,346 checks** (domain 13,525; services 2,777; setup 4,749; UI 294; report 1). The report's C/C++ source hashes match the final source snapshot. Six WebUI VM suites pass: airport/place search, firmware, livery, common content update, settings save state and browser geolocation. Two Python inventory/localization tests pass. Offline asset provenance and source-boundary guards pass. Both production firmware builds pass with actual OTA binary checks.

| Measurement (bytes) | Baseline | Final | Change |
| --- | ---: | ---: | ---: |
| index.html raw / gzip | 15,698 / 4,930 | 19,423 / 5,866 | +3,725 / +936 |
| app.js raw / gzip | 56,131 / 17,309 | 72,739 / 21,904 | +16,608 / +4,595 |
| style.css raw / gzip | 6,251 / 1,989 | 8,371 / 2,529 | +2,120 / +540 |
| Total compressed WebUI | 24,228 | 30,299 | +6,071 (25.1%) |
| Micro static RAM | 68,768 | 68,888 | +120 |
| Micro ELF flash | 6,425,214 | 6,440,430 | +15,216 |
| Micro actual OTA binary | 6,451,696 | 6,466,912 | +15,216 |
| Mini static RAM | 51,936 | 52,072 | +136 |
| Mini ELF flash | 6,539,634 | 6,555,924 | +16,290 |
| Mini actual OTA binary | 6,684,352 | 6,701,808 | +17,456 |

These are combined working-tree measurements: concurrent map-style/CARTO changes were preserved, so their code, fields and translations are included in the comparison. WebUI growth comes from grouping/accessibility markup, translations, draft/error handling, copy and location actions, plus those concurrent fields. There is no new framework or package. Micro has 86,688 bytes remaining in its actual OTA slot; Mini has 6,405,392. Static RAM is the linker measurement, not a hardware heap/latency benchmark. Existing local settings/traffic/assets and settings authorization, Origin/nonce checks, bounded validation and atomic writes retain their architecture.

## Phase 9: delivery and limits

Changed refactor files: `web/index.html`, `web/app.js`, `web/style.css`, their three gzip files and `web/provenance.json`; `tests/test_settings_web.js`, `tests/test_geolocation_web.js`, `tests/test_webui_inventory.py`; `tests/setup_tests.cpp`, `tools/setup_preview.py`; this document and `docs/LOCAL_SETUP.md`. Preview changes add a product selector and the real local PlaceSearch using bundled datasets; Wi-Fi, restart and device actions remain simulated. Preview firmware/content installation is not supported, so an “Unknown action” response in its System screenshots is a simulator limitation; update behavior is covered by the native/VM suites.

[Screenshot gallery](../../work/webui-refactor/report.html) contains all five desktop English and mobile German tabs. [Baseline](../../work/webui-refactor/baseline.json) and [final assets](../../work/webui-refactor/final-assets.json) retain sizes and hashes. Inventory and settings/API tests, both product previews and builds cover the functional gates in the host environment.

Not performed: physical Mini/Micro flash, real Wi-Fi channel/reconnection and mDNS checks, browser GPS/permission accuracy on a phone, real SD/update installation and power-loss recovery, physical screen orientation/touch/rotation and hardware memory/latency measurements. No production deployment or release is part of this refactor delivery. The secure-context geolocation limitation on the normal device HTTP origin is explicit rather than replaced with a cloud proxy.

### Subsequent requested Mini flash

On 2026-10-11 the connected Mini was flashed with this local build via COM7. The installer confirmed ESP32-P4 revision 302 / 32 MB, validated the partition layout, verified written hashes and confirmed the NVS settings checksum was unchanged. After reboot the application replied with `ok: true`, `sd: true`, livery library `1.0.15` and maps `local-maps-20261003b`. Firmware binary size: 6,701,808 bytes. Evidence: `work/webui-refactor/mini-flash-result.json` (segment hashes and application response); the pre-flash partition/settings backup stays local. The Micro was not flashed. Physical touchscreen, phone GPS and update/power-loss scenarios remain unverified. This local flash does not publish a new online firmware release.
