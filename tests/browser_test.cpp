// Runs real mini windows over a stand-in for EuroScope's window, against a small web server
// of its own, and checks what a user would see. Needs the WebView2 runtime. Do not touch the
// mouse or keyboard while it runs.
//
//   browser_test [--mta] [folder for pictures]
//
// With --mta the thread starts out in the COM mode that some other plugins put it in, which is
// one that WebView2 cannot work in.

#include <winsock2.h>
#include <ws2tcpip.h>

#include "../ESWebView/Address.hpp"
#include "../ESWebView/Apartment.hpp"
#include "../ESWebView/MiniWindow.hpp"
#include "../ESWebView/Text.hpp"

#include <commdlg.h>
#include <objbase.h>

#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

using namespace ESWebView;

static int s_Checks = 0;
static int s_Failures = 0;
static std::wstring s_Pictures;

static std::atomic<const char*> s_Last{ "starting" };
static std::atomic<unsigned> s_Message{ 0 };	// being handled

static void Check(const char* what, bool ok)
{
	s_Last = what;
	++s_Checks;
	if (!ok)
		++s_Failures;
	printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
	fflush(stdout);
}

// ---- web server ------------------------------------------------------------------------

static std::string Pdf()
{
	const std::string text = "BT /F1 36 Tf 60 700 Td (EGLL AERODROME CHART) Tj ET 60 200 400 440 re S";
	const std::vector<std::string> objects = {
		"<< /Type /Catalog /Pages 2 0 R >>", "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
		"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>",
		"<< /Length " + std::to_string(text.size()) + " >>\nstream\n" + text + "\nendstream",
		"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>" };
	std::string pdf = "%PDF-1.4\n";
	std::string table = "xref\n0 6\n0000000000 65535 f \n";
	for (std::size_t i = 0; i < objects.size(); ++i)
	{
		char entry[32];
		snprintf(entry, sizeof(entry), "%010u 00000 n \n", static_cast<unsigned>(pdf.size()));
		table += entry;
		pdf += std::to_string(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
	}
	const std::string start = std::to_string(pdf.size());
	return pdf + table + "trailer << /Size 6 /Root 1 0 R >>\nstartxref\n" + start + "\n%%EOF\n";
}

static std::string Answer(const std::string& path)
{
	std::string type = "text/html; charset=utf-8";
	std::string extra;
	std::string body;
	if (path == "/one")
		body = "<title>Page One \xE2\x80\x93 \xC3\xA9</title><body style='margin:0'><a id=a target=_blank href=/two style='display:block;height:100vh;background:#cde'>to two</a>";
	else if (path == "/two")
		body = "<title>Page Two</title><input autofocus style='width:90%;height:200px'>";
	else if (path == "/long")
		body = "<title>Long</title><div style='height:5000px;background:linear-gradient(#fff,#08f)'></div>";
	else if (path == "/chart.pdf" || path == "/get?chart=1")
	{
		type = "application/pdf";
		body = Pdf();
		if (path != "/chart.pdf")
			extra = "Content-Disposition: attachment; filename=\"EGLL AD 2.pdf\"\r\n";
	}
	else
		return "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
	return "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\n" + extra + "Content-Length: " + std::to_string(body.size())
		+ "\r\nConnection: close\r\n\r\n" + body;
}

static SOCKET s_Listener = INVALID_SOCKET;

static std::wstring Serve()
{
	WSADATA data;
	WSAStartup(MAKEWORD(2, 2), &data);
	s_Listener = socket(AF_INET, SOCK_STREAM, 0);
	sockaddr_in address = {};
	address.sin_family = AF_INET;
	address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	bind(s_Listener, reinterpret_cast<sockaddr*>(&address), sizeof(address));
	listen(s_Listener, 16);
	int size = sizeof(address);
	getsockname(s_Listener, reinterpret_cast<sockaddr*>(&address), &size);
	std::thread([]
	{
		for (;;)
		{
			const SOCKET client = accept(s_Listener, NULL, NULL);
			if (client == INVALID_SOCKET)
				return;
			std::thread([client]
			{
				char buffer[8192];
				const int length = recv(client, buffer, sizeof(buffer), 0);
				const std::string request(buffer, length > 0 ? length : 0);
				if (request.compare(0, 4, "GET ") == 0)
				{
					const std::string answer = Answer(request.substr(4, request.find(' ', 4) - 4));
					send(client, answer.data(), static_cast<int>(answer.size()), 0);
				}
				shutdown(client, SD_SEND);
				while (recv(client, buffer, sizeof(buffer), 0) > 0) {}
				closesocket(client);
			}).detach();
		}
	}).detach();
	return L"http://127.0.0.1:" + std::to_wstring(ntohs(address.sin_port));
}

// ---- stand-in for EuroScope ------------------------------------------------------------

static HWND s_Main = NULL;
static HWND s_Line = NULL;		// its command line
static int s_Stolen = 0;		// keys for a window of the plugin that "EuroScope" got to see

struct Host : MiniWindowHost
{
	explicit Host(const std::wstring& path) : bookmarks(path) {}

	std::vector<MiniWindow*> Windows()
	{
		std::vector<MiniWindow*> all;
		for (const auto& window : windows)
			all.push_back(window.get());
		return all;
	}
	void NewWindow(const MiniWindow& beside, const std::wstring& address)
	{
		WindowSettings settings = beside.Settings();
		OffsetRect(&settings.place, 40, 40);
		settings.tabs.assign(1, { address, std::wstring(), beside.Zoom(), std::wstring() });
		windows.push_back(std::make_unique<MiniWindow>(static_cast<int>(windows.size()) + 1, s_Main, settings, *this));
	}
	void RemoveWindow(MiniWindow&) {}
	void Used(const MiniWindow&) {}
	Bookmarks& GetBookmarks() { return bookmarks; }
	void BookmarksChanged() { for (const auto& window : windows) window->BookmarksChanged(); }
	void SettingsChanged() {}
	void Tell(const std::wstring& message) { printf("        says: %s\n", ToUtf8(message).c_str()); }

	Bookmarks bookmarks;
	std::vector<std::unique_ptr<MiniWindow>> windows;
};

static LRESULT CALLBACK MainProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (message == WM_ACTIVATE && LOWORD(wParam) != WA_INACTIVE)
	{
		SetFocus(s_Line);
		return 0;
	}
	return DefWindowProcW(window, message, wParam, lParam);
}

// Like EuroScope, sends every key of its thread to the command line.
static bool Wait(const std::function<bool()>& done, DWORD limit = 15000)
{
	const ULONGLONG end = GetTickCount64() + limit;
	for (;;)
	{
		MSG message;
		while (PeekMessageA(&message, NULL, 0, 0, PM_REMOVE))
		{
			if ((message.message == WM_KEYDOWN || message.message == WM_CHAR) && message.hwnd != s_Line)
			{
				++s_Stolen;
				message.hwnd = s_Line;
			}
			s_Message = message.message;
			TranslateMessage(&message);
			DispatchMessageA(&message);
		}
		if (done())
			return true;
		if (GetTickCount64() > end)
			return false;
		MsgWaitForMultipleObjects(0, NULL, FALSE, 20, QS_ALLINPUT);
	}
}

static void Pause(DWORD time) { Wait([] { return false; }, time); }

static HWND MiniWindowAt(int index)
{
	std::vector<HWND> found;
	for (HWND window = NULL; (window = FindWindowExW(NULL, window, L"ESWebViewWindow", NULL)) != NULL;)
	{
		DWORD process = 0;
		GetWindowThreadProcessId(window, &process);
		if (process == GetCurrentProcessId())
			found.push_back(window);
	}
	return index < static_cast<int>(found.size()) ? found[index] : NULL;
}

// Never clicks or types into a program that the user has turned to.
static bool InFront()
{
	DWORD process = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &process);
	return process == GetCurrentProcessId();
}

static void Click(HWND window, int x, int y, BYTE with = 0)
{
	if (!InFront())
		return;
	POINT point = { x, y };
	ClientToScreen(window, &point);
	SetCursorPos(point.x, point.y);
	Pause(80);
	if (with != 0)
		keybd_event(with, 0, 0, 0);
	mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
	Pause(40);
	mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
	Pause(300);
	if (with != 0)
		keybd_event(with, 0, KEYEVENTF_KEYUP, 0);
}

static void Press(BYTE key, BYTE with = 0)
{
	if (!InFront())
		return;
	if (with != 0)
		keybd_event(with, 0, 0, 0);
	keybd_event(key, 0, 0, 0);
	keybd_event(key, 0, KEYEVENTF_KEYUP, 0);
	if (with != 0)
		keybd_event(with, 0, KEYEVENTF_KEYUP, 0);
	Pause(60);
}

static void Type(const char* text)
{
	for (; *text != '\0'; ++text)
	{
		const SHORT key = VkKeyScanA(*text);
		Press(LOBYTE(key), HIBYTE(key) & 1 ? VK_SHIFT : 0);
	}
}

static std::wstring TextOf(HWND window)
{
	wchar_t text[1000] = L"";
	SendMessageW(window, WM_GETTEXT, 1000, reinterpret_cast<LPARAM>(text));
	return text;
}

static void Picture(const wchar_t* name, HWND window)
{
	if (s_Pictures.empty())
		return;
	Pause(700);
	RECT box;
	GetWindowRect(window, &box);
	const int width = box.right - box.left;
	const int height = box.bottom - box.top;
	const HDC screen = GetDC(NULL);
	const HDC dc = CreateCompatibleDC(screen);
	BITMAPINFO info = {};
	info.bmiHeader = { sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB };
	void* bits = NULL;
	const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
	SelectObject(dc, bitmap);
	PrintWindow(window, dc, 2 /* PW_RENDERFULLCONTENT */);
	GdiFlush();
	const DWORD size = width * height * 4;
	BITMAPFILEHEADER header = { 0x4D42, static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)) + size, 0, 0,
		sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) };
	FILE* file = NULL;
	if (_wfopen_s(&file, (s_Pictures + L"\\" + name + L".bmp").c_str(), L"wb") == 0)
	{
		fwrite(&header, sizeof(header), 1, file);
		fwrite(&info.bmiHeader, sizeof(info.bmiHeader), 1, file);
		fwrite(bits, size, 1, file);
		fclose(file);
	}
	DeleteDC(dc);
	DeleteObject(bitmap);
	ReleaseDC(NULL, screen);
}

int wmain(int count, wchar_t** arguments)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	bool mta = false;
	for (int i = 1; i < count; ++i)
	{
		if (std::wstring(arguments[i]) == L"--mta")
			mta = true;
		else
			s_Pictures = arguments[i];
	}
	std::thread([]
	{
		Sleep(130000);
		printf("FAILED  stopped after 130 seconds. Last check: %s. Last message: 0x%x\n", s_Last.load(), s_Message.load());
		TerminateProcess(GetCurrentProcess(), 2);
	}).detach();
	CoInitializeEx(NULL, mta ? COINIT_MULTITHREADED : COINIT_APARTMENTTHREADED);
	const std::wstring site = Serve();

	WNDCLASSW info = {};
	info.lpfnWndProc = &MainProcedure;
	info.hInstance = GetModuleHandleW(NULL);
	info.hbrBackground = CreateSolidBrush(RGB(0, 40, 50));
	info.lpszClassName = L"StandInForEuroScope";
	RegisterClassW(&info);
	s_Main = CreateWindowW(info.lpszClassName, L"EuroScope v stand-in", WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN,
		80, 40, 1100, 800, NULL, NULL, info.hInstance, NULL);
	s_Line = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE, 0, 730, 1000, 24, s_Main, NULL, info.hInstance, NULL);
	keybd_event(VK_MENU, 0, 0, 0);	// Windows lets only the program in use come forward
	SetForegroundWindow(s_Main);
	keybd_event(0xE8, 0, 0, 0);		// a key that means nothing, or Alt alone would open the window menu
	keybd_event(0xE8, 0, KEYEVENTF_KEYUP, 0);
	keybd_event(VK_MENU, 0, KEYEVENTF_KEYUP, 0);
	SetFocus(s_Line);

	wchar_t temp[MAX_PATH];
	GetTempPathW(MAX_PATH, temp);
	const std::wstring folder = std::wstring(temp) + L"eswebview-window-" + std::to_wstring(GetCurrentProcessId());
	{
		Host host(folder + L"\\bookmarks.txt");
		host.windows.push_back(std::make_unique<MiniWindow>(1, s_Main, WindowSettings(), host));
		MiniWindow& window = *host.windows[0];
		const HWND mini = MiniWindowAt(0);
		const HWND address = FindWindowExW(mini, NULL, L"EDIT", NULL);
		const auto shows = [&](const std::wstring& title) { return window.PageName() == title; };
		const auto listening = [&] { return GetForegroundWindow() == s_Main && GetFocus() == s_Line; };
		Pause(300);
		Picture(L"1-bookmarks", mini);
		if (GetForegroundWindow() != s_Main)
			printf("        another program is in front, so the checks with mouse and keyboard may fail\n");

		window.Open(site + L"/one");
		Check("a page opens and its title is read", Wait([&] { return shows(L"Page One \u2013 \u00E9"); }));
		Pause(500);
		Check("opening a page leaves the keyboard with EuroScope", listening());
		Check("the address is shown", TextOf(address) == site + L"/one");
		Picture(L"2-page", mini);

		Click(mini, 300, 250);
		Check("a link for a new tab opens one", Wait([&] { return shows(L"Page Two"); }) && window.Tabs() == 2 && window.CurrentTab() == 1 && host.windows.size() == 1);
		Pause(300);
		Check("clicking the page gives it the keyboard", GetForegroundWindow() == mini);
		Press(VK_ESCAPE);
		Check("Escape gives the keyboard back", Wait(listening, 2000));
		Click(mini, 300, 250);
		Press('L', VK_CONTROL);
		Check("Ctrl + L in a page goes to the address bar", Wait([&] { return GetFocus() == address; }, 2000));
		Press(VK_ESCAPE);
		Check("and Escape gives the keyboard back from there", Wait(listening, 2000));

		Picture(L"2-tabs", mini);

		// The strip is under the address bar, with tabs 170 wide.
		Click(mini, 60, 60);
		Check("clicking a tab shows it", window.CurrentTab() == 0 && shows(L"Page One \u2013 \u00E9"));
		Check("and leaves the keyboard with EuroScope", listening());
		Pause(300);
		Click(mini, 300, 250, VK_CONTROL);
		Check("Ctrl + click opens a tab behind", Wait([&] { return window.Tabs() == 3; }) && window.CurrentTab() == 0);
		Check("which loads there", Wait([&] { const auto tabs = window.Settings().tabs; return tabs.size() == 3 && tabs[1].title == L"Page Two" && tabs[2].title == L"Page Two"; }));
		Click(mini, 300, 250, VK_SHIFT);
		Check("Shift + click opens another mini window", Wait([&] { return host.windows.size() == 2 && host.windows[1]->PageName() == L"Page Two"; }));
		host.windows.resize(1);
		Pause(300);

		SetForegroundWindow(s_Main);
		Pause(200);
		Click(mini, 60 + 170, 60);
		Click(mini, 300, 250);
		Press(VK_TAB, VK_CONTROL);
		Check("Ctrl + Tab goes to the next tab", Wait([&] { return window.CurrentTab() == 2; }, 3000));
		Pause(400);
		Press('W', VK_CONTROL);
		Check("Ctrl + W closes a tab", Wait([&] { return window.Tabs() == 2 && window.CurrentTab() == 1; }, 3000));
		Pause(400);
		Press('T', VK_CONTROL);
		Check("Ctrl + T opens a new one, ready to type an address", Wait([&] { return window.Tabs() == 3 && window.Address().empty() && GetFocus() == address; }, 3000));
		s_Stolen = 0;
		Type("x");
		Press('W', VK_CONTROL);
		Check("Ctrl + W closes it from the address bar", Wait([&] { return window.Tabs() == 2; }, 3000) && s_Stolen == 0);
		Pause(400);
		Press(VK_ESCAPE);
		Check("the page it returns to has the keyboard, and Escape works there", Wait(listening, 2000));

		const WindowSettings saved = window.Settings();
		host.windows.push_back(std::make_unique<MiniWindow>(2, s_Main, saved, host));
		Check("tabs come back from the settings", host.windows[1]->Tabs() == window.Tabs() && host.windows[1]->CurrentTab() == window.CurrentTab()
			&& host.windows[1]->Settings().tabs[0].title == L"Page One \u2013 \u00E9");
		host.windows.resize(1);

		window.ShowTab(0);
		Click(mini, 4 + 2 * 170 - 9, 60);
		Check("the cross closes a tab, and with one left the strip is gone", window.Tabs() == 1 && window.Address() == site + L"/one");

		window.Open(site + L"/two");
		Wait([&] { return shows(L"Page Two"); });
		Pause(500);
		Click(mini, 15, 37);
		Check("Back", Wait([&] { return window.Address() == site + L"/one"; }));
		Pause(500);

		s_Stolen = 0;
		Click(mini, 200, 37);
		Check("clicking the address bar gives it the keyboard", GetFocus() == address);
		Check("and shows the full address", TextOf(address) == site + L"/one");
		Type(ToAnsi(site + L"/chart.pdf").c_str());
		Check("typing replaces it, out of EuroScope's sight", s_Stolen == 0 && TextOf(address) == site + L"/chart.pdf");
		Press(VK_RETURN);
		Check("Enter opens it", Wait([&] { return window.Address() == site + L"/chart.pdf" && window.PageName().find(L"chart") != std::wstring::npos; }));
		Check("and gives the keyboard back", listening());
		Pause(2500);
		Picture(L"3-pdf", mini);

		window.Open(site + L"/get?chart=1");
		Check("a PDF sent as a download is shown", Wait([&] { return window.PageName().find(L"EGLL AD 2") != std::wstring::npos; }));
		Check("under the address it came from", window.Address() == site + L"/get?chart=1");
		Pause(2500);
		Picture(L"4-pdf-download", mini);

		RECT client;
		GetClientRect(mini, &client);
		Click(mini, client.right - 15 - 22, 37);
		Check("the star opens the editor, ready for the command", GetFocus() != address && GetForegroundWindow() == mini);
		Type("Chart");
		Picture(L"5-editor", mini);
		Press(VK_RETURN);
		const Bookmark* made = host.bookmarks.FindCommand(L".chart");
		Check("Enter saves the bookmark", made != nullptr && made->address == site + L"/get?chart=1");
		Check("nothing typed there went to EuroScope", s_Stolen == 0 && TextOf(s_Line).empty());
		Check("and the keyboard is back", Wait(listening, 2000));

		window.Open(site + L"/one");
		Wait([&] { return shows(L"Page One \u2013 \u00E9"); });
		Pause(1500);
		window.SetZoom(0.8);
		Pause(300);
		window.Open(L"http://localhost:" + site.substr(site.rfind(L':') + 1) + L"/two");
		Wait([&] { return shows(L"Page Two"); });
		Pause(500);
		Check("the zoom stays from site to site", window.Zoom() > 0.79 && window.Zoom() < 0.81);

		Click(mini, 15, 15);
		Picture(L"6-list", mini);
		Click(mini, 15, 15);
		window.Show(false);
		Pause(500);
		window.Show(true);
		Pause(500);
		Picture(L"7-shown-again", mini);

		// Scrolled by hand, then opened again from the settings. Those are halved, position
		// and height alike, so that only a page that was really scrolled gives the same.
		for (const wchar_t* path : { L"/long", L"/get?chart=1" })
		{
			const bool pdf = path[1] == L'g';
			const auto scroll = [](const MiniWindow& of) { int at = -1, height = 0; swscanf_s(of.Settings().tabs[0].scroll.c_str(), L"%d %d", &at, &height); return std::make_pair(at, height); };
			window.Open(site + path);
			Check(pdf ? "where a PDF is scrolled to is known" : "where a page is scrolled to is known", Wait([&] { return window.Address() == site + path && scroll(window).first == 0; }));
			POINT middle = { 300, 300 };
			ClientToScreen(mini, &middle);
			SetCursorPos(middle.x, middle.y);
			Pause(100);
			if (InFront())
				mouse_event(MOUSEEVENTF_WHEEL, 0, 0, static_cast<DWORD>(-2 * WHEEL_DELTA), 0);
			Pause(2500);
			Check("and leaves the zoom of web pages alone", std::abs(window.Zoom() - 0.8) < 0.01);
			if (pdf)
			{
				Check("and a PDF that fits the window is not taken for zoomed", window.Settings().tabs[0].scroll.find(L' ') == window.Settings().tabs[0].scroll.rfind(L' '));
				window.SetZoom(1.5);	// as the user would, which is to come back too
				Pause(2500);
				Check("a PDF has a zoom of its own", window.Settings().tabs[0].scroll.find(L" 1500") != std::wstring::npos && std::abs(window.Zoom() - 0.8) < 0.01);
			}
			const auto left = scroll(window);
			Check("and follows the mouse wheel", left.first > 0);
			WindowSettings saved = window.Settings();
			saved.tabs[0].scroll = std::to_wstring(left.first / 2) + L" " + std::to_wstring(left.second / 2) + (pdf ? L" 1500" : L"");
			host.windows.push_back(std::make_unique<MiniWindow>(2, s_Main, saved, host));
			Check("it comes back there", Wait([&] { const auto now = scroll(*host.windows[1]); return now.second == left.second && std::abs(now.first - left.first) <= 3; }));
			Picture(pdf ? L"A-pdf-scrolled" : L"A-page-scrolled", MiniWindowAt(0) == mini ? MiniWindowAt(1) : MiniWindowAt(0));
			host.windows.resize(1);
		}

		// The way MiniWindow opens its file dialog, which is cancelled as soon as it is there.
		std::atomic<bool> opened{ false };
		std::thread cancel([&]
		{
			for (int i = 0; i < 100 && !opened; ++i)
			{
				Sleep(100);
				const HWND dialog = FindWindowW(L"#32770", L"ESWebView test");
				if (dialog == NULL || !IsWindowVisible(dialog))
					continue;
				opened = true;
				Sleep(300);
				PostMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
			}
		});
		BOOL chosen = TRUE;
		RunInApartment([&]
		{
			wchar_t path[MAX_PATH] = L"";
			OPENFILENAMEW dialog = {};
			dialog.lStructSize = sizeof(dialog);
			dialog.hwndOwner = s_Main;
			dialog.lpstrFile = path;
			dialog.nMaxFile = MAX_PATH;
			dialog.lpstrTitle = L"ESWebView test";
			dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR;
			chosen = GetOpenFileNameW(&dialog);
		});
		cancel.join();
		Check("the file dialog opens, and leaves EuroScope usable", opened && !chosen && IsWindowEnabled(s_Main));

		for (int i = 0; i < 9; ++i)
			window.OpenTab(i % 2 ? L"https://docs.vatsim.uk/" : L"https://example.com/");
		Picture(L"9-many", mini);
		window.ShowTab(0);
		window.Open(L"https://docs.vatsim.uk/");
		Wait([&] { return window.PageName().find(L"docs.vatsim.uk") == std::wstring::npos && window.PageName() != L"Page Two"; });
		Pause(4000);
		Picture(L"8-vatsim-uk", mini);
	}
	Browser::Shutdown();
	Pause(500);
	DestroyWindow(s_Main);
	DeleteFileW((folder + L"\\bookmarks.txt").c_str());
	RemoveDirectoryW(folder.c_str());
	printf("%d checks, %d failed\n", s_Checks, s_Failures);
	return s_Failures == 0 ? 0 : 1;
}
