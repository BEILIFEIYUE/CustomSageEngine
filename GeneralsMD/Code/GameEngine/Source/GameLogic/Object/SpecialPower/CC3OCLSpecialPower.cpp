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

// CC3OCLSpecialPower.cpp -- Command & Conquer 3's OCLSpecialPower (CC3OCLSpecialPower.h)

#include "PreRTS.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/AI.h"
#include "GameLogic/Module/CC3OCLSpecialPower.h"
#include "GameLogic/TerrainLogic.h"

//-------------------------------------------------------------------------------------------------
CC3OCLSpecialPower::CC3OCLSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3OCLSpecialPower( thing, moduleData ) { }
CC3OCLSpecialPower::~CC3OCLSpecialPower() { }

//-------------------------------------------------------------------------------------------------
/// (6FCAB5) free: no cell there, or one that is not water, cliff, an obstacle or shut
static Bool freeCell( Int x, Int y )
{
	const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, x, y );
	if (cell == nullptr)
		return TRUE;
	const Int t = (Int)cell->getType();
	return t != PathfindCell::CELL_WATER && t != PathfindCell::CELL_CLIFF && t != PathfindCell::CELL_OBSTACLE &&
		t != PathfindCell::CELL_BRIDGE_IMPASSABLE;
}

//-------------------------------------------------------------------------------------------------
/** (6FF8D7) off the map: left as it is; else the nearest free cell (6FDB04: rings round it, at most
	MaxCellsAdjustToNearestValidCell of them, 400), at its corner and 1, on the ground */
//-------------------------------------------------------------------------------------------------
void CC3OCLSpecialPower::snapEdgePlace( Coord3D *p ) const
{
	if (p == nullptr || TheAI == nullptr || TheAI->pathfinder() == nullptr || TheTerrainLogic == nullptr)
		return;
	const Int cx = REAL_TO_INT_FLOOR( p->x / PATHFIND_CELL_SIZE_F ), cy = REAL_TO_INT_FLOOR( p->y / PATHFIND_CELL_SIZE_F );
	if (cx < 0 || cy < 0)
		return;
	Int x = cx, y = cy;
	if (!freeCell( cx, cy ))
	{
		static const Int DIR_X[4] = { 1, 0, -1, 0 }, DIR_Y[4] = { 0, 1, 0, -1 };
		Int budget = 400, dx = 0, dy = 0, best = 0;
		for (Int s = 1; best == 0 && budget > 0; s += 2)
		{
			budget -= 2 + 4 * s;
			for (Int run = 0; run < 4; ++run)
				for (Int k = run < 2 ? s : s + 1; k > 0; --k)
				{
					dx += DIR_X[run];
					dy += DIR_Y[run];
					const Int d2 = dx * dx + dy * dy;
					if ((best == 0 || d2 < best) && freeCell( cx + dx, cy + dy ))
					{
						best = d2;
						x = cx + dx;
						y = cy + dy;
					}
				}
		}
		if (best == 0)
			return;
	}
	p->x = x * PATHFIND_CELL_SIZE_F + 1.0f;
	p->y = y * PATHFIND_CELL_SIZE_F + 1.0f;
	p->z = TheTerrainLogic->getGroundHeight( p->x, p->y );
}
