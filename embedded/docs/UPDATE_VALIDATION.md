# Update validation — 2026-10-07

Verified locally on Windows; existing working tree was clean before changes.

| Check | Result |
|---|---|
| Source guard and setup provenance | Passed |
| JavaScript syntax | Passed |
| Zig 0.13.0 native domain | 13,517 checks passed |
| Native services, including OTA/binary transfer failures | 1,693 checks passed |
| Native setup, including protected firmware API | 4,563 checks passed |
| Native UI | 225 checks passed |
| Missing-report executable | Passed |
| Livery pack + real native resolver | 5/5 passed |
| Publisher checks, including corrupt cache and interrupted publish | 10/10 passed |
| Python embedded and relevant Raspberry regression | 73 passed, 1 skipped, 3 subtests passed |
| Airport WebUI behaviour | Passed: names, IATA, ICAO, coordinates, city/manual fallback |
| Firmware WebUI behaviour | Passed: explicit install, progress, locked controls, polling interruption, new installed version |
| Firmware release builder | 4 tests passed; also packaged both real compiled images |
| mini_800 PlatformIO | Passed |
| micro_360 PlatformIO | Passed |
| UTF-8 and repeated gzip generation | Passed |
| Diff whitespace and ignored local artifacts/toolchain | Passed |

The Python skip is the pack interoperability check when run without its native
CLI argument; that path was separately executed with `services_tests.exe` and
passed. The reports suite previously broke the runner's numeric-output parser
despite a passing executable. The runner now records it as one executable-level
check and writes a complete `results.json` for all five suites.

New local binaries and test tools remain in ignored build/toolchain directories.
No device was flashed, no release uploaded, no companion firmware replaced and
no irreversible chip security settings changed.

## Still required on real hardware / production workflow

1. Measure cold and repeated livery installs using the serial breakdown; compare
   transfer and final activation separately with the former 0.12–0.13 MB/s.
2. Run publisher cold-cache and warm-cache dispatches and compare phase durations.
   Deploy the reviewed exported publisher/workflow to the livery repository.
3. On both products, install a higher-sequence test firmware explicitly; test
   loss of Wi-Fi, incomplete data, wrong hash/product and power cuts during
   write, verification and after boot selection.
4. Confirm the installed bootloader supports rollback; force a startup failure
   and reset before confirmation, verify the old version returns. Confirm healthy
   firmware after 30 seconds. Test a previously confirmed sequence replay.
5. Validate display/touch, setup HTTP and ongoing traffic/livery/report behaviour
   after OTA. Startup checks cannot prove every peripheral or later task health.
6. Establish signing/key rotation before stronger publisher-authenticity claims.
   Review Micro's approximately 95% application-slot use before adding features.

The requested hardware throughput improvement and few-minute production publish
target are **not yet measured**. This validation does not establish production
OTA reliability or certify release readiness.

## HTTPS pause regression (2026-10-07)

The first Mini hardware install with the batched reader failed after a short
TLS receive gap. In Arduino's NetworkClientSecure, read returns -1 when no
payload is currently available; inherited readBytes can therefore return zero
while the connection remains healthy. The release reader now waits for
available payload, fills the bounded 16 KiB buffer, and uses a 15-second idle
limit since the last received bytes. Disconnection and the overall transfer
limit still fail closed. This reader is shared by firmware and livery updates.

SD transaction errors now retain the underlying rejection reason instead of
being displayed as an HTTP writeToStream failure. Service tests cover receive
gaps, idle timeout, disconnection and preservation of SD error details (1,698
checks); both product builds pass. The corrected Mini was USB flashed with
written-image hash verification and unchanged saved-settings bytes.

Hardware retest installed and activated library 1.0.6 on Mini: all 76,442,933
bytes were verified, 4,666 receive blocks, 569.09 seconds, 0.128 MiB/s average.
Network reading used 13.70 seconds; sink processing used 553.69 seconds.
SD profile: 923 newly written files, 5,574 writes; fwrite 36.80 seconds,
flush/fsync/close 7.16 seconds, verification reads 93.18 seconds, file/directory
boundaries 389.09 seconds, final activation 0.37 seconds. Thus the brief
approximately 0.4 MiB/s start does not establish sustained improvement over the
previous baseline; SD metadata operations dominate this full install.
The preceding corrected-reader attempt lost Wi-Fi after more than 5 MB and
retained library 1.0.3; after a restart the full retest completed. USB info
independently confirms active library 1.0.6 and the existing local maps.
Raw session evidence is kept under ignored embedded/build/livery-fixed-retest.log
and embedded/build/livery-retry-serial.log. This is one Mini hardware run,
not validation of Micro hardware, OTA interruption handling or cold/warm averages.

## Automatic SD layout (2026-10-07)

The release builder now assigns sorted unique full digests to collision-free
short ordinal filenames, distributed into directories with at most 64 images.
Full hashes remain in the index; source artwork and Ink filenames are retained.
The firmware remembers one checked parent path during the current transaction,
with exact directory-boundary checks and reset on new transfers/abort/activation.
No durability, file reread, package hash or atomic activation check was removed.

Validation: 1,716 native service checks, including parent-prefix rejection and
cache reset after abort; 27 Python package/compatibility checks with the real C++
streaming installer, wrong-product/hash rejection, interrupted input and retry;
10 offline publisher failure/retry checks. The path stress test uses 100,000
unique digests with shared prefixes to verify bounded, deterministic names and
deduplication without hash-prefix collisions. Both firmware builds passed.

The production GitHub publisher was updated at
32a351d87863e8b309ed7bdc4d2c04418860ac67, changing only the release builder.
The Mini was USB flashed with image-hash verification and unchanged saved
settings. This does not repackage or reinstall published generations. The next
new Publish uses the layout automatically. In the subsequent user-run Mini
install, version 1.0.8 completed successfully in approximately four minutes,
versus the previous instrumented 569-second run for 1.0.6: about 58% less time
and 2.4 times the effective rate. The four-minute duration is a user estimate,
not a captured profile; package versions differ, so this is an observed result
for one installation rather than a controlled benchmark or a Micro result.

## Completion display (2026-10-07)

After verified activation, the livery status publishes the new installed
version together with the completed duration. Installation time starts when
the device begins the install, before HTTPS setup, and ends after verified
activation; SD queue waiting is excluded. The elapsed_ms field is measured on
the device, retained after completion and cleared for a new check/install.
The WebUI displays duration and total received bytes divided by that duration
only for successful installs with valid metrics, including after page reload.
Older firmware responses still render without a fabricated duration.

WebUI regression checks cover version refresh, device-based progress after
reload, completion duration/average, error display and absent timing fields.

## Differential download validation (2026-10-07)

Six real C++ transaction tests cover Mini and Micro differential installation,
new/changed/reused artwork, mapping moves and removed pairs, exact reconstruction
of the full package, advertised base manifest/hash, complete recovery availability,
wrong product/base, unsafe reuse path, truncation/retry, corrupt local source and
full-payload recovery. These run with the real streaming decoder, SD transaction
and livery resolver rather than a mirrored implementation. The previous 27
package/Raspberry compatibility checks also passed. All 1,716 native service
checks passed, as did both firmware builds and the Livery/Firmware WebUI checks.
Twelve publisher failure/retry tests include verified previous-asset download,
bad checksum/untrusted origin rejection and baseline choice on publication retry.

The first production differential update, 1.0.8 to 1.0.9, downloaded 1,574,421
bytes. The device retained elapsed_ms=364042 (6 minutes 4 seconds). The user
estimated approximately eight minutes. This copying implementation was slower
than the earlier approximate four-minute full update and only saved network
traffic. The live device served the current JavaScript with completion-duration
support and Cache-Control: no-store; an already open older page is a possible
explanation for the missing duration, not a confirmed cause.

The follow-up firmware replaces local image copies with a verified immutable
reference table. Eight real transaction tests now also prove that unchanged
images have no new physical copy, chained deltas resolve to original images,
removed mappings disappear, an interrupted chained update retains the active
library, a corrupt baseline table fails, and a same-version full recovery works.
Physical duration of this reference-based implementation is still unmeasured.

Publisher deployment: GitHub main commit
8ac0d37 (verified differential assets plus complete recovery fallback).
The Mini was USB flashed with written-image SHA verification and unchanged
saved settings. Installed library 1.0.8 and existing maps are retained; this
firmware update does not install a new livery release or dispatch publication.


## Complete livery installation restored (2026-10-07)

At the owner's request, device update selection always uses the complete
`planeslate-update-v1` payload. Differential feed entries are ignored, and
future publisher runs neither download a previous package nor generate delta
assets. The two-level directory layout with short 8.3-compatible PNG names,
full payload/file checksums and atomic activation remain unchanged. The GitHub
conversion cache remains enabled. Existing installed reference-based libraries
remain readable until a complete package replaces them; published releases
are not modified.

Both production firmware variants built successfully. Thirty package,
Raspberry/Ink compatibility and real transaction tests passed, including
complete recovery of reference-based installations. Twelve publisher tests
passed. Publisher main commit: a82b3c4. A new physical full-install timing is
still required; no speedup is claimed from the build/test results.

Mini USB deployment completed with written-image hash verification. The device
returned online at 192.168.178.96 with the saved Roggwil location, mounted SD
and verified installed library 1.0.10. A read/check action selected the full
1.0.10 payload (78,538,033 bytes), despite the release still advertising a delta.
No library reinstallation or new release was started during this change.
