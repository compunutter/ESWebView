#pragma once

#include <map>
#include <string>
#include <vector>

namespace ESWebView
{

// How the windows were when EuroScope last ran, kept in a file of the plugin as things change.
// EuroScope saves the settings of a profile only when the user agrees to that at the end, and
// asks about each change, which is no way to keep where a page is scrolled to.
//
// EuroScope does not tell a plugin which profile it runs. But a session knows what the
// settings in the profile were whenever it changed them, as a key made from them. The next
// time, the settings are as they were found, if nobody saved them, or as they were at some
// point after that. Either way they lead to the session.
class Sessions
{
public:
	typedef std::map<std::string, std::string> Values;

	struct Session
	{
		std::vector<std::string> keys;
		Values values;
	};

	explicit Sessions(const std::wstring& path) : m_Path(path) {}

	// What the last session with this key left, or nothing. A new session starts with it.
	Values Begin(const std::string& key);

	// Saves the current session, which goes by one more key now.
	void Save(const std::string& key, const Values& values);

	static std::string Key(const std::string& settings);
	static std::vector<Session> Parse(const std::string& text);		// the oldest first
	static std::string Format(const std::vector<Session>& sessions);

private:
	std::vector<Session> Read() const;

	const std::wstring m_Path;
	Session m_Current;
};

} // namespace ESWebView
