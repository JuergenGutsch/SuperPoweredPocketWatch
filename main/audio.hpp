#pragma once

// Speaker (ES8311 + amplifier) and microphones (ES7210) on one shared I2S bus.
//
// Both directions share one clock: 16 kHz, stereo frames of two 32-bit slots.
// - Speaker: our 16-bit mono samples go into the upper half of both slots.
// - Microphones: the ES7210 runs in TDM mode and packs its four 16-bit inputs
//   into those 64 bits, so one recorded frame = 4 int16 values:
//   MIC1, MIC2, MIC3, MIC4. On the 1.75C, MIC1/MIC2 are the two microphones
//   and MIC3 is wired to the speaker output (echo-cancellation reference)
//   [schematic; channel order being verified on the device].

#include <cstdint>
#include <span>
#include <vector>

#include "driver/i2s_std.h"
#include "esp_codec_dev.h"

class Audio {
public:
    static constexpr int kSampleRate = 16000;
    // Speaker volume is 80 % (-10 dB). The chime was tuned at 60 % (-20 dB) with
    // amplitude 0.5; 0.16 keeps it at the same loudness (-10 dB).
    static constexpr double kChimeAmplitude = 0.16;
    static constexpr int kInputChannels = 4;

    // Sets up I2S and both codecs and opens them. Call once.
    bool begin();

    // Plays mono samples; blocks until all have been handed to the speaker.
    // Not thread-safe: call from one task only.
    bool play(std::span<const std::int16_t> mono);

    // Fills `interleaved` (kInputChannels samples per frame) from the mics.
    bool record(std::span<std::int16_t> interleaved);

    void set_volume(int percent);                    // speaker, 0..100
    void set_mic_gain(float db);                     // all ES7210 inputs
    void set_channel_gain(int channel, float db);    // one ES7210 input (0..3)

private:
    i2s_chan_handle_t tx_ = nullptr;
    i2s_chan_handle_t rx_ = nullptr;
    esp_codec_dev_handle_t speaker_ = nullptr;
    esp_codec_dev_handle_t mic_ = nullptr;
    std::vector<std::int32_t> stereo_buf_;
};
