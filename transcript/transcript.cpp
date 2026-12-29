#include "transcript/transcript.h"

#include <algorithm>

namespace plc {
namespace {

bool starts_with(const std::string& s, const char* prefix) {
    return s.rfind(prefix, 0) == 0;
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
        committed_words_ = update.replacement_words;
        std::string new_text = joinWordTexts(committed_words_);
        if (new_text != committed_text_) {
            committed_text_ = std::move(new_text);
            delta.committed_changed = true;
            delta.replaced_all = true;
            delta.committed_delta = committed_text_;
        }
    } else if (!update.committed_words.empty()) {
        committed_words_.insert(committed_words_.end(), update.committed_words.begin(),
                                update.committed_words.end());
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
        partial_words_ = update.partial_words;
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

    // A partial result starts at the next global word index, so anchor the active
    // page there; otherwise anchor it at the last committed word. This keeps each
    // word on exactly one page even while partial results are revised.
    const std::size_t anchor = partial_count > 0 ? committed_count : committed_count - 1;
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
