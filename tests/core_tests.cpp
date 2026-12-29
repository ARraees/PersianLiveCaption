// Unit tests for transcript management and TXT output (no OBS / model dependency).

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "audio/audio_ring_buffer.h"
#include "audio/streaming_resampler.h"
#include "output/txt_file_writer.h"
#include "speech/speech_recognizer.h"
#include "transcript/transcript.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void check(bool condition, int line, const char* expression) {
    if (!condition) {
        ++g_failures;
        std::cerr << "CHECK failed at line " << line << ": " << expression << "\n";
    }
}

void check_eq(const std::string& actual, const std::string& expected, int line,
              const char* actual_expr, const char* expected_expr) {
    if (actual != expected) {
        ++g_failures;
        std::cerr << "CHECK_EQ failed at line " << line << ": " << actual_expr << " != "
                  << expected_expr << "\n  actual.size=" << actual.size()
                  << " expected.size=" << expected.size() << "\n";
    }
}

#define CHECK(cond) check((cond), __LINE__, #cond)
#define CHECK_EQ(actual, expected) check_eq((actual), (expected), __LINE__, #actual, #expected)

std::string read_binary_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::vector<plc::SpeechWord> words(std::initializer_list<const char*> texts) {
    std::vector<plc::SpeechWord> out;
    for (const char* text : texts) out.push_back(plc::SpeechWord{text, 0.0, 0.0});
    return out;
}

void test_join_token_texts() {
    using plc::joinTokenTexts;
    CHECK_EQ(joinTokenTexts({"سلام", "دنیا"}), "سلام دنیا");
    CHECK_EQ(joinTokenTexts({"می‌آید،", "باشد."}), "می‌آید، باشد.");
    CHECK_EQ(joinTokenTexts({"سلام", ".", "حال", "شما؟"}), "سلام. حال شما؟");
    CHECK_EQ(joinTokenTexts({"سلام", "،", "خوبی", "؟"}), "سلام، خوبی؟");
    CHECK_EQ(joinTokenTexts({"سلام", "OBS", "خوب"}), "سلام OBS خوب");

    const std::string zwnj = "\xE2\x80\x8C";
    CHECK_EQ(joinTokenTexts({std::string("می"), zwnj + "روم"}), "می" + zwnj + "روم");
    CHECK_EQ(joinTokenTexts({}), "");
}

void test_strip_punctuation() {
    using plc::stripPunctuation;
    const std::string zwnj = "\xE2\x80\x8C";

    // ASCII and Persian punctuation are removed from tokens.
    CHECK_EQ(stripPunctuation("سلام."), "سلام");
    CHECK_EQ(stripPunctuation("خوبی؟"), "خوبی");
    CHECK_EQ(stripPunctuation("چطوری!"), "چطوری");
    CHECK_EQ(stripPunctuation("می‌آید،"), "می‌آید");
    CHECK_EQ(stripPunctuation("OBS?"), "OBS");
    CHECK_EQ(stripPunctuation("«سلام»"), "سلام");
    CHECK_EQ(stripPunctuation("(تست)"), "تست");
    CHECK_EQ(stripPunctuation("..."), "");
    CHECK_EQ(stripPunctuation("؟ ! ، ."), "   ");

    // Digits, English letters, Persian letters and ZWNJ are preserved.
    CHECK_EQ(stripPunctuation("۱۲۳"), "۱۲۳");
    CHECK_EQ(stripPunctuation("2026"), "2026");
    CHECK_EQ(stripPunctuation(std::string("می") + zwnj + "روم."),
             std::string("می") + zwnj + "روم");

    // Multi-word punctuation removal inside a token.
    CHECK_EQ(stripPunctuation("سلام،دنیا!"), "سلامدنیا");
}

void test_transcript_partial_and_committed() {
    plc::Transcript transcript;

    plc::RecognitionUpdate partial;
    partial.partial_changed = true;
    partial.partial_words = words({"سلام", "دنیا"});
    plc::TranscriptDelta d1 = transcript.apply(partial);
    CHECK(d1.partial_changed);
    CHECK(!d1.committed_changed);
    CHECK_EQ(d1.partial_text, "سلام دنیا");
    CHECK_EQ(transcript.committedText(), "");
    CHECK_EQ(transcript.partialText(), "سلام دنیا");
    CHECK_EQ(transcript.displayText(), "سلام دنیا");

    // Partial text must not leak into committed text or TXT deltas.
    plc::RecognitionUpdate commit1;
    commit1.committed_words = words({"سلام", "دنیا"});
    commit1.partial_changed = true;
    plc::TranscriptDelta d2 = transcript.apply(commit1);
    CHECK(d2.committed_changed);
    CHECK(!d2.replaced_all);
    CHECK_EQ(d2.committed_delta, "سلام دنیا");
    CHECK(d2.partial_changed);
    CHECK_EQ(d2.partial_text, "");
    CHECK_EQ(transcript.committedText(), "سلام دنیا");
    CHECK_EQ(transcript.partialText(), "");

    // Appending more committed words produces only the new suffix (with a leading space).
    // Punctuation from the recognizer is dropped before it reaches any text output.
    plc::RecognitionUpdate commit2;
    commit2.committed_words = words({"چطوری؟"});
    plc::TranscriptDelta d3 = transcript.apply(commit2);
    CHECK(d3.committed_changed);
    CHECK_EQ(d3.committed_delta, " چطوری");
    CHECK_EQ(transcript.committedText(), "سلام دنیا چطوری");

    // New partial text after committed text.
    plc::RecognitionUpdate partial2;
    partial2.partial_changed = true;
    partial2.partial_words = words({"خوبم،", "مرسی!"});
    plc::TranscriptDelta d4 = transcript.apply(partial2);
    CHECK(d4.partial_changed);
    CHECK_EQ(d4.partial_text, "خوبم مرسی");
    CHECK_EQ(transcript.committedText(), "سلام دنیا چطوری");
    CHECK_EQ(transcript.displayText(), "سلام دنیا چطوری خوبم مرسی");

    // Same partial content again produces no delta.
    plc::TranscriptDelta d5 = transcript.apply(partial2);
    CHECK(!d5.partial_changed);
    CHECK(!d5.committed_changed);

    // Punctuation-only tokens are dropped and never add spaces or TXT deltas.
    plc::RecognitionUpdate punct_commit;
    punct_commit.committed_words = words({"!", "،", "."});
    plc::TranscriptDelta d_punct = transcript.apply(punct_commit);
    CHECK(!d_punct.committed_changed);
    CHECK_EQ(transcript.committedText(), "سلام دنیا چطوری");
    CHECK_EQ(transcript.displayText(), "سلام دنیا چطوری خوبم مرسی");

    // Full-context replacement replaces all committed words, also punctuation-free.
    plc::RecognitionUpdate replace;
    replace.replace_all = true;
    replace.replacement_words = words({"سلام", "دنیا", "!"});
    plc::TranscriptDelta d6 = transcript.apply(replace);
    CHECK(d6.committed_changed);
    CHECK(d6.replaced_all);
    CHECK_EQ(d6.committed_delta, "سلام دنیا");
    CHECK_EQ(transcript.committedText(), "سلام دنیا");

    transcript.clear();
    CHECK_EQ(transcript.committedText(), "");
    CHECK_EQ(transcript.partialText(), "");
    CHECK_EQ(transcript.displayText(), "");
}

void test_transcript_max_words() {
    plc::Transcript transcript;
    plc::RecognitionUpdate commit1;
    commit1.committed_words = words({"w1", "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10"});
    transcript.apply(commit1);
    CHECK_EQ(transcript.displayTextLimited(10), "w1 w2 w3 w4 w5 w6 w7 w8 w9 w10");
    CHECK_EQ(transcript.displayTextLimited(0), "w1 w2 w3 w4 w5 w6 w7 w8 w9 w10");

    // Word 11 starts a new page: the subtitle source clears and refills.
    plc::RecognitionUpdate partial;
    partial.partial_changed = true;
    partial.partial_words = words({"w11"});
    transcript.apply(partial);
    CHECK_EQ(transcript.displayTextLimited(10), "w11");
    CHECK_EQ(transcript.displayText(), "w1 w2 w3 w4 w5 w6 w7 w8 w9 w10 w11");

    partial.partial_words = words({"w11", "w12", "w13"});
    transcript.apply(partial);
    CHECK_EQ(transcript.displayTextLimited(10), "w11 w12 w13");

    plc::RecognitionUpdate commit2;
    commit2.committed_words = words({"w11", "w12", "w13"});
    commit2.partial_changed = true;
    commit2.partial_words = {};
    transcript.apply(commit2);
    CHECK_EQ(transcript.displayTextLimited(10), "w11 w12 w13");

    plc::RecognitionUpdate commit3;
    commit3.committed_words = words({"w14", "w15", "w16", "w17", "w18", "w19", "w20"});
    transcript.apply(commit3);
    CHECK_EQ(transcript.displayTextLimited(10), "w11 w12 w13 w14 w15 w16 w17 w18 w19 w20");

    plc::RecognitionUpdate partial2;
    partial2.partial_changed = true;
    partial2.partial_words = words({"w21", "w22"});
    transcript.apply(partial2);
    CHECK_EQ(transcript.displayTextLimited(10), "w21 w22");

    // Unlimited keeps the full text while the limited view is paged.
    CHECK_EQ(transcript.displayTextLimited(0),
             "w1 w2 w3 w4 w5 w6 w7 w8 w9 w10 w11 w12 w13 w14 w15 w16 w17 w18 w19 w20 w21 w22");
    CHECK_EQ(transcript.displayTextLimited(1), "w22");
    CHECK_EQ(transcript.displayTextLimited(2), "w21 w22");

    // A page made of committed and partial words is capped at max_words.
    plc::Transcript mixed;
    plc::RecognitionUpdate mixed_commit;
    mixed_commit.committed_words = words({"a1", "a2", "a3", "a4", "a5", "a6", "a7"});
    mixed.apply(mixed_commit);
    plc::RecognitionUpdate mixed_partial;
    mixed_partial.partial_changed = true;
    mixed_partial.partial_words = words({"a8", "a9"});
    mixed.apply(mixed_partial);
    CHECK_EQ(mixed.displayTextLimited(10), "a1 a2 a3 a4 a5 a6 a7 a8 a9");
    mixed_partial.partial_words = words({"a8", "a9", "a10", "a11"});
    mixed.apply(mixed_partial);
    CHECK_EQ(mixed.displayTextLimited(10), "a11");

    // Regression: while speech is still partial (no commit yet), reaching the
    // page limit must advance the page immediately instead of staying locked on
    // the first page and jumping over intermediate words when a commit arrives.
    plc::Transcript streaming;
    plc::RecognitionUpdate streaming_commit;
    streaming_commit.committed_words = words({"s1", "s2", "s3", "s4"});
    streaming.apply(streaming_commit);
    plc::RecognitionUpdate streaming_partial;
    streaming_partial.partial_changed = true;
    streaming_partial.partial_words = words({"s5"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s1 s2 s3 s4 s5");

    streaming_partial.partial_words = words({"s5", "s6"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s6");

    streaming_partial.partial_words = words({"s5", "s6", "s7"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s6 s7");

    streaming_partial.partial_words = words({"s5", "s6", "s7", "s8", "s9", "s10"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s6 s7 s8 s9 s10");

    streaming_partial.partial_words = words({"s5", "s6", "s7", "s8", "s9", "s10", "s11"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s11");

    // Committing those words keeps the current page and continues on the next one.
    plc::RecognitionUpdate streaming_commit2;
    streaming_commit2.committed_words = words({"s5", "s6", "s7", "s8", "s9", "s10", "s11"});
    streaming_commit2.partial_changed = true;
    streaming_commit2.partial_words = {};
    streaming.apply(streaming_commit2);
    CHECK_EQ(streaming.displayTextLimited(5), "s11");

    streaming_partial.partial_words = words({"s12", "s13"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s11 s12 s13");

    streaming_partial.partial_words = words({"s12", "s13", "s14", "s15"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s11 s12 s13 s14 s15");

    streaming_partial.partial_words = words({"s12", "s13", "s14", "s15", "s16"});
    streaming.apply(streaming_partial);
    CHECK_EQ(streaming.displayTextLimited(5), "s16");
    CHECK_EQ(streaming.displayTextLimited(0),
             "s1 s2 s3 s4 s5 s6 s7 s8 s9 s10 s11 s12 s13 s14 s15 s16");

    // Mixed page: committed words at the start of a page plus partial words.
    plc::Transcript mixed_page;
    plc::RecognitionUpdate mixed_page_commit;
    mixed_page_commit.committed_words = words({"m1", "m2", "m3", "m4", "m5", "m6", "m7"});
    mixed_page.apply(mixed_page_commit);
    plc::RecognitionUpdate mixed_page_partial;
    mixed_page_partial.partial_changed = true;
    mixed_page_partial.partial_words = words({"m8", "m9"});
    mixed_page.apply(mixed_page_partial);
    CHECK_EQ(mixed_page.displayTextLimited(5), "m6 m7 m8 m9");

    // Punctuation tokens do not consume the max-words budget or start a new page.
    plc::Transcript punct_page;
    plc::RecognitionUpdate punct_commit;
    punct_commit.committed_words = words({"p1.", "p2،", "!", "p3؟", "p4", "p5"});
    punct_page.apply(punct_commit);
    CHECK(punct_page.committedWords().size() == 5u);
    CHECK_EQ(punct_page.committedText(), "p1 p2 p3 p4 p5");
    CHECK_EQ(punct_page.displayTextLimited(5), "p1 p2 p3 p4 p5");

    plc::RecognitionUpdate punct_partial;
    punct_partial.partial_changed = true;
    punct_partial.partial_words = words({".", "p6?", "..."});
    punct_page.apply(punct_partial);
    CHECK(punct_page.partialWords().size() == 1u);
    CHECK_EQ(punct_page.displayTextLimited(5), "p6");
    CHECK_EQ(punct_page.displayText(), "p1 p2 p3 p4 p5 p6");
}

void test_txt_file_writer() {
    namespace fs = std::filesystem;
    const fs::path path = fs::temp_directory_path() / "plc_core_tests_output.txt";
    std::error_code ec;
    fs::remove(path, ec);

    plc::TxtFileWriter writer;
    std::string error;
    CHECK(writer.open(path.string(), false, error));
    CHECK(writer.isOpen());

    CHECK(writer.append("سلام", error));
    CHECK(writer.append(" دنیا", error));
    writer.close();
    CHECK(!writer.isOpen());
    CHECK_EQ(read_binary_file(path.string()), "سلام دنیا");

    // Must be UTF-8 without BOM.
    const std::string bytes = read_binary_file(path.string());
    CHECK(bytes.size() >= 3);
    CHECK(!(static_cast<unsigned char>(bytes[0]) == 0xEF &&
            static_cast<unsigned char>(bytes[1]) == 0xBB &&
            static_cast<unsigned char>(bytes[2]) == 0xBF));

    // Append mode keeps existing content.
    CHECK(writer.open(path.string(), true, error));
    CHECK(writer.append("!", error));
    writer.close();
    CHECK_EQ(read_binary_file(path.string()), "سلام دنیا!");

    // Rewrite replaces the whole file.
    CHECK(writer.open(path.string(), true, error));
    CHECK(writer.rewrite("فقط", error));
    writer.close();
    CHECK_EQ(read_binary_file(path.string()), "فقط");

    // Error paths.
    plc::TxtFileWriter closed_writer;
    CHECK(!closed_writer.append("x", error));
    CHECK(!error.empty());

    fs::remove(path, ec);
}

void test_audio_ring_buffer() {
    plc::AudioRingBuffer ring;
    ring.reset(5);

    const float a[] = {1, 2, 3, 4};
    CHECK(ring.write(a, 4) == 4);
    CHECK(ring.available() == 4);
    CHECK(ring.droppedSamples() == 0);

    // Not enough space: writes 1 sample and drops the rest (newest dropped).
    const float b[] = {5, 6, 7};
    CHECK(ring.write(b, 3) == 1);
    CHECK(ring.droppedSamples() == 2);
    CHECK(ring.available() == 5);

    float out[8] = {};
    CHECK(ring.read(out, 2) == 2);
    CHECK(out[0] == 1.0f && out[1] == 2.0f);
    CHECK(ring.available() == 3);

    // Wraps around the end of the backing buffer. Only 2 slots are free, so
    // the third sample is dropped and accounted for.
    const float c[] = {8, 9, 10};
    CHECK(ring.write(c, 3) == 2);
    CHECK(ring.droppedSamples() == 3);
    CHECK(ring.available() == 5);

    CHECK(ring.read(out, 8) == 5);
    CHECK(out[0] == 3.0f && out[1] == 4.0f && out[2] == 5.0f && out[3] == 8.0f &&
          out[4] == 9.0f);
    CHECK(ring.read(out, 8) == 0);

    ring.reset(2);
    CHECK(ring.available() == 0);
    CHECK(ring.droppedSamples() == 0);
    CHECK(ring.write(a, 2) == 2);
    CHECK(ring.write(c, 1) == 0);
    CHECK(ring.droppedSamples() == 1);
}

void test_streaming_resampler() {
    // 48 kHz -> 16 kHz: chunked processing must match single-shot processing.
    std::vector<float> input48(48000);
    for (size_t i = 0; i < input48.size(); ++i) {
        input48[i] = static_cast<float>(std::sin(2.0 * 3.141592653589793 * 440.0 *
                                                static_cast<double>(i) / 48000.0));
    }

    plc::StreamingResampler whole;
    whole.configure(48000, 16000);
    std::vector<float> whole_out;
    whole.process(input48.data(), input48.size(), whole_out);
    CHECK(whole_out.size() == 16000);

    plc::StreamingResampler chunked;
    chunked.configure(48000, 16000);
    std::vector<float> chunked_out;
    const size_t chunks[] = {1024, 480, 1, 2048, 960};
    size_t offset = 0;
    size_t ci = 0;
    while (offset < input48.size()) {
        const size_t n = std::min(chunks[ci++ % 5], input48.size() - offset);
        chunked.process(input48.data() + offset, n, chunked_out);
        offset += n;
    }
    CHECK(chunked_out.size() == whole_out.size());
    if (chunked_out.size() == whole_out.size()) {
        bool identical = true;
        for (size_t i = 0; i < chunked_out.size(); ++i) {
            if (chunked_out[i] != whole_out[i]) {
                identical = false;
                break;
            }
        }
        CHECK(identical);
        // Compare against ideal sine at 16 kHz (allow small linear interpolation error).
        double max_err = 0.0;
        for (size_t i = 0; i < whole_out.size(); ++i) {
            const double expected = std::sin(2.0 * 3.141592653589793 * 440.0 *
                                             static_cast<double>(i) / 16000.0);
            max_err = std::max(max_err, std::abs(whole_out[i] - expected));
        }
        CHECK(max_err < 0.01);
    }

    // 44.1 kHz -> 16 kHz, streamed 100 ms chunks.
    plc::StreamingResampler r441;
    r441.configure(44100, 16000);
    std::vector<float> out441;
    std::vector<float> zero(4410, 0.0f);
    for (int i = 0; i < 10; ++i) r441.process(zero.data(), zero.size(), out441);
    CHECK(out441.size() >= 16000 && out441.size() <= 16002);

    // 16 kHz passthrough.
    plc::StreamingResampler pass;
    pass.configure(16000, 16000);
    CHECK(pass.passthrough());
    std::vector<float> pass_out;
    const float samples[] = {0.1f, 0.2f, 0.3f};
    pass.process(samples, 3, pass_out);
    CHECK(pass_out.size() == 3);
    CHECK(pass_out[0] == 0.1f && pass_out[2] == 0.3f);
}

void test_txt_file_writer_utf8_path() {
#ifdef _WIN32
    namespace fs = std::filesystem;
    // UTF-8 Persian filename in an otherwise ASCII temp directory.
    const std::string dir = fs::temp_directory_path().string();
    const std::string utf8_path = dir + "\\plc_سلام_آزمایش.txt";

    plc::TxtFileWriter writer;
    std::string error;
    CHECK(writer.open(utf8_path, false, error));
    CHECK(writer.append("متن فارسی ۱۲۳", error));
    writer.close();

    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8_path.data(),
                                           static_cast<int>(utf8_path.size()), nullptr, 0);
    CHECK(needed > 0);
    if (needed > 0) {
        std::wstring wide(static_cast<size_t>(needed), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8_path.data(),
                            static_cast<int>(utf8_path.size()), wide.data(), needed);
        std::ifstream in(wide, std::ios::binary);
        CHECK(static_cast<bool>(in));
        std::string bytes((std::istreambuf_iterator<char>(in)),
                          std::istreambuf_iterator<char>());
        CHECK_EQ(bytes, "متن فارسی ۱۲۳");
        in.close();
        DeleteFileW(wide.c_str());
    }
#endif
}

}  // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    test_join_token_texts();
    test_strip_punctuation();
    test_transcript_partial_and_committed();
    test_transcript_max_words();
    test_txt_file_writer();
    test_audio_ring_buffer();
    test_streaming_resampler();
    test_txt_file_writer_utf8_path();

    if (g_failures != 0) {
        std::cerr << g_failures << " test check(s) failed\n";
        return 1;
    }
    std::cout << "All core tests passed\n";
    return 0;
}
