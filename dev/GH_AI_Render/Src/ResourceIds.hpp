//
// GH AI Render — resource IDs
//
// v1.0.8: the DGLib dialog resource IDs (32700/32710) and item IDs
// are retired — the settings dialog is now a plain Win32 DIALOG
// resource (Src/SettingsDlg.rc) whose control IDs live in
// Src/SettingsDlgDefs.h, and the progress prompt is a custom Win32
// window (AIDialogs.cpp).

#pragma once

namespace GHAIRender
{
	// RINT/AddOn.grc
	static const int ID_ADDON_INFO		= 32500;
	static const int ID_ADDON_MENU		= 32600;
}
