# Route overview

Mini route details (2026-11-04) restore the large background map, including the
area behind airport codes/names and distance values. The complete route uses
23% top / 30% bottom insets, instead of being compressed into the centre strip.
Broad translucent fades keep the map visible behind text without the previous
hard horizontal bands. Current progress, remaining/total distances, freshness
rules, attribution and navigation remain intact. Micro's compact detail layout
and Plus remain unchanged. This is a local change pending hardware acceptance.

Local 0.9.65: show the resolved origin and destination names in the existing
header row above the map. Both products keep airport codes at the map markers.
Names use independent width limits, so a long name cannot displace the other
endpoint or reduce map height. Missing names fall back to the airport code.

Local correction 0.9.62: the tracking route input stays available across page
rotation. Leaving page 1 no longer clears the prepared route frame or cancels
its preparation. Downloads start on demand and a partially loaded frame can
finish while another page is visible, respecting the existing request budget.
Complete route frames survive rotation; route identity, layout and map revision
still invalidate them. Screen 3 reads origin and destination from the same
resolved route (IATA, otherwise ICAO), falling back to aircraft fields only when
there is no resolved route.

Radar and route frames retain a 30-bit tile coverage mask. Subsequent partial
renders copy the published pixels into a new immutable image and load only
missing tiles, so compressed-tile cache eviction cannot remove painted coverage.
Viewport/provider changes discard that coverage. Partial radar maps can finish
after rotation; complete radar frames are not rebuilt just because the page
becomes visible again. Native cases cover both products, one-tile budgets,
eviction, background completion, rotation, viewport/source changes and immutable
published frames. Physical validation is pending.

Micro (360 × 360) and Mini (800 × 800) use a wide, subdued background map with uniform contrast. Airport codes label the actual origin and destination markers on the map, using IATA or ICAO when IATA is unavailable; there is no separate route-code/arrow row. Remaining ideal-route distance and percentage share one row below the map, followed by the progress bar. Endpoint labels and aircraft have no opaque rectangular labels or background disc. Map attribution remains visible.

Tap the complete route row on the local aircraft screen to open details when a route is available. On Micro its touch area extends beyond the visible airport codes. Back or a right swipe closes details and retains the selected aircraft. Downward swipes retain normal navigation. Tracking overview uses the same layout.

Progress and distance are ideal-route estimates, not a measured flown track. Stale positions hide these estimates. Map loading/unavailability and missing route data remain explicit.

Validation: native UI hit-area, localization, freshness and framebuffer checks for both sizes; service coverage for 800 × 365 and 360 × 164 route maps.

The route viewport fits the complete great-circle arc within a safe inset: 16% on each horizontal side, 23% above and 30% below. The larger lower margin keeps airports and the aircraft away from attribution. Coverage includes CPT–JNB, a transatlantic route, the date line, polar and very short routes at both native map sizes.

Back responds directly to one-finger contact in the bottom-centre touch area (Micro x105–254/y320–359, Mini x260–539/y720–799), before generic swipe/tap recognition. The contact is consumed through release to avoid an action on the underlying aircraft screen. Right swipe remains available. Route details take priority over map gestures. Hardware confirmation remains pending.
