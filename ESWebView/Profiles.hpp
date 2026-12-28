#pragma once

#include <map>
#include <string>
#include <vector>

namespace ESWebView
{

// The windows of each profile, in a file of its own that is saved as things change. EuroScope
// saves the settings of a profile only when the user agrees to that at the end, and asks about
// each change, which is no way to keep where a page is scrolled to.
//
// EuroScope does not tell a plugin which profile it runs. So the settings of a profile hold
// the name of its file, and a profile without one gets a new file, never that of another.
class Profiles
{
public:
	typedef std::map<std::string, std::string> Values;
	enum class Result { Fine, Missing, Unreadable };

	explicit Profiles(const std::wstring& folder) : m_Folder(folder) {}

	std::wstring PathOf(const std::wstring& name) const;
	std::vector<std::wstring> Names() const;
	std::wstring Existing(const std::wstring& name) const;	// as the file has it, or nothing
	Result Load(const std::wstring& name, Values& values) const;
	bool Save(const std::wstring& name, const Values& values) const;
	bool Rename(const std::wstring& from, const std::wstring& to) const;

	// Makes an empty file under this name, or with a number after it if that is taken. Gives
	// the name, or nothing when no file can be made.
	std::wstring Reserve(const std::wstring& wanted) const;

	// What is left of a name when it is to be one for a file here, or nothing.
	static std::wstring Clean(const std::wstring& name);

	static Values Parse(const std::string& text);
	static std::string Format(const Values& values);
	static std::string Key(const std::string& text);	// a short stand-in for it

	// Version 1.2 had one file for all profiles, "session key key ..." and then the values.
	static Values FromSessions(const std::string& text, const std::string& key);

private:
	const std::wstring m_Folder;
};

// The .prf file that is open, if there is a way to tell.
struct OpenedFile
{
	std::wstring path;
	std::wstring name;
};

// EuroScope is started with it, by a double click, or notes it in the registry when the user
// chooses it at the start, or loads the last one by itself. It cannot open another one later.
OpenedFile FindOpenedFile();

} // namespace ESWebView
