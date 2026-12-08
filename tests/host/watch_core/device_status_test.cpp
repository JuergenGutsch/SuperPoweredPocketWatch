#include "watch_core/device_status.hpp"

#include <gtest/gtest.h>

#include "watch_core/view_navigator.hpp"

using namespace watch_core;

TEST(DeviceStatus, DecodesChargingOnUsb) {
    // VBUS good + battery present; current direction "charge", phase CC; 63 %; 3994 mV
    const auto p = decode_power(0x28, 0x22, 63, 0x0F, 0x9A);
    EXPECT_TRUE(p.valid);
    EXPECT_TRUE(p.usb);
    EXPECT_TRUE(p.battery);
    EXPECT_EQ(p.charge, ChargeState::Charging);
    EXPECT_EQ(p.percent, 63);
    EXPECT_EQ(p.millivolts, 3994);
}

TEST(DeviceStatus, DecodesDischargingAndFull) {
    EXPECT_EQ(decode_power(0x08, 0x45, 50, 0x0E, 0x00).charge, ChargeState::Discharging);
    EXPECT_EQ(decode_power(0x28, 0x04, 100, 0x10, 0x60).charge, ChargeState::Full);
    EXPECT_EQ(decode_power(0x28, 0x05, 90, 0x10, 0x00).charge, ChargeState::Idle);
}

TEST(DeviceStatus, WithoutBatteryOnlyUsbCounts) {
    const auto p = decode_power(0x20, 0x00, 0, 0, 0);
    EXPECT_TRUE(p.usb);
    EXPECT_FALSE(p.battery);
    EXPECT_EQ(p.percent, -1);
    EXPECT_EQ(p.millivolts, -1);
    EXPECT_EQ(status_text(p, {}).battery, "No battery");
    EXPECT_EQ(status_text(p, {}).battery_detail, "");
}

TEST(DeviceStatus, ImplausiblePercentIsUnknown) {
    const auto p = decode_power(0x08, 0x40, 0xFF, 0x0F, 0x00);
    EXPECT_EQ(p.percent, -1);
    EXPECT_EQ(status_text(p, {}).battery, "Battery");
}

TEST(DeviceStatus, PowerText) {
    const auto t = status_text(decode_power(0x28, 0x22, 63, 0x0F, 0x9A), {});
    EXPECT_EQ(t.battery, "63 %");
    EXPECT_EQ(t.battery_detail, "Charging - 3.99 V");
    EXPECT_EQ(t.usb, "USB connected");
    EXPECT_EQ(status_text(decode_power(0x08, 0x40, 50, 0x0F, 0x00), {}).usb, "USB not connected");
    EXPECT_EQ(status_text(PowerStatus{}, {}).battery, "Battery ?");
}

TEST(DeviceStatus, WifiText) {
    WifiStatus w;
    EXPECT_EQ(status_text({}, w).wifi, "Wi-Fi not set up");
    w.state = WifiState::Off;
    EXPECT_EQ(status_text({}, w).wifi, "Wi-Fi off");
    w.state = WifiState::Connecting;
    w.ssid = "HomeNet";
    EXPECT_EQ(status_text({}, w).wifi, "Connecting...");
    EXPECT_EQ(status_text({}, w).wifi_detail, "HomeNet");
    w.state = WifiState::Connected;
    w.rssi_dbm = -74;
    w.ip = "192.168.1.5";
    EXPECT_EQ(status_text({}, w).wifi, "HomeNet");
    EXPECT_EQ(status_text({}, w).wifi_detail, "-74 dBm (weak)\n192.168.1.5");
}

TEST(DeviceStatus, SignalQualityBoundaries) {
    EXPECT_STREQ(signal_quality(-60), "good");
    EXPECT_STREQ(signal_quality(-61), "fair");
    EXPECT_STREQ(signal_quality(-70), "fair");
    EXPECT_STREQ(signal_quality(-71), "weak");
}

TEST(ViewNavigator, SwipeLeftOpensStatusAndRightGoesBack) {
    ViewNavigator n;
    EXPECT_FALSE(n.swipe(Swipe::Right, true));  // nothing left of the clock
    EXPECT_TRUE(n.swipe(Swipe::Left, true));
    EXPECT_EQ(n.view(), View::Status);
    EXPECT_FALSE(n.swipe(Swipe::Left, true));
    EXPECT_TRUE(n.swipe(Swipe::Right, true));
    EXPECT_EQ(n.view(), View::Clock);
}

TEST(ViewNavigator, IgnoresSwipesWhenNotAllowedAndResets) {
    ViewNavigator n;
    EXPECT_FALSE(n.swipe(Swipe::Left, false));
    EXPECT_FALSE(n.reset());
    n.swipe(Swipe::Left, true);
    EXPECT_TRUE(n.reset());
    EXPECT_EQ(n.view(), View::Clock);
}

TEST(DetectSwipe, NeedsEnoughSidewaysTravel) {
    EXPECT_EQ(detect_swipe(-150, 10), Swipe::Left);
    EXPECT_EQ(detect_swipe(80, 0), Swipe::Right);
    EXPECT_EQ(detect_swipe(79, 0), std::nullopt);   // too short: a tap
    EXPECT_EQ(detect_swipe(0, 0), std::nullopt);
}

TEST(DetectSwipe, RejectsVerticalAndDiagonalMovement) {
    EXPECT_EQ(detect_swipe(100, 200), std::nullopt);
    EXPECT_EQ(detect_swipe(-100, -90), std::nullopt);
    EXPECT_EQ(detect_swipe(-150, 100), Swipe::Left);  // 1.5 : 1 still counts
}
