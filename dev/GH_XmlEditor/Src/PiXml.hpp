#pragma once

#include <string>
#include <vector>

// One Project Info entry (standard or custom)
struct PiEntry {
	std::wstring uiKey;   // description / UI key (the "name" shown in the Project Info dialog)
	std::wstring dbKey;   // database key (e.g. "PROJECT-NAME", "autotext-SITE-<GUID>")
	std::wstring value;   // current value
};

struct PiFile {
	int version = 3;
	std::vector<PiEntry> fixed;   // <FixKeys> section
	std::vector<PiEntry> custom;  // <CustomKeys> section
};

// Parses an ArchiCAD Project Info XML document (JobInfo_*.xml format, Version 3).
// Returns true on success; err receives a short human-readable message on failure.
bool PiParseXml (const std::wstring& xml, PiFile& out, std::wstring& err);

// Serializes to the exact ArchiCAD Project Info XML format
// (flat layout, CDATA-wrapped UIKey/DBKey/value, FixKeys then CustomKeys).
std::wstring PiSerializeXml (const PiFile& file);

// Converts wide text to UTF-8 and vice versa (for file I/O).
std::string WToUtf8 (const std::wstring& w);
std::wstring Utf8ToW (const std::string& utf8);
