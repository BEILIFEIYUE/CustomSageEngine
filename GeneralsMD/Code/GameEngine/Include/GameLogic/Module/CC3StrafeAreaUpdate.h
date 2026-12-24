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

// CC3StrafeAreaUpdate.h -- Command & Conquer 3's StrafeAreaUpdate (1.9: 6245F1, 5DC054): a plane sent at a place (the Orcas of
// the airstrike and the bombing run, the Vertigos that sow mines and Tiberium). Its AI flies it there. Within PreattackDistance
// it dives (DivingFloor) and fires its weapon at the place, whenever it is ready and in range (TargetJitterOffset); within
// Radius, or past it, it climbs again on its way to the edge of the map nearest its target, and leaves there

#pragma once

#include "GameLogic/Module/RA3StrafeAreaUpdate.h"

class Weapon;

//-------------------------------------------------------------------------------------------------
class CC3StrafeAreaUpdate : public RA3StrafeAreaUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3StrafeAreaUpdate, "CC3StrafeAreaUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3StrafeAreaUpdate )

public:
	CC3StrafeAreaUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (6245F1)
	virtual void strafe( const Coord3D &center, const Coord3D &aim, Real dirX, Real dirY, Real height, Int index, const Coord3D *from = nullptr ) override;
	virtual UpdateSleepTime update() override;

protected:
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;

private:
	enum Stage { WAITING, COMING, STRAFING, PULLING_UP, LEAVING };
	void comingFrame();
	void strafingFrame();
	void pullingUpFrame();
	void leave();
	Bool isAhead( const Coord3D &at ) const;
	Weapon *ownWeapon();
	const RA3StrafeAreaUpdateModuleData *data() const;

	Int m_stage = WAITING;
	Coord3D m_target;
	Coord3D m_exit;	///< the edge of the map nearest the target
	Coord3D m_diveStart;
	Coord3D m_climbStart;
	Weapon *m_weapon = nullptr;
};
