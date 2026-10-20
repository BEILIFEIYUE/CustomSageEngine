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
// RA3KillListener.h -- OpenCNC (Red Alert 3, R5.10): Red Alert 3's SecondaryObjectListenerModule on an object that is
// not a container (the Hammer tank): told of what its weapon killed (a damage nugget's NotifyOwnerOnVictimDeath: the
// Damage effect's NotifyOnKill), it gets the upgrade of the first entry whose filter takes the victim (the weapon of the
// vehicle its leech beam killed); the other entries' upgrades go (one stolen weapon at a time). Only while it has all
// of RequiredStatus and none of ForbiddenStatus (Red Alert 3's statuses: SelfValidation).
//
//   Behavior = RA3KillListener ModuleTag_RA3KillListener
//     Upgrade = RA3_Leech_ApocCannonUpgrade NONE +THING:SovietAntiVehicleVehicleTech3
//     ForbiddenStatus = GENERIC_TOGGLE_STATE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class WeaponObjectFilter;

//-------------------------------------------------------------------------------------------------
class RA3KillListenerModuleData : public UpdateModuleData
{
public:
	struct Entry
	{
		AsciiString upgrade;
		const WeaponObjectFilter *filter = nullptr;   ///< not owned (WeaponEffect.h)
	};
	std::vector<Entry> m_entries;
	std::vector<AsciiString> m_requiredStatus;
	std::vector<AsciiString> m_forbiddenStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3KillListener : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3KillListener, "RA3KillListener" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3KillListener, RA3KillListenerModuleData )

public:
	RA3KillListener( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the shooter's weapon killed the victim (it may have a listener)
	static void heardOfKill(Object *shooter, const Object *victim);

	virtual UpdateSleepTime update() override { return UPDATE_SLEEP_FOREVER; }

private:
	void onKill(const Object *victim);
};
