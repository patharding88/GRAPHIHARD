//
// GH AI Render — 3D view capture
// Prints the active ArchiCAD 3D window to a bitmap and encodes it as JPEG.
//

#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <windows.h>

namespace GHAIRender
{
	struct CapturedImage
	{
		int width = 0;
		int height = 0;
		std::vector<uint8_t> jpeg;
		std::wstring windowTitle;
		bool ok () const { return !jpeg.empty (); }
	};

	// Finds the best ArchiCAD window (prefers one whose title contains "3D")
	// and captures it to a JPEG. Prefers a plain screen blit of the window's
	// rectangle (no WM_PRINT into ArchiCAD's render code); falls back to
	// PrintWindow when the window is off-screen or occluded. v1.0.9: used
	// from the worker thread for ALL jobs (auto and manual). The blit path
	// is message-free and safe under any main-thread state; the
	// PrintWindow fallback is SEH-guarded (CaptureBestWindowGuarded) and
	// only occurs for off-screen/occluded windows.
	bool CaptureBestWindow (CapturedImage& out, std::string* errUtf8 = nullptr, HWND viewHwnd = nullptr);

	// Same, but a native (SEH) exception raised inside the print path (e.g.
	// while rendering the 3D window's D3D content) is converted into a false
	// return + error text instead of crashing ArchiCAD.
	bool CaptureBestWindowGuarded (CapturedImage& out, std::string* errUtf8 = nullptr, HWND viewHwnd = nullptr);

	// Main thread only. ACAPI_Window_GetCurrentWindow must be the 3D model
	// window. The viewport HWND is the child whose pixel size matches
	// ACAPI_View_Get3DWindowSets, not the main frame (whose title also
	// contains the 3D view name).
	HWND Find3DViewWindow (char* err, int errCap);

	// Pays the one-time GDI+ startup + JPEG encoder lookup cost. Called on a
	// background thread at add-on startup so captures never stall the main
	// thread on first use.
	void WarmUpCapture ();
	}
