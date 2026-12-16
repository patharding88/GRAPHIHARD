#include "GhJson.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace
{

const std::vector<GhValue> kEmptyList;

void Skip (const std::string& t, size_t& i)
{
	while (i < t.size () && std::isspace (static_cast<unsigned char> (t[i])))
		++i;
}

void Utf8 (std::string& out, unsigned int cp)
{
	if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
		cp = 0xFFFD;
	if (cp < 0x80) {
		out.push_back (static_cast<char> (cp));
	} else if (cp < 0x800) {
		out.push_back (static_cast<char> (0xC0 | (cp >> 6)));
		out.push_back (static_cast<char> (0x80 | (cp & 0x3F)));
	} else if (cp < 0x10000) {
		out.push_back (static_cast<char> (0xE0 | (cp >> 12)));
		out.push_back (static_cast<char> (0x80 | ((cp >> 6) & 0x3F)));
		out.push_back (static_cast<char> (0x80 | (cp & 0x3F)));
	} else {
		out.push_back (static_cast<char> (0xF0 | (cp >> 18)));
		out.push_back (static_cast<char> (0x80 | ((cp >> 12) & 0x3F)));
		out.push_back (static_cast<char> (0x80 | ((cp >> 6) & 0x3F)));
		out.push_back (static_cast<char> (0x80 | (cp & 0x3F)));
	}
}

bool ParseString (const std::string& t, size_t& i, std::string& out, std::string& error)
{
	if (i >= t.size () || t[i] != '"') {
		error = "Expected a string.";
		return false;
	}
	++i;
	out.clear ();
	while (i < t.size ()) {
		const unsigned char c = static_cast<unsigned char> (t[i++]);
		if (c == '"')
			return true;
		if (c == '\\') {
			if (i >= t.size ()) {
				error = "A string escape was cut off.";
				return false;
			}
			const char e = t[i++];
			switch (e) {
				case '"': case '\\': case '/': out.push_back (e); break;
				case 'b': out.push_back ('\b'); break;
				case 'f': out.push_back ('\f'); break;
				case 'n': out.push_back ('\n'); break;
				case 'r': out.push_back ('\r'); break;
				case 't': out.push_back ('\t'); break;
				case 'u': {
					if (i + 4 > t.size ()) {
						error = "A \\u escape was cut off.";
						return false;
					}
					unsigned int cp = 0;
					for (int k = 0; k < 4; ++k) {
						const char h = t[i++];
						cp <<= 4;
						if (h >= '0' && h <= '9') cp += static_cast<unsigned int> (h - '0');
						else if (h >= 'a' && h <= 'f') cp += static_cast<unsigned int> (h - 'a' + 10);
						else if (h >= 'A' && h <= 'F') cp += static_cast<unsigned int> (h - 'A' + 10);
						else {
							error = "A \\u escape is not hexadecimal.";
							return false;
						}
					}
					if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= t.size () && t[i] == '\\' && t[i + 1] == 'u') {
						size_t j = i + 2;
						unsigned int lo = 0;
						bool ok = true;
						for (int k = 0; k < 4; ++k) {
							const char h = t[j++];
							lo <<= 4;
							if (h >= '0' && h <= '9') lo += static_cast<unsigned int> (h - '0');
							else if (h >= 'a' && h <= 'f') lo += static_cast<unsigned int> (h - 'a' + 10);
							else if (h >= 'A' && h <= 'F') lo += static_cast<unsigned int> (h - 'A' + 10);
							else { ok = false; break; }
						}
						if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
							cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
							i = j;
						}
					}
					Utf8 (out, cp);
					break;
				}
				default:
					error = "Unknown string escape.";
					return false;
			}
		} else if (c < 0x20) {
			error = "A string contains a raw control character.";
			return false;
		} else {
			out.push_back (static_cast<char> (c));
		}
	}
	error = "A string was not closed.";
	return false;
}

bool ParseValue (const std::string& t, size_t& i, GhValue& out, std::string& error);

bool ParseValue (const std::string& t, size_t& i, GhValue& out, std::string& error)
{
	Skip (t, i);
	if (i >= t.size ()) {
		error = "Expected a value.";
		return false;
	}
	const char c = t[i];
	if (c == '"') {
		out.kind = GhValue::String;
		return ParseString (t, i, out.s, error);
	}
	if (c == '{') {
		out.kind = GhValue::Object;
		++i;
		Skip (t, i);
		if (i < t.size () && t[i] == '}') { ++i; return true; }
		while (i < t.size ()) {
			Skip (t, i);
			std::string key;
			if (!ParseString (t, i, key, error))
				return false;
			Skip (t, i);
			if (i >= t.size () || t[i] != ':') {
				error = "Expected a colon after an object key.";
				return false;
			}
			++i;
			GhValue child;
			if (!ParseValue (t, i, child, error))
				return false;
			out.o.emplace_back (key, std::move (child));
			Skip (t, i);
			if (i < t.size () && t[i] == ',') { ++i; continue; }
			if (i < t.size () && t[i] == '}') { ++i; return true; }
			error = "Expected a comma or the end of an object.";
			return false;
		}
		error = "An object was not closed.";
		return false;
	}
	if (c == '[') {
		out.kind = GhValue::Array;
		++i;
		Skip (t, i);
		if (i < t.size () && t[i] == ']') { ++i; return true; }
		while (i < t.size ()) {
			GhValue child;
			if (!ParseValue (t, i, child, error))
				return false;
			out.a.push_back (std::move (child));
			Skip (t, i);
			if (i < t.size () && t[i] == ',') { ++i; continue; }
			if (i < t.size () && t[i] == ']') { ++i; return true; }
			error = "Expected a comma or the end of an array.";
			return false;
		}
		error = "An array was not closed.";
		return false;
	}
	if (t.compare (i, 4, "true") == 0) { out.kind = GhValue::Bool; out.b = true; i += 4; return true; }
	if (t.compare (i, 5, "false") == 0) { out.kind = GhValue::Bool; out.b = false; i += 5; return true; }
	if (t.compare (i, 4, "null") == 0) { out.kind = GhValue::Null; i += 4; return true; }
	if (c == '-' || std::isdigit (static_cast<unsigned char> (c))) {
		const size_t start = i;
		if (t[i] == '-') ++i;
		if (i >= t.size () || !std::isdigit (static_cast<unsigned char> (t[i]))) {
			error = "Expected a number.";
			return false;
		}
		while (i < t.size () && std::isdigit (static_cast<unsigned char> (t[i]))) ++i;
		if (i < t.size () && t[i] == '.') {
			++i;
			if (i >= t.size () || !std::isdigit (static_cast<unsigned char> (t[i]))) {
				error = "Expected digits after a decimal point.";
				return false;
			}
			while (i < t.size () && std::isdigit (static_cast<unsigned char> (t[i]))) ++i;
		}
		if (i < t.size () && (t[i] == 'e' || t[i] == 'E')) {
			++i;
			if (i < t.size () && (t[i] == '+' || t[i] == '-')) ++i;
			if (i >= t.size () || !std::isdigit (static_cast<unsigned char> (t[i]))) {
				error = "Expected an exponent.";
				return false;
			}
			while (i < t.size () && std::isdigit (static_cast<unsigned char> (t[i]))) ++i;
		}
		try {
			out.n = std::stod (t.substr (start, i - start));
		} catch (...) {
			error = "The number could not be read.";
			return false;
		}
		out.kind = GhValue::Number;
		return true;
	}
	error = "Expected a JSON value.";
	return false;
}

void Escape (std::ostream& o, const std::string& s)
{
	o << '"';
	for (size_t i = 0; i < s.size ();) {
		const unsigned char c = static_cast<unsigned char> (s[i]);
		if (c == '"') { o << "\\\""; ++i; }
		else if (c == '\\') { o << "\\\\"; ++i; }
		else if (c == '\n') { o << "\\n"; ++i; }
		else if (c == '\r') { o << "\\r"; ++i; }
		else if (c == '\t') { o << "\\t"; ++i; }
		else if (c < 0x20) {
			char buf[8];
			snprintf (buf, sizeof (buf), "\\u%04x", c);
			o << buf;
			++i;
		} else {
			o << static_cast<char> (c);
			++i;
		}
	}
	o << '"';
}

void WriteAt (std::ostream& o, const GhValue& v, int indent)
{
	const std::string pad (static_cast<size_t> (indent) * 2, ' ');
	const std::string padIn (static_cast<size_t> (indent + 1) * 2, ' ');
	switch (v.kind) {
		case GhValue::Null: o << "null"; break;
		case GhValue::Bool: o << (v.b ? "true" : "false"); break;
		case GhValue::Number: {
			if (std::isfinite (v.n) && v.n == std::floor (v.n) && v.n >= -1.0e15 && v.n <= 1.0e15)
				o << static_cast<long long> (v.n);
			else
				o << v.n;
			break;
		}
		case GhValue::String: Escape (o, v.s); break;
		case GhValue::Array: {
			if (v.a.empty ()) { o << "[]"; break; }
			o << "[\n";
			for (size_t i = 0; i < v.a.size (); ++i) {
				o << padIn;
				WriteAt (o, v.a[i], indent + 1);
				if (i + 1 < v.a.size ()) o << ',';
				o << '\n';
			}
			o << pad << ']';
			break;
		}
		case GhValue::Object: {
			if (v.o.empty ()) { o << "{}"; break; }
			o << "{\n";
			for (size_t i = 0; i < v.o.size (); ++i) {
				o << padIn;
				Escape (o, v.o[i].first);
				o << ": ";
				WriteAt (o, v.o[i].second, indent + 1);
				if (i + 1 < v.o.size ()) o << ',';
				o << '\n';
			}
			o << pad << '}';
			break;
		}
	}
}

} // namespace

const GhValue* GhValue::Get (const std::string& key) const
{
	if (kind != Object)
		return nullptr;
	for (const auto& kv : o)
		if (kv.first == key)
			return &kv.second;
	return nullptr;
}

std::string GhValue::Text (const std::string& key, const std::string& fallback) const
{
	const GhValue* v = Get (key);
	if (v == nullptr || v->kind != String)
		return fallback;
	return v->s;
}

bool GhValue::Flag (const std::string& key, bool fallback) const
{
	const GhValue* v = Get (key);
	if (v == nullptr || v->kind != Bool)
		return fallback;
	return v->b;
}

const std::vector<GhValue>& GhValue::List (const std::string& key) const
{
	const GhValue* v = Get (key);
	if (v == nullptr || v->kind != Array)
		return kEmptyList;
	return v->a;
}

bool GhParse (const std::string& text, GhValue& out, std::string& error)
{
	size_t i = 0;
	if (!ParseValue (text, i, out, error))
		return false;
	Skip (text, i);
	if (i != text.size ()) {
		error = "Unexpected text after the JSON value.";
		return false;
	}
	return true;
}

std::string GhWrite (const GhValue& value)
{
	std::ostringstream o;
	WriteAt (o, value, 0);
	o << '\n';
	return o.str ();
}
