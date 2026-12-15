# PlaneSlate Micro · LilyGO H741-01 · 0.1.0-preview.1

[Deutsch](#deutsch) · [English](#english)

## Deutsch

Diese USB-Testversion ist ausschliesslich für **LilyGO T-Display-S3 AMOLED 1.75 (H741-01), panel H0175Y003AM**. Prüfe die SKU auf der Verpackung oder in deiner Bestellung. Die Micro-Oberfläche wird auf das 466 × 466 Pixel grosse AMOLED skaliert. Die WebUI zeigt **0.1.0-preview.1**. Das Firmware-Image wurde gebaut und geprüft. Display, Touch, WLAN, ADS‑B und microSD müssen noch auf einem physischen LilyGO H741-01-Board getestet werden.

### Änderungen dieser Preview

- Ersetzt die bisherige Waveshare-1.75-Preview durch **LilyGO H741-01**. Verwende diese Dateien ausschliesslich auf diesem Board.
- CO5300 QSPI mit 466 × 466 Pixeln, sechs Spalten Versatz und geraden Schreibfenstern; Panel-Stromversorgung über GPIO16.
- CST9217-Touch mit gespiegelten Achsen. Darstellung und Touch drehen gemeinsam. Bei neuen Einstellungen ist **90°** voreingestellt; unter **Screen Orientation** sind 0°, 90°, 180° und 270° wählbar. Gespeicherte Einstellungen bleiben bei einem Anwendungs-Update erhalten.
- microSD über einen eigenen SPI-Bus, ohne Formatierung beim Einhängen. Keine AXP2101-, IMU- oder Audio-Treiber für dieses Board.
- **Experimentell, noch nicht auf echter LilyGO-Hardware geprüft.** Automatische Firmware-OTA bleibt für diese Preview gesperrt. Die manuelle USB-Installation ist der vorgesehene Weg.

### 1. Download und Vorbereitung

- Lade unter **Assets** die Datei `planeslate-micro-lilygo-h741-01-preview.1.zip` herunter und entpacke sie vollständig. Unter Windows wähle per Rechtsklick **Alle extrahieren**. Auf dem Mac öffne das ZIP per Doppelklick. Unter Linux verwende **Hier entpacken** im Dateimanager. Im entpackten Ordner liegen die Firmware-Datei `planeslate-micro-lilygo-h741-01-preview.1-factory.bin`, die Anleitung, die Prüfsummen und die Lizenz.
- Du brauchst ein USB-C-**Datenkabel**, **Python 3.10 oder neuer** und Internet für die Installation des Flash-Werkzeugs. Die Firmware ist für die private, nichtkommerzielle Nutzung bestimmt. Die Bedingungen stehen in `LICENSE.txt`.
- **Das Factory-Image überschreibt die bisherige Firmware und deren Einstellungen im internen Flash.** Wenn du den bisherigen Zustand später wiederherstellen möchtest, sichere vor dem Flashen die 16 MB internen Flash wie in Schritt 3 beschrieben.

### 2. Befehlsfenster öffnen und esptool installieren

Ein Terminal ist ein Fenster, in das du Befehle eingibst. Kopiere jeweils eine Zeile aus dem Codeblock, füge sie ein, drücke **Enter** und warte, bis die Eingabezeile zurückkehrt.

<details>
<summary>Windows</summary>

1. Installiere bei Bedarf [Python 3 für Windows](https://www.python.org/downloads/windows/). Öffne danach ein neues PowerShell-Fenster wie im nächsten Schritt.
2. Öffne den entpackten Ordner im **Datei-Explorer**. Klicke in die **Adressleiste** oben, tippe `powershell` und drücke **Enter**. Das Fenster öffnet sich direkt im richtigen Ordner. Gib `dir` ein, um zu prüfen, ob die Datei mit der Endung `-factory.bin` angezeigt wird.
3. Führe die folgenden Befehle aus. Falls `py` unbekannt ist, probiere `python --version` und ersetze `py` in den ersten beiden Zeilen durch `python`.

   ```powershell
   py --version
   py -m venv .venv
   .\.venv\Scripts\python.exe -m pip install esptool==5.4.0
   ```

</details>

<details>
<summary>macOS und Linux</summary>

1. Installiere bei Bedarf [Python 3 für macOS](https://www.python.org/downloads/macos/) oder Python 3 über die Paketverwaltung deiner Linux-Distribution.
2. Drücke am Mac **⌘ + Leertaste**, suche nach **Terminal** und drücke **Enter**. Unter Linux suche **Terminal** im Anwendungsmenü.
3. Tippe `cd` gefolgt von einem Leerzeichen. Ziehe den entpackten Ordner aus dem Dateimanager ins Terminalfenster und drücke **Enter**. Alternativ füge den vollständigen Ordnerpfad hinter `cd` in Anführungszeichen ein. Mit `ls` prüfst du, ob die Datei mit der Endung `-factory.bin` angezeigt wird.
4. Führe die folgenden Befehle aus. Falls Linux meldet, dass `venv` fehlt, installiere das Paket über die Paketverwaltung. Unter Ubuntu und Debian heisst es `python3-venv`.

   ```sh
   python3 --version
   python3 -m venv .venv
   .venv/bin/python -m pip install esptool==5.4.0
   ```

</details>

Die Befehle legen im entpackten Ordner eine eigene Python-Umgebung an. `pip` lädt darin **esptool**, das die Firmware per USB überträgt.

Wenn du den Download prüfen möchtest, vergleiche den SHA-256-Wert der Firmware-Datei mit `LILYGO-SHA256SUMS.txt` im ZIP. Windows: `Get-FileHash .\planeslate-micro-lilygo-h741-01-preview.1-factory.bin`. macOS: `shasum -a 256 planeslate-micro-lilygo-h741-01-preview.1-factory.bin`. Linux: `sha256sum planeslate-micro-lilygo-h741-01-preview.1-factory.bin`.

### 3. Board verbinden und Firmware schreiben

1. Schliesse offene Web Installer und serielle Monitorprogramme. Führe die passende Zeile einmal ohne Board und einmal mit eingestecktem Board aus. Der neu angezeigte Eintrag ist dein USB-Port.

   **Windows**
   ```powershell
   .\.venv\Scripts\python.exe -m serial.tools.list_ports -v
   ```

   **macOS und Linux**
   ```sh
   .venv/bin/python -m serial.tools.list_ports -v
   ```

2. Ersetze in den folgenden Befehlen `COM7` bzw. `/dev/ttyACM0` durch den gefundenen Port. Auf dem Mac beginnt er meist mit `/dev/cu.usbmodem`. Wenn der Port fehlt oder esptool bei **Connecting…** bleibt, trenne die Stromversorgung, halte **BOOT** gedrückt und verbinde das Board wieder per USB. Lass **BOOT** los, sobald der Port erscheint. Ermittle ihn erneut. Falls ein Akku angeschlossen ist, schalte das Board vor dem Wiederanschliessen aus.
3. Führe bei Bedarf zuerst den Befehl mit `read-flash` aus. Er sichert den bisherigen internen Flash in `lilygo-h741-01-backup.bin`. Wenn du eine Sicherung machen möchtest und der Befehl fehlschlägt, halte vor dem Schreiben an. Übertrage die Preview mit `write-flash`. Der Startoffset ist **0x0**.

   **Windows**
   ```powershell
   .\.venv\Scripts\python.exe -m esptool --chip esp32s3 --port COM7 read-flash 0x0 0x1000000 lilygo-h741-01-backup.bin
   .\.venv\Scripts\python.exe -m esptool --chip esp32s3 --port COM7 write-flash 0x0 planeslate-micro-lilygo-h741-01-preview.1-factory.bin
   ```

   **macOS und Linux**
   ```sh
   .venv/bin/python -m esptool --chip esp32s3 --port /dev/ttyACM0 read-flash 0x0 0x1000000 lilygo-h741-01-backup.bin
   .venv/bin/python -m esptool --chip esp32s3 --port /dev/ttyACM0 write-flash 0x0 planeslate-micro-lilygo-h741-01-preview.1-factory.bin
   ```

4. Warte, bis esptool das Schreiben bestätigt hat. Falls das Board im Downloadmodus bleibt, starte es mit losgelassener **BOOT**-Taste neu. Bei **Permission denied** unter Linux prüfe den Zugriff deines Benutzerkontos auf den seriellen Port. Wenn kein Port erscheint, versuche ein anderes USB-Datenkabel.

### 4. PlaneSlate einrichten und testen

1. Verbinde dein Handy oder deinen Computer mit dem WLAN **PLANESLATE-Setup**. Öffne im Browser `http://192.168.4.1/`, wähle dein **2,4-GHz-WLAN** und speichere WLAN-Daten und Standort.
2. Wechsle zurück ins Heimnetz. Öffne die im Setup angezeigte Geräteadresse. Prüfe unter **System Health**, ob das Board verbunden ist und der ADS‑B-Dienst Daten empfängt. Tippe und wische am Display und prüfe Ausrichtung, Farben und Radaransicht. Bei wenig Flugverkehr kann der Radar trotz erfolgreicher Datenabfrage leer sein.
3. Wenn du microSD testen möchtest, stecke eine **FAT32-microSD** ein und prüfe den Speicherstatus in **System Health**. Der ADS‑B-Test funktioniert auch ohne Karte.
4. Melde Ergebnisse in [GitHub Issues](https://github.com/PlaneSlate/firmware/issues). Gib **LilyGO H741-01**, **AMOLED Preview 1**, den betroffenen Schritt und die genaue Statusmeldung an.

## English

This USB preview is exclusively for the **LilyGO T-Display-S3 AMOLED 1.75 (H741-01), panel H0175Y003AM**. Check the SKU on the packaging or in your order. The Micro interface scales to the 466 × 466 AMOLED. The WebUI reports **0.1.0-preview.1**. The firmware image was built and verified. Display, touch, Wi-Fi, ADS‑B and microSD still need testing on a physical LilyGO H741-01 board.

### Changes in this preview

- Replaces the previous Waveshare 1.75 preview with **LilyGO H741-01**. Use these files exclusively on this board.
- CO5300 QSPI at 466 × 466, six-column offset and even write windows; panel power enabled on GPIO16.
- CST9217 touch with both axes mirrored. Display and touch rotate together. New settings default to **90°**; **Screen Orientation** supports 0°, 90°, 180° and 270°. Existing settings are retained by application-only updates.
- microSD on a separate SPI bus, without formatting on mount. No AXP2101, IMU or audio drivers for this board.
- **Experimental; not yet tested on physical LilyGO hardware.** Firmware OTA remains blocked for this preview. Install manually over USB.

### 1. Download and prepare

- Under **Assets**, download `planeslate-micro-lilygo-h741-01-preview.1.zip` and extract the entire archive. On Windows, right-click and choose **Extract All**. On a Mac, double-click the ZIP. On Linux, choose **Extract Here** in your file manager. The extracted folder contains `planeslate-micro-lilygo-h741-01-preview.1-factory.bin`, this guide, the checksums and the licence.
- You need a USB-C **data cable**, **Python 3.10 or newer**, and internet access to install the flashing tool. The firmware is for private, noncommercial use. See `LICENSE.txt` for the terms.
- **The factory image overwrites the existing firmware and settings in internal flash.** To keep a copy of the previous state, back up the 16 MB of internal flash as described in step 3 before flashing.

### 2. Open a command window and install esptool

A terminal is a window for typing commands. Copy one line at a time from the code block, paste it, press **Enter**, and wait for the prompt to return.

<details>
<summary>Windows</summary>

1. Install [Python 3 for Windows](https://www.python.org/downloads/windows/) if needed. Then open a new PowerShell window as described below.
2. Open the extracted folder in **File Explorer**. Click the **address bar** at the top, type `powershell`, and press **Enter**. PowerShell opens in that folder. Enter `dir` to check that the file ending in `-factory.bin` is listed.
3. Run the commands below. If `py` is unavailable, try `python --version` and use `python` instead of `py` in the first two lines.

   ```powershell
   py --version
   py -m venv .venv
   .\.venv\Scripts\python.exe -m pip install esptool==5.4.0
   ```

</details>

<details>
<summary>macOS and Linux</summary>

1. Install [Python 3 for macOS](https://www.python.org/downloads/macos/) if needed, or use your Linux distribution's package manager.
2. On macOS, press **⌘ + Space**, search for **Terminal**, and press **Enter**. On Linux, search your applications for **Terminal**.
3. Type `cd` followed by a space. Drag the extracted folder from your file manager into the terminal and press **Enter**. You can also paste the full folder path in quotes after `cd`. Run `ls` to check that the file ending in `-factory.bin` is listed.
4. Run the commands below. If Linux reports that `venv` is missing, install it through your package manager. On Ubuntu and Debian the package is called `python3-venv`.

   ```sh
   python3 --version
   python3 -m venv .venv
   .venv/bin/python -m pip install esptool==5.4.0
   ```

</details>

These commands create a separate Python environment in the extracted folder. `pip` installs **esptool** there. esptool transfers the firmware over USB.

To verify the download, compare the firmware file’s SHA-256 value with `LILYGO-SHA256SUMS.txt` in the ZIP. Windows: `Get-FileHash .\planeslate-micro-lilygo-h741-01-preview.1-factory.bin`. macOS: `shasum -a 256 planeslate-micro-lilygo-h741-01-preview.1-factory.bin`. Linux: `sha256sum planeslate-micro-lilygo-h741-01-preview.1-factory.bin`.

### 3. Connect the board and flash the firmware

1. Close any open web flasher or serial monitor. Run the relevant command below once with the board unplugged and once with it plugged in. The new entry is your USB port.

   **Windows**
   ```powershell
   .\.venv\Scripts\python.exe -m serial.tools.list_ports -v
   ```

   **macOS and Linux**
   ```sh
   .venv/bin/python -m serial.tools.list_ports -v
   ```

2. Replace `COM7` or `/dev/ttyACM0` in the commands below with the port you found. On macOS it usually starts with `/dev/cu.usbmodem`. If the port is missing or esptool stays on **Connecting…**, disconnect power, hold **BOOT**, and reconnect USB. Release **BOOT** when the port appears. Check the port again. If a battery is connected, switch the board off before reconnecting it.
3. If you want a backup, run `read-flash` first. It saves a copy of the existing internal flash to `lilygo-h741-01-backup.bin`. If you want a backup and the read fails, stop before writing. Run `write-flash` to install the preview at offset **0x0**.

   **Windows**
   ```powershell
   .\.venv\Scripts\python.exe -m esptool --chip esp32s3 --port COM7 read-flash 0x0 0x1000000 lilygo-h741-01-backup.bin
   .\.venv\Scripts\python.exe -m esptool --chip esp32s3 --port COM7 write-flash 0x0 planeslate-micro-lilygo-h741-01-preview.1-factory.bin
   ```

   **macOS and Linux**
   ```sh
   .venv/bin/python -m esptool --chip esp32s3 --port /dev/ttyACM0 read-flash 0x0 0x1000000 lilygo-h741-01-backup.bin
   .venv/bin/python -m esptool --chip esp32s3 --port /dev/ttyACM0 write-flash 0x0 planeslate-micro-lilygo-h741-01-preview.1-factory.bin
   ```

4. Wait for esptool to confirm the write. If the board stays in download mode, restart it with **BOOT** released. If Linux reports **Permission denied**, check your account's access to the serial port. If no port appears, try a different USB data cable.

### 4. Set up and test PlaneSlate

1. Connect your phone or computer to **PLANESLATE-Setup**. Open `http://192.168.4.1/` in your browser, choose your **2.4 GHz Wi-Fi network**, and save your network details and location.
2. Rejoin your home network and open the device address shown during setup. In **System Health**, check the network connection and ADS‑B data reception. Tap and swipe on the device and check display orientation, colours and radar. With little traffic nearby, the radar may be empty even when a data request succeeds.
3. To test microSD, insert a **FAT32-formatted microSD** and check storage in **System Health**. You can test ADS‑B with the card removed.
4. Report results in [GitHub Issues](https://github.com/PlaneSlate/firmware/issues). Include **LilyGO H741-01**, **AMOLED Preview 1**, the step you were testing, and the exact status message.


## Existing LilyGO PlaneSlate installations / Bestehende LilyGO-Installationen

Only for this same LilyGO preview, with the bundled partition layout and application at 0x10000: use `firmware.bin` from the ZIP for an application-only update. Do **not** use the factory image for an update that must preserve settings. Do not use this method to migrate another board or a different partition layout. Close the Web Installer and any serial monitors first. Replace COM7 with your actual port.

Nur für dieselbe LilyGO-Preview mit dem beiliegenden Partitionslayout und Anwendung an 0x10000: Für ein Update unter Erhalt der Einstellungen `firmware.bin` aus dem ZIP verwenden. Kein Factory-Image verwenden, wenn Einstellungen erhalten bleiben sollen. Dieser Weg eignet sich nicht zur Migration eines anderen Boards oder Partitionslayouts. Zuerst WebInstaller und serielle Monitorprogramme schliessen. COM7 durch den eigenen Port ersetzen.

Windows:
```powershell
.\.venv\Scripts\python.exe -m esptool --chip esp32s3 --port COM7 write-flash 0x10000 firmware.bin
```
macOS / Linux:
```sh
.venv/bin/python -m esptool --chip esp32s3 --port /dev/ttyACM0 write-flash 0x10000 firmware.bin
```

## Hardware acceptance checklist / Hardware-Abnahme

Build and software checks do not confirm physical operation. Still pending on H741-01: cold boot; display colours, brightness and band edges; touch at all four rotations; setup AP and home Wi-Fi; ADS-B reception; FAT32 SPI-microSD read/write/removal/reinsertion; USB reconnect and content transfer; restart with retained settings. Battery charging and RTC features are not part of this preview's acceptance.

Build und Softwareprüfungen bestätigen noch keine Hardwarefunktion. Auf H741-01 ausstehend: Kaltstart; Farben, Helligkeit und Bandgrenzen; Touch bei allen vier Ausrichtungen; Setup-AP und Heim-WLAN; ADS-B-Empfang; FAT32-SPI-microSD lesen/schreiben/entfernen/wiedereinsetzen; USB-Wiedererkennung und Content-Übertragung; Neustart mit erhaltenen Einstellungen. Akkulade- und RTC-Funktionen gehören nicht zur Abnahme dieser Preview.

[Official LilyGO board reference](https://github.com/Xinyuan-LilyGO/T-Display-S3-AMOLED-1.43-1.75) · [H0175Y003AM pin reference](https://github.com/Xinyuan-LilyGO/T-Display-S3-AMOLED-1.43-1.75/blob/main/components/private_library/pin_config.h)

## Software validation / Softwareprüfung

The LilyGO firmware build and board tests passed. 47,010 checks passed across domain behavior, services, settings, the settings UI, and airport UI including rotation. The complete UI suite currently stops at a Plus tracking-map pixel assertion (`embedded/tests/plus_ui_cases.hpp:271`). This full-suite failure is recorded separately; the full UI suite is not reported as passed. Hardware acceptance remains pending.

LilyGO-Firmware-Build und Board-Tests erfolgreich. 47.010 Prüfungen für Datenverarbeitung, Dienste, Einstellungen, Einstellungsmenü und Flughafenansichten einschliesslich Drehung bestanden. Der vollständige UI-Test stoppt im aktuellen Projektstand bei einer Plus-Tracking-Karten-Pixelprüfung (`embedded/tests/plus_ui_cases.hpp:271`). Dieser Fehler ist separat erfasst; der vollständige UI-Test wird nicht als bestanden ausgewiesen. Die Hardware-Abnahme steht aus.
