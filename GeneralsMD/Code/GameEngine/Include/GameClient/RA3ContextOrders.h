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

// RA3ContextOrders.h -- what a click on the world means to the ones selected in Red Alert 3 and Uprising: its own list of questions, in its
// own order (AB5180). Client only.

#pragma once

#include "GameClient/CommandXlatExtension.h"

namespace RA3ContextOrders
{

Bool on();		///< GGC_RA3_CONTEXT_ORDER_OLD=1 (and Command & Conquer 3, Kane's Wrath): Zero Hour's list

/// the first of the list that has something to do with it. draw: what is under the mouse, or nullptr
CommandXlatExtension::ContextOrder at( const Drawable *draw, const Coord3D *pos, Bool selects );

void giveRallyPoint( const Coord3D *pos, const Object *under );

/// GGC_RA3_GUEST_ORDERS_OLD=1: FALSE. One of the local player's in an ally's GARRISON that is selected (A8D0D0)
Bool commandsGuests();

}
