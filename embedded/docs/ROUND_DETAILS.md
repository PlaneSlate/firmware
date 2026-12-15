# Mini and Micro detail views

Implemented for `mini_800` and `micro_360`. Each subject uses one detail view; flight measurements and statistical breakdowns use tabs. Reference information stays behind a small Info link.

## Aircraft

- Livery and aircraft watchlist action.
- The callsign/airline/type header opens a shared view with Airline and Aircraft type tabs, initially on Airline. The same tabs are available when opening airline/type rows from statistics.
- Type specifications: six values and a short description on Mini; four values on Micro.
- Airline identity, codes, locally observed daily encounters and unique aircraft, and airline watchlist action.
- Flight history tabs for altitude, ground speed and vertical speed. Only received measurements are plotted; missing samples, source changes and explicit breaks do not produce a connecting line.
- Identification with current squawk interpretation, ICAO24 and reception ages. Open it from the Mini registration field or the small link in the Livery view on either round product.
- Route and position/proximity maps fill the display. Route maps remain north-up and fit the sampled arc and both endpoints into the unobstructed area between the airport headings and distance values. Smooth dark fades keep both text bands readable. Total distance is derived from valid route endpoints independently of observation age; progress and remaining distance use the freshest pinned aircraft observation. Missing or stale positions are labelled explicitly.

The nearby-aircraft list opens the selected aircraft overview. Its detail views return to that overview, then to the preserved list position. Selection remains pinned while a detail view is open. Swipe right or use the back arrow to return.

## Statistics

- Nearby aircraft, sorted by distance, altitude or speed.
- Current airline and type mix.
- Daily rankings for airlines, types and destinations.
- Today overview.
- Traffic history with today, yesterday and last 24 hours, and aircraft/airline/type tabs. Unknown collection periods remain visibly distinct from measured zero values.
- Coverage and collection status.

Lists scroll by swiping; they do not add paging screens. Rows open the associated aircraft, airline, type or destination details.
The statistics main screen has no separate Timeline/Coverage footer links or invisible footer targets. Those views remain accessible through Peak hour and Coverage in Today overview; back returns to that overview.

## WebUI preview

Refresh Preview captures the actual framebuffer, including every detail view. While a WebUI response is being transmitted, periodic screen redraws yield to the bounded HTTP send loop. Touch-triggered redraws and the first frame still run. This prevents an expensive route/map redraw between each 4 KiB response chunk from stretching a Mini preview beyond the browser timeout. The capture remains an immutable copy until its response finishes.

## Weather and units

Mini uses the approved Weather A layout (2026-11-04): fitted location heading,
large temperature beside the condition icon, separate wind/rain groups with
gusts and min/max below, and three hourly forecasts with their own condition
icons. Each forecast uses its model day/night flag or that hour's sunrise/sunset
window. Stale/offline/missing data, unit choices and hourly/sun visibility settings
retain their existing meanings. Micro's weather layout remains unchanged.

Both round products include the weather screen in screen selection and rotation. It shows current conditions, apparent temperature, wind, hourly precipitation probability, three forecast points and the next sunrise/sunset. Mini additionally shows gusts and a separate daily minimum/maximum field.

On **all three products**, WebUI **Display > Units > Temperature** selects Celsius or Fahrenheit. The persisted `temperature_fahrenheit` boolean is independent of distance and speed units. Old saved configurations without this field inherit their previous temperature unit from `imperial`; an explicit value always takes precedence. Tapping the temperature does not change units.

## Resource and validation notes

Airline detail names automatically shrink to the available line width, retaining
the usual large size for short names. Both the heading and the Mini's official
name line use fitting instead of ellipsis truncation. Native preview includes
the complete LOT Polish Airlines name.

Mini's daily total and Today summary touch areas now open Traffic timeline
directly (2026-11-04), instead of the redundant Today at a glance detail.
The existing aircraft/airlines/types tabs, today/yesterday/last-24-hours selector,
hour selection and return to the main statistics screen remain available.
Micro's summary and ranking entry points retain their existing behavior.

Timeline columns whose UTC start is later than the device's current UTC remain
at zero, without a full-height grey gap. Past unobserved hours retain their gap
fill. Selecting a future hour explicitly shows “upcoming hour · 0”. Comparison
uses UTC hour boundaries, retaining the model's DST/timezone handling.

The bounded five-minute measurement history uses 32 samples per aircraft on both round products, as on Plus. The three existing trail snapshots together reserve approximately 810 KiB. Maps use product-sized square frames; tile fetching and decoding remain outside the UI task.

Validation includes native framebuffer bounds, route-map geometry across the dateline, history gaps, tab/back/list navigation, settings persistence and migration, and WebUI temperature controls. Native fixtures use synthetic traffic, catalog and weather data; their flat map fixture is not evidence of live tile coverage. Firmware builds cover Micro, Mini and the Plus development target. Physical-device acceptance and installation are separate from these checks; no device update is performed by this change.
