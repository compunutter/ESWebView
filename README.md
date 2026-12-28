# ESWebView

EuroScope plugin that puts a small web browser in a window inside the main one, for documentation, charts and PDFs.

It looks and works like ESMiniView: each window can be moved, resized, collapsed and hidden, and there can be several. Each window can have tabs.

![A window with two tabs, showing page 16 of a PDF](images/pdf.png)

## Using a window

The window starts with your bookmarks. Choose one, or type an address or words to search for in the address bar. The menu button at the top left goes to the bookmarks and back to the page.

| Action | Effect |
|---|---|
| Drag the title bar | Move |
| Drag an edge or corner | Resize |
| Double click the title bar, or the arrow button | Collapse to the title bar, and back |
| Mouse wheel | Scroll |
| Ctrl + mouse wheel | Zoom. Each tab keeps its zoom, and a PDF its own |
| Star, or Ctrl + D | Bookmark the page, or edit its bookmark |
| Ctrl + L | Go to the address bar |
| Shift + click a link | Open it in another mini window |
| Close button | Hide the window. It keeps its page and place |
| Right click the title bar | Menu with these and more: zoom, address bar on or off, open in your normal browser, more windows |
| Right click a page or link | Edge's own menu, with bookmarking on top |

![The VATSIM UK documentation site in a window](images/web-page.png)

### Tabs

The **+** next to the star opens a tab. With more than one, they show in a strip under the address bar.

| Action | Effect |
|---|---|
| Click a tab | Show it |
| Its cross, or middle click | Close it |
| Right click a tab | Move it left, right or to a new window, or close the others |
| Ctrl + click or middle click a link or bookmark | Open it in a new tab. Links open behind the page you are on |
| Ctrl + T, Ctrl + W | New tab, close tab, while the window has the keyboard |
| Ctrl + Tab, Ctrl + Shift + Tab | Next and previous tab, likewise |

When there is no room for all tabs, a button at the end of the strip lists them. Closing the last tab leaves the window with its bookmarks.

### The keyboard

Opening a page and scrolling leave the keyboard with EuroScope's command line. Clicking in a page or a field takes it, and the frame turns blue while it is there. **Esc**, or a click on EuroScope, gives it back.

### PDFs

PDFs open in Edge's viewer, with zoom, search, rotation and page fitting. A PDF that a site offers as a download is shown too, instead of being saved. The save button of the viewer keeps a copy. **Open a PDF or web page from a file...** in the bookmarks opens one from your disk, and it can be bookmarked like any page.

## Bookmarks and their commands

A bookmark can have a dot command, which opens it from EuroScope's command line. `.vukdocs` for the VATSIM UK docs is there from the start.

![The list of bookmarks, with the command of each](images/bookmarks.png)

To make one, press the star on any page and fill in **Command**. Right click a bookmark in the list to change it, move it or remove it.

![Making a bookmark with the command .exeter](images/new-bookmark.png)

It can all be typed as well:

| Command | Effect |
|---|---|
| `.vukdocs` | Open the bookmark in the window used last, showing it if it was hidden |
| `.vukdocs tab` | Open it in a new tab |
| `.vukdocs 2` / `.vukdocs 2 tab` / `.vukdocs new` | Open it in window 2, in a new tab there, or in a new window |
| `.webview bookmark .sops` | Give the page that is open the command `.sops` |
| `.webview bookmark .sops docs.vatsim.uk Name of it` | The same for any address. The name may be left out |
| `.webview unbookmark .sops` | Remove the bookmark |
| `.webview bookmarks` | List them in the `ESWebView` chat tab |

**Commands with text.** `%s` in an address is replaced by what you type after the command. With `https://metar.vatsim.net/%s` as the address of `.wx`, `.wx EGLL` opens the weather for Heathrow.

EuroScope's own commands and aliases come first, so a bookmark cannot use one of their names.

Bookmarks are shared by all profiles and saved at once, in `ESWebViewData\bookmarks.txt` next to the DLL. The file can be edited by hand, also while EuroScope is running.

## Window commands

| Command | Effect |
|---|---|
| `.webview` | Hide all windows, or show them all when none is showing |
| `.webview on` / `.webview off` | Show or hide all |
| `.webview open docs.vatsim.uk` | Open an address, or search for words |
| `.webview tab` | Open a tab. An address may follow |
| `.webview tab 2` | Go to the second tab |
| `.webview zoom 80` | Zoom, in percent. Without a number, 100 |
| `.webview reload` | Load the pages again |
| `.webview reset` | Show all windows at their first size, staggered from the top left |
| `.webview new` | Open another window. An address may follow |
| `.webview list` | List the windows |
| `.webview 2` | Show or hide window 2. `on`, `off`, `open`, `tab`, `zoom`, `reload`, `reset` and `bookmark` work here too |
| `.webview 2 name Charts` | Give window 2 a name for its title bar. Without a name, take it away |
| `.webview 2 remove` | Remove window 2 |
| `.webview profile` | Tell which file this profile uses, and which others there are |
| `.webview profile South` | Go over to the windows kept as `South`, or give that name to the open ones if there are none |
| `.webview update` | Look for a new version, and open its page in your normal browser if there is one |
| `.webview update off` / `.webview update on` | Whether to look when EuroScope starts |

## What is remembered, and where

Every window comes back as you left it: its place and size, its tabs, and how far each page or PDF was scrolled and zoomed. Each profile has its own windows.

This is in a folder `ESWebViewData` next to `ESWebView.dll`, so it goes along when you copy or share a pack of EuroScope files:

| File | Holds |
|---|---|
| `bookmarks.txt` | The bookmarks and their commands, for all profiles |
| `profiles\South.txt` | The windows and tabs of the profile `South.prf` |

The files are saved all the time, whatever you answer when EuroScope asks to save its settings. But save them **once for each profile**, so that EuroScope keeps the name of its file. The setting is `ESWebView:Profile:South`, in the plug-in settings file that the `.prf` names.

- A profile without that setting gets a file named after its `.prf`. When the plugin cannot tell which `.prf` is open, the file is called `Profile`, and `.webview profile South` gives it a better name.
- It never takes the file of another profile. If there is a `South.txt` from another `South.prf`, it makes `South 2.txt`.
- Profiles that share a plug-in settings file, as `South.prf` and `South SMR.prf` may, also share their windows. So does a copy of a profile, until it gets another name with `.webview profile`.
- If the plugin may not write next to the DLL, it uses `%APPDATA%\ESWebView` instead.
- Bookmarks and windows of version 1.2 are taken over. Its files stay where they were, as a backup.

**Before you share a pack**, look at what is in `ESWebViewData`: whoever gets it sees your bookmarks and the addresses of your open tabs. Sign-ins and cookies are never in there. Delete the `profiles` folder to share the bookmarks only.

## Good to know

- Pages run in Edge processes outside EuroScope. A page that is out of sight, in a hidden or collapsed window or behind another tab, is put to sleep. After a restart, tabs load when you first go to them.
- A page that asks for a sign-in again, or is made of parts that load as you scroll, may not come back at the same place.
- Sign-ins and cookies are kept in `%LOCALAPPDATA%\ESWebView`, apart from your normal browser.
- Sites that sign in through a pop-up window may not work.
- After you unload the plugin, EuroScope keeps the DLL file in use until it is closed.
- There is a limit of 20 windows, and of 20 tabs in each. Every page takes memory like a tab in your normal browser.

## Install

Download `ESWebView.dll` from the [latest release](https://github.com/compunutter/ESWebView/releases/latest), or [build it](#build). Keep it in a folder where it can stay. In EuroScope: Other SET → Plug-ins → Load, and select the DLL. There are no display types to allow.

It needs the Microsoft Edge WebView2 Runtime, which is part of Windows 11 and usually present on Windows 10. If it is missing, the window says so and links to it.

If EuroScope will not load the plugin, right click the DLL, choose Properties and tick **Unblock** if it is there. If that does not help, install the [Visual C++ runtime for x86](https://aka.ms/vs/17/release/vc_redist.x86.exe).

To update, close EuroScope and replace the DLL. Leave the `ESWebViewData` folder next to it.

### New versions

When EuroScope starts, the plugin asks GitHub in the background which version is the latest, and says so in the `ESWebView` chat tab if there is a newer one. It downloads and replaces nothing by itself, and sends nothing about you or your EuroScope. If GitHub cannot be reached, it says nothing.

`.webview update off` stops that. It puts a file `no-update-check.txt` in `ESWebViewData`, so whoever makes a pack can turn it off for everyone who gets it.

## Build

Requires Visual Studio 2022 or 2026 with the C++ desktop workload. The EuroScope and WebView2 SDK files are in [ESWebView/sdk](ESWebView/sdk).

Open [ESWebView.sln](ESWebView.sln), choose **Release** and **Win32**, and build. Do not build x64: EuroScope will not load it.

## Tests

`tests\build.ps1` builds two programs into `tests\bin`. Neither needs EuroScope.

| Program | Purpose |
|---|---|
| `unit_tests` | Checks addresses, bookmarks, commands, window placement, tab sizes, the files of profiles and version numbers |
| `browser_test [--mta] [folder for pictures]` | Runs real windows over a stand-in for EuroScope, using the mouse and keyboard for about a minute. `--mta` does it in the COM mode that some other plugins put EuroScope in, so run it both ways |
