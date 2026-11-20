//
// GH AI Render — heap guard (v1.0.5)
//
// The CRT allocator in ArchiCAD 28 is tbbmalloc's GLOBAL pool, and that
// pool is corrupted from process startup (warmup canary: a fresh thread's
// FIRST small allocation AVs — see runtime.log lines "warmup: step 3/5"
// + "FAULT ... phase=warmup"). Every thread in the process shares the
// pool. During a render our add-on allocates and frees multi-MB CRT
// blocks (the 8 MB capture buffer + GDI+ bitmap on the main thread; the
// JSON parse tree, HTTP response and decoded image on the worker). Those
// frees return spans that touch the poisoned free-list regions, and
// ArchiCAD's OWN post-command heap traffic then walks the corrupted list
// and faults INSIDE ArchiCAD.exe (AV at phase "manual:done", crash_
// 20261102_231140.txt — register R8 held UTF-16 garbage: a poisoned
// free-list node).
//
// RULE: no CRT-heap block allocated by this add-on is EVER freed, on any
// thread. A C++ object that owns heap memory must therefore not be a
// local variable (its destructor would free on the owning thread) —
// allocate it with Leak<T>() and let it live until process exit.
//
// Cost: a few MB per render (capture buffer, GDI+ bitmaps, JSON trees,
// response buffers), bounded by the number of renders per session —
// strictly safer than a fatal fault in ArchiCAD's own code.
//
// Residual (accepted) risk: small (< ~256 B) std::string growth
// temporaries on the WORKER thread only (contained by the worker's SEH
// guard). The main thread avoids them on the hot path by building
// strings with reserve() + append instead of repeated reallocation.
//

#pragma once

#include <new>

namespace GHAIRender
{
	// Heap-allocate a default-constructed T and NEVER free it.
	// Returns nullptr if the allocation fails (the pool may be degraded).
	template <class T>
	T* Leak ()
	{
		return new (std::nothrow) T;
	}
}
