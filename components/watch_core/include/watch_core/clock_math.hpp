#pragma once

// Pure clock logic: no ESP-IDF headers allowed in watch_core, so it can be
// unit-tested on the PC (see tests/host).

#include <cstdint>
#include <string>

namespace watch_core {

struct TimeOfDay {
    int hour;    // 0..23
    int minute;  // 0..59
    int second;  // 0..59
};

// Angles in degrees, 0 = 12 o'clock, increasing clockwise.
struct HandAngles {
    float hour;
    float minute;
    float second;
};

// Converts seconds since midnight to a TimeOfDay. Values outside one day wrap
// around (e.g. 86400 -> 00:00:00, -1 -> 23:59:59).
TimeOfDay time_of_day_from_seconds(std::int64_t seconds_since_midnight);

// Hand angles for an analog clock face. Hour and minute hands move smoothly.
HandAngles hand_angles(const TimeOfDay& t);

// "14:05" in 24h mode, "2:05 PM" in 12h mode.
std::string format_time(const TimeOfDay& t, bool use_24h);

}  // namespace watch_core
