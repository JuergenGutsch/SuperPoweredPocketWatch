#pragma once

// Wi-Fi on demand: the only place that switches the radio on and off.
//
// Parts of the firmware that need the network call request() and, when
// done, release(). The radio is on while anyone needs it plus 30 s
// (watch_core::WifiDemand), and off otherwise to save power.
// Credentials come from main/wifi_secrets.h (git-ignored); without that
// file Wi-Fi stays off and wait_connected() always returns false.
//
// All functions are thread-safe.

#include "freertos/FreeRTOS.h"
#include "watch_core/device_status.hpp"
#include "watch_core/wifi_demand.hpp"

namespace wifi_link {

// True if Wi-Fi credentials were compiled in.
bool configured();

// Initialises the Wi-Fi driver (radio stays off) and starts the service task.
// Call once, before anything calls request().
void start();

void request(watch_core::WifiClient client);
void release(watch_core::WifiClient client);

// Connected with an IP address right now?
bool connected();

// Radio state, network name, signal and IP address for the status view.
watch_core::WifiStatus status();

// Waits up to `timeout` for a connection. True if connected.
bool wait_connected(TickType_t timeout);

}  // namespace wifi_link
