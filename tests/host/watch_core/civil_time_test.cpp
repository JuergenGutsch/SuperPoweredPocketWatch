#include "watch_core/civil_time.hpp"

#include <gtest/gtest.h>

using watch_core::CivilDateTime;
using watch_core::day_of_week;
using watch_core::from_unix_seconds;
using watch_core::to_unix_seconds;

TEST(DayOfWeek, KnownDates) {
    EXPECT_EQ(day_of_week(1970, 1, 1), 4);   // Thursday
    EXPECT_EQ(day_of_week(2000, 2, 29), 2);  // Tuesday (leap day)
    EXPECT_EQ(day_of_week(2026, 12, 5), 6);  // Saturday
    EXPECT_EQ(day_of_week(2027, 1, 3), 0);   // Sunday
}

TEST(UnixSeconds, Epoch) {
    EXPECT_EQ(to_unix_seconds(CivilDateTime{1970, 1, 1, 0, 0, 0}), 0);
}

TEST(UnixSeconds, KnownTimestamp) {
    // 2025-01-01T00:00:00Z
    EXPECT_EQ(to_unix_seconds(CivilDateTime{2025, 1, 1, 0, 0, 0}), 1735689600);
}

TEST(UnixSeconds, RoundTripAcrossLeapYearsAndMonths) {
    for (std::int64_t t : {0LL, 951782400LL /*2000-02-29*/, 1735689599LL, 1796083200LL, 4102444799LL /*2099-12-31*/}) {
        EXPECT_EQ(to_unix_seconds(from_unix_seconds(t)), t) << t;
    }
}

TEST(UnixSeconds, FromSecondsFields) {
    auto dt = from_unix_seconds(1796083200 + 13 * 3600 + 5 * 60 + 9);  // 2026-12-01 13:05:09Z
    EXPECT_EQ(dt.year, 2026);
    EXPECT_EQ(dt.month, 12);
    EXPECT_EQ(dt.day, 1);
    EXPECT_EQ(dt.hour, 13);
    EXPECT_EQ(dt.minute, 5);
    EXPECT_EQ(dt.second, 9);
}
