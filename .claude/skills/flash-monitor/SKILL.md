---
name: flash-monitor
description: Flash the built firmware to the ESP32-S3 device on COM5 and capture its serial output to verify it runs. Use when the user wants to run/try/see the code on the device.
---

# Flash and watch the device

Flashing replaces the app on the device — fine during development. Never
`erase-flash`, flash a factory image, or burn eFuses without asking.

1. Make sure the port exists:
   ```
   Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'COM\d+' -and $_.DeviceID -match 'VID_303A' } | Select Name
   ```
   If it isn't `COM5`, use the shown port and update `docs/device.md`.
2. Build + flash:
   ```
   ./tools/idf.ps1 -p COM5 flash 2>&1 | Select-String -Pattern 'Chip type|Wrote|Hash|rror|Done'
   ```
   "Hash of data verified" for every region = success.
   If it can't connect: ask the user to hold BOOT, tap RESET, release BOOT.
3. Capture output (resets the board, prints N seconds, exits):
   ```
   C:/Espressif/tools/python/v6.1.1/venv/Scripts/python.exe -I tools/monitor.py COM5 15
   ```
   Don't use `idf.py monitor` — it needs an interactive terminal.
4. Report what the device printed (skip the boot log unless it shows errors,
   `Guru Meditation`, `abort()` or a reboot loop). For a crash, decode the
   backtrace addresses with
   `xtensa-esp32s3-elf-addr2line -pfiaC -e build/SuperPoweredPocketWatch.elf <addrs>`
   (inside the ESP-IDF environment).
5. Remind the user what to look for on the device itself (screen, sound), since
   serial output only shows what the code logs.
