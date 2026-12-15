# Firmware 0.9.30 — installation stability

Public release: https://github.com/PlaneSlate/firmware/releases/tag/firmware-0.9.30

Sequence: 22. Exactly `mini_800` and `micro_360`.

File installation now uses an exclusive Installing Files screen on Mini and Micro, with byte percentage, transfer/verification/activation phases and checked-file counts. USB content recovery, paired Wi-Fi content updates and OTA firmware installation share the display treatment. Normal traffic, route, tile and Missing-report jobs pause during installation; normal rendering and touch handling pause as well. Maintenance cancellation is separate from a provider failure, so it cannot create data backoff or a five-minute map fallback. Local status and installation transport remain available.

USB serial intake is bounded and batched, negotiated progress heartbeats keep long finalization alive, and final success still requires the actual activation response. The USB installer can reuse verified unchanged images when an exact previous full package is available locally, with product/version/sequence/manifest guards and a full recovery fallback. OTA delta publication is not part of this release. Final Mini streaming write measurement: 1 MiB in 10.6 seconds with 4 KiB chunks (96.6 KiB/s); this is not a full-package activation benchmark.

Content update polling has a 10-second status timeout and connection-recovery message; it retains progress and does not retry installation actions automatically. Normal WebUI refresh pauses during installation. Verification and activation have distinct messages and file counts. Mini full Special Aircraft descriptions use 24-pixel body text and 32-pixel line pitch with scrolling. Radar maps now support every configured home radius, fixing blank maps at 20 km radius/40 km span while preserving tracking spans.

Validation: both production builds and OTA size/source guards passed, 25,733 shared native checks, 50 host/release/package tests plus two subtests, and content/firmware WebUI tests passed. The actual public Mini Content 1.0.20 package passed hashes, references and the real native decoder (22,732 checks). Candidate 0.9.29 on Mini confirmed preserved NVS, complete Voyager display, live traffic/reporting, paused installation requests and successful post-install resume. A monitored paired Wi-Fi retry installed Content 1.0.20 in 371.7 seconds without a captured restart. The first user attempt lost its WebUI connection and was manually restarted; its original cause was not established. The 0.9.30 WebUI robustness changes are native/build tested; Mini flash acceptance follows publication. Micro hardware acceptance and the two-device endurance run are pending.

Feature freeze follows Mini/Micro acceptance: correctness and stability fixes only, then Web Installer development.

Release receipt: `work/sd-transfer/firmware-publish-0.9.30.json`; native source checksums: `work/sd-transfer/native-results-0.9.30.json`. Mini flash acceptance is recorded after verified write/read-back.

Mini release flash acceptance: ESP32-P4 revision 302 / 32 MB, all four flash segment hashes verified, NVS preserved; application USB read-back confirmed valid Content 1.0.20, sequence 5 and no active transfer. Receipt: `work/sd-transfer/mini-flash-result-0.9.30.json`.

Micro release flash acceptance: ESP32-S3 revision 2 / 16 MB, all four segment hashes verified and NVS preserved; application USB protocol responded with SD mounted and legacy library 1.0.1. Content update and online/device display acceptance remain to be confirmed. Receipt: `work/sd-transfer/micro-flash-result-0.9.30.json`.
