// SuperPoweredPocketWatch firmware entry point.
//
// Boot: time zone -> clock (kept across resets by the ESP32's own RTC timer,
// otherwise build time) -> display + watch face -> background Wi-Fi time sync.
// The board has no battery-backed RTC chip, so after power loss the clock is
// only exact again after the first Wi-Fi sync.
//
// PWR button (GPIO3): short press toggles the screen, 4 s hold toggles pocket
// mode (screen off, touch, short presses and wake word ignored, clock keeps
// running). Touch or "Hey Nova" wakes the screen; it turns off after
// inactivity and is dimmer at night.

#include <sys/time.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#include "ai_smoke_test.hpp"
#include "audio.hpp"
#include "cpu_monitor.hpp"
#include "display.hpp"
#include "bsp/esp-bsp.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pmic_axp2101.hpp"
#include "time_sync.hpp"
#include "voice_session.hpp"
#include "wake_word.hpp"
#include "wifi_link.hpp"
#include "watch_core/audio_dsp.hpp"
#include "watch_core/build_time.hpp"
#include "watch_core/button_gesture.hpp"
#include "watch_core/screen_controller.hpp"
#include "watch_core/view_navigator.hpp"
#include "watch_face/ai_face.hpp"
#include "watch_face/status_face.hpp"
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

// ---- Voice: "Hey Nova" and AI mode (docs/ai-mode-plan.md) ----

Audio g_audio;
WakeWord g_wake;
VoiceSession g_voice;
lv_obj_t* g_clock_screen = nullptr;
watch_face::AiFace* g_ai_face = nullptr;
bool g_ai_shown = false;
std::uint32_t g_last_ai_ms = 0;  // last frame in which a conversation was active
constexpr std::uint32_t kScreenMoveMs = 450;

// ---- Status view: swipe the clock left to open it, right to go back ----

watch_core::ViewNavigator g_views;
watch_face::StatusFace* g_status_face = nullptr;
std::uint32_t g_status_read_ms = 0;
constexpr std::uint32_t kSwipeMoveMs = 300;
constexpr std::uint32_t kStatusRefreshMs = 1000;
// "Hey Nova" processing takes much of the CPU; it pauses while a view slides,
// otherwise the slide has only 2-4 frames.
constexpr std::uint32_t kListenPauseMs = 700;
std::uint32_t g_listen_again_ms = 0;

void refresh_status(std::uint32_t now_ms) {
    const auto power = g_pmic.read_power();
    g_status_face->show(power, watch_core::status_text(power, wifi_link::status()));
    g_status_read_ms = now_ms;
}

// Redrawing the layered clock takes ~200 ms, far too slow to slide. So during
// a swipe we slide a still picture of it (kept in PSRAM) and bring the live
// clock back when the slide has finished.
lv_obj_t* g_still_screen = nullptr;
lv_obj_t* g_still_image = nullptr;
lv_draw_buf_t* g_still_buffer = nullptr;

// Takes a fresh picture of the clock. False if there is no memory for it.
bool take_clock_still() {
    g_face->show(now());
    if (g_still_buffer == nullptr ||
        lv_snapshot_take_to_draw_buf(g_clock_screen, LV_COLOR_FORMAT_RGB565, g_still_buffer) != LV_RESULT_OK) {
        return false;
    }
    lv_image_set_src(g_still_image, g_still_buffer);  // same buffer, new picture
    lv_obj_invalidate(g_still_image);
    return true;
}

void create_clock_still() {
    g_still_screen = lv_obj_create(nullptr);
    lv_obj_set_scrollable(g_still_screen, false);
    g_still_image = lv_image_create(g_still_screen);
    g_still_buffer = lv_draw_buf_create(BSP_LCD_H_RES, BSP_LCD_V_RES, LV_COLOR_FORMAT_RGB565, 0);
    // No picture yet: drawing needs more stack than app_main has. It is taken at
    // the first swipe, on the LVGL task.
    // Slid back onto the picture: now switch to the live clock.
    lv_obj_add_event_cb(
        g_still_screen,
        [](lv_event_t*) {
            if (g_views.view() == watch_core::View::Clock && !g_ai_shown) {
                lv_screen_load(g_clock_screen);
            }
        },
        LV_EVENT_SCREEN_LOADED, nullptr);
}

// Called after g_views changed because of a swipe.
void show_swiped_view() {
    g_listen_again_ms = lv_tick_get() + kListenPauseMs;
    g_wake.set_enabled(false);  // resumed by on_frame
    const bool still = take_clock_still();
    if (g_views.view() == watch_core::View::Status) {
        wifi_link::request(watch_core::WifiClient::StatusView);  // connect while the view is open
        refresh_status(lv_tick_get());
        if (still) {
            lv_screen_load(g_still_screen);  // looks the same; the status page slides over it
        }
        lv_screen_load_anim(g_status_face->screen(), LV_SCREEN_LOAD_ANIM_OVER_LEFT, kSwipeMoveMs, 0, false);
    } else {
        wifi_link::release(watch_core::WifiClient::StatusView);
        lv_screen_load_anim(still ? g_still_screen : g_clock_screen, LV_SCREEN_LOAD_ANIM_OUT_RIGHT, kSwipeMoveMs, 0,
                            false);
    }
}

// Leaves the status view without a swipe (screen dark, or Nova takes over).
void close_status_view() {
    if (g_views.reset()) {
        wifi_link::release(watch_core::WifiClient::StatusView);
    }
}

// Swipes are measured from touch-down to lift. (LVGL's own gesture detection
// never fires here: the touch driver only reads on interrupts, and every read
// without movement resets LVGL's distance count.)
void on_touch(lv_event_t* e) {
    static lv_point_t start{};
    static bool allowed = false;
    lv_indev_t* touch = lv_indev_active();
    if (touch == nullptr) {
        return;
    }
    lv_point_t point{};
    lv_indev_get_point(touch, &point);
    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        start = point;
        allowed = g_display.on && !g_ai_shown;  // the touch that wakes the screen does not swipe
        return;
    }
    const int dx = point.x - start.x;
    const int dy = point.y - start.y;
    const auto swipe = watch_core::detect_swipe(dx, dy);
    if (swipe && g_views.swipe(*swipe, allowed && !g_ai_shown)) {
        show_swiped_view();
    }
}

// Switches between the clock and Nova's oscilloscope; drives the scope.
// Returns true while the AI screen is showing (the clock is then not drawn).
bool update_ai_screen(std::uint32_t now_ms, watch_core::AiState state) {
    const bool active = state != watch_core::AiState::Off;
    if (active && !g_ai_shown) {
        // The clock slides up and away, the oscilloscope comes in from below.
        lv_screen_load_anim(g_ai_face->screen(), LV_SCREEN_LOAD_ANIM_MOVE_TOP, kScreenMoveMs, 0, false);
        g_ai_shown = true;
        ESP_LOGI(kTag, "AI mode");
    } else if (!active && g_ai_shown) {
        lv_screen_load_anim(g_clock_screen, LV_SCREEN_LOAD_ANIM_MOVE_BOTTOM, kScreenMoveMs, 0, false);
        g_ai_shown = false;
        ESP_LOGI(kTag, "clock mode");
    }
    if (g_ai_shown) {
        static std::array<std::int16_t, VoiceSession::kScopeSamples> scope{};
        g_voice.recent_output(scope);
        g_ai_face->show(state, now_ms, scope);
        lv_display_trigger_activity(nullptr);  // keep the screen on while talking to Nova
    }
    return g_ai_shown;
}

// Runs inside the LVGL task, so no display lock is needed here.
void on_frame(lv_timer_t*) {
    const std::uint32_t now_ms = lv_tick_get();
    const auto t = now();

    auto gesture = poll_pwr(now_ms);
    if (gesture != watch_core::ButtonGesture::None) {
        ESP_LOGI(kTag, "PWR %s press", gesture == watch_core::ButtonGesture::LongPress ? "long" : "short");
    }
    const auto ai_state = g_voice.state();
    if (ai_state != watch_core::AiState::Off && gesture == watch_core::ButtonGesture::ShortPress) {
        g_voice.cancel();  // a short press ends the conversation and switches the screen off
    }
    const bool was_pocket = g_screen.pocket_mode();
    // A conversation keeps the screen on; it goes off 1 minute after the last
    // conversation activity or on a PWR press (ScreenController::note_conversation).
    if (ai_state != watch_core::AiState::Off) {
        g_last_ai_ms = now_ms;
        g_screen.note_conversation(now_ms);
    }
    const std::uint32_t inactive_ms = lv_display_get_inactive_time(nullptr);
    const std::uint32_t last_touch_ms = now_ms - inactive_ms;
    const auto wanted = g_screen.update(now_ms, last_touch_ms, t.hour, gesture);
    if (g_screen.pocket_mode() != was_pocket) {
        ESP_LOGI(kTag, "pocket mode %s", g_screen.pocket_mode() ? "ON" : "off");
        if (g_screen.pocket_mode()) {
            g_voice.cancel();
        }
    }
    g_wake.set_enabled(!g_screen.pocket_mode() && now_ms >= g_listen_again_ms);  // no listening in the pocket

    const auto screen_state = g_voice.state();
    if (screen_state != watch_core::AiState::Off) {
        close_status_view();  // after the conversation we return to the clock
    }
    const bool ai_screen = update_ai_screen(now_ms, screen_state);

    if (g_pending_brightness >= 0) {  // the fresh frame has been drawn by now
        display::set_brightness(g_pending_brightness);
        g_pending_brightness = -1;
    }
    if (wanted != g_display) {
        if (wanted.on && !g_display.on) {
            if (!ai_screen) {
                g_face->show(t);  // redraw first, light up on the next frame
            }
            g_pending_brightness = wanted.brightness_percent;
        } else {
            display::set_brightness(wanted.brightness_percent);
        }
        ESP_LOGI(kTag, "screen %s (%d%%) [lvgl inactive %lu ms, last conversation %lu ms ago]", wanted.on ? "on" : "off",
                 wanted.brightness_percent, static_cast<unsigned long>(inactive_ms),
                 static_cast<unsigned long>(g_last_ai_ms != 0 ? now_ms - g_last_ai_ms : 0));
        g_display = wanted;
        if (!wanted.on && g_views.view() == watch_core::View::Status) {
            close_status_view();  // a pocket watch wakes up showing the time
            lv_screen_load(g_clock_screen);
        }
    }
    if (g_display.on && !ai_screen) {
        if (g_views.view() == watch_core::View::Clock) {
            g_face->show(t);  // skip all drawing while dark or in AI mode
        } else if (now_ms - g_status_read_ms >= kStatusRefreshMs) {
            refresh_status(now_ms);
        }
    }
}

// Audio self-test (docs/ai-mode-plan.md, steps 1-2): plays the chime 4 times
// while logging the level of each input channel every 0.5 s for 24 s.
// Found: ch0 = speaker reference, ch1/ch3 = microphones, ch2 = unused.
// Set to true to re-check audio after hardware or driver changes (the wake
// word is not started then).
constexpr bool kRunAudioSelfTest = false;

// AI plan step 4, part 2: talk to Deepgram once after boot (temporary).
constexpr bool kRunAiSmokeTest = false;

// Performance debugging: log CPU use per task every 5 s.
constexpr bool kRunCpuMonitor = true;

void chime_task(void*) {
    const auto chime = watch_core::make_chime(Audio::kSampleRate, Audio::kChimeAmplitude);
    for (int i = 0; i < 4; ++i) {
        vTaskDelay(pdMS_TO_TICKS(700));
        g_audio.play(chime);
    }
    ESP_LOGI(kTag, "chimes done - now clap and talk");
    vTaskDelete(nullptr);
}

void audio_selftest_task(void*) {
    xTaskCreate(chime_task, "chime", 4096, nullptr, 5, nullptr);

    constexpr int kCh = Audio::kInputChannels;
    std::vector<std::int16_t> block(Audio::kSampleRate / 10 * kCh);  // 100 ms
    for (int half = 1; half <= 48; ++half) {                       // 24 s
        double loudest[kCh];
        std::fill(std::begin(loudest), std::end(loudest), -200.0);
        for (int i = 0; i < 5; ++i) {
            if (!g_audio.record(block)) {
                ESP_LOGW(kTag, "mic read failed");
                break;
            }
            for (int c = 0; c < kCh; ++c) {
                loudest[c] = std::max(loudest[c], watch_core::measure_channel_level(block, kCh, c).rms_dbfs);
            }
        }
        ESP_LOGI(kTag, "mic %4.1f s: ch0 %6.1f  ch1 %6.1f  ch2 %6.1f  ch3 %6.1f dBFS", half / 2.0, loudest[0],
                 loudest[1], loudest[2], loudest[3]);
    }
    vTaskDelete(nullptr);
}

void log_internal_ram(const char* when) {
    ESP_LOGI(kTag, "internal RAM %s: %u KB free, largest DMA block %u KB", when,
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) / 1024));
}

void start_voice() {
    log_internal_ram("before audio");
    if (!g_audio.begin()) {
        return;
    }
    log_internal_ram("after audio");
    if (kRunAudioSelfTest) {
        xTaskCreate(audio_selftest_task, "audio_test", 4096, nullptr, 4, nullptr);
    } else if (g_voice.start(g_audio, g_wake) && g_wake.start(g_audio, g_voice)) {  // session first: it receives frames
        ESP_LOGI(kTag, "listening for \"Hey Nova\"");
    }
    log_internal_ram("after wake word");
    if (kRunAiSmokeTest) {
        ai_smoke_test::start(g_audio);
    }
    if (kRunCpuMonitor) {
        cpu_monitor::start();
    }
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
        g_pmic.enable_battery_measurement();
        const auto power = g_pmic.read_power();
        ESP_LOGI(kTag, "power: USB %d, battery %d, charge state %d, %d %%, %d mV", power.usb, power.battery,
                 static_cast<int>(power.charge), power.percent, power.millivolts);
    }
    init_clock();
    init_pwr_button();

    lv_display_t* disp = display::start();
    if (disp == nullptr) {
        ESP_LOGE(kTag, "display start failed");
        return;
    }

    // UINT32_MAX becomes -1 inside the BSP = wait forever for the LVGL lock.
    bsp_display_lock(UINT32_MAX);
    g_clock_screen = lv_screen_active();
    static watch_face::WatchFace face(g_clock_screen);
    g_face = &face;
    static watch_face::AiFace ai_face;  // its own screen, shown in AI mode
    g_ai_face = &ai_face;
    static watch_face::StatusFace status_face;
    g_status_face = &status_face;
    for (lv_obj_t* screen : {g_clock_screen, status_face.screen()}) {
        lv_obj_add_event_cb(screen, on_touch, LV_EVENT_PRESSED, nullptr);
        lv_obj_add_event_cb(screen, on_touch, LV_EVENT_RELEASED, nullptr);
    }
    g_screen = watch_core::ScreenController({}, lv_tick_get());
    face.show(now());
    create_clock_still();
    lv_timer_create(on_frame, kFrameMs, nullptr);
    bsp_display_unlock();
    ESP_LOGI(kTag, "watch face running");

    wifi_link::start();  // radio stays off until someone requests it
    time_sync::start();
    start_voice();
}
