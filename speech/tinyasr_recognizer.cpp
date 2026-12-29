#include "speech/tinyasr_recognizer.h"

#include <tinyasr.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <utility>

namespace plc {
namespace {

// ---------------------------------------------------------------------------
// Minimal JSON parser for TinyASR event arrays (strings may contain UTF-8 or \uXXXX).
// ---------------------------------------------------------------------------

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* find(const char* key) const {
        for (const auto& [k, v] : obj) {
            if (k == key) return &v;
        }
        return nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& text) : s_(text) {}

    Json parse() {
        skip_ws();
        Json v = parse_value();
        skip_ws();
        if (i_ != s_.size()) fail("trailing characters");
        return v;
    }

private:
    const std::string& s_;
    size_t i_ = 0;

    [[noreturn]] void fail(const char* what) const {
        throw std::runtime_error(std::string("JSON parse error: ") + what + " at offset " +
                                 std::to_string(i_));
    }

    void skip_ws() {
        while (i_ < s_.size() &&
               (s_[i_] == ' ' || s_[i_] == '\n' || s_[i_] == '\r' || s_[i_] == '\t')) {
            ++i_;
        }
    }

    char peek() const { return i_ < s_.size() ? s_[i_] : '\0'; }

    char get() {
        if (i_ >= s_.size()) fail("unexpected end");
        return s_[i_++];
    }

    void expect(char c) {
        if (get() != c) fail("unexpected character");
    }

    static uint32_t hex4(const std::string& s, size_t& i) {
        if (i + 4 > s.size()) throw std::runtime_error("JSON parse error: truncated \\u escape");
        uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else throw std::runtime_error("JSON parse error: invalid \\u escape");
        }
        return v;
    }

    static void append_utf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    std::string parse_string() {
        skip_ws();
        expect('"');
        std::string out;
        while (true) {
            char c = get();
            if (c == '"') break;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            char e = get();
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    uint32_t cp = hex4(s_, i_);
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (i_ + 2 <= s_.size() && s_[i_] == '\\' && s_[i_ + 1] == 'u') {
                            size_t save = i_;
                            i_ += 2;
                            uint32_t lo = hex4(s_, i_);
                            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                            } else {
                                i_ = save;
                            }
                        }
                    }
                    append_utf8(out, cp);
                    break;
                }
                default: fail("bad escape");
            }
        }
        return out;
    }

    Json parse_value() {
        skip_ws();
        Json v;
        char c = peek();
        if (c == '"') {
            v.type = Json::Type::String;
            v.str = parse_string();
            return v;
        }
        if (c == '{') {
            ++i_;
            v.type = Json::Type::Object;
            skip_ws();
            if (peek() == '}') {
                ++i_;
                return v;
            }
            while (true) {
                std::string key = parse_string();
                skip_ws();
                expect(':');
                Json val = parse_value();
                v.obj.emplace_back(std::move(key), std::move(val));
                skip_ws();
                char n = get();
                if (n == '}') break;
                if (n != ',') fail("expected ',' or '}'");
            }
            return v;
        }
        if (c == '[') {
            ++i_;
            v.type = Json::Type::Array;
            skip_ws();
            if (peek() == ']') {
                ++i_;
                return v;
            }
            while (true) {
                v.arr.push_back(parse_value());
                skip_ws();
                char n = get();
                if (n == ']') break;
                if (n != ',') fail("expected ',' or ']'");
            }
            return v;
        }
        if (s_.compare(i_, 4, "true") == 0) {
            i_ += 4;
            v.type = Json::Type::Bool;
            v.boolean = true;
            return v;
        }
        if (s_.compare(i_, 5, "false") == 0) {
            i_ += 5;
            v.type = Json::Type::Bool;
            return v;
        }
        if (s_.compare(i_, 4, "null") == 0) {
            i_ += 4;
            return v;
        }
        size_t start = i_;
        if (peek() == '-') ++i_;
        while (i_ < s_.size()) {
            char d = s_[i_];
            if ((d >= '0' && d <= '9') || d == '.' || d == 'e' || d == 'E' || d == '+' ||
                d == '-') {
                ++i_;
            } else {
                break;
            }
        }
        if (i_ == start) fail("unexpected token");
        v.type = Json::Type::Number;
        v.number = std::stod(s_.substr(start, i_ - start));
        return v;
    }
};

Json parse_json(const std::string& text) {
    JsonParser parser(text);
    return parser.parse();
}

const std::string* json_string(const Json& obj, const char* key) {
    if (obj.type != Json::Type::Object) return nullptr;
    const Json* node = obj.find(key);
    if (!node || node->type != Json::Type::String) return nullptr;
    return &node->str;
}

double json_number_or(const Json& obj, const char* key, double fallback) {
    if (obj.type != Json::Type::Object) return fallback;
    const Json* node = obj.find(key);
    if (!node || node->type != Json::Type::Number) return fallback;
    return node->number;
}

std::vector<SpeechWord> parse_words(const Json* words) {
    std::vector<SpeechWord> out;
    if (!words || words->type != Json::Type::Array) return out;
    for (const Json& item : words->arr) {
        const std::string* text = json_string(item, "text");
        if (!text) continue;
        SpeechWord word;
        word.text = *text;
        word.start = json_number_or(item, "start", 0.0);
        word.end = json_number_or(item, "end", 0.0);
        out.push_back(std::move(word));
    }
    return out;
}

std::string partial_key(const std::vector<SpeechWord>& words) {
    std::string key;
    for (const SpeechWord& word : words) {
        key += word.text;
        key.push_back('\x1f');
    }
    return key;
}

}  // namespace

TinyAsrRecognizer::~TinyAsrRecognizer() {
    stop();
    if (models_) {
        tinyasr_free(models_);
        models_ = nullptr;
    }
}

uint32_t TinyAsrRecognizer::apiVersion() {
    return tinyasr_version();
}

bool TinyAsrRecognizer::loadModels(const std::string& asr_model_path,
                                   const std::string& vad_model_path, std::string& error) {
    stop();
    if (models_) {
        tinyasr_free(models_);
        models_ = nullptr;
    }

    char err[512] = {};
    tinyasr_models* loaded =
        tinyasr_load_file(asr_model_path.c_str(), vad_model_path.c_str(), err, sizeof(err));
    if (!loaded) {
        error = err[0] != '\0' ? std::string(err) : std::string("tinyasr_load_file failed");
        return false;
    }
    models_ = loaded;
    resetPartialTracking();
    error.clear();
    return true;
}

std::vector<std::string> TinyAsrRecognizer::modelLanguages() const {
    std::vector<std::string> languages;
    if (!models_) return languages;
    const uint32_t count = tinyasr_lang_count(models_);
    languages.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (const char* lang = tinyasr_lang(models_, i)) languages.emplace_back(lang);
    }
    return languages;
}

uint32_t TinyAsrRecognizer::recommendedChunkMs() const {
    return models_ ? tinyasr_chunk_ms(models_) : 0;
}

void TinyAsrRecognizer::resetPartialTracking() {
    last_partial_key_.clear();
    has_partial_ = false;
}

bool TinyAsrRecognizer::start(const std::string& language, std::string& error) {
    if (!models_) {
        error = "TinyASR models are not loaded";
        return false;
    }
    stop();

    char err[512] = {};
    tinyasr_session* session =
        tinyasr_session_new(models_, language.c_str(), nullptr, 0, 0, err, sizeof(err));
    if (!session) {
        error = err[0] != '\0' ? std::string(err) : std::string("tinyasr_session_new failed");
        return false;
    }
    session_ = session;
    resetPartialTracking();
    error.clear();
    return true;
}

bool TinyAsrRecognizer::applyEventsJson(const char* json, RecognitionUpdate& update,
                                        std::string& error) {
    if (!json || !*json) return true;

    Json root;
    try {
        root = parse_json(std::string(json));
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    if (root.type == Json::Type::Null) return true;
    if (root.type != Json::Type::Array) {
        error = "TinyASR event payload is not a JSON array";
        return false;
    }

    for (const Json& event : root.arr) {
        const std::string* type = json_string(event, "type");
        if (!type) continue;

        if (*type == "commit") {
            std::vector<SpeechWord> words = parse_words(event.find("words"));
            update.committed_words.insert(update.committed_words.end(),
                                          std::make_move_iterator(words.begin()),
                                          std::make_move_iterator(words.end()));
            // Committed words are no longer part of the tentative tail.
            update.partial_changed = true;
            update.partial_words.clear();
            last_partial_key_.clear();
            has_partial_ = false;
        } else if (*type == "replace") {
            update.replace_all = true;
            update.replacement_words = parse_words(event.find("words"));
        } else if (*type == "partial") {
            std::vector<SpeechWord> words = parse_words(event.find("open"));
            std::vector<SpeechWord> tail = parse_words(event.find("tail"));
            words.insert(words.end(), std::make_move_iterator(tail.begin()),
                         std::make_move_iterator(tail.end()));
            const std::string key = partial_key(words);
            if (!has_partial_ || key != last_partial_key_) {
                has_partial_ = true;
                last_partial_key_ = key;
                update.partial_changed = true;
                update.partial_words = std::move(words);
            }
        } else {
            // "eou" and unknown future events do not affect transcript text.
        }
    }
    return true;
}

bool TinyAsrRecognizer::push(const float* samples, size_t count, RecognitionUpdate& update,
                             std::string& error) {
    update = RecognitionUpdate{};
    error.clear();
    if (!session_) {
        error = "Recognition session is not started";
        return false;
    }
    if (count == 0) return true;
    if (!samples) {
        error = "Sample buffer is null";
        return false;
    }
    const char* json = tinyasr_session_push(session_, samples, count);
    return applyEventsJson(json, update, error);
}

bool TinyAsrRecognizer::finish(RecognitionUpdate& update, std::string& error) {
    update = RecognitionUpdate{};
    error.clear();
    if (!session_) {
        error = "Recognition session is not started";
        return false;
    }
    const char* json = tinyasr_session_finish(session_);
    const bool ok = applyEventsJson(json, update, error);

    tinyasr_session_free(session_);
    session_ = nullptr;
    resetPartialTracking();
    return ok;
}

void TinyAsrRecognizer::stop() {
    if (session_) {
        tinyasr_session_free(session_);
        session_ = nullptr;
    }
    resetPartialTracking();
}

}  // namespace plc
