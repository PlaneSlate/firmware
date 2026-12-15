# Private liveries on microSD

Published in Micro/Mini 1.1.4 and Plus 1.0.3 (2026-11-30). No community
submission, account or public catalog entry is needed. SD-file lookup is local
and adds no network requests. Artwork is not submitted to a public service.

## Local WebUI upload — Micro/Mini 1.1.5, Plus 1.0.4

Micro, Mini and Plus additionally offer **System → Liveries
& Catalogs → Private liveries → Upload a private livery**. This upload is published in Micro/Mini 1.1.5 and Plus 1.0.4. Manual copying remains
available and uses the same generated filenames.

1. Open this PlaneSlate's local WebUI and the private-livery upload section.
2. Search for the ICAO type or aircraft name, then choose a type from the list.
   This list contains every type in the firmware's `reference::mappings`,
   including aliases such as C172 that lack their own catalog/master row. The
   device validates the selected code against that same list. It accepts no
   arbitrary filename or aircraft type outside the supported list.
3. Enter the registration exactly as PlaneSlate knows it. The WebUI normalizes
   letters to uppercase and shows the automatically generated SD filename.
4. Choose a PNG. The browser prepares a standard PNG and, when needed, scales
   it down proportionally to at most 2048 pixels per dimension. It shows the
   prepared image before upload. Source files are limited to 16 MiB, 8192 pixels
   per dimension and 16,777,216 pixels; the prepared PNG must fit within 4 MiB.
5. For an existing type/registration image, explicitly select **Replace existing
   livery**. The choice clears when the target or image changes. Press **Upload
   private livery** and wait for confirmation. **Save settings** is not needed.

Only the local device receives the image. No community submission, airline
assignment or public registration entry is created. The upload is available
only through the nonce/origin-protected local HTTP API, not the USB setup or
device-settings API. Its ICAO list also works without an installed SD catalog.

Requests are bounded and acknowledged in 3072-byte chunks, session-bound and
serialized through the existing sole SD worker. Firmware/content updates and
other SD transfers cannot overlap it. Cancellation, timeout, card removal,
checksum mismatch and invalid PNGs leave the previous file active. Successful
verification checks CRCs, dimensions, supported PNG format and visible pixels
before activation. Replacement keeps a recoverable `.previous` file across
the rename window; lookup and the next upload can recover from an interrupted
activation. Partial `.upload` files are never selected as artwork.

After saving, selected-aircraft, details, tracking, Today over and preview image
caches are invalidated on the SD owner, so no restart is required for a WebUI
upload. If the connection is lost during final activation, check the result
before retrying: a save that already completed cannot be cancelled afterwards.

## Prepare the card

1. Switch PlaneSlate off and remove its microSD card.
2. On the card, create `custom/liveries` alongside the existing `library` and
   `catalog` folders. Do not put it inside a versioned library generation.
3. Copy your PNG into that folder using `TYPE_REGISTRATION.png`, for example:

   ```text
   custom/liveries/C172_D-ABCD.png
   custom/liveries/A20N_HB-AZA.png
   custom/liveries/C172_N123AB.png
   ```

4. Safely eject the card, insert it with power disconnected, and restart
   PlaneSlate. Restart after replacing or removing private images too, so
   existing decoded-image caches are cleared.

`TYPE` is the ICAO aircraft type designator, such as `C172`, `A20N` or `EC35`.
It is not the aircraft's six-digit ICAO/Mode-S address, airline ICAO code or
commercial model name. Use uppercase letters in the type and registration,
preserve registration hyphens and use a lowercase `.png` extension. The device
normalizes incoming type/registration letters to uppercase. Registration `15+01`
is distinct from `1501`; `+` is preserved. Spaces, underscores, path separators
and other punctuation in registrations are not supported. Type length is
1–4 ASCII letters/digits; registration length is at most 32 characters.

The registration and type must be present in the aircraft data available to
PlaneSlate. A missing registration cannot be inferred from the filename. The
same image is used for matching aircraft on all screens that request liveries,
including Aircraft, flight details, tracking and Today over.

## PNG requirements

- Side view with the nose to the left, using the usual PlaneSlate artwork.
- PNG with 8-bit RGB or RGBA channels, non-interlaced. RGBA supports a transparent
  background. Indexed/palette, 16-bit and interlaced PNGs are not supported here.
- Maximum 2048 pixels per dimension and 4 MiB per file. Smaller images load
  faster; the decoder scales the image down to the screen's existing bounds.
- The PNG must be intact and contain visible pixels. Invalid/unsupported images
  fall back to the normal catalog artwork.

No edits to the manifest, index, checksums or catalog are needed. A private
image can work without an installed livery catalog when the aircraft's type
and registration are known.

## Selection and updates

An exact private type/registration match takes priority. Otherwise PlaneSlate
uses its existing public registration, operator/airline and master fallback
rules. The ordinary selection/decoded-image caches distinguish registrations,
so a private paint is not shared with another aircraft of the same type/airline.
Airline logos and neutral aircraft-type illustrations retain their normal
catalog behavior.

Wi-Fi and USB content installers write only inside their component generation
directories and activation records. They do not write or delete `custom/`.
Private files remain byte-for-byte intact across content activation, repeated
installation, failed updates and interrupted transfers. Update packages cannot
target the private folder. No cleanup or migration of private files is needed.

For card-reader updates, merge/extract the normal content package onto the card
without formatting it or deleting the existing card contents. Formatting the
card, manually deleting the folder or replacing the card removes private files.

The feature's lookup reads files locally; it does not publish private artwork
or add registrations to the public catalog. Existing optional diagnostic or
missing-aircraft reporting settings are separate from this feature.

## Validation

Regression tests cover matching without a catalog, both display layouts,
case normalization, mismatches and unsafe filenames, `+` identity, malformed
and oversized files, decoder fallback to public registration artwork, separation
of two same-type/operator aircraft in the Micro/Mini/Plus selection caches, and
content-transfer preservation/rejection of private-folder writes.

Physical SD-card/display acceptance remains separate from native tests and
firmware compilation. The release and User Guide are published; this firmware batch has not been physically tested or flashed by this publication task.
