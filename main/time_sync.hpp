#pragma once

// Background time sync: asks wifi_link for Wi-Fi, sets the system clock via
// SNTP, then gives Wi-Fi back (the radio goes off when nobody else needs
// it). Repeats every 6 hours (10 minutes after a failure).
// Needs wifi_link::start() first; without Wi-Fi credentials it does nothing.

namespace time_sync {

// Starts the background task. Call once.
void start();

}  // namespace time_sync
