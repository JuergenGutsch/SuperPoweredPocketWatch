#pragma once

// Animation math for Nova's oscilloscope screen (pure, host-tested).

#include <cstdint>
#include <span>

#include "watch_core/conversation.hpp"

namespace watch_core {

// Turns recent audio into the vertical offsets (pixels, + = up) of the
// oscilloscope trace. `out` gets one value per trace point, evenly spread
// over `samples`. Loud audio is soft-limited (no hard clipping), and the
// trace tapers to zero towards both ends so it stays inside a round screen.
void make_trace(std::span<const std::int16_t> samples, std::span<float> out, float amplitude_px, float gain = 4.0f);

// Opacity 0..255 of the red indicator lamp:
//   Listening: steady glow with a slow, gentle pulse
//   Thinking:  irregular flicker
//   otherwise: off
std::uint8_t lamp_opacity(AiState state, std::uint32_t now_ms);

// Gain that brings the loudest sample to `target_peak` (fraction of full
// scale), at most `max_gain`. 1.0 for silence.
float normalize_gain(std::span<const std::int16_t> samples, float target_peak = 0.7f, float max_gain = 8.0f);

// Multiplies all samples by `gain`, clipping at full scale.
void apply_gain(std::span<std::int16_t> samples, float gain);

}  // namespace watch_core
