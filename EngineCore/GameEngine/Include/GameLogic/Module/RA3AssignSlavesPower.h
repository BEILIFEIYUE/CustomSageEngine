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

#pragma once

class Waypoint;
#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, E215 12-08, the 12-07 order's 9-2b ASSIGN_SLAVES: R48B-1 asl48 1 / 5; the module C3B298, its doSpecialPowerAtObject
	7C6920, E1) Red Alert 3's AssignSlavesTargetObjectSpecialPower: the factories' Repair Vehicle button (SpecialPower_TargetedRepairVehicle).
	At a vehicle: the power as any (its recharge; the original goes on whether it went off or not), then each living slave of its
	object's first SpawnBehavior (in its list's order) with an RA3AttachUpdate is told to take that one (RA3AttachUpdate::ra3Assign, 73B5E0:
	its ParentStatus on it at once; one without a chosen parent takes it at once, ra3AssignAtOnce, else at its next update by 797AF0's
	assigned way, and that update no look of its own). The
	original's bugs, copied (R48B-1a): one turned down (whole, out of range) leaves TARGETED_FOR_REPAIR on it (B-ASL-1); one its Filter
	turns down (an enemy's) is kept and the slave looks for no other while it is there (B-ASL-2); one attached to A told to take B keeps
	A's statuses and B gets no ParentStatusAttached (B-ASL-3). Imported only with CSE_RA3_ASSIGN_SLAVES_OLD unset; not rules 4: nothing at
	all (the HEAD's: no module) */
//-------------------------------------------------------------------------------------------------
class RA3AssignSlavesPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AssignSlavesPower, "RA3AssignSlavesPower" )
	MAKE_STANDARD_MODULE_MACRO( RA3AssignSlavesPower )

public:
	RA3AssignSlavesPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// a Red Alert 3 game of rules 4 and CSE_RA3_ASSIGN_SLAVES_OLD not 1
	static Bool ra3On();

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
};
