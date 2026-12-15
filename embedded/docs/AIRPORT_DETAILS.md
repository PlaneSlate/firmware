# Airport details on Mini and Micro

Airport symbols are enabled by default and can be switched off in the device WebUI. A tap opens the selected airport. Aircraft keep tap priority when markers overlap. Back returns to the existing radar position. Swipes or the page dots move through the airport pages.

## Screens

Both products use overview → facilities → profile. Three facilities fit on a page; further facilities and longer descriptions receive additional pages. Mini uses four overview metrics. Micro uses the first two and places supporting information on the facilities screen.

| Airport category | Mini overview metrics, in reading order |
| --- | --- |
| Large airport | Gates; annual passengers and reporting year; active runways; longest runway |
| Medium airport | Scheduled service; annual passengers and reporting year; active runways; longest runway |
| Small airfield | Active runways; longest runway; surface; elevation |
| Seaplane base | Water areas; longest area; scheduled service; elevation |
| Balloonport | Launch areas; largest area dimensions; surface; elevation |
| Heliport | Helipads; largest pad dimensions; surface; elevation |

The profile uses the uploaded airport logo, otherwise IATA, ICAO or local ident. German/English descriptions follow device language with fallback to the other available description. Missing data remains “—”. The description texts in the review renders are examples, not automatic production additions.

## Admin and transfer

`scheduled_service` is editable as **Linienverkehr: Ja/Nein**, including reset to the imported value. Imports preserve manual overrides. The device projection now includes `ident`, `gates`, `scheduled_service`, `description`, `description_de`, `description_en` and the uploaded logo identity, in addition to coordinates, codes, passenger statistics and facility data.

Publication captures the airport rows and logo identities in the same database transaction as the catalog. The publisher retrieves the captured original PNG by checksum. PNGs are deduplicated and embedded in `airports.bin`; no image request is made by the display task. Files containing logos use `PSA2`; the reader also accepts `PSA1`. The complete catalog and individual rows/images are verified. The airport catalog requires catalog reader 3.

## Rollout

The local implementation does not apply remote migrations, publish a release or flash a device. Before enabling publication with the updated Worker:

1. Ensure the existing airport and content-publication migrations are installed.
2. Apply `deploy/liveries/airport-device-migration.sql`, then `deploy/liveries/airport-device-details-migration.sql` once, in that order.
3. Deploy the matching Worker and publisher sources, build/publish compatible firmware and publish a new common content package.
4. Verify a real Mini and Micro with updated SD content, including logo display, missing values and radar navigation.

The publisher readiness check prevents dispatch when the airport capture table lacks the new logo columns. Both migration files and `airport_catalog.py` are included in the Admin export.

## OpenStreetMap source failure

For HTTP 5xx or a network timeout the enrichment code makes one attempt against the documented secondary Overpass server. It does not switch servers on HTTP 429. A complete outage preserves the previous values and reports the error. The existing one-hour retry interval after a partial failure remains in effect. Server selection follows the [Overpass project documentation](https://dev.overpass-api.de/overpass-doc/en/preface/commons.html).

OSM gate counts describe mapped objects or references and can be incomplete. Missing passenger statistics and other missing source values are never fabricated.
