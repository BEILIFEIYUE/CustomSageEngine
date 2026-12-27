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

#include "GameLogic/Module/UpdateModule.h"
#include <vector>

//-------------------------------------------------------------------------------------------------
// RA3StoreCurrentStateUpdate -- 1:1 module for StoreCurrentStateUpdate.xsd (IDA 0x007E1400 / 0x00710C80)
//-------------------------------------------------------------------------------------------------
class RA3StoreCurrentStateUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_sourceId;
	UnsignedInt m_interval = 8;
	UnsignedInt m_intervalR4 = UINT_MAX;
	UnsignedInt m_maxTime = 150;
	Real m_sleepSeconds = 0.0f;	///< SleepTime as the data has it (0: not known)

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StoreCurrentStateUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StoreCurrentStateUpdate, "RA3StoreCurrentStateUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StoreCurrentStateUpdate, RA3StoreCurrentStateUpdateModuleData )

public:
	struct Snapshot
	{
		UnsignedInt frame;
		Coord3D pos;
		Real health;
		Real facing = 0.0f;
		Int layer = 0;		///< 0: not known (an older save)
	};

	RA3StoreCurrentStateUpdate( Thing *thing, const ModuleData *moduleData );

	static RA3StoreCurrentStateUpdate *of( const Object *obj, const AsciiString &moduleId = AsciiString::TheEmptyString );
	const Snapshot *findSnapshotStepsBack( UnsignedInt stepsBack ) const;
	void resetSnapshotsAndWake();
	/// (710C80, 6F6510, 710D90 E1 + E2) the store is a ring that is never emptied. GGC_RA3_TIMEBELT_RING_OLD=1: a list by age, as before
	Bool ringOn() const;

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

private:
	const Snapshot *ringBack( UnsignedInt framesBack ) const;

	std::vector<Snapshot> m_snapshots;
	UnsignedInt m_next = 0;		///< the ring's place for the next one
};
