/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// WindowSlotRows.cpp -- OpenCNC: rows for slots 9-16 on screens laid out for 8 slots (see the header).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/WindowSlotRows.h"

#include "Common/NameKeyGenerator.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

const Int kRows = 8;			///< rows in the original layouts
const Int kAddedRows = 8;		///< rows added (slots 9-16)
const Int kAllRows = kRows + kAddedRows;

struct SlotRowScreen
{
	const char *file;				///< layout file name (also the first part of its window names)
	const char *rows[12];			///< per-slot windows in rows: names without the slot number
	const char *markers[2];			///< per-slot windows the code places (start position markers)
	Bool fit;						///< in-game screen: the rows are fitted (FitSlotRows), not paged
	const char *pagerTemplate;		///< a push button of the screen to copy for ButtonSlotPage
	Int pagerRect[4];				///< where ButtonSlotPage goes (800x600 layout coordinates)
};

const SlotRowScreen kScreens[] =
{
	{
		"SkirmishGameOptionsMenu.wnd",
		{ "ComboBoxPlayer", "ComboBoxColor", "ComboBoxPlayerTemplate", "ComboBoxTeam", nullptr },
		{ "ButtonMapStartPosition", nullptr },
		FALSE,
		"ButtonReset",
		{ 150, 89, 194, 110 },
	},
	{
		// the map preview of the skirmish map selection
		"SkirmishMapSelectMenu.wnd",
		{ nullptr },
		{ "ButtonMapStartPosition", nullptr },
		FALSE,
		nullptr,
		{ 0, 0, 0, 0 },
	},
	{
		// skirmish and LAN load screen
		"MultiplayerLoadScreen.wnd",
		{ "StaticTextPlayer", "StaticTextSide", "StaticTextTeam", "ProgressLoad", nullptr },
		{ "ButtonMapStartPosition", nullptr },
		TRUE,
		nullptr,
		{ 0, 0, 0, 0 },
	},
	{
		"ScoreScreen.wnd",
		{ "StaticTextPlayer", "StaticTextObserver", "StaticTextUnitsBuilt", "StaticTextUnitsLost",
			"StaticTextUnitsDestroyed", "StaticTextBuildingsBuilt", "StaticTextBuildingsLost",
			"StaticTextBuildingsDestroyed", "StaticTextResources", "GameWindowWinner", nullptr },
		{ nullptr },
		TRUE,
		nullptr,
		{ 0, 0, 0, 0 },
	},
	{
		"Diplomacy.wnd",
		{ "StaticTextPlayer", "StaticTextSide", "StaticTextTeam", "StaticTextStatus", "ButtonMute",
			"ButtonUnMute", nullptr },
		{ nullptr },
		TRUE,
		nullptr,
		{ 0, 0, 0, 0 },
	},
	{
		// the observers' player list (two columns of 4 rows)
		"ControlBar.wnd",
		{ "ButtonPlayer", "StaticTextPlayer", nullptr },
		{ nullptr },
		TRUE,
		nullptr,
		{ 0, 0, 0, 0 },
	},
};

struct Block
{
	size_t first;		///< line of WINDOW
	size_t last;		///< line of its END
	std::string name;	///< the part of NAME after the ':'
};

std::string trim(const std::string &s)
{
	size_t a = s.find_first_not_of(" \t\r");
	if (a == std::string::npos)
		return std::string();
	size_t b = s.find_last_not_of(" \t\r");
	return s.substr(a, b - a + 1);
}

/// The windows of the layout: every WINDOW ... END block, with its name.
std::vector<Block> findBlocks(const std::vector<std::string> &lines)
{
	std::vector<Block> blocks;
	std::vector<size_t> open;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		const std::string t = trim(lines[i]);
		if (t == "WINDOW")
		{
			open.push_back(i);
		}
		else if (t == "END" && !open.empty())
		{
			Block b;
			b.first = open.back();
			b.last = i;
			open.pop_back();
			// the block's own NAME comes before any child window
			for (size_t j = b.first + 1; j < i; ++j)
			{
				const std::string u = trim(lines[j]);
				if (u == "WINDOW" || u == "CHILD")
					break;
				if (u.compare(0, 6, "NAME =") == 0)
				{
					size_t q1 = u.find('"');
					size_t q2 = u.rfind('"');
					if (q1 != std::string::npos && q2 > q1)
					{
						std::string full = u.substr(q1 + 1, q2 - q1 - 1);
						size_t colon = full.find(':');
						b.name = colon == std::string::npos ? full : full.substr(colon + 1);
					}
					break;
				}
			}
			blocks.push_back(b);
		}
	}
	return blocks;
}

const Block *findBlock(const std::vector<Block> &blocks, const std::string &name)
{
	for (size_t i = 0; i < blocks.size(); ++i)
		if (blocks[i].name == name)
			return &blocks[i];
	return nullptr;
}

/// UPPERLEFT y of a block, or -1.
Int blockTop(const std::vector<std::string> &lines, const Block &b)
{
	for (size_t i = b.first; i <= b.last; ++i)
	{
		size_t p = lines[i].find("UPPERLEFT:");
		if (p != std::string::npos)
		{
			Int x = 0, y = 0;
			if (sscanf(lines[i].c_str() + p + 10, "%d %d", &x, &y) == 2)
				return y;
		}
	}
	return -1;
}

/// A copy of block b: renamed (oldName -> newName), moved down by dy (or placed at rect when
/// rect is given), hidden.
std::vector<std::string> copyBlock(const std::vector<std::string> &lines, const Block &b,
	const std::string &oldName, const std::string &newName, Int dy, const Int *rect)
{
	std::vector<std::string> out;
	for (size_t i = b.first; i <= b.last; ++i)
	{
		std::string l = lines[i];
		const std::string t = trim(l);
		if (t.compare(0, 6, "NAME =") == 0)
		{
			size_t p = l.find(":" + oldName + "\"");
			if (p != std::string::npos)
				l.replace(p + 1, oldName.size(), newName);
		}
		else if (t.compare(0, 8, "STATUS =") == 0 && t.find("HIDDEN") == std::string::npos)
		{
			size_t semi = l.rfind(';');
			if (semi != std::string::npos)
				l.insert(semi, "+HIDDEN");
		}
		const char *keys[2] = { "UPPERLEFT:", "BOTTOMRIGHT:" };
		for (Int k = 0; k < 2; ++k)
		{
			size_t p = l.find(keys[k]);
			if (p == std::string::npos)
				continue;
			size_t start = p + strlen(keys[k]);
			Int x = 0, y = 0, n = 0;
			if (sscanf(l.c_str() + start, " %d %d%n", &x, &y, &n) != 2)
				continue;
			if (rect)
			{
				x = rect[k * 2];
				y = rect[k * 2 + 1];
			}
			else
			{
				y += dy;
			}
			char buf[64];
			snprintf(buf, sizeof(buf), " %d %d", x, y);
			l.replace(start, n, buf);
		}
		out.push_back(l);
	}
	return out;
}

const char *baseName(const char *path)
{
	const char *base = path;
	for (const char *c = path; *c; ++c)
		if (*c == '\\' || *c == '/')
			base = c + 1;
	return base;
}

const SlotRowScreen *findScreen(const char *layoutPath)
{
	MAYBE_UNUSED const char *base = baseName(layoutPath);
	for (size_t i = 0; i < ARRAY_SIZE(kScreens); ++i)
		if (_stricmp(base, kScreens[i].file) == 0)
			return &kScreens[i];
	return nullptr;
}

} // namespace

Bool LayoutHasSlotRows(const char *layoutPath)
{
	return findScreen(layoutPath) != nullptr;
}

Bool ExpandSlotRows(const char *layoutPath, const char *text, Int size, std::string &out)
{
	const SlotRowScreen *screen = findScreen(layoutPath);
	if (!screen)
		return FALSE;
	MAYBE_UNUSED const char *base = baseName(layoutPath);

	// lines, keeping the file's line ends
	std::string all(text, size);
	const std::string eol = all.find("\r\n") != std::string::npos ? "\r\n" : "\n";
	std::vector<std::string> lines;
	size_t pos = 0;
	while (pos < all.size())
	{
		size_t e = all.find('\n', pos);
		if (e == std::string::npos)
			e = all.size();
		std::string l = all.substr(pos, e - pos);
		if (!l.empty() && l.back() == '\r')
			l.pop_back();
		lines.push_back(l);
		pos = e + 1;
	}

	const std::vector<Block> blocks = findBlocks(lines);
	std::vector< std::vector<std::string> > insertAfter(lines.size());
	Int added = 0;

	// the per-slot windows: those in rows, then the markers
	std::vector<const char *> prefixes;
	std::vector<Bool> isRow;
	for (Int p = 0; screen->rows[p]; ++p)
	{
		prefixes.push_back(screen->rows[p]);
		isRow.push_back(TRUE);
	}
	for (Int p = 0; screen->markers[p]; ++p)
	{
		prefixes.push_back(screen->markers[p]);
		isRow.push_back(FALSE);
	}

	for (size_t p = 0; p < prefixes.size(); ++p)
	{
		const std::string prefix = prefixes[p];
		const Block *row[kRows] = {};
		Int top[kRows];
		Int last = -1;
		for (Int r = 0; r < kRows; ++r)
		{
			char name[96];
			snprintf(name, sizeof(name), "%s%d", prefix.c_str(), r);
			row[r] = findBlock(blocks, name);
			top[r] = row[r] ? blockTop(lines, *row[r]) : -1;
			if (row[r])
				last = r;
		}
		if (last < 0)
			continue;

		// the row pitch, for rows without their own window (row 0 of ComboBoxPlayer in skirmish,
		// where the local player's name is a text entry)
		Int pitch = 0;
		for (Int r = 0; r + 1 < kRows && pitch == 0; ++r)
			if (row[r] && row[r + 1] && top[r] >= 0 && top[r + 1] >= 0)
				pitch = top[r + 1] - top[r];

		std::vector<std::string> &target = insertAfter[row[last]->last];
		for (Int r = 0; r < kAddedRows; ++r)
		{
			const Int source = r < kRows ? r : kRows - 1;
			Int k = source;
			while (k < kRows && !row[k])
				++k;
			if (k >= kRows)
				continue;
			char oldName[96], newName[96];
			snprintf(oldName, sizeof(oldName), "%s%d", prefix.c_str(), k);
			snprintf(newName, sizeof(newName), "%s%d", prefix.c_str(), kRows + r);
			const Int dy = (k == source) ? 0 : -pitch * (k - source);
			std::vector<std::string> copy = copyBlock(lines, *row[k], oldName, newName, dy, nullptr);
			target.insert(target.end(), copy.begin(), copy.end());
			++added;
		}

		// in-game screens: the original rows once more, where they are, for FitSlotRows
		if (screen->fit && isRow[p])
		{
			for (Int r = 0; r < kRows; ++r)
			{
				if (!row[r])
					continue;
				char oldName[96], newName[96];
				snprintf(oldName, sizeof(oldName), "%s%d", prefix.c_str(), r);
				snprintf(newName, sizeof(newName), "%sHome%d", prefix.c_str(), r);
				std::vector<std::string> copy = copyBlock(lines, *row[r], oldName, newName, 0, nullptr);
				target.insert(target.end(), copy.begin(), copy.end());
			}
		}
	}

	// the page button
	if (const Block *tmpl = screen->pagerTemplate ? findBlock(blocks, screen->pagerTemplate) : nullptr)
	{
		std::vector<std::string> copy = copyBlock(lines, *tmpl, screen->pagerTemplate, "ButtonSlotPage", 0, screen->pagerRect);
		std::vector<std::string> &target = insertAfter[tmpl->last];
		target.insert(target.end(), copy.begin(), copy.end());
	}

	std::string result;
	result.reserve(all.size() * 2);
	for (size_t i = 0; i < lines.size(); ++i)
	{
		result += lines[i];
		result += eol;
		for (size_t j = 0; j < insertAfter[i].size(); ++j)
		{
			result += insertAfter[i][j];
			result += eol;
		}
	}
	out.swap(result);
	DEBUG_LOG(("ExpandSlotRows - %s: %d windows added", base, added));
	return added > 0;
}

namespace
{

Int roundToInt(Real v)
{
	return (Int)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

GameWindow *findSlotWindow(GameWindow *root, const char *file, const char *prefix, const char *infix, Int r)
{
	char name[160];
	snprintf(name, sizeof(name), "%s:%s%s%d", file, prefix, infix, r);
	return TheWindowManager->winGetWindowFromId(root, TheNameKeyGenerator->nameToKey(name));
}

/// Put window w at (x, y) on the screen with this size and font.
void placeWindow(GameWindow *w, Int x, Int y, Int width, Int height, GameFont *font)
{
	Int sx, sy, rx, ry;
	w->winGetScreenPosition(&sx, &sy);
	w->winGetPosition(&rx, &ry);
	// the parent's screen position is the window's screen position less its position in the parent
	w->winSetPosition(x - (sx - rx), y - (sy - ry));
	Int cw, ch;
	w->winGetSize(&cw, &ch);
	if (cw != width || ch != height)
		w->winSetSize(width, height);
	if (font && w->winGetFont() != font)
		w->winSetFont(font);
}

struct RowColumn
{
	const char *prefix;
	GameWindow *row[kAllRows];		///< the windows of rows 0..15
	GameWindow *home[kRows];		///< the hidden copies of rows 0..7 at their original places
};

} // namespace

void FitSlotRows(GameWindow *root, const char *layoutFile, Int rowsUsed)
{
	const SlotRowScreen *screen = findScreen(layoutFile);
	if (!root || !screen || !screen->fit)
		return;

	std::vector<RowColumn> columns;
	for (Int p = 0; screen->rows[p]; ++p)
	{
		RowColumn c;
		c.prefix = screen->rows[p];
		for (Int r = 0; r < kAllRows; ++r)
			c.row[r] = findSlotWindow(root, screen->file, c.prefix, "", r);
		for (Int r = 0; r < kRows; ++r)
			c.home[r] = findSlotWindow(root, screen->file, c.prefix, "Home", r);
		if (c.home[0])
			columns.push_back(c);
	}
	if (columns.empty())
		return;

	// the original layout: rowsPerColumn rows under each other (same x within half a window's
	// width), then the next column of rows (the observer list has 2 columns of 4)
	const RowColumn &first = columns[0];
	Int x0, y0, w0, h0;
	first.home[0]->winGetScreenPosition(&x0, &y0);
	first.home[0]->winGetSize(&w0, &h0);
	Int rowsPerColumn = 1;
	Int yLast = y0;
	while (rowsPerColumn < kRows && first.home[rowsPerColumn])
	{
		Int x, y;
		first.home[rowsPerColumn]->winGetScreenPosition(&x, &y);
		if (abs(x - x0) * 2 > w0)
			break;
		yLast = y;
		++rowsPerColumn;
	}
	const Int columnCount = (kRows + rowsPerColumn - 1) / rowsPerColumn;
	const Int newRowsPerColumn = (rowsUsed + columnCount - 1) / columnCount;

	if (rowsPerColumn < 2 || yLast <= y0 || newRowsPerColumn <= rowsPerColumn)
	{
		// the original layout: every row where the layout has it (rows 9-16 where rows 1-8 are)
		for (size_t p = 0; p < columns.size(); ++p)
		{
			for (Int r = 0; r < kAllRows; ++r)
			{
				GameWindow *home = columns[p].home[r % kRows];
				if (!columns[p].row[r] || !home)
					continue;
				Int x, y, w, h;
				home->winGetScreenPosition(&x, &y);
				home->winGetSize(&w, &h);
				placeWindow(columns[p].row[r], x, y, w, h, home->winGetFont());
			}
		}
		return;
	}

	const Real pitch = (Real)(yLast - y0) / (Real)(rowsPerColumn - 1);
	const Real newPitch = pitch * rowsPerColumn / newRowsPerColumn;
	const Real scale = newPitch / pitch;

	// the top of each column: its first row's topmost window
	Int columnTop[kRows];
	for (Int c = 0; c < columnCount; ++c)
	{
		columnTop[c] = INT_MAX;
		for (size_t p = 0; p < columns.size(); ++p)
		{
			GameWindow *home = columns[p].home[c * rowsPerColumn];
			if (!home)
				continue;
			Int x, y;
			home->winGetScreenPosition(&x, &y);
			columnTop[c] = min(columnTop[c], y);
		}
	}

	for (size_t p = 0; p < columns.size(); ++p)
	{
		for (Int r = 0; r < kAllRows; ++r)
		{
			GameWindow *win = columns[p].row[r];
			if (!win)
				continue;
			const Int c = min(r / newRowsPerColumn, columnCount - 1);
			const Int index = r - c * newRowsPerColumn;
			GameWindow *home = columns[p].home[c * rowsPerColumn];	// this window in the column's first row
			if (!home || columnTop[c] == INT_MAX)
				continue;
			Int x, y, w, h;
			home->winGetScreenPosition(&x, &y);
			home->winGetSize(&w, &h);

			// the window's middle keeps its place within the (lower) row
			const Real middle = columnTop[c] + index * newPitch + (y + h * 0.5f - columnTop[c]) * scale;
			GameFont *font = home->winGetFont();
			Int newW = w, newH, newX = x;
			if (BitIsSet(home->winGetStyle(), GWS_STATIC_TEXT))
			{
				// text is clipped to its window: the window stays as high as the text, and the text
				// gets a smaller font when it is higher than a row
				while (font && font->height > (Int)newPitch && font->pointSize > 6)
				{
					GameFont *smaller = TheFontLibrary->getFont(font->nameString, font->pointSize - 1, font->bold);
					if (!smaller || smaller == font)
						break;
					font = smaller;
				}
				newH = min(h, max(roundToInt(h * scale), font ? font->height : 0));
			}
			else
			{
				newH = max(1, roundToInt(h * scale));
				if (w <= 2 * h)
				{
					// an icon (button, side icon): smaller in both directions, around the same middle
					newW = max(1, roundToInt(w * scale));
					newX = x + (w - newW) / 2;
				}
			}
			placeWindow(win, newX, roundToInt(middle - newH * 0.5f), newW, newH, font);
		}
	}
}
