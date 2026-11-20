//
// AICapture — 3D view capture
//
// Enumerates top-level windows, prefers the ArchiCAD window whose title
// contains "3D" (falling back to the largest ArchiCAD window), prints it
// with PrintWindow into a top-down 32bpp DIB, and encodes the result to
// JPEG with the Windows Codecs (WIC, v1.0.12 — GDI+ is banned here, see
// the WIC note in the anonymous namespace below).
//

#include "GHAIRenderPrecompiledHeader.hpp"

#include "AICapture.hpp"
#include "AIConfig.hpp"
#include "AICrash.hpp"
#include "HeapGuard.hpp"

#include <windows.h>
#include <objbase.h>
#include <wincodec.h>

#include <cwctype>
#include <cwchar>
#include <cstdio>
#include <vector>
#include <mutex>

namespace GHAIRender
{
	namespace
	{
		// -----------------------------------------------------------------
		// JPEG encoding: Windows Codecs (WIC) — NOT GDI+.
		//
		// v1.0.12: GDI+ is banned in this add-on. Standalone testing on
		// the user's machine proved the root cause of the freezes:
		//   sizeof(SDK Gdiplus::ImageCodecInfo) = 104 bytes, but
		//   gdiplus.dll's GetImageEncoders writes 252 bytes per encoder
		//   (5 encoders -> 1264 bytes into an SDK-sized 520-byte buffer:
		//   a 536-byte overflow per call). Both GDI+ codec call sites
		//   (this file's warmup + AIProvider.cpp's ToJpeg) ran that
		//   overflow in every session, pouring the "Built-in BMP Codec"
		//   / "Built-in JPEG Codec" table into neighbouring heap blocks
		//   — the exact data found inside the corrupted block header in
		//   crash_20261105_150455 and crash_20261106_115556, and the
		//   15:04 AV's register values (0x006300650064006F) are wide-char
		//   fragments of that same table read through the wrong struct
		//   layout. This add-on is the only GDI+ user in the ArchiCAD
		//   process — which is why only this add-on freezes it. WIC
		//   (wincodec.dll, COM-based) is a separate codec stack: no
		//   ImageCodecInfo struct, no GetImageEncoders, nothing to
		//   overflow.
		// -----------------------------------------------------------------

		// The WIC factory CLSID comes straight from wincodec.h: the SDK
		// maps CLSID_WICImagingFactory to CLSID_WICImagingFactory2 (the
		// Windows 11 "WIC 3" factory — the classic cca468b7-... CLSID is
		// NOT registered on Windows 11; CoCreateInstance with it returns
		// REGDB_E_CLASSNOTREG, verified on the user's machine). The
		// symbol is provided by the SDK's wincodec_uuid.lib (auto-linked
		// through the header), so do NOT define it locally (collision).
		//
		// WIC 3 quirks verified by a standalone smoke test on this machine
		// (wictest3, 2026-11-06), all reproduced below:
		//  * factory->CreateBitmap rejects WICBitmapNoCache
		//    (E_INVALIDARG) — WICBitmapCacheOnDemand works.
		//  * factory->CreateDecoderFromFilename fails (WIC error
		//    0x88982F50) — CreateDecoderFromFileHandle with a GENERIC_READ
		//    handle works.
		//  * frame->WriteSource rejects a raw IWICBitmapFrameDecode
		//    (0x88982F60 NOTSUPPORTED) — route it through
		//    CreateBitmapFromSource first.
		//  * SetPixelFormat takes a non-const WICPixelFormatGUID* (copy the
		//    constant into a local), SetResolution takes doubles.
		//  * IWICBitmapEncoder::Initialize needs an IStream: factory->
		//    CreateStream + IWICStream::InitializeFromFilename(path,
		//    GENERIC_WRITE).
		//  * Frame commit is frame->Commit(); the encoder finishes with
		//    enc->Commit() (no CommitFrame / SetOption in WIC 3).

		// Per-thread COM apartment. Idempotent: calling it twice on the
		// same thread is a no-op (S_FALSE), which is fine.
		void ensureCom ()
		{
			HRESULT hr = CoInitializeEx (nullptr,
			                             COINIT_APARTMENTTHREADED | COINIT_MULTITHREADED);
			(void) hr;
		}

		// Creates the WIC imaging factory; nullptr on failure. The caller
		// releases it.
		IWICImagingFactory* createWicFactory ()
		{
			ensureCom ();
			IWICImagingFactory* factory = nullptr;
			HRESULT hr = CoCreateInstance (CLSID_WICImagingFactory, nullptr,
			                               CLSCTX_INPROC_SERVER,
			                               IID_PPV_ARGS (&factory));
			if (FAILED (hr))
				return nullptr;
			return factory;
		}

		bool readFileBytes (const std::wstring& path, std::vector<uint8_t>& out)
		{
			HANDLE h = CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr,
			                        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return false;

			LARGE_INTEGER sz;
			BOOL ok = GetFileSizeEx (h, &sz) && sz.HighPart == 0 && sz.LowPart > 0;
			if (ok)
			{
				out.resize ((size_t) sz.LowPart);
				DWORD rd = 0;
				ok = ReadFile (h, out.data (), (DWORD) out.size (), &rd, nullptr)
				     && rd == (DWORD) out.size ();
			}
			CloseHandle (h);
			return ok;
		}

		// -----------------------------------------------------------------
		// Window selection
		// -----------------------------------------------------------------

		struct WinInfo
		{
			HWND hwnd = nullptr;
			std::wstring title;
			int w = 0;
			int h = 0;
		};

		void enumerateWindows (std::vector<WinInfo>& out)
		{
			const auto cb = [] (HWND hwnd, LPARAM lp) -> BOOL
			{
				if (!IsWindowVisible (hwnd))
					return TRUE;

				RECT r;
				if (!GetWindowRect (hwnd, &r))
					return TRUE;
				const int w = r.right - r.left;
				const int h = r.bottom - r.top;
				if (w < 100 || h < 100)
					return TRUE;

				wchar_t titleBuf [512];
				const int n = GetWindowTextW (hwnd, titleBuf, 512);
				if (n <= 0)
					return TRUE;

				WinInfo info;
				info.hwnd = hwnd;
				info.title.assign (titleBuf, (size_t) n);
				info.w = w;
				info.h = h;
				(*(std::vector<WinInfo>*) lp).push_back (info);
				return TRUE;
			};
			EnumWindows (cb, (LPARAM) &out);
		}

		bool isArchiCADWindow (HWND hwnd)
		{
			// We run INSIDE ArchiCAD: any window owned by our own process
			// is an ArchiCAD window. (The previous version did
			// OpenProcess + QueryFullProcessImageName for EVERY visible
			// window on every capture — part of the multi-second
			// main-thread stall.)
			DWORD pid = 0;
			GetWindowThreadProcessId (hwnd, &pid);
			return pid != 0 && pid == GetCurrentProcessId ();
		}

		// v1.0.5 heap guard: no-alloc check for a lowercase "3d" — the
		// old toLower() copied every window title (main-thread heap
		// traffic on every capture).
		bool titleHas3d (const std::wstring& s)
		{
			for (size_t i = 0; i + 1 < s.size (); ++i)
				if (towlower (s[i]) == L'3' && towlower (s[i + 1]) == L'd')
					return true;
			return false;
		}

		// -----------------------------------------------------------------
		// Capture + JPEG encode
		// -----------------------------------------------------------------

		// Prints the window into a top-down 32bpp DIB. Returns false if the
		// window could not be grabbed.
		bool grabWindow (HWND hwnd, int w, int h, std::vector<uint8_t>& rgbaOut)
		{
			HDC hScreen = GetDC (nullptr);
			HDC hdcMem = CreateCompatibleDC (hScreen);
			if (!hScreen || !hdcMem)
			{
				if (hScreen) ReleaseDC (nullptr, hScreen);
				if (hdcMem) DeleteDC (hdcMem);
				return false;
			}

			BITMAPINFO bi;
			ZeroMemory (&bi, sizeof (bi));
			bi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
			bi.bmiHeader.biWidth = w;
			bi.bmiHeader.biHeight = -h; // top-down
			bi.bmiHeader.biPlanes = 1;
			bi.bmiHeader.biBitCount = 32;
			bi.bmiHeader.biCompression = BI_RGB;

			BYTE* bits = nullptr;
			HBITMAP hbmp = CreateDIBSection (hdcMem, &bi, DIB_RGB_COLORS, (void**) &bits, nullptr, 0);
			HBITMAP oldBmp = nullptr;
			BOOL pwOk = FALSE;
			if (hbmp && bits)
			{
				oldBmp = (HBITMAP) SelectObject (hdcMem, hbmp);
				// PW_RENDERFULLCONTENT (2) catches child/layered content on
				// Windows 8.1+; fall back to plain PrintWindow.
				pwOk = PrintWindow (hwnd, hdcMem, 2) ? TRUE : PrintWindow (hwnd, hdcMem, 0);
				SelectObject (hdcMem, oldBmp);

				if (pwOk)
				{
					const size_t bytes = (size_t) w * (size_t) h * 4;
					rgbaOut.resize (bytes);
					memcpy (rgbaOut.data (), bits, bytes);
				}
			}

			if (hbmp) DeleteObject (hbmp);
			DeleteDC (hdcMem);
			ReleaseDC (nullptr, hScreen);
			return pwOk;
			}

			// Fast path: blit the window's SCREEN RECTANGLE straight from the
			// screen DC. Unlike PrintWindow it sends no WM_PRINT into
			// ArchiCAD's D3D-backed view, so it cannot trigger (and crash in)
			// ArchiCAD's render code, and it is GPU-assisted. Only usable
			// when the whole rectangle is on the virtual screen AND the
			// window is not occluded at its center.
			bool grabScreenRegion (HWND hwnd, int x, int y, int w, int h, std::vector<uint8_t>& rgbaOut)
			{
				// 1) Fully inside the virtual screen?
				const int vx = GetSystemMetrics (SM_XVIRTUALSCREEN);
				const int vy = GetSystemMetrics (SM_YVIRTUALSCREEN);
				const int vw = GetSystemMetrics (SM_CXVIRTUALSCREEN);
				const int vh = GetSystemMetrics (SM_CYVIRTUALSCREEN);
				if (x < vx || y < vy || x + w > vx + vw || y + h > vy + vh)
					return false;

				// 2) Occluded? The window on top at the window's center must be
				//    this window or one of its descendants.
				POINT pt = { x + w / 2, y + h / 2 };
				const HWND top = WindowFromPoint (pt);
				if (top != hwnd)
				{
					bool ours = false;
					for (HWND p = top; p; p = GetParent (p))
					{
						if (p == hwnd)
						{
							ours = true;
							break;
						}
					}
					if (!ours)
						return false;
				}

				// 3) Blit.
				HDC hScreen = GetDC (nullptr);
				HDC hdcMem = CreateCompatibleDC (hScreen);
				if (!hScreen || !hdcMem)
				{
					if (hScreen) ReleaseDC (nullptr, hScreen);
					if (hdcMem) DeleteDC (hdcMem);
					return false;
				}

				BITMAPINFO bi;
				ZeroMemory (&bi, sizeof (bi));
				bi.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
				bi.bmiHeader.biWidth = w;
				bi.bmiHeader.biHeight = -h; // top-down
				bi.bmiHeader.biPlanes = 1;
				bi.bmiHeader.biBitCount = 32;
				bi.bmiHeader.biCompression = BI_RGB;

				BYTE* bits = nullptr;
				HBITMAP hbmp = CreateDIBSection (hdcMem, &bi, DIB_RGB_COLORS, (void**) &bits, nullptr, 0);
				HBITMAP oldBmp = nullptr;
				BOOL ok = FALSE;
				if (hbmp && bits)
				{
					oldBmp = (HBITMAP) SelectObject (hdcMem, hbmp);
					ok = BitBlt (hdcMem, 0, 0, w, h, hScreen, x, y, SRCCOPY) ? TRUE : FALSE;
					SelectObject (hdcMem, oldBmp);
					if (ok)
					{
						const size_t bytes = (size_t) w * (size_t) h * 4;
						rgbaOut.resize (bytes);
						memcpy (rgbaOut.data (), bits, bytes);
					}
				}

				if (hbmp) DeleteObject (hbmp);
				DeleteDC (hdcMem);
				ReleaseDC (nullptr, hScreen);
				return ok;
			}

			// Fast GDI downscale (HALFTONE) for oversized captures — done in
			// the GDI blitter (a few tens of ms) instead of GDI+
			// HighQualityBicubic (hundreds of ms on 4K input).
			bool downscale (const uint8_t* big, int bw, int bh, int maxDim,
			                std::vector<uint8_t>& smallOut, int& sw, int& sh)
			{
				int nw, nh;
				if (bw >= bh)
				{
					nw = maxDim;
					nh = (bh * maxDim) / bw;
				}
				else
				{
					nh = maxDim;
					nw = (bw * maxDim) / bh;
				}
				if (nw < 1) nw = 1;
				if (nh < 1) nh = 1;
				if (nw == bw && nh == bh)
					return false; // nothing to do

				HDC hScr = GetDC (nullptr);
				HDC hdcB = CreateCompatibleDC (hScr);
				HDC hdcS = CreateCompatibleDC (hScr);
				if (!hScr || !hdcB || !hdcS)
				{
					if (hdcB) DeleteDC (hdcB);
					if (hdcS) DeleteDC (hdcS);
					ReleaseDC (nullptr, hScr);
					return false;
				}

				BITMAPINFO biB, biS;
				ZeroMemory (&biB, sizeof (biB));
				ZeroMemory (&biS, sizeof (biS));
				biB.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
				biB.bmiHeader.biWidth = bw;
				biB.bmiHeader.biHeight = -bh;
				biB.bmiHeader.biBitCount = 32;
				biB.bmiHeader.biCompression = BI_RGB;
				biS.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
				biS.bmiHeader.biWidth = nw;
				biS.bmiHeader.biHeight = -nh;
				biS.bmiHeader.biBitCount = 32;
				biS.bmiHeader.biCompression = BI_RGB;

				BYTE* bigBits = nullptr;
				BYTE* smallBits = nullptr;
				HBITMAP hbB = CreateDIBSection (hdcB, &biB, DIB_RGB_COLORS, (void**) &bigBits, nullptr, 0);
				HBITMAP hbS = CreateDIBSection (hdcS, &biS, DIB_RGB_COLORS, (void**) &smallBits, nullptr, 0);
				HBITMAP oldB = nullptr;
				HBITMAP oldS = nullptr;
				BOOL ok = FALSE;
				if (hbB && hbS && bigBits && smallBits)
				{
					memcpy (bigBits, big, (size_t) bw * bh * 4);
					oldB = (HBITMAP) SelectObject (hdcB, hbB);
					oldS = (HBITMAP) SelectObject (hdcS, hbS);
					SetStretchBltMode (hdcS, HALFTONE);
					ok = StretchBlt (hdcS, 0, 0, nw, nh, hdcB, 0, 0, bw, bh, SRCCOPY) ? TRUE : FALSE;
					SelectObject (hdcB, oldB);
					SelectObject (hdcS, oldS);
					if (ok)
					{
						smallOut.assign (smallBits, smallBits + (size_t) nw * nh * 4);
						sw = nw;
						sh = nh;
					}
				}

				if (hbB) DeleteObject (hbB);
				if (hbS) DeleteObject (hbS);
				DeleteDC (hdcB);
				DeleteDC (hdcS);
				ReleaseDC (nullptr, hScr);
				return ok;
			}

		// Encodes an RGBA buffer (BGRA memory order, 32bpp) to a JPEG file
		// with the Windows Codecs (WIC) JPEG encoder. v1.0.12: replaces
		// the GDI+ Bitmap/Save chain — see the WIC header note above for
		// why GDI+ is banned in this add-on.
		bool encodeJpegToFile (const std::vector<uint8_t>& rgba, int w, int h,
		                       const std::wstring& outPath, std::string& errUtf8)
		{
			IWICImagingFactory* factory = createWicFactory ();
			if (!factory)
			{
				errUtf8 = "The Windows Imaging Component (WIC) could not be started.";
				return false;
			}

			IWICBitmap* src = nullptr;
			IWICStream* stream = nullptr;
			IWICBitmapEncoder* enc = nullptr;
			IWICBitmapFrameEncode* frame = nullptr;
			HRESULT hr = S_OK;

			// WIC 3 quirk: WICBitmapNoCache is rejected (see header note).
			hr = factory->CreateBitmap ((UINT) w, (UINT) h,
			                            GUID_WICPixelFormat32bppBGRA,
			                            WICBitmapCacheOnDemand, &src);
			if (SUCCEEDED (hr) && src)
				hr = src->CopyPixels (nullptr, (UINT) (w * 4),
				                      (UINT) (w * (size_t) h * 4),
				                      (BYTE*) rgba.data ());
			if (SUCCEEDED (hr))
			{
				hr = factory->CreateStream (&stream);
				if (SUCCEEDED (hr) && stream)
					hr = stream->InitializeFromFilename (outPath.c_str (),
					                                     GENERIC_WRITE);
			}
			if (SUCCEEDED (hr))
				hr = factory->CreateEncoder (GUID_ContainerFormatJpeg, nullptr, &enc);
			if (SUCCEEDED (hr) && enc)
				hr = enc->Initialize (stream, WICBitmapEncoderNoCache);
			if (SUCCEEDED (hr) && enc)
				hr = enc->CreateNewFrame (&frame, nullptr);
			if (SUCCEEDED (hr) && frame)
				hr = frame->Initialize (nullptr);
			if (SUCCEEDED (hr) && frame && src)
			{
				hr = frame->SetResolution (96.0, 96.0);
				if (SUCCEEDED (hr))
				{
					// WIC 3 quirk: SetPixelFormat takes a non-const
					// WICPixelFormatGUID* — copy the constant into a local.
					WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
					hr = frame->SetPixelFormat (&fmt);
				}
				if (SUCCEEDED (hr))
					hr = frame->WriteSource (src, nullptr);
				if (SUCCEEDED (hr))
					hr = frame->Commit ();
			}
			if (SUCCEEDED (hr) && enc)
				hr = enc->Commit ();

			if (FAILED (hr))
			{
				char buf [96];
				sprintf_s (buf, sizeof buf,
				           "The Windows JPEG encoder failed (HRESULT 0x%08lX).",
				           (unsigned long) hr);
				errUtf8 = buf;
				DeleteFileW (outPath.c_str ());
			}

			if (frame) frame->Release ();
			if (enc) enc->Release ();
			if (stream) stream->Release ();
			if (src) src->Release ();
			factory->Release ();
			return SUCCEEDED (hr);
		}
			}

			bool CaptureBestWindow (CapturedImage& out, std::string* errUtf8)
	{
		auto fail = [] (const char* msg, std::string* err) -> bool
		{
			if (err)
				*err = msg;
			return false;
		};

		std::vector<WinInfo>* wins = Leak<std::vector<WinInfo>> ();
		if (!wins)
			return fail ("Out of memory while enumerating windows.", errUtf8);
		enumerateWindows (*wins);
		if (wins->empty ())
			return fail ("No visible windows were found.", errUtf8);

		// Pick: ArchiCAD window with "3D" in the title > other ArchiCAD
		// window > largest window of any kind.
		const WinInfo* best3d = nullptr;
		const WinInfo* bestAc = nullptr;
		const WinInfo* biggest = nullptr;
		for (const WinInfo& wi : *wins)
		{
			const bool ac = isArchiCADWindow (wi.hwnd);
			const bool is3d = ac && titleHas3d (wi.title);

			if (is3d && (!best3d || wi.w * wi.h > best3d->w * best3d->h))
				best3d = &wi;
			if (ac && (!bestAc || wi.w * wi.h > bestAc->w * bestAc->h))
				bestAc = &wi;
			if (!biggest || wi.w * wi.h > biggest->w * biggest->h)
				biggest = &wi;
		}

		const WinInfo* pick = best3d ? best3d : (bestAc ? bestAc : biggest);
		out.windowTitle = pick->title;

		RECT r;
		GetWindowRect (pick->hwnd, &r);

		// v1.0.5 heap guard: LEAKED — the capture buffer (up to ~8 MB at
		// 4K) is never freed. Returning it to the corrupted pool is what
		// poisoned the free list ArchiCAD then walked (crash_20261102_
		// 231140, AV inside ArchiCAD.exe at phase "manual:done").
		std::vector<uint8_t>* rgba = Leak<std::vector<uint8_t>> ();
		if (!rgba)
			return fail ("Out of memory while capturing the window.", errUtf8);
		// 1) Preferred: plain screen blit — no WM_PRINT into ArchiCAD's
		//    D3D view, so no risk of driving ArchiCAD's render code (and
		//    crashing in it), and it is fast.
		bool got = grabScreenRegion (pick->hwnd, r.left, r.top, pick->w, pick->h, *rgba);
		// 2) Fallback: PrintWindow (off-screen or occluded window).
		if (!got)
			got = grabWindow (pick->hwnd, pick->w, pick->h, *rgba);
		if (!got)
			return fail ("The selected window could not be captured (PrintWindow failed).", errUtf8);

		// 3) Downscale oversized captures in the GDI blitter (fast)
		//    before the GDI+ encode — the AI services resize anyway, and
		//    the transfer gets much cheaper.
		int encW = pick->w;
		int encH = pick->h;
		std::vector<uint8_t>* shrunk = Leak<std::vector<uint8_t>> (); // LEAKED ('small' is a macro in rpcndr.h)
		if (shrunk && downscale (rgba->data (), pick->w, pick->h, 1600, *shrunk, encW, encH))
			rgba->swap (*shrunk);

		// GDI+ has no usable in-memory stream in this SDK's public headers,
		// so encode to a temp file and read the bytes back.
		wchar_t tmpDir [MAX_PATH];
		if (GetTempPathW (MAX_PATH, tmpDir) == 0)
			return fail ("Could not determine the temp directory.", errUtf8);
		// LEAKED (was a const local whose destructor freed on return).
		std::wstring* tmpPath = Leak<std::wstring> ();
		if (!tmpPath)
			return fail ("Out of memory while building the temp file path.", errUtf8);
		*tmpPath = std::wstring (tmpDir) + L"ghai_render_capture.jpg";

		std::string* encErr = Leak<std::string> (); // LEAKED
		if (!encErr)
			return fail ("Out of memory.", errUtf8);
		if (!encodeJpegToFile (*rgba, encW, encH, *tmpPath, *encErr))
		{
			DeleteFileW (tmpPath->c_str ());
			return fail (encErr->c_str (), errUtf8);
		}

		bool ok = readFileBytes (*tmpPath, out.jpeg);
		DeleteFileW (tmpPath->c_str ());
		if (!ok)
			return fail ("The JPEG capture file could not be read back.", errUtf8);

		out.width = encW;
		out.height = encH;
		return true;
		}

		// SEH wrapper: PrintWindow on the 3D window sends WM_PRINT into the
		// D3D-backed view and can raise a native exception inside ArchiCAD's
		// render code. __try/__except turns that into a plain error so the
		// add-on reports it instead of taking ArchiCAD down.
		//
		// The __try body must be a POD-only function (no C++ objects needing
		// unwinding) to be legal under /EHsc; the error text is assembled in
		// the outer function.
		namespace
		{
			bool captureGuardedCore (CapturedImage& out, std::string* errUtf8, DWORD& excCode)
			{
				bool ok = false;
				excCode = 0;
				__try
				{
					ok = CaptureBestWindow (out, errUtf8);
				}
				// filter value 1 == EXCEPTION_EXECUTE_HANDLER
				__except (excCode = (DWORD) GetExceptionCode (), 1)
				{
				}
				return ok;
			}
		}

		bool CaptureBestWindowGuarded (CapturedImage& out, std::string* errUtf8)
		{
			DWORD exc = 0;
			bool ok = captureGuardedCore (out, errUtf8, exc);
			if (!ok && errUtf8 && errUtf8->empty () && exc != 0)
				*errUtf8 = "A fatal Windows error (" + std::to_string (exc) +
			           ") occurred while capturing the window.";
			return ok;
		}

		void WarmUpCapture ()
		{
			// Runs on a background thread at add-on startup: pay the
			// one-time WIC startup + a tiny JPEG encode round-trip so the
			// first real capture never stalls the main thread.
			// v1.0.12: the old GDI+ warmup (GdiplusStartup +
			// GetImageEncoders + GDI+ encode) is gone — the GDI+ codec
			// enumeration was the proven heap-corruption source, see the
			// WIC header note in this file.
			// Step logging: if this thread ever dies, the last line in
			// runtime.log pins the exact sub-step.
			AppendLogLine ("warmup: step 1/3 WIC factory start");
			IWICImagingFactory* factory = createWicFactory ();
			if (!factory)
			{
				AppendLogLine ("warmup: WIC factory FAILED - encoding will retry at render time");
				return;
			}
			factory->Release ();

			// v1.0.5 heap guard: LEAKED (worker thread at startup; the thread
			// parks afterwards, so nothing would free these on return anyway).
			std::vector<uint8_t>* px = Leak<std::vector<uint8_t>> ();
			if (px)
				px->assign (8 * 8 * 4, 0);
			wchar_t tmp [MAX_PATH];
			if (GetTempPathW (MAX_PATH, tmp))
			{
				std::wstring* p = Leak<std::wstring> (); // LEAKED
				if (p)
				{
					*p = tmp;
					*p += L"ghai_warmup.jpg";
					AppendLogLine ("warmup: step 2/3 build temp path + encode");
					std::string* err = Leak<std::string> (); // LEAKED
					const bool encOk = px && p && err
						? encodeJpegToFile (*px, 8, 8, *p, *err)
						: false;
					AppendLogLine (encOk ? "warmup: step 3/3 WIC encode OK"
					                     : "warmup: WIC encode failed");
					DeleteFileW (p->c_str ());
				}
			}
		}
}
