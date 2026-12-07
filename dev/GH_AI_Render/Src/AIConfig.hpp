//
// GH AI Render — configuration (AI Render.json in the add-on folder)
//

#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace GHAIRender
{
	// UTF-8 <-> UTF-16 helpers
	std::wstring U8ToW (const std::string& s);
	std::string WToU8 (const std::wstring& w);

	struct AIConfig;

	// v1.0.9: zero-heap output-directory builder. Builds
	// "<folder>\<sanitized outDir>" into the caller's buffer,
	// optionally creating missing directories (Win32 only). Stack
	// buffers only: no CRT-heap operation on any thread.
	bool BuildOutputDir (const AIConfig& cfg, wchar_t* out, int wcap, bool create);

	struct AIConfig
	{
		enum Provider
		{
			ProviderNone = 0,
			ProviderOpenAI = 1,
			ProviderStability = 2,
			ProviderCustom = 3
		};

		// v1.0.9: pre-reserved field capacities (see the constructor).
		// Main-thread writes are capped to these sizes so every
		// assignment fits the reserved capacity and reallocates
		// nothing (no CRT-heap operation on the main thread).
		static const int CapFolder    = 1024;
		static const int CapKey       = 2048;
		static const int CapModel     = 1024;
		static const int CapSize      = 1024;
		static const int CapStabKey   = 2048;
		static const int CapEndpoint  = 2048;
		static const int CapCKey      = 2048;
		static const int CapPrompt    = 4096;
		static const int CapNegative  = 2048;
		static const int CapOutDir    = 2048;
		static const int CapAnchor    = 1024;

		// folder where AI Render.json lives (add-on folder, or %APPDATA% fallback)
		std::wstring folder;

		// provider settings (UTF-8)
		std::string openaiKey;
		std::string model;
		std::string sizeQuality;
		std::string stabilityKey;
		std::string endpoint;
		std::string customKey;
		std::string prompt;
		std::string negative;
		std::string outDir;
		// Filename only, next to AI Render.json (for example "anchor.jpg").
		// The picture itself is not stored in the JSON.
		std::string anchorFile;
		bool useRef = true;
		bool autoRender = true;
		bool openResult = true;
		bool useAnchor = false;
		// When set, the rendered image is written to
		// "<plan folder>\AI-Images" instead of the output folder.
		bool saveWithPlan = true;
		// Writes capture_*.jpg next to the render. For checking the
		// 3D window picture during testing.
		bool saveCapture = false;
		// Unticked by default, so runtime.log stays quiet until the user turns it on.
		bool enableDebugLog = false;

		Provider provider = ProviderNone;

		// v1.0.9: pre-reserves every string field (one allocation per
		// object, at construction) so later in-place assignments never
		// reallocate.
		AIConfig ();

		void computeProvider ();
		const char* providerName () const;

		static bool load (AIConfig& out, std::string* errUtf8 = nullptr);
		static bool save (const AIConfig& cfg, std::string* errUtf8 = nullptr);
		static std::wstring resolveFolder (std::string* errUtf8 = nullptr);

		// ---- v1.0.9: main-thread zero-heap config access ----
		// The main thread must perform NO CRT-heap operation (no
		// allocation AND no free) after process load: the process-wide
		// tbbmalloc pool is corrupted and either direction faults in a
		// way ArchiCAD's SEH swallows (hang). These work with
		// static/stack buffers only and write in place into the
		// pre-reserved fields of the static main config.
		// MAIN THREAD ONLY (the statics they use are not thread-safe).
		static AIConfig& MainConfig ();
		static bool MainConfigLoad (char* err, int errCap); // err may be nullptr
		static bool MainConfigSave (char* err, int errCap); // err may be nullptr

		std::wstring jsonPath () const { return folder + L"\\AI Render.json"; }
		std::wstring outputDirPath (bool create = true) const;
		std::wstring logPath () const { return outputDirPath (false) + L"\\lastrender.log"; }
	};
}
