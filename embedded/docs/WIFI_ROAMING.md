# Wi-Fi reception recovery

## Local stability correction 0.9.63

Peer information is sampled on the owner task at most once every five seconds,
shared by health, status and roaming. Disconnected status performs no peer-info
RPC. Disconnect, station stop and IP loss invalidate online status; a newly
acquired IP invalidates the peer sample immediately. Data acquisition and map
preview use this same connected predicate.

After two failed connection attempts, the Mini/Micro may scan between attempts
while in setup/network-error state. A verified matching saved-network radio at
least -75 dBm is selected for one connection attempt. The next failure resumes
the normal all-channel policy. Recovery scans are limited to once every five
minutes and pause for installations, active setup clients and other existing
radio protection conditions. No SSID/BSSID is published in diagnostics.

The Mini uses external-only PSRAM TLS allocation, a 64-entry / 32-KiB catalog
cache budget per resolver, 128 route entries per resolver and a 48-KiB data-task
stack. Micro retains its existing 32/64 cache limits and 32-KiB data-task stack.
The radio protocol mask is unchanged. These changes address measured resource
pressure and excessive RPC polling; they do not by themselves establish the
cause of the previously reported panic. See the incident evidence under
`work/mini-stability-20261019/` and `work/mini-offline-062-20261019/`.

On 14 October 2026, the Micro stayed associated at -82 to -84 dBm while
an authenticated scan found its saved network at -39 dBm. Traffic requests
occasionally failed even though the local WebUI remained reachable. This is
evidence of a significantly better available radio, not proof of every reported
connection failure's cause.

Firmware 0.9.37 adds a bounded recovery policy shared by both products:

- Start an asynchronous scan after 60 seconds continuously at or below -75 dBm.
- Consider only radios advertising the saved SSID. Switch only while the current
  signal remains poor and a candidate is at least -70 dBm and 12 dB stronger.
- Select that candidate's BSSID and channel for one connection attempt. A failed
  attempt resumes ordinary all-channel connection selection on the next retry.
- Wait five minutes before another automatic scan. Pause during installations,
  place searches, an active HTTP session or setup-hotspot clients.
- Expose the channel, a salted per-boot radio alias and the number of requested
  roaming switches in local diagnostics. Do not expose the raw BSSID.

Seventeen native checks cover duration, recovery, pauses, hysteresis and cooldown.
Hardware samples are stored under `work/sd-place-speed/release-0.9.37/`.
A short successful observation does not establish long-term Wi-Fi stability.

Delivery: 0.9.37, sequence 29, is published and installed on the Micro via
WLAN. The first two data requests after boot failed (HTTP 420, then HTTP/TLS -1)
despite strong reception. Requests four and five succeeded in 701 and 668 ms.
Across the two-minute observation the radio alias and channel remained unchanged,
RSSI stayed -40 to -42 dBm and the uptime increased without an unexpected reset.
The automatic weak-signal switch did not trigger during this strong-signal test;
its hardware transition still needs an actual sustained weak-signal situation.
