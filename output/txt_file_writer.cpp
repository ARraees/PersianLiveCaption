#include "output/txt_file_writer.h"

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace plc {
namespace {

// OBS stores paths as UTF-8. On Windows std::ofstream(const char*) interprets narrow
// strings using the ANSI code page, so convert to UTF-16 before opening.
bool openStream(std::ofstream& out, const std::string& path, std::ios::openmode mode) {
#ifdef _WIN32
    if (path.empty()) return false;
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
                                           static_cast<int>(path.size()), nullptr, 0);
    if (needed <= 0) return false;
    std::wstring wide(static_cast<size_t>(needed), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
                            static_cast<int>(path.size()), wide.data(), needed) <= 0) {
        return false;
    }
    out.open(wide.c_str(), mode);
#else
    out.open(path, mode);
#endif
    return out.is_open();
}

}  // namespace

TxtFileWriter::~TxtFileWriter() {
    close();
}

bool TxtFileWriter::open(const std::string& path, bool append, std::string& error) {
    close();
    path_ = path;
    out_.clear();
    const std::ios::openmode mode = std::ios::binary | (append ? std::ios::app : std::ios::trunc);
    if (!openStream(out_, path, mode)) {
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
    if (!open(path, /*append=*/false, error)) return false;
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
