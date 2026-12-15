# Scheduled Night Mode — Micro and Mini

Published on 21 October 2026 as 0.9.68 (sequence 61), release ID 419270068:
https://github.com/PlaneSlate/firmware/releases/tag/firmware-0.9.68
Both product downloads are verified. User confirmation, 21 October 2026:
both devices updated; all three night modes, touch return/wake and restoration
after the end time were tested successfully on Micro and Mini. This confirms
functional acceptance, not an overnight or 72-hour endurance test.

User check, 21 October 2026: Sleep works on Micro. The initial Mini Dim test
used 11:36–11:45 at 10%, while Mini was configured for Europe/London and Micro
for Europe/Zurich. At 09:39 UTC the Mini window was therefore not active
(10:39 London versus 11:39 Zurich); its reported brightness was 80%. Zone
alignment and physical Mini dimming confirmation were pending at that point. The existing
System Health night-mode label is still a placeholder and must not be used as
evidence of the schedule state; correcting that diagnostic is follow-up work.

Follow-up on 21 October 2026: user approved changing Mini to Europe/Zurich.
The saved change was read back, other checked settings were preserved, and
the device reported 10% active brightness. The user then confirmed Dim works
on Mini. This resolves the initial Dim report as a timezone mismatch, without
a firmware change. Evidence: `work/night-dim-20261021/timezone-change.json`.

## Time and configuration

Display → Night Mode offers enable, start/end (HH:MM), Dim display / Display
sleep / Clock only and night brightness. Defaults: disabled, 22:00–07:00,
Dim, 10%. Daytime brightness and permanent-clock settings are never overwritten
by schedule transitions. Settings use the existing atomic NVS record and strict
API validation. Old records load with Night Mode disabled. Equal start/end is
rejected; no implicit all-day schedule. Start is inclusive, end exclusive.

The clock and schedule use the same `local_device_time` conversion, including
the selected IANA zone, explicit offset transitions and recurring POSIX rules.
Conversion is cached only for the current UTC second and zone. Schedule
evaluation uses local wall time rather than a fixed UTC interval. Overnight
windows remain active through skipped/repeated DST hours. A narrow window
inside a repeated hour follows the repeated wall clock. No valid time or an
unknown zone means normal daytime behavior until time is available. Rebooting
inside a window activates the configured mode once valid local time exists.

## Priorities and return

- Dim preserves normal rotation, temporary clock and permanent clock at night
  brightness. The footer double-tap shortcut still shows a ten-second clock.
- Display sleep turns off the backlight only. Touch remains polled. A first
  contact wakes the previous display for 30 seconds at night brightness and
  consumes the entire contact; it cannot also select an aircraft or button.
- Clock only shows the chosen watch face even when Clock is excluded from
  rotation. It temporarily hides retained detail screens/menus. A single tap
  restores the previous content for ten seconds, dismissing an underlying
  temporary/rotating clock if necessary. An explicitly saved permanent clock
  remains active. Swiping/holding the forced clock does not navigate content.
- Scheduled sleep and forced clock pause rotation and freeze remaining screen,
  manual-selection and temporary-clock times. Ending the window or disabling
  Night Mode restores the underlying state. Manual display sleep is retained.
- Setup and flight entry remain usable. USB/content/firmware installation
  progress takes display priority, at daytime brightness. The schedule resumes
  afterward. No night transition writes settings or restarts tracking.

Scheduled display sleep is intentionally separate from the manual sleep flag
sent to the live-data worker: ADS-B polling, Track a Flight, daily storage and
Wi-Fi continue. Hidden maps do not request visible map refreshes. There is no
ESP32 deep sleep. Both boards already implement display sleep by backlight
control, independently of touch and the network.

## Validation scope

Native tests cover every minute of overnight/daytime/boundary windows; strict
HH:MM parsing; equal/invalid times; missing time; DST wall-clock traces; restart
during a window; wake expiry; settings changes; brightness restoration; Local
and Tracking navigation; interrupted temporary and permanent clocks; and
return from a rotation clock. API tests verify persistence/status, old-record
defaults and rejection without writes. Renderer tests cover forced Clock only
on both sizes with rotation disabled and a retained menu. Browser tests verify
the controls, defaults, saved payload and independent day/night brightness.

Physical checks after a future test installation: all three modes, touch wake
and release consumption, end-time restoration and continuing ADS-B/Track a
Flight on both products. No physical or overnight stability result is implied
by native tests.
