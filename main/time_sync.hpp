#pragma once

// Background Wi-Fi time sync: connects, sets the system clock via SNTP, then
// turns Wi-Fi off again to save power. Repeats periodically.
// Credentials come from main/wifi_secrets.h (git-ignored); without that file
// time sync is disabled.

namespace time_sync {

// Starts the background task. Call once.
void start();

// True if Wi-Fi credentials were compiled in.
bool configured();

}  // namespace time_sync
