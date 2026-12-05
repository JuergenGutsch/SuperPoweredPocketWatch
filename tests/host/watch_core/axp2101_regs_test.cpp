#include "watch_core/axp2101_regs.hpp"

#include <gtest/gtest.h>

namespace axp = watch_core::axp2101;

TEST(Axp2101KeyTiming, DecodesHoldTime) {
    EXPECT_EQ(axp::power_off_hold_seconds(0x10), 4);  // Waveshare factory setting
    EXPECT_EQ(axp::power_off_hold_seconds(0x14), 6);  // datasheet default
    EXPECT_EQ(axp::power_off_hold_seconds(0x1C), 10);
}

TEST(Axp2101KeyTiming, SetsTenSecondsKeepingOtherFields) {
    // 0x10 = IRQLEVEL 1.5 s, OFFLEVEL 4 s, ONLEVEL 128 ms
    EXPECT_EQ(axp::with_power_off_hold(0x10, 10), 0x1C);
    // all other bits set: only [3:2] may change
    EXPECT_EQ(axp::with_power_off_hold(0xF3, 6), 0xF7);
    EXPECT_EQ(axp::with_power_off_hold(0xFF, 4), 0xF3);
}

TEST(Axp2101KeyTiming, RejectsUnsupportedTimes) {
    EXPECT_FALSE(axp::with_power_off_hold(0x10, 5).has_value());
    EXPECT_FALSE(axp::with_power_off_hold(0x10, 12).has_value());
    EXPECT_FALSE(axp::with_power_off_hold(0x10, 2).has_value());
}
