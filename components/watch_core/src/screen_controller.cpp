#include "watch_core/screen_controller.hpp"

namespace watch_core {

DisplayState ScreenController::update(std::uint32_t now_ms, std::uint32_t last_touch_ms, int local_hour,
                                      ButtonGesture pwr) {
    if (pwr == ButtonGesture::LongPress) {
        pocket_ = !pocket_;
        forced_off_ = false;
        awake_since_ms_ = now_ms;  // leaving pocket mode: screen on with a fresh timeout
    }
    if (pocket_) {
        return last_ = DisplayState{false, 0};
    }

    if (pwr == ButtonGesture::ShortPress) {
        if (last_.on) {
            forced_off_ = true;
            forced_off_at_ = now_ms;
        } else {
            forced_off_ = false;
            awake_since_ms_ = now_ms;
        }
    }
    if (forced_off_ && after(last_touch_ms, forced_off_at_)) {
        forced_off_ = false;  // a touch after switching off wakes the screen
    }
    if (forced_off_) {
        return last_ = DisplayState{false, 0};
    }

    const std::uint32_t last_activity = after(last_touch_ms, awake_since_ms_) ? last_touch_ms : awake_since_ms_;
    DisplayState state = policy_.evaluate(now_ms - last_activity, local_hour);
    if (!state.on && conversation_seen_ && now_ms - last_conversation_ms_ < policy_.conversation_timeout_ms) {
        state = policy_.evaluate(0, local_hour);  // still within the longer "after a conversation" time
    }
    return last_ = state;
}

}  // namespace watch_core
