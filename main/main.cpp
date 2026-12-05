// SuperPoweredPocketWatch firmware entry point.
//
// Boot: time zone -> clock (kept across resets by the ESP32's own RTC timer,
// otherwise build time) -> display + watch face -> background Wi-Fi time sync.
// The board has no battery-backed RTC chip, so after power loss the clock is
// only exact again after the first Wi-Fi sync.
//
// PWR button (GPIO3): short press toggles the screen, 4 s hold toggles pocket
// mode (screen off, touch and short presses ignored, clock keeps running).
// Touch wakes the screen; it turns off after inactivity and is dimmer at night.

#include <sys/time.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "audio.hpp"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pmic_axp2101.hpp"
#include "time_sync.hpp"
#include "watch_core/audio_dsp.hpp"
#include "watch_core/build_time.hpp"
#include "watch_core/button_gesture.hpp"
#include "watch_core/screen_controller.hpp"
#include "watch_face/watch_face.hpp"

extern "C" const char* firmware_build_date();
extern "C" const char* firmware_build_time();

namespace {

constexpr const char* kTag = "pocketwatch";

// Central European Time with daylight saving (POSIX TZ format).
constexpr const char* kTimeZone = "CET-1CEST,M3.5.0,M10.5.0/3";

// Anything earlier means the clock was never set since power-up.
constexpr std::time_t kClockValidAfter = 1735689600;  // 2025-01-01

constexpr std::uint32_t kFrameMs = 40;  // 25x/s; hands tick 5x/s

// PWR key: AXP2101 PWRON, mirrored to GPIO3 through a transistor with an
// external pull-up. Per schematic the pin reads HIGH while pressed.
constexpr gpio_num_t kPwrButton = GPIO_NUM_3;
constexpr int kPwrPressedLevel = 1;

// Hardware power-off when PWR is held this long (emergency escape if the
// firmware hangs). Must be longer than the 4 s pocket-mode hold.
constexpr int kHardPowerOffHoldSeconds = 10;

Axp2101 g_pmic;
watch_face::WatchFace* g_face = nullptr;
watch_core::ScreenController g_screen;
watch_core::ButtonGestureDetector g_pwr;
bool g_pwr_armed = false;                      // ignore PWR until released once after boot
bool g_pwr_down = false;
watch_core::DisplayState g_display{true, -1};  // -1 forces the first update
int g_pending_brightness = -1;                 // applied one frame after a redraw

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

void init_pwr_button() {
    gpio_config_t cfg{};
    cfg.pin_bit_mask = 1ULL << kPwrButton;
    cfg.mode = GPIO_MODE_INPUT;  // external pull-up + transistor drive it; no internal pulls
    gpio_config(&cfg);
    ESP_LOGI(kTag, "PWR button level at boot: %d", gpio_get_level(kPwrButton));
}

// Reads GPIO3 and turns its edges into short/long presses.
watch_core::ButtonGesture poll_pwr(std::uint32_t now_ms) {
    const bool down = gpio_get_level(kPwrButton) == kPwrPressedLevel;
    if (!g_pwr_armed) {
        // Someone may still be holding PWR from powering the board on.
        g_pwr_armed = !down;
        return watch_core::ButtonGesture::None;
    }
    watch_core::ButtonGesture g;
    if (down && !g_pwr_down) {
        g = g_pwr.pressed(now_ms);
    } else if (!down && g_pwr_down) {
        g = g_pwr.released(now_ms);
    } else {
        g = g_pwr.tick(now_ms);
    }
    g_pwr_down = down;
    return g;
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
    const std::uint32_t now_ms = lv_tick_get();
    const auto t = now();

    const auto gesture = poll_pwr(now_ms);
    if (gesture != watch_core::ButtonGesture::None) {
        ESP_LOGI(kTag, "PWR %s press", gesture == watch_core::ButtonGesture::LongPress ? "long" : "short");
    }
    const bool was_pocket = g_screen.pocket_mode();
    const std::uint32_t last_touch_ms = now_ms - lv_display_get_inactive_time(nullptr);
    const auto wanted = g_screen.update(now_ms, last_touch_ms, t.hour, gesture);
    if (g_screen.pocket_mode() != was_pocket) {
        ESP_LOGI(kTag, "pocket mode %s", g_screen.pocket_mode() ? "ON" : "off");
    }

    if (g_pending_brightness >= 0) {  // the fresh frame has been drawn by now
        bsp_display_brightness_set(g_pending_brightness);
        g_pending_brightness = -1;
    }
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

// Step 1 of docs/ai-mode-plan.md: prove speaker and microphones work.
// Plays the chime, then logs the microphone level once per second for 20 s.
// Passed on 2026-12-05; set to true to re-check audio after hardware changes.
constexpr bool kRunAudioSelfTest = false;

void audio_selftest_task(void*) {
    static Audio audio;
    if (audio.begin()) {
        const auto chime = watch_core::make_chime(Audio::kSampleRate);
        audio.play(chime);
        ESP_LOGI(kTag, "chime played");

        std::vector<std::int16_t> block(Audio::kSampleRate / 10);  // 100 ms
        for (int second = 1; second <= 20; ++second) {
            double loudest_rms = -200.0;
            double peak = -200.0;
            for (int i = 0; i < 10; ++i) {
                if (!audio.record(block)) {
                    ESP_LOGW(kTag, "mic read failed");
                    break;
                }
                const auto lvl = watch_core::measure_level(block);
                loudest_rms = std::max(loudest_rms, lvl.rms_dbfs);
                peak = std::max(peak, lvl.peak_dbfs);
            }
            ESP_LOGI(kTag, "mic %2d s: loudest 100 ms %6.1f dBFS, peak %6.1f dBFS", second, loudest_rms, peak);
        }
    }
    vTaskDelete(nullptr);
}

}  // namespace

// ESP-IDF calls app_main() after boot. extern "C" because the framework is C.
extern "C" void app_main(void) {
    ESP_LOGI(kTag, "SuperPoweredPocketWatch starting");

    setenv("TZ", kTimeZone, 1);
    tzset();

    i2c_master_bus_handle_t bus = bsp_i2c_get_handle();
    scan_i2c(bus);
    if (g_pmic.begin(bus)) {
        g_pmic.log_status();
        g_pmic.set_hard_power_off_hold(kHardPowerOffHoldSeconds);
    }
    init_clock();
    init_pwr_button();

    lv_display_t* display = bsp_display_start();
    if (display == nullptr) {
        ESP_LOGE(kTag, "display start failed");
        return;
    }

    // UINT32_MAX becomes -1 inside the BSP = wait forever for the LVGL lock.
    bsp_display_lock(UINT32_MAX);
    static watch_face::WatchFace face(lv_screen_active());
    g_face = &face;
    g_screen = watch_core::ScreenController({}, lv_tick_get());
    face.show(now());
    lv_timer_create(on_frame, kFrameMs, nullptr);
    bsp_display_unlock();
    ESP_LOGI(kTag, "watch face running");

    time_sync::start();
    if (kRunAudioSelfTest) {
        xTaskCreate(audio_selftest_task, "audio_test", 4096, nullptr, 4, nullptr);
    }
}
