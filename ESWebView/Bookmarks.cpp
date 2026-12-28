#include "Bookmarks.hpp"

#include "Address.hpp"
#include "Files.hpp"
#include "Text.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>

namespace ESWebView
{
namespace
{

const char kHeader[] =
	"# ESWebView bookmarks, one on each line:  .command | name | address\r\n"
	"# The command may be left out. %s in an address is replaced by what is typed after the command.\r\n";

unsigned long long FileStamp(const std::wstring& path)
{
	WIN32_FILE_ATTRIBUTE_DATA info;
	if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info))
		return 0;
	return (static_cast<unsigned long long>(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime;
}

} // namespace

Bookmarks::Bookmarks(const std::wstring& path)
	: m_Path(path)
{
	if (FileStamp(path) == 0 && GetLastError() != ERROR_ACCESS_DENIED)
		Save({ { L"VATSIM UK Docs", L"https://docs.vatsim.uk/", L".vukdocs" } });
	else
		Refresh();
}

bool Bookmarks::Refresh()
{
	const unsigned long long stamp = FileStamp(m_Path);
	if (stamp == m_Stamp)
		return false;
	std::string text;
	m_Readable = stamp == 0 || ReadWholeFile(m_Path, text);
	if (!m_Readable)
		return false;	// perhaps being written just now, so the next call tries again
	m_Stamp = stamp;
	if (stamp == 0)
		return false;	// deleted. What is known here goes into a new one with the next change
	std::vector<Bookmark> items = Parse(text);
	if (items == m_Items)
		return false;
	m_Items = std::move(items);
	return true;
}

std::vector<Bookmark> Bookmarks::Parse(const std::string& text)
{
	std::vector<Bookmark> items;
	std::wstring all = FromUtf8(text);
	if (!all.empty() && all[0] == 0xFEFF)
		all.erase(0, 1);
	for (const std::wstring& raw : Split(all, L'\n'))
	{
		const std::wstring line = Trim(raw);
		if (line.empty() || line[0] == L'#')
			continue;
		const std::size_t one = line.find(L'|');
		const std::size_t two = one == std::wstring::npos ? one : line.find(L'|', one + 1);
		if (two == std::wstring::npos)
			continue;
		Bookmark bookmark;
		bookmark.command = ToCommand(line.substr(0, one));
		bookmark.name = Trim(line.substr(one + 1, two - one - 1));
		const std::wstring address = Trim(line.substr(two + 1));
		if (!LooksLikeAddress(address))
			continue;
		bookmark.address = ToAddress(address);
		if (bookmark.name.empty())
			bookmark.name = ShortAddress(bookmark.address);
		items.push_back(bookmark);
	}
	return items;
}

std::string Bookmarks::Format(const std::vector<Bookmark>& items)
{
	std::string text = kHeader;
	for (const Bookmark& bookmark : items)
		text += ToUtf8(bookmark.command + L" | " + bookmark.name + L" | " + bookmark.address) + "\r\n";
	return text;
}

std::wstring Bookmarks::ToCommand(const std::wstring& text)
{
	std::wstring command = Lower(Trim(text));
	if (!command.empty() && command[0] != L'.')
		command.insert(0, 1, L'.');
	return command == L"." ? std::wstring() : command;
}

const Bookmark* Bookmarks::FindCommand(const std::wstring& command) const
{
	const std::wstring wanted = ToCommand(command);
	for (const Bookmark& bookmark : m_Items)
		if (!wanted.empty() && bookmark.command == wanted)
			return &bookmark;
	return nullptr;
}

const Bookmark* Bookmarks::FindAddress(const std::wstring& address) const
{
	for (const Bookmark& bookmark : m_Items)
		if (SameAddress(bookmark.address, address))
			return &bookmark;
	return nullptr;
}

std::vector<Bookmark>::iterator Bookmarks::Locate(const Bookmark& bookmark)
{
	return std::find(m_Items.begin(), m_Items.end(), bookmark);
}

// Puts a bookmark into the form it is stored in, or says why it cannot be.
std::wstring Bookmarks::Check(Bookmark& bookmark, const Bookmark* except) const
{
	if (Trim(bookmark.address).empty())
		return L"The bookmark needs an address";
	if (!LooksLikeAddress(bookmark.address))
		return L"\"" + Trim(bookmark.address) + L"\" is not a web address";
	bookmark.address = ToAddress(bookmark.address);
	for (wchar_t& character : bookmark.name)
		if (character == L'|' || character < L' ')
			character = L' ';
	bookmark.name = Trim(bookmark.name);
	if (bookmark.name.empty())
		bookmark.name = ShortAddress(bookmark.address);

	bookmark.command = ToCommand(bookmark.command);
	if (bookmark.command.empty())
		return std::wstring();
	if (bookmark.command.find_first_of(L" \t|") != std::wstring::npos)
		return L"A command is a single word, such as .vukdocs";
	if (bookmark.command == L".webview")
		return L".webview is the plugin's own command";
	const Bookmark* other = FindCommand(bookmark.command);
	if (other != nullptr && !(except != nullptr && *other == *except))
		return bookmark.command + L" already opens " + other->name;
	return std::wstring();
}

std::wstring Bookmarks::Save(std::vector<Bookmark> items)
{
	if (!m_Readable)
		return L"The bookmarks file could not be read, so it was left as it is: " + m_Path;
	if (!WriteWholeFile(m_Path, Format(items)))
		return L"The bookmarks file could not be written: " + m_Path;
	m_Items = std::move(items);
	m_Stamp = FileStamp(m_Path);
	return std::wstring();
}

std::wstring Bookmarks::Add(Bookmark bookmark)
{
	Refresh();
	const std::wstring wrong = Check(bookmark, nullptr);
	if (!wrong.empty())
		return wrong;
	std::vector<Bookmark> items = m_Items;
	items.push_back(bookmark);
	return Save(std::move(items));
}

std::wstring Bookmarks::Replace(const Bookmark& wanted, Bookmark bookmark)
{
	const Bookmark old = wanted;	// it may be one of those that Refresh replaces
	Refresh();
	const auto found = Locate(old);
	if (found == m_Items.end())
		return L"The bookmark has been changed or removed in the meantime";
	const std::wstring wrong = Check(bookmark, &old);
	if (!wrong.empty())
		return wrong;
	std::vector<Bookmark> items = m_Items;
	items[found - m_Items.begin()] = bookmark;
	return Save(std::move(items));
}

std::wstring Bookmarks::Remove(const Bookmark& wanted)
{
	const Bookmark old = wanted;
	Refresh();
	const auto found = Locate(old);
	if (found == m_Items.end())
		return std::wstring();
	std::vector<Bookmark> items = m_Items;
	items.erase(items.begin() + (found - m_Items.begin()));
	return Save(std::move(items));
}

std::wstring Bookmarks::Move(const Bookmark& wanted, int steps)
{
	const Bookmark old = wanted;
	Refresh();
	const int from = static_cast<int>(Locate(old) - m_Items.begin());
	const int to = from + steps;
	const int count = static_cast<int>(m_Items.size());
	if (from >= count || to < 0 || to >= count)
		return std::wstring();
	std::vector<Bookmark> items = m_Items;
	std::swap(items[from], items[to]);
	return Save(std::move(items));
}

} // namespace ESWebView
