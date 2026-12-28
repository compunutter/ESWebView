#include "WindowCommands.hpp"

#include "Address.hpp"
#include "Text.hpp"

#include <cstdlib>

namespace ESWebView
{
namespace
{

bool IsNumber(const std::wstring& word)
{
	return !word.empty() && word.size() <= 3 && word.find_first_not_of(L"0123456789") == std::wstring::npos;
}

} // namespace

bool ParseCommand(const std::wstring& line, WindowCommand& command)
{
	typedef WindowCommand::Action Action;
	command = WindowCommand();

	std::wstring rest = Trim(line);
	if (Lower(TakeWord(rest)) != L".webview")
		return false;

	std::wstring word = TakeWord(rest);
	const bool numbered = IsNumber(word);
	if (numbered)
	{
		command.number = std::wcstol(word.c_str(), NULL, 10);
		if (command.number == 0)
			return true;
		word = TakeWord(rest);
	}

	enum Text { None, May, Must };
	struct Entry
	{
		const wchar_t* word;
		Action action;
		bool all;		// makes sense without a number
		bool one;		// and with one
		Text text;		// whether more follows
	};
	static const Entry entries[] = {
		{ L"", Action::Toggle, true, true, None },
		{ L"on", Action::Show, true, true, None },
		{ L"off", Action::Hide, true, true, None },
		{ L"reset", Action::Reset, true, true, None },
		{ L"reload", Action::Reload, true, true, None },
		{ L"new", Action::New, true, false, May },
		{ L"tab", Action::Tab, true, true, May },
		{ L"list", Action::List, true, false, None },
		{ L"name", Action::Name, false, true, May },
		{ L"remove", Action::Remove, false, true, None },
		{ L"zoom", Action::Zoom, true, true, May },
		{ L"open", Action::Open, true, true, Must },
		{ L"bookmarks", Action::Bookmarks, true, false, None },
		{ L"bookmark", Action::Bookmark, true, true, Must },
		{ L"unbookmark", Action::Unbookmark, true, false, Must },
		{ L"profile", Action::Profile, true, false, May },
		{ L"update", Action::Update, true, false, May },
	};
	word = Lower(word);
	for (const Entry& entry : entries)
	{
		if (word != entry.word || !(numbered ? entry.one : entry.all))
			continue;
		if (rest.empty() ? entry.text == Must : entry.text == None)
			return true;
		if (entry.action == Action::Zoom && !rest.empty())
		{
			if (rest.back() == L'%')
				rest.pop_back();
			const long percent = IsNumber(rest) ? std::wcstol(rest.c_str(), NULL, 10) : 0;
			if (percent < 25 || percent > 500)
				return true;
		}
		if (entry.action == Action::Update && !rest.empty())
		{
			rest = Lower(rest);
			if (rest != L"on" && rest != L"off")
				return true;
		}
		command.text = rest;
		command.action = entry.action;
	}
	return true;
}

bool ParseTarget(const std::wstring& text, Target& target)
{
	target = Target();
	std::wstring rest = Lower(Trim(text));
	std::wstring word = TakeWord(rest);
	if (word == L"new")
	{
		target.window = true;
		return rest.empty();
	}
	if (IsNumber(word))
	{
		target.number = std::wcstol(word.c_str(), NULL, 10);
		if (target.number == 0)
			return false;
		word = TakeWord(rest);
	}
	target.tab = word == L"tab";
	return (word.empty() || target.tab) && rest.empty();
}

BookmarkRequest ParseBookmark(const std::wstring& text)
{
	BookmarkRequest request;
	std::wstring rest = text;
	request.command = TakeWord(rest);
	std::wstring name = rest;
	const std::wstring word = TakeWord(name);
	if (LooksLikeAddress(word))
	{
		request.address = word;
		request.name = name;
	}
	else
		request.name = rest;
	return request;
}

} // namespace ESWebView
