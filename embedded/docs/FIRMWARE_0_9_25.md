# Firmware 0.9.25 — published 12 October 2026

Release: https://github.com/PlaneSlate/firmware/releases/tag/firmware-0.9.25
Firmware sequence: 17. Exactly two production products: Mini and Micro.

Missing Livery, Airline and Aircraft ledgers now retain at most 256 reservations
without blocking every new identity when full. A new identity retires the
earliest-expiring reservation. Existing retained identities remain deduplicated;
failure backoff, one send per minute per category, persisted restart suppression
and validation of corrupt state remain in place. Native regression fixtures
cover full ledgers on both product identities. No production test reports or
catalog deletion were used.

The release also includes the previously unpublished Mini prepared place index,
safe query cache/prefix ordering, incremental 1 KiB source-digest processing and
transient allocation regression guard. Micro retains streaming place search.
Positron and Voyager use 80% map brightness without further desaturation;
Dark Matter and overlays preserve their brightness. OSM behavior remains as
before. Missing Airline status exposes aggregate delivery diagnostics.

Validation passed: 25,700 native checks (13,525 domain, 2,826 services, 8,871
setup, 477 UI and reports suite); 20 firmware/content publication tests; both
production builds, source boundary/provenance and actual OTA partition guards.
Micro OTA: 6,525,664 / 6,553,600 bytes. Mini OTA: 9,861,872 / 13,107,200 bytes.
All ten GitHub asset sizes and SHA-256 digests match local artifacts. Publication
confirmed `draft=false`, `prerelease=false` and the latest-release identity.

Physical validation of the preceding candidate 0.9.24 on Mini confirmed the
256-entry Airline capacity issue, corrected delivery of actual observation
N503RP, stable startup/WLAN/current traffic, preserved NVS/SD Content 1.0.18 and
prepared search index. The additional 0.9.25 Livery/Aircraft changes have native
and build validation. 0.9.25 was not flashed on either device in this publication
task; Mini's last verified installed firmware remains 0.9.24. Physical Micro
checks remain deferred. SD transfer progress/throughput/delta work remains open.

Immutable local release artifacts and publication receipts:
`work/reporting-release/`. Existing unrelated workspace changes were preserved;
no source commit was created for this release.
