#pragma once

// Microphone processing with Espressif's speech library (ESP-SR audio front
// end: echo cancellation, 2-mic separation, voice activity detection and the
// wake word "Hey Nova" via WakeNet10).
//
// Runs two tasks: "feed" reads the microphones and hands the audio to the
// front end; "detect" receives one processed 32 ms frame at a time and passes
// it to the listener. Audio never leaves the watch here.

#include <atomic>
#include <cstdint>
#include <span>

#include "audio.hpp"
#include "esp_afe_sr_iface.h"

// Receives every processed frame (called from the "detect" task, core 1).
class VoiceFrameListener {
public:
    virtual ~VoiceFrameListener() = default;
    // `audio`: cleaned-up mono voice, 16 kHz. `speech`: voice activity.
    // `wake_word`: "Hey Nova" was detected in this frame.
    virtual void on_voice_frame(std::uint32_t now_ms, std::span<const std::int16_t> audio, bool speech,
                                bool wake_word) = 0;
};

class WakeWord {
public:
    // Needs `audio` already started. Returns false if the model or the audio
    // front end could not be loaded.
    bool start(Audio& audio, VoiceFrameListener& listener);

    // Pocket mode: stop processing the microphones entirely.
    void set_enabled(bool enabled) { enabled_ = enabled; }

    // During a conversation: keep processing, but don't look for "Hey Nova".
    void set_wake_word_active(bool active) { wake_word_wanted_ = active; }

private:
    static void feed_task(void* self);
    static void detect_task(void* self);

    Audio* audio_ = nullptr;
    VoiceFrameListener* listener_ = nullptr;
    const esp_afe_sr_iface_t* afe_ = nullptr;
    esp_afe_sr_data_t* data_ = nullptr;
    std::atomic<bool> enabled_{true};
    std::atomic<bool> wake_word_wanted_{true};
};
