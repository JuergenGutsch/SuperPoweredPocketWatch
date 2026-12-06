#include "watch_core/ai_visuals.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "watch_core/audio_dsp.hpp"

using namespace watch_core;

TEST(AiVisuals, SilenceGivesFlatTrace) {
    std::vector<std::int16_t> silence(512, 0);
    std::vector<float> y(64, 99.0f);
    make_trace(silence, y, 90.0f);
    for (float v : y) EXPECT_FLOAT_EQ(v, 0.0f);
}

TEST(AiVisuals, TraceTapersToZeroAtTheEnds) {
    std::vector<std::int16_t> loud(512, 30000);
    std::vector<float> y(65);
    make_trace(loud, y, 90.0f);
    EXPECT_NEAR(y.front(), 0.0f, 1e-3);
    EXPECT_NEAR(y.back(), 0.0f, 1e-3);
    EXPECT_GT(y[32], 80.0f);   // middle: close to full deflection
    EXPECT_LE(y[32], 90.0f);   // but never beyond the amplitude
}

TEST(AiVisuals, TraceFollowsSignAndStaysInRange) {
    std::vector<std::int16_t> tone;
    append_tone(tone, 16000, 300.0, 40, 1.0);
    std::vector<float> y(64);
    make_trace(tone, y, 90.0f);
    const auto [lo, hi] = std::minmax_element(y.begin(), y.end());
    EXPECT_LT(*lo, -20.0f);
    EXPECT_GT(*hi, 20.0f);
    EXPECT_GE(*lo, -90.0f);
    EXPECT_LE(*hi, 90.0f);
}

TEST(AiVisuals, EmptyInputsAreSafe) {
    std::vector<float> y(8, 1.0f);
    make_trace({}, y, 90.0f);
    for (float v : y) EXPECT_FLOAT_EQ(v, 0.0f);
    make_trace(std::vector<std::int16_t>(10, 100), {}, 90.0f);  // no output points: nothing happens
}

TEST(AiVisuals, LampOffUnlessListeningOrThinking) {
    EXPECT_EQ(lamp_opacity(AiState::Off, 1234), 0);
    EXPECT_EQ(lamp_opacity(AiState::Talking, 1234), 0);
}

TEST(AiVisuals, LampPulsesGentlyWhileListening) {
    int lo = 255, hi = 0;
    for (std::uint32_t t = 0; t < 1800; t += 20) {
        const int v = lamp_opacity(AiState::Listening, t);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    EXPECT_GE(lo, 140);  // never goes dark
    EXPECT_GE(hi, 250);
}

TEST(AiVisuals, LampFlickersWhileThinking) {
    int changes = 0;
    int lo = 255;
    int prev = lamp_opacity(AiState::Thinking, 0);
    for (std::uint32_t t = 70; t < 7000; t += 70) {
        const int v = lamp_opacity(AiState::Thinking, t);
        changes += v != prev;
        lo = std::min(lo, v);
        prev = v;
    }
    EXPECT_GT(changes, 80);  // a new level nearly every 70 ms
    EXPECT_LT(lo, 120);      // and noticeably dim at times
    EXPECT_EQ(lamp_opacity(AiState::Thinking, 1000), lamp_opacity(AiState::Thinking, 1000));
}

TEST(AiVisuals, NormalizeBringsPeakToTarget) {
    std::vector<std::int16_t> quiet{100, -2000, 500};
    const float g = normalize_gain(quiet, 0.5f, 100.0f);
    EXPECT_NEAR(g * 2000.0f, 0.5f * 32767.0f, 1.0f);
    EXPECT_FLOAT_EQ(normalize_gain(quiet, 0.5f, 4.0f), 4.0f);           // capped
    EXPECT_FLOAT_EQ(normalize_gain(std::vector<std::int16_t>(5, 0)), 1.0f);  // silence
}

TEST(AiVisuals, ApplyGainClips) {
    std::vector<std::int16_t> s{1000, -1000, 20000, -20000};
    apply_gain(s, 2.0f);
    EXPECT_EQ(s, (std::vector<std::int16_t>{2000, -2000, 32767, -32768}));
}

TEST(AiVisuals, SoftGainIsLinearWhenQuietAndNeverClips) {
    std::vector<std::int16_t> s{100, -100, 1000, 30000, -30000, 32767, -32768};
    apply_gain_soft(s, 8.0f);
    EXPECT_NEAR(s[0], 800, 8);    // quiet: full gain (tanh is ~linear)
    EXPECT_NEAR(s[1], -800, 8);
    EXPECT_LT(s[2], 8000);        // already compressed a little
    EXPECT_GT(s[2], 7000);
    for (std::size_t i = 3; i < s.size(); ++i) {
        EXPECT_LE(std::abs(s[i]), 32767);
    }
    EXPECT_GT(s[3], 32000);       // loud: close to full scale, but smooth
    EXPECT_LT(s[4], -32000);
}

TEST(AiVisuals, SoftGainIsMonotonic) {
    std::vector<std::int16_t> s;
    for (int v = -32000; v <= 32000; v += 1000) s.push_back(static_cast<std::int16_t>(v));
    auto out = s;
    apply_gain_soft(out, 8.0f);
    for (std::size_t i = 1; i < out.size(); ++i) EXPECT_GE(out[i], out[i - 1]);
}

TEST(AiVisuals, ScopeLevelFollowsLoudness) {
    EXPECT_FLOAT_EQ(scope_level({}), 0.0f);
    EXPECT_FLOAT_EQ(scope_level(std::vector<std::int16_t>(256, 0)), 0.0f);
    std::vector<std::int16_t> quiet(256, 300), medium(256, 1500), loud(256, 20000);
    const float q = scope_level(quiet), m = scope_level(medium), l = scope_level(loud);
    EXPECT_GT(q, 0.0f);
    EXPECT_LT(q, m);
    EXPECT_LT(m, l);
    EXPECT_FLOAT_EQ(l, 1.0f);  // capped
}

TEST(AiVisuals, SyntheticTraceIsFlatWhenSilentAndBoundedWhenLoud) {
    std::vector<float> y(40);
    make_synthetic_trace(0.0f, 1234, y, 90.0f);
    for (float v : y) EXPECT_FLOAT_EQ(v, 0.0f);
    make_synthetic_trace(1.0f, 1234, y, 90.0f);
    float peak = 0.0f;
    for (float v : y) {
        EXPECT_LE(std::fabs(v), 90.0f);
        peak = std::max(peak, std::fabs(v));
    }
    EXPECT_GT(peak, 30.0f);                // visibly deflected
    EXPECT_NEAR(y.front(), 0.0f, 1e-3);    // tapered at both ends
    EXPECT_NEAR(y.back(), 0.0f, 1e-3);
}

TEST(AiVisuals, SyntheticTraceMovesOverTime) {
    std::vector<float> a(40), b(40);
    make_synthetic_trace(1.0f, 1000, a, 90.0f);
    make_synthetic_trace(1.0f, 1100, b, 90.0f);
    EXPECT_NE(a, b);
}
