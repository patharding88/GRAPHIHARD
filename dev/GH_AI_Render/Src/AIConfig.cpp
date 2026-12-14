//
// GH AI Render — configuration implementation
//
// The config file is "AI Render.json" in the add-on's own folder
// (<ArchiCAD>\Add-Ons\Local\GH AI Render\). If that folder is not
// writable (installed under Program Files without admin rights) the
// file falls back to %APPDATA%\GraphiHard\GH AI Render\.
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AIConfig.hpp"
#include "AIJson.hpp"
#include "AICrash.hpp"
#include "HeapGuard.hpp"

#include <windows.h>
#include <shlobj.h>
#include <string>
#include <cstring>
#include <cwchar>
#include <cstdio>

namespace GHAIRender
{
	std::wstring U8ToW (const std::string& s)
	{
		if (s.empty ())
			return L"";
		int n = MultiByteToWideChar (CP_UTF8, 0, s.c_str (), (int) s.size (), nullptr, 0);
		std::wstring w (n, L'\0');
		if (n > 0)
			MultiByteToWideChar (CP_UTF8, 0, s.c_str (), (int) s.size (), &w[0], n);
		return w;
	}

	std::string WToU8 (const std::wstring& w)
	{
		if (w.empty ())
			return "";
		int n = WideCharToMultiByte (CP_UTF8, 0, w.c_str (), (int) w.size (), nullptr, 0, nullptr, nullptr);
		std::string s (n, '\0');
		if (n > 0)
			WideCharToMultiByte (CP_UTF8, 0, w.c_str (), (int) w.size (), &s[0], n, nullptr, nullptr);
		return s;
	}

	namespace
	{
		// Set by AddOnMain DllMain — the add-on's module handle
		HMODULE g_ownModule = nullptr;

		bool folderWritable (const std::wstring& folder)
		{
			// v1.0.5 heap guard: LEAKED probe path (runs on the main thread
			// at every config load).
			std::wstring* probe = Leak<std::wstring> ();
			if (!probe)
				return false;
			probe->reserve (folder.size () + 16); // ONE allocation
			*probe = folder; // fits the reserved capacity — no reallocation
			*probe += L"\\.ghwrite_test";
			HANDLE h = CreateFileW (probe->c_str (), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
			{
				// folder may not exist yet
				if (GetLastError () == ERROR_PATH_NOT_FOUND || GetLastError () == ERROR_FILE_NOT_FOUND)
					return false;
				return false;
			}
			CloseHandle (h);
			DeleteFileW (probe->c_str ());
			return true;
		}

		bool ensureDir (const std::wstring& path, std::string* err)
		{
			if (GetFileAttributesW (path.c_str ()) != INVALID_FILE_ATTRIBUTES)
				return true;
			// create parents one level at a time
			std::wstring cur;
			cur.reserve (path.size ()); // v1.0.5 heap guard: no per-char reallocation frees
			for (size_t i = 0; i < path.size (); ++i)
			{
				cur += path[i];
				if (path[i] == '\\' && i + 1 < path.size ())
				{
					if (GetFileAttributesW (cur.c_str ()) == INVALID_FILE_ATTRIBUTES)
					{
						if (!CreateDirectoryW (cur.c_str (), nullptr) && GetLastError () != ERROR_ALREADY_EXISTS)
						{
							if (err)
								*err = "cannot create folder: " + WToU8 (cur);
							return false;
						}
					}
				}
			}
			if (GetFileAttributesW (path.c_str ()) == INVALID_FILE_ATTRIBUTES)
			{
				if (!CreateDirectoryW (path.c_str (), nullptr) && GetLastError () != ERROR_ALREADY_EXISTS)
				{
					if (err)
						*err = "cannot create folder: " + WToU8 (path);
					return false;
				}
			}
			return true;
		}

		void writeTextFile (const std::wstring& path, const std::string& utf8, std::string* err)
		{
			HANDLE h = CreateFileW (path.c_str (), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
			{
				if (err)
					*err = "cannot write " + WToU8 (path) + " (error " + std::to_string (GetLastError ()) + ")";
				return;
			}
			DWORD written = 0;
			if (utf8.empty () || !WriteFile (h, utf8.data (), (DWORD) utf8.size (), &written, nullptr))
			{
				if (err)
					*err = "write failed for " + WToU8 (path);
			}
			CloseHandle (h);
		}

		bool readTextFile (const std::wstring& path, std::string& out, std::string* err)
		{
			HANDLE h = CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
			{
				DWORD e = GetLastError ();
				if (err && e != ERROR_FILE_NOT_FOUND)
					*err = "cannot read " + WToU8 (path) + " (error " + std::to_string (e) + ")";
				return false;
			}
			LARGE_INTEGER sz;
			GetFileSizeEx (h, &sz);
			CloseHandle (h);
			if (sz.QuadPart <= 0 || sz.QuadPart > 16 * 1024 * 1024)
				return false;
			// v1.0.5 heap guard: LEAKED read buffer (runs on the main thread
			// at every config load).
			std::vector<char>* buf = Leak<std::vector<char>> ();
			if (!buf)
				return false;
			buf->resize ((size_t) sz.QuadPart);
			HANDLE h2 = CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h2 == INVALID_HANDLE_VALUE)
				return false;
			DWORD rd = 0;
			bool ok = ReadFile (h2, buf->data (), (DWORD) buf->size (), &rd, nullptr) && rd == buf->size ();
			CloseHandle (h2);
			if (!ok)
			{
				if (err)
					*err = "read failed for " + WToU8 (path);
				return false;
			}
			out.assign (buf->data (), buf->size ());
			// strip UTF-8 BOM if present
			if (out.size () >= 3 && (unsigned char) out[0] == 0xEF && (unsigned char) out[1] == 0xBB && (unsigned char) out[2] == 0xBF)
				out.erase (0, 3);
			return true;
		}
	}

	AIConfig::AIConfig ()
	{
		// v1.0.9: pre-reserve every string field ONCE (at
		// construction) so that later in-place assignments always fit
		// the reserved capacity and reallocate nothing. The main
		// thread (static main config) therefore performs no
		// CRT-heap operation after process load. Worker-thread copies
		// pay the same one-time cost on their own (guarded) threads.
		folder.reserve (CapFolder);
		openaiKey.reserve (CapKey);
		model.reserve (CapModel);
		sizeQuality.reserve (CapSize);
		stabilityKey.reserve (CapStabKey);
		endpoint.reserve (CapEndpoint);
		customKey.reserve (CapCKey);
		prompt.reserve (CapPrompt);
		negative.reserve (CapNegative);
		outDir.reserve (CapOutDir);
		anchorFile.reserve (CapAnchor);
	}

	void AIConfig::computeProvider ()
	{
		if (!openaiKey.empty ())
			provider = ProviderOpenAI;
		else if (!stabilityKey.empty ())
			provider = ProviderStability;
		else if (!endpoint.empty ())
			provider = ProviderCustom;
		else
			provider = ProviderNone;
	}

	const char* AIConfig::providerName () const
	{
		switch (provider)
		{
			case ProviderOpenAI: return "OpenAI / ChatGPT";
			case ProviderStability: return "Stability AI";
			case ProviderCustom: return "Custom endpoint";
			default: return "none";
		}
	}

	std::wstring AIConfig::resolveFolder (std::string* errUtf8)
	{
		std::wstring folder;
		// 1) the add-on's own folder
		if (g_ownModule)
		{
			wchar_t path[MAX_PATH];
			DWORD n = GetModuleFileNameW (g_ownModule, path, MAX_PATH);
			if (n > 0 && n < MAX_PATH)
			{
				// v1.0.5 heap guard: LEAKED module path (runs on the main
				// thread at every config load).
				std::wstring* p = Leak<std::wstring> ();
				if (p)
				{
					*p = path;
					p->resize (n);
					size_t slash = p->find_last_of (L'\\');
					if (slash != std::wstring::npos)
						folder = p->substr (0, slash);
				}
			}
		}
		if (!folder.empty () && folderWritable (folder))
			return folder;

		// 2) %APPDATA%\GraphiHard\GH AI Render
		wchar_t appdata[MAX_PATH];
		if (SUCCEEDED (SHGetFolderPathW (nullptr, CSIDL_APPDATA, nullptr, 0, appdata)))
		{
			std::wstring f = std::wstring (appdata) + L"\\GraphiHard\\GH AI Render";
			std::string e;
			if (ensureDir (f, &e))
				return f;
		}

		// 3) last resort: the add-on folder even if not writable (save will fail clearly)
		if (!folder.empty ())
			return folder;

		if (errUtf8)
			*errUtf8 = "no writable folder found for AI Render.json";
		return L"";
	}

	std::wstring AIConfig::outputDirPath (bool create) const
	{
		// v1.0.9: the sanitization/build now happens in BuildOutputDir
		// (stack buffers, zero heap); this wrapper only parks the
		// result in a leaked wstring (WORKER thread — the manual
		// main-thread paths use BuildOutputDir directly).
		std::wstring* full = Leak<std::wstring> ();
		if (!full)
			return L"";
		wchar_t buf [MAX_PATH + 128];
		if (!BuildOutputDir (*this, buf, (int) (sizeof buf / 2), create))
			return L"";
		*full = buf;
		return *full;
	}

	bool AIConfig::save (const AIConfig& cfg, std::string* err)
	{
		AIJson::Value root;
		root.type = AIJson::Value::Object;
		auto putStr = [&root] (const char* key, const std::string& v)
		{
			AIJson::Value vv;
			vv.type = AIJson::Value::String;
			vv.str = v;
			root.obj.push_back (std::make_pair (key, vv));
		};
		auto putBool = [&root] (const char* key, bool v)
		{
			AIJson::Value vv;
			vv.type = AIJson::Value::Bool;
			vv.boolean = v;
			root.obj.push_back (std::make_pair (key, vv));
		};

		putStr ("provider", cfg.providerName ());
		putStr ("openai_key", cfg.openaiKey);
		putStr ("openai_model", cfg.model);
		putStr ("size_quality", cfg.sizeQuality);
		putStr ("stability_key", cfg.stabilityKey);
		putStr ("custom_endpoint", cfg.endpoint);
		putStr ("custom_key", cfg.customKey);
		putStr ("prompt", cfg.prompt);
		putStr ("negative_prompt", cfg.negative);
		putStr ("output_folder", cfg.outDir);
		putBool ("use_reference_image", cfg.useRef);
		putBool ("auto_render", cfg.autoRender);
		putBool ("open_result", cfg.openResult);
		putBool ("use_anchor_image", cfg.useAnchor);
		putStr ("anchor_image", cfg.anchorFile);
		putBool ("save_beside_plan", cfg.saveWithPlan);
		putBool ("save_3d_copy", cfg.saveCapture);
		putBool ("enable_debug_log", cfg.enableDebugLog);

		// AIJson::Value::dump() already emits the outer braces — wrapping
		// the result in "{...}" produced "{{ ... }}" and corrupted the file
		// on every save (the add-on then "repaired" it with defaults,
		// wiping the user's API key).
		std::string text = root.dump (1) + "\n";
		writeTextFile (cfg.jsonPath (), text, err);
		return err == nullptr || err->empty ();
	}

	bool AIConfig::load (AIConfig& out, std::string* err)
	{
		out = AIConfig ();
		// gpt-image-1 is no longer served by the API - use the current
		// generation model (gpt-image-1.5 / gpt-image-2.5-flare also work).
		out.model = "gpt-image-2.5-sunburst";
		out.sizeQuality = "1536x1024, high";
		out.prompt = "High quality photorealistic architectural rendering of the building shown in the view. "
		             "Natural daylight, realistic materials and proportions, professional architectural photography, "
		             "Australian treeline backplate, high detail, 4k.";
		out.negative = "Letterboxes, Numbers, text, Mountains, tiled roof.";
		out.outDir = "output";
		out.useRef = true;
		out.autoRender = false;
		out.openResult = true;
		out.useAnchor = false;
		out.anchorFile.clear ();
		out.saveWithPlan = true;
		out.saveCapture = false;
		out.enableDebugLog = false;

		// v1.0.5 heap guard: LEAKED — load() runs on the main thread at
		// every manual render AND on every auto-render view event. The
		// file text buffer and the parsed config tree are never freed.
		std::string* folderErr = Leak<std::string> ();
		if (!folderErr)
			return false;
		out.folder = resolveFolder (folderErr);
		if (out.folder.empty ())
		{
			if (err)
				*err = *folderErr;
			return false;
		}

		std::string* text = Leak<std::string> ();
		std::string* rerr = Leak<std::string> ();
		if (!text || !rerr)
			return false;
		if (readTextFile (out.jsonPath (), *text, rerr))
		{
			AIJson::Value* root = Leak<AIJson::Value> ();
			std::string* perr = Leak<std::string> ();
			if (!root || !perr)
				return false;
			if (!AIJson::Value::parse (*text, *root, perr))
			{
				// Corrupt file (e.g. written by an older buggy build).
				// Keep it as .bak so the user's data is not lost, then
				// re-create the file with defaults. We still return true
				// so the settings dialog can open and the user can type
				// their API key again.
				// v1.0.5 heap guard: LEAKED path temporaries.
				std::wstring* jp = Leak<std::wstring> ();
				std::wstring* jb = Leak<std::wstring> ();
				if (jp && jb)
				{
					*jp = out.jsonPath ();
					jb->reserve (jp->size () + 5);
					*jb = *jp;
					*jb += L".bak";
					MoveFileW (jp->c_str (), jb->c_str ());
				}
				if (err)
					*err = "AI Render.json was not valid JSON (" + *perr +
						"). The corrupt file was moved to AI Render.json.bak and the config "
						"was re-created with defaults — please enter your API key again in Settings.";
				out.computeProvider ();
				save (out, nullptr);
				return true;
			}
			if (root->type == AIJson::Value::Object)
			{
				if (root->find ("openai_key")) out.openaiKey = root->find ("openai_key")->getString ();
				if (root->find ("openai_model")) out.model = root->find ("openai_model")->getString ();
				if (root->find ("size_quality")) out.sizeQuality = root->find ("size_quality")->getString ();
				if (root->find ("stability_key")) out.stabilityKey = root->find ("stability_key")->getString ();
				if (root->find ("custom_endpoint")) out.endpoint = root->find ("custom_endpoint")->getString ();
				if (root->find ("custom_key")) out.customKey = root->find ("custom_key")->getString ();
				if (root->find ("prompt")) out.prompt = root->find ("prompt")->getString ();
				if (root->find ("negative_prompt")) out.negative = root->find ("negative_prompt")->getString ();
				if (root->find ("output_folder")) out.outDir = root->find ("output_folder")->getString ();
				if (root->find ("use_reference_image")) out.useRef = root->find ("use_reference_image")->getBool (true);
				if (root->find ("auto_render")) out.autoRender = root->find ("auto_render")->getBool (false);
				if (root->find ("open_result")) out.openResult = root->find ("open_result")->getBool (false);
				if (root->find ("use_anchor_image")) out.useAnchor = root->find ("use_anchor_image")->getBool (false);
				if (root->find ("anchor_image")) out.anchorFile = root->find ("anchor_image")->getString ();
				if (root->find ("save_beside_plan")) out.saveWithPlan = root->find ("save_beside_plan")->getBool (false);
				if (root->find ("save_3d_copy")) out.saveCapture = root->find ("save_3d_copy")->getBool (false);
				if (root->find ("enable_debug_log")) out.enableDebugLog = root->find ("enable_debug_log")->getBool (false);
				else if (root->find ("disable_debug_log")) out.enableDebugLog = !root->find ("disable_debug_log")->getBool (true);
				out.useRef = true;
			}
		}
		else if (err && !rerr->empty ())
		{
			*err = *rerr;
			return false;
		}
		else
		{
			// no file yet — write the default config so it exists in the add-on folder
			save (out, nullptr);
		}

		// sanity defaults
		if (out.model.empty ())
			out.model = "gpt-image-2.5-sunburst";
		if (out.sizeQuality.empty ())
			out.sizeQuality = "1536x1024, high";
		if (out.prompt.empty ())
			out.prompt = "High quality photorealistic architectural rendering of the building shown in the view. "
			             "Natural daylight, realistic materials and proportions, professional architectural photography, "
			             "Australian treeline backplate, high detail, 4k.";

		out.useRef = true;
		out.computeProvider ();
		SetDebugLogging (out.enableDebugLog);
		return true;
	}

	// =================================================================
	// v1.0.9: main-thread zero-heap config access
	// =================================================================
	// The process-wide CRT allocator is tbbmalloc's GLOBAL pool, and
	// that pool is corrupted in ArchiCAD 28 (observed since 2026-10-28:
	// fresh-thread first allocation AVs; free-list nodes hold UTF-16
	// garbage). A fault on a WORKER thread crashes the process (dump
	// written, contained). A fault on the MAIN thread is swallowed by
	// ArchiCAD's own SEH and the process HANGS — the v1.0.4–v1.0.8
	// freeze class. The v1.0.5 "Leak" policy removed the main thread's
	// frees but not its allocations, and both directions walk the
	// corrupted free list: every settings session still did ~150
	// main-thread pool operations (leaked config + JSON parse tree +
	// string temporaries) and every auto-render event ~50 (a full
	// config load per 10 s).
	//
	// v1.0.9 policy: the main thread performs NO CRT-heap operation —
	// no allocation AND no free. This section implements the config
	// load/save for the main thread with:
	//   - one static AIConfig whose fields are pre-reserved (the
	//     constructor), so every later write is in place;
	//   - one static read buffer and one static save buffer;
	//   - a FLAT JSON parser (no tree, no std::string temporaries) —
	//     the config is a flat object of strings and bools;
	//   - stack buffers for every path and conversion.
	// The worker keeps the old heap-using load/save (its faults are
	// SEH-guarded and the thread parks, so a worker fault degrades to
	// a crash dump, never a hang).
	// =================================================================

	namespace
	{
		// The main-thread config instance. Static storage: its fields'
		// reserved buffers are allocated ONCE at process load (the same
		// category as ArchiCAD's own statics) and never touched again.
		static AIConfig g_mainCfg;

		// Folder resolution probes the disk (write test + dir creation);
		// the folder cannot change at runtime, so resolve ONCE per
		// process (MainConfigLoad runs on every navigator view event,
		// 10 s debounce — a per-call disk probe would be needless I/O).
		static bool g_mainCfgFolderResolved = false;

		// File read buffer (main thread only; 48 KB covers the
		// pre-reserved field caps plus JSON overhead).
		static char g_cfgReadBuf [49152];

		// Save buffer (main thread only; worst case = every field
		// fully escaped, ~2x the field caps + overhead).
		static char g_cfgSaveBuf [131072];

		// Probe the folder with a throwaway file (stack path).
		bool folderWritableStack (const wchar_t* folder)
		{
			wchar_t probe [MAX_PATH + 32];
			int n = swprintf (probe, (int) (sizeof probe / 2), L"%s\\.ghwrite_test", folder);
			if (n <= 0 || n >= (int) (sizeof probe / 2))
				return false;
			HANDLE h = CreateFileW (probe, GENERIC_WRITE, 0, nullptr,
			                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return false;
			CloseHandle (h);
			DeleteFileW (probe);
			return true;
		}

		// Create missing directories one level at a time (stack path).
		bool ensureDirStack (const wchar_t* path)
		{
			if (GetFileAttributesW (path) != INVALID_FILE_ATTRIBUTES)
				return true;
			wchar_t cur [MAX_PATH];
			for (size_t i = 0; path[i]; ++i)
			{
				if (i >= MAX_PATH - 1)
					return false;
				cur[i] = path[i];
				cur[i + 1] = 0;
				if (path[i] == L'\\' && path[i + 1])
				{
					if (GetFileAttributesW (cur) == INVALID_FILE_ATTRIBUTES &&
					    !CreateDirectoryW (cur, nullptr) &&
					    GetLastError () != ERROR_ALREADY_EXISTS)
						return false;
				}
			}
			if (GetFileAttributesW (path) == INVALID_FILE_ATTRIBUTES &&
			    !CreateDirectoryW (path, nullptr) &&
			    GetLastError () != ERROR_ALREADY_EXISTS)
				return false;
			return true;
		}

		// Add-on config folder: the add-on's own folder when writable,
		// else %APPDATA%\GraphiHard\GH AI Render (same order and
		// fallback as the worker-side resolveFolder, stack buffers).
		bool resolveFolderStack (AIConfig& out, char* err, int errCap)
		{
			wchar_t cand [MAX_PATH];
			cand[0] = 0;
			if (g_ownModule)
			{
				wchar_t path [MAX_PATH];
				DWORD n = GetModuleFileNameW (g_ownModule, path, MAX_PATH);
				if (n > 0 && n < MAX_PATH)
				{
					int slash = -1;
					for (DWORD i = 0; i < n; ++i)
						if (path[i] == L'\\')
							slash = (int) i;
					if (slash > 0)
					{
						memcpy (cand, path, (size_t) slash * 2);
						cand[slash] = 0;
					}
				}
			}
			if (cand[0] && folderWritableStack (cand))
			{
				out.folder.assign (cand, wcslen (cand)); // fits CapFolder
				return true;
			}
			wchar_t appdata [MAX_PATH];
			if (SUCCEEDED (SHGetFolderPathW (nullptr, CSIDL_APPDATA, nullptr, 0, appdata)))
			{
				wchar_t f [MAX_PATH + 48];
				int n = swprintf (f, (int) (sizeof f / 2), L"%s\\GraphiHard\\GH AI Render", appdata);
				if (n > 0 && n < (int) (sizeof f / 2) && ensureDirStack (f))
				{
					out.folder.assign (f, (size_t) n); // fits CapFolder
					return true;
				}
			}
			if (cand[0])
			{
				out.folder.assign (cand, wcslen (cand));
				return true;
			}
			if (err && errCap > 0)
				snprintf (err, errCap, "no writable folder found for AI Render.json");
			return false;
		}

		void jsonPathStack (const AIConfig& cfg, wchar_t* path, int wcap)
		{
			int n = swprintf (path, (size_t) wcap, L"%s\\AI Render.json", cfg.folder.c_str ());
			if (n < 0)
				path[0] = 0;
		}

		enum ReadCfg
		{
			CFG_OK = 0,     // read into buf (NUL-terminated)
			CFG_MISSING = 1,
			CFG_BAD = 2     // exists but unreadable / empty / too large
		};

		int readConfigFileBuf (const wchar_t* path, char* buf, int cap)
		{
			HANDLE h = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, nullptr,
			                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return (GetLastError () == ERROR_FILE_NOT_FOUND ||
				        GetLastError () == ERROR_PATH_NOT_FOUND) ? CFG_MISSING : CFG_BAD;
			LARGE_INTEGER sz;
			GetFileSizeEx (h, &sz);
			bool ok = false;
			if (sz.QuadPart > 0 && sz.QuadPart < cap)
			{
				DWORD rd = 0;
				ok = ReadFile (h, buf, (DWORD) sz.QuadPart, &rd, nullptr)
				     && rd == (DWORD) sz.QuadPart;
				if (ok)
					buf[(int) sz.QuadPart] = 0;
			}
			CloseHandle (h);
			return ok ? CFG_OK : CFG_BAD;
		}

		// Skip a JSON value of an unknown type (number / null / object /
		// array). Leaves p at the terminating delimiter (',', '}' or
		// ']') — the caller consumes it.
		bool skipJsonValue (const char*& p, const char* end)
		{
			if (p >= end)
				return false;
			if (*p == '{' || *p == '[')
			{
				int depth = 0;
				bool inStr = false;
				for (; p < end; ++p)
				{
					if (inStr)
					{
						if (*p == '\\')
						{
							if (p + 1 < end)
								++p;
						}
						else if (*p == '"')
							inStr = false;
					}
					else
					{
						if (*p == '"')
							inStr = true;
						else if (*p == '{' || *p == '[')
							++depth;
						else if (*p == '}' || *p == ']')
						{
							--depth;
							if (depth == 0)
							{
								++p;
								return true;
							}
						}
					}
				}
				return false;
			}
			while (p < end && *p != ',' && *p != '}' && *p != ']')
				++p;
			return p < end;
		}

		// In-place store of a parsed string value. resize(n) with
		// n <= capacity is guaranteed NOT to reallocate (the field was
		// pre-reserved in the AIConfig constructor) — zero heap.
		void storeConfigString (AIConfig& out, const char* key, const char* val, int len)
		{
			if (len < 0)
				len = 0;
			struct Field { const char* key; std::string& f; int cap; };
			const Field fields[] =
			{
				{ "openai_key",      out.openaiKey,   AIConfig::CapKey },
				{ "openai_model",    out.model,       AIConfig::CapModel },
				{ "size_quality",    out.sizeQuality, AIConfig::CapSize },
				{ "stability_key",   out.stabilityKey, AIConfig::CapStabKey },
				{ "custom_endpoint", out.endpoint,    AIConfig::CapEndpoint },
				{ "custom_key",      out.customKey,   AIConfig::CapCKey },
				{ "prompt",          out.prompt,      AIConfig::CapPrompt },
				{ "negative_prompt", out.negative,    AIConfig::CapNegative },
				{ "output_folder",   out.outDir,      AIConfig::CapOutDir },
				{ "anchor_image",    out.anchorFile,  AIConfig::CapAnchor },
			};
			for (size_t i = 0; i < sizeof fields / sizeof fields[0]; ++i)
			{
				if (strcmp (key, fields[i].key) != 0)
					continue;
				int n = len;
				if (n > fields[i].cap - 1)
					n = fields[i].cap - 1; // truncate to the reserved cap
				fields[i].f.resize ((size_t) n); // in place (n <= capacity)
				if (n > 0)
					memcpy (fields[i].f.data (), val, (size_t) n);
				return;
			}
			// "provider" is intentionally not stored (derived from the keys).
		}

		void storeConfigBool (AIConfig& out, const char* key, bool b)
		{
			if (strcmp (key, "use_reference_image") == 0)
				out.useRef = b;
			else if (strcmp (key, "auto_render") == 0)
				out.autoRender = b;
			else if (strcmp (key, "open_result") == 0)
				out.openResult = b;
			else if (strcmp (key, "use_anchor_image") == 0)
				out.useAnchor = b;
			else if (strcmp (key, "save_beside_plan") == 0)
				out.saveWithPlan = b;
			else if (strcmp (key, "save_3d_copy") == 0)
				out.saveCapture = b;
			else if (strcmp (key, "enable_debug_log") == 0)
				out.enableDebugLog = b;
			else if (strcmp (key, "disable_debug_log") == 0)
				out.enableDebugLog = !b;
		}

		// Flat JSON object parser (string + bool values). The config is
		// written by this add-on as a flat object; this replaces the
		// general-purpose AIJson tree (heap per node) for the main
		// thread. All buffers are stack; the value cap (8 KB) covers
		// the largest pre-reserved field (4 KB prompt).
		bool parseConfigFlat (const char* text, int len, AIConfig& out)
		{
			const char* p = text;
			const char* end = text + len;
			auto skipWs = [&] ()
			{
				while (p < end && (*p == ' ' || *p == '	' || *p == '\r' || *p == '\n'))
					++p;
			};
			skipWs ();
			if (p >= end || *p != '{')
				return false;
			++p;
			bool any = false;
			for (;;)
			{
				skipWs ();
				if (p >= end)
					return false;
				if (*p == '}')
					return any;
				if (*p != '"')
					return false;
				// Key (escaped) into a stack buffer.
				char key [128];
				int kl = 0;
				++p;
				while (p < end && *p != '"')
				{
					char c = *p++;
					if (c == '\\' && p < end)
					{
						c = *p++;
						if (c == 'n') c = '\n';
						else if (c == 't') c = '	';
						else if (c == 'r') c = '\r';
					}
					if (kl < 127)
						key[kl++] = c;
				}
				if (p >= end)
					return false;
				++p; // closing quote
				key[kl] = 0;
				skipWs ();
				if (p >= end || *p != ':')
					return false;
				++p;
				skipWs ();
				if (p >= end)
					return false;

				if (*p == '"')
				{
					char val [8192];
					int vl = 0;
					bool tooLong = false;
					++p;
					while (p < end && *p != '"')
					{
						char c = *p++;
						if (c == '\\' && p < end)
						{
							c = *p++;
							switch (c)
							{
								case '"':  c = '"';  break;
								case '\\': c = '\\'; break;
								case '/':  c = '/';  break;
								case 'n':  c = '\n'; break;
								case 'r':  c = '\r'; break;
								case 't':  c = '	'; break;
								case 'b':  c = '\b'; break;
								case 'f':  c = '\f'; break;
								case 'u':
								{
									unsigned cp = 0;
									bool hexOk = (p + 4 <= end);
									for (int k = 0; hexOk && k < 4; ++k)
									{
										char hx = p[k];
										int d = -1;
										if (hx >= '0' && hx <= '9') d = hx - '0';
										else if (hx >= 'a' && hx <= 'f') d = hx - 'a' + 10;
										else if (hx >= 'A' && hx <= 'F') d = hx - 'A' + 10;
										if (d < 0)
											hexOk = false;
										else
											cp = cp * 16 + (unsigned) d;
									}
									if (hexOk)
									{
										p += 4;
										if (cp < 0x80)
										{
											if (vl < 8191) val[vl++] = (char) cp;
											else tooLong = true;
										}
										else if (cp < 0x800)
										{
											if (vl + 2 <= 8191)
											{
												val[vl++] = (char) (0xC0 | (cp >> 6));
												val[vl++] = (char) (0x80 | (cp & 0x3F));
											}
											else tooLong = true;
										}
										else
										{
											if (vl + 3 <= 8191)
											{
												val[vl++] = (char) (0xE0 | (cp >> 12));
												val[vl++] = (char) (0x80 | ((cp >> 6) & 0x3F));
												val[vl++] = (char) (0x80 | (cp & 0x3F));
											}
											else tooLong = true;
										}
										(void) tooLong;
										continue;
									}
									c = 'u';
									break;
								}
								default: break;
							}
						}
						if (vl < 8191)
							val[vl++] = c;
						else
							tooLong = true;
					}
					if (p >= end)
						return false;
					++p; // closing quote
					(void) tooLong; // over-cap values are truncated
					storeConfigString (out, key, val, vl);
					any = true;
				}
				else if (*p == 't' || *p == 'f')
				{
					bool b = false;
					if (p + 4 <= end && strncmp (p, "true", 4) == 0)
					{
						b = true;
						p += 4;
					}
					else if (p + 5 <= end && strncmp (p, "false", 5) == 0)
						p += 5;
					else
						return false;
					storeConfigBool (out, key, b);
					any = true;
				}
				else
				{
					if (!skipJsonValue (p, end))
						return false;
					any = true;
				}

				skipWs ();
				if (p >= end)
					return false;
				if (*p == ',')
				{
					++p;
					continue;
				}
				if (*p == '}')
					return any;
				return false;
			}
		}

		// JSON string escaper into the static save buffer.
		int appendRaw (char* dst, int cap, int pos, const char* s, size_t len)
		{
			if (pos + (int) len + 1 >= cap)
				return -1;
			memcpy (dst + pos, s, len);
			pos += (int) len;
			dst[pos] = 0;
			return pos;
		}

		// Length comes from strlen so a hand-counted literal can never
		// copy its own NUL into the save buffer. That is what truncated
		// AI Render.json to 17 bytes (`{\n  "provider": "`) and then hung
		// the main thread: strlen stopped at the embedded NUL, WriteFile
		// wrote exactly those 17 bytes, and the byte-count check saw a match.
		int appendStr (char* dst, int cap, int pos, const char* s)
		{
			return appendRaw (dst, cap, pos, s, strlen (s));
		}

		int appendEsc (char* dst, int cap, int pos, const char* s, size_t len)
		{
			char tmp [8];
			for (size_t i = 0; i < len; ++i)
			{
				unsigned char ch = (unsigned char) s[i];
				if (ch == '"')        { if ((pos = appendRaw (dst, cap, pos, "\\\"", 2)) < 0) return -1; }
				else if (ch == '\\')  { if ((pos = appendRaw (dst, cap, pos, "\\\\", 2)) < 0) return -1; }
				else if (ch == '\n')  { if ((pos = appendRaw (dst, cap, pos, "\\n", 2)) < 0) return -1; }
				else if (ch == '\r')  { if ((pos = appendRaw (dst, cap, pos, "\\r", 2)) < 0) return -1; }
				else if (ch == '	')  { if ((pos = appendRaw (dst, cap, pos, "\\t", 2)) < 0) return -1; }
				else if (ch == '\b')  { if ((pos = appendRaw (dst, cap, pos, "\\b", 2)) < 0) return -1; }
				else if (ch == '\f')  { if ((pos = appendRaw (dst, cap, pos, "\\f", 2)) < 0) return -1; }
				else if (ch < 0x20)
				{
					int k = sprintf (tmp, "\\u%04x", ch);
					if ((pos = appendRaw (dst, cap, pos, tmp, (size_t) k)) < 0) return -1;
				}
				else
				{
					if ((pos = appendRaw (dst, cap, pos, (const char*) &ch, 1)) < 0) return -1;
				}
			}
			return pos;
		}

		// In-place literal write into a pre-reserved field. A plain
		// `field = "literal"` would construct (and destroy) a
		// std::string temporary = two main-thread pool operations;
		// resize(n<=capacity) + memcpy allocates and frees nothing.
		void putLiteral (std::string& f, const char* s)
		{
			size_t n = strlen (s);
			f.resize (n); // n <= reserved capacity: no reallocation
			if (n > 0)
				memcpy (f.data (), s, n);
		}
	}

	AIConfig& AIConfig::MainConfig ()
	{
		return g_mainCfg;
	}

	bool AIConfig::MainConfigSave (char* err, int errCap)
	{
		if (err && errCap > 0)
			err[0] = 0;
		const AIConfig& c = g_mainCfg;
		const int cap = (int) sizeof g_cfgSaveBuf;
		int p = 0;
		const char* pv = c.providerName ();

		if ((p = appendStr (g_cfgSaveBuf, cap, p, "{\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"provider\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, pv, strlen (pv))) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"openai_key\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.openaiKey.data (), c.openaiKey.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"openai_model\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.model.data (), c.model.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"size_quality\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.sizeQuality.data (), c.sizeQuality.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"stability_key\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.stabilityKey.data (), c.stabilityKey.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"custom_endpoint\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.endpoint.data (), c.endpoint.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"custom_key\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.customKey.data (), c.customKey.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"prompt\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.prompt.data (), c.prompt.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"negative_prompt\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.negative.data (), c.negative.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"output_folder\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.outDir.data (), c.outDir.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"use_reference_image\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.useRef ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, ",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"auto_render\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.autoRender ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, ",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"open_result\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.openResult ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, ",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"use_anchor_image\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.useAnchor ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, ",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"anchor_image\": \"")) < 0) goto fail;
		if ((p = appendEsc (g_cfgSaveBuf, cap, p, c.anchorFile.data (), c.anchorFile.size ())) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"save_beside_plan\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.saveWithPlan ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, ",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"save_3d_copy\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.saveCapture ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, ",\n")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "  \"enable_debug_log\": ")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, c.enableDebugLog ? "true" : "false")) < 0) goto fail;
		if ((p = appendStr (g_cfgSaveBuf, cap, p, "\n}\n")) < 0) goto fail;

		if (!ensureDirStack (c.folder.c_str ()))
		{
			if (err && errCap > 0)
				snprintf (err, errCap, "cannot create the config folder");
			return false;
		}
		wchar_t jp [MAX_PATH + 32];
		jsonPathStack (c, jp, (int) (sizeof jp / 2));
		// Declared without an initialiser so the goto fail above stays
		// legal under C++20. ArchiCAD 29 and 30 compile as C++20.
		HANDLE h;
		h = CreateFileW (jp, GENERIC_WRITE, 0, nullptr,
		                 CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (h == INVALID_HANDLE_VALUE)
		{
			if (err && errCap > 0)
				snprintf (err, errCap, "cannot write AI Render.json (error %lu)",
				         (unsigned long) GetLastError ());
			return false;
		}
		// v1.0.11: check the bytes ACTUALLY written, not just the
		// success flag. 2026-11-05 21:51: a partial WriteFile (17 of
		// ~600 bytes — the main thread then hung in tbbmalloc) passed
		// the old !ok check and logged "settings saved" for a file
		// truncated to the save buffer's prefix, destroying the user's
		// config. A partial write is now a hard failure: the dialog
		// keeps the edits and the user retries (and the next load
		// recovers the .bak if the file is half-overwritten).
		// Use the append cursor, not strlen. An embedded NUL used to make
		// strlen and WriteFile agree on 17 bytes and report success.
		DWORD want;
		DWORD wr;
		BOOL ok;
		want = (DWORD) p;
		wr = 0;
		ok = WriteFile (h, g_cfgSaveBuf, want, &wr, nullptr);
		CloseHandle (h);
		if (!ok || wr != want)
		{
			if (err && errCap > 0)
				snprintf (err, errCap,
				         "write failed for AI Render.json (wrote %lu of %lu bytes)",
				         (unsigned long) wr, (unsigned long) want);
			return false;
		}
		return true;
	fail:
		if (err && errCap > 0)
			snprintf (err, errCap, "config too large to save");
		return false;
	}

	bool AIConfig::MainConfigLoad (char* err, int errCap)
	{
		if (err && errCap > 0)
			err[0] = 0;
		AIConfig& out = g_mainCfg;

		// Defaults (in place via putLiteral: NO std::string
		// temporaries — a `field = "literal"` would allocate AND free
		// a temporary on the main thread).
		putLiteral (out.model, "gpt-image-2.5-sunburst");
		putLiteral (out.sizeQuality, "1536x1024, high");
		putLiteral (out.prompt,
		            "High quality photorealistic architectural rendering of the building shown in the view. "
		            "Natural daylight, realistic materials and proportions, professional architectural photography, "
		            "Australian treeline backplate, high detail, 4k.");
		putLiteral (out.negative, "Letterboxes, Numbers, text, Mountains, tiled roof.");
		putLiteral (out.outDir, "output");
		out.useRef = true;
		out.autoRender = false;
		out.openResult = true;
		out.useAnchor = false;
		out.anchorFile.resize (0);
		out.saveWithPlan = true;
		out.saveCapture = false;
		out.enableDebugLog = false;

		if (!g_mainCfgFolderResolved)
		{
			if (!resolveFolderStack (out, err, errCap))
				return false;
			g_mainCfgFolderResolved = true;
		}

		wchar_t jp [MAX_PATH + 32];
		jsonPathStack (out, jp, (int) (sizeof jp / 2));

		const int rc = readConfigFileBuf (jp, g_cfgReadBuf, (int) sizeof g_cfgReadBuf);
		if (rc == CFG_OK)
		{
			if (!parseConfigFlat (g_cfgReadBuf, (int) strlen (g_cfgReadBuf), out))
			{
				// Corrupt file: keep it as .bak, re-create with
				// defaults (same recovery as the worker-side load).
				wchar_t jb [MAX_PATH + 40];
				int n = swprintf (jb, (int) (sizeof jb / 2), L"%s.bak", jp);
				if (n > 0)
					MoveFileW (jp, jb);
				if (err && errCap > 0)
					snprintf (err, errCap,
					         "AI Render.json was not valid JSON. The corrupt file was moved to "
					         "AI Render.json.bak and the config was re-created with defaults - "
					         "please enter your API key again in Settings.");
				(void) MainConfigSave (nullptr, 0);
				out.computeProvider ();
				return true;
			}
		}
		else if (rc == CFG_BAD)
		{
			// Exists but unreadable / empty / oversized: park it as
			// .bak (best effort) and re-create with defaults.
			wchar_t jb [MAX_PATH + 40];
			int n = swprintf (jb, (int) (sizeof jb / 2), L"%s.bak", jp);
			if (n > 0)
				MoveFileW (jp, jb);
			if (err && errCap > 0)
				snprintf (err, errCap,
				         "AI Render.json was not readable. The old file was moved to "
				         "AI Render.json.bak and the config was re-created with defaults.");
			(void) MainConfigSave (nullptr, 0);
		}
		else // CFG_MISSING
		{
			// No file yet: write the default config so it exists.
			(void) MainConfigSave (nullptr, 0);
		}

		// Sanity defaults (in place).
		if (out.model.empty ())
			putLiteral (out.model, "gpt-image-2.5-sunburst");
		if (out.sizeQuality.empty ())
			putLiteral (out.sizeQuality, "1536x1024, high");
		if (out.prompt.empty ())
			putLiteral (out.prompt,
			            "High quality photorealistic architectural rendering of the building shown in the view. "
			            "Natural daylight, realistic materials and proportions, professional architectural photography, "
			            "Australian treeline backplate, high detail, 4k.");

		out.useRef = true;
		SetDebugLogging (out.enableDebugLog);
		out.computeProvider ();
		return true;
	}

	bool BuildOutputDir (const AIConfig& cfg, wchar_t* out, int wcap, bool create)
	{
		if (wcap < 2)
			return false;
		const char* relSrc = cfg.outDir.empty () ? "output" : cfg.outDir.c_str ();

		// Sanitize the relative part into a stack buffer:
		// collapse separators, drop ':' (drive letters).
		wchar_t rel [1024];
		int rl = 0;
		for (const char* q = relSrc; *q; ++q)
		{
			wchar_t c = (wchar_t) (unsigned char) *q;
			if (c == L'\\' || c == L'/')
			{
				if (rl == 0 || rel[rl - 1] != L'\\')
				{
					if (rl + 1 >= 1024)
						break;
					rel[rl++] = L'\\';
				}
			}
			else if (c != L':')
			{
				if (rl + 1 >= 1024)
					break;
				rel[rl++] = c;
			}
		}
		while (rl > 0 && rel[0] == L'\\')
		{
			for (int i = 0; i < rl; ++i)
				rel[i] = rel[i + 1];
			--rl;
		}
		rel[rl] = 0;

		int n = swprintf (out, (size_t) wcap, L"%s\\%s", cfg.folder.c_str (), rel);
		if (n < 0 || n >= wcap)
			return false;
		if (create && !ensureDirStack (out))
			return false;
		return true;
	}
}
