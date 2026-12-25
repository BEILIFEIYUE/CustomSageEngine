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

// FILE: RA3PathfinderInternal.h ///////////////////////////////////////////////////////////////////
// Desc:   what the sources of RA3Pathfinder and SageOldCells share
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/RA3Pathfinder.h"

static const Real RA3_PF_CELL = 20.0f;	// Red Alert 3's pathfinding cell (CAF9D0 etc.: 20 units)
static const Int RA3_BLOCK_COUNT = 4;	///< one of Red Alert 3's cells in m_ra3FrameCount (our cells' count: 4 of ours)
static const Real RA3_BEST_COST_FACTOR = 0.0f;		///< 6AEA20's req+60 for a move: not known (Generals' closest path uses 0)
ICoord2D ra3GoalStartCell(Pathfinder *pf, const Coord3D &dest, Int w, Bool ra3Grid, Bool center);
Real ra3PickHeight( const Object *obj, const Coord3D &pt );
Bool ra3PinchEnv( const char *v );
Bool ra3PinchStampOld();
Bool ra3PinchWaterOld();
Bool ra3ZoneTablesOn();
Int ra3CellSteps( const Coord3D &a, const Coord3D &b );
UnsignedInt ra3CB122C( Int t );
Bool ra3LineHarvBoxOn();
Bool ra3LeavingOreNodePass( const Object *obj, ObjectID owner );
Bool ra3GoalCellOf( Pathfinder *pf, const Object *u, Int &gX, Int &gY );
Bool asOriginal( const char *old );
