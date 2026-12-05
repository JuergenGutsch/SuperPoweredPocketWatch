#include "watch_core/audio_dsp.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>

using namespace watch_core;

TEST(AudioDsp, ToneHasRequestedLength) {
    std::vector<std::int16_t> v;
    append_tone(v, 16000, 1000.0, 100, 0.5);
    EXPECT_EQ(v.size(), 1600u);
    append_silence(v, 16000, 50);
    EXPECT_EQ(v.size(), 2400u);
    EXPECT_EQ(v.back(), 0);
}

TEST(AudioDsp, ToneFadesInAndOut) {
    std::vector<std::int16_t> v;
    append_tone(v, 16000, 1000.0, 100, 1.0);
    EXPECT_EQ(v.front(), 0);
    EXPECT_LE(std::abs(v.back()), 1);
}

TEST(AudioDsp, ToneRespectsAmplitude) {
    std::vector<std::int16_t> v;
    append_tone(v, 16000, 1000.0, 200, 0.5);
    int peak = 0;
    for (auto s : v) peak = std::max(peak, std::abs(static_cast<int>(s)));
    EXPECT_NEAR(peak, 16384, 200);
}

TEST(AudioDsp, SineLevelIsAboutMinus3dBBelowPeak) {
    std::vector<std::int16_t> v;
    append_tone(v, 16000, 1000.0, 500, 1.0);
    const auto lvl = measure_level(v);
    EXPECT_NEAR(lvl.peak_dbfs, 0.0, 0.1);
    EXPECT_NEAR(lvl.rms_dbfs, -3.0, 0.2);  // sine RMS = peak / sqrt(2)
}

TEST(AudioDsp, SilenceIsMinusInfinity) {
    std::vector<std::int16_t> v(100, 0);
    EXPECT_TRUE(std::isinf(measure_level(v).rms_dbfs));
    EXPECT_TRUE(std::isinf(measure_level({}).peak_dbfs));
}

TEST(AudioDsp, FullScaleNegativeSampleDoesNotOverflow) {
    std::vector<std::int16_t> v{-32768};
    EXPECT_NEAR(measure_level(v).peak_dbfs, 0.0, 0.01);
}

TEST(AudioDsp, ChimeIsAboutThreeTenthsOfASecond) {
    const auto c = make_chime(16000);
    EXPECT_EQ(c.size(), 16000u * 330 / 1000);
}
