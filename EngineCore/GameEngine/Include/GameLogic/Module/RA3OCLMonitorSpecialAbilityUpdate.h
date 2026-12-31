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

// RA3OCLMonitorSpecialAbilityUpdate.h -- an ability that lasts as long as what its power has made (OCLMonitorSpecialAbilityUpdate;
// Red Alert 3 1.12: 7894B0, 757460; none of its units has it; the same in Command & Conquer 3 1.9: 64369B, 6349A0: the
// snipers' airstrike, the Planetary Assault Carrier's ion storm)
// It keeps what its object's OCLSpecialPower of the same power makes (784940) till that is dead or has the status
// OCLMONITOR_COMPLETED_TASK; while one is left it does not get past the last frame of its packing (774230, 758550). Ended before,
// or used again, it lets them go: OCLMONITOR_MONITOR_RELEASED (757370)

#pragma once

#include "GameLogic/Module/RA3SpecialAbilityUpdate.h"
#include "GameLogic/Object.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3OCLMonitorSpecialAbilityUpdate : public RA3SpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3OCLMonitorSpecialAbilityUpdate, "RA3OCLMonitorSpecialAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3OCLMonitorSpecialAbilityUpdate, RA3SpecialAbilityUpdateModuleData )

public:
	RA3OCLMonitorSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// (6EAF30, 5D4279) obj's of that power; null: none
	static RA3OCLMonitorSpecialAbilityUpdate *of( const Object *obj, const RA3SpecialPowerTemplate *power );
	void take( const Object *made ) { m_made.push_back( made->getID() ); }

	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

protected:
	virtual Bool packHeld() const override { return !m_made.empty(); }
	virtual void onEnded() override { release(); }

private:
	void release();

	std::vector<ObjectID> m_made;
};
