#include "PickerList.hpp"

#include "Theme.hpp"

#include <algorithm>

namespace ESWebView
{
namespace
{

const int kRowHeight = 22;
const int kMargin = 10;
const int kScrollWidth = 4;
const int kTitleTop = 8;
const int kTitleHeight = 18;

void Write(HDC dc, const std::wstring& text, RECT box, COLORREF color, UINT format)
{
	SetTextColor(dc, color);
	DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &box, format | DT_NOPREFIX);
}

} // namespace

void PickerList::Set(const std::wstring& title, const std::wstring& text, std::vector<PickerRow> rows, int room)
{
	m_Title = title;
	m_Text = text;
	m_Rows = std::move(rows);
	m_RoomHeight = room;
	m_First = 0;
	m_Hover = -1;
	SetRectEmpty(&m_List);
}

int PickerList::LastFirst() const
{
	const int shown = std::max(1, static_cast<int>(m_List.bottom - m_List.top) / kRowHeight);
	return std::max(0, static_cast<int>(m_Rows.size()) - shown);
}

void PickerList::Layout(HDC dc, const RECT& area, HFONT font)
{
	LONG top = area.top + kTitleTop + kTitleHeight;
	if (!m_Text.empty())
	{
		// Addresses have no blanks to break at, which is what DT_EDITCONTROL is for.
		RECT needed = { area.left + kMargin, top, area.right - kMargin, area.bottom };
		const HGDIOBJ old = SelectObject(dc, font);
		DrawTextW(dc, m_Text.c_str(), static_cast<int>(m_Text.size()), &needed,
			DT_WORDBREAK | DT_EDITCONTROL | DT_CALCRECT | DT_NOPREFIX);
		SelectObject(dc, old);
		top = needed.bottom;
	}
	top += 6;
	m_Room = { area.left + kMargin, top, area.right - kMargin, top + m_RoomHeight };
	if (m_RoomHeight > 0)
		top += m_RoomHeight + 6;
	m_List = { area.left, std::min(top, area.bottom), area.right, area.bottom };
	m_First = std::min(m_First, LastFirst());
}

void PickerList::Draw(HDC dc, const RECT& area, HFONT font, HFONT bold)
{
	Layout(dc, area, font);
	const int saved = SaveDC(dc);
	IntersectClipRect(dc, area.left, area.top, area.right, area.bottom);
	FillBox(dc, area, kThemePage);
	SetBkMode(dc, TRANSPARENT);
	SetTextAlign(dc, TA_LEFT | TA_TOP);

	RECT box = { area.left + kMargin, area.top + kTitleTop, area.right - kMargin, area.bottom };
	SelectObject(dc, bold);
	Write(dc, m_Title, box, kThemeText, DT_SINGLELINE | DT_END_ELLIPSIS);
	box.top += kTitleHeight;
	SelectObject(dc, font);
	Write(dc, m_Text, box, kThemeDim, DT_WORDBREAK | DT_EDITCONTROL);

	const int count = static_cast<int>(m_Rows.size());
	int top = m_List.top;
	for (int i = m_First; i < count && top < m_List.bottom; ++i, top += kRowHeight)
	{
		const PickerRow& row = m_Rows[i];
		RECT line = { m_List.left, top, m_List.right, top + kRowHeight };
		if (i == m_Hover && row.enabled)
			FillBox(dc, line, kThemeHover);
		line.left += kMargin;
		line.right -= kMargin;

		if (!row.note.empty())
		{
			SIZE size;
			GetTextExtentPoint32W(dc, row.note.c_str(), static_cast<int>(row.note.size()), &size);
			Write(dc, row.note, line, row.enabled ? kThemeDim : kThemeOff, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
			line.right = std::max(line.left, line.right - size.cx - 8);
		}
		Write(dc, row.text, line, !row.enabled ? kThemeOff : row.action ? kThemeAccent : kThemeText,
			DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
	}

	const int last = LastFirst();
	if (last > 0)
	{
		const int height = m_List.bottom - m_List.top;
		const int thumb = std::max(12, height * (count - last) / count);
		const int offset = (height - thumb) * m_First / last;
		const RECT bar = { m_List.right - kScrollWidth, m_List.top + offset, m_List.right, m_List.top + offset + thumb };
		FillBox(dc, bar, kThemeFrame);
	}
	RestoreDC(dc, saved);
}

int PickerList::RowAt(int x, int y) const
{
	const POINT point = { x, y };
	if (!PtInRect(&m_List, point))
		return -1;
	const int row = m_First + (y - m_List.top) / kRowHeight;
	return row < static_cast<int>(m_Rows.size()) ? row : -1;
}

bool PickerList::Hover(int x, int y)
{
	const int row = RowAt(x, y);
	const bool changed = row != m_Hover;
	m_Hover = row;
	return changed;
}

bool PickerList::Leave()
{
	const bool changed = m_Hover >= 0;
	m_Hover = -1;
	return changed;
}

bool PickerList::Scroll(int rows)
{
	const int first = std::max(0, std::min(LastFirst(), m_First + rows));
	const bool changed = first != m_First;
	m_First = first;
	return changed;
}

bool PickerList::Pick(int x, int y, int& id) const
{
	const int row = RowAt(x, y);
	if (row < 0 || !m_Rows[row].enabled)
		return false;
	id = m_Rows[row].id;
	return true;
}

} // namespace ESWebView
