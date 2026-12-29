#include "transcript/transcript.h"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace plc {
namespace {

bool starts_with(const std::string& s, const char* prefix) {
    return s.rfind(prefix, 0) == 0;
}

bool is_punctuation_codepoint(uint32_t cp) {
    // ASCII punctuation and symbols: ! " # $ % & ' ( ) * + , - . / : ; < = > ? @ [ \ ] ^ _ ` { | } ~
    if (cp <= 0x7F) {
        return (cp >= 0x21 && cp <= 0x2F) || (cp >= 0x3A && cp <= 0x40) ||
               (cp >= 0x5B && cp <= 0x60) || (cp >= 0x7B && cp <= 0x7E);
    }

    // Latin-1 punctuation/symbols commonly used with text (¡ « » ¿ · § ¶ etc.).
    if (cp == 0x00A1 || cp == 0x00AB || cp == 0x00B7 || cp == 0x00BB || cp == 0x00BF ||
        cp == 0x00A7 || cp == 0x00B6) {
        return true;
    }

    // Arabic/Persian punctuation: ، ؛ ؟ ۔ ٪ ٫ ٬ ٭ and ornate parentheses.
    if (cp == 0x060C || cp == 0x061B || cp == 0x061F || cp == 0x066A || cp == 0x066B ||
        cp == 0x066C || cp == 0x066D || cp == 0x06D4 || cp == 0xFD3E || cp == 0xFD3F) {
        return true;
    }

    // General punctuation: dashes, quotes, ellipsis, bullet, etc. U+200C (ZWNJ) and
    // U+200D (ZWJ) are format characters, not punctuation, and must be preserved.
    if (cp == 0x200C || cp == 0x200D) return false;
    if ((cp >= 0x2010 && cp <= 0x2027) || (cp >= 0x2030 && cp <= 0x205E)) return true;

    // CJK punctuation, vertical forms, compatibility forms and fullwidth punctuation.
    if (cp >= 0x2E00 && cp <= 0x2E7F) return true;
    if (cp >= 0x3001 && cp <= 0x303F) return true;
    if (cp >= 0xFE10 && cp <= 0xFE1F) return true;
    if (cp >= 0xFE30 && cp <= 0xFE6F) return true;
    if ((cp >= 0xFF01 && cp <= 0xFF0F) || (cp >= 0xFF1A && cp <= 0xFF20) ||
        (cp >= 0xFF3B && cp <= 0xFF40) || (cp >= 0xFF5B && cp <= 0xFF65)) {
        return true;
    }
    return false;
}

bool decode_utf8(const std::string& s, std::size_t& i, uint32_t& cp) {
    const unsigned char first = static_cast<unsigned char>(s[i]);
    if (first < 0x80) {
        cp = first;
        ++i;
        return true;
    }

    int extra = 0;
    uint32_t value = 0;
    if ((first & 0xE0) == 0xC0) {
        extra = 1;
        value = first & 0x1F;
    } else if ((first & 0xF0) == 0xE0) {
        extra = 2;
        value = first & 0x0F;
    } else if ((first & 0xF8) == 0xF0) {
        extra = 3;
        value = first & 0x07;
    } else {
        // Invalid lead byte: skip it rather than passing broken UTF-8 through.
        ++i;
        return false;
    }

    if (i + static_cast<std::size_t>(extra) >= s.size()) {
        ++i;
        return false;
    }
    for (int k = 1; k <= extra; ++k) {
        const unsigned char next = static_cast<unsigned char>(s[i + static_cast<std::size_t>(k)]);
        if ((next & 0xC0) != 0x80) {
            ++i;
            return false;
        }
        value = (value << 6) | (next & 0x3F);
    }
    i += static_cast<std::size_t>(extra + 1);
    cp = value;
    return true;
}

void append_utf8(std::string& out, uint32_t cp) {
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

bool is_ascii_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

bool has_non_whitespace(const std::string& s) {
    return std::any_of(s.begin(), s.end(),
                       [](char c) { return !is_ascii_whitespace(c); });
}

std::vector<SpeechWord> sanitize_words(const std::vector<SpeechWord>& words) {
    std::vector<SpeechWord> out;
    out.reserve(words.size());
    for (const SpeechWord& word : words) {
        SpeechWord sanitized = word;
        sanitized.text = stripPunctuation(word.text);
        if (!has_non_whitespace(sanitized.text)) continue;
        out.push_back(std::move(sanitized));
    }
    return out;
}

bool starts_with_closing_punctuation(const std::string& token) {
    if (token.empty()) return false;
    const char c = token.front();
    if (c == '.' || c == ',' || c == '!' || c == '?' || c == ';' || c == ':' || c == ')' ||
        c == ']' || c == '}' || c == '%') {
        return true;
    }
    // Persian comma U+060C, semicolon U+061B, question mark U+061F, Arabic full stop U+06D4,
    // right guillemet U+00BB, right double quote U+201D.
    static const char* const kClosing[] = {"\xD8\x8C", "\xD8\x9B", "\xD8\x9F", "\xDB\x94",
                                           "\xC2\xBB", "\xE2\x80\x9D"};
    for (const char* p : kClosing) {
        if (starts_with(token, p)) return true;
    }
    return false;
}

bool ends_with_zwnj(const std::string& s) {
    return s.size() >= 3 && s.compare(s.size() - 3, 3, "\xE2\x80\x8C") == 0;
}

bool starts_with_zwnj(const std::string& s) {
    return starts_with(s, "\xE2\x80\x8C");
}

}  // namespace

std::string stripPunctuation(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const std::size_t start = i;
        uint32_t cp = 0;
        if (!decode_utf8(text, i, cp)) {
            // Skip an invalid byte sequence; valid UTF-8 is preserved unchanged.
            continue;
        }
        if (cp == 0xFEFF) continue;  // BOM / zero-width no-break space
        if (is_punctuation_codepoint(cp)) continue;
        out.append(text, start, i - start);
    }
    return out;
}

std::string joinTokenTexts(const std::vector<std::string>& tokens) {
    std::string out;
    for (const std::string& token : tokens) {
        if (token.empty()) continue;
        if (!out.empty()) {
            const char last = out.back();
            const bool no_space = last == '\n' || last == ' ' || token.front() == ' ' ||
                                  token.front() == '\n' ||
                                  starts_with_closing_punctuation(token) ||
                                  starts_with_zwnj(token) || ends_with_zwnj(out);
            if (!no_space) out.push_back(' ');
        }
        out += token;
    }
    return out;
}

std::string joinWordTexts(const std::vector<SpeechWord>& words) {
    std::vector<std::string> tokens;
    tokens.reserve(words.size());
    for (const SpeechWord& word : words) tokens.push_back(word.text);
    return joinTokenTexts(tokens);
}

TranscriptDelta Transcript::apply(const RecognitionUpdate& update) {
    TranscriptDelta delta;

    if (update.replace_all) {
        committed_words_ = sanitize_words(update.replacement_words);
        std::string new_text = joinWordTexts(committed_words_);
        if (new_text != committed_text_) {
            committed_text_ = std::move(new_text);
            delta.committed_changed = true;
            delta.replaced_all = true;
            delta.committed_delta = committed_text_;
        }
    } else if (!update.committed_words.empty()) {
        std::vector<SpeechWord> sanitized = sanitize_words(update.committed_words);
        committed_words_.insert(committed_words_.end(),
                                std::make_move_iterator(sanitized.begin()),
                                std::make_move_iterator(sanitized.end()));
        std::string new_text = joinWordTexts(committed_words_);
        if (new_text != committed_text_) {
            if (new_text.size() > committed_text_.size() &&
                new_text.compare(0, committed_text_.size(), committed_text_) == 0) {
                delta.committed_delta = new_text.substr(committed_text_.size());
            } else {
                // Defensive fallback; committed words only grow in append mode.
                delta.committed_delta = new_text;
                delta.replaced_all = true;
            }
            committed_text_ = std::move(new_text);
            delta.committed_changed = true;
        }
    }

    if (update.partial_changed) {
        partial_words_ = sanitize_words(update.partial_words);
        std::string new_partial = joinWordTexts(partial_words_);
        if (new_partial != partial_text_) {
            partial_text_ = std::move(new_partial);
            delta.partial_changed = true;
            delta.partial_text = partial_text_;
        }
    }

    return delta;
}

void Transcript::clear() {
    committed_words_.clear();
    partial_words_.clear();
    committed_text_.clear();
    partial_text_.clear();
}

std::string Transcript::displayText() const {
    if (committed_text_.empty()) return partial_text_;
    if (partial_text_.empty()) return committed_text_;
    return committed_text_ + " " + partial_text_;
}

std::string Transcript::displayTextLimited(std::size_t max_words) const {
    const std::size_t committed_count = committed_words_.size();
    const std::size_t partial_count = partial_words_.size();
    const std::size_t total = committed_count + partial_count;
    if (total == 0) return {};
    if (max_words == 0 || total <= max_words) return displayText();

    // Display the page containing the newest recognized word (partial if present,
    // otherwise the last committed word). Anchoring on the first partial word
    // instead would freeze the page while a long partial result grows and make it
    // jump to the last page only when the result commits, skipping middle words.
    const std::size_t anchor = total - 1;
    const std::size_t page_start = (anchor / max_words) * max_words;
    const std::size_t page_end = std::min(total, page_start + max_words);

    std::vector<std::string> tokens;
    tokens.reserve(page_end - page_start);
    for (std::size_t i = page_start; i < page_end; ++i) {
        tokens.push_back(i < committed_count ? committed_words_[i].text
                                             : partial_words_[i - committed_count].text);
    }
    return joinTokenTexts(tokens);
}

}  // namespace plc
