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
// RA3SpiderHoleUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's SpiderHoleUpdate, the tank buster's hole. While
// the object is dug in (Red Alert 3's status IN_SPIDER_HOLE, from its toggle) it has the IN_SPIDER_HOLE armor set
// (JapanAntiVehicleInfantryArmor_SpiderHole: 5% from cannons, rockets...).
// (IDA round 16, 16.1.5: 7D7300, 7CEFF0, 758A50) While dug in it does not collide and takes no targets by itself, and
// it scans at once and then every ScanFrequency for what Filter takes within Radius of it (a vehicle on top of it): one
// there, it is paralyzed (DISABLED_PARALYZED, the original's USER_PARALYZED) and IGNORE_AI_COMMAND; none, both off. Out
// of the hole: colliding and taking targets again (the paralysis it set taken off too). CSE_RA3_SPIDERSCAN_OLD=1: the
// armor set only, as before.
//
//   Behavior = RA3SpiderHoleUpdate ModuleTag_RA3SpiderHole
//     Radius = 15
//     ScanFrequency = 500
//     Filter = ANY +VEHICLE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
class RA3SpiderHoleUpdateModuleData : public UpdateModuleData
{
public:
	Real m_radius = 0.0f;
	UnsignedInt m_scanFrames = 0;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SpiderHoleUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpiderHoleUpdate, "RA3SpiderHoleUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpiderHoleUpdate, RA3SpiderHoleUpdateModuleData )

public:
	RA3SpiderHoleUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	/// (7D7400) the Module list of the ability's state: in it, scanned at once; out of it
	static void ra3ListWake( Object *obj, Bool on );

private:
	void scan();
	void out();

	Bool m_inHole = FALSE;
	UnsignedInt m_nextScan = 0;			///< (IDA round 16) the frame of the next scan
	Bool m_paralyzed = FALSE;				///< (IDA round 16) paralyzed by its scan
	UnsignedInt m_lastRun = 0;			///< the frame it last ran (saved from version 3 on)
};
