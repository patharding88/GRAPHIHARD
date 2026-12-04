//
// GH AI Render — API Call Logger
//
// Dedicated logger for API call monitoring. Writes to
// %APPDATA%\GraphiHard\GH AI Render\api.log with structured
// one-line entries containing request/response metadata.
//
// Design: fire-and-forget, thread-safe, no heap allocation
// on the main thread. All entries are appended to a single
// log file with timestamps and ISO-8601 formatted times.
//

#pragma once

namespace GHAIRender
{
	// Start tracking an API call. Returns an opaque handle.
	void* APILogStart (const char* provider, const char* endpoint,
	                   size_t requestBytes, const char* model);

	// Log the HTTP status code and response size.
	void APILogStatus (void* call, int statusCode, size_t responseBytes);

	// Log the final response (success).
	void APILogResponse (void* call, int statusCode, size_t imageBytes);

	// Log an error with status code.
	void APILogError (void* call, int statusCode, size_t responseBytes, const char* error);

	// Finish tracking. Logs the elapsed time.
	void APILogFinish (void* call, bool success);
}
