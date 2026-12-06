#include "watch_core/deepgram_protocol.hpp"

#include <cstdint>
#include <cstdio>

namespace watch_core::deepgram {

std::string json_escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += ch;  // UTF-8 bytes (umlauts) pass through unchanged
                }
        }
    }
    return out;
}

namespace {
std::string quoted(std::string_view s) {
    return "\"" + json_escape(s) + "\"";
}
}  // namespace

std::string settings_json(const AgentConfig& c) {
    std::string j;
    j += R"({"type":"Settings","audio":{"input":{"encoding":"linear16","sample_rate":)";
    j += std::to_string(c.input_sample_rate);
    j += R"(},"output":{"encoding":"linear16","sample_rate":)";
    j += std::to_string(c.output_sample_rate);
    j += R"(,"container":"none"}},"agent":{"listen":{"provider":{"type":"deepgram")";
    if (!c.listen_version.empty()) {
        j += R"(,"version":)" + quoted(c.listen_version);
    }
    j += R"(,"model":)" + quoted(c.listen_model);
    if (!c.listen_language.empty()) {
        j += R"(,"language":)" + quoted(c.listen_language);
    }
    if (!c.listen_language_hints.empty()) {
        j += R"(,"language_hints":[)";
        for (std::size_t i = 0; i < c.listen_language_hints.size(); ++i) {
            j += (i > 0 ? "," : "") + quoted(c.listen_language_hints[i]);
        }
        j += "]";
    }
    j += R"(}},"think":{"provider":{"type":)";
    j += quoted(c.think_provider);
    j += R"(,"model":)";
    j += quoted(c.think_model);
    j += R"(},"prompt":)";
    j += quoted(c.prompt);
    j += R"(},"speak":{"provider":{"type":"deepgram","model":)";
    j += quoted(c.speak_model);
    j += "}}";
    if (!c.greeting.empty()) {
        j += R"(,"greeting":)";
        j += quoted(c.greeting);
    }
    j += "}}";
    return j;
}

std::string keep_alive_json() {
    return R"({"type":"KeepAlive"})";
}

std::string inject_user_message_json(std::string_view text) {
    return R"({"type":"InjectUserMessage","content":)" + quoted(text) + "}";
}

// ---- minimal JSON reader: top-level string fields only ----

namespace {

class Reader {
public:
    explicit Reader(std::string_view s) : s_(s) {}

    void skip_ws() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\n' || s_[pos_] == '\r' || s_[pos_] == '\t')) {
            ++pos_;
        }
    }
    bool eat(char c) {
        skip_ws();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }
    bool peek(char c) {
        skip_ws();
        return pos_ < s_.size() && s_[pos_] == c;
    }

    // Reads a JSON string (opening quote next). Decodes escapes to UTF-8.
    bool string(std::string& out) {
        if (!eat('"')) {
            return false;
        }
        out.clear();
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') {
                return true;
            }
            if (c != '\\') {
                out += c;
                continue;
            }
            if (pos_ >= s_.size()) {
                return false;
            }
            const char e = s_[pos_++];
            switch (e) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'u': {
                    std::uint32_t cp = 0;
                    if (!hex4(cp)) {
                        return false;
                    }
                    if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 1 < s_.size() && s_[pos_] == '\\' && s_[pos_ + 1] == 'u') {
                        pos_ += 2;
                        std::uint32_t lo = 0;
                        if (!hex4(lo)) {
                            return false;
                        }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    append_utf8(out, cp);
                    break;
                }
                default: out += e; break;  // \" \\ \/
            }
        }
        return false;
    }

    // Skips any JSON value (string, number, literal, object, array).
    bool skip_value() {
        skip_ws();
        if (pos_ >= s_.size()) {
            return false;
        }
        const char c = s_[pos_];
        if (c == '"') {
            std::string tmp;
            return string(tmp);
        }
        if (c == '{' || c == '[') {
            int depth = 0;
            while (pos_ < s_.size()) {
                const char d = s_[pos_];
                if (d == '"') {
                    std::string tmp;
                    if (!string(tmp)) {
                        return false;
                    }
                    continue;
                }
                ++pos_;
                if (d == '{' || d == '[') {
                    ++depth;
                } else if (d == '}' || d == ']') {
                    if (--depth == 0) {
                        return true;
                    }
                }
            }
            return false;
        }
        while (pos_ < s_.size() && s_[pos_] != ',' && s_[pos_] != '}' && s_[pos_] != ']') {
            ++pos_;  // number / true / false / null
        }
        return true;
    }

private:
    bool hex4(std::uint32_t& v) {
        if (pos_ + 4 > s_.size()) {
            return false;
        }
        v = 0;
        for (int i = 0; i < 4; ++i) {
            const char h = s_[pos_++];
            v <<= 4;
            if (h >= '0' && h <= '9') v |= static_cast<std::uint32_t>(h - '0');
            else if (h >= 'a' && h <= 'f') v |= static_cast<std::uint32_t>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') v |= static_cast<std::uint32_t>(h - 'A' + 10);
            else return false;
        }
        return true;
    }

    static void append_utf8(std::string& out, std::uint32_t cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    std::string_view s_;
    std::size_t pos_ = 0;
};

MessageType classify(const std::string& t) {
    if (t == "Welcome") return MessageType::Welcome;
    if (t == "SettingsApplied") return MessageType::SettingsApplied;
    if (t == "ConversationText") return MessageType::ConversationText;
    if (t == "UserStartedSpeaking") return MessageType::UserStartedSpeaking;
    if (t == "AgentThinking") return MessageType::AgentThinking;
    if (t == "AgentStartedSpeaking") return MessageType::AgentStartedSpeaking;
    if (t == "AgentAudioDone") return MessageType::AgentAudioDone;
    if (t == "Error") return MessageType::Error;
    if (t == "Warning") return MessageType::Warning;
    return MessageType::Other;
}

}  // namespace

ServerMessage parse_server_message(std::string_view json) {
    ServerMessage msg;
    Reader r(json);
    if (!r.eat('{')) {
        return msg;
    }
    bool have_type = false;
    if (!r.peek('}')) {
        do {
            std::string key;
            if (!r.string(key) || !r.eat(':')) {
                return ServerMessage{};
            }
            std::string* target = nullptr;
            if (key == "type") target = &msg.type_name;
            else if (key == "role") target = &msg.role;
            else if (key == "content") target = &msg.content;
            else if (key == "description") target = &msg.description;
            else if (key == "code") target = &msg.code;

            if (target != nullptr && r.peek('"')) {
                if (!r.string(*target)) {
                    return ServerMessage{};
                }
                have_type = have_type || key == "type";
            } else if (!r.skip_value()) {
                return ServerMessage{};
            }
        } while (r.eat(','));
    }
    if (!r.eat('}') || !have_type) {
        return ServerMessage{};
    }
    msg.type = classify(msg.type_name);
    return msg;
}

}  // namespace watch_core::deepgram
