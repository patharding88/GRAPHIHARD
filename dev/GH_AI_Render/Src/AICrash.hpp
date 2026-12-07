//
// GH AI Render — crash diagnostics
//
// Installs a top-level unhandled-exception filter that, before the
// process dies, writes two files to %APPDATA%\GraphiHard\GH AI Render\:
//   crash_<date>_<time>.txt  — exception code/address, faulting module +
//                              RVA, and the last add-on phase marker
//   crash_<date>_<time>.dmp  — minidump (symbolizable with GHAIRender.pdb
//                              from build\Release\)
//
// The handler itself is SEH-safe: no heap-allocating C++ objects, no
// locks, no std::string — it must run on an already-faulting process.
//

#pragma once

#include <windows.h>

namespace GHAIRender
{
	// Call once from Initialize(). Safe to call more than once.
	void InstallCrashHandler ();

	// Update the "what the add-on is doing right now" marker that the
	// crash report includes. Cheap (atomic pointer store) — call at every
	// interesting phase from any thread.
	void SetPhase (const char* phase);

	// Current phase marker (for logging).
	const char* GetPhase ();

	// Append a one-line (ANSI/UTF-8) timestamped entry to
	// %APPDATA%\GraphiHard\GH AI Render\runtime.log — the shared runtime
	// log that lives next to the crash reports. C++ path: call from
	// worker threads only, NEVER from an SEH handler/filter.
	void AppendLogLine (const char* line);

	// Settings checkbox. enabled=true writes runtime.log. Default is on.
	void SetDebugLogging (bool enabled);
	bool DebugLoggingEnabled ();

	// SEH-safe fault recorder: NO heap, NO C++ objects — usable inside
	// __except filters on an already-faulting thread. Logs the fault
	// code + phase to the same runtime.log.
	void RecordFault (DWORD code, const char* phase);

	// Park this thread forever (it never exits): the CRT never runs
	// per-thread cleanup (TLS callbacks) — including tbbmalloc's
	// thread-release path, which re-touches the (corrupted) global pool
	// on thread exit and takes ArchiCAD down. Call from a worker thread
	// AFTER catching a heap fault. Costs one leaked thread; the process
	// lives. SEH-safe: no heap.
	void ParkThread (const char* reason);

	// Archicad is closing. Drop our crash hooks and terminate parked
	// worker threads in place so the add-on can unload.
	void ShutdownAddOn ();
}
