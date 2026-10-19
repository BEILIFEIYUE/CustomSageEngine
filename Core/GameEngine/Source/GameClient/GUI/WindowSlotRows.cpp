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

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

const Int kRows = 8;			///< rows in the original layouts
const Int kAddedRows = 8;		///< rows added (slots 9-16)

struct SlotRowScreen
{
	const char *file;				///< layout file name
	const char *prefixes[8];		///< names of the per-slot windows, without the slot number
	const char *pagerTemplate;		///< a push button of the screen to copy for ButtonSlotPage
	Int pagerRect[4];				///< where ButtonSlotPage goes (800x600 layout coordinates)
};

const SlotRowScreen kScreens[] =
{
	{
		"SkirmishGameOptionsMenu.wnd",
		{ "ComboBoxPlayer", "ComboBoxColor", "ComboBoxPlayerTemplate", "ComboBoxTeam", "ButtonMapStartPosition", nullptr },
		"ButtonReset",
		{ 150, 89, 194, 110 },
	},
	{
		// the map preview of the skirmish map selection: start position markers
		"SkirmishMapSelectMenu.wnd",
		{ "ButtonMapStartPosition", nullptr },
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

	for (Int p = 0; screen->prefixes[p]; ++p)
	{
		const std::string prefix = screen->prefixes[p];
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
