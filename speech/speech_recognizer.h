#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace plc {

struct SpeechWord {
    std::string text;
    double start = 0.0;
    double end = 0.0;
};

// Result of one call into a streaming speech recognizer.
struct RecognitionUpdate {
    // Words finalized by this call. Append them to the committed transcript.
    std::vector<SpeechWord> committed_words;

    // Full-context "replace" event: replaces all committed words of the session.
    bool replace_all = false;
    std::vector<SpeechWord> replacement_words;

    // Tentative text changed: partial_words replaces the previous partial result.
    bool partial_changed = false;
    std::vector<SpeechWord> partial_words;
};

// Replaceable speech engine interface. Implementations are not required to be thread-safe;
// the speech worker thread owns one instance.
class ISpeechRecognizer {
public:
    virtual ~ISpeechRecognizer() = default;

    // Starts a new recognition stream for exactly one language code (e.g. "fa").
    virtual bool start(const std::string& language, std::string& error) = 0;

    // Feeds 16 kHz mono float samples in [-1, 1]. Never called from an OBS audio callback
    // directly; a dedicated worker thread drains the audio queue into this method.
    virtual bool push(const float* samples, size_t count, RecognitionUpdate& update,
                      std::string& error) = 0;

    // Flushes the stream at end of input.
    virtual bool finish(RecognitionUpdate& update, std::string& error) = 0;

    // Stops the current stream and releases per-stream resources.
    virtual void stop() = 0;
};

}  // namespace plc
