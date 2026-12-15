# Micro ADS-B connection investigation — 2026-10-13

The user reports repeated ADS-B outages on Micro while its WebUI stays available
and Mini keeps receiving traffic. Four parallel status comparisons confirmed
Micro 0.9.32 online with `Provider connection failed (-1)` and rising traffic
ages 822–867 seconds; Mini remained online with ages 11–31 seconds.

The USB port is inside the case and cannot be reached with the available
straight data cable. Do not ask the user to dismantle the case again for logs.
One authorized local API restart preserved settings and initially received
traffic (the cached population changed from seven to eight), but later samples
again showed the same error and traffic ages 1185–1230 seconds. Restart is not
a verified fix. DNS, TLS and memory pressure cannot be distinguished from -1
alone; do not claim any of them as the established cause.

Diagnostic candidate 0.9.33 / sequence 25 adds bounded numeric diagnostics to
the existing local `/api/status`, after the existing Host check:

- uptime, RSSI, free/largest/minimum internal heap, free PSRAM;
- actual traffic HTTP/TLS error, start time, duration;
- traffic attempts, failure count and consecutive failures;
- internal heap and largest block before that traffic HTTPS request.

The transport snapshot uses a short critical section and contains no SSIDs,
credentials, keys, coordinates, aircraft or request URLs. It does not add data
requests, change polling, restart automatically or modify device settings.
Current heap values are sampled only when the already existing status is read.

Both production builds pass the product boundary, offline asset guard and OTA
capacity check. Full native results: 25,782 checks passed. Display preview,
firmware and content WebUI regressions passed. Candidate files and source
receipts are in `work/web-display-preview/firmware-0.9.33-diagnostics/` and the
neighboring diagnostic receipts. No device update or publication is implied by
this preparation.

The user authorized publication and WLAN installation only on Micro. Release
0.9.33 is public with ten hash/size-verified assets. The first download reached
verification but did not result in a confirmed version change; Micro continued
on 0.9.32. This is not proof of a specific rollback cause. A second explicitly
authorized diagnostic retry was observed at one-second intervals and confirmed
0.9.33 running for more than the 60-second acceptance interval, with Content
1.0.20 sequence 5 retained. Mini remains on 0.9.32. Early diagnostics: RSSI
-51 dBm, 3 successful traffic requests (HTTP 200, TLS 0), approximately 93–96 KB
free internal heap and a 43 KB largest block.

The bounded acceptance observation is complete: 88 samples from uptime 6.2 to
368.6 seconds, twelve completed ADS-B requests, all HTTP 200/TLS 0, zero traffic
failures, maximum observed traffic age 43 seconds, RSSI -51 to -52 dBm. Internal
memory fell temporarily to a 23,160-byte minimum during other work; the last
traffic request started with 101,156 bytes free and a 31,732-byte largest block
and succeeded in 625 ms. This does not prove that memory caused the previous
outage or that the outage is permanently fixed. No background monitor or
automatic restart was installed. User long-run observation remains necessary.

Release: https://github.com/PlaneSlate/firmware/releases/tag/firmware-0.9.33
The first unconfirmed attempt and the successful retry are distinct from the
separate known Mini OTA verification issue. Do not call the first attempt a
confirmed startup rollback without reset/OTA-state evidence.

## Reproduced allocation failure and correction

The user reported recurrence while 0.9.33 remained reachable. At uptime
3,118,494 ms, traffic age was 1,711 seconds. Attempt 55 returned HTTP -1 and
TLS -32512 after 61 ms, with 10 consecutive failures. RSSI was -51 dBm;
the attempt started with 75,092 internal bytes free and a 31,732-byte largest
block; current PSRAM had 6,891,232 bytes free. The internal minimum was
12,892 bytes. The installed MbedTLS headers identify -32512/-0x7F00 as
`MBEDTLS_ERR_SSL_ALLOC_FAILED`. The actual Micro SDK config selects
`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`, whose Espressif allocator requests
`MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT`; free PSRAM cannot satisfy it.

Candidate 0.9.34 registers the supported MbedTLS runtime allocator once during
setup before Wi-Fi or TLS tasks start. It follows ESP-IDF's external allocation
mode exactly: calloc through `MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT`, free through
`heap_caps_free`, overflow rejected, absent PSRAM reported, no silent internal
fallback. The hook is Micro-only; Mini is unchanged. It does not disable CA
validation or change network request rates. Target builds and allocator tests
pass. Release 0.9.34 was published; USB delivery and bounded device validation
are recorded below. Long-run validation is still pending.

After delivery: read diagnostics throughout fresh polls, the next failure and
recovery. Distinguish a TCP/DNS/connect error with TLS zero, a specific negative
TLS code, low contiguous internal memory, and provider HTTP errors. Resolve the
measured cause and verify sustained recovery. Preserve the known Mini OTA
finalization defect as separate work.

The Web Installer is a local draft under `website/installer/`, with real public
0.9.32 and Content 1.0.20 assets staged and six host tests passed. Its USB
hardware acceptance, deployment and browser delta reuse are still outstanding.
The user requested the Micro investigation during this work; the installer
has been put aside until the connection issue is understood.

## USB recovery and acceptance — 2026-10-13

Two WLAN installation attempts downloaded all 6,538,496 bytes and entered
verification, but subsequent status remained 0.9.33. Neither attempt observed
0.9.34 running. The exact failure stage remains unknown; do not describe this
as a confirmed boot rollback. No further blind WLAN retry was performed.

After the user connected Micro on COM8, USB checks confirmed ESP32-S3 revision
2 and 16 MB flash. The immutable public 0.9.34 segments were hash checked and
written with esptool verification. NVS digest before/after matched. The
restarted application confirmed SD availability and Content 1.0.20; WLAN
status independently confirmed firmware 0.9.34.

Six minutes of bounded observation captured 36 status samples, uptime 13.1 to
365.4 seconds, twelve ADS-B attempts, HTTP 200/TLS 0, zero traffic failures
and no restart. Internal minimum remained 59,300 bytes. This confirms the
correction's initial operation, not permanent recovery. No background monitor
was left running. Evidence is in
`work/web-display-preview/micro-flash-result-0.9.34-usb.json` and
`work/web-display-preview/micro-health-0.9.34-usb.json`.

Mini remains on 0.9.32. Firmware 0.9.35 is an unpublished USB setup draft;
none of those changes were flashed during this recovery. WLAN OTA
finalization/activation diagnostics remain separate outstanding work.

## Recurrence after the short test — 2026-10-13

The user reported another data outage on 0.9.34. The WLAN status response sent
headers but timed out reading the body. Two USB `n` observations still showed
station online at 192.168.178.27, RSSI -80/-84 dBm, but only 11,212 and 14,240
bytes of free heap. This is substantially below the earlier 59,300 minimum;
no fresh specific TLS code was obtained in these observations. Weak reception
is also present and must not be excluded as a contributing cause.

Source inspection found historical CatalogResolver caches capped at 256 full
identities and route caches capped at 1,024 entries with 30-minute lifetimes.
The local 0.9.35 candidate limits Micro catalog caches to 32 entries plus an
estimated 16 KiB retention budget, and route caches to 64 entries, evicting
older routes instead of refusing all new lookups. Current snapshots retain
shared metadata; retrieval budgets and certificate validation are preserved.
New data-worker serial diagnostics include cache counts. Stress tests with
300 identities and routes pass and verify eviction/re-fetch. This is a tested
memory bound, not yet proof that these caches caused the observed outage.

Both target builds and native suites pass. The user authorized a local USB
test of 0.9.35; no public publication occurred.
The candidate also contains the requested USB setup protocol and faithfully
preserves selection/custom Look Outside choices when saving settings.

The immutable candidate was flashed over COM8 with hardware revision/flash
guards and matching NVS digests. Application info confirmed Content 1.0.20 and
USB setup protocol 1; a separate USB status confirmed Micro/version 0.9.35.
On-device USB setup testing confirmed a completed Wi-Fi scan with two networks,
no exported password/CARTO key/HTTP nonce, and a same-values settings save with
location, password presence, language, brightness, orientation, watchlist,
selection mode, Special priority and custom Look Outside choices preserved.
An initial PC test omitted the required provider field and received a validation
rejection; the installer basic-field filter and test were corrected to retain
that field, then the on-device save passed.

The completed twelve-minute USB observation collected 167 numeric samples.
Traffic attempts advanced from 7 to 28 and failures from 1 to 4: 21 further
requests, 18 successes and three provider rejections (HTTP 420, 429, 429).
All sampled TLS codes were zero. The device backed off and recovered on its
own. One failure already existed before this observation; its cause was not
captured. Sampled free heap ranged from 49,228 to 106,288 bytes; pre-traffic
internal free never fell below 83,496. Catalog retention reached and stayed
at 22 entries under the estimated 16 KiB budget; route retention reached 16.
RSSI was -30 to -32 dBm, so this observation does not reproduce the earlier
weak-reception condition. The USB monitor ended and released COM8.

Final independent WLAN status at uptime 1,059,062 ms confirmed 0.9.35 online,
ten aircraft, traffic age 32 seconds, last HTTP 200/TLS 0 and no additional
failures (32 total attempts, four failures). Current internal free was 69,224,
boot minimum 39,764. Longer endurance and weak-reception tests remain open;
neither permanent recovery nor the full cause of the 0.9.34 outage is proved.
Evidence: `work/web-display-preview/micro-observation-0.9.35-usb.json` and
`work/web-display-preview/micro-usb-setup-0.9.35.json`.

Provider documentation states its rate limits vary with environment load:
https://github.com/adsblol/api/blob/main/README.md . This corroborates treating
HTTP 429 separately from TLS allocation failures, not a specific guaranteed
quota or a diagnosis of every HTTP 420 response.
