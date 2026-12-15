# PlaneSlate Micro 1.28 Touch - source-only preview

## Deutsch

Diese experimentelle Portierung ist fuer die **Spotpear ESP32-S3-1.28-BOX Touch / XiaoZhi Ball mit N16R8**, GC9A01 (240 x 240), CST816-Touch und SD-Slot vorbereitet. Das AliExpress-Angebot 1005008627679270 wird fuer mehrere Varianten verwendet. Entscheidend sind Touch-Version, Speicherbestueckung und die folgende Pinbelegung. Andere Revisionen, Non-Touch-Modelle und Waveshare-Boards sind damit nicht bestaetigt.

**Nur Quellcode. Die ESP32-Firmware wurde weder kompiliert noch auf Hardware getestet. Dieses ZIP kann nicht direkt geflasht werden.** Es gibt kein Factory-Image, kein OTA-Image und keinen WebInstaller-Eintrag. Die 1.75-Zoll-LilyGO-Preview bleibt ein separates Release.

### Umfang

- Eigenes PlatformIO-Ziel `micro_240`, 16 MB Flash, 8 MB Octal-PSRAM und getrennte Firmware-Identitaet.
- GC9A01 ueber SPI, RGB565, BGR-Farbreihenfolge, invertierte Farben und horizontale Panel-Spiegelung entsprechend der Board-Referenz. Der offizielle Espressif-Treiber liegt mit festgehaltener Herkunft und Lizenz bei.
- CST816 ueber I2C, Reset, Abfrage der Chip-ID, laufende Abfrage von Druck und Loslassen, Begrenzung ungueltiger Koordinaten. Das bestehende Touch-Menue, Tippen und Wischen verwenden diesen Eingang.
- Anzeige und Touch verwenden dieselbe gespeicherte Bildschirmausrichtung: 0, 90, 180 oder 270 Grad. Standard ist 0 Grad.
- Die vorhandene kompakte Micro-Oberflaeche wird von 360 x 360 auf 240 x 240 skaliert. Lesbarkeit kleiner Schrift und Touch-Ziele auf 1.28 Zoll sind noch auf Hardware zu beurteilen; eine Abnahme des Layouts wird nicht behauptet.
- Helligkeitsregelung mit aktiv niedrigem Backlight, SDMMC in 1-Bit-Betrieb, Micro-Content-Zuordnung, WLAN und lokale WebUI aus der bestehenden Micro-Firmware.
- Mikrofon, Sprachassistent, Bluetooth-Audio, Lautsprecher, Ladeelektronik und Akkustandsanzeige sind nicht implementiert. Der Audio-Verstaerker wird deaktiviert. Automatische Firmware-OTA ist fuer dieses experimentelle Ziel gesperrt.

### Quellcode vorbereiten

1. Unter den GitHub-Assets das ZIP mit `source` im Namen herunterladen und vollstaendig entpacken. Windows: Rechtsklick, **Alle extrahieren**. macOS: Doppelklick auf das ZIP.
2. Python 3.10 oder neuer installieren. Windows: im entpackten Projektordner die Explorer-Adressleiste anklicken, `powershell` eingeben und Enter druecken. macOS: mit Cmd+Leertaste nach Terminal suchen. Linux: Terminal im Anwendungsmenue oeffnen. Auf macOS/Linux mit `cd` in den entpackten Projektordner wechseln.
3. Die folgenden Befehle sind eine **Build-Anleitung fuer Entwickler**, kein bereits bestaetigter Board-Build. PlatformIO laedt die festgelegte ESP32-Plattform und deren Werkzeuge. Internetzugriff und mehrere GB freier Speicher werden benoetigt.

Windows, im Projektordner:
```powershell
py -m venv .venv
.\.venv\Scripts\python.exe -m pip install platformio
cd embedded
..\.venv\Scripts\python.exe tools/check_sources.py
..\.venv\Scripts\python.exe -m platformio run -e micro_240
```

macOS/Linux, im Projektordner:
```sh
python3 -m venv .venv
.venv/bin/python -m pip install platformio
cd embedded
../.venv/bin/python tools/check_sources.py
../.venv/bin/python -m platformio run -e micro_240
```

Das vorbereitete Quellpaket setzt `micro_240` auch als Standardziel. Den ausgegebenen Build-Status pruefen. Fehler muessen vor einem Flash-Versuch untersucht werden. Fuer die eigentliche Installation werden erst nach einem erfolgreichen Build passende und gepruefte Dateien benoetigt.

Vor einem spaeteren Hardware-Test die originale 16-MB-Firmware vollstaendig sichern und Board-Pins sowie Speicher pruefen. Diese Portierung enthaelt keinen Upload-Befehl und formatiert die SD-Karte beim Einhaengen nicht. Bei spaeteren PlaneSlate-Updates die vorhandene NVS-Partition beibehalten; ein Erstinstallationsverfahren darf nicht als Update unter Erhalt der Einstellungen dargestellt werden.

### Pruefstand

Geprueft: PC-Test mit allen 57.600 nativen Touch-Positionen, ungueltigen Kontaktmeldungen, Skalierung, konfliktfreien Pins, inverser Helligkeit und Firmware-/Content-Identitaet; WebUI-Modellerkennung; Quell- und Abhaengigkeitspruefung aus dem entpackten Paket. Es wurde kein ESP32-Build ausgefuehrt.

Ausstehend: ESP32-Kompilierung und Linken; Pinabgleich am konkreten Board; Kaltstart; Farben, Bildrichtung und Bandgrenzen; Touch-Richtung und Loslassen bei allen vier Drehungen; Aufwachen; Lesbarkeit; Setup-WLAN und Heim-WLAN; ADS-B; SD-Lesen/Schreiben/Entfernen/Wiedereinsetzen; USB-Wiedererkennung und Content-Transfer; Neustart mit gespeicherten Einstellungen.

## English

This is a **source-only experimental port** for the **Spotpear ESP32-S3-1.28-BOX Touch / XiaoZhi Ball, N16R8**, with a 240 x 240 GC9A01 display, CST816 touch and SD slot. AliExpress listing 1005008627679270 is used for multiple variants. Match the touch version, 16 MB flash, 8 MB octal PSRAM and the exact pins below. Other revisions, non-touch products and Waveshare boards are not confirmed compatible.

**The ESP32 firmware has not been compiled, linked or tested on hardware. This ZIP cannot be flashed directly.** No factory image, OTA binary or Web Installer entry is published. The LilyGO 1.75-inch preview remains separate.

The port implements a distinct `micro_240` target, GC9A01 SPI output with the pinned Apache-2.0 Espressif driver, active-low backlight dimming, polled CST816 touch with reset/ID/read/release handling, and dedicated 1-bit SDMMC. Display and touch share the saved 0/90/180/270-degree orientation. The existing 360 x 360 compact Micro canvas is scaled to 240 x 240; small-text legibility and touch target sizes still require physical assessment. The Micro content format, Wi-Fi and local WebUI are reused.

Audio, voice assistant, Bluetooth audio, charging control and battery reporting are outside this port. The speaker amplifier is disabled. Automatic firmware OTA is blocked for this experimental target.

Download and extract the `source` ZIP. Open PowerShell in the extracted project folder on Windows (type `powershell` in File Explorer's address bar), or open Terminal on macOS/Linux and change to that folder. Install Python 3.10 or newer, then use the platform-specific commands above. These are developer build instructions, not a verified target build. PlatformIO downloads the pinned ESP32 platform/toolchain; internet access and several GB of disk space are needed. Both the archive default and the explicit build command select `micro_240`.

The archive includes source, prepared WebUI resources, required input metadata, third-party notices and checksums. It contains no compiled flashable firmware. Before any later hardware installation, back up all 16 MB of original flash and verify the exact board. Investigate any build errors before flashing. Preserve NVS for subsequent application updates; do not treat first-install procedures as settings-preserving updates. No upload command is supplied in this source-only release.

Software checks cover all 57,600 native touch positions, invalid reports, coordinate scaling, pin conflicts, inverted dimming, firmware/content identity, WebUI model handling and source/dependency integrity after archive extraction. Target compilation/linking and every physical behavior remain unverified, including touch direction at each rotation, wake behavior, SD/USB operation, readability and retained settings.

## Pin map

| Function | GPIO |
| --- | --- |
| LCD SCLK / MOSI | 4 / 2 |
| LCD CS / DC / RESET | 5 / 47 / 38 |
| Backlight, active low | 42 |
| Touch SDA / SCL | 11 / 7 |
| Touch RESET / INT | 6 / 12 |
| SDMMC CLK / CMD / D0 | 17 / 18 / 21 |
| SD DAT3, held high in 1-bit mode | 13 |
| Speaker amplifier, disabled | 46 |

Touch I2C address: `0x15`. Display SPI: 40 MHz, 8-bit commands/parameters, RGB565. SD mounting: 10 MHz, 1-bit, no format-on-failure. Firmware application partition: `0x10000`, size `0x640000`; NVS: `0x9000` to `0xDFFF`. Confirm the physical board before using these assumptions.

## References and licence

- [Merchant listing](https://de.aliexpress.com/item/1005008627679270.html)
- [Spotpear board documentation and pin definition](https://spotpear.com/index.php/wiki/ESP32-S3-N16R8-AI-DeepSeek-XiaoZhi-XiaGe-Qwen-DouBao-1.28-inch-Round-LCD-BOX-TouchScreen.html)
- [Spotpear schematic](https://cdn.static.spotpear.com/uploads/picture/learn/ESP32/ESP32-S3-LCD-1.28-BOX-THIN/ESP32S3-1.28inch-BOX.pdf)
- [Board reference configuration](https://github.com/78/xiaozhi-esp32/tree/main/main/boards/spotpear/sp-esp32-s3-1.28-box)
- [Espressif GC9A01 component](https://github.com/espressif/esp-bsp/tree/master/components/lcd/esp_lcd_gc9a01)

Exact upstream revisions and SHA-256 hashes are recorded in `embedded/include/micro_240-provenance.json` and `embedded/lib/panels/third-party.json`. Original PlaneSlate code remains under the included PlaneSlate Firmware License. Third-party components retain their own licences and notices.
