#include "pmic_axp2101.hpp"

#include "esp_log.h"
#include "watch_core/axp2101_regs.hpp"

namespace axp = watch_core::axp2101;

namespace {
constexpr const char* kTag = "axp2101";
constexpr int kTimeoutMs = 100;
}  // namespace

bool Axp2101::begin(i2c_master_bus_handle_t bus) {
    i2c_device_config_t cfg{};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address = axp::kAddress;
    cfg.scl_speed_hz = 400000;
    if (bus == nullptr || i2c_master_bus_add_device(bus, &cfg, &dev_) != ESP_OK) {
        ESP_LOGW(kTag, "not available");
        dev_ = nullptr;
        return false;
    }
    return true;
}

std::optional<std::uint8_t> Axp2101::read(std::uint8_t reg) {
    std::uint8_t value = 0;
    if (dev_ == nullptr || i2c_master_transmit_receive(dev_, &reg, 1, &value, 1, kTimeoutMs) != ESP_OK) {
        return std::nullopt;
    }
    return value;
}

bool Axp2101::write(std::uint8_t reg, std::uint8_t value) {
    const std::uint8_t buf[2] = {reg, value};
    return dev_ != nullptr && i2c_master_transmit(dev_, buf, sizeof buf, kTimeoutMs) == ESP_OK;
}

void Axp2101::log_status() {
    const auto on = read(axp::kRegPowerOnSource);
    const auto off = read(axp::kRegPowerOffSource);
    const auto en = read(axp::kRegPowerOffEnable);
    const auto timing = read(axp::kRegKeyTiming);
    if (!on || !off || !en || !timing) {
        ESP_LOGW(kTag, "status read failed");
        return;
    }
    // 0x20: b0 PWR key, b2 USB plugged in, b4 battery inserted, ...
    // 0x21: b0 PWR held too long, b1 software, b3 low voltage, ...
    ESP_LOGI(kTag, "power-on source 0x%02X, last power-off source 0x%02X", *on, *off);
    ESP_LOGI(kTag, "PWR hold-to-off %s after %d s (0x22=0x%02X, 0x27=0x%02X)", (*en & 0x02) ? "enabled" : "disabled",
             axp::power_off_hold_seconds(*timing), *en, *timing);
}

bool Axp2101::set_hard_power_off_hold(int seconds) {
    const auto timing = read(axp::kRegKeyTiming);
    if (!timing) {
        return false;
    }
    const auto wanted = axp::with_power_off_hold(*timing, seconds);
    if (!wanted) {
        return false;
    }
    if (*wanted == *timing) {
        return true;
    }
    const bool ok = write(axp::kRegKeyTiming, *wanted);
    ESP_LOGI(kTag, "PWR hold-to-off time %d s -> %d s%s", axp::power_off_hold_seconds(*timing), seconds,
             ok ? "" : " FAILED");
    return ok;
}

void Axp2101::enable_battery_measurement() {
    constexpr std::uint8_t kRegAdcEnable = 0x30;  // b0: battery voltage
    const auto enabled = read(kRegAdcEnable);
    if (enabled && (*enabled & 0x01) == 0) {
        write(kRegAdcEnable, static_cast<std::uint8_t>(*enabled | 0x01));
    }
}

watch_core::PowerStatus Axp2101::read_power() {
    const auto status1 = read(0x00);
    const auto status2 = read(0x01);
    const auto percent = read(0xA4);
    const auto vbat_high = read(0x34);
    const auto vbat_low = read(0x35);
    if (!status1 || !status2 || !percent || !vbat_high || !vbat_low) {
        return {};
    }
    return watch_core::decode_power(*status1, *status2, *percent, *vbat_high, *vbat_low);
}
