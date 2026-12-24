#pragma once

#include <string>
#include <vector>

namespace ESWebView
{

struct Bookmark
{
	std::wstring name;
	std::wstring address;
	std::wstring command;	// with its dot, in lower case, or empty

	bool operator==(const Bookmark& other) const
	{
		return name == other.name && address == other.address && command == other.command;
	}
};

// The bookmarks of the user, in a text file that every profile and every running EuroScope
// shares. Each change is written at once. All that can fail return what went wrong, in words
// for the user, or nothing.
class Bookmarks
{
public:
	explicit Bookmarks(const std::wstring& path);

	const std::vector<Bookmark>& Items() const { return m_Items; }
	const std::wstring& Path() const { return m_Path; }
	const Bookmark* FindCommand(const std::wstring& command) const;
	const Bookmark* FindAddress(const std::wstring& address) const;

	// Reads the file again if someone else has changed it. True when it did.
	bool Refresh();

	std::wstring Add(Bookmark bookmark);
	std::wstring Replace(const Bookmark& old, Bookmark bookmark);
	std::wstring Remove(const Bookmark& bookmark);
	std::wstring Move(const Bookmark& bookmark, int steps);

	static std::vector<Bookmark> Parse(const std::string& text);
	static std::string Format(const std::vector<Bookmark>& items);

	// "VUKDocs" and ".vukdocs" are both ".vukdocs".
	static std::wstring ToCommand(const std::wstring& text);

private:
	std::wstring Check(Bookmark& bookmark, const Bookmark* except) const;
	std::wstring Save(std::vector<Bookmark> items);
	std::vector<Bookmark>::iterator Locate(const Bookmark& bookmark);

	std::wstring m_Path;
	std::vector<Bookmark> m_Items;
	unsigned long long m_Stamp = 0;
	bool m_Readable = true;		// a file that cannot be read must not be overwritten
};

} // namespace ESWebView
