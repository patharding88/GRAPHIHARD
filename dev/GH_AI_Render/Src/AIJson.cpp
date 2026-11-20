//
// GH AI Render — minimal JSON reader/writer implementation
//

#include "GHAIRenderPrecompiledHeader.hpp"
#include "AIJson.hpp"

#include <cstdlib>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace GHAIRender
{
namespace AIJson
{
	const Value* Value::find (const char* key) const
	{
		if (type != Object)
			return nullptr;
		for (size_t i = 0; i < obj.size (); ++i)
			if (obj[i].first == key)
				return &obj[i].second;
		return nullptr;
	}

	const Value* Value::at (size_t index) const
	{
		if (type != Array || index >= arr.size ())
			return nullptr;
		return &arr[index];
	}

	std::string Value::getString (const char* def) const
	{
		return (type == String) ? str : def;
	}

	double Value::getNumber (double def) const
	{
		return (type == Number) ? number : def;
	}

	bool Value::getBool (bool def) const
	{
		return (type == Bool) ? boolean : def;
	}

	// ---------------- parser ----------------

	namespace
	{
		struct Parser
		{
			const char* p;
			const char* end;
			std::string* err;

			void skipWs ()
			{
				while (p < end)
				{
					char c = *p;
					if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
						++p;
					else
						break;
				}
			}

			bool fail (const char* msg)
			{
				if (err && err->empty ())
					*err = std::string ("JSON parse error: ") + msg;
				return false;
			}

			bool parseValue (Value& out)
			{
				skipWs ();
				if (p >= end)
					return fail ("unexpected end of input");
				char c = *p;
				if (c == '{')
					return parseObject (out);
				if (c == '[')
					return parseArray (out);
				if (c == '"')
					return parseString (out.str) && (out.type = Value::String, true);
				if (c == 't' || c == 'f')
					return parseBool (out);
				if (c == 'n')
					return parseNull (out);
				return parseNumber (out);
			}

			bool parseObject (Value& out)
			{
				out.type = Value::Object;
				++p; // {
				skipWs ();
				if (p < end && *p == '}')
				{
					++p;
					return true;
				}
				for (;;)
				{
					skipWs ();
					if (p >= end || *p != '"')
						return fail ("expected string key in object");
					std::string key;
					if (!parseString (key))
						return false;
					skipWs ();
					if (p >= end || *p != ':')
						return fail ("expected ':' in object");
					++p;
					Value v;
					if (!parseValue (v))
						return false;
					out.obj.push_back (std::make_pair (key, std::move (v)));
					skipWs ();
					if (p >= end)
						return fail ("unterminated object");
					if (*p == ',')
					{
						++p;
						continue;
					}
					if (*p == '}')
					{
						++p;
						return true;
					}
					return fail ("expected ',' or '}' in object");
				}
			}

			bool parseArray (Value& out)
			{
				out.type = Value::Array;
				++p; // [
				skipWs ();
				if (p < end && *p == ']')
				{
					++p;
					return true;
				}
				for (;;)
				{
					Value v;
					if (!parseValue (v))
						return false;
					out.arr.push_back (std::move (v));
					skipWs ();
					if (p >= end)
						return fail ("unterminated array");
					if (*p == ',')
					{
						++p;
						continue;
					}
					if (*p == ']')
					{
						++p;
						return true;
					}
					return fail ("expected ',' or ']' in array");
				}
			}

			bool parseString (std::string& out)
			{
				++p; // "
				out.clear ();
				while (p < end)
				{
					char c = *p++;
					if (c == '"')
						return true;
					if (c == '\\')
					{
						if (p >= end)
							return fail ("bad escape");
						char e = *p++;
						switch (e)
						{
							case '"': out += '"'; break;
							case '\\': out += '\\'; break;
							case '/': out += '/'; break;
							case 'b': out += '\b'; break;
							case 'f': out += '\f'; break;
							case 'n': out += '\n'; break;
							case 'r': out += '\r'; break;
							case 't': out += '\t'; break;
							case 'u':
							{
								if (p + 4 > end)
									return fail ("bad \\u escape");
								unsigned cp = 0;
								for (int i = 0; i < 4; ++i)
								{
									char h = p[i];
									cp <<= 4;
									if (h >= '0' && h <= '9') cp += h - '0';
									else if (h >= 'a' && h <= 'f') cp += h - 'a' + 10;
									else if (h >= 'A' && h <= 'F') cp += h - 'A' + 10;
									else return fail ("bad hex digit");
								}
								p += 4;
								// surrogate pair
								if (cp >= 0xD800 && cp <= 0xDBFF && p + 6 <= end && p[0] == '\\' && p[1] == 'u')
								{
									unsigned lo = 0;
									const char* q = p + 2;
									bool good = true;
									for (int i = 0; i < 4; ++i)
									{
										char h = q[i];
										lo <<= 4;
										if (h >= '0' && h <= '9') lo += h - '0';
										else if (h >= 'a' && h <= 'f') lo += h - 'a' + 10;
										else if (h >= 'A' && h <= 'F') lo += h - 'A' + 10;
										else { good = false; break; }
									}
									if (good && lo >= 0xDC00 && lo <= 0xDFFF)
									{
										cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
										p += 6;
									}
								}
								// encode UTF-8
								if (cp < 0x80)
								{
									out += static_cast<char> (cp);
								}
								else if (cp < 0x800)
								{
									out += static_cast<char> (0xC0 | (cp >> 6));
									out += static_cast<char> (0x80 | (cp & 0x3F));
								}
								else if (cp < 0x10000)
								{
									out += static_cast<char> (0xE0 | (cp >> 12));
									out += static_cast<char> (0x80 | ((cp >> 6) & 0x3F));
									out += static_cast<char> (0x80 | (cp & 0x3F));
								}
								else
								{
									out += static_cast<char> (0xF0 | (cp >> 18));
									out += static_cast<char> (0x80 | ((cp >> 12) & 0x3F));
									out += static_cast<char> (0x80 | ((cp >> 6) & 0x3F));
									out += static_cast<char> (0x80 | (cp & 0x3F));
								}
								break;
							}
							default:
								return fail ("unknown escape");
						}
					}
					else
					{
						out += c;
					}
				}
				return fail ("unterminated string");
			}

			bool parseBool (Value& out)
			{
				if (end - p >= 4 && p[0] == 't' && p[1] == 'r' && p[2] == 'u' && p[3] == 'e')
				{
					p += 4;
					out.type = Value::Bool;
					out.boolean = true;
					return true;
				}
				if (end - p >= 5 && p[0] == 'f' && p[1] == 'a' && p[2] == 'l' && p[3] == 's' && p[4] == 'e')
				{
					p += 5;
					out.type = Value::Bool;
					out.boolean = false;
					return true;
				}
				return fail ("bad literal");
			}

			bool parseNull (Value& out)
			{
				if (end - p >= 4 && p[0] == 'n' && p[1] == 'u' && p[2] == 'l' && p[3] == 'l')
				{
					p += 4;
					out.type = Value::Null;
					return true;
				}
				return fail ("bad literal");
			}

			bool parseNumber (Value& out)
			{
				const char* start = p;
				while (p < end && (std::isdigit ((unsigned char) *p) || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E'))
					++p;
				if (start == p)
					return fail ("bad number");
				out.type = Value::Number;
				out.number = std::atof (std::string (start, p).c_str ());
				return true;
			}
		};
	}

	bool Value::parse (const std::string& text, Value& out, std::string* err)
	{
		if (err)
			err->clear ();
		Parser ps;
		ps.p = text.c_str ();
		ps.end = text.c_str () + text.size ();
		ps.err = err;
		if (!ps.parseValue (out))
			return false;
		return true;
	}

	// ---------------- writer ----------------

	namespace
	{
		void escapeTo (const std::string& in, std::string& out)
		{
			out += '"';
			for (size_t i = 0; i < in.size (); ++i)
			{
				unsigned char c = (unsigned char) in[i];
				switch (c)
				{
					case '"': out += "\\\""; break;
					case '\\': out += "\\\\"; break;
					case '\b': out += "\\b"; break;
					case '\f': out += "\\f"; break;
					case '\n': out += "\\n"; break;
					case '\r': out += "\\r"; break;
					case '\t': out += "\\t"; break;
					default:
						if (c < 0x20)
						{
							char buf[8];
							sprintf (buf, "\\u%04x", c);
							out += buf;
						}
						else
							out += static_cast<char> (c);
				}
			}
			out += '"';
		}

		void dumpIndent (int indent, std::string& out)
		{
			out += '\n';
			for (int i = 0; i < indent; ++i)
				out += "  ";
		}
	}

	std::string Value::dump (int indent) const
	{
		std::string out;
		switch (type)
		{
			case Null:
				out += "null";
				break;
			case Bool:
				out += boolean ? "true" : "false";
				break;
			case Number:
			{
				if (std::floor (number) == number && std::abs (number) < 9.0e15)
				{
					char buf[32];
					sprintf (buf, "%lld", (long long) number);
					out += buf;
				}
				else
				{
					char buf[32];
					sprintf (buf, "%.10g", number);
					out += buf;
				}
				break;
			}
			case String:
				escapeTo (str, out);
				break;
			case Array:
			{
				if (arr.empty ())
				{
					out += "[]";
					break;
				}
				out += '[';
				for (size_t i = 0; i < arr.size (); ++i)
				{
					if (i)
						out += ',';
					dumpIndent (indent + 2, out);
					out += arr[i].dump (indent + 2);
				}
				dumpIndent (indent, out);
				out += ']';
				break;
			}
			case Object:
			{
				if (obj.empty ())
				{
					out += "{}";
					break;
				}
				out += '{';
				for (size_t i = 0; i < obj.size (); ++i)
				{
					if (i)
						out += ',';
					dumpIndent (indent + 2, out);
					escapeTo (obj[i].first, out);
					out += indent > 0 ? ": " : ":";
					out += obj[i].second.dump (indent + 2);
				}
				dumpIndent (indent, out);
				out += '}';
				break;
			}
		}
		return out;
	}
}
}
