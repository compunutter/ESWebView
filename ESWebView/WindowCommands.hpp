#pragma once

#include <string>

namespace ESWebView
{

struct WindowCommand
{
	enum class Action { Unknown, Toggle, Show, Hide, Reset, Reload, New, Tab, List, Name, Remove, Zoom, Open, Bookmarks, Bookmark, Unbookmark, Profile, Update };

	Action action = Action::Unknown;
	int number = 0;			// the window it is for, or 0 for all of them or the one used last
	std::wstring text;		// the new name, the address, the percentage, the bookmark or the profile
};

// Reads ".webview [number] [action] [text]". False when the line is not meant for this
// plugin; a line that is but makes no sense gives Action::Unknown.
bool ParseCommand(const std::wstring& line, WindowCommand& command);

// What follows the command of a bookmark: a window number, "tab", both, "new", or nothing.
struct Target
{
	int number = 0;		// of the window, or 0 for the one used last
	bool window = false;	// a new one
	bool tab = false;		// a new one
};
bool ParseTarget(const std::wstring& text, Target& target);

// ".command [address] [name]", as it follows ".webview bookmark". Without an address the
// bookmark is for the page that is open.
struct BookmarkRequest
{
	std::wstring command;
	std::wstring address;
	std::wstring name;
};
BookmarkRequest ParseBookmark(const std::wstring& text);

} // namespace ESWebView
