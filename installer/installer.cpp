#include "common.h"
#include "resource_ids.h"
#include "version.h"

#include <shlobj.h>

#include <algorithm>
#include <cwctype>
#include <iterator>

namespace {

using namespace plc_install;

constexpr const wchar_t* kWindowTitle = L"Persian Live Caption Setup";
constexpr const wchar_t* kAppDisplayVersion = PLC_VERSION_STRING;

struct Options {
    bool silent = false;
    bool install_now = false;
    std::wstring obs_dir;
};

Options parse_options() {
    Options options;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return options;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg = argv[i];
        if (arg == L"--silent" || arg == L"/S") {
            options.silent = true;
        } else if (arg == L"--install") {
            options.install_now = true;
        } else if (arg == L"--obs" && i + 1 < argc) {
            options.obs_dir = normalize_directory(argv[++i]);
        } else if (arg.rfind(L"--obs=", 0) == 0) {
            options.obs_dir = normalize_directory(arg.substr(6));
        }
    }
    LocalFree(argv);
    return options;
}

bool query_obs_registry(HKEY root, REGSAM view, std::wstring& result) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, L"SOFTWARE\\OBS Studio", 0, KEY_READ | view, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    wchar_t buffer[1024] = {};
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, nullptr, nullptr, &type,
                                         reinterpret_cast<BYTE*>(buffer), &size);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ) || size == 0) {
        return false;
    }
    buffer[(sizeof(buffer) / sizeof(buffer[0])) - 1] = L'\0';
    std::wstring value(buffer);
    if (type == REG_EXPAND_SZ) {
        wchar_t expanded[1024] = {};
        const DWORD length = ExpandEnvironmentStringsW(value.c_str(), expanded,
                                                       static_cast<DWORD>(std::size(expanded)));
        if (length > 0 && length <= std::size(expanded)) value = expanded;
    }
    result = normalize_directory(value);
    return !result.empty();
}

std::wstring detect_obs_directory() {
    std::wstring candidate;
    if (query_obs_registry(HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY, candidate) &&
        has_obs_layout(candidate)) {
        return candidate;
    }
    if (query_obs_registry(HKEY_LOCAL_MACHINE, 0, candidate) && has_obs_layout(candidate)) {
        return candidate;
    }
    if (query_obs_registry(HKEY_CURRENT_USER, 0, candidate) && has_obs_layout(candidate)) {
        return candidate;
    }

    for (const wchar_t* env_name : {L"ProgramFiles", L"ProgramFiles(x86)"}) {
        wchar_t base[MAX_PATH] = {};
        const DWORD length = GetEnvironmentVariableW(env_name, base, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) continue;
        const std::filesystem::path path =
            std::filesystem::path(base) / L"obs-studio";
        const std::wstring normalized = normalize_directory(path.wstring());
        if (has_obs_layout(normalized)) return normalized;
        if (candidate.empty()) candidate = normalized;
    }
    return candidate;
}

bool register_uninstall_entry(const std::filesystem::path& obs_dir,
                              const std::filesystem::path& uninstaller,
                              std::wstring& error) {
    const bool elevated = is_elevated();
    HKEY root = elevated ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    const REGSAM view = elevated ? KEY_WOW64_64KEY : 0;
    HKEY key = nullptr;
    const LONG status = RegCreateKeyExW(root, kUninstallSubKey, 0, nullptr, 0,
                                        KEY_WRITE | view, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        error = L"Cannot register the Windows uninstall entry: " +
                format_win32_error(static_cast<DWORD>(status));
        return false;
    }

    const std::wstring install_location = obs_dir.wstring();
    const std::wstring icon = (obs_dir / L"bin" / L"64bit" / L"obs64.exe").wstring() +
                              L",0";
    const std::wstring uninstall_command = quote_arg(uninstaller.wstring());

    bool ok = true;
    ok = ok && set_registry_string(key, L"DisplayName", kDisplayName);
    ok = ok && set_registry_string(key, L"DisplayVersion", kAppDisplayVersion);
    ok = ok && set_registry_string(key, L"Publisher", L"PersianLiveCaption");
    ok = ok && set_registry_string(key, L"InstallLocation", install_location);
    ok = ok && set_registry_string(key, L"DisplayIcon", icon);
    ok = ok && set_registry_string(key, L"UninstallString", uninstall_command);
    ok = ok && set_registry_dword(key, L"NoModify", 1);
    ok = ok && set_registry_dword(key, L"NoRepair", 1);
    RegCloseKey(key);

    if (!ok) {
        RegDeleteTreeW(root, kUninstallSubKey);
        error = L"Cannot write the Windows uninstall entry.";
        return false;
    }
    return true;
}

enum class WriteCheck { Ok, NeedElevation, Failed };

WriteCheck check_target_writable(const std::wstring& obs_dir, std::wstring& error) {
    if (is_elevated()) return WriteCheck::Ok;
    const std::filesystem::path root(obs_dir);

    DWORD probe = probe_directory_writable(root);
    if (probe == ERROR_ACCESS_DENIED) return WriteCheck::NeedElevation;
    if (probe != ERROR_SUCCESS) {
        error = L"Cannot write to \"" + obs_dir + L"\": " +
                format_win32_error(probe);
        return WriteCheck::Failed;
    }

    const std::filesystem::path plugin_dir = root / L"obs-plugins" / L"64bit";
    const std::filesystem::path model_dir = models_dir(root);
    if (!ensure_directory(plugin_dir, error) || !ensure_directory(model_dir, error)) {
        return WriteCheck::NeedElevation;
    }

    probe = probe_directory_writable(model_dir);
    if (probe == ERROR_ACCESS_DENIED) return WriteCheck::NeedElevation;
    if (probe != ERROR_SUCCESS) {
        error = L"Cannot write to \"" + model_dir.wstring() + L"\": " +
                format_win32_error(probe);
        return WriteCheck::Failed;
    }
    return WriteCheck::Ok;
}

bool install_plugin(HMODULE module, const std::wstring& raw_obs_dir,
                    std::wstring& error) {
    const std::wstring obs_dir = normalize_directory(raw_obs_dir);
    if (obs_dir.empty() || !has_obs_layout(obs_dir)) {
        error = L"Select a valid OBS Studio folder. "
                L"bin\\64bit\\obs64.exe was not found in:\n" +
                (obs_dir.empty() ? std::wstring(L"(empty path)") : obs_dir);
        return false;
    }
    if (is_obs_running()) {
        error = L"OBS Studio is running. Close OBS Studio completely, then click Install again.";
        return false;
    }

    const std::filesystem::path root(obs_dir);
    const std::filesystem::path dll = plugin_dll_path(root);
    const std::filesystem::path asr = asr_model_path(root);
    const std::filesystem::path vad = vad_model_path(root);
    const std::filesystem::path uninstaller = uninstaller_path(root);

    if (!ensure_directory(dll.parent_path(), error) ||
        !ensure_directory(asr.parent_path(), error) ||
        !ensure_directory(locale_dir(root), error)) {
        return false;
    }

    if (!write_resource_to_file(module, IDR_PAYLOAD_DLL, dll.wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_ASR, asr.wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_VAD, vad.wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_UNINSTALL, uninstaller.wstring(),
                                error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_LOCALE_EN,
                                locale_path(root, L"en-US.ini").wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_LOCALE_FA,
                                locale_path(root, L"fa-IR.ini").wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_LOCALE_FA,
                                locale_path(root, L"fa.ini").wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_MANIFEST,
                                manifest_path(root).wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_LICENSE,
                                license_path(root).wstring(), error)) {
        return false;
    }
    if (!write_resource_to_file(module, IDR_PAYLOAD_NOTICES,
                                notices_path(root).wstring(), error)) {
        return false;
    }
    if (!register_uninstall_entry(root, uninstaller, error)) {
        return false;
    }
    return true;
}

enum class InstallOutcome { Success, Relaunched, Failed };

void show_success_message(HWND owner, const std::wstring& obs_dir) {
    const std::wstring uninstaller = uninstaller_path(obs_dir).wstring();
    const std::wstring message =
        L"Persian Live Caption " + std::wstring(kAppDisplayVersion) +
        L" was installed successfully into:\n" + obs_dir +
        L"\n\nUninstall file:\n" + uninstaller +
        L"\n\nThe plugin is also listed in Windows Settings > Apps.";
    MessageBoxW(owner, message.c_str(), kWindowTitle, MB_OK | MB_ICONINFORMATION);
}

InstallOutcome run_install(const std::wstring& raw_obs_dir,
                           bool relaunch_if_needed, bool silent, std::wstring& error) {
    const std::wstring obs_dir = normalize_directory(raw_obs_dir);
    if (obs_dir.empty() || !has_obs_layout(obs_dir)) {
        error = L"Select a valid OBS Studio folder. "
                L"bin\\64bit\\obs64.exe was not found in:\n" +
                (obs_dir.empty() ? std::wstring(L"(empty path)") : obs_dir);
        return InstallOutcome::Failed;
    }
    if (is_obs_running()) {
        error = L"OBS Studio is running. Close OBS Studio completely, then try again.";
        return InstallOutcome::Failed;
    }

    const WriteCheck check = check_target_writable(obs_dir, error);
    if (check == WriteCheck::NeedElevation) {
        if (!relaunch_if_needed) {
            error = L"Administrator permissions are required to install into:\n" + obs_dir;
            return InstallOutcome::Failed;
        }
        std::wstring args = silent ? L"--silent --install --obs "
                                   : L"--install --obs ";
        args += quote_arg(obs_dir);
        if (!shell_execute_runas(get_module_path(nullptr), args)) {
            error = L"Administrator permission is required to install into:\n" + obs_dir;
            return InstallOutcome::Failed;
        }
        return InstallOutcome::Relaunched;
    }
    if (check == WriteCheck::Failed) return InstallOutcome::Failed;

    if (!install_plugin(GetModuleHandleW(nullptr), obs_dir, error)) {
        return InstallOutcome::Failed;
    }
    return InstallOutcome::Success;
}

std::wstring get_edit_text(HWND dialog, int control_id) {
    const int length = GetWindowTextLengthW(GetDlgItem(dialog, control_id));
    if (length <= 0) return {};
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(GetDlgItem(dialog, control_id), text.data(),
                                      length + 1);
    text.resize(static_cast<std::size_t>(std::max(copied, 0)));
    return normalize_directory(text);
}

int CALLBACK browse_callback(HWND hwnd, UINT message, LPARAM, LPARAM data) {
    if (message == BFFM_INITIALIZED && data) {
        SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
    }
    return 0;
}

void browse_for_obs_folder(HWND dialog) {
    const std::wstring current = get_edit_text(dialog, IDC_OBS_PATH);
    BROWSEINFOW info{};
    info.hwndOwner = dialog;
    info.lpszTitle = L"Select the OBS Studio folder (contains bin\\64bit\\obs64.exe)";
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    info.lpfn = browse_callback;
    info.lParam = reinterpret_cast<LPARAM>(current.c_str());

    PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&info);
    if (!item) return;
    wchar_t path[MAX_PATH] = {};
    const BOOL ok = SHGetPathFromIDListW(item, path);
    CoTaskMemFree(item);
    if (ok && path[0] != L'\0') {
        SetDlgItemTextW(dialog, IDC_OBS_PATH, normalize_directory(path).c_str());
    }
}

void set_status(HWND dialog, const std::wstring& text) {
    SetDlgItemTextW(dialog, IDC_STATUS, text.c_str());
}

INT_PTR CALLBACK dialog_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_INITDIALOG: {
            const auto* initial = reinterpret_cast<const std::wstring*>(lparam);
            const std::wstring path = initial ? *initial : detect_obs_directory();
            SetDlgItemTextW(dialog, IDC_OBS_PATH, path.c_str());
            if (has_obs_layout(path)) {
                set_status(dialog, L"Ready to install into: " + path);
            } else {
                set_status(dialog,
                           L"Select the OBS Studio folder (it must contain "
                           L"bin\\64bit\\obs64.exe).");
            }
            return TRUE;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wparam);
            if (id == IDCANCEL) {
                EndDialog(dialog, IDCANCEL);
                return TRUE;
            }
            if (id == IDC_BROWSE) {
                browse_for_obs_folder(dialog);
                const std::wstring selected = get_edit_text(dialog, IDC_OBS_PATH);
                if (has_obs_layout(selected)) {
                    set_status(dialog, L"Ready to install into: " + selected);
                } else {
                    set_status(dialog,
                               L"Select the OBS Studio folder (it must contain "
                               L"bin\\64bit\\obs64.exe).");
                }
                return TRUE;
            }
            if (id == IDC_INSTALL) {
                const std::wstring obs_dir = get_edit_text(dialog, IDC_OBS_PATH);
                EnableWindow(GetDlgItem(dialog, IDC_INSTALL), FALSE);
                EnableWindow(GetDlgItem(dialog, IDC_BROWSE), FALSE);
                set_status(dialog, L"Installing...");
                UpdateWindow(dialog);

                std::wstring error;
                const InstallOutcome outcome =
                    run_install(obs_dir, true, false, error);
                if (outcome == InstallOutcome::Success) {
                    set_status(dialog, L"Installed successfully.");
                    show_success_message(dialog, normalize_directory(obs_dir));
                    EndDialog(dialog, IDOK);
                    return TRUE;
                }
                if (outcome == InstallOutcome::Relaunched) {
                    EndDialog(dialog, IDOK);
                    return TRUE;
                }
                EnableWindow(GetDlgItem(dialog, IDC_INSTALL), TRUE);
                EnableWindow(GetDlgItem(dialog, IDC_BROWSE), TRUE);
                set_status(dialog, L"Installation failed.");
                MessageBoxW(dialog, error.c_str(), kWindowTitle, MB_OK | MB_ICONERROR);
                return TRUE;
            }
            return FALSE;
        }
        case WM_CLOSE:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        default:
            return FALSE;
    }
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const Options options = parse_options();
    const std::wstring detected =
        options.obs_dir.empty() ? detect_obs_directory() : options.obs_dir;

    int exit_code = 0;
    if (options.install_now) {
        std::wstring error;
        const InstallOutcome outcome =
            run_install(detected, false, options.silent, error);
        if (outcome == InstallOutcome::Success) {
            if (!options.silent) show_success_message(nullptr, detected);
        } else {
            exit_code = 1;
            if (!options.silent) {
                MessageBoxW(nullptr, error.c_str(), kWindowTitle, MB_OK | MB_ICONERROR);
            }
        }
    } else if (options.silent) {
        std::wstring error;
        const InstallOutcome outcome =
            run_install(detected, true, true, error);
        exit_code = (outcome == InstallOutcome::Failed) ? 1 : 0;
    } else {
        std::wstring initial = detected;
        const INT_PTR result = DialogBoxParamW(
            instance, MAKEINTRESOURCEW(IDD_INSTALLER), nullptr, dialog_proc,
            reinterpret_cast<LPARAM>(&initial));
        exit_code = (result == IDOK) ? 0 : 1;
    }

    CoUninitialize();
    return exit_code;
}
