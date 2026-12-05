#pragma once

// Pure clock logic: no ESP-IDF headers allowed in watch_core, so it can be
// unit-tested on the PC (see tests/host).

#include <cstdint>
#include <string>

namespace watch_core {

struct TimeOfDay {
    int hour;             // 0..23
    int minute;           // 0..59
    int second;           // 0..59
    int millisecond = 0;  // 0..999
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

// Hand angles for an analog clock face. Hour and minute hands move smoothly
// with every whole second. The second hand ticks `beats_per_second` times per
// second (1 = classic quartz tick, 5 = 18,000 bph mechanical pocket watch).
HandAngles hand_angles(const TimeOfDay& t, int beats_per_second = 1);

// "14:05" in 24h mode, "2:05 PM" in 12h mode.
std::string format_time(const TimeOfDay& t, bool use_24h);

}  // namespace watch_core
