#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace ESWebView
{

// Finds a place for a window that leaves the title bars of the others free: the given one, or
// a few steps down and to the right of it, starting again at the far side when the client
// area ends.
inline RECT FreePlace(const RECT& wanted, const std::vector<RECT>& taken, const RECT& client)
{
	const LONG step = 28;
	const LONG width = wanted.right - wanted.left;
	const LONG height = wanted.bottom - wanted.top;
	const LONG roomX = std::max(1L, client.right - width + 1);
	const LONG roomY = std::max(1L, client.bottom - height + 1);

	const LONG left = std::max(0L, std::min(wanted.left, roomX - 1));
	const LONG top = std::max(0L, std::min(wanted.top, roomY - 1));

	RECT place = wanted;
	for (LONG i = 0; i < 200; ++i)
	{
		place.left = (left + i * step) % roomX;
		place.top = (top + i * step) % roomY;
		const bool free = std::none_of(taken.begin(), taken.end(), [&](const RECT& other)
			{ return std::abs(other.left - place.left) < step && std::abs(other.top - place.top) < step; });
		if (free)
			break;
	}
	place.right = place.left + width;
	place.bottom = place.top + height;
	return place;
}

// How the tabs of a window share the strip. They shrink as there are more, down to a width
// that can still be read. After that only some of them fit.
struct TabStrip
{
	int first = 0;		// of those that fit
	int count = 0;
	int width = 0;		// of each
};

inline TabStrip FitTabs(int room, int count, int first)
{
	const int least = 70;
	const int most = 170;
	TabStrip strip;
	strip.count = std::min(count, std::max(1, room / least));
	strip.first = std::max(0, std::min(first, count - strip.count));
	strip.width = strip.count == 0 ? 0 : std::min(most, std::max(0, room) / strip.count);
	return strip;
}

} // namespace ESWebView
