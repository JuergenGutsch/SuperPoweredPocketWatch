#include "watch_core/axp2101_regs.hpp"

namespace watch_core::axp2101 {

namespace {
constexpr std::uint8_t kOffLevelShift = 2;
constexpr std::uint8_t kOffLevelMask = 0b11 << kOffLevelShift;
}  // namespace

std::optional<std::uint8_t> with_power_off_hold(std::uint8_t reg27, int seconds) {
    if (seconds < 4 || seconds > 10 || seconds % 2 != 0) {
        return std::nullopt;
    }
    const auto code = static_cast<std::uint8_t>((seconds - 4) / 2);  // 4->0, 6->1, 8->2, 10->3
    return static_cast<std::uint8_t>((reg27 & ~kOffLevelMask) | (code << kOffLevelShift));
}

int power_off_hold_seconds(std::uint8_t reg27) {
    return 4 + 2 * ((reg27 & kOffLevelMask) >> kOffLevelShift);
}

}  // namespace watch_core::axp2101
