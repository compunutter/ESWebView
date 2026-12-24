#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

namespace ESWebView
{

// A line to type in, in the colours of the mini window. The parent gets kMessageField for the
// keys that mean something to it, draws the box around the field, and colours the field when
// it is asked to with WM_CTLCOLOREDIT.
//
// EuroScope looks at every key on its way to a window of its thread and sends it to its
// command line. While a field has the keyboard, a hook takes the keys before EuroScope can.
class TextField
{
public:
	enum Key { Enter = 1, Escape, Next, Previous, NewTab, CloseTab, NextTab, PreviousTab };	// wParam of the message; lParam is Window()
	static const UINT kMessageField = WM_APP + 10;

	TextField() = default;
	~TextField();
	TextField(const TextField&) = delete;
	TextField& operator=(const TextField&) = delete;

	void Create(HWND parent, HFONT font, const wchar_t* hint);
	HWND Window() const { return m_Window; }

	std::wstring Text() const;
	void SetText(const std::wstring& text);
	void Place(const RECT& box);	// the box is drawn by the parent, the text goes inside
	void Hide();
	void Focus();					// with all of its text selected
	bool HasFocus() const { return m_Window != NULL && GetFocus() == m_Window; }

private:
	static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR data);
	static LRESULT CALLBACK Hook(int code, WPARAM wParam, LPARAM lParam);

	HWND m_Window = NULL;
	std::wstring m_Hint;
};

} // namespace ESWebView
