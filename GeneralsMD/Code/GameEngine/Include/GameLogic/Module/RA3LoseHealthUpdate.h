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
// RA3LoseHealthUpdate.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's LoseHealthUpdate (the Kirov's afterburners, the
// Dreadnought's rapid launch). While the object has all of RequiredStatus and none of ForbiddenStatus (Red Alert 3's
// statuses), it loses DamagePerSecond (in steps of a few frames), as damage that no armor takes (DeathType when it dies
// of it).
//
//   Behavior = RA3LoseHealthUpdate ModuleTag_RA3LoseHealth
//     DamagePerSecond = 200
//     RequiredStatus = GENERIC_TOGGLE_STATE
//     ForbiddenStatus = UNDER_IRON_CURTAIN
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3LoseHealthUpdateModuleData : public UpdateModuleData
{
public:
	Real m_damagePerSecond = 100.0f;
	DeathType m_deathType = DEATH_NORMAL;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LoseHealthUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LoseHealthUpdate, "RA3LoseHealthUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LoseHealthUpdate, RA3LoseHealthUpdateModuleData )

public:
	RA3LoseHealthUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
};
