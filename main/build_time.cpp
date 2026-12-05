// Recompiled on every build (main/CMakeLists.txt touches this file), so these
// macros hold the time of the latest build. Used as the clock's start time
// until it can sync over Wi-Fi.

extern "C" const char* firmware_build_date() { return __DATE__; }
extern "C" const char* firmware_build_time() { return __TIME__; }
