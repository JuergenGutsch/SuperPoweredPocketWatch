#pragma once

// Minimal access to the AXP2101 power-management chip (I2C 0x34) for the PWR
// key behaviour. We deliberately touch only the power-key timing; rails and
// charging stay as the board/bootloader configured them.

#include <cstdint>
#include <optional>

#include "driver/i2c_master.h"

class Axp2101 {
public:
    bool begin(i2c_master_bus_handle_t bus);

    // Logs power-on/off reasons and the current PWR key configuration.
    void log_status();

    // Holding PWR this long powers the board off in hardware (4/6/8/10 s).
    // Our firmware uses a 4 s hold for pocket mode, so this must be longer.
    bool set_hard_power_off_hold(int seconds);

private:
    std::optional<std::uint8_t> read(std::uint8_t reg);
    bool write(std::uint8_t reg, std::uint8_t value);

    i2c_master_dev_handle_t dev_ = nullptr;
};
