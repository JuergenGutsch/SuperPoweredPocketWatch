---
name: test
description: Build and run the host (PC) unit tests with GoogleTest in WSL. Use after changing hardware-independent logic in components/, or when adding/changing tests in tests/host/.
---

# Run host unit tests

1. Run from the repo root:
   ```
   ./tools/test.ps1                 # all tests
   ./tools/test.ps1 -Filter Clock   # ctest -R regex
   ./tools/test.ps1 -Clean          # after CMake changes or odd cache errors
   ```
   First run downloads GoogleTest; allow a few minutes.
2. Report: `N% tests passed, X failed out of Y`, and for failures the test name
   plus the expected/actual values from the output.

## Writing tests

- Tests live in `tests/host/<component>/<file>_test.cpp`, one `TEST(Suite, Case)`
  per behaviour. Test names should read like a sentence
  (`HandAngles.HourHandMovesWithMinutes`).
- New pure source files must be added to `tests/host/CMakeLists.txt` as well as
  the component's own `CMakeLists.txt`.
- Only pure code is testable here: no `esp_*.h`, FreeRTOS, LVGL or BSP headers.
  For logic that needs hardware, inject an interface and use a fake in the test.
- Keep to C++20 features that g++ 11 supports, and CMake ≤ 3.22 features.
