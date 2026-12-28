#pragma once

#include <string>

namespace ESWebView
{

// The folder for what the user would share along with the plugin: "ESWebViewData", next to the
// DLL. When nothing can be written there, it is the plugin's folder in %APPDATA% instead.
std::wstring DataFolder();

// Where that was before version 1.3, and is when there is no other way.
std::wstring OldDataFolder();

bool FileExists(const std::wstring& path);
bool MakeFolder(const std::wstring& path);	// and those it is in. True as well when it is there

bool ReadWholeFile(const std::wstring& path, std::string& text);

// Writes beside the file and then swaps the two, so that a crash cannot lose what was there.
bool WriteWholeFile(const std::wstring& path, const std::string& text);

} // namespace ESWebView
