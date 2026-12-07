//
// GH AI Render — AI image API providers implementation (WinHTTP)
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AIProvider.hpp"
#include "AIConfig.hpp"
#include "AIJson.hpp"
#include "AICrash.hpp"
#include "HeapGuard.hpp"

#include <windows.h>
#include <winhttp.h>
#include <objbase.h>
#include <wincodec.h>
#include <string>
#include <vector>
#include <sstream>
#include <cwctype>

#pragma comment (lib, "winhttp.lib")

namespace GHAIRender
{
	// first N bytes as hex (diagnostics: pin the format a payload claims to
	// be). v1.0.5 heap guard: writes into a caller stack buffer — the old
	// version returned a std::string (a heap temp freed every log line).
	static void hexBytesTo (char* out, size_t outLen, const uint8_t* p, size_t n)
	{
		static const char* H = "0123456789ABCDEF";
		size_t i = 0;
		for (size_t b = 0; b < n && i + 2 < outLen; ++b)
		{
			out[i++] = H[p[b] >> 4];
			out[i++] = H[p[b] & 15];
		}
		out[i] = 0;
	}

	// ---------------- base64 ----------------

	std::string B64Encode (const uint8_t* data, size_t len)
	{
		std::string out;
		out.reserve ((len + 2) / 3 * 4);
		static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
		size_t i = 0;
		while (i + 3 <= len)
		{
			unsigned v = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
			out += tbl[(v >> 18) & 63];
			out += tbl[(v >> 12) & 63];
			out += tbl[(v >> 6) & 63];
			out += tbl[v & 63];
			i += 3;
		}
		if (i + 1 == len)
		{
			unsigned v = data[i] << 16;
			out += tbl[(v >> 18) & 63];
			out += tbl[(v >> 12) & 63];
			out += "==";
		}
		else if (i + 2 == len)
		{
			unsigned v = (data[i] << 16) | (data[i + 1] << 8);
			out += tbl[(v >> 18) & 63];
			out += tbl[(v >> 12) & 63];
			out += tbl[(v >> 6) & 63];
			out += '=';
		}
		return out;
	}

	std::vector<uint8_t> B64Decode (const std::string& in)
	{
		std::vector<uint8_t> out;
		out.reserve (in.size () * 3 / 4 + 1);
		auto val = [] (char c) -> int
		{
			if (c >= 'A' && c <= 'Z') return c - 'A';
			if (c >= 'a' && c <= 'z') return c - 'a' + 26;
			if (c >= '0' && c <= '9') return c - '0' + 52;
			if (c == '+') return 62;
			if (c == '/') return 63;
			return -1;
		};
		int acc = 0, bits = -8;
		for (char c : in)
		{
			if (c == '=' || c == '\n' || c == '\r' || c == ' ')
				continue;
			int v = val (c);
			if (v < 0)
				continue;
			acc = (acc << 6) | v;
			bits += 6;
			if (bits >= 0)
			{
				out.push_back ((acc >> bits) & 0xFF);
				bits -= 8;
			}
		}
		return out;
	}

		// v1.0.5 heap guard: raw Win32 I/O — the old stdio version gave the
		// CRT heap a 4 KB stdio buffer alloc+free on every call.
		bool writeFileBytes (const WCHAR* path, const uint8_t* data, size_t len)
		{
			HANDLE h = CreateFileW (path, GENERIC_WRITE, 0, nullptr,
			                        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (h == INVALID_HANDLE_VALUE)
				return false;
			DWORD total = 0;
			BOOL ok = (len == 0);
			while (ok && total < len)
			{
				DWORD w = 0;
				ok = WriteFile (h, data + total, (DWORD) (len - total), &w, nullptr) && w > 0;
				total += w;
			}
			CloseHandle (h);
			return ok;
		}

		bool readFileBytesW (const WCHAR* path, std::vector<uint8_t>& out)
		{
			HANDLE h = CreateFileW (path, GENERIC_READ, FILE_SHARE_READ, nullptr,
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

	// WIC helpers (v1.0.12 — GDI+ is banned in this add-on: the SDK's
	// ImageCodecInfo struct is 104 bytes but gdiplus.dll writes 252 bytes
	// per encoder, so every GetImageEncoders call overflowed its
	// SDK-sized buffer and corrupted the shared heap with codec-table
	// data. See the header note in AICapture.cpp for the full story,
	// including the verified WIC 3 quirks.)
	static IWICImagingFactory* wicFactory ()
	{
		// Per-thread COM apartment, idempotent.
		HRESULT hr = CoInitializeEx (nullptr,
		                             COINIT_APARTMENTTHREADED | COINIT_MULTITHREADED);
		(void) hr;
		// CLSID_WICImagingFactory is a wincodec.h macro to the Windows 11
		// WIC 3 factory (the classic CLSID is not registered there).
		IWICImagingFactory* factory = nullptr;
		hr = CoCreateInstance (CLSID_WICImagingFactory, nullptr,
		                       CLSCTX_INPROC_SERVER,
		                       IID_PPV_ARGS (&factory));
		if (FAILED (hr))
			return nullptr;
		return factory;
	}

	std::vector<uint8_t> ToJpeg (const uint8_t* data, size_t len)
	{
		// already JPEG?
		if (len >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
		{
			std::vector<uint8_t> v (data, data + len);
			return v;
		}

		// WIC round-trip through temp files (write source -> decode ->
		// encode JPEG -> read back). v1.0.12: replaces the GDI+
		// FromFile/GetImageEncoders/Save chain — the encoder enumeration
		// was the proven heap-corruption source (AICapture.cpp note).
		WCHAR tmpSrc[MAX_PATH] = { 0 };
		WCHAR tmpOut[MAX_PATH] = { 0 };
		if (GetTempPathW (MAX_PATH, tmpSrc) == 0 ||
		    !GetTempFileNameW (nullptr, L"ghair", 1, tmpSrc) ||
		    GetTempPathW (MAX_PATH, tmpOut) == 0 ||
		    !GetTempFileNameW (nullptr, L"ghair", 2, tmpOut))
			return {};
		if (!writeFileBytes (tmpSrc, data, len))
		{
			DeleteFileW (tmpSrc);
			return {};
		}

		std::vector<uint8_t> result;
		char lbuf [256];
		char hex [16];
		hexBytesTo (hex, sizeof (hex), data, len < 8 ? len : 8);

		IWICImagingFactory* factory = wicFactory ();
		if (!factory)
		{
			sprintf (lbuf, "ToJpeg: WIC factory start FAILED (src %zu bytes, magic %s)",
			         len, hex);
			GHAIRender::AppendLogLine (lbuf);
			DeleteFileW (tmpSrc);
			DeleteFileW (tmpOut);
			return {};
		}

		IWICBitmapDecoder* decoder = nullptr;
		IWICBitmapFrameDecode* srcFrame = nullptr;
		IWICStream* stream = nullptr;
		IWICBitmapEncoder* enc = nullptr;
		IWICBitmapFrameEncode* dstFrame = nullptr;
		HRESULT hr = S_OK;

		// WIC 3 quirk (verified): CreateDecoderFromFilename fails on this
		// Windows 11 build (error 0x88982F50) — the file-HANDLE variant
		// works, so decode through a GENERIC_READ handle.
		{
			HANDLE fh = CreateFileW (tmpSrc, GENERIC_READ, FILE_SHARE_READ, nullptr,
			                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (fh != INVALID_HANDLE_VALUE)
			{
				hr = factory->CreateDecoderFromFileHandle ((ULONG_PTR) fh, nullptr,
				                                           WICDecodeMetadataCacheOnDemand,
				                                           &decoder);
				CloseHandle (fh);
			}
			else
				hr = HRESULT_FROM_WIN32 (GetLastError ());
		}
		if (SUCCEEDED (hr) && decoder)
			hr = decoder->GetFrame (0, &srcFrame);
		if (SUCCEEDED (hr) && srcFrame)
		{
			sprintf (lbuf, "ToJpeg: WIC decode OK (src %zu bytes, magic %s)",
			         len, hex);
			GHAIRender::AppendLogLine (lbuf);
		}
		if (SUCCEEDED (hr) && srcFrame)
		{
			hr = factory->CreateStream (&stream);
			if (SUCCEEDED (hr) && stream)
				hr = stream->InitializeFromFilename (tmpOut, GENERIC_WRITE);
		}
		if (SUCCEEDED (hr))
			hr = factory->CreateEncoder (GUID_ContainerFormatJpeg, nullptr, &enc);
		if (SUCCEEDED (hr) && enc)
			hr = enc->Initialize (stream, WICBitmapEncoderNoCache);
		if (SUCCEEDED (hr) && enc)
			hr = enc->CreateNewFrame (&dstFrame, nullptr);
		if (SUCCEEDED (hr) && dstFrame)
			hr = dstFrame->Initialize (nullptr);
		if (SUCCEEDED (hr) && dstFrame && srcFrame)
		{
			WICPixelFormatGUID fmt;
			if (SUCCEEDED (srcFrame->GetPixelFormat (&fmt)))
				hr = dstFrame->SetPixelFormat (&fmt);
			if (SUCCEEDED (hr))
			{
				// WIC 3 quirk (verified): WriteSource rejects a raw
				// IWICBitmapFrameDecode (0x88982F60) — route it through a
				// fresh IWICBitmap first.
				IWICBitmap* conv = nullptr;
				HRESULT hrx = factory->CreateBitmapFromSource (srcFrame,
				                                              WICBitmapCacheOnDemand,
				                                              &conv);
				if (SUCCEEDED (hrx) && conv)
					hr = dstFrame->WriteSource (conv, nullptr);
				if (conv)
					conv->Release ();
			}
			if (SUCCEEDED (hr))
				hr = dstFrame->Commit ();
		}
		if (SUCCEEDED (hr) && enc)
			hr = enc->Commit ();

		if (SUCCEEDED (hr))
			readFileBytesW (tmpOut, result);
		else
		{
			sprintf (lbuf, "ToJpeg: WIC encode FAILED (HRESULT 0x%08lX, src %zu bytes, magic %s)",
			         (unsigned long) hr, len, hex);
			GHAIRender::AppendLogLine (lbuf);
			DeleteFileW (tmpOut);
		}

		if (dstFrame) dstFrame->Release ();
		if (enc) enc->Release ();
		if (stream) stream->Release ();
		if (srcFrame) srcFrame->Release ();
		if (decoder) decoder->Release ();
		factory->Release ();

		DeleteFileW (tmpSrc);
		return result;
	}

	// ---------------- WinHTTP core ----------------

	namespace
	{
		struct UrlParts
		{
			std::wstring host;
			std::wstring path;
			int port = -1;
			bool https = true;
		};

		bool splitUrl (const std::string& urlUtf8, UrlParts& out, std::string& err)
		{
			std::wstring u = U8ToW (urlUtf8);
			std::wstring::size_type scheme = u.find (L"://");
			if (scheme == std::wstring::npos)
			{
				err = "URL must start with http:// or https://";
				return false;
			}
			std::wstring s = u.substr (0, scheme);
			for (auto& c : s) c = (wchar_t) std::towlower (c);
			out.https = (s != L"http");
			std::wstring rest = u.substr (scheme + 3);
			std::wstring::size_type slash = rest.find (L'/');
			std::wstring hostPort = (slash == std::wstring::npos) ? rest : rest.substr (0, slash);
			out.path = (slash == std::wstring::npos) ? L"/" : rest.substr (slash);
			std::wstring::size_type colon = hostPort.find (L':');
			if (colon == std::wstring::npos)
			{
				out.host = hostPort;
				out.port = out.https ? 443 : 80;
			}
			else
			{
				out.host = hostPort.substr (0, colon);
				int portNum = 0;
				for (wchar_t pc : hostPort.substr (colon + 1))
				{
					if (pc < L'0' || pc > L'9')
						break;
					portNum = portNum * 10 + (pc - L'0');
				}
				out.port = (portNum > 0) ? portNum : (out.https ? 443 : 80);
			}
			if (out.host.empty ())
			{
				err = "URL has no host";
				return false;
			}
			return true;
		}

		std::string lastWinError ()
		{
			DWORD e = GetLastError ();
			wchar_t buf[256];
			DWORD n = FormatMessageW (FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, e, 0, buf, 256, nullptr);
			while (n > 0 && (buf[n - 1] == L'\n' || buf[n - 1] == L'\r' || buf[n - 1] == L' '))
				--n;
			std::string msg = WToU8 (std::wstring (buf, n));
			return msg + " (" + std::to_string (e) + ")";
		}

		bool httpPost (const std::string& url, const std::wstring& headers, const std::vector<uint8_t>& body,
		               int& statusOut, std::vector<uint8_t>& respOut, std::string& err, unsigned timeoutMs = 240000)
		{
			UrlParts u;
			if (!splitUrl (url, u, err))
				return false;

			DWORD connTimeout = 20000;
			HINTERNET hSession = WinHttpOpen (L"GH AI Render/1.0 (ArchiCAD add-on)",
			                                  WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
			                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
			if (!hSession)
			{
				err = "WinHttpOpen failed: " + lastWinError ();
				return false;
			}
			WinHttpSetOption (hSession, WINHTTP_OPTION_CONNECT_TIMEOUT, &connTimeout, sizeof (connTimeout));

			HINTERNET hConnect = WinHttpConnect (hSession, u.host.c_str (),
			                                     (u.port == (u.https ? 443 : 80))
			                                         ? (u.https ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT)
			                                         : (INTERNET_PORT) u.port, 0);
			if (!hConnect)
			{
				err = "WinHttpConnect failed: " + lastWinError ();
				WinHttpCloseHandle (hSession);
				return false;
			}

			HINTERNET hRequest = WinHttpOpenRequest (hConnect, L"POST", u.path.c_str (), nullptr,
			                                         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
			                                         u.https ? WINHTTP_FLAG_SECURE : 0);
			if (!hRequest)
			{
				err = "WinHttpOpenRequest failed: " + lastWinError ();
				WinHttpCloseHandle (hConnect);
				WinHttpCloseHandle (hSession);
				return false;
			}
			WinHttpSetOption (hRequest, WINHTTP_OPTION_SEND_TIMEOUT, &timeoutMs, sizeof (timeoutMs));
			WinHttpSetOption (hRequest, WINHTTP_OPTION_RECEIVE_TIMEOUT, &timeoutMs, sizeof (timeoutMs));

			// LOG: API request details (never the key)
			{
				char lbuf [512];
				int reqSize = (int) body.size ();
				snprintf (lbuf, sizeof (lbuf), "API CALL: POST %s (body %d bytes)", url.c_str (), reqSize);
				GHAIRender::AppendLogLine (lbuf);
			}

			// One WinHttpAddRequestHeaders call with a combined CRLF block
			// was dropping the Authorization line, so OpenAI answered 401
			// "Missing bearer or basic authentication in header". Add each
			// line on its own.
			if (!headers.empty ())
			{
				size_t pos = 0;
				int hdrN = 0;
				while (pos < headers.size ())
				{
					size_t eol = headers.find (L"\r\n", pos);
					size_t lineEnd = (eol == std::wstring::npos) ? headers.size () : eol;
					if (lineEnd > pos)
					{
						std::wstring line = headers.substr (pos, lineEnd - pos);
						BOOL ok = WinHttpAddRequestHeaders (hRequest, line.c_str (), (DWORD) -1,
						                                    WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
						char hbuf [256];
						if (line.compare (0, 14, L"Authorization:") == 0)
						{
							const wchar_t* scheme = L"missing";
							if (line.find (L"Bearer ") != std::wstring::npos)
								scheme = L"Bearer";
							else if (line.find (L"Basic ") != std::wstring::npos)
								scheme = L"Basic";
							snprintf (hbuf, sizeof (hbuf), "httpPost: hdr[%d] 'Authorization' scheme=%ls %s",
							          ++hdrN, scheme, ok ? "OK" : "FAIL");
						}
						else
						{
							size_t colon = line.find (L':');
							std::string name = (colon == std::wstring::npos)
							                       ? WToU8 (line)
							                       : WToU8 (line.substr (0, colon));
							snprintf (hbuf, sizeof (hbuf), "httpPost: hdr[%d] '%s' = %s",
							          ++hdrN, name.c_str (), ok ? "OK" : "FAIL");
						}
						GHAIRender::AppendLogLine (hbuf);
					}
					if (eol == std::wstring::npos)
						break;
					pos = eol + 2;
				}
			}

			// Start timing the request
			clock_t reqStart = clock ();

			BOOL sent = WinHttpSendRequest (hRequest, 0, 0,
			                        body.empty () ? nullptr : const_cast<uint8_t*> (body.data ()),
			                        (DWORD) body.size (), (DWORD) body.size (), 0);
			if (!sent || !WinHttpReceiveResponse (hRequest, nullptr))
			{
				err = "HTTP request failed: " + lastWinError ();
				WinHttpCloseHandle (hRequest);
				WinHttpCloseHandle (hConnect);
				WinHttpCloseHandle (hSession);
				return false;
			}

			DWORD code = 0;
			DWORD len = sizeof (code);
			WinHttpQueryHeaders (hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
			                     WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX);
			statusOut = (int) code;

			// LOG: API response status
			{
				char lbuf [256];
				int elapsedMs = (int) ((clock () - reqStart) / CLOCKS_PER_SEC * 1000);
				snprintf (lbuf, sizeof (lbuf), "API CALL: HTTP %d (received headers in %d ms)", code, elapsedMs);
				GHAIRender::AppendLogLine (lbuf);
			}

			// v1.0.5 heap guard: ONE reused 64 KB read buffer (LEAKED) instead
			// of a fresh vector per read — the old loop alloc'd + freed a
			// 16-64 KB span on EVERY iteration of the response read.
			// respOut is pre-sized so the inserts below never reallocate.
			respOut.reserve (512 * 1024);
			std::vector<uint8_t>* chunk = Leak<std::vector<uint8_t>> ();
			if (chunk)
				chunk->resize (65536);

			for (;;)
			{
				DWORD avail = 0;
				if (!WinHttpQueryDataAvailable (hRequest, &avail) || avail == 0)
					break;
				const DWORD want = (avail > 65536) ? 65536 : avail;
				DWORD rd = 0;
				if (!chunk || !WinHttpReadData (hRequest, chunk->data (), want, &rd) || rd == 0)
					break;
				respOut.insert (respOut.end (), chunk->begin (), chunk->begin () + rd);
				if (rd < want)
					break;
			}

			// LOG: API response body details
			{
				char lbuf [512];
				int respSize = (int) respOut.size ();
				int elapsedMs = (int) ((clock () - reqStart) / CLOCKS_PER_SEC * 1000);
				snprintf (lbuf, sizeof (lbuf), "API CALL: Complete - HTTP %d, response %d bytes, total time %d ms",
				          statusOut, respSize, elapsedMs);
				GHAIRender::AppendLogLine (lbuf);
				// Log first few bytes of response
				if (respSize > 0 && respSize < 200)
				{
					char hex [400];
					hexBytesTo (hex, sizeof (hex), respOut.data (), respSize);
					char hbuf [512];
					snprintf (hbuf, sizeof (hbuf), "API CALL: Response body (hex): %s", hex);
					GHAIRender::AppendLogLine (hbuf);
				}
				else if (respSize >= 200)
				{
					char hex [400];
					hexBytesTo (hex, sizeof (hex), respOut.data (), 196);
					char hbuf [512];
					snprintf (hbuf, sizeof (hbuf), "API CALL: Response body (first 196 bytes hex): %s ...", hex);
					GHAIRender::AppendLogLine (hbuf);
				}
			}

			WinHttpCloseHandle (hRequest);
			WinHttpCloseHandle (hConnect);
			WinHttpCloseHandle (hSession);
			return true;
		}

		// multipart/form-data builder (binary safe).
		// v1.0.5 heap guard: writes into a caller (LEAKED) vector; part
		// headers are composed into a stack buffer with snprintf instead of
		// per-field std::string concatenation temporaries.
		const char* const kBoundary = "ghAIBoundary7d9f3e2a1b";

		void buildMultipart (
			const std::vector<std::pair<std::string, std::string>>& fields,
			const std::vector<std::pair<std::string, const std::vector<uint8_t>*>>& files,
			std::vector<uint8_t>& out)
		{
			char hdr [8192];
			for (const auto& f : fields)
			{
				const int n = snprintf (hdr, sizeof hdr,
					"--%s\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n%s\r\n",
					kBoundary, f.first.c_str (), f.second.c_str ());
				if (n > 0)
					out.insert (out.end (), (const uint8_t*) hdr,
					          (const uint8_t*) hdr + (n < (int) sizeof hdr ? (size_t) n : sizeof hdr - 1));
			}
			int fileIndex = 0;
			for (const auto& f : files)
			{
				if (!f.second || f.second->empty ())
					continue;
				const std::vector<uint8_t>& b = *f.second;
				const char* fname = fileIndex == 0 ? "view.jpg" : "anchor.jpg";
				const char* ctype = "image/jpeg";
				if (b.size () >= 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G')
				{
					ctype = "image/png";
					fname = fileIndex == 0 ? "view.png" : "anchor.png";
				}
				else if (b.size () >= 12 && b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F')
				{
					ctype = "image/webp";
					fname = fileIndex == 0 ? "view.webp" : "anchor.webp";
				}
				++fileIndex;
				const int n = snprintf (hdr, sizeof hdr,
					"--%s\r\nContent-Disposition: form-data; name=\"%s\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n",
					kBoundary, f.first.c_str (), fname, ctype);
				if (n > 0)
					out.insert (out.end (), (const uint8_t*) hdr,
					          (const uint8_t*) hdr + (n < (int) sizeof hdr ? (size_t) n : sizeof hdr - 1));
				out.insert (out.end (), f.second->begin (), f.second->end ());
				out.insert (out.end (), (const uint8_t*) "\r\n", (const uint8_t*) "\r\n" + 2);
			}
			out.insert (out.end (), (const uint8_t*) "--", (const uint8_t*) "--" + 2);
			out.insert (out.end (), (const uint8_t*) kBoundary, (const uint8_t*) kBoundary + strlen (kBoundary));
			out.insert (out.end (), (const uint8_t*) "--\r\n", (const uint8_t*) "--\r\n" + 4);
		}

		// extract image from JSON API responses: data[0].b64_json, artifacts[0]
		// v1.0.5 heap guard: the parsed tree (1-2 MB for a b64 response) and
		// the b64 string are LEAKED — returning them to the pool was a
		// multi-MB free on the worker every render.
		bool imageFromJson (const std::string& body, std::vector<uint8_t>& out)
		{
			AIJson::Value* root = Leak<AIJson::Value> ();
			std::vector<uint8_t>* img = Leak<std::vector<uint8_t>> ();
			if (!root || !img)
				return false;
			if (!AIJson::Value::parse (body, *root))
				return false;
			if (root->type != AIJson::Value::Object)
				return false;
			if (const AIJson::Value* data = root->find ("data"))
			{
				if (data->type == AIJson::Value::Array && data->at (0) && data->at (0)->find ("b64_json"))
				{
					std::string* b64 = Leak<std::string> (); // LEAKED
					if (b64)
					{
						*b64 = data->at (0)->find ("b64_json")->getString ();
						*img = B64Decode (*b64);
						if (!img->empty ())
						{
							out = std::move (*img);
							return true;
						}
					}
				}
			}
			if (const AIJson::Value* art = root->find ("artifacts"))
			{
				if (art->type == AIJson::Value::Array && art->at (0) && art->at (0)->type == AIJson::Value::String)
				{
					std::string* b64 = Leak<std::string> (); // LEAKED
					if (b64)
					{
						*b64 = art->at (0)->getString ();
						*img = B64Decode (*b64);
						if (!img->empty ())
						{
							out = std::move (*img);
							return true;
						}
					}
				}
			}
			return false;
		}

		// v1.0.5 heap guard: LEAKED parsed tree; result via out-param
		// (the old version returned a std::string and was even called
		// TWICE per error, parsing the whole response twice).
		bool apiErrorFromJson (const std::string& body, std::string& out)
		{
			AIJson::Value* root = Leak<AIJson::Value> ();
			if (!root)
				return false;
			if (AIJson::Value::parse (body, *root) && root->type == AIJson::Value::Object)
			{
				if (const AIJson::Value* e = root->find ("error"))
				{
					if (e->type == AIJson::Value::Object)
					{
						if (const AIJson::Value* m = e->find ("message"))
						{
							out = m->getString ("API error");
							return true;
						}
					}
					if (e->type == AIJson::Value::String)
					{
						out = e->getString ("API error");
						return true;
					}
				}
				if (const AIJson::Value* m = root->find ("message"))
				{
					out = m->getString ();
					return true;
				}
			}
			return false;
		}

		// split "1536x1024, high" into (size, quality)
		void splitSizeQuality (const std::string& sq, std::string& size, std::string& quality)
		{
			size_t c = sq.find (',');
			size = (c == std::string::npos) ? sq : sq.substr (0, c);
			quality = (c == std::string::npos) ? "" : sq.substr (c + 1);
			auto trim = [] (std::string& s)
			{
				size_t a = s.find_first_not_of (" 	");
				size_t b = s.find_last_not_of (" 	");
				s = (a == std::string::npos) ? "" : s.substr (a, b - a + 1);
			};
			trim (size);
			trim (quality);
		}
	}

	// ---------------- OpenAI / ChatGPT ----------------

	ProviderResult RenderOpenAI (const AIConfig& cfg, const std::vector<uint8_t>* refJpeg)
	{
		ProviderResult r;
		std::string size, quality;
		splitSizeQuality (cfg.sizeQuality, size, quality);
		if (size.empty ())
			size = "1536x1024";

		bool gptImage = cfg.model.compare (0, 9, "gpt-image") == 0;
		std::string prompt = cfg.prompt;
		if (!cfg.negative.empty ())
			prompt += " Avoid: " + cfg.negative;

		std::wstring auth = L"Authorization: Bearer " + U8ToW (cfg.openaiKey) + L"\r\n";

		std::string url;
		// v1.0.5 heap guard: LEAKED — request body (up to ~1 MB multipart)
		// and response (~450 KB) are never freed.
		std::vector<uint8_t>* body = Leak<std::vector<uint8_t>> ();
		if (!body)
		{
			r.error = "Out of memory.";
			return r;
		}
		std::wstring headers;

		if (gptImage)
		{
			bool isEdit = (refJpeg != nullptr && !refJpeg->empty ());
			if (cfg.useAnchor && !isEdit)
			{
				r.error = "The style reference image is for the look only. Turn on \"Use the current 3D window as the reference image\" so the building comes from the 3D view.";
				return r;
			}
			std::vector<uint8_t>* anchor = nullptr;
			if (cfg.useAnchor && isEdit)
			{
				if (cfg.anchorFile.empty () || cfg.folder.empty ())
				{
					r.error = "Include the style reference image is ticked, but no picture is saved. Paste a path in AI Render Settings.";
					return r;
				}
				for (const char* s = cfg.anchorFile.c_str (); *s; ++s)
				{
					if (*s == '/' || *s == '\\' || *s == ':')
					{
						r.error = "The style reference image name in AI Render.json is not a file in the settings folder.";
						return r;
					}
				}
				wchar_t ap [MAX_PATH];
				wchar_t name [256];
				if (MultiByteToWideChar (CP_UTF8, 0, cfg.anchorFile.c_str (), -1, name, 256) <= 0)
				{
					r.error = "The style reference image name could not be read.";
					return r;
				}
				if (swprintf (ap, MAX_PATH, L"%s\\%s", cfg.folder.c_str (), name) < 0)
				{
					r.error = "The style reference image path is too long.";
					return r;
				}
				anchor = Leak<std::vector<uint8_t>> ();
				if (!anchor || !readFileBytesW (ap, *anchor) || anchor->empty ())
				{
					r.error = "The style reference image could not be read. Paste the path again in AI Render Settings.";
					return r;
				}
				if (anchor->size () > 20u * 1024u * 1024u)
				{
					r.error = "The style reference image is over 20 MB. Choose a smaller JPEG, PNG or WebP.";
					return r;
				}
				char lbuf [160];
				snprintf (lbuf, sizeof lbuf, "OpenAI: anchor attached (%u bytes). The 3D view is the building.",
				          (unsigned) anchor->size ());
				GHAIRender::AppendLogLine (lbuf);
			}
			url = std::string ("https://api.openai.com/v1/images/") + (isEdit ? "edits" : "generations");
			if (isEdit)
			{
				if (anchor && !anchor->empty ())
				{
					// Image 1 is the control. The user's text and image 2
					// may change the finish only, so the lock is repeated
					// after the prompt where it is not drowned out.
					prompt = "Image 1 is the control image and it must be re-rendered, like a ControlNet. "
					         "It is the only source of the building, camera, storeys, openings, roof, garage, site and proportions. "
					         "Image 2 is appearance only: materials, colours, lighting mood and photographic finish. "
					         "Do not copy image 2's building, camera, landscaping or layout. "
					         + prompt
					         + " Preserve the exact layout, proportions and perspective of image 1. "
					           "Change only materials, daylight and photographic finish. "
					           "Do not design a different house and do not move the camera.";
				}
				else
				{
					// gpt-image-2 has no input_fidelity field (sending one
					// is rejected). The prompt is the weight: the attached
					// view is the control, and the user's text is the finish.
					prompt = "The attached image is the control image and it must be re-rendered, like a ControlNet. "
					         "It is the only source of the building, camera, storeys, openings, roof, garage, site and proportions. "
					         + prompt
					         + " Preserve the exact layout, proportions and perspective of the attached image. "
					           "Change only materials, daylight and photographic finish. "
					           "Do not design a different house, do not move the camera, and do not add or remove building elements.";
				}
				{
					char pbuf [200];
					snprintf (pbuf, sizeof pbuf, "OpenAI: control prompt (%u chars): %.120s",
					          (unsigned) prompt.size (), prompt.c_str ());
					GHAIRender::AppendLogLine (pbuf);
				}
				// Edits still carry the reference image as a multipart file
				// (verified live 2026-10-29: /edits 200 with multipart).
				auto* fields = Leak<std::vector<std::pair<std::string, std::string>>> (); // LEAKED
				auto* files = Leak<std::vector<std::pair<std::string, const std::vector<uint8_t>*>>> (); // LEAKED
				if (!fields || !files)
				{
					r.error = "Out of memory.";
					return r;
				}
				fields->push_back (std::make_pair (std::string ("model"), cfg.model));
				fields->push_back (std::make_pair (std::string ("prompt"), prompt));
				fields->push_back (std::make_pair (std::string ("size"), size));
				if (!quality.empty ())
					fields->push_back (std::make_pair (std::string ("quality"), quality));
				// ask the API for JPEG directly so the GDI+ re-encode is skipped
				fields->push_back (std::make_pair (std::string ("output_format"), std::string ("jpeg")));
				files->push_back (std::make_pair (std::string ("image[]"), refJpeg));
				if (anchor && !anchor->empty ())
					files->push_back (std::make_pair (std::string ("image[]"), anchor));
				buildMultipart (*fields, *files, *body);
				headers += L"Content-Type: multipart/form-data; boundary=" + U8ToW (kBoundary) + L"\r\n";
			}
			else
			{
				// 2026-10-29: the gpt-image-2.x API now rejects multipart on
				// /generations (HTTP 400 "only accepts application/json"), so
				// send JSON. output_format=jpeg (verified live) makes the API
				// return JPEG bytes directly — the pass-through in ToJpeg then
				// skips the in-process GDI+ decode/encode that wedges on this
				// machine's corrupted tbbmalloc heap.
				// v1.0.5 heap guard: LEAKED request tree + serialized JSON.
				AIJson::Value* obj = Leak<AIJson::Value> ();
				if (!obj)
				{
					r.error = "Out of memory.";
					return r;
				}
				obj->type = AIJson::Value::Object;
				auto addS = [&obj] (const char* k, const std::string& v)
				{
					AIJson::Value vv;
					vv.type = AIJson::Value::String;
					vv.str = v;
					obj->obj.push_back (std::make_pair (k, vv));
				};
				addS ("model", cfg.model);
				addS ("prompt", prompt);
				addS ("size", size);
				if (!quality.empty ())
					addS ("quality", quality);
				addS ("output_format", "jpeg");
				std::string* json = Leak<std::string> (); // LEAKED
				if (!json)
				{
					r.error = "Out of memory.";
					return r;
				}
				*json = obj->dump ();
				body->assign (json->begin (), json->end ());
				headers += L"Content-Type: application/json\r\n";
			}
		}
		else
		{
			// dall-e-3 / dall-e-2: JSON (generations only; dall-e has no image edit)
			url = "https://api.openai.com/v1/images/generations";
			std::string dallSize;
			if (size == "1024x1792" || size == "1792x1024" || size == "1024x1024")
				dallSize = size;
			else
				dallSize = "1024x1024";
			// build JSON with the parser's escaping for safety:
			// v1.0.5 heap guard: LEAKED request tree + serialized JSON.
			AIJson::Value* obj = Leak<AIJson::Value> ();
			if (!obj)
			{
				r.error = "Out of memory.";
				return r;
			}
			obj->type = AIJson::Value::Object;
			AIJson::Value vm, vp, vn, vs;
			vm.type = AIJson::Value::String; vm.str = cfg.model;
			vp.type = AIJson::Value::String; vp.str = prompt;
			vn.type = AIJson::Value::Number; vn.number = 1;
			vs.type = AIJson::Value::String; vs.str = dallSize;
			obj->obj.push_back (std::make_pair ("model", vm));
			obj->obj.push_back (std::make_pair ("prompt", vp));
			obj->obj.push_back (std::make_pair ("n", vn));
			obj->obj.push_back (std::make_pair ("size", vs));
			std::string* json = Leak<std::string> (); // LEAKED
			if (!json)
			{
				r.error = "Out of memory.";
				return r;
			}
			*json = obj->dump ();
			body->assign (json->begin (), json->end ());
			headers += L"Content-Type: application/json\r\n";
		}
		headers += auth;

		int status = 0;
		std::vector<uint8_t>* resp = Leak<std::vector<uint8_t>> (); // LEAKED
		if (!resp)
		{
			r.error = "Out of memory.";
			return r;
		}
		if (!httpPost (url, headers, *body, status, *resp, r.error, 300000))
			return r;

		// v1.0.5 heap guard: LEAKED (~450 KB UTF-8 copy of the response).
		std::string* bodyStr = Leak<std::string> ();
		if (!bodyStr)
		{
			r.error = "Out of memory.";
			return r;
		}
		*bodyStr = std::string (resp->begin (), resp->end ());
		{
			char lbuf [448];
			char hex [16];
			hexBytesTo (hex, sizeof (hex), resp->data (), resp->empty () ? 0 : (resp->size () < 8 ? resp->size () : 8));
			sprintf (lbuf, "OpenAI: HTTP %d, resp %zu bytes, magic %s",
			         status, resp->size (), hex);
			GHAIRender::AppendLogLine (lbuf);
		}
		std::vector<uint8_t>* img = Leak<std::vector<uint8_t>> (); // LEAKED
		if (img && imageFromJson (*bodyStr, *img))
		{
			if (!img->empty ())
			{
				char lbuf [256];
				char hex [16];
				hexBytesTo (hex, sizeof (hex), img->data (), img->size () < 8 ? img->size () : 8);
				sprintf (lbuf, "OpenAI: b64 decoded %zu bytes, magic %s",
				         img->size (), hex);
				GHAIRender::AppendLogLine (lbuf);
				r.image = ToJpeg (img->data (), img->size ());
				r.ok = !r.image.empty ();
				if (!r.ok)
					r.error = "could not convert API image to JPEG";
				return r;
			}
		}
		// maybe the response is a raw image (unlikely from OpenAI, but be nice)
		if (resp->size () > 100 && (*resp)[0] == 0xFF && (*resp)[1] == 0xD8)
		{
			r.image = std::move (*resp); // no copy; resp itself is leaked
			r.ok = true;
			return r;
		}
		// v1.0.5 heap guard: LEAKED error text (parsed once, not twice).
		std::string* apiErr = Leak<std::string> ();
		r.error = "HTTP " + std::to_string (status) + ": ";
		if (apiErr && apiErrorFromJson (*bodyStr, *apiErr) && !apiErr->empty ())
			r.error += *apiErr;
		else
			r.error += bodyStr->substr (0, 600);
		return r;
	}

	// ---------------- Stability AI ----------------

	ProviderResult RenderStability (const AIConfig& cfg, const std::vector<uint8_t>* refJpeg)
	{
		ProviderResult r;
		std::string size, quality;
		splitSizeQuality (cfg.sizeQuality, size, quality);
		// SDXL 1024-based
		int w = 1024, h = 1024;
		{
			std::string s = size;
			size_t x = s.find ('x');
			if (x != std::string::npos)
			{
				int a = std::atoi (s.substr (0, x).c_str ());
				int b = std::atoi (s.substr (x + 1).c_str ());
				if (a > 0 && b > 0)
				{
					// scale to SDXL-ish multiples of 8, max 1024
					double sc = 1024.0 / (a > b ? a : b);
					w = ((int) (a * sc) / 8) * 8;
					h = ((int) (b * sc) / 8) * 8;
					if (w < 512) w = 512;
					if (h < 512) h = 512;
				}
			}
		}

		std::wstring auth = L"Authorization: Bearer " + U8ToW (cfg.stabilityKey) + L"\r\n";
		std::string url;
		// v1.0.5 heap guard: LEAKED — request body and response are never freed.
		std::vector<uint8_t>* body = Leak<std::vector<uint8_t>> ();
		if (!body)
		{
			r.error = "Out of memory.";
			return r;
		}
		std::wstring headers;

		bool isEdit = (refJpeg != nullptr && !refJpeg->empty ());
		if (isEdit)
		{
			url = "https://api.stability.ai/v1/generation/stable-diffusion-xl-1024-v1-0/image-to-image";
			auto* fields = Leak<std::vector<std::pair<std::string, std::string>>> (); // LEAKED
			auto* files = Leak<std::vector<std::pair<std::string, const std::vector<uint8_t>*>>> (); // LEAKED
			if (!fields || !files)
			{
				r.error = "Out of memory.";
				return r;
			}
			fields->push_back (std::make_pair (std::string ("prompt"), cfg.prompt));
			if (!cfg.negative.empty ())
				fields->push_back (std::make_pair (std::string ("negative_prompt"), cfg.negative));
			fields->push_back (std::make_pair (std::string ("strength"), "0.55"));
			fields->push_back (std::make_pair (std::string ("width"), std::to_string (w)));
			fields->push_back (std::make_pair (std::string ("height"), std::to_string (h)));
			fields->push_back (std::make_pair (std::string ("samples"), "1"));
			files->push_back (std::make_pair (std::string ("image"), refJpeg));
			buildMultipart (*fields, *files, *body);
			headers += L"Content-Type: multipart/form-data; boundary=" + U8ToW (kBoundary) + L"\r\n";
		}
		else
		{
			url = "https://api.stability.ai/v1/generation/stable-diffusion-xl-1024-v1-0/text-to-image";
			// v1.0.5 heap guard: LEAKED request tree + serialized JSON.
			AIJson::Value* obj = Leak<AIJson::Value> ();
			if (!obj)
			{
				r.error = "Out of memory.";
				return r;
			}
			obj->type = AIJson::Value::Object;
			auto add = [&obj] (const char* k, const std::string& v)
			{
				AIJson::Value vv;
				vv.type = AIJson::Value::String;
				vv.str = v;
				obj->obj.push_back (std::make_pair (k, vv));
			};
			auto addNum = [&obj] (const char* k, double v)
			{
				AIJson::Value vv;
				vv.type = AIJson::Value::Number;
				vv.number = v;
				obj->obj.push_back (std::make_pair (k, vv));
			};
			add ("text", cfg.prompt);
			if (!cfg.negative.empty ())
				add ("negative_prompt", cfg.negative);
			addNum ("cfg_scale", 7.5);
			addNum ("width", w);
			addNum ("height", h);
			addNum ("samples", 1);
			std::string* json = Leak<std::string> (); // LEAKED
			if (!json)
			{
				r.error = "Out of memory.";
				return r;
			}
			*json = obj->dump ();
			body->assign (json->begin (), json->end ());
			headers += L"Content-Type: application/json\r\n";
		}
		headers += auth;

		int status = 0;
		std::vector<uint8_t>* resp = Leak<std::vector<uint8_t>> (); // LEAKED
		if (!resp)
		{
			r.error = "Out of memory.";
			return r;
		}
		if (!httpPost (url, headers, *body, status, *resp, r.error, 300000))
			return r;

		// v1.0.5 heap guard: LEAKED UTF-8 copy of the response.
		std::string* bodyStr = Leak<std::string> ();
		if (!bodyStr)
		{
			r.error = "Out of memory.";
			return r;
		}
		*bodyStr = std::string (resp->begin (), resp->end ());
		std::vector<uint8_t>* img = Leak<std::vector<uint8_t>> (); // LEAKED
		if (img && imageFromJson (*bodyStr, *img) && !img->empty ())
		{
			r.image = ToJpeg (img->data (), img->size ());
			r.ok = !r.image.empty ();
			if (!r.ok)
				r.error = "could not convert API image to JPEG";
			return r;
		}
		// v1.0.5 heap guard: LEAKED error text (parsed once, not twice).
		std::string* apiErr = Leak<std::string> ();
		r.error = "HTTP " + std::to_string (status) + ": ";
		if (apiErr && apiErrorFromJson (*bodyStr, *apiErr) && !apiErr->empty ())
			r.error += *apiErr;
		else
			r.error += bodyStr->substr (0, 600);
		return r;
	}

	// ---------------- Custom endpoint ----------------

	ProviderResult RenderCustom (const AIConfig& cfg, const std::vector<uint8_t>* refJpeg)
	{
		ProviderResult r;
		bool hasQuery = cfg.endpoint.find ('?') != std::string::npos;
		std::wstring headers;
		// v1.0.5 heap guard: LEAKED — request body (b64 image inline can be
		// ~500 KB) is never freed.
		std::vector<uint8_t>* body = Leak<std::vector<uint8_t>> ();
		if (!body)
		{
			r.error = "Out of memory.";
			return r;
		}

		if (hasQuery)
		{
			// JSON POST (e.g. a local ComfyUI/SD wrapper): {"prompt":..., "negative_prompt":..., "image":"<b64>"}
			// v1.0.5 heap guard: LEAKED request tree + serialized JSON.
			AIJson::Value* obj = Leak<AIJson::Value> ();
			if (!obj)
			{
				r.error = "Out of memory.";
				return r;
			}
			obj->type = AIJson::Value::Object;
			auto add = [&obj] (const char* k, const std::string& v)
			{
				AIJson::Value vv;
				vv.type = AIJson::Value::String;
				vv.str = v;
				obj->obj.push_back (std::make_pair (k, vv));
			};
			add ("prompt", cfg.prompt);
			add ("negative_prompt", cfg.negative);
			add ("image", (refJpeg && !refJpeg->empty ()) ? B64Encode (refJpeg->data (), refJpeg->size ()) : std::string ());
			std::string* json = Leak<std::string> (); // LEAKED
			if (!json)
			{
				r.error = "Out of memory.";
				return r;
			}
			*json = obj->dump ();
			body->assign (json->begin (), json->end ());
			headers += L"Content-Type: application/json\r\n";
		}
		else
		{
			// multipart POST: fields prompt / negative_prompt / size_quality + file "image"
			auto* fields = Leak<std::vector<std::pair<std::string, std::string>>> (); // LEAKED
			auto* files = Leak<std::vector<std::pair<std::string, const std::vector<uint8_t>*>>> (); // LEAKED
			if (!fields || !files)
			{
				r.error = "Out of memory.";
				return r;
			}
			fields->push_back (std::make_pair (std::string ("prompt"), cfg.prompt));
			fields->push_back (std::make_pair (std::string ("negative_prompt"), cfg.negative));
			fields->push_back (std::make_pair (std::string ("size_quality"), cfg.sizeQuality));
			if (refJpeg && !refJpeg->empty ())
				files->push_back (std::make_pair (std::string ("image"), refJpeg));
			buildMultipart (*fields, *files, *body);
			headers += L"Content-Type: multipart/form-data; boundary=" + U8ToW (kBoundary) + L"\r\n";
		}
		if (!cfg.customKey.empty ())
			headers += L"Authorization: Bearer " + U8ToW (cfg.customKey) + L"\r\n";

		int status = 0;
		std::vector<uint8_t>* resp = Leak<std::vector<uint8_t>> (); // LEAKED
		if (!resp)
		{
			r.error = "Out of memory.";
			return r;
		}
		if (!httpPost (cfg.endpoint, headers, *body, status, *resp, r.error, 300000))
			return r;

		// raw image?
		if (resp->size () > 100)
		{
			bool isJpeg = (*resp)[0] == 0xFF && (*resp)[1] == 0xD8;
			bool isPng = (*resp)[0] == 0x89 && (*resp)[1] == 'P' && (*resp)[2] == 'N' && (*resp)[3] == 'G';
			if (isJpeg)
			{
				r.image = std::move (*resp); // no copy; resp itself is leaked
				r.ok = true;
				return r;
			}
			if (isPng)
			{
				r.image = ToJpeg (resp->data (), resp->size ());
				r.ok = !r.image.empty ();
				if (r.ok)
					return r;
			}
		}
		// JSON with image
		std::string* bodyStr = Leak<std::string> (); // LEAKED
		std::vector<uint8_t>* img = Leak<std::vector<uint8_t>> (); // LEAKED
		if (bodyStr && img)
		{
			*bodyStr = std::string (resp->begin (), resp->end ());
			if (imageFromJson (*bodyStr, *img) && !img->empty ())
			{
				r.image = ToJpeg (img->data (), img->size ());
				r.ok = !r.image.empty ();
				if (!r.ok)
					r.error = "could not convert API image to JPEG";
				return r;
			}
		}
		// v1.0.5 heap guard: LEAKED error text (parsed once, not twice).
		std::string* apiErr = Leak<std::string> ();
		r.error = "custom endpoint HTTP " + std::to_string (status) + ": ";
		if (bodyStr && apiErr && apiErrorFromJson (*bodyStr, *apiErr) && !apiErr->empty ())
			r.error += *apiErr;
		else if (bodyStr)
			r.error += bodyStr->substr (0, 600);
		return r;
	}
}
