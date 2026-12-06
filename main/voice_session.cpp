#include "voice_session.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "nova_persona.hpp"
#include "watch_core/ai_visuals.hpp"
#include "watch_core/audio_dsp.hpp"
#include "wifi_link.hpp"

namespace {
constexpr const char* kTag = "voice";
constexpr std::uint32_t kChimeDeafMs = 600;  // ignore "speech" while the chime plays
constexpr std::size_t kPlayChunk = 256;      // 16 ms per write -> smooth oscilloscope

// Parrot mode
constexpr std::size_t kPrerollSamples = Audio::kSampleRate * 4 / 10;   // 0.4 s
constexpr std::size_t kMaxUtterance = Audio::kSampleRate * 16;         // > max_utterance_ms
constexpr std::uint32_t kFakeThinkingMs = 900;  // show the thinking lamp briefly
constexpr float kReplyPeak = 0.9f;              // play the recording back at 90 % of full scale
constexpr float kReplyMaxGain = 32.0f;          // speech from the AFE is quiet; 8x was not enough

// AI mode
constexpr std::size_t kUplinkBytes = Audio::kSampleRate * 2 * 10;    // 10 s backlog while connecting
constexpr std::size_t kDownlinkBytes = Audio::kSampleRate * 2 * 60;  // 60 s of Nova's voice
constexpr std::size_t kUplinkChunkBytes = 4096;                       // 128 ms per WebSocket message
// The AFE output is quiet (speech ~ -50 dBFS rms, peaks -20..-45 dBFS), too
// quiet for Deepgram to hear reliably. x8 = +18 dB; loud peaks clip slightly.
constexpr float kUplinkGain = 8.0f;
constexpr TickType_t kConnectTimeout = pdMS_TO_TICKS(12000);
constexpr std::uint32_t kReplyStallMs = 3000;  // talking, buffer empty, no "done": assume done
constexpr std::size_t kPrebufferBytes = Audio::kSampleRate * 2 * 3 / 10;  // 0.3 s before speaking starts
constexpr std::uint32_t kPrebufferMaxMs = 600;   // ...but never wait longer than this
constexpr std::uint32_t kRebufferAfterMs = 40;   // empty this long mid-answer -> pause and refill
constexpr std::uint32_t kGapLogMs = 50;          // log gaps in the voice longer than this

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

StreamBufferHandle_t make_psram_stream(std::size_t bytes) {
    auto* storage = static_cast<std::uint8_t*>(heap_caps_malloc(bytes + 1, MALLOC_CAP_SPIRAM));
    auto* control =
        static_cast<StaticStreamBuffer_t*>(heap_caps_malloc(sizeof(StaticStreamBuffer_t), MALLOC_CAP_SPIRAM));
    if (storage == nullptr || control == nullptr) {
        return nullptr;
    }
    return xStreamBufferCreateStatic(bytes, 2, storage, control);
}
}  // namespace

bool VoiceSession::start(Audio& audio, WakeWord& wake) {
    audio_ = &audio;
    wake_ = &wake;
    use_ai_ = DeepgramAgent::configured();

    watch_core::ConversationTiming timing;
    timing.local_turn_detection = !use_ai_;
    conversation_ = watch_core::Conversation(timing);

    preroll_ = static_cast<std::int16_t*>(heap_caps_malloc(kPrerollSamples * 2, MALLOC_CAP_SPIRAM));
    utterance_ = static_cast<std::int16_t*>(heap_caps_malloc(kMaxUtterance * 2, MALLOC_CAP_SPIRAM));
    if (use_ai_) {
        uplink_ = make_psram_stream(kUplinkBytes);
        downlink_ = make_psram_stream(kDownlinkBytes);
    }
    SemaphoreHandle_t mutex = xSemaphoreCreateMutex();
    if (mutex == nullptr || preroll_ == nullptr || utterance_ == nullptr ||
        (use_ai_ && (uplink_ == nullptr || downlink_ == nullptr))) {
        ESP_LOGE(kTag, "out of memory");
        return false;
    }
    mutex_ = mutex;
    // Core 0 next to the mic feed; priority between LVGL (6) and the feed (8)
    // so playback stays smooth while the screen is drawn.
    if (xTaskCreatePinnedToCore(player_task, "voice_play", 6144, this, 7, &player_, 0) != pdPASS) {
        return false;
    }
    if (use_ai_ && xTaskCreatePinnedToCore(uplink_task, "voice_up", 4096, this, 5, nullptr, 1) != pdPASS) {
        return false;
    }
    ESP_LOGI(kTag, "Nova is %s", use_ai_ ? "the Deepgram AI" : "a parrot (no main/ai_secrets.h)");
    return true;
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
    ai_active_ = false;  // the player task closes the connection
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

// ---- microphone side (detect task) ----

void VoiceSession::on_voice_frame(std::uint32_t now, std::span<const std::int16_t> audio, bool speech,
                                  bool wake_word) {
    if (player_ == nullptr) {
        return;  // not started yet
    }
    if (!use_ai_) {
        // Keep the last 0.4 s, so a recording can start slightly before speech.
        for (const std::int16_t s : audio) {
            preroll_[preroll_pos_] = s;
            preroll_pos_ = (preroll_pos_ + 1) % kPrerollSamples;
            preroll_fill_ = std::min(preroll_fill_ + 1, kPrerollSamples);
        }
    }

    watch_core::ConversationEvent event = watch_core::ConversationEvent::None;
    bool woke = false;
    bool recording = false;
    {
        Lock lock(mutex_);
        if (wake_word && conversation_.state() == watch_core::AiState::Off) {
            conversation_.wake(now);
            server_alive_ms_ = 0;
            ignore_speech_until_ = now + kChimeDeafMs;
            woke = true;
        }
        const bool deaf = static_cast<std::int32_t>(now - ignore_speech_until_) < 0;
        if (use_ai_ && ai_active_ && xStreamBufferBytesAvailable(uplink_) >= 2048) {
            conversation_.keep_alive(now);  // Deepgram has not heard everything yet
        }
        if (use_ai_ && ai_active_ && server_alive_ms_ != 0) {
            conversation_.keep_alive(server_alive_ms_);
        }
        event = conversation_.audio_frame(now, speech && !deaf);
        recording = conversation_.recording();
    }

    using watch_core::ConversationEvent;
    if (woke) {
        ESP_LOGI(kTag, "conversation started");
        wake_->set_wake_word_active(false);
        wifi_link::request(watch_core::WifiClient::Assistant);  // connect while the user talks
        abort_playback_ = false;
        if (use_ai_) {
            ai_active_ = true;  // from now on, mic audio goes to the upload buffer
            xTaskNotify(player_, kPlayChime | kRunAi, eSetBits);
        } else {
            xTaskNotify(player_, kPlayChime, eSetBits);
        }
    }

    if (use_ai_ && ai_active_) {
        // Dropped if the buffer is full (connection very slow).
        xStreamBufferSend(uplink_, audio.data(), audio.size_bytes(), 0);
    }

    switch (event) {
        case ConversationEvent::UtteranceStarted: {
            // Parrot: start with the pre-roll (oldest sample first). It
            // already contains this frame.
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
            xTaskNotify(player_, kPlayReply, eSetBits);
            return;
        case ConversationEvent::UtteranceDiscarded:
            ESP_LOGI(kTag, "too short, ignored");
            return;
        case ConversationEvent::ReplyTimedOut:
            ESP_LOGW(kTag, "no reply");
            return;
        case ConversationEvent::Ended:
            ESP_LOGI(kTag, "conversation ended (quiet or time limit)");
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

// Sends the upload buffer once the connection is ready; until then the
// audio waits there (that's the user's first words after "Hey Nova").
void VoiceSession::uplink_task(void* arg) {
    auto* self = static_cast<VoiceSession*>(arg);
    static std::int16_t chunk[kUplinkChunkBytes / 2];
    std::size_t sent_bytes = 0;
    int failed = 0;
    int sends = 0;
    std::uint32_t send_ms_total = 0;
    std::uint32_t send_ms_max = 0;
    double peak_dbfs = -120.0;
    std::uint32_t last_report = now_ms();
    for (;;) {
        if (self->ai_active_ && !self->agent_.ready()) {
            vTaskDelay(pdMS_TO_TICKS(20));  // connecting: keep the backlog
            continue;
        }
        const std::size_t n = xStreamBufferReceive(self->uplink_, chunk, sizeof(chunk), pdMS_TO_TICKS(100));
        if (n > 0 && self->ai_active_ && self->agent_.ready()) {
            const std::span<std::int16_t> samples(chunk, n / 2);
            watch_core::apply_gain(samples, kUplinkGain);  // the AFE output is very quiet
            peak_dbfs = std::max(peak_dbfs, static_cast<double>(watch_core::measure_level(samples).peak_dbfs));
            const std::uint32_t t_send = now_ms();
            if (self->agent_.send_audio(samples)) {
                sent_bytes += n;
            } else {
                ++failed;
            }
            const std::uint32_t took = now_ms() - t_send;
            if (took > 300) {
                wifi_ap_record_t ap{};
                const int rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
                ESP_LOGW(kTag, "slow upload: send took %lu ms (Wi-Fi signal %d dBm, internal RAM free %u KB)",
                         static_cast<unsigned long>(took), rssi,
                         static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
            }
            ++sends;
            send_ms_total += took;
            send_ms_max = std::max(send_ms_max, took);
        }
        // otherwise: no conversation -> discard

        const std::uint32_t now = now_ms();
        if (now - last_report >= 10000) {
            if (sent_bytes > 0 || failed > 0) {
                ESP_LOGI(kTag, "mic upload: %.1f s of audio in 10 s (%d sends, avg %lu ms, max %lu ms), %d failed, peak %.1f dBFS, backlog %u bytes",
                         static_cast<double>(sent_bytes) / (Audio::kSampleRate * 2), sends,
                         static_cast<unsigned long>(sends > 0 ? send_ms_total / sends : 0),
                         static_cast<unsigned long>(send_ms_max), failed,
                         peak_dbfs,
                         static_cast<unsigned>(xStreamBufferBytesAvailable(self->uplink_)));
            }
            sent_bytes = 0;
            failed = 0;
            sends = 0;
            send_ms_total = 0;
            send_ms_max = 0;
            peak_dbfs = -120.0;
            last_report = now;
        }
    }
}

// ---- Deepgram events (WebSocket task) ----

void VoiceSession::on_agent_ready() {}

void VoiceSession::on_agent_message(const watch_core::deepgram::ServerMessage& m) {
    using watch_core::deepgram::MessageType;
    if (m.type != MessageType::Other || m.type_name != "LatencyReport") {
        server_alive_ms_ = now_ms();  // Deepgram is answering (applied under the lock in on_voice_frame)
    }
    switch (m.type) {
        case MessageType::ConversationText:
            if (m.role == "user") {
                ESP_LOGI(kTag, "you: %s", m.content.c_str());
                Lock lock(mutex_);
                conversation_.user_turn_finished(now_ms());
                turn_end_ms_ = now_ms();
            } else {
                ESP_LOGI(kTag, "Nova: %s", m.content.c_str());
            }
            break;
        case MessageType::UserStartedSpeaking: {
            ESP_LOGI(kTag, "event UserStartedSpeaking");
            Lock lock(mutex_);
            if (conversation_.state() == watch_core::AiState::Talking) {
                ESP_LOGI(kTag, "interrupted by you");
                conversation_.barge_in(now_ms());
                barge_in_ = true;
            }
            break;
        }
        case MessageType::AgentAudioDone:
            ESP_LOGI(kTag, "event AgentAudioDone");
            agent_audio_done_ = true;
            break;
        default:
            ESP_LOGI(kTag, "event %s", m.type_name.c_str());  // debugging: see what Deepgram reports
            break;
    }
}

void VoiceSession::on_agent_audio(std::span<const std::int16_t> samples) {
    server_alive_ms_ = now_ms();
    if (barge_in_) {
        return;  // the interrupted answer's tail: drop it
    }
    xStreamBufferSend(downlink_, samples.data(), samples.size_bytes(), pdMS_TO_TICKS(50));
}

void VoiceSession::on_agent_closed() {
    agent_closed_ = true;
}

// ---- speaker side (player task) ----

void VoiceSession::clear_scope() {
    Lock lock(mutex_);
    scope_.fill(0);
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
}

void VoiceSession::drain_downlink() {
    static std::uint8_t junk[512];
    while (xStreamBufferReceive(downlink_, junk, sizeof(junk), 0) > 0) {
    }
}

void VoiceSession::run_ai_conversation() {
    const std::uint32_t t0 = now_ms();
    agent_audio_done_ = false;
    barge_in_ = false;
    agent_closed_ = false;
    turn_end_ms_ = 0;
    drain_downlink();

    bool ok = wifi_link::wait_connected(kConnectTimeout) && ai_active_ &&
              agent_.connect(nova_agent_config(), *this);
    while (ok && !agent_.ready() && !agent_closed_ && ai_active_ &&
           now_ms() - t0 < 2 * pdTICKS_TO_MS(kConnectTimeout)) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    ok = ok && agent_.ready();
    if (!ok) {
        if (ai_active_) {
            ESP_LOGE(kTag, "could not reach Nova (Wi-Fi or Deepgram)");
            std::vector<std::int16_t> tone;  // falling two-note "sorry"
            watch_core::append_tone(tone, Audio::kSampleRate, 523.3, 150, Audio::kChimeAmplitude);
            watch_core::append_tone(tone, Audio::kSampleRate, 392.0, 250, Audio::kChimeAmplitude);
            audio_->play(tone);
            cancel();
        }
        agent_.close();
        return;
    }
    ESP_LOGI(kTag, "Nova connected after %lu ms", static_cast<unsigned long>(now_ms() - t0));

    static std::int16_t chunk[kPlayChunk];
    std::uint32_t last_audio = now_ms();
    // Jitter buffer: start speaking only when a little voice is buffered, so
    // network hiccups don't cut the sound into pieces. If the buffer runs dry
    // mid-answer, pause and refill instead of stuttering.
    bool playing = false;
    std::uint32_t buffering_since = 0;
    int underruns = 0;
    std::uint32_t longest_gap = 0;
    while (ai_active_ && !agent_closed_) {
        if (barge_in_) {
            drain_downlink();
            clear_scope();
            agent_audio_done_ = false;
            barge_in_ = false;
            playing = false;
            buffering_since = 0;
        }
        if (!playing) {
            const std::size_t avail = xStreamBufferBytesAvailable(downlink_);
            const std::uint32_t t = now_ms();
            if (avail > 0 && buffering_since == 0) {
                buffering_since = t;
            }
            if (avail >= kPrebufferBytes || (avail > 0 && (agent_audio_done_ || t - buffering_since >= kPrebufferMaxMs))) {
                playing = true;
                if (underruns > 0 || longest_gap > 0) {
                    ESP_LOGI(kTag, "playback (re)starts with %u ms buffered", static_cast<unsigned>(avail / 32));
                }
            } else {
                // Not playing yet: still check whether an answer just ended.
                // (The lock must be released before sleeping, or this task would hold it
                // nearly all the time and starve the UI and the audio loop.)
                {
                    Lock lock(mutex_);
                    if (avail == 0 && conversation_.state() == watch_core::AiState::Talking &&
                        (agent_audio_done_ || t - last_audio >= kReplyStallMs)) {
                        conversation_.reply_finished(t);
                        agent_audio_done_ = false;
                        scope_.fill(0);
                    }
                }
                vTaskDelay(pdMS_TO_TICKS(10));
                continue;
            }
        }
        const std::size_t got = xStreamBufferReceive(downlink_, chunk, sizeof(chunk), pdMS_TO_TICKS(30));
        const std::uint32_t now = now_ms();
        if (got > 0) {
            const std::uint32_t gap = now - last_audio;
            if (gap > kGapLogMs && state() == watch_core::AiState::Talking) {
                ++underruns;
                longest_gap = std::max(longest_gap, gap);
                ESP_LOGW(kTag, "voice gap: %lu ms without data", static_cast<unsigned long>(gap));
            }
            bool first = false;
            {
                Lock lock(mutex_);
                if (conversation_.state() != watch_core::AiState::Talking) {
                    conversation_.reply_started(now);
                    first = conversation_.state() == watch_core::AiState::Talking;
                }
            }
            if (first && turn_end_ms_ != 0) {
                ESP_LOGI(kTag, "Nova answers after %lu ms", static_cast<unsigned long>(now - turn_end_ms_));
                turn_end_ms_ = 0;
            }
            play_and_show({chunk, got / 2});
            last_audio = now_ms();
            continue;
        }
        // Buffer empty: is the answer over?
        Lock lock(mutex_);
        if (conversation_.state() == watch_core::AiState::Talking &&
            (agent_audio_done_ || now - last_audio >= kReplyStallMs)) {
            conversation_.reply_finished(now);
            agent_audio_done_ = false;
            scope_.fill(0);
            playing = false;
            buffering_since = 0;
        } else if (conversation_.state() == watch_core::AiState::Talking && now - last_audio >= kRebufferAfterMs) {
            playing = false;  // ran dry mid-answer: refill before going on
            buffering_since = 0;
        }
    }

    if (agent_closed_ && ai_active_) {
        ESP_LOGW(kTag, "Deepgram closed the connection");
        cancel();
    }
    agent_.close();
    drain_downlink();
    clear_scope();
    ESP_LOGI(kTag, "voice gaps this conversation: %d (longest %lu ms)", underruns, static_cast<unsigned long>(longest_gap));
    ESP_LOGI(kTag, "Nova disconnected after %.1f s (billed time)", static_cast<double>(now_ms() - t0) / 1000.0);
}

void VoiceSession::play_parrot_reply() {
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
    clear_scope();
    Lock lock(mutex_);
    conversation_.reply_finished(now_ms());
}

void VoiceSession::player_task(void* arg) {
    auto* self = static_cast<VoiceSession*>(arg);
    static const auto chime = watch_core::make_chime(Audio::kSampleRate, Audio::kChimeAmplitude);
    for (;;) {
        std::uint32_t cmd = 0;
        xTaskNotifyWait(0, UINT32_MAX, &cmd, portMAX_DELAY);
        if ((cmd & kPlayChime) != 0) {
            self->audio_->play(chime);
        }
        if ((cmd & kRunAi) != 0) {
            self->run_ai_conversation();  // returns when the conversation is over
        }
        if ((cmd & kPlayReply) != 0) {
            self->play_parrot_reply();
        }
    }
}
