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

// ---------------------------------------------------------------------------
// RA3BridgeView.h -- CustomSageEngine (Red Alert 3, bridges, commit 0): what the scenario tool (RA3Game.cpp: "report bridges",
// "name <name> bridge <k> part <i>") sees of a Red Alert 3 bridge. The bridge's shell has it: its
// RA3BridgeBuilderBehavior (commits 1, 2) derives from it, and RA3Game finds it among an object's behaviors by
// dynamic_cast, so this header is all the two share (nothing in the logic reads it).
//
// The parts are numbered as the original's 792110 builds them (the bridge design, part one, 6): 0 the gatehouse at the
// first map point, 1 the one at the far end, 2 the end cap at the first point, 3 the far one, 4 .. 4 + n - 1 the centre
// pieces from the first point on. The bridges are numbered from 1 in the map file's order (their shells' ObjectIDs grow
// in that order).
// ---------------------------------------------------------------------------

#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

//-------------------------------------------------------------------------------------------------
class RA3BridgeView
{
public:
	// (an interface, as the engine's DieModuleInterface...: no destructor; the module that has it is deleted as a module)

	/// how many parts: 4 + n (n centre pieces)
	virtual Int getPartCount() const = 0;
	/// the part's ObjectID (INVALID_ID: none: not built, or gone)
	virtual ObjectID getPartID(Int index) const = 0;
	/// the IDs taken and not used before each of parts 0-3 (the original's 792110 makes those twice: E1 + E2); INVALID_ID:
	/// none (CSE_RA3_BRIDGE_DOUBLE_OFF=1)
	virtual ObjectID getBurntID(Int index) const = 0;
	/// the centre pieces of kind A (CenterPiece) and B (CenterPieceB: every odd one, when the bridge has it)
	virtual Int getCountA() const = 0;
	virtual Int getCountB() const = 0;
	/// the deck's height: the higher of the two ends (ground + map z)
	virtual Real getDeckZ() const = 0;
	/// its pathfinding layer (0: none yet)
	virtual Int getLayer() const = 0;
	/// the quadrangle units walk on (7923D0): from the shell's position along the bridge, half its Width to each side:
	/// from-left, from-right, to-right, to-left (left: 90 degrees anticlockwise from the bridge's direction)
	virtual void getQuad(Coord3D corners[4]) const = 0;
	/// the broken stretches along the bridge's axis (from the shell's position), none until a centre piece is destroyed
	virtual Int getGapCount() const = 0;
	virtual void getGap(Int index, Real *from, Real *to) const = 0;
	/// the second map point (after 74B7B0: moved to 1.95 EndCapLen when the two were closer than 1.9 EndCapLen)
	virtual Coord3D getEnd() const = 0;
};
