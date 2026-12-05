#include "time_sync.hpp"

#include <sys/time.h>

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"  // must come before other freertos/ headers
#include "freertos/task.h"
#include "watch_core/civil_time.hpp"
#include "wifi_link.hpp"

namespace time_sync {

namespace {

constexpr const char* kTag = "time_sync";
constexpr const char* kNtpServer = "pool.ntp.org";
constexpr TickType_t kConnectTimeout = pdMS_TO_TICKS(30'000);
constexpr int kSntpTimeoutMs = 20'000;
constexpr TickType_t kResyncInterval = pdMS_TO_TICKS(6 * 60 * 60 * 1000);  // every 6 hours
constexpr TickType_t kRetryInterval = pdMS_TO_TICKS(10 * 60 * 1000);       // after a failure

bool sync_once() {
    wifi_link::request(watch_core::WifiClient::TimeSync);
    bool synced = false;
    if (wifi_link::wait_connected(kConnectTimeout)) {
        esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(kNtpServer);
        esp_netif_sntp_init(&cfg);
        synced = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(kSntpTimeoutMs)) == ESP_OK;
        esp_netif_sntp_deinit();
        if (!synced) {
            ESP_LOGW(kTag, "SNTP did not answer");
        }
    } else {
        ESP_LOGW(kTag, "no Wi-Fi connection");
    }
    wifi_link::release(watch_core::WifiClient::TimeSync);

    if (synced) {
        timeval tv{};
        gettimeofday(&tv, nullptr);
        const auto utc = watch_core::from_unix_seconds(tv.tv_sec);
        ESP_LOGI(kTag, "time synced: %04d-%02d-%02d %02d:%02d:%02d UTC", utc.year, utc.month, utc.day, utc.hour,
                 utc.minute, utc.second);
    }
    return synced;
}

void task(void*) {
    while (true) {
        const bool ok = sync_once();
        vTaskDelay(ok ? kResyncInterval : kRetryInterval);
    }
}

}  // namespace

void start() {
    if (!wifi_link::configured()) {
        ESP_LOGW(kTag, "no Wi-Fi credentials - time sync disabled");
        return;
    }
    xTaskCreate(task, "time_sync", 4096, nullptr, 3, nullptr);
}

}  // namespace time_sync
