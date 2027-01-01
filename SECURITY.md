# Security Policy

## Supported versions

Security fixes are provided for the latest released version of Persian Live
Caption. Please make sure you are testing the latest
[release](https://github.com/ARraees/obs-PersianLiveCaption/releases/latest) before
reporting.

## Reporting a vulnerability

Please **do not open a public issue** for security vulnerabilities.

Report security issues privately using GitHub's private vulnerability reporting:

<https://github.com/ARraees/obs-PersianLiveCaption/security/advisories/new>

Include:

- affected version(s) and OBS Studio/Windows version;
- a description of the issue and its potential impact;
- steps to reproduce or a proof of concept, if available;
- any suggested mitigation.

You should receive a response as soon as reasonably possible. Please allow
time for a fix and coordinated disclosure before publishing details.

## Scope

In scope:

- The OBS plugin DLL and its audio/transcript/output pipeline
- The native Win32 installer and uninstaller (including elevation, file
  replacement, rollback, registry handling, and self-removal)
- Build/release workflows and scripts that produce distributed artifacts

Third-party components bundled with the project (TinyASR, Silero VAD, models,
OBS Studio) should also be reported to their respective upstream projects when
the issue is in their code. See [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).

## Notes

- The plugin is designed to run fully offline; no telemetry, accounts, or API
  keys are used at runtime.
- Release executables are Authenticode-signed in CI when the repository signing
  secrets are configured; older releases may be unsigned. Always verify the
  digital signature (when present) and compare downloaded files against the
  `SHA256SUMS.txt` attached to the GitHub release. Signing credentials are only
  stored as encrypted GitHub Actions secrets (`WINDOWS_CERTIFICATE_BASE64`,
  `WINDOWS_CERTIFICATE_PASSWORD`) and passed only to tag-driven release builds,
  never stored in the repository or exposed to pull request builds.
