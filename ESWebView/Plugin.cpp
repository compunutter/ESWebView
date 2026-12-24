#include "Plugin.hpp"

#include "Address.hpp"
#include "Layout.hpp"
#include "Text.hpp"

#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

using namespace ESWebView;

namespace
{

// Keeps a stuck key from opening windows without end. Each one is a browser tab.
const std::size_t kMostWindows = 20;

// EuroScope reads its settings back in lines of limited length.
const std::size_t kLongestAddress = 1000;
const std::size_t kLongestTitle = 100;

struct Search
{
	HWND window;
};

BOOL CALLBACK VisitWindow(HWND window, LPARAM parameter)
{
	char title[64] = "";
	GetWindowTextA(window, title, sizeof(title));
	if (GetWindow(window, GW_OWNER) != NULL || !IsWindowVisible(window) || std::string(title).compare(0, 11, "EuroScope v") != 0)
		return TRUE;
	reinterpret_cast<Search*>(parameter)->window = window;
	return FALSE;
}

HWND FindMainWindow()
{
	Search search = { NULL };
	EnumThreadWindows(GetCurrentThreadId(), &VisitWindow, reinterpret_cast<LPARAM>(&search));
	return search.window;
}

// Not with the settings of a profile, because the bookmarks are for all of them.
std::wstring DataPath(const wchar_t* name)
{
	wchar_t folder[MAX_PATH] = L"";
	SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, SHGFP_TYPE_CURRENT, folder);
	return std::wstring(folder) + L"\\ESWebView\\" + name;
}

// Settings are stored in lines of fields that EuroScope separates with colons.
std::string Stored(std::wstring text)
{
	for (std::size_t at = 0; (at = text.find(L'|', at)) != std::wstring::npos; at += 3)
		text.replace(at, 1, L"%7C");
	std::replace(text.begin(), text.end(), L':', L'|');
	return ToUtf8(text);
}

std::wstring Restored(const std::string& text)
{
	std::wstring result = FromUtf8(text);
	std::replace(result.begin(), result.end(), L'|', L':');
	return result;
}

// Text that is no address gets its bars back too.
std::wstring RestoredText(const std::string& text)
{
	std::wstring result = Restored(text);
	for (std::size_t at = 0; (at = result.find(L"%7C", at)) != std::wstring::npos; ++at)
		result.replace(at, 3, L"|");
	return result;
}

std::string Variable(int number, const char* name)
{
	return "Window" + std::to_string(number) + name;
}

// The first tab has no number of its own. Its settings are from before there were tabs.
std::string Variable(int number, std::size_t tab, const char* name)
{
	return "Window" + std::to_string(number) + (tab == 0 ? "" : "Tab" + std::to_string(tab + 1)) + name;
}

} // namespace

CESWebViewPlugin::CESWebViewPlugin()
	: EuroScopePlugIn::CPlugIn(
		EuroScopePlugIn::COMPATIBILITY_CODE,
		"ESWebView",
		"1.2.0",
		"George Complin",
		"Copyright (C) 2026 George Complin")
	, m_Bookmarks(DataPath(L"bookmarks.txt"))
	, m_Sessions(DataPath(L"sessions.txt"))
{
}

CESWebViewPlugin::~CESWebViewPlugin()
{
	SaveSession();
	m_Removed.clear();
	m_Windows.clear();
	Browser::Shutdown();
}

// EuroScope loads plugins before its window is up, so the mini windows wait for it.
bool CESWebViewPlugin::HaveWindows()
{
	if (!m_Windows.empty())
		return true;
	m_Owner = FindMainWindow();
	if (m_Owner == NULL)
		return false;
	m_Values = m_Sessions.Begin(ProfileKey());
	for (const int number : LoadNumbers())
		m_Windows.push_back(std::make_unique<MiniWindow>(number, m_Owner, LoadSettings(number), *this));
	RedrawAll();
	return true;
}

std::vector<MiniWindow*> CESWebViewPlugin::Windows()
{
	std::vector<MiniWindow*> windows;
	for (const auto& window : m_Windows)
		windows.push_back(window.get());
	return windows;
}

RECT CESWebViewPlugin::PlaceFor(const RECT& wanted, const std::vector<RECT>& taken) const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Owner, &client);
	return FreePlace(wanted, taken, client);
}

void CESWebViewPlugin::NewWindow(const MiniWindow& beside, const std::wstring& address)
{
	if (m_Windows.size() >= kMostWindows)
	{
		Tell(L"No more than " + std::to_wstring(kMostWindows) + L" web windows can be open");
		return;
	}

	// The lowest number that is free. The others keep theirs, because commands use them.
	int number = 1;
	auto position = m_Windows.begin();
	for (; position != m_Windows.end() && (*position)->Number() == number; ++position)
		++number;

	std::vector<RECT> taken;
	for (const auto& window : m_Windows)
		taken.push_back(window->Settings().place);
	const WindowSettings source = beside.Settings();
	WindowSettings settings;
	settings.place = PlaceFor(source.place, taken);
	settings.toolbar = source.toolbar;
	settings.tabs.push_back({ address, std::wstring(), beside.Zoom(), std::wstring() });
	const auto made = m_Windows.insert(position, std::make_unique<MiniWindow>(number, m_Owner, settings, *this));
	Used(**made);
	SettingsChanged();
	RedrawAll();
}

void CESWebViewPlugin::RemoveWindow(MiniWindow& window)
{
	if (m_Windows.size() == 1)
	{
		Tell(L"The last web window can be hidden but not removed");
		return;
	}
	const auto found = std::find_if(m_Windows.begin(), m_Windows.end(),
		[&](const std::unique_ptr<MiniWindow>& other) { return other.get() == &window; });
	if (found == m_Windows.end())
		return;
	m_Removed.push_back(std::move(*found));
	m_Windows.erase(found);
	window.Show(false);
	SettingsChanged();
	RedrawAll();
}

void CESWebViewPlugin::Used(const MiniWindow& window)
{
	m_Used = window.Number();
}

Bookmarks& CESWebViewPlugin::GetBookmarks()
{
	return m_Bookmarks;
}

void CESWebViewPlugin::BookmarksChanged()
{
	for (const auto& window : m_Windows)
		window->BookmarksChanged();
}

// The number in the title bar comes and goes with the second window.
void CESWebViewPlugin::RedrawAll()
{
	for (const auto& window : m_Windows)
		window->Redraw();
}

void CESWebViewPlugin::OnTimer(int Counter)
{
	(void)Counter;
	m_Removed.erase(std::remove_if(m_Removed.begin(), m_Removed.end(),
		[](const std::unique_ptr<MiniWindow>& window) { return !window->IsBusy(); }), m_Removed.end());
	HaveWindows();
	SaveSession();

	// Another EuroScope or a text editor may have changed them.
	if (m_Bookmarks.Refresh())
		BookmarksChanged();
}

// ---- commands --------------------------------------------------------------------------

// EuroScope asks this about every command that is not one of its own.
bool CESWebViewPlugin::OnCompileCommand(const char* sCommandLine)
{
	std::wstring line = FromAnsi(sCommandLine == NULL ? "" : sCommandLine);
	WindowCommand command;
	const bool own = ParseCommand(line, command);
	Bookmark bookmark;
	if (!own)
	{
		m_Bookmarks.Refresh();
		const std::wstring word = TakeWord(line);
		const Bookmark* found = !word.empty() && word[0] == L'.' ? m_Bookmarks.FindCommand(word) : nullptr;
		if (found == nullptr)
			return false;
		bookmark = *found;
	}

	if (!HaveWindows())
		Tell(L"EuroScope's main window was not found");
	else if (!own)
		RunBookmark(bookmark, line);
	else if (command.action == WindowCommand::Action::Unknown)
		Tell(L"Usage: .webview, or with on, off, reset, reload, zoom 80, open docs.vatsim.uk, tab docs.vatsim.uk, tab 2, bookmark .vukdocs, unbookmark .vukdocs, "
			L"bookmarks, new, list. For one window .webview 2, or with name Charts, remove, or any of these but the last four");
	else if (command.number == 0)
		Run(command);
	else if (MiniWindow* window = Find(command.number))
		Run(command, *window);
	return true;
}

MiniWindow* CESWebViewPlugin::Find(int number)
{
	for (const auto& window : m_Windows)
		if (window->Number() == (number == 0 ? m_Used : number))
			return window.get();
	if (number == 0)
		return m_Windows.front().get();
	Tell(L"There is no web window " + std::to_wstring(number));
	return nullptr;
}

// Without a number.
void CESWebViewPlugin::Run(const WindowCommand& command)
{
	typedef WindowCommand::Action Action;
	const bool shown = std::any_of(m_Windows.begin(), m_Windows.end(),
		[](const std::unique_ptr<MiniWindow>& window) { return window->IsShown(); });
	std::vector<RECT> taken;

	switch (command.action)
	{
	case Action::Toggle:
	case Action::Show:
	case Action::Hide:
		for (const auto& window : m_Windows)
			window->Show(command.action == Action::Toggle ? !shown : command.action == Action::Show);
		break;
	case Action::Reset:
		for (const auto& window : m_Windows)
		{
			taken.push_back(PlaceFor(WindowSettings().place, taken));
			window->Reset(taken.back());
		}
		break;
	case Action::Reload:
	case Action::Zoom:
		for (const auto& window : m_Windows)
			Run(command, *window);
		break;
	case Action::New:
		NewWindow(*m_Windows.back(), ToAddress(command.text));
		break;
	case Action::List:
		for (const auto& window : m_Windows)
			Tell(std::to_wstring(window->Number()) + L"   " + window->Title()
				+ (window->Tabs() == 1 ? L"" : L"   (tab " + std::to_wstring(window->CurrentTab() + 1) + L" of " + std::to_wstring(window->Tabs()) + L")") + (window->IsShown() ? L"" : L"   (hidden)"));
		break;
	case Action::Open:
	case Action::Tab:
	case Action::Bookmark:
		Run(command, *Find(0));
		break;
	case Action::Bookmarks:
		m_Bookmarks.Refresh();
		if (m_Bookmarks.Items().empty())
			Tell(L"There are no bookmarks yet");
		for (const Bookmark& bookmark : m_Bookmarks.Items())
			Tell((bookmark.command.empty() ? L"(no command)" : bookmark.command) + L"   " + bookmark.name + L"   " + bookmark.address);
		break;
	case Action::Unbookmark:
		RemoveBookmark(command.text);
		break;
	default:
		break;
	}
}

void CESWebViewPlugin::Run(const WindowCommand& command, MiniWindow& window)
{
	typedef WindowCommand::Action Action;
	std::vector<RECT> taken;

	switch (command.action)
	{
	case Action::Toggle:
		window.Show(!window.IsShown());
		break;
	case Action::Show:
	case Action::Hide:
		window.Show(command.action == Action::Show);
		break;
	case Action::Reset:
		for (const auto& other : m_Windows)
			if (other.get() != &window)
				taken.push_back(other->Settings().place);
		window.Reset(PlaceFor(WindowSettings().place, taken));
		break;
	case Action::Reload:
		window.Reload();
		break;
	case Action::Zoom:
		window.SetZoom(command.text.empty() ? 1.0 : std::wcstol(command.text.c_str(), NULL, 10) / 100.0);
		break;
	case Action::Open:
		window.Open(ToAddress(command.text));
		break;
	case Action::Tab:
		RunTab(command.text, window);
		break;
	case Action::Bookmark:
		AddBookmark(ParseBookmark(command.text), window);
		break;
	case Action::Name:
		window.Rename(command.text);
		break;
	case Action::Remove:
		RemoveWindow(window);
		break;
	default:
		break;
	}
}

// ".webview tab 2" goes to a tab that is there. Anything else is for a new one.
void CESWebViewPlugin::RunTab(const std::wstring& text, MiniWindow& window)
{
	const bool number = !text.empty() && text.size() <= 3 && text.find_first_not_of(L"0123456789") == std::wstring::npos;
	if (!number)
	{
		window.OpenTab(ToAddress(text));
		return;
	}
	const int index = std::wcstol(text.c_str(), NULL, 10) - 1;
	if (index < 0 || index >= window.Tabs())
	{
		Tell(L"There is no tab " + text + L" in web window " + std::to_wstring(window.Number()));
		return;
	}
	window.Show(true);
	window.ShowTab(index);
}

// ".vukdocs", ".vukdocs 2", ".vukdocs tab", ".vukdocs 2 tab" or ".vukdocs new". With %s in the address, the text goes there.
void CESWebViewPlugin::RunBookmark(const Bookmark& bookmark, const std::wstring& text)
{
	Target target;
	const bool takes = TakesText(bookmark.address);
	if (!takes && !ParseTarget(text, target))
	{
		Tell(L"Usage: " + bookmark.command + L", or with a window number, tab or new");
		return;
	}
	const std::wstring address = WithText(bookmark.address, takes ? text : L"");
	if (target.window)
		NewWindow(*Find(0), address);
	else if (MiniWindow* window = Find(target.number))
	{
		if (target.tab)
			window->OpenTab(address);
		else
			window->Open(address);
	}
}

void CESWebViewPlugin::AddBookmark(const BookmarkRequest& request, const MiniWindow& window)
{
	const std::wstring address = !request.address.empty() ? ToAddress(request.address) : window.Address();
	if (address.empty())
	{
		Tell(L"There is no page open to bookmark. Give an address, as in .webview bookmark .vukdocs docs.vatsim.uk");
		return;
	}

	// A command in use gets its new address. A page that has a bookmark gets the command.
	m_Bookmarks.Refresh();
	const Bookmark* known = m_Bookmarks.FindCommand(request.command);
	const bool sameCommand = known != nullptr;
	if (known == nullptr)
		known = m_Bookmarks.FindAddress(address);
	Bookmark bookmark;
	bookmark.command = request.command;
	bookmark.address = address;
	bookmark.name = !request.name.empty() ? request.name
		: known != nullptr && (!sameCommand || SameAddress(known->address, address)) ? known->name
		: request.address.empty() ? window.PageName() : std::wstring();
	const std::wstring wrong = known != nullptr ? m_Bookmarks.Replace(*known, bookmark) : m_Bookmarks.Add(bookmark);
	if (!wrong.empty())
	{
		Tell(wrong);
		return;
	}
	const Bookmark* saved = m_Bookmarks.FindCommand(request.command);
	if (saved != nullptr)
		Tell(saved->command + L" now opens " + saved->name + L"   " + saved->address);
	BookmarksChanged();
}

void CESWebViewPlugin::RemoveBookmark(const std::wstring& command)
{
	m_Bookmarks.Refresh();
	const Bookmark* found = m_Bookmarks.FindCommand(command);
	if (found == nullptr)
	{
		Tell(L"No bookmark has the command " + Bookmarks::ToCommand(command));
		return;
	}
	const std::wstring name = found->name;
	const std::wstring wrong = m_Bookmarks.Remove(*found);
	Tell(!wrong.empty() ? wrong : L"Bookmark " + name + L" removed");
	BookmarksChanged();
}

void CESWebViewPlugin::Tell(const std::wstring& message)
{
	DisplayUserMessage("ESWebView", "ESWebView", ToAnsi(message).c_str(), true, true, false, false, false);
}

// ---- settings --------------------------------------------------------------------------

void CESWebViewPlugin::SettingsChanged()
{
	std::string numbers;
	m_Values.clear();
	m_Unsaved = true;
	for (const auto& window : m_Windows)
	{
		numbers += (numbers.empty() ? "" : ",") + std::to_string(window->Number());
		SaveSettings(window->Number(), window->Settings());
	}
	SaveValue("Windows", "Web windows", numbers);
}

// Once a second at most, as scrolling changes them all the time.
void CESWebViewPlugin::SaveSession()
{
	if (m_Unsaved)
		m_Sessions.Save(ProfileKey(), m_Values);
	m_Unsaved = false;
}

// Tells the settings of one profile from those of others, and from earlier ones of its own.
std::string CESWebViewPlugin::ProfileKey()
{
	std::string all = ProfileValue("Windows");
	for (const std::wstring& field : Split(FromUtf8(all), L','))
	{
		const int number = std::wcstol(field.c_str(), NULL, 10);
		for (const char* name : { "Place", "Show", "Name", "Tabs" })
			all += "\n" + ProfileValue(Variable(number, name));
		const std::size_t tabs = std::max(1, std::min(std::atoi(ProfileValue(Variable(number, "Tabs")).c_str()), 100));
		for (std::size_t i = 0; i < tabs; ++i)
			for (const char* name : { "Zoom", "Page", "Title" })
				all += "\n" + ProfileValue(Variable(number, i, name));
	}
	return Sessions::Key(all);
}

std::string CESWebViewPlugin::LoadValue(const std::string& variable)
{
	if (m_Values.empty())
		return ProfileValue(variable);
	const auto found = m_Values.find(variable);
	return found == m_Values.end() ? std::string() : found->second;
}

std::string CESWebViewPlugin::ProfileValue(const std::string& variable)
{
	const char* value = GetDataFromSettings(variable.c_str());
	return value == NULL ? std::string() : std::string(value);
}

void CESWebViewPlugin::SaveValue(const std::string& variable, const std::string& description, const std::string& value)
{
	m_Values[variable] = value;

	// Saving marks EuroScope's settings as changed, so only do it when they are.
	if (ProfileValue(variable) != value)
		SaveDataToSettings(variable.c_str(), description.c_str(), value.c_str());
}

void CESWebViewPlugin::SaveSettings(int number, const WindowSettings& settings)
{
	const std::string window = "Web window " + std::to_string(number);
	char buffer[128];
	const RECT& place = settings.place;
	snprintf(buffer, sizeof(buffer), "%ld,%ld,%ld,%ld", place.left, place.top, place.right - place.left, place.bottom - place.top);
	SaveValue(Variable(number, "Place"), window + " position and size", buffer);
	snprintf(buffer, sizeof(buffer), "%d,%d,%d", settings.shown, settings.collapsed, settings.toolbar);
	SaveValue(Variable(number, "Show"), window + " shown, collapsed, address bar", buffer);
	SaveValue(Variable(number, "Name"), window + " name", Stored(settings.name));
	snprintf(buffer, sizeof(buffer), "%u,%d", static_cast<unsigned>(settings.tabs.size()), settings.tab + 1);
	SaveValue(Variable(number, "Tabs"), window + " tabs, the one in front", buffer);
	for (std::size_t i = 0; i < settings.tabs.size(); ++i)
	{
		const TabSettings& tab = settings.tabs[i];
		const std::string which = window + " tab " + std::to_string(i + 1);
		snprintf(buffer, sizeof(buffer), "%.3f", tab.zoom);
		SaveValue(Variable(number, i, "Zoom"), which + " zoom", buffer);
		SaveValue(Variable(number, i, "Page"), which + " page", tab.address.size() > kLongestAddress ? std::string() : Stored(tab.address));
		SaveValue(Variable(number, i, "Title"), which + " title", Stored(Trim(tab.title.substr(0, kLongestTitle))));

		// Not with the profile, or EuroScope would ask about saving it after every scroll.
		m_Values[Variable(number, i, "Scroll")] = ToUtf8(tab.scroll);
	}
}

// Which windows there are. Those of a removed window stay in the file, unused, until a new
// one takes the number.
std::vector<int> CESWebViewPlugin::LoadNumbers()
{
	std::vector<int> numbers;
	for (const std::wstring& field : Split(FromUtf8(LoadValue("Windows")), L','))
	{
		const int number = std::wcstol(field.c_str(), NULL, 10);
		if (number > 0 && number < 1000)
			numbers.push_back(number);
	}
	std::sort(numbers.begin(), numbers.end());
	numbers.erase(std::unique(numbers.begin(), numbers.end()), numbers.end());
	if (numbers.size() > kMostWindows)
		numbers.resize(kMostWindows);
	if (numbers.empty())
		numbers.push_back(1);
	return numbers;
}

WindowSettings CESWebViewPlugin::LoadSettings(int number)
{
	WindowSettings settings;
	int v[4];
	if (sscanf_s(LoadValue(Variable(number, "Place")).c_str(), "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]) == 4 && v[2] > 0 && v[3] > 0)
		settings.place = { v[0], v[1], v[0] + v[2], v[1] + v[3] };
	if (sscanf_s(LoadValue(Variable(number, "Show")).c_str(), "%d,%d,%d", &v[0], &v[1], &v[2]) == 3)
	{
		settings.shown = v[0] != 0;
		settings.collapsed = v[1] != 0;
		settings.toolbar = v[2] != 0;
	}
	settings.name = RestoredText(LoadValue(Variable(number, "Name")));

	int count = 1;
	if (sscanf_s(LoadValue(Variable(number, "Tabs")).c_str(), "%d,%d", &v[0], &v[1]) == 2)
	{
		count = std::max(1, std::min(v[0], 100));
		settings.tab = v[1] - 1;
	}
	for (int i = 0; i < count; ++i)
	{
		TabSettings tab;
		double zoom = 0.0;
		if (sscanf_s(LoadValue(Variable(number, i, "Zoom")).c_str(), "%lf", &zoom) == 1 && zoom >= 0.25 && zoom <= 5.0)
			tab.zoom = zoom;
		const std::wstring address = Restored(LoadValue(Variable(number, i, "Page")));
		if (LooksLikeAddress(address))
		{
			tab.address = address;
			tab.title = RestoredText(LoadValue(Variable(number, i, "Title")));
			// Before there were sessions, the zoom that fits a PDF was saved as the user's.
			if (m_Values.empty() && Lower(address).find(L".pdf") != std::wstring::npos)
				tab.zoom = 1.0;
			tab.scroll = FromUtf8(LoadValue(Variable(number, i, "Scroll")));
		}
		settings.tabs.push_back(tab);
	}
	return settings;
}
