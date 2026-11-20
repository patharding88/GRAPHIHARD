// GH XML Editor - Project Info XML engine (ArchiCAD JobInfo format, Version 3)

#include "GHXmlEditorPrecompiledHeader.hpp"
#include "PiXml.hpp"

#include <Windows.h>
#include <cctype>
#include <cstdio>

std::string WToUtf8 (const std::wstring& w)
{
	if (w.empty ())
		return std::string ();
	int need = WideCharToMultiByte (CP_UTF8, 0, w.c_str (), (int)w.size (), nullptr, 0, nullptr, nullptr);
	std::string out;
	out.resize ((size_t)need);
	if (need > 0)
		WideCharToMultiByte (CP_UTF8, 0, w.c_str (), (int)w.size (), &out [0], need, nullptr, nullptr);
	return out;
}

std::wstring Utf8ToW (const std::string& utf8)
{
	if (utf8.empty ())
		return std::wstring ();
	int need = MultiByteToWideChar (CP_UTF8, 0, utf8.c_str (), (int)utf8.size (), nullptr, 0);
	std::wstring out;
	out.resize ((size_t)need);
	if (need > 0)
		MultiByteToWideChar (CP_UTF8, 0, utf8.c_str (), (int)utf8.size (), &out [0], need);
	return out;
}

namespace {

std::wstring Trim (const std::wstring& s)
{
	size_t b = 0, e = s.size ();
	while (b < e && iswspace ((unsigned short)s [b]))
		b++;
	while (e > b && iswspace ((unsigned short)s [e - 1]))
		e--;
	return s.substr (b, e - b);
}

std::wstring DecodeEntities (const std::wstring& s)
{
	std::wstring out;
	out.reserve (s.size ());
	for (size_t i = 0; i < s.size (); i++)
	{
		if (s [i] == '&')
		{
			if (s.compare (i, 5, L"&amp;") == 0)   { out += L'&'; i += 4; continue; }
			if (s.compare (i, 4, L"&lt;") == 0)    { out += L'<'; i += 3; continue; }
			if (s.compare (i, 4, L"&gt;") == 0)    { out += L'>'; i += 3; continue; }
			if (s.compare (i, 5, L"&quot;") == 0)  { out += L'"'; i += 4; continue; }
			if (s.compare (i, 6, L"&apos;") == 0)  { out += L'\''; i += 5; continue; }
		}
		out += s [i];
	}
	return out;
}

// True if tag is a <FixN> or <CustomN> open tag.
bool IsEntryOpen (const std::wstring& t, bool& isCustom)
{
	if (t.size () < 4 || t [0] != '<' || t [1] == '/')
		return false;
	size_t j = 1;
	std::wstring word;
	while (j < t.size () && iswalpha ((unsigned short)t [j]))
	{
		word += t [j];
		j++;
	}
	if (word != L"Fix" && word != L"Custom")
		return false;
	if (j >= t.size () || !iswdigit ((unsigned short)t [j]))
		return false;
	j++;
	while (j < t.size () && iswdigit ((unsigned short)t [j]))
		j++;
	if (j < t.size () && t [j] == '>')
	{
		isCustom = (word == L"Custom");
		return true;
	}
	return false;
}

// True if tag is a </FixN> or </CustomN> close tag.
bool IsEntryClose (const std::wstring& t)
{
	if (t.size () < 5 || t [0] != '<' || t [1] != '/')
		return false;
	size_t j = 2;
	std::wstring word;
	while (j < t.size () && iswalpha ((unsigned short)t [j]))
	{
		word += t [j];
		j++;
	}
	if (word != L"Fix" && word != L"Custom")
		return false;
	if (j >= t.size () || !iswdigit ((unsigned short)t [j]))
		return false;
	j++;
	while (j < t.size () && iswdigit ((unsigned short)t [j]))
		j++;
	return j < t.size () && t [j] == '>';
}

} // anonymous namespace

bool PiParseXml (const std::wstring& xml, PiFile& out, std::wstring& err)
{
	out = PiFile ();

	// Split into lines (accept \n and \r\n)
	std::vector<std::wstring> lines;
	{
		size_t pos = 0;
		while (true)
		{
			size_t nl = xml.find (L'\n', pos);
			std::wstring line = (nl == std::wstring::npos) ? xml.substr (pos) : xml.substr (pos, nl - pos);
			if (!line.empty () && line.back () == L'\r')
				line.pop_back ();
			lines.push_back (line);
			if (nl == std::wstring::npos)
				break;
			pos = nl + 1;
		}
	}

	enum { NONE = 0, FIX = 1, CUSTOM = 2 };
	int section = NONE;
	int elem = NONE;                 // 1=UIKey 2=DBKey 3=value
	PiEntry* cur = nullptr;
	std::wstring buf;
	bool haveContent = false;
	bool contentIsCdata = false;
	bool inCdata = false;

	auto vec = [&]() -> std::vector<PiEntry>&
	{
		return (section == CUSTOM) ? out.custom : out.fixed;
	};

	auto closeElem = [&]() {
		if (elem == NONE || cur == nullptr)
			return;
		std::wstring v = contentIsCdata ? Trim (buf) : DecodeEntities (Trim (buf));
		if (elem == 1)
			cur->uiKey = v;
		else if (elem == 2)
			cur->dbKey = v;
		else
			cur->value = v;
		buf.clear ();
		haveContent = false;
		contentIsCdata = false;
		elem = NONE;
	};

	for (size_t li = 0; li < lines.size (); li++)
	{
		std::wstring line = lines [li];

		// --- multi-line CDATA continuation
		if (inCdata)
		{
			std::wstring body = Trim (line);
			size_t end = body.find (L"]]>", body.size () - 3);
			if (end != std::wstring::npos)
			{
				buf += body.substr (0, end);
				inCdata = false;
				closeElem ();
			}
			else
				buf += body;
			continue;
		}

		std::wstring t = Trim (line);
		if (t.empty ())
			continue;

		// --- tag line
		if (t [0] == L'<')
		{
			// CDATA on this line (single-line or multi-line start)
			size_t cd = t.find (L"<![CDATA[");
			if (cd != std::wstring::npos)
			{
				std::wstring pre = Trim (t.substr (0, cd));
				if (pre == L"<UIKey>")      elem = 1;
				else if (pre == L"<DBKey>") elem = 2;
				else if (pre == L"<value>") elem = 3;

				size_t ce = t.find (L"]]>", cd);
				if (ce != std::wstring::npos)
				{
					buf = t.substr (cd + 9, ce - cd - 9);
					contentIsCdata = true;
					closeElem ();
					std::wstring rest = Trim (t.substr (ce + 3));
					if (rest == L"</UIKey>" || rest == L"</DBKey>" || rest == L"</value>")
						elem = NONE;
				}
				else
				{
					buf = t.substr (cd + 9);
					contentIsCdata = true;
					haveContent = true;
					inCdata = true;
				}
				continue;
			}

			// simple tag
			bool isCustomEntry = false;
			if (IsEntryOpen (t, isCustomEntry))
			{
				if (elem != NONE)
					closeElem ();
				section = isCustomEntry ? CUSTOM : FIX;
				vec ().push_back (PiEntry ());
				cur = &vec ().back ();
				continue;
			}
			if (IsEntryClose (t))
			{
				closeElem ();
				cur = nullptr;
				continue;
			}
			if (t.rfind (L"<FixKeys", 0) == 0)    { section = FIX;    continue; }
			if (t.rfind (L"<CustomKeys", 0) == 0) { section = CUSTOM; continue; }
			if (t == L"</FixKeys>" || t == L"</CustomKeys>")
			{
				if (elem != NONE)
					closeElem ();
				section = NONE;
				cur = nullptr;
				continue;
			}
			if (t == L"<UIKey>" || t == L"<DBKey>" || t == L"<value>")
			{
				if (elem != NONE)
					closeElem ();
				if (t == L"<UIKey>")      elem = 1;
				else if (t == L"<DBKey>") elem = 2;
				else                      elem = 3;
				buf.clear ();
				haveContent = false;
				contentIsCdata = false;
				continue;
			}
			if (t == L"</UIKey>" || t == L"</DBKey>" || t == L"</value>")
			{
				closeElem ();
				continue;
			}
			if (t.rfind (L"<Version", 0) == 0)
			{
				size_t q1 = t.find (L'"');
				if (q1 != std::wstring::npos)
				{
					size_t q2 = t.find (L'"', q1 + 1);
					if (q2 > q1 + 1)
						out.version = _wtoi (t.c_str () + q1 + 1);
				}
				continue;
			}
			continue;
		}

		// --- plain text content line (non-CDATA value)
		if (elem != NONE && cur != nullptr)
		{
			if (haveContent)
				buf += L' ';
			buf += t;
			haveContent = true;
		}
	}

	closeElem ();

	if (out.fixed.empty () && out.custom.empty ())
	{
		err = L"No ProjectInfo entries found (expected <FixKeys>/<CustomKeys> sections with <UIKey>/<DBKey>/<value> children).";
		return false;
	}
	return true;
}

std::wstring PiSerializeXml (const PiFile& file)
{
	std::wstring s;
	auto add = [&] (const std::wstring& line) { s += line; s += L'\n'; };

	auto writeSection = [&] (const std::wstring& kind, const std::vector<PiEntry>& entries) {
		add (L"<" + kind + L"Keys val=\"" + std::to_wstring ((int)entries.size ()) + L">");
		for (size_t i = 0; i < entries.size (); i++)
		{
			const PiEntry& e = entries [i];
			add (L"<" + kind + std::to_wstring (i + 1) + L">");
			add (L"<UIKey>");
			add (L"<![CDATA[" + e.uiKey + L"]]>");
			add (L"</UIKey>");
			add (L"<DBKey>");
			add (L"<![CDATA[" + e.dbKey + L"]]>");
			add (L"</DBKey>");
			if (e.value.empty ())
				add (L"<value></value>");
			else
			{
				add (L"<value>");
				add (L"<![CDATA[" + e.value + L"]]>");
				add (L"</value>");
			}
			add (L"</" + kind + std::to_wstring (i + 1) + L">");
		}
		add (L"</" + kind + L"Keys>");
	};

	add (L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
	add (L"<ProjectInfo>");
	add (L"<Version val=\"" + std::to_wstring (file.version) + L"\"/>");
	writeSection (L"Fix", file.fixed);
	writeSection (L"Custom", file.custom);
	add (L"</ProjectInfo>");
	return s;
}
