# Session tracking history and radar trails

Radar visibility update (20 October 2026): a hidden ground aircraft also hides
its entire trail. Trail and marker visibility share the same circular viewport
and ground-aircraft setting. A report removed from the current population cannot
leave an orphan trail on the radar; buffered observations remain available for
re-entry within the existing retention window.

Local implementation following the user decision of 19 October 2026. Not yet published or installed; physical validation remains pending.

The home/exploration radar keeps its fixed five-minute, 12-point-per-aircraft pool. Its line opacity is constant; segments disappear when their real observations reach the five-minute age limit. Only aircraft in the current radar population whose current marker lies inside the visible circular radar show a trail. Leaving the view hides the entire trail, even if older segments still intersect the map. History remains buffered in the wider collection area so entering or returning aircraft can arrive with their real trail. Altitude colors, trail visibility, jump rejection and gaps remain active.

Track a Flight owns one separate fixed ring: at most 300 points and a 60-minute retention window, collected only for the currently locked ICAO24 in the current session. It starts with actual observations made during that session, never reconstructed past positions. The normal 30-second polling interval usually yields about 120 samples in an hour. No extra requests or writes to SD/NVS are introduced. Its existing age-based fading uses the one-hour window.

Both collectors use the same validation and bucket insertion code: valid coordinates and genuine position-age reference required; reject old, duplicate, reordered and implausible observations; stationary reports cannot freshen old points. Gaps over two minutes and rejected jumps begin a new segment. Endpoint clipping never bridges missing history.

A new session or selected identity clears the tracking ring; ordinary offline periods retain valid old points, with no artificial extension of timestamps. Returning from a data gap starts a new segment. Changed monotonic clock epochs clear history. Stopping tracking clears its identity and points. A changed home location does not erase the separate tracking history.

The ESP worker allocates the collector and exactly two immutable render buffers in PSRAM. The radar allocation is unchanged. The new ring is limited to 7,300 bytes by static assertion; three rings fit in 22 KiB. If both snapshots have readers, publication waits for a free existing buffer instead of allocating another. Session changes never publish a held snapshot from the prior identity. Allocation failure disables this history, while tracking itself remains usable. Actual device heap and frame timing need hardware confirmation.

Validation covers 16-bit ring indices beyond 255 points, capacity/expiry, session and identity changes, clock rollback, duplicate/stale/jump rejection, offline retention, busy snapshot buffers, absent storage, radar constant opacity and both render sizes. Native render timings are host measurements only.
