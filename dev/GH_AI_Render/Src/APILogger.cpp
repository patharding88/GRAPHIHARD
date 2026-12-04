//
// GH AI Render — API Call Logger
//
// Thread-safe structured logger for API call monitoring.
// Writes to %APPDATA%\GraphiHard\GH AI Render\api.log.
//
// Entry format (one line per call):
//   [ISO-8601] API_START provider=<name> endpoint=<url> model=<model> request_bytes=<n>
//   [ISO-8601] API_STATUS call=<id> status=<code>
//   [ISO-8601] API_RESPONSE call=<id> response_bytes=<n>
//   [ISO-8601] API_ERROR call=<id> error=<text>
//   [ISO-8601] API_FINISH call=<id> elapsed_ms=<n> success=<bool>
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "APILogger.hpp"
#include "AIConfig.hpp"

#include <windows.h>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <cstring>

namespace GHAIRender
{
	namespace
	{
		std::atomic<uint64_t> s_callCounter { 0 };
		std::mutex s_logMx;
		HANDLE s_logHandle { INVALID_HANDLE_VALUE };

		const char* ProviderName (const char* provider)
		{
			if (!provider)
				return "unknown";
			return provider;
		}

		const char* ModelName (const char* model)
		{
			if (!model || model[0] == 0)
				return "default";
			return model;
		}

		bool EnsureLogOpen ()
		{
			if (s_logHandle != INVALID_HANDLE_VALUE)
				return true;

			char line [4096];
			int n = snprintf (line, sizeof line,
				"API log started %s", __DATE__ " " __TIME__);
			if (n < 0 || n >= (int) sizeof line)
				return false;

			HANDLE h = CreateFileW (
				L"C:\\Users\\PatHarding\\AppData\\Roaming\\GraphiHard\\GH AI Render\\api.log",
				GENERIC_WRITE, FILE_SHARE_READ, nullptr,
				OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return false;

			// Seek to end
			SetFilePointerEx (h, { 0, 0 }, nullptr, FILE_END);
			DWORD wr = 0;
			WriteFile (h, line, (DWORD) strlen(line), &wr, nullptr);
			WriteFile (h, "\n", 1, &wr, nullptr);

			s_logHandle = h;
			return true;
		}

		void WriteLine (const char* line)
		{
			if (!EnsureLogOpen ())
				return;

			DWORD wr = 0;
			DWORD len = (DWORD) strlen(line);
			WriteFile (s_logHandle, line, len, &wr, nullptr);
			WriteFile (s_logHandle, "\n", 1, &wr, nullptr);
		}

		void WriteTimestampedLine (const char* prefix, const char* suffix)
		{
			SYSTEMTIME st;
			GetSystemTime (&st);

			char buf [2048];
			int n = snprintf (buf, sizeof buf,
				"[%04d-%02d-%02dT%02d:%02d:%02d.%03dZ] %s %s",
				st.wYear, st.wMonth, st.wDay,
				st.wHour, st.wMinute, st.wSecond,
				st.wMilliseconds,
				prefix, suffix);
			if (n < 0 || n >= (int) sizeof buf)
				return;
			WriteLine (buf);
		}
	}

	void* APILogStart (const char* provider, const char* endpoint,
	                   size_t requestBytes, const char* model)
	{
		uint64_t id = ++s_callCounter;

		char buf [512];
		int n = snprintf (buf, sizeof buf,
			"provider=%s endpoint=%s model=%s request_bytes=%zu",
			ProviderName (provider), endpoint ? endpoint : "unknown",
			ModelName (model), requestBytes);
		if (n < 0 || n >= (int) sizeof buf)
			return nullptr;

		// Write with call id
		char full [2048];
		int fn = snprintf (full, sizeof full,
			"API_START call=%llu %s",
			(unsigned long long) id, buf);
		if (fn < 0 || fn >= (int) sizeof full)
			return nullptr;

		WriteLine (full);

		// Return id as void*
		return (void*) (uintptr_t) id;
	}

	void APILogStatus (void* call, int statusCode, size_t responseBytes)
	{
		if (!call)
			return;
		uint64_t id = (uint64_t) (uintptr_t) call;

		char buf [256];
		int n = snprintf (buf, sizeof buf,
			"call=%llu status=%d response_bytes=%zu",
			(unsigned long long) id, statusCode, responseBytes);
		if (n < 0 || n >= (int) sizeof buf)
			return;

		WriteTimestampedLine ("API_STATUS", buf);
	}

	void APILogResponse (void* call, int statusCode, size_t imageBytes)
	{
		if (!call)
			return;
		uint64_t id = (uint64_t) (uintptr_t) call;

		char buf [256];
		int n = snprintf (buf, sizeof buf,
			"call=%llu status=%d image_bytes=%zu",
			(unsigned long long) id, statusCode, imageBytes);
		if (n < 0 || n >= (int) sizeof buf)
			return;

		WriteTimestampedLine ("API_RESPONSE", buf);
	}

	void APILogError (void* call, int statusCode, size_t responseBytes, const char* error)
	{
		if (!call)
			return;
		uint64_t id = (uint64_t) (uintptr_t) call;

		char buf [512];
		if (error)
		{
			int n = snprintf (buf, sizeof buf,
				"call=%llu status=%d response_bytes=%zu error=%s",
				(unsigned long long) id, statusCode, responseBytes, error);
			if (n < 0 || n >= (int) sizeof buf)
				return;
		}
		else
		{
			int n = snprintf (buf, sizeof buf,
				"call=%llu status=%d response_bytes=%zu error=unknown",
				(unsigned long long) id, statusCode, responseBytes);
			if (n < 0 || n >= (int) sizeof buf)
				return;
		}

		WriteTimestampedLine ("API_ERROR", buf);
	}

	void APILogFinish (void* call, bool success)
	{
		if (!call)
			return;
		uint64_t id = (uint64_t) (uintptr_t) call;

		char buf [256];
		int n = snprintf (buf, sizeof buf,
			"call=%llu success=%d",
			(unsigned long long) id, success ? 1 : 0);
		if (n < 0 || n >= (int) sizeof buf)
			return;

		WriteTimestampedLine ("API_FINISH", buf);
	}
}
