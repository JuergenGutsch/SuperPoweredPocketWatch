#include "watch_core/device_status.hpp"

#include <cstdio>

namespace watch_core {

PowerStatus decode_power(std::uint8_t status1, std::uint8_t status2, std::uint8_t percent, std::uint8_t vbat_high,
                         std::uint8_t vbat_low) {
    PowerStatus p;
    p.valid = true;
    p.usb = (status1 & 0x20) != 0;      // b5: VBUS good
    p.battery = (status1 & 0x08) != 0;  // b3: battery present
    if (!p.battery) {
        return p;
    }
    const int direction = (status2 >> 5) & 0x03;  // 1 charge, 2 discharge
    const int phase = status2 & 0x07;             // 4 = charge done
    if (direction == 1) {
        p.charge = ChargeState::Charging;
    } else if (direction == 2) {
        p.charge = ChargeState::Discharging;
    } else if (p.usb && phase == 4) {
        p.charge = ChargeState::Full;
    }
    if (percent <= 100) {
        p.percent = percent;
    }
    const int mv = ((vbat_high & 0x3F) << 8) | vbat_low;
    if (mv > 0) {
        p.millivolts = mv;
    }
    return p;
}

const char* signal_quality(int rssi_dbm) {
    if (rssi_dbm >= -60) {
        return "good";
    }
    return rssi_dbm >= -70 ? "fair" : "weak";
}

namespace {

const char* charge_words(ChargeState c) {
    switch (c) {
        case ChargeState::Charging: return "Charging";
        case ChargeState::Full: return "Fully charged";
        case ChargeState::Discharging: return "On battery";
        case ChargeState::Idle: return "Not charging";
    }
    return "";
}

}  // namespace

StatusText status_text(const PowerStatus& power, const WifiStatus& wifi) {
    StatusText t;
    char buf[64];

    if (!power.valid) {
        t.battery = "Battery ?";
        t.usb = "USB ?";
    } else {
        t.usb = power.usb ? "USB connected" : "USB not connected";
        if (!power.battery) {
            t.battery = "No battery";
        } else {
            if (power.percent >= 0) {
                std::snprintf(buf, sizeof(buf), "%d %%", power.percent);
                t.battery = buf;
            } else {
                t.battery = "Battery";
            }
            t.battery_detail = charge_words(power.charge);
            if (power.millivolts > 0) {
                std::snprintf(buf, sizeof(buf), " - %d.%02d V", power.millivolts / 1000,
                              (power.millivolts % 1000) / 10);
                t.battery_detail += buf;
            }
        }
    }

    switch (wifi.state) {
        case WifiState::NotConfigured:
            t.wifi = "Wi-Fi not set up";
            break;
        case WifiState::Off:
            t.wifi = "Wi-Fi off";
            break;
        case WifiState::Connecting:
            t.wifi = "Connecting...";
            t.wifi_detail = wifi.ssid;
            break;
        case WifiState::Connected:
            t.wifi = wifi.ssid;
            if (wifi.rssi_dbm != 0) {
                std::snprintf(buf, sizeof(buf), "%d dBm (%s)", wifi.rssi_dbm, signal_quality(wifi.rssi_dbm));
                t.wifi_detail = buf;
            }
            if (!wifi.ip.empty()) {
                t.wifi_detail += t.wifi_detail.empty() ? "" : "\n";
                t.wifi_detail += wifi.ip;
            }
            break;
    }
    return t;
}

}  // namespace watch_core
