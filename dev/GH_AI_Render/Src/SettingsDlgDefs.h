//
// GH AI Render — settings dialog control IDs (v1.0.8)
//
// Shared between the Win32 dialog template (Src/SettingsDlg.rc,
// compiled into the .apx resource section by the standard rc.exe
// pass) and the DlgProc (Src/AIDialogs.cpp). Plain #defines so the
// rc preprocessor can use them.
//

#pragma once

#define ID_SET_KEY       100
#define ID_SET_MODEL     101
#define ID_SET_SIZE      102
#define ID_SET_STABKEY   103
#define ID_SET_ENDPOINT  104
#define ID_SET_CKEY      105
#define ID_SET_PROMPT    106
#define ID_SET_NEGATIVE  107
#define ID_SET_OUTDIR    108
#define ID_SET_CREF      109
#define ID_SET_CAUTO     110
#define ID_SET_COPEN     111
#define ID_SET_ANCHOR    112
#define ID_SET_BROWSE    113
#define ID_SET_CANCHOR   114
#define ID_SET_CPLAN     115
#define ID_SET_CCOPY     116
#define ID_SET_CLOG      117

// String name of the dialog resource (DIALOG in SettingsDlg.rc).
#define GHAI_SETTINGS_DLG_NAME L"GHAI_SETTINGS"
