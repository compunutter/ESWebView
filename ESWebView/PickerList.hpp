#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <vector>

namespace ESWebView
{

struct PickerRow
{
	int id = 0;
	std::wstring text;
	std::wstring note;		// right aligned and dimmed
	bool enabled = true;
	bool action = false;	// does something rather than naming a bookmark
};

// The page a mini window shows when it has no web page: a heading, a line or two of
// explanation, and rows to click. Between the two there may be room for something else.
class PickerList
{
public:
	void Set(const std::wstring& title, const std::wstring& text, std::vector<PickerRow> rows, int room = 0);
	void SetText(const std::wstring& text) { m_Text = text; }

	// Works out where everything goes. Drawing does this too.
	void Layout(HDC dc, const RECT& area, HFONT font);
	void Draw(HDC dc, const RECT& area, HFONT font, HFONT bold);
	RECT Room() const { return m_Room; }

	// All of these return whether something visible changed.
	bool Hover(int x, int y);
	bool Leave();
	bool Scroll(int rows);

	// The id of the enabled row at a position.
	bool Pick(int x, int y, int& id) const;

private:
	int RowAt(int x, int y) const;
	int LastFirst() const;

	std::wstring m_Title;
	std::wstring m_Text;
	std::vector<PickerRow> m_Rows;
	int m_RoomHeight = 0;
	RECT m_Room = { 0, 0, 0, 0 };
	RECT m_List = { 0, 0, 0, 0 };	// where the rows are
	int m_First = 0;
	int m_Hover = -1;
};

} // namespace ESWebView
