//
// GH AI Render — main-thread hang watchdog implementation
//
// Design (see AIGuard.hpp for the why):
//   - The watchdog thread sleeps PROBE_PERIOD_MS, then sends WM_GH_PROBE
//     to the UI-signal window (created on the MAIN thread by
//     EnsureUiSignalWindow) with SendMessageTimeoutW +
//     SMTO_ABORTIFHUNG + PROBE_TIMEOUT_MS.
//   - If the main thread is alive in any message loop (AC's main
//     loop, the settings dialog's modal loop, the progress prompt's
//     nested loop), SignalWndProc answers with WM_GH_PROBE_ANSWER.
//   - If it does not answer — the main thread is stuck in a
//     non-pumping call (the tbbmalloc CAS spin: pause loops do not
//     pump) — the watchdog captures the main thread's live context
//     to hang_<ts>.txt/.stack/.mods/.mem and logs one line to
//     runtime.log. Capture cooldown: one set per 60 s (a hung app
//     stays hung; repeats are the same evidence).
//   - A false positive (the main thread legitimately busy >2 s in a
//     non-pumping AC callback) is harmless: the capture is
//     read-only file output, and the decoded stack still shows where
//     the main thread was at that moment.
//
// Zero CRT heap on the watchdog thread (see the header): everything
// is static/stack; files are raw CreateFileW/WriteFile; text is
// snprintf into static buffers. The capture is wrapped in
// __try/__except: a fault while capturing loses the report, never
// ArchiCAD.
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AIGuard.hpp"
#include "AIDialogs.hpp"
#include "AICrash.hpp"

#include <windows.h>
#include <tlhelp32.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace GHAIRender
{
namespace
{
		// ---------------- tuning ----------------
		const DWORD PROBE_PERIOD_MS = 20000;  // probe every 20 s
		const DWORD PROBE_TIMEOUT_MS = 2000;  // 2 s to answer = hung
		const ULONGLONG CAPTURE_COOLDOWN_MS = 60000;
		const ULONGLONG START_GRACE_MS = 20000; // let AC boot + warm up

		std::atomic<bool> g_installed { false };
		DWORD g_mainTid = 0;
		std::atomic<ULONGLONG> g_lastCaptureTick { 0 };

		// ---------------- module table (snapshot once per capture) ----
		// AICrash::moduleForAddr takes a fresh toolhelp snapshot per
		// address; decoding a whole stack (thousands of qwords) that
		// way would mean thousands of snapshots. One snapshot into a
		// static table, then in-memory matches.
		struct ModEnt
		{
			uintptr_t base;
			DWORD size;
			char name [64];
		};
		static ModEnt g_mods [1024]; // ~75 KB BSS — not the heap
		static int g_modCount = 0;

		void snapshotMods ()
		{
			g_modCount = 0;
			HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPMODULE,
			                                       GetCurrentProcessId ());
			if (snap == INVALID_HANDLE_VALUE)
				return;
			MODULEENTRY32W me;
			me.dwSize = sizeof (me);
			if (Module32FirstW (snap, &me))
			{
				do
				{
					if (g_modCount < (int) (sizeof g_mods / sizeof g_mods [0]))
					{
						g_mods [g_modCount].base = (uintptr_t) me.modBaseAddr;
						g_mods [g_modCount].size = me.modBaseSize;
						WideCharToMultiByte (CP_ACP, 0, me.szModule, -1,
						                     g_mods [g_modCount].name,
						                     (int) sizeof g_mods [g_modCount].name,
						                     nullptr, nullptr);
						g_modCount++;
					}
				}
				while (Module32NextW (snap, &me));
			}
			CloseHandle (snap);
		}

		const ModEnt* modFor (uintptr_t a)
		{
			for (int i = 0; i < g_modCount; ++i)
				if (a >= g_mods [i].base && a < g_mods [i].base + g_mods [i].size)
					return &g_mods [i];
			return nullptr;
		}

		// ---------------- file helpers (C-style, zero heap) ----------

		bool reportDir (wchar_t (&path) [MAX_PATH + 80])
		{
			wchar_t appdata [MAX_PATH];
			if (!GetEnvironmentVariableW (L"APPDATA", appdata, MAX_PATH))
				return false;
			swprintf (path, MAX_PATH + 80, L"%s\\GraphiHard\\GH AI Render", appdata);
			CreateDirectoryW (path, nullptr);
			return true;
		}

		void logLine (const char* fmt, ...)
		{
			if (!GHAIRender::DebugLoggingEnabled ())
				return;
			// runtime.log, same format as AICrash's appendRuntimeLog.
			char body [1024];
			va_list ap;
			va_start (ap, fmt);
			const int n = vsnprintf (body, sizeof body, fmt, ap);
			va_end (ap);
			if (n <= 0)
				return;
			wchar_t path [MAX_PATH + 80];
			wchar_t dir [MAX_PATH + 48];
			wchar_t appdata [MAX_PATH];
			if (!GetEnvironmentVariableW (L"APPDATA", appdata, MAX_PATH))
				return;
			swprintf (dir, MAX_PATH + 48, L"%s\\GraphiHard\\GH AI Render", appdata);
			swprintf (path, MAX_PATH + 80, L"%s\\runtime.log", dir);
			CreateDirectoryW (dir, nullptr);
			HANDLE hf = CreateFileW (path, FILE_APPEND_DATA,
			                        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
			                        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			SYSTEMTIME t;
			GetLocalTime (&t);
			char buf [1200];
			snprintf (buf, sizeof buf,
			         "%04d-%02d-%02d %02d:%02d:%02d tid=%lu %s\n",
			         t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
			         (unsigned long) GetCurrentThreadId (), body);
			DWORD wr = 0;
			WriteFile (hf, buf, (DWORD) strlen (buf), &wr, nullptr);
			CloseHandle (hf);
		}

		HANDLE openReport (const wchar_t* path)
		{
			return CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		}

		void writeText (HANDLE h, const char* data)
		{
			if (h == INVALID_HANDLE_VALUE || !data)
				return;
			DWORD wr = 0;
			WriteFile (h, data, (DWORD) strlen (data), &wr, nullptr);
		}

		void writeRaw (HANDLE h, const void* data, DWORD len)
		{
			if (h == INVALID_HANDLE_VALUE || !data)
				return;
			DWORD wr = 0;
			WriteFile (h, data, len, &wr, nullptr);
		}

		// ---------------- memory block dump (AICrash's pattern) ------
		// One hex + wide-char line-group for 16 bytes.
		void memLine (const unsigned char* b, uint64_t addr, char* line, int cap)
		{
			int ln = sprintf (line, "  0x%llX: ", (unsigned long long) addr);
			for (int j = 0; j < 16 && ln < cap - 20; ++j)
				ln += sprintf (line + ln, "%02x ", b [j]);
			ln += sprintf (line + ln, "| ");
			for (int j = 0; j < 8 && ln < cap - 4; ++j)
			{
				const unsigned short w = (unsigned short) (b [2 * j] |
				                                           (b [2 * j + 1] << 8));
				ln += sprintf (line + ln, "%c ",
				               (w >= 32 && w < 127) ? (char) w : '.');
			}
			if (ln < cap - 2)
				ln += sprintf (line + ln, "\n");
		}

		void writeMemDumpBlock (uint64_t addr, const char* label,
		                        char* out, int cap, int& off)
		{
			if (off >= cap - 128)
				return;
			char hdr [128];
			int n = sprintf (hdr, "\n--- %s @ 0x%llX ---\n", label,
			                 (unsigned long long) addr);
			if (n <= 0 || off + n >= cap)
				return;
			memcpy (out + off, hdr, (size_t) n);
			off += n;
			if (addr < 0x10000 || addr > 0x00007FFFFFFFFFFFULL)
			{
				static const char note [] = "  (not a readable user-space address)\n";
				const int nl = (int) sizeof note - 1;
				if (off + nl < cap)
				{
					memcpy (out + off, note, (size_t) nl);
					off += nl;
				}
				return;
			}
			unsigned char buf [0x100];
			uint64_t start = addr - 0x80;
			SIZE_T gr = 0;
			if (!ReadProcessMemory (GetCurrentProcess (), (const void*) start,
			                       buf, sizeof buf, &gr) || gr == 0)
			{
				if (!ReadProcessMemory (GetCurrentProcess (), (const void*) addr,
				                       buf, 0x80, &gr) || gr == 0)
				{
					static const char note2 [] = "  (read failed)\n";
					const int nl = (int) sizeof note2 - 1;
					if (off + nl < cap)
					{
						memcpy (out + off, note2, (size_t) nl);
						off += nl;
					}
					return;
				}
				start = addr;
			}
			for (size_t i = 0; i + 16 <= gr && off < cap - 64; i += 16)
			{
				char line [96];
				memLine (buf + i, start + i, line, (int) sizeof line);
				const int ll = (int) strlen (line);
				if (off + ll >= cap)
					return;
				memcpy (out + off, line, (size_t) ll);
				off += ll;
			}
		}

		// ---------------- the capture ----------------
		//
		// All locals POD (no object unwinding needed, so the caller's
		// __try is legal). Static buffers for the big outputs.
		void captureHang (LRESULT probeResult, DWORD probeErr)
		{
			wchar_t dir [MAX_PATH + 80];
			if (!reportDir (dir))
				return;
			SYSTEMTIME t;
			GetLocalTime (&t);
			wchar_t stem [MAX_PATH + 80];
			swprintf (stem, MAX_PATH + 80, L"%s\\hang_%04d%02d%02d_%02d%02d%02d",
			          dir, t.wYear, t.wMonth, t.wDay,
			          t.wHour, t.wMinute, t.wSecond);

			snapshotMods ();

			// ---- main-thread context ----
			CONTEXT ctx;
			memset (&ctx, 0, sizeof ctx);
			ctx.ContextFlags = CONTEXT_FULL;
			HANDLE th = OpenThread (THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
			                        FALSE, g_mainTid);
			DWORD ctxErr = 0;
			bool haveCtx = false;
			if (th)
			{
				haveCtx = (GetThreadContext (th, &ctx) != 0);
				if (!haveCtx)
					ctxErr = GetLastError ();
				CloseHandle (th);
			}
			else
				ctxErr = GetLastError ();

			// ---- raw stack ABOVE RSP (the caller chain) ----
			static unsigned char sbuf [0x20000]; // 128 KB — BSS
			size_t got = 0;
			if (haveCtx)
			{
				const uint64_t start = ctx.Rsp - 8; // incl. the pending return addr
				for (uint64_t o = 0; o < 0x20000; o += 0x1000)
				{
					SIZE_T gr = 0;
					if (!ReadProcessMemory (GetCurrentProcess (),
					                       (const void*) (start + o),
					                       sbuf + got, 0x1000, &gr) || gr == 0)
						break;
					got += (size_t) gr;
				}
			}
			if (got)
			{
				wchar_t sp [MAX_PATH + 80];
				swprintf (sp, MAX_PATH + 80, L"%s.stack", stem);
				HANDLE h = openReport (sp);
				writeRaw (h, sbuf, (DWORD) got);
				CloseHandle (h);
			}

			// ---- .mods (same format as the crash reports) ----
			{
				wchar_t mp [MAX_PATH + 80];
				swprintf (mp, MAX_PATH + 80, L"%s.mods", stem);
				HANDLE h = openReport (mp);
				if (h != INVALID_HANDLE_VALUE)
				{
					for (int i = 0; i < g_modCount; ++i)
					{
						char line [128];
						sprintf (line, "0x%016llX  0x%08lX  %s\n",
						         (unsigned long long) g_mods [i].base,
						         (unsigned long) g_mods [i].size,
						         g_mods [i].name);
						writeText (h, line);
					}
					CloseHandle (h);
				}
			}

			// ---- .mem around the pointers that matter ----
			{
				static char mbuf [24576]; // BSS
				int off = 0;
				if (haveCtx)
				{
					writeMemDumpBlock ((uint64_t) ctx.Rip, "mem @ RIP (current instr)",
					                   mbuf, (int) sizeof mbuf, off);
					writeMemDumpBlock ((uint64_t) ctx.Rsp, "mem @ RSP (stack top)",
					                   mbuf, (int) sizeof mbuf, off);
					writeMemDumpBlock ((uint64_t) ctx.Rbx, "mem @ RBX (block?)",
					                   mbuf, (int) sizeof mbuf, off);
					writeMemDumpBlock ((uint64_t) ctx.Rsi, "mem @ RSI (node?)",
					                   mbuf, (int) sizeof mbuf, off);
				}
				if (off)
				{
					wchar_t xp [MAX_PATH + 80];
					swprintf (xp, MAX_PATH + 80, L"%s.mem", stem);
					HANDLE h = openReport (xp);
					writeText (h, mbuf);
					CloseHandle (h);
				}
			}

			// ---- .txt: header + registers + module-resolved stack ----
			{
				static char txt [8192]; // BSS
				int off = 0;
				const size_t rem = (size_t) (sizeof txt - 1);
				off += snprintf (txt + off, rem - (size_t) off,
				                 "GH AI Render HANG report (main thread unresponsive)\n"
				                 "time:          %04d-%02d-%02d %02d:%02d:%02d\n"
				                 "pid:           %lu\n"
				                 "main tid:      %lu\n"
				                 "probe:         SendMessageTimeoutW (WM_GH_PROBE, %lu ms timeout)\n"
				                 "                -> result %p, lastError %lu\n"
				                 "                (0 = no answer in time; the main thread was\n"
				                 "                 NOT in any message loop — stuck in a non-pumping\n"
				                 "                 call. Note: a legitimately long non-pumping AC\n"
				                 "                 callback also shows up this way — check the stack.)\n"
				                 "last phase:    %s\n",
				                 t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
				                 (unsigned long) GetCurrentProcessId (),
				                 (unsigned long) g_mainTid,
				                 (unsigned long) PROBE_TIMEOUT_MS,
				                 (void*) probeResult, (unsigned long) probeErr,
				                 GetPhase ());
				if (haveCtx)
				{
					off += snprintf (txt + off, rem - (size_t) off,
					                 "context:       RIP=%p RSP=%p RBP=%p\n"
					                 "                RAX=%p RCX=%p RDX=%p R8 =%p\n"
					                 "                R9 =%p R10=%p R11=%p R12=%p\n"
					                 "                R13=%p R14=%p R15=%p\n"
					                 "                RBX=%p RSI=%p RDI=%p\n",
					                 (void*) ctx.Rip, (void*) ctx.Rsp, (void*) ctx.Rbp,
					                 (void*) ctx.Rax, (void*) ctx.Rcx, (void*) ctx.Rdx,
					                 (void*) ctx.R8, (void*) ctx.R9, (void*) ctx.R10,
					                 (void*) ctx.R11, (void*) ctx.R12, (void*) ctx.R13,
					                 (void*) ctx.R14, (void*) ctx.R15,
					                 (void*) ctx.Rbx, (void*) ctx.Rsi, (void*) ctx.Rdi);
					const ModEnt* ripMod = modFor ((uintptr_t) ctx.Rip);
					if (ripMod)
						off += snprintf (txt + off, rem - (size_t) off,
						                 "RIP module:    %s (RVA 0x%08lX)\n",
						                 ripMod->name,
						                 (unsigned long) ((uintptr_t) ctx.Rip -
						                                  ripMod->base));
				}
				else
				{
					off += snprintf (txt + off, rem - (size_t) off,
					                 "context:       (GetThreadContext failed, err %lu)\n",
					                 (unsigned long) ctxErr);
				}
				if (got)
				{
					off += snprintf (txt + off, rem - (size_t) off,
					                 "\nstack code pointers (raw .stack = the full stack; .mods = module list):\n");
					const uintptr_t* q = (const uintptr_t*) sbuf;
					const size_t n = got / 8;
					for (size_t i = 0; i < n && (size_t) off < rem - 128; ++i)
					{
						const ModEnt* m = modFor (q [i]);
						if (m)
						{
							off += snprintf (txt + off, rem - (size_t) off,
							                 "  stack[+0x%05llX]  %s + 0x%08lX\n",
							                 (unsigned long long) (i * 8), m->name,
							                 (unsigned long) (q [i] - m->base));
						}
					}
				}
				wchar_t xp [MAX_PATH + 80];
				swprintf (xp, MAX_PATH + 80, L"%s.txt", stem);
				HANDLE h = openReport (xp);
				writeText (h, txt);
				CloseHandle (h);

				// ---- runtime.log line (name the files) ----
				char stemA [MAX_PATH + 80];
				WideCharToMultiByte (CP_ACP, 0, stem, -1, stemA,
				                    (int) sizeof stemA, nullptr, nullptr);
				logLine ("WATCHDOG: main thread unresponsive (probe err %lu) - "
				         "hang captured: %s.txt/.stack/.mods/.mem",
				         (unsigned long) probeErr, stemA);
			}
		}

		// ---------------- the watchdog thread ----------------
		//
		// No C++ objects requiring unwinding anywhere in this function
		// (so the __try below is legal): the OS calls it as a native
		// thread function; a fault that escaped would terminate the
		// process, so the capture is guarded.
		DWORD WINAPI guardThread (LPVOID)
		{
			Sleep (START_GRACE_MS);
			for (;;)
			{
				Sleep (PROBE_PERIOD_MS);
				const HWND h = GetUiSignalWindow ();
				if (!h)
					continue;
				// Win11 SDK signature: the answer comes back via the
				// lpResult parameter (7 args, PDWORD_PTR); return is BOOL.
				DWORD_PTR r = 0;
				SendMessageTimeoutW (h, WM_GH_PROBE, 0, 0,
				                     SMTO_ABORTIFHUNG, PROBE_TIMEOUT_MS, &r);
				if (r == (DWORD_PTR) WM_GH_PROBE_ANSWER)
					continue; // main thread answered: alive in a loop
				const DWORD err = GetLastError ();
				const ULONGLONG now = GetTickCount64 ();
				if (now >= g_lastCaptureTick.load () &&
				    now - g_lastCaptureTick.load () < CAPTURE_COOLDOWN_MS)
					continue; // one capture per cooldown window
				g_lastCaptureTick.store (now);
				__try
				{
					captureHang (r, err);
				}
				__except (EXCEPTION_EXECUTE_HANDLER)
				{
					// Losing the report beats taking ArchiCAD down.
					logLine ("WATCHDOG: capture itself faulted (code 0x%08lX) - "
					         "no hang report written",
					         (unsigned long) GetExceptionCode ());
				}
			}
			return 0; // unreachable (infinite loop)
		}
}

	void InstallHangWatchdog ()
	{
		if (g_installed.exchange (true))
			return;
		g_mainTid = GetCurrentThreadId (); // Initialize() runs on the MAIN thread
		if (!GetUiSignalWindow ())
		{
			logLine ("hang watchdog: no UI-signal window - NOT installed");
			return;
		}
		HANDLE h = CreateThread (nullptr, 1024 * 1024, guardThread, nullptr, 0,
		                         nullptr);
		if (h)
		{
			SetThreadPriority (h, THREAD_PRIORITY_BELOW_NORMAL);
			CloseHandle (h);
			logLine ("hang watchdog: started (probe every %lu ms, timeout %lu ms, "
			         "capture cooldown %llu s)",
			         (unsigned long) PROBE_PERIOD_MS, (unsigned long) PROBE_TIMEOUT_MS,
			         (unsigned long long) (CAPTURE_COOLDOWN_MS / 1000));
		}
		else
			logLine ("hang watchdog: CreateThread FAILED (err %lu) - NOT installed",
			         (unsigned long) GetLastError ());
	}
}
