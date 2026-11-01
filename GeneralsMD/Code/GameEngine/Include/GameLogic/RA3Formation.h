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

// RA3Formation.h -- OpenCNC: Red Alert 3's formation for the move dragged to face (the original's 556; IDA round 13,
// 13.3.2: 554A40, 550C00, 54CDE0, 554D40).
//
// The data (GlobalData/FormationAssistant.xml): unit definitions (object filters: Armor, Infantry, Support, Artillery,
// NonCombatant), formation templates (rows of cells, each cell the definitions it takes: 1Wide ... 10Wide), the
// selection templates the order's index picks (by MaxDragLength), and FormationAssistant_Main's RowPadding and
// ColumnPadding (20, 20).
//
// The layout: the template's rows in order, each repeated while it takes units (a cell takes the first unit left that
// passes one of its definitions); units no row takes, in rows as wide as the template. A cell is int(2r + 1) across
// and deep (r: the unit's bounding circle; the original's cached radius, our guess). Each row is centred across; the
// first row is at depth 0 and each next one deeper by the row before's deepest cell plus RowPadding (cells apart by
// ColumnPadding). Turned by angle + pi/2 and put at the place: the front row's centre is the place, the others behind
// it. Then within each definition two units swap places when that makes the sum of their squared distances to go
// strictly smaller, at most n^2 times (so the start positions decide who goes where).
//
// Not as the original (yet): the template KindOf whose cells use the geometry's two extents (int(2 x extent + 8));
// the status bit 195 that also splits the swap groups; flagA (the attack move); FormationPriority.

#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <vector>

class Object;

namespace RA3Formation
{

/// Red Alert 3, Uprising, and not GGC_RA3_FORMATION_OLD=1
Bool on();

/// where each object goes for a move dragged to face: the formation of the selection template at templateIndex (by
/// MaxDragLength; -1: the smallest that takes this many units), anchored at the place, turned to angle (radians).
/// out[i] is objs[i]'s place. FALSE: no formation data (out untouched)
Bool layout(const std::vector<Object *> &objs, const Coord3D &at, Real angle, Int templateIndex, std::vector<Coord3D> &out);

/// GameLogic::reset: the data is read again next time (another game's)
void reset();

}
