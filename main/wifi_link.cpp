#include "wifi_link.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>

#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#define HAVE_WIFI_SECRETS 1
#else
#define HAVE_WIFI_SECRETS 0
#endif

namespace wifi_link {

namespace {

constexpr const char* kTag = "wifi";
constexpr std::uint32_t kDiagnoseAfterMs = 20000;  // not connected by then: check if the network is visible
constexpr TickType_t kServicePeriod = pdMS_TO_TICKS(250);
constexpr EventBits_t kGotIp = BIT0;

EventGroupHandle_t g_events = nullptr;
SemaphoreHandle_t g_mutex = nullptr;
TaskHandle_t g_service = nullptr;
watch_core::WifiDemand g_demand;  // guarded by g_mutex

std::atomic<bool> g_want_connection{false};  // false = don't auto-reconnect
std::atomic<std::uint32_t> g_radio_on_since{0};
int g_disconnects = 0;
std::atomic<bool> g_radio{false};  // radio currently switched on
esp_netif_t* g_netif = nullptr;

std::uint32_t now_ms() {
    return static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
}

void on_wifi_event(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START && g_want_connection) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(g_events, kGotIp);
        if (g_want_connection) {
            const auto* ev = static_cast<const wifi_event_sta_disconnected_t*>(data);
            if (g_disconnects++ % 10 == 0) {  // don't flood the log while retrying
                ESP_LOGW(kTag, "connect attempt failed, reason %d", ev->reason);
            }
            esp_wifi_connect();  // keep trying while someone needs Wi-Fi
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ESP_LOGI(kTag, "connected after %lu ms (internal RAM free: %u KB)",
                 static_cast<unsigned long>(now_ms() - g_radio_on_since),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
        xEventGroupSetBits(g_events, kGotIp);
    }
}

void init_driver() {
    esp_err_t err = nvs_flash_init();  // Wi-Fi driver needs NVS
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    g_netif = esp_netif_create_default_wifi_sta();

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
    // Mesh networks have several access points with the same name. The default
    // connects to the first one found; we want the strongest (the watch's small
    // antenna in the aluminium case sees only about -75 dBm).
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));
#endif
}

// Not connecting: is our network visible at all? Logs only our SSID.
void diagnose_network() {
#if HAVE_WIFI_SECRETS
    wifi_scan_config_t scan{};
    if (esp_wifi_scan_start(&scan, true) != ESP_OK) {
        return;
    }
    std::uint16_t count = 0;
    esp_wifi_scan_get_ap_num(&count);
    std::uint16_t n = std::min<std::uint16_t>(count, 30);
    // On the heap: 30 records (~3 KB) would overflow the task stack.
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

// Switches the radio to match the demand. Runs every 250 ms, or right away
// after a request/release.
void service_task(void*) {
    bool radio = false;
    bool diagnosed = false;
    bool low_latency = false;  // Wi-Fi power saving off (during conversations)
    for (;;) {
        ulTaskNotifyTake(pdTRUE, kServicePeriod);
        const std::uint32_t now = now_ms();
        bool want = false;
        bool want_low_latency = false;
        xSemaphoreTake(g_mutex, portMAX_DELAY);
        want = g_demand.radio_on(now);
        want_low_latency = g_demand.wanted(watch_core::WifiClient::Assistant);
        xSemaphoreGive(g_mutex);

        if (want && !radio) {
            ESP_LOGI(kTag, "radio on");
            g_disconnects = 0;
            diagnosed = false;
            g_radio_on_since = now;
            g_want_connection = true;
            esp_wifi_start();  // STA_START event -> connect
            esp_wifi_set_max_tx_power(80);  // 20 dBm (0.25 dBm units); only valid once started
            radio = true;
            g_radio = true;
            low_latency = false;  // the driver starts in its default power-save mode
        } else if (!want && radio) {
            g_want_connection = false;
            esp_wifi_disconnect();
            esp_wifi_stop();
            xEventGroupClearBits(g_events, kGotIp);
            radio = false;
            g_radio = false;
            ESP_LOGI(kTag, "radio off");
        } else if (radio && want_low_latency != low_latency) {
            // With modem sleep the router's acknowledgements and our voice data
            // only travel at beacon times (~100 ms): uploads crawl at ~200 ms per
            // send and Nova's voice arrives in lumps. Costs power, so only while talking.
            esp_wifi_set_ps(want_low_latency ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM);
            low_latency = want_low_latency;
            ESP_LOGI(kTag, "power saving %s", low_latency ? "off (conversation)" : "on");
        } else if (radio && !connected() && !diagnosed && now - g_radio_on_since >= kDiagnoseAfterMs) {
            diagnosed = true;
            ESP_LOGW(kTag, "not connected after %lu s (only 2.4 GHz networks work)",
                     static_cast<unsigned long>(kDiagnoseAfterMs / 1000));
            g_want_connection = false;  // pause retries so the scan can run
            esp_wifi_disconnect();
            diagnose_network();
            g_want_connection = true;
            esp_wifi_connect();
        }
    }
}

}  // namespace

bool configured() {
    return HAVE_WIFI_SECRETS != 0;
}

void start() {
    if (!configured()) {
        ESP_LOGW(kTag, "no main/wifi_secrets.h - Wi-Fi disabled");
        return;
    }
    g_events = xEventGroupCreate();
    g_mutex = xSemaphoreCreateMutex();
    init_driver();
    xTaskCreate(service_task, "wifi_link", 4096, nullptr, 3, &g_service);
}

watch_core::WifiStatus status() {
    watch_core::WifiStatus s;
#if HAVE_WIFI_SECRETS
    s.ssid = WIFI_SSID;  // shown on our own screen only, never logged here
    if (!g_radio) {
        s.state = watch_core::WifiState::Off;
        return s;
    }
    if (!connected()) {
        s.state = watch_core::WifiState::Connecting;
        return s;
    }
    s.state = watch_core::WifiState::Connected;
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        s.rssi_dbm = ap.rssi;
    }
    esp_netif_ip_info_t ip{};
    if (g_netif != nullptr && esp_netif_get_ip_info(g_netif, &ip) == ESP_OK) {
        char text[16];
        esp_ip4addr_ntoa(&ip.ip, text, sizeof(text));
        s.ip = text;
    }
#endif
    return s;
}

void request(watch_core::WifiClient client) {
    if (g_mutex == nullptr) {
        return;  // no credentials
    }
    xSemaphoreTake(g_mutex, portMAX_DELAY);
    g_demand.request(client);
    xSemaphoreGive(g_mutex);
    xTaskNotifyGive(g_service);
}

void release(watch_core::WifiClient client) {
    if (g_mutex == nullptr) {
        return;
    }
    xSemaphoreTake(g_mutex, portMAX_DELAY);
    g_demand.release(client, now_ms());
    xSemaphoreGive(g_mutex);
    xTaskNotifyGive(g_service);
}

bool connected() {
    return g_events != nullptr && (xEventGroupGetBits(g_events) & kGotIp) != 0;
}

bool wait_connected(TickType_t timeout) {
    if (g_events == nullptr) {
        return false;
    }
    return (xEventGroupWaitBits(g_events, kGotIp, pdFALSE, pdTRUE, timeout) & kGotIp) != 0;
}

}  // namespace wifi_link
