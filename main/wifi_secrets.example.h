// Copy to main/wifi_secrets.h (git-ignored) and fill in your network.
// Without that file the firmware builds fine but skips Wi-Fi time sync.
// The ESP32-S3 only supports 2.4 GHz networks.
#pragma once

#define WIFI_SSID "your-network-name"
#define WIFI_PASSWORD "your-password"
