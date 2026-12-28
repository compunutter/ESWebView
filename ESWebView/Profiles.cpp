#include "Profiles.hpp"

#include "Files.hpp"
#include "Text.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <sstream>

namespace ESWebView
{
namespace
{

const wchar_t kEnding[] = L".txt";
const std::size_t kLongestName = 60;

void AddLine(const std::string& raw, Profiles::Values& values)
{
	std::string line = raw;
	if (!line.empty() && line.back() == '\r')
		line.pop_back();
	const std::size_t equals = line.find('=');
	if (equals != std::string::npos && equals > 0 && line[0] != '#')
		values[line.substr(0, equals)] = line.substr(equals + 1);
}

unsigned long long Number(const FILETIME& time)
{
	return (static_cast<unsigned long long>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

unsigned long long ProcessStart()
{
	FILETIME created = {}, exited, kernel, user;
	GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
	return Number(created);
}

bool IsProfile(const std::wstring& path)
{
	return path.size() > 4 && Lower(path.substr(path.size() - 4)) == L".prf";
}

std::wstring FileOnCommandLine()
{
	std::wstring path;
	int count = 0;
	wchar_t** const words = CommandLineToArgvW(GetCommandLineW(), &count);
	for (int i = 1; words != NULL && i < count && path.empty(); ++i)
	{
		if (!IsProfile(words[i]))
			continue;
		wchar_t full[2048] = L"";
		const DWORD length = GetFullPathNameW(words[i], 2048, full, NULL);
		path = length > 0 && length < 2048 ? full : words[i];
	}
	if (words != NULL)
		LocalFree(words);
	return path;
}

// EuroScope writes this key when the user has chosen a profile in its first dialog. A note
// from before this process counts only if EuroScope loads the last profile by itself.
std::wstring NotedFile()
{
	HKEY key = NULL;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Csernak Gergely\\EuroScope\\Settings", 0, KEY_READ, &key) != ERROR_SUCCESS)
		return std::wstring();
	FILETIME written = {};
	wchar_t path[2048] = L"";
	DWORD size = sizeof(path) - sizeof(wchar_t);
	const bool found = RegQueryInfoKeyW(key, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &written) == ERROR_SUCCESS
		&& RegGetValueW(key, NULL, L"LastProfile", RRF_RT_REG_SZ, NULL, path, &size) == ERROR_SUCCESS;
	DWORD automatic = 0;
	size = sizeof(automatic);
	RegGetValueW(key, NULL, L"AutoLoadProfile", RRF_RT_REG_DWORD, NULL, &automatic, &size);
	RegCloseKey(key);
	return found && IsProfile(path) && (automatic != 0 || Number(written) > ProcessStart()) ? path : std::wstring();
}

} // namespace

std::wstring Profiles::PathOf(const std::wstring& name) const
{
	return m_Folder + L"\\" + name + kEnding;
}

std::vector<std::wstring> Profiles::Names() const
{
	std::vector<std::wstring> names;
	WIN32_FIND_DATAW found;
	const HANDLE search = FindFirstFileW(PathOf(L"*").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE)
		return names;
	do
	{
		const std::wstring file = found.cFileName;
		const std::size_t length = file.size() - std::min(file.size(), std::size(kEnding) - 1);
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && Lower(file.substr(length)) == kEnding && length > 0)
			names.push_back(file.substr(0, length));
	} while (FindNextFileW(search, &found));
	FindClose(search);
	return names;
}

std::wstring Profiles::Existing(const std::wstring& name) const
{
	for (const std::wstring& known : Names())
		if (CompareStringOrdinal(known.c_str(), -1, name.c_str(), -1, TRUE) == CSTR_EQUAL)
			return known;
	return std::wstring();
}

Profiles::Result Profiles::Load(const std::wstring& name, Values& values) const
{
	values.clear();
	std::string text;
	if (!ReadWholeFile(PathOf(name), text))
	{
		const DWORD error = GetFileAttributesW(PathOf(name).c_str()) == INVALID_FILE_ATTRIBUTES ? GetLastError() : ERROR_SUCCESS;
		return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? Result::Missing : Result::Unreadable;
	}
	values = Parse(text);
	return Result::Fine;
}

bool Profiles::Save(const std::wstring& name, const Values& values) const
{
	return WriteWholeFile(PathOf(name), Format(values));
}

bool Profiles::Rename(const std::wstring& from, const std::wstring& to) const
{
	return MoveFileW(PathOf(from).c_str(), PathOf(to).c_str()) != FALSE;
}

std::wstring Profiles::Reserve(const std::wstring& wanted) const
{
	MakeFolder(m_Folder);
	for (int i = 1; i < 1000; ++i)
	{
		const std::wstring name = i == 1 ? wanted : wanted + L" " + std::to_wstring(i);
		const HANDLE file = CreateFileW(PathOf(name).c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
		if (file != INVALID_HANDLE_VALUE)
		{
			CloseHandle(file);
			return name;
		}
		if (GetLastError() != ERROR_FILE_EXISTS)
			break;
	}
	return std::wstring();
}

// The name comes from settings that may be someone else's, so it must not lead out of the folder.
std::wstring Profiles::Clean(const std::wstring& name)
{
	std::wstring clean;
	for (const wchar_t character : name)
		if (character >= L' ' && std::wstring(L"<>:\"/\\|?*").find(character) == std::wstring::npos)
			clean += character;
	clean = Trim(clean).substr(0, kLongestName);
	while (!clean.empty() && (clean.back() == L'.' || clean.back() == L' '))
		clean.pop_back();

	// Names of devices, whatever ending they have.
	const std::wstring device = Lower(Trim(clean.substr(0, clean.find(L'.'))));
	for (const wchar_t* reserved : { L"con", L"prn", L"aux", L"nul", L"conin$", L"conout$" })
		if (device == reserved)
			return clean.insert(0, 1, L'_');
	if (device.size() == 4 && (StartsWith(device, L"com") || StartsWith(device, L"lpt")))
		clean.insert(0, 1, L'_');
	return clean;
}

Profiles::Values Profiles::Parse(const std::string& text)
{
	Values values;
	std::istringstream lines(text);
	std::string line;
	while (std::getline(lines, line))
		AddLine(line, values);
	return values;
}

std::string Profiles::Format(const Values& values)
{
	std::string text = "# The web windows of a EuroScope profile. ESWebView writes this all the time while it runs.\r\n";
	for (const auto& value : values)
	{
		std::string line = value.first + "=" + value.second;
		line.erase(std::remove_if(line.begin(), line.end(), [](char character) { return character == '\r' || character == '\n'; }), line.end());
		text += line + "\r\n";
	}
	return text;
}

std::string Profiles::Key(const std::string& text)
{
	unsigned long long hash = 14695981039346656037ULL;	// FNV-1a
	for (const char character : text)
		hash = (hash ^ static_cast<unsigned char>(character)) * 1099511628211ULL;
	char key[24];
	snprintf(key, sizeof(key), "%016llx", hash);
	return key;
}

Profiles::Values Profiles::FromSessions(const std::string& text, const std::string& key)
{
	Values values;
	bool wanted = false;
	std::istringstream lines(text);
	std::string line;
	while (std::getline(lines, line))
	{
		if (line.compare(0, 8, "session ") == 0)
		{
			// The newest is the last.
			wanted = line.find(" " + key) != std::string::npos;
			if (wanted)
				values.clear();
		}
		else if (wanted)
			AddLine(line, values);
	}
	return values;
}

OpenedFile FindOpenedFile()
{
	// The answer stays with the process, for when the plugin is unloaded and loaded again.
	// By then another EuroScope may have made a note of its own.
	const wchar_t mark[] = L"ESWebViewOpened";
	OpenedFile opened;
	wchar_t known[2048] = L"";
	const DWORD length = GetEnvironmentVariableW(mark, known, 2048);
	if (length > 0 && length < 2048)
		opened.path = known;
	else
	{
		opened.path = FileOnCommandLine();
		if (opened.path.empty())
			opened.path = NotedFile();
		SetEnvironmentVariableW(mark, opened.path.empty() ? L"none" : opened.path.c_str());
	}
	if (!IsProfile(opened.path))
		return OpenedFile();
	const std::size_t slash = opened.path.find_last_of(L"\\/") + 1;
	opened.name = opened.path.substr(slash, opened.path.size() - 4 - slash);
	return opened;
}

} // namespace ESWebView
