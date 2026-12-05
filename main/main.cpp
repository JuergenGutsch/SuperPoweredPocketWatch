// SuperPoweredPocketWatch firmware entry point.
//
// For now this only logs the time since boot once per second (formatted by
// watch_core). Display, touch, WiFi and audio come in later milestones.

#include <cinttypes>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"  // must come before other freertos/ headers
#include "freertos/task.h"

#include "watch_core/clock_math.hpp"

namespace {
constexpr const char* kTag = "pocketwatch";
}

// ESP-IDF calls app_main() after boot. extern "C" because the framework is C.
extern "C" void app_main(void) {
    ESP_LOGI(kTag, "SuperPoweredPocketWatch starting");

    while (true) {
        const std::int64_t uptime_s = esp_timer_get_time() / 1'000'000;
        const auto now = watch_core::time_of_day_from_seconds(uptime_s);
        const auto angles = watch_core::hand_angles(now);

        ESP_LOGI(kTag, "uptime clock %s:%02d  hands h=%.1f m=%.1f s=%.1f deg",
                 watch_core::format_time(now, true).c_str(), now.second,
                 angles.hour, angles.minute, angles.second);

        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
