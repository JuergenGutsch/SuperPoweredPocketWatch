#pragma once

// Screen behaviour on top of DisplayPolicy (timeout, night dimming):
//
//   Awake mode:
//     PWR short press  -> screen off if on, on if off
//     touch            -> screen on / keeps it on
//     PWR long press   -> pocket mode
//   Pocket mode (device "off" in the pocket, clock keeps running):
//     screen off; touch and short presses are ignored
//     PWR long press   -> awake, screen on
//
// Times are monotonic milliseconds; 32-bit wrap-around is handled.

#include <cstdint>

#include "watch_core/button_gesture.hpp"
#include "watch_core/display_policy.hpp"

namespace watch_core {

class ScreenController {
public:
    explicit ScreenController(DisplayPolicy policy = {}, std::uint32_t now_ms = 0)
        : policy_(policy), awake_since_ms_(now_ms) {}

    // Call every frame. last_touch_ms: time of the most recent touch.
    DisplayState update(std::uint32_t now_ms, std::uint32_t last_touch_ms, int local_hour,
                        ButtonGesture pwr = ButtonGesture::None);

    // Call every frame while a conversation with Nova is active. The screen then
    // stays on until `conversation_timeout_ms` (1 min) after the last such call
    // -- or until PWR is pressed.
    void note_conversation(std::uint32_t now_ms) {
        conversation_seen_ = true;
        last_conversation_ms_ = now_ms;
    }

    bool pocket_mode() const { return pocket_; }
    bool touch_enabled() const { return !pocket_; }

private:
    static bool after(std::uint32_t a, std::uint32_t b) { return static_cast<std::int32_t>(a - b) > 0; }

    DisplayPolicy policy_;
    bool pocket_ = false;
    bool forced_off_ = false;         // switched off by PWR; stays off until touch/PWR
    std::uint32_t forced_off_at_ = 0;
    std::uint32_t awake_since_ms_;    // start of the current "on" period (button wake)
    bool conversation_seen_ = false;
    std::uint32_t last_conversation_ms_ = 0;
    DisplayState last_{true, policy_.day_brightness};
};

}  // namespace watch_core
