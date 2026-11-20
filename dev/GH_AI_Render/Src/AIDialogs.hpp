//
// GH AI Render — dialogs (classic DG API)
//

#pragma once

#include <windows.h>

namespace GHAIRender
{
	// v1.0.11: hang-watchdog probe contract (shared with AIGuard.cpp).
	// The watchdog thread sends WM_GH_PROBE to the UI-signal window
	// (SendMessageTimeoutW + SMTO_ABORTIFHUNG); the main thread's
	// SignalWndProc answers with WM_GH_PROBE_ANSWER. No answer within
	// the timeout means the main thread is not in any message loop —
	// i.e. stuck (the silent-hang failure mode; see AIGuard.hpp).
	enum
	{
		WM_GH_PROBE = WM_APP + 2
	};
	const WPARAM WM_GH_PROBE_ANSWER = 0x0A1C0A1C;

	// Options > GH AI Render > "AI Render Settings..."
	void ShowSettingsDialog ();

	// Modal progress dialog bound to a running RenderJob (main thread only)
	void RunProgressModal (struct RenderJob* job);

	// Creates the hidden message-only UI-signal window once (main
	// thread; call from Initialize). The reliable worker->UI channel
	// for the progress dialog — see AIDialogs.cpp.
	void EnsureUiSignalWindow ();

	// v1.0.11: the signal window's HWND (nullptr until
	// EnsureUiSignalWindow ran). Used by the hang watchdog (AIGuard)
	// as its probe target.
	HWND GetUiSignalWindow ();

	// v1.0.6: native (user32) modal alert. DGAlert is FORBIDDEN on the
	// render lifecycle: a DGLib alert frees its GS::UniString item
	// text (CRT heap = the corrupted tbbmalloc pool) in ArchiCAD's own
	// string code when the user clicks OK — that free is what froze
	// AC on 2026-11-03 07:09. MessageBoxW copies the text into
	// user32's own heap and frees nothing we own. Zero-heap: the
	// UTF-8 -> UTF-16 conversion happens in a stack buffer.
	void ShowAlertNative (const char* utf8);
}
