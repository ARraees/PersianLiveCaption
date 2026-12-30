#include "common.h"
#include "resource_ids.h"
#include "version.h"

namespace {

using namespace plc_install;

constexpr const wchar_t* kWindowTitle = L"Uninstall Persian Live Caption";

struct Options {
    bool silent = false;
    bool skip_confirm = false;
    bool no_relaunch = false;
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
        }
    }
    LocalFree(argv);
    return options;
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
    command += L"\"\"";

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

UninstallOutcome run_uninstall(const Options& options, std::wstring& error) {
    const std::wstring self = get_module_path(nullptr);
    if (self.empty()) {
        error = L"Cannot determine the uninstaller location.";
        return UninstallOutcome::Failed;
    }
    const std::filesystem::path self_path(self);
    const std::wstring obs_dir = normalize_directory(self_path.parent_path().wstring());
    if (!has_obs_layout(obs_dir)) {
        error = L"UNINSTALL_PersianLiveCaption.exe must be located in the OBS Studio "
                L"folder (the folder that contains bin\\64bit\\obs64.exe).";
        return UninstallOutcome::Failed;
    }
    if (is_obs_running()) {
        error = L"OBS Studio is running. Close OBS Studio completely, then run the "
                L"uninstaller again.";
        return UninstallOutcome::Failed;
    }

    if (!is_elevated()) {
        const DWORD probe = probe_directory_writable(obs_dir);
        const bool need_elevation =
            probe == ERROR_ACCESS_DENIED || hklm_uninstall_entry_exists();
        if (need_elevation) {
            if (options.no_relaunch) {
                error = L"Administrator permissions are required to uninstall from:\n" +
                        obs_dir;
                return UninstallOutcome::Failed;
            }
            std::wstring args = L"--yes --no-relaunch";
            if (options.silent) args += L" --silent";
            if (!shell_execute_runas(self, args)) {
                error = L"Administrator permission is required to uninstall from:\n" +
                        obs_dir;
                return UninstallOutcome::Failed;
            }
            return UninstallOutcome::Relaunched;
        }
    }

    const std::filesystem::path root(obs_dir);
    for (const auto& file : installed_files(root)) {
        DWORD error_code = 0;
        if (!delete_file_checked(file.wstring(), error_code)) {
            error = L"Cannot delete \"" + file.wstring() + L"\": " +
                    format_win32_error(error_code) +
                    L"\nClose OBS Studio and any program using the file, then try again.";
            return UninstallOutcome::Failed;
        }
    }

    remove_empty_plugin_directories(root);
    delete_uninstall_registry_keys();
    if (!schedule_self_delete(self_path)) {
        error = L"The plugin was removed, but the uninstaller could not schedule its "
                L"own removal. Delete UNINSTALL_PersianLiveCaption.exe manually.";
        return UninstallOutcome::Failed;
    }
    return UninstallOutcome::Success;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const Options options = parse_options();

    if (!options.silent && !options.skip_confirm) {
        const int answer = MessageBoxW(
            nullptr,
            L"Remove Persian Live Caption and its offline speech models from OBS Studio?",
            kWindowTitle, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
        if (answer != IDYES) return 0;
    }

    std::wstring error;
    const UninstallOutcome outcome = run_uninstall(options, error);
    if (outcome == UninstallOutcome::Success) {
        if (!options.silent) {
            MessageBoxW(nullptr,
                        L"Persian Live Caption was uninstalled successfully.\n\n"
                        L"Restart OBS Studio if it is open.",
                        kWindowTitle, MB_OK | MB_ICONINFORMATION);
        }
        return 0;
    }
    if (outcome == UninstallOutcome::Relaunched) return 0;

    if (!options.silent) {
        MessageBoxW(nullptr, error.c_str(), kWindowTitle, MB_OK | MB_ICONERROR);
    }
    return 1;
}
