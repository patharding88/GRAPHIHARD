//
// GH AI Render — render job manager (worker thread, auto + manual triggers)
//

#pragma once

#include <atomic>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <string>

#include "AICapture.hpp"

namespace GHAIRender
{
	// Pushes a RenderJob state change into the main-thread UI-signal
	// window (defined in AIDialogs.cpp). Thread-safe; no-ops if the
	// window does not exist. Called by RenderJob::setState so the
	// progress dialog sees the worker's progress even when the DG
	// modal loop does not deliver DG_MSG_NULL periodically.
	void UiPostJobState (int state);

	struct RenderJob
	{
		enum State
		{
			Queued = 0,
			Capturing,
			Calling,
			Saving,
			Done,
			Failed,
			Cancelled
		};

		std::atomic<int> state { Queued };
		std::atomic<bool> cancel { false };

		// Set by the worker as its VERY LAST act, after it stopped
		// touching the job. The main thread waits for this before
		// deleting the job (manual mode) — no use-after-free.
		std::atomic<bool> finished { false };

		// Manual jobs: captured on the MAIN thread before the progress
		// modal opens (PrintWindow while a foreign modal loop pumps was
		// the previous crash risk). Auto jobs: captured by the WORKER
		// thread after a short settle delay — safe because g_busy keeps
		// any modal dialog away while an auto job runs.
		CapturedImage capture;
		bool captureNeeded = false; // auto jobs: worker must capture

		// worker -> UI
		std::string error;
		std::wstring outPath;
		std::string providerLabel;
		std::string windowTitle;

		// v1.0.4 heap guard: the rendered image bytes live HERE (owned
		// by the job) instead of in a worker-local ProviderResult, so
		// the big block is never freed (the job itself is never
		// deleted either — see the lifetime policy below).
		std::vector<uint8_t> lastImage;

		// Set by the worker INSIDE its SEH __except handler (POD-only
		// path) when a fatal Windows fault (e.g. heap-corruption AV in
		// tbbmalloc) hits an unguarded allocation. Non-zero = fatal
		// worker fault; the main thread shows a generic alert — the
		// details are in runtime.log.
		std::atomic<unsigned long> faultCode { 0 };

		// v1.0.4 lifetime policy: the job is NEVER deleted, on any
		// thread. Freeing a job (its capture JPEG, result vector,
		// strings) is a heap draw against the corrupted global pool —
		// on the main thread that draw happens inside ArchiCAD's own
		// return path and cannot be guarded (2026-11-02 19:47 crash).
		// Leaking one job per render (a few hundred KB .. 1 MB) is
		// bounded per session and strictly safer than freeing it.
		// This flag is kept for bookkeeping (who finishes the job)
		// but no path deletes the job anymore.
		std::atomic<bool> workerDeletes { false };

		bool autoMode = false;   // true = triggered by a view-update notification (no modal)
		bool openResult = false; // open output folder when finished
		// Filled on the main thread before the worker starts, when
		// "save beside the plan" is on. The worker only reads it.
		wchar_t planDir [260];
		// 3D model viewport, resolved on the main thread with the
		// window API before the worker starts. The worker only blits it.
		void* viewHwnd = nullptr;
		// JPEG of the 3D window, written by Archicad on the main thread.
		// A screen blit of this view is black (the pixels are on the GPU).
		wchar_t capturePath [260];

		std::mutex m;
		std::condition_variable cv;

		void setState (int s)
		{
			state.store (s);
			cv.notify_all ();
			UiPostJobState (s); // push into the progress dialog (main thread)
		}

		bool waitFinal (unsigned timeoutMs)
		{
			std::unique_lock<std::mutex> lk (m);
			cv.wait_for (lk, std::chrono::milliseconds (timeoutMs), [this]
				{
					return isFinal (state.load ());
				});
			return isFinal (state.load ());
		}

		static bool isFinal (int s)
		{
			return s == Done || s == Failed || s == Cancelled;
		}
	};

	// true while a render job is running (any mode)
	bool IsBusy ();

	// command: "AI Render Current View" — modal progress dialog on the main thread
	void StartManualRender ();

	// called from the Project Navigator view-event notification (main thread);
	// only starts a job when the config has Auto AI Render enabled and no job is running
	void MaybeAutoRender ();

	// The settings dialog runs its own modal message loop. View events
	// dispatched inside that loop must not start an auto render.
	void SetSettingsModal (bool open);

	// command: open the output folder in Explorer
	void OpenOutputFolder ();
}
