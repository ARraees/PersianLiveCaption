# راهنمای کاربر Persian Live Caption

Persian Live Caption یک افزونه native برای OBS Studio روی ویندوز x64 است که
گفتار فارسی را از یک منبع صوتی OBS به‌صورت زنده به زیرنویس و یک فایل متنی
UTF-8 تبدیل می‌کند و کاملاً آفلاین کار می‌کند.

- [پیش‌نیازها](#پیش‌نیازها)
- [نصب و ارتقا](#نصب-و-ارتقا)
- [نصب سایلنت و استقرار](#نصب-سایلنت-و-استقرار)
- [حذف افزونه](#حذف-افزونه)
- [استفاده در OBS](#استفاده-در-obs)
- [تنظیمات Properties](#تنظیمات-properties)
- [رفتار زیرنویس و فایل TXT](#رفتار-زیرنویس-و-فایل-txt)
- [عیب‌یابی و پرسش‌های رایج](#عیب‌یابی-و-پرسش‌های-رایج)
- [حریم خصوصی و آفلاین بودن](#حریم-خصوصی-و-آفلاین-بودن)
- [اسکریپت نصب توسعه](#اسکریپت-نصب-توسعه)

## پیش‌نیازها

- ویندوز ۱۱ (x64)
- OBS Studio نسخه x64 **32.1.2 یا جدیدتر** (تست‌شده با 32.1.2 و 32.2.2)
- بعد از نصب به اینترنت، حساب کاربری یا API key نیازی نیست

پوشه‌های Portable نیز پشتیبانی می‌شوند، به شرطی که فایل
`bin\64bit\obs64.exe` با نسخه سازگار در آن‌ها وجود داشته باشد.

## نصب و ارتقا

1. فایل `PersianLiveCaption-Setup.exe` را از
   [آخرین Release](https://github.com/ARraees/obs-PersianLiveCaption/releases/latest)
   دانلود کنید. در صورت تمایل SHA-256 آن را با `SHA256SUMS.txt` همان Release
   بررسی کنید.
2. OBS Studio را کاملاً ببندید.
3. فایل `PersianLiveCaption-Setup.exe` را اجرا کنید.

![صفحه خوش‌آمد نصب‌کننده به زبان انگلیسی](images/setup-welcome-en.png)

نصب‌کننده رابط انگلیسی و فارسی دارد. زبان را در صفحه خوش‌آمد انتخاب کنید
(به‌صورت پیش‌فرض از زبان نمایش ویندوز پیروی می‌کند). نسخه فارسی:

![صفحه خوش‌آمد نصب‌کننده به زبان فارسی](images/setup-welcome-fa.png)

### صفحات ویزارد

1. **خوش‌آمد** — زبان انگلیسی یا فارسی را انتخاب کنید و خلاصه نصب را ببینید.
2. **لایسنس** — لایسنس GPL-3.0-or-later و اطلاعیه‌های third-party را بخوانید و
   تأیید کنید.
3. **پوشه OBS Studio** — نصب‌کننده OBS را از رجیستری ویندوز یا `Program Files`
   پیدا می‌کند. با **Browse...** می‌توانید پوشه دیگری از جمله OBS Portable را
   انتخاب کنید. این صفحه وجود `bin\64bit\obs64.exe`، نسخه 32.1.2 یا جدیدتر و
   وضعیت نصب (بدون نصب، به‌روز، قابل ارتقا یا جدیدتر از نصب‌کننده) را بررسی
   می‌کند.
4. **آماده نصب** — پوشه مقصد، نسخه OBS، اقدام و فایل‌های نصب‌شونده را مرور کنید.
5. **نصب** — فایل‌ها با پشتیبانی rollback جایگزین می‌شوند. اگر OBS باز باشد،
   بسته‌شدن آن خواسته می‌شود. برای پوشه‌های محافظت‌شده مثل `Program Files`
   ویندوز درخواست دسترسی Administrator (UAC) نمایش می‌دهد.
6. **پایان** — در صورت تمایل OBS Studio را باز کنید.

### فایل‌های نصب‌شده

در پوشه OBS انتخاب‌شده:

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

همچنین **Persian Live Caption for OBS** در Windows Settings > Apps ثبت می‌شود
(در حالت elevated زیر `HKLM` و در غیر این صورت زیر `HKCU`). ارتقا، فایل‌های
TXT کاربر را دست‌نخورده باقی می‌گذارد.

> **SmartScreen:** فایل‌های EXE در CI در صورت تنظیم secretهای امضا با Authenticode
> امضا می‌شوند. نسخه‌های قدیمی‌تر یا بدون امضا ممکن است هنوز هشدار SmartScreen
> نشان دهند؛ فایل را با `SHA256SUMS.txt` همان Release بررسی کنید.

### بسته‌های ZIP پرتابل

در هر Release دو فایل ZIP پرتابل برای استخراج دستی در پوشه ریشه OBS (پوشه‌ای که
`bin\64bit\obs64.exe` در آن است) منتشر می‌شود؛ قبل از استخراج OBS را ببندید:

- `PersianLiveCaption-<version>-windows-x64.zip` — چیدمان OBS 32:

```text
obs-plugins/64bit/PersianLiveCaption.dll
data/obs-plugins/PersianLiveCaption/...
```

- `PersianLiveCaption-<version>-windows-x64-obs33.zip` — چیدمان جدید افزونه در OBS 33+:

```text
plugins/PersianLiveCaption/PersianLiveCaption.dll
plugins/PersianLiveCaption/data/...
```

بسته‌های پرتابل رکورد Uninstall ویندوز نمی‌سازند و شامل
`UNINSTALL_PersianLiveCaption.exe` نیستند؛ برای حذف نصب پرتابل، فایل‌ها و
پوشه‌های `PersianLiveCaption` را حذف کنید. اگر حذف‌کننده خودکار و چیدمان قدیمی
OBS 32.x را می‌خواهید، از Setup استفاده کنید.

## نصب سایلنت و استقرار

برای اسکریپت‌ها یا استقرار گروهی:

```bat
PersianLiveCaption-Setup.exe --silent --install --obs "C:\Program Files\obs-studio"
```

سوئیچ‌های نصب‌کننده:

| سوئیچ | معنی |
| --- | --- |
| `--silent` یا `/S` | بدون رابط کاربری؛ کد خروج `0` موفق و `1` ناموفق |
| `--install` | نصب فوری بدون باز کردن ویزارد |
| `--obs <folder>` یا `--obs=<folder>` | پوشه OBS برای نصب |
| `--lang en` یا `--lang fa` | اجبار زبان رابط |
| `--ready` | باز کردن ویزارد روی صفحه خلاصه پس از UAC (داخلی) |

حالت سایلنت در حالت غیر elevated در رجیستری کاربر (`HKCU`) و در حالت elevated
در `HKLM` می‌نویسد. قبل از اجرا OBS Studio را ببندید؛ اگر `obs64.exe` یا
`obs32.exe` باز باشد، نصب‌کننده با کد `1` خارج می‌شود. اگر پوشه مقصد قابل
نوشتن نیست، دستور را از یک پنجره Administrator اجرا کنید.

## حذف افزونه

از Windows Settings > Apps گزینه **Persian Live Caption for OBS** را پیدا کنید
و **Uninstall** را بزنید، یا فایل `UNINSTALL_PersianLiveCaption.exe` را از
پوشه OBS اجرا کنید.

![دیالوگ تأیید حذف افزونه](images/uninstall-en.png)

حذف‌کننده:

- از همان رابط انگلیسی/فارسی استفاده می‌کند؛
- اگر OBS باز باشد اجرا نمی‌شود و بستن آن را می‌خواهد؛
- در صورت نیاز دسترسی Administrator می‌خواهد؛
- DLL افزونه، مدل‌ها، فایل‌های locale، manifest، لایسنس/اطلاعیه‌ها، پوشه‌های
  خالی افزونه، رکورد Uninstall ویندوز و سپس خودش را حذف می‌کند؛
- فایل‌های TXT شما و خود OBS Studio را حذف نمی‌کند.

برای حذف سایلنت:

```bat
UNINSTALL_PersianLiveCaption.exe --silent --yes
```

سوئیچ‌های حذف‌کننده: `--silent` / `/S`، `--yes` / `/Y` (رد کردن تأییدیه)،
`--no-relaunch` (داخلی، بعد از elevation) و `--lang en|fa`.

اگر فایل‌ها را دستی حذف می‌کنید، پوشه‌های `PersianLiveCaption` در
`obs-plugins` و `data\obs-plugins`، فایل `UNINSTALL_PersianLiveCaption.exe` و
کلیدهای رجیستری
`HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption`
و/یا
`HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall\PersianLiveCaption`
را پاک کنید.

## استفاده در OBS

1. یک منبع صوتی برای ضبط اضافه کنید؛ مثلاً **Audio Output Capture**،
   **Audio Input Capture** یا **Media Source**.
2. یک منبع **Text (GDI+)** به صحنه اضافه کنید. این همان محل نمایش زیرنویس است؛
   اندازه و جای آن را تنظیم کنید.
3. در بخش Sources روی **+** بزنید و **Persian Live Caption** را اضافه کنید.
   این منبع تصویر مستقلی ندارد و فقط کنترل‌های Properties را نشان می‌دهد.
4. **Persian Live Caption** را انتخاب کرده و **Properties** را باز کنید.
5. در گروه **Audio** منبع صوتی موردنظر را انتخاب کنید.
6. در گروه **Subtitles** منبع **Text (GDI+)** را انتخاب کنید، مقدار **Max words
   in subtitle source** را تعیین کنید (پیش‌فرض `10` و `0` به معنی نامحدود) و
   در صورت تمایل **Create subtitle source** را بزنید تا منبع Text (GDI+) با نام
   `Persian Subtitles` ساخته و انتخاب شود.
7. در گروه **Output** مسیر فایل TXT با کدگذاری UTF-8 را انتخاب کنید. متن‌های
   committed در آن نوشته می‌شوند. فایل در شروع هر نشست خالی/truncate می‌شود.
8. در گروه **Controls** در صورت تمایل **Start recognition when OBS loads this
   source** را فعال کنید و سپس **Start Recognition** را بزنید.

فیلد **Status** وضعیت‌هایی مثل `Stopped`، `Starting...`،
`Running (Persian)` یا خطا را نشان می‌دهد. هنگام اجرای تشخیص، فیلدهای
Properties غیرفعال هستند. برای توقف **Stop Recognition** را بزنید.

می‌توانید کلیدهای میانبر `PersianLiveCaption.Start` و
`PersianLiveCaption.Stop` را در **Settings > Hotkeys** تعیین کنید.

با Stop، حذف منبع یا بستن OBS، worker صداهای باقی‌مانده را تخلیه می‌کند،
تشخیص را نهایی می‌کند، متن committed نهایی را می‌نویسد و منابع را آزاد می‌کند.
اگر منبع زیرنویس حین نشست حذف شود، تشخیص به‌صورت ایمن با خطای وضعیت متوقف
می‌شود.

## تنظیمات Properties

| گروه | تنظیم | توضیح |
| --- | --- | --- |
| Audio | Audio source to capture | منبع صوتی OBS که رونویسی می‌شود |
| Subtitles | Subtitle Text (GDI+) source | منبع Text (GDI+) موجود برای نمایش زیرنویس زنده |
| Subtitles | Create subtitle source | ساخت منبع `Persian Subtitles` در صحنه فعلی و انتخاب آن |
| Subtitles | Max words in subtitle source | سقف کلمات هر صفحه زیرنویس؛ `0` = نامحدود |
| Output | Output TXT file (UTF-8, committed text) | فایل TXT دریافت‌کننده متن committed با UTF-8 بدون BOM |
| Controls | Start recognition when OBS loads this source | شروع خودکار worker هنگام بارگذاری منبع |
| Controls | Status | وضعیت فعلی یا متن خطا |
| Controls | Start Recognition / Stop Recognition | شروع و توقف دستی |

## رفتار زیرنویس و فایل TXT

- **Partial و committed:** نتایج partial موقتی هستند و جایگزین متن partial قبلی
  می‌شوند. نتایج committed نهایی‌اند و هرگز تکرار نمی‌شوند.
- **منبع زیرنویس:** متن committed به‌همراه متن partial جاری را تا سقف اندازه
  صفحه نشان می‌دهد. وقتی صفحه به سقف کلمات برسد، کلمات بعدی منبع را پاک کرده و
  صفحه جدیدی شروع می‌کنند.
- **فایل TXT:** فقط متن committed را دارد و صفحه‌بندی نمی‌شود. در شروع نشست
  truncate می‌شود و با commit شدن متن flush می‌شود.
- **علائم نگارشی:** علائم ASCII و فارسی (مثل `.` `?` `!` `،` `؟` `؛`) قبل از
  ذخیره حذف می‌شوند. این علائم در زیرنویس یا TXT نمایش داده نمی‌شوند و در سقف
  کلمات هم شمرده نمی‌شوند.
- **کدگذاری:** UTF-8 بدون BOM؛ حروف فارسی، فاصله و نیم‌فاصله (ZWNJ) حفظ
  می‌شوند.
- **فارسی/انگلیسی ترکیبی:** اتصال توکن‌ها و ZWNJ در لایه transcript پوشش داده
  شده است؛ جهت پایه پاراگراف برای خطوط ترکیبی به رفتار bidi در OBS Text (GDI+)
  واگذار می‌شود.

## عیب‌یابی و پرسش‌های رایج

### افزونه در فهرست منابع OBS دیده نمی‌شود

- مطمئن شوید نسخه x64 را نصب کرده‌اید و OBS Studio x64 نسخه 32.1.2 یا جدیدتر
  است. افزونه در OBS قدیمی‌تر نصب نمی‌شود و OBS افزونه‌ای را که برای libobs
  جدیدتر ساخته شده باشد بارگذاری نمی‌کند.
- هنگام نصب OBS کاملاً بسته باشد و بعد از نصب دوباره باز شود.
- لاگ OBS در `%APPDATA%\obs-studio\logs` را برای خطوط `PersianLiveCaption`
  بررسی کنید. فایل خراب/ناقص یا معماری اشتباه معمولاً در همین لاگ دیده می‌شود.

### خطای "Model file not found" یا شروع نشدن تشخیص

- دوباره با `PersianLiveCaption-Setup.exe` نصب کنید تا هر دو مدل در
  `data\obs-plugins\PersianLiveCaption\models\` موجود باشند.
- مطمئن شوید منبع صوتی انتخاب‌شده وجود دارد و صدا تولید می‌کند؛ افزونه نمی‌تواند
  خودش را ضبط کند.
- اگر چیدمان کانال‌ها پشتیبانی نشود یا صدا مقداردهی نشده باشد، Status خطای
  مشخص نشان می‌دهد. منبع صوتی را بازسازی یا OBS را دوباره راه‌اندازی کنید.

### منبع زیرنویس به‌روزرسانی نمی‌شود

- مطمئن شوید منبع زیرنویس انتخاب‌شده از نوع **Text (GDI+)** است، نه Browser یا
  Image.
- اگر منبع زیرنویس حین نشست حذف شده باشد، تشخیص ایمن متوقف می‌شود؛ منبع
  Text (GDI+) دیگری انتخاب یا بسازید و دوباره شروع کنید.
- با مقدار `0` همه متن در یک صفحه می‌ماند؛ با سقف کم، کلمات قدیمی هنگام شروع
  صفحه جدید پاک می‌شوند.

### فایل TXT خالی است یا فقط متن قدیمی دارد

- فایل TXT فقط متن **committed** را می‌گیرد، نه partial، و در شروع نشست جدید
  truncate می‌شود.
- مطمئن شوید مسیر TXT برای پروسه OBS قابل نوشتن است و وضعیت واقعاً به
  `Running (Persian)` رسیده است.
- برای نگه‌داشتن رونوشت قبلی، قبل از شروع نشست جدید از فایل TXT کپی بگیرید.

### هشدار SmartScreen ویندوز برای نصب‌کننده

فایل‌های EXE در CI در صورت تنظیم secretهای امضا با Authenticode امضا می‌شوند و
نسخه‌های قدیمی ممکن است بدون امضا باشند. قبل از اجرا، SHA-256 فایل
`PersianLiveCaption-Setup.exe` را با `SHA256SUMS.txt` همان Release مقایسه کنید،
امضای دیجیتال فایل را بررسی کنید، یا با workflowهای موجود در
[معماری](ARCHITECTURE.md#build-from-source) از سورس بسازید.

### نصب‌کننده یا OBS می‌گوید OBS باز است

همه پنجره‌های OBS Studio (از جمله نسخه‌های Portable) را ببندید و دوباره تلاش
کنید. نصب‌کننده و حذف‌کننده تا وقتی `obs64.exe` یا `obs32.exe` باز است فایل‌ها
را تغییر نمی‌دهند.

### تأخیر یا دقت آن طور که انتظار دارم نیست

تشخیص به‌صورت محلی روی CPU با TinyASR و Silero VAD انجام می‌شود. نتیجه به
وضوح گفتار، نویز پس‌زمینه، کیفیت میکروفون/صدا و سرعت CPU بستگی دارد. خط لوله
صوتی برای streaming کم‌تأخیر طراحی شده ولی تأخیر ثابتی را تضمین نمی‌کند.

## حریم خصوصی و آفلاین بودن

جزئیات کامل در [PRIVACY.md](PRIVACY.md) آمده است. به‌طور خلاصه:

- در زمان اجرا هیچ درخواست شبکه‌ای، telemetry، حساب کاربری یا API key وجود
  ندارد.
- صدا فقط از منبع OBS انتخاب‌شده گرفته و به‌صورت محلی پردازش می‌شود.
- افزونه فقط منبع Text (GDI+) و مسیر TXT تنظیم‌شده را به‌روزرسانی می‌کند و
  پیام‌های وضعیت را در لاگ OBS می‌نویسد.
- نصب‌کننده فایل‌های همراه را در پوشه OBS انتخابی کپی می‌کند و رکورد Uninstall
  ویندوز را اضافه می‌کند.

## اسکریپت نصب توسعه

در زمان توسعه می‌توان به‌جای EXE از اسکریپت PowerShell استفاده کرد (ابتدا OBS را
ببندید):

```powershell
# Run as Administrator if OBS is installed under Program Files
powershell -ExecutionPolicy Bypass -File scripts\install_plugin.ps1

# For a writable/portable OBS folder
powershell -ExecutionPolicy Bypass -File scripts\install_plugin.ps1 -ObsRoot "D:\OBS-Portable"
```

اسکریپت به‌صورت پیش‌فرض از `build_x64\dist` می‌خواند؛ برای خروجی دیگر (مثلاً
`build_x64_vs2026\dist`) از `-DistDir` استفاده کنید.

برای ساخت محلی ZIPهای پرتابل Release:

```powershell
./scripts/package-release.ps1 -DistDir build_x64\dist -OutputDir build_x64\release-artifacts
```
