# Missing-livery registration evidence

Reports accept optional `registrations` arrays alongside the existing schema-1
pair key and fingerprint. Old payloads remain valid. Firmware sends the current
Local Traffic or tracked aircraft registration, normalized to uppercase, when
available; no coordinates, callsign or aircraft HEX are included.

The persistent seven-day suppression now applies to type/operator/registration.
Different registrations for one pair can be reported separately. Existing
pair-only reservations remain readable; the global one-minute and failed-attempt
one-hour limits remain. Unknown registrations use pair-only suppression.

The backend deduplicates registrations per pair, accepts up to 32 per report
and 256 per payload, and stores up to 256 registrations per pair. Evidence for
published pairs is ignored. Public request responses do not expose registrations.
The authenticated Admin endpoint returns evidence for at most 20 requested pairs.
Admin shows sorted comma-separated registrations; old reports show an em dash.
Existing reports cannot be enriched retroactively.

Apply `deploy/liveries/request-registrations-migration.sql` before deploying the
updated Worker. Devices require the updated firmware to send registration data.
No device flash is performed as part of this change.
