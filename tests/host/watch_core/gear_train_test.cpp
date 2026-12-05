#include "watch_core/gear_train.hpp"

#include <gtest/gtest.h>

using watch_core::driven_gear_angle;
using watch_core::normalize_degrees;
using watch_core::ticking_angle;

TEST(NormalizeDegrees, KeepsValuesInRange) {
    EXPECT_FLOAT_EQ(normalize_degrees(0.0f), 0.0f);
    EXPECT_FLOAT_EQ(normalize_degrees(359.5f), 359.5f);
    EXPECT_FLOAT_EQ(normalize_degrees(360.0f), 0.0f);
    EXPECT_FLOAT_EQ(normalize_degrees(725.0f), 5.0f);
    EXPECT_FLOAT_EQ(normalize_degrees(-90.0f), 270.0f);
}

TEST(DrivenGearAngle, AtRestEqualsPhase) {
    EXPECT_FLOAT_EQ(driven_gear_angle(0.0f, 30, 12, 42.5f), 42.5f);
}

TEST(DrivenGearAngle, TurnsOppositeDirectionAtToothRatio) {
    // 30-tooth driver turns +12 deg -> 12-tooth pinion turns -30 deg.
    EXPECT_FLOAT_EQ(driven_gear_angle(12.0f, 30, 12, 0.0f), 330.0f);
}

TEST(DrivenGearAngle, EqualGearsMirrorEachOther) {
    EXPECT_FLOAT_EQ(driven_gear_angle(90.0f, 20, 20, 0.0f), 270.0f);
}

TEST(DrivenGearAngle, OneDriverToothMovesDrivenByOneTooth) {
    // Turning the driver by one tooth pitch must turn the driven gear by one
    // of its own tooth pitches, so the teeth keep meshing.
    const float driver_pitch = 360.0f / 30;
    const float driven_pitch = 360.0f / 20;
    const float a0 = driven_gear_angle(0.0f, 30, 20, 10.0f);
    const float a1 = driven_gear_angle(driver_pitch, 30, 20, 10.0f);
    EXPECT_FLOAT_EQ(normalize_degrees(a0 - a1), driven_pitch);
}

TEST(TickingAngle, AdvancesInWholeBeats) {
    // 6 deg/s at 5 beats/s -> 1.2 deg per beat.
    EXPECT_FLOAT_EQ(ticking_angle(0.0, 6.0f, 5), 0.0f);
    EXPECT_FLOAT_EQ(ticking_angle(0.19, 6.0f, 5), 0.0f);
    EXPECT_FLOAT_EQ(ticking_angle(0.2, 6.0f, 5), 1.2f);
    EXPECT_FLOAT_EQ(ticking_angle(1.0, 6.0f, 5), 6.0f);
}

TEST(TickingAngle, WrapsAfterFullTurn) {
    EXPECT_NEAR(ticking_angle(61.0, 6.0f, 5), 6.0f, 1e-3f);
}

TEST(TickingAngle, LargeElapsedTimeStaysAccurate) {
    // A whole day of seconds must still land on exact beats.
    EXPECT_NEAR(ticking_angle(86400.0 + 0.4, 6.0f, 5), 2.4f, 1e-3f);
}
