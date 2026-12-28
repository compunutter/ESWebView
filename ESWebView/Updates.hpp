#pragma once

#include <memory>
#include <string>

namespace ESWebView
{

extern const char kVersion[];		// of this plugin. The .rc file has it as well
extern const wchar_t kReleases[];	// the page with the latest release

// Asks GitHub which version is the latest, on a thread of its own so that EuroScope never
// waits for it. Nothing is downloaded, and nothing sent but the request.
class UpdateCheck
{
public:
	void Start();
	bool IsRunning() const { return m_Answer != nullptr; }

	// True once for each Start, when there is an answer: a version such as "1.4.0", or
	// nothing if GitHub could not be reached.
	bool Finished(std::string& version);

	static std::string VersionIn(const std::string& address);	// ".../tag/v1.4.0"
	static bool IsNewer(const std::string& version, const std::string& than);

private:
	struct Answer;
	std::shared_ptr<Answer> m_Answer;
};

} // namespace ESWebView
