#pragma once

// Speaker (ES8311 + amplifier) and microphones (ES7210) on the shared I2S bus.
// Both directions share one clock, so they always run at the same sample
// rate: 16 kHz, 16-bit, mono (what the wake-word engine needs).

#include <cstdint>
#include <span>

#include "esp_codec_dev.h"

class Audio {
public:
    static constexpr int kSampleRate = 16000;

    // Sets up I2S and both codecs and opens them. Call once.
    bool begin();

    // Blocks until all samples have been handed to the speaker.
    bool play(std::span<const std::int16_t> samples);

    // Blocks until `samples` is filled from the microphone.
    bool record(std::span<std::int16_t> samples);

    void set_volume(int percent);  // speaker, 0..100

private:
    esp_codec_dev_handle_t speaker_ = nullptr;
    esp_codec_dev_handle_t mic_ = nullptr;
};
