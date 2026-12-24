#include "Sessions.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>

namespace ESWebView
{
namespace
{

const std::size_t kMostSessions = 30;	// one for each profile, more or less
const std::size_t kMostKeys = 300;

bool Has(const Sessions::Session& session, const std::string& key)
{
	return std::find(session.keys.begin(), session.keys.end(), key) != session.keys.end();
}

// Several EuroScopes may run at once.
class Lock
{
public:
	Lock() : m_Mutex(CreateMutexW(NULL, FALSE, L"ESWebViewSessions"))
	{
		if (m_Mutex != NULL)
			WaitForSingleObject(m_Mutex, 500);
	}
	~Lock()
	{
		if (m_Mutex == NULL)
			return;
		ReleaseMutex(m_Mutex);
		CloseHandle(m_Mutex);
	}
	Lock(const Lock&) = delete;
	Lock& operator=(const Lock&) = delete;

private:
	const HANDLE m_Mutex;
};

} // namespace

std::string Sessions::Key(const std::string& settings)
{
	unsigned long long hash = 14695981039346656037ULL;	// FNV-1a
	for (const char character : settings)
		hash = (hash ^ static_cast<unsigned char>(character)) * 1099511628211ULL;
	char text[24];
	snprintf(text, sizeof(text), "%016llx", hash);
	return text;
}

// A line "session key key ..." and after it one "name=value" for each value.
std::vector<Sessions::Session> Sessions::Parse(const std::string& text)
{
	std::vector<Session> sessions;
	std::istringstream lines(text);
	std::string line;
	while (std::getline(lines, line))
	{
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		const std::size_t equals = line.find('=');
		if (line.compare(0, 8, "session ") == 0)
		{
			std::istringstream words(line.substr(8));
			sessions.emplace_back();
			sessions.back().keys.assign(std::istream_iterator<std::string>(words), std::istream_iterator<std::string>());
		}
		else if (equals != std::string::npos && !sessions.empty())
			sessions.back().values[line.substr(0, equals)] = line.substr(equals + 1);
	}
	return sessions;
}

std::string Sessions::Format(const std::vector<Session>& sessions)
{
	std::string text = "# How ESWebView was left. Written by the plugin all the time, so there is no use in editing it.\n";
	for (const Session& session : sessions)
	{
		text += "session";
		for (const std::string& key : session.keys)
			text += " " + key;
		text += "\n";
		for (const auto& value : session.values)
		{
			std::string line = value.first + "=" + value.second;
			line.erase(std::remove_if(line.begin(), line.end(), [](char character) { return character == '\r' || character == '\n'; }), line.end());
			text += line + "\n";
		}
	}
	return text;
}

std::vector<Sessions::Session> Sessions::Read() const
{
	std::ifstream file(std::filesystem::path(m_Path), std::ios::binary);
	return Parse(std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));
}

Sessions::Values Sessions::Begin(const std::string& key)
{
	const Lock lock;
	m_Current = Session();
	const std::vector<Session> all = Read();
	const auto found = std::find_if(all.rbegin(), all.rend(), [&](const Session& session) { return Has(session, key); });
	if (found != all.rend())
		m_Current.values = found->values;
	m_Current.keys.push_back(key);
	return m_Current.values;
}

void Sessions::Save(const std::string& key, const Values& values)
{
	if (m_Current.keys.empty())
		return;
	const bool known = Has(m_Current, key);
	if (known && values == m_Current.values)
		return;
	if (!known)
		m_Current.keys.push_back(key);
	if (m_Current.keys.size() > kMostKeys)
		m_Current.keys.erase(m_Current.keys.begin() + 1);	// the first is what the profile had
	m_Current.values = values;

	// This one takes the place of what it was before, and of the session it started from.
	const Lock lock;
	std::vector<Session> all = Read();
	const std::string first = m_Current.keys.front();
	all.erase(std::remove_if(all.begin(), all.end(), [&](const Session& session) { return Has(session, first); }), all.end());
	all.push_back(m_Current);
	if (all.size() > kMostSessions)
		all.erase(all.begin(), all.end() - kMostSessions);

	const std::filesystem::path path(m_Path);
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	const std::wstring fresh = m_Path + L"." + std::to_wstring(GetCurrentProcessId());
	bool written = false;
	{
		std::ofstream file(std::filesystem::path(fresh), std::ios::binary | std::ios::trunc);
		file << Format(all);
		file.close();
		written = file.good();
	}
	if (!written || !MoveFileExW(fresh.c_str(), m_Path.c_str(), MOVEFILE_REPLACE_EXISTING))
		DeleteFileW(fresh.c_str());
}

} // namespace ESWebView
