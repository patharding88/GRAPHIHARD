#include "GhFiles.hpp"

#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>

#include <algorithm>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace
{

std::wstring AppDataFolder (const wchar_t* appFolder)
{
	std::wstring appData;
	const DWORD needed = ::GetEnvironmentVariableW (L"APPDATA", nullptr, 0);
	if (needed > 1) {
		appData.resize (needed - 1);
		::GetEnvironmentVariableW (L"APPDATA", &appData[0], needed);
	}
	if (appData.empty ())
		return std::wstring ();
	const std::wstring root = appData + L"\\GRAPHISOFT";
	const std::wstring folder = root + L"\\" + appFolder;
	::CreateDirectoryW (root.c_str (), nullptr);
	::CreateDirectoryW (folder.c_str (), nullptr);
	return folder;
}

void EnsureParent (const std::wstring& file)
{
	const size_t slash = file.find_last_of (L"\\/");
	if (slash == std::wstring::npos || slash < 3)
		return;
	const std::wstring dir = file.substr (0, slash);
	for (size_t i = 3; i <= dir.size (); ++i) {
		if (i == dir.size () || dir[i] == L'\\' || dir[i] == L'/')
			::CreateDirectoryW (dir.substr (0, i).c_str (), nullptr);
	}
}

std::wstring LocationFile (const wchar_t* appFolder)
{
	const std::wstring folder = AppDataFolder (appFolder);
	if (folder.empty ())
		return std::wstring ();
	return folder + L"\\location.txt";
}

} // namespace

std::wstring GhUtf8ToWide (const std::string& utf8)
{
	if (utf8.empty ())
		return std::wstring ();
	const int n = ::MultiByteToWideChar (CP_UTF8, 0, utf8.data (), static_cast<int> (utf8.size ()), nullptr, 0);
	if (n <= 0)
		return std::wstring ();
	std::wstring out (static_cast<size_t> (n), L'\0');
	::MultiByteToWideChar (CP_UTF8, 0, utf8.data (), static_cast<int> (utf8.size ()), &out[0], n);
	return out;
}

std::string GhWideToUtf8 (const std::wstring& text)
{
	if (text.empty ())
		return std::string ();
	const int n = ::WideCharToMultiByte (CP_UTF8, 0, text.data (), static_cast<int> (text.size ()), nullptr, 0, nullptr, nullptr);
	if (n <= 0)
		return std::string ();
	std::string out (static_cast<size_t> (n), '\0');
	::WideCharToMultiByte (CP_UTF8, 0, text.data (), static_cast<int> (text.size ()), &out[0], n, nullptr, nullptr);
	return out;
}

bool GhFileExists (const std::wstring& path)
{
	if (path.empty ())
		return false;
	const DWORD attr = ::GetFileAttributesW (path.c_str ());
	return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool GhFolderExists (const std::wstring& path)
{
	if (path.empty ())
		return false;
	const DWORD attr = ::GetFileAttributesW (path.c_str ());
	return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::string GhReadUtf8 (const std::wstring& path)
{
	HANDLE h = ::CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return std::string ();
	const DWORD size = ::GetFileSize (h, nullptr);
	std::string data;
	if (size > 0 && size != INVALID_FILE_SIZE) {
		data.resize (size);
		DWORD read = 0;
		if (!::ReadFile (h, &data[0], size, &read, nullptr))
			data.clear ();
		else
			data.resize (read);
	}
	::CloseHandle (h);
	if (data.size () >= 3 && static_cast<unsigned char> (data[0]) == 0xEF && static_cast<unsigned char> (data[1]) == 0xBB && static_cast<unsigned char> (data[2]) == 0xBF)
		data.erase (0, 3);
	return data;
}

bool GhWriteUtf8 (const std::wstring& path, const std::string& utf8)
{
	if (path.empty ())
		return false;
	EnsureParent (path);
	HANDLE h = ::CreateFileW (path.c_str (), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	const BOOL ok = utf8.empty () || ::WriteFile (h, utf8.data (), static_cast<DWORD> (utf8.size ()), &written, nullptr);
	::CloseHandle (h);
	return ok && written == utf8.size ();
}

std::wstring GhPickJsonFile (const wchar_t* title)
{
	wchar_t buf[MAX_PATH] = {};
	OPENFILENAMEW ofn = {};
	ofn.lStructSize = sizeof (ofn);
	ofn.hwndOwner = ::GetForegroundWindow ();
	ofn.lpstrFilter = L"JSON (*.json)\0*.json\0All files (*.*)\0*.*\0";
	ofn.lpstrFile = buf;
	ofn.nMaxFile = MAX_PATH;
	ofn.lpstrTitle = title;
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
	if (::GetOpenFileNameW (&ofn) == 0)
		return std::wstring ();
	return buf;
}

std::wstring GhPickFolder (const wchar_t* title)
{
	BROWSEINFOW browse = {};
	browse.hwndOwner = ::GetForegroundWindow ();
	browse.lpszTitle = title;
	browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
	PIDLIST_ABSOLUTE picked = ::SHBrowseForFolderW (&browse);
	if (picked == nullptr)
		return std::wstring ();
	wchar_t path[MAX_PATH] = {};
	const BOOL ok = ::SHGetPathFromIDListW (picked, path);
	::CoTaskMemFree (picked);
	if (!ok)
		return std::wstring ();
	return path;
}

std::vector<std::wstring> GhListJson (const std::wstring& folder)
{
	std::vector<std::wstring> files;
	if (folder.empty ())
		return files;
	WIN32_FIND_DATAW found;
	const HANDLE h = ::FindFirstFileW ((folder + L"\\*.json").c_str (), &found);
	if (h == INVALID_HANDLE_VALUE)
		return files;
	do {
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
			files.push_back (folder + L"\\" + found.cFileName);
	} while (::FindNextFileW (h, &found));
	::FindClose (h);
	std::sort (files.begin (), files.end ());
	return files;
}

void GhRememberPath (const wchar_t* appFolder, const std::wstring& path)
{
	const std::wstring file = LocationFile (appFolder);
	if (!file.empty ())
		GhWriteUtf8 (file, GhWideToUtf8 (path));
}

static std::wstring Remembered (const wchar_t* appFolder)
{
	const std::wstring file = LocationFile (appFolder);
	if (file.empty ())
		return std::wstring ();
	std::wstring path = GhUtf8ToWide (GhReadUtf8 (file));
	while (!path.empty () && (path.back () == L'\r' || path.back () == L'\n' || path.back () == L' '))
		path.pop_back ();
	return path;
}

std::wstring GhResolveFile (const wchar_t* appFolder, const wchar_t* fileName, const std::string& body, std::wstring& note)
{
	const std::wstring remembered = Remembered (appFolder);
	if (!remembered.empty ()) {
		if (GhFileExists (remembered))
			note = L"Reading " + remembered;
		else
			note = L"The saved location is missing. Choose the JSON file in its new folder. " + remembered;
		return remembered;
	}
	std::wstring dest = std::wstring (L"C:\\ProgramData\\GraphiHard\\") + fileName;
	if (!GhFileExists (dest)) {
		if (!GhWriteUtf8 (dest, body)) {
			dest = AppDataFolder (appFolder);
			if (dest.empty ()) {
				note = L"Could not write the starter JSON. Choose a location.";
				return std::wstring ();
			}
			dest += L"\\";
			dest += fileName;
			if (!GhWriteUtf8 (dest, body)) {
				note = L"Could not write the starter JSON. Choose a location.";
				return std::wstring ();
			}
			note = L"ProgramData was not writable, so the starter file is in " + dest;
		} else {
			note = L"Starter file written to " + dest + L". Choose Location when you move it.";
		}
	} else {
		note = L"Reading " + dest;
	}
	GhRememberPath (appFolder, dest);
	return dest;
}

std::wstring GhResolveFolder (const wchar_t* appFolder, const std::wstring& missingNote)
{
	std::wstring remembered = Remembered (appFolder);
	if (!remembered.empty () && !GhFolderExists (remembered) && GhFileExists (remembered)) {
		const size_t slash = remembered.find_last_of (L"\\/");
		if (slash != std::wstring::npos)
			remembered = remembered.substr (0, slash);
	}
	if (!remembered.empty ()) {
		if (GhFolderExists (remembered))
			return remembered;
		(void) missingNote;
		return remembered;
	}
	const std::wstring dest = L"C:\\ProgramData\\GraphiHard\\Checklists";
	::CreateDirectoryW (L"C:\\ProgramData\\GraphiHard", nullptr);
	if (::CreateDirectoryW (dest.c_str (), nullptr) || ::GetLastError () == ERROR_ALREADY_EXISTS || GhFolderExists (dest)) {
		GhRememberPath (appFolder, dest);
		return dest;
	}
	std::wstring fallback = AppDataFolder (appFolder);
	if (fallback.empty ())
		return std::wstring ();
	fallback += L"\\Checklists";
	::CreateDirectoryW (fallback.c_str (), nullptr);
	GhRememberPath (appFolder, fallback);
	return fallback;
}
