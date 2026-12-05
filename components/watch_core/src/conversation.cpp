#include "watch_core/conversation.hpp"

namespace watch_core {

void Conversation::wake(std::uint32_t now_ms) {
    if (state_ != AiState::Off) {
        return;
    }
    state_ = AiState::Listening;
    in_utterance_ = false;
    last_activity_ = now_ms;
}

ConversationEvent Conversation::audio_frame(std::uint32_t now_ms, bool speech) {
    switch (state_) {
        case AiState::Off:
        case AiState::Talking:  // half duplex: we don't listen while Nova talks
            return ConversationEvent::None;

        case AiState::Thinking:
            if (reached(now_ms, thinking_since_, timing_.reply_timeout_ms)) {
                state_ = AiState::Listening;
                last_activity_ = now_ms;
                return ConversationEvent::ReplyTimedOut;
            }
            return ConversationEvent::None;

        case AiState::Listening:
            break;
    }

    if (!in_utterance_) {
        if (speech) {
            in_utterance_ = true;
            utterance_start_ = now_ms;
            last_speech_ = now_ms;
            return ConversationEvent::UtteranceStarted;
        }
        if (reached(now_ms, last_activity_, timing_.idle_timeout_ms)) {
            state_ = AiState::Off;
            return ConversationEvent::Ended;
        }
        return ConversationEvent::None;
    }

    if (speech) {
        last_speech_ = now_ms;
    }
    const bool silence_long_enough = !speech && reached(now_ms, last_speech_, timing_.end_of_speech_ms);
    const bool too_long = reached(now_ms, utterance_start_, timing_.max_utterance_ms);
    if (!silence_long_enough && !too_long) {
        return ConversationEvent::None;
    }

    in_utterance_ = false;
    if (!reached(last_speech_, utterance_start_, timing_.min_speech_ms) && !too_long) {
        return ConversationEvent::UtteranceDiscarded;  // a cough or a click
    }
    state_ = AiState::Thinking;
    thinking_since_ = now_ms;
    last_activity_ = now_ms;
    return ConversationEvent::UtteranceFinished;
}

void Conversation::reply_started(std::uint32_t now_ms) {
    if (state_ == AiState::Thinking) {
        state_ = AiState::Talking;
        last_activity_ = now_ms;
    }
}

void Conversation::reply_finished(std::uint32_t now_ms) {
    if (state_ == AiState::Talking) {
        state_ = AiState::Listening;
        in_utterance_ = false;
        last_activity_ = now_ms;
    }
}

void Conversation::cancel() {
    state_ = AiState::Off;
    in_utterance_ = false;
}

}  // namespace watch_core
