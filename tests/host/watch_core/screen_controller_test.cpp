#include "watch_core/screen_controller.hpp"

#include <gtest/gtest.h>

using watch_core::ButtonGesture;
using watch_core::DisplayState;
using watch_core::ScreenController;

namespace {
constexpr int kNoon = 12;
constexpr DisplayState kOn{true, 80};
constexpr DisplayState kOff{false, 0};
}  // namespace

TEST(ScreenController, OnAtStartAndOffAfterTimeout) {
    ScreenController s;
    EXPECT_EQ(s.update(0, 0, kNoon), kOn);
    EXPECT_EQ(s.update(19'999, 0, kNoon), kOn);
    EXPECT_EQ(s.update(20'000, 0, kNoon), kOff);
}

TEST(ScreenController, TouchWakesAfterTimeout) {
    ScreenController s;
    s.update(30'000, 0, kNoon);
    EXPECT_EQ(s.update(31'000, 30'500, kNoon), kOn);
}

TEST(ScreenController, PwrShortTurnsScreenOffImmediately) {
    ScreenController s;
    s.update(1000, 0, kNoon);
    EXPECT_EQ(s.update(2000, 0, kNoon, ButtonGesture::ShortPress), kOff);
    EXPECT_EQ(s.update(3000, 0, kNoon), kOff);  // stays off although timeout not reached
}

TEST(ScreenController, PwrShortTurnsScreenOnAgainWithFreshTimeout) {
    ScreenController s;
    s.update(60'000, 0, kNoon);  // timed out
    EXPECT_EQ(s.update(61'000, 0, kNoon, ButtonGesture::ShortPress), kOn);
    EXPECT_EQ(s.update(80'999, 0, kNoon), kOn);
    EXPECT_EQ(s.update(81'000, 0, kNoon), kOff);
}

TEST(ScreenController, TouchWakesAfterPwrSwitchedOff) {
    ScreenController s;
    s.update(1000, 0, kNoon, ButtonGesture::ShortPress);
    EXPECT_EQ(s.update(5000, 4000, kNoon), kOn);
}

TEST(ScreenController, OldTouchDoesNotUndoPwrOff) {
    ScreenController s;
    s.update(1000, 900, kNoon);
    EXPECT_EQ(s.update(1100, 900, kNoon, ButtonGesture::ShortPress), kOff);
    EXPECT_EQ(s.update(1500, 900, kNoon), kOff);
}

TEST(ScreenController, LongPressEntersPocketModeAndIgnoresEverythingElse) {
    ScreenController s;
    EXPECT_EQ(s.update(1000, 0, kNoon, ButtonGesture::LongPress), kOff);
    EXPECT_TRUE(s.pocket_mode());
    EXPECT_FALSE(s.touch_enabled());
    EXPECT_EQ(s.update(2000, 1900, kNoon), kOff);                           // touch ignored
    EXPECT_EQ(s.update(3000, 1900, kNoon, ButtonGesture::ShortPress), kOff);  // short press ignored
}

TEST(ScreenController, LongPressLeavesPocketModeWithScreenOn) {
    ScreenController s;
    s.update(1000, 0, kNoon, ButtonGesture::LongPress);
    EXPECT_EQ(s.update(100'000, 0, kNoon, ButtonGesture::LongPress), kOn);
    EXPECT_FALSE(s.pocket_mode());
    EXPECT_TRUE(s.touch_enabled());
    EXPECT_EQ(s.update(119'999, 0, kNoon), kOn);
    EXPECT_EQ(s.update(120'000, 0, kNoon), kOff);
}

TEST(ScreenController, TouchesDuringPocketModeDoNotKeepScreenOnAfterwards) {
    ScreenController s;
    s.update(0, 0, kNoon, ButtonGesture::LongPress);
    s.update(50'000, 49'000, kNoon);  // pocket fabric "touches"
    s.update(60'000, 59'000, kNoon, ButtonGesture::LongPress);
    EXPECT_EQ(s.update(80'000, 59'000, kNoon), kOff);  // 20 s after leaving pocket mode
}

TEST(ScreenController, NightDimmingStillApplies) {
    ScreenController s;
    EXPECT_EQ(s.update(0, 0, 23), (DisplayState{true, 25}));
}

// ---- conversations with Nova keep the screen on for a minute ----

TEST(ScreenController, ConversationKeepsScreenOnForAMinuteAfterwards) {
    ScreenController s;
    for (std::uint32_t t = 0; t <= 30'000; t += 1000) {
        s.note_conversation(t);                      // conversation active until 30 s
        EXPECT_EQ(s.update(t, 0, kNoon), kOn);      // although there was no touch for > 20 s
    }
    EXPECT_EQ(s.update(89'999, 0, kNoon), kOn);     // < 60 s after the last conversation frame
    EXPECT_EQ(s.update(90'000, 0, kNoon), kOff);
}

TEST(ScreenController, PwrTurnsScreenOffDuringConversation) {
    ScreenController s;
    s.note_conversation(1000);
    EXPECT_EQ(s.update(1000, 0, kNoon), kOn);
    s.note_conversation(2000);
    EXPECT_EQ(s.update(2000, 0, kNoon, ButtonGesture::ShortPress), kOff);
    EXPECT_EQ(s.update(3000, 0, kNoon), kOff);      // stays off (conversation over)
}

TEST(ScreenController, TouchTimeoutStillAppliesWithoutConversation) {
    ScreenController s;
    EXPECT_EQ(s.update(20'000, 0, kNoon), kOff);
}

TEST(ScreenController, ConversationScreenStillDimsAtNight) {
    ScreenController s;
    s.note_conversation(0);
    EXPECT_EQ(s.update(40'000, 0, 23), (DisplayState{true, 25}));
}
