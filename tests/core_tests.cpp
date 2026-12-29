// Unit tests for transcript management and TXT output (no OBS / model dependency).

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "output/txt_file_writer.h"
#include "speech/speech_recognizer.h"
#include "transcript/transcript.h"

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
    plc::RecognitionUpdate commit2;
    commit2.committed_words = words({"چطوری؟"});
    plc::TranscriptDelta d3 = transcript.apply(commit2);
    CHECK(d3.committed_changed);
    CHECK_EQ(d3.committed_delta, " چطوری؟");
    CHECK_EQ(transcript.committedText(), "سلام دنیا چطوری؟");

    // New partial text after committed text.
    plc::RecognitionUpdate partial2;
    partial2.partial_changed = true;
    partial2.partial_words = words({"خوبم", "مرسی"});
    plc::TranscriptDelta d4 = transcript.apply(partial2);
    CHECK(d4.partial_changed);
    CHECK_EQ(d4.partial_text, "خوبم مرسی");
    CHECK_EQ(transcript.committedText(), "سلام دنیا چطوری؟");
    CHECK_EQ(transcript.displayText(), "سلام دنیا چطوری؟ خوبم مرسی");

    // Same partial content again produces no delta.
    plc::TranscriptDelta d5 = transcript.apply(partial2);
    CHECK(!d5.partial_changed);
    CHECK(!d5.committed_changed);

    // Full-context replacement replaces all committed words.
    plc::RecognitionUpdate replace;
    replace.replace_all = true;
    replace.replacement_words = words({"سلام", "دنیا", "!"});
    plc::TranscriptDelta d6 = transcript.apply(replace);
    CHECK(d6.committed_changed);
    CHECK(d6.replaced_all);
    CHECK_EQ(d6.committed_delta, "سلام دنیا!");
    CHECK_EQ(transcript.committedText(), "سلام دنیا!");

    transcript.clear();
    CHECK_EQ(transcript.committedText(), "");
    CHECK_EQ(transcript.partialText(), "");
    CHECK_EQ(transcript.displayText(), "");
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

}  // namespace

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    test_join_token_texts();
    test_transcript_partial_and_committed();
    test_txt_file_writer();

    if (g_failures != 0) {
        std::cerr << g_failures << " test check(s) failed\n";
        return 1;
    }
    std::cout << "All core tests passed\n";
    return 0;
}
