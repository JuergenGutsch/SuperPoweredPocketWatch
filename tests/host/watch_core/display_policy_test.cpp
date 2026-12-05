#include "watch_core/display_policy.hpp"

#include <gtest/gtest.h>

using watch_core::DisplayPolicy;
using watch_core::DisplayState;

TEST(DisplayPolicy, OnWithDayBrightnessWhileActive) {
    DisplayPolicy p;
    EXPECT_EQ(p.evaluate(0, 12), (DisplayState{true, 80}));
    EXPECT_EQ(p.evaluate(19'999, 12), (DisplayState{true, 80}));
}

TEST(DisplayPolicy, OffAfterTimeout) {
    DisplayPolicy p;
    EXPECT_EQ(p.evaluate(20'000, 12), (DisplayState{false, 0}));
}

TEST(DisplayPolicy, DimAtNight) {
    DisplayPolicy p;
    EXPECT_EQ(p.evaluate(0, 22), (DisplayState{true, 25}));
    EXPECT_EQ(p.evaluate(0, 3), (DisplayState{true, 25}));
    EXPECT_EQ(p.evaluate(0, 6), (DisplayState{true, 25}));
    EXPECT_EQ(p.evaluate(0, 7), (DisplayState{true, 80}));
    EXPECT_EQ(p.evaluate(0, 21), (DisplayState{true, 80}));
}

TEST(DisplayPolicy, NightWindowWithoutMidnightWrap) {
    DisplayPolicy p;
    p.night_start_hour = 1;
    p.night_end_hour = 5;
    EXPECT_FALSE(p.is_night(0));
    EXPECT_TRUE(p.is_night(1));
    EXPECT_TRUE(p.is_night(4));
    EXPECT_FALSE(p.is_night(5));
}

TEST(DisplayPolicy, EqualStartAndEndMeansNoNight) {
    DisplayPolicy p;
    p.night_start_hour = p.night_end_hour = 0;
    EXPECT_FALSE(p.is_night(0));
    EXPECT_FALSE(p.is_night(23));
}
