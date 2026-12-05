#pragma once

// Listens for the wake word "Hey Nova" with Espressif's speech library
// (ESP-SR: audio front end with echo cancellation + WakeNet10).
//
// Runs two tasks: "feed" reads the microphones and hands the audio to the
// front end; "detect" waits for its results and calls `on_detected`.
// Audio never leaves the watch here.

#include <atomic>

#include "audio.hpp"
#include "esp_afe_sr_iface.h"

class WakeWord {
public:
    using Callback = void (*)();

    // Needs `audio` already started. Returns false if the model or the audio
    // front end could not be loaded.
    bool start(Audio& audio, Callback on_detected);

    // Pocket mode: stop listening (and stop using CPU for it) while disabled.
    void set_enabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }

private:
    static void feed_task(void* self);
    static void detect_task(void* self);

    Audio* audio_ = nullptr;
    Callback on_detected_ = nullptr;
    const esp_afe_sr_iface_t* afe_ = nullptr;
    esp_afe_sr_data_t* data_ = nullptr;
    std::atomic<bool> enabled_{true};
};
