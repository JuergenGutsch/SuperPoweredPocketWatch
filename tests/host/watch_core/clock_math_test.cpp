#include "watch_core/clock_math.hpp"

#include <gtest/gtest.h>

using watch_core::TimeOfDay;

TEST(TimeOfDayFromSeconds, Midnight) {
    auto t = watch_core::time_of_day_from_seconds(0);
    EXPECT_EQ(t.hour, 0);
    EXPECT_EQ(t.minute, 0);
    EXPECT_EQ(t.second, 0);
}

TEST(TimeOfDayFromSeconds, Afternoon) {
    auto t = watch_core::time_of_day_from_seconds(14 * 3600 + 5 * 60 + 9);
    EXPECT_EQ(t.hour, 14);
    EXPECT_EQ(t.minute, 5);
    EXPECT_EQ(t.second, 9);
}

TEST(TimeOfDayFromSeconds, WrapsPastMidnight) {
    auto t = watch_core::time_of_day_from_seconds(24 * 3600 + 61);
    EXPECT_EQ(t.hour, 0);
    EXPECT_EQ(t.minute, 1);
    EXPECT_EQ(t.second, 1);
}

TEST(TimeOfDayFromSeconds, NegativeWrapsToPreviousDay) {
    auto t = watch_core::time_of_day_from_seconds(-1);
    EXPECT_EQ(t.hour, 23);
    EXPECT_EQ(t.minute, 59);
    EXPECT_EQ(t.second, 59);
}

TEST(HandAngles, TwelveOClockIsZero) {
    auto a = watch_core::hand_angles(TimeOfDay{12, 0, 0});
    EXPECT_FLOAT_EQ(a.hour, 0.0f);
    EXPECT_FLOAT_EQ(a.minute, 0.0f);
    EXPECT_FLOAT_EQ(a.second, 0.0f);
}

TEST(HandAngles, ThreeOClock) {
    auto a = watch_core::hand_angles(TimeOfDay{15, 0, 0});
    EXPECT_FLOAT_EQ(a.hour, 90.0f);
    EXPECT_FLOAT_EQ(a.minute, 0.0f);
}

TEST(HandAngles, HourHandMovesWithMinutes) {
    // 1:30 -> hour hand halfway between 1 (30 deg) and 2 (60 deg).
    auto a = watch_core::hand_angles(TimeOfDay{1, 30, 0});
    EXPECT_FLOAT_EQ(a.hour, 45.0f);
    EXPECT_FLOAT_EQ(a.minute, 180.0f);
}

TEST(HandAngles, SecondHand) {
    auto a = watch_core::hand_angles(TimeOfDay{0, 0, 45});
    EXPECT_FLOAT_EQ(a.second, 270.0f);
    EXPECT_FLOAT_EQ(a.minute, 4.5f);  // minute hand moves smoothly too
}

TEST(FormatTime, TwentyFourHour) {
    EXPECT_EQ(watch_core::format_time(TimeOfDay{14, 5, 0}, true), "14:05");
    EXPECT_EQ(watch_core::format_time(TimeOfDay{0, 0, 0}, true), "00:00");
}

TEST(FormatTime, TwelveHour) {
    EXPECT_EQ(watch_core::format_time(TimeOfDay{14, 5, 0}, false), "2:05 PM");
    EXPECT_EQ(watch_core::format_time(TimeOfDay{0, 7, 0}, false), "12:07 AM");
    EXPECT_EQ(watch_core::format_time(TimeOfDay{12, 0, 0}, false), "12:00 PM");
}
