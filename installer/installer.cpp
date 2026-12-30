#include "common.h"
#include "install_ops.h"
#include "resource_ids.h"
#include "strings.h"
#include "version.h"

#include <commctrl.h>
#include <shlobj.h>

#include <algorithm>
#include <cwctype>
#include <thread>

namespace {

using namespace plc_install;

constexpr const wchar_t* kAppDisplayVersion = PLC_VERSION_STRING;
constexpr UINT kMsgProgress = WM_APP + 1;
constexpr UINT kMsgInstallDone = WM_APP + 2;

struct Options {
    bool silent = false;
    bool install_now = false;
    bool ready_page = false;
    bool has_language = false;
    Language language = Language::English;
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
        } else if (arg == L"--ready") {
            options.ready_page = true;
        } else if (arg == L"--obs" && i + 1 < argc) {
            options.obs_dir = normalize_directory(argv[++i]);
        } else if (arg.rfind(L"--obs=", 0) == 0) {
            options.obs_dir = normalize_directory(arg.substr(6));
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

FileVersion current_plugin_version() {
    FileVersion version;
    if (!parse_version_text(PLC_VERSION_STRING, version)) {
        version = FileVersion{};
    }
    return version;
}

bool same_version(const FileVersion& a, const FileVersion& b) {
    return a.major == b.major && a.minor == b.minor && a.patch == b.patch &&
           a.build == b.build;
}

std::wstring describe_action(const std::wstring& existing_version,
                             const InstallerStrings& strings) {
    if (existing_version.empty()) {
        return format_template(strings.action_new, {});
    }
    const FileVersion current = current_plugin_version();
    FileVersion existing;
    if (!parse_version_text(existing_version, existing)) {
        return format_template(strings.action_reinstall, {PLC_VERSION_STRING});
    }
    if (same_version(existing, current)) {
        return format_template(strings.action_reinstall, {PLC_VERSION_STRING});
    }
    if (version_less(existing, current)) {
        return format_template(strings.action_upgrade, {existing_version, PLC_VERSION_STRING});
    }
    return format_template(strings.action_downgrade, {existing_version, PLC_VERSION_STRING});
}

struct LocationInspection {
    enum class Problem { None, Empty, Missing, VersionUnreadable, VersionTooOld };

    std::filesystem::path root;
    Problem problem = Problem::Empty;
    bool valid = false;
    std::wstring obs_version;
    std::wstring existing_version;
};

LocationInspection inspect_location(const std::wstring& raw_path) {
    LocationInspection info;
    const std::wstring normalized = normalize_directory(raw_path);
    info.root = std::filesystem::path(normalized);
    if (normalized.empty()) {
        info.problem = LocationInspection::Problem::Empty;
        return info;
    }
    if (!has_obs_layout(normalized)) {
        info.problem = LocationInspection::Problem::Missing;
        return info;
    }
    const std::filesystem::path exe =
        info.root / L"bin" / L"64bit" / L"obs64.exe";
    FileVersion version;
    if (!read_file_version(exe, version)) {
        info.problem = LocationInspection::Problem::VersionUnreadable;
        return info;
    }
    info.obs_version = format_file_version(version);
    if (!version_at_least(version, kMinObsVersionMajor, kMinObsVersionMinor,
                          kMinObsVersionPatch)) {
        info.problem = LocationInspection::Problem::VersionTooOld;
        return info;
    }
    info.problem = LocationInspection::Problem::None;
    info.valid = true;
    info.existing_version = installed_plugin_version(info.root);
    return info;
}

std::wstring location_status_text(const LocationInspection& info,
                                  const InstallerStrings& strings) {
    switch (info.problem) {
        case LocationInspection::Problem::Empty:
            return strings.loc_status_empty;
        case LocationInspection::Problem::Missing:
            return format_template(strings.loc_status_missing, {info.root.wstring()});
        case LocationInspection::Problem::VersionUnreadable:
            return strings.loc_status_version_error;
        case LocationInspection::Problem::VersionTooOld:
            return format_template(strings.loc_status_too_old, {info.obs_version});
        case LocationInspection::Problem::None:
            break;
    }

    std::wstring text =
        format_template(strings.loc_status_ok, {info.obs_version}) + L"\n";
    if (info.existing_version.empty()) {
        text += strings.existing_none;
        return text;
    }
    const FileVersion current = current_plugin_version();
    FileVersion existing;
    if (!parse_version_text(info.existing_version, existing)) {
        text += format_template(strings.existing_same, {info.existing_version});
    } else if (same_version(existing, current)) {
        text += format_template(strings.existing_same, {info.existing_version});
    } else if (version_less(existing, current)) {
        text += format_template(strings.existing_upgrade,
                                {info.existing_version, PLC_VERSION_STRING});
    } else {
        text += format_template(strings.existing_downgrade,
                                {info.existing_version, PLC_VERSION_STRING});
    }
    return text;
}

struct WorkerResult {
    InstallResult result;
    std::wstring obs_dir;
};

struct WizardState {
    HINSTANCE instance = nullptr;
    HWND main = nullptr;
    HWND pages[6] = {};
    HFONT title_font = nullptr;
    HFONT heading_font = nullptr;
    HICON icon_big = nullptr;
    HICON icon_small = nullptr;
    HICON icon_header = nullptr;

    Language language = Language::English;
    Options options;
    int page = kPageWelcome;
    bool license_accepted = false;
    std::wstring obs_dir_text;
    LocationInspection location;

    bool installing = false;
    bool install_success = false;
    std::wstring install_dir;
    std::thread worker;
};

WizardState* g_wizard = nullptr;

std::wstring get_control_text(HWND parent, int control_id) {
    const int length = GetWindowTextLengthW(GetDlgItem(parent, control_id));
    if (length <= 0) return {};
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(GetDlgItem(parent, control_id), text.data(),
                                      length + 1);
    text.resize(static_cast<std::size_t>(std::max(copied, 0)));
    return text;
}

void set_control_text(HWND parent, int control_id, const std::wstring& text) {
    SetDlgItemTextW(parent, control_id, text.c_str());
}

// Static controls default to left alignment. Flip them to right alignment for
// Persian so mixed right-to-left text reads naturally.
void set_static_alignment(HWND parent, int control_id, bool rtl) {
    if (!parent) return;
    HWND control = GetDlgItem(parent, control_id);
    if (!control) return;
    LONG_PTR style = GetWindowLongPtrW(control, GWL_STYLE);
    style &= ~static_cast<LONG_PTR>(SS_CENTER | SS_RIGHT);
    style |= rtl ? SS_RIGHT : SS_LEFT;
    SetWindowLongPtrW(control, GWL_STYLE, style);
    InvalidateRect(control, nullptr, TRUE);
}

void move_dialog_item(HWND parent, int control_id, int x, int y, int width,
                      int height) {
    if (!parent) return;
    HWND control = GetDlgItem(parent, control_id);
    if (!control) return;
    RECT rect{x, y, x + width, y + height};
    MapDialogRect(parent, &rect);
    SetWindowPos(control, nullptr, rect.left, rect.top, rect.right - rect.left,
                 rect.bottom - rect.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void apply_direction(WizardState* state) {
    if (!state || !state->main) return;
    const bool rtl = state->language == Language::Persian;

    set_static_alignment(state->main, IDC_HEADER_TITLE, rtl);
    set_static_alignment(state->main, IDC_HEADER_SUBTITLE, rtl);
    if (rtl) {
        move_dialog_item(state->main, IDC_HEADER_ICON, 386, 9, 24, 24);
        move_dialog_item(state->main, IDC_HEADER_TITLE, 10, 8, 368, 16);
        move_dialog_item(state->main, IDC_HEADER_SUBTITLE, 10, 24, 368, 12);
    } else {
        move_dialog_item(state->main, IDC_HEADER_ICON, 10, 9, 24, 24);
        move_dialog_item(state->main, IDC_HEADER_TITLE, 40, 8, 368, 16);
        move_dialog_item(state->main, IDC_HEADER_SUBTITLE, 40, 24, 368, 12);
    }

    const struct {
        int page;
        int control;
    } kAligned[] = {
        {kPageWelcome, IDC_WELCOME_TEXT},   {kPageWelcome, IDC_LANG_LABEL},
        {kPageLicense, IDC_LICENSE_INTRO},  {kPageLocation, IDC_LOCATION_LABEL},
        {kPageLocation, IDC_LOCATION_STATUS}, {kPageLocation, IDC_LOCATION_HINT},
        {kPageReady, IDC_READY_SUMMARY},    {kPageProgress, IDC_PROGRESS_STATUS},
        {kPageFinish, IDC_FINISH_HEADING},  {kPageFinish, IDC_FINISH_SUMMARY},
    };
    for (const auto& entry : kAligned) {
        set_static_alignment(state->pages[entry.page], entry.control, rtl);
    }
    InvalidateRect(state->main, nullptr, TRUE);
}

int CALLBACK browse_callback(HWND hwnd, UINT message, LPARAM, LPARAM data) {
    if (message == BFFM_INITIALIZED && data) {
        SendMessageW(hwnd, BFFM_SETSELECTIONW, TRUE, data);
    }
    return 0;
}

void browse_for_obs(WizardState* state);

void update_header(WizardState* state) {
    if (!state || !state->main) return;
    const InstallerStrings& strings = installer_strings(state->language);
    set_control_text(state->main, IDC_HEADER_TITLE, strings.page_title[state->page]);
    set_control_text(state->main, IDC_HEADER_SUBTITLE,
                     strings.page_subtitle[state->page]);
}

void refresh_ready(WizardState* state) {
    if (!state || !state->pages[kPageReady]) return;
    const InstallerStrings& strings = installer_strings(state->language);
    std::wstring text;
    if (state->location.valid) {
        const unsigned long long bytes = resource_total_bytes(
            state->instance,
            {IDR_PAYLOAD_DLL, IDR_PAYLOAD_ASR, IDR_PAYLOAD_VAD, IDR_PAYLOAD_LOCALE_EN,
             IDR_PAYLOAD_LOCALE_FA, IDR_PAYLOAD_MANIFEST, IDR_PAYLOAD_LICENSE,
             IDR_PAYLOAD_NOTICES, IDR_PAYLOAD_UNINSTALL});
        const std::wstring megabytes =
            std::to_wstring((bytes + 1024ULL * 1024ULL - 1) / (1024ULL * 1024ULL));
        text = format_template(
            strings.ready_summary,
            {state->location.root.wstring(), state->location.obs_version,
             describe_action(state->location.existing_version, strings),
             PLC_VERSION_STRING, megabytes});
    }
    set_control_text(state->pages[kPageReady], IDC_READY_SUMMARY, text);
}

void refresh_finish(WizardState* state) {
    if (!state || !state->pages[kPageFinish]) return;
    const InstallerStrings& strings = installer_strings(state->language);
    std::wstring summary;
    if (state->install_success) {
        summary = format_template(strings.finish_summary,
                                  {PLC_VERSION_STRING, state->install_dir});
    }
    set_control_text(state->pages[kPageFinish], IDC_FINISH_SUMMARY, summary);
    set_control_text(state->pages[kPageFinish], IDC_FINISH_HEADING,
                     strings.finish_heading);
    set_control_text(state->pages[kPageFinish], IDC_LAUNCH_OBS, strings.launch_obs);
}

void update_navigation(WizardState* state) {
    if (!state || !state->main) return;
    const InstallerStrings& strings = installer_strings(state->language);
    const bool installing = state->installing;

    bool show_back = false;
    bool show_next = true;
    bool can_next = false;
    const wchar_t* next_label = strings.btn_next;
    switch (state->page) {
        case kPageWelcome:
            can_next = true;
            break;
        case kPageLicense:
            show_back = true;
            can_next = state->license_accepted;
            break;
        case kPageLocation:
            show_back = true;
            can_next = state->location.valid;
            break;
        case kPageReady:
            show_back = true;
            can_next = true;
            next_label = strings.btn_install;
            break;
        case kPageProgress:
            show_next = false;
            can_next = false;
            break;
        case kPageFinish:
            can_next = true;
            next_label = strings.btn_finish;
            break;
        default:
            break;
    }

    HWND back = GetDlgItem(state->main, IDC_BACK);
    HWND next = GetDlgItem(state->main, IDC_NEXT);
    HWND cancel = GetDlgItem(state->main, IDCANCEL);

    ShowWindow(back, show_back ? SW_SHOW : SW_HIDE);
    EnableWindow(back, show_back && !installing);
    SetWindowTextW(back, strings.btn_back);

    ShowWindow(next, show_next ? SW_SHOW : SW_HIDE);
    EnableWindow(next, show_next && can_next && !installing);
    SetWindowTextW(next, next_label);

    const bool show_cancel = state->page != kPageFinish;
    ShowWindow(cancel, show_cancel ? SW_SHOW : SW_HIDE);
    EnableWindow(cancel, show_cancel && !installing);
    SetWindowTextW(cancel, strings.btn_cancel);

    if (state->main) {
        SendMessageW(state->main, DM_SETDEFID, show_next ? IDC_NEXT : 0, 0);
    }
}

void refresh_location(WizardState* state) {
    if (!state || !state->pages[kPageLocation]) return;
    const std::wstring raw = get_control_text(state->pages[kPageLocation], IDC_OBS_PATH);
    state->obs_dir_text = normalize_directory(raw);
    state->location = inspect_location(raw);
    const InstallerStrings& strings = installer_strings(state->language);
    set_control_text(state->pages[kPageLocation], IDC_LOCATION_STATUS,
                     location_status_text(state->location, strings));
    refresh_ready(state);
    update_navigation(state);
}

void apply_license_text(WizardState* state) {
    if (!state || !state->pages[kPageLicense]) return;
    std::wstring license =
        load_resource_utf8(state->instance, IDR_PAYLOAD_NOTICES);
    std::wstring gpl = load_resource_utf8(state->instance, IDR_PAYLOAD_LICENSE);
    if (!license.empty() && !gpl.empty()) license += L"\r\n\r\n";
    license += gpl;
    HWND edit = GetDlgItem(state->pages[kPageLicense], IDC_LICENSE_TEXT);
    SetWindowTextW(edit, license.c_str());
    SendMessageW(edit, EM_SETSEL, 0, 0);
    SendMessageW(edit, EM_SCROLLCARET, 0, 0);
}

void apply_language(WizardState* state) {
    if (!state || !state->main) return;
    const InstallerStrings& strings = installer_strings(state->language);

    SetWindowTextW(state->main, strings.window_title);
    if (state->pages[kPageWelcome]) {
        set_control_text(state->pages[kPageWelcome], IDC_WELCOME_TEXT,
                         strings.welcome_text);
        set_control_text(state->pages[kPageWelcome], IDC_LANG_LABEL,
                         strings.lang_label);
        HWND combo = GetDlgItem(state->pages[kPageWelcome], IDC_LANG_COMBO);
        SendMessageW(combo, CB_SETCURSEL,
                     state->language == Language::Persian ? 1 : 0, 0);
    }
    if (state->pages[kPageLicense]) {
        set_control_text(state->pages[kPageLicense], IDC_LICENSE_INTRO,
                         strings.license_intro);
        set_control_text(state->pages[kPageLicense], IDC_ACCEPT_LICENSE,
                         strings.license_accept);
        apply_license_text(state);
    }
    if (state->pages[kPageLocation]) {
        set_control_text(state->pages[kPageLocation], IDC_LOCATION_LABEL,
                         strings.loc_prompt);
        set_control_text(state->pages[kPageLocation], IDC_BROWSE, strings.btn_browse);
        set_control_text(state->pages[kPageLocation], IDC_LOCATION_HINT,
                         strings.loc_hint);
        refresh_location(state);
    }
    if (state->pages[kPageProgress]) {
        set_control_text(state->pages[kPageProgress], IDC_PROGRESS_STATUS,
                         strings.progress_prepare);
    }
    refresh_ready(state);
    refresh_finish(state);
    update_header(state);
    update_navigation(state);
    apply_direction(state);
}

void show_page(WizardState* state, int page) {
    if (!state || !state->main) return;
    state->page = page;
    for (int i = 0; i < 6; ++i) {
        if (state->pages[i]) {
            ShowWindow(state->pages[i], i == page ? SW_SHOW : SW_HIDE);
        }
    }
    if (page == kPageProgress && state->pages[kPageProgress]) {
        SendMessageW(GetDlgItem(state->pages[kPageProgress], IDC_PROGRESS_BAR),
                     PBM_SETPOS, 0, 0);
    }
    if (page == kPageLocation) refresh_location(state);
    if (page == kPageReady) refresh_ready(state);
    if (page == kPageFinish) refresh_finish(state);
    update_header(state);
    update_navigation(state);

    HWND focus = GetDlgItem(state->main, IDC_NEXT);
    const bool focus_next = focus && IsWindowVisible(focus) && IsWindowEnabled(focus);
    if (!focus_next) {
        if (page == kPageLocation && state->pages[kPageLocation]) {
            focus = GetDlgItem(state->pages[kPageLocation], IDC_OBS_PATH);
        } else if (page == kPageLicense && state->pages[kPageLicense]) {
            focus = GetDlgItem(state->pages[kPageLicense], IDC_ACCEPT_LICENSE);
        } else if (!focus) {
            focus = state->main;
        }
    }
    if (focus) SetFocus(focus);
}

bool launch_desktop_process(const std::wstring& exe, const std::wstring& workdir) {
    auto shell_launch = [&]() -> bool {
        const HINSTANCE result =
            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, workdir.c_str(),
                          SW_SHOWNORMAL);
        return reinterpret_cast<INT_PTR>(result) > 32;
    };
    if (!is_elevated()) return shell_launch();

    // Launch through the logged-in user's explorer token so OBS does not
    // inherit the installer's elevated administrator token.
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        if (Process32FirstW(snapshot, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, L"explorer.exe") != 0) continue;
                HANDLE process =
                    OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
                if (!process) continue;
                HANDLE token = nullptr;
                bool launched = false;
                if (OpenProcessToken(process, TOKEN_DUPLICATE | TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY,
                                     &token)) {
                    HANDLE primary = nullptr;
                    if (DuplicateTokenEx(token, MAXIMUM_ALLOWED, nullptr,
                                         SecurityImpersonation, TokenPrimary, &primary)) {
                        STARTUPINFOW startup{};
                        startup.cb = sizeof(startup);
                        PROCESS_INFORMATION info{};
                        std::wstring command = quote_arg(exe);
                        std::vector<wchar_t> buffer(command.begin(), command.end());
                        buffer.push_back(L'\0');
                        if (CreateProcessWithTokenW(primary, LOGON_WITH_PROFILE, exe.c_str(),
                                                    buffer.data(), 0, nullptr, workdir.c_str(),
                                                    &startup, &info)) {
                            CloseHandle(info.hThread);
                            CloseHandle(info.hProcess);
                            launched = true;
                        }
                        CloseHandle(primary);
                    }
                    CloseHandle(token);
                }
                CloseHandle(process);
                if (launched) {
                    CloseHandle(snapshot);
                    return true;
                }
            } while (Process32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }
    return shell_launch();
}

void launch_obs(WizardState* state) {
    const InstallerStrings& strings = installer_strings(state->language);
    const std::filesystem::path exe =
        std::filesystem::path(state->install_dir) / L"bin" / L"64bit" / L"obs64.exe";
    const std::wstring workdir = exe.parent_path().wstring();
    if (!launch_desktop_process(exe.wstring(), workdir)) {
        MessageBoxW(state->main, strings.msg_launch_failed, strings.window_title,
                    MB_OK | MB_ICONWARNING);
    }
}

void start_install(WizardState* state) {
    if (!state || state->installing || !state->location.valid) return;
    const InstallerStrings& strings = installer_strings(state->language);
    const std::wstring obs_dir = state->location.root.wstring();

    while (is_obs_running()) {
        const int answer = MessageBoxW(state->main, strings.err_obs_running,
                                       strings.err_title,
                                       MB_RETRYCANCEL | MB_ICONWARNING);
        if (answer != IDRETRY) return;
    }

    const DWORD probe = probe_directory_writable(state->location.root);
    if (probe == ERROR_ACCESS_DENIED) {
        if (is_elevated()) {
            MessageBoxW(state->main, strings.err_elevation, strings.err_title,
                        MB_OK | MB_ICONERROR);
            return;
        }
        std::wstring args = L"--ready --obs " + quote_arg(obs_dir);
        args += state->language == Language::Persian ? L" --lang fa" : L" --lang en";
        if (!shell_execute_runas(get_module_path(nullptr), args)) {
            MessageBoxW(state->main, strings.err_elevation, strings.err_title,
                        MB_OK | MB_ICONERROR);
        } else {
            EndDialog(state->main, IDOK);
        }
        return;
    }
    if (probe != ERROR_SUCCESS) {
        const std::wstring detail = L"Cannot write to \"" + obs_dir + L"\": " +
                                    format_win32_error(probe);
        const std::wstring message =
            format_template(strings.err_install_failed, {detail});
        MessageBoxW(state->main, message.c_str(), strings.err_title,
                    MB_OK | MB_ICONERROR);
        return;
    }

    state->installing = true;
    state->install_success = false;
    state->install_dir = obs_dir;
    CheckDlgButton(state->pages[kPageFinish], IDC_LAUNCH_OBS, BST_UNCHECKED);
    show_page(state, kPageProgress);

    state->worker = std::thread([state, obs_dir]() {
        InstallResult result = perform_install(
            state->instance, std::filesystem::path(obs_dir),
            [state](int percent, const std::wstring& message) {
                auto* heap = new std::wstring(message);
                if (!PostMessageW(state->main, kMsgProgress, static_cast<WPARAM>(percent),
                                  reinterpret_cast<LPARAM>(heap))) {
                    delete heap;
                }
            });
        auto* payload = new WorkerResult{std::move(result), obs_dir};
        if (!PostMessageW(state->main, kMsgInstallDone, 0,
                          reinterpret_cast<LPARAM>(payload))) {
            delete payload;
        }
    });
}

void handle_install_progress(WizardState* state, int percent, std::wstring* message) {
    const InstallerStrings& strings = installer_strings(state->language);
    if (state->pages[kPageProgress]) {
        SendMessageW(GetDlgItem(state->pages[kPageProgress], IDC_PROGRESS_BAR),
                     PBM_SETPOS, static_cast<WPARAM>(std::clamp(percent, 0, 100)), 0);
        std::wstring status;
        if (percent >= 100) {
            status = strings.progress_done;
        } else if (percent >= 84) {
            status = strings.progress_register;
        } else if (message && !message->empty()) {
            status = format_template(strings.progress_writing, {*message});
        } else {
            status = strings.progress_prepare;
        }
        set_control_text(state->pages[kPageProgress], IDC_PROGRESS_STATUS, status);
    }
    delete message;
}

void handle_install_done(WizardState* state, WorkerResult* payload) {
    if (state->worker.joinable()) state->worker.join();
    state->installing = false;
    const InstallerStrings& strings = installer_strings(state->language);

    const InstallResult result = payload ? payload->result : InstallResult{};
    const std::wstring obs_dir = payload ? payload->obs_dir : std::wstring();
    delete payload;

    if (result.ok()) {
        state->install_success = true;
        state->install_dir = obs_dir;
        CheckDlgButton(state->pages[kPageFinish], IDC_LAUNCH_OBS, BST_CHECKED);
        show_page(state, kPageFinish);
        return;
    }

    std::wstring message;
    switch (result.error) {
        case InstallError::ObsRunning:
            message = strings.err_obs_running;
            break;
        case InstallError::InvalidFolder:
            message = strings.err_invalid_folder;
            break;
        default:
            message = format_template(strings.err_install_failed, {result.detail});
            break;
    }
    MessageBoxW(state->main, message.c_str(), strings.err_title,
                MB_OK | MB_ICONERROR);
    show_page(state, kPageReady);
}

void on_cancel(WizardState* state) {
    if (!state || state->installing) return;
    if (state->page == kPageFinish) {
        EndDialog(state->main, IDOK);
        return;
    }
    const InstallerStrings& strings = installer_strings(state->language);
    if (MessageBoxW(state->main, strings.confirm_exit, strings.window_title,
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
        EndDialog(state->main, IDCANCEL);
    }
}

void on_next(WizardState* state) {
    if (!state || state->installing) return;
    switch (state->page) {
        case kPageWelcome:
            show_page(state, kPageLicense);
            break;
        case kPageLicense:
            if (state->license_accepted) show_page(state, kPageLocation);
            break;
        case kPageLocation:
            if (state->location.valid) show_page(state, kPageReady);
            break;
        case kPageReady:
            start_install(state);
            break;
        case kPageFinish:
            if (IsDlgButtonChecked(state->pages[kPageFinish], IDC_LAUNCH_OBS) ==
                BST_CHECKED) {
                launch_obs(state);
            }
            EndDialog(state->main, IDOK);
            break;
        default:
            break;
    }
}

void on_back(WizardState* state) {
    if (!state || state->installing) return;
    if (state->page == kPageLicense) show_page(state, kPageWelcome);
    else if (state->page == kPageLocation) show_page(state, kPageLicense);
    else if (state->page == kPageReady) show_page(state, kPageLocation);
}

void browse_for_obs(WizardState* state) {
    if (!state || !state->pages[kPageLocation]) return;
    const InstallerStrings& strings = installer_strings(state->language);
    const std::wstring current =
        get_control_text(state->pages[kPageLocation], IDC_OBS_PATH);
    BROWSEINFOW info{};
    info.hwndOwner = state->main;
    info.lpszTitle = strings.loc_prompt;
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    info.lpfn = browse_callback;
    info.lParam = reinterpret_cast<LPARAM>(current.c_str());

    PIDLIST_ABSOLUTE item = SHBrowseForFolderW(&info);
    if (!item) return;
    wchar_t path[MAX_PATH] = {};
    const BOOL ok = SHGetPathFromIDListW(item, path);
    CoTaskMemFree(item);
    if (ok && path[0] != L'\0') {
        SetDlgItemTextW(state->pages[kPageLocation], IDC_OBS_PATH,
                        normalize_directory(path).c_str());
        refresh_location(state);
    }
}

INT_PTR CALLBACK page_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state =
        reinterpret_cast<WizardState*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
    switch (message) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dialog, GWLP_USERDATA, lparam);
            return TRUE;
        case WM_COMMAND: {
            if (!state) break;
            const int id = LOWORD(wparam);
            const int code = HIWORD(wparam);
            if (id == IDC_LANG_COMBO && code == CBN_SELCHANGE) {
                const int selection = static_cast<int>(
                    SendMessageW(GetDlgItem(dialog, IDC_LANG_COMBO), CB_GETCURSEL, 0, 0));
                const Language language =
                    selection == 1 ? Language::Persian : Language::English;
                if (language != state->language) {
                    state->language = language;
                    apply_language(state);
                }
                return TRUE;
            }
            if (id == IDC_ACCEPT_LICENSE && code == BN_CLICKED) {
                state->license_accepted =
                    IsDlgButtonChecked(dialog, IDC_ACCEPT_LICENSE) == BST_CHECKED;
                update_navigation(state);
                return TRUE;
            }
            if (id == IDC_BROWSE && code == BN_CLICKED) {
                browse_for_obs(state);
                return TRUE;
            }
            if (id == IDC_OBS_PATH && code == EN_CHANGE) {
                refresh_location(state);
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLORSTATIC: {
            if (!state) break;
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lparam));
            if (id == IDC_LOCATION_STATUS) {
                HDC dc = reinterpret_cast<HDC>(wparam);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, state->location.valid ? RGB(0, 110, 60)
                                                       : RGB(175, 30, 30));
                return reinterpret_cast<INT_PTR>(GetSysColorBrush(COLOR_3DFACE));
            }
            break;
        }
        default:
            break;
    }
    return FALSE;
}

INT_PTR CALLBACK wizard_proc(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* state =
        reinterpret_cast<WizardState*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
    switch (message) {
        case WM_INITDIALOG: {
            state = reinterpret_cast<WizardState*>(lparam);
            g_wizard = state;
            state->main = dialog;
            SetWindowLongPtrW(dialog, GWLP_USERDATA, lparam);
            state->instance =
                reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(dialog, GWLP_HINSTANCE));

            HDC screen_dc = GetDC(dialog);
            const int dpi = GetDeviceCaps(screen_dc, LOGPIXELSY);
            ReleaseDC(dialog, screen_dc);
            state->title_font = CreateFontW(
                -MulDiv(12, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            state->heading_font = CreateFontW(
                -MulDiv(10, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            state->icon_big = static_cast<HICON>(LoadImageW(
                state->instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
            state->icon_small = static_cast<HICON>(LoadImageW(
                state->instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
                LR_DEFAULTCOLOR));
            state->icon_header = static_cast<HICON>(LoadImageW(
                state->instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 24, 24,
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
                SendMessageW(GetDlgItem(dialog, IDC_HEADER_ICON), STM_SETICON,
                             reinterpret_cast<WPARAM>(state->icon_header), 0);
            }
            if (state->title_font) {
                SendMessageW(GetDlgItem(dialog, IDC_HEADER_TITLE), WM_SETFONT,
                             reinterpret_cast<WPARAM>(state->title_font), TRUE);
            }
            SetWindowLongPtrW(dialog, GWL_EXSTYLE,
                              GetWindowLongPtrW(dialog, GWL_EXSTYLE) | WS_EX_CONTROLPARENT);

            static const int kPageIds[6] = {
                IDD_PAGE_WELCOME, IDD_PAGE_LICENSE, IDD_PAGE_LOCATION,
                IDD_PAGE_READY,   IDD_PAGE_PROGRESS, IDD_PAGE_FINISH,
            };
            for (int i = 0; i < 6; ++i) {
                state->pages[i] = CreateDialogParamW(
                    state->instance, MAKEINTRESOURCEW(kPageIds[i]), dialog, page_proc,
                    reinterpret_cast<LPARAM>(state));
            }
            if (state->heading_font && state->pages[kPageFinish]) {
                SendMessageW(GetDlgItem(state->pages[kPageFinish], IDC_FINISH_HEADING),
                             WM_SETFONT, reinterpret_cast<WPARAM>(state->heading_font),
                             TRUE);
            }
            RECT page_rect{10, 50, 10 + 400, 50 + 174};
            MapDialogRect(dialog, &page_rect);
            for (HWND page : state->pages) {
                if (!page) continue;
                SetWindowPos(page, nullptr, page_rect.left, page_rect.top,
                             page_rect.right - page_rect.left,
                             page_rect.bottom - page_rect.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }

            HWND combo = state->pages[kPageWelcome]
                             ? GetDlgItem(state->pages[kPageWelcome], IDC_LANG_COMBO)
                             : nullptr;
            if (combo) {
                SendMessageW(combo, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(L"English"));
                SendMessageW(combo, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(L"فارسی"));
            }
            if (state->pages[kPageLocation]) {
                SetDlgItemTextW(state->pages[kPageLocation], IDC_OBS_PATH,
                                state->obs_dir_text.c_str());
            }

            apply_language(state);
            if (state->options.ready_page && state->location.valid) {
                show_page(state, kPageReady);
            } else {
                show_page(state, kPageWelcome);
            }
            return TRUE;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(dialog, &paint);
            RECT client{};
            GetClientRect(dialog, &client);
            FillRect(dc, &client, GetSysColorBrush(COLOR_3DFACE));
            RECT header{0, 0, client.right, 0};
            RECT header_rect{0, 0, 420, 44};
            MapDialogRect(dialog, &header_rect);
            header.bottom = header_rect.bottom;
            FillRect(dc, &header, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            EndPaint(dialog, &paint);
            return TRUE;
        }
        case WM_CTLCOLORSTATIC: {
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(lparam));
            if (id == IDC_HEADER_TITLE || id == IDC_HEADER_SUBTITLE ||
                id == IDC_HEADER_ICON) {
                SetBkMode(reinterpret_cast<HDC>(wparam), TRANSPARENT);
                return reinterpret_cast<INT_PTR>(
                    static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
            }
            break;
        }
        case WM_COMMAND: {
            if (!state) break;
            const int id = LOWORD(wparam);
            if (HIWORD(wparam) != BN_CLICKED) break;
            if (id == IDC_BACK) {
                on_back(state);
                return TRUE;
            }
            if (id == IDC_NEXT) {
                on_next(state);
                return TRUE;
            }
            if (id == IDCANCEL) {
                on_cancel(state);
                return TRUE;
            }
            break;
        }
        case kMsgProgress: {
            if (!state) break;
            handle_install_progress(state, static_cast<int>(wparam),
                                    reinterpret_cast<std::wstring*>(lparam));
            return TRUE;
        }
        case kMsgInstallDone: {
            if (!state) break;
            handle_install_done(state, reinterpret_cast<WorkerResult*>(lparam));
            return TRUE;
        }
        case WM_SYSCOMMAND: {
            if ((wparam & 0xFFF0) == SC_CLOSE) {
                if (state && state->installing) return TRUE;
                SendMessageW(dialog, WM_CLOSE, 0, 0);
                return TRUE;
            }
            break;
        }
        case WM_CLOSE: {
            if (!state) break;
            if (state->installing) return TRUE;
            on_cancel(state);
            return TRUE;
        }
        case WM_DESTROY: {
            if (state && state->worker.joinable()) state->worker.join();
            g_wizard = nullptr;
            return TRUE;
        }
        default:
            break;
    }
    return FALSE;
}

std::wstring install_error_message(const InstallResult& result, Language language) {
    const InstallerStrings& strings = installer_strings(language);
    switch (result.error) {
        case InstallError::ObsRunning:
            return strings.err_obs_running;
        case InstallError::InvalidFolder:
            return strings.err_invalid_folder;
        case InstallError::WriteFailed:
        case InstallError::RegisterFailed:
            return format_template(strings.err_install_failed, {result.detail});
        case InstallError::None:
        default:
            return {};
    }
}

void show_installed_message(HWND owner, const std::wstring& obs_dir,
                            Language language) {
    const InstallerStrings& strings = installer_strings(language);
    const std::wstring message = format_template(
        strings.msg_installed, {PLC_VERSION_STRING, normalize_directory(obs_dir)});
    MessageBoxW(owner, message.c_str(), strings.window_title,
                MB_OK | MB_ICONINFORMATION);
}

enum class InstallOutcome { Success, Relaunched, Failed };

InstallOutcome run_install(const std::wstring& raw_obs_dir, bool relaunch_if_needed,
                           bool silent, Language language, std::wstring& error) {
    const InstallerStrings& strings = installer_strings(language);
    const std::wstring obs_dir = normalize_directory(raw_obs_dir);
    if (obs_dir.empty() || !has_obs_layout(obs_dir)) {
        error = strings.err_invalid_folder;
        return InstallOutcome::Failed;
    }
    if (is_obs_running()) {
        error = strings.err_obs_running;
        return InstallOutcome::Failed;
    }

    const DWORD probe = probe_directory_writable(obs_dir);
    if (probe == ERROR_ACCESS_DENIED) {
        if (!relaunch_if_needed) {
            error = strings.err_elevation;
            return InstallOutcome::Failed;
        }
        std::wstring args = silent ? L"--silent --install --obs " : L"--install --obs ";
        args += quote_arg(obs_dir);
        args += language == Language::Persian ? L" --lang fa" : L" --lang en";
        if (!shell_execute_runas(get_module_path(nullptr), args)) {
            error = strings.err_elevation;
            return InstallOutcome::Failed;
        }
        return InstallOutcome::Relaunched;
    }
    if (probe != ERROR_SUCCESS) {
        error = format_template(
            strings.err_install_failed,
            {L"Cannot write to \"" + obs_dir + L"\": " + format_win32_error(probe)});
        return InstallOutcome::Failed;
    }

    const InstallResult result =
        perform_install(GetModuleHandleW(nullptr), std::filesystem::path(obs_dir), nullptr);
    if (!result.ok()) {
        error = install_error_message(result, language);
        return InstallOutcome::Failed;
    }
    return InstallOutcome::Success;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&controls);

    const Options options = parse_options();
    const Language system_language =
        options.has_language ? options.language : detect_system_language();
    const std::wstring detected =
        options.obs_dir.empty() ? detect_obs_directory() : options.obs_dir;

    int exit_code = 0;
    if (options.install_now) {
        std::wstring error;
        const InstallOutcome outcome =
            run_install(detected, false, options.silent, system_language, error);
        if (outcome == InstallOutcome::Success) {
            if (!options.silent) show_installed_message(nullptr, detected, system_language);
        } else {
            exit_code = 1;
            if (!options.silent) {
                const InstallerStrings& strings = installer_strings(system_language);
                MessageBoxW(nullptr, error.c_str(), strings.window_title,
                            MB_OK | MB_ICONERROR);
            }
        }
    } else if (options.silent) {
        std::wstring error;
        const InstallOutcome outcome =
            run_install(detected, true, true, system_language, error);
        exit_code = (outcome == InstallOutcome::Failed) ? 1 : 0;
    } else {
        WizardState state;
        state.instance = instance;
        state.options = options;
        state.language = system_language;
        state.obs_dir_text = detected;
        const INT_PTR result = DialogBoxParamW(
            instance, MAKEINTRESOURCEW(IDD_WIZARD), nullptr, wizard_proc,
            reinterpret_cast<LPARAM>(&state));
        if (state.worker.joinable()) state.worker.join();
        if (state.title_font) DeleteObject(state.title_font);
        if (state.heading_font) DeleteObject(state.heading_font);
        if (state.icon_big) DestroyIcon(state.icon_big);
        if (state.icon_small) DestroyIcon(state.icon_small);
        if (state.icon_header) DestroyIcon(state.icon_header);
        exit_code = (result == IDOK) ? 0 : 1;
    }

    CoUninitialize();
    return exit_code;
}
