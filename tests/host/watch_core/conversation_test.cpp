#include "watch_core/conversation.hpp"

#include <gtest/gtest.h>

using namespace watch_core;

namespace {
constexpr std::uint32_t kFrame = 32;

// Feeds frames from `from` to `to` (exclusive) with the same speech flag and
// returns the first event that isn't None (or None).
ConversationEvent feed(Conversation& c, std::uint32_t from, std::uint32_t to, bool speech) {
    for (std::uint32_t t = from; t < to; t += kFrame) {
        const auto e = c.audio_frame(t, speech);
        if (e != ConversationEvent::None) {
            return e;
        }
    }
    return ConversationEvent::None;
}
}  // namespace

TEST(Conversation, StartsOffAndIgnoresAudio) {
    Conversation c;
    EXPECT_EQ(c.state(), AiState::Off);
    EXPECT_EQ(c.audio_frame(0, true), ConversationEvent::None);
    EXPECT_EQ(c.state(), AiState::Off);
}

TEST(Conversation, FullTurn) {
    Conversation c;
    c.wake(1000);
    EXPECT_EQ(c.state(), AiState::Listening);
    EXPECT_EQ(c.audio_frame(1500, true), ConversationEvent::UtteranceStarted);
    EXPECT_TRUE(c.recording());
    EXPECT_EQ(feed(c, 1532, 3000, true), ConversationEvent::None);       // still talking
    EXPECT_EQ(feed(c, 3000, 3800, false), ConversationEvent::None);      // short pause: not done yet
    EXPECT_EQ(feed(c, 3800, 4500, false), ConversationEvent::UtteranceFinished);
    EXPECT_EQ(c.state(), AiState::Thinking);
    EXPECT_FALSE(c.recording());
    c.reply_started(5000);
    EXPECT_EQ(c.state(), AiState::Talking);
    EXPECT_EQ(c.audio_frame(5100, true), ConversationEvent::None);       // half duplex
    c.reply_finished(9000);
    EXPECT_EQ(c.state(), AiState::Listening);
}

TEST(Conversation, EndsAfterTwentySecondsOfQuiet) {
    Conversation c;
    c.wake(0);
    EXPECT_EQ(feed(c, 0, 19990, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(20000, false), ConversationEvent::Ended);
    EXPECT_EQ(c.state(), AiState::Off);
}

TEST(Conversation, IdleTimerRestartsAfterNovaTalks) {
    Conversation c;
    c.wake(0);
    c.audio_frame(100, true);
    feed(c, 132, 600, true);
    feed(c, 600, 2000, false);  // utterance finished
    ASSERT_EQ(c.state(), AiState::Thinking);
    c.reply_started(2500);
    c.reply_finished(30000);    // a long answer
    EXPECT_EQ(feed(c, 30000, 49990, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(50000, false), ConversationEvent::Ended);
}

TEST(Conversation, ShortNoiseIsDiscarded) {
    Conversation c;
    c.wake(0);
    EXPECT_EQ(c.audio_frame(1000, true), ConversationEvent::UtteranceStarted);
    EXPECT_EQ(c.audio_frame(1032, true), ConversationEvent::None);       // ~64 ms of "speech"
    EXPECT_EQ(feed(c, 1064, 3000, false), ConversationEvent::UtteranceDiscarded);
    EXPECT_EQ(c.state(), AiState::Listening);
    // the noise does not extend the 20 s idle time
    EXPECT_EQ(feed(c, 3000, 20000, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(20000, false), ConversationEvent::Ended);
}

TEST(Conversation, VeryLongUtteranceIsCutOff) {
    Conversation c;
    c.wake(0);
    c.audio_frame(0, true);
    EXPECT_EQ(feed(c, 32, 20000, true), ConversationEvent::UtteranceFinished);
    EXPECT_EQ(c.state(), AiState::Thinking);
}

TEST(Conversation, NoReplyGoesBackToListening) {
    Conversation c;
    c.wake(0);
    c.audio_frame(0, true);
    feed(c, 32, 600, true);
    feed(c, 600, 2000, false);
    ASSERT_EQ(c.state(), AiState::Thinking);
    EXPECT_EQ(feed(c, 2000, 20000, false), ConversationEvent::ReplyTimedOut);
    EXPECT_EQ(c.state(), AiState::Listening);
}

TEST(Conversation, CancelGoesOffFromAnyState) {
    Conversation c;
    c.wake(0);
    c.audio_frame(0, true);
    c.cancel();
    EXPECT_EQ(c.state(), AiState::Off);
    EXPECT_FALSE(c.recording());
}

TEST(Conversation, WakeIgnoredWhileActive) {
    Conversation c;
    c.wake(0);
    c.audio_frame(0, true);
    c.wake(100);
    EXPECT_TRUE(c.recording());
}

TEST(Conversation, WorksAcrossClockWrap) {
    Conversation c;
    const std::uint32_t start = 0xFFFFFF00u;
    c.wake(start);
    EXPECT_EQ(c.audio_frame(start + 19000, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(start + 20000, false), ConversationEvent::Ended);
}

// ---- remote turn detection (Deepgram decides when the user is done) ----

namespace {
Conversation remote() {
    ConversationTiming t;
    t.local_turn_detection = false;
    return Conversation(t);
}
}  // namespace

TEST(ConversationRemote, ServerDrivenTurn) {
    auto c = remote();
    c.wake(0);
    EXPECT_EQ(feed(c, 0, 3000, true), ConversationEvent::None);   // no local utterance events
    EXPECT_FALSE(c.recording());
    EXPECT_EQ(feed(c, 3000, 6000, false), ConversationEvent::None);  // silence alone doesn't end the turn
    EXPECT_EQ(c.state(), AiState::Listening);
    c.user_turn_finished(6000);
    EXPECT_EQ(c.state(), AiState::Thinking);
    c.reply_started(7000);
    EXPECT_EQ(c.state(), AiState::Talking);
    c.reply_finished(12000);
    EXPECT_EQ(c.state(), AiState::Listening);
}

TEST(ConversationRemote, SpeechKeepsItAliveThenQuietEnds) {
    auto c = remote();
    c.wake(0);
    EXPECT_EQ(feed(c, 0, 15000, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(15000, true), ConversationEvent::None);  // user speaks at 15 s
    EXPECT_EQ(feed(c, 15032, 34990, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(35000, false), ConversationEvent::Ended);
}

TEST(ConversationRemote, BargeInStopsNova) {
    auto c = remote();
    c.wake(0);
    c.user_turn_finished(1000);
    c.reply_started(2000);
    c.barge_in(3000);
    EXPECT_EQ(c.state(), AiState::Listening);
    c.barge_in(3100);  // only from Talking
    EXPECT_EQ(c.state(), AiState::Listening);
}

TEST(ConversationRemote, ReplyMayStartWhileListening) {
    auto c = remote();
    c.wake(0);
    c.reply_started(500);  // e.g. the server answers before we saw the turn end
    EXPECT_EQ(c.state(), AiState::Talking);
}

TEST(ConversationRemote, UserTurnFinishedOnlyWhileListening) {
    auto c = remote();
    c.user_turn_finished(0);  // Off: ignored
    EXPECT_EQ(c.state(), AiState::Off);
}

TEST(Conversation, HardTimeLimit) {
    ConversationTiming t;
    t.local_turn_detection = false;
    t.max_conversation_ms = 60000;
    Conversation c(t);
    c.wake(0);
    // keep talking the whole time: only the hard limit ends it
    EXPECT_EQ(feed(c, 0, 59990, true), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(60000, true), ConversationEvent::Ended);
    EXPECT_EQ(c.state(), AiState::Off);
}

TEST(Conversation, HardTimeLimitAlsoWhileTalking) {
    ConversationTiming t;
    t.max_conversation_ms = 10000;
    Conversation c(t);
    c.wake(0);
    c.audio_frame(0, true);
    feed(c, 32, 600, true);
    feed(c, 600, 2000, false);
    c.reply_started(2000);
    ASSERT_EQ(c.state(), AiState::Talking);
    EXPECT_EQ(c.audio_frame(10000, false), ConversationEvent::Ended);
    EXPECT_EQ(c.state(), AiState::Off);
}

TEST(Conversation, KeepAliveDefersIdleTimeoutInRemoteMode) {
    ConversationTiming t;
    t.local_turn_detection = false;
    t.idle_timeout_ms = 20'000;
    Conversation c(t);
    c.wake(0);
    EXPECT_EQ(c.audio_frame(19'000, false), ConversationEvent::None);
    c.keep_alive(19'500);  // e.g. Deepgram's transcript arrived
    EXPECT_EQ(c.audio_frame(30'000, false), ConversationEvent::None);  // 10.5 s later: still alive
    EXPECT_EQ(c.state(), AiState::Listening);
    EXPECT_EQ(c.audio_frame(39'500, false), ConversationEvent::Ended);
}

TEST(Conversation, KeepAliveDoesNothingWhenOff) {
    Conversation c;
    c.keep_alive(1000);
    EXPECT_EQ(c.state(), AiState::Off);
}

TEST(Conversation, KeepAliveNeverMovesTimerBackwards) {
    ConversationTiming t;
    t.local_turn_detection = false;
    t.idle_timeout_ms = 20'000;
    Conversation c(t);
    c.wake(10'000);
    c.keep_alive(5'000);  // stale timestamp
    EXPECT_EQ(c.audio_frame(29'999, false), ConversationEvent::None);
    EXPECT_EQ(c.audio_frame(30'000, false), ConversationEvent::Ended);
}
