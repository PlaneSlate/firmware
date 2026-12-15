# Local WebUI organization, 19 October 2026

Local 0.9.61 changes, not published or installed.

Language is a global card before the connection status. Its select remains associated with the shared settings form and is included exactly once in the draft signature, so a language-only change can be saved. Changing language immediately translates the existing page using the established translation mechanism.

Aircraft adds Custom Interests, unchecked for new settings. My Interests is shown only while selected. This independent boolean controls the eight custom category weights; disabling it restores standard weights for scoring while retaining the saved custom values. It does not disable Interesting selection, Special Aircraft, the watchlist or Look Outside. The older interest-enabled flag is preserved; an explicit enable of Custom Interests also enables the underlying interest scoring.

`custom_interests` is serialized in settings and status and validated as a boolean. Older stored records with nonstandard category weights activate Custom Interests to preserve their behavior; default weights remain standard. Explicit false with customized stored values survives a round trip, allowing later reactivation. Old clients that submit customized weights without the new boolean retain the old custom-weight behavior.

Display card order (updated 2 November 2026): Live display preview, Units, Brightness and Screen Orientation, Night Mode, Screen Rotation, Radar, Statistics, Sky View, Livery Gallery, Traffic Timeline, Clock, Weather. Screen-specific cards are visible only while their rotation checkbox is selected, with unsupported screens omitted per product. Durations live beside the rotation choices. Auto Rotate off keeps choices accessible. Statistics owns Exclude Nearest Airport from Top Destination. Existing values survive hiding; the shared form preserves one draft. Plus supports all eight choices; Mini adds Sky View and Clock to its three core screens, Micro adds Clock.

System card order: Device information, Firmware, Liveries & Catalogs, Device status & maintenance. Automatic updates and voluntary missing reports are contained in Liveries & Catalogs. Device status/maintenance values and actions are always visible. Nested System Health is a closed details element by default; health reads require that details element to be open, as well as the existing active-tab/document/maintenance guards.

Validation: full native suites for both layouts; browser unit checks for tab order, custom-interest disclosure, dirty/save handling, preview and health; HTML control inventory. Browser interaction against the real native setup API in an isolated simulated-device preview confirms save/reload persistence for language and Custom Interests, retained 14% test weight after disabling, immediate language switching, CARTO key visibility, and the System Health disclosure. Simulated firmware/content update handlers report unavailable actions; no actual device actions or external updates were triggered.

Evidence: `work/webui-reorganize-20261019/`. Physical device validation remains pending.

During final freezing, the source guard detected concurrent edits to domain/tracking and service tests after the first full native run. These edits were preserved. Final native validation is repeated against that current combined worktree; local 0.9.61 binaries also include the parallel tracking-search changes. The final preparation receipt records the exact combined source hashes.
