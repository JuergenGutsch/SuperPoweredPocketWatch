#pragma once

// Connection to the Deepgram Voice Agent (speech-to-text + LLM + voice in
// one WebSocket; docs/ai-mode-plan.md step 4). Protocol details are in the
// pure watch_core/deepgram_protocol.
//
// The API key comes from main/ai_secrets.h (git-ignored); without it
// configured() is false and Nova stays a parrot. The key is only ever sent
// in the connection's Authorization header -- never logged.
//
// Billing is per minute of open connection: connect only for a conversation
// and close() as soon as it ends.

#include <atomic>
#include <cstdint>
#include <span>
#include <string>

#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "watch_core/deepgram_protocol.hpp"

class DeepgramAgent {
public:
    // Callbacks run in the WebSocket task. Keep them short.
    class Listener {
    public:
        virtual ~Listener() = default;
        virtual void on_agent_ready() = 0;  // SettingsApplied: audio may flow now
        virtual void on_agent_message(const watch_core::deepgram::ServerMessage& msg) = 0;
        virtual void on_agent_audio(std::span<const std::int16_t> samples) = 0;  // Nova's voice, 16 kHz mono
        virtual void on_agent_closed() = 0;  // connection lost or closed
    };

    static bool configured();

    // Starts connecting (returns immediately). Needs Wi-Fi.
    bool connect(const watch_core::deepgram::AgentConfig& config, Listener& listener);

    // Closes the connection (blocks up to ~2 s). Safe to call when not connected.
    void close();

    bool ready() const { return ready_; }

    // Sends microphone audio (16 kHz mono). Only after on_agent_ready().
    bool send_audio(std::span<const std::int16_t> samples);
    bool send_text(const std::string& json);

private:
    static void on_event(void* self, esp_event_base_t base, int32_t id, void* data);
    void handle_data(const esp_websocket_event_data_t& ev);

    esp_websocket_client_handle_t client_ = nullptr;
    Listener* listener_ = nullptr;
    std::string settings_;
    std::string headers_;
    std::atomic<bool> ready_{false};
    std::atomic<int> senders_{0};  // send_audio/send_text calls in progress (close() waits for them)

    // Reassembly of messages split over several events.
    std::string text_;
    std::uint8_t frame_opcode_ = 0;
    bool have_odd_byte_ = false;
    std::uint8_t odd_byte_ = 0;
};
