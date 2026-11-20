//
// GH AI Render — main-thread hang watchdog
//
// v1.0.11: the 2026-11-05 21:51 freeze proved the corrupted-tbbmalloc
// failure class has TWO faces: (a) an access violation, which the
// crash handler (AICrash.cpp) captures, and (b) a SILENT HANG — the
// main thread spinning forever in the tbbmalloc CAS claim loop
// (tbbmalloc+0x4630, disassembly in SESSION_HANDOFF.md) on a
// corrupted block state word. No exception is raised, so no crash
// report is ever written. This watchdog is the other half: it probes
// the main thread through the UI-signal window (SendMessageTimeoutW
// + SMTO_ABORTIFHUNG) and, when the main thread stops answering,
// captures its LIVE context — registers, raw stack, module list and
// memory around the key pointers — to hang_*.txt/.stack/.mods/.mem,
// so the next silent hang is decodable offline (which module sits
// above the tbbmalloc spin frame = the corrupted block's owner path).
//
// Discipline: the watchdog thread performs ZERO CRT-heap operations
// (static/stack buffers, raw CreateFileW/WriteFile, no std::string,
// no FILE*/printf) — the pool it would draw on is exactly the one
// that is corrupted. The probe itself is free of main-thread work:
// a window message answered by the existing SignalWndProc.
//

#pragma once

#include <windows.h>

namespace GHAIRender
{
	// Call once from Initialize() (MAIN thread), after
	// EnsureUiSignalWindow(). Safe to call more than once.
	void InstallHangWatchdog ();
}
