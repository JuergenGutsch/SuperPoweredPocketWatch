#pragma once

// Nova's AI-mode screen: a steampunk oscilloscope (artwork from
// tools/render_oscilloscope.py). The green trace follows Nova's voice while
// she talks; the red lamp glows while listening and flickers while thinking.
//
// Lives on its own LVGL screen object; switch to it with lv_screen_load_anim().
// Not thread-safe: use from the LVGL task or while holding the display lock.

#include <array>
#include <cstdint>
#include <span>

#include "lvgl.h"
#include "watch_core/conversation.hpp"

namespace watch_face {

class AiFace {
public:
    AiFace();  // creates its own (not yet visible) screen
    AiFace(const AiFace&) = delete;
    AiFace& operator=(const AiFace&) = delete;

    lv_obj_t* screen() const { return screen_; }

    // Call every frame while the screen is visible. `recent_audio` = the
    // last samples Nova played; only its loudness is used (the wave is synthetic).
    void show(watch_core::AiState state, std::uint32_t now_ms, std::span<const std::int16_t> recent_audio);

    static constexpr int kTracePoints = 40;

private:
    void set_trace(const std::array<float, kTracePoints>& y);

    lv_obj_t* screen_ = nullptr;
    lv_obj_t* trace_ = nullptr;
    lv_obj_t* lamp_ = nullptr;
    lv_image_dsc_t background_dsc_{};
    lv_image_dsc_t lamp_dsc_{};
    std::array<lv_point_precise_t, kTracePoints> points_{};
    bool trace_flat_ = false;
    float level_ = 0.0f;  // smoothed loudness driving the fake trace
    int lamp_opa_ = -1;
};

}  // namespace watch_face
