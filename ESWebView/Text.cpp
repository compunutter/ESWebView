#include "Text.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cwctype>

namespace ESWebView
{
namespace
{

std::wstring Widen(const std::string& text, UINT page)
{
	const int length = MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), NULL, 0);
	std::wstring result(static_cast<std::size_t>(length), L'\0');
	MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()), &result[0], length);
	return result;
}

std::string Narrow(const std::wstring& text, UINT page)
{
	const int length = WideCharToMultiByte(page, 0, text.data(), static_cast<int>(text.size()), NULL, 0, NULL, NULL);
	std::string result(static_cast<std::size_t>(length), '\0');
	WideCharToMultiByte(page, 0, text.data(), static_cast<int>(text.size()), &result[0], length, NULL, NULL);
	return result;
}

} // namespace

std::wstring FromUtf8(const std::string& text) { return Widen(text, CP_UTF8); }
std::string ToUtf8(const std::wstring& text) { return Narrow(text, CP_UTF8); }
std::wstring FromAnsi(const std::string& text) { return Widen(text, CP_ACP); }
std::string ToAnsi(const std::wstring& text) { return Narrow(text, CP_ACP); }

std::wstring Lower(std::wstring text)
{
	for (wchar_t& character : text)
		character = static_cast<wchar_t>(std::towlower(character));
	return text;
}

std::wstring Trim(const std::wstring& text)
{
	const wchar_t* blanks = L" \t\r\n";
	const std::size_t begin = text.find_first_not_of(blanks);
	if (begin == std::wstring::npos)
		return std::wstring();
	return text.substr(begin, text.find_last_not_of(blanks) - begin + 1);
}

bool StartsWith(const std::wstring& text, const std::wstring& start)
{
	return text.size() >= start.size() && Lower(text.substr(0, start.size())) == Lower(start);
}

std::wstring TakeWord(std::wstring& line)
{
	line = Trim(line);
	const std::size_t end = line.find_first_of(L" \t");
	const std::wstring word = line.substr(0, end);
	line = end == std::wstring::npos ? std::wstring() : Trim(line.substr(end));
	return word;
}

std::vector<std::wstring> Split(const std::wstring& line, wchar_t separator)
{
	std::vector<std::wstring> fields;
	std::size_t begin = 0;
	for (;;)
	{
		const std::size_t end = line.find(separator, begin);
		fields.push_back(line.substr(begin, end == std::wstring::npos ? end : end - begin));
		if (end == std::wstring::npos)
			return fields;
		begin = end + 1;
	}
}

} // namespace ESWebView
