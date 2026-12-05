#include "watch_core/wifi_demand.hpp"

namespace watch_core {

void WifiDemand::request(WifiClient client) {
    users_ |= bit(client);
}

void WifiDemand::release(WifiClient client, std::uint32_t now_ms) {
    if ((users_ & bit(client)) == 0) {
        return;  // wasn't requested: nothing changes (and the linger isn't extended)
    }
    users_ &= ~bit(client);
    if (users_ == 0) {
        lingering_ = true;
        last_release_ = now_ms;
    }
}

bool WifiDemand::radio_on(std::uint32_t now_ms) const {
    if (users_ != 0) {
        return true;
    }
    return lingering_ && now_ms - last_release_ < linger_ms_;  // unsigned: wrap-safe
}

}  // namespace watch_core
