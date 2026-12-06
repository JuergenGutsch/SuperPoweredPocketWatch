#include "deepgram_agent.hpp"

#include <cstring>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "lwip/sockets.h"

#if __has_include("ai_secrets.h")
#include "ai_secrets.h"
#define HAVE_AI_SECRETS 1
#else
#define HAVE_AI_SECRETS 0
#endif

namespace dg = watch_core::deepgram;

namespace {
constexpr const char* kTag = "deepgram";
constexpr const char* kUri = "wss://agent.deepgram.com/v1/agent/converse";
constexpr std::uint8_t kOpContinuation = 0x0;
constexpr std::uint8_t kOpText = 0x1;
constexpr std::uint8_t kOpBinary = 0x2;
constexpr std::size_t kMaxTextMessage = 16 * 1024;

unsigned internal_kb() {
    return static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
}

// The WebSocket library has no TCP_NODELAY option. Without it small packets
// wait for the previous one to be acknowledged (Nagle + delayed ACK): ~150 ms
// per microphone chunk, less than real time. So find our TLS connection (the
// only open TCP socket to port 443) and switch the delay off.
void disable_nagle_on_tls_socket() {
    int fixed = 0;
    for (int fd = LWIP_SOCKET_OFFSET; fd < LWIP_SOCKET_OFFSET + CONFIG_LWIP_MAX_SOCKETS; ++fd) {
        sockaddr_storage peer{};
        socklen_t len = sizeof(peer);
        if (lwip_getpeername(fd, reinterpret_cast<sockaddr*>(&peer), &len) != 0) {
            continue;
        }
        // sin_port and sin6_port are at the same offset
        const auto port = ntohs(reinterpret_cast<sockaddr_in*>(&peer)->sin_port);
        if (port != 443) {
            continue;
        }
        const int on = 1;
        if (lwip_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on)) == 0) {
            ++fixed;
        }
    }
    ESP_LOGI(kTag, "TCP_NODELAY set on %d socket(s)", fixed);
}
}  // namespace

bool DeepgramAgent::configured() {
    return HAVE_AI_SECRETS != 0;
}

bool DeepgramAgent::connect(const dg::AgentConfig& config, Listener& listener) {
#if HAVE_AI_SECRETS
    close();
    listener_ = &listener;
    settings_ = dg::settings_json(config);
    headers_ = std::string("Authorization: Token ") + DEEPGRAM_API_KEY + "\r\n";
    ready_ = false;
    text_.clear();
    have_odd_byte_ = false;

    esp_websocket_client_config_t cfg{};
    cfg.uri = kUri;
    cfg.headers = headers_.c_str();
    cfg.crt_bundle_attach = esp_crt_bundle_attach;  // verify Deepgram's certificate
    cfg.disable_auto_reconnect = true;              // a new conversation = a new connection
    cfg.buffer_size = 4096;
    cfg.task_stack = 6144;
    cfg.task_prio = 5;                              // below the audio tasks (7, 8)
    cfg.task_core_id_set = true;
    cfg.task_core_id = 1;                           // core 0 is busy with mic feed + LVGL + Wi-Fi
    cfg.network_timeout_ms = 10000;
    cfg.user_context = this;

    ESP_LOGI(kTag, "connecting (internal RAM free: %u KB)", internal_kb());
    client_ = esp_websocket_client_init(&cfg);
    if (client_ == nullptr) {
        ESP_LOGE(kTag, "init failed");
        return false;
    }
    esp_websocket_register_events(client_, WEBSOCKET_EVENT_ANY, on_event, this);
    if (esp_websocket_client_start(client_) != ESP_OK) {
        ESP_LOGE(kTag, "start failed");
        esp_websocket_client_destroy(client_);
        client_ = nullptr;
        return false;
    }
    return true;
#else
    (void)config;
    (void)listener;
    return false;
#endif
}

void DeepgramAgent::close() {
    if (client_ == nullptr) {
        return;
    }
    ready_ = false;
    // A send may be in progress in the upload task; it ends within its 8 s timeout.
    for (int waited = 0; senders_.load() > 0 && waited < 9000; waited += 10) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (esp_websocket_client_is_connected(client_)) {
        esp_websocket_client_close(client_, pdMS_TO_TICKS(2000));
    }
    esp_websocket_client_destroy(client_);  // also stops its task
    client_ = nullptr;
    headers_.assign(headers_.size(), '\0');  // don't leave the key lying around
    headers_.clear();
    ESP_LOGI(kTag, "closed (internal RAM free: %u KB)", internal_kb());
}

// 8 s: a short Wi-Fi hiccup (weak signal) must not tear the connection down.
bool DeepgramAgent::send_audio(std::span<const std::int16_t> samples) {
    // close() destroys the client from another task. Announce the send first, then
    // check ready_: close() clears ready_ and waits until no send is running.
    senders_.fetch_add(1);
    bool ok = false;
    if (ready_ && client_ != nullptr) {
        const int bytes = static_cast<int>(samples.size_bytes());
        ok = esp_websocket_client_send_bin(client_, reinterpret_cast<const char*>(samples.data()), bytes,
                                           pdMS_TO_TICKS(8000)) == bytes;
    }
    senders_.fetch_sub(1);
    return ok;
}

bool DeepgramAgent::send_text(const std::string& json) {
    if (client_ == nullptr || !esp_websocket_client_is_connected(client_)) {
        return false;
    }
    const int len = static_cast<int>(json.size());
    return esp_websocket_client_send_text(client_, json.data(), len, pdMS_TO_TICKS(1000)) == len;
}

void DeepgramAgent::on_event(void* arg, esp_event_base_t, int32_t id, void* data) {
    auto* self = static_cast<DeepgramAgent*>(arg);
    const auto* ev = static_cast<const esp_websocket_event_data_t*>(data);
    switch (id) {
        case WEBSOCKET_EVENT_CONNECTED:
            ESP_LOGI(kTag, "connected (internal RAM free: %u KB)", internal_kb());
            disable_nagle_on_tls_socket();
            break;
        case WEBSOCKET_EVENT_DATA:
            self->handle_data(*ev);
            break;
        case WEBSOCKET_EVENT_ERROR:
            ESP_LOGW(kTag, "error: type %d, HTTP status %d, tls 0x%x, errno %d",
                     static_cast<int>(ev->error_handle.error_type), ev->error_handle.esp_ws_handshake_status_code,
                     static_cast<unsigned>(ev->error_handle.esp_tls_last_esp_err),
                     ev->error_handle.esp_transport_sock_errno);
            break;
        case WEBSOCKET_EVENT_DISCONNECTED:
        case WEBSOCKET_EVENT_CLOSED:
            ESP_LOGI(kTag, "%s", id == WEBSOCKET_EVENT_CLOSED ? "closed by server" : "disconnected");
            self->ready_ = false;
            if (self->listener_ != nullptr) {
                self->listener_->on_agent_closed();
            }
            break;
        default:
            break;
    }
}

void DeepgramAgent::handle_data(const esp_websocket_event_data_t& ev) {
    // A message bigger than the buffer arrives in several events; only the
    // first carries the real opcode.
    if (ev.payload_offset == 0 && ev.op_code != kOpContinuation) {
        frame_opcode_ = ev.op_code;
        if (frame_opcode_ == kOpText) {
            text_.clear();
        }
    }
    if (ev.data_len <= 0) {
        return;
    }
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(ev.data_ptr);
    std::size_t len = static_cast<std::size_t>(ev.data_len);

    if (frame_opcode_ == kOpBinary) {
        // 16-bit samples; a chunk may end in the middle of one.
        std::int16_t buf[256];
        std::size_t n = 0;
        std::size_t i = 0;
        if (have_odd_byte_) {
            buf[n++] = static_cast<std::int16_t>(odd_byte_ | (bytes[0] << 8));
            have_odd_byte_ = false;
            i = 1;
        }
        for (; i + 1 < len; i += 2) {
            buf[n++] = static_cast<std::int16_t>(bytes[i] | (bytes[i + 1] << 8));
            if (n == std::size(buf)) {
                listener_->on_agent_audio({buf, n});
                n = 0;
            }
        }
        if (i < len) {
            odd_byte_ = bytes[i];
            have_odd_byte_ = true;
        }
        if (n > 0) {
            listener_->on_agent_audio({buf, n});
        }
        return;
    }

    if (frame_opcode_ != kOpText) {
        return;  // ping/pong/close
    }
    if (text_.size() + len <= kMaxTextMessage) {
        text_.append(ev.data_ptr, len);
    }
    const bool complete = ev.payload_offset + ev.data_len >= ev.payload_len;
    if (!complete) {
        return;
    }
    const auto msg = dg::parse_server_message(text_);
    switch (msg.type) {
        case dg::MessageType::Welcome:
            ESP_LOGI(kTag, "welcome; sending settings");
            send_text(settings_);
            break;
        case dg::MessageType::SettingsApplied:
            ESP_LOGI(kTag, "settings applied (internal RAM free: %u KB)", internal_kb());
            ready_ = true;
            listener_->on_agent_ready();
            break;
        case dg::MessageType::Error:
            ESP_LOGE(kTag, "server error %s: %s", msg.code.c_str(), msg.description.c_str());
            break;
        case dg::MessageType::Warning:
            ESP_LOGW(kTag, "server warning %s: %s", msg.code.c_str(), msg.description.c_str());
            break;
        case dg::MessageType::Invalid:
            ESP_LOGW(kTag, "unreadable message (%u bytes)", static_cast<unsigned>(text_.size()));
            break;
        default:
            break;
    }
    if (msg.type != dg::MessageType::Invalid) {
        listener_->on_agent_message(msg);
    }
}
