#include "watch_core/button_gesture.hpp"

namespace watch_core {

ButtonGesture ButtonGestureDetector::pressed(std::uint32_t now_ms) {
    if (!held_) {
        held_ = true;
        long_reported_ = false;
        pressed_at_ = now_ms;
    }
    return ButtonGesture::None;
}

ButtonGesture ButtonGestureDetector::released(std::uint32_t now_ms) {
    if (!held_) {
        return ButtonGesture::None;
    }
    // A long press may be due but not yet reported if no tick() came in time.
    ButtonGesture g = tick(now_ms);
    held_ = false;
    if (g == ButtonGesture::None && !long_reported_ && now_ms - pressed_at_ <= short_max_ms_) {
        g = ButtonGesture::ShortPress;
    }
    return g;
}

ButtonGesture ButtonGestureDetector::tick(std::uint32_t now_ms) {
    if (held_ && !long_reported_ && now_ms - pressed_at_ >= long_ms_) {
        long_reported_ = true;
        return ButtonGesture::LongPress;
    }
    return ButtonGesture::None;
}

}  // namespace watch_core
