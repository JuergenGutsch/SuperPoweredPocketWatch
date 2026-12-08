#pragma once

// Decides when the Wi-Fi radio should be on (pure logic, host-tested).
//
// Several parts of the firmware need the network now and then (time sync,
// Nova). Each one calls request() when it needs Wi-Fi and release() when it
// is done -- like a reference count, but per client so a double request or
// release can't unbalance it. The radio stays on while anyone needs it, plus
// a short linger time, so a quick follow-up doesn't have to reconnect.
//
// Times are milliseconds from a monotonic 32-bit clock (wrap-safe).

#include <cstdint>

namespace watch_core {

enum class WifiClient : std::uint8_t { TimeSync = 0, Assistant = 1, StatusView = 2 };

class WifiDemand {
public:
    explicit WifiDemand(std::uint32_t linger_ms = 30000) : linger_ms_(linger_ms) {}

    void request(WifiClient client);
    void release(WifiClient client, std::uint32_t now_ms);

    bool wanted(WifiClient client) const { return (users_ & bit(client)) != 0; }

    // Should the radio be on right now?
    bool radio_on(std::uint32_t now_ms) const;

private:
    static std::uint32_t bit(WifiClient c) { return 1u << static_cast<unsigned>(c); }

    std::uint32_t linger_ms_;
    std::uint32_t users_ = 0;
    bool lingering_ = false;
    std::uint32_t last_release_ = 0;
};

}  // namespace watch_core
