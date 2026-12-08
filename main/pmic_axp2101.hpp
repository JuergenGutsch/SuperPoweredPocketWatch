#pragma once

// Minimal access to the AXP2101 power-management chip (I2C 0x34): PWR key
// behaviour and battery/USB status. We deliberately change only the power-key
// timing (and switch on the battery voltage measurement); rails and charging
// stay as the board/bootloader configured them.

#include <cstdint>
#include <optional>

#include "driver/i2c_master.h"
#include "watch_core/device_status.hpp"

class Axp2101 {
public:
    bool begin(i2c_master_bus_handle_t bus);

    // Logs power-on/off reasons and the current PWR key configuration.
    void log_status();

    // Holding PWR this long powers the board off in hardware (4/6/8/10 s).
    // Our firmware uses a 4 s hold for pocket mode, so this must be longer.
    bool set_hard_power_off_hold(int seconds);

    // Switches on the battery voltage ADC (a measurement only).
    void enable_battery_measurement();

    // USB, battery and charging state; `valid` is false if the chip did not answer.
    watch_core::PowerStatus read_power();

private:
    std::optional<std::uint8_t> read(std::uint8_t reg);
    bool write(std::uint8_t reg, std::uint8_t value);

    i2c_master_dev_handle_t dev_ = nullptr;
};
