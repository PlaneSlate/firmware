# Local data and SD integration — 0.4.0 development

The boot program now starts a dedicated data task. It mounts the product's card, queries ADS-B.lol directly after Wi-Fi/location/secure clock are available, filters locally, maintains current-day identities on SD and verifies a local livery for the selected aircraft. No PlaneSlate server is contacted. Display, touch and interactive tracking are still integration work; this is not release firmware.

## Board storage contracts

- **Micro:** SDMMC one-bit mode, CLK14/CMD17/D0=16, 10 MHz. The TCA9554 at address `0x20` uses SDA11/SCL10. SD D3 is held high using output register bit 3; only that bit is changed in output/configuration registers. Waveshare's one-based `EXIO_PIN4` corresponds to schematic `EXIO3`. The output latch is set before changing direction. Other display/touch/power outputs are preserved. A later display driver must share ownership of the expander, including read-modify-write transactions; it must not reinitialize all outputs.
- **Mini:** SDMMC slot 0 IOMUX, CLK43/CMD44/D0..D3=39..42, four-bit 20 MHz, on-chip power channel 4. Slot 1 is reserved for the existing ESP-Hosted C6 Wi-Fi link (CLK18/CMD19/D0..D3=14..17). The adapter uses IDF directly, avoiding the generic evaluation-board variant's GPIO45 card-power switch. LDO ownership is coordinated with Arduino's power manager. Slot 0's pin fields are zero as required by this pinned IDF implementation, rather than GPIO-matrix assignments.

Both mounts explicitly disable formatting. Missing/unreadable cards retry after 30 seconds. Mounted cards are probed every five seconds and unmounted on a failed probe, after the previous worker operation has closed its files. Use a FAT32 card. A failed mount is never permission to erase data. Real card insertion/removal, Wi-Fi coexistence, controller cleanup/retry and power behavior need physical tests.

Evidence: the official [Micro resources](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85/Resources-And-Documents) link the [demo archive](https://drive.google.com/file/d/1sOXcEqyUIieougwPozj5q5Z8X1xILjIs/view) and schematic. The archive's `Arduino/examples/LVGL_Arduino/SD_Card.cpp`, `SD_Card.h`, `TCA9554PWR.cpp`, `TCA9554PWR.h` and `I2C_Driver.h` establish the one-bit arrangement. The demo's optional automatic formatting is intentionally not used. The [Mini hardware audit](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-XC/blob/main/docs/HARDWARE.md) and [SD example](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-XC/blob/main/examples/arduino/examples/08_SD_Card/08_SD_Card.ino) establish its card pins. The installed pinned SDK's SD_MMC implementation and ESP-Hosted configuration establish IOMUX initialization, power management and slot allocation. No vendor demo source was copied into the firmware.

## Ownership and storage

`LiveData` is a hardware-independent coordinator of existing provider, local filtering, NOW, TODAY and livery services. The ESP task is its only owner. HTTP, card mounting and file/hash operations run there, outside the setup/UI task. Mutexes protect owned input/output copies; no mutex spans network or card operations. Worker input excludes Wi-Fi credentials. The main task alone changes the timezone and converts trusted UTC into the local day, including the existing IANA transition rules. The worker never reads mutable settings or global timezone state.

The card root holds the manual pack's `library/manifest.json` and immutable generations. Daily alternating records live separately in `planeslate/daily/`; the adapter creates only those application directories. No flight positions, routes or historical sightings are persisted. The existing settings-only reset remains explicitly labeled; it does not erase artwork or daily records.

Only successful, freshly polled Local Traffic observations enter TODAY. Offline or failed provider requests keep the previous useful traffic view without counting it again. Midnight rollover runs even offline and restores zero/current-day totals without adding yesterday's retained aircraft. Context changes during a blocking request discard its result and request fresh data. Settings changes invalidate the old area's traffic. Poll intervals remain 30 seconds awake, five minutes asleep, with provider backoff/Retry-After preserved.

TODAY Aircraft is the day's cumulative set of individual aircraft, not the sum
of refresh sightings. Known registrations are deduplicated across ICAO24s;
unknown registrations use distinct ICAO24s. Counts survive restart and reset
at the trusted local date change. Area/radius changes within the same day do
not remove aircraft already observed earlier that day. Tests cover 100 repeated
refreshes, changed callsigns, registration spelling variants, distinct ICAO24s
with one registration, sparse/later metadata, restart, legacy record upgrade,
ground vehicles and midnight rollover.

SD absence or failed writes make TODAY unavailable and mark missed observations for this boot/day. There is no unbounded RAM backlog during storage failure; observations seen only during an outage cannot be recovered. Existing committed identities remain intact, including after restart. The incomplete-coverage warning is currently a volatile diagnostic, not a persisted completeness guarantee. Failed day initialization retries at a bounded interval. Corrupt daily records are reported, never silently reset.

Livery resolution is entirely local. The selected aircraft's type/airline/layout result is reused for up to one minute, then the local manifest/index/asset are revalidated; selection changes with a different key resolve immediately. Card removal invalidates cached paths. Only the selected aircraft is resolved; no network livery lookup, reporting or update download is added here. Large-library scan timing and heap/stack high-water marks require hardware measurement before rendering integration.

The local Web UI's existing maintenance section now shows live worker, SD, TODAY and livery diagnostic text. It exposes no observation list or flight history. It continues to state that the panel driver is not connected.

## Validation and next stage

Native integration cases cover setup/clock gating, fresh counts, deduplication, retained views after errors, offline midnight rollover, changed-area invalidation, context changes during HTTP, restart restoration, SD loss/recovery, bounded storage retries, local livery selection and reduced sleep polling. Existing provider, atomic-write, manifest, timezone and setup tests remain in the suite. Both processor targets and the selected Raspberry regression suite must pass; preserved Raspberry source is also compared byte-for-byte with the assessment archive.

No physical board is available. The current Mini pre-revision-300 silicon build profile and C6 firmware compatibility remain unconfirmed. Next: display/touch drivers, local rendering, genuinely distinct compact/large layouts and on-device controls, followed by physical validation. Worldwide tracking domain/provider behavior is already tested but still needs its UI and worker command integration. Livery updates/reporting and firmware release packaging remain separate stages.
