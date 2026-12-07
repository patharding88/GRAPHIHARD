//
// GH AI Render — crash diagnostics implementation
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AICrash.hpp"

#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <dbghelp.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <exception>

#pragma comment (lib, "dbghelp.lib")
#pragma comment (lib, "psapi.lib")

namespace GHAIRender
{
	namespace
	{
		// Last-activity marker. Plain atomic pointer: readable from the
		// crash handler on any thread without synchronization hazards
		// beyond a torn-read-free pointer store (guaranteed on x64).
		std::atomic<const char*> g_phase { "startup" };

		bool g_handlerInstalled = false;
		DWORD g_mainThreadId = 0;

		// fwd (defined below, in the VEH-dedup section)
		DWORD moduleForAddr (const void* addr, char* nameOut, int nameLen);

		// Writes the .txt context report. C-style only (SEH-safe).
		void writeContextReport (EXCEPTION_POINTERS* ep, const wchar_t* stem)
		{
			if (!stem)
				return;

			// ---- faulting module + RVA (best effort) ----
			const void* addr = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionAddress : nullptr;
			const DWORD code = (ep && ep->ExceptionRecord) ? ep->ExceptionRecord->ExceptionCode : 0;
			char moduleName [64] = "?";
			DWORD rva = moduleForAddr (addr, moduleName, (int) sizeof (moduleName));

			// ---- faulting CONTEXT registers (the TRUE stack frame) ----
			// NOTE: the minidump's own ThreadList entry for the writing
			// thread shows the dump-writer stack, NOT the faulting one.
			// ep->ContextRecord is the real faulting context — record it.
			char regs [512] = "";
			const CONTEXT* ctx = (ep && ep->ContextRecord) ? ep->ContextRecord : nullptr;
			if (ctx)
				sprintf (regs,
				         "\ncontext:       RIP=%p RSP=%p RBP=%p\n"
				         "                RAX=%p RCX=%p RDX=%p R8 =%p\n"
				         "                R9 =%p R10=%p R11=%p R12=%p\n"
				         "                R13=%p R14=%p R15=%p\n"
				         "                RBX=%p RSI=%p RDI=%p\n",
				         (void*) ctx->Rip, (void*) ctx->Rsp, (void*) ctx->Rbp,
				         (void*) ctx->Rax, (void*) ctx->Rcx, (void*) ctx->Rdx,
				         (void*) ctx->R8, (void*) ctx->R9, (void*) ctx->R10, (void*) ctx->R11,
				         (void*) ctx->R12, (void*) ctx->R13, (void*) ctx->R14,
				         (void*) ctx->R15,
				         (void*) ctx->Rbx, (void*) ctx->Rsi, (void*) ctx->Rdi);

			char txt [2048];
			SYSTEMTIME t;
			GetLocalTime (&t);
			const DWORD tid = GetCurrentThreadId ();
			sprintf (txt,
			         "GH AI Render crash report\n"
			         "time:          %04d-%02d-%02d %02d:%02d:%02d\n"
			         "pid:           %lu\n"
			         "crashing tid:  %lu  (main thread: %lu %s)\n"
			         "exception:     0x%08lX%s\n"
			         "address:       %p\n"
			         "module:        %s  (RVA 0x%08lX)\n"
			         "last phase:    %s\n"
			         "%s",
			         t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
			         (unsigned long) GetCurrentProcessId (),
			         (unsigned long) tid, (unsigned long) g_mainThreadId,
			         (tid == g_mainThreadId) ? "(yes)" : "(no)",
			         (unsigned long) code,
			         (code == 0xE06D7363) ? "  (C++ exception)" : "",
			         addr, moduleName, (unsigned long) rva,
			         g_phase.load (),
			         regs);

			wchar_t path [MAX_PATH + 80];
			swprintf (path, MAX_PATH + 80, L"%s.txt", stem);
			HANDLE hf = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf != INVALID_HANDLE_VALUE)
			{
				DWORD wr = 0;
				WriteFile (hf, txt, (DWORD) strlen (txt), &wr, nullptr);
				CloseHandle (hf);
			}
		}

		// Captures the RAW faulting thread's stack. SEH-safe: best effort.
		//
		// Direction: the caller chain we need is ABOVE the faulting RSP
		// (higher addresses): [RSP-8, RSP) holds the return address of
		// the function currently at RIP, and each caller's frame sits
		// above it. Reading BELOW RSP would only capture stale data.
		//
		// ReadProcessMemory fails the WHOLE call if any page in the
		// region is unreadable (e.g. the stack limit a few pages above
		// RSP), so read in small chunks and keep what succeeds.
		void writeFaultingStack (EXCEPTION_POINTERS* ep, const wchar_t* stem)
		{
			const CONTEXT* ctx = (ep && ep->ContextRecord) ? ep->ContextRecord : nullptr;
			if (!ctx || !stem)
				return;

			const size_t CAP = 0x20000; // up to 128 KB above RSP-8
			static unsigned char buf [CAP];
			size_t got = 0;
			const uint64_t start = ctx->Rsp - 8; // incl. [RSP-8, RSP) return addr
			for (uint64_t off = 0; off < CAP; off += 0x1000)
			{
				const size_t chunk = (CAP - off > 0x1000) ? 0x1000 : (size_t) (CAP - off);
				SIZE_T gr = 0;
				if (!ReadProcessMemory (GetCurrentProcess (), (const void*) (start + off),
				                       buf + got, chunk, &gr) || gr == 0)
					break;
				got += (size_t) gr;
			}
			if (got == 0)
				return;

			wchar_t path [MAX_PATH + 80];
			swprintf (path, MAX_PATH + 80, L"%s.stack", stem);
			HANDLE hf = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			DWORD wr = 0;
			WriteFile (hf, buf, (DWORD) got, &wr, nullptr);
			CloseHandle (hf);
			}

			// v1.0.10: one hex + wide-char line-group for 16 bytes.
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

			// v1.0.10: 0x100 bytes centred on a fault-related pointer.
			// SEH-safe: best effort, C-style only. The 2026-11-05 15:04
			// crash (tbbmalloc AV, settings:closed) proved the allocator
			// metadata had been overwritten by UTF-16 text; the register
			// report captured only 4 of the wide chars. This dump shows
			// the FULL overwriting string on the next crash, which is what
			// identifies its owner (our string, ArchiCAD's, or another
			// add-on's).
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
				// Whole-region read fails if ANY page is unreadable —
				// retry with the first half (the pointer itself).
				if (!ReadProcessMemory (GetCurrentProcess (), (const void*) addr,
				                        buf, 0x80, &gr) || gr == 0)
				{
					static const char note [] = "  (read failed)\n";
					const int nl = (int) sizeof note - 1;
					if (off + nl < cap)
					{
						memcpy (out + off, note, (size_t) nl);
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

			// v1.0.10: memory context for the faulting pointers. RBX = the
			// block the allocator was processing (its header is the
			// corrupted structure); RSI = the extended-node pointer the
			// allocator dereferenced when it faulted; RAX = the stale
			// value (often the same string data).
			void writeMemoryContext (EXCEPTION_POINTERS* ep, const wchar_t* stem)
			{
			const CONTEXT* ctx = (ep && ep->ContextRecord) ? ep->ContextRecord : nullptr;
			if (!ctx || !stem)
				return;
			static char buf [24576];
			int off = 0;
			writeMemDumpBlock ((uint64_t) ctx->Rbx, "mem @ RBX (block)", buf,
			                   (int) sizeof buf, off);
			writeMemDumpBlock ((uint64_t) ctx->Rsi, "mem @ RSI (node)", buf,
			                   (int) sizeof buf, off);
			writeMemDumpBlock ((uint64_t) ctx->Rax, "mem @ RAX", buf,
			                   (int) sizeof buf, off);
			if (off == 0)
				return;
			wchar_t path [MAX_PATH + 80];
			swprintf (path, MAX_PATH + 80, L"%s.mem", stem);
			HANDLE hf = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			DWORD wr = 0;
			WriteFile (hf, buf, (DWORD) off, &wr, nullptr);
			CloseHandle (hf);
			}

			// v1.0.10: full module list (base, size, name) so return
			// addresses in the faulting stack resolve to modules OFFLINE.
			// The 2026-11-05 15:04 report could not name the caller of
			// tbbmalloc (0-byte .dmp, no WER report after the force-quit).
			// The toolhelp snapshot is proven safe in this handler context
			// (moduleForAddr uses the same calls from the VEH).
			void writeModuleList (const wchar_t* stem)
			{
			if (!stem)
				return;
			wchar_t path [MAX_PATH + 80];
			swprintf (path, MAX_PATH + 80, L"%s.mods", stem);
			HANDLE hf = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			HANDLE snap = CreateToolhelp32Snapshot
			              (TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
			               GetCurrentProcessId ());
			if (snap != INVALID_HANDLE_VALUE)
			{
				MODULEENTRY32W me;
				me.dwSize = sizeof (me);
				if (Module32FirstW (snap, &me))
				{
					do
					{
						char mname [64] = "?";
						WideCharToMultiByte (CP_ACP, 0, me.szModule, -1, mname,
						                     (int) sizeof mname, nullptr, nullptr);
						char line [128];
						int n = sprintf (line, "0x%016llX  0x%08lX  %s\n",
						                 (unsigned long long) (uintptr_t) me.modBaseAddr,
						                 (unsigned long) me.modBaseSize, mname);
						DWORD wr = 0;
						WriteFile (hf, line, (DWORD) n, &wr, nullptr);
					}
					while (Module32NextW (snap, &me));
				}
				CloseHandle (snap);
			}
			CloseHandle (hf);
			}

			// Writes the minidump (best effort — never throw).
		void writeMiniDump (EXCEPTION_POINTERS* ep, const wchar_t* stem)
		{
			if (!stem)
				return;

			wchar_t path [MAX_PATH + 80];
			swprintf (path, MAX_PATH + 80, L"%s.dmp", stem);

			HANDLE hf = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
			                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;

			MINIDUMP_EXCEPTION_INFORMATION mei;
			mei.ThreadId = GetCurrentThreadId ();
			mei.ExceptionPointers = ep;
			mei.ClientPointers = TRUE;
			// Flags as defined by THIS SDK's minidumpapiset.h enum
			// (values differ from the legacy dbghelp.h defines).
			const MINIDUMP_TYPE type = (MINIDUMP_TYPE) (MiniDumpWithThreadInfo |
			                                            MiniDumpWithIndirectlyReferencedMemory |
			                                            MiniDumpWithHandleData |
			                                            MiniDumpWithUnloadedModules |
			                                            MiniDumpWithProcessThreadData |
			                                            MiniDumpWithModuleHeaders);
			MiniDumpWriteDump (GetCurrentProcess (), GetCurrentProcessId (), hf, type,
			                  ep ? &mei : nullptr, nullptr, nullptr);
			CloseHandle (hf);

			// v1.0.10: since 2026-11-02 the full flag set has been
			// failing (0-byte .dmp — the walk dies on a thread in a
			// corrupted state), costing us the module list + full
			// memory. Retry once with the minimal flag set.
			bool tooSmall = true;
			WIN32_FIND_DATAW fd;
			HANDLE ff = FindFirstFileW (path, &fd);
			if (ff != INVALID_HANDLE_VALUE)
			{
				tooSmall = (fd.nFileSizeHigh == 0) &&
				           (fd.nFileSizeLow < 0x10000);
				FindClose (ff);
			}
			if (tooSmall)
			{
				hf = CreateFileW (path, GENERIC_WRITE, FILE_SHARE_READ, nullptr,
				                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
				if (hf != INVALID_HANDLE_VALUE)
				{
					const MINIDUMP_TYPE mini = (MINIDUMP_TYPE)
						(0 /* MiniDumpNormal */
						 | MiniDumpWithModuleHeaders
						 | MiniDumpWithThreadInfo);
					MiniDumpWriteDump (GetCurrentProcess (), GetCurrentProcessId (),
					                   hf, mini, ep ? &mei : nullptr,
					                   nullptr, nullptr);
					CloseHandle (hf);
				}
			}
			}

		void dumpAll (EXCEPTION_POINTERS* ep)
		{
			__try
			{
				// ONE stem for all three reports (no second-boundary
				// drift between .txt / .stack / .dmp).
				wchar_t appdata [MAX_PATH];
				wchar_t stem [MAX_PATH + 64] = L"";
				if (GetEnvironmentVariableW (L"APPDATA", appdata, MAX_PATH))
				{
					wchar_t dir [MAX_PATH + 48];
					swprintf (dir, MAX_PATH + 48, L"%s\\GraphiHard\\GH AI Render", appdata);
					CreateDirectoryW (dir, nullptr);
					SYSTEMTIME t;
					GetLocalTime (&t);
					swprintf (stem, MAX_PATH + 64,
					          L"%s\\crash_%04d%02d%02d_%02d%02d%02d",
					          dir, t.wYear, t.wMonth, t.wDay,
					          t.wHour, t.wMinute, t.wSecond);
				}

				if (stem [0])
					{
						writeContextReport (ep, stem);
						writeFaultingStack (ep, stem);
						writeMemoryContext (ep, stem); // v1.0.10
						writeModuleList (stem);        // v1.0.10
						writeMiniDump (ep, stem);
					}
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				// The crash reporter must never mask the original crash.
			}
		}

		// ---- VEH dedup (v1.0.4) --------------------------------------
		// The 2026-11-02 19:47 crash spiraled: ArchiCAD's own recovery
		// path re-faulted (the DAC unwind loop raised an AV roughly once
		// per second for over a minute) and the observational VEH wrote
		// a FULL report set (txt + stack + ~50 MB dmp) for EVERY one —
		// 60 crash_* sets. Policy: at most one full VEH dump per 15 s;
		// repeats within the window append ONE line to runtime.log
		// (code + address + module) instead.
		std::atomic<ULONGLONG> g_vehLastFullTick { 0 };
		std::atomic<uintptr_t> g_vehLastFullAddr { 0 };
		std::atomic<DWORD> g_vehLastFullCode { 0 };
		std::atomic<unsigned long> g_vehSuppressed { 0 };

		bool runtimeLogPath (wchar_t (&path) [MAX_PATH + 80]); // fwd

		// Best-effort module name + RVA for an address (toolhelp
		// snapshot — cheap, read-only, usable from exception handlers).
		DWORD moduleForAddr (const void* addr, char* nameOut, int nameLen)
		{
			char n [64] = "?";
			DWORD rva = 0;
			if (addr)
			{
				HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPMODULE, GetCurrentProcessId ());
				if (snap != INVALID_HANDLE_VALUE)
				{
					MODULEENTRY32W me;
					me.dwSize = sizeof (me);
					if (Module32FirstW (snap, &me))
					{
						do
						{
							const DWORD base = (DWORD) (uintptr_t) me.modBaseAddr;
							if ((DWORD) (uintptr_t) addr >= base &&
								(DWORD) (uintptr_t) addr < base + me.modBaseSize)
							{
								rva = (DWORD) (uintptr_t) addr - base;
								WideCharToMultiByte (CP_ACP, 0, me.szModule, -1,
								                    n, (int) sizeof (n), nullptr, nullptr);
								break;
							}
						}
						while (Module32NextW (snap, &me));
					}
					CloseHandle (snap);
				}
			}
			if (nameOut && nameLen > 0)
			{
				int i = 0;
				while (i < nameLen - 1 && n [i])
					nameOut [i++] = n [i];
				nameOut [i] = 0;
			}
			return rva;
		}

		// One-line "suppressed repeat AV" entry (no dump). C-style,
		// best-effort, usable from the VEH.
		void vehSuppressedLine (DWORD code, const void* addr, ULONGLONG sinceMs)
		{
			const unsigned long total = g_vehSuppressed.fetch_add (1) + 1;
			char mod [64];
			DWORD rva = moduleForAddr (addr, mod, (int) sizeof (mod));
			wchar_t path [MAX_PATH + 80];
			if (!runtimeLogPath (path))
				return;
			HANDLE hf = CreateFileW (path, FILE_APPEND_DATA,
			                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
			                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			SYSTEMTIME t;
			GetLocalTime (&t);
			char buf [512];
			DWORD wr = 0;
			sprintf (buf,
			         "%04d-%02d-%02d %02d:%02d:%02d VEH AV 0x%08lX at %p in %s (RVA 0x%08lX) "
			         "- SUPPRESSED repeat (%lu ms since last full dump, %lu suppressed; "
			         "full report: last crash_* set, at %p)\n",
			         t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
			         (unsigned long) code, addr, mod, (unsigned long) rva,
			         (unsigned long) sinceMs, total,
			         (void*) g_vehLastFullAddr.load ());
			WriteFile (hf, buf, (DWORD) strlen (buf), &wr, nullptr);
			CloseHandle (hf);
		}

		LONG WINAPI crashFilter (EXCEPTION_POINTERS* ep)
		{
			// v1.0.4: skip the dump if the VEH just wrote it for this
			// same fatal (within its 15 s window) — one crash, one
			// report set.
			if (GetTickCount64 () - g_vehLastFullTick.load () > 5000)
				dumpAll (ep);
			// Let the process die with the original exception code
			// (WER / GSReport still run afterwards).
			return EXCEPTION_EXECUTE_HANDLER;
		}

		// Vectored handler: runs BEFORE any SEH handler, including
		// ArchiCAD's own main-loop filter — the only way to capture
		// MAIN-THREAD crashes. The 2026-11-02 07:06 crash (cancel
		// click) died with no report because AC's SEH swallowed the
		// exception before our unhandled-exception filter could see
		// it. Observational only: it always continues execution, so
		// AC's own handling proceeds exactly as before.
		static LONG WINAPI crashVEH (PEXCEPTION_POINTERS ep)
		{
			if (!ep || !ep->ExceptionRecord)
				return EXCEPTION_CONTINUE_EXECUTION;
			// Main thread only: worker-thread faults are already
			// covered by the workers' own __try + RecordFault and by
			// the unhandled-exception filter below.
			if (GetCurrentThreadId () != g_mainThreadId)
				return EXCEPTION_CONTINUE_EXECUTION;
			const DWORD code = ep->ExceptionRecord->ExceptionCode;
			const bool fatal = (code == EXCEPTION_ACCESS_VIOLATION ||
			                    code == EXCEPTION_ILLEGAL_INSTRUCTION ||
			                    code == EXCEPTION_STACK_OVERFLOW ||
			                    code == EXCEPTION_IN_PAGE_ERROR ||
			                    code == 0xC0000409L); // STATUS_STACK_BUFFER_OVERRUN
			if (!fatal)
				return EXCEPTION_CONTINUE_EXECUTION;
			// v1.0.4 dedup: at most one full report set per 15 s. A
			// repeating fault (e.g. AC's DAC unwind re-raising the
			// same AV once per second) appends one log line per
			// occurrence instead of a ~50 MB dump each.
			const ULONGLONG now = GetTickCount64 ();
			const ULONGLONG since = (now >= g_vehLastFullTick.load ())
			                         ? now - g_vehLastFullTick.load () : 0;
			if (since < 15000)
			{
				vehSuppressedLine (code, ep->ExceptionRecord->ExceptionAddress, since);
				return EXCEPTION_CONTINUE_EXECUTION;
			}
			g_vehLastFullTick.store (now);
			g_vehLastFullAddr.store ((uintptr_t) ep->ExceptionRecord->ExceptionAddress);
			g_vehLastFullCode.store (code);
			g_vehSuppressed.store (0);
			__try
			{
				dumpAll (ep);
			}
			__except (EXCEPTION_EXECUTE_HANDLER)
			{
				// Observational only: never mask or alter the crash.
			}
			return EXCEPTION_CONTINUE_EXECUTION;
		}

		// C++ exceptions become SEH-visible, so the filter above also
		// sees uncaught C++ exceptions.
		void seTranslator (const std::exception*)
		{
			// Nothing to do: the filter writes the report; the process
			// exits. (The message is not available at this depth safely.)
		}

		void terminateHandler ()
		{
			// std::terminate path (e.g. an exception escaping a noexcept
			// context) — no EXCEPTION_POINTERS here; write what we can.
			dumpAll (nullptr);
			abort ();
		}

		// MSVC C++/SEH bridge so the exception filter also sees
		// uncaught C++ exceptions. (Declared by <eh.h>, pulled in via
		// <exception> in the precompiled header.)
		void seTranslatorBridge (const std::exception* e)
		{
			(void) e;
		}

		bool g_vehInstalled = false;
		PVOID g_vehHandle = nullptr;
		std::terminate_handler g_prevTerminate = nullptr;
		LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter = nullptr;
		// Threads parked so they never run tbbmalloc's thread-exit path.
		// FreeData terminates them, otherwise Archicad waits forever
		// while unloading this add-on.
		HANDLE g_parked[64] = {};
		volatile LONG g_parkedCount = 0;

		// Shared runtime-log path (next to the crash reports).
		bool runtimeLogPath (wchar_t (&path) [MAX_PATH + 80])
		{
			wchar_t appdata [MAX_PATH];
			if (!GetEnvironmentVariableW (L"APPDATA", appdata, MAX_PATH))
				return false;
			swprintf (path, MAX_PATH + 80, L"%s\\GraphiHard\\GH AI Render\\runtime.log", appdata);
			wchar_t dir [MAX_PATH + 48];
			swprintf (dir, MAX_PATH + 48, L"%s\\GraphiHard\\GH AI Render", appdata);
			CreateDirectoryW (dir, nullptr);
			return true;
		}

		// C++-safe append (worker threads only).
		void appendRuntimeLog (const char* line)
		{
			wchar_t path [MAX_PATH + 80];
			if (!runtimeLogPath (path))
				return;
			HANDLE hf = CreateFileW (path, FILE_APPEND_DATA,
			                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
			                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			SYSTEMTIME t;
			GetLocalTime (&t);
			char buf [1024];
			sprintf (buf, "%04d-%02d-%02d %02d:%02d:%02d tid=%lu %s\n",
			         t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
			         (unsigned long) GetCurrentThreadId (), line ? line : "");
			DWORD wr = 0;
			WriteFile (hf, buf, (DWORD) strlen (buf), &wr, nullptr);
			CloseHandle (hf);
		}

		// SEH-safe append: NO heap, NO C++ objects — usable inside
		// __except filters.
		void recordFaultSEH (DWORD code, const char* phase)
		{
			wchar_t path [MAX_PATH + 80];
			if (!runtimeLogPath (path))
				return;
			HANDLE hf = CreateFileW (path, FILE_APPEND_DATA,
			                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
			                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return;
			SYSTEMTIME t;
			GetLocalTime (&t);
			char buf [512];
			sprintf (buf,
			         "%04d-%02d-%02d %02d:%02d:%02d tid=%lu FAULT code=0x%08lX phase=%s (process continues)\n",
			         t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
			         (unsigned long) GetCurrentThreadId (),
			         (unsigned long) code,
			         phase ? phase : "?");
			DWORD wr = 0;
			WriteFile (hf, buf, (DWORD) strlen (buf), &wr, nullptr);
			CloseHandle (hf);
		}
	}

	void SetPhase (const char* phase)
	{
		if (phase)
			g_phase.store (phase);
	}

	const char* GetPhase ()
	{
		return g_phase.load ();
	}

	std::atomic<bool> g_debugLog { true };

	void SetDebugLogging (bool enabled)
	{
		g_debugLog.store (enabled);
	}

	bool DebugLoggingEnabled ()
	{
		return g_debugLog.load ();
	}

	void AppendLogLine (const char* line)
	{
		if (!g_debugLog.load ())
			return;
		appendRuntimeLog (line ? line : "");
	}

	void RecordFault (DWORD code, const char* phase)
	{
		recordFaultSEH (code, phase);
	}

	void ParkThread (const char* reason)
	{
		appendRuntimeLog (reason ? reason : "parked");
		// Remember a real handle so FreeData can kill this thread
		// without letting it return (returning runs tbbmalloc cleanup).
		HANDLE self = nullptr;
		if (DuplicateHandle (GetCurrentProcess (), GetCurrentThread (),
		                     GetCurrentProcess (), &self, 0, FALSE, DUPLICATE_SAME_ACCESS))
		{
			LONG slot = InterlockedIncrement (&g_parkedCount) - 1;
			if (slot >= 0 && slot < 64)
				g_parked[slot] = self;
			else
				CloseHandle (self);
		}
		// An event that is never signalled: the thread sleeps here
		// until ShutdownAddOn terminates it.
		HANDLE ev = CreateEventW (nullptr, TRUE, FALSE, nullptr);
		if (ev)
			WaitForSingleObject (ev, INFINITE);
		else
			Sleep (INFINITE);
	}

	void ShutdownAddOn ()
	{
		appendRuntimeLog ("shutdown: releasing parked threads");
		if (g_vehHandle)
		{
			RemoveVectoredExceptionHandler (g_vehHandle);
			g_vehHandle = nullptr;
			g_vehInstalled = false;
		}
		if (g_prevFilter)
			SetUnhandledExceptionFilter (g_prevFilter);
		if (g_prevTerminate)
			std::set_terminate (g_prevTerminate);

		LONG n = g_parkedCount;
		if (n > 64)
			n = 64;
		for (LONG i = 0; i < n; ++i)
		{
			HANDLE h = g_parked[i];
			g_parked[i] = nullptr;
			if (!h)
				continue;
			// Kill the parked thread in place. It must not return:
			// CRT thread-exit would free tbbmalloc spans into the
			// corrupted pool and fault while Archicad is closing.
			TerminateThread (h, 0);
			CloseHandle (h);
		}
		appendRuntimeLog ("shutdown: parked threads terminated");
	}

	void InstallCrashHandler ()
	{
		if (g_handlerInstalled)
			return;
		g_handlerInstalled = true;
		g_mainThreadId = GetCurrentThreadId ();

		// C++ exceptions: std::terminate path (writes the dump, aborts).
		g_prevTerminate = std::set_terminate (terminateHandler);
		// Native (SEH) exceptions: filter path.
		g_prevFilter = SetUnhandledExceptionFilter (crashFilter);
		// Vectored path: observes MAIN-THREAD fatal faults that
		// ArchiCAD's own SEH would otherwise swallow (see crashVEH).
		if (!g_vehInstalled)
		{
			g_vehHandle = AddVectoredExceptionHandler (1, crashVEH);
			g_vehInstalled = (g_vehHandle != nullptr);
		}
	}
}
