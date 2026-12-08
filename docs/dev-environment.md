# Development environment

## Overview

| What | Where / version |
|---|---|
| OS / shell | Windows 11, PowerShell 7 (WSL Ubuntu-22.04 for host tests) |
| Firmware SDK | ESP-IDF **v6.1.1** at `C:\esp\v6.1.1\esp-idf`, tools in `C:\Espressif\tools` (installed by Espressif Installation Manager, config `C:\Espressif\tools\eim_idf.json`) |
| Firmware compiler | `xtensa-esp32s3-elf-gcc` 15.2 (C++23-capable) |
| Host test compiler | WSL Ubuntu-22.04: g++ 11.4, CMake 3.22, Ninja 1.10 |
| Test framework | GoogleTest 1.15.2 (downloaded by CMake FetchContent) |
| Editor | VS Code + ESP-IDF extension (`espressif.esp-idf-extension`) + clangd (`llvm-vs-code-extensions.vscode-clangd`) |
| Device | see [device.md](device.md), on `COM5` |

ESP-IDF is **not** on PATH by default. Always go through `tools/idf.ps1`, which
dot-sources `C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1` first.

## Commands

Run from the repo root in PowerShell.

| Task | Command | Notes |
|---|---|---|
| Build firmware | `./tools/idf.ps1 build` | first build ~5 min, then incremental |
| Flash | `./tools/idf.ps1 -p COM5 flash` | overwrites the app on the device |
| Watch serial output (agent) | `C:/Espressif/tools/python/v6.1.1/venv/Scripts/python.exe -I tools/monitor.py COM5 15` | resets board, prints 15 s, exits |
| Watch serial output (human) | `./tools/idf.ps1 -p COM5 monitor`, or VS Code "ESP-IDF: Monitor Device" | interactive; exit with `Ctrl+]` |
| Host unit tests | `./tools/test.ps1` (`-Filter <regex>`, `-Clean`) | runs in WSL, no device needed |
| Configure | edit `sdkconfig.defaults`, delete `sdkconfig`, build | `sdkconfig` is regenerated from the defaults; `menuconfig` is interactive (user only) |
| Re-render watch-face artwork | `tools/.venv/Scripts/python.exe tools/render_watchface.py` | writes `components/watch_face/assets/*.bin`, `generated/watch_face_assets.hpp`, `docs/images/watch_face_preview.png` |
| Re-render AI-mode (oscilloscope) artwork | `tools/.venv/Scripts/python.exe tools/render_oscilloscope.py` | writes `components/watch_face/assets/scope_*.bin`, `generated/ai_face_assets.hpp`, `docs/images/ai_face_preview.png`; reuses helpers from `render_watchface.py` |
| Add a managed component | `./tools/idf.ps1 add-dependency "ns/name^x.y.z"` | adds to `main/idf_component.yml` |
| Clean | `./tools/idf.ps1 fullclean` | |

`idf.py monitor` and `menuconfig` need a real terminal (TTY); agents can't use
them — use `tools/monitor.py` and config files instead.

### Deepgram API key

Nova's AI uses the Deepgram Voice Agent. The key is compiled in from
`main/ai_secrets.h` (git-ignored, template `main/ai_secrets.example.h`);
never commit, print or log it. Without the file Nova is a parrot. Billing is
per minute of open connection (only during a conversation).

### Wi-Fi credentials

Wi-Fi SSID/password are compiled in from `main/wifi_secrets.h`, which is
**git-ignored** — never commit it, never copy its values into other files,
logs or docs. Template: `main/wifi_secrets.example.h`. Without the file the
firmware still builds and runs, but skips Wi-Fi time sync (logs a warning).
SSIDs are case-sensitive. A connect failure with reason 201 means "network not
found"; the firmware then scans and logs whether the SSID is visible.

### Artwork pipeline

The watch face is pre-rendered on the PC by `tools/render_watchface.py`
(Pillow + NumPy, drawn procedurally at 4× and downsampled). The generated
files are committed, so building the firmware never needs Python/Pillow.
The script's venv lives in `tools/.venv` (git-ignored); create it with:

```
C:/Espressif/tools/python/python.exe -m venv tools/.venv
tools/.venv/Scripts/python.exe -m pip install pillow numpy
```

Formats: the dial is RGB565 (opaque, 466×466); everything else is ARGB8888
with a pivot point, rotated at runtime by LVGL. Positions/pivots come from the
generated header — change layout only in the script, never by hand. Look at
`docs/images/watch_face_preview.png` after re-rendering.

## Project layout

```
CLAUDE.md                 agent instructions (imports docs/*.md)
CMakeLists.txt            ESP-IDF project "SuperPoweredPocketWatch"
main/                     firmware entry point (app_main) + hardware wiring:
                          display (own LVGL/panel setup), audio (I2S + codecs, TDM),
                          wake_word (ESP-SR "Hey Nova"), voice_session (AI mode,
                          Deepgram AI), wifi_link (Wi-Fi on demand),
                          time_sync, pmic_axp2101
  idf_component.yml       managed dependencies (Waveshare BSP, ...)
components/
  watch_core/             hardware-independent C++ logic (NO ESP-IDF headers)
  watch_face/             LVGL analog watch face, AI-mode oscilloscope (AiFace),
                          status view (StatusFace),
                          generated artwork (assets/, generated/)
partitions.csv            flash layout (6 MB app, 2 MB "model" partition for ESP-SR)
sdkconfig.defaults        our config changes (PSRAM, flash size, CPU speed, ...)
managed_components/       downloaded by the component manager (git-ignored)
dependencies.lock         exact versions of managed components (commit it)
tests/host/               GoogleTest unit tests, built with g++ in WSL
tools/                    idf.ps1, test.ps1, monitor.py
docs/                     device.md, dev-environment.md
.claude/                  skills and agents for Claude Code
.vscode/                  ESP-IDF extension + clangd settings
```

## Architecture rule: logic vs. hardware

- **`components/watch_core`** (and future pure components): plain C++, may only
  include the C++ standard library and other pure components. These get unit
  tests in `tests/host/`. Add new sources to both the component's
  `CMakeLists.txt` and `tests/host/CMakeLists.txt`.
- **Hardware code** (display, touch, audio, Wi-Fi, RTC, NVS) lives in `main/`
  or hardware components. Expose it to logic through small interfaces
  (abstract classes) so tests can use fakes.
- Write C++ that compiles with **both** g++ 11 (host tests) and gcc 15 (firmware):
  stick to C++20 features g++ 11 supports — e.g. no `std::format`, no `std::expected`.
- ESP-IDF entry points called by C code need `extern "C"`.

## Gotchas

- **ccache disabled** in `tools/idf.ps1` (`IDF_CCACHE_ENABLE=0`): ccache misses
  secrets headers that appear later (`__has_include`) and serves a stale
  object without them. The VS Code extension may still use ccache: after
  creating `main/wifi_secrets.h` or `main/ai_secrets.h` there, run `fullclean`.

- **Don't cut off flash output** with `Select-Object -First N`: it stops the
  pipeline and leaves esptool hanging mid-flash, holding COM5 ("Access is
  denied"). Collect the output first, then filter. After an interrupted flash do
  a full write (`esptool ... write-flash @flash_args` in `build/`), because
  `idf.py flash` only writes the differences to the last build.
- **Component download "corrupted"**: transient. Delete `managed_components/`
  and `dependencies.lock`, then build again.
- **clangd can't find `stddef.h` / `NULL`**: the `esp-clangd` package lacks
  clang's builtin headers; `.vscode/settings.json` passes
  `--resource-dir=...esp-clang\...\lib\clang\21`. Update that path when ESP-IDF
  tools are upgraded.
- **"FreeRTOS.h unused" hint**: false positive; `freertos/FreeRTOS.h` must be
  included before other FreeRTOS headers. Suppressed in `.clangd`.
- **CMake 3.22 in WSL**: don't use options newer than 3.22 in
  `tests/host/CMakeLists.txt` (e.g. `DOWNLOAD_EXTRACT_TIMESTAMP` breaks it).
- **Flash doesn't connect**: hold BOOT, tap RESET (or re-plug USB), release
  BOOT, retry. The port number may change after re-plugging.
- **Host test build dir** is `~/.cache/superpoweredpocketwatch/host-tests` inside
  WSL (fast, outside the repo). `-Clean` wipes it.
