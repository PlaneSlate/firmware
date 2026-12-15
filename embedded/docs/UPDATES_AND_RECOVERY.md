# Firmware and livery updates

The common-content implementation supersedes separate catalog/image network updates: [CONTENT_UPDATE_PLAN.md](../../docs/CONTENT_UPDATE_PLAN.md). The WebUI uses one common check, preview and paired update; firmware is separate. Legacy USB single-component updates cannot activate after a shared installation. Shared USB recovery accepts the common .psu stream.

## Mini ESP32-P4 v1.3 OTA

Build `mini_800_v13` with the Pre-v3 SDK and 360 MHz CPU profile. The
firmware uses the dedicated `mini-p4-v1.3-ota` manifest release and verifies
that the running chip reports revision 103. The manifest requires an exact
revision match and a versioned v1.3 application URL. The inactive slot is
verified for SHA-256, firmware identity and the Pre-v3 hardware marker before
it becomes bootable. The installed v1.3 USB test release needs a one-time USB
update to a build with this OTA client.

Stage the OTA application and manifest with
`python embedded/tools/build_firmware_release.py --mini-v13-ota --build-root BUILD_DIR --output NEW_DIR --version VERSION --sequence SEQUENCE --patch-notes NOTES.json`.

Every new firmware publication requires a UTF-8 JSON file with non-empty `de` and `en`
strings. Each language accepts up to 600 UTF-8 bytes of plain text with optional line
breaks. The publication manifest stores those texts in `patch_notes` on the firmware
entry. Pass the same notes to the matching Mini v1.3 build. Add `--stage-web-installer`
to that command when staging the complete v1.3 USB package for the Web Installer.

With automatic firmware checks enabled, PlaneSlate checks once per week when online
and displays a compatible offer in the selected device language. **Later** dismisses
the reminder for that release. Updates remain available manually. The preference
defaults to on and is shared by the device settings, local WebUI and USB setup.
The manifest expects the application on the versioned `mini-p4-v1.3-ota-VERSION`
release. A future rollout can update the manifest asset on the `mini-p4-v1.3-ota`
release once the versioned application has passed hardware testing. These releases
must stay out of the stable `latest` firmware feed used by other devices.

Current device status (2026-10-15): firmware 0.9.45, sequence 37, published and
confirmed on both products over USB with settings preserved. Mini retains
content 1.0.20 and Micro 1.0.21. Common-content installation has been exercised,
but the complete interruption/recovery matrix remains open. Both products have
failed network firmware finalization after receiving an intact candidate;
successful USB installation does not establish OTA recovery. See the
[current Phase 3 evidence](../../docs/PHASE_3_WLAN_UPDATES_RECOVERY.md).
The dated implementation notes below retain their historical scope.


Local catalog storage and verified USB transfers are documented in
[`LOCAL_CATALOG_FORMAT.md`](../../docs/LOCAL_CATALOG_FORMAT.md). The SD manager
now accepts an independent data-only catalog package. Catalog OTA feeds,
automatic scheduling and registration-first rendering are still pending; this
does not claim a finished three-component updater.

Implementation status (2026-10-07): host-tested and compiled for both products;
new OTA and throughput improvements still require physical validation. Nothing
in this change flashes a device or publishes a release automatically.

## Livery performance

### Differential downloads

New publishers retain each complete v1 recovery payload and optionally add a
v2 differential payload against the immediately preceding stable release.
The device feed advertises its exact baseline version and manifest SHA-256.
Firmware selects it only when both match the currently active SD library;
other starting versions and older firmware use the complete v1 payload.

A v2 record with `reuse` carries no image bytes. The SD worker verifies the
source is inside the declared baseline generation and reads and hashes its local
bytes. Unchanged images stay in place. A sorted, fixed-record `reuse.bin` table
maps canonical new-generation names to their verified physical images. Chained
updates resolve the previous table to physical paths, so reference chains do not
grow. The baseline table is verified once and kept open during installation;
binary search uses bounded memory independent of library size. The new table
is synced, reread/hash-verified and renamed before its path/count/hash is saved
with the atomic active-manifest record. Newly downloaded images retain their
normal fsync/reread/rename verification. The complete new index is always sent,
so changed mappings and removals apply together at activation. Lookup checks
the selected reference's size/hash and validates the actual PNG as before.

Old generations must remain on the card while referenced; no automatic garbage
collection is implemented. A full recovery install does not use a reuse table,
including recovery of the same version. The on-wire v2 format and publisher
remain compatible: this optimization only changes firmware storage behavior.

All records, including reused files, participate in the new generation's plan
hash. The differential payload's overall hash must match before activation.
Any failed differential attempt aborts staging and queues one complete-payload
attempt for the same version. No fallback loops occur, and the active manifest
stays unchanged until final verification. Elapsed time includes both attempts.

The publisher fetches baseline full streams from verified stable GitHub assets
with exact size and GitHub SHA-256 checks. Redirects remain limited to the
existing GitHub download origins; credentials are not forwarded. It verifies
every delta against the approved complete stream before publishing. Published
generations and Raspberry/Ink payload formats are unchanged.

Production packages now assign deterministic, short artwork filenames from
sorted unique SHA-256 values. Two levels of short directories hold at most 64
images per leaf directory and at most 64 leaf directories per group. Full
SHA-256 digests remain in the index and all file/package checks remain active.
Only the derived Mini/Micro payload paths change; source artwork and Ink names
are untouched. The manifest/index format is unchanged, so existing firmware
reads both the former flat layout and the new layout. Existing releases are
immutable; the layout applies to the next newly published release.

The SD writer keeps one previously checked parent path within a transfer and
reuses only exact ancestors with a directory boundary. Diverging directories
are checked/created normally; start, abort, unmount timeout and activation clear
the cache. Memory stays bounded independently of the image count. Hashing,
fsync, reread verification and atomic activation are retained.

The pinned Arduino HTTPClient uses `HTTP_TCP_RX_BUFFER_SIZE=4096`. Its
`writeToStream` passes each block to the decoder; the old download sink added
`delay(1)` on every block, in addition to the framework's yield. With 4 KiB
blocks, even a one-millisecond delay adds about 256 ms per MiB (tick rounding
can make this larger). That cannot by itself explain a measured 0.13 MB/s.
SD file rereads and filesystem synchronization remain plausible contributors.

The payload path now explicitly reads a known-length, identity HTTPS body into
one 16 KiB heap buffer and forwards it without another copy. This combines
four framework-sized blocks, reducing calls, progress mutex acquisitions and
short writes. It yields one tick after at most 20 ms of active processing,
instead of delaying once per input block. The read timeout is 15 seconds and
the overall deadline remains 30 minutes. Encoded/chunked bodies, wrong sizes,
short reads, allocation failures and storage failures fail closed. Manifest
downloads retain their bounded HTTPClient stream path. JSON/hex USB writes are
unchanged. No SD durability or verification operation was removed.

On serial, compare these logs using the same package, card, location and RSSI:

| Field | Meaning |
|---|---|
| `livery-download.bytes/chunks/min/max` | Delivered bytes and actual read block distribution |
| `read_us` | Time in TLS/network read, including waiting for bytes |
| `sink_us` | Decoder/package hashing, SD writes and per-file completion combined |
| `elapsed_us`, `MiB_s` | Entire body transfer wall time and effective throughput |
| `livery-sd.fwrite_us`, `writes` | Binary SD write time and call count |
| `sync_us` | Flush + fsync + close wall time |
| `flush_us`, `fsync_us` | Individual durability operations (subsets of sync time) |
| `verify_us`, `files` | Completed file reread/hash time and count |
| `boundary_us` | New-file directory/open and rename time |
| `final_us` | Final package hash comparison, manifest/index checks and atomic activation |

Do not sum `sink_us` with its SD subcomponents, or `sync_us` with flush/fsync.
Immutable files skipped on a retry are verified by the existing path; their
time is included in sink time, not in the new-file counters. Connection setup
and manifest download are outside body throughput. CPU/parser/hash overhead is
approximately sink time minus the recorded SD times. All metrics are elapsed
time, so scheduling is included. SD file SHA is still obtained by rereading
the flushed file, not merely by hashing bytes before a write.

Acceptance on hardware: repeat a full install three times and retain raw logs;
measure transfer and final activation separately. If read time dominates,
investigate TLS, P4/C6 ESP-Hosted SDIO and wireless conditions. If SD verify/sync
dominates, compare cards/mount configuration. Do not remove fsync or weaken
verification to meet a target. No new measured hardware throughput is claimed.

## Firmware architecture and security

Firmware has a separate WebUI card, POST `/api/firmware-update` callback,
manifest, state and inactive-flash target. Livery transactions remain on SD.
The existing Host, Origin and per-session request-key protection gates firmware
actions too. Only `check`, `install` and `status` are accepted. Installation
requires an explicit click after a successful check; firmware is never checked
or installed automatically. On page load only status is read. During an update,
other setup mutations are rejected server-side and controls are disabled. If
polling fails, controls remain locked until the device reports a terminal state.

The fixed official feed is:
`https://github.com/PlaneSlate/firmware/releases/latest/download/firmware-updates.json`.
Manifest payload URLs must be immutable downloads under that repository.
HTTPS uses the SDK CA bundle and a valid clock. Redirects are bounded and
manually restricted to that repository/feed and GitHub's two release asset
hosts. Neither the local API nor the manifest accepts arbitrary update hosts.
Compressed/chunked responses are rejected, not decoded into flash.

The manifest parser checks schema, format, channel, unique matching product,
bounded numeric byte count, lowercase SHA-256, version syntax and strictly
increasing sequence. A dedicated NVS namespace retains the highest confirmed
sequence; the effective minimum is the greater of it and the compiled sequence.
Normal UI settings reset does not reset that namespace. A USB full erase can
reset it; this is a software replay barrier, not an eFuse anti-rollback policy.

`FirmwareUpdate` uses a tested hardware-neutral target contract. The ESP target
calls `esp_ota_begin/write/end` on the inactive partition only, then rereads it
to check SHA-256 and the compiled `PlaneSlateFirmware:<product>:<version>:<sequence>:`
identity. The transport hash, byte count, chip/image validation and flash reread
must all pass before `esp_ota_set_boot_partition`. A wrong-product image also
has a different MCU (P4 versus S3). The active image is never overwritten by OTA.
On incomplete download, failed write/hash/identity or image validation, the
transaction aborts and the boot selection remains unchanged. After activation
the device reboots and reports its compiled version. Firmware logs use the same
network/sink metrics and also log final verification time.

SHA-256 protects integrity but is not a publisher signature. The current trust
root is HTTPS plus the official GitHub repository. A compromised publishing
account can deliver new firmware. Before a production release, consider a
detached signed manifest over exact bytes using a separately controlled offline
key and embedded public key, with key IDs/rotation and a reproducible release
signing procedure. Do not invent a signing key, accept unsigned data as signed,
or burn irreversible Secure Boot/eFuse settings on existing development boards.
Secure Boot V2 is supported by the chips, but requires a deliberate provisioned
bootloader/key lifecycle and cannot be enabled safely by this application change.

## A/B boot and recovery

The pinned SDK enables `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` for both chips.
From 0.9.48 the Mini uses a corrected USB-installed layout; the Micro layout
is unchanged. Existing Minis require one USB migration before further OTA:

| Product | MCU | Bootloader | app0 | app1 | App slot size |
|---|---|---|---|---|---|
| `micro_360` | ESP32-S3 | `0x0` | `0x10000` | `0x650000` | `0x640000` |
| `mini_800` | ESP32-P4 rev. 3.1–3.99 | `0x2000` | `0x10000` | `0x790000` | `0x780000` |

Both use NVS at `0x9000`, partitions at `0x8000`, OTA data at `0xe000`.
The 0.9.48 Micro candidate is 3,492,256 bytes of its 6,553,600-byte slot; the
Mini candidate is 3,749,328 bytes of its 7,864,320-byte slot. The old Mini app1
started at `0xc90000` and extended beyond the pinned SDK's 24-bit executable
mapping limit. Real OTA capture proved a full download followed by SDK mmap
failure across 16 MiB. Do not change partition sizes via OTA. USB migration
preserves NVS, the existing filesystem and coredump offsets; SD is separate.
The local Web Installer refresh now ships public 0.9.48 and content 1.0.22 with
the new Mini table and matching browser policy. The exact old table is accepted
only when reading an existing device before USB migration, never as a new
release image. All 26 browser-transport/unit tests pass; public website
deployment and a new physical browser-install acceptance remain separate.

Arduino normally confirms pending firmware before application setup.
PlaneSlate overrides `verifyRollbackLater` to defer this. After 30 seconds of
running the UI loop, confirmation requires readable settings (missing settings
are allowed), display startup, data-worker startup, a listening setup server,
more than 32 KiB free heap and durable sequence recording. A failed check
requests rollback. A reset/crash before confirmation makes the rollback-enabled
bootloader return to the previous valid slot. Internet, Wi-Fi association and
an SD card are deliberately not health requirements. This is a startup gate,
not proof of working touch, radio, every peripheral or long-term task liveness.

**Existing-device boundary:** OTA cannot replace the bootloader. Automatic
rollback requires that the actual device bootloader matches the rollback-enabled
build and that a previous valid slot exists. Confirm this on existing Mini and
Micro units. If a hang has no watchdog reset, bootloader rollback only happens
after a reset/power cycle. Once confirmed, later functional regressions do not
automatically roll back. A physical power-cut/crash/reboot test is required
before claiming release readiness.

Recovery: reconnect to the local WebUI, check installed version and retry an
interrupted download. After a rollback publish a corrected higher-sequence
release; the sequence barrier intentionally rejects replaying a previously
confirmed older release. If neither app boots, use the existing manual USB
installer/flasher, entering ROM download mode with the board's BOOT/RESET
procedure. Preserve NVS and SD unless a deliberate factory recovery requires
erasing them. Never install a P4 image on the Micro or an S3 image on the Mini.

## Shared release artifacts and future desktop installer

`tools/build_firmware_release.py` prepares `firmware-updates.json`, SHA256SUMS
and bootloader/partition/OTA-data/application assets for both products. It checks
embedded version/sequence/product, image chip ID, slot capacity and the existing
A/B partition records before producing an output directory. It never flashes,
uploads or publishes. `flash.segments` adds file, offset, bytes and SHA-256 for
future desktop installers; OTA reads only the product's application fields.
Compile with the chosen `PLANESLATE_FIRMWARE_VERSION` string and monotonically
increasing `PLANESLATE_FIRMWARE_SEQUENCE`. Both products must use the same release
identity. Current published identity is 0.9.45, sequence 37.

Stage the pinned framework's `tools/partitions/boot_app0.bin` beside the compiled
artifacts of each product, then run the release builder with explicit version,
sequence and a new output path. Publish reviewed artifacts under
`firmware-<version>` only after hardware validation. No firmware release was
published by this work; checks will fail closed until an official manifest exists.
Use a repository dedicated to firmware or a coordinated GitHub latest-release
policy if other releases in this repository also change the `latest` pointer.

The repository already contains a small developer-oriented USB installer and
tested chip/revision/flash-size checks in `tools/installer.py`. Preserve that
path while preparing the eventual Windows/macOS GUI:

* Enumerate USB serial ports/VID/PID/serial via native APIs or bundled pySerial.
  USB VID/PID alone identifies an interface, not a PlaneSlate product. Detect
  ROM chip/revision/flash size with esptool before any writes, cross-check the
  permitted product, and show the detected Mini/Micro. Handle multiple devices
  explicitly and retain serial identity across bootloader re-enumeration.
* Windows: ship the GUI with pinned esptool/runtime; no user Python, shell or
  PlatformIO. Native USB CDC uses the OS driver where supported. External
  CP210x/CH34x bridges need their vendor drivers if not installed. Verify the
  specific boards' physical USB interfaces before choosing a driver package.
* macOS: ship a signed app bundle with pinned flashing dependencies; enumerate
  `/dev/cu.*`, handle reconnects and USB permission/driver failures in the GUI.
  Native CDC generally uses the OS driver; vendor bridges may need drivers.
* Authenticode-sign the Windows executable/installer; sign macOS with Developer
  ID and use hardened runtime, notarization and stapling. Manage credentials in
  release CI/separate signing infrastructure, never this repository. Validate
  current platform distribution requirements when implementing the GUI.
* The GUI downloads the same verified official manifest and checks every flash
  segment. It must protect NVS, validate offsets/partition layout, verify writes
  and reboot before showing “PlaneSlate is ready”. Keep USB disconnect/recovery
  actions clear. Do not replace the companion C6 firmware as part of P4 OTA.
* Web Serial/WebUSB may be an additional browser-based flasher later, with an
  explicit device chooser and tested browser/OS support. It cannot provide
  universal desktop support or infer a board from an arbitrary serial port.

## Airport search

The offline airport asset contains 15,937 entries from the existing ADS-B.lol/VRS
standing-data source (CC0), filtered to IATA or four-letter ICAO identifiers.
Source URL/hash, count and generated asset hash are recorded in provenance.
GeoNames cities remain unchanged. Search folds accents and matches names,
country, location, IATA and ICAO. Results show name, country, codes and exact
airport coordinates. Selecting an airport asks for an explicit timezone rather
than guessing from nearby cities; selecting a city still fills its timezone.
Manual coordinates remain available. Browser geolocation is a possible later
explicit-permission feature; it is not implemented here.

Regenerate airports with `tools/build_airport_assets.py <downloaded-source.gz>`;
retain the recorded source snapshot for byte-for-byte reproduction. Web-only
changes can use `tools/build_setup_assets.py --web-only` without redownloading
GeoNames. Assets have zero gzip timestamps; source guards verify recorded hashes.

References: [ESP-IDF OTA and rollback](https://docs.espressif.com/projects/esp-idf/en/stable/esp32p4/api-reference/system/ota.html),
[Arduino startup hooks](https://github.com/espressif/arduino-esp32/blob/master/cores/esp32/esp32-hal-misc.c),
[esptool P4 guide](https://documentation.espressif.com/esptool/en/latest/esp32p4/index.html).

Desktop distribution references:
[Microsoft SignTool](https://learn.microsoft.com/en-us/windows/win32/seccrypto/signtool),
[Apple Developer ID](https://developer.apple.com/developer-id/),
[Apple notarization workflow](https://developer.apple.com/documentation/security/customizing-the-notarization-workflow).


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


## Offline common-content recovery (local implementation)

Use the product-specific `.psu` artifact from a verified common content release. Keep the SD card in the device and connect USB. The SD-manager window accepts `.psu` as well as existing ZIP packages and validates both component packs before starting.

From the repository, using the existing Python environment with Pillow and pyserial:

```powershell
python embedded/tools/sd_manager.py --validate path/to/mini_800-content-VERSION.psu
python embedded/tools/sd_manager.py --port COM_PORT --package path/to/mini_800-content-VERSION.psu
```

Choose the `micro_360` file for Micro. Both catalogs and images remain staged until a single final activation; cancelling or losing USB leaves the previous readable pair active. Re-run the same complete package after reconnecting. The host will reject firmware without shared USB support; release 0.9.12 does not contain this new operation. USB timeouts abort after 60 seconds without a valid chunk. Existing maps/ZIP operations remain available, but separate library/catalog activation is rejected after a common installation.

This is an explicit local installation, not a signature-based authenticity check: obtain the package from the intended release and check its published SHA256. It does not reset settings, install firmware, guess around corrupt activation records or repair physical SD damage. Readable previous activation and unchanged manual manifests are required. Actual USB, full-SD and power-loss tests remain outstanding.
