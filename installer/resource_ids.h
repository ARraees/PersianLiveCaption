#pragma once

// Dialog, control and embedded payload resource IDs shared by the installer
// sources and resource scripts.

#define IDI_APP 100

#define IDD_WIZARD 101
#define IDD_UNINSTALLER 102

#define IDD_PAGE_WELCOME 110
#define IDD_PAGE_LICENSE 111
#define IDD_PAGE_LOCATION 112
#define IDD_PAGE_READY 113
#define IDD_PAGE_PROGRESS 114
#define IDD_PAGE_FINISH 115

// Wizard frame controls
#define IDC_HEADER_ICON 1100
#define IDC_HEADER_TITLE 1101
#define IDC_HEADER_SUBTITLE 1102
#define IDC_BACK 1103
#define IDC_NEXT 1104

// Welcome page
#define IDC_WELCOME_TEXT 1110
#define IDC_LANG_LABEL 1111
#define IDC_LANG_COMBO 1112

// License page
#define IDC_LICENSE_INTRO 1119
#define IDC_LICENSE_TEXT 1120
#define IDC_ACCEPT_LICENSE 1121

// Location page
#define IDC_LOCATION_LABEL 1130
#define IDC_OBS_PATH 1131
#define IDC_BROWSE 1132
#define IDC_LOCATION_STATUS 1133
#define IDC_LOCATION_HINT 1134

// Ready page
#define IDC_READY_SUMMARY 1140

// Progress page
#define IDC_PROGRESS_STATUS 1150
#define IDC_PROGRESS_BAR 1151

// Finish page
#define IDC_FINISH_HEADING 1160
#define IDC_FINISH_SUMMARY 1161
#define IDC_LAUNCH_OBS 1162

// Uninstaller dialog
#define IDC_UNINSTALL_ICON 1170
#define IDC_UNINSTALL_HEADING 1171
#define IDC_UNINSTALL_SUBTITLE 1172
#define IDC_UNINSTALL_BODY 1173
#define IDC_UNINSTALL_BUTTON 1174

// Embedded payloads
#define IDR_PAYLOAD_DLL 201
#define IDR_PAYLOAD_ASR 202
#define IDR_PAYLOAD_VAD 203
#define IDR_PAYLOAD_UNINSTALL 204
#define IDR_PAYLOAD_LOCALE_EN 205
#define IDR_PAYLOAD_LOCALE_FA 206
#define IDR_PAYLOAD_MANIFEST 207
#define IDR_PAYLOAD_LICENSE 208
#define IDR_PAYLOAD_NOTICES 209
