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

// RA3Formation.h -- CustomSageEngine: Red Alert 3's formation for the move dragged to face (the original's 556; IDA round 13,
// 13.3.2: 554A40, 550C00, 54CDE0, 554D40).
//
// The data (GlobalData/FormationAssistant.xml): unit definitions (object filters: Armor, Infantry, Support, Artillery,
// NonCombatant), formation templates (rows of cells, each cell the definitions it takes: 1Wide ... 10Wide), the
// selection templates the order's index picks (by MaxDragLength), and FormationAssistant_Main's RowPadding and
// ColumnPadding (20, 20).
//
// The layout: the template's rows in order, each repeated while it takes units (a cell takes the first unit left that
// passes one of its definitions); units no row takes, in rows as wide as the template. A cell is int(2r + 1) across
// and deep (r: the unit's bounding circle, Object+288: 546890, E1). Each row is centred across; the
// first row is at depth 0 and each next one deeper by the row before's deepest cell plus RowPadding (cells apart by
// ColumnPadding). Turned by angle + pi/2 and put at the place: the front row's centre is the place, the others behind
// it. Then within each definition two units swap places when that makes the sum of their squared distances to go
// strictly smaller, at most n^2 times (so the start positions decide who goes where). Each place is as high as the place clicked (832680, E2).
//
// That is layout, for CSE_RA3_DRAGFORM_OLD=1. layoutDragged is 1.12's all the way: a unit no row takes gets no place (553FD0), a
// LARGE_RECTANGLE_PATHFIND's cell by its two extents (546890), TRANSFORMATION_TOGGLE_STATE splits who changes places (54E640), each has its row's
// priority (550C00); the attack move is RA3GroupOrders::drag's.

#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <cfloat>
#include <vector>

class Object;

namespace RA3Formation
{

/// Red Alert 3, Uprising, and not CSE_RA3_FORMATION_OLD=1
Bool on();

/// where each object goes for a move dragged to face: the formation of the selection template at templateIndex (by
/// MaxDragLength; -1: the smallest that takes this many units), anchored at the place, turned to angle (radians).
/// out[i] is objs[i]'s place. FALSE: no formation data (out untouched)
/// (rules 4, M3 commit D; IDA round 21 B 21.5.4) slotPriority (if given): each object's formation slot priority, AI+324
/// (550C00: row r of the layout gets rows + 1 - r: the front row the largest, the last 2; 0 for none)
Bool layout(const std::vector<Object *> &objs, const Coord3D &at, Real angle, Int templateIndex, std::vector<Coord3D> &out,
	std::vector<Int> *slotPriority = nullptr);

/// (54EB60, E1) the selection template of a line dragged so far: the first whose MaxDragLength reaches it, else the last; -1: no data.
/// A line shorter than ActivateDragDistance (0 in the data): the one for so many units
Int draggedTemplate(Real length, size_t units);

/// (IDA round 14, 14.6.1) where each object goes for a plain move of several (the original's 532: 82B410 calls 832C20
/// when the order has more than one participant). The selection template that takes this many (549DF0: the smallest
/// MaxUnitsSelected that is at least n, else the largest); its rows filled in the objects' order, each row from its
/// middle cell outwards (553CB0), every cell the same size: 20 x the largest of the objects' sizes in 20-unit steps
/// (688230: int(0.05 d + 0.3), at least 1, d the bounding circle's diameter, raised to 40 between 20 and 40). The
/// cell definitions do not matter here (that is the move dragged to face). Each row's filled cells centred across,
/// rows deeper by the row's cell and RowPadding (550C00); turned to face from the objects' centre to the place (minus
/// pi for a reverse move) by angle + pi/2 (54CDE0); then units swap places when that makes the two's squared
/// distances strictly smaller, up to 4 passes of at most n^2 swaps (553990, 54E810). An object no cell takes (more of
/// them than the largest template holds) goes to the place itself (8272B0). FALSE: fewer than two, no data, or
/// CSE_RA3_AUTOFORM_OLD=1 (the group move as before). slotPriority (if given): as layout's (an object no cell takes: 0). facing (if
/// given): the way the formation faces
Bool layoutMove(const std::vector<Object *> &objs, const Coord3D &at, Bool reverse, std::vector<Coord3D> &out,
	std::vector<Int> *slotPriority = nullptr, Real *facing = nullptr);

/// a unit's place in a formation
struct Slot
{
	Object *unit = nullptr;
	Coord3D place;
	Int priority = 0;	///< (AI+324) as layout's slotPriority
};

/// the move dragged to face as 554A40, 553FD0, 553A90, 550C00, 54CDE0 and 554D40 lay it out (E1); layout is ours of before. A unit no
/// row takes gets none. FALSE: nobody has a place
Bool layoutDragged(const std::vector<Object *> &objs, const Coord3D &at, Real angle, Int templateIndex, std::vector<Slot> &out);

/// GameLogic::reset: the data is read again next time (another game's)
void reset();

}
