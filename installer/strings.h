#pragma once

// Bilingual (English / Persian) user-interface strings for the installer and
// uninstaller. Dialog templates in the .rc files contain English defaults;
// these tables are applied at runtime so both languages share one layout.

namespace plc_install {

enum class Language { English = 0, Persian = 1 };

enum WizardPage : int {
    kPageWelcome = 0,
    kPageLicense = 1,
    kPageLocation = 2,
    kPageReady = 3,
    kPageProgress = 4,
    kPageFinish = 5,
};

struct InstallerStrings {
    const wchar_t* window_title;

    const wchar_t* page_title[6];
    const wchar_t* page_subtitle[6];

    const wchar_t* btn_back;
    const wchar_t* btn_next;
    const wchar_t* btn_install;
    const wchar_t* btn_finish;
    const wchar_t* btn_cancel;
    const wchar_t* btn_browse;

    const wchar_t* welcome_text;
    const wchar_t* lang_label;

    const wchar_t* license_intro;
    const wchar_t* license_accept;

    const wchar_t* loc_prompt;
    const wchar_t* loc_hint;
    const wchar_t* loc_status_empty;
    const wchar_t* loc_status_missing;
    const wchar_t* loc_status_version_error;
    const wchar_t* loc_status_too_old;
    const wchar_t* loc_status_ok;

    const wchar_t* existing_none;
    const wchar_t* existing_same;
    const wchar_t* existing_upgrade;
    const wchar_t* existing_downgrade;

    const wchar_t* action_new;
    const wchar_t* action_reinstall;
    const wchar_t* action_upgrade;
    const wchar_t* action_downgrade;

    const wchar_t* ready_summary;
    const wchar_t* progress_prepare;
    const wchar_t* progress_writing;
    const wchar_t* progress_register;
    const wchar_t* progress_done;

    const wchar_t* err_title;
    const wchar_t* err_obs_running;
    const wchar_t* err_invalid_folder;
    const wchar_t* err_version_unreadable;
    const wchar_t* err_version_too_old;
    const wchar_t* err_elevation;
    const wchar_t* err_install_failed;

    const wchar_t* finish_heading;
    const wchar_t* finish_summary;
    const wchar_t* launch_obs;
    const wchar_t* msg_installed;
    const wchar_t* msg_launch_failed;
    const wchar_t* confirm_exit;
};

inline const InstallerStrings& installer_strings(Language language) {
    static const InstallerStrings en = {
        L"Persian Live Caption Setup",
        {
            L"Welcome to Persian Live Caption Setup",
            L"License Agreement",
            L"Choose the OBS Studio Folder",
            L"Ready to Install",
            L"Installing",
            L"Installation Complete",
        },
        {
            L"Real-time Persian subtitles for OBS Studio",
            L"Review the license terms before continuing",
            L"Select the OBS Studio installation to add the plugin to",
            L"Review your installation options",
            L"Please wait while the plugin files are installed",
            L"Persian Live Caption has been installed successfully",
        },
        L"< Back", L"Next >", L"Install", L"Finish", L"Cancel", L"Browse...",

        L"Persian Live Caption adds offline Persian speech recognition and live "
        L"subtitles to OBS Studio. It captures a selected OBS audio source, "
        L"recognizes Persian speech with the TinyASR engine, updates an OBS Text "
        L"(GDI+) source, and saves committed text to a UTF-8 TXT file.\n\n"
        L"All speech recognition runs locally. No internet connection, account, "
        L"or API key is needed after installation.\n\n"
        L"This wizard will install the plugin, the offline speech and VAD "
        L"models, English and Persian interface files, license notices, and an "
        L"uninstaller. You can choose the interface language below.",
        L"Interface language:",

        L"Persian Live Caption is free software licensed under the GNU General "
        L"Public License version 3 or later (GPL-3.0-or-later). It includes the "
        L"TinyASR speech recognition engine and models, also distributed under "
        L"GPL-3.0-or-later with an additional permission for app stores, and the "
        L"Silero VAD model (MIT).\n\n"
        L"Read the license and third-party notices below. The full license text "
        L"is also installed as LICENSE in the plugin data folder.",
        L"I accept the terms of the GPL-3.0-or-later license agreement and the "
        L"third-party notices",

        L"OBS Studio folder:",
        L"Select the folder that contains bin\\64bit\\obs64.exe. OBS Studio 32.1.2 "
        L"or newer is required. Close OBS Studio before installing.",
        L"Select a valid OBS Studio folder to continue.",
        L"bin\\64bit\\obs64.exe was not found in:\n{0}",
        L"Could not read the OBS Studio version from obs64.exe.",
        L"OBS Studio 32.1.2 or newer is required. This folder contains OBS Studio {0}.",
        L"OBS Studio {0} detected.",

        L"No existing Persian Live Caption installation was found.",
        L"Persian Live Caption v{0} is already installed and will be reinstalled.",
        L"Persian Live Caption v{0} will be upgraded to v{1}.",
        L"Persian Live Caption v{0} is installed. This setup will replace it with v{1}.",

        L"New installation",
        L"Reinstall v{0}",
        L"Upgrade from v{0} to v{1}",
        L"Replace v{0} with v{1}",

        L"Review the settings below, then click Install to begin.\n\n"
        L"OBS Studio folder:\n{0}\n\n"
        L"OBS Studio version: {1}\n"
        L"Action: {2}\n\n"
        L"This will install:\n"
        L"  - Persian Live Caption plugin v{3} (PersianLiveCaption.dll)\n"
        L"  - Offline speech recognition and VAD models ({4} MB)\n"
        L"  - English and Persian interface files\n"
        L"  - License and third-party notices\n"
        L"  - UNINSTALL_PersianLiveCaption.exe and an Apps & Features entry\n\n"
        L"OBS Studio must be closed before installation starts.",
        L"Preparing installation...",
        L"Installing {0}...",
        L"Registering with Windows...",
        L"Installation complete.",

        L"Persian Live Caption Setup",
        L"OBS Studio is running. Close OBS Studio completely, then click Retry.",
        L"Select a valid OBS Studio folder (bin\\64bit\\obs64.exe was not found).",
        L"Could not read the OBS Studio version from obs64.exe.",
        L"OBS Studio 32.1.2 or newer is required.",
        L"Administrator permissions are required to install into this OBS Studio folder.",
        L"Installation failed:\n\n{0}",

        L"Installation complete",
        L"Persian Live Caption v{0} was installed into:\n{1}\n\n"
        L"The plugin is also listed in Windows Settings > Apps as "
        L"\"Persian Live Caption for OBS\".",
        L"Launch OBS Studio now",
        L"Persian Live Caption v{0} was installed successfully into:\n{1}",
        L"Persian Live Caption was installed, but OBS Studio could not be started automatically. "
        L"Start OBS Studio from the Start menu or its desktop shortcut.",
        L"Exit Persian Live Caption Setup?\n\nThe plugin will not be installed.",
    };

    static const InstallerStrings fa = {
        L"نصب Persian Live Caption",
        {
            L"به نصب Persian Live Caption خوش آمدید",
            L"توافق‌نامه مجوز",
            L"پوشه OBS Studio را انتخاب کنید",
            L"آماده نصب",
            L"در حال نصب",
            L"نصب کامل شد",
        },
        {
            L"زیرنویس زنده فارسی برای OBS Studio",
            L"پیش از ادامه، شرایط مجوز را بررسی کنید",
            L"نصب OBS Studio را که افزونه در آن نصب می‌شود انتخاب کنید",
            L"گزینه‌های نصب را بررسی کنید",
            L"لطفاً تا پایان نصب فایل‌های افزونه صبر کنید",
            L"Persian Live Caption با موفقیت نصب شد",
        },
        L"بازگشت", L"بعدی", L"نصب", L"پایان", L"لغو", L"مرور...",

        L"Persian Live Caption تشخیص گفتار فارسی به‌صورت آفلاین و زیرنویس زنده را "
        L"به OBS Studio اضافه می‌کند. این افزونه یک منبع صوتی انتخاب‌شده در OBS "
        L"را ضبط می‌کند، گفتار فارسی را با موتور TinyASR تشخیص می‌دهد، یک منبع "
        L"متن OBS از نوع Text (GDI+) را به‌روزرسانی می‌کند و متن نهایی را در یک "
        L"فایل TXT با کدگذاری UTF-8 ذخیره می‌کند.\n\n"
        L"تمام پردازش گفتار به‌صورت محلی انجام می‌شود. پس از نصب به اتصال "
        L"اینترنت، حساب کاربری یا کلید API نیازی نیست.\n\n"
        L"این برنامه نصب، افزونه، مدل‌های آفلاین گفتار و VAD، فایل‌های رابط "
        L"انگلیسی و فارسی، متون مجوز و برنامه حذف را نصب می‌کند. می‌توانید "
        L"زبان رابط را در زیر انتخاب کنید.",
        L"زبان رابط:",

        L"Persian Live Caption نرم‌افزار آزاد است و تحت مجوز GNU General Public "
        L"License نسخه ۳ یا بالاتر (GPL-3.0-or-later) منتشر می‌شود. این برنامه "
        L"موتور تشخیص گفتار TinyASR و مدل‌های آن را نیز شامل می‌شود که با مجوز "
        L"GPL-3.0-or-later و یک اجازه اضافی برای فروشگاه‌های برنامه توزیع "
        L"می‌شوند، و مدل Silero VAD را با مجوز MIT در بر دارد.\n\n"
        L"متن مجوز و اطلاعیه‌های شخص ثالث را در زیر بخوانید. متن کامل مجوز "
        L"همچنین در فایل LICENSE در پوشه داده‌های افزونه نصب می‌شود.",
        L"شرایط توافق‌نامه مجوز GPL-3.0-or-later و اطلاعیه‌های شخص ثالث را "
        L"می‌پذیرم",

        L"پوشه OBS Studio:",
        L"پوشه‌ای را انتخاب کنید که شامل bin\\64bit\\obs64.exe است. OBS Studio "
        L"نسخه 32.1.2 یا بالاتر لازم است. پیش از نصب، OBS Studio را ببندید.",
        L"برای ادامه یک پوشه معتبر OBS Studio انتخاب کنید.",
        L"فایل bin\\64bit\\obs64.exe در این مسیر پیدا نشد:\n{0}",
        L"خواندن نسخه OBS Studio از obs64.exe ممکن نشد.",
        L"OBS Studio نسخه 32.1.2 یا بالاتر لازم است. نسخه موجود در این پوشه {0} است.",
        L"OBS Studio نسخه {0} شناسایی شد.",

        L"نصب قبلی از Persian Live Caption پیدا نشد.",
        L"Persian Live Caption نسخه {0} از قبل نصب شده و دوباره نصب می‌شود.",
        L"Persian Live Caption نسخه {0} به نسخه {1} ارتقا می‌یابد.",
        L"Persian Live Caption نسخه {0} نصب است. این برنامه آن را با نسخه {1} جایگزین می‌کند.",

        L"نصب جدید",
        L"نصب مجدد نسخه {0}",
        L"ارتقا از نسخه {0} به نسخه {1}",
        L"جایگزینی نسخه {0} با نسخه {1}",

        L"تنظیمات زیر را بررسی کنید و سپس برای شروع روی نصب کلیک کنید.\n\n"
        L"پوشه OBS Studio:\n{0}\n\n"
        L"نسخه OBS Studio: {1}\n"
        L"عملیات: {2}\n\n"
        L"موارد زیر نصب می‌شوند:\n"
        L"  - افزونه Persian Live Caption نسخه {3} (PersianLiveCaption.dll)\n"
        L"  - مدل‌های آفلاین تشخیص گفتار و VAD ({4} مگابایت)\n"
        L"  - فایل‌های رابط انگلیسی و فارسی\n"
        L"  - مجوز و اطلاعیه‌های شخص ثالث\n"
        L"  - فایل UNINSTALL_PersianLiveCaption.exe و ورودی در برنامه‌ها و ویژگی‌ها\n\n"
        L"OBS Studio باید پیش از شروع نصب بسته باشد.",
        L"در حال آماده‌سازی نصب...",
        L"در حال نصب {0}...",
        L"در حال ثبت در ویندوز...",
        L"نصب کامل شد.",

        L"نصب Persian Live Caption",
        L"OBS Studio در حال اجرا است. OBS Studio را به‌طور کامل ببندید و سپس روی "
        L"تلاش مجدد کلیک کنید.",
        L"یک پوشه معتبر OBS Studio انتخاب کنید (فایل bin\\64bit\\obs64.exe پیدا نشد).",
        L"خواندن نسخه OBS Studio از obs64.exe ممکن نشد.",
        L"OBS Studio نسخه 32.1.2 یا بالاتر لازم است.",
        L"برای نصب در این پوشه OBS Studio، دسترسی مدیر لازم است.",
        L"نصب ناموفق بود:\n\n{0}",

        L"نصب کامل شد",
        L"Persian Live Caption نسخه {0} در این مسیر نصب شد:\n{1}\n\n"
        L"این افزونه در Windows Settings > Apps با نام "
        L"\"Persian Live Caption for OBS\" نیز فهرست شده است.",
        L"اجرای OBS Studio",
        L"Persian Live Caption نسخه {0} با موفقیت در این مسیر نصب شد:\n{1}",
        L"Persian Live Caption نصب شد، اما اجرای خودکار OBS Studio ممکن نبود. "
        L"OBS Studio را از منوی Start یا میان‌بر دسکتاپ اجرا کنید.",
        L"از نصب Persian Live Caption خارج می‌شوید؟\n\nافزونه نصب نخواهد شد.",
    };

    return language == Language::Persian ? fa : en;
}

struct UninstallerStrings {
    const wchar_t* window_title;
    const wchar_t* heading;
    const wchar_t* subtitle;
    const wchar_t* body;
    const wchar_t* btn_remove;
    const wchar_t* btn_cancel;
    const wchar_t* msg_obs_running;
    const wchar_t* msg_success;
    const wchar_t* msg_failed_title;
    const wchar_t* err_layout;
    const wchar_t* err_elevation;
    const wchar_t* err_failed;
    const wchar_t* err_self_delete;
    const wchar_t* err_cannot_delete;
    const wchar_t* err_close_obs;
};

inline const UninstallerStrings& uninstaller_strings(Language language) {
    static const UninstallerStrings en = {
        L"Uninstall Persian Live Caption",
        L"Uninstall Persian Live Caption",
        L"Version {0}",
        L"This will remove the Persian Live Caption plugin, the offline speech "
        L"and VAD models, interface files, license notices, and the Windows "
        L"Apps & Features entry.\n\n"
        L"Your subtitle TXT files and OBS Studio itself are not removed.",
        L"Uninstall", L"Cancel",
        L"OBS Studio is running. Close OBS Studio completely, then click Retry.",
        L"Persian Live Caption was uninstalled successfully.\n\n"
        L"Restart OBS Studio if it is open.",
        L"Uninstall Persian Live Caption",
        L"UNINSTALL_PersianLiveCaption.exe must be located in the OBS Studio "
        L"folder (the folder that contains bin\\64bit\\obs64.exe).",
        L"Administrator permissions are required to uninstall from:\n{0}",
        L"Uninstallation failed:\n\n{0}",
        L"The plugin was removed, but the uninstaller could not schedule its own "
        L"removal. Delete UNINSTALL_PersianLiveCaption.exe manually.",
        L"Cannot delete \"{0}\": {1}",
        L"Close OBS Studio and any program using the file, then try again.",
    };
    static const UninstallerStrings fa = {
        L"حذف Persian Live Caption",
        L"حذف Persian Live Caption",
        L"نسخه {0}",
        L"این برنامه افزونه Persian Live Caption، مدل‌های آفلاین گفتار و VAD، "
        L"فایل‌های رابط، متون مجوز و ورودی Windows Settings > Apps را حذف "
        L"می‌کند.\n\n"
        L"فایل‌های TXT زیرنویس و خود OBS Studio حذف نمی‌شوند.",
        L"حذف", L"لغو",
        L"OBS Studio در حال اجرا است. OBS Studio را به‌طور کامل ببندید و سپس روی "
        L"تلاش مجدد کلیک کنید.",
        L"Persian Live Caption با موفقیت حذف شد.\n\n"
        L"اگر OBS Studio باز است آن را دوباره راه‌اندازی کنید.",
        L"حذف Persian Live Caption",
        L"فایل UNINSTALL_PersianLiveCaption.exe باید در پوشه OBS Studio (پوشه‌ای "
        L"که شامل bin\\64bit\\obs64.exe است) قرار داشته باشد.",
        L"برای حذف از این مسیر، دسترسی مدیر لازم است:\n{0}",
        L"حذف ناموفق بود:\n\n{0}",
        L"افزونه حذف شد، اما برنامه حذف نتوانست زمان حذف خود را تنظیم کند. فایل "
        L"UNINSTALL_PersianLiveCaption.exe را به‌صورت دستی حذف کنید.",
        L"حذف فایل \"{0}\" ممکن نشد: {1}",
        L"OBS Studio و هر برنامه‌ای را که از این فایل استفاده می‌کند ببندید و "
        L"دوباره تلاش کنید.",
    };
    return language == Language::Persian ? fa : en;
}

}  // namespace plc_install
