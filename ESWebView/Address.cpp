#include "Address.hpp"

#include "Text.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlwapi.h>

namespace ESWebView
{
namespace
{

const wchar_t kSearch[] = L"https://duckduckgo.com/?q=%s";
const wchar_t kPlaceholder[] = L"%s";

bool IsLetter(wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'); }
bool IsDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

bool IsPath(const std::wstring& text)
{
	return (text.size() > 2 && IsLetter(text[0]) && text[1] == L':' && (text[2] == L'\\' || text[2] == L'/'))
		|| (text.size() > 2 && text[0] == L'\\' && text[1] == L'\\');
}

bool HasScheme(const std::wstring& text)
{
	return StartsWith(text, L"https://") || StartsWith(text, L"http://") || StartsWith(text, L"file://");
}

std::wstring Unquoted(const std::wstring& text)
{
	const std::wstring trimmed = Trim(text);
	return trimmed.size() > 1 && trimmed.front() == L'"' && trimmed.back() == L'"'
		? Trim(trimmed.substr(1, trimmed.size() - 2)) : trimmed;
}

std::wstring Encoded(const std::wstring& text)
{
	static const wchar_t digits[] = L"0123456789ABCDEF";
	std::wstring result;
	for (const char character : ToUtf8(text))
	{
		const unsigned char byte = static_cast<unsigned char>(character);
		if (byte < 128 && (IsLetter(byte) || IsDigit(byte) || byte == '-' || byte == '_' || byte == '.' || byte == '~'))
			result += static_cast<wchar_t>(byte);
		else
		{
			result += L'%';
			result += digits[byte >> 4];
			result += digits[byte & 15];
		}
	}
	return result;
}

std::wstring HostPart(const std::wstring& text)
{
	return text.substr(0, text.find_first_of(L"/?#"));
}

bool IsLocal(const std::wstring& host)
{
	const std::wstring name = Lower(host.substr(0, host.find(L':')));
	return name == L"localhost" || StartsWith(name, L"127.");
}

// "docs.vatsim.uk" or "localhost:8080", but not "3.5" or "why?".
bool IsHost(const std::wstring& host)
{
	const std::wstring name = host.substr(0, host.find(L':'));
	if (host.size() > name.size() && (host.size() == name.size() + 1
			|| host.find_first_not_of(L"0123456789", name.size() + 1) != std::wstring::npos))
		return false;
	if (IsLocal(name))
		return true;
	if (name.empty() || name.front() == L'.' || name.back() == L'.' || name.find(L"..") != std::wstring::npos)
		return false;
	int dots = 0;
	bool digits = true;
	for (const wchar_t c : name)
	{
		if (c == L'.')
			++dots;
		else if (!IsDigit(c))
			digits = false;
		if (c < 128 && !IsLetter(c) && !IsDigit(c) && c != L'.' && c != L'-')
			return false;
	}
	return digits ? dots == 3 : dots > 0;
}

} // namespace

bool LooksLikeAddress(const std::wstring& typed)
{
	const std::wstring text = Unquoted(typed);
	if (IsPath(text) || (HasScheme(text) && text.back() != L'/') || (HasScheme(text) && !HostOf(text).empty()))
		return true;
	return text.find_first_of(L" \t") == std::wstring::npos && IsHost(HostPart(text));
}

std::wstring ToAddress(const std::wstring& typed)
{
	std::wstring text = Unquoted(typed);
	if (text.empty())
		return text;
	if (!LooksLikeAddress(text))
		return WithText(kSearch, text);
	if (IsPath(text))
	{
		wchar_t address[4096];
		DWORD length = ARRAYSIZE(address);
		return SUCCEEDED(UrlCreateFromPathW(text.c_str(), address, &length, 0)) ? address : L"";
	}
	for (std::size_t at = 0; (at = text.find(L' ', at)) != std::wstring::npos; at += 3)
		text.replace(at, 1, L"%20");
	if (HasScheme(text))
		return text;
	const std::wstring host = HostPart(text);
	return (IsLocal(host) ? L"http://" : L"https://") + text + (host.size() == text.size() ? L"/" : L"");
}

bool TakesText(const std::wstring& address)
{
	return address.find(kPlaceholder) != std::wstring::npos;
}

std::wstring WithText(const std::wstring& address, const std::wstring& text)
{
	const std::wstring encoded = Encoded(Trim(text));
	std::wstring result = address;
	for (std::size_t at = 0; (at = result.find(kPlaceholder, at)) != std::wstring::npos; at += encoded.size())
		result.replace(at, 2, encoded);
	return result;
}

std::wstring ShortAddress(const std::wstring& address)
{
	std::wstring text = address;
	if (StartsWith(text, L"https://"))
		text.erase(0, 8);
	if (StartsWith(text, L"www."))
		text.erase(0, 4);
	if (!text.empty() && text.back() == L'/' && text.find(L'/') == text.size() - 1)
		text.pop_back();
	return text;
}

std::wstring HostOf(const std::wstring& address)
{
	const std::size_t start = address.find(L"://");
	if (start == std::wstring::npos)
		return std::wstring();
	if (StartsWith(address, L"file:"))
	{
		wchar_t path[2048];
		DWORD length = ARRAYSIZE(path);
		if (FAILED(PathCreateFromUrlW(address.substr(0, address.find(L'#')).c_str(), path, &length, 0)))
			return std::wstring();
		return PathFindFileNameW(path);
	}
	std::wstring host = HostPart(address.substr(start + 3));
	const std::size_t user = host.rfind(L'@');
	if (user != std::wstring::npos)
		host.erase(0, user + 1);
	return StartsWith(host, L"www.") ? host.substr(4) : host;
}

bool SameAddress(const std::wstring& left, const std::wstring& right)
{
	const auto plain = [](const std::wstring& address)
	{
		std::wstring text = address.substr(0, address.find(L'#'));
		const std::size_t start = text.find(L"://");
		const std::size_t path = start == std::wstring::npos ? start : text.find(L'/', start + 3);
		text = Lower(text.substr(0, path)) + (path == std::wstring::npos ? L"" : text.substr(path));
		if (!text.empty() && text.back() == L'/')
			text.pop_back();
		return text;
	};
	return !left.empty() && plain(left) == plain(right);
}

bool IsWeb(const std::wstring& address)
{
	return StartsWith(address, L"https://") || StartsWith(address, L"http://");
}

} // namespace ESWebView
