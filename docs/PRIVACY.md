# Privacy and Offline Behavior

Persian Live Caption is designed to work entirely on the local machine.

## Runtime behavior

- **No network access at runtime.** The plugin contains no HTTP/socket client
  code, telemetry, analytics, account system, or API key handling. Speech
  recognition runs locally with TinyASR and Silero VAD models loaded from the
  plugin data directory.
- **Audio input:** the plugin receives audio only from the OBS audio source you
  select in Properties. It does not record other sources, the desktop, the
  microphone, or system audio unless they are part of the selected OBS source.
- **Local outputs:** the plugin updates the selected OBS **Text (GDI+)**
  source's text and writes committed transcript text to the UTF-8 TXT path you
  configure. The TXT file is truncated when a new recognition session starts.
- **OBS log:** the plugin writes status/error messages (for example worker
  start/stop, queue overflow warnings, model errors) to the OBS Studio log
  under `%APPDATA%\obs-studio\logs`. Do not include private paths or sensitive
  content when sharing logs publicly.
- **Settings:** your audio source, subtitle source, max-words limit, TXT path,
  auto-start option, and hotkey bindings are stored by OBS in the scene
  collection/hotkey configuration, as with any other OBS source.

## Installer and uninstaller

- Setup runs locally and requires no internet connection.
- Setup bundles the plugin DLL, models, locale files, manifest, license,
  notices, and uninstaller inside `PersianLiveCaption-Setup.exe`.
- Setup copies those files into the OBS Studio folder you choose and adds an
  uninstall entry under `HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption`
  when running elevated, or `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption`
  otherwise.
- The uninstaller removes only the plugin's files and its uninstall registry
  entries. It does not remove your TXT files or OBS Studio itself.
- Release EXEs are Authenticode-signed in CI when repository signing secrets
  are configured; older releases may be unsigned and Windows may show a
  SmartScreen warning.

## Build and release infrastructure

Network access is used only for development and distribution:

- `git clone`/`git submodule` fetches the repository and TinyASR submodule.
- Cargo downloads Rust dependencies when building TinyASR.
- CI downloads the official OBS Studio 32.1.2 source headers and release archive
  (verified by SHA-256) and uses GitHub Actions.
- Downloading release assets happens through GitHub; the runtime plugin does not
  contact GitHub or any other server.

## Third-party components

TinyASR, its `en-fa` model, Silero VAD, and other bundled components are listed
in [THIRD_PARTY_NOTICES.txt](../THIRD_PARTY_NOTICES.txt). Their own licenses and
privacy properties apply; TinyASR runs locally as described above.

---

## خلاصه فارسی

Persian Live Caption کاملاً محلی و آفلاین کار می‌کند:

- افزونه در زمان اجرا **هیچ درخواست شبکه‌ای، telemetry، حساب کاربری یا API key
  ندارد** و مدل‌ها را از پوشه داده‌های خود افزونه بارگذاری می‌کند.
- فقط صدای منبع OBS انتخاب‌شده پردازش می‌شود و خروجی‌ها همان منبع
  **Text (GDI+)** و فایل TXT انتخاب‌شده هستند. فایل TXT در شروع هر نشست جدید
  truncate می‌شود.
- پیام‌های وضعیت در لاگ OBS ذخیره می‌شوند؛ هنگام اشتراک عمومی لاگ، مسیرها یا
  اطلاعات حساس را حذف کنید.
- نصب‌کننده آفلاین است، فایل‌های همراه را در پوشه OBS کپی می‌کند و فقط رکورد
  Uninstall ویندوز را زیر `HKLM` (در حالت Administrator) یا `HKCU` اضافه می‌کند.
  حذف‌کننده فقط فایل‌های افزونه و رکورد Uninstall را پاک می‌کند و فایل‌های TXT
  شما و OBS Studio را حذف نمی‌کند.
- دسترسی شبکه فقط در توسعه و توزیع (Git، Cargo، CI و دانلود Release از GitHub)
  استفاده می‌شود، نه در افزونه.
