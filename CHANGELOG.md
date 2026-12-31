# Changelog

All notable changes to PersianLiveCaption are documented in this file.

## [Unreleased]

### Added

- Portable release archives: `PersianLiveCaption-<version>-windows-x64.zip`
  for the OBS 32 layout and
  `PersianLiveCaption-<version>-windows-x64-obs33.zip` for the OBS 33+
  `plugins/` layout.
- Release source archive (`PersianLiveCaption-<version>-source.tar.gz`) that
  includes the TinyASR submodule sources.
- Optional Authenticode code signing for the plugin DLL, uninstaller, and
  setup EXE in CI using repository signing secrets.
- Expanded English and Persian user guides, architecture/development guide,
  privacy document, contribution guide, support and security policies, issue
  templates, pull request template, and README screenshots/badges.
- GitHub Actions CI, installer smoke test, and tag-driven draft release
  workflow with checksum generation.
- Single-source `buildspec.json`, CMake presets, standard `cmake --install`
  rules, and warnings-as-errors build option.

## [0.2.0] - 2026-12-30

### Added

- Native Win32 setup wizard with English and Persian interface, branding icon,
  license and third-party notices page, OBS Studio folder detection, live path
  validation (OBS 32.1.2 or newer), existing-installation upgrade detection,
  installation summary, progress page, OBS-running retry prompt, optional
  **Launch OBS Studio** finish action, rollback-safe file replacement, and
  elevation relaunch that preserves the selected language.
- Extended Windows Apps & Features registration with `DisplayVersion`,
  `InstallLocation`, `DisplayIcon`, `QuietUninstallString`, `InstallDate`,
  `URLInfoAbout`, `URLUpdateInfo`, `HelpLink`, `Comments`, and `EstimatedSize`.
- Branded bilingual uninstaller dialog with retry when OBS is running and
  preservation of user TXT files.
- Installer payload now includes localization files (`en-US.ini`, `fa-IR.ini`,
  `fa.ini`), `manifest.json`, `LICENSE`, and `THIRD_PARTY_NOTICES.txt`;
  third-party notices cover TinyASR, Silero VAD, YODAS v3, and OBS.
- Localized OBS plugin interface (English and Persian) with plugin metadata and
  icon.
- Grouped OBS Properties panel with disabled fields while recognition is
  active, live status text, hotkeys (`PersianLiveCaption.Start` /
  `PersianLiveCaption.Stop`), optional auto-start, automatic creation of a
  subtitle **Text (GDI+)** source, and safe handling when the subtitle source
  is removed during a session.

### Changed

- Improved installer and uninstaller resources: version information, application
  icon, and Common Controls v6 with per-monitor DPI awareness.
- Silent and non-silent CLI installation remain supported; all elevated
  relaunches now pass the selected interface language explicitly.

## [0.1.2] - 2026-12-29

### Fixed

- Build the plugin against the OBS Studio 32.1.2 libobs API instead of 32.2.2.
  OBS 32.1.x rejects plugins compiled with a newer libobs minor version, so the
  v0.1.1 plugin failed to load there. The plugin now loads on OBS 32.1.2 and
  32.2.x.

## [0.1.1] - 2026-12-29

### Added

- Native Windows EXE installer (`PersianLiveCaption-Setup.exe`) with the plugin
  and offline models embedded. It needs no PowerShell, detects OBS Studio (or
  accepts `--obs <folder>`), requests elevation only when needed, installs
  `UNINSTALL_PersianLiveCaption.exe` into the OBS folder, and registers an entry
  in Windows Settings > Apps. The uninstaller removes the plugin files, models,
  empty plugin directories, registry entry, and itself.

### Fixed

- Subtitle max-words paging now advances as soon as the next word arrives during
  continuous speech, instead of staying on the first page while a long partial
  result grows and then jumping to the last page and skipping words in between.

## [0.1.0] - 2026-12-29

Initial release.

### Added

- Native Windows x64 OBS Studio source plugin (`Persian Live Caption`) with a
  Properties panel for selecting the audio source, subtitle **Text (GDI+)**
  source, output TXT path, and max-words subtitle page limit.
- Offline streaming Persian speech recognition using TinyASR (`fa` / `en-fa`
  model) with Silero VAD.
- Dedicated speech worker thread with a lock-free bounded audio queue, mono
  downmix, and streaming resampling to 16 kHz. No inference or file I/O runs in
  the OBS audio callback.
- Live subtitle updates to an existing OBS **Text (GDI+)** source using
  partial and committed results, with proper Persian RTL/ZWNJ rendering.
- Configurable max-words paging for the subtitle source: reaching the limit
  clears the source and starts a new page on the next word. The TXT file is not
  paged and keeps the full committed text.
- Punctuation filtering so marks such as `.` `?` `!` `،` `؟` `؛` never appear in
  subtitles or the TXT output, while Persian/English letters, digits, and ZWNJ
  are preserved.
- UTF-8 (no BOM) TXT output containing committed text only, using Unicode-safe
  Windows file paths.
- CMake build and packaging scripts, model decompression, installer script, and
  offline runtime loading of models from the plugin data directory.
- Unit tests for transcript management, punctuation removal, max-words paging,
  TXT output, audio ring buffer, streaming resampler, and a TinyASR streaming
  smoke test.

### Fixed

- Prevented an OBS crash when clicking **Stop Recognition**: properties are no
  longer reloaded synchronously while the button's Qt slot is still executing.
- Added audio-source capability validation and restricted subtitle targets to
  **Text (GDI+)** sources.

### Notes

- The subtitle target is restricted to OBS **Text (GDI+)** sources.
- Mixed Persian/English paragraph base direction is still left to OBS Text
  (GDI+) bidi behavior.
- Licensed under GPL-3.0-or-later, including the TinyASR submodule and models.
