#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <obs-module.h>

#include "plugin/plc_source.h"

OBS_DECLARE_MODULE()

extern "C" __declspec(dllexport) const char* obs_module_name(void) {
    return "Persian Live Caption";
}

extern "C" __declspec(dllexport) const char* obs_module_description(void) {
    return "Real-time offline Persian speech recognition and live subtitles using TinyASR";
}

extern "C" __declspec(dllexport) const char* obs_module_author(void) {
    return "PersianLiveCaption";
}

bool obs_module_load(void) {
    obs_register_source(plc::sourceInfo());
    blog(LOG_INFO, "[PersianLiveCaption] module loaded");
    return true;
}
