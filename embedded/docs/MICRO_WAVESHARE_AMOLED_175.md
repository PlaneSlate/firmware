# Waveshare AMOLED 1.75 preview — SKU 31261

Requested again on 24 November 2026 as a separate preview alongside LilyGO H741-01.

- Build environment: `micro_466_waveshare`; product/content mapping: `micro_466` / Micro content.
- Version: `0.1.0-preview.1`, sequence 1. The separate hardware marker is `PlaneSlateHardware:micro_466:waveshare-sku31261:`.
- Native display 466 × 466, logical compact Micro canvas 360 × 360, default rotation 0°. LilyGO remains at 90°.
- CO5300 QSPI: CS12, CLK38, D0–D3=4/5/6/7, RESET39, column offset 6.
- CST9217: I2C SDA15/SCL14, RESET40, interrupt11; both raw axes mirrored as in the vendor LVGL example.
- microSD SPI3: CS41, CLK2, MOSI1, MISO3. Display owns SPI2.
- No LilyGO GPIO16 display-enable operation is performed. USB-powered setup follows the Waveshare display example; custom PMU/battery, audio, microphone, IMU, RTC and GPS features are not implemented.
- Application fits the existing 0x640000-byte A/B partition layout. Firmware OTA remains disabled for this experimental hardware.
- Factory image contains all four flash components and is written at `0x0`. It initializes settings and boot selection; use it for first installation, not to preserve an existing configuration.

Official references: [Waveshare documentation](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.75) and [vendor examples](https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-1.75). Pin map and touch orientation were checked against `examples/arduino/libraries/Mylibrary/pin_config.h` and `06_LVGL_Widgets/06_LVGL_Widgets.ino`. Vendor snapshots and SHA-256 provenance are retained in the release work directory.

The [separate Waveshare GitHub preview](https://github.com/PlaneSlate/firmware/releases/tag/micro-1.75-waveshare-0.1.0-preview.1) contains a full factory image, a ZIP with the same image and licence information, checksums, and a detailed German/English installation guide. The original `micro-1.75-0.1.0-preview.1` release continues to target LilyGO; its assets must not be replaced.

Physical display/touch, SD, Wi-Fi and live-data acceptance on SKU 31261 is pending. Build and automated checks do not substitute for hardware acceptance. No device is flashed as part of this publication.
