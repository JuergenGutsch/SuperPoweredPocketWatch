#include "wake_word.hpp"

#include <span>

#include "esp_heap_caps.h"

#include "esp_afe_config.h"
#include "esp_afe_sr_models.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vad.h"
#include "esp_wn_iface.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "model_path.h"

namespace {
constexpr const char* kTag = "wake_word";

// Order of the 4 TDM channels from the ES7210, measured on the device:
// ch0 = speaker reference, ch1 = mic, ch2 = unused, ch3 = mic.
constexpr const char* kInputFormat = "RMNM";

// Split the work over both cores, as Espressif's examples do: feeding (incl.
// echo cancellation) on core 0, separation + wake word on core 1. All on one
// core starved it to 100 % [measured: idle task watchdog on CPU 1].
constexpr int kFeedCore = 0;
constexpr int kDetectCore = 1;

// Above the LVGL task (6): a late frame is invisible, missed audio is a missed
// "Hey Nova". At 5 the feed fell ~25 % behind while the face was drawn
// [measured: 199-238 instead of ~310 results per 10 s].
constexpr int kFeedPriority = 8;
constexpr int kDetectPriority = 7;
}  // namespace

bool WakeWord::start(Audio& audio, VoiceFrameListener& listener) {
    audio_ = &audio;
    listener_ = &listener;

    srmodel_list_t* models = esp_srmodel_init("model");
    if (models == nullptr || models->num == 0) {
        ESP_LOGE(kTag, "no speech models in the 'model' partition");
        return false;
    }
    for (int i = 0; i < models->num; ++i) {
        ESP_LOGI(kTag, "model: %s", models->model_name[i]);
    }

    afe_config_t* cfg = afe_config_init(kInputFormat, models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (cfg == nullptr) {
        ESP_LOGE(kTag, "AFE config failed");
        return false;
    }
    cfg->afe_perferred_core = kDetectCore;
    cfg->afe_perferred_priority = kDetectPriority;
    cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    afe_ = esp_afe_handle_from_config(cfg);
    data_ = afe_->create_from_config(cfg);
    ESP_LOGI(kTag, "wake word model: %s", cfg->wakenet_model_name ? cfg->wakenet_model_name : "(none)");
    afe_config_free(cfg);
    if (data_ == nullptr) {
        ESP_LOGE(kTag, "AFE create failed");
        return false;
    }
    afe_->print_pipeline(data_);

    xTaskCreatePinnedToCore(feed_task, "wake_feed", 4096, this, kFeedPriority, nullptr, kFeedCore);
    xTaskCreatePinnedToCore(detect_task, "wake_detect", 8192, this, kDetectPriority, nullptr, kDetectCore);
    return true;
}

void WakeWord::feed_task(void* arg) {
    auto* self = static_cast<WakeWord*>(arg);
    const int frames = self->afe_->get_feed_chunksize(self->data_);
    const int channels = self->afe_->get_feed_channel_num(self->data_);
    ESP_LOGI(kTag, "feeding %d frames x %d channels per chunk", frames, channels);
    // ~8 KB: keep it in PSRAM, internal RAM is scarce.
    const std::size_t count = static_cast<std::size_t>(frames * channels);
    auto* buf = static_cast<std::int16_t*>(heap_caps_malloc(count * sizeof(std::int16_t), MALLOC_CAP_SPIRAM));
    if (buf == nullptr) {
        ESP_LOGE(kTag, "out of memory");
        vTaskDelete(nullptr);
        return;
    }
    const std::span<std::int16_t> chunk(buf, count);
    bool was_enabled = true;
    for (;;) {
        // Always read, so the microphone buffer never overflows.
        if (!self->audio_->record(chunk)) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        const bool enabled = self->enabled_;
        if (enabled && !was_enabled) {
            self->afe_->reset_buffer(self->data_);  // forget audio from before
        }
        was_enabled = enabled;
        if (enabled) {
            self->afe_->feed(self->data_, chunk.data());
        }
    }
}

void WakeWord::detect_task(void* arg) {
    auto* self = static_cast<WakeWord*>(arg);
    int ok = 0;
    int failed = 0;
    bool wake_on = true;
    TickType_t last_report = xTaskGetTickCount();
    for (;;) {
        if (xTaskGetTickCount() - last_report >= pdMS_TO_TICKS(10000)) {
            // Health check: one result per 32 ms of audio = ~310 per 10 s. Fewer
            // means the engine falls behind and audio is lost.
            if (ok < 290) {
                ESP_LOGW(kTag, "falling behind: %d results in 10 s (expected ~310), %d empty fetches", ok, failed);
            }
            ok = failed = 0;
            last_report = xTaskGetTickCount();
        }
        afe_fetch_result_t* res = self->afe_->fetch(self->data_);
        if (res == nullptr || res->ret_value == ESP_FAIL) {
            ++failed;
            vTaskDelay(pdMS_TO_TICKS(10));  // nothing yet (or listening is off): don't spin
            continue;
        }
        ++ok;

        // Switch the wake word on/off here, in the task that uses the AFE.
        const bool want_wake = self->wake_word_wanted_;
        if (want_wake != wake_on) {
            if (want_wake) {
                self->afe_->enable_wakenet(self->data_);
            } else {
                self->afe_->disable_wakenet(self->data_);
            }
            wake_on = want_wake;
        }

        const bool wake = wake_on && res->wakeup_state == WAKENET_DETECTED;
        if (wake) {
            ESP_LOGI(kTag, "\"Hey Nova\" detected (volume %.1f dB)", res->data_volume);
        }
        const auto now_ms = static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
        const std::span<const std::int16_t> audio(res->data, static_cast<std::size_t>(res->data_size) / sizeof(std::int16_t));
        self->listener_->on_voice_frame(now_ms, audio, res->vad_state == VAD_SPEECH, wake);
    }
}
