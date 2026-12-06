#include "watch_core/deepgram_protocol.hpp"

#include <gtest/gtest.h>

using namespace watch_core::deepgram;

TEST(DeepgramProtocol, SettingsContainsOurChoices) {
    AgentConfig c;
    c.prompt = "Du bist Nova.";
    c.listen_model = "flux-general-multi";
    c.listen_version = "v2";
    c.listen_language.clear();
    c.listen_language_hints = {"de"};
    const std::string j = settings_json(c);
    EXPECT_EQ(j.rfind(R"({"type":"Settings")", 0), 0u);
    EXPECT_NE(j.find(R"("input":{"encoding":"linear16","sample_rate":16000})"), std::string::npos);
    EXPECT_NE(j.find(R"("output":{"encoding":"linear16","sample_rate":16000,"container":"none"})"), std::string::npos);
    EXPECT_NE(j.find(R"("listen":{"provider":{"type":"deepgram","version":"v2","model":"flux-general-multi","language_hints":["de"]}})"),
              std::string::npos);
    EXPECT_NE(j.find(R"("think":{"provider":{"type":"anthropic","model":"claude-haiku-4-5"},"prompt":"Du bist Nova."})"),
              std::string::npos);
    EXPECT_NE(j.find(R"("speak":{"provider":{"type":"deepgram","model":"aura-2-viktoria-de"}})"), std::string::npos);
    EXPECT_EQ(j.find("greeting"), std::string::npos);  // none by default
    // the result is a well-formed object our own reader can walk
    EXPECT_EQ(parse_server_message(j).type_name, "Settings");
}

TEST(DeepgramProtocol, GreetingIsAddedWhenSet) {
    AgentConfig c;
    c.greeting = "Hallo!";
    const std::string j = settings_json(c);
    EXPECT_NE(j.find(R"("greeting":"Hallo!"}})"), std::string::npos);
}

TEST(DeepgramProtocol, EscapesText) {
    EXPECT_EQ(json_escape("a\"b\\c\nd"), "a\\\"b\\\\c\\nd");
    EXPECT_EQ(json_escape("Grüße"), "Grüße");  // UTF-8 stays as it is
    EXPECT_EQ(json_escape(std::string("x\x01y", 3)), "x\\u0001y");
    EXPECT_EQ(inject_user_message_json("Sag \"Hallo\""), R"({"type":"InjectUserMessage","content":"Sag \"Hallo\""})");
    EXPECT_EQ(keep_alive_json(), R"({"type":"KeepAlive"})");
}

TEST(DeepgramProtocol, ParsesSimpleEvents) {
    EXPECT_EQ(parse_server_message(R"({"type":"Welcome","request_id":"abc-123"})").type, MessageType::Welcome);
    EXPECT_EQ(parse_server_message(R"({"type":"SettingsApplied"})").type, MessageType::SettingsApplied);
    EXPECT_EQ(parse_server_message(R"( { "type" : "UserStartedSpeaking" } )").type, MessageType::UserStartedSpeaking);
    EXPECT_EQ(parse_server_message(R"({"type":"AgentAudioDone"})").type, MessageType::AgentAudioDone);
    const auto other = parse_server_message(R"({"type":"LatencyReport","x":1})");
    EXPECT_EQ(other.type, MessageType::Other);
    EXPECT_EQ(other.type_name, "LatencyReport");
}

TEST(DeepgramProtocol, ParsesConversationTextWithEscapes) {
    const auto m = parse_server_message(
        R"({"type":"ConversationText","role":"assistant","conversational_behavior":"default","content":"Grüße, \"Freund\"!\nJa."})");
    EXPECT_EQ(m.type, MessageType::ConversationText);
    EXPECT_EQ(m.role, "assistant");
    EXPECT_EQ(m.content, "Grüße, \"Freund\"!\nJa.");
}

TEST(DeepgramProtocol, ParsesErrorAndSkipsNestedValues) {
    const auto m = parse_server_message(
        R"({"extra":{"a":[1,2,{"type":"fake"}],"s":"}"},"type":"Error","flag":true,"n":-1.5e3,"description":"bad settings","code":"INVALID_SETTINGS"})");
    EXPECT_EQ(m.type, MessageType::Error);
    EXPECT_EQ(m.description, "bad settings");
    EXPECT_EQ(m.code, "INVALID_SETTINGS");
}

TEST(DeepgramProtocol, RejectsGarbage) {
    EXPECT_EQ(parse_server_message("").type, MessageType::Invalid);
    EXPECT_EQ(parse_server_message("not json").type, MessageType::Invalid);
    EXPECT_EQ(parse_server_message(R"({"role":"user"})").type, MessageType::Invalid);  // no type
    EXPECT_EQ(parse_server_message(R"({"type":"Welcome")").type, MessageType::Invalid);  // cut off
    EXPECT_EQ(parse_server_message(R"({"type":42})").type, MessageType::Invalid);
}

TEST(DeepgramProtocol, NovaListenSettingsStillSupported) {
    AgentConfig c;
    c.listen_model = "nova-3";
    c.listen_version.clear();
    c.listen_language = "de";
    c.listen_language_hints.clear();
    EXPECT_NE(settings_json(c).find(R"("listen":{"provider":{"type":"deepgram","model":"nova-3","language":"de"}})"),
              std::string::npos);
}
