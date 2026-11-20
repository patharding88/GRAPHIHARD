//
// GH AI Render — AI image API providers (WinHTTP)
//
// Providers:
//   1. OpenAI / ChatGPT  — /v1/images/generations (dall-e) or
//                          /v1/images/generations|edits (gpt-image-1, image
//                          edit = image-to-image using the captured view)
//   2. Stability AI      — SDXL text-to-image / image-to-image
//   3. Custom endpoint   — multipart or JSON POST to any user URL
//

#pragma once

#include <vector>
#include <string>
#include <cstdint>

namespace GHAIRender
{
	struct AIConfig;

	struct ProviderResult
	{
		bool ok = false;
		std::vector<uint8_t> image; // JPEG (converted if the API returned PNG)
		std::string error;          // UTF-8
	};

	// base64 helpers
	std::string B64Encode (const uint8_t* data, size_t len);
	std::vector<uint8_t> B64Decode (const std::string& in);

	// converts PNG (or any GDI+ decodable) image bytes to JPEG; passes JPEG through
	std::vector<uint8_t> ToJpeg (const uint8_t* data, size_t len);

	ProviderResult RenderOpenAI (const AIConfig& cfg, const std::vector<uint8_t>* refJpeg);
	ProviderResult RenderStability (const AIConfig& cfg, const std::vector<uint8_t>* refJpeg);
	ProviderResult RenderCustom (const AIConfig& cfg, const std::vector<uint8_t>* refJpeg);
}
