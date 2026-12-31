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

// WindowSlotRows.h -- CustomSageEngine: rows for slots 9-16 on screens laid out for 8 slots.
//
// The game's screens (.wnd files, EA data that we neither change nor ship) have one row of
// windows per slot, 8 rows.  When such a layout is read, the rows of slots 9-16 are added to it:
// copies of the windows of rows 1-8 under the names of slots 8-15 (e.g. ComboBoxPlayer8), at the
// same places and hidden.  Per-slot windows that are not in rows (the start position markers of a
// map preview, placed by the code) get copies 8-15 the same way.
//
// Two ways of showing more than 8 rows:
//  - setup screens (skirmish): 8 rows at a time; a button added next to the column headers
//    ("ButtonSlotPage", hidden too) switches between slots 1-8 and 9-16.
//  - in-game screens (load screen, score screen, diplomacy, observer player list): FitSlotRows()
//    spreads the rows in use over the space of the original 8 (lower rows, a smaller font when
//    the text no longer fits).  For this the layout also gets a hidden copy of each original row
//    at its original place ("<name>Home<r>", e.g. StaticTextPlayerHome0), so the rows can go back
//    to the original layout (the observer list stays from one game to the next).
// With 8 or fewer players nothing changes on screen.

#pragma once

#include <string>

class GameWindow;

/// Is the layout file layoutPath a screen with per-slot rows?
Bool LayoutHasSlotRows(const char *layoutPath);

/// If the layout file layoutPath is a screen with per-slot rows, put its text with the rows of
/// slots 9-16 added in 'out' and return TRUE; otherwise return FALSE.  (std::string: a layout is
/// larger than an AsciiString can hold.)
Bool ExpandSlotRows(const char *layoutPath, const char *text, Int size, std::string &out);

/// In-game screens: show the rows 0..rowsUsed-1 of the layout file layoutFile (e.g.
/// "ScoreScreen.wnd"), whose windows are under root, in the space of the original 8 rows.  With 8
/// rows or fewer the rows are where the layout puts them.  Showing and hiding the rows stays the
/// caller's (the rows of slots 9-16 are created hidden).
void FitSlotRows(GameWindow *root, const char *layoutFile, Int rowsUsed);
