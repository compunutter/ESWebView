#pragma once

#include "Bookmarks.hpp"
#include "MiniWindow.hpp"
#include "Sessions.hpp"
#include "WindowCommands.hpp"

#include <EuroScopePlugIn.h>

#include <memory>
#include <string>
#include <vector>

class CESWebViewPlugin : public EuroScopePlugIn::CPlugIn, public ESWebView::MiniWindowHost
{
public:
	CESWebViewPlugin();
	virtual ~CESWebViewPlugin();

	virtual bool OnCompileCommand(const char* sCommandLine);
	virtual void OnTimer(int Counter);

private:
	// MiniWindowHost
	virtual std::vector<ESWebView::MiniWindow*> Windows();
	virtual void NewWindow(const ESWebView::MiniWindow& beside, const std::wstring& address);
	virtual void RemoveWindow(ESWebView::MiniWindow& window);
	virtual void Used(const ESWebView::MiniWindow& window);
	virtual ESWebView::Bookmarks& GetBookmarks();
	virtual void BookmarksChanged();
	virtual void SettingsChanged();
	virtual void Tell(const std::wstring& message);

	bool HaveWindows();
	void RedrawAll();
	ESWebView::MiniWindow* Find(int number);	// 0 for the one used last. Tells when there is none
	void Run(const ESWebView::WindowCommand& command);
	void Run(const ESWebView::WindowCommand& command, ESWebView::MiniWindow& window);
	void RunTab(const std::wstring& text, ESWebView::MiniWindow& window);
	void RunBookmark(const ESWebView::Bookmark& bookmark, const std::wstring& text);
	void AddBookmark(const ESWebView::BookmarkRequest& request, const ESWebView::MiniWindow& window);
	void RemoveBookmark(const std::wstring& command);
	RECT PlaceFor(const RECT& wanted, const std::vector<RECT>& taken) const;

	ESWebView::WindowSettings LoadSettings(int number);
	void SaveSettings(int number, const ESWebView::WindowSettings& settings);
	std::vector<int> LoadNumbers();
	std::string LoadValue(const std::string& variable);		// from the last session, or the profile
	std::string ProfileValue(const std::string& variable);
	std::string ProfileKey();
	void SaveSession();
	void SaveValue(const std::string& variable, const std::string& description, const std::string& value);

	HWND m_Owner = NULL;
	int m_Used = 0;			// number of the window used last
	ESWebView::Bookmarks m_Bookmarks;
	ESWebView::Sessions m_Sessions;
	ESWebView::Sessions::Values m_Values;	// of all windows, as they were loaded or last saved
	bool m_Unsaved = false;
	std::vector<std::unique_ptr<ESWebView::MiniWindow>> m_Windows;	// sorted by number, never empty once made

	// Removed by a click on their own menu, so they are still running when they are taken
	// out. The next timer call deletes them.
	std::vector<std::unique_ptr<ESWebView::MiniWindow>> m_Removed;
};
