#pragma once

// The analog 1880s-style watch face, drawn with LVGL from pre-rendered
// artwork (see tools/render_watchface.py).
//
// Not thread-safe: create it and call show() from the LVGL task (e.g. an
// lv_timer callback) or while holding the display lock.

#include <array>
#include <cstdint>

#include "lvgl.h"
#include "watch_core/clock_math.hpp"

namespace watch_face_assets {
struct Asset;
}

namespace watch_face {

class WatchFace {
public:
    // Builds all LVGL objects as children of `parent` (usually the screen).
    explicit WatchFace(lv_obj_t* parent);

    WatchFace(const WatchFace&) = delete;
    WatchFace& operator=(const WatchFace&) = delete;

    // Moves hands and gears to the given time. Cheap to call often: objects
    // are only touched when their angle actually changes.
    void show(const watch_core::TimeOfDay& time);

    static constexpr int kBeatsPerSecond = 5;  // 18,000 beats/hour, like an 1880s watch

private:
    struct Rotating {
        lv_obj_t* obj = nullptr;
        std::int32_t tenths = -1;  // current rotation in 0.1 degree units
    };

    lv_obj_t* add_image(lv_obj_t* parent, const watch_face_assets::Asset& asset, lv_image_dsc_t& dsc,
                        float pivot_screen_x, float pivot_screen_y, bool rotates);
    static void rotate(Rotating& r, float degrees);

    // Image descriptors must outlive the LVGL objects that point to them.
    std::array<lv_image_dsc_t, 16> dscs_{};
    std::size_t next_dsc_ = 0;

    std::array<Rotating, 3> gears_{};
    Rotating second_shadow_, second_;
    Rotating hour_shadow_, hour_;
    Rotating minute_shadow_, minute_;
};

}  // namespace watch_face
