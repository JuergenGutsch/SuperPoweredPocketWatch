# SuperPoweredPocketWatch

A "pocket watch on steroids": firmware for a round ESP32-S3 AMOLED device that
shows a clock face by default and lets the user talk to an AI over Wi-Fi.
More features will follow.

## About the user

- The user does **not read C/C++**. They know **C#, TypeScript and Python**.
  When explaining code or changes, explain in those terms (e.g. `&x` out-param ≈
  C# `out`, `vTaskDelay` ≈ `await Task.Delay`, RAII ≈ `using`/`IDisposable`).
- Claude writes the C++; the user reviews behaviour, not syntax. Summaries should
  say what the code does and why, not just list files.

## Ground rules

- Language: **C++** for our code (`.cpp/.hpp`); ESP-IDF, BSP and LVGL are C and
  are called directly. Keep code compatible with g++ 11 / C++20 (host tests).
- Hardware-independent logic goes in pure components (`components/watch_core`)
  and gets GoogleTest unit tests in `tests/host/`. Run `./tools/test.ps1` after
  changing logic; build with `./tools/idf.ps1 build` after any firmware change.
- Flashing replaces the firmware on the device. Flash when the task is to run
  something on the device; **never** run `erase-flash`, write a factory image,
  or burn eFuses without asking.
- `main/wifi_secrets.h` holds the user's Wi-Fi password: git-ignored, never
  commit it, print it, or copy it anywhere else.
- Use the Waveshare **1.75C** BSP and docs. The plain *1.75* board has
  different pins and flash size — don't copy its values.
- Keep `docs/device.md` and `docs/dev-environment.md` up to date when you learn
  something new about the hardware or tooling.

## Reference

@docs/device.md
@docs/dev-environment.md
