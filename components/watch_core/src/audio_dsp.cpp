#include "watch_core/audio_dsp.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace watch_core {

namespace {
constexpr double kFullScale = 32767.0;
constexpr int kFadeMs = 8;

double to_dbfs(double value) {
    return value <= 0.0 ? -std::numeric_limits<double>::infinity() : 20.0 * std::log10(value / kFullScale);
}
}  // namespace

void append_tone(std::vector<std::int16_t>& out, int sample_rate, double frequency_hz, int duration_ms,
                 double amplitude) {
    const int n = sample_rate * duration_ms / 1000;
    const int fade = std::min(sample_rate * kFadeMs / 1000, n / 2);
    const double a = std::clamp(amplitude, 0.0, 1.0) * kFullScale;
    out.reserve(out.size() + n);
    for (int i = 0; i < n; ++i) {
        double env = 1.0;
        if (fade > 0 && i < fade) {
            env = static_cast<double>(i) / fade;
        } else if (fade > 0 && i >= n - fade) {
            env = static_cast<double>(n - 1 - i) / fade;
        }
        const double s = std::sin(2.0 * std::numbers::pi * frequency_hz * i / sample_rate);
        out.push_back(static_cast<std::int16_t>(std::lround(a * env * s)));
    }
}

void append_silence(std::vector<std::int16_t>& out, int sample_rate, int duration_ms) {
    out.insert(out.end(), static_cast<std::size_t>(sample_rate * duration_ms / 1000), 0);
}

std::vector<std::int16_t> make_chime(int sample_rate, double amplitude) {
    std::vector<std::int16_t> out;
    append_tone(out, sample_rate, 880.0, 120, amplitude);   // A5
    append_silence(out, sample_rate, 30);
    append_tone(out, sample_rate, 1318.5, 180, amplitude);  // E6
    return out;
}

AudioLevel measure_channel_level(std::span<const std::int16_t> interleaved, int channels, int channel) {
    double sum_sq = 0.0;
    int peak = 0;
    std::size_t count = 0;
    if (channels > 0 && channel >= 0 && channel < channels) {
        for (std::size_t i = static_cast<std::size_t>(channel); i < interleaved.size();
             i += static_cast<std::size_t>(channels)) {
            const int s = interleaved[i];
            sum_sq += static_cast<double>(s) * s;
            peak = std::max(peak, std::abs(s));
            ++count;
        }
    }
    if (count == 0) {
        const double silent = -std::numeric_limits<double>::infinity();
        return {silent, silent};
    }
    return {to_dbfs(std::sqrt(sum_sq / count)), to_dbfs(std::min(peak, 32767))};
}

AudioLevel measure_level(std::span<const std::int16_t> samples) {
    return measure_channel_level(samples, 1, 0);
}

void mono_to_stereo(std::span<const std::int16_t> mono, std::span<std::int16_t> stereo) {
    const std::size_t n = std::min(mono.size(), stereo.size() / 2);
    for (std::size_t i = 0; i < n; ++i) {
        stereo[2 * i] = mono[i];
        stereo[2 * i + 1] = mono[i];
    }
}

void mono_to_stereo32(std::span<const std::int16_t> mono, std::span<std::int32_t> stereo) {
    const std::size_t n = std::min(mono.size(), stereo.size() / 2);
    for (std::size_t i = 0; i < n; ++i) {
        // Multiply instead of << so negative samples stay well-defined.
        const std::int32_t v = static_cast<std::int32_t>(mono[i]) * 65536;
        stereo[2 * i] = v;
        stereo[2 * i + 1] = v;
    }
}

}  // namespace watch_core
