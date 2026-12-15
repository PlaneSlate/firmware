# Clock screens

The clock uses the existing local system time, configured device timezone,
German/English language, 12/24-hour format and date/weekday/seconds switches.
No network service or polling request is added. Once synchronized, the system
clock continues while offline; absent or invalid time shows `--:--` and a waiting
message, without a date.

| Product | Resolution | Designs |
| --- | --- | --- |
| Plus | 1280 × 720 | Split-Flap, Digital |
| Mini | 800 × 800, round | Split-Flap, Digital, Analog |
| Micro | 360 × 360, round | Split-Flap, Digital, Analog |

`clock_style` remains in the existing settings record. **Split-Flap is the default**
for new settings and missing, malformed or unknown saved values. Existing valid
Digital/Analog selections survive updates. Plus normalizes Analog to Split-Flap
at boot and on settings updates. The boot migration saves only through the
existing settings store; it does not reset Wi-Fi, NVS or other preferences.
Invalid API design strings are rejected; the status response advertises the
supported `clock_styles`. Changes apply without a restart.

The clock's existing activation, page order, shortcut, permanent mode, night
schedule, dimming and sleep behavior remain in place. Night “Clock Only” uses
the selected design. Seconds remain an explicit saved option; existing defaults
have seconds off, including Micro Analog. Mini Analog draws a lime second hand
when enabled. 12-hour time always includes a separate AM/PM indicator.

Horizontal swipes navigate from the clock to the previous/next main screen,
including when the clock was opened as a temporary overlay. The visible Plus
clock receives touch before retained detail/list handlers; covered lists cannot
consume its gestures. Swiping away closes covered detail views. Permanent clock
and night Clock Only retain their explicit tap-to-exit / tap-to-wake behavior.

The local horizontal logo comes from `assets/logos/Logo_complete_horizontal.svg`.
`tools/build_clock_logo.py` produces a proportional 4-bit alpha mask rendered in
ivory; it includes only the content already in the original logo. Clock digits
come from the project's licensed Jost font (weight 700), with fixed slots and
consistent height. `tools/build_clock_digits.py` generates a smaller Micro face
and a sharper Mini/Plus face; both live in flash.

The upper flap falls down about the horizontal centre axis: its opaque front
shows the old upper digit while revealing the next upper digit behind it. After
passing the edge-on position, its reverse shows the next lower digit and covers
the previous lower digit. Both the card surface and the glyph use the same
cosine projection; inverse pixel sampling prevents stacked rows or ghost digits.

Each of the four wheels has ten flaps, 0 through 9. For every natural minute
change, its forward distance is `(target - previous + 10) % 10`, including the
minute-tens wheel. For example, 5→0 takes five flaps (6, 7, 8, 9, 0), while
9→0 takes one. Wheels run in parallel at the same speed and stop individually
on their target. Unchanged wheels do not move.

Split-Flap animates changed digits only, for 160 ms per flap on Micro or 240 ms
per flap on Mini/Plus, with 40 ms animation steps. The longest possible wheel
sequence is nine flaps (1.44 s on Micro / 2.16 s on Mini/Plus). The UI loop remains free to process touch,
navigation and feeds. Initial entry, timezone/design changes, invalid time,
non-adjacent minute jumps or a stalled UI loop settle immediately. Leaving the
clock or entering an installation screen invalidates the retained drawing state.
Unrotated digital/split clocks retain static pixels and repaint changed digit
surfaces; rotated displays redraw safely before the existing framebuffer
rotation. The board's existing full-frame transfer is retained. No extra
framebuffer or large runtime allocation is introduced by the clock.

## Validation

`tests/clock_design_cases.hpp` renders all eight combinations at native
resolutions and checks buffer guards, idle/invalid-time behavior, changed-digit
updates, pixel equality after animation, day/month/year boundaries, European
DST transitions, sync jumps, delayed loops, re-entry and 12-hour midnight.
Existing UI tests also cover night-clock precedence, page navigation, localized
dates and seconds. `tests/clock_settings_cases.hpp` covers all product APIs,
storage round trips, preserved credentials, supported choices and saved-value
fallbacks. WebUI tests cover product-specific options and defaults.

Run the native UI/setup suites with `tools/test_native.py`; the generated
`watch-<resolution>-<design>.ppm` files are the actual renderer output.
Firmware builds must also pass for all three environments. Plus remains a
development target, subject to its existing hardware acceptance requirement.

Hardware checks still required: perceived animation smoothness and touch latency
on the 1.85-inch Micro, actual panel contrast/readability, overnight operation,
heap/stack telemetry under concurrent ADS-B/WebUI activity, and physical sleep /
wake / clock navigation on all three panels. Host tests do not establish these.
