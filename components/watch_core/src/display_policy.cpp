#include "watch_core/display_policy.hpp"

namespace watch_core {

bool DisplayPolicy::is_night(int local_hour) const {
    if (night_start_hour == night_end_hour) {
        return false;
    }
    if (night_start_hour < night_end_hour) {
        return local_hour >= night_start_hour && local_hour < night_end_hour;
    }
    return local_hour >= night_start_hour || local_hour < night_end_hour;  // wraps midnight
}

DisplayState DisplayPolicy::evaluate(std::uint32_t inactive_ms, int local_hour) const {
    if (inactive_ms >= timeout_ms) {
        return DisplayState{false, 0};
    }
    return DisplayState{true, is_night(local_hour) ? night_brightness : day_brightness};
}

}  // namespace watch_core
