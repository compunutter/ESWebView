// Checks everything that needs neither EuroScope nor a browser.

#include "../ESWebView/Address.hpp"
#include "../ESWebView/Bookmarks.hpp"
#include "../ESWebView/Layout.hpp"
#include "../ESWebView/Files.hpp"
#include "../ESWebView/Profiles.hpp"
#include "../ESWebView/Text.hpp"
#include "../ESWebView/Updates.hpp"
#include "../ESWebView/WindowCommands.hpp"

#include <cstdio>
#include <string>

using namespace ESWebView;

static int s_Checks = 0;
static int s_Failures = 0;

#define CHECK(condition) \
	do { ++s_Checks; if (!(condition)) { ++s_Failures; printf("line %d: %s\n", __LINE__, #condition); } } while (false)

static void Is(int line, const std::wstring& actual, const std::wstring& expected)
{
	++s_Checks;
	if (actual == expected)
		return;
	++s_Failures;
	printf("line %d: got \"%s\" instead of \"%s\"\n", line, ToUtf8(actual).c_str(), ToUtf8(expected).c_str());
}
#define IS(actual, expected) Is(__LINE__, actual, expected)

static void Addresses()
{
	IS(ToAddress(L"docs.vatsim.uk"), L"https://docs.vatsim.uk/");
	IS(ToAddress(L"  docs.vatsim.uk/General/ "), L"https://docs.vatsim.uk/General/");
	IS(ToAddress(L"docs.vatsim.uk?q=1"), L"https://docs.vatsim.uk?q=1");
	IS(ToAddress(L"http://a.uk/My Chart.pdf"), L"http://a.uk/My%20Chart.pdf");
	IS(ToAddress(L"localhost:8080/x"), L"http://localhost:8080/x");
	IS(ToAddress(L"192.168.0.1"), L"https://192.168.0.1/");
	IS(ToAddress(L"C:\\Charts\\EGLL 27L.pdf"), L"file:///C:/Charts/EGLL%2027L.pdf");
	IS(ToAddress(L"\"C:\\Charts\\a.pdf\""), L"file:///C:/Charts/a.pdf");
	IS(ToAddress(L"stand allocation"), L"https://duckduckgo.com/?q=stand%20allocation");
	IS(ToAddress(L"EGLL"), L"https://duckduckgo.com/?q=EGLL");
	IS(ToAddress(L"118.500"), L"https://duckduckgo.com/?q=118.500");
	IS(ToAddress(L"javascript:alert(1)"), L"https://duckduckgo.com/?q=javascript%3Aalert%281%29");
	IS(ToAddress(L"   "), L"");
	CHECK(!LooksLikeAddress(L""));
	CHECK(!LooksLikeAddress(L"https://"));
	CHECK(!LooksLikeAddress(L".vukdocs"));
	CHECK(!LooksLikeAddress(L"what is a.squawk code"));
	CHECK(LooksLikeAddress(L"https://a.uk/%s"));

	CHECK(TakesText(L"https://a.uk/%s"));
	CHECK(!TakesText(L"https://a.uk/%20s"));
	IS(WithText(L"https://a.uk/%s?x=%s", L" EGLL 27/L "), L"https://a.uk/EGLL%2027%2FL?x=EGLL%2027%2FL");
	IS(WithText(L"https://a.uk/%s", L"100%s"), L"https://a.uk/100%25s");
	IS(WithText(L"https://a.uk/%s", L"\u00E9"), L"https://a.uk/%C3%A9");
	IS(WithText(L"https://a.uk/%s", L""), L"https://a.uk/");

	IS(ShortAddress(L"https://www.vatsim.uk/"), L"vatsim.uk");
	IS(ShortAddress(L"https://docs.vatsim.uk/a/"), L"docs.vatsim.uk/a/");
	IS(ShortAddress(L"http://a.uk/"), L"http://a.uk/");
	IS(HostOf(L"https://me@www.a.uk:80/x"), L"a.uk:80");
	IS(HostOf(L"file:///C:/Charts/EGLL%2027L.pdf"), L"EGLL 27L.pdf");
	IS(HostOf(L""), L"");
	CHECK(SameAddress(L"https://Docs.vatsim.uk", L"https://docs.vatsim.uk/#top"));
	CHECK(!SameAddress(L"https://a.uk/A", L"https://a.uk/a"));
	CHECK(!SameAddress(L"", L""));
}

static void Commands()
{
	typedef WindowCommand::Action Action;
	const auto action = [](const wchar_t* line) { WindowCommand c; return ParseCommand(line, c) ? c.action : Action::Unknown; };
	WindowCommand command;
	CHECK(!ParseCommand(L".vukdocs", command));
	CHECK(!ParseCommand(L"webview", command));
	CHECK(!ParseCommand(L"", command));
	CHECK(action(L".WebView") == Action::Toggle);
	CHECK(action(L" .webview  on ") == Action::Show);
	CHECK(action(L".webview on now") == Action::Unknown);
	CHECK(action(L".webview 0") == Action::Unknown);
	CHECK(action(L".webview new") == Action::New);
	CHECK(action(L".webview profile") == Action::Profile && action(L".webview 2 profile x") == Action::Unknown);
	CHECK(ParseCommand(L".webview profile London South", command) && command.text == L"London South");
	CHECK(action(L".webview 2 new") == Action::Unknown);
	CHECK(action(L".webview name x") == Action::Unknown);
	CHECK(action(L".webview open") == Action::Unknown);
	CHECK(action(L".webview zoom") == Action::Zoom);
	CHECK(action(L".webview zoom 80%") == Action::Zoom);
	CHECK(action(L".webview zoom 5") == Action::Unknown);
	CHECK(action(L".webview zoom big") == Action::Unknown);
	CHECK(action(L".webview bookmark") == Action::Unknown);
	CHECK(action(L".webview unbookmark .x") == Action::Unbookmark);
	CHECK(ParseCommand(L".webview 12 open Docs.vatsim.uk/A b", command) && command.number == 12 && command.text == L"Docs.vatsim.uk/A b");

	CHECK(action(L".webview tab") == Action::Tab);
	CHECK(ParseCommand(L".webview 2 tab docs.vatsim.uk", command) && command.action == Action::Tab && command.number == 2 && command.text == L"docs.vatsim.uk");

	Target target;
	CHECK(ParseTarget(L"", target) && target.number == 0 && !target.window && !target.tab);
	CHECK(ParseTarget(L" NEW", target) && target.window && !target.tab);
	CHECK(ParseTarget(L"3", target) && target.number == 3 && !target.window && !target.tab);
	CHECK(ParseTarget(L"Tab", target) && target.number == 0 && target.tab);
	CHECK(ParseTarget(L"3 tab", target) && target.number == 3 && target.tab);
	CHECK(!ParseTarget(L"0", target));
	CHECK(!ParseTarget(L"EGLL", target));
	CHECK(!ParseTarget(L"tab 3", target));
	CHECK(!ParseTarget(L"new tab", target));
	CHECK(!ParseTarget(L"3 new", target));

	BookmarkRequest request = ParseBookmark(L".vukdocs docs.vatsim.uk VATSIM UK Docs");
	IS(request.command, L".vukdocs");
	IS(request.address, L"docs.vatsim.uk");
	IS(request.name, L"VATSIM UK Docs");
	request = ParseBookmark(L"vukdocs VATSIM UK Docs");
	IS(request.address, L"");
	IS(request.name, L"VATSIM UK Docs");
}

static void BookmarkFile()
{
	wchar_t folder[MAX_PATH];
	GetTempPathW(MAX_PATH, folder);
	const std::wstring path = std::wstring(folder) + L"eswebview-test-" + std::to_wstring(GetCurrentProcessId()) + L"\\bookmarks.txt";
	{
		Bookmarks first(path);
		CHECK(first.Items().size() == 1);
		CHECK(first.FindCommand(L".VUKDocs") != nullptr && first.FindCommand(L"vukdocs") != nullptr);
		CHECK(first.FindCommand(L"") == nullptr);
		IS(first.Add({ L" A | B ", L"a.uk", L"Charts" }), L"");
		IS(first.Items()[1].name, L"A   B");
		IS(first.Items()[1].address, L"https://a.uk/");
		IS(first.Items()[1].command, L".charts");

		CHECK(!first.Add({ L"x", L"b.uk", L".charts" }).empty());
		CHECK(!first.Add({ L"x", L"b.uk", L".webview" }).empty());
		CHECK(!first.Add({ L"x", L"b.uk", L".two words" }).empty());
		CHECK(!first.Add({ L"x", L"", L"" }).empty());
		CHECK(!first.Add({ L"x", L"not an address", L"" }).empty());
		IS(first.Add({ L"", L"b.uk/caf\u00E9", L"" }), L"");
		IS(first.Items()[2].name, L"b.uk/caf\u00E9");
		IS(first.Add({ L"", L"c.uk", L"" }), L"");	// two without a command do not clash

		// Passing one of its own items must be safe, and keeping the command is no clash.
		Bookmark changed = first.Items()[1];
		changed.name = L"Charts";
		IS(first.Replace(first.Items()[1], changed), L"");
		IS(first.Move(first.Items()[1], -1), L"");
		IS(first.Items()[0].name, L"Charts");
		IS(first.Move(first.Items()[0], -1), L"");
		IS(first.Items()[0].name, L"Charts");

		// Two running EuroScopes share the file.
		Bookmarks second(path);
		CHECK(second.Items() == first.Items());
		Sleep(20);
		IS(second.Remove(second.Items()[3]), L"");
		CHECK(first.Refresh() && first.Items().size() == 3);
		CHECK(!first.Refresh());
		Sleep(20);
		IS(second.Add({ L"D", L"d.uk", L".d" }), L"");
		IS(first.Add({ L"E", L"e.uk", L".e" }), L"");	// without losing the one just added
		CHECK(first.FindCommand(L".d") != nullptr && first.Items().size() == 5);

		// All removed is not the same as never made.
		while (!first.Items().empty())
			IS(first.Remove(first.Items()[0]), L"");
		CHECK(Bookmarks(path).Items().empty());
	}
	DeleteFileW(path.c_str());
	RemoveDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str());

	const std::vector<Bookmark> read = Bookmarks::Parse("\xEF\xBB\xBF# note\n\n.A | Name | a.uk/x|y\r\nnonsense\n | | b.uk\n.c | C | not one");
	CHECK(read.size() == 2);
	IS(read[0].command, L".a");
	IS(read[0].address, L"https://a.uk/x|y");
	IS(read[1].name, L"b.uk");
	CHECK(Bookmarks::Parse(Bookmarks::Format(read)) == read);
}

static void Places()
{
	const RECT wanted = { 60, 100, 660, 600 };
	const RECT client = { 0, 0, 1600, 900 };
	const RECT first = FreePlace(wanted, {}, client);
	CHECK(first.left == 60 && first.top == 100 && first.right == 660 && first.bottom == 600);
	const RECT next = FreePlace(wanted, { first }, client);
	CHECK(next.left == 88 && next.top == 128);
}

static void Tabs()
{
	TabStrip strip = FitTabs(600, 2, 0);
	CHECK(strip.first == 0 && strip.count == 2 && strip.width == 170);
	strip = FitTabs(600, 5, 0);
	CHECK(strip.count == 5 && strip.width == 120);
	strip = FitTabs(600, 20, 15);
	CHECK(strip.count == 8 && strip.width == 75 && strip.first == 12);
	strip = FitTabs(10, 3, 5);
	CHECK(strip.count == 1 && strip.first == 2);
}

static void SavedProfiles()
{
	CHECK(Profiles::Clean(L" South ") == L"South");
	CHECK(Profiles::Clean(L"London AC South.") == L"London AC South");
	CHECK(Profiles::Clean(L"..\\..\\evil") == L"....evil");
	CHECK(Profiles::Clean(L"C:\\a/b|c") == L"Cabc");
	CHECK(Profiles::Clean(L"..") == L"" && Profiles::Clean(L"?*") == L"");
	CHECK(Profiles::Clean(L"nul") == L"_nul" && Profiles::Clean(L"COM1.x") == L"_COM1.x" && Profiles::Clean(L"Compton") == L"Compton");
	CHECK(Profiles::Clean(std::wstring(300, L'a')).size() == 60);

	wchar_t temp[MAX_PATH];
	GetTempPathW(MAX_PATH, temp);
	const std::wstring outer = std::wstring(temp) + L"eswebview-profiles-" + std::to_wstring(GetCurrentProcessId());
	const std::wstring folder = outer + L"\\profiles";
	const Profiles profiles(folder);
	Profiles::Values read;
	const Profiles::Values pages = { { "Window1Page", "https|//a.uk/?x=1" }, { "Window1Scroll", "120 900" } };
	CHECK(profiles.Names().empty() && profiles.Load(L"South", read) == Profiles::Result::Missing);
	CHECK(profiles.Reserve(L"South") == L"South");
	CHECK(profiles.Reserve(L"south") == L"south 2");	// never the file of another
	CHECK(profiles.Load(L"South", read) == Profiles::Result::Fine && read.empty());
	CHECK(profiles.Save(L"South", pages));
	CHECK(profiles.Load(L"South", read) == Profiles::Result::Fine && read == pages);
	CHECK(profiles.Load(L"south 2", read) == Profiles::Result::Fine && read.empty());
	CHECK(profiles.Existing(L"SOUTH") == L"South" && profiles.Existing(L"West").empty());
	CHECK(!profiles.Rename(L"south 2", L"South") && profiles.Rename(L"south 2", L"West"));
	CHECK(profiles.Names().size() == 2);
	{
		// A file that is there but cannot be read is not the same as none.
		const HANDLE held = CreateFileW(profiles.PathOf(L"South").c_str(), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
		CHECK(profiles.Load(L"South", read) == Profiles::Result::Unreadable);
		CHECK(!profiles.Save(L"South", {}));
		CloseHandle(held);
		CHECK(profiles.Load(L"South", read) == Profiles::Result::Fine && read == pages);
	}
	DeleteFileW(profiles.PathOf(L"South").c_str());
	DeleteFileW(profiles.PathOf(L"West").c_str());
	CHECK(RemoveDirectoryW(folder.c_str()) && RemoveDirectoryW(outer.c_str()));	// nothing else left behind

	CHECK(Profiles::Parse("# a=b\r\nx=1=2\r\nnonsense\n=3\n") == Profiles::Values({ { "x", "1=2" } }));
	CHECK(Profiles::Parse(Profiles::Format({ { "a", "1\n2" } })).at("a") == "12");
	const std::string old = "# note\nsession aa bb\nx=1\ny=1\nsession cc\nx=2\nsession bb dd\nx=3\n";
	CHECK(Profiles::FromSessions(old, "aa").at("y") == "1");
	CHECK(Profiles::FromSessions(old, "bb") == Profiles::Values({ { "x", "3" } }));
	CHECK(Profiles::FromSessions(old, "ee").empty());

	// The programs of the tests are in a folder that can be written to.
	const std::wstring data = DataFolder();
	CHECK(data.size() > 14 && data.substr(data.size() - 14) == L"\\ESWebViewData" && data != OldDataFolder());
	RemoveDirectoryW(data.c_str());
}

// With a key of its own in place of the user's registry.
static void OpenedFiles()
{
	const std::wstring name = L"Software\\ESWebViewTest" + std::to_wstring(GetCurrentProcessId());
	HKEY root = NULL;
	CHECK(RegCreateKeyExW(HKEY_CURRENT_USER, name.c_str(), 0, NULL, 0, KEY_ALL_ACCESS, NULL, &root, NULL) == ERROR_SUCCESS);
	RegOverridePredefKey(HKEY_CURRENT_USER, root);
	const auto find = [] { SetEnvironmentVariableW(L"ESWebViewOpened", NULL); return FindOpenedFile().name; };
	CHECK(find().empty());

	const wchar_t settings[] = L"Software\\Csernak Gergely\\EuroScope\\Settings";
	const wchar_t south[] = L"C:\\Pack\\London AC\\South.prf";
	const wchar_t west[] = L"C:\\Pack\\London AC\\West.PRF";
	RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"LastProfile", REG_SZ, south, sizeof(south));
	CHECK(find() == L"South");		// chosen since this process started
	CHECK(FindOpenedFile().path == south);
	RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"LastProfile", REG_SZ, west, sizeof(west));
	CHECK(FindOpenedFile().name == L"South");	// that was another EuroScope
	CHECK(find() == L"West");

	// A note from before this process, which only counts when EuroScope follows it.
	const auto age = []
	{
		typedef LONG(NTAPI* SetKey)(HANDLE, int, void*, ULONG);
		const SetKey set = reinterpret_cast<SetKey>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtSetInformationKey"));
		HKEY key = NULL;
		RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Csernak Gergely\\EuroScope\\Settings", 0, KEY_ALL_ACCESS, &key);
		LARGE_INTEGER old = {};
		old.QuadPart = 132000000000000000LL;	// in 2019
		const LONG result = set(key, 0 /* KeyWriteTimeInformation */, &old, sizeof(old));
		RegCloseKey(key);
		return result == 0;
	};
	CHECK(age());
	CHECK(find().empty());
	const DWORD one = 1;
	RegSetKeyValueW(HKEY_CURRENT_USER, settings, L"AutoLoadProfile", REG_DWORD, &one, sizeof(one));
	CHECK(age());
	CHECK(find() == L"West");

	SetEnvironmentVariableW(L"ESWebViewOpened", NULL);
	RegOverridePredefKey(HKEY_CURRENT_USER, NULL);
	RegCloseKey(root);
	CHECK(RegDeleteTreeW(HKEY_CURRENT_USER, name.c_str()) == ERROR_SUCCESS);
}

static void Updates()
{
	CHECK(UpdateCheck::VersionIn("https://github.com/compunutter/ESWebView/releases/tag/v1.10.2") == "1.10.2");
	for (const char* wrong : { "", "https://github.com/login", "https://github.com/x/releases/tag/v", "/releases/tag/v1.4", "/releases/tag/v1.4.0-beta", "/releases/tag/v1.4.0/x" })
		CHECK(UpdateCheck::VersionIn(wrong).empty());
	CHECK(UpdateCheck::IsNewer("1.10.0", "1.9.9") && UpdateCheck::IsNewer("2.0.0", "1.9.9") && UpdateCheck::IsNewer("1.4.1", "1.4.0"));
	CHECK(!UpdateCheck::IsNewer("1.4.0", "1.4.0") && !UpdateCheck::IsNewer("1.3.9", "1.4.0") && !UpdateCheck::IsNewer("", "1.4.0"));
	CHECK(!UpdateCheck::IsNewer(kVersion, kVersion) && UpdateCheck::IsNewer(kVersion, "1.3.0"));

	WindowCommand command;
	CHECK(ParseCommand(L".webview update", command) && command.action == WindowCommand::Action::Update && command.text.empty());
	CHECK(ParseCommand(L".webview update OFF", command) && command.action == WindowCommand::Action::Update && command.text == L"off");
	CHECK(ParseCommand(L".webview update now", command) && command.action == WindowCommand::Action::Unknown);
}

int main()
{
	Addresses();
	Commands();
	BookmarkFile();
	Places();
	Tabs();
	SavedProfiles();
	OpenedFiles();
	Updates();
	printf("%d checks, %d failed\n", s_Checks, s_Failures);
	return s_Failures == 0 ? 0 : 1;
}
