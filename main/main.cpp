// SuperPoweredPocketWatch firmware entry point.
//
// Boot: time zone -> clock (kept across resets by the ESP32's own RTC timer,
// otherwise build time) -> display + watch face -> background Wi-Fi time sync.
// The board has no battery-backed RTC chip, so after power loss the clock is
// only exact again after the first Wi-Fi sync.
// The screen turns off after inactivity and wakes on touch or the BOOT
// button; it is dimmer at night.

#include <sys/time.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "time_sync.hpp"
#include "watch_core/build_time.hpp"
#include "watch_core/display_policy.hpp"
#include "watch_face/watch_face.hpp"

extern "C" const char* firmware_build_date();
extern "C" const char* firmware_build_time();

namespace {

constexpr const char* kTag = "pocketwatch";

// Central European Time with daylight saving (POSIX TZ format).
constexpr const char* kTimeZone = "CET-1CEST,M3.5.0,M10.5.0/3";

// Anything earlier means the clock was never set since power-up.
constexpr std::time_t kClockValidAfter = 1735689600;  // 2025-01-01

constexpr std::uint32_t kFrameMs = 40;              // 25x/s; hands tick 5x/s
constexpr gpio_num_t kBootButton = GPIO_NUM_0;      // active low

watch_face::WatchFace* g_face = nullptr;
const watch_core::DisplayPolicy g_policy{};
watch_core::DisplayState g_display{true, -1};       // -1 forces the first update
int g_pending_brightness = -1;                      // applied one frame after a redraw

void set_clock(std::time_t unix_seconds, const char* source) {
    const timeval tv{unix_seconds, 0};
    settimeofday(&tv, nullptr);
    ESP_LOGI(kTag, "clock set from %s", source);
}

void init_clock() {
    if (std::time(nullptr) >= kClockValidAfter) {
        ESP_LOGI(kTag, "clock kept across reset");
        return;
    }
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
    tm.tm_isdst = -1;  // build time is local time; let the TZ rules decide
    set_clock(std::mktime(&tm), "build time");
}

// Logs every device that answers on the shared I2C bus (hardware discovery).
void scan_i2c(i2c_master_bus_handle_t bus) {
    char found[128] = {};
    int len = 0;
    for (std::uint16_t addr = 0x08; addr < 0x78; ++addr) {
        if (i2c_master_probe(bus, addr, 20) == ESP_OK && len < static_cast<int>(sizeof(found)) - 6) {
            len += std::snprintf(found + len, sizeof(found) - len, " 0x%02X", addr);
        }
    }
    ESP_LOGI(kTag, "I2C devices:%s", len ? found : " none");
}

void init_boot_button() {
    gpio_config_t cfg{};
    cfg.pin_bit_mask = 1ULL << kBootButton;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&cfg);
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
    if (gpio_get_level(kBootButton) == 0) {
        lv_display_trigger_activity(nullptr);  // touches do this automatically
    }
    const auto t = now();

    if (g_pending_brightness >= 0) {  // the fresh frame has been drawn by now
        bsp_display_brightness_set(g_pending_brightness);
        g_pending_brightness = -1;
    }

    const auto wanted = g_policy.evaluate(lv_display_get_inactive_time(nullptr), t.hour);
    if (wanted != g_display) {
        if (wanted.on && !g_display.on) {
            g_face->show(t);  // redraw first, light up on the next frame
            g_pending_brightness = wanted.brightness_percent;
        } else {
            bsp_display_brightness_set(wanted.brightness_percent);
        }
        ESP_LOGI(kTag, "screen %s (%d%%)", wanted.on ? "on" : "off", wanted.brightness_percent);
        g_display = wanted;
    }
    if (g_display.on) {
        g_face->show(t);  // skip all drawing while dark
    }
}

}  // namespace

// ESP-IDF calls app_main() after boot. extern "C" because the framework is C.
extern "C" void app_main(void) {
    ESP_LOGI(kTag, "SuperPoweredPocketWatch starting");

    setenv("TZ", kTimeZone, 1);
    tzset();

    scan_i2c(bsp_i2c_get_handle());
    init_clock();
    init_boot_button();

    lv_display_t* display = bsp_display_start();
    if (display == nullptr) {
        ESP_LOGE(kTag, "display start failed");
        return;
    }

    // UINT32_MAX becomes -1 inside the BSP = wait forever for the LVGL lock.
    bsp_display_lock(UINT32_MAX);
    static watch_face::WatchFace face(lv_screen_active());
    g_face = &face;
    face.show(now());
    lv_timer_create(on_frame, kFrameMs, nullptr);
    bsp_display_unlock();
    ESP_LOGI(kTag, "watch face running");

    time_sync::start();
}
