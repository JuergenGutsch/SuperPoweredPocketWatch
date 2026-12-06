#pragma once

// One conversation with Nova, from "Hey Nova" until 20 s of quiet.
//
// With a Deepgram key (main/ai_secrets.h) Nova is the real AI: the cleaned-up
// microphone audio streams to the Deepgram Voice Agent, which decides when you
// have finished, thinks (Claude Haiku) and answers with a German voice.
// Without a key she is a parrot: records what you say and plays it back.
//
// The flow and timing are the pure watch_core::Conversation; this class does
// the audio and network around it:
//   detect task (core 1)  on_voice_frame(): mic audio -> upload buffer (AI)
//                          or recording (parrot); local voice activity
//   "voice_up" task       upload buffer -> Deepgram, once connected
//   "voice_play" task     chime, connect/close, Nova's voice -> speaker and
//                          oscilloscope
//   WebSocket task        Deepgram events and audio (DeepgramAgent::Listener)
//   LVGL task             state(), recent_output(), cancel()
// Shared state is protected by a mutex or atomics.

#include <array>
#include <atomic>
#include <cstdint>
#include <span>

#include "audio.hpp"
#include "deepgram_agent.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "wake_word.hpp"
#include "watch_core/conversation.hpp"

class VoiceSession : public VoiceFrameListener, private DeepgramAgent::Listener {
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
    // Player task commands (bits, so several can be pending at once).
    static constexpr std::uint32_t kPlayChime = 1u << 0;
    static constexpr std::uint32_t kPlayReply = 1u << 1;  // parrot
    static constexpr std::uint32_t kRunAi = 1u << 2;

    // DeepgramAgent::Listener (WebSocket task)
    void on_agent_ready() override;
    void on_agent_message(const watch_core::deepgram::ServerMessage& msg) override;
    void on_agent_audio(std::span<const std::int16_t> samples) override;
    void on_agent_closed() override;

    static void player_task(void* self);
    static void uplink_task(void* self);
    void run_ai_conversation();
    void play_parrot_reply();
    void play_and_show(std::span<const std::int16_t> samples);
    void clear_scope();
    void finish_conversation();
    void drain_downlink();

    Audio* audio_ = nullptr;
    WakeWord* wake_ = nullptr;
    TaskHandle_t player_ = nullptr;
    mutable SemaphoreHandle_t mutex_ = nullptr;
    bool use_ai_ = false;  // Deepgram key present

    watch_core::Conversation conversation_;  // guarded by mutex_
    std::atomic<bool> abort_playback_{false};
    std::uint32_t ignore_speech_until_ = 0;  // the chime itself is not speech

    // AI mode
    DeepgramAgent agent_;
    StreamBufferHandle_t uplink_ = nullptr;    // mic -> Deepgram (written by detect task only)
    StreamBufferHandle_t downlink_ = nullptr;  // Deepgram -> speaker (written by WebSocket task only)
    std::atomic<bool> ai_active_{false};       // a conversation wants the connection
    std::atomic<std::uint32_t> server_alive_ms_{0};  // last Deepgram text/audio (WebSocket task writes)
    std::atomic<bool> agent_audio_done_{false};
    std::atomic<bool> barge_in_{false};
    std::atomic<bool> agent_closed_{false};
    std::atomic<std::uint32_t> turn_end_ms_{0};

    // Parrot mode (PSRAM): pre-roll ring + utterance buffer.
    std::int16_t* preroll_ = nullptr;
    std::size_t preroll_pos_ = 0;
    std::size_t preroll_fill_ = 0;
    std::int16_t* utterance_ = nullptr;
    std::size_t utterance_len_ = 0;

    // Oscilloscope feed, guarded by mutex_.
    std::array<std::int16_t, kScopeSamples> scope_{};
};
