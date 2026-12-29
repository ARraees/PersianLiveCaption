// Integration test: TinyAsrRecognizer + Transcript + TxtFileWriter on a WAV file.
//
// Usage:
//   tinyasr_streaming_test <asr.tzf> <silero_vad.onnx> <input.wav> <lang> <output_prefix> [chunk_ms]

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "audio/wav_reader.h"
#include "output/txt_file_writer.h"
#include "speech/tinyasr_recognizer.h"
#include "transcript/transcript.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    if (argc < 6 || argc > 7) {
        std::cerr << "Usage: tinyasr_streaming_test <asr.tzf> <silero_vad.onnx> <input.wav> "
                     "<lang> <output_prefix> [chunk_ms]\n";
        return 2;
    }

    const std::string asr_path = argv[1];
    const std::string vad_path = argv[2];
    const std::string wav_path = argv[3];
    const std::string lang = argv[4];
    const std::string out_prefix = argv[5];

    int chunk_ms = 0;
    if (argc == 7) {
        try {
            chunk_ms = std::stoi(argv[6]);
        } catch (...) {
            std::cerr << "Invalid chunk_ms\n";
            return 2;
        }
    }

    plc::WavAudio audio;
    std::string error;
    if (!plc::loadWav16kMono(wav_path, audio, error)) {
        std::cerr << "loadWav16kMono failed: " << error << "\n";
        return 1;
    }
    std::cout << "Audio: " << audio.samples.size() << " samples, " << audio.source_duration
              << " s (" << audio.source_sample_rate << " Hz, " << audio.source_channels
              << " ch, " << audio.source_bits << " bit)\n";

    plc::TinyAsrRecognizer recognizer;
    if (!recognizer.loadModels(asr_path, vad_path, error)) {
        std::cerr << "loadModels failed: " << error << "\n";
        return 1;
    }

    std::cout << "TinyASR API version: " << plc::TinyAsrRecognizer::apiVersion() << "\n";
    std::cout << "Languages:";
    for (const std::string& code : recognizer.modelLanguages()) std::cout << " " << code;
    std::cout << "\n";

    if (chunk_ms <= 0) {
        const uint32_t recommended = recognizer.recommendedChunkMs();
        chunk_ms = recommended > 0 ? static_cast<int>(recommended) : 100;
    }
    const size_t chunk_samples = static_cast<size_t>(chunk_ms) * 16;
    std::cout << "Chunk: " << chunk_ms << " ms (" << chunk_samples << " samples)\n";

    plc::TxtFileWriter writer;
    if (!writer.open(out_prefix + ".txt", false, error)) {
        std::cerr << "TxtFileWriter::open failed: " << error << "\n";
        return 1;
    }

    if (!recognizer.start(lang, error)) {
        std::cerr << "start failed: " << error << "\n";
        return 1;
    }

    const auto t0 = std::chrono::steady_clock::now();
    plc::Transcript transcript;
    size_t partial_updates = 0;
    size_t commit_updates = 0;

    auto apply_update = [&](const plc::RecognitionUpdate& update) -> bool {
        const plc::TranscriptDelta delta = transcript.apply(update);
        if (delta.partial_changed) ++partial_updates;
        if (delta.committed_changed) {
            ++commit_updates;
            const bool ok = delta.replaced_all ? writer.rewrite(delta.committed_delta, error)
                                               : writer.append(delta.committed_delta, error);
            if (!ok) {
                std::cerr << "TXT write failed: " << error << "\n";
                return false;
            }
        }
        return true;
    };

    for (size_t off = 0; off < audio.samples.size(); off += chunk_samples) {
        const size_t count = std::min(chunk_samples, audio.samples.size() - off);
        plc::RecognitionUpdate update;
        if (!recognizer.push(audio.samples.data() + off, count, update, error)) {
            std::cerr << "push failed: " << error << "\n";
            return 1;
        }
        if (!apply_update(update)) return 1;
    }

    {
        plc::RecognitionUpdate update;
        if (!recognizer.finish(update, error)) {
            std::cerr << "finish failed: " << error << "\n";
            return 1;
        }
        if (!apply_update(update)) return 1;
    }

    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    writer.close();

    std::cout << "Committed text: " << transcript.committedText() << "\n";
    std::cout << "Output: " << out_prefix << ".txt\n";
    std::cout << "Updates: committed=" << commit_updates << " partial=" << partial_updates << "\n";
    const double ratio = audio.source_duration > 0.0 ? seconds / audio.source_duration : 0.0;
    const double speed = seconds > 0.0 ? audio.source_duration / seconds : 0.0;
    std::cout << "Timing: processing=" << seconds << " s, audio=" << audio.source_duration
              << " s, processing/audio=" << ratio << " (" << speed << "x realtime)\n";

    if (transcript.committedText().empty()) {
        std::cerr << "No committed text was produced\n";
        return 1;
    }
    return 0;
}
