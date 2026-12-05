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
