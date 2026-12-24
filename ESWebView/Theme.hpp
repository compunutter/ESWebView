#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ESWebView
{

// The colours of everything around the web page.
const COLORREF kThemeFrame = RGB(70, 78, 90);
const COLORREF kThemeBar = RGB(38, 43, 51);
const COLORREF kThemeButton = RGB(62, 70, 83);
const COLORREF kThemePage = RGB(27, 30, 36);
const COLORREF kThemeHover = RGB(48, 56, 70);
const COLORREF kThemeText = RGB(218, 222, 228);
const COLORREF kThemeDim = RGB(146, 153, 165);
const COLORREF kThemeOff = RGB(98, 104, 114);
const COLORREF kThemeAccent = RGB(112, 172, 232);

inline void FillBox(HDC dc, const RECT& box, COLORREF color)
{
	SetDCBrushColor(dc, color);
	FillRect(dc, &box, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

} // namespace ESWebView
