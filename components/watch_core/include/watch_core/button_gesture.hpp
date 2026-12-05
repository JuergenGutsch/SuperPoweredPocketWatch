#pragma once

// Turns raw press/release edges of a button into gestures:
//   short press  = released within short_max_ms
//   long press   = held for long_ms (fires once, while still held)
// Holds between the two produce nothing. Times are monotonic milliseconds;
// wrap-around of the 32-bit counter is handled.

#include <cstdint>

namespace watch_core {

enum class ButtonGesture { None, ShortPress, LongPress };

class ButtonGestureDetector {
public:
    explicit ButtonGestureDetector(std::uint32_t short_max_ms = 1000, std::uint32_t long_ms = 4000)
        : short_max_ms_(short_max_ms), long_ms_(long_ms) {}

    // Feed edges as they happen; feed tick() regularly (e.g. every frame) so a
    // long press is reported while the button is still held.
    ButtonGesture pressed(std::uint32_t now_ms);
    ButtonGesture released(std::uint32_t now_ms);
    ButtonGesture tick(std::uint32_t now_ms);

    bool is_held() const { return held_; }

private:
    std::uint32_t short_max_ms_;
    std::uint32_t long_ms_;
    bool held_ = false;
    bool long_reported_ = false;
    std::uint32_t pressed_at_ = 0;
};

}  // namespace watch_core
