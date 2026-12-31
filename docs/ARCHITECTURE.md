# Architecture and Development Guide

This document describes the module layout, audio/threading design, recognition
pipeline, build system, tests, and CI/CD for Persian Live Caption.

## Overview

Persian Live Caption is a native Windows x64 OBS Studio plugin written in
C++20. The speech engine is
[TinyASR](https://github.com/dkaraush/tinyasr), integrated through its C API
(`include/tinyasr.h`) and linked as a static Rust library. The plugin has no Qt
dependency: its Properties panel and installer/uninstaller use Win32 APIs
directly.

Runtime flow:

```text
OBS audio source (any sample rate/channels)
        |
        v
OBS audio callback (real-time thread)
  - mono downmix / OBS source format normalization
  - wait-free bounded AudioRingBuffer write
  - never blocks, allocates, does file/network I/O, or runs inference
        |
        v
Speech worker thread (dedicated)
  - drains AudioRingBuffer
  - StreamingResampler -> 16 kHz mono float
  - ISpeechRecognizer / TinyASR with Silero VAD
  - RecognitionUpdate -> Transcript (partial vs committed, punctuation strip)
  - updates OBS Text (GDI+) source (partial/committed, max-words paging)
  - TxtFileWriter writes committed UTF-8 text (no BOM)
        |
        v
OBS Text (GDI+) subtitle source + UTF-8 TXT file
```

## Repository layout

| Path | Purpose |
| --- | --- |
| `plugin/` | OBS module lifecycle (`plugin.cpp`) and source (`plc_source.cpp`, `plc_source.h`): Properties UI, audio callback registration, session/worker lifecycle, hotkeys, auto-start |
| `audio/` | Lock-free bounded ring buffer, streaming linear resampler to 16 kHz, WAV reader for tests |
| `speech/` | Replaceable `ISpeechRecognizer` interface and TinyASR C API adapter/event parser |
| `transcript/` | Partial/committed transcript state, token joining, ZWNJ handling, punctuation stripping, max-words paging |
| `output/` | UTF-8 TXT writer for committed text |
| `installer/` | Native Win32 setup wizard, branded uninstaller, install/registry helpers, bilingual strings, manifests/resources |
| `tests/` | `core_tests`, `tinyasr_streaming_test`, `tinyasr_smoke`, and `installer_smoke.ps1` |
| `scripts/` | Model decompression, OBS import library generation, icon generation, development installer, release packaging (`package-release.ps1`) |
| `data/` | OBS locale files (`en-US.ini`, `fa-IR.ini`), `manifest.json.in` |
| `assets/` | Application icon (`app.ico`) |
| `.github/` | GitHub Actions workflows, shared Windows build action, OBS SDK preparation, and Authenticode signing script |
| `third_party/tinyasr/` | TinyASR git submodule (GPL-3.0-or-later), including `en-fa` model and Silero VAD |
| `buildspec.json` | Single source of truth for version, metadata, minimum OBS version, and OBS SDK dependency/hash |
| `CMakePresets.json` | Visual Studio 2022/2026 configure, build, and test presets |
| `version.h.in` | Template for generated `version.h` |

## Audio and threading rules

- Audio capture happens in the OBS audio callback only. The callback writes
  mono float samples into a bounded wait-free single-producer/single-consumer
  `AudioRingBuffer`. It does not allocate, block, do file I/O, or call speech
  inference.
- If the worker cannot keep up, the ring buffer drops the newest samples and
  tracks the dropped count; the plugin logs a warning in the OBS log instead of
  blocking OBS. The buffer capacity is bounded to roughly 2 seconds of audio.
- The speech worker thread owns the resampler, recognizer, transcript state,
  subtitle updates, and TXT writer. OBS UI/thread interactions are marshalled
  appropriately; stopping joins the worker safely after draining/finalizing.
- When the configured subtitle source is removed during a session, the session
  stops safely and reports a status error.

## Recognition and transcript pipeline

- `speech/speech_recognizer.h` defines `ISpeechRecognizer`, keeping the speech
  engine replaceable. `tinyasr_recognizer.cpp` adapts TinyASR's C API and
  parses streaming events (`partial`, committed words, full replacement).
- `StreamingResampler` converts OBS's global sample rate to 16 kHz mono float
  with state preserved across arbitrary chunk boundaries.
- `Transcript` applies `RecognitionUpdate`:
  - partial text is temporary and replaced on each partial update;
  - committed words are appended/finalized without duplication;
  - a full replacement event (`replace_all`) rewrites committed text;
  - punctuation is stripped before text is shown or written;
  - `displayTextLimited(max_words)` handles subtitle paging while committed
    text remains complete.
- `TxtFileWriter` opens/truncates the TXT file when a session starts and writes
  UTF-8 committed text with flushing. Partial results are never written to TXT.
  A full replacement rewrites the file.
- The subtitle target is restricted to OBS **Text (GDI+)** sources. The plugin
  can create a `Persian Subtitles` source in the current scene on demand.

## Build from source

### Requirements

- Windows 11 x64
- Visual Studio MSVC C++20 toolchain (VS 2022 preset used by CI; VS 2026 preset
  also provided)
- Rust stable with MSVC target and Cargo
- CMake 3.22+
- Git
- PowerShell (build scripts and model decompression)
- OBS Studio 32.1.2 `libobs` headers and a locally installed `obs.dll`

### OBS SDK headers and DLL

The plugin is compiled against the oldest supported libobs headers (32.1.2).
OBS rejects plugins compiled against a newer libobs minor version, so a plugin
built against 32.1.2 remains loadable on newer releases such as 32.2.x.

Initialize the TinyASR submodule:

```powershell
git submodule update --init --recursive
```

Prepare a sparse OBS checkout (the build ignores `build/`):

```powershell
git clone --filter=blob:none --no-checkout https://github.com/obsproject/obs-studio build/obs-studio-src
git -C build/obs-studio-src sparse-checkout init --cone
git -C build/obs-studio-src sparse-checkout set libobs plugins/obs-text
git -C build/obs-studio-src checkout 32.1.2
```

`OBS_DLL` defaults to `C:/Program Files/obs-studio/bin/64bit/obs.dll`; pass
`-DOBS_DLL=...` if OBS is installed elsewhere. The build generates an `obs.lib`
import library from the installed `obs.dll` export table with `dumpbin` and
`lib` because the OBS distribution does not ship an import library.

### Configure, build, and test

```powershell
# Visual Studio 2022 (CI preset enables warnings-as-errors)
cmake --preset windows-x64
cmake --build --preset windows-x64 --parallel
ctest --preset windows-x64

# Visual Studio 2026
cmake --preset windows-x64-vs2026
cmake --build --preset windows-x64-vs2026 --parallel
ctest --preset windows-x64-vs2026
```

`windows-x64-ci` inherits `windows-x64` and sets `PLC_WARNINGS_AS_ERRORS=ON`.
Build directories are `build_x64/` (VS 2022) and `build_x64_vs2026/` (VS 2026).

CMake cache options:

- `OBS_SOURCE_DIR` — path to sparse OBS checkout (default
  `${sourceDir}/build/obs-studio-src`)
- `OBS_DLL` — path to installed `obs.dll`
- `PLC_BUILD_OBS_PLUGIN=OFF` — build only core library and tests
- `PLC_BUILD_INSTALLER=OFF` — skip installer/uninstaller targets
- `PLC_WARNINGS_AS_ERRORS=ON` — treat MSVC warnings as errors

### What the build does

1. Reads version/metadata/OBS API info from `buildspec.json` and generates
   `version.h` plus configured plugin/installer resources and `manifest.json`.
2. Builds TinyASR with `cargo build --release --features c-api`.
3. Generates the `obs.lib` import library from `obs.dll`.
4. Decompresses `third_party/tinyasr/models/en-fa.tzf.gz` and
   `silero_vad.onnx.gz` into the build directory's `models/` folder.
5. Compiles `plc_core`, the OBS plugin module (`PersianLiveCaption.dll`), tests,
   `UNINSTALL_PersianLiveCaption.exe`, and `PersianLiveCaption-Setup.exe`.
6. Stages the drop-in OBS layout and single-file installer under
   `<build-dir>/dist/`:

```text
dist/
  PersianLiveCaption-Setup.exe
  obs-plugins/64bit/PersianLiveCaption.dll
  data/obs-plugins/PersianLiveCaption/...
```

`cmake --install <build-dir> --config Release --prefix <folder>` produces the
same layout (including the setup EXE at the prefix root) using standard CMake
install rules.

### Packaging release artifacts

`scripts/package-release.ps1` reads `buildspec.json`, validates the staged
`dist` tree, and writes the release files to `<build-dir>/release-artifacts/`:

- `PersianLiveCaption-<version>-windows-x64.zip` — OBS 32 portable layout with
  `obs-plugins/64bit/` and `data/obs-plugins/PersianLiveCaption/`;
- `PersianLiveCaption-<version>-windows-x64-obs33.zip` — OBS 33+ portable
  layout with `plugins/PersianLiveCaption/PersianLiveCaption.dll` and
  `plugins/PersianLiveCaption/data/...` (matching OBS 33's plugin loader);
- `PersianLiveCaption-Setup.exe` — copy of the staged installer.

The ZIPs contain no installer EXE, use forward-slash entry names, and are
reproducible for identical inputs (fixed timestamps and sorted entries).

Build metadata:

- Project version and minimum OBS version are read from `buildspec.json`; CMake
  also verifies that `obs.minimumVersion` matches `obs.api` major/minor/patch.
- Plugin, installer, uninstaller versions and `manifest.json` all use the same
  `PROJECT_VERSION`.
- `CMakePresets.json` provides configure, build, and test presets for both
  supported Visual Studio generations.
- `.clang-format` documents the intended C++ formatting rules; it is not
  enforced as a CI gate over the existing code base yet.

## Tests

```powershell
ctest --preset windows-x64
```

- `core_tests` covers token joining (ZWNJ, mixed Persian/English), punctuation
  removal, partial/committed transcript deltas, replacement handling,
  max-words paging, UTF-8 TXT output (including Unicode file paths), ring
  buffer behavior, and the streaming resampler.
- `tinyasr_streaming_test` transcribes `tests/data/fa_sample.wav` in 100 ms
  chunks and reports processing time versus audio length. The WAV fixture under
  `tests/data/` is intentionally ignored by Git; when present at configure time
  the test is registered and models are built before it runs. CI therefore runs
  `core_tests` only unless the fixture is supplied.

Installer smoke test (files, hashes, registry entry in `HKLM` or `HKCU`,
OBS-running protection, invalid folder handling, self-removal, and user TXT
preservation):

```powershell
./tests/installer_smoke.ps1 `
  -SetupPath build_x64/dist/PersianLiveCaption-Setup.exe `
  -DistDir build_x64/dist `
  -ObsDir "$env:TEMP/plc-obs-smoke" `
  -ObsExeSource "C:\Program Files\obs-studio\bin\64bit\obs64.exe"
```

## CI and release automation

- `.github/actions/build-windows/action.yml` is the shared Windows build
  action. On `windows-2022` it reads `buildspec.json`, prepares/caches the
  OBS 32.1.2 headers and release DLL via `.github/scripts/setup-obs-sdk.ps1`
  (SHA-256 verified), caches Cargo and TinyASR build output, configures with
  `windows-x64-ci`, builds, optionally signs binaries, runs CTest, runs the
  installer smoke test, packages the portable ZIPs with
  `scripts/package-release.ps1`, and uploads `build_x64/release-artifacts`.
- `.github/workflows/ci.yml` runs on pushes to `main`, pull requests, and
  manual dispatch. It calls the shared build action without signing
  credentials, so CI and pull request artifacts are unsigned.
- **Authenticode signing:** configure repository secrets
  `WINDOWS_CERTIFICATE_BASE64` (base64-encoded PFX code-signing certificate) and
  `WINDOWS_CERTIFICATE_PASSWORD`. `.github/workflows/release.yml` passes these
  secrets to the shared build action only for tag builds. The action uses
  `.github/scripts/sign-windows.ps1` to import the certificate temporarily,
  sign the plugin DLL and uninstaller before rebuilding the setup EXE so the
  embedded payload is signed, then sign the setup EXE and remove the
  certificate. Without the secrets, tag builds produce unsigned artifacts.
- `.github/workflows/release.yml` runs on tags matching `v*`, verifies the tag
  equals `buildspec.json`'s version, builds/signs/tests/packages on Windows,
  creates `PersianLiveCaption-<version>-source.tar.gz` with the main repository
  and TinyASR submodule sources, generates `SHA256SUMS.txt` for all assets, and
  creates a **draft** GitHub release with:
  `PersianLiveCaption-Setup.exe`, both portable ZIPs, the source archive, and
  `SHA256SUMS.txt`. Publish the draft manually after reviewing assets.
- The OBS 33+ ZIP follows OBS 33's `plugins/<Plugin>/` layout; the plugin binary
  itself is still built against the OBS 32.1.2 API. Test it on OBS 33+
  separately before claiming runtime support.

## Versioning and release checklist

1. Update `version` in `buildspec.json` and add a `CHANGELOG.md` entry.
2. Update documentation if behavior or requirements changed.
3. Build and test with presets (including `PLC_WARNINGS_AS_ERRORS=ON`), run the
   installer smoke test, and run `scripts/package-release.ps1`.
4. Commit, create tag `v<version>`, and push the tag.
5. Review the draft GitHub release, verify signatures and `SHA256SUMS.txt`, then
   publish.

## Licensing

The project is GPL-3.0-or-later. TinyASR and its models are GPL-3.0-or-later;
see `third_party/tinyasr/LICENSE` and `THIRD_PARTY_NOTICES.txt`.
