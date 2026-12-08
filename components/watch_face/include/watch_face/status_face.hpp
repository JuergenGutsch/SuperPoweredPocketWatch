#pragma once

// The status view (swipe the clock to the left): battery, USB and Wi-Fi.
// Text only on black, cheap to draw and kind to the AMOLED.
// Call everything from the LVGL task (or with the display lock held).

#include "lvgl.h"
#include "watch_core/device_status.hpp"

namespace watch_face {

class StatusFace {
public:
    StatusFace();  // creates its own (not yet visible) screen
    StatusFace(const StatusFace&) = delete;
    StatusFace& operator=(const StatusFace&) = delete;

    lv_obj_t* screen() const { return screen_; }

    // Redraws only the lines whose text changed.
    void show(const watch_core::PowerStatus& power, const watch_core::StatusText& text);

private:
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* battery_ = nullptr;
    lv_obj_t* battery_detail_ = nullptr;
    lv_obj_t* usb_ = nullptr;
    lv_obj_t* wifi_ = nullptr;
    lv_obj_t* wifi_detail_ = nullptr;
};

}  // namespace watch_face
