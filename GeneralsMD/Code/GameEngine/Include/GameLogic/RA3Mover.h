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

// RA3Mover.h -- OpenCNC (rules 4, M1): the mover of a Red Alert 3 ground unit (the rules 4 design, the project doc of
// that name, 5.1): one per unit, to hang on its AIUpdateInterface. It follows its path as the original does
// (GameLogic/RA3MoverPath.h: the curve, the samples, the cursor).
//
// M1 has the class and its path only: nothing creates one yet and no game result can change. M2 hangs it on the AI
// (single player, GGC_RULES_ON=physics), fills RA3CurveParams from the locomotor (its RA3* fields: they need accessors)
// and adds the step's speed and braking (777DC0 / 7D7BA0) and the save / CRC (Snapshot).

#pragma once

#include "Common/GameMemory.h"
#include "GameLogic/RA3MoverPath.h"

class Locomotor;
class Object;
class Path;

/// the world as the game answers a mover's path. M1: the random turning radius scale from the logic stream (its draw
/// is the original's: one when hi > lo, else hi); open ground otherwise, until M2 asks the pathfinder
class RA3MoverGameEnv : public RA3MoverEnv
{
public:
	virtual double randomTurnRadiusScale(float lo, float hi) override;
};

class RA3Mover : public MemoryPoolObject
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3Mover, "RA3Mover" );

public:
	RA3Mover();

	RA3MoverPath &getPath() { return m_path; }
	const RA3MoverPath &getPath() const { return m_path; }

	/// a new path from the pathfinder: its optimized nodes (position, layer) as the straight polyline, no cursor yet
	/// (the curve is built by RA3MoverPath::buildCurve, as 6B20A0 and its kin do after a path result)
	void setPath( Path *path );

	/// the curve build's parameters from the object and its locomotor (its RA3* values as Red Alert 3's data holds them):
	/// speed the mover's own (Locomotor+56: fast above a quarter of its top speed), reversing it moves backwards. The
	/// original's turning radii are also scaled by the object's attribute modifier 33 (6FAC70 / 6FACD0): not yet
	static void fillCurveParams( const Object *obj, const Locomotor *loco, Real speed, Bool reversing, RA3CurveParams &out );

private:
	RA3MoverPath m_path;
};
