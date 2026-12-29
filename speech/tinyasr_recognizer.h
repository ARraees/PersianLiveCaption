#pragma once

#include "speech/speech_recognizer.h"

#include <cstdint>
#include <string>
#include <vector>

struct tinyasr_models;
struct tinyasr_session;

namespace plc {

// Adapter over TinyASR's C streaming API (live session, not the whole-file API).
// Models are loaded once from local files (offline); multiple sequential sessions can reuse them.
class TinyAsrRecognizer final : public ISpeechRecognizer {
public:
    TinyAsrRecognizer() = default;
    ~TinyAsrRecognizer() override;

    TinyAsrRecognizer(const TinyAsrRecognizer&) = delete;
    TinyAsrRecognizer& operator=(const TinyAsrRecognizer&) = delete;

    // Loads uncompressed model files (.tzf and silero_vad.onnx). Paths are UTF-8/ANSI local paths.
    bool loadModels(const std::string& asr_model_path, const std::string& vad_model_path,
                    std::string& error);
    bool modelsLoaded() const { return models_ != nullptr; }

    static uint32_t apiVersion();
    std::vector<std::string> modelLanguages() const;
    uint32_t recommendedChunkMs() const;

    bool start(const std::string& language, std::string& error) override;
    bool push(const float* samples, size_t count, RecognitionUpdate& update,
              std::string& error) override;
    bool finish(RecognitionUpdate& update, std::string& error) override;
    void stop() override;

    bool active() const { return session_ != nullptr; }

private:
    bool applyEventsJson(const char* json, RecognitionUpdate& update, std::string& error);
    void resetPartialTracking();

    tinyasr_models* models_ = nullptr;
    tinyasr_session* session_ = nullptr;
    std::string last_partial_key_;
    bool has_partial_ = false;
};

}  // namespace plc
