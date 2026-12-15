# Mini firmware-check connection loss

Reported 2026-10-14: WebUI firmware check displayed “Fetch failed”; Wi-Fi
disconnected while the display remained active. No reboot was observed.

The check path does not intentionally disconnect Wi-Fi or restart the device.
The precise device-side cause is unconfirmed without the disconnection reason
and runtime log. Do not describe the following changes as a verified hardware
fix:

- Close HTTPS/TLS before parsing the downloaded manifest, avoiding overlapping
  TLS and manifest JSON allocations.
- Allocate the release read buffer up to the actual response size, capped at
  16 KiB, instead of always reserving 16 KiB for small manifests.
- Log internal free RAM, largest internal block, PSRAM, worker stack headroom
  and Wi-Fi state at firmware-check start, manifest parsing and completion.
- Keep polling status after a lost initial check response. Recovery sends
  `status`, never repeats `check` or `install`.

On-device reproduction: capture `[firmware-check]` and `[wifi-disconnect]`
lines while running Check Firmware once with live radar active. Confirm Wi-Fi
remains connected and WebUI reaches `current`, `available` or a recoverable
error. A failed network response must not initiate installation or reboot.

These changes require a new device firmware build; a server deployment does
not update the Mini's embedded WebUI.
