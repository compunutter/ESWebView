#include "Browser.hpp"

#include "Address.hpp"
#include "Apartment.hpp"
#include "Text.hpp"
#include "Theme.hpp"

#include <WebView2.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <wrl.h>

#include <cmath>
#include <filesystem>
#include <functional>
#include <vector>

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

namespace ESWebView
{
namespace
{

// WebView2 and everything about it lives on this thread. Only the Browser class, at the end
// of this file, and what is sent back to it are on EuroScope's. Never destroyed, because a
// DLL that is going away cannot wait for a thread.
Apartment& Thread()
{
	static Apartment* const s_Thread = new Apartment;
	return *s_Thread;
}

const wchar_t kHostClass[] = L"ESWebViewPage";

typedef std::function<void(HRESULT, ICoreWebView2Environment*)> EnvironmentReady;

// One environment, which is one set of browser processes, serves all windows. A plain pointer,
// because nothing may be released as late as when the DLL goes.
ICoreWebView2Environment* s_Environment = NULL;
bool s_Asked = false;
std::vector<EnvironmentReady> s_Waiting;

std::wstring DataFolder()
{
	wchar_t folder[MAX_PATH] = L"";
	SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, folder);
	return std::wstring(folder) + L"\\ESWebView";
}

std::wstring DocumentsFolder()
{
	return DataFolder() + L"\\Documents";
}

// PDFs of earlier sessions. Another EuroScope may be showing one from today.
void DeleteOldDocuments()
{
	std::error_code error;
	std::vector<std::filesystem::path> old;
	for (std::filesystem::directory_iterator entry(DocumentsFolder(), error), end; !error && entry != end; entry.increment(error))
	{
		std::error_code unknown;
		const auto written = entry->last_write_time(unknown);
		if (!unknown && std::filesystem::file_time_type::clock::now() - written > std::chrono::hours(24))
			old.push_back(entry->path());
	}
	for (const std::filesystem::path& path : old)
		std::filesystem::remove_all(path, error);
}

void WithEnvironment(EnvironmentReady ready)
{
	if (s_Environment != NULL)
	{
		ready(S_OK, s_Environment);
		return;
	}
	s_Waiting.push_back(std::move(ready));
	if (s_Asked)
		return;
	s_Asked = true;
	DeleteOldDocuments();

	// The answers come later, and may come after EuroScope has unloaded the plugin. So the
	// DLL stays in memory until EuroScope ends.
	HMODULE module = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
		reinterpret_cast<LPCWSTR>(&DataFolder), &module);

	const auto done = [](HRESULT result, ICoreWebView2Environment* environment)
	{
		s_Asked = false;
		std::vector<EnvironmentReady> waiting;
		waiting.swap(s_Waiting);
		if (SUCCEEDED(result) && environment != NULL && !waiting.empty() && s_Environment == NULL)
		{
			s_Environment = environment;
			s_Environment->AddRef();
		}
		for (const EnvironmentReady& call : waiting)
			call(result, environment);
	};
	const HRESULT result = CreateCoreWebView2EnvironmentWithOptions(NULL, (DataFolder() + L"\\Browser").c_str(), NULL,
		Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
			[done](HRESULT outcome, ICoreWebView2Environment* environment) -> HRESULT
			{
				done(outcome, environment);
				return S_OK;
			}).Get());
	if (FAILED(result))
		done(result, NULL);
}

void ForgetEnvironment()
{
	if (s_Environment != NULL)
		s_Environment->Release();
	s_Environment = NULL;
}

// Reads a string property, which the caller has to free.
template <typename Object, typename Method>
std::wstring Read(Object* object, Method method)
{
	LPWSTR text = NULL;
	if (object == NULL || FAILED((object->*method)(&text)) || text == NULL)
		return std::wstring();
	const std::wstring result = text;
	CoTaskMemFree(text);
	return result;
}

bool IsPdf(const std::wstring& type, const std::wstring& path)
{
	return StartsWith(type, L"application/pdf") || StartsWith(type, L"application/x-pdf")
		|| Lower(PathFindExtensionW(path.c_str())) == L".pdf";
}

// What a window wants to know about its page, as of the last time the page said something.
struct PageState
{
	std::wstring address;
	std::wstring title;
	bool back = false;
	bool forward = false;
	bool loading = false;
	double zoom = 1.0;
};

} // namespace

// The part that is on EuroScope's thread.
struct Browser::Front
{
	BrowserEvents* events = NULL;	// NULL once the browser is closed
	unsigned asked = 0;				// counts what the window asked for
	PageState page;
};

// Takes the events of a page over to the window.
class Browser::Relay final : public BrowserEvents
{
public:
	explicit Relay(std::shared_ptr<Front> front) : m_Front(std::move(front)) {}

	void PageChanged() override;
	void BrowserFailed(const std::wstring& reason, bool notInstalled) override
	{
		Send([reason, notInstalled](BrowserEvents& events) { events.BrowserFailed(reason, notInstalled); });
	}
	void BrowserNote(const std::wstring& text) override { Send([text](BrowserEvents& events) { events.BrowserNote(text); }); }
	void WantsWindow(const std::wstring& address) override { Send([address](BrowserEvents& events) { events.WantsWindow(address); }); }
	void WantsTab(const std::wstring& address, bool front) override { Send([address, front](BrowserEvents& events) { events.WantsTab(address, front); }); }
	void PressedTabKey(TabKey key) override { Send([key](BrowserEvents& events) { events.PressedTabKey(key); }); }
	void WantsBookmark(const std::wstring& address, const std::wstring& name) override
	{
		Send([address, name](BrowserEvents& events) { events.WantsBookmark(address, name); });
	}
	void WantsAddressBar() override { Send([](BrowserEvents& events) { events.WantsAddressBar(); }); }
	void WantsLeave() override { Send([](BrowserEvents& events) { events.WantsLeave(); }); }

	State* state = NULL;
	unsigned handled = 0;	// the last thing the window asked for that has been done

private:
	void Send(std::function<void(BrowserEvents&)> event)
	{
		const std::shared_ptr<Front> front = m_Front;
		Thread().Answer([front, event]
		{
			if (front->events != NULL)
				event(*front->events);
		});
	}

	const std::shared_ptr<Front> m_Front;
};

struct Browser::State : std::enable_shared_from_this<Browser::State>
{
	explicit State(const std::shared_ptr<Front>& front) : relay(front) { relay.state = this; }

	HWND parent = NULL;
	HWND host = NULL;				// in the parent, but of this thread, as WebView2 needs it
	Relay relay;
	BrowserEvents* events = &relay;	// NULL once the browser is closed
	ComPtr<ICoreWebView2Environment> environment;
	ComPtr<ICoreWebView2Controller> controller;
	ComPtr<ICoreWebView2> view;

	RECT bounds = { 0, 0, 0, 0 };
	bool visible = false;
	double zoom = 1.0;
	bool loading = false;
	bool focus = false;				// wanted before there was a page to give it to
	std::wstring pending;			// asked for and not there yet

	// A server may offer a PDF for saving rather than reading. It is fetched to a file and
	// shown from there, but still goes by the address it came from.
	ComPtr<ICoreWebView2DownloadOperation> fetching;
	std::wstring document;			// the folder of its own that the file is in
	std::wstring documentSource;	// where it came from

	PageState Page() const;
	void Navigate(const std::wstring& address);
	void Stop();
	void SetBounds(const RECT& wanted);
	static LRESULT CALLBACK HostProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
	void Start();
	void Created(HRESULT result, ICoreWebView2Controller* made);
	void Listen();
	void Close();
	void Fail(HRESULT result);
	void Changed() { if (events != NULL) events->PageChanged(); }
	void ApplyVisible();
	void Focus();
	bool IsDocument(const std::wstring& address) const { return !document.empty() && address.find(document) != std::wstring::npos; }
	std::wstring Source() const { return Read(view.Get(), &ICoreWebView2::get_Source); }
	void Download(ICoreWebView2DownloadStartingEventArgs* args);
	void Fetched(const std::wstring& path, const std::wstring& source);
	void ContextMenu(ICoreWebView2ContextMenuRequestedEventArgs* args);
	void Key(ICoreWebView2AcceleratorKeyPressedEventArgs* args);
};

void Browser::Relay::PageChanged()
{
	const std::shared_ptr<Front> front = m_Front;
	const PageState page = state->Page();
	const unsigned order = handled;
	Thread().Answer([front, page, order]
	{
		// News from before the window's last wish would undo it. There is more to come.
		if (front->events == NULL || order != front->asked)
			return;
		front->page = page;
		front->events->PageChanged();
	});
}

PageState Browser::State::Page() const
{
	PageState page;
	const std::wstring source = pending.empty() ? Source() : pending;
	page.address = IsDocument(source) ? documentSource : source == L"about:blank" ? std::wstring() : source;
	page.title = Read(view.Get(), &ICoreWebView2::get_DocumentTitle);
	BOOL can = FALSE;
	page.back = view != nullptr && SUCCEEDED(view->get_CanGoBack(&can)) && can;
	page.forward = view != nullptr && SUCCEEDED(view->get_CanGoForward(&can)) && can;
	page.loading = loading || fetching != nullptr || (view == nullptr && !pending.empty());
	page.zoom = zoom;
	return page;
}

void Browser::State::Navigate(const std::wstring& address)
{
	const bool first = view == nullptr && pending.empty();
	pending = address;
	if (view != nullptr)
	{
		if (fetching != nullptr)
			fetching->Cancel();
		fetching.Reset();
		view->Navigate(address.c_str());
	}
	else if (first)
		Start();
}

void Browser::State::Stop()
{
	if (fetching != nullptr)
		fetching->Cancel();
	fetching.Reset();
	if (view != nullptr)
	{
		pending.clear();
		view->Stop();
	}
}

void Browser::State::SetBounds(const RECT& wanted)
{
	bounds = wanted;
	const int width = bounds.right - bounds.left;
	const int height = bounds.bottom - bounds.top;
	if (host != NULL)
		SetWindowPos(host, NULL, bounds.left, bounds.top, width, height, SWP_NOACTIVATE | SWP_NOZORDER);
	if (controller != nullptr)
		controller->put_Bounds({ 0, 0, width, height });
}

// Windows hands the keyboard to the host when a page next to it is closed or hidden. It is
// of no use there.
LRESULT CALLBACK Browser::State::HostProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	State* const state = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
	if (message == WM_SETFOCUS && state != nullptr && state->visible)
	{
		state->Focus();
		return 0;
	}
	return DefWindowProcW(window, message, wParam, lParam);
}

void Browser::State::Start()
{
	WNDCLASSW info = {};
	info.lpfnWndProc = &State::HostProcedure;
	info.hInstance = GetModuleHandleW(NULL);
	info.hCursor = LoadCursorW(NULL, IDC_ARROW);
	info.lpszClassName = kHostClass;
	if (GetClassInfoW(info.hInstance, kHostClass, &info) == FALSE)
	{
		info.hbrBackground = CreateSolidBrush(kThemePage);
		RegisterClassW(&info);
	}
	host = CreateWindowExW(0, kHostClass, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
		0, 0, 0, 0, parent, NULL, info.hInstance, NULL);
	if (host == NULL)
	{
		Fail(HRESULT_FROM_WIN32(GetLastError()));
		return;
	}
	SetWindowLongPtrW(host, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
	SetBounds(bounds);

	const std::shared_ptr<State> self = shared_from_this();
	WithEnvironment([self](HRESULT result, ICoreWebView2Environment* made)
	{
		if (self->events == NULL)
			return;
		if (SUCCEEDED(result) && made != NULL)
		{
			self->environment = made;
			result = made->CreateCoreWebView2Controller(self->host,
				Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
					[self](HRESULT outcome, ICoreWebView2Controller* controller) -> HRESULT
					{
						self->Created(outcome, controller);
						return S_OK;
					}).Get());
		}
		if (FAILED(result))
			self->Fail(result);
	});
}

void Browser::State::Fail(HRESULT result)
{
	// With the processes gone or never started, the next try has to begin from nothing.
	ForgetEnvironment();
	if (events == NULL)
		return;
	const bool missing = result == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
	wchar_t code[16];
	swprintf_s(code, L"0x%08lX", static_cast<unsigned long>(result));
	events->BrowserFailed(missing ? L"The Microsoft Edge WebView2 Runtime is not installed on this computer."
		: std::wstring(L"The Microsoft Edge WebView2 Runtime did not start. Error ") + code, missing);
}

void Browser::State::Created(HRESULT result, ICoreWebView2Controller* made)
{
	if (events == NULL)
	{
		if (made != NULL)
			made->Close();
		return;
	}
	if (SUCCEEDED(result) && made != NULL)
		result = made->get_CoreWebView2(&view);
	if (FAILED(result) || made == NULL)
	{
		Fail(FAILED(result) ? result : E_FAIL);
		return;
	}
	controller = made;

	ComPtr<ICoreWebView2Settings> settings;
	if (SUCCEEDED(view->get_Settings(&settings)))
	{
		// Pages have no business with the plugin.
		settings->put_AreHostObjectsAllowed(FALSE);
		settings->put_IsWebMessageEnabled(FALSE);
	}
	Listen();
	controller->put_ZoomFactor(zoom);
	SetBounds(bounds);
	ApplyVisible();
	if (!pending.empty())
		view->Navigate(pending.c_str());
	Changed();

	// The user may have gone elsewhere while it was starting.
	if (focus && GetForegroundWindow() == GetAncestor(parent, GA_ROOT))
		Focus();
}

void Browser::State::Focus()
{
	focus = controller == nullptr;
	if (controller != nullptr && visible)
		controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

// The handlers hold on to the state, and the view to the handlers, until Close lets go.
void Browser::State::Listen()
{
	const std::shared_ptr<State> self = shared_from_this();
	EventRegistrationToken token;

	view->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
		[self](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT
		{
			self->loading = true;
			self->pending = Read(args, &ICoreWebView2NavigationStartingEventArgs::get_Uri);
			self->Changed();
			return S_OK;
		}).Get(), &token);
	view->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
		[self](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT
		{
			self->loading = false;
			if (self->fetching == nullptr)
				self->pending.clear();
			if (!self->visible)
				self->ApplyVisible();	// too busy to sleep until now
			self->Changed();
			return S_OK;
		}).Get(), &token);
	view->add_SourceChanged(Callback<ICoreWebView2SourceChangedEventHandler>(
		[self](ICoreWebView2*, ICoreWebView2SourceChangedEventArgs*) -> HRESULT
		{
			self->pending.clear();
			self->Changed();
			return S_OK;
		}).Get(), &token);
	view->add_HistoryChanged(Callback<ICoreWebView2HistoryChangedEventHandler>(
		[self](ICoreWebView2*, IUnknown*) -> HRESULT { self->Changed(); return S_OK; }).Get(), &token);
	view->add_DocumentTitleChanged(Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
		[self](ICoreWebView2*, IUnknown*) -> HRESULT { self->Changed(); return S_OK; }).Get(), &token);

	// As in any browser: a link for a new tab gets one, Ctrl and the middle button open it
	// behind this one, and Shift in a window.
	view->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>(
		[self](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT
		{
			args->put_Handled(TRUE);
			const std::wstring address = Read(args, &ICoreWebView2NewWindowRequestedEventArgs::get_Uri);
			BOOL clicked = FALSE;
			args->get_IsUserInitiated(&clicked);
			if (self->events == NULL || !clicked || !IsWeb(address))
				return S_OK;
			const bool shift = GetAsyncKeyState(VK_SHIFT) < 0;
			const bool behind = GetAsyncKeyState(VK_CONTROL) < 0 || GetAsyncKeyState(VK_MBUTTON) < 0;
			if (shift && !behind)
				self->events->WantsWindow(address);
			else
				self->events->WantsTab(address, shift || !behind);
			return S_OK;
		}).Get(), &token);

	view->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
		[self](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT
		{
			COREWEBVIEW2_PROCESS_FAILED_KIND kind;
			if (FAILED(args->get_ProcessFailedKind(&kind)) || self->events == NULL)
				return S_OK;
			if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED)
			{
				ForgetEnvironment();
				self->events->BrowserFailed(L"The browser has stopped.", false);
			}
			else if (kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED)
				self->events->BrowserFailed(L"The page has crashed.", false);
			return S_OK;	// the others recover by themselves
		}).Get(), &token);

	// Zooming by hand lasts until another site is opened, unless it is made the zoom of the
	// window.
	controller->add_ZoomFactorChanged(Callback<ICoreWebView2ZoomFactorChangedEventHandler>(
		[self](ICoreWebView2Controller* sender, IUnknown*) -> HRESULT
		{
			double now = 1.0;
			if (FAILED(sender->get_ZoomFactor(&now)) || std::fabs(now - self->zoom) < 0.001)
				return S_OK;
			if (!self->loading)
				self->zoom = now;
			sender->put_ZoomFactor(self->zoom);
			self->Changed();
			return S_OK;
		}).Get(), &token);
	controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
		[self](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT
		{
			self->Key(args);
			return S_OK;
		}).Get(), &token);

	ComPtr<ICoreWebView2_4> downloads;
	if (SUCCEEDED(view.As(&downloads)))
		downloads->add_DownloadStarting(Callback<ICoreWebView2DownloadStartingEventHandler>(
			[self](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT
			{
				self->Download(args);
				return S_OK;
			}).Get(), &token);
	ComPtr<ICoreWebView2_11> menus;
	if (SUCCEEDED(view.As(&menus)))
		menus->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(
			[self](ICoreWebView2*, ICoreWebView2ContextMenuRequestedEventArgs* args) -> HRESULT
			{
				self->ContextMenu(args);
				return S_OK;
			}).Get(), &token);
}

void Browser::State::Close()
{
	events = NULL;
	if (fetching != nullptr)
		fetching->Cancel();
	fetching.Reset();
	if (controller != nullptr)
		controller->Close();
	view.Reset();
	controller.Reset();
	environment.Reset();
	if (host != NULL)
	{
		SetWindowLongPtrW(host, GWLP_USERDATA, 0);
		DestroyWindow(host);
	}
	host = NULL;
}

void Browser::State::ApplyVisible()
{
	if (controller == nullptr)
		return;
	BOOL now = FALSE;
	controller->get_IsVisible(&now);
	if ((now != FALSE) != visible)
		controller->put_IsVisible(visible);	// this also wakes it
	ShowWindow(host, visible ? SW_SHOWNA : SW_HIDE);
	if (visible)
		controller->NotifyParentWindowPositionChanged();	// not told while it was out of sight
	if (visible || fetching != nullptr || loading || !pending.empty())
		return;
	ComPtr<ICoreWebView2_3> sleeper;
	if (SUCCEEDED(view.As(&sleeper)))
		sleeper->TrySuspend(Callback<ICoreWebView2TrySuspendCompletedHandler>(
			[](HRESULT, BOOL) -> HRESULT { return S_OK; }).Get());
}

// ---- PDFs that come as downloads -------------------------------------------------------

void Browser::State::Download(ICoreWebView2DownloadStartingEventArgs* args)
{
	ComPtr<ICoreWebView2DownloadOperation> operation;
	if (events == NULL || FAILED(args->get_DownloadOperation(&operation)))
		return;
	const std::wstring source = Read(operation.Get(), &ICoreWebView2DownloadOperation::get_Uri);
	const std::wstring type = Read(operation.Get(), &ICoreWebView2DownloadOperation::get_MimeType);
	const std::wstring target = Read(args, &ICoreWebView2DownloadStartingEventArgs::get_ResultFilePath);

	// Saving the PDF that is open is a download too, and is what the user wants.
	if (!IsWeb(source) || !IsPdf(type, target) || SameAddress(source, Source()))
		return;

	static unsigned s_Count = 0;
	const std::wstring folder = DocumentsFolder() + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"-"
		+ std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(++s_Count);
	std::error_code error;
	std::filesystem::create_directories(folder, error);
	std::wstring name = PathFindFileNameW(target.c_str());
	if (error || name.empty())
		return;
	if (Lower(PathFindExtensionW(name.c_str())) != L".pdf")
		name += L".pdf";
	const std::wstring path = folder + L"\\" + name;
	if (FAILED(args->put_ResultFilePath(path.c_str())))
		return;
	args->put_Handled(TRUE);	// no download bubble

	if (fetching != nullptr)
		fetching->Cancel();
	fetching = operation;
	pending = source;
	const std::shared_ptr<State> self = shared_from_this();
	EventRegistrationToken token;
	operation->add_StateChanged(Callback<ICoreWebView2StateChangedEventHandler>(
		[self, path, source](ICoreWebView2DownloadOperation* sender, IUnknown*) -> HRESULT
		{
			COREWEBVIEW2_DOWNLOAD_STATE state;
			if (self->fetching.Get() != sender || FAILED(sender->get_State(&state)) || state == COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS)
				return S_OK;
			self->fetching.Reset();
			if (state == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED)
				self->Fetched(path, source);
			else
			{
				self->pending.clear();
				if (self->events != NULL)
					self->events->BrowserNote(L"The PDF could not be fetched: " + source);
			}
			self->Changed();
			return S_OK;
		}).Get(), &token);
	Changed();
}

void Browser::State::Fetched(const std::wstring& path, const std::wstring& source)
{
	const std::wstring folder = path.substr(0, path.find_last_of(L'\\'));
	document = PathFindFileNameW(folder.c_str());
	documentSource = source;
	if (view != nullptr)
		view->Navigate(ToAddress(path).c_str());
}

// ---- menu and keys ---------------------------------------------------------------------

// Puts the plugin's own entries on top of the menu that Edge has for the place clicked.
void Browser::State::ContextMenu(ICoreWebView2ContextMenuRequestedEventArgs* args)
{
	ComPtr<ICoreWebView2Environment9> maker;
	ComPtr<ICoreWebView2ContextMenuItemCollection> items;
	ComPtr<ICoreWebView2ContextMenuTarget> target;
	if (environment == nullptr || FAILED(environment.As(&maker)) || FAILED(args->get_MenuItems(&items)) || FAILED(args->get_ContextMenuTarget(&target)))
		return;

	const std::shared_ptr<State> self = shared_from_this();
	UINT32 position = 0;
	const auto add = [&](const wchar_t* label, std::function<void()> action)
	{
		ComPtr<ICoreWebView2ContextMenuItem> item;
		EventRegistrationToken token;
		if (FAILED(maker->CreateContextMenuItem(label, NULL,
				action ? COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_COMMAND : COREWEBVIEW2_CONTEXT_MENU_ITEM_KIND_SEPARATOR, &item)))
			return;
		if (action)
			item->add_CustomItemSelected(Callback<ICoreWebView2CustomItemSelectedEventHandler>(
				[self, action](ICoreWebView2ContextMenuItem*, IUnknown*) -> HRESULT
				{
					if (self->events != NULL)
						action();
					return S_OK;
				}).Get(), &token);
		items->InsertValueAtIndex(position++, item.Get());
	};

	const std::wstring link = Read(target.Get(), &ICoreWebView2ContextMenuTarget::get_LinkUri);
	State* const state = this;	// kept alive by self
	if (IsWeb(link))
	{
		const std::wstring name = Trim(Read(target.Get(), &ICoreWebView2ContextMenuTarget::get_LinkText));
		add(L"Open link in new tab", [state, link] { state->events->WantsTab(link, false); });
		add(L"Open link in new mini window", [state, link] { state->events->WantsWindow(link); });
		add(L"Bookmark link...", [state, link, name] { state->events->WantsBookmark(link, name); });
	}
	else
		add(L"Bookmark this page...", [state] { state->events->WantsBookmark(std::wstring(), std::wstring()); });
	add(L"", nullptr);
}

void Browser::State::Key(ICoreWebView2AcceleratorKeyPressedEventArgs* args)
{
	COREWEBVIEW2_KEY_EVENT_KIND kind;
	UINT key = 0;
	if (events == NULL || FAILED(args->get_KeyEventKind(&kind)) || FAILED(args->get_VirtualKey(&key))
		|| kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN)
		return;
	const bool shift = GetKeyState(VK_SHIFT) < 0;
	const bool control = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
	if (key == VK_ESCAPE)
		events->WantsLeave();	// the page gets it as well
	else if (control && key == VK_TAB)
	{
		args->put_Handled(TRUE);
		events->PressedTabKey(shift ? TabKey::Previous : TabKey::Next);
	}
	else if (control && !shift && (key == 'T' || key == 'W'))
	{
		args->put_Handled(TRUE);
		events->PressedTabKey(key == 'T' ? TabKey::New : TabKey::Close);
	}
	else if (control && !shift && (key == 'D' || key == 'L'))
	{
		args->put_Handled(TRUE);
		if (key == 'D')
			events->WantsBookmark(std::wstring(), std::wstring());
		else
			events->WantsAddressBar();
	}
}

// ---- the window's side -----------------------------------------------------------------

Browser::Browser(HWND parent, BrowserEvents& events)
	: m_Front(std::make_shared<Front>())
	, m_State(std::make_shared<State>(m_Front))
{
	m_Front->events = &events;
	m_State->parent = parent;
	Thread().Start();
}

Browser::~Browser()
{
	// Waits, because the window that the page is in is about to go. Close lets go of all that
	// has to be released on that thread, so it does not matter who drops the state last.
	m_Front->events = NULL;
	std::shared_ptr<State> state = std::move(m_State);
	Thread().DoAndWait([state] { state->Close(); });
}

void Browser::Shutdown()
{
	Thread().Do([]
	{
		s_Waiting.clear();
		s_Asked = false;	// no answer comes once the thread has ended
		ForgetEnvironment();
	});
	Thread().Stop();
}

// Has something done that changes what the page is like, and reports back after it.
void Browser::Ask(std::function<void(State&)> action)
{
	const std::shared_ptr<State> state = m_State;
	const unsigned order = ++m_Front->asked;
	if (!Thread().Do([state, order, action]
		{
			state->relay.handled = order;
			action(*state);
			state->Changed();
		}))
		m_Front->events->BrowserFailed(L"The browser could not be started.", false);
}

// Has something done that the page does not notice.
void Browser::Tell(std::function<void(State&)> action)
{
	const std::shared_ptr<State> state = m_State;
	Thread().Do([state, action] { action(*state); });
}

void Browser::Navigate(const std::wstring& address)
{
	m_Front->page.address = address;
	m_Front->page.loading = true;
	Ask([address](State& state) { state.Navigate(address); });
}

void Browser::Back()
{
	Ask([](State& state) { if (state.view != nullptr) state.view->GoBack(); });
}

void Browser::Forward()
{
	Ask([](State& state) { if (state.view != nullptr) state.view->GoForward(); });
}

void Browser::Reload()
{
	Ask([](State& state) { if (state.view != nullptr) state.view->Reload(); });
}

void Browser::Stop()
{
	Ask([](State& state) { state.Stop(); });
}

void Browser::SetZoom(double zoom)
{
	m_Front->page.zoom = zoom;
	Ask([zoom](State& state)
	{
		state.zoom = zoom;
		if (state.controller != nullptr)
			state.controller->put_ZoomFactor(zoom);
	});
}

void Browser::SetBounds(const RECT& bounds)
{
	if (EqualRect(&bounds, &m_Bounds))
		return;
	m_Bounds = bounds;
	Tell([bounds](State& state) { state.SetBounds(bounds); });
}

void Browser::SetVisible(bool visible)
{
	if (visible == m_Visible)
		return;
	m_Visible = visible;
	Tell([visible](State& state)
	{
		state.visible = visible;
		state.focus = state.focus && visible;
		state.ApplyVisible();
	});
}

void Browser::Moved()
{
	Tell([](State& state) { if (state.controller != nullptr) state.controller->NotifyParentWindowPositionChanged(); });
}

void Browser::Focus()
{
	Tell([](State& state) { state.Focus(); });
}

std::wstring Browser::Address() const { return m_Front->page.address; }
std::wstring Browser::Title() const { return m_Front->page.title; }
bool Browser::CanGoBack() const { return m_Front->page.back; }
bool Browser::CanGoForward() const { return m_Front->page.forward; }
bool Browser::IsLoading() const { return m_Front->page.loading; }
double Browser::Zoom() const { return m_Front->page.zoom; }

} // namespace ESWebView
