#include "TextField.hpp"

#include "Theme.hpp"

#include <commctrl.h>

#include <algorithm>

namespace ESWebView
{
namespace
{

const int kTextHeight = 16;

// All fields live on EuroScope's thread, and only one can have the keyboard.
HHOOK s_Hook = NULL;
HWND s_Focused = NULL;

HMODULE ThisModule()
{
	HMODULE module = NULL;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>(&ThisModule), &module);
	return module;
}

} // namespace

TextField::~TextField()
{
	if (m_Window != NULL)
		DestroyWindow(m_Window);
}

void TextField::Create(HWND parent, HFONT font, const wchar_t* hint)
{
	m_Window = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, kTextHeight, parent, NULL, ThisModule(), NULL);
	if (m_Window == NULL)
		return;
	SetWindowSubclass(m_Window, &TextField::Procedure, 1, reinterpret_cast<DWORD_PTR>(this));
	SendMessageW(m_Window, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
	SendMessageW(m_Window, EM_SETLIMITTEXT, 4000, 0);
	m_Hint = hint;
}

std::wstring TextField::Text() const
{
	std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(m_Window)) + 1, L'\0');
	text.resize(static_cast<std::size_t>(GetWindowTextW(m_Window, &text[0], static_cast<int>(text.size()))));
	return text;
}

void TextField::SetText(const std::wstring& text)
{
	if (Text() != text)
		SetWindowTextW(m_Window, text.c_str());
}

void TextField::Place(const RECT& box)
{
	const int top = (box.top + box.bottom - kTextHeight) / 2;
	const int width = std::max(0, static_cast<int>(box.right - box.left) - 10);
	SetWindowPos(m_Window, NULL, box.left + 5, top, width, kTextHeight, SWP_NOACTIVATE | SWP_NOZORDER | SWP_SHOWWINDOW);
}

void TextField::Hide()
{
	if (m_Window != NULL)
		ShowWindow(m_Window, SW_HIDE);
}

void TextField::Focus()
{
	SetFocus(m_Window);
	SendMessageW(m_Window, EM_SETSEL, 0, -1);
}

LRESULT CALLBACK TextField::Hook(int code, WPARAM wParam, LPARAM lParam)
{
	MSG* const message = reinterpret_cast<MSG*>(lParam);
	if (code == HC_ACTION && wParam == PM_REMOVE && message->hwnd != NULL && message->hwnd == s_Focused
		&& (message->message == WM_KEYDOWN || message->message == WM_KEYUP || message->message == WM_CHAR || message->message == WM_DEADCHAR))
	{
		const MSG key = *message;
		message->message = WM_NULL;
		message->wParam = 0;
		message->lParam = 0;
		TranslateMessage(&key);
		DispatchMessageW(&key);
	}
	return CallNextHookEx(s_Hook, code, wParam, lParam);
}

LRESULT CALLBACK TextField::Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data)
{
	TextField* const self = reinterpret_cast<TextField*>(data);
	const auto tell = [&](Key key) { PostMessageW(GetParent(window), kMessageField, key, reinterpret_cast<LPARAM>(window)); };
	const bool control = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
	switch (message)
	{
	case WM_SETFOCUS:
		InvalidateRect(window, NULL, TRUE);
		s_Focused = window;
		if (s_Hook == NULL)
			s_Hook = SetWindowsHookExW(WH_GETMESSAGE, &TextField::Hook, NULL, GetCurrentThreadId());
		break;
	case WM_KILLFOCUS:
		InvalidateRect(window, NULL, TRUE);
		if (s_Focused == window)
			s_Focused = NULL;
		if (s_Focused == NULL && s_Hook != NULL)
		{
			UnhookWindowsHookEx(s_Hook);
			s_Hook = NULL;
		}
		break;
	case WM_PAINT:
	{
		// The hint that Windows can draw needs a version of the controls that EuroScope does not load.
		const LRESULT result = DefSubclassProc(window, message, wParam, lParam);
		if (GetWindowTextLengthW(window) == 0 && GetFocus() != window)
		{
			const HDC dc = GetDC(window);
			RECT box;
			GetClientRect(window, &box);
			SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0)));
			SetBkMode(dc, TRANSPARENT);
			SetTextColor(dc, kThemeOff);
			DrawTextW(dc, self->m_Hint.c_str(), -1, &box, DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
			ReleaseDC(window, dc);
		}
		return result;
	}
	case WM_LBUTTONDOWN:
		// The first click selects everything, to type over it.
		if (GetFocus() != window)
		{
			self->Focus();
			return 0;
		}
		break;
	case WM_KEYDOWN:
		if (wParam == VK_RETURN)
			tell(Enter);
		else if (wParam == VK_ESCAPE)
			tell(Escape);
		else if (wParam == VK_TAB)
			tell(GetKeyState(VK_SHIFT) < 0 ? (control ? PreviousTab : Previous) : (control ? NextTab : Next));
		else if (control && (wParam == 'T' || wParam == 'W'))
			tell(wParam == 'T' ? NewTab : CloseTab);
		else if (wParam == 'A' && control)
			SendMessageW(window, EM_SETSEL, 0, -1);
		else
			break;
		return 0;
	case WM_CHAR:
		// Taken care of above. The control itself would only beep.
		if (wParam == VK_RETURN || wParam == VK_ESCAPE || wParam == VK_TAB || wParam == 1
			|| wParam == 'T' - 'A' + 1 || wParam == 'W' - 'A' + 1)
			return 0;
		break;
	case WM_NCDESTROY:
		if (s_Focused == window)
			s_Focused = NULL;
		self->m_Window = NULL;
		RemoveWindowSubclass(window, &TextField::Procedure, id);
		break;
	default:
		break;
	}
	return DefSubclassProc(window, message, wParam, lParam);
}

} // namespace ESWebView
