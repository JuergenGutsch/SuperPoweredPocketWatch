#include "watch_core/ai_visuals.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace watch_core {

void make_trace(std::span<const std::int16_t> samples, std::span<float> out, float amplitude_px, float gain) {
    const std::size_t n = out.size();
    if (n == 0) {
        return;
    }
    for (std::size_t i = 0; i < n; ++i) {
        const float u = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) * 2.0f - 1.0f : 0.0f;  // -1..1
        const float taper = std::sqrt(std::max(0.0f, 1.0f - u * u));
        float v = 0.0f;
        if (!samples.empty()) {
            const std::size_t idx = std::min(samples.size() - 1, i * samples.size() / n);
            v = std::tanh(static_cast<float>(samples[idx]) / 32768.0f * gain);
        }
        out[i] = v * amplitude_px * taper;
    }
}

namespace {
// Small deterministic hash -> 0..1 (same input, same flicker).
float noise01(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return static_cast<float>(x & 0xFFFF) / 65535.0f;
}
}  // namespace

std::uint8_t lamp_opacity(AiState state, std::uint32_t now_ms) {
    switch (state) {
        case AiState::Listening: {
            constexpr float kPeriodMs = 1800.0f;
            const float phase = static_cast<float>(now_ms % 1800u) / kPeriodMs;
            const float level = 0.78f + 0.22f * std::sin(phase * 2.0f * std::numbers::pi_v<float>);
            return static_cast<std::uint8_t>(std::lround(level * 255.0f));
        }
        case AiState::Thinking: {
            const float level = 0.2f + 0.8f * noise01(now_ms / 70u);  // new value every 70 ms
            return static_cast<std::uint8_t>(std::lround(level * 255.0f));
        }
        case AiState::Off:
        case AiState::Talking:
            return 0;
    }
    return 0;
}

float normalize_gain(std::span<const std::int16_t> samples, float target_peak, float max_gain) {
    int peak = 0;
    for (const std::int16_t s : samples) {
        peak = std::max(peak, std::abs(static_cast<int>(s)));
    }
    if (peak == 0) {
        return 1.0f;
    }
    return std::min(max_gain, target_peak * 32767.0f / static_cast<float>(peak));
}

void apply_gain(std::span<std::int16_t> samples, float gain) {
    for (std::int16_t& s : samples) {
        const long v = std::lround(static_cast<float>(s) * gain);
        s = static_cast<std::int16_t>(std::clamp(v, -32768L, 32767L));
    }
}

}  // namespace watch_core
