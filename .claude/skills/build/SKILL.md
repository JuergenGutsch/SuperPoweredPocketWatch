---
name: build
description: Build the SuperPoweredPocketWatch firmware with ESP-IDF and report errors/warnings and binary size. Use after any change to main/, components/, CMakeLists or sdkconfig.
---

# Build the firmware

1. Run from the repo root (PowerShell):
   ```
   ./tools/idf.ps1 build 2>&1 | Select-String -Pattern 'error|warning:|binary size|Project build complete|FAILED'
   ```
   First build takes several minutes; give the command a 10-minute timeout.
2. On success, report the line `SuperPoweredPocketWatch.bin binary size ... (NN% free)`.
3. On failure, show the first compiler error with file:line, fix it, rebuild.
   - "downloaded component ... is corrupted": delete `managed_components/` and
     `dependencies.lock`, rebuild.
   - A missing header from another component: add it to `PRIV_REQUIRES` in that
     component's `CMakeLists.txt`.
4. If logic in `components/watch_core` changed, also run the `test` skill.
