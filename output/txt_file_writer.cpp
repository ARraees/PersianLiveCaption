#include "output/txt_file_writer.h"

namespace plc {

TxtFileWriter::~TxtFileWriter() {
    close();
}

bool TxtFileWriter::open(const std::string& path, bool append, std::string& error) {
    close();
    path_ = path;
    out_.clear();
    const std::ios::openmode mode =
        std::ios::binary | (append ? std::ios::app : std::ios::trunc);
    out_.open(path, mode);
    if (!out_.is_open()) {
        error = "Cannot open TXT file: " + path;
        return false;
    }
    error.clear();
    return true;
}

bool TxtFileWriter::append(const std::string& utf8_text, std::string& error) {
    if (!out_.is_open()) {
        error = "TXT file is not open";
        return false;
    }
    if (!utf8_text.empty()) {
        out_.write(utf8_text.data(), static_cast<std::streamsize>(utf8_text.size()));
    }
    out_.flush();
    if (!out_.good()) {
        error = "Failed writing TXT file: " + path_;
        return false;
    }
    error.clear();
    return true;
}

bool TxtFileWriter::rewrite(const std::string& utf8_text, std::string& error) {
    const std::string path = path_;
    if (!open(path, false, error)) return false;
    return append(utf8_text, error);
}

void TxtFileWriter::close() {
    if (out_.is_open()) {
        out_.flush();
        out_.close();
    }
    out_.clear();
}

}  // namespace plc
