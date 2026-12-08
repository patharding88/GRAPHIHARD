#pragma once

#include <string>
#include <vector>

std::wstring GhUtf8ToWide (const std::string& utf8);
std::string GhWideToUtf8 (const std::wstring& text);
bool GhFileExists (const std::wstring& path);
bool GhFolderExists (const std::wstring& path);
std::string GhReadUtf8 (const std::wstring& path);
bool GhWriteUtf8 (const std::wstring& path, const std::string& utf8);
std::wstring GhPickJsonFile (const wchar_t* title);
std::wstring GhPickFolder (const wchar_t* title);
std::vector<std::wstring> GhListJson (const std::wstring& folder);

// First run writes the shipped JSON under C:\ProgramData\GraphiHard.
// After that the add-on uses the path saved when the user picks a new file.
std::wstring GhResolveFile (const wchar_t* appFolder, const wchar_t* fileName, const std::string& body, std::wstring& note);
std::wstring GhResolveFolder (const wchar_t* appFolder, const std::wstring& noteIfMissing);
void GhRememberPath (const wchar_t* appFolder, const std::wstring& path);
