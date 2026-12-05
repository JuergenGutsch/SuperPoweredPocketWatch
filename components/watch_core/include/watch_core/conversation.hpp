#pragma once

// The flow of a conversation with Nova, as a pure state machine (no audio,
// no network). The audio side feeds it one voice-activity flag per audio
// frame (every ~32 ms) and reports when an answer starts and ends; it tells
// the caller when an utterance starts/ends and when the conversation is over.
//
//   Off --wake()--> Listening --speech...silence--> Thinking
//        Thinking --reply_started()--> Talking --reply_finished()--> Listening
//        Listening --20 s without anything happening--> Off
//
// Times are milliseconds from any monotonic 32-bit clock (wrap-safe).

#include <cstdint>

namespace watch_core {

enum class AiState { Off, Listening, Thinking, Talking };

struct ConversationTiming {
    std::uint32_t idle_timeout_ms = 20000;   // listening this long without speech -> Off
    std::uint32_t end_of_speech_ms = 900;    // silence that ends an utterance
    std::uint32_t min_speech_ms = 250;       // shorter utterances are noise -> discarded
    std::uint32_t max_utterance_ms = 15000;  // cut off very long utterances
    std::uint32_t reply_timeout_ms = 15000;  // no answer -> back to Listening
};

enum class ConversationEvent {
    None,
    UtteranceStarted,    // start recording (include a little audio from before)
    UtteranceFinished,   // stop recording and send it; state is now Thinking
    UtteranceDiscarded,  // too short: throw the recording away
    ReplyTimedOut,       // no answer arrived; back to Listening
    Ended,               // conversation over; state is now Off
};

class Conversation {
public:
    explicit Conversation(ConversationTiming timing = {}) : timing_(timing) {}

    // "Hey Nova" was heard. Starts listening (no effect if already active).
    void wake(std::uint32_t now_ms);

    // One audio frame was analysed; `speech` = voice activity detected.
    // Also handles all timeouts.
    ConversationEvent audio_frame(std::uint32_t now_ms, bool speech);

    void reply_started(std::uint32_t now_ms);   // Thinking -> Talking
    void reply_finished(std::uint32_t now_ms);  // Talking -> Listening

    // Pocket mode, PWR press, errors: back to Off immediately.
    void cancel();

    AiState state() const { return state_; }
    bool recording() const { return in_utterance_; }

private:
    static bool reached(std::uint32_t now, std::uint32_t since, std::uint32_t duration) {
        return now - since >= duration;  // unsigned: correct across wrap-around
    }

    ConversationTiming timing_;
    AiState state_ = AiState::Off;
    bool in_utterance_ = false;
    std::uint32_t last_activity_ = 0;
    std::uint32_t utterance_start_ = 0;
    std::uint32_t last_speech_ = 0;
    std::uint32_t thinking_since_ = 0;
};

}  // namespace watch_core
