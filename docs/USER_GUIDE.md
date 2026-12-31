# Persian Live Caption — User Guide

Persian Live Caption is a native Windows x64 OBS Studio plugin that turns
Persian speech from an OBS audio source into live subtitles and a UTF-8 TXT
transcript, fully offline.

- [Requirements](#requirements)
- [Install and upgrade](#install-and-upgrade)
- [Silent install and deployment](#silent-install-and-deployment)
- [Uninstall](#uninstall)
- [Using Persian Live Caption in OBS](#using-persian-live-caption-in-obs)
- [Properties reference](#properties-reference)
- [Subtitles and TXT behavior](#subtitles-and-txt-behavior)
- [Troubleshooting and FAQ](#troubleshooting-and-faq)
- [Privacy and offline behavior](#privacy-and-offline-behavior)
- [Development install script](#development-install-script)

## Requirements

- Windows 11 x64
- OBS Studio x64 **32.1.2 or newer** (tested with OBS 32.1.2 and 32.2.2)
- No internet connection, account, or API key is needed after installation

Portable OBS Studio folders are supported as long as they contain
`bin\64bit\obs64.exe` with a compatible version resource.

## Install and upgrade

1. Download `PersianLiveCaption-Setup.exe` from the
   [latest release](https://github.com/ARraees/obs-PersianLiveCaption/releases/latest).
   Optionally verify its SHA-256 against `SHA256SUMS.txt` from the same release.
2. Close OBS Studio completely.
3. Run `PersianLiveCaption-Setup.exe`.

![Setup wizard welcome page in English](images/setup-welcome-en.png)

The setup wizard is available in English and Persian. Choose the interface
language on the welcome page (the default follows the Windows display
language). The Persian version is shown below.

![Setup wizard welcome page in Persian](images/setup-welcome-fa.png)

### Wizard pages

1. **Welcome** — choose English or Persian and read what will be installed.
2. **License** — review and accept the GPL-3.0-or-later license and third-party
   notices.
3. **OBS Studio folder** — the installer detects OBS Studio from the Windows
   registry or `Program Files`. Use **Browse...** to select another folder,
   including a portable OBS folder. The page validates that
   `bin\64bit\obs64.exe` exists, that its version is 32.1.2 or newer, and
   reports whether the plugin is not installed, up to date, upgradeable, or
   newer than the installer.
4. **Ready** — review the target folder, detected OBS version, action, and what
   will be installed.
5. **Install** — files are replaced rollback-safely. If OBS Studio is running,
   the wizard asks you to close it and retry. If the OBS folder is protected
   (for example `Program Files`), Windows shows a UAC prompt.
6. **Finish** — optionally launch OBS Studio.

### What gets installed

Under the selected OBS Studio folder:

```text
obs-plugins/64bit/PersianLiveCaption.dll
data/obs-plugins/PersianLiveCaption/LICENSE
data/obs-plugins/PersianLiveCaption/THIRD_PARTY_NOTICES.txt
data/obs-plugins/PersianLiveCaption/manifest.json
data/obs-plugins/PersianLiveCaption/locale/en-US.ini
data/obs-plugins/PersianLiveCaption/locale/fa-IR.ini
data/obs-plugins/PersianLiveCaption/locale/fa.ini
data/obs-plugins/PersianLiveCaption/models/en-fa.tzf
data/obs-plugins/PersianLiveCaption/models/silero_vad.onnx
UNINSTALL_PersianLiveCaption.exe
```

The installer also registers **Persian Live Caption for OBS** in Windows
Settings > Apps (under `HKLM` when elevated, otherwise `HKCU`). Upgrades leave
existing user TXT files untouched.

> **SmartScreen:** release EXEs are Authenticode-signed in CI when the
> repository signing secrets are configured. Older or unsigned builds may still
> trigger a SmartScreen warning; verify the file against `SHA256SUMS.txt`.

### Portable ZIP packages

Two portable ZIPs are published alongside the installer for manual extraction
into the OBS Studio root folder (the folder containing `bin\64bit\obs64.exe`),
with OBS closed:

- `PersianLiveCaption-<version>-windows-x64.zip` — OBS 32 layout:

```text
obs-plugins/64bit/PersianLiveCaption.dll
data/obs-plugins/PersianLiveCaption/...
```

- `PersianLiveCaption-<version>-windows-x64-obs33.zip` — OBS 33+ plugin layout:

```text
plugins/PersianLiveCaption/PersianLiveCaption.dll
plugins/PersianLiveCaption/data/...
```

The portable ZIPs do not create a Windows uninstall entry and do not include
`UNINSTALL_PersianLiveCaption.exe`; to remove a portable installation, delete
the extracted `PersianLiveCaption` files/folders. Use the setup wizard if you
want automatic uninstall support and the OBS 32.x legacy layout.

## Silent install and deployment

For scripts or deployment, run the installer without UI:

```bat
PersianLiveCaption-Setup.exe --silent --install --obs "C:\Program Files\obs-studio"
```

Supported installer switches:

| Switch | Meaning |
| --- | --- |
| `--silent` or `/S` | No UI; exit code `0` on success, `1` on failure |
| `--install` | Install immediately instead of opening the wizard |
| `--obs <folder>` or `--obs=<folder>` | OBS Studio folder to install into |
| `--lang en` or `--lang fa` | Force the interface language |
| `--ready` | Open the wizard at the summary page after UAC elevation (internal) |

Silent mode writes to the current user's registry hive (`HKCU`) when not
elevated, or `HKLM` when elevated. Close OBS Studio before running it; the
installer exits with code `1` if `obs64.exe`/`obs32.exe` is running. If the
target folder is not writable, run the command from an elevated prompt.

## Uninstall

Open Windows Settings > Apps, find **Persian Live Caption for OBS**, and choose
**Uninstall**, or run `UNINSTALL_PersianLiveCaption.exe` from the OBS folder.

![Uninstaller confirmation dialog](images/uninstall-en.png)

The uninstaller:

- uses the same English/Persian interface;
- refuses to run while OBS Studio is open and asks to close it;
- asks for Administrator permission if needed;
- removes the plugin DLL, models, locale files, manifest, license/notices, empty
  plugin folders, the Windows uninstall entry, and then itself;
- preserves your TXT subtitle files and OBS Studio itself.

For a silent uninstall:

```bat
UNINSTALL_PersianLiveCaption.exe --silent --yes
```

Uninstaller switches: `--silent` / `/S`, `--yes` / `/Y` (skip confirmation),
`--no-relaunch` (internal, used after elevation), and `--lang en|fa`.

If you remove files manually instead, delete the `PersianLiveCaption` plugin
and data folders listed under [What gets installed](#what-gets-installed), the
`UNINSTALL_PersianLiveCaption.exe` file, and the
`HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption`
and/or `HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption`
registry keys.

## Using Persian Live Caption in OBS

1. Add an audio source to capture, for example **Audio Output Capture**,
   **Audio Input Capture**, or **Media Source**.
2. Add a **Text (GDI+)** source to the scene. This is the subtitle display;
   position and style it as desired.
3. In the Sources dock, click **+** and add **Persian Live Caption**. This
   source has no video of its own; it only provides controls in Properties.
4. Select **Persian Live Caption** and click **Properties**.
5. In the **Audio** group select the audio source to capture.
6. In the **Subtitles** group select the **Text (GDI+)** source, set **Max words
   in subtitle source** (default `10`, `0` = unlimited), and optionally click
   **Create subtitle source** to add and select a new Text (GDI+) source named
   `Persian Subtitles`.
7. In the **Output** group select the UTF-8 TXT file path. Committed text is
   written there. The file is truncated when a session starts.
8. In the **Controls** group optionally enable **Start recognition when OBS
   loads this source**, then click **Start Recognition**.

The status field shows states such as `Stopped`, `Starting...`,
`Running (Persian)`, or an error. Properties fields are disabled while
recognition is running. Use **Stop Recognition** to stop.

Hotkeys `PersianLiveCaption.Start` and `PersianLiveCaption.Stop` can be bound
in **Settings > Hotkeys**.

On Stop, source destruction, or OBS shutdown, the worker drains captured audio,
finalizes recognition, writes the final committed text, and releases
resources. If the subtitle source is removed during a session, recognition
stops safely with a status error.

## Properties reference

| Group | Setting | Description |
| --- | --- | --- |
| Audio | Audio source to capture | OBS audio source whose audio is transcribed |
| Subtitles | Subtitle Text (GDI+) source | Existing Text (GDI+) source updated with live subtitles |
| Subtitles | Create subtitle source | Creates `Persian Subtitles` in the current scene and selects it |
| Subtitles | Max words in subtitle source | Page limit for the subtitle source; `0` = unlimited |
| Output | Output TXT file (UTF-8, committed text) | TXT file receiving committed UTF-8 text (no BOM) |
| Controls | Start recognition when OBS loads this source | Automatically start the speech worker when the source loads |
| Controls | Status | Current state or error text |
| Controls | Start Recognition / Stop Recognition | Manual start and stop controls |

## Subtitles and TXT behavior

- **Partial vs committed:** partial recognition results are temporary and
  replace the previous partial text. Committed results are final and are never
  duplicated.
- **Subtitle source:** shows committed text followed by the current partial
  text, limited to the configured page size. When a page reaches the max word
  count, the next words clear the source and start a new page.
- **TXT file:** contains only committed text and is not paged. It is truncated
  when a session starts and flushed as text is committed.
- **Punctuation:** ASCII and Persian punctuation (such as `.` `?` `!` `،` `؟`
  `؛`) is removed before text is stored. Punctuation does not appear in
  subtitles or the TXT file and does not count toward the page limit.
- **Encoding:** UTF-8 without BOM; Persian letters, spaces, and ZWNJ are
  preserved.
- **Mixed Persian/English:** token joining handles mixed-script tokens and ZWNJ
  in the transcript layer; paragraph base direction for mixed-script lines is
  left to OBS Text (GDI+) bidi behavior.

## Troubleshooting and FAQ

### The plugin does not appear in the OBS source list

- Confirm you installed the Windows x64 build and OBS Studio is x64 32.1.2 or
  newer. The plugin refuses to install into older OBS folders and OBS will not
  load plugins built for a newer libobs minor version.
- Make sure OBS was fully closed while installing, then restart OBS.
- Check `%APPDATA%\obs-studio\logs` for `PersianLiveCaption` lines. A missing or
  corrupted plugin file or wrong architecture usually appears there.

### "Model file not found" or recognition fails to start

- Reinstall with `PersianLiveCaption-Setup.exe` so both models exist under
  `data\obs-plugins\PersianLiveCaption\models\`.
- Make sure the selected audio source exists and produces audio; the plugin
  cannot capture itself.
- If the source delivers an unsupported channel layout or audio is not
  initialized, the status field shows a specific error. Restart or recreate the
  audio source.

### The subtitle source is not updating

- Confirm the selected subtitle source is an OBS **Text (GDI+)** source, not a
  browser or image source.
- If the subtitle source was deleted during a session, recognition stops safely;
  choose or create another Text (GDI+) source and restart recognition.
- With max words `0`, all text stays in one page; with a small page limit, old
  words are cleared as new pages start.

### The TXT file is empty or only has old text

- The TXT file receives **committed** text, not partial results, and is
  truncated at the start of a new session.
- Check that the TXT path is writable by the OBS process and that recognition
  actually reached `Running (Persian)`.
- To keep a previous transcript, copy the TXT file before starting a new
  session.

### Windows SmartScreen warns about the installer

Release EXEs are Authenticode-signed in CI when the repository signing secrets
are configured; older releases may be unsigned. Compare the downloaded
`PersianLiveCaption-Setup.exe` with `SHA256SUMS.txt` from the release before
running it, and check the file's digital signature, or build from source with
the workflows in [Architecture](ARCHITECTURE.md#build-from-source).

### OBS or the installer says OBS is running

Close all OBS Studio windows (including portable instances) and retry. The
installer and uninstaller refuse to modify files while `obs64.exe` or
`obs32.exe` is running.

### Latency or accuracy is not what I expected

Recognition runs locally on the CPU with TinyASR and Silero VAD. Results depend
on speech clarity, background noise, microphone/audio quality, and CPU speed.
The audio pipeline targets low-latency streaming but does not guarantee a
fixed latency.

## Privacy and offline behavior

See [PRIVACY.md](PRIVACY.md) for the full description. In short:

- No network requests, telemetry, accounts, or API keys are used at runtime.
- Audio is captured only from the OBS source you select and processed locally.
- The plugin updates the Text (GDI+) source and TXT path you configure and
  writes status messages to the OBS log.
- The installer writes bundled files into the selected OBS folder and adds the
  Windows uninstall registry entry.

## Development install script

During development, the staged layout can be copied with PowerShell instead of
the EXE installer (close OBS first):

```powershell
# Run as Administrator if OBS is installed under Program Files
powershell -ExecutionPolicy Bypass -File scripts\install_plugin.ps1

# For a writable/portable OBS folder
powershell -ExecutionPolicy Bypass -File scripts\install_plugin.ps1 -ObsRoot "D:\OBS-Portable"
```

The script reads from `build_x64\dist` by default; pass `-DistDir` for a
different build output folder (for example `build_x64_vs2026\dist`).

To create the portable release ZIPs locally, run:

```powershell
./scripts/package-release.ps1 -DistDir build_x64\dist -OutputDir build_x64\release-artifacts
```
