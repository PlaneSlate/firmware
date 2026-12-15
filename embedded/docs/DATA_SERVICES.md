# Data services stage

Implemented under `lib/services`, with no changes to Raspberry runtime files. This stage is a tested software layer, not a working display product. The later [setup stage](LOCAL_SETUP.md) now loads flash settings and starts setup networking. SD initialization, the live data worker, renderer and display bindings are still required.

## Provider boundary

`AdsbLolProvider` implements the existing shared `TrackingProvider` interface. Callsign and HEX requests are worldwide. Point queries explicitly accept 1–250 nautical miles. Local 10/25/50 km requests round outward to 6/14/27 nautical miles and then use the shared circular kilometre filter. They never derive radius from a display size.

Normalization follows the existing Raspberry ADS-B provider: lower-case ICAO24, trimmed callsigns, upper-case type/registration, optional position and telemetry, ground altitude represented as unknown altitude plus ground state, and vehicle filtering. The current airline enrichment uses the generated ICAO mapping and callsign prefix. Registration-based identity, richer metadata and reliable route lookup still need porting; no route is guessed from a flight number. Non-ICAO provider identities prefixed with `~` are ignored rather than inventing stable ICAO24s.

The response has a 256 KiB transport bound, 768 KiB JSON allocation budget, nesting limit 8, and a 256-aircraft result capacity inherited from the domain foundation. Exceeding a limit produces an explicit failure, never silently truncated traffic or a successful empty sky. Very dense local/route queries can therefore remain stale until streaming/filtering capacity is expanded. All parser inputs have deterministic fixtures, including a recorded public ADS-B.lol response with URL, time and SHA-256 provenance. Tests do not depend on live Internet availability.

`esp::HttpsTransport` uses the SDK CA bundle and hostname verification; it never disables certificate checks. It requires a plausible synchronized clock, does not follow redirects, requests uncompressed JSON, and limits connection/read/handshake time. Body writes also enforce an elapsed-time limit; this is not a hard cancellation deadline for the underlying socket call. Non-success HTTP and malformed JSON are failures. Numeric `Retry-After` is supported up to one hour; HTTP-date Retry-After is not yet supported. `LocalTraffic` polls at 30 seconds awake or five minutes asleep, backs off failures, preserves the last successful population, and clears a population when the selected area changes.

Calls must run on the data worker, never the render/touch thread. Only a successful new local observation may be passed to TODAY; do not repeatedly feed stale cached views into it. Worldwide tracking observations do not enter local daily statistics. The future worker must serialize access and coordinate provider throttling across local and tracking queries.

## Settings and atomic records

`AtomicStore` uses two slots, `<key>.a` and `<key>.b`. Each contains a magic header, generation, payload length, SHA-256 over the header and payload, and the payload. It writes the inactive slot, flushes/commits it, reads it back and validates it before success. Unchanged payloads cause no write. It loads the highest valid generation and exposes `recovered` if the other slot is corrupt. Two corrupt slots or an I/O error are errors, not first setup. A fully written record may be visible after an acknowledgement failure; all operations are idempotent.

`esp::SettingsFiles` uses the independent `planeslate2` NVS namespace and explicit NVS result codes/commit. Settings stay in flash when the SD card is removed. Passwords are local and omitted from diagnostics; this is not a claim of encrypted flash. Schema 1 covers Wi-Fi SSID/password, optional location, radius, brightness, rotation/durations, ground visibility and opt-in reporting (default off). Schema 2 adds a location label, IANA timezone name and its POSIX footer; schema 1 still loads without losing existing settings. The small setup Web UI is now a writer. Units, time formatting, scheduled sleep and other product settings remain future schema extensions. There is no password keyboard on the round display.

`DirectoryFiles` operates inside an already-mounted VFS directory. Mutable records are flat files; read-only artwork may be in subdirectories. Paths reject absolute paths, traversal, backslashes, control characters and colon syntax. There is no automatic formatting or mount operation. The directory must be a trusted application root, not a host folder containing attacker-controlled symlinks. Writes flush and call `fsync` (`_commit` on Windows). Actual SD/controller power-loss behavior and NVS fault behavior require physical tests; the host suite verifies the storage protocol under simulated interruptions.

## Current-day statistics

The caller provides a trusted `YYYY-MM-DD` in the selected local timezone. With no valid clock/date, updates are refused. A changed local date, including a deliberate timezone/date correction backwards, starts a new current day. Date selection and timezone conversion belong to the upcoming setup/clock integration.

`today-date` holds the current date. Identities are partitioned into `today-000` through `today-fff` by the first three hexadecimal ICAO24 digits; only populated buckets exist. Each bucket can hold all 4,096 possible remaining identities. This avoids a fixed total-day aircraft cap and holds only one bucket in memory at a time. Large shards and large day summaries still require RAM/performance measurements on the physical boards.

Checksummed schema-2 payloads contain date and `[icao24, aircraft_type, airline_icao, normalized_registration]` tuples. Schema-1 three-field records still load, with unknown registration, and upgrade when observed again. It stores no positions, callsigns, routes, per-aircraft sighting timestamps or tracking history. Sparse observations retain known type/operator/registration; later enrichment updates that identity without recounting it. Registrations normalize case, spaces and hyphens; malformed or placeholder values use the ICAO24 fallback. TODAY Aircraft counts each known registration once across all shards, plus distinct ICAO24 identities without a known registration. Enrichment can merge an unidentified identity into an existing registration. Old records cannot be retrospectively matched until registration arrives. Summary counts are derived from stored identities, so a separate aggregate cannot drift after a crash. Type frequencies remain based on the stored ICAO24 records; ties are deterministic by type code.

Rollover commits the new date, erases previous-day identity buckets (both slots), and resumes interrupted cleanup at the next startup. An unreadable/corrupt bucket stops operation with an error rather than silently dropping data. Successful rollover leaves no previous-day sighting buckets. A multi-bucket observation is not one atomic transaction: on a partial failure, completed buckets remain valid and retrying the observation is idempotent. A new summary is published only when the complete scan succeeds.

## Local livery format

The storage root contains:

```text
library/manifest.json
library/generations/<version>/index.jsonl
library/generations/<version>/<sha256>.png
```

Manifest schema 1 contains `version`, `mapping_version`, and `index` with `path`, `sha256`, `bytes`, `entries`. Version strings are bounded ASCII letters/digits/hyphen/underscore. The index is newline-delimited JSON; each entry contains `type`, `airline`, `layout`, `path`, `sha256`, `bytes`, `width`, `height`. `airline: "*"` means a type silhouette; layouts are `compact` and `large`. Entries use canonical ICAO keys, not image-filename guesses. Both layouts may refer to one asset when appropriate, but product rendering layouts remain independently designed.

Lookup streams and validates the entire index (maximum 64 MiB, 100,000 entries, 1,024 bytes per line), then verifies the selected asset's byte count, SHA-256, PNG signature/IHDR dimensions. Assets are at most 4 MiB and 2,048 pixels per dimension. PNG decoding, CRC/decompression checks and renderer memory limits remain the decoder's responsibility. The resolver never contacts a server. Exact artwork is preferred, then the matching type silhouette. A valid silhouette is usable if an exact file is damaged; `exact_missing` stays false in that case, so damaged storage must not generate a Missing Livery request.

Generations are immutable. Returned paths include the generation and can be retained for a tracking session. Future update installation must retain any generation still in use. This implementation scans the index for each lookup on the data worker; a bounded cache/index optimization should follow measured board performance. SHA-256 detects corruption, not publisher authenticity; public download authentication/signature policy and atomic installation remain the update stage.

## Manual recovery pack builder

`tools/build_livery_pack.py` reads a recipe and packages existing PNGs without modifying their source files. Recipe example:

```json
{"schema":1,"version":"2026-09-a","mapping_version":"mappings-v1","entries":[
  {"type":"A20N","airline":"SWR","layout":"compact","png":"artwork/swr-compact.png"},
  {"type":"A20N","airline":"SWR","layout":"large","png":"artwork/swr-large.png"},
  {"type":"A20N","airline":"*","layout":"compact","png":"artwork/a20n-silhouette.png"}
]}
```

Run `python embedded/tools/build_livery_pack.py recipe.json new-output-directory`. Paths are relative to the recipe folder; escaping that folder is rejected. A new output directory is required. Identical artwork is deduplicated by hash, duplicate keys fail, written files are checked, and a deterministic `manual-recovery.zip` is generated alongside the unpacked library. Full-library asset preparation and canonical alias expansion are not yet automated; this tool packages only the explicitly listed entries. Never describe a small test recipe as the complete production livery library.

For manual recovery with the device powered off, copy the extracted `library` directory to the root selected by board storage integration. Existing Raspberry assets and packs are independent and must not be replaced. The firmware does not yet mount/read a card at boot. User-initiated incremental downloads, validated staging and atomic manifest switching are a later stage; there is no continuous synchronization.

## Dependencies and validation

ArduinoJson 7.4.3 and PicoSHA2 1.0.1 are pinned, vendored with licenses and recorded SHA-256/source URLs in `lib/services/third-party.json`. The source guard verifies these hashes. Primary references: [ArduinoJson release](https://github.com/bblanchon/ArduinoJson/releases/tag/v7.4.3), [PicoSHA2 release](https://github.com/okdshin/PicoSHA2/releases/tag/v1.0.1), [ADS-B.lol API](https://www.adsb.lol/docs/open-data/api/).

Run the native domain/services suite, the recovery-pack interoperability tests, both product builds, the mapping/source guard and Raspberry regression selection before considering this stage complete. Host tests exercise parser failures, recorded provider data, rate limits, geometry integration, all byte-cut points in an inactive record, corruption fallback, storage I/O errors, duplicate identities, full-shard restart, day cleanup, local artwork integrity and pack compatibility. Neither these tests nor compilation establish board readiness.
