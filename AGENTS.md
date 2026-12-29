PersianLiveCaption — Project Instructions

1. Project Overview

Build a native Windows x64 plugin for OBS Studio that provides real-time Persian speech recognition and live subtitles.

The plugin must:

- Capture audio from a user-selected OBS audio source.
- Convert audio into the format required by the speech recognition engine.
- Perform streaming Persian speech recognition.
- Display live subtitles inside OBS.
- Save recognized speech to a UTF-8 TXT file.
- Support Persian text and right-to-left (RTL) rendering.
- Work offline after all required models and dependencies are installed.

Primary speech engine: TinyASR.

2. Development Environment

Target platform:

- Windows 11 x64

Development tools:

- C++ with the installed MSVC toolchain
- Rust stable with MSVC target
- CMake
- Git
- OBS Studio Plugin API

Language standards:

- C++20
- Rust stable

Use the installed compiler and toolchain. Do not assume a specific MSVC version without checking it.

3. Architecture

Keep the project modular:

- plugin/: OBS plugin integration and lifecycle
- audio/: Audio capture, conversion, buffering and queues
- speech/: Speech engine interface and TinyASR integration
- transcript/: Partial and committed transcript management
- output/: TXT file writer and subtitle output
- ui/: OBS settings and controls
- tests/: Unit and integration tests
- third_party/: External dependencies

Separate the speech engine behind a replaceable interface.

4. Audio Processing

Expected TinyASR input format must be verified from its actual documentation and headers.

Do not assume audio format, sample rate, channel count or API signatures.

The architecture should support:

- Audio resampling when necessary.
- Mono conversion when required.
- Thread-safe audio buffering.
- Dedicated speech processing worker thread.

CRITICAL:

- Never run speech inference inside the OBS audio callback.
- Never perform file I/O or network I/O inside the audio callback.
- Never block the OBS audio callback.
- Handle queue overflow safely.
- Keep audio processing real-time friendly.

5. TinyASR Integration

TinyASR is the primary speech recognition engine.

Before integration:

- Inspect its repository.
- Read its actual C API headers.
- Verify its build system and supported platforms.
- Verify whether static linking with the installed MSVC toolchain is possible.
- Verify ownership and lifetime of returned strings and buffers.

Do not invent functions, structures, parameters or API behavior.

Use a small C-compatible bridge between Rust and C++ if necessary.

Do not begin OBS integration until a standalone C++ test program can load TinyASR and successfully perform Persian speech recognition.

6. Transcript Management

Handle partial and committed recognition results separately.

- Partial results are temporary and can be replaced.
- Committed results are final and must not be duplicated.
- TXT output must contain committed text.
- Avoid repeatedly appending partial results.
- Preserve Persian UTF-8 characters.

7. Performance and Reliability

Initial performance target:

- Aim for low-latency streaming recognition.
- Desired latency is under 500 ms, but treat this as an optimization goal, not a guaranteed requirement.

The application must:

- Avoid blocking OBS.
- Recover safely from recognition errors.
- Handle audio queue overflow.
- Release resources correctly.
- Shut down worker threads safely.

8. Coding Rules

- Inspect existing files before modifying them.
- Prefer small, focused changes.
- Do not rewrite working modules unnecessarily.
- Use clear names and modular code.
- Add comments where they explain non-obvious decisions.
- Build and test after each meaningful milestone.
- Fix compiler warnings and errors instead of hiding them.
- Do not invent undocumented APIs.
- Do not silently ignore errors.
- Explain significant architectural decisions.

9. Dependencies and Security

- Explain new dependencies before adding them.
- Prefer maintained and well-documented dependencies.
- Preserve third-party licenses and notices.
- Never store API keys, passwords or cred entials in source files.
- Do not download or execute unknown files without explaining their purpose.
- Never perform destructive actions without explicit approval.

10. OpenCode Workflow

Work incrementally.

For every milestone:

1. Inspect the current project state.
2. Explain the proposed changes.
3. Implement only the approved scope.
4. Build and test.
5. Report changed files and test results.
6. Identify remaining issues.

Do not attempt to implement the entire project in one step.

Ask for clarification when a requirement is ambiguous.

11. Current Milestone

CURRENT PHASE: Environment verification and TinyASR feasibility assessment.

The immediate goal is to:

1. Inspect the installed development tools.
2. Inspect the TinyASR repository and its C API.
3. Verify Windows x64 and MSVC compatibility.
4. Prepare a minimal standalone C++ test application.

Do not start OBS plugin implementation yet.

Do not create unnecessary source files before the environment and TinyASR API have been inspected.

## 12. Verified Facts and Acceptance Criteria

- Repository: https://github.com/dkaraush/tinyasr (GPL-3.0-or-later,
  including models). This plugin will be GPL-3.0-or-later.
- Persian model: the `en-fa` model in models/.
- Build: cargo build --release --features c-api
  Header: include/tinyasr.h
- No separate Rust bridge: call the C API directly from C++.
  This overrides the bridge guidance above.
- Subtitle output: update an existing OBS text source chosen by
  the user. Test Persian RTL, ZWNJ and mixed Persian/English.

Current milestone is DONE only when a console program:
1. builds with MSVC on Windows x64,
2. transcribes a Persian WAV file and writes UTF-8 text,
3. also works when the audio is fed in small chunks (streaming),
4. reports processing time versus audio length.

Then stop and report. If MSVC linking fails, report the exact
error and propose options. Do not switch engines on your own.
Commit to Git after each working step.

## Repository Setup
- Create a new PRIVATE repository named PersianLiveCaption
  in my GitHub account using the gh CLI (already logged in).
- Add https://github.com/dkaraush/tinyasr as a git submodule
  at third_party/tinyasr. Do not copy its source files into
  our own folders.
- License this project GPL-3.0-or-later and keep TinyASR's
  license and notices.
- Ask me before pushing.