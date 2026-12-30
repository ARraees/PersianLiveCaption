#pragma once

// Installation transaction helpers shared by the wizard and CLI modes:
// payload list, resource loading, atomic file replacement with rollback, and
// Windows Apps & Features registry registration.

#include "common.h"
#include "resource_ids.h"
#include "version.h"

#include <algorithm>
#include <cstdlib>
#include <cwchar>
#include <functional>
#include <initializer_list>

namespace plc_install {

using ProgressCallback = std::function<void(int percent, const std::wstring& message)>;

enum class InstallError {
    None,
    ObsRunning,
    InvalidFolder,
    WriteFailed,
    RegisterFailed,
};

struct InstallResult {
    InstallError error = InstallError::None;
    std::wstring detail;

    bool ok() const { return error == InstallError::None; }
};

struct PayloadItem {
    int resource_id = 0;
    std::filesystem::path destination;
    std::wstring display_name;
};

inline std::wstring format_template(std::wstring pattern,
                                    std::initializer_list<std::wstring> args) {
    std::size_t index = 0;
    for (const auto& arg : args) {
        const std::wstring token = L"{" + std::to_wstring(index++) + L"}";
        std::size_t pos = 0;
        while ((pos = pattern.find(token, pos)) != std::wstring::npos) {
            pattern.replace(pos, token.size(), arg);
            pos += arg.size();
        }
    }
    return pattern;
}

inline bool load_resource_data(HMODULE module, int resource_id, const void*& data,
                               DWORD& size) {
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    if (!resource) return false;
    size = SizeofResource(module, resource);
    const HGLOBAL loaded = LoadResource(module, resource);
    data = loaded ? LockResource(loaded) : nullptr;
    return data != nullptr && size > 0;
}

inline DWORD resource_data_size(HMODULE module, int resource_id) {
    const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    return resource ? SizeofResource(module, resource) : 0;
}

inline unsigned long long resource_total_bytes(HMODULE module,
                                               std::initializer_list<int> ids) {
    unsigned long long total = 0;
    for (const int id : ids) total += resource_data_size(module, id);
    return total;
}

inline std::wstring normalize_newlines(std::wstring text) {
    std::wstring out;
    out.reserve(text.size() + 16);
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == L'\r') {
            out.push_back(L'\r');
            if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            out.push_back(L'\n');
        } else if (text[i] == L'\n') {
            out.push_back(L'\r');
            out.push_back(L'\n');
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

// Loads a UTF-8 RCDATA resource and converts it to UTF-16 for Win32 controls.
inline std::wstring load_resource_utf8(HMODULE module, int resource_id) {
    const void* data = nullptr;
    DWORD size = 0;
    if (!load_resource_data(module, resource_id, data, size)) return {};
    const int chars = MultiByteToWideChar(CP_UTF8, 0, static_cast<const char*>(data),
                                          static_cast<int>(size), nullptr, 0);
    if (chars <= 0) return {};
    std::wstring text(static_cast<std::size_t>(chars), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, static_cast<const char*>(data),
                        static_cast<int>(size), text.data(), chars);
    return normalize_newlines(std::move(text));
}

inline std::vector<PayloadItem> make_payload_items(const std::filesystem::path& obs_dir) {
    return {
        {IDR_PAYLOAD_DLL, plugin_dll_path(obs_dir), L"PersianLiveCaption.dll"},
        {IDR_PAYLOAD_ASR, asr_model_path(obs_dir), L"en-fa.tzf (speech model)"},
        {IDR_PAYLOAD_VAD, vad_model_path(obs_dir), L"silero_vad.onnx (VAD model)"},
        {IDR_PAYLOAD_LOCALE_EN, locale_path(obs_dir, L"en-US.ini"), L"locale/en-US.ini"},
        {IDR_PAYLOAD_LOCALE_FA, locale_path(obs_dir, L"fa-IR.ini"), L"locale/fa-IR.ini"},
        {IDR_PAYLOAD_LOCALE_FA, locale_path(obs_dir, L"fa.ini"), L"locale/fa.ini"},
        {IDR_PAYLOAD_MANIFEST, manifest_path(obs_dir), L"manifest.json"},
        {IDR_PAYLOAD_LICENSE, license_path(obs_dir), L"LICENSE"},
        {IDR_PAYLOAD_NOTICES, notices_path(obs_dir), L"THIRD_PARTY_NOTICES.txt"},
        {IDR_PAYLOAD_UNINSTALL, uninstaller_path(obs_dir), L"UNINSTALL_PersianLiveCaption.exe"},
    };
}

inline bool register_uninstall_entry(const std::filesystem::path& obs_dir,
                                     const std::filesystem::path& uninstaller,
                                     unsigned long long installed_bytes,
                                     std::wstring& error) {
    const bool elevated = is_elevated();
    HKEY root = elevated ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    const REGSAM view = elevated ? KEY_WOW64_64KEY : 0;
    HKEY key = nullptr;
    DWORD disposition = 0;
    const LONG status = RegCreateKeyExW(root, kUninstallSubKey, 0, nullptr, 0,
                                        KEY_WRITE | view, nullptr, &key, &disposition);
    if (status != ERROR_SUCCESS) {
        error = L"Cannot register the Windows uninstall entry: " +
                format_win32_error(static_cast<DWORD>(status));
        return false;
    }

    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t date[16] = {};
    std::swprintf(date, sizeof(date) / sizeof(date[0]), L"%04u%02u%02u",
                  static_cast<unsigned>(now.wYear), static_cast<unsigned>(now.wMonth),
                  static_cast<unsigned>(now.wDay));

    const std::wstring install_location = obs_dir.wstring();
    const std::wstring uninstall_quoted = quote_arg(uninstaller.wstring());
    const std::wstring icon = uninstall_quoted + L",0";
    const std::wstring quiet_uninstall = uninstall_quoted + L" --silent --yes";
    const DWORD estimated_kb = static_cast<DWORD>(
        std::max<unsigned long long>(1, (installed_bytes + 1023) / 1024));

    bool ok = true;
    ok = ok && set_registry_string(key, L"DisplayName", kDisplayName);
    ok = ok && set_registry_string(key, L"DisplayVersion", PLC_VERSION_STRING);
    ok = ok && set_registry_string(key, L"Publisher", L"PersianLiveCaption");
    ok = ok && set_registry_string(key, L"InstallLocation", install_location);
    ok = ok && set_registry_string(key, L"DisplayIcon", icon);
    ok = ok && set_registry_string(key, L"UninstallString", uninstall_quoted);
    ok = ok && set_registry_string(key, L"QuietUninstallString", quiet_uninstall);
    ok = ok && set_registry_string(key, L"InstallDate", date);
    ok = ok && set_registry_string(key, L"URLInfoAbout", kProjectUrl);
    ok = ok && set_registry_string(key, L"URLUpdateInfo", kProjectUrl);
    ok = ok && set_registry_string(key, L"HelpLink", kProjectUrl);
    ok = ok && set_registry_string(
                   key, L"Comments",
                   L"Offline Persian speech recognition and live subtitles for OBS Studio");
    ok = ok && set_registry_dword(key, L"EstimatedSize", estimated_kb);
    ok = ok && set_registry_dword(key, L"NoModify", 1);
    ok = ok && set_registry_dword(key, L"NoRepair", 1);
    RegCloseKey(key);

    if (!ok) {
        if (disposition == REG_CREATED_NEW_KEY) RegDeleteTreeW(root, kUninstallSubKey);
        error = L"Cannot write the Windows uninstall entry.";
        return false;
    }
    return true;
}

inline bool file_exists(const std::filesystem::path& path) {
    std::error_code ec;
    return std::filesystem::exists(path, ec);
}

inline void delete_file_quiet(const std::filesystem::path& path) {
    DeleteFileW(path.c_str());
}

inline bool create_directories_tracked(const std::filesystem::path& dir,
                                       std::vector<std::filesystem::path>& created) {
    std::error_code ec;
    std::vector<std::filesystem::path> missing;
    std::filesystem::path current = dir;
    while (!current.empty()) {
        if (std::filesystem::exists(current, ec)) break;
        missing.push_back(current);
        const std::filesystem::path parent = current.parent_path();
        if (parent == current) break;
        current = parent;
    }
    for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
        ec.clear();
        if (std::filesystem::create_directory(*it, ec)) {
            created.push_back(*it);
        } else if (ec) {
            return false;
        }
    }
    return std::filesystem::is_directory(dir, ec);
}

inline InstallResult perform_install(HMODULE module,
                                     const std::filesystem::path& obs_dir,
                                     const ProgressCallback& progress) {
    auto report = [&](int percent, const std::wstring& message) {
        if (progress) progress(percent, message);
    };

    InstallResult result;
    if (!has_obs_layout(obs_dir.wstring())) {
        result.error = InstallError::InvalidFolder;
        return result;
    }
    if (is_obs_running()) {
        result.error = InstallError::ObsRunning;
        return result;
    }

    struct FileRecord {
        PayloadItem item;
        std::filesystem::path temp;
        std::filesystem::path backup;
        bool had_original = false;
        bool committed = false;
    };

    const std::vector<PayloadItem> items = make_payload_items(obs_dir);
    std::vector<FileRecord> records;
    records.reserve(items.size());
    for (const auto& item : items) {
        FileRecord record;
        record.item = item;
        record.temp = std::filesystem::path(item.destination.wstring() + L".plc_tmp");
        record.backup = std::filesystem::path(item.destination.wstring() + L".plc_bak");
        records.push_back(std::move(record));
    }

    std::vector<std::filesystem::path> created_dirs;
    auto rollback = [&]() {
        for (auto it = records.rbegin(); it != records.rend(); ++it) {
            if (it->committed) {
                delete_file_quiet(it->item.destination);
            }
            if (it->had_original && file_exists(it->backup)) {
                MoveFileExW(it->backup.c_str(), it->item.destination.c_str(),
                            MOVEFILE_REPLACE_EXISTING);
            }
            delete_file_quiet(it->temp);
            if (it->committed && it->backup != it->item.destination) {
                delete_file_quiet(it->backup);
            }
        }
        for (auto it = created_dirs.rbegin(); it != created_dirs.rend(); ++it) {
            RemoveDirectoryW(it->c_str());
        }
        created_dirs.clear();
    };

    report(2, L"");

    // Create the target directory structure.
    for (const auto& dir :
         {plugin_dll_path(obs_dir).parent_path(), models_dir(obs_dir), locale_dir(obs_dir)}) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec) &&
            !create_directories_tracked(dir, created_dirs)) {
            result.error = InstallError::WriteFailed;
            result.detail = L"Cannot create directory \"" + dir.wstring() + L"\": " +
                            format_win32_error(static_cast<DWORD>(ec.value()));
            rollback();
            return result;
        }
    }

    // Recover from a previous interrupted run or remove stale backups.
    for (auto& record : records) {
        delete_file_quiet(record.temp);
        if (file_exists(record.backup)) {
            if (!file_exists(record.item.destination)) {
                MoveFileExW(record.backup.c_str(), record.item.destination.c_str(),
                            MOVEFILE_REPLACE_EXISTING);
            } else {
                delete_file_quiet(record.backup);
            }
        }
    }

    // Stage every payload next to its destination first.
    const int count = static_cast<int>(records.size());
    for (int i = 0; i < count; ++i) {
        auto& record = records[i];
        report(5 + (i * 60) / count, record.item.display_name);
        std::wstring error;
        if (!write_resource_to_file(module, record.item.resource_id,
                                    record.temp.wstring(), error)) {
            result.error = InstallError::WriteFailed;
            result.detail = error;
            rollback();
            return result;
        }
    }
    report(68, L"");

    // Commit: rename originals to backups, then move staged files into place.
    for (auto& record : records) {
        if (file_exists(record.item.destination)) {
            if (!MoveFileExW(record.item.destination.c_str(), record.backup.c_str(),
                             MOVEFILE_REPLACE_EXISTING)) {
                result.error = InstallError::WriteFailed;
                result.detail = L"Cannot replace \"" + record.item.destination.wstring() +
                                L"\": " + format_win32_error(GetLastError()) +
                                L"\nClose OBS Studio and any program using the file, then "
                                L"try again.";
                rollback();
                return result;
            }
            record.had_original = true;
        }
        if (!MoveFileExW(record.temp.c_str(), record.item.destination.c_str(),
                         MOVEFILE_REPLACE_EXISTING)) {
            result.error = InstallError::WriteFailed;
            result.detail = L"Cannot install \"" + record.item.destination.wstring() +
                            L"\": " + format_win32_error(GetLastError());
            rollback();
            return result;
        }
        record.committed = true;
    }
    report(84, L"");

    unsigned long long installed_bytes = 0;
    for (const auto& record : records) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(record.item.destination, ec);
        if (!ec) installed_bytes += size;
    }

    const auto uninstaller = uninstaller_path(obs_dir);
    std::wstring register_error;
    if (!register_uninstall_entry(obs_dir, uninstaller, installed_bytes, register_error)) {
        result.error = InstallError::RegisterFailed;
        result.detail = register_error;
        rollback();
        return result;
    }

    for (auto& record : records) {
        delete_file_quiet(record.backup);
        delete_file_quiet(record.temp);
    }
    report(100, L"");
    return result;
}

}  // namespace plc_install
