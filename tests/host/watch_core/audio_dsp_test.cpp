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

TEST(AudioDsp, MeasuresOneChannelOfInterleavedStereo) {
    std::vector<std::int16_t> mono;
    append_tone(mono, 16000, 1000.0, 200, 1.0);
    std::vector<std::int16_t> stereo(mono.size() * 2, 0);
    for (std::size_t i = 0; i < mono.size(); ++i) stereo[2 * i + 1] = mono[i];  // only right
    EXPECT_TRUE(std::isinf(measure_channel_level(stereo, 2, 0).rms_dbfs));
    EXPECT_NEAR(measure_channel_level(stereo, 2, 1).rms_dbfs, -3.0, 0.3);
    EXPECT_TRUE(std::isinf(measure_channel_level(stereo, 2, 2).rms_dbfs));  // no such channel
}

TEST(AudioDsp, MonoToStereoDuplicatesSamples) {
    const std::vector<std::int16_t> mono{1, -2, 3};
    std::vector<std::int16_t> stereo(6, 0);
    mono_to_stereo(mono, stereo);
    EXPECT_EQ(stereo, (std::vector<std::int16_t>{1, 1, -2, -2, 3, 3}));
}

TEST(AudioDsp, MonoToStereo32PutsSampleInUpperHalf) {
    const std::vector<std::int16_t> mono{1, -1, 32767, -32768};
    std::vector<std::int32_t> stereo(8, 0);
    mono_to_stereo32(mono, stereo);
    EXPECT_EQ(stereo, (std::vector<std::int32_t>{65536, 65536, -65536, -65536, 32767 * 65536, 32767 * 65536,
                                                 INT32_MIN, INT32_MIN}));
}
