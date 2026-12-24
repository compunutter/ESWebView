#pragma once

#include "Bookmarks.hpp"
#include "Browser.hpp"
#include "Layout.hpp"
#include "PickerList.hpp"
#include "TextField.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ESWebView
{

class MiniWindow;

// What a mini window needs from the plugin around it.
class MiniWindowHost
{
public:
	virtual std::vector<MiniWindow*> Windows() = 0;			// all of them, by number
	virtual void NewWindow(const MiniWindow& beside, const std::wstring& address) = 0;	// or no address yet
	virtual void RemoveWindow(MiniWindow& window) = 0;		// it is hidden now and deleted later
	virtual void Used(const MiniWindow& window) = 0;		// commands go to the one used last
	virtual Bookmarks& GetBookmarks() = 0;
	virtual void BookmarksChanged() = 0;
	virtual void SettingsChanged() = 0;			// something in Settings() is different now
	virtual void Tell(const std::wstring& message) = 0;

protected:
	~MiniWindowHost() = default;
};

struct TabSettings
{
	std::wstring address;	// empty for the bookmarks
	std::wstring title;		// as it was, to show until the page is opened again
	double zoom = 1.0;
	std::wstring scroll;	// see Browser::Scroll
};

struct WindowSettings
{
	std::wstring name;					// given by the user, may be empty
	RECT place = { 60, 100, 660, 600 };	// from the corner of EuroScope's client area
	bool shown = true;
	bool collapsed = false;
	bool toolbar = true;
	std::vector<TabSettings> tabs;
	int tab = 0;						// the one in front
};

// One mini browser window. It floats over EuroScope's main window, moves along with it and
// stays inside it. It takes the keyboard only when the user clicks something to type in or
// the web page itself, and shows that by the colour of its frame.
//
// It is a window of its own rather than a drawing on the radar screen, so it works over any
// display type and there can be any number of them.
class MiniWindow
{
public:
	MiniWindow(int number, HWND owner, const WindowSettings& settings, MiniWindowHost& host);
	~MiniWindow();
	MiniWindow(const MiniWindow&) = delete;
	MiniWindow& operator=(const MiniWindow&) = delete;

	int Number() const { return m_Number; }	// stays the same for the life of the window
	WindowSettings Settings() const;
	std::wstring Title() const;				// its name, and what it shows
	std::wstring Address() const;			// of the page in front, or empty
	std::wstring PageName() const;			// a name for a bookmark to its page

	double Zoom() const;
	int Tabs() const { return static_cast<int>(m_Tabs.size()); }
	int CurrentTab() const { return m_Tab; }

	bool IsShown() const { return m_Shown; }
	bool IsBusy() const { return m_Busy > 0; }	// in a menu or dialog, and not to be deleted
	void Show(bool show);
	void Rename(const std::wstring& name);
	void Reset(const RECT& place);
	void Reload();
	void Redraw() const;
	void SetZoom(double zoom);
	void Open(const std::wstring& address);	// and bring the window into view
	void OpenTab(const std::wstring& address);	// the same in a new tab; without an address, the bookmarks
	void ShowTab(int index);
	void BookmarksChanged();

private:
	enum class Page { Bookmarks, Editor, Failed, Web };
	enum class Part { None, Bar, Menu, Collapse, Close, Back, Forward, Reload, Star, NewTab, Tab, CloseTab, AllTabs, Tools, Body, Edge };
	enum class Drag { None, Move, Size };

	struct Hit
	{
		Part part = Part::None;
		int horizontal = 0;	// -1 left edge, 1 right edge
		int vertical = 0;	// -1 top edge, 1 bottom edge
		int tab = -1;

		bool Same(const Hit& other) const { return part == other.part && tab == other.tab; }
	};

	// A page of its own, with its own browser. The browsers of tabs that have not been in
	// front yet are not started.
	struct Tab final : BrowserEvents
	{
		explicit Tab(MiniWindow& owner) : window(owner) {}

		void PageChanged() override { window.PageChanged(*this); }
		void BrowserFailed(const std::wstring& reason, bool notInstalled) override { window.BrowserFailed(*this, reason, notInstalled); }
		void BrowserNote(const std::wstring& text) override { window.m_Host.Tell(text); }
		void WantsWindow(const std::wstring& link) override { window.WantsWindow(link); }
		void WantsTab(const std::wstring& link, bool front) override { window.WantsTab(*this, link, front); }
		void PressedTabKey(TabKey key) override { MiniWindow& owner = window; owner.Later([&owner, key] { owner.PressedTabKey(key); }); }
		void WantsBookmark(const std::wstring& link, const std::wstring& name) override { window.WantsBookmark(link, name); }
		void WantsAddressBar() override { MiniWindow& owner = window; owner.Later([&owner] { owner.FocusAddress(); }); }
		void WantsLeave() override { MiniWindow& owner = window; owner.Later([&owner] { owner.ReturnKeyboard(); }); }

		MiniWindow& window;
		std::wstring address;
		std::wstring title;
		double zoom = 1.0;
		std::wstring scroll;
		std::unique_ptr<Browser> browser;	// made when there is something to show
	};

	static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
	static void CALLBACK OwnerMoved(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object, LONG child, DWORD thread, DWORD time);
	static HINSTANCE Module();
	static void Attach(MiniWindow* window);
	static void Detach(MiniWindow* window);

	LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

	// From the browsers.
	void PageChanged(Tab& tab);
	void BrowserFailed(Tab& tab, const std::wstring& reason, bool notInstalled);
	void WantsWindow(const std::wstring& address);
	void WantsTab(const Tab& from, const std::wstring& address, bool front);
	void PressedTabKey(TabKey key);
	void WantsBookmark(const std::wstring& address, const std::wstring& name);

	Tab& Now() { return *m_Tabs[m_Tab]; }
	const Tab& Now() const { return *m_Tabs[m_Tab]; }
	int IndexOf(const Tab* tab) const;		// -1 for one that is gone
	std::wstring NameOf(const Tab& tab) const;
	bool HasStrip() const { return m_Tabs.size() > 1; }
	RECT StripRect() const;
	RECT TabRect(const TabStrip& strip, int index) const;
	TabStrip Strip() const;
	void StartBrowser(Tab& tab, bool visible);
	Tab* AddTab(int index, const std::wstring& address);
	void ShowCurrentTab(bool keyboard);
	void CloseTab(int index);
	void CloseOtherTabs(int index);
	void MoveTab(int index, int step);
	void PaintTabs(HDC dc);
	void ShowTabMenu(POINT point, int index);
	void ShowTabList(POINT point);
	bool HasKeyboard() const { return m_Window != NULL && GetActiveWindow() == m_Window; }

	void Later(std::function<void()> action);
	void ReturnKeyboard();

	RECT ClientOfOwner() const;
	void Place();
	void Arrange();
	void Raise();
	RECT BodyRect() const;
	RECT ButtonRect(Part part) const;
	RECT AddressRect() const;
	RECT EditorRect(int field) const;
	bool Enabled(Part part) const;
	Hit HitTest(POINT point) const;
	void SetCursorFor(const Hit& hit) const;

	void Paint(HDC target);
	void PaintFrame(HDC dc, const RECT& client);
	void PaintTools(HDC dc, const RECT& client);

	void Press(POINT point, bool left);
	void Move(POINT point);
	void Release(POINT point, bool left);
	void EndDrag();
	void Wheel(POINT point, int delta);
	void SetCollapsed(bool collapsed);
	void Hide();

	void ShowPage(Page page);
	void ShowBookmarks();
	void ToggleBookmarks();
	void ShowEditor(const Bookmark& bookmark, bool exists);
	void EditorNote(const std::wstring& text);
	void SaveEditor();
	void LeaveEditor();
	void RemoveBookmark(const Bookmark& bookmark);
	void BookmarkPage();
	void BrowseFile();
	void Pick(int id);
	void Navigate(const std::wstring& address);
	void OpenTyped();
	void FocusAddress();
	void FocusField(TextField& field);
	void ShowAddress();
	void FieldKey(WPARAM key, HWND field);

	void ShowMenu(POINT point);
	void ShowBookmarkMenu(POINT point, const Bookmark& bookmark);
	int Track(HMENU menu, POINT point);

	void Changed();

	MiniWindowHost& m_Host;
	const int m_Number;
	HWND m_Owner;
	HWND m_Window = NULL;
	HFONT m_Font = NULL;
	HFONT m_Bold = NULL;
	HFONT m_Icons = NULL;

	std::wstring m_Name;
	RECT m_Place;
	bool m_Shown = true;
	bool m_Collapsed = false;
	bool m_Toolbar = true;
	std::vector<std::unique_ptr<Tab>> m_Tabs;	// never empty
	int m_Tab = 0;						// the one in front
	int m_FirstTab = 0;					// in the strip, when not all fit

	Page m_Page = Page::Bookmarks;
	PickerList m_Picker;
	std::vector<Bookmark> m_Rows;		// what the picker rows refer to

	TextField m_AddressField;
	TextField m_Fields[3];				// name, address and command of the bookmark being edited
	TextField* m_Wanted = nullptr;		// the field that is to have the keyboard, if any
	Bookmark m_Edited;
	bool m_EditedExists = false;
	Page m_BeforeEditor = Page::Bookmarks;

	Hit m_Hover;
	Drag m_Drag = Drag::None;
	Hit m_DragHit;
	bool m_DragLeft = true;
	bool m_Dragged = false;
	POINT m_DragFrom = { 0, 0 };
	RECT m_DragPlace = { 0, 0, 0, 0 };
	int m_Wheel = 0;
	bool m_Keyboard = false;			// it is here rather than with EuroScope
	int m_Busy = 0;
	std::vector<std::function<void()>> m_Later;
};

} // namespace ESWebView
