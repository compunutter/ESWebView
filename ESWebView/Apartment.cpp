#include "Apartment.hpp"

#include <objbase.h>
#include <process.h>

#include <memory>

namespace ESWebView
{
namespace
{

const wchar_t kClassName[] = L"ESWebViewCalls";
const UINT kMessageCall = WM_APP + 1;
const DWORD kPatience = 5000;	// with a browser that no longer answers

HMODULE Module()
{
	HMODULE module = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&RunInApartment), &module);
	return module;
}

LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (message != kMessageCall)
		return DefWindowProcW(window, message, wParam, lParam);
	const std::unique_ptr<std::function<void()>> action(reinterpret_cast<std::function<void()>*>(lParam));
	(*action)();
	return 0;
}

HWND MakeWindow()
{
	WNDCLASSW info = {};
	info.lpfnWndProc = &Procedure;
	info.hInstance = Module();
	info.lpszClassName = kClassName;
	RegisterClassW(&info);	// fails if it is there already, which is fine
	return CreateWindowExW(0, kClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, Module(), NULL);
}

bool Post(HWND window, std::function<void()> action)
{
	std::unique_ptr<std::function<void()>> call = std::make_unique<std::function<void()>>(std::move(action));
	if (window == NULL || !PostMessageW(window, kMessageCall, 0, reinterpret_cast<LPARAM>(call.get())))
		return false;
	call.release();
	return true;
}

struct Beginning
{
	HANDLE ready;
	DPI_AWARENESS_CONTEXT scaling;	// of EuroScope's thread, which the windows have to share
	HWND window;
};

struct Errand
{
	const std::function<void()>* action;
	DPI_AWARENESS_CONTEXT scaling;
};

unsigned __stdcall RunErrand(void* data)
{
	const Errand& errand = *static_cast<const Errand*>(data);
	SetThreadDpiAwarenessContext(errand.scaling);
	const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	(*errand.action)();
	if (SUCCEEDED(com))
		CoUninitialize();
	return 0;
}

} // namespace

bool WaitQuietly(HANDLE object, DWORD limit)
{
	const ULONGLONG end = GetTickCount64() + limit;
	for (;;)
	{
		const ULONGLONG now = GetTickCount64();
		const DWORD result = MsgWaitForMultipleObjects(1, &object, FALSE, now < end ? static_cast<DWORD>(end - now) : 0, QS_SENDMESSAGE);
		if (result == WAIT_OBJECT_0)
			return true;
		if (result != WAIT_OBJECT_0 + 1)
			return false;
		MSG message;
		PeekMessageW(&message, NULL, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
	}
}

void RunInApartment(const std::function<void()>& action)
{
	Errand errand = { &action, GetThreadDpiAwarenessContext() };
	const HANDLE thread = reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &RunErrand, &errand, 0, NULL));
	if (thread == NULL)
		return;
	bool quit = false;
	int code = 0;
	while (MsgWaitForMultipleObjects(1, &thread, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
	{
		MSG message;
		while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE))
		{
			if (message.message == WM_QUIT)
			{
				quit = true;
				code = static_cast<int>(message.wParam);
				continue;
			}
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}
	}
	CloseHandle(thread);
	if (quit)
		PostQuitMessage(code);
}

unsigned __stdcall Apartment::Run(void* start)
{
	Beginning* const beginning = static_cast<Beginning*>(start);
	SetThreadDpiAwarenessContext(beginning->scaling);
	const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	const HWND window = SUCCEEDED(com) ? MakeWindow() : NULL;
	beginning->window = window;
	SetEvent(beginning->ready);		// and with that, the beginning is gone
	if (window != NULL)
	{
		MSG message;
		while (GetMessageW(&message, NULL, 0, 0) > 0)
		{
			TranslateMessage(&message);
			DispatchMessageW(&message);
		}
		DestroyWindow(window);
	}
	if (SUCCEEDED(com))
		CoUninitialize();
	return 0;
}

bool Apartment::Start()
{
	if (m_Thread != NULL)
		return true;
	Beginning beginning = { CreateEventW(NULL, TRUE, FALSE, NULL), GetThreadDpiAwarenessContext(), NULL };
	m_Here = MakeWindow();
	if (m_Here != NULL && beginning.ready != NULL)
		m_Thread = reinterpret_cast<HANDLE>(_beginthreadex(NULL, 0, &Apartment::Run, &beginning, 0, NULL));
	if (m_Thread != NULL)
		WaitForSingleObject(beginning.ready, INFINITE);
	if (beginning.ready != NULL)
		CloseHandle(beginning.ready);
	m_There = beginning.window;
	if (m_There == NULL)
		Stop();
	return m_There != NULL;
}

void Apartment::Stop()
{
	if (m_Thread != NULL)
	{
		Post(m_There, [] { PostQuitMessage(0); });
		WaitQuietly(m_Thread, kPatience);
		CloseHandle(m_Thread);
	}
	m_Thread = NULL;
	m_There = NULL;
	if (m_Here != NULL)
	{
		// Answers that are still on their way.
		MSG message;
		while (PeekMessageW(&message, m_Here, kMessageCall, kMessageCall, PM_REMOVE))
			DispatchMessageW(&message);
		DestroyWindow(m_Here);
	}
	m_Here = NULL;
}

bool Apartment::Do(std::function<void()> action)
{
	return Post(m_There, std::move(action));
}

void Apartment::DoAndWait(std::function<void()> action)
{
	// Shared, because it has to outlast a wait that is given up.
	const std::shared_ptr<void> done(CreateEventW(NULL, TRUE, FALSE, NULL), [](void* event) { if (event != NULL) CloseHandle(event); });
	if (Do([action, done] { action(); SetEvent(done.get()); }) && done != nullptr)
		WaitQuietly(done.get(), kPatience);
}

void Apartment::Answer(std::function<void()> action)
{
	Post(m_Here, std::move(action));
}

} // namespace ESWebView
