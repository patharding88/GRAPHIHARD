//
// GH AI Render — minimal JSON reader/writer (no external dependency)
// Just enough to read AI API responses and write the config file.
//

#pragma once

#include <string>
#include <vector>
#include <utility>

namespace GHAIRender
{
namespace AIJson
{
	struct Value
	{
		enum Type { Null, Bool, Number, String, Array, Object };

		Type type = Null;
		bool boolean = false;
		double number = 0.0;
		std::string str; // UTF-8
		std::vector<Value> arr;
		std::vector<std::pair<std::string, Value> > obj;

		const Value* find (const char* key) const;
		const Value* at (size_t index) const;

		std::string getString (const char* def = "") const;
		double getNumber (double def = 0.0) const;
		bool getBool (bool def = false) const;

		static bool parse (const std::string& text, Value& out, std::string* err = nullptr);
		std::string dump (int indent = 0) const;
	};
}
}
