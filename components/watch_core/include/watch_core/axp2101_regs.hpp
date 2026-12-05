#pragma once

// Bit fields of the AXP2101 power-management chip that we change.
// Source: AXP2101 datasheet §6.13.2 (see docs/device.md).

#include <cstdint>
#include <optional>

namespace watch_core::axp2101 {

inline constexpr std::uint8_t kAddress = 0x34;
inline constexpr std::uint8_t kRegPowerOnSource = 0x20;   // why it powered on
inline constexpr std::uint8_t kRegPowerOffSource = 0x21;  // why it powered off last time
inline constexpr std::uint8_t kRegPowerOffEnable = 0x22;  // b1: PWRON held > OFFLEVEL powers off
inline constexpr std::uint8_t kRegKeyTiming = 0x27;       // [5:4] IRQLEVEL, [3:2] OFFLEVEL, [1:0] ONLEVEL

// Returns `reg27` with OFFLEVEL (hold-to-power-off time) set to 4, 6, 8 or
// 10 seconds, other bits unchanged; nullopt for any other value.
std::optional<std::uint8_t> with_power_off_hold(std::uint8_t reg27, int seconds);

// Hold-to-power-off time encoded in `reg27`, in seconds (4/6/8/10).
int power_off_hold_seconds(std::uint8_t reg27);

}  // namespace watch_core::axp2101
