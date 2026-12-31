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

// RA3Selection.h -- what the left button and the control groups' keys select in Red Alert 3 and Uprising. Client only.

#pragma once

#include <list>

#include "GameClient/CommandXlatExtension.h"

namespace RA3Selection
{

/// CSE_RA3_SELECT_CLICK_OLD=1, CSE_RA3_SELECT_BOX_OLD=1, CSE_RA3_SELECT_ALIKE_OLD=1 (and Command & Conquer 3, Kane's Wrath): SELECT_NOT_SAID
CommandXlatExtension::SelectAnswer click( const std::list<Drawable *> &under );
CommandXlatExtension::SelectAnswer box( const std::list<Drawable *> &inside );
CommandXlatExtension::SelectAnswer doubleClick( const ICoord2D &at );

/// CSE_RA3_GROUP_KEYS_OLD=1 (and Command & Conquer 3, Kane's Wrath): FALSE
Bool groupKey( CommandXlatExtension::GroupKey key, Int group );

/// (A86A00) a MOVE_ONLY; a BRIDGE while the first one selected is the player's own. CSE_RA3_SELECT_BRIDGE_OLD=1: FALSE
Bool refuses( const Drawable *draw );

/// (A86A00, AB90A0, E1) neither asks for a window. CSE_RA3_SELECT_WINDOW_OLD=1 (and Command & Conquer 3, Kane's Wrath): TRUE
Bool asksWindows();

/// CSE_RA3_SELECT_ALL_OLD=1 (and Command & Conquer 3, Kane's Wrath): FALSE
Bool all();

}
