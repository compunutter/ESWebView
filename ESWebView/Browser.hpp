#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace ESWebView
{

// What the keys for tabs ask for.
enum class TabKey { New, Close, Next, Previous };

// What a browser reports to the window it is in. They come one at a time, as
// messages, some time after it happened.
class BrowserEvents
{
public:
	virtual void PageChanged() = 0;		// address, title, zoom or what the buttons can do
	virtual void BrowserFailed(const std::wstring& reason, bool notInstalled) = 0;	// close it
	virtual void BrowserNote(const std::wstring& text) = 0;
	virtual void WantsWindow(const std::wstring& address) = 0;		// a link for another window
	virtual void WantsTab(const std::wstring& address, bool front) = 0;	// or another tab
	virtual void PressedTabKey(TabKey key) = 0;
	virtual void WantsBookmark(const std::wstring& address, const std::wstring& name) = 0;
	virtual void WantsAddressBar() = 0;
	virtual void WantsLeave() = 0;		// the user is done with the keyboard

protected:
	~BrowserEvents() = default;
};

// The web page in a mini window, shown by the Edge WebView2 runtime that is part of Windows
// 11 and comes with Edge on Windows 10. The pages run in processes of their own; what runs
// here is little more than passing messages, on a thread of its own (see Apartment.hpp). What
// this class answers is what the page last reported.
class Browser
{
public:
	Browser(HWND parent, BrowserEvents& events);
	~Browser();
	Browser(const Browser&) = delete;
	Browser& operator=(const Browser&) = delete;

	// Starting takes a moment. What is asked for before that is done afterwards.
	void Navigate(const std::wstring& address);
	void Restore(const std::wstring& scroll);	// what Scroll() said, for the page asked for next
	void Back();
	void Forward();
	void Reload();
	void Stop();
	void SetZoom(double zoom);
	void SetBounds(const RECT& bounds);
	void SetVisible(bool visible);	// out of sight, the page is put to sleep
	void Moved();
	void Focus();	// as soon as there is a page

	std::wstring Address() const;	// of the page, or the one it is on the way to
	std::wstring Title() const;
	bool CanGoBack() const;
	bool CanGoForward() const;
	bool IsLoading() const;
	double Zoom() const;			// for web pages
	double ZoomNow() const;			// of the page, which for a PDF is another matter
	std::wstring Scroll() const;	// how far down the page is, or empty while that is unknown

	// Lets go of what all browsers share, once the last one is gone.
	static void Shutdown();

private:
	struct Front;
	struct State;
	class Relay;

	void Ask(std::function<void(State&)> action);
	void Tell(std::function<void(State&)> action);

	std::shared_ptr<Front> m_Front;	// what is known here about the page
	std::shared_ptr<State> m_State;	// belongs to the thread of the browsers
	RECT m_Bounds = { 0, 0, 0, 0 };
	bool m_Visible = false;
};

} // namespace ESWebView
