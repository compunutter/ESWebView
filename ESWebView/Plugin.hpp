#pragma once

#include "Bookmarks.hpp"
#include "MiniWindow.hpp"
#include "Profiles.hpp"
#include "Updates.hpp"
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
	std::string LoadValue(const std::string& variable);		// from the profile's file, or its old settings
	std::string ProfileValue(const std::string& variable);	// from EuroScope's settings
	std::string OldKey();

	void BeginProfile();
	void OpenProfile();		// loads the file of m_Profile
	void OpenWindows();
	void CloseWindows();
	void FollowProfile();
	void SetProfile(const std::wstring& name);
	void SaveProfile(bool now);
	bool NameProfile();
	void UseProfile(const std::wstring& text);

	void RunUpdate(const std::wstring& text);
	void TellUpdate();

	HWND m_Owner = NULL;
	int m_Used = 0;			// number of the window used last
	const std::wstring m_Folder;	// for the bookmarks and the files of the profiles
	ESWebView::Bookmarks m_Bookmarks;

	ESWebView::Profiles m_Profiles;
	std::wstring m_Profile;			// the name of its file, or empty while there is nothing to save
	std::wstring m_Wanted;			// the name to give it, if that is known
	std::string m_Origin;			// a key for the .prf file, if that is known
	bool m_Kept = false;			// EuroScope has the name in its settings
	bool m_Locked = false;			// the file is not to be written
	bool m_Told = false;			// that it could not be
	ESWebView::Profiles::Values m_Values;	// of all windows, as they were loaded or last changed
	ESWebView::Profiles::Values m_Saved;
	bool m_Old = false;				// from the settings of version 1.2 and before
	bool m_Unsaved = false;
	ULONGLONG m_SavedAt = 0;
	ESWebView::UpdateCheck m_Update;
	bool m_Asked = false;			// the user wants to know, whatever the answer is

	std::vector<std::unique_ptr<ESWebView::MiniWindow>> m_Windows;	// sorted by number, never empty once made

	// Removed by a click on their own menu, so they are still running when they are taken
	// out. The next timer call deletes them.
	std::vector<std::unique_ptr<ESWebView::MiniWindow>> m_Removed;
};
