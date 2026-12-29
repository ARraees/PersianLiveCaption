# Persian Live Caption

Native Windows x64 OBS Studio plugin for real-time offline Persian speech
recognition and live subtitles, powered by
[TinyASR](https://github.com/dkaraush/tinyasr).

## Features

- Source plugin **Persian Live Caption** with a Properties panel (no Qt SDK
  dependency).
- Captures audio from a selected OBS audio source on a dedicated worker thread;
  no inference or file I/O runs in the OBS audio callback.
- Lock-free bounded audio queue with overflow accounting, mono downmix, and
  streaming resampling to 16 kHz.
- Streaming Persian recognition (`fa`) with TinyASR's `en-fa` model and Silero
  VAD.
- Updates an existing OBS **Text (GDI+)** source with live partial/committed
  subtitles, with a configurable max-words page limit that clears and refills
  the subtitle source.
- Filters out punctuation (such as `.` `?` `!` `،` `؟` `؛`) so it never appears
  in subtitles or the TXT output.
- Writes committed UTF-8 text (no BOM, Persian text and ZWNJ preserved) to a
  TXT file.
- Fully offline at runtime: the decompressed models are loaded from the plugin
  data directory.
- Native Windows EXE installer (`PersianLiveCaption-Setup.exe`) with the plugin
  and models bundled; no PowerShell is required to install. It also places
  `UNINSTALL_PersianLiveCaption.exe` in the OBS folder and registers an entry in
  Windows Settings > Apps.

## Requirements

- Windows 11 x64
- OBS Studio x64 (minimum 32.1.2; tested with OBS 32.1.2 and 32.2.2)
- Visual Studio MSVC C++20 toolchain
- Rust stable (MSVC target) and Cargo
- CMake 3.20+
- Git
- PowerShell (used by build scripts)

## Repository layout

- `plugin/` — OBS module lifecycle and source (Properties panel, capture callback,
  session/worker management)
- `audio/` — ring buffer, streaming resampler, WAV reader
- `speech/` — speech engine interface and TinyASR C API adapter/event parser
- `transcript/` — partial/committed transcript state and token joining
- `output/` — UTF-8 TXT file writer
- `tests/` — unit and TinyASR streaming tests
- `installer/` — native Win32 installer and uninstaller for the EXE setup
- `scripts/` — model decompression, OBS import library, PowerShell installer
- `third_party/tinyasr/` — TinyASR git submodule (GPL-3.0-or-later)

## Build

Initialize the TinyASR submodule if it is not present:

```powershell
git submodule update --init --recursive
```

The OBS plugin build needs the `libobs` headers and the installed `obs.dll`.
This repository keeps a sparse OBS checkout under the ignored `build/` folder:

```powershell
git clone --filter=blob:none --no-checkout https://github.com/obsproject/obs-studio build/obs-studio-src
git -C build/obs-studio-src sparse-checkout init --cone
git -C build/obs-studio-src sparse-checkout set libobs plugins/obs-text
git -C build/obs-studio-src checkout 32.1.2
```

Build against the oldest supported libobs headers (32.1.2). OBS rejects only
plugins compiled against a newer libobs minor version, so a plugin built with
32.1.2 headers still loads on newer OBS releases such as 32.2.x.

Configure and build:

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```

CMake cache options:

- `OBS_SOURCE_DIR` — path to the sparse OBS checkout (default
  `build/obs-studio-src`)
- `OBS_DLL` — path to installed `obs.dll` (default
  `C:/Program Files/obs-studio/bin/64bit/obs.dll`)
- `PLC_BUILD_OBS_PLUGIN=OFF` — build only the core library and tests
- `PLC_BUILD_INSTALLER=OFF` — skip the EXE installer/uninstaller targets

The build:

1. compiles TinyASR with `cargo build --release --features c-api`;
2. generates an `obs.lib` import library from the installed `obs.dll` exports
   (the OBS installation ships no import library);
3. decompresses `third_party/tinyasr/models/en-fa.tzf.gz` and
   `silero_vad.onnx.gz` into `build/models` and stages the plugin layout under
   `build/dist/`:

```text
build/dist/
  PersianLiveCaption-Setup.exe
  obs-plugins/64bit/PersianLiveCaption.dll
  data/obs-plugins/PersianLiveCaption/models/en-fa.tzf
  data/obs-plugins/PersianLiveCaption/models/silero_vad.onnx
```

`PersianLiveCaption-Setup.exe` is a single-file native installer that embeds
the plugin DLL, both models, and the uninstaller executable.

## Tests

```powershell
ctest --test-dir build -C Release --output-on-failure
```

- `core_tests` covers token joining (ZWNJ, mixed Persian/English), punctuation
  removal, partial/committed transcript deltas, replacement handling, max-words
  paging, UTF-8 TXT output (including Unicode file paths), the audio ring
  buffer, and the streaming resampler.
- `tinyasr_streaming_test` runs TinyASR on `tests/data/fa_sample.wav` in 100 ms
  chunks and reports processing time versus audio length (the fixture under
  `tests/data/` is intentionally ignored by Git).

## Install into OBS

Close OBS Studio completely, then double-click
`build\dist\PersianLiveCaption-Setup.exe`. No PowerShell is needed.

- The installer detects OBS Studio automatically (from the Windows registry or
  `Program Files`); use **Browse...** to choose another folder (for example a
  portable OBS folder that contains `bin\64bit\obs64.exe`).
- If OBS is installed under a protected folder such as `Program Files`, Windows
  asks for Administrator permission via UAC.
- The installer copies `PersianLiveCaption.dll`, `en-fa.tzf`, and
  `silero_vad.onnx`, places `UNINSTALL_PersianLiveCaption.exe` in the OBS
  folder, and registers **Persian Live Caption for OBS** in Windows Settings >
  Apps (Apps & Features).
- The installer refuses to run while OBS is open.

Silent install from a command prompt (for scripts or deployment):

```bat
PersianLiveCaption-Setup.exe --silent --install --obs "C:\Program Files\obs-studio"
```

### Uninstall

Run `UNINSTALL_PersianLiveCaption.exe` from the OBS folder, or choose
**Uninstall** for **Persian Live Caption for OBS** in Windows Settings > Apps.
It removes the plugin DLL, both models, empty plugin folders, the Windows
uninstall entry, and itself. It refuses to run while OBS is open and asks for
Administrator permission if needed. For a silent uninstall:

```bat
UNINSTALL_PersianLiveCaption.exe --silent
```

### PowerShell installer (development)

The staged plugin can still be copied with the development script (close OBS
first):

```powershell
# Run as Administrator if OBS is installed under Program Files
powershell -ExecutionPolicy Bypass -File scripts\install_plugin.ps1
```

For a writable/portable OBS folder:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\install_plugin.ps1 -ObsRoot "D:\OBS-Portable"
```

Restart OBS after installing. The installer and uninstaller EXEs are currently
not code-signed, so Windows SmartScreen may show a warning the first time they
are run.

## Usage in OBS

1. Add an audio source to capture (for example **Audio Output Capture**,
   **Audio Input Capture**, or **Media Source**).
2. Add a **Text (GDI+)** source in the scene; this is the subtitle display.
   Size and position it as desired.
3. Add **Persian Live Caption** in the Sources dock. The source has no video of
   its own; it only shows controls in Properties.
4. Select **Persian Live Caption** and open **Properties**.
5. Choose the audio source, the subtitle **Text (GDI+)** source, the max words
   shown in the subtitle source (default `10`, `0` = unlimited), and the output
   TXT path (UTF-8, committed text only).
6. Click **Start Recognition**. The status changes to `Running (Persian)` once
   the models are loaded. Reopen Properties at any time to see the status and
   stop the session with **Stop Recognition**.
7. On Stop (or source destruction/OBS shutdown), the worker drains captured
   audio, finalizes recognition, writes the final committed text, and releases
   resources.

When the subtitle source reaches the configured number of words, the next
words clear the source and start a new page. Punctuation from the recognizer is
removed before text is stored and does not count toward the page limit. The TXT
file is not paged: it is truncated when a session starts and contains the full
committed text only. Partial recognition updates are shown in the subtitle
source but are not appended to the TXT file.

## Notes and limitations

- The subtitle target is currently restricted to OBS **Text (GDI+)** sources.
- Persian text with ZWNJ renders right-to-left in Text (GDI+). Changing the
  paragraph base direction for mixed Persian/English display is not implemented
  yet (left to OBS Text GDI+ bidi behavior); mixed-script token joining is
  covered by the transcript unit tests.
- If an OBS source delivers audio at a different sample rate than OBS's global
  audio rate, OBS resamples it before the capture callback; the plugin resamples
  the global OBS rate to 16 kHz.
- Audio queue overflow is bounded (about 2 seconds) and drops newest samples
  with a warning in the OBS log rather than blocking the audio callback.

## License

GPL-3.0-or-later. TinyASR and its models are distributed under
GPL-3.0-or-later; see `third_party/tinyasr/LICENSE` and the submodule notices.
