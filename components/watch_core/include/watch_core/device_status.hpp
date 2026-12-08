#pragma once

// What the status view shows: power (decoded from AXP2101 registers) and
// Wi-Fi, plus the wording. Pure logic, host-tested.

#include <cstdint>
#include <string>

namespace watch_core {

enum class ChargeState : std::uint8_t { Idle, Charging, Full, Discharging };

struct PowerStatus {
    bool valid = false;  // false: the power chip could not be read
    bool usb = false;    // USB power present
    bool battery = false;
    ChargeState charge = ChargeState::Idle;
    int percent = -1;     // fuel gauge, 0..100; -1 unknown
    int millivolts = -1;  // battery voltage; -1 unknown
};

// AXP2101 registers: 0x00 (status1), 0x01 (status2), 0xA4 (battery percent),
// 0x34/0x35 (battery voltage).
PowerStatus decode_power(std::uint8_t status1, std::uint8_t status2, std::uint8_t percent, std::uint8_t vbat_high,
                         std::uint8_t vbat_low);

enum class WifiState : std::uint8_t { NotConfigured, Off, Connecting, Connected };

struct WifiStatus {
    WifiState state = WifiState::NotConfigured;
    std::string ssid;
    int rssi_dbm = 0;  // 0 = unknown
    std::string ip;
};

// "good" (-60 dBm or better), "fair" (-70 or better), "weak".
const char* signal_quality(int rssi_dbm);

struct StatusText {
    std::string battery;         // "87 %", "No battery"
    std::string battery_detail;  // "Charging - 4.02 V"
    std::string usb;             // "USB connected"
    std::string wifi;            // network name or state
    std::string wifi_detail;     // signal and IP address
};

StatusText status_text(const PowerStatus& power, const WifiStatus& wifi);

}  // namespace watch_core
