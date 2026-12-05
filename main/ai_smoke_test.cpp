#include "ai_smoke_test.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "deepgram_agent.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"
#include "nova_persona.hpp"
#include "wifi_link.hpp"

namespace ai_smoke_test {

namespace {

constexpr const char* kTag = "ai_test";
constexpr std::size_t kBufferBytes = 16000 * 2 * 30;  // 30 s of 16 kHz audio, in PSRAM
constexpr TickType_t kMaxWait = pdMS_TO_TICKS(30000);

class Test : public DeepgramAgent::Listener {
public:
    void on_agent_ready() override { ready = true; }
    void on_agent_message(const watch_core::deepgram::ServerMessage& m) override {
        using watch_core::deepgram::MessageType;
        if (m.type == MessageType::ConversationText) {
            ESP_LOGI(kTag, "%s: %s", m.role == "user" ? "you" : "Nova", m.content.c_str());
        } else if (m.type == MessageType::AgentAudioDone) {
            audio_done = true;
        } else if (m.type == MessageType::Error) {
            failed = true;
        } else {
            ESP_LOGI(kTag, "event %s", m.type_name.c_str());
        }
    }
    void on_agent_audio(std::span<const std::int16_t> s) override {
        if (first_audio_ms == 0) {
            first_audio_ms = xTaskGetTickCount();
        }
        const std::size_t sent = xStreamBufferSend(buffer, s.data(), s.size_bytes(), 0);
        dropped += s.size_bytes() - sent;
        for (const std::int16_t v : s) {
            const int a = v < 0 ? -v : v;
            peak = a > peak ? a : peak;
            sum_sq += static_cast<double>(v) * v;
        }
        received += s.size_bytes();
    }
    void on_agent_closed() override { closed = true; }

    StreamBufferHandle_t buffer = nullptr;
    std::atomic<bool> ready{false}, audio_done{false}, closed{false}, failed{false};
    std::atomic<std::size_t> dropped{0}, received{0};
    std::atomic<TickType_t> first_audio_ms{0};
    int peak = 0;
    double sum_sq = 0.0;
};

Audio* g_audio = nullptr;

void task(void*) {
    vTaskDelay(pdMS_TO_TICKS(8000));  // let boot and time sync settle
    static Test t;
    auto* storage = static_cast<std::uint8_t*>(heap_caps_malloc(kBufferBytes + 1, MALLOC_CAP_SPIRAM));
    static StaticStreamBuffer_t sb;
    t.buffer = xStreamBufferCreateStatic(kBufferBytes, 2, storage, &sb);

    wifi_link::request(watch_core::WifiClient::Assistant);
    DeepgramAgent agent;
    const TickType_t start = xTaskGetTickCount();
    if (!wifi_link::wait_connected(pdMS_TO_TICKS(20000)) || !agent.connect(nova_agent_config(), t)) {
        ESP_LOGE(kTag, "no Wi-Fi or connect failed");
    } else {
        while (!t.ready && !t.closed && xTaskGetTickCount() - start < kMaxWait) {
            vTaskDelay(pdMS_TO_TICKS(50));
        }
        if (t.ready) {
            ESP_LOGI(kTag, "ready after %lu ms; asking Nova to introduce herself",
                     static_cast<unsigned long>(xTaskGetTickCount() - start));
            const TickType_t asked = xTaskGetTickCount();
            agent.send_text(watch_core::deepgram::inject_user_message_json(
                "Hallo Nova! Stell dich bitte in zwei Sätzen vor."));
            static std::int16_t chunk[256];
            bool reported = false;
            while (xTaskGetTickCount() - asked < kMaxWait && !t.closed) {
                const std::size_t got = xStreamBufferReceive(t.buffer, chunk, sizeof(chunk), pdMS_TO_TICKS(100));
                if (got > 0) {
                    if (!reported) {
                        ESP_LOGI(kTag, "first audio after %lu ms",
                                 static_cast<unsigned long>(t.first_audio_ms - asked));
                        reported = true;
                    }
                    g_audio->play({chunk, got / 2});
                } else if (t.audio_done || t.failed) {
                    break;
                }
            }
            const double samples = static_cast<double>(t.received) / 2.0;
            ESP_LOGI(kTag, "answer: %.1f s of audio, %u bytes dropped, peak %.1f dBFS, rms %.1f dBFS",
                     samples / 16000.0, static_cast<unsigned>(t.dropped),
                     20.0 * std::log10(std::max(1, t.peak) / 32768.0),
                     10.0 * std::log10(std::max(1.0, t.sum_sq / std::max(1.0, samples)) / (32768.0 * 32768.0)));
        }
        agent.close();
    }
    wifi_link::release(watch_core::WifiClient::Assistant);
    ESP_LOGI(kTag, "done, connection open for %lu ms", static_cast<unsigned long>(xTaskGetTickCount() - start));
    vTaskDelete(nullptr);
}

}  // namespace

void start(Audio& audio) {
    if (!DeepgramAgent::configured()) {
        ESP_LOGW(kTag, "no main/ai_secrets.h - skipped");
        return;
    }
    g_audio = &audio;
    xTaskCreate(task, "ai_test", 6144, nullptr, 4, nullptr);
}

}  // namespace ai_smoke_test
