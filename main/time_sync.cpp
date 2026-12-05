#include "time_sync.hpp"

#include <sys/time.h>

#include <algorithm>
#include <cstring>
#include <memory>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"  // must come before other freertos/ headers
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "watch_core/civil_time.hpp"

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#define HAVE_WIFI_SECRETS 1
#else
#define HAVE_WIFI_SECRETS 0
#endif

namespace time_sync {

namespace {

constexpr const char* kTag = "time_sync";
constexpr const char* kNtpServer = "pool.ntp.org";
constexpr TickType_t kConnectTimeout = pdMS_TO_TICKS(30'000);
constexpr int kSntpTimeoutMs = 20'000;
constexpr TickType_t kResyncInterval = pdMS_TO_TICKS(6 * 60 * 60 * 1000);  // every 6 hours
constexpr TickType_t kRetryInterval = pdMS_TO_TICKS(10 * 60 * 1000);       // after a failure
constexpr EventBits_t kGotIp = BIT0;

EventGroupHandle_t g_events = nullptr;
volatile bool g_want_connection = false;

int g_disconnects = 0;

void on_wifi_event(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START && g_want_connection) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED && g_want_connection) {
        const auto* ev = static_cast<const wifi_event_sta_disconnected_t*>(data);
        if (g_disconnects++ % 10 == 0) {  // don't flood the log while retrying
            ESP_LOGW(kTag, "connect attempt failed, reason %d", ev->reason);
        }
        esp_wifi_connect();  // keep retrying until the connect timeout
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(g_events, kGotIp);
    }
}

bool init_wifi() {
    esp_err_t err = nvs_flash_init();  // Wi-Fi driver needs NVS
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, nullptr));

#if HAVE_WIFI_SECRETS
    wifi_config_t wc{};
    std::strncpy(reinterpret_cast<char*>(wc.sta.ssid), WIFI_SSID, sizeof(wc.sta.ssid));
    std::strncpy(reinterpret_cast<char*>(wc.sta.password), WIFI_PASSWORD, sizeof(wc.sta.password));
    wc.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;  // WPA2 or better
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
#endif
    return true;
}

// After a failed connect: is our network visible at all? Logs only our SSID.
void diagnose_network() {
#if HAVE_WIFI_SECRETS
    wifi_scan_config_t scan{};
    if (esp_wifi_scan_start(&scan, true) != ESP_OK) {
        return;
    }
    std::uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);
    std::uint16_t n = std::min<std::uint16_t>(count, 30);
    // On the heap: 30 records (~3 KB) would overflow this task's stack.
    auto records = std::make_unique<wifi_ap_record_t[]>(n == 0 ? 1 : n);
    esp_wifi_scan_get_ap_records(&n, records.get());
    bool found = false;
    for (std::uint16_t i = 0; i < n; ++i) {
        if (std::strcmp(reinterpret_cast<const char*>(records[i].ssid), WIFI_SSID) == 0) {
            ESP_LOGI(kTag, "network visible: channel %d, RSSI %d dBm, authmode %d", records[i].primary,
                     records[i].rssi, records[i].authmode);
            found = true;
        }
    }
    if (!found) {
        ESP_LOGW(kTag, "network not visible among %u 2.4 GHz networks (wrong SSID, or 5 GHz only?)", count);
    }
#endif
}

bool sync_once() {
    g_disconnects = 0;
    xEventGroupClearBits(g_events, kGotIp);
    g_want_connection = true;
    ESP_ERROR_CHECK(esp_wifi_start());

    bool synced = false;
    const EventBits_t bits = xEventGroupWaitBits(g_events, kGotIp, pdFALSE, pdTRUE, kConnectTimeout);
    if (bits & kGotIp) {
        esp_sntp_config_t cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG(kNtpServer);
        esp_netif_sntp_init(&cfg);
        synced = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(kSntpTimeoutMs)) == ESP_OK;
        esp_netif_sntp_deinit();
        if (!synced) {
            ESP_LOGW(kTag, "SNTP did not answer");
        }
    } else {
        ESP_LOGW(kTag, "Wi-Fi connect timed out (only 2.4 GHz networks work)");
        g_want_connection = false;
        esp_wifi_disconnect();
        diagnose_network();
    }

    g_want_connection = false;
    esp_wifi_disconnect();
    esp_wifi_stop();  // radio off until the next sync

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
    init_wifi();
    while (true) {
        const bool ok = sync_once();
        vTaskDelay(ok ? kResyncInterval : kRetryInterval);
    }
}

}  // namespace

bool configured() {
    return HAVE_WIFI_SECRETS != 0;
}

void start() {
    if (!configured()) {
        ESP_LOGW(kTag, "no main/wifi_secrets.h - Wi-Fi time sync disabled");
        return;
    }
    g_events = xEventGroupCreate();
    xTaskCreate(task, "time_sync", 6144, nullptr, 3, nullptr);
}

}  // namespace time_sync
