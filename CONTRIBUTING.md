# Contributing to Persian Live Caption

Thanks for considering a contribution. This project is a native Windows x64
OBS Studio plugin (C++20, Rust/TinyASR, CMake) licensed under
GPL-3.0-or-later.

## Before you start

- For bug reports or feature ideas, open an issue using the templates in
  `.github/ISSUE_TEMPLATE/`.
- For security issues, do **not** open a public issue; follow
  [SECURITY.md](SECURITY.md).
- Keep changes focused. Do not rewrite working modules or reformat unrelated
  files unnecessarily.

## Development setup

Follow [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md#build-from-source) for
requirements and OBS SDK setup. In short:

```powershell
git submodule update --init --recursive
cmake --preset windows-x64          # or windows-x64-vs2026
cmake --build --preset windows-x64 --parallel
ctest --preset windows-x64
```

CI uses `windows-x64-ci`, which enables MSVC warnings-as-errors
(`PLC_WARNINGS_AS_ERRORS=ON`). Build and fix warnings rather than suppressing
them.

## Coding guidelines

- **C++20**, MSVC x64, `/W4 /permissive-`; keep code portable within Windows
  x64 and the existing module boundaries.
- **Audio callback safety is critical:** never run inference, file I/O, network
  I/O, blocking waits, or allocations in the OBS audio callback. Use the
  bounded ring buffer and dedicated speech worker thread.
- **Do not invent undocumented OBS or TinyASR APIs.** Verify signatures and
  ownership rules in the headers under `build/obs-studio-src` or
  `third_party/tinyasr/include`.
- Keep the speech engine behind `ISpeechRecognizer` in `speech/`.
- Preserve Persian UTF-8 text and ZWNJ; punctuation must not appear in
  subtitles or TXT output.
- Partial results are temporary; committed results are final and must not be
  duplicated. TXT output contains committed text only.
- Follow `.clang-format` for new C++ code where practical. Avoid mixing
  unrelated formatting changes into functional commits.
- Use clear names and add comments for non-obvious decisions.
- Handle errors explicitly; do not silently ignore failures.
- Never commit API keys, tokens, passwords, private audio, or personal data.

## Tests

Run the core test suite after changes:

```powershell
ctest --preset windows-x64
```

For installer or packaging changes, also run the smoke test (close OBS first;
it uses a temporary directory and cleans up):

```powershell
./tests/installer_smoke.ps1 `
  -SetupPath build_x64/dist/PersianLiveCaption-Setup.exe `
  -DistDir build_x64/dist `
  -ObsDir "$env:TEMP/plc-obs-smoke" `
  -ObsExeSource "C:\Program Files\obs-studio\bin\64bit\obs64.exe"
```

`tinyasr_streaming_test` requires `tests/data/fa_sample.wav`, which is ignored
by Git. If you have a local Persian WAV fixture, CTest runs it automatically.

For packaging changes, also build the portable release archives locally:

```powershell
./scripts/package-release.ps1 -DistDir build_x64/dist -OutputDir build_x64/release-artifacts
```

Never commit signing certificates, PFX files, passwords, or tokens. Only the
tag-driven release workflow passes code-signing credentials from encrypted
repository secrets to the Windows build; continuous integration and pull
requests always build unsigned artifacts.

## Versioning, documentation, and releases

- `buildspec.json` is the single source of truth for version, metadata, and
  supported OBS SDK version. Update it when bumping the project version, and add
  a matching entry to `CHANGELOG.md`.
- Update documentation in `README.md`, `docs/`, or `CHANGELOG.md` when behavior,
  requirements, or UI changes.
- Release tags follow `v<version>` and must match `buildspec.json`. Pushing a
  tag creates a draft GitHub release; review artifacts/checksums before
  publishing.
- The installer and uninstaller are native Win32 EXEs; install-time PowerShell
  is not allowed. The plugin must remain offline at runtime.

## Pull requests

- Branch from `main` with a descriptive name such as `feature/...` or `fix/...`.
- Keep commits small and self-contained with clear messages.
- Describe what changed, why, and how it was tested in the PR template.
- Confirm the build, tests, and relevant installer checks pass.
- By contributing, you agree your contributions are licensed under
  GPL-3.0-or-later.
