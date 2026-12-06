#pragma once

// Deepgram Voice Agent protocol (wss://agent.deepgram.com/v1/agent/converse):
// builds the JSON messages we send and reads the ones we receive. Pure, so
// it is host-tested; the WebSocket itself lives in main/deepgram_agent.cpp.
//
// Message flow: server "Welcome" -> we send Settings -> server
// "SettingsApplied" -> we stream raw 16-bit PCM (binary frames) and receive
// Nova's voice as binary frames plus JSON events (ConversationText, ...).
// Docs: https://developers.deepgram.com/docs/voice-agent-message-flow

#include <string>
#include <string_view>
#include <vector>

namespace watch_core::deepgram {

struct AgentConfig {
    int input_sample_rate = 16000;
    int output_sample_rate = 16000;
    // Speech recognition. Flux (version "v2") has end-of-turn detection built in;
    // nova-3 never reported the end of a turn while audio kept streaming.
    std::string listen_model = "nova-3";
    std::string listen_version;                   // "v2" for Flux; empty = omit
    std::string listen_language = "de";           // Nova models; Flux: leave empty
    std::vector<std::string> listen_language_hints;  // Flux multilingual only, e.g. {"de"}
    std::string think_provider = "anthropic";
    std::string think_model = "claude-haiku-4-5";
    std::string prompt;
    std::string speak_model = "aura-2-viktoria-de";
    std::string greeting;  // spoken at connect; empty = none
};

std::string settings_json(const AgentConfig& config);
std::string keep_alive_json();
std::string inject_user_message_json(std::string_view text);

enum class MessageType {
    Welcome,
    SettingsApplied,
    ConversationText,     // role + content: what was understood / said
    UserStartedSpeaking,  // barge-in: stop playback now
    AgentThinking,
    AgentStartedSpeaking,
    AgentAudioDone,       // last audio chunk of an answer has been sent
    Error,                // fatal; description + code
    Warning,
    Other,
    Invalid,              // not a JSON object with a "type"
};

struct ServerMessage {
    MessageType type = MessageType::Invalid;
    std::string type_name;  // raw "type" value
    std::string role;       // ConversationText: "user" or "assistant"
    std::string content;    // ConversationText / AgentThinking
    std::string description;  // Error / Warning
    std::string code;         // Error / Warning
};

ServerMessage parse_server_message(std::string_view json);

// Escapes text for use inside a JSON string (without the quotes).
std::string json_escape(std::string_view text);

}  // namespace watch_core::deepgram
