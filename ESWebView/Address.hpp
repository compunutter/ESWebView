#pragma once

#include <string>

namespace ESWebView
{

// Whether text names a page or a file, rather than being words to search for.
bool LooksLikeAddress(const std::wstring& text);

// Makes a full address of what someone typed: "docs.vatsim.uk" gets its https://, the path of
// a file becomes a file address, and anything else becomes a web search. Empty for no text.
std::wstring ToAddress(const std::wstring& text);

// An address may hold %s where text goes that is typed after its command.
bool TakesText(const std::wstring& address);
std::wstring WithText(const std::wstring& address, const std::wstring& text);

// An address as short as it can be read: no https://, www. or closing slash.
std::wstring ShortAddress(const std::wstring& address);
std::wstring HostOf(const std::wstring& address);	// the name of the file for a file address

// Whether two addresses are for the same page, wherever on it they point.
bool SameAddress(const std::wstring& left, const std::wstring& right);

bool IsWeb(const std::wstring& address);	// http or https

} // namespace ESWebView
