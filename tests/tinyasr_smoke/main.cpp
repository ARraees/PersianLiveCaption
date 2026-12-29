// Minimal standalone TinyASR smoke test for Windows x64 / MSVC.
//
// Usage:
//   tinyasr_smoke <asr.tzf> <silero_vad.onnx> <input.wav> <lang> <output_prefix> [chunk_ms]
//
// It loads a WAV file (converts to mono 16 kHz float), then:
//   1. runs the whole-file API (tinyasr_file_*), feeding the audio in small chunks,
//   2. runs the live streaming API (tinyasr_session_*), feeding the same chunks,
// and writes committed UTF-8 text to <output_prefix>.file.txt and <output_prefix>.stream.txt.
// Processing time versus audio length is printed for both modes.

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <tinyasr.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Minimal JSON parser (enough for TinyASR event arrays with UTF-8 strings)
// ---------------------------------------------------------------------------

struct Json {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;

    const Json* find(const std::string& key) const {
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
                        // High surrogate: combine with a following low surrogate if present.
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
        // Number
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
    JsonParser p(text);
    return p.parse();
}

const std::string* json_string(const Json& obj, const char* key) {
    if (obj.type != Json::Type::Object) return nullptr;
    const Json* node = obj.find(key);
    if (!node || node->type != Json::Type::String) return nullptr;
    return &node->str;
}

// ---------------------------------------------------------------------------
// Text joining helpers
// ---------------------------------------------------------------------------

bool starts_with_closing_punctuation(const std::string& token) {
    if (token.empty()) return false;
    char c = token.front();
    if (c == '.' || c == ',' || c == '!' || c == '?' || c == ';' || c == ':' || c == ')' ||
        c == ']' || c == '}' || c == '%') {
        return true;
    }
    // Persian comma U+060C (،), semicolon U+061B (؛), question mark U+061F (؟)
    static const char* const kPersianPunct[] = {"\xD8\x8C", "\xD8\x9B", "\xD8\x9F"};
    for (const char* p : kPersianPunct) {
        if (token.rfind(p, 0) == 0) return true;
    }
    return false;
}

std::string join_tokens(const std::vector<std::string>& tokens) {
    std::string out;
    for (const std::string& t : tokens) {
        if (t.empty()) continue;
        if (!out.empty()) {
            char last = out.back();
            bool need_space = !(last == '\n' || last == ' ' || t.front() == ' ' ||
                                t.front() == '\n' || starts_with_closing_punctuation(t));
            if (need_space) out.push_back(' ');
        }
        out += t;
    }
    return out;
}

std::vector<std::string> extract_words(const Json* words) {
    std::vector<std::string> out;
    if (!words || words->type != Json::Type::Array) return out;
    for (const Json& w : words->arr) {
        if (const std::string* text = json_string(w, "text")) out.push_back(*text);
    }
    return out;
}

// ---------------------------------------------------------------------------
// WAV loading (PCM 16-bit or IEEE float32, any channel count / sample rate)
// ---------------------------------------------------------------------------

struct Audio {
    std::vector<float> samples;  // mono, 16 kHz, [-1, 1]
    uint32_t source_rate = 0;
    uint16_t source_channels = 0;
    uint16_t source_bits = 0;
    uint16_t source_format = 0;  // 1 = PCM, 3 = IEEE float
    double source_duration = 0.0;
};

uint16_t read_u16(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<uint16_t>(b[off]) | (static_cast<uint16_t>(b[off + 1]) << 8);
}

uint32_t read_u32(const std::vector<uint8_t>& b, size_t off) {
    return static_cast<uint32_t>(b[off]) | (static_cast<uint32_t>(b[off + 1]) << 8) |
           (static_cast<uint32_t>(b[off + 2]) << 16) | (static_cast<uint32_t>(b[off + 3]) << 24);
}

Audio load_wav_16k_mono(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("Cannot open WAV file: " + path);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) {
        throw std::runtime_error("Not a RIFF/WAVE file: " + path);
    }

    bool have_fmt = false;
    uint16_t format = 0;
    uint16_t channels = 0;
    uint32_t sample_rate = 0;
    uint16_t bits = 0;
    size_t data_off = 0;
    size_t data_size = 0;

    size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const char* id = reinterpret_cast<const char*>(bytes.data() + pos);
        uint32_t size = read_u32(bytes, pos + 4);
        size_t payload = pos + 8;
        if (std::memcmp(id, "fmt ", 4) == 0 && payload + 16 <= bytes.size()) {
            format = read_u16(bytes, payload + 0);
            channels = read_u16(bytes, payload + 2);
            sample_rate = read_u32(bytes, payload + 4);
            bits = read_u16(bytes, payload + 14);
            if (format == 0xFFFE && payload + 26 <= bytes.size()) {
                format = read_u16(bytes, payload + 24);  // first field of SubFormat GUID
            }
            have_fmt = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            data_off = payload;
            data_size = std::min<size_t>(size, bytes.size() - payload);
        }
        pos = payload + size + (size & 1u);
    }

    if (!have_fmt || data_size == 0) throw std::runtime_error("WAV missing fmt or data chunk");
    if (channels == 0 || sample_rate == 0) throw std::runtime_error("WAV has invalid format");
    if (!((format == 1 && bits == 16) || (format == 3 && bits == 32))) {
        throw std::runtime_error("Unsupported WAV format=" + std::to_string(format) +
                                 " bits=" + std::to_string(bits) +
                                 " (supported: PCM 16-bit, IEEE float 32-bit)");
    }

    const size_t bytes_per_sample = bits / 8;
    const size_t frame_bytes = bytes_per_sample * channels;
    const size_t frames = data_size / frame_bytes;

    std::vector<float> mono(frames, 0.0f);
    for (size_t f = 0; f < frames; ++f) {
        double sum = 0.0;
        for (uint16_t c = 0; c < channels; ++c) {
            const size_t off = data_off + f * frame_bytes + static_cast<size_t>(c) * bytes_per_sample;
            float v;
            if (format == 1) {
                const int16_t s = static_cast<int16_t>(read_u16(bytes, off));
                v = static_cast<float>(s) / 32768.0f;
            } else {
                float s;
                std::memcpy(&s, bytes.data() + off, sizeof(s));
                v = s;
            }
            sum += v;
        }
        mono[f] = static_cast<float>(sum / channels);
    }

    Audio out;
    out.source_rate = sample_rate;
    out.source_channels = channels;
    out.source_bits = bits;
    out.source_format = format;
    out.source_duration = static_cast<double>(frames) / static_cast<double>(sample_rate);

    if (sample_rate == 16000) {
        out.samples = std::move(mono);
    } else {
        const double ratio = static_cast<double>(sample_rate) / 16000.0;
        const size_t out_frames = static_cast<size_t>(std::llround(frames / ratio));
        out.samples.resize(out_frames);
        for (size_t i = 0; i < out_frames; ++i) {
            const double src = static_cast<double>(i) * ratio;
            const size_t i0 = std::min(static_cast<size_t>(src), frames - 1);
            const size_t i1 = std::min(i0 + 1, frames - 1);
            const double frac = src - static_cast<double>(i0);
            out.samples[i] =
                static_cast<float>(mono[i0] * (1.0 - frac) + mono[i1] * frac);
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// TinyASR processing
// ---------------------------------------------------------------------------

void write_utf8_file(const std::string& path, std::string text) {
    if (!text.empty() && text.back() != '\n') text.push_back('\n');
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Cannot write output file: " + path);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void drain_file_pieces(tinyasr_file* f, std::vector<std::string>& pieces) {
    while (const char* json = tinyasr_file_next(f)) {
        if (!*json) continue;
        std::cout << "  [file] " << json << "\n";
        Json root = parse_json(json);
        if (root.type != Json::Type::Array) continue;
        for (const Json& piece : root.arr) {
            if (const std::string* text = json_string(piece, "text")) pieces.push_back(*text);
        }
    }
}

struct StreamState {
    std::vector<std::string> committed_tokens;
    std::string partial;
    size_t partial_updates = 0;
    size_t commit_events = 0;
    size_t eou_events = 0;
};

void handle_stream_events(const char* json, StreamState& st, std::ostream* raw_log) {
    if (!json || !*json) return;
    if (raw_log) *raw_log << json << '\n';

    Json root = parse_json(json);
    if (root.type != Json::Type::Array) return;
    for (const Json& ev : root.arr) {
        const std::string* type = json_string(ev, "type");
        if (!type) continue;
        if (*type == "commit") {
            std::vector<std::string> words = extract_words(ev.find("words"));
            for (const std::string& w : words) st.committed_tokens.push_back(w);
            ++st.commit_events;
            std::cout << "  [commit] " << join_tokens(words) << "\n";
        } else if (*type == "replace") {
            st.committed_tokens = extract_words(ev.find("words"));
            std::cout << "  [replace] " << join_tokens(st.committed_tokens) << "\n";
        } else if (*type == "partial") {
            std::vector<std::string> tokens = extract_words(ev.find("open"));
            std::vector<std::string> tail = extract_words(ev.find("tail"));
            tokens.insert(tokens.end(), tail.begin(), tail.end());
            std::string text = join_tokens(tokens);
            if (text != st.partial) {
                st.partial = text;
                ++st.partial_updates;
                std::cout << "  [partial] " << st.partial << "\n";
            }
        } else if (*type == "eou") {
            ++st.eou_events;
            const Json* at = ev.find("at");
            const Json* p = ev.find("p");
            std::cout << "  [eou]";
            if (at && at->type == Json::Type::Number) std::cout << " at=" << at->number;
            if (p && p->type == Json::Type::Number) std::cout << " p=" << p->number;
            std::cout << "\n";
        } else {
            std::cout << "  [event:" << *type << "] " << json << "\n";
        }
    }
}

double elapsed_seconds(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

void print_timing(const char* label, double processing_seconds, double audio_seconds) {
    const double ratio = audio_seconds > 0.0 ? processing_seconds / audio_seconds : 0.0;
    const double speed = processing_seconds > 0.0 ? audio_seconds / processing_seconds : 0.0;
    std::cout << label << ": processing=" << processing_seconds << " s, audio=" << audio_seconds
              << " s, processing/audio=" << ratio << " (" << speed << "x realtime)\n";
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc < 6 || argc > 7) {
        std::cerr << "Usage: tinyasr_smoke <asr.tzf> <silero_vad.onnx> <input.wav> <lang> "
                     "<output_prefix> [chunk_ms]\n";
        return 2;
    }

    const std::string asr_path = argv[1];
    const std::string vad_path = argv[2];
    const std::string wav_path = argv[3];
    const std::string lang = argv[4];
    const std::string out_prefix = argv[5];
    int chunk_ms_arg = 0;
    if (argc == 7) {
        try {
            chunk_ms_arg = std::stoi(argv[6]);
        } catch (...) {
            std::cerr << "Invalid chunk_ms: " << argv[6] << "\n";
            return 2;
        }
        if (chunk_ms_arg <= 0) {
            std::cerr << "chunk_ms must be positive\n";
            return 2;
        }
    }

    try {
        Audio audio = load_wav_16k_mono(wav_path);
        std::cout << "WAV: " << wav_path << "\n";
        std::cout << "  source: " << audio.source_rate << " Hz, " << audio.source_channels
                  << " ch, " << audio.source_bits << " bit, format=" << audio.source_format
                  << ", duration=" << audio.source_duration << " s\n";
        std::cout << "  loaded: " << audio.samples.size() << " samples @ 16 kHz mono float\n";

        char err[512] = {};
        std::cout << "TinyASR API version: " << tinyasr_version() << "\n";

        const auto load_t0 = std::chrono::steady_clock::now();
        tinyasr_models* models =
            tinyasr_load_file(asr_path.c_str(), vad_path.c_str(), err, sizeof(err));
        const double load_seconds = elapsed_seconds(load_t0);
        if (!models) {
            std::cerr << "tinyasr_load_file failed: " << err << "\n";
            return 1;
        }
        std::cout << "Model load: " << load_seconds << " s (asr=" << asr_path
                  << ", vad=" << vad_path << ")\n";

        const uint32_t model_chunk_ms = tinyasr_chunk_ms(models);
        std::cout << "Model languages (" << tinyasr_lang_count(models) << "):";
        for (uint32_t i = 0; i < tinyasr_lang_count(models); ++i) {
            std::cout << " " << tinyasr_lang(models, i);
        }
        std::cout << "\n";
        std::cout << "tinyasr_chunk_ms: " << model_chunk_ms << "\n";

        int chunk_ms = chunk_ms_arg > 0 ? chunk_ms_arg : (model_chunk_ms > 0 ? static_cast<int>(model_chunk_ms) : 100);
        const size_t chunk_samples = static_cast<size_t>(chunk_ms) * 16;  // 16 samples per ms @ 16 kHz
        std::cout << "Streaming chunk: " << chunk_ms << " ms (" << chunk_samples << " samples)\n";
        std::cout << "\n";

        // ---- Whole-file API (chunked feeding) ----
        std::cout << "=== File API ===\n";
        {
            const auto t0 = std::chrono::steady_clock::now();
            tinyasr_file* f = tinyasr_file_new(models, lang.c_str(), 0, err, sizeof(err));
            if (!f) {
                std::cerr << "tinyasr_file_new failed: " << err << "\n";
                tinyasr_free(models);
                return 1;
            }
            std::vector<std::string> pieces;
            for (size_t off = 0; off < audio.samples.size(); off += chunk_samples) {
                const size_t n = std::min(chunk_samples, audio.samples.size() - off);
                tinyasr_file_push(f, audio.samples.data() + off, n);
                drain_file_pieces(f, pieces);
            }
            tinyasr_file_finish(f);
            drain_file_pieces(f, pieces);
            tinyasr_file_free(f);

            const double seconds = elapsed_seconds(t0);
            const std::string text = join_tokens(pieces);
            write_utf8_file(out_prefix + ".file.txt", text);
            std::cout << "File text: " << text << "\n";
            std::cout << "Output: " << out_prefix << ".file.txt\n";
            print_timing("File API timing", seconds, audio.source_duration);
        }
        std::cout << "\n";

        // ---- Live streaming API ----
        std::cout << "=== Streaming API ===\n";
        {
            const auto t0 = std::chrono::steady_clock::now();
            tinyasr_session* s =
                tinyasr_session_new(models, lang.c_str(), nullptr, 0, 0, err, sizeof(err));
            if (!s) {
                std::cerr << "tinyasr_session_new failed: " << err << "\n";
                tinyasr_free(models);
                return 1;
            }
            StreamState st;
            std::ofstream raw_log(out_prefix + ".stream.events.jsonl", std::ios::binary);
            for (size_t off = 0; off < audio.samples.size(); off += chunk_samples) {
                const size_t n = std::min(chunk_samples, audio.samples.size() - off);
                handle_stream_events(tinyasr_session_push(s, audio.samples.data() + off, n), st,
                                     &raw_log);
            }
            handle_stream_events(tinyasr_session_finish(s), st, &raw_log);
            tinyasr_session_free(s);
            raw_log.flush();

            const double seconds = elapsed_seconds(t0);
            const std::string text = join_tokens(st.committed_tokens);
            write_utf8_file(out_prefix + ".stream.txt", text);
            std::cout << "Stream text: " << text << "\n";
            std::cout << "  commit_events=" << st.commit_events
                      << " partial_updates=" << st.partial_updates
                      << " eou_events=" << st.eou_events << "\n";
            std::cout << "Output: " << out_prefix << ".stream.txt (raw events: " << out_prefix
                      << ".stream.events.jsonl)\n";
            print_timing("Streaming API timing", seconds, audio.source_duration);
        }

        tinyasr_free(models);
        std::cout << "\nDone.\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
