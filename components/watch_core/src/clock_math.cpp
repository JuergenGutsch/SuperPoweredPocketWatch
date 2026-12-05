#include "watch_core/clock_math.hpp"

#include <cstdio>

namespace watch_core {

namespace {
constexpr std::int64_t kSecondsPerDay = 24 * 60 * 60;
}

TimeOfDay time_of_day_from_seconds(std::int64_t seconds_since_midnight) {
    std::int64_t s = ((seconds_since_midnight % kSecondsPerDay) + kSecondsPerDay) % kSecondsPerDay;
    return TimeOfDay{
        static_cast<int>(s / 3600),
        static_cast<int>((s / 60) % 60),
        static_cast<int>(s % 60),
    };
}

HandAngles hand_angles(const TimeOfDay& t) {
    const float seconds = static_cast<float>(t.second);
    const float minutes = static_cast<float>(t.minute) + seconds / 60.0f;
    const float hours = static_cast<float>(t.hour % 12) + minutes / 60.0f;
    return HandAngles{
        hours * 30.0f,    // 360 / 12
        minutes * 6.0f,   // 360 / 60
        seconds * 6.0f,
    };
}

std::string format_time(const TimeOfDay& t, bool use_24h) {
    char buf[16];
    if (use_24h) {
        std::snprintf(buf, sizeof buf, "%02d:%02d", t.hour, t.minute);
    } else {
        const int h12 = (t.hour % 12 == 0) ? 12 : t.hour % 12;
        std::snprintf(buf, sizeof buf, "%d:%02d %s", h12, t.minute, t.hour < 12 ? "AM" : "PM");
    }
    return buf;
}

}  // namespace watch_core
