#include "Files.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>

namespace ESWebView
{
namespace
{

std::wstring FolderOf(const std::wstring& path)
{
	return path.substr(0, path.find_last_of(L"\\/"));
}

bool CanWriteTo(const std::wstring& folder)
{
	if (!MakeFolder(folder))
		return false;
	const std::wstring path = folder + L"\\write-test." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE | DELETE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(file);
	return true;
}

} // namespace

std::wstring DataFolder()
{
	HMODULE module = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&DataFolder), &module);
	wchar_t path[2048] = L"";
	const DWORD length = GetModuleFileNameW(module, path, 2048);
	if (length > 0 && length < 2048)
	{
		const std::wstring folder = FolderOf(path) + L"\\ESWebViewData";
		if (CanWriteTo(folder))
			return folder;
	}
	return OldDataFolder();
}

std::wstring OldDataFolder()
{
	wchar_t folder[MAX_PATH] = L"";
	SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, folder);
	return std::wstring(folder) + L"\\ESWebView";
}

bool FileExists(const std::wstring& path)
{
	const DWORD attributes = GetFileAttributesW(path.c_str());
	return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

bool MakeFolder(const std::wstring& path)
{
	const DWORD attributes = GetFileAttributesW(path.c_str());
	if (attributes != INVALID_FILE_ATTRIBUTES)
		return (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
	const std::wstring parent = FolderOf(path);
	if (parent.size() < path.size() && parent.size() > 2)
		MakeFolder(parent);
	return CreateDirectoryW(path.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
}

bool ReadWholeFile(const std::wstring& path, std::string& text)
{
	text.clear();
	const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
		NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	LARGE_INTEGER size;
	bool ok = GetFileSizeEx(file, &size) && size.QuadPart < 16 * 1024 * 1024;
	if (ok && size.QuadPart > 0)
	{
		text.resize(static_cast<std::size_t>(size.QuadPart));
		DWORD read = 0;
		ok = ReadFile(file, &text[0], static_cast<DWORD>(text.size()), &read, NULL) != FALSE;
		text.resize(ok ? read : 0);
	}
	CloseHandle(file);
	return ok;
}

bool WriteWholeFile(const std::wstring& path, const std::string& text)
{
	MakeFolder(FolderOf(path));
	const std::wstring draft = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	const HANDLE file = CreateFileW(draft.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0;
	const bool ok = WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, NULL) && written == text.size();
	CloseHandle(file);
	if (ok && MoveFileExW(draft.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
		return true;
	DeleteFileW(draft.c_str());
	return false;
}

} // namespace ESWebView
