#include "Updates.hpp"

#include "Text.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <cstdio>
#include <thread>

#pragma comment(lib, "winhttp.lib")

namespace ESWebView
{

const char kVersion[] = "1.4.0";
const wchar_t kReleases[] = L"https://github.com/compunutter/ESWebView/releases/latest";

namespace
{

struct Closer
{
	typedef void* pointer;
	void operator()(void* handle) const { WinHttpCloseHandle(handle); }
};
typedef std::unique_ptr<void, Closer> Handle;

// The page of the latest release is a redirection to the one of its version. Unlike GitHub's
// API this has no limit that the users behind one address would share.
std::string AskGitHub()
{
	const Handle session(WinHttpOpen(L"ESWebView", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0));
	if (!session)
		return std::string();
	WinHttpSetTimeouts(session.get(), 10000, 10000, 10000, 10000);
	const Handle connection(WinHttpConnect(session.get(), L"github.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
	if (!connection)
		return std::string();
	const wchar_t* const path = wcsstr(kReleases, L"github.com") + 10;
	const Handle request(WinHttpOpenRequest(connection.get(), L"HEAD", path, NULL, NULL, NULL, WINHTTP_FLAG_SECURE));
	if (!request)
		return std::string();
	DWORD off = WINHTTP_DISABLE_REDIRECTS;
	WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof(off));
	wchar_t location[1000] = L"";
	DWORD size = sizeof(location);
	if (!WinHttpSendRequest(request.get(), NULL, 0, NULL, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), NULL)
		|| !WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, NULL, location, &size, NULL))
		return std::string();
	return UpdateCheck::VersionIn(ToUtf8(location));
}

bool Numbers(const std::string& version, int (&numbers)[3])
{
	char more = 0;
	return sscanf_s(version.c_str(), "%4d.%4d.%4d%c", &numbers[0], &numbers[1], &numbers[2], &more, 1) == 3
		&& numbers[0] >= 0 && numbers[1] >= 0 && numbers[2] >= 0;
}

} // namespace

struct UpdateCheck::Answer
{
	std::atomic<bool> there{ false };
	std::string version;
};

void UpdateCheck::Start()
{
	if (m_Answer != nullptr)
		return;
	m_Answer = std::make_shared<Answer>();

	// It may outlive the plugin. The runtime keeps the DLL loaded for as long as it runs.
	std::thread([answer = m_Answer]
	{
		answer->version = AskGitHub();
		answer->there = true;
	}).detach();
}

bool UpdateCheck::Finished(std::string& version)
{
	if (m_Answer == nullptr || !m_Answer->there)
		return false;
	version = m_Answer->version;
	m_Answer.reset();
	return true;
}

std::string UpdateCheck::VersionIn(const std::string& address)
{
	const std::string before = "/releases/tag/v";
	const std::size_t at = address.rfind(before);
	const std::string version = at == std::string::npos ? std::string() : address.substr(at + before.size());
	int numbers[3];
	return Numbers(version, numbers) ? version : std::string();
}

bool UpdateCheck::IsNewer(const std::string& version, const std::string& than)
{
	int left[3];
	int right[3];
	if (!Numbers(version, left) || !Numbers(than, right))
		return false;
	for (int i = 0; i < 3; ++i)
		if (left[i] != right[i])
			return left[i] > right[i];
	return false;
}

} // namespace ESWebView
