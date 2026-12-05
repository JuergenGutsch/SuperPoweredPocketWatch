#include "watch_core/gear_train.hpp"

#include <cmath>

namespace watch_core {

float normalize_degrees(float degrees) {
    float d = std::fmod(degrees, 360.0f);
    if (d < 0.0f) {
        d += 360.0f;
    }
    return d >= 360.0f ? 0.0f : d;
}

float driven_gear_angle(float driver_degrees, int driver_teeth, int driven_teeth, float phase_degrees) {
    const float ratio = static_cast<float>(driver_teeth) / static_cast<float>(driven_teeth);
    return normalize_degrees(-driver_degrees * ratio + phase_degrees);
}

float ticking_angle(double elapsed_seconds, float degrees_per_second, int beats_per_second) {
    const int bps = beats_per_second < 1 ? 1 : beats_per_second;
    const double beats = std::floor(elapsed_seconds * bps);
    const double degrees = std::fmod(beats / bps * degrees_per_second, 360.0);
    return normalize_degrees(static_cast<float>(degrees));
}

}  // namespace watch_core
