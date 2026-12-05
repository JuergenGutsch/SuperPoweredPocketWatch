#include "voice_session.hpp"

#include <algorithm>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "watch_core/ai_visuals.hpp"
#include "watch_core/audio_dsp.hpp"
#include "wifi_link.hpp"

namespace {
constexpr const char* kTag = "voice";
constexpr std::size_t kPrerollSamples = Audio::kSampleRate * 4 / 10;   // 0.4 s
constexpr std::size_t kMaxUtterance = Audio::kSampleRate * 16;         // > max_utterance_ms
constexpr std::uint32_t kChimeDeafMs = 600;  // ignore "speech" while the chime plays
constexpr std::uint32_t kFakeThinkingMs = 900;  // parrot: show the thinking lamp briefly
constexpr std::size_t kPlayChunk = 256;  // 16 ms per write -> smooth oscilloscope
constexpr float kReplyPeak = 0.9f;      // play the recording back at 90 % of full scale
constexpr float kReplyMaxGain = 32.0f;  // speech from the AFE is quiet; 8x was not enough

std::uint32_t now_ms() {
    return static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
}

class Lock {
public:
    explicit Lock(SemaphoreHandle_t m) : m_(m) { xSemaphoreTake(m_, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(m_); }
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;

private:
    SemaphoreHandle_t m_;
};
}  // namespace

bool VoiceSession::start(Audio& audio, WakeWord& wake) {
    audio_ = &audio;
    wake_ = &wake;
    mutex_ = xSemaphoreCreateMutex();
    preroll_ = static_cast<std::int16_t*>(heap_caps_malloc(kPrerollSamples * 2, MALLOC_CAP_SPIRAM));
    utterance_ = static_cast<std::int16_t*>(heap_caps_malloc(kMaxUtterance * 2, MALLOC_CAP_SPIRAM));
    if (mutex_ == nullptr || preroll_ == nullptr || utterance_ == nullptr) {
        ESP_LOGE(kTag, "out of memory");
        return false;
    }
    // Core 0 next to the mic feed; priority between LVGL (6) and the feed (8)
    // so playback stays smooth while the face is drawn.
    return xTaskCreatePinnedToCore(player_task, "voice_play", 4096, this, 7, &player_, 0) == pdPASS;
}

watch_core::AiState VoiceSession::state() const {
    if (mutex_ == nullptr) {
        return watch_core::AiState::Off;  // not started yet (the UI runs before audio is up)
    }
    Lock lock(mutex_);
    return conversation_.state();
}

void VoiceSession::cancel() {
    if (mutex_ == nullptr) {
        return;
    }
    bool was_active = false;
    {
        Lock lock(mutex_);
        was_active = conversation_.state() != watch_core::AiState::Off;
        conversation_.cancel();
    }
    if (was_active) {
        abort_playback_ = true;
        finish_conversation();
        ESP_LOGI(kTag, "conversation cancelled");
    }
}

void VoiceSession::finish_conversation() {
    wake_->set_wake_word_active(true);
    wifi_link::release(watch_core::WifiClient::Assistant);  // radio off ~30 s later
}

void VoiceSession::recent_output(std::array<std::int16_t, kScopeSamples>& out) const {
    if (mutex_ == nullptr) {
        out.fill(0);
        return;
    }
    Lock lock(mutex_);
    out = scope_;
}

void VoiceSession::on_voice_frame(std::uint32_t now, std::span<const std::int16_t> audio, bool speech,
                                  bool wake_word) {
    // Keep the last 0.4 s, so a recording can start slightly before speech.
    for (const std::int16_t s : audio) {
        preroll_[preroll_pos_] = s;
        preroll_pos_ = (preroll_pos_ + 1) % kPrerollSamples;
        preroll_fill_ = std::min(preroll_fill_ + 1, kPrerollSamples);
    }

    watch_core::ConversationEvent event = watch_core::ConversationEvent::None;
    bool woke = false;
    bool recording = false;
    {
        Lock lock(mutex_);
        if (wake_word && conversation_.state() == watch_core::AiState::Off) {
            conversation_.wake(now);
            ignore_speech_until_ = now + kChimeDeafMs;
            woke = true;
        }
        const bool deaf = static_cast<std::int32_t>(now - ignore_speech_until_) < 0;
        event = conversation_.audio_frame(now, speech && !deaf);
        recording = conversation_.recording();
    }

    using watch_core::ConversationEvent;
    if (woke) {
        ESP_LOGI(kTag, "conversation started");
        wifi_link::request(watch_core::WifiClient::Assistant);  // connect while the user talks
        wake_->set_wake_word_active(false);
        abort_playback_ = false;
        xTaskNotify(player_, kPlayChime, eSetValueWithOverwrite);
    }
    switch (event) {
        case ConversationEvent::UtteranceStarted: {
            // Start with the pre-roll (oldest sample first). It already
            // contains this frame.
            utterance_len_ = 0;
            const std::size_t start = (preroll_pos_ + kPrerollSamples - preroll_fill_) % kPrerollSamples;
            for (std::size_t i = 0; i < preroll_fill_; ++i) {
                utterance_[utterance_len_++] = preroll_[(start + i) % kPrerollSamples];
            }
            ESP_LOGI(kTag, "you are speaking...");
            return;
        }
        case ConversationEvent::UtteranceFinished:
            ESP_LOGI(kTag, "utterance: %.1f s", static_cast<double>(utterance_len_) / Audio::kSampleRate);
            xTaskNotify(player_, kPlayReply, eSetValueWithOverwrite);
            return;
        case ConversationEvent::UtteranceDiscarded:
            ESP_LOGI(kTag, "too short, ignored");
            return;
        case ConversationEvent::ReplyTimedOut:
            ESP_LOGW(kTag, "no reply");
            return;
        case ConversationEvent::Ended:
            ESP_LOGI(kTag, "conversation ended (20 s quiet)");
            finish_conversation();
            return;
        case ConversationEvent::None:
            break;
    }
    if (recording) {
        const std::size_t n = std::min(audio.size(), kMaxUtterance - utterance_len_);
        std::memcpy(utterance_ + utterance_len_, audio.data(), n * sizeof(std::int16_t));
        utterance_len_ += n;
    }
}

void VoiceSession::play_and_show(std::span<const std::int16_t> samples) {
    while (!samples.empty() && !abort_playback_) {
        const auto n = std::min(samples.size(), kPlayChunk);
        const auto chunk = samples.first(n);
        audio_->play(chunk);
        {
            // Scroll the newest chunk into the oscilloscope window.
            Lock lock(mutex_);
            std::memmove(scope_.data(), scope_.data() + n, (kScopeSamples - n) * sizeof(std::int16_t));
            std::memcpy(scope_.data() + (kScopeSamples - n), chunk.data(), n * sizeof(std::int16_t));
        }
        samples = samples.subspan(n);
    }
    Lock lock(mutex_);
    scope_.fill(0);
}

void VoiceSession::play_reply() {
    vTaskDelay(pdMS_TO_TICKS(kFakeThinkingMs));  // a real AI would be thinking here
    {
        Lock lock(mutex_);
        if (conversation_.state() != watch_core::AiState::Thinking) {
            return;  // cancelled meanwhile
        }
        conversation_.reply_started(now_ms());
    }
    std::span<std::int16_t> reply(utterance_, utterance_len_);
    const float gain = watch_core::normalize_gain(reply, kReplyPeak, kReplyMaxGain);
    const auto level = watch_core::measure_level(reply);
    watch_core::apply_gain(reply, gain);
    ESP_LOGI(kTag, "Nova is talking (parrot): recorded peak %.1f dBFS, rms %.1f dBFS, gain x%.1f",
             static_cast<double>(level.peak_dbfs), static_cast<double>(level.rms_dbfs), static_cast<double>(gain));
    play_and_show(reply);
    Lock lock(mutex_);
    conversation_.reply_finished(now_ms());
}

void VoiceSession::player_task(void* arg) {
    auto* self = static_cast<VoiceSession*>(arg);
    static const auto chime = watch_core::make_chime(Audio::kSampleRate);
    for (;;) {
        std::uint32_t cmd = kNone;
        xTaskNotifyWait(0, UINT32_MAX, &cmd, portMAX_DELAY);
        if (cmd == kPlayChime) {
            self->audio_->play(chime);
        } else if (cmd == kPlayReply) {
            self->play_reply();
        }
    }
}
