#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <obs-module.h>

#include "plugin/plc_source.h"

#ifndef PLC_VERSION
#define PLC_VERSION "dev"
#endif

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("PersianLiveCaption", "en-US")

extern "C" __declspec(dllexport) const char* obs_module_name(void) {
    return "Persian Live Caption";
}

extern "C" __declspec(dllexport) const char* obs_module_description(void) {
    return obs_module_text("Module.Description");
}

extern "C" __declspec(dllexport) const char* obs_module_author(void) {
    return "PersianLiveCaption";
}

bool obs_module_load(void) {
    obs_register_source(plc::sourceInfo());
    blog(LOG_INFO, "[PersianLiveCaption] module loaded (version %s, libobs %d.%d)", PLC_VERSION,
         LIBOBS_API_MAJOR_VER, LIBOBS_API_MINOR_VER);
    return true;
}

void obs_module_unload(void) {
    blog(LOG_INFO, "[PersianLiveCaption] module unloaded");
}
