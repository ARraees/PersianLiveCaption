# Persian Live Caption

[![CI](https://github.com/ARraees/obs-PersianLiveCaption/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/ARraees/obs-PersianLiveCaption/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/ARraees/obs-PersianLiveCaption)](https://github.com/ARraees/obs-PersianLiveCaption/releases/latest)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)
![Platform: Windows x64](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)

Native Windows x64 OBS Studio plugin for real-time **offline Persian speech
recognition** and **live subtitles**, powered by
[TinyASR](https://github.com/dkaraush/tinyasr). It captures a selected OBS audio
source, transcribes Persian speech locally, updates an OBS **Text (GDI+)** source
with live subtitles, and writes committed UTF-8 text to a TXT file.

![Persian Live Caption running in OBS Studio with live Persian subtitles](docs/images/obs-live-subtitles.png)

## Download and install

1. Download
   [`PersianLiveCaption-Setup.exe`](https://github.com/ARraees/obs-PersianLiveCaption/releases/latest/download/PersianLiveCaption-Setup.exe)
   from the [latest release](https://github.com/ARraees/obs-PersianLiveCaption/releases/latest).
2. Close OBS Studio completely.
3. Run the setup wizard. It is available in English and Persian, detects OBS
   Studio automatically, validates that OBS is **32.1.2 or newer**, and can
   upgrade an existing installation safely.
4. Start OBS Studio and follow the [quick start](#quick-start-in-obs).

**Runtime requirements:** Windows 11 x64 and OBS Studio x64 32.1.2 or newer
(tested with OBS 32.1.2 and 32.2.2). After installation no internet
connection, account, or API key is needed.

The installer bundles the plugin, the offline speech and VAD models, English
and Persian interface files, manifest, license/notices, and
`UNINSTALL_PersianLiveCaption.exe`. Silent install/uninstall, portable OBS
folders, upgrade behavior, and manual removal are described in the
[User Guide](docs/USER_GUIDE.md#install-and-upgrade).

### Release assets

| Asset | Purpose |
| --- | --- |
| `PersianLiveCaption-Setup.exe` | Interactive or silent installer with uninstaller (recommended) |
| `PersianLiveCaption-<version>-windows-x64.zip` | Portable OBS 32 layout: `obs-plugins/64bit/` and `data/obs-plugins/` |
| `PersianLiveCaption-<version>-windows-x64-obs33.zip` | Portable OBS 33+ layout: `plugins/PersianLiveCaption/` with `data/` |
| `PersianLiveCaption-<version>-source.tar.gz` | Source tree including the TinyASR submodule |
| `SHA256SUMS.txt` | SHA-256 checksums for every asset in the release |

The portable ZIPs are extracted into the OBS Studio root folder (the folder
containing `bin\64bit\obs64.exe`) while OBS is closed. Use the OBS 32 ZIP with
OBS 32.x; the OBS 33 ZIP follows the newer `plugins/<Plugin>/` layout for
future OBS releases. Release executables are Authenticode-signed in CI when the
repository signing secrets are configured; otherwise verify downloads against
`SHA256SUMS.txt`.

## Features

- **Fully offline recognition** with TinyASR's `en-fa` model and Silero VAD;
  models load from the plugin's local data directory.
- **Real-time subtitles** in a selected OBS **Text (GDI+)** source, with
  partial/committed result handling and configurable max-words paging.
- **UTF-8 TXT output** of committed text only (no BOM, Persian text and ZWNJ
  preserved). Partial results are shown in the subtitle source but are not
  written to the TXT file.
- **Punctuation filtering** for ASCII and Persian punctuation; punctuation does
  not appear in subtitles or TXT output and does not count toward page limits.
- **Non-blocking audio pipeline**: the OBS audio callback only writes to a
  bounded lock-free ring buffer; inference, resampling, and file I/O run on a
  dedicated speech worker thread.
- **Localized OBS interface** (English and Persian), grouped Properties, live
  status, start/stop hotkeys, optional auto-start when OBS loads the source, and
  automatic subtitle-source creation.
- **Native Win32 setup and uninstaller** (no PowerShell needed to install),
  bilingual wizard, branded uninstaller, rollback-safe file replacement, and
  Windows Settings > Apps registration.
- **Reproducible build and release pipeline**: single version source
  (`buildspec.json`), CMake presets, GitHub Actions CI, installer smoke test,
  portable ZIPs for OBS 32 and OBS 33+ layouts, optional Authenticode signing,
  a source archive with the TinyASR submodule, and tag-driven draft GitHub
  releases with `SHA256SUMS.txt`.

## Quick start in OBS

1. Add an audio source to capture (for example **Audio Output Capture**,
   **Audio Input Capture**, or **Media Source**).
2. Add a **Text (GDI+)** source to the scene and position it as your subtitle
   display.
3. Add **Persian Live Caption** from the Sources dock. It has no video output of
   its own; it provides controls in **Properties**.
4. Open **Properties** for **Persian Live Caption** and select the audio source,
   the subtitle **Text (GDI+)** source, the max words per page (default `10`,
   `0` = unlimited), and the output TXT path. Optionally enable **Start
   recognition when OBS loads this source**. **Create subtitle source** adds a
   Text (GDI+) source named `Persian Subtitles` and selects it for you.
5. Click **Start Recognition** (or use the `PersianLiveCaption.Start` /
   `PersianLiveCaption.Stop` hotkeys).

The status shows `Running (Persian)` once models are loaded. When the subtitle
page reaches the configured word limit, the next words clear and refill the
subtitle source. The TXT file is truncated when a session starts and contains
the full committed text, not the paged subtitle view.

See the [User Guide](docs/USER_GUIDE.md) for the complete walkthrough,
[Persian User Guide](docs/USER_GUIDE.fa.md) for راهنمای فارسی, and
[Architecture](docs/ARCHITECTURE.md) for implementation details.

## Offline and privacy

The plugin performs recognition locally and does **not** send audio, text,
telemetry, or identifiers over the network. It reads only the selected OBS
audio source, updates the selected subtitle source and configured TXT file, and
writes status messages to the OBS log. The installer copies bundled files into
the chosen OBS folder and registers an entry in Windows Settings > Apps
(`HKLM` when elevated, otherwise `HKCU`). See [Privacy](docs/PRIVACY.md) for
details, including which local files are touched.

## Troubleshooting and FAQ

- **The plugin is not listed in OBS.** Confirm OBS Studio x64 is 32.1.2 or newer
  and fully closed before installing. Check the OBS log under
  `%APPDATA%\obs-studio\logs` for `PersianLiveCaption` messages.
- **"Model file not found".** Reinstall with `PersianLiveCaption-Setup.exe`;
  the setup bundles both models under
  `data/obs-plugins/PersianLiveCaption/models`.
- **The subtitle source was removed while running.** Recognition stops safely;
  choose or create another **Text (GDI+)** source and start again.
- **Windows SmartScreen warns about the installer.** Release EXEs are
  Authenticode-signed when the repository signing secrets are configured, but
  older releases may be unsigned. Verify the signature and compare the download
  with `SHA256SUMS.txt` from the release.
- **Mixed Persian/English text direction.** Text (GDI+) handles Persian RTL
  rendering; changing the paragraph base direction for mixed-script lines is a
  known limitation.

More answers and log guidance are in the
[User Guide troubleshooting section](docs/USER_GUIDE.md#troubleshooting-and-faq).

## Build from source

**Build requirements:** Windows 11 x64, Visual Studio MSVC C++20 toolchain,
Rust stable with the MSVC target, CMake 3.22+, Git, PowerShell, and the OBS
Studio 32.1.2 `libobs` headers plus an installed `obs.dll`.

```powershell
git submodule update --init --recursive
cmake --preset windows-x64          # or windows-x64-vs2026
cmake --build --preset windows-x64 --parallel
ctest --preset windows-x64
```

The staged layout and installer are written to `build_x64/dist/` (Visual
Studio 2022) or `build_x64_vs2026/dist/` (Visual Studio 2026). Create the
portable release archives locally with:

```powershell
./scripts/package-release.ps1 -DistDir build_x64/dist
```

The archives and installer copy are written to `build_x64/release-artifacts/`.
Full setup instructions, OBS SDK checkout steps, CMake options, test details,
CI/release workflow, signing secrets, and `cmake --install` usage are in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Project documentation

| Document | Contents |
| --- | --- |
| [User Guide](docs/USER_GUIDE.md) | Install, upgrade, uninstall, OBS usage, settings, troubleshooting, FAQ |
| [راهنمای فارسی](docs/USER_GUIDE.fa.md) | راهنمای نصب، استفاده، عیب‌یابی و پرسش‌های رایج |
| [Architecture](docs/ARCHITECTURE.md) | Modules, audio/threading design, recognition pipeline, build, tests, CI/CD |
| [Privacy](docs/PRIVACY.md) | Offline behavior, local data access, installer registry entries |
| [Contributing](CONTRIBUTING.md) | Development workflow, code style, tests, pull requests |
| [Support](SUPPORT.md) | Where to ask questions and what to include in reports |
| [Security](SECURITY.md) | Reporting security issues privately |
| [Changelog](CHANGELOG.md) | Release history |

## Limitations

- Subtitle output is currently limited to OBS **Text (GDI+)** sources.
- Mixed Persian/English paragraph base direction is left to Text (GDI+) bidi
  behavior; token joining and ZWNJ handling are covered by unit tests.
- Audio queue overflow is bounded (about 2 seconds) and drops newest samples
  with an OBS log warning instead of blocking the audio callback.
- Recognition accuracy and latency depend on the TinyASR model, audio quality,
  and CPU; no hard latency guarantee is made.

## License

PersianLiveCaption is licensed under **GPL-3.0-or-later**. TinyASR and its
models are distributed under GPL-3.0-or-later; see `third_party/tinyasr/LICENSE`
and [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) for third-party notices.
