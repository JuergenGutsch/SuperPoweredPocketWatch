#pragma once

// Decides whether the screen is on and how bright, from user inactivity and
// the local time of day.

#include <cstdint>

namespace watch_core {

struct DisplayState {
    bool on;
    int brightness_percent;  // 0..100; 0 when off

    bool operator==(const DisplayState& o) const { return on == o.on && brightness_percent == o.brightness_percent; }
    bool operator!=(const DisplayState& o) const { return !(*this == o); }
};

struct DisplayPolicy {
    std::uint32_t timeout_ms = 20'000;  // screen off after this much inactivity
    std::uint32_t conversation_timeout_ms = 60'000;  // after a conversation with Nova: screen off after this much quiet
    int day_brightness = 80;
    int night_brightness = 25;
    int night_start_hour = 22;  // night is [start, end), may wrap past midnight
    int night_end_hour = 7;

    bool is_night(int local_hour) const;
    DisplayState evaluate(std::uint32_t inactive_ms, int local_hour) const;
};

}  // namespace watch_core
