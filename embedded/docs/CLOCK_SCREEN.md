# Clock screen — shared release with tracking map settings

Current implementation (3 November 2026): see [Clock screens](CLOCK_SCREENS.md)
for the eight Plus/Mini/Micro designs, Split-Flap default, migration rules and
current validation. The release notes below describe earlier firmware behavior.

Published in 0.9.67 (sequence 60): the global page dots now include only the enabled
content pages for the actual Local/Tracking mode, plus Clock when included in
rotation. A visible temporary/permanent clock also has its own active lime dot.
All four enabled pages produce four centred dots; disabled content pages are
omitted. Normal Aircraft (including its special-information subviews), Radar,
Statistics and tracking pages use the same indicator. Route/airport detail
navigation retains its separate controls.

Mini clock exit correction: the GT9271 driver emits contacts=0 on release.
The one-finger clock contact now stays armed through release; a multi-finger
press still cancels it. Native tests use real zero-contact release semantics
through the shared contact helper and gesture recognizer, then restore the
previous screen. Clock tap return on published 0.9.66 may fail on Mini; until
updated, disable Permanent clock mode in WebUI and save to leave that mode.
User confirmation, 21 October 2026: both products updated over WLAN; closing the clock and screen rotation work correctly on Micro and Mini.

Published in 0.9.66 (sequence 59): user-selected Pure digital and Pilot analog
faces replace the earlier layouts. Pure has a large smooth HH:MM display, lime
colon, weekday above and localized month/day plus year below. Optional seconds
sit in a separate small row, preserving the main time size. Pilot has cardinal
numerals, minute ticks, smooth round hands, lime optional seconds and a compact
weekday/day complication. Existing date, weekday, seconds and 12/24-hour
preferences remain active; saved digital/analog values require no migration.

A single one-finger tap anywhere on the clock returns to the previous content
screen, including the page-dot area. Temporary/permanent overlays resume the
underlying remaining timer. A clock reached through rotation returns to the
actual preceding enabled screen with a fresh duration if its prior duration
had elapsed. No new 30-second touch pause is added on exit. A touch begun on
the clock remains consumed even if it expires before release. Tapping a
permanent clock saves that mode off first; a failed save leaves it active.
No separate Back button. Physical device confirmation remains pending.

Local correction 0.9.65: replace the ESP GCC-miscompiled conditional/clamp
weekday lookup with a separate, value-checked helper. The fresh Mini core
matches the published 0.9.64 ELF. Both compiled products' bounds checks and
34,063 native checks passed. Installed on Mini preserving NVS and SD content:
all eight combinations of design, language and seconds passed with valid time
and unchanged boot/crash counters; original settings restored afterwards.
Physical double-tap interaction and Micro hardware validation remain pending.
The UI redraw accumulator also retains clock entry/exit/minute changes.

Firmware 0.9.64, sequence 57 adds a clock to Micro and Mini. Clock rotation and
permanent clock mode default off, so existing device behavior remains unchanged.

WebUI: Display → Screen → Clock, beside Screen Rotation. Choose digital or
analog, 1–120 seconds in rotation (default 10), optional date/weekday/seconds and
12/24-hour format. Digital uses the existing pinned Jost font, dark background,
white digits and lime accents. Analog has reduced hour markers and an optional
seconds hand. All clock choices use atomic local settings storage and appear
in status responses. Older records retain defaults without a reset.

Clock rotation appends the clock after the three existing pages in both Local
and Track a Flight modes. Its toggle and duration are independent of those
pages. Permanent mode covers the current page without replacing Local/Tracking
mode. Tapping the clock returns to the underlying page, preserving its timer.
Brightness, orientation and display sleep continue through the normal pipeline.
Night-mode policy is published in 0.9.68; see [NIGHT_MODE.md](NIGHT_MODE.md)
for schedule priorities, display-only sleep and return behavior. Physical
validation after installation remains pending.

From local 0.9.65, double-tapping the page dots on normal content and radar opens a
ten-second overlay even when clock rotation is disabled. Another double-tap
extends that overlay. Upward swipes retain aircraft navigation. This replaces
the original upward clock shortcut following the user's gesture choice.
The previous navigation state is captured before touch
activity would otherwise apply the usual navigation pause; closing the overlay
continues the remaining rotation duration. Flight tracking, observations and
history continue in the background; map downloads/optional surrounding-aircraft
requests are not triggered while the clock covers their screen. No SD/NVS write
or permanent mode change occurs for the temporary clock. Setup/flight keyboard
controls retain their own gesture handling.

Time comes from the existing NTP-backed system clock; the display does not make
new network requests. The saved IANA zone and the existing explicit-transition /
POSIX-footer rules feed the platform local-time conversion, shared with TODAY's
day calculation. Timezone conversion is serialized. Valid time continues across
WLAN outages. Invalid/unsynchronized time displays --:-- and a waiting message.
NTP corrections affect clock display, while overlay/rotation timers remain
monotonic. Without seconds, rendering changes on the minute or user/settings/
screen changes; enabling seconds uses one-second changes. Touch polling and
background acquisition continue between frames.

API/NVS fields: clock_enabled, clock_duration, clock_style (digital/analog),
clock_permanent, clock_24h, clock_date, clock_weekday, clock_seconds. Invalid
types/styles/durations fail before saving. Defaults: false / 10 / digital /
false / true / true / true / false respectively.

Host validation covers pause/resume, repeated overlay, permanent mode, disabled
rotation, mode changes, settings roundtrip/default migration, rejected input,
both designs/sizes, seconds/minute behavior, midnight formatting, localization,
unsynchronized time and framebuffer bounds. Physical clock/touch behavior and
long-term timing must still be confirmed on the devices after the WLAN update.
