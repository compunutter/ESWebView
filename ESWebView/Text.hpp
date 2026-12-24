#pragma once

#include <string>
#include <vector>

namespace ESWebView
{

// Web pages speak UTF-16 and files UTF-8. EuroScope speaks the code page of the system.
std::wstring FromUtf8(const std::string& text);
std::string ToUtf8(const std::wstring& text);
std::wstring FromAnsi(const std::string& text);
std::string ToAnsi(const std::wstring& text);

std::wstring Lower(std::wstring text);
std::wstring Trim(const std::wstring& text);
bool StartsWith(const std::wstring& text, const std::wstring& start);	// ignores case

// Takes the first word off the front of a line.
std::wstring TakeWord(std::wstring& line);

std::vector<std::wstring> Split(const std::wstring& line, wchar_t separator);

} // namespace ESWebView
