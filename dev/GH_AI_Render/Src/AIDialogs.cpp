//
// GH AI Render — dialogs implementation
//
// Settings: plain Win32 DIALOG resource (Src/SettingsDlg.rc) +
// DialogBoxParamW (v1.0.8). Progress: custom Win32 window (v1.0.4).
//
// v1.0.8: the settings dialog is NO LONGER DGLib — neither the
// classic C-style DGModalDialog (v1.0.0–v1.0.6) nor the C++
// DG::ModalDialog (v1.0.7). Reason: DGLib stores every item's text
// as a GS::UniString (CRT heap = the corrupted tbbmalloc pool in
// this process) and FREES those strings when the dialog is
// destroyed, inside ArchiCAD's own string code. On a corrupted pool
// that free is a coin flip: it either lands cleanly or faults in a
// way ArchiCAD's own SEH swallows and the process hangs — the
// "eventual freeze" class (observed 2026-11-04 with the v1.0.7
// settings dialog after repeated open/close cycles). Every DGLib
// surface we have retired (progress prompt v1.0.4, result/error
// alerts v1.0.6) eliminated its freeze class; the settings dialog
// was the last one.
//
// The Win32 dialog manager provides the UX natively:
//   X caption button / ESC / Cancel -> close WITHOUT saving
//   OK / Enter (default button)     -> BN_CLICKED IDOK -> save
//   TAB                             -> control navigation
// Control text lives in the compiled .res section and in user32's
// own window-text heap; nothing on the CRT/tbbmalloc pool is
// allocated or freed by the dialog on open or close — the same
// zero-pool-traffic design as the stable v1.0.4 progress prompt.
//
// The v1.0.7 regression fix (GRC item order OK=1/Cancel=2, the
// DGLib modal contract) is subsumed by this: there is no DGLib
// callback return-value contract left to violate.
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AIDialogs.hpp"
#include "AIRender.hpp"
#include "AIConfig.hpp"
#include "AICrash.hpp"
#include "HeapGuard.hpp"
#include "ResourceIds.hpp"

#include <ACAPinc.h>
#include <SettingsDlgDefs.h>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace GHAIRender
{
	namespace
	{
		// ---------------- settings dialog (plain Win32) --------
		//
		// The dialog template is the DIALOG resource GHAI_SETTINGS in
		// Src/SettingsDlg.rc (control IDs in SettingsDlgDefs.h). The
		// Win32 dialog manager supplies the close semantics natively:
		// X / ESC / Cancel close WITHOUT saving (no BN_CLICKED IDOK
		// reaches us); OK / Enter (the DEFPUSHBUTTON) deliver
		// WM_COMMAND IDOK BN_CLICKED, which is the ONLY path that
		// saves. See the v1.0.8 note at the top of this file for why
		// this dialog is not DGLib.
		//
		// Heap note: window/control text is user32-managed (window
		// text store + the .res section) — the dialog open/close
		// path allocates and frees nothing on the CRT/tbbmalloc
		// pool. v1.0.9: EVERY conversion is stack-buffer based
		// (setField/getField below) and the config is the static,
		// pre-reserved main config — the dialog now performs ZERO
		// CRT-heap operations on the main thread (the v1.0.8
		// std::string temporaries — 9 per open + 9 per save — are
		// gone).

		// Max wide chars a control field can hold: the largest
		// pre-reserved field is the 4096-byte prompt; in the worst
		// case (ASCII) that is 4096 wide chars, and the multiline
		// prompt can double (every \n -> \r\n).
		enum { MAX_FIELD_W = 8192 };

		// WM_INITDIALOG: pre-reserved UTF-8 field -> control text.
		// Stack buffers only: zero CRT heap.
		void setField (HWND hDlg, int id, const std::string& field, bool multiline)
		{
			wchar_t w [MAX_FIELD_W + 2];
			int n = MultiByteToWideChar (CP_UTF8, 0, field.c_str (),
			                             (int) field.size (), w, MAX_FIELD_W);
			if (n < 0)
				n = 0;
			if (multiline && n > 0)
			{
				int m = 0;
				for (int i = 0; i < n; ++i)
				{
					if (w [i] == L'\n' && m + 2 <= MAX_FIELD_W)
					{
						w [m++] = L'\r';
						w [m++] = L'\n';
					}
					else if (m < MAX_FIELD_W)
						w [m++] = w [i];
				}
				n = m;
			}
			w [n] = 0;
			SetDlgItemTextW (hDlg, id, w);
		}

		// IDOK: control text -> pre-reserved UTF-8 field, written IN
		// PLACE (resize(n<=capacity) + memcpy: no allocation and no
		// free). Long input is truncated to the field's cap in a
		// heap-free binary search.
		void getField (HWND hDlg, int id, std::string& field, int cap)
		{
			HWND c = GetDlgItem (hDlg, id);
			if (!c)
			{
				field.resize (0);
				return;
			}
			wchar_t w [MAX_FIELD_W + 2];
			int wn = GetWindowTextW (c, w, MAX_FIELD_W);
			if (wn < 0)
				wn = 0;
			w [wn] = 0;
			// Collapse \r\n -> \n in place.
			int m = 0;
			for (int i = 0; i < wn; ++i)
				if (w [i] != L'\r')
					w [m++] = w [i];
			w [m] = 0;
			if (m == 0)
			{
				field.resize (0);
				return;
			}
			char buf [4096 + 8]; // covers the largest cap (4096)
			int n = WideCharToMultiByte (CP_UTF8, 0, w, m, nullptr, 0,
			                             nullptr, nullptr);
			if (n <= 0)
			{
				field.resize (0);
				return;
			}
			if (n > cap)
			{
				// Longest prefix whose UTF-8 fits cap bytes.
				int lo = 0, hi = m;
				while (lo < hi)
				{
					int mid = (lo + hi + 1) / 2;
					int nb = WideCharToMultiByte (CP_UTF8, 0, w, mid,
					                              nullptr, 0, nullptr, nullptr);
					if (nb > 0 && nb <= cap)
						lo = mid;
					else
						hi = mid - 1;
				}
				n = WideCharToMultiByte (CP_UTF8, 0, w, lo, buf, cap,
				                         nullptr, nullptr);
			}
			else
			{
				n = WideCharToMultiByte (CP_UTF8, 0, w, m, buf, cap,
				                         nullptr, nullptr);
			}
			if (n <= 0)
			{
				field.resize (0);
				return;
			}
			field.resize ((size_t) n); // n <= cap <= reserved capacity
			memcpy (&field [0], buf, (size_t) n);
		}

		// (defined below; used from the DlgProc before its definition)
		void alert (const char* utf8Message);

		// Copy a pasted picture next to AI Render.json and keep only
		// the filename in the config. A folder path uses the first
		// JPEG, PNG or WebP in that folder. No file window is opened.
		bool storeAnchorFile (HWND hDlg, AIConfig& cfg, char* err, int errCap)
		{
			if (err && errCap > 0)
				err[0] = 0;
			wchar_t src [MAX_PATH];
			src[0] = 0;
			GetDlgItemTextW (hDlg, ID_SET_ANCHOR, src, MAX_PATH);
			wchar_t* s = src;
			while (*s == L' ' || *s == L'\t' || *s == L'"')
				++s;
			size_t len = wcslen (s);
			while (len > 0 && (s[len - 1] == L' ' || s[len - 1] == L'\t' || s[len - 1] == L'"'))
				s[--len] = 0;
			if (s != src)
				memmove (src, s, (len + 1) * sizeof (wchar_t));
			if (src[0] == 0)
			{
				cfg.anchorFile.resize (0);
				if (cfg.useAnchor)
				{
					if (err && errCap > 0)
						snprintf (err, errCap, "Tick Include the style reference image only after you paste a picture path.");
					return false;
				}
				return true;
			}

			const DWORD attr = GetFileAttributesW (src);
			if (attr == INVALID_FILE_ATTRIBUTES)
			{
				bool hasSlash = false;
				for (wchar_t* q = src; *q; ++q)
					if (*q == L'\\' || *q == L'/')
						hasSlash = true;
				if (hasSlash)
				{
					if (err && errCap > 0)
						snprintf (err, errCap, "That path could not be found. Paste the full path to a JPEG, PNG or WebP, or to a folder that contains one.");
					return false;
				}
			}
			else if (attr & FILE_ATTRIBUTE_DIRECTORY)
			{
				wchar_t found [MAX_PATH];
				found[0] = 0;
				const wchar_t* preferred [4] = { L"anchor.jpg", L"anchor.jpeg", L"anchor.png", L"anchor.webp" };
				for (int i = 0; i < 4 && found[0] == 0; ++i)
				{
					wchar_t tryPath [MAX_PATH];
					if (swprintf (tryPath, MAX_PATH, L"%s\\%s", src, preferred[i]) > 0 &&
					    GetFileAttributesW (tryPath) != INVALID_FILE_ATTRIBUTES)
						wcscpy_s (found, tryPath);
				}
				if (found[0] == 0)
				{
					wchar_t pattern [MAX_PATH];
					if (swprintf (pattern, MAX_PATH, L"%s\\*", src) > 0)
					{
						WIN32_FIND_DATAW fd;
						HANDLE h = FindFirstFileW (pattern, &fd);
						if (h != INVALID_HANDLE_VALUE)
						{
							do
							{
								if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
									continue;
								const wchar_t* dot = wcsrchr (fd.cFileName, L'.');
								if (!dot)
									continue;
								if (_wcsicmp (dot, L".jpg") != 0 && _wcsicmp (dot, L".jpeg") != 0 &&
								    _wcsicmp (dot, L".png") != 0 && _wcsicmp (dot, L".webp") != 0)
									continue;
								if (swprintf (found, MAX_PATH, L"%s\\%s", src, fd.cFileName) < 0)
									found[0] = 0;
								break;
							}
							while (FindNextFileW (h, &fd));
							FindClose (h);
						}
					}
				}
				if (found[0] == 0)
				{
					if (err && errCap > 0)
						snprintf (err, errCap, "That folder has no JPEG, PNG or WebP.");
					return false;
				}
				wcscpy_s (src, found);
			}

			// Keep the picture's own filename. A pasted path is copied
			// beside AI Render.json under that name, and the field shows
			// the name (Single-storey-reference-image.jpg), never a
			// renamed anchor.jpg and never the full folder path.
			const wchar_t* base = src;
			for (const wchar_t* q = src; *q; ++q)
				if (*q == L'\\' || *q == L'/')
					base = q + 1;
			if (base[0] == 0 || wcscmp (base, L".") == 0 || wcscmp (base, L"..") == 0)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "That path has no file name. Paste the picture itself, or a folder that contains one.");
				return false;
			}
			for (const wchar_t* q = base; *q; ++q)
			{
				if (*q == L':' || *q == L'*' || *q == L'?' || *q == L'"' ||
				    *q == L'<' || *q == L'>' || *q == L'|')
				{
					if (err && errCap > 0)
						snprintf (err, errCap, "The style reference image name has a character that cannot be saved.");
					return false;
				}
			}

			const wchar_t* dot = wcsrchr (base, L'.');
			if (!dot || (_wcsicmp (dot, L".jpg") != 0 && _wcsicmp (dot, L".jpeg") != 0 &&
			             _wcsicmp (dot, L".png") != 0 && _wcsicmp (dot, L".webp") != 0))
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "The style reference image must be a JPEG, PNG or WebP.");
				return false;
			}

			wchar_t dest [MAX_PATH];
			if (swprintf (dest, MAX_PATH, L"%s\\%s", cfg.folder.c_str (), base) < 0)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "The style reference image path is too long.");
				return false;
			}

			const bool pastedPath = (base != src);
			if (pastedPath)
			{
				if (_wcsicmp (src, dest) != 0 && !CopyFileW (src, dest, FALSE))
				{
					if (err && errCap > 0)
						snprintf (err, errCap, "Could not copy the style reference image (error %lu).",
						          (unsigned long) GetLastError ());
					return false;
				}
				wchar_t oldName [256];
				oldName[0] = 0;
				if (!cfg.anchorFile.empty () &&
				    MultiByteToWideChar (CP_UTF8, 0, cfg.anchorFile.c_str (), -1, oldName, 256) > 0 &&
				    wcschr (oldName, L'\\') == nullptr && wcschr (oldName, L'/') == nullptr &&
				    _wcsicmp (oldName, base) != 0)
				{
					wchar_t oldPath [MAX_PATH];
					if (swprintf (oldPath, MAX_PATH, L"%s\\%s", cfg.folder.c_str (), oldName) > 0 &&
					    _wcsicmp (oldPath, dest) != 0)
						DeleteFileW (oldPath);
				}
			}
			else if (GetFileAttributesW (dest) == INVALID_FILE_ATTRIBUTES)
			{
				if (cfg.useAnchor)
				{
					if (err && errCap > 0)
						snprintf (err, errCap, "The saved style reference image is missing. Paste the path again.");
					return false;
				}
				cfg.anchorFile.resize (0);
				return true;
			}

			char stored [AIConfig::CapAnchor];
			const int n = WideCharToMultiByte (CP_UTF8, 0, base, -1, stored, (int) sizeof stored, nullptr, nullptr);
			if (n <= 1 || n > AIConfig::CapAnchor)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "The style reference image name is too long.");
				return false;
			}
			cfg.anchorFile.resize ((size_t) n - 1);
			memcpy (cfg.anchorFile.data (), stored, (size_t) n - 1);
			return true;
		}

		static INT_PTR CALLBACK SettingsDlgProc (HWND hDlg, UINT msg, WPARAM wp,
		                                          LPARAM lp)
		{
			(void) lp;
			switch (msg)
			{
				case WM_INITDIALOG:
				{
					// v1.0.9: the config is the STATIC main config —
					// no pointer is passed in (lpInitParam unused).
					// All conversions are stack-based (setField).
					const AIConfig& cfg = AIConfig::MainConfig ();
					setField (hDlg, ID_SET_KEY, cfg.openaiKey, false);
					setField (hDlg, ID_SET_MODEL, cfg.model, false);
					setField (hDlg, ID_SET_SIZE, cfg.sizeQuality, false);
					setField (hDlg, ID_SET_PROMPT, cfg.prompt, true);
					setField (hDlg, ID_SET_NEGATIVE, cfg.negative, false);
					setField (hDlg, ID_SET_ANCHOR, cfg.anchorFile, false);
					// Show the start of a long key. SetDlgItemText leaves
					// the caret at the end, so the box looked truncated.
					SendDlgItemMessageW (hDlg, ID_SET_KEY, EM_SETSEL, 0, 0);
					// CheckDlgButton sets the tick. SetDlgItemInt only wrote
					// "0" into the caption, so the boxes never stayed ticked
					// and the 3D window was not sent.
					CheckDlgButton (hDlg, ID_SET_COPEN, cfg.openResult ? BST_CHECKED : BST_UNCHECKED);
					CheckDlgButton (hDlg, ID_SET_CANCHOR, cfg.useAnchor ? BST_CHECKED : BST_UNCHECKED);
					CheckDlgButton (hDlg, ID_SET_CPLAN, cfg.saveWithPlan ? BST_CHECKED : BST_UNCHECKED);
					CheckDlgButton (hDlg, ID_SET_CCOPY, cfg.saveCapture ? BST_CHECKED : BST_UNCHECKED);
					CheckDlgButton (hDlg, ID_SET_CLOG, cfg.enableDebugLog ? BST_CHECKED : BST_UNCHECKED);
					return TRUE;
				}
				case WM_COMMAND:
				{
					// Cancel and ESC must close with no save. The dialog
					// manager does not do that on its own, which is why
					// Cancel used to sit there and do nothing.
					if (LOWORD (wp) == IDCANCEL)
					{
						EndDialog (hDlg, IDCANCEL);
						return TRUE;
					}
					if (HIWORD (wp) == BN_CLICKED && LOWORD (wp) == IDOK)
					{
						// v1.0.9: in-place writes into the static
						// main config (getField: stack buffers +
						// resize<=capacity: zero CRT heap), then the
						// zero-heap flat save. Stability and custom
						// fields stay as loaded; those controls are
						// commented out of the dialog.
						AIConfig& cfg = AIConfig::MainConfig ();
						getField (hDlg, ID_SET_KEY, cfg.openaiKey, AIConfig::CapKey);
						getField (hDlg, ID_SET_MODEL, cfg.model, AIConfig::CapModel);
						getField (hDlg, ID_SET_SIZE, cfg.sizeQuality, AIConfig::CapSize);
						getField (hDlg, ID_SET_PROMPT, cfg.prompt, AIConfig::CapPrompt);
						getField (hDlg, ID_SET_NEGATIVE, cfg.negative, AIConfig::CapNegative);
						cfg.useRef = true;
						cfg.autoRender = false;
						cfg.openResult = (IsDlgButtonChecked (hDlg, ID_SET_COPEN) == BST_CHECKED);
						cfg.useAnchor = (IsDlgButtonChecked (hDlg, ID_SET_CANCHOR) == BST_CHECKED);
						cfg.saveWithPlan = (IsDlgButtonChecked (hDlg, ID_SET_CPLAN) == BST_CHECKED);
						cfg.saveCapture = (IsDlgButtonChecked (hDlg, ID_SET_CCOPY) == BST_CHECKED);
						cfg.enableDebugLog = (IsDlgButtonChecked (hDlg, ID_SET_CLOG) == BST_CHECKED);
						SetDebugLogging (cfg.enableDebugLog);
						char aerr [256];
						if (!storeAnchorFile (hDlg, cfg, aerr, (int) sizeof aerr))
						{
							alert (aerr[0] ? aerr : "Could not store the style reference image.");
							return TRUE;
						}
						cfg.computeProvider ();

						char serr [256];
						if (!AIConfig::MainConfigSave (serr, (int) sizeof serr))
						{
							// Keep the dialog open so the user can
							// retry without losing the edits.
							char mbuf [600];
							snprintf (mbuf, sizeof mbuf,
							         "Could not save AI Render.json:\n\n%.200s\n\nSettings were NOT saved.",
							         serr);
							alert (mbuf);
							return FALSE;
						}
						GHAIRender::AppendLogLine ("settings saved via settings dialog");
						EndDialog (hDlg, IDOK);
						return TRUE;
					}
					return FALSE;
				}
				case WM_CLOSE:
					// X caption button: plain close, no save (the
					// dialog manager's default is the same; explicit
					// for clarity).
					EndDialog (hDlg, IDCANCEL);
					return FALSE;
			}
			return FALSE;
		}

		void alert (const char* utf8Message)
		{
			// v1.0.6: native alert — the DGLib DGAlert on this path
			// freed the item strings on close (see ShowAlertNative).
			GHAIRender::ShowAlertNative (utf8Message);
		}

		// ---------------- worker -> UI signal window ----------------
		//
		// DG_MSG_NULL is NOT delivered periodically by AC 28's modal
		// loop: with only DGEnableMessage (the v1.0.2 fix, copied from
		// the DevKit DG_Test sample) the status text still froze on
		// "Starting..." while the job finished (2026-11-02). The
		// reliable worker->UI channel is this message-only window on
		// the MAIN thread: the modal loop pumps this thread's message
		// queue, so a PostMessage from the worker is dispatched to our
		// wndproc while the progress dialog is open.

		// ---------------- progress prompt (custom Win32 window) ------
		//
		// v1.0.4: the progress prompt is NO LONGER a DGLib dialog.
		// DGLib stores item text as GS::UniString (CRT-heap = the
		// corrupted tbbmalloc pool in this process) and frees it when
		// the dialog is destroyed; the 2026-11-02 19:47 crash (AV in
		// ArchiCAD.exe, phase manual:done, exactly when the prompt
		// closed) landed in ArchiCAD's own string-free code on that
		// close path. This custom window uses only user32-managed
		// text (window captions, static/button text — NOT the
		// corrupted CRT/tbbmalloc pool) and its close path frees
		// nothing we own. The worker->UI channel (the message-only
		// signal window + UiPostJobState) is unchanged: the nested
		// message loop in RunProgressModal pumps this thread's queue,
		// exactly as DGModalDialog did, so worker PostMessages are
		// still dispatched while the prompt is open.

		std::atomic<HWND> g_signalHwnd { nullptr };
		std::atomic<bool> g_autoCloseArmed { false };
		int g_lastProgressState = -1;               // main thread only

		HWND g_progressHwnd = nullptr;              // main thread only
		HWND g_progressStatusHwnd = nullptr;        // main thread only
		RenderJob* g_progressJob = nullptr;         // main thread only
		volatile BOOL g_progressClose = FALSE;      // main thread only
		static bool g_progressClassReady = false;   // main thread only

		const UINT WM_GH_STATE = WM_APP + 1;
		const UINT TIMER_AUTOCLOSE = 1;
		const int PROGRESS_ID_CANCEL = 1;

		const char* stateText (int st)
		{
			// String literals only: zero heap traffic per update.
			switch (st)
			{
				case RenderJob::Queued: return "Waiting...";
				case RenderJob::Capturing: return "Capturing 3D view...";
				case RenderJob::Calling: return "Calling AI service - this can take a minute...";
				case RenderJob::Saving: return "Saving image...";
				case RenderJob::Done: return "Done - image saved to the output folder.";
				case RenderJob::Failed: return "Failed - an error dialog will follow.";
				case RenderJob::Cancelled: return "Cancelled - the service call finishes in the background.";
				default: return "";
			}
		}

		LRESULT CALLBACK ProgressWndProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
		{
			(void) lp;
			switch (msg)
			{
				case WM_COMMAND:
					if (HIWORD (wp) == BN_CLICKED && LOWORD (wp) == PROGRESS_ID_CANCEL)
					{
						RenderJob* job = (RenderJob*) GetWindowLongPtrW (h, GWLP_USERDATA);
						// Only request a cancel while the worker is still
						// running; closing on a final state is just a close.
						if (job && !RenderJob::isFinal (job->state.load ()))
							job->cancel.store (true);
						g_progressClose = TRUE;
					}
					return 0;
				case WM_TIMER:
					if (wp == TIMER_AUTOCLOSE)
					{
						KillTimer (h, wp);
						g_progressClose = TRUE; // auto-close after the final state
					}
					return 0;
				case WM_CLOSE:
					g_progressClose = TRUE;
					DestroyWindow (h);
					return 0;
				case WM_DESTROY:
					if (g_progressHwnd == h)
					{
						g_progressHwnd = nullptr;
						g_progressStatusHwnd = nullptr;
						g_progressJob = nullptr;
					}
					return 0;
			}
			return DefWindowProcW (h, msg, wp, lp);
		}

		// MAIN thread only. Zero-heap: the UTF-8 -> UTF-16 conversion
		// happens into a stack buffer; SetWindowTextW's own storage is
		// managed by user32 (off the corrupted CRT/tbbmalloc pool).
		void setProgressStatus (int st)
		{
			if (st == g_lastProgressState)
				return;
			const char* txt = stateText (st);
			if (!txt || !txt [0])
				return;
			g_lastProgressState = st;
			wchar_t wbuf [160];
			MultiByteToWideChar (CP_UTF8, 0, txt, -1, wbuf, 160);
			if (g_progressStatusHwnd)
				SetWindowTextW (g_progressStatusHwnd, wbuf);
			// v1.0.14: no auto-close timer armed here. The caller's bounded
			// pumping wait (AIRender StartManualRender) owns the window's
			// lifetime and closes it at teardown — arming a timer here would
			// race that teardown (the window could close while the worker's
			// final state is still being displayed).
			}

		LRESULT CALLBACK SignalWndProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
		{
			(void) lp;
			if (msg == WM_GH_STATE)
			{
				setProgressStatus ((int) wp);
				return 0;
			}
			// v1.0.11: hang-watchdog probe (AIGuard.cpp). Returning
			// the magic value tells the watchdog the main thread is
			// alive and in a message loop. Must do NOTHING else
			// (zero heap, zero side effects) — it runs with a foreign
			// thread blocked on the SendMessageTimeoutW call.
			if (msg == WM_GH_PROBE)
				return (LRESULT) WM_GH_PROBE_ANSWER;
			return DefWindowProcW (h, msg, wp, lp);
		}
	}

	void ShowSettingsDialog ()
	{
		// v1.0.9: zero-heap — the static, pre-reserved config + the
		// flat parser (no leaked config, no JSON tree, no string
		// temporaries on the main thread).
		char err [256];
		if (!AIConfig::MainConfigLoad (err, (int) sizeof err))
		{
			char mbuf [600];
			snprintf (mbuf, sizeof mbuf,
			         "Could not load AI Render config:\n\n%.200s", err);
			alert (mbuf);
			return;
		}

		SetPhase ("settings:modal");
		// While this modal loop is running, view events must not start
		// an auto render. The dialog pumps messages itself; a worker
		// started from inside that pump deadlocks ArchiCAD.
		SetSettingsModal (true);

		// Plain Win32 modal (template GHAI_SETTINGS in
		// SettingsDlg.rc). Blocks until closed. Saves happen ONLY
		// inside SettingsDlgProc on IDOK BN_CLICKED (OK / Enter);
		// X / ESC / Cancel close without saving. lpInitParam is
		// unused (the dialog works on the static main config).
		DialogBoxParamW (reinterpret_cast<HINSTANCE> (ACAPI_GetOwnResModule ()),
		                 GHAI_SETTINGS_DLG_NAME, nullptr, SettingsDlgProc, 0);

		SetSettingsModal (false);
		SetPhase ("settings:closed");
		AppendLogLine ("settings:closed");
	}

	void RunProgressModal (RenderJob* job)
	{
		if (!job)
			return;

		// v1.0.14: the progress window is created here and kept visible by the
		// caller's bounded PUMPING wait in AIRender::StartManualRender, which
		// runs its own PeekMessageW/DispatchMessageW loop until the job
		// reaches a final state (or a 120 s cap), then closes this window.
		//
		// This fixes the v1.0.13 regression. v1.0.13 made the window
		// fire-and-forget and StartManualRender returned to ArchiCAD's main
		// loop WHILE THE WORKER WAS STILL RUNNING, so the main thread pumped
		// ArchiCAD's own messages (the user's 2D edits, a Save) on top of a
		// live cross-thread job (worker holding the capture/result buffers
		// and driving UI PostMessages) — that overlap deadlocked the save
		// path 32 s after a render (2026-11-10 06:05:38, save-path stack,
		// Speckle absent). The older nested cv.wait_final (v1.0.12/13) had
		// the opposite failure: it blocked the main thread WITHOUT pumping
		// messages, so a Save could not complete and deadlocked.
		//
		// The window does NOT arm its 1.2 s auto-close timer here: the caller
		// keeps it visible for the whole render and closes it explicitly at
		// teardown, so it cannot linger or race the worker.
		if (!g_progressClassReady)
		{
			WNDCLASSEXW wc { 0 };
			wc.cbSize = sizeof (wc);
			wc.lpfnWndProc = ProgressWndProc;
			wc.hInstance = GetModuleHandleW (nullptr);
			wc.lpszClassName = L"GHAI_Progress";
			wc.hCursor = LoadCursorW (nullptr, IDC_ARROW);
			if (!RegisterClassExW (&wc))
				return; // degraded: the render still runs
			g_progressClassReady = true;
		}

		// A previous window may still be lingering (a prior render's teardown
		// raced it); close it so two prompts never coexist.
		if (g_progressHwnd)
			PostMessageW (g_progressHwnd, WM_CLOSE, 0, 0);

		const int W = 440, H = 110;
		const int x = (GetSystemMetrics (SM_XVIRTUALSCREEN) +
		               GetSystemMetrics (SM_CXVIRTUALSCREEN) - W) / 2;
		const int y = (GetSystemMetrics (SM_YVIRTUALSCREEN) +
		               GetSystemMetrics (SM_CYVIRTUALSCREEN) - H) / 2 - 60;

		HWND h = CreateWindowExW (WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"GHAI_Progress",
			L"GH AI Render", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
			x, y, W, H, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
		if (!h)
			return; // degraded (as above)

		g_progressHwnd = h;
		g_progressJob = job;
		g_lastProgressState = -1;
		g_autoCloseArmed = false;
		SetWindowLongPtrW (h, GWLP_USERDATA, (LONG_PTR) job);

		g_progressStatusHwnd = CreateWindowExW (0, L"STATIC", L"Waiting...",
			WS_CHILD | WS_VISIBLE | SS_LEFT, 14, 16, W - 28, 56, h,
			nullptr, GetModuleHandleW (nullptr), nullptr);
		CreateWindowExW (0, L"BUTTON", L"Cancel",
			WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, W - 98, H - 42, 80, 26, h,
			(HMENU) (INT_PTR) PROGRESS_ID_CANCEL, GetModuleHandleW (nullptr), nullptr);

		setProgressStatus (RenderJob::Queued);

		// No auto-close timer here (the v1.0.13 1.2 s / 15 min timers are
		// gone): the caller's pumping loop owns the window's lifetime and
		// closes it at teardown. See the v1.0.14 note above.
	}

	void EnsureUiSignalWindow ()
	{
		if (g_signalHwnd.load ())
			return;
		WNDCLASSEXW wc { 0 };
		wc.cbSize = sizeof (wc);
		wc.lpfnWndProc = SignalWndProc;
		wc.hInstance = GetModuleHandleW (nullptr);
		wc.lpszClassName = L"GHAI_SignalWnd";
		if (!RegisterClassExW (&wc))
			return; // degraded: no worker->UI push channel
		HWND h = CreateWindowExW (0, L"GHAI_SignalWnd", L"GH AI Render UI signal", 0,
		                         0, 0, 0, 0, HWND_MESSAGE, nullptr,
		                         GetModuleHandleW (nullptr), nullptr);
		g_signalHwnd.store (h);
	}

	HWND GetUiSignalWindow ()
	{
		return g_signalHwnd.load ();
	}

	void UiPostJobState (int state)
	{
		HWND h = g_signalHwnd.load ();
		if (h)
			PostMessageW (h, WM_GH_STATE, (WPARAM) state, 0);
	}

	void ShowAlertNative (const char* utf8)
	{
		// Zero-heap: the message converts into a STACK buffer;
		// MessageBoxW copies it into user32's own heap (NOT the
		// corrupted CRT/tbbmalloc pool) and frees nothing we own.
		if (!utf8)
			return;
		wchar_t wmsg [2048];
		int n = MultiByteToWideChar (CP_UTF8, 0, utf8, -1, wmsg, 2048);
		if (n <= 0)
			return;
		wchar_t wtitle [64];
		MultiByteToWideChar (CP_UTF8, 0, "GH AI Render", -1, wtitle, 64);
		MessageBoxW (nullptr, wmsg, wtitle, MB_OK | MB_ICONWARNING);
	}
}
