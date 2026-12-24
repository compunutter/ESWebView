#include "MiniWindow.hpp"

#include "Address.hpp"
#include "Apartment.hpp"
#include "Text.hpp"
#include "Theme.hpp"

#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ESWebView
{
namespace
{

const wchar_t kClassName[] = L"ESWebViewWindow";
const wchar_t kRuntimePage[] = L"https://developer.microsoft.com/microsoft-edge/webview2/";

const int kEdge = 4;		// frame, also what is grabbed to resize
const int kCorner = 14;		// how far a corner reaches along the frame
const int kBar = 22;
const int kButton = 22;
const int kTabClose = 18;	// the part of a tab that closes it
const int kMinWidth = 240;
const int kMinHeight = 160;
const int kEditorHeight = 300;	// what it takes to edit a bookmark
const int kFieldStep = 26;
const int kFieldHeight = 22;
const int kLabelWidth = 64;

// Keeps a page or a stuck key from opening tabs without end.
const std::size_t kMostTabs = 20;

const UINT kMessageLater = WM_APP + 1;

// Picker rows that are not a bookmark. Bookmarks use their index.
enum Row
{
	kRowBookmarkPage = -1, kRowNewBookmark = -2, kRowBrowse = -3,
	kRowSave = -4, kRowRemove = -5, kRowCancel = -6,
	kRowRetry = -7, kRowGetRuntime = -8, kRowBookmarks = -9
};

enum MenuCommand
{
	kMenuBookmarks = 1, kMenuBookmarkPage, kMenuOutside, kMenuToolbar, kMenuNew, kMenuRemove, kMenuCollapse, kMenuHide,
	kMenuOpen, kMenuOpenTab, kMenuOpenNew, kMenuEdit, kMenuUp, kMenuDown, kMenuDelete,
	kMenuNewTab, kMenuCloseTab, kMenuCloseOthers, kMenuTabLeft, kMenuTabRight,
	kMenuTab = 500,			// and up, by position
	kMenuWindow = 1000,		// and up, by number
	kMenuZoom = 2000		// and up, by percent
};

const wchar_t kIconBack[] = L"\uE72B";
const wchar_t kIconForward[] = L"\uE72A";
const wchar_t kIconReload[] = L"\uE72C";
const wchar_t kIconStop[] = L"\uE711";
const wchar_t kIconStar[] = L"\uE734";
const wchar_t kIconStarred[] = L"\uE735";
const wchar_t kIconAdd[] = L"\uE710";
const wchar_t kIconMore[] = L"\uE70D";

// Every open window, for the hook that follows the main window. EuroScope calls plugins and
// dispatches messages on one thread, so this needs no lock.
std::vector<MiniWindow*> s_Windows;
HWINEVENTHOOK s_Hook = NULL;

HFONT MakeFont(int height, int weight, const wchar_t* name)
{
	return CreateFontW(height, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
		CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, name);
}

// An ampersand in a menu underlines the letter after it unless there are two.
std::wstring MenuText(std::wstring text)
{
	for (std::size_t at = 0; (at = text.find(L'&', at)) != std::wstring::npos; at += 2)
		text.insert(at, 1, L'&');
	return text.size() > 80 ? text.substr(0, 77) + L"..." : text;
}

PickerRow Action(int id, const std::wstring& text)
{
	PickerRow row;
	row.id = id;
	row.text = text;
	row.action = true;
	return row;
}

void Stroke(HDC dc, int x1, int y1, int x2, int y2)
{
	MoveToEx(dc, x1, y1, NULL);
	LineTo(dc, x2, y2);
}

void FieldBox(HDC dc, RECT box, bool focused)
{
	FillBox(dc, box, focused ? kThemeAccent : kThemeFrame);
	InflateRect(&box, -1, -1);
	FillBox(dc, box, kThemePage);
}

} // namespace

HINSTANCE MiniWindow::Module()
{
	HMODULE module = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&MiniWindow::Procedure), &module);
	return module;
}

// The first window registers the class and the hook, the last one takes them away again. A
// class left behind would point into a DLL that EuroScope has unloaded.
void MiniWindow::Attach(MiniWindow* window)
{
	if (s_Windows.empty())
	{
		WNDCLASSEXW info = {};
		info.cbSize = sizeof(info);
		info.style = CS_DBLCLKS;
		info.lpfnWndProc = &MiniWindow::Procedure;
		info.hInstance = Module();
		info.hCursor = LoadCursorW(NULL, IDC_ARROW);
		info.lpszClassName = kClassName;
		RegisterClassExW(&info);

		s_Hook = SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, NULL,
			&MiniWindow::OwnerMoved, GetCurrentProcessId(), GetCurrentThreadId(), WINEVENT_OUTOFCONTEXT);
	}
	s_Windows.push_back(window);
}

void MiniWindow::Detach(MiniWindow* window)
{
	s_Windows.erase(std::remove(s_Windows.begin(), s_Windows.end(), window), s_Windows.end());
	if (!s_Windows.empty())
		return;
	if (s_Hook != NULL)
		UnhookWinEvent(s_Hook);
	s_Hook = NULL;
	UnregisterClassW(kClassName, Module());
}

void CALLBACK MiniWindow::OwnerMoved(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD)
{
	if (object != OBJID_WINDOW || window == NULL)
		return;
	for (MiniWindow* mini : s_Windows)
		if (mini->m_Owner == window)
			mini->Place();
}

MiniWindow::MiniWindow(int number, HWND owner, const WindowSettings& settings, MiniWindowHost& host)
	: m_Host(host)
	, m_Number(number)
	, m_Owner(owner)
	, m_Name(settings.name)
	, m_Place(settings.place)
	, m_Shown(settings.shown)
	, m_Collapsed(settings.collapsed)
	, m_Toolbar(settings.toolbar)
{
	for (const TabSettings& saved : settings.tabs)
	{
		std::unique_ptr<Tab> tab = std::make_unique<Tab>(*this);
		tab->address = saved.address;
		tab->title = saved.title;
		tab->zoom = saved.zoom;
		tab->scroll = saved.scroll;
		if (m_Tabs.size() < kMostTabs)
			m_Tabs.push_back(std::move(tab));
	}
	if (m_Tabs.empty())
		m_Tabs.push_back(std::make_unique<Tab>(*this));
	m_Tab = std::max(0, std::min(settings.tab, Tabs() - 1));

	m_Font = MakeFont(-12, FW_NORMAL, L"Segoe UI");
	m_Bold = MakeFont(-12, FW_SEMIBOLD, L"Segoe UI");
	m_Icons = MakeFont(-12, FW_NORMAL, L"Segoe MDL2 Assets");

	Attach(this);
	CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClassName, L"ESWebView", WS_POPUP | WS_CLIPCHILDREN,
		0, 0, kMinWidth, kMinHeight, m_Owner, NULL, Module(), this);
	m_AddressField.Create(m_Window, m_Font, L"Search or type an address");
	m_Fields[0].Create(m_Window, m_Font, L"What to call it");
	m_Fields[1].Create(m_Window, m_Font, L"docs.vatsim.uk");
	m_Fields[2].Create(m_Window, m_Font, L".vukdocs");

	ShowCurrentTab(false);
	Place();
}

MiniWindow::~MiniWindow()
{
	m_Drag = Drag::None;	// losing the mouse now must not save anything
	for (const auto& tab : m_Tabs)
		tab->browser.reset();
	if (m_Window != NULL)
		DestroyWindow(m_Window);
	Detach(this);
	DeleteObject(m_Font);
	DeleteObject(m_Bold);
	DeleteObject(m_Icons);
}

WindowSettings MiniWindow::Settings() const
{
	WindowSettings settings;
	settings.name = m_Name;
	settings.place = m_Place;
	settings.shown = m_Shown;
	settings.collapsed = m_Collapsed;
	settings.toolbar = m_Toolbar;
	for (int i = 0; i < Tabs(); ++i)
	{
		const Tab& tab = *m_Tabs[i];
		if (tab.address.empty())
			continue;	// not worth keeping
		if (i <= m_Tab)
			settings.tab = static_cast<int>(settings.tabs.size());
		settings.tabs.push_back({ tab.address, tab.title, tab.zoom, tab.scroll });
	}
	if (settings.tabs.empty())
		settings.tabs.push_back({ std::wstring(), std::wstring(), Now().zoom, std::wstring() });
	return settings;
}

std::wstring MiniWindow::Address() const
{
	return Now().address;
}

double MiniWindow::Zoom() const
{
	return Now().zoom;
}

std::wstring MiniWindow::PageName() const
{
	return NameOf(Now());
}

std::wstring MiniWindow::NameOf(const Tab& tab) const
{
	if (tab.address.empty())
		return L"New tab";
	return tab.title.empty() ? HostOf(tab.address) : tab.title;
}

std::wstring MiniWindow::Title() const
{
	if (Now().address.empty())
		return m_Name.empty() ? L"No page chosen" : m_Name;
	const std::wstring page = PageName();
	if (!m_Name.empty())
		return m_Name + L"  -  " + page;
	const std::wstring host = HostOf(Now().address);
	return page == host ? page : page + L"  -  " + host;
}

void MiniWindow::Rename(const std::wstring& name)
{
	m_Name = name;
	Redraw();
	Changed();
}

// Does something once the current message is dealt with, as it may close the browser that is
// reporting something.
void MiniWindow::Later(std::function<void()> action)
{
	m_Later.push_back(std::move(action));
	PostMessageW(m_Window, kMessageLater, 0, 0);
}

// ---- place and frame -------------------------------------------------------------------

RECT MiniWindow::ClientOfOwner() const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Owner, &client);
	return client;
}

// Puts the window where the user left it, or as near as EuroScope's window allows now. The
// wish itself is kept, so making EuroScope smaller and larger again changes nothing.
void MiniWindow::Place()
{
	if (m_Window == NULL || IsIconic(m_Owner))
		return;

	const RECT client = ClientOfOwner();
	const int least = m_Page == Page::Editor ? kEditorHeight : kMinHeight;
	const int width = std::max(kMinWidth, std::min<int>(m_Place.right - m_Place.left, client.right));
	const int height = m_Collapsed ? kBar + 2 * kEdge
		: std::max(least, std::min<int>(m_Place.bottom - m_Place.top, client.bottom));
	POINT corner;
	corner.x = std::max(0L, std::min(m_Place.left, client.right - width));
	corner.y = std::max(0L, std::min(m_Place.top, client.bottom - height));
	ClientToScreen(m_Owner, &corner);

	SetWindowPos(m_Window, NULL, corner.x, corner.y, width, height,
		SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | (m_Shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
	Arrange();
}

// Puts the web page and the fields where they belong, or out of the way. This is also where
// the browser is started, so a window that nobody looks at costs nothing.
void MiniWindow::Arrange()
{
	if (m_Window == NULL)
		return;
	const bool open = m_Shown && !m_Collapsed;

	if (open && m_Toolbar)
		m_AddressField.Place(AddressRect());
	else
		m_AddressField.Hide();

	if (open && m_Page == Page::Editor)
	{
		const HDC dc = GetDC(m_Window);
		m_Picker.Layout(dc, BodyRect(), m_Font);
		ReleaseDC(m_Window, dc);
	}
	for (int i = 0; i < 3; ++i)
	{
		if (open && m_Page == Page::Editor)
			m_Fields[i].Place(EditorRect(i));
		else
			m_Fields[i].Hide();
	}

	const bool web = open && m_Page == Page::Web;
	Tab& now = Now();
	if (web && now.browser == nullptr && !now.address.empty())
		StartBrowser(now, true);
	else if (now.browser != nullptr)
	{
		if (open)
			now.browser->SetBounds(BodyRect());
		now.browser->SetVisible(web);
	}
	for (const auto& tab : m_Tabs)
		if (tab.get() != &now && tab->browser != nullptr)
			tab->browser->SetVisible(false);
}

void MiniWindow::StartBrowser(Tab& tab, bool visible)
{
	tab.browser = std::make_unique<Browser>(m_Window, tab);
	tab.browser->SetZoom(tab.zoom);
	tab.browser->SetBounds(BodyRect());
	tab.browser->SetVisible(visible);
	tab.browser->Restore(tab.scroll);
	tab.browser->Navigate(tab.address);
}

// Mini windows overlap each other, so the one in use goes on top.
void MiniWindow::Raise()
{
	SetWindowPos(m_Window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
	m_Host.Used(*this);
}

// Gives the keyboard back to EuroScope, if it is here.
void MiniWindow::ReturnKeyboard()
{
	if (HasKeyboard() && IsWindowEnabled(m_Owner))
		SetActiveWindow(m_Owner);
}

void MiniWindow::Show(bool show)
{
	if (show == m_Shown)
		return;
	if (!show)
		ReturnKeyboard();
	m_Shown = show;
	Place();
	Changed();
	if (show)
		Raise();
}

// Hidden by hand, so say how to get it back.
void MiniWindow::Hide()
{
	Show(false);
	const bool only = m_Host.Windows().size() == 1;
	const std::wstring number = only ? L"" : L" " + std::to_wstring(m_Number);
	m_Host.Tell(L"Web window" + number + L" hidden. Type .webview" + number + L" to show it again");
}

void MiniWindow::Reset(const RECT& place)
{
	m_Place = place;
	m_Shown = true;
	m_Collapsed = false;
	m_Toolbar = true;
	Place();
	Raise();
	Redraw();
	Changed();
}

void MiniWindow::SetCollapsed(bool collapsed)
{
	if (collapsed)
		ReturnKeyboard();
	m_Collapsed = collapsed;
	Place();
	Redraw();
	Changed();
}

RECT MiniWindow::BodyRect() const
{
	RECT body = { 0, 0, 0, 0 };
	GetClientRect(m_Window, &body);
	InflateRect(&body, -kEdge, -kEdge);
	body.top += (1 + (m_Toolbar ? 1 : 0) + (HasStrip() ? 1 : 0)) * kBar + (m_Toolbar || HasStrip() ? 2 : 0);
	body.bottom = std::max(body.top, body.bottom);
	return body;
}

RECT MiniWindow::ButtonRect(Part part) const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Window, &client);
	RECT box = { kEdge, kEdge, kEdge + kButton, kEdge + kBar };
	switch (part)
	{
	case Part::Close:
		OffsetRect(&box, client.right - 2 * kEdge - kButton, 0);
		break;
	case Part::Collapse:
		OffsetRect(&box, client.right - 2 * kEdge - 2 * kButton, 0);
		break;
	case Part::Back:
		OffsetRect(&box, 0, kBar);
		break;
	case Part::Forward:
		OffsetRect(&box, kButton, kBar);
		break;
	case Part::Reload:
		OffsetRect(&box, 2 * kButton, kBar);
		break;
	case Part::Star:
		OffsetRect(&box, client.right - 2 * kEdge - 2 * kButton, kBar);
		break;
	case Part::NewTab:
		OffsetRect(&box, client.right - 2 * kEdge - kButton, kBar);
		break;
	case Part::AllTabs:
		OffsetRect(&box, client.right - 2 * kEdge - kButton, m_Toolbar ? 2 * kBar : kBar);
		break;
	default:
		break;
	}
	return box;
}

RECT MiniWindow::AddressRect() const
{
	const RECT left = ButtonRect(Part::Reload);
	const RECT right = ButtonRect(Part::Star);
	return { left.right + 4, left.top + 1, right.left - 4, left.bottom - 1 };
}

RECT MiniWindow::StripRect() const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Window, &client);
	const LONG top = kEdge + (m_Toolbar ? 2 : 1) * kBar + 1;
	return { kEdge, top, client.right - kEdge, top + kBar };
}

// When not all tabs fit, the button that lists them takes the end of the strip.
TabStrip MiniWindow::Strip() const
{
	const RECT room = StripRect();
	const TabStrip strip = FitTabs(room.right - room.left, Tabs(), m_FirstTab);
	if (strip.count == Tabs())
		return strip;

	// The one in front is always among those that fit.
	TabStrip some = FitTabs(room.right - room.left - kButton, Tabs(), m_FirstTab);
	some.first = std::max(m_Tab - some.count + 1, std::min(some.first, m_Tab));
	return some;
}

RECT MiniWindow::TabRect(const TabStrip& strip, int index) const
{
	RECT box = StripRect();
	box.left += (index - strip.first) * strip.width;
	box.right = box.left + strip.width - 1;
	return box;
}

RECT MiniWindow::EditorRect(int field) const
{
	RECT box = m_Picker.Room();
	box.left += kLabelWidth;
	box.top += field * kFieldStep;
	box.bottom = box.top + kFieldHeight;
	return box;
}

bool MiniWindow::Enabled(Part part) const
{
	switch (part)
	{
	case Part::Back:
		return Now().browser != nullptr && Now().browser->CanGoBack();
	case Part::Forward:
		return Now().browser != nullptr && Now().browser->CanGoForward();
	case Part::Reload:
	case Part::Star:
		return !Now().address.empty();
	default:
		return true;
	}
}

MiniWindow::Hit MiniWindow::HitTest(POINT point) const
{
	Hit hit;
	RECT client;
	GetClientRect(m_Window, &client);
	if (!PtInRect(&client, point))
		return hit;

	if (point.x < kEdge || point.y < kEdge || point.x >= client.right - kEdge || point.y >= client.bottom - kEdge)
	{
		hit.part = Part::Edge;
		hit.horizontal = point.x < kCorner ? -1 : point.x >= client.right - kCorner ? 1 : 0;
		hit.vertical = point.y < kCorner ? -1 : point.y >= client.bottom - kCorner ? 1 : 0;

		// Along the middle of an edge only that edge moves.
		const bool side = point.x < kEdge || point.x >= client.right - kEdge;
		const bool end = point.y < kEdge || point.y >= client.bottom - kEdge;
		if (side && !end && !(point.y < kCorner || point.y >= client.bottom - kCorner))
			hit.vertical = 0;
		if (m_Collapsed)
		{
			// There is no height to change while only the bar shows.
			hit.vertical = 0;
			if (!side)
				hit.part = Part::Bar, hit.horizontal = 0;
		}
		return hit;
	}

	const RECT tabs = StripRect();
	if (HasStrip() && !m_Collapsed && PtInRect(&tabs, point))
	{
		const TabStrip strip = Strip();
		const RECT list = ButtonRect(Part::AllTabs);
		hit.part = Part::Tools;
		if (strip.count < Tabs() && point.x >= list.left)
			hit.part = Part::AllTabs;
		for (int i = strip.first; i < strip.first + strip.count; ++i)
		{
			const RECT box = TabRect(strip, i);
			if (point.x < box.left || point.x >= box.right)
				continue;
			hit.tab = i;
			hit.part = point.x >= box.right - kTabClose ? Part::CloseTab : Part::Tab;
		}
		return hit;
	}
	for (const Part part : { Part::Menu, Part::Collapse, Part::Close, Part::Back, Part::Forward, Part::Reload, Part::Star, Part::NewTab })
	{
		const bool tool = part != Part::Menu && part != Part::Collapse && part != Part::Close;
		const RECT box = ButtonRect(part);
		if ((!tool || (m_Toolbar && !m_Collapsed)) && PtInRect(&box, point))
		{
			hit.part = part;
			return hit;
		}
	}
	hit.part = point.y < kEdge + kBar ? Part::Bar : point.y < BodyRect().top ? Part::Tools : Part::Body;
	return hit;
}

void MiniWindow::SetCursorFor(const Hit& hit) const
{
	LPCWSTR name = IDC_ARROW;
	if (hit.part == Part::Edge)
		name = hit.horizontal * hit.vertical > 0 ? IDC_SIZENWSE
			: hit.horizontal * hit.vertical < 0 ? IDC_SIZENESW
			: hit.horizontal != 0 ? IDC_SIZEWE : IDC_SIZENS;
	SetCursor(LoadCursorW(NULL, name));
}

// ---- drawing ---------------------------------------------------------------------------

void MiniWindow::Redraw() const
{
	if (m_Window != NULL)
		InvalidateRect(m_Window, NULL, FALSE);
}

void MiniWindow::Paint(HDC target)
{
	RECT client;
	GetClientRect(m_Window, &client);
	if (client.right <= 0 || client.bottom <= 0)
		return;

	const HDC dc = CreateCompatibleDC(target);
	const HBITMAP canvas = CreateCompatibleBitmap(target, client.right, client.bottom);
	const HGDIOBJ old = SelectObject(dc, canvas);

	PaintFrame(dc, client);
	if (!m_Collapsed)
	{
		if (m_Toolbar)
			PaintTools(dc, client);
		if (HasStrip())
			PaintTabs(dc);
		m_Picker.Draw(dc, BodyRect(), m_Font, m_Bold);
		if (m_Page == Page::Editor)
		{
			static const wchar_t* const labels[] = { L"Name", L"Address", L"Command" };
			SelectObject(dc, m_Font);
			SetBkMode(dc, TRANSPARENT);
			SetTextColor(dc, kThemeText);
			for (int i = 0; i < 3; ++i)
			{
				const RECT box = EditorRect(i);
				RECT label = { box.left - kLabelWidth, box.top, box.left, box.bottom };
				DrawTextW(dc, labels[i], -1, &label, DT_SINGLELINE | DT_VCENTER);
				FieldBox(dc, box, m_Fields[i].HasFocus());
			}
		}
	}

	BitBlt(target, 0, 0, client.right, client.bottom, dc, 0, 0, SRCCOPY);
	SelectObject(dc, old);
	DeleteObject(canvas);
	DeleteDC(dc);
}

void MiniWindow::PaintFrame(HDC dc, const RECT& client)
{
	FillBox(dc, client, m_Keyboard ? kThemeAccent : kThemeFrame);
	RECT bar = client;
	InflateRect(&bar, -1, -1);
	FillBox(dc, bar, kThemeBar);

	const int saved = SaveDC(dc);
	SelectObject(dc, GetStockObject(DC_PEN));
	SelectObject(dc, GetStockObject(NULL_BRUSH));
	SetDCPenColor(dc, kThemeText);
	for (const Part part : { Part::Menu, Part::Collapse, Part::Close })
	{
		const RECT box = ButtonRect(part);
		if (m_Hover.part == part)
			FillBox(dc, box, kThemeButton);
		const int x = (box.left + box.right) / 2;
		const int y = (box.top + box.bottom) / 2;
		if (part == Part::Menu)
		{
			for (int line = -4; line <= 4; line += 4)
				Stroke(dc, x - 5, y + line, x + 6, y + line);
		}
		else if (part == Part::Collapse)
		{
			const int tip = m_Collapsed ? 2 : -2;
			Stroke(dc, x - 4, y - tip, x, y + tip);
			Stroke(dc, x, y + tip, x + 5, y - tip - (m_Collapsed ? 1 : -1));
		}
		else
		{
			Stroke(dc, x - 4, y - 4, x + 5, y + 5);
			Stroke(dc, x - 4, y + 4, x + 5, y - 5);
		}
	}

	std::wstring title = Title();
	if (m_Host.Windows().size() > 1)
		title = std::to_wstring(m_Number) + L"   " + title;
	RECT text = { ButtonRect(Part::Menu).right + 4, kEdge, ButtonRect(Part::Collapse).left - 4, kEdge + kBar };
	SelectObject(dc, m_Bold);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, kThemeText);
	DrawTextW(dc, title.c_str(), static_cast<int>(title.size()), &text,
		DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	RestoreDC(dc, saved);
}

void MiniWindow::PaintTools(HDC dc, const RECT&)
{
	const int saved = SaveDC(dc);
	SelectObject(dc, m_Icons);
	SetBkMode(dc, TRANSPARENT);
	const bool loading = Now().browser != nullptr && Now().browser->IsLoading();
	const bool starred = m_Host.GetBookmarks().FindAddress(Now().address) != nullptr;
	for (const Part part : { Part::Back, Part::Forward, Part::Reload, Part::Star, Part::NewTab })
	{
		RECT box = ButtonRect(part);
		const bool enabled = Enabled(part);
		if (m_Hover.part == part && enabled)
			FillBox(dc, box, kThemeButton);
		SetTextColor(dc, !enabled ? kThemeOff : part == Part::Star && starred ? kThemeAccent : kThemeText);
		DrawTextW(dc, part == Part::Back ? kIconBack : part == Part::Forward ? kIconForward
			: part == Part::Reload ? (loading ? kIconStop : kIconReload)
			: part == Part::NewTab ? kIconAdd : starred ? kIconStarred : kIconStar,
			-1, &box, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
	}
	FieldBox(dc, AddressRect(), m_AddressField.HasFocus());
	RestoreDC(dc, saved);
}

void MiniWindow::PaintTabs(HDC dc)
{
	const int saved = SaveDC(dc);
	SetBkMode(dc, TRANSPARENT);
	SelectObject(dc, GetStockObject(DC_PEN));
	const TabStrip strip = Strip();
	for (int i = strip.first; i < strip.first + strip.count; ++i)
	{
		const RECT box = TabRect(strip, i);
		const bool front = i == m_Tab;
		const bool hover = m_Hover.tab == i;
		FillBox(dc, box, front ? kThemePage : hover ? kThemeHover : kThemeBar);
		if (front)
			FillBox(dc, { box.left, box.top, box.right, box.top + 2 }, kThemeAccent);
		else if (i + 1 != m_Tab)
			FillBox(dc, { box.right, box.top + 5, box.right + 1, box.bottom - 5 }, kThemeFrame);

		RECT text = { box.left + 6, box.top, box.right - (front || hover ? kTabClose : 4), box.bottom };
		const std::wstring name = NameOf(*m_Tabs[i]);
		SelectObject(dc, m_Font);
		SetTextColor(dc, front ? kThemeText : kThemeDim);
		DrawTextW(dc, name.c_str(), static_cast<int>(name.size()), &text, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
		if (front || hover)
		{
			const bool closing = hover && m_Hover.part == Part::CloseTab;
			const int x = box.right - kTabClose / 2;
			const int y = (box.top + box.bottom) / 2;
			if (closing)
				FillBox(dc, { x - 7, y - 7, x + 8, y + 8 }, kThemeButton);
			SetDCPenColor(dc, closing ? kThemeText : kThemeDim);
			Stroke(dc, x - 3, y - 3, x + 4, y + 4);
			Stroke(dc, x - 3, y + 3, x + 4, y - 4);
		}
	}
	if (strip.count < Tabs())
	{
		RECT box = ButtonRect(Part::AllTabs);
		if (m_Hover.part == Part::AllTabs)
			FillBox(dc, box, kThemeButton);
		SelectObject(dc, m_Icons);
		SetTextColor(dc, kThemeText);
		DrawTextW(dc, kIconMore, -1, &box, DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_NOPREFIX);
	}
	RestoreDC(dc, saved);
}

// ---- mouse -----------------------------------------------------------------------------

void MiniWindow::Press(POINT point, bool left)
{
	if (m_Drag != Drag::None)
		return;
	Raise();
	const Hit hit = HitTest(point);
	m_DragHit = hit;
	m_DragLeft = left;
	m_Dragged = false;
	m_DragFrom = point;
	ClientToScreen(m_Window, &m_DragFrom);
	m_Drag = left && hit.part == Part::Bar ? Drag::Move : left && hit.part == Part::Edge ? Drag::Size : Drag::None;

	// Start from what is on the screen, which may be less than what was asked for. The
	// full height is kept while collapsed, when the screen does not show it.
	RECT shown;
	GetWindowRect(m_Window, &shown);
	MapWindowPoints(NULL, m_Owner, reinterpret_cast<POINT*>(&shown), 2);
	if (m_Collapsed)
		shown.bottom = shown.top + (m_Place.bottom - m_Place.top);
	m_DragPlace = shown;
	SetCapture(m_Window);
}

void MiniWindow::Move(POINT point)
{
	if (GetCapture() != m_Window)
	{
		const Hit hit = HitTest(point);
		const bool changed = !hit.Same(m_Hover);
		m_Hover = hit;
		const bool list = m_Page != Page::Web && !m_Collapsed && m_Picker.Hover(point.x, point.y);
		if (changed || list)
			Redraw();
		TRACKMOUSEEVENT track = { sizeof(track), TME_LEAVE, m_Window, 0 };
		TrackMouseEvent(&track);
		return;
	}
	if (m_Drag == Drag::None)
		return;

	POINT screen = point;
	ClientToScreen(m_Window, &screen);
	const int dx = screen.x - m_DragFrom.x;
	const int dy = screen.y - m_DragFrom.y;

	// A click that slips by a pixel or two is still a click.
	if (!m_Dragged && std::abs(dx) < 3 && std::abs(dy) < 3)
		return;
	m_Dragged = true;

	const RECT client = ClientOfOwner();
	RECT place = m_DragPlace;
	if (m_Drag == Drag::Move)
	{
		const LONG width = place.right - place.left;
		const LONG height = place.bottom - place.top;
		const LONG visible = m_Collapsed ? kBar + 2 * kEdge : height;
		place.left = std::max(0L, std::min(place.left + dx, client.right - width));
		place.top = std::max(0L, std::min(place.top + dy, client.bottom - visible));
		place.right = place.left + width;
		place.bottom = place.top + height;
	}
	else
	{
		if (m_DragHit.horizontal < 0)
			place.left = std::max(0L, std::min(place.left + dx, place.right - kMinWidth));
		else if (m_DragHit.horizontal > 0)
			place.right = std::min(client.right, std::max(place.right + dx, place.left + kMinWidth));
		if (m_DragHit.vertical < 0)
			place.top = std::max(0L, std::min(place.top + dy, place.bottom - kMinHeight));
		else if (m_DragHit.vertical > 0)
			place.bottom = std::min(client.bottom, std::max(place.bottom + dy, place.top + kMinHeight));
	}
	m_Place = place;
	Place();
	Redraw();
}

void MiniWindow::EndDrag()
{
	const bool changed = m_Drag != Drag::None && m_Dragged;
	m_Drag = Drag::None;
	if (changed)
		Changed();
}

void MiniWindow::Release(POINT point, bool left)
{
	if (GetCapture() != m_Window || left != m_DragLeft)
		return;
	const bool click = !m_Dragged;
	const Hit pressed = m_DragHit;
	EndDrag();
	ReleaseCapture();
	if (!click)
		return;

	const Hit hit = HitTest(point);
	if (!hit.Same(pressed))
		return;
	int id = 0;
	const bool row = hit.part == Part::Body && m_Page != Page::Web && m_Picker.Pick(point.x, point.y, id);
	if (!left)
	{
		if (row && m_Page == Page::Bookmarks && id >= 0 && id < static_cast<int>(m_Rows.size()))
			ShowBookmarkMenu(point, Bookmark(m_Rows[id]));
		else if (hit.tab >= 0)
			ShowTabMenu(point, hit.tab);
		else if (hit.part != Part::Edge)
			ShowMenu(point);
		return;
	}
	if (!Enabled(hit.part))
		return;
	switch (hit.part)
	{
	case Part::Menu:
		ToggleBookmarks();
		break;
	case Part::Collapse:
		SetCollapsed(!m_Collapsed);
		break;
	case Part::Close:
		Hide();
		break;
	case Part::Back:
		ShowPage(Page::Web);
		Now().browser->Back();
		break;
	case Part::Forward:
		ShowPage(Page::Web);
		Now().browser->Forward();
		break;
	case Part::Reload:
		if (Now().browser != nullptr && Now().browser->IsLoading())
			Now().browser->Stop();
		else
			Reload();
		break;
	case Part::Star:
		BookmarkPage();
		break;
	case Part::NewTab:
		OpenTab(std::wstring());
		break;
	case Part::Tab:
		ShowTab(hit.tab);
		break;
	case Part::CloseTab:
		CloseTab(hit.tab);
		break;
	case Part::AllTabs:
		ShowTabList(point);
		break;
	case Part::Body:
		if (row && GetKeyState(VK_CONTROL) < 0 && m_Page == Page::Bookmarks && id >= 0 && id < static_cast<int>(m_Rows.size()))
			OpenTab(WithText(m_Rows[id].address, L""));
		else if (row)
			Pick(id);
		break;
	default:
		break;
	}
}

void MiniWindow::Wheel(POINT point, int delta)
{
	ScreenToClient(m_Window, &point);
	if (m_Collapsed || m_Page == Page::Web || HitTest(point).part != Part::Body)
		return;
	m_Wheel += delta;
	const int notches = m_Wheel / WHEEL_DELTA;
	m_Wheel -= notches * WHEEL_DELTA;
	if (m_Picker.Scroll(-3 * notches))
	{
		m_Picker.Hover(point.x, point.y);
		Redraw();
	}
}

// ---- menus -----------------------------------------------------------------------------

int MiniWindow::Track(HMENU menu, POINT point)
{
	ClientToScreen(m_Window, &point);
	++m_Busy;
	const int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, 0, m_Window, NULL);
	--m_Busy;
	DestroyMenu(menu);
	return command;
}

void MiniWindow::ShowMenu(POINT point)
{
	const bool page = !Now().address.empty();
	const bool several = m_Host.Windows().size() > 1;
	const bool starred = m_Host.GetBookmarks().FindAddress(Now().address) != nullptr;
	const int percent = static_cast<int>(std::lround((Now().browser != nullptr ? Now().browser->ZoomNow() : Now().zoom) * 100.0));

	const HMENU zoom = CreatePopupMenu();
	bool listed = false;
	for (const int step : { 50, 67, 75, 80, 90, 100, 110, 125, 150, 200 })
	{
		listed = listed || step == percent;
		AppendMenuW(zoom, MF_STRING | (step == percent ? MF_CHECKED : 0), kMenuZoom + step, (std::to_wstring(step) + L" %").c_str());
	}
	if (!listed)
		AppendMenuW(zoom, MF_STRING | MF_CHECKED | MF_GRAYED, 0, (std::to_wstring(percent) + L" %").c_str());
	AppendMenuW(zoom, MF_SEPARATOR, 0, NULL);
	AppendMenuW(zoom, MF_STRING | MF_GRAYED, 0, L"Ctrl + mouse wheel zooms the page");

	const HMENU menu = CreatePopupMenu();	// takes the menus put into it along when it goes
	AppendMenuW(menu, MF_STRING, kMenuBookmarks, L"Bookmarks...");
	AppendMenuW(menu, MF_STRING | (page ? 0 : MF_GRAYED), kMenuBookmarkPage, starred ? L"Edit this bookmark..." : L"Bookmark this page...");
	AppendMenuW(menu, MF_STRING | (IsWeb(Now().address) ? 0 : MF_GRAYED), kMenuOutside, L"Open in normal browser");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(zoom), L"Zoom");
	AppendMenuW(menu, MF_STRING | (m_Toolbar ? MF_CHECKED : 0), kMenuToolbar, L"Address bar");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING, kMenuNewTab, L"New tab");
	AppendMenuW(menu, MF_STRING, kMenuNew, L"New window");
	if (several)
	{
		const HMENU list = CreatePopupMenu();
		for (const MiniWindow* window : m_Host.Windows())
			AppendMenuW(list, MF_STRING | (window->IsShown() ? MF_CHECKED : 0), kMenuWindow + window->Number(),
				MenuText(std::to_wstring(window->Number()) + L"   " + window->Title()).c_str());
		AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(list), L"Windows");
	}
	AppendMenuW(menu, MF_STRING | (several ? 0 : MF_GRAYED), kMenuRemove, L"Remove this window");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING, kMenuCollapse, m_Collapsed ? L"Expand" : L"Collapse");
	AppendMenuW(menu, MF_STRING, kMenuHide, L"Hide");

	const int command = Track(menu, point);
	switch (command)
	{
	case kMenuBookmarks:
		if (m_Collapsed)
			SetCollapsed(false);
		ShowBookmarks();
		break;
	case kMenuBookmarkPage:
		BookmarkPage();
		break;
	case kMenuOutside:
		RunInApartment([&] { ShellExecuteW(NULL, L"open", Now().address.c_str(), NULL, NULL, SW_SHOWNORMAL); });
		break;
	case kMenuToolbar:
		m_Toolbar = !m_Toolbar;
		Arrange();
		Redraw();
		Changed();
		break;
	case kMenuNewTab:
		OpenTab(std::wstring());
		break;
	case kMenuNew:
		m_Host.NewWindow(*this, std::wstring());
		break;
	case kMenuRemove:
		m_Host.RemoveWindow(*this);
		break;
	case kMenuCollapse:
		SetCollapsed(!m_Collapsed);
		break;
	case kMenuHide:
		Hide();
		break;
	default:
		if (command >= kMenuZoom)
			SetZoom((command - kMenuZoom) / 100.0);
		else if (command >= kMenuWindow)
			for (MiniWindow* window : m_Host.Windows())
				if (command == kMenuWindow + window->Number())
					window->Show(!window->IsShown());
		break;
	}
}

void MiniWindow::ShowBookmarkMenu(POINT point, const Bookmark& bookmark)
{
	const std::vector<Bookmark>& all = m_Host.GetBookmarks().Items();
	const HMENU menu = CreatePopupMenu();
	AppendMenuW(menu, MF_STRING, kMenuOpen, L"Open");
	AppendMenuW(menu, MF_STRING, kMenuOpenTab, L"Open in new tab");
	AppendMenuW(menu, MF_STRING, kMenuOpenNew, L"Open in new window");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING, kMenuEdit, L"Edit name, address and command...");
	AppendMenuW(menu, MF_STRING | (!all.empty() && all.front() == bookmark ? MF_GRAYED : 0), kMenuUp, L"Move up");
	AppendMenuW(menu, MF_STRING | (!all.empty() && all.back() == bookmark ? MF_GRAYED : 0), kMenuDown, L"Move down");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING, kMenuDelete, L"Remove");

	const int command = Track(menu, point);
	std::wstring wrong;
	switch (command)
	{
	case kMenuOpen:
		Open(WithText(bookmark.address, L""));
		return;
	case kMenuOpenTab:
		OpenTab(WithText(bookmark.address, L""));
		return;
	case kMenuOpenNew:
		m_Host.NewWindow(*this, WithText(bookmark.address, L""));
		return;
	case kMenuEdit:
		ShowEditor(bookmark, true);
		return;
	case kMenuDelete:
		RemoveBookmark(bookmark);
		return;
	case kMenuUp:
	case kMenuDown:
		wrong = m_Host.GetBookmarks().Move(bookmark, command == kMenuUp ? -1 : 1);
		if (!wrong.empty())
			m_Host.Tell(wrong);
		m_Host.BookmarksChanged();
		return;
	default:
		return;
	}
}

void MiniWindow::ShowTabMenu(POINT point, int index)
{
	const Tab* const tab = m_Tabs[index].get();
	const HMENU menu = CreatePopupMenu();
	AppendMenuW(menu, MF_STRING, kMenuNewTab, L"New tab");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING | (index == 0 ? MF_GRAYED : 0), kMenuTabLeft, L"Move left");
	AppendMenuW(menu, MF_STRING | (index == Tabs() - 1 ? MF_GRAYED : 0), kMenuTabRight, L"Move right");
	AppendMenuW(menu, MF_STRING | (tab->address.empty() ? MF_GRAYED : 0), kMenuOpenNew, L"Move to new window");
	AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
	AppendMenuW(menu, MF_STRING, kMenuCloseTab, L"Close tab");
	AppendMenuW(menu, MF_STRING, kMenuCloseOthers, L"Close other tabs");

	// EuroScope goes on while the menu is open, and so do commands and pages.
	const int command = Track(menu, point);
	index = IndexOf(tab);
	if (index < 0)
		return;
	const std::size_t windows = m_Host.Windows().size();
	switch (command)
	{
	case kMenuNewTab:
		OpenTab(std::wstring());
		break;
	case kMenuTabLeft:
	case kMenuTabRight:
		MoveTab(index, command == kMenuTabLeft ? -1 : 1);
		break;
	case kMenuOpenNew:
		m_Host.NewWindow(*this, tab->address);
		if (m_Host.Windows().size() > windows)
			CloseTab(index);
		break;
	case kMenuCloseTab:
		CloseTab(index);
		break;
	case kMenuCloseOthers:
		CloseOtherTabs(index);
		break;
	default:
		break;
	}
}

void MiniWindow::ShowTabList(POINT point)
{
	const HMENU menu = CreatePopupMenu();
	for (int i = 0; i < Tabs(); ++i)
		AppendMenuW(menu, MF_STRING | (i == m_Tab ? MF_CHECKED : 0), kMenuTab + i, MenuText(NameOf(*m_Tabs[i])).c_str());
	const int command = Track(menu, point);
	if (command >= kMenuTab && command < kMenuTab + Tabs())
		ShowTab(command - kMenuTab);
}

// ---- tabs ------------------------------------------------------------------------------

int MiniWindow::IndexOf(const Tab* tab) const
{
	for (int i = 0; i < Tabs(); ++i)
		if (m_Tabs[i].get() == tab)
			return i;
	return -1;
}

// Does not bring it to the front. Null when there are too many.
MiniWindow::Tab* MiniWindow::AddTab(int index, const std::wstring& address)
{
	if (m_Tabs.size() >= kMostTabs)
	{
		m_Host.Tell(L"No more than " + std::to_wstring(kMostTabs) + L" tabs can be open in a window");
		return nullptr;
	}
	std::unique_ptr<Tab> tab = std::make_unique<Tab>(*this);
	tab->address = address;
	tab->zoom = Now().zoom;
	Tab* const added = tab.get();
	m_Tabs.insert(m_Tabs.begin() + index, std::move(tab));
	if (index <= m_Tab)
		++m_Tab;
	return added;
}

void MiniWindow::OpenTab(const std::wstring& address)
{
	const bool keyboard = HasKeyboard();
	m_Shown = true;
	m_Collapsed = false;
	if (Now().address.empty())
		Now().address = address;	// still a new tab itself
	else if (AddTab(m_Tab + 1, address) != nullptr)
		++m_Tab;
	ShowCurrentTab(keyboard);
	Place();
	Raise();
	Changed();
}

void MiniWindow::ShowTab(int index)
{
	if (index < 0 || index >= Tabs())
		return;
	const bool keyboard = HasKeyboard();
	m_Tab = index;
	ShowCurrentTab(keyboard);
	Changed();
}

// Puts everything around the page in line with the tab that is in front now. The keyboard
// goes along if it was in the window, and is never taken from EuroScope.
void MiniWindow::ShowCurrentTab(bool keyboard)
{
	m_FirstTab = Strip().first;

	keyboard = keyboard && m_Page != Page::Editor;	// leaving that returns it
	const std::wstring address = Now().address;
	m_AddressField.SetText(m_AddressField.HasFocus() ? address : ShortAddress(address));
	if (address.empty())
		ShowBookmarks();
	else
		ShowPage(Page::Web);
	if (!keyboard)
		return;
	if (!address.empty() && Now().browser != nullptr)
		Now().browser->Focus();
	else if (address.empty() && m_Toolbar)
		FocusField(m_AddressField);
	else
		ReturnKeyboard();
}

void MiniWindow::CloseTab(int index)
{
	if (index < 0 || index >= Tabs())
		return;
	const bool keyboard = HasKeyboard();
	const bool front = index == m_Tab;
	if (Tabs() == 1)
	{
		// The window stays, with its bookmarks.
		m_Tabs.push_back(std::make_unique<Tab>(*this));
		m_Tabs.back()->zoom = Now().zoom;
	}

	// Closed at the end, when the window no longer knows of it: other threads get their
	// answers while it waits for the browser.
	const std::unique_ptr<Tab> closed = std::move(m_Tabs[index]);
	m_Tabs.erase(m_Tabs.begin() + index);
	if (index < m_Tab)
		--m_Tab;
	m_Tab = std::min(m_Tab, Tabs() - 1);
	m_Hover = Hit();
	if (front)
		ShowCurrentTab(keyboard);
	Arrange();
	Redraw();
	Changed();
}

void MiniWindow::CloseOtherTabs(int index)
{
	const Tab* const kept = m_Tabs[index].get();
	ShowTab(index);
	for (int i = Tabs() - 1; i >= 0; --i)
		if (i < Tabs() && m_Tabs[i].get() != kept)
			CloseTab(i);
}

void MiniWindow::MoveTab(int index, int step)
{
	const int other = index + step;
	if (other < 0 || other >= Tabs())
		return;
	std::swap(m_Tabs[index], m_Tabs[other]);
	m_Tab = m_Tab == index ? other : m_Tab == other ? index : m_Tab;
	Redraw();
	Changed();
}

void MiniWindow::PressedTabKey(TabKey key)
{
	switch (key)
	{
	case TabKey::New:
		OpenTab(std::wstring());
		break;
	case TabKey::Close:
		CloseTab(m_Tab);
		break;
	case TabKey::Next:
		ShowTab((m_Tab + 1) % Tabs());
		break;
	case TabKey::Previous:
		ShowTab((m_Tab + Tabs() - 1) % Tabs());
		break;
	}
}

// ---- pages -----
// ---- pages -----------------------------------------------------------------------------

void MiniWindow::ShowPage(Page page)
{
	const bool resize = (page == Page::Editor) != (m_Page == Page::Editor);
	if (page != m_Page && m_Page == Page::Editor)
		ReturnKeyboard();
	m_Page = page;
	m_Wanted = nullptr;
	if (page == Page::Web)
		m_Picker.Set(L"Opening " + HostOf(Now().address) + L"...", L"", std::vector<PickerRow>());
	if (resize)
		Place();
	else
		Arrange();
	Redraw();
}

void MiniWindow::ShowBookmarks()
{
	Bookmarks& bookmarks = m_Host.GetBookmarks();
	bookmarks.Refresh();
	m_Rows = bookmarks.Items();

	std::vector<PickerRow> rows;
	for (std::size_t i = 0; i < m_Rows.size(); ++i)
	{
		PickerRow row;
		row.id = static_cast<int>(i);
		row.text = m_Rows[i].name;
		row.note = m_Rows[i].command.empty() ? HostOf(m_Rows[i].address) : m_Rows[i].command;
		rows.push_back(row);
	}
	if (!Now().address.empty() && bookmarks.FindAddress(Now().address) == nullptr)
		rows.push_back(Action(kRowBookmarkPage, L"Bookmark " + PageName() + L"..."));
	rows.push_back(Action(kRowNewBookmark, L"New bookmark..."));
	rows.push_back(Action(kRowBrowse, L"Open a PDF or web page from a file..."));
	m_Picker.Set(L"Bookmarks", m_Rows.empty() ? L"There are none yet"
		: L"Right click one to change it or its command", rows);
	ShowPage(Page::Bookmarks);
}

// The menu button leads to the bookmarks, and back to the page when the user thinks better
// of it.
void MiniWindow::ToggleBookmarks()
{
	const bool web = m_Page == Page::Web;
	if (m_Collapsed)
	{
		SetCollapsed(false);
		if (!web)
			return;
	}
	if (web || Now().address.empty() || m_Page == Page::Failed)
		ShowBookmarks();
	else
		ShowPage(Page::Web);
}

// The list or the star may be out of date, here or in another window.
void MiniWindow::BookmarksChanged()
{
	if (m_Page == Page::Bookmarks)
		ShowBookmarks();
	Redraw();
}

void MiniWindow::BrowseFile()
{
	// Another mini window or EuroScope itself has a dialog open. Two at once would unlock
	// EuroScope's window when the second one closes.
	if (!IsWindowEnabled(m_Owner))
		return;

	wchar_t path[2048] = L"";
	OPENFILENAMEW dialog = {};
	dialog.lStructSize = sizeof(dialog);
	dialog.hwndOwner = m_Owner;
	dialog.lpstrFilter = L"PDFs, web pages and pictures\0*.pdf;*.htm;*.html;*.png;*.jpg;*.jpeg;*.gif;*.svg;*.webp;*.txt\0All files\0*.*\0";
	dialog.lpstrFile = path;
	dialog.nMaxFile = ARRAYSIZE(path);
	dialog.lpstrTitle = L"Choose a file for the mini window";
	// Without OFN_NOCHANGEDIR the dialog would move EuroScope's working folder.
	dialog.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR | OFN_EXPLORER;
	++m_Busy;
	BOOL chosen = FALSE;
	RunInApartment([&] { chosen = GetOpenFileNameW(&dialog); });
	--m_Busy;
	if (chosen)
		Open(ToAddress(path));
}

void MiniWindow::Pick(int id)
{
	switch (id)
	{
	case kRowBookmarkPage:
		BookmarkPage();
		break;
	case kRowNewBookmark:
		ShowEditor(Bookmark(), false);
		break;
	case kRowBrowse:
		BrowseFile();
		break;
	case kRowSave:
		SaveEditor();
		break;
	case kRowRemove:
		RemoveBookmark(Bookmark(m_Edited));
		break;
	case kRowCancel:
		LeaveEditor();
		break;
	case kRowRetry:
		ShowPage(Page::Web);
		break;
	case kRowGetRuntime:
		RunInApartment([&] { ShellExecuteW(NULL, L"open", kRuntimePage, NULL, NULL, SW_SHOWNORMAL); });
		break;
	case kRowBookmarks:
		ShowBookmarks();
		break;
	default:
		if (m_Page == Page::Bookmarks && id >= 0 && id < static_cast<int>(m_Rows.size()))
			Open(WithText(m_Rows[id].address, L""));
		break;
	}
}

// ---- editing a bookmark ----------------------------------------------------------------

// The star and Ctrl + D: a new bookmark for the page, or the one it already has.
void MiniWindow::BookmarkPage()
{
	if (Now().address.empty())
		return;
	const Bookmark* known = m_Host.GetBookmarks().FindAddress(Now().address);
	if (known != nullptr)
	{
		ShowEditor(Bookmark(*known), true);
		return;
	}
	Bookmark bookmark;
	bookmark.name = PageName();
	bookmark.address = Now().address;
	ShowEditor(bookmark, false);
}

void MiniWindow::ShowEditor(const Bookmark& bookmark, bool exists)
{
	if (m_Collapsed)
		SetCollapsed(false);
	if (m_Page != Page::Editor)
		m_BeforeEditor = m_Page;
	m_Edited = bookmark;
	m_EditedExists = exists;
	m_Fields[0].SetText(bookmark.name);
	m_Fields[1].SetText(bookmark.address);
	m_Fields[2].SetText(bookmark.command);

	std::vector<PickerRow> rows;
	rows.push_back(Action(kRowSave, L"Save"));
	if (exists)
		rows.push_back(Action(kRowRemove, L"Remove this bookmark"));
	rows.push_back(Action(kRowCancel, L"Cancel"));
	m_Picker.Set(exists ? L"Edit bookmark" : L"New bookmark",
		L"Typing the command in EuroScope opens the page. %s in the address is replaced by what you type after the command.",
		rows, 3 * kFieldStep);
	ShowPage(Page::Editor);

	// What is most likely to be typed next.
	FocusField(m_Fields[bookmark.address.empty() ? 0 : 2]);
}

void MiniWindow::EditorNote(const std::wstring& text)
{
	m_Picker.SetText(text);
	Arrange();
	Redraw();
}

void MiniWindow::SaveEditor()
{
	Bookmark bookmark;
	bookmark.name = m_Fields[0].Text();
	bookmark.address = m_Fields[1].Text();
	bookmark.command = m_Fields[2].Text();
	Bookmarks& bookmarks = m_Host.GetBookmarks();
	const std::wstring wrong = m_EditedExists ? bookmarks.Replace(m_Edited, bookmark) : bookmarks.Add(bookmark);
	if (!wrong.empty())
	{
		EditorNote(wrong);
		return;
	}
	LeaveEditor();
	m_Host.BookmarksChanged();
}

void MiniWindow::LeaveEditor()
{
	if (m_BeforeEditor == Page::Web && !Now().address.empty())
		ShowPage(Page::Web);
	else
		ShowBookmarks();
}

void MiniWindow::RemoveBookmark(const Bookmark& bookmark)
{
	const std::wstring wrong = m_Host.GetBookmarks().Remove(bookmark);
	if (!wrong.empty())
		m_Host.Tell(wrong);
	if (m_Page == Page::Editor)
		LeaveEditor();
	m_Host.BookmarksChanged();
}

// ---- browsing --------------------------------------------------------------------------

void MiniWindow::Navigate(const std::wstring& address)
{
	Now().address = address;
	Now().title.clear();
	Now().scroll.clear();
	const bool running = Now().browser != nullptr;
	ShowPage(Page::Web);	// may start the browser, which then goes there by itself
	if (running)
		Now().browser->Navigate(address);
	ShowAddress();
}

void MiniWindow::Open(const std::wstring& address)
{
	if (address.empty())
		return;
	m_Shown = true;
	m_Collapsed = false;
	Navigate(address);
	Place();
	Raise();
	Redraw();
	Changed();
}

void MiniWindow::Reload()
{
	if (Now().address.empty())
	{
		ShowBookmarks();
		return;
	}
	const bool running = Now().browser != nullptr;
	ShowPage(Page::Web);
	if (running)
		Now().browser->Reload();
}

void MiniWindow::SetZoom(double zoom)
{
	if (Now().browser != nullptr)
		Now().browser->SetZoom(zoom);	// which reports it back, unless it is for a PDF
	else
		Now().zoom = zoom;
	Changed();
}

void MiniWindow::OpenTyped()
{
	const std::wstring address = ToAddress(m_AddressField.Text());
	if (address.empty())
		return;
	Navigate(address);
	Changed();
	ReturnKeyboard();
	ShowAddress();
}

void MiniWindow::FocusAddress()
{
	if (!m_Toolbar)
	{
		m_Toolbar = true;
		Arrange();
		Redraw();
		Changed();
	}
	FocusField(m_AddressField);
}

void MiniWindow::FocusField(TextField& field)
{
	m_Wanted = &field;
	field.Focus();
}

// The whole address to edit, a short one to read.
void MiniWindow::ShowAddress()
{
	if (!m_AddressField.HasFocus())
		m_AddressField.SetText(ShortAddress(Now().address));
}

void MiniWindow::FieldKey(WPARAM key, HWND field)
{
	if (field == m_AddressField.Window())
	{
		if (key >= TextField::NewTab)
			PressedTabKey(key == TextField::NewTab ? TabKey::New : key == TextField::CloseTab ? TabKey::Close
				: key == TextField::NextTab ? TabKey::Next : TabKey::Previous);
		if (key == TextField::Enter)
			OpenTyped();
		else if (key == TextField::Escape)
			ReturnKeyboard();
		return;
	}
	if (m_Page != Page::Editor || key >= TextField::NewTab)
		return;
	if (key == TextField::Enter)
		SaveEditor();
	else if (key == TextField::Escape)
		LeaveEditor();
	else
		for (int i = 0; i < 3; ++i)
			if (field == m_Fields[i].Window())
			{
				FocusField(m_Fields[(i + (key == TextField::Next ? 1 : 2)) % 3]);
				break;
			}
}

void MiniWindow::PageChanged(Tab& tab)
{
	const std::wstring address = tab.browser->Address();
	const std::wstring title = Trim(tab.browser->Title());
	const double zoom = tab.browser->Zoom();
	const bool named = !title.empty() && title != L"about:blank" && title != tab.title;
	const bool changed = (!address.empty() && address != tab.address) || zoom != tab.zoom || named || tab.browser->Scroll() != tab.scroll;
	if (!address.empty())
		tab.address = address;
	if (named)
		tab.title = title;
	tab.zoom = zoom;
	tab.scroll = tab.browser->Scroll();
	if (&tab == &Now())
		ShowAddress();
	Redraw();
	if (changed)
		Changed();
}

void MiniWindow::BrowserFailed(Tab& tab, const std::wstring& reason, bool notInstalled)
{
	const Tab* const failed = &tab;
	Later([this, failed, reason, notInstalled]
	{
		const int index = IndexOf(failed);
		if (index < 0)
			return;
		m_Tabs[index]->browser.reset();
		if (index != m_Tab || m_Page != Page::Web)
			return;		// it starts again when the user goes back to it
		std::vector<PickerRow> rows;
		if (notInstalled)
			rows.push_back(Action(kRowGetRuntime, L"Get it from Microsoft..."));
		rows.push_back(Action(kRowRetry, L"Try again"));
		rows.push_back(Action(kRowBookmarks, L"< Bookmarks"));
		ShowPage(Page::Failed);
		m_Picker.Set(L"Could not show " + HostOf(Now().address), reason, rows);
		Redraw();
	});
}

void MiniWindow::WantsWindow(const std::wstring& address)
{
	Later([this, address] { m_Host.NewWindow(*this, address); });
}

// A link, which goes next to the tab it is in.
void MiniWindow::WantsTab(const Tab& from, const std::wstring& address, bool front)
{
	const Tab* const source = &from;
	Later([this, source, address, front]
	{
		const int index = IndexOf(source) + 1;
		Tab* const tab = AddTab(index > 0 ? index : Tabs(), address);
		if (tab == nullptr)
			return;
		if (front)
		{
			ShowTab(IndexOf(tab));
			return;
		}
		StartBrowser(*tab, false);	// loads while the user goes on reading
		Arrange();
		Redraw();
		Changed();
	});
}

void MiniWindow::WantsBookmark(const std::wstring& address, const std::wstring& name)
{
	Later([this, address, name]
	{
		if (address.empty())
		{
			BookmarkPage();
			return;
		}
		const Bookmark* known = m_Host.GetBookmarks().FindAddress(address);
		Bookmark bookmark;
		bookmark.name = name.empty() ? ShortAddress(address) : name;
		bookmark.address = address;
		ShowEditor(known != nullptr ? Bookmark(*known) : bookmark, known != nullptr);
	});
}

void MiniWindow::Changed()
{
	m_Host.SettingsChanged();
}

// ---- messages --------------------------------------------------------------------------

LRESULT CALLBACK MiniWindow::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	MiniWindow* self = reinterpret_cast<MiniWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
	if (message == WM_NCCREATE)
	{
		self = static_cast<MiniWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
		self->m_Window = window;
		SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
	}
	if (self == NULL)
		return DefWindowProcW(window, message, wParam, lParam);
	if (message == WM_NCDESTROY)
	{
		SetWindowLongPtrW(window, GWLP_USERDATA, 0);
		self->m_Window = NULL;
		return DefWindowProcW(window, message, wParam, lParam);
	}
	return self->Handle(message, wParam, lParam);
}

LRESULT MiniWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam)
{
	const POINT point = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
	switch (message)
	{
	case WM_PAINT:
	{
		PAINTSTRUCT paint;
		const HDC dc = BeginPaint(m_Window, &paint);
		Paint(dc);
		EndPaint(m_Window, &paint);
		return 0;
	}
	case WM_PRINTCLIENT:
		Paint(reinterpret_cast<HDC>(wParam));
		return 0;
	case WM_ERASEBKGND:
		return 1;
	case WM_SIZE:
		Redraw();
		return 0;
	case WM_MOVE:
		if (Now().browser != nullptr)
			Now().browser->Moved();
		return 0;
	case WM_DESTROY:
		// EuroScope's own window takes this one with it, possibly before the plugin goes.
		for (const auto& tab : m_Tabs)
			tab->browser.reset();
		return 0;

	case WM_CTLCOLOREDIT:
		SetTextColor(reinterpret_cast<HDC>(wParam), kThemeText);
		SetBkColor(reinterpret_cast<HDC>(wParam), kThemePage);
		SetDCBrushColor(reinterpret_cast<HDC>(wParam), kThemePage);
		return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
	case WM_COMMAND:
		if (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS)
		{
			if (reinterpret_cast<HWND>(lParam) == m_AddressField.Window())
				m_AddressField.SetText(HIWORD(wParam) == EN_SETFOCUS ? Now().address : ShortAddress(Now().address));
			Redraw();
		}
		return 0;
	case TextField::kMessageField:
		FieldKey(wParam, reinterpret_cast<HWND>(lParam));
		return 0;

	case WM_ACTIVATE:
		// Without what Windows does by default, which is to move the keyboard to this window
		// and so away from the field or page that was clicked.
		m_Keyboard = LOWORD(wParam) != WA_INACTIVE;
		if (m_Keyboard)
			Raise();
		Redraw();
		return 0;
	case WM_SETFOCUS:
		// A page that is hidden or closed leaves the keyboard here, and may do so just after
		// it was given to a field. This window itself has no use for it.
		if (m_Page == Page::Web && Now().browser != nullptr)
			Now().browser->Focus();
		else
			Later([this]
			{
				if (GetFocus() != m_Window)
					return;
				if (m_Wanted != nullptr)
					m_Wanted->Focus();
				else
					ReturnKeyboard();
			});
		return 0;
	case WM_PARENTNOTIFY:
		if (LOWORD(wParam) == WM_LBUTTONDOWN || LOWORD(wParam) == WM_RBUTTONDOWN || LOWORD(wParam) == WM_MBUTTONDOWN)
			Raise();
		return 0;
	case WM_MOUSEACTIVATE:
	{
		// Clicking here should bring EuroScope forward like a click anywhere else in it,
		// but the keyboard stays where it is unless the click is for something that needs it.
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		if (process != GetCurrentProcessId())
			SetForegroundWindow(m_Owner);
		return MA_NOACTIVATE;
	}
	case WM_SETCURSOR:
	{
		if (LOWORD(lParam) != HTCLIENT || reinterpret_cast<HWND>(wParam) != m_Window)
			break;
		POINT cursor;
		GetCursorPos(&cursor);
		ScreenToClient(m_Window, &cursor);
		SetCursorFor(HitTest(cursor));
		return TRUE;
	}
	case WM_LBUTTONDOWN:
		Press(point, true);
		return 0;
	case WM_RBUTTONDOWN:
		Press(point, false);
		return 0;
	case WM_LBUTTONDBLCLK:
		if (HitTest(point).part == Part::Bar)
			SetCollapsed(!m_Collapsed);
		else
			Press(point, true);
		return 0;
	case WM_RBUTTONDBLCLK:
		Press(point, false);
		return 0;
	case WM_MBUTTONUP:
	{
		// As in any browser: closes a tab, and opens a bookmark in one.
		const Hit hit = HitTest(point);
		int id = 0;
		if (hit.tab >= 0)
			CloseTab(hit.tab);
		else if (hit.part == Part::Body && m_Page == Page::Bookmarks && m_Picker.Pick(point.x, point.y, id)
			&& id >= 0 && id < static_cast<int>(m_Rows.size()))
			OpenTab(WithText(m_Rows[id].address, L""));
		return 0;
	}
	case WM_MOUSEMOVE:
		Move(point);
		return 0;
	case WM_LBUTTONUP:
		Release(point, true);
		return 0;
	case WM_RBUTTONUP:
		Release(point, false);
		return 0;
	case WM_CAPTURECHANGED:
		EndDrag();
		return 0;
	case WM_MOUSELEAVE:
		m_Hover = Hit();
		m_Picker.Leave();
		Redraw();
		return 0;
	case WM_MOUSEWHEEL:
		Wheel(point, GET_WHEEL_DELTA_WPARAM(wParam));
		return 0;

	case kMessageLater:
	{
		std::vector<std::function<void()>> actions;
		actions.swap(m_Later);
		for (const std::function<void()>& action : actions)
			action();
		return 0;
	}
	case WM_CLOSE:
		Show(false);
		return 0;
	default:
		break;
	}
	return DefWindowProcW(m_Window, message, wParam, lParam);
}

} // namespace ESWebView
