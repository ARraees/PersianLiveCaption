#include "common.h"
#include "install_ops.h"
#include "resource_ids.h"
#include "strings.h"
#include "version.h"

#include <objbase.h>

#include <cwctype>

namespace {

using namespace plc_install;

struct Options {
    bool silent = false;
    bool skip_confirm = false;
    bool no_relaunch = false;
    bool has_language = false;
    Language language = Language::English;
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
        } else if (arg == L"--yes" || arg == L"/Y") {
            options.skip_confirm = true;
        } else if (arg == L"--no-relaunch") {
            options.no_relaunch = true;
        } else if (arg == L"--lang" && i + 1 < argc) {
            const std::wstring value = argv[++i];
            std::wstring lower;
            lower.reserve(value.size());
            for (const wchar_t ch : value) {
                lower.push_back(static_cast<wchar_t>(std::towlower(ch)));
            }
            if (lower.rfind(L"fa", 0) == 0 || lower == L"persian") {
                options.has_language = true;
                options.language = Language::Persian;
            } else if (lower.rfind(L"en", 0) == 0 || lower == L"english") {
                options.has_language = true;
                options.language = Language::English;
            }
        }
    }
    LocalFree(argv);
    return options;
}

Language detect_system_language() {
    const LANGID lang = GetUserDefaultUILanguage();
    return PRIMARYLANGID(lang) == LANG_PERSIAN ? Language::Persian
                                               : Language::English;
}

bool hklm_uninstall_entry_exists() {
    HKEY key = nullptr;
    const LONG status = RegOpenKeyExW(HKEY_LOCAL_MACHINE, kUninstallSubKey, 0,
                                      KEY_READ | KEY_WOW64_64KEY, &key);
    if (status == ERROR_SUCCESS) {
        RegCloseKey(key);
        return true;
    }
    return false;
}

void remove_empty_plugin_directories(const std::filesystem::path& obs_dir) {
    std::error_code ec;
    std::filesystem::remove(locale_dir(obs_dir), ec);
    ec.clear();
    std::filesystem::remove(models_dir(obs_dir), ec);
    ec.clear();
    std::filesystem::remove(plugin_data_dir(obs_dir), ec);
}

std::vector<std::filesystem::path> installed_files(const std::filesystem::path& obs_dir) {
    return {
        plugin_dll_path(obs_dir),
        models_dir(obs_dir) / L"en-fa.tzf",
        models_dir(obs_dir) / L"silero_vad.onnx",
        locale_path(obs_dir, L"en-US.ini"),
        locale_path(obs_dir, L"fa-IR.ini"),
        locale_path(obs_dir, L"fa.ini"),
        manifest_path(obs_dir),
        license_path(obs_dir),
        notices_path(obs_dir),
    };
}

// The running executable cannot delete itself on Windows, so a hidden cmd.exe
// waits briefly for this process to exit and then removes the uninstaller file.
bool schedule_self_delete(const std::filesystem::path& self) {
    std::wstring command = L"cmd.exe /d /s /c \"ping -n 3 127.0.0.1 >nul & del /f /q \"";
    command += self.wstring();
    command += L"\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::vector<wchar_t> buffer(command.begin(), command.end());
    buffer.push_back(L'\0');
    const BOOL ok = CreateProcessW(nullptr, buffer.data(), nullptr, nullptr, FALSE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    if (ok) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
    }
    // Last resort: remove the uninstaller on the next reboot.
    return MoveFileExW(self.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT) != FALSE;
}

enum class UninstallOutcome { Success, Relaunched, Failed };

UninstallOutcome run_uninstall(const Options& options, Language language,
                               std::wstring& error) {
    const UninstallerStrings& strings = uninstaller_strings(language);
    const std::wstring self = get_module_path(nullptr);
    if (self.empty()) {
        error = format_template(strings.err_failed,
                                {L"Cannot determine the uninstaller location."});
        return UninstallOutcome::Failed;
    }
    const std::filesystem::path self_path(self);
    const std::wstring obs_dir = normalize_directory(self_path.parent_path().wstring());
    if (!has_obs_layout(obs_dir)) {
        error = strings.err_layout;
        return UninstallOutcome::Failed;
    }
    if (is_obs_running()) {
        error = strings.msg_obs_running;
        return UninstallOutcome::Failed;
    }

    if (!is_elevated()) {
        const DWORD probe = probe_directory_writable(obs_dir);
        const bool need_elevation =
            probe == ERROR_ACCESS_DENIED || hklm_uninstall_entry_exists();
        if (need_elevation) {
            if (options.no_relaunch) {
                error = format_template(strings.err_elevation, {obs_dir});
                return UninstallOutcome::Failed;
            }
            std::wstring args = L"--yes --no-relaunch";
            if (options.silent) args += L" --silent";
            args += language == Language::Persian ? L" --lang fa" : L" --lang en";
            if (!shell_execute_runas(self, args)) {
                error = format_template(strings.err_elevation, {obs_dir});
                return UninstallOutcome::Failed;
            }
            return UninstallOutcome::Relaunched;
        }
    }

    const std::filesystem::path root(obs_dir);
    for (const auto& file : installed_files(root)) {
        DWORD error_code = 0;
        if (!delete_file_checked(file.wstring(), error_code)) {
            const std::wstring delete_error = format_template(
                strings.err_cannot_delete,
                {file.wstring(), format_win32_error(error_code)});
            error = format_template(
                strings.err_failed, {delete_error + L"\n" + strings.err_close_obs});
            return UninstallOutcome::Failed;
        }
        delete_file_quiet(std::filesystem::path(file.wstring() + L".plc_tmp"));
        delete_file_quiet(std::filesystem::path(file.wstring() + L".plc_bak"));
    }

    remove_empty_plugin_directories(root);
    delete_uninstall_registry_keys();
    return UninstallOutcome::Success;
}

struct DialogState {
    Language language = Language::English;
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
    HICON icon_header = nullptr;
    HFONT heading_font = nullptr;
};

void align_uninstaller_direction(HWND dialog, Language language) {
    const bool rtl = language == Language::Persian;
    for (const int id : {IDC_UNINSTALL_HEADING, IDC_UNINSTALL_SUBTITLE,
                         IDC_UNINSTALL_BODY}) {
        HWND control = GetDlgItem(dialog, id);
        if (!control) continue;
        LONG_PTR style = GetWindowLongPtrW(control, GWL_STYLE);
        style &= ~static_cast<LONG_PTR>(SS_CENTER | SS_RIGHT);
        style |= rtl ? SS_RIGHT : SS_LEFT;
        SetWindowLongPtrW(control, GWL_STYLE, style);
        InvalidateRect(control, nullptr, TRUE);
    }

    HWND icon = GetDlgItem(dialog, IDC_UNINSTALL_ICON);
    HWND heading = GetDlgItem(dialog, IDC_UNINSTALL_HEADING);
    HWND subtitle = GetDlgItem(dialog, IDC_UNINSTALL_SUBTITLE);
    if (rtl) {
        if (icon) {
            RECT rect{266, 10, 290, 34};
            MapDialogRect(dialog, &rect);
            SetWindowPos(icon, nullptr, rect.left, rect.top,
                         rect.right - rect.left, rect.bottom - rect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        for (HWND control : {heading, subtitle}) {
            if (!control) continue;
            RECT rect{10, 10, 10 + 248, 26};
            if (control == subtitle) rect = {10, 26, 10 + 248, 36};
            MapDialogRect(dialog, &rect);
            SetWindowPos(control, nullptr, rect.left, rect.top,
                         rect.right - rect.left, rect.bottom - rect.top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    InvalidateRect(dialog, nullptr, TRUE);
}

INT_PTR CALLBACK uninstall_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state =
        reinterpret_cast<DialogState*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
    switch (message) {
        case WM_INITDIALOG: {
            state = reinterpret_cast<DialogState*>(lparam);
            SetWindowLongPtrW(dialog, GWLP_USERDATA, lparam);
            const HINSTANCE instance =
                reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(dialog, GWLP_HINSTANCE));
            const UninstallerStrings& strings = uninstaller_strings(state->language);

            HDC screen_dc = GetDC(dialog);
            const int dpi = GetDeviceCaps(screen_dc, LOGPIXELSY);
            ReleaseDC(dialog, screen_dc);
            state->heading_font = CreateFontW(
                -MulDiv(10, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            state->icon_big = static_cast<HICON>(LoadImageW(
                instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
            state->icon_small = static_cast<HICON>(LoadImageW(
                instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                LR_DEFAULTCOLOR));
            state->icon_header = static_cast<HICON>(LoadImageW(
                instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 24, 24,
                LR_DEFAULTCOLOR));
            if (state->icon_big) {
                SendMessageW(dialog, WM_SETICON, ICON_BIG,
                             reinterpret_cast<LPARAM>(state->icon_big));
            }
            if (state->icon_small) {
                SendMessageW(dialog, WM_SETICON, ICON_SMALL,
                             reinterpret_cast<LPARAM>(state->icon_small));
            }
            if (state->icon_header) {
                SendMessageW(GetDlgItem(dialog, IDC_UNINSTALL_ICON), STM_SETICON,
                             reinterpret_cast<WPARAM>(state->icon_header), 0);
            }
            if (state->heading_font) {
                SendMessageW(GetDlgItem(dialog, IDC_UNINSTALL_HEADING), WM_SETFONT,
                             reinterpret_cast<WPARAM>(state->heading_font), TRUE);
            }

            SetWindowTextW(dialog, strings.window_title);
            SetDlgItemTextW(dialog, IDC_UNINSTALL_HEADING, strings.heading);
            SetDlgItemTextW(
                dialog, IDC_UNINSTALL_SUBTITLE,
                format_template(strings.subtitle, {PLC_VERSION_STRING}).c_str());
            SetDlgItemTextW(dialog, IDC_UNINSTALL_BODY, strings.body);
            SetDlgItemTextW(dialog, IDC_UNINSTALL_BUTTON, strings.btn_remove);
            SetDlgItemTextW(dialog, IDCANCEL, strings.btn_cancel);
            align_uninstaller_direction(dialog, state->language);
            return TRUE;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(dialog, &paint);
            RECT client{};
            GetClientRect(dialog, &client);
            FillRect(dc, &client, GetSysColorBrush(COLOR_3DFACE));
            RECT header_rect{0, 0, 300, 42};
            MapDialogRect(dialog, &header_rect);
            RECT header{0, 0, client.right, header_rect.bottom};
            FillRect(dc, &header, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            EndPaint(dialog, &paint);
            return TRUE;
        }
        case WM_CTLCOLORSTATIC: {
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lparam));
            if (id == IDC_UNINSTALL_HEADING || id == IDC_UNINSTALL_SUBTITLE ||
                id == IDC_UNINSTALL_ICON) {
                SetBkMode(reinterpret_cast<HDC>(wparam), TRANSPARENT);
                return reinterpret_cast<INT_PTR>(
                    static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            }
            break;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wparam);
            if (HIWORD(wparam) != BN_CLICKED) break;
            if (id == IDC_UNINSTALL_BUTTON) {
                EndDialog(dialog, IDOK);
                return TRUE;
            }
            if (id == IDCANCEL) {
                EndDialog(dialog, IDCANCEL);
                return TRUE;
            }
            break;
        }
        case WM_CLOSE:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        default:
            break;
    }
    return FALSE;
}

bool show_confirm_dialog(HINSTANCE instance, Language language) {
    DialogState state;
    state.language = language;
    const INT_PTR result =
        DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_UNINSTALLER), nullptr,
                        uninstall_proc, reinterpret_cast<LPARAM>(&state));
    if (state.heading_font) DeleteObject(state.heading_font);
    if (state.icon_big) DestroyIcon(state.icon_big);
    if (state.icon_small) DestroyIcon(state.icon_small);
    if (state.icon_header) DestroyIcon(state.icon_header);
    return result == IDOK;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    const Options options = parse_options();
    const Language language =
        options.has_language ? options.language : detect_system_language();
    const UninstallerStrings& strings = uninstaller_strings(language);

    int exit_code = 0;
    bool confirmed = options.silent || options.skip_confirm;
    if (!confirmed) {
        confirmed = show_confirm_dialog(instance, language);
    }

    if (confirmed) {
        if (!options.silent) {
            while (is_obs_running()) {
                const int answer = MessageBoxW(nullptr, strings.msg_obs_running,
                                               strings.window_title,
                                               MB_RETRYCANCEL | MB_ICONWARNING);
                if (answer != IDRETRY) {
                    CoUninitialize();
                    return 0;
                }
            }
        }

        std::wstring error;
        const UninstallOutcome outcome = run_uninstall(options, language, error);
        if (outcome == UninstallOutcome::Success) {
            if (!options.silent) {
                MessageBoxW(nullptr, strings.msg_success, strings.window_title,
                            MB_OK | MB_ICONINFORMATION);
            }
            const std::filesystem::path self(get_module_path(nullptr));
            if (!schedule_self_delete(self)) {
                exit_code = 1;
                if (!options.silent) {
                    const std::wstring message = format_template(
                        strings.err_failed, {strings.err_self_delete});
                    MessageBoxW(nullptr, message.c_str(), strings.window_title,
                                MB_OK | MB_ICONERROR);
                }
            }
        } else if (outcome == UninstallOutcome::Relaunched) {
            exit_code = 0;
        } else {
            exit_code = 1;
            if (!options.silent) {
                MessageBoxW(nullptr, error.c_str(), strings.window_title,
                            MB_OK | MB_ICONERROR);
            }
        }
    }

    CoUninitialize();
    return exit_code;
}
