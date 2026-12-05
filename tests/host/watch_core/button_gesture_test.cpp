#include "watch_core/button_gesture.hpp"

#include <gtest/gtest.h>

using watch_core::ButtonGesture;
using watch_core::ButtonGestureDetector;

TEST(ButtonGesture, QuickPressIsShort) {
    ButtonGestureDetector d;
    EXPECT_EQ(d.pressed(1000), ButtonGesture::None);
    EXPECT_EQ(d.released(1200), ButtonGesture::ShortPress);
}

TEST(ButtonGesture, LongPressFiresWhileHeldAfterFourSeconds) {
    ButtonGestureDetector d;
    d.pressed(1000);
    EXPECT_EQ(d.tick(4999), ButtonGesture::None);
    EXPECT_EQ(d.tick(5000), ButtonGesture::LongPress);
    EXPECT_EQ(d.tick(5040), ButtonGesture::None);         // only once
    EXPECT_EQ(d.released(9000), ButtonGesture::None);     // no extra short press on release
}

TEST(ButtonGesture, MediumHoldDoesNothing) {
    ButtonGestureDetector d;
    d.pressed(0);
    EXPECT_EQ(d.tick(2000), ButtonGesture::None);
    EXPECT_EQ(d.released(2500), ButtonGesture::None);
}

TEST(ButtonGesture, LongPressDetectedOnReleaseIfTicksWereMissed) {
    ButtonGestureDetector d;
    d.pressed(0);
    EXPECT_EQ(d.released(4500), ButtonGesture::LongPress);
}

TEST(ButtonGesture, ReleaseWithoutPressIsIgnored) {
    ButtonGestureDetector d;
    EXPECT_EQ(d.released(100), ButtonGesture::None);
}

TEST(ButtonGesture, RepeatedPressEdgeDoesNotRestartTimer) {
    ButtonGestureDetector d;
    d.pressed(0);
    d.pressed(3000);  // duplicate edge
    EXPECT_EQ(d.tick(4000), ButtonGesture::LongPress);
}

TEST(ButtonGesture, WorksAcrossMillisecondCounterWrap) {
    ButtonGestureDetector d;
    d.pressed(0xFFFFFF00u);
    EXPECT_EQ(d.released(0x00000050u), ButtonGesture::ShortPress);  // 336 ms later
}
