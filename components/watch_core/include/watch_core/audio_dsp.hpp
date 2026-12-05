#pragma once

// Small audio helpers for 16-bit mono PCM (signed samples, -32768..32767).

#include <cstdint>
#include <span>
#include <vector>

namespace watch_core {

// Appends a sine tone with a short fade-in/out (no clicks).
// `amplitude` is 0.0..1.0 of full scale.
void append_tone(std::vector<std::int16_t>& out, int sample_rate, double frequency_hz, int duration_ms,
                 double amplitude);

// Appends `duration_ms` of silence.
void append_silence(std::vector<std::int16_t>& out, int sample_rate, int duration_ms);

// Two rising notes, like a small bell: the "Nova is listening" sound.
std::vector<std::int16_t> make_chime(int sample_rate);

// Loudness of a block of samples.
struct AudioLevel {
    double rms_dbfs;   // average loudness, dB relative to full scale (0 = max, -inf = silence)
    double peak_dbfs;  // loudest single sample
};
AudioLevel measure_level(std::span<const std::int16_t> samples);

}  // namespace watch_core
