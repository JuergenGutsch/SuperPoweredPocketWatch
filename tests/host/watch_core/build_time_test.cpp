#include "watch_core/build_time.hpp"

#include <gtest/gtest.h>

using watch_core::parse_build_timestamp;

TEST(ParseBuildTimestamp, CompilerFormatWithPaddedDay) {
    auto dt = parse_build_timestamp("Dec  5 2026", "14:03:07");
    ASSERT_TRUE(dt.has_value());
    EXPECT_EQ(dt->year, 2026);
    EXPECT_EQ(dt->month, 12);
    EXPECT_EQ(dt->day, 5);
    EXPECT_EQ(dt->hour, 14);
    EXPECT_EQ(dt->minute, 3);
    EXPECT_EQ(dt->second, 7);
}

TEST(ParseBuildTimestamp, TwoDigitDay) {
    auto dt = parse_build_timestamp("Jan 31 2027", "00:00:00");
    ASSERT_TRUE(dt.has_value());
    EXPECT_EQ(dt->month, 1);
    EXPECT_EQ(dt->day, 31);
}

TEST(ParseBuildTimestamp, ActualCompilerMacrosParse) {
    EXPECT_TRUE(parse_build_timestamp(__DATE__, __TIME__).has_value());
}

TEST(ParseBuildTimestamp, RejectsUnknownMonth) {
    EXPECT_FALSE(parse_build_timestamp("Foo  5 2026", "14:03:07").has_value());
}

TEST(ParseBuildTimestamp, RejectsBadTime) {
    EXPECT_FALSE(parse_build_timestamp("Dec  5 2026", "25:03:07").has_value());
    EXPECT_FALSE(parse_build_timestamp("Dec  5 2026", "14:03").has_value());
    EXPECT_FALSE(parse_build_timestamp("Dec  5 2026", "14:03:07x").has_value());
}

TEST(ParseBuildTimestamp, RejectsNull) {
    EXPECT_FALSE(parse_build_timestamp(nullptr, "14:03:07").has_value());
    EXPECT_FALSE(parse_build_timestamp("Dec  5 2026", nullptr).has_value());
}
