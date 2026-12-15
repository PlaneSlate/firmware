# Local display and touch — 0.5.0 development

## Recorded radar-symbol requirement — 20 October 2026

Implemented in firmware 0.9.67: Balloon and Airship symbols stay upright on the
radar. Do not rotate either symbol with the reported heading/track. Apply to
Micro and Mini, including custom SD outlines; other aircraft retain their existing direction behavior. Shared radar and tracking-map markers use the same orientation rule. Native renderer regressions cover both sizes and multiple headings.

Both products now initialize their own display/touch adapters and render local data using a hardware-independent RGB565 canvas. No server frame is downloaded. This is a first display integration, not hardware-validated release firmware.

## Implemented behavior

- Local Traffic has exactly Aircraft, Radar and Statistics, with a three-dot indicator. Swipe left/right changes screens; up/down changes local aircraft. Radar marker taps select and open Aircraft. Statistics taps switch NOW/TODAY.
- Touch activity pauses automatic rotation for 30 seconds. Long press opens Quick Settings. Brightness, explicit 10/25/50 km range and Auto Rotate save through the existing atomic settings store before taking effect. Display sleep turns off the backlight while leaving touch active; the first touch wakes without also activating a control. Menus pause rotation.
- First setup displays PLANESLATE-Setup, planeslate.local and a locally generated QR. The Quick Settings Wi-Fi/setup entry reopens those instructions. Passwords are entered only through the existing phone Web UI.
- Micro places the flight identity, graphic and two key metrics in a compact stack. Mini adds separate speed/registration fields, larger radar labels and a more spacious statistics arrangement. The same feature model drives different layouts.
- Unknown NOW/TODAY data is distinct from a successful empty observation. Retained traffic shows update age when delayed or after a failed poll. The renderer never reads the SD card or performs HTTP.

## Hardware implementation and ownership

Micro uses SPI2 QSPI on CLK40/D0=46/D1=45/D2=42/D3=41/CS21 with 80 MHz transfers, matching the official original-board example. Its panel ID is read at 5 MHz before selecting the supported ST77916 initialization table; an unknown ID leaves the display disabled with an explicit diagnostic. A single DMA buffer sends twelve rows at a time, swaps RGB565 byte order and waits for transfer completion before reuse. On timeout, display output is disabled until restart; no in-flight buffer is freed or overwritten.

The Micro TCA9554 (SDA11/SCL10, address 0x20) is initialized before the worker starts. A mutex protects complete read-modify-write operations; display reset bit 1, touch reset bit 0 and SD mode bit 3 preserve all other outputs. CST816 polling uses its separate I2C bus SDA1/SCL3 and address 0x15. Release samples clear the pressed state. Automatic controller sleep is disabled so display sleep can wake on touch.

Mini uses two-lane 1,500 Mbps MIPI-DSI, an 80 MHz DPI clock and the official 800-square timing/register table. Reset is GPIO27, backlight GPIO26; the PHY uses LDO channel 3 at 2.5 V. Mini's backlight is active low, so the adapter inverts PWM duty for brightness, initialization, failure and sleep; Micro retains active-high PWM. On both products 0% means off and 100% means maximum brightness. The PHY reference is selected by IDF for the compiled chip revision. A synchronous CPU copy transfers the renderer buffer to the driver's scanout buffer. This baseline uses one scanout buffer; tearing/refresh performance must be measured and improved if needed before release.

Mini touch uses the GT9271-compatible register protocol over SDA7/SCL8. It probes 0x5D then 0x14, polls the ready flag and acknowledges consumed samples. It does not toggle touch reset or install a touch interrupt, preserving Waveshare's strap/polling arrangement. Multi-touch and out-of-range samples cancel gestures; missing I2C samples cancel a held gesture after 150 ms rather than synthesize a tap.

The display adapter owns panel resources for the boot lifetime. Initialization failures are not automatically retried against a partially initialized bus. Setup networking and the data worker remain available if display initialization fails. Renderer buffers use PSRAM: 259,200 bytes for Micro and 1,280,000 bytes for Mini, separate from Mini's scanout buffer. Actual heap, stack, panel colors, clipping, controller coordinates and simultaneous SD/Wi-Fi/display behavior require physical measurement.

## Evidence and assets

Panel register values come from the official original [Micro demo](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85/Resources-And-Documents) and the [Mini display configuration](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-XC/blob/6948676d64515b6273998236d98a643ead640735/examples/arduino/libraries/displays/displays_config.h). The Mini touch contract follows the same revision's GT911-compatible driver and hardware audit. DSI power setup was also checked against the upstream Arduino_GFX ESP32DSIPanel implementation. The installed IDF headers define the actual compiled API.

The Apache-2.0 Espressif ST77916 driver is retained with its license and a product compilation guard. Register-table source hashes and driver hashes are recorded in lib/panels/third-party.json and checked before builds. Jost glyphs are generated from the repository's existing OFL font at four sizes; source/generated hashes and the font license are included. No font or image is fetched during display rendering.

The portable touch recognizer, drawing, geometry and screen layouts run in desktop C++ tests. Exact framebuffer images are exported from that code for visual review; preview aircraft are clearly test fixtures, never boot-time sample flights. Preview panels are not evidence of physical screen operation.

## Remaining work

The data worker now decodes hash-validated SD livery PNGs and delivers immutable images to the renderer. Neutral artwork remains the fallback for missing or unsupported images. See SD_IMAGES_MAPS.md. Airline naming/format refinements, route presentation and full on-device Settings are also incomplete. Wi-Fi/setup instructions are not a substitute for the final full Settings screen.

Worldwide tracking logic/provider behavior is already tested but the flight-entry keyboard, interactive candidate selection and tracking worker/UI session still need connection. Updates/reporting and release packaging remain later stages. No fake tracking control or unsupported mode is presented.

No physical boards are available. Mini silicon revision and C6 firmware compatibility remain unconfirmed; both builds are development artifacts. No firmware was flashed or published. Raspberry and the deployed Cloudflare services are unchanged.
