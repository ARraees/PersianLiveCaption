#pragma once

#include <fstream>
#include <string>

namespace plc {

// UTF-8 TXT file writer for committed transcript text (no BOM).
// Not thread-safe; use from the speech worker thread only.
class TxtFileWriter {
public:
    TxtFileWriter() = default;
    ~TxtFileWriter();

    TxtFileWriter(const TxtFileWriter&) = delete;
    TxtFileWriter& operator=(const TxtFileWriter&) = delete;

    // Opens/creates the file. append=false truncates existing content.
    bool open(const std::string& path, bool append, std::string& error);

    // Appends UTF-8 text and flushes it to disk.
    bool append(const std::string& utf8_text, std::string& error);

    // Replaces file contents with UTF-8 text (used when the recognizer emits a full replacement).
    bool rewrite(const std::string& utf8_text, std::string& error);

    void close();
    bool isOpen() const { return out_.is_open(); }
    const std::string& path() const { return path_; }

private:
    std::ofstream out_;
    std::string path_;
};

}  // namespace plc
