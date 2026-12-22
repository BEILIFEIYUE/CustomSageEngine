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
// RA3InvalidTargetsDeathUpdate -- 1:1 module for InvalidTargetsDeathUpdate.xsd (0x007AAD90)
//-------------------------------------------------------------------------------------------------
class RA3InvalidTargetsDeathUpdateModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_invalidStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3InvalidTargetsDeathUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3InvalidTargetsDeathUpdate, "RA3InvalidTargetsDeathUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3InvalidTargetsDeathUpdate, RA3InvalidTargetsDeathUpdateModuleData )

public:
	RA3InvalidTargetsDeathUpdate( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

	static void ra3BeaconTake(Object *beacon, const std::vector<ObjectID> &targets);
	static Bool ra3BeaconDeathOn();

private:
	UnsignedInt beaconStep();

	std::vector<ObjectID> m_beaconTargets;
	UnsignedInt m_beaconDue = 0;
};
