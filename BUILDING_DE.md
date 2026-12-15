# Veröffentlichte PlaneSlate-Firmware selbst bauen

Der Quellcode steht unter der [Lizenz für private, nichtkommerzielle Nutzung](LICENSE).
Dies ist „Source available“, keine OSI-Open-Source-Lizenz. Die Lizenzen fremder
Bibliotheken und Daten bleiben unverändert.

## 1. Passenden Quellstand laden

Git und Python ab Version 3.11 installieren. Terminal oder PowerShell öffnen:

```sh
git clone https://github.com/PlaneSlate/firmware.git
cd firmware
git checkout source-mini-1.1.10
```

| Gerät | Quellcode-Tag | Build-Umgebung |
| --- | --- | --- |
| Micro 1,85 Zoll | `source-micro-1.1.9` | `micro_360` |
| Mini 3,4 Zoll, P4 Rev. 3.1–3.99 | `source-mini-1.1.10` | `mini_800` |
| Mini 3,4 Zoll, exakt P4 Rev. 1.3 | `source-mini-1.1.10` | `mini_800_v13` |
| Plus 5 Zoll, P4 Rev. 3.1–3.99 | `source-plus-1.0.6` | `plus_1280` |
| Plus 5 Zoll, exakt P4 Rev. 1.3 | `source-plus-1.0.6` | `plus_1280_v13` |

Vor dem Bauen mit `git checkout` den richtigen Tag wählen. `main` enthält den
Mini-1.1.10-Stand; Micro und Plus benötigen ihre eigenen Tags. Revision 1.3
bleibt eine Hardware-Preview. Andere Displaymodelle benötigen eigene Releases.

## 2. Bauen

Windows PowerShell:

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements-build.txt
.\.venv\Scripts\pio.exe run --project-dir embedded -e mini_800
```

macOS/Linux:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements-build.txt
.venv/bin/pio run --project-dir embedded -e mini_800
```

`mini_800` durch die passende Build-Umgebung aus der Tabelle ersetzen. Der erste
Build lädt die festgelegte pioarduino-Plattform, das Framework und die Toolchain.
Genügend Zeit und Speicherplatz einplanen. Für den veröffentlichten Stand keine
Abhängigkeiten aktualisieren.

Das Anwendungsimage liegt unter `embedded/.pio/build/<Umgebung>/firmware.bin`.
Schriften, WebUI und vorbereitete Suchdaten sind enthalten; für normale Builds
ist kein privates Backend und kein API-Key erforderlich. Liveries und
Airline-Logos sind nicht Teil dieses Repositorys.

Die Laufzeitquellen entsprechen dem jeweiligen Release. Zeitstempel, Build-Pfade
und SDK-/Toolversionen können trotzdem andere Binärprüfsummen erzeugen.
`SOURCE_PROVENANCE.json` enthält die Quellen- und offiziellen Release-Prüfsummen.

## 3. Installieren und Einstellungen erhalten

Für offizielle Firmware und Erstinstallation den
[WebInstaller](https://planeslate.com/installer/) mit dem genauen Gerätemodell
verwenden. Liveries & Catalogs werden dort separat installiert.

Die Build-Befehle flashen kein Gerät. Eigene Images benötigen den manuellen
Ablauf für das genaue Board, die Chiprevision und das installierte
Partitionslayout. Der normale Geräte-Updater verwendet offizielle Release-Feeds;
diese Anleitung setzt keinen Upload beliebiger eigener Images voraus.
Image-Kennung und aktiven OTA-Slot vor einem reinen Anwendungsupdate prüfen.
Die aktive Anwendung nicht pauschal bei 0x10000 annehmen. Für normale Updates
weder Flash löschen noch NVS, Partitionstabelle oder OTA-Boot-Auswahl
überschreiben. Hardware-/Versionsprüfungen nicht mit `--force` umgehen.
Einstellungen sichern und die passende Release-/Wiederherstellungsanleitung
nutzen; ein einziger Flash-Befehl ist nicht für jede vorhandene Installation
sicher.

## Optionale Tests

C++17-Compiler oder Zig 0.13.0 sowie `requirements-test.txt` installieren:

```sh
python -m pip install -r requirements-test.txt
python embedded/tools/check_sources.py
python embedded/tools/test_native.py --compiler /pfad/zu/zig --suite domain services setup wifi startup ui
```

Unter Windows den Pfad zu `zig.exe` verwenden. Unter macOS/Linux die Python-Datei
der virtuellen Umgebung verwenden. Tests erzeugen synthetische Bild-/Katalogdaten
und benötigen keine privaten Liveries. Historische Export-Provenienz bezieht
sich auf die damaligen Mapping-Eingaben; eine Neugenerierung ist eine separate
Aufgabe. Die mitgelieferten eingefrorenen Header/Daten werden direkt gebaut.

Ein erfolgreicher Build ersetzt keinen Test auf echter Hardware. Historische
Entwicklungsnotizen unter `embedded/docs` können älter als die Releases sein;
für Einrichtung und Bedienung gilt der aktuelle Online-User-Guide.
