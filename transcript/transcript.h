#pragma once

#include "speech/speech_recognizer.h"

#include <cstddef>
#include <string>
#include <vector>

namespace plc {

// Joins token strings with single spaces, but avoids spaces before closing punctuation
// and around zero-width non-joiners (Persian ZWNJ).
std::string joinTokenTexts(const std::vector<std::string>& tokens);
std::string joinWordTexts(const std::vector<SpeechWord>& words);

// Removes Unicode punctuation (including Persian punctuation such as ، ؛ ؟ and
// ASCII . ? ! ,) from a UTF-8 token. Letters, digits, spaces and ZWNJ are kept.
std::string stripPunctuation(const std::string& text);

// Result of applying a recognizer update to the transcript.
struct TranscriptDelta {
    bool committed_changed = false;
    // When true, committed_delta is the full new committed text (rewrite the TXT file).
    // Otherwise committed_delta is text to append.
    bool replaced_all = false;
    std::string committed_delta;

    bool partial_changed = false;
    std::string partial_text;
};

// Owns committed and tentative (partial) recognition results.
// Partial results are temporary and replaceable; committed words are final and never duplicated.
class Transcript {
public:
    TranscriptDelta apply(const RecognitionUpdate& update);
    void clear();

    const std::vector<SpeechWord>& committedWords() const { return committed_words_; }
    const std::vector<SpeechWord>& partialWords() const { return partial_words_; }
    const std::string& committedText() const { return committed_text_; }
    const std::string& partialText() const { return partial_text_; }

    // Committed text followed by the current partial text (what a subtitle could show).
    std::string displayText() const;

    // Subtitle page limited to max_words words (0 = unlimited). Words are paged by
    // their position in the committed/partial stream; once a page is full, the next
    // word starts a fresh page so the subtitle source clears and refills.
    std::string displayTextLimited(std::size_t max_words) const;

private:
    std::vector<SpeechWord> committed_words_;
    std::vector<SpeechWord> partial_words_;
    std::string committed_text_;
    std::string partial_text_;
};

}  // namespace plc
