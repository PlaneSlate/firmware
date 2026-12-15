# Building the released PlaneSlate firmware

These sources are provided under the private, noncommercial [LICENSE](LICENSE).
They are not OSI-licensed open source. Third-party licenses remain separate.

## 1. Get the matching source

Install Git and Python 3.11 or newer. Open Terminal or PowerShell:

```sh
git clone https://github.com/PlaneSlate/firmware.git
cd firmware
git checkout source-mini-1.1.10
```

Choose exactly one source tag and the matching build environment:

| Device | Source tag | Environment | P4 revision |
| --- | --- | --- | --- |
| Micro 1.85-inch, 360×360 | `source-micro-1.1.9` | `micro_360` | ESP32-S3 |
| Mini 3.4-inch, 800×800 | `source-mini-1.1.10` | `mini_800` | 3.1–3.99 |
| Mini 3.4-inch preview | `source-mini-1.1.10` | `mini_800_v13` | exactly 1.3 |
| Plus 5-inch, 1280×720 | `source-plus-1.0.6` | `plus_1280` | 3.1–3.99 |
| Plus 5-inch preview | `source-plus-1.0.6` | `plus_1280_v13` | exactly 1.3 |

Use the appropriate `git checkout` command before building. Revision 1.3 remains
a separate hardware preview. Other display variants need their own releases.

## 2. Install the build tools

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

Replace `mini_800` with the environment from the table. The first build downloads
the pinned pioarduino platform, framework and toolchain; allow enough disk space
and time. The platform URL and vendor-library provenance are pinned in source.
Do not update dependencies when reproducing a released source snapshot.

The output is `embedded/.pio/build/<environment>/firmware.bin`, together with the
ELF, bootloader and partition files. Generated fonts, maps/search indexes and
WebUI assets are supplied; normal builds need no private backend, API key or
livery download. This is the exact runtime source snapshot, not a promise of
byte-identical binaries: build timestamps, paths and SDK/tool versions can alter
binary hashes. Official release hashes are in `SOURCE_PROVENANCE.json`.

## 3. Install safely

For official binaries and complete first installation, use the
[Web Installer](https://planeslate.com/installer/) and exact device model.
Use its content-install step to obtain Liveries & Catalogs separately.

The build commands above do not flash a device. Installing a self-built image
requires the manual procedure for the exact board, revision and installed
partition layout. The normal on-device firmware updater uses official release
feeds; these instructions do not assume it accepts arbitrary custom images.
Inspect the image identity and the active OTA slot before any application-only
write. Never assume the active application is at 0x10000. Do not erase flash or
overwrite NVS, the partition table or OTA boot selection for an ordinary update.
Do not bypass hardware/version checks with `--force`. Back up settings and use
the matching release's installation/recovery documentation; there is no single
safe write-flash command for every existing installation.

## Optional native tests

Install a C++17 compiler, or Zig 0.13.0, and test dependencies:

```sh
python -m pip install -r requirements-test.txt
python embedded/tools/check_sources.py
python embedded/tools/test_native.py --compiler /path/to/zig --suite domain services setup wifi startup ui
```

On Windows pass the path to `zig.exe`; on macOS/Linux use your virtual
environment's Python. Tests generate synthetic PNG and catalog fixtures; no
private or community livery artwork is included. Sources and optional generator
tools under `shared`/`tools` support these tests; runtime builds use the supplied
frozen headers/data. Historical export provenance refers to the original
mapping inputs; regenerating metadata is a separate content-development task.

Hardware checks still require the actual device. A successful build/native test
does not establish display, USB, Wi-Fi or SD compatibility on untested hardware.
