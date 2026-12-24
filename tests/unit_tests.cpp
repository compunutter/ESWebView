// Checks everything that needs neither EuroScope nor a browser.

#include "../ESWebView/Address.hpp"
#include "../ESWebView/Bookmarks.hpp"
#include "../ESWebView/Layout.hpp"
#include "../ESWebView/Sessions.hpp"
#include "../ESWebView/Text.hpp"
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

static void SavedSessions()
{
	wchar_t folder[MAX_PATH];
	GetTempPathW(MAX_PATH, folder);
	const std::wstring path = std::wstring(folder) + L"eswebview-sessions-" + std::to_wstring(GetCurrentProcessId()) + L"\\sessions.txt";
	const std::string exeter = Sessions::Key("Exeter");
	const std::string gatwick = Sessions::Key("Gatwick");
	CHECK(exeter != gatwick && exeter.size() == 16);
	const Sessions::Values pages = { { "Window1Page", "https|//a.uk/?x=1" }, { "Window1Scroll", "120 900" } };
	{
		Sessions first(path);
		CHECK(first.Begin(exeter).empty());
		first.Save(Sessions::Key("Exeter, changed"), { { "Window1Page", "https|//b.uk/" } });
		first.Save(Sessions::Key("Exeter, changed again"), pages);
	}
	CHECK(Sessions(path).Begin(exeter) == pages);								// nobody saved the profile
	CHECK(Sessions(path).Begin(Sessions::Key("Exeter, changed")) == pages);		// saved halfway
	CHECK(Sessions(path).Begin(Sessions::Key("Exeter, changed again")) == pages);	// or at the end
	CHECK(Sessions(path).Begin(gatwick).empty());
	{
		// Another profile keeps its own, also while the first one runs.
		Sessions first(path);
		Sessions second(path);
		first.Begin(exeter);
		second.Begin(gatwick);
		second.Save(gatwick, { { "Window1Page", "g" } });
		first.Save(exeter, { { "Window1Page", "e" } });
		CHECK(Sessions(path).Begin(gatwick)["Window1Page"] == "g");
		CHECK(Sessions(path).Begin(exeter)["Window1Page"] == "e");
	}
	DeleteFileW(path.c_str());
	CHECK(RemoveDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str()) != FALSE);	// nothing else left behind

	const std::vector<Sessions::Session> read = Sessions::Parse("# note\nlost=1\nsession a b\r\nx=1=2\r\nnonsense\nsession c\n");
	CHECK(read.size() == 2 && read[0].keys.size() == 2 && read[0].values.at("x") == "1=2" && read[1].values.empty());
}

int main()
{
	Addresses();
	Commands();
	BookmarkFile();
	Places();
	Tabs();
	SavedSessions();
	printf("%d checks, %d failed\n", s_Checks, s_Failures);
	return s_Failures == 0 ? 0 : 1;
}
