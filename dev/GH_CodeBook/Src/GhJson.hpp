#pragma once

#include <string>
#include <utility>
#include <vector>

// A small JSON subset: objects, arrays, strings, numbers, bools and null.
// Enough for the GraphiHard link lists and the job checklist.

struct GhValue
{
	enum Kind { Null, Bool, Number, String, Array, Object };

	Kind kind = Null;
	bool b = false;
	double n = 0;
	std::string s;
	std::vector<GhValue> a;
	std::vector<std::pair<std::string, GhValue>> o;

	const GhValue* Get (const std::string& key) const;
	std::string Text (const std::string& key, const std::string& fallback = "") const;
	bool Flag (const std::string& key, bool fallback) const;
	const std::vector<GhValue>& List (const std::string& key) const;
};

bool GhParse (const std::string& text, GhValue& out, std::string& error);
std::string GhWrite (const GhValue& value);
