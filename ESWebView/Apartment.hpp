#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>

namespace ESWebView
{

// COM works on a thread in one of two modes, which the first to ask decides. On EuroScope's
// thread that may be another plugin, and it may choose the one that browsers and file dialogs
// cannot work in. So whatever needs COM gets a thread that belongs to this plugin.

// Runs something on such a thread, and keeps EuroScope going until it is done.
void RunInApartment(const std::function<void()>& action);

// Waits without handling anything but what other threads need an answer to.
bool WaitQuietly(HANDLE object, DWORD limit);

// A thread that does what it is given, in order. All of this is for the thread that made it.
class Apartment
{
public:
	Apartment() = default;
	Apartment(const Apartment&) = delete;
	Apartment& operator=(const Apartment&) = delete;

	bool Start();	// does nothing if it is running
	void Stop();	// after what it was given before

	bool Do(std::function<void()> action);
	void DoAndWait(std::function<void()> action);

	// For use on the thread itself: does something on the one that made it.
	void Answer(std::function<void()> action);

private:
	static unsigned __stdcall Run(void* start);

	HANDLE m_Thread = NULL;
	HWND m_There = NULL;	// windows that only receive messages
	HWND m_Here = NULL;
};

} // namespace ESWebView
