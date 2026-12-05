// SuperPoweredPocketWatch firmware entry point.
//
// Starts the display and shows the analog watch face. Until Wi-Fi time sync
// exists, the clock starts from the firmware's build time.

#include <sys/time.h>

#include <cstdint>
#include <cstdlib>
#include <ctime>

#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "watch_core/build_time.hpp"
#include "watch_face/watch_face.hpp"

extern "C" const char* firmware_build_date();
extern "C" const char* firmware_build_time();

namespace {

constexpr const char* kTag = "pocketwatch";

// Central European Time with daylight saving (POSIX TZ format).
constexpr const char* kTimeZone = "CET-1CEST,M3.5.0,M10.5.0/3";

// Anything earlier means the clock was never set since power-up.
constexpr std::time_t kClockValidAfter = 1735689600;  // 2025-01-01

constexpr std::uint32_t kFrameMs = 40;  // check 25x/s; hands tick 5x/s

watch_face::WatchFace* g_face = nullptr;

void set_clock_from_build_time() {
    const auto dt = watch_core::parse_build_timestamp(firmware_build_date(), firmware_build_time());
    if (!dt) {
        ESP_LOGW(kTag, "could not parse build time");
        return;
    }
    std::tm tm{};
    tm.tm_year = dt->year - 1900;
    tm.tm_mon = dt->month - 1;
    tm.tm_mday = dt->day;
    tm.tm_hour = dt->hour;
    tm.tm_min = dt->minute;
    tm.tm_sec = dt->second;
    tm.tm_isdst = -1;  // let the time zone rules decide
    const timeval tv{std::mktime(&tm), 0};
    settimeofday(&tv, nullptr);
    ESP_LOGI(kTag, "clock set from build time %s %s", firmware_build_date(), firmware_build_time());
}

watch_core::TimeOfDay now() {
    timeval tv{};
    gettimeofday(&tv, nullptr);
    std::tm local{};
    localtime_r(&tv.tv_sec, &local);
    return watch_core::TimeOfDay{local.tm_hour, local.tm_min, local.tm_sec, static_cast<int>(tv.tv_usec / 1000)};
}

// Runs inside the LVGL task, so no display lock is needed here.
void on_frame(lv_timer_t*) {
    g_face->show(now());
}

}  // namespace

// ESP-IDF calls app_main() after boot. extern "C" because the framework is C.
extern "C" void app_main(void) {
    ESP_LOGI(kTag, "SuperPoweredPocketWatch starting");

    setenv("TZ", kTimeZone, 1);
    tzset();
    if (std::time(nullptr) < kClockValidAfter) {
        set_clock_from_build_time();
    }

    lv_display_t* display = bsp_display_start();
    if (display == nullptr) {
        ESP_LOGE(kTag, "display start failed");
        return;
    }
    bsp_display_brightness_set(80);

    // UINT32_MAX becomes -1 inside the BSP = wait forever for the LVGL lock.
    bsp_display_lock(UINT32_MAX);
    static watch_face::WatchFace face(lv_screen_active());
    g_face = &face;
    face.show(now());
    lv_timer_create(on_frame, kFrameMs, nullptr);
    bsp_display_unlock();

    ESP_LOGI(kTag, "watch face running");
}
