//
// GH AI Render — render job manager implementation
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AIRender.hpp"
#include "AICapture.hpp"
#include "AIConfig.hpp"
#include "AIProvider.hpp"
#include "AICrash.hpp"
#include "HeapGuard.hpp"
#include "AIDialogs.hpp"
#include "ResourceIds.hpp"

#include <windows.h>
#include <shellapi.h>
// windows.h renames GetClassInfo to GetClassInfoW. GS declares the real
// method as GetClassInfo, so the macro has to be off while those headers
// are read or the linker looks for a symbol that does not exist.
#pragma push_macro("GetClassInfo")
#undef GetClassInfo
#include <ACAPinc.h>
#include "UniString.hpp"
#include "Location.hpp"
#pragma pop_macro("GetClassInfo")
#include <DG.h>
#include <DGDefs.h>
#include <CH.hpp>
#include <cwchar>
#include <cstdio>
#include <cstring>

namespace GHAIRender
{
	namespace
	{
		std::atomic<RenderJob*> g_job { nullptr };
		std::atomic<bool> g_busy { false };
		std::atomic<int64_t> g_lastAutoStart { 0 };
		// v1.0.15: worker-linger watchdog. Auto renders are fire-and-forget,
		// so a wedged worker (stuck in PrintWindow / network / the capture)
		// would otherwise hold g_busy forever and silently disable every
		// future render. PollWorkerLinger (called on the main thread from
		// the menu command + the view event, a few seconds apart) clears
		// g_busy and surfaces an alert once a worker has outlived a grace
		// period. g_workerStart is the tick the current job started; the
		// job->state atomic is the finality check.
		std::atomic<int64_t> g_workerStart { 0 };
		std::atomic<bool> g_lingerWarned { false };
		// Set by a worker INSIDE its SEH handler (POD store) when a
		// fatal fault kills an AUTO job; surfaced on the main thread
		// (heap-safe there) by MaybeAutoRender / StartManualRender.
		std::atomic<bool> g_workerFault { false };
		// Settings dialog is a nested modal loop on the main thread.
		// A view event dispatched inside it must not start a worker:
		// the worker's PrintWindow would be dispatched by that same
		// nested loop, which is the settings freeze.
		std::atomic<bool> g_settingsModal { false };

		std::mutex g_alertMx;
		// v1.0.9: fixed-size alert queue. The old std::string was
		// written by the worker and COPIED by the main thread (a
		// main-thread allocation + free per alert). A static buffer
		// + atomic flag is heap-free on both sides; the single
		// mutex stays (static storage, no per-call allocation).
		static char g_alertBuf [4096];
		static std::atomic<bool> g_alertSet { false };

		void queueAlert (const char* msg)
		{
			if (!msg)
				return;
			std::lock_guard<std::mutex> lk (g_alertMx);
			int n = (int) strlen (msg);
			if (n >= 4096)
				n = 4093;
			memcpy (g_alertBuf, msg, (size_t) n);
			g_alertBuf [n] = 0;
			g_alertSet.store (true);
		}

		void showPendingAlert ()
		{
			// v1.0.9: zero-heap on the main thread — the message is
			// copied into a stack buffer and converted with a stack
			// buffer; MessageBoxW copies into user32's own heap (NOT
			// the corrupted CRT/tbbmalloc pool) and frees nothing
			// we own.
			char buf [4096];
			bool set = false;
			{
				std::lock_guard<std::mutex> lk (g_alertMx);
				set = g_alertSet.load ();
				if (set)
				{
					g_alertSet.store (false);
					int n = (int) strlen (g_alertBuf);
					if (n > 4095)
						n = 4095;
					memcpy (buf, g_alertBuf, (size_t) n);
					buf [n] = 0;
					g_alertBuf [0] = 0;
				}
			}
			if (!set)
				return;
			wchar_t w [2048];
			int n = MultiByteToWideChar (CP_UTF8, 0, buf, -1, w, 2048);
			if (n > 0)
				MessageBoxW (nullptr, w, L"GH AI Render", MB_OK | MB_ICONWARNING);
		}

		void shellOpenFolder (const std::wstring& file)
		{
			if (file.empty ())
				return;
			// v1.0.9: stack buffer (was a per-call LEAKED wstring).
			// Runs on the main thread (manual result) and the worker
			// (auto result); zero-heap on both.
			wchar_t params [MAX_PATH + 32];
			int n = swprintf (params, (int) (sizeof params / 2), L"/select, \"%s\"", file.c_str ());
			if (n < 0)
				return;
			ShellExecuteW (nullptr, L"open", L"explorer.exe", params, nullptr, SW_SHOWNORMAL);
		}

		std::wstring stampName ()
		{
			SYSTEMTIME t;
			GetLocalTime (&t);
			wchar_t buf[64];
			swprintf (buf, 64, L"view_%04d%02d%02d_%02d%02d%02d.jpg",
			           t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
			return buf;
		}

		bool writeFile (const std::wstring& path, const uint8_t* data, size_t n)
		{
			HANDLE h = CreateFileW (path.c_str (), GENERIC_WRITE, 0, nullptr,
			                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return false;
			DWORD wr = 0;
			BOOL ok = WriteFile (h, data, (DWORD) n, &wr, nullptr);
			CloseHandle (h);
			return ok && (size_t) wr == n;
		}

		// v1.0.9: zero-heap — the path is built in stack buffers via
		// BuildOutputDir (was a per-call pair of LEAKED wstrings) and
		// the line converts into a stack buffer. Called from the
		// worker only (the main-thread command paths no longer log
		// here — the worker logs "MANUAL/AUTO job started" itself).
		void appendLog (const AIConfig* cfg, const std::string& lineUtf8)
		{
			if (!cfg || lineUtf8.empty ())
				return;
			wchar_t dir [MAX_PATH + 128];
			if (!BuildOutputDir (*cfg, dir, (int) (sizeof dir / 2), false))
				return;
			wchar_t path [MAX_PATH + 160];
			int np = swprintf (path, (int) (sizeof path / 2), L"%s\\lastrender.log", dir);
			if (np < 0)
				return;
			wchar_t wline [2048];
			int nw = MultiByteToWideChar (CP_UTF8, 0, lineUtf8.c_str (),
			                              (int) lineUtf8.size (), wline, 2047);
			if (nw <= 0)
				return;
			if (nw > 2046)
				nw = 2046; // room for the newline
			wline [nw] = L'\n';
			HANDLE h = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return;
			SetFilePointerEx (h, { 0, 0 }, nullptr, FILE_END);
			DWORD wr = 0;
			WriteFile (h, wline, (DWORD) ((nw + 1) * 2), &wr, nullptr);
			CloseHandle (h);
		}

		void finishJob (RenderJob* job, bool workerDeletes)
		{
			(void) workerDeletes;
			int st = job->state.load ();
			if (job->autoMode)
			{
				if (st == RenderJob::Done && job->openResult)
					shellOpenFolder (job->outPath);
				else if (st == RenderJob::Failed && !job->error.empty ())
					queueAlert (job->error.c_str ());
			}
			g_busy.store (false);
			g_job.store (nullptr);
			// v1.0.15: the worker is final — disarm the linger watchdog.
			g_workerStart.store (0);
			g_lingerWarned.store (false);
			// LAST: from here the worker never touches the job again.
			// v1.0.4: the job is NEVER deleted (heap guard — freeing it
			// would draw on the corrupted global pool; a bounded leak
			// per render is safer). Bookkeeping is reset so the next
			// render can start; ownership of the (leaked) job no one
			// needs it any more.
			job->finished.store (true);
		}

		static void runJob (RenderJob* job)
		{
			bool workerDeletes = job->autoMode;
			try
			{
				// v1.0.4 heap guard: nothing in this function frees a
				// heap block when it returns — the old worker locals
				// (AIConfig strings, the ~350 KB ProviderResult vector)
				// were destroyed on THIS thread at runJob's return, and
				// a worker free on the corrupted pool was the
				// 2026-10-28 crash class. Every heap owner below is
				// either the (leaked) job or a leaked heap object.
				AIConfig* cfg = new (std::nothrow) AIConfig; // intentionally leaked
				if (!cfg)
				{
					job->error = "Could not allocate the render job config.";
					job->setState (RenderJob::Failed);
					finishJob (job, workerDeletes);
					return;
				}
				job->error.clear ();
				if (!AIConfig::load (*cfg, &job->error))
				{
					job->error = "Could not load AI Render config: " + job->error;
					job->setState (RenderJob::Failed);
					finishJob (job, workerDeletes);
					return;
				}
				cfg->computeProvider ();
				// v1.0.9: the worker is the ONE thread that reads the
				// config for the job; it publishes openResult into the
				// (static) job before any final state, so both the manual
				// teardown (main) and the auto finish (worker) read it.
				job->openResult = cfg->openResult;
				if (cfg->provider == AIConfig::ProviderNone)
				{
					job->error = "No AI provider is configured.\nOpen Options > GH AI Render > AI Render Settings... and enter an API key.";
					job->setState (RenderJob::Failed);
					finishJob (job, workerDeletes);
					return;
				}
				job->providerLabel = cfg->providerName ();
				SetPhase ("worker:config");
				appendLog (cfg, std::string (job->autoMode ? "AUTO job started" : "MANUAL job started") +
			           " | provider: " + job->providerLabel);

				// v1.0.9: ALL jobs (auto + manual) capture on the WORKER
				// thread when a reference image is wanted — the main
				// thread performs no capture at all (zero-heap policy:
				// the capture's window list + multi-MB buffers are main-
				// thread pool operations when done in the command
				// handler). The SEH guard around the print path is
				// unchanged; for manual jobs the progress modal pumps the
				// main-thread queue, so the WM_PRINT sent into ArchiCAD's
				// window is dispatched normally.
				if (job->captureNeeded && cfg->useRef && job->capturePath[0] != 0)
				{
					job->setState (RenderJob::Capturing);
					SetPhase ("worker:capture");
					job->error.clear ();
					HANDLE hf = CreateFileW (job->capturePath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
					DWORD sz = hf == INVALID_HANDLE_VALUE ? 0 : GetFileSize (hf, nullptr);
					bool loaded = false;
					if (hf != INVALID_HANDLE_VALUE && sz > 1024 && sz < 40u * 1024u * 1024u)
					{
						job->capture.jpeg.resize (sz);
						DWORD rd = 0;
						loaded = ReadFile (hf, job->capture.jpeg.data (), sz, &rd, nullptr) && rd == sz;
						if (!loaded)
							job->capture.jpeg.clear ();
					}
					if (hf != INVALID_HANDLE_VALUE)
						CloseHandle (hf);
					if (!loaded)
					{
						job->error = "The 3D window picture could not be read back.";
						job->setState (RenderJob::Failed);
						appendLog (cfg, "FAILED (capture): picture file");
						finishJob (job, workerDeletes);
						return;
					}
					job->capture.windowTitle = L"3D model window";
					job->capture.width = 0;
					job->capture.height = 0;
					const uint8_t* jp = job->capture.jpeg.data ();
					const size_t jn = job->capture.jpeg.size ();
					size_t i = 2;
					while (i + 9 < jn && jp[0] == 0xFF && jp[1] == 0xD8)
					{
						if (jp[i] != 0xFF) { ++i; continue; }
						const uint8_t m = jp[i + 1];
						if (m == 0xC0 || m == 0xC1 || m == 0xC2)
						{
							job->capture.height = (jp[i + 5] << 8) | jp[i + 6];
							job->capture.width = (jp[i + 7] << 8) | jp[i + 8];
							break;
						}
						if (m == 0xD8 || m == 0xD9 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) { i += 2; continue; }
						const int len = (jp[i + 2] << 8) | jp[i + 3];
						if (len < 2) break;
						i += (size_t) 2 + (size_t) len;
					}
					appendLog (cfg, "captured: archicad picture");
					char cbuf [160];
					snprintf (cbuf, sizeof cbuf, "capture: archicad 3D picture %dx%d, jpeg %u bytes",
					          job->capture.width, job->capture.height, (unsigned) job->capture.jpeg.size ());
					AppendLogLine (cbuf);
					if (cfg->saveCapture)
					{
					wchar_t capDir [MAX_PATH];
					capDir[0] = 0;
					if (cfg->saveWithPlan && job->planDir[0] != 0)
					{
						if (swprintf (capDir, MAX_PATH, L"%s", job->planDir) < 0)
							capDir[0] = 0;
					}
					else if (!BuildOutputDir (*cfg, capDir, MAX_PATH, true))
						capDir[0] = 0;
					if (capDir[0] != 0)
					{
						SYSTEMTIME st;
						GetLocalTime (&st);
						wchar_t capOut [MAX_PATH];
						if (swprintf (capOut, MAX_PATH, L"%s\\capture_%04d%02d%02d_%02d%02d%02d.jpg",
						              capDir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond) > 0
						    && CopyFileW (job->capturePath, capOut, FALSE))
						{
							char saved [MAX_PATH * 3];
							saved[0] = 0;
							WideCharToMultiByte (CP_UTF8, 0, capOut, -1, saved, (int) sizeof saved, nullptr, nullptr);
							char sbuf [MAX_PATH * 3 + 32];
							snprintf (sbuf, sizeof sbuf, "capture saved: %s", saved);
							AppendLogLine (sbuf);
						}
						else
							AppendLogLine ("capture saved: FAILED");
					}
					}
				}
				else if (job->captureNeeded && cfg->useRef)
				{
					job->setState (RenderJob::Capturing);
					SetPhase ("worker:capture");
					Sleep (1000);
					job->error.clear ();
					if (!job->viewHwnd)
					{
						job->error = "Open the 3D window, click in it, and render again.";
						job->setState (RenderJob::Failed);
						appendLog (cfg, "FAILED (capture): no 3D view hwnd");
						finishJob (job, workerDeletes);
						return;
					}
					if (!CaptureBestWindowGuarded (job->capture, &job->error, (HWND) job->viewHwnd))
					{
						job->error = std::string (job->autoMode ? "Auto AI render: " : "AI render: ")
						             + "could not capture the 3D view. " + job->error;
						job->setState (RenderJob::Failed);
						appendLog (cfg, "FAILED (auto capture): " + job->error);
						finishJob (job, workerDeletes);
						return;
					}
					appendLog (cfg, job->capture.ok () ? "captured: ok" : "captured: fail");
					if (job->capture.ok ())
					{
						char title [180];
						title[0] = 0;
						WideCharToMultiByte (CP_UTF8, 0, job->capture.windowTitle.c_str (), -1,
						                     title, (int) sizeof title, nullptr, nullptr);
						title[(sizeof title) - 1] = 0;
						char cbuf [320];
						snprintf (cbuf, sizeof cbuf, "capture: \"%s\" %dx%d, jpeg %u bytes",
						          title, job->capture.width, job->capture.height,
						          (unsigned) job->capture.jpeg.size ());
						AppendLogLine (cbuf);

						// Optional testing copy of the picture sent to the AI.
						if (cfg->saveCapture)
						{
						wchar_t capDir [MAX_PATH];
						capDir[0] = 0;
						if (cfg->saveWithPlan && job->planDir[0] != 0)
						{
							if (swprintf (capDir, MAX_PATH, L"%s", job->planDir) < 0)
								capDir[0] = 0;
						}
						else if (!BuildOutputDir (*cfg, capDir, MAX_PATH, true))
							capDir[0] = 0;
						if (capDir[0] != 0)
						{
							SYSTEMTIME st;
							GetLocalTime (&st);
							wchar_t capPath [MAX_PATH];
							if (swprintf (capPath, MAX_PATH,
							              L"%s\\capture_%04d%02d%02d_%02d%02d%02d.jpg",
							              capDir, st.wYear, st.wMonth, st.wDay,
							              st.wHour, st.wMinute, st.wSecond) > 0
							    && writeFile (capPath, job->capture.jpeg.data (), job->capture.jpeg.size ()))
							{
								char saved [MAX_PATH * 3];
								saved[0] = 0;
								WideCharToMultiByte (CP_UTF8, 0, capPath, -1, saved, (int) sizeof saved, nullptr, nullptr);
								char sbuf [MAX_PATH * 3 + 32];
								snprintf (sbuf, sizeof sbuf, "capture saved: %s", saved);
								AppendLogLine (sbuf);
							}
							else
								AppendLogLine ("capture saved: FAILED");
						}
						}
					}
				}
				else if (job->captureNeeded && !cfg->useRef)
				{
					// No capture at all: skip the settle delay too.
					appendLog (cfg, "no reference image (use_reference_image is off)");
				}

				if (job->cancel.load ())
				{
					job->setState (RenderJob::Cancelled);
					finishJob (job, workerDeletes);
					return;
				}
				job->windowTitle = WToU8 (job->capture.windowTitle);
				job->setState (RenderJob::Calling);
				SetPhase ("worker:http");

				const std::vector<uint8_t>* ref = (cfg->useRef && job->capture.ok ()) ? &job->capture.jpeg : nullptr;
				// Leaked: its ~350 KB image vector must never be freed on
				// this thread (heap guard — see the note at the top).
				ProviderResult* res = new (std::nothrow) ProviderResult;
				if (!res)
				{
					job->error = "Could not allocate the render result buffer.";
					job->setState (RenderJob::Failed);
					finishJob (job, workerDeletes);
					return;
				}
				switch (cfg->provider)
				{
					case AIConfig::ProviderOpenAI: *res = RenderOpenAI (*cfg, ref); break;
					case AIConfig::ProviderStability: *res = RenderStability (*cfg, ref); break;
					case AIConfig::ProviderCustom: *res = RenderCustom (*cfg, ref); break;
					default: res->error = "No provider selected."; break;
				}

				if (job->cancel.load ())
				{
					job->setState (RenderJob::Cancelled);
					appendLog (cfg, "CANCELLED (after AI call)");
					finishJob (job, workerDeletes);
					return;
				}
				if (!res->ok)
				{
					job->error = "AI service error: " + res->error;
					job->setState (RenderJob::Failed);
					appendLog (cfg, "FAILED (AI service): " + job->error);
					finishJob (job, workerDeletes);
					return;
				}

				job->setState (RenderJob::Saving);
				SetPhase ("worker:save");
				wchar_t outPath [MAX_PATH + 16];
				outPath[0] = 0;
				if (cfg->saveWithPlan)
				{
					// The folder was resolved on the main thread, next
					// to the open plan. The worker only writes the file.
					if (job->planDir[0] == 0)
					{
						job->error = "Save the plan first. With this option on, the image goes in an AI-Images folder next to the .pln.";
						job->setState (RenderJob::Failed);
						appendLog (cfg, "FAILED (save): no plan folder");
						finishJob (job, workerDeletes);
						return;
					}
					SYSTEMTIME st;
					GetLocalTime (&st);
					wchar_t stamp [64];
					swprintf (stamp, 64, L"view_%04d%02d%02d_%02d%02d%02d.jpg",
					          st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
					if (swprintf (outPath, MAX_PATH, L"%s\\%s", job->planDir, stamp) < 0)
					{
						job->error = "The AI-Images path is too long.";
						job->setState (RenderJob::Failed);
						finishJob (job, workerDeletes);
						return;
					}
				}
				else
				{
					// v1.0.5 heap guard: LEAKED path strings (the old locals were
					// freed on this thread at runJob's return).
					std::wstring* dir = Leak<std::wstring> ();
					std::wstring* full = Leak<std::wstring> ();
					if (!dir || !full)
					{
						job->error = "Could not allocate the output file path.";
						job->setState (RenderJob::Failed);
						finishJob (job, workerDeletes);
						return;
					}
					*dir = cfg->outputDirPath (true);
					full->reserve (dir->size () + 40);
					*full = *dir;
					*full += L"\\";
					*full += stampName ();
					const size_t np = full->size () < MAX_PATH ? full->size () : MAX_PATH;
					memcpy (outPath, full->data (), np * 2);
					outPath [np] = 0;
				}
				if (!writeFile (outPath, res->image.data (), res->image.size ()))
				{
					job->error = "Could not write the rendered image to:\n" + WToU8 (outPath);
					job->setState (RenderJob::Failed);
					appendLog (cfg, "FAILED (save): " + job->error);
					finishJob (job, workerDeletes);
					return;
				}
				job->outPath = outPath;
				// Park the big image block in the (leaked) job so it is
				// never freed on this thread.
				job->lastImage = std::move (res->image);
				appendLog (cfg, job->providerLabel + " | window: " + job->windowTitle +
			           " | saved: " + WToU8 (outPath));
				job->setState (RenderJob::Done);
				SetPhase ("worker:done");
				finishJob (job, workerDeletes);
			}
			catch (...)
			{
				job->error = "Unexpected error while rendering.";
				job->setState (RenderJob::Failed);
				SetPhase ("worker:exception");
				finishJob (job, workerDeletes);
			}
		}

		// Worker entry point: SEH guard around the C++ job body.
		// If a fatal Windows fault (observed: tbbmalloc free-list AVs on
		// a fresh thread's first small allocation) hits an unguarded
		// allocation, the handler does POD-only work (no heap - the
		// thread's own allocator state may be dirty), then PARKS the
		// thread: returning would run the CRT thread cleanup, which
		// releases the thread's tbbmalloc spans to the corrupted global
		// pool and raises a second, unguarded fault
		// (crash_20261029_071008). A parked thread is inert forever.
		DWORD WINAPI workerThread (LPVOID pv)
		{
			RenderJob* job = (RenderJob*) pv;
			DWORD exc = 0;
			__try
			{
				runJob (job);
			}
			__except (exc = GetExceptionCode (), EXCEPTION_EXECUTE_HANDLER)
			{
				GHAIRender::RecordFault (exc, "worker");
				job->faultCode.store (exc);
				job->state.store (RenderJob::Failed);
				// POD-safe (atomic load + kernel PostMessage, no heap):
				// let the progress dialog see the fault too.
				UiPostJobState (RenderJob::Failed);
				job->cv.notify_all ();
				if (job->autoMode)
				{
					// Release the busy lock WITHOUT touching the heap
					// and surface the failure on the main thread later.
					g_busy.store (false);
					g_job.store (nullptr);
					g_workerFault.store (true);
				}
				else
				{
					// Manual fault: release the busy lock too — the main
					// thread is in teardown polling finished (set below),
					// so no new job can race in. Without this a faulted
					// MANUAL job would block every future render forever.
					g_busy.store (false);
				}
				job->finished.store (true);
			}
			// The thread must NEVER return: CRT thread-exit cleanup releases
			// this thread's tbbmalloc spans into the corrupted global pool
			// and raises a second, unguarded fault AFTER our __try has been
			// popped (2026-10-29 20:57: the job finished and the image was
			// saved, then thread-exit killed the process). Parking is inert
			// (one wait, zero CPU) and costs a few KB per finished render —
			// the same guard the warmup thread uses.
			GHAIRender::ParkThread (exc
				? "worker: FAULT caught - parking thread (see runtime.log)"
				: "worker: job finished - parking thread (thread-exit heap guard)");
			return 0; // unreachable
		}

	// v1.0.9: ONE static job, reused for every render (never deleted,
	// never re-allocated). The old per-render `new RenderJob` (and
	// its nested CapturedImage vectors + strings) was a main-thread
	// pool operation on EVERY manual render. Static storage:
	// constructed once at process load; the per-render reset below is
	// clear()/store() only — no allocation AND no free (clear keeps
	// capacity).
	static RenderJob g_theJob;

		// Starts the worker and RETURNS the job (nullptr on failure).
		// v1.0.9: the job is the STATIC g_theJob, reset in place
		// (zero heap). The worker loads the config AND captures (when
		// use_reference_image is on) — the main thread does no config
		// or capture work at all.
		// "<folder of the open .pln>\AI-Images". Called on the main
		// thread only. The API hands back heap objects; they are
		// detached and left allocated so the destructor does not free
		// them into the shared allocator.
		bool PlanImagesDir (wchar_t* out, int wcap, bool create, char* err, int errCap)
		{
			if (out && wcap > 0)
				out[0] = 0;
			if (err && errCap > 0)
				err[0] = 0;
			API_ProjectInfo info;
			const GSErrCode gs = ACAPI_ProjectOperation_Project (&info);
			GS::UniString* path = info.projectPath;
			IO::Location* loc = info.location;
			IO::Location* locTeam = info.location_team;
			GS::UniString* pname = info.projectName;
			info.projectPath = nullptr;
			info.location = nullptr;
			info.location_team = nullptr;
			info.projectName = nullptr;
			(void) loc;
			(void) locTeam;
			(void) pname;
			const bool untitled = info.untitled;
			if (gs != NoError || untitled || path == nullptr || path->GetLength () == 0)
			{
				if (err && errCap > 0)
					snprintf (err, errCap,
					         "Save the plan first. With this option on, the image goes in an AI-Images folder next to the .pln.");
				return false;
			}
			const USize n = path->GetLength ();
			if (n == 0 || n >= MAX_PATH)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "The plan path is too long to save beside it.");
				return false;
			}
			wchar_t file [MAX_PATH];
			for (USize i = 0; i < n; ++i)
				file[i] = (wchar_t) (GS::UniChar::Layout) path->GetChar ((UIndex) i);
			file[n] = 0;
			wchar_t* slash = wcsrchr (file, L'\\');
			if (!slash)
				slash = wcsrchr (file, L'/');
			if (!slash || slash == file)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "The plan path has no folder, so AI-Images cannot be created beside it.");
				return false;
			}
			*slash = 0;
			if (swprintf (out, (size_t) wcap, L"%s\\AI-Images", file) < 0)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "The AI-Images path is too long.");
				return false;
			}
			if (!create)
				return true;
			// The plan's own folder is already there. Only AI-Images is new.
			if (GetFileAttributesW (out) == INVALID_FILE_ATTRIBUTES &&
			    !CreateDirectoryW (out, nullptr) &&
			    GetLastError () != ERROR_ALREADY_EXISTS)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "Could not create the AI-Images folder next to the plan.");
				return false;
			}
			return true;
		}

		// Main thread. Archicad writes the current 3D window to a JPEG.
		// A GDI blit of DGUserItemClass comes back black because the
		// OpenGL picture is not in the window's GDI buffer. The Location
		// is leaked: freeing a GS object on this thread is what corrupts
		// the process heap.
		bool Export3DPicture (wchar_t* outPath, int outCap, char* err, int errCap)
		{
			if (err && errCap > 0)
				err[0] = 0;
			if (!outPath || outCap < 16)
				return false;
			outPath[0] = 0;
			wchar_t tmp [MAX_PATH];
			if (GetTempPathW (MAX_PATH, tmp) == 0)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "Could not find a temp folder for the 3D window picture.");
				return false;
			}
			if (swprintf (outPath, outCap, L"%sghai_3dview.jpg", tmp) < 0)
			{
				outPath[0] = 0;
				if (err && errCap > 0)
					snprintf (err, errCap, "The temp path for the 3D window picture is too long.");
				return false;
			}
			DeleteFileW (outPath);

			GS::UniString* path = new (std::nothrow) GS::UniString ();
			IO::Location* loc = path ? new (std::nothrow) IO::Location () : nullptr;
			if (!path || !loc)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "Could not prepare the 3D window picture path.");
				return false;
			}
			for (const wchar_t* p = outPath; *p; ++p)
				path->Append ((GS::UniChar) *p);
			loc->Set (*path);

			API_FileSavePars fsp = {};
			fsp.fileTypeID = APIFType_JPEGFile;
			fsp.file = loc;
			API_SavePars_Picture pic = {};
			pic.colorDepth = APIColorDepth_TC24;
			pic.dithered = false;
			pic.view2D = false;
			pic.crop = false;
			pic.keepSelectionHighlight = false;

			AppendLogLine ("3D window: ACAPI_ProjectOperation_Save JPEG (view2D=false)");
			const GSErrCode se = ACAPI_ProjectOperation_Save (&fsp, &pic);
			char logb [120];
			snprintf (logb, sizeof logb, "3D window: picture save err=%d", (int) se);
			AppendLogLine (logb);
			if (se != NoError)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "ArchiCAD could not save the 3D window as a picture (error %d).", (int) se);
				return false;
			}
			WIN32_FILE_ATTRIBUTE_DATA fad;
			if (!GetFileAttributesExW (outPath, GetFileExInfoStandard, &fad) || fad.nFileSizeLow < 1024)
			{
				if (err && errCap > 0)
					snprintf (err, errCap, "ArchiCAD did not write the 3D window picture.");
				return false;
			}
			return true;
		}

		RenderJob* startJob (bool autoMode, bool captureNeeded, const wchar_t* planDir = nullptr, void* viewHwnd = nullptr, const wchar_t* capturePath = nullptr)
		{
			if (g_busy.load ())
				return nullptr;

			RenderJob* job = &g_theJob;
			job->autoMode = autoMode;
			job->captureNeeded = captureNeeded;
			job->viewHwnd = viewHwnd;
			job->capturePath[0] = 0;
			if (capturePath && capturePath[0])
				wcscpy_s (job->capturePath, capturePath);
			job->planDir[0] = 0;
			if (planDir && planDir[0])
				wcscpy_s (job->planDir, planDir);
			job->openResult = false; // worker publishes from its own config
			job->error.clear ();       // clear(): no free (capacity kept)
			job->outPath.clear ();
			job->providerLabel.clear ();
			job->windowTitle.clear ();
			job->lastImage.clear ();
			job->capture.jpeg.clear ();
			job->capture.windowTitle.clear ();
			job->capture.width = 0;
			job->capture.height = 0;
			job->cancel.store (false);
			job->faultCode.store (0);
			job->finished.store (false);
			job->workerDeletes.store (false);
			job->state.store (RenderJob::Queued);

			g_job.store (job);
			g_busy.store (true);
			// v1.0.15: arm the linger watchdog — this is the moment the worker
			// starts; PollWorkerLinger times out from here if it outlives the
			// grace period (finality is read from job->state).
			g_workerStart.store ((int64_t) GetTickCount64 ());
			g_lingerWarned.store (false);

			HANDLE h = CreateThread (nullptr, 0, workerThread, job, 0, nullptr);
			if (!h)
			{
				g_busy.store (false);
				g_job.store (nullptr);
				job->finished.store (true);
				char b [256];
				snprintf (b, sizeof b, "Could not start the render thread (Win32 error %lu).",
				         (unsigned long) GetLastError ());
				if (!autoMode)
					queueAlert (b);
				return nullptr;
			}
			CloseHandle (h);
			return job;
			}

			// SEH-guarded progress modal. POD-only body (MSVC: a function
			// containing __try may not declare C++ objects that require
			// unwinding). A heap fault INSIDE the DG modal loop — observed
			// on the cancel-click path, main thread, 2026-11-02 07:06
			// (AC's own SEH swallowed the exception: no crash report was
			// written and the process died) — is caught here so the job
			// is still released below and the command handler returns.
	static bool runProgressModalGuarded (RenderJob* job)
	{
		__try
		{
			RunProgressModal (job);
			return true;
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			GHAIRender::RecordFault (GetExceptionCode (), "manual:modal");
			GHAIRender::AppendLogLine ("manual:modal FAULT caught - continuing to teardown");
			return false;
		}
	}

	// v1.0.14: BOUNDED, PUMPING, CANCELLABLE main-thread wait.
	//
	// This is the core of the v1.0.13-freeze fix. It runs on the MAIN
	// thread and does two things at once:
	//   1. Pumps the main thread's message queue (PeekMessageW +
	//      DispatchMessageW), so ArchiCAD's own messages — a Save, the
	//      user's 2D/3D edits, window messages — are dispatched and
	//      COMPLETED while we wait. (This is the opposite of the
	//      v1.0.12/13 nested cv.wait_final, which blocked the main thread
	//      without pumping, so a Save could not finish and deadlocked.)
	//   2. Exits as soon as the worker signals a final state (the job's
	//      state atomic) or a 120 s cap is reached — so the main thread
	//      never parks longer than the render, and a wedged worker cannot
	//      hang it.
	//
	// While the main thread is here, the worker is the ONLY thread
	// touching job state; the main thread only READS the atomic state and
	// pumps messages (zero-heap, zero allocation). The progress window
	// stays visible (the loop keeps pumping its messages) and is closed
	// by the caller at teardown.
	//
	// POD-only body: no C++ objects that require unwinding are declared in
	// this scope (MSVC /EHsc rule), so it can be __try-guarded by the
	// caller if desired. Returns true if a final state was reached, false
	// on the timeout cap (the worker is still running; the caller tears
	// down as it does for a cancelled job).
	static bool waitRenderPumping (RenderJob* job)
	{
		// v1.0.15: MANUAL renders only. The bounded pumping wait is safe
		// here because the main thread is in OUR OWN message loop (the
		// command handler) and ArchiCAD's own loop is NOT running
		// concurrently — so a dispatch can only touch the progress
		// window, never ArchiCAD mid-operation.
		//
		// It must NEVER be used on the AUTO path. MaybeAutoRender is
		// called from the view-event notification, i.e. IN THE MIDDLE of
		// ArchiCAD's own view processing. Pumping there runs a SECOND,
		// nested message loop with its own DispatchMessageW, so a
		// cross-thread message (the worker's capture fallback sends
		// WM_PRINT into ArchiCAD's window via PrintWindow, AICapture
		// grabWindow) can be dispatched while ArchiCAD's OUTER loop is
		// still executing its view operation — classic re-entrancy that
		// wedged the save path (2026-11-20 07:12 hang: ObjectDatabase +
		// InputOutput file code, after an auto render). Auto renders are
		// fire-and-forget (v1.0.13 behaviour), which is safe because the
		// main thread is genuinely idle, and the worker-linger watchdog
		// (below) now covers a wedged worker.
		const int64_t capMs = 120000; // 120 s hard cap
		int64_t waited = 0;
		while (!RenderJob::isFinal (job->state.load ()))
		{
			MSG m;
			while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE))
			{
				TranslateMessage (&m);
				DispatchMessageW (&m);
				// The job may have finished while dispatching (the worker's
				// state push is a PostMessage we just drained). Re-check
				// before sleeping.
				if (RenderJob::isFinal (job->state.load ()))
					return true;
			}
			// No pending message: a short sleep so the pump does not spin
			// the CPU while the worker is mid-HTTP-call.
			Sleep (20);
			waited += 20;
			if (waited >= capMs)
			{
				GHAIRender::AppendLogLine ("manual:wait 120 s cap - worker still running, tearing down");
				return false;
			}
		}
		return true;
	}

	// Post-render result alert (no __try: C++ objects allowed here).
	// v1.0.6: native MessageBoxW instead of DGLib DGAlert — the DGLib
	// alert's close path freed its GS::UniString item text (CRT heap)
	// in ArchiCAD's own string code and froze AC on 2026-11-03.
	static void showJobResultAlert (RenderJob* job)
	{
		int st = job->state.load ();
		if (st == RenderJob::Failed && !job->error.empty ())
		{
			ShowAlertNative (job->error.c_str ());
		}
		else if (st == RenderJob::Failed && job->faultCode.load ())
		{
			char mbuf [320];
			sprintf (mbuf, "A fatal Windows error (0x%08lX) occurred in the render worker (process heap fault). "
			             "ArchiCAD continues; details are in runtime.log.",
			         (unsigned long) job->faultCode.load ());
			ShowAlertNative (mbuf);
		}
	}

	// SEH-guarded teardown of a manual job. POD-only body. v1.0.14: the
	// job is a STATIC object reused for every render (nothing to delete).
	// Teardown also CLOSES the progress window the caller's pumping wait
	// kept visible (FindWindowW + DestroyWindow on the main thread — safe:
	// we are on the main thread and the worker has stopped touching the
	// job by the time the state is final). The old unguarded `delete job`
	// was a heap draw on the corrupted global pool (2026-11-02 07:06
	// cancel-click crash); v1.0.9 removed the delete entirely.
	static void teardownManualJob (RenderJob* job)
	{
		__try
		{
			// Close the progress window (main-thread window). FindWindowW
			// finds it by its class name — no shared global needed (the
			// window is static to AIDialogs.cpp). No-op if not present.
			HWND ph = FindWindowW (L"GHAI_Progress", nullptr);
			if (ph && IsWindow (ph))
				DestroyWindow (ph); // the v1.0.13 auto-close timers are gone

			if (!RenderJob::isFinal (job->state.load ()))
			{
				// The 120 s cap was hit (or the user cancelled while the
				// worker is still running): hand the bookkeeping to the
				// worker and do NOT wait. The worker finishes the HTTP call
				// and resets state; the job (static) is reused next render.
				job->workerDeletes.store (true);
				g_busy.store (false);
				GHAIRender::AppendLogLine ("manual:teardown done (worker still running; not waiting)");
				return;
			}
			// The worker's tail (finishJob) is sub-millisecond; wait for it
			// briefly, then read the result.
			for (int i = 0; i < 10000 && !job->finished.load (); ++i)
				Sleep (1);
			if (!job->finished.load ())
			{
				// Practically unreachable. Hand bookkeeping to the worker so
				// the job is never touched again from here.
				job->workerDeletes.store (true);
				g_busy.store (false);
				return;
			}
			if (job->state.load () == RenderJob::Done && job->openResult)
				shellOpenFolder (job->outPath);
			else
				showJobResultAlert (job);
			// v1.0.9: the job is a static object (reused, never freed).
			GHAIRender::AppendLogLine ("manual:teardown done (static job reused)");
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			GHAIRender::RecordFault (GetExceptionCode (), "manual:teardown");
			GHAIRender::AppendLogLine ("manual:teardown FAULT - job leaked, continuing");
			g_busy.store (false);
			g_job.store (nullptr);
		}
	}
}

	bool IsBusy ()
	{
		return g_busy.load ();
	}

	// v1.0.15: MAIN-thread worker-linger watchdog. Called from the menu
	// command and the view event (both fire regularly). If a worker has
	// been running longer than the grace period without reaching a final
	// state, it is wedged (stuck in PrintWindow / network / capture) —
	// clear g_busy so future renders can start, and surface an alert ONCE
	// so the user is told the render will not come back this session.
	// POD-safe-ish: uses atomics + the zero-heap alert queue only.
	void PollWorkerLinger ()
	{
		if (!g_busy.load ())
			return;
		int64_t started = g_workerStart.load ();
		if (started <= 0)
			return;
		int64_t age = (int64_t) GetTickCount64 () - started;
		const int64_t graceMs = 180000; // 3 min: generous for a slow AI call
		if (age < graceMs)
			return;
		// Still busy and past the grace period. Check the current job's
		// state: if it never reached final, the worker is wedged.
		RenderJob* job = g_job.load ();
		if (job && RenderJob::isFinal (job->state.load ()))
			return; // final — finishJob will clear g_busy; not a linger
		if (g_lingerWarned.exchange (true))
			return; // already told the user once
		g_busy.store (false); // unblock future renders (worker keeps its state)
		GHAIRender::AppendLogLine ("auto: worker-linger watchdog - wedged worker released, renders unblocked");
		queueAlert ("An AI render has been running for over 3 minutes and appears stuck. It was released so ArchiCAD stays responsive; it will not finish this session.");
	}

	void StartManualRender ()
	{
		// v1.0.15: unblock a wedged worker from a prior (auto) render
		// before starting, so the busy check below sees a clean state.
		PollWorkerLinger ();
		// Pick up any fault flag a previous (auto) worker left behind
		// before showing the user's normal queue.
		if (g_workerFault.exchange (false))
			queueAlert ("An auto AI render failed: a fatal Windows error occurred in the "
			            "render worker (process heap fault - see runtime.log).");
		showPendingAlert (); // surface any queued auto-mode error first

		// Visible feedback instead of a silent no-op: a render already
		// running (auto or manual) used to make the command vanish,
		// which read as "the render did not start at all".
		if (g_busy.load ())
		{
			ShowAlertNative ("A render is already in progress.\n\nWait for it to finish (or cancel it) and try again.");
			return;
		}

		// v1.0.9: the main thread performs ZERO CRT-heap operations
		// for the whole manual render. No config load (the worker
		// loads its own copy), no capture (the worker captures, as
		// auto jobs always did — SEH-guarded; the progress modal
		// pumps the main-thread queue so the WM_PRINT is dispatched).
		// The main thread only: starts the worker, pumps the
		// zero-heap progress modal, and shows the zero-heap result.
		SetPhase ("manual:start");
		// The plan folder is resolved here, on the main thread, before
		// the worker starts. Archicad's project API is not for the worker.
		wchar_t planDir [MAX_PATH];
		planDir[0] = 0;
		wchar_t capPath [MAX_PATH];
		capPath[0] = 0;
		void* viewHwnd = nullptr;
		{
			char lerr [256];
			if (!AIConfig::MainConfigLoad (lerr, (int) sizeof lerr))
			{
				char mbuf [600];
				snprintf (mbuf, sizeof mbuf, "Could not load AI Render config:\n\n%.200s", lerr);
				ShowAlertNative (mbuf);
				return;
			}
			if (AIConfig::MainConfig ().useRef)
			{
				char verr [300];
				viewHwnd = Find3DViewWindow (verr, (int) sizeof verr);
				if (!viewHwnd)
				{
					ShowAlertNative (verr[0] ? verr : "Open the 3D window, click in it, and render again.");
					return;
				}
				if (!Export3DPicture (capPath, MAX_PATH, verr, (int) sizeof verr))
				{
					ShowAlertNative (verr[0] ? verr : "ArchiCAD could not save the 3D window picture.");
					return;
				}
			}
			if (AIConfig::MainConfig ().saveWithPlan)
			{
				char perr [300];
				if (!PlanImagesDir (planDir, MAX_PATH, true, perr, (int) sizeof perr))
				{
					ShowAlertNative (perr[0] ? perr : "Could not use the plan folder.");
					return;
				}
			}
		}
		RenderJob* job = startJob (false, /*captureNeeded=*/true, planDir, viewHwnd, capPath);
		if (!job)
		{
			showPendingAlert ();
			return;
		}

		SetPhase ("manual:modal");
		runProgressModalGuarded (job); // creates the progress window (no nested loop)

		// v1.0.14: the KEY step. After the progress window is up, the main
		// thread runs a BOUNDED, PUMPING, CANCELLABLE wait for the worker
		// to reach a final state (or the 120 s cap). While here it pumps
		// the main-thread message queue, so a Save and the user's 2D/3D
		// edits dispatch and complete normally — the worker is the only
		// thread touching job state, and the add-on goes back to fully idle
		// the instant the render ends. (v1.0.13 returned to ArchiCAD's
		// loop with the worker still running; that overlap deadlocked the
		// save path.)
		SetPhase ("manual:wait");
		waitRenderPumping (job);

		SetPhase ("manual:teardown");
		teardownManualJob (job); // closes the progress window + shows the result
		SetPhase ("manual:done");
	}

	// Called from the Project Navigator view-event notification — i.e.
	// on the MAIN thread, in the middle of ArchiCAD's own view
	// processing. Everything heavy (the window capture in particular)
	// is deferred to the worker thread: capturing here stalled the UI
	// for several seconds on every view open/update, which tripped
	// Windows hang detection and left freshly opened 3D document
	// windows with a broken menu bar.
	void SetSettingsModal (bool open)
	{
		g_settingsModal.store (open);
	}

	void MaybeAutoRender ()
	{
		// The settings dialog's DialogBoxParamW is already a nested
		// DispatchMessage loop. Starting an auto render from a view
		// event inside it lets the worker's capture (PrintWindow ->
		// WM_PRINT) be dispatched while ArchiCAD is still inside the
		// menu command. Queue nothing and return; the next view event
		// after the dialog has closed can render.
		if (g_settingsModal.load ())
			return;

		// v1.0.15: first check for a wedged worker from a prior (auto)
		// render and unblock it — cheap atomic check, main thread.
		PollWorkerLinger ();
		// A faulted worker set this inside its SEH handler (POD store);
		// showing the alert here is safe (main thread, zero heap).
		if (g_workerFault.exchange (false))
			queueAlert ("An auto AI render failed: a fatal Windows error occurred in the "
			            "render worker (process heap fault - see runtime.log).");
		int64_t now = (int64_t) GetTickCount64 ();
		if (now - g_lastAutoStart.load () < 10000) // 10 s: let the view settle
			return;
		if (g_busy.load ())
			return;
		// v1.0.9: zero-heap config check. This runs on EVERY navigator
		// view event (10 s debounce) on the main thread, so it must
		// perform no CRT-heap operation AT ALL: the flat parser writes
		// into the static, pre-reserved main config (see AIConfig
		// MainConfigLoad) — no leaked config, no JSON tree, no
		// temporaries.
		if (!AIConfig::MainConfigLoad (nullptr, 0))
			return;
		if (!AIConfig::MainConfig ().autoRender)
			return;
		if (AIConfig::MainConfig ().provider == AIConfig::ProviderNone)
			return; // don't start jobs that will certainly fail on every navigator change

		g_lastAutoStart.store (now);
		// v1.0.15: AUTO renders are FIRE-AND-FORGET (startJob and return).
		// MaybeAutoRender runs from the view-event notification — in the
		// MIDDLE of ArchiCAD's own view processing — so the main thread
		// must NOT start its own message loop here. The v1.0.14
		// waitRenderPumping() nested a second DispatchMessageW inside
		// ArchiCAD's view operation; the worker's capture fallback
		// (PrintWindow -> WM_PRINT into ArchiCAD's window) could then be
		// dispatched while ArchiCAD's outer loop was still mid-operation,
		// the re-entrancy that wedged the save path (2026-11-20 07:12
		// hang: ObjectDatabase + InputOutput file code). Fire-and-forget
		// returns the main thread to ArchiCAD's OWN loop immediately (no
		// nesting), so it is safe; the worker does all its work on its own
		// thread and the add-on is fully idle. A wedged worker is no longer
		// silent: the worker-linger watchdog below surfaces an alert and
		// clears g_busy after a grace period, and the next navigator
		// change (or manual render) restarts it.
		(void) startJob (true, /*captureNeeded=*/true);
	}

	void OpenOutputFolder ()
	{
		// v1.0.9: zero-heap — flat config load into the static main
		// config + stack output-directory path (was a leaked config +
		// leaked wstring per click).
		char err [256];
		if (!AIConfig::MainConfigLoad (err, (int) sizeof err))
		{
			char mbuf [600];
			snprintf (mbuf, sizeof mbuf, "Could not load AI Render config:\n\n%.200s", err);
			ShowAlertNative (mbuf);
			return;
		}
		wchar_t dir [MAX_PATH + 128];
		dir[0] = 0;
		bool opened = false;
		if (AIConfig::MainConfig ().saveWithPlan)
		{
			char perr [300];
			opened = PlanImagesDir (dir, (int) (sizeof dir / sizeof dir[0]), true, perr, (int) sizeof perr);
			if (!opened)
				ShowAlertNative (perr[0] ? perr : "Could not open the AI-Images folder.");
		}
		else
			opened = BuildOutputDir (AIConfig::MainConfig (), dir, (int) (sizeof dir / 2), true);
		if (opened)
			ShellExecuteW (nullptr, L"open", dir, nullptr, nullptr, SW_SHOWNORMAL);
	}
}
