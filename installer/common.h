#pragma once

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <winver.h>

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace plc_install {

inline constexpr const wchar_t* kUninstallSubKey =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PersianLiveCaption";
inline constexpr const wchar_t* kUninstallerFileName = L"UNINSTALL_PersianLiveCaption.exe";
inline constexpr const wchar_t* kDisplayName = L"Persian Live Caption for OBS";
inline constexpr const wchar_t* kProjectUrl =
    L"https://github.com/ARraees/obs-PersianLiveCaption";
#ifndef PLC_MIN_OBS_VERSION_MAJOR
#define PLC_MIN_OBS_VERSION_MAJOR 32
#endif
#ifndef PLC_MIN_OBS_VERSION_MINOR
#define PLC_MIN_OBS_VERSION_MINOR 1
#endif
#ifndef PLC_MIN_OBS_VERSION_PATCH
#define PLC_MIN_OBS_VERSION_PATCH 2
#endif
inline constexpr unsigned kMinObsVersionMajor = PLC_MIN_OBS_VERSION_MAJOR;
inline constexpr unsigned kMinObsVersionMinor = PLC_MIN_OBS_VERSION_MINOR;
inline constexpr unsigned kMinObsVersionPatch = PLC_MIN_OBS_VERSION_PATCH;

struct FileVersion {
    unsigned major = 0;
    unsigned minor = 0;
    unsigned patch = 0;
    unsigned build = 0;
};

inline std::wstring format_file_version(const FileVersion& version) {
    std::wstring text = std::to_wstring(version.major) + L"." +
                        std::to_wstring(version.minor) + L"." +
                        std::to_wstring(version.patch);
    if (version.build != 0) {
        text += L"." + std::to_wstring(version.build);
    }
    return text;
}

inline bool read_file_version(const std::filesystem::path& path, FileVersion& out) {
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (size == 0) return false;
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return false;
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) ||
        !info) {
        return false;
    }
    out.major = HIWORD(info->dwFileVersionMS);
    out.minor = LOWORD(info->dwFileVersionMS);
    out.patch = HIWORD(info->dwFileVersionLS);
    out.build = LOWORD(info->dwFileVersionLS);
    return true;
}

inline bool version_at_least(const FileVersion& version, unsigned major,
                             unsigned minor, unsigned patch) {
    if (version.major != major) return version.major > major;
    if (version.minor != minor) return version.minor > minor;
    return version.patch >= patch;
}

inline bool version_less(const FileVersion& a, const FileVersion& b) {
    if (a.major != b.major) return a.major < b.major;
    if (a.minor != b.minor) return a.minor < b.minor;
    if (a.patch != b.patch) return a.patch < b.patch;
    return a.build < b.build;
}

inline bool parse_version_text(const std::wstring& text, FileVersion& out) {
    FileVersion parsed;
    int fields = 0;
    const wchar_t* cursor = text.c_str();
    unsigned* targets[4] = {&parsed.major, &parsed.minor, &parsed.patch, &parsed.build};
    while (fields < 4 && *cursor != L'\0') {
        wchar_t* end = nullptr;
        const unsigned long value = std::wcstoul(cursor, &end, 10);
        if (end == cursor) break;
        *targets[fields++] = static_cast<unsigned>(value);
        cursor = end;
        if (*cursor == L'.') ++cursor;
        else break;
    }
    if (fields < 2) return false;
    out = parsed;
    return true;
}

inline std::wstring read_registry_string(HKEY root, const wchar_t* subkey,
                                         const wchar_t* value_name, REGSAM view) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | view, &key) != ERROR_SUCCESS) {
        return {};
    }
    DWORD type = 0;
    DWORD size = 0;
    if (RegQueryValueExW(key, value_name, nullptr, &type, nullptr, &size) !=
            ERROR_SUCCESS ||
        (type != REG_SZ && type != REG_EXPAND_SZ) || size == 0) {
        RegCloseKey(key);
        return {};
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
    if (RegQueryValueExW(key, value_name, nullptr, &type,
                         reinterpret_cast<BYTE*>(buffer.data()), &size) != ERROR_SUCCESS) {
        RegCloseKey(key);
        return {};
    }
    RegCloseKey(key);
    return std::wstring(buffer.data());
}

inline std::filesystem::path plugin_dll_path(const std::filesystem::path& obs_dir);

inline std::wstring installed_plugin_version(const std::filesystem::path& obs_dir) {
    FileVersion version;
    if (read_file_version(plugin_dll_path(obs_dir), version)) {
        return format_file_version(version);
    }
    const HKEY roots[] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
    const REGSAM views[] = {KEY_WOW64_64KEY, 0};
    for (const HKEY root : roots) {
        for (const REGSAM view : views) {
            const std::wstring value = read_registry_string(
                root, kUninstallSubKey, L"DisplayVersion", view);
            if (!value.empty()) return value;
        }
    }
    return {};
}

inline bool registry_uninstall_entry_exists() {
    const HKEY roots[] = {HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER};
    const REGSAM views[] = {KEY_WOW64_64KEY, 0};
    for (const HKEY root : roots) {
        for (const REGSAM view : views) {
            HKEY key = nullptr;
            if (RegOpenKeyExW(root, kUninstallSubKey, 0, KEY_READ | view, &key) ==
                ERROR_SUCCESS) {
                RegCloseKey(key);
                return true;
            }
        }
    }
    return false;
}

inline std::wstring format_win32_error(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                        FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD length = FormatMessageW(flags, nullptr, code, 0,
                                        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    std::wstring message;
    if (length > 0 && buffer) {
        message.assign(buffer, length);
    } else {
        message = L"Win32 error " + std::to_wstring(code);
    }
    if (buffer) LocalFree(buffer);
    while (!message.empty() &&
           (message.back() == L'\r' || message.back() == L'\n' || message.back() == L' ')) {
        message.pop_back();
    }
    return message;
}

inline std::wstring get_module_path(HMODULE module) {
    std::vector<wchar_t> buffer(MAX_PATH);
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1) return std::wstring(buffer.data(), length);
        buffer.resize(buffer.size() * 2);
    }
}

inline bool is_process_running(const wchar_t* exe_name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    bool found = false;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, exe_name) == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return found;
}

inline bool is_obs_running() {
    return is_process_running(L"obs64.exe") || is_process_running(L"obs32.exe");
}

inline bool is_elevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = sizeof(elevation);
    const BOOL ok =
        GetTokenInformation(token, TokenElevation, &elevation, size, &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

inline bool shell_execute_runas(const std::wstring& exe, const std::wstring& args) {
    const HINSTANCE result = ShellExecuteW(nullptr, L"runas", exe.c_str(), args.c_str(),
                                           nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(result) > 32;
}

inline std::wstring quote_arg(const std::wstring& value) {
    return L"\"" + value + L"\"";
}

inline std::wstring normalize_directory(const std::wstring& input) {
    if (input.empty()) return {};
    std::filesystem::path path(input);
    std::wstring result = path.lexically_normal().wstring();
    while (result.size() > 3 && (result.back() == L'\\' || result.back() == L'/')) {
        result.pop_back();
    }
    return result;
}

inline std::filesystem::path plugin_dll_path(const std::filesystem::path& obs_dir) {
    return obs_dir / L"obs-plugins" / L"64bit" / L"PersianLiveCaption.dll";
}

inline std::filesystem::path plugin_data_dir(const std::filesystem::path& obs_dir) {
    return obs_dir / L"data" / L"obs-plugins" / L"PersianLiveCaption";
}

inline std::filesystem::path models_dir(const std::filesystem::path& obs_dir) {
    return plugin_data_dir(obs_dir) / L"models";
}

inline std::filesystem::path asr_model_path(const std::filesystem::path& obs_dir) {
    return models_dir(obs_dir) / L"en-fa.tzf";
}

inline std::filesystem::path vad_model_path(const std::filesystem::path& obs_dir) {
    return models_dir(obs_dir) / L"silero_vad.onnx";
}

inline std::filesystem::path locale_dir(const std::filesystem::path& obs_dir) {
    return plugin_data_dir(obs_dir) / L"locale";
}

inline std::filesystem::path locale_path(const std::filesystem::path& obs_dir,
                                         const wchar_t* file_name) {
    return locale_dir(obs_dir) / file_name;
}

inline std::filesystem::path manifest_path(const std::filesystem::path& obs_dir) {
    return plugin_data_dir(obs_dir) / L"manifest.json";
}

inline std::filesystem::path license_path(const std::filesystem::path& obs_dir) {
    return plugin_data_dir(obs_dir) / L"LICENSE";
}

inline std::filesystem::path notices_path(const std::filesystem::path& obs_dir) {
    return plugin_data_dir(obs_dir) / L"THIRD_PARTY_NOTICES.txt";
}

inline std::filesystem::path uninstaller_path(const std::filesystem::path& obs_dir) {
    return obs_dir / kUninstallerFileName;
}

inline bool has_obs_layout(const std::wstring& obs_dir) {
    std::error_code ec;
    const auto exe = std::filesystem::path(obs_dir) / L"bin" / L"64bit" / L"obs64.exe";
    return std::filesystem::is_regular_file(exe, ec);
}

inline bool ensure_directory(const std::filesystem::path& dir, std::wstring& error) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) {
        error = L"Cannot create directory \"" + dir.wstring() + L"\": " +
                format_win32_error(static_cast<DWORD>(ec.value()));
        return false;
    }
    return true;
}

// Returns ERROR_SUCCESS when a temporary file can be created/deleted in dir.
inline DWORD probe_directory_writable(const std::filesystem::path& dir) {
    wchar_t name[64] = {};
    std::swprintf(name, sizeof(name) / sizeof(name[0]), L".plc_write_test_%lu.tmp",
                  static_cast<unsigned long>(GetCurrentProcessId()));
    const auto probe = dir / name;
    HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError();
    CloseHandle(file);
    return ERROR_SUCCESS;
}

inline bool write_resource_to_file(HMODULE module, int resource_id,
                                   const std::wstring& destination, std::wstring& error) {
    const HRSRC resource =
        FindResourceW(module, MAKEINTRESOURCEW(resource_id), RT_RCDATA);
    if (!resource) {
        error = L"Embedded resource " + std::to_wstring(resource_id) + L" not found.";
        return false;
    }
    const DWORD size = SizeofResource(module, resource);
    const HGLOBAL loaded = LoadResource(module, resource);
    const void* data = loaded ? LockResource(loaded) : nullptr;
    if (!data || size == 0) {
        error = L"Embedded resource " + std::to_wstring(resource_id) + L" is empty.";
        return false;
    }

    HANDLE file = CreateFileW(destination.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = L"Cannot write \"" + destination + L"\": " +
                format_win32_error(GetLastError());
        return false;
    }

    const BYTE* cursor = static_cast<const BYTE*>(data);
    DWORD remaining = size;
    bool ok = true;
    while (remaining > 0) {
        const DWORD chunk = remaining > (1024u * 1024u) ? (1024u * 1024u) : remaining;
        DWORD written = 0;
        if (!WriteFile(file, cursor, chunk, &written, nullptr) || written == 0) {
            error = L"Cannot write \"" + destination + L"\": " +
                    format_win32_error(GetLastError());
            ok = false;
            break;
        }
        cursor += written;
        remaining -= written;
    }
    CloseHandle(file);
    if (!ok) DeleteFileW(destination.c_str());
    return ok;
}

inline bool delete_file_checked(const std::wstring& path, DWORD& error_code) {
    if (DeleteFileW(path.c_str())) {
        error_code = ERROR_SUCCESS;
        return true;
    }
    const DWORD err = GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
        error_code = ERROR_SUCCESS;
        return true;
    }
    error_code = err;
    return false;
}

inline void remove_directory_if_empty(const std::filesystem::path& dir) {
    RemoveDirectoryW(dir.c_str());
}

inline void delete_uninstall_registry_keys() {
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallSubKey);
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallSubKey);
}

inline bool set_registry_string(HKEY key, const wchar_t* name,
                                const std::wstring& value) {
    return RegSetValueExW(key, name, 0, REG_SZ,
                          reinterpret_cast<const BYTE*>(value.c_str()),
                          static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) ==
           ERROR_SUCCESS;
}

inline bool set_registry_dword(HKEY key, const wchar_t* name, DWORD value) {
    return RegSetValueExW(key, name, 0, REG_DWORD,
                          reinterpret_cast<const BYTE*>(&value), sizeof(value)) ==
           ERROR_SUCCESS;
}

}  // namespace plc_install
