#pragma once

// One conversation with Nova, from "Hey Nova" until 20 s of quiet.
//
// For now Nova is a parrot: she records what you say and plays it back
// (docs/ai-mode-plan.md). The flow and timing are the pure
// watch_core::Conversation; this class does the audio around it:
//   - records the utterance (with ~0.4 s of audio from just before speech
//     started, so the first syllable isn't lost)
//   - plays the chime on "Hey Nova" and the reply, from its own task
//   - keeps the most recent output samples for the oscilloscope
//
// Thread use: on_voice_frame() from the wake-word task, the rest from the
// LVGL task. Shared state is protected by a mutex.

#include <array>
#include <atomic>
#include <cstdint>
#include <span>

#include "audio.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "wake_word.hpp"
#include "watch_core/conversation.hpp"

class VoiceSession : public VoiceFrameListener {
public:
    static constexpr std::size_t kScopeSamples = 512;  // 32 ms shown on the oscilloscope

    bool start(Audio& audio, WakeWord& wake);

    void on_voice_frame(std::uint32_t now_ms, std::span<const std::int16_t> audio, bool speech,
                        bool wake_word) override;

    watch_core::AiState state() const;

    // Ends the conversation now (PWR press, pocket mode).
    void cancel();

    // Copies the samples most recently sent to the speaker.
    void recent_output(std::array<std::int16_t, kScopeSamples>& out) const;

private:
    enum Command : std::uint32_t { kNone = 0, kPlayChime = 1, kPlayReply = 2 };

    static void player_task(void* self);
    void play_reply();
    void play_and_show(std::span<const std::int16_t> samples);
    void finish_conversation();

    Audio* audio_ = nullptr;
    WakeWord* wake_ = nullptr;
    TaskHandle_t player_ = nullptr;
    mutable SemaphoreHandle_t mutex_ = nullptr;

    watch_core::Conversation conversation_;  // guarded by mutex_
    std::atomic<bool> abort_playback_{false};
    std::uint32_t ignore_speech_until_ = 0;  // the chime itself is not speech

    // Recording (PSRAM): pre-roll ring + utterance buffer.
    std::int16_t* preroll_ = nullptr;
    std::size_t preroll_pos_ = 0;
    std::size_t preroll_fill_ = 0;
    std::int16_t* utterance_ = nullptr;
    std::size_t utterance_len_ = 0;

    // Oscilloscope feed, guarded by mutex_.
    std::array<std::int16_t, kScopeSamples> scope_{};
};
