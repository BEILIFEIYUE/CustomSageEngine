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

// CC3SharedSubmodules.cpp -- Command & Conquer 3 1.9 derived classes for shared
// SAGE 2.0 modules with existing RA3* base classes.

#include "PreRTS.h"

#include "GameLogic/Module/CC3SharedSubmodules.h"

//-------------------------------------------------------------------------------------------------
CC3ArmorUpgrade::CC3ArmorUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3ArmorUpgrade(thing, moduleData) {}
CC3ArmorUpgrade::~CC3ArmorUpgrade() {}

//-------------------------------------------------------------------------------------------------
CC3AudioLoopUpgrade::CC3AudioLoopUpgrade(Thing *thing, const ModuleData *moduleData)
	: RA3AudioLoopUpgrade(thing, moduleData) {}
CC3AudioLoopUpgrade::~CC3AudioLoopUpgrade() {}

void CC3AudioLoopUpgrade::onDie(const DamageInfo * /*damageInfo*/)
{
	if (static_cast<const RA3AudioLoopUpgradeModuleData *>(getModuleData())->m_killOnDeath)
		undoUpgrade();
}

//-------------------------------------------------------------------------------------------------
CC3ToppleUpdate::CC3ToppleUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3ToppleUpdate(thing, moduleData) {}
CC3ToppleUpdate::~CC3ToppleUpdate() {}

//-------------------------------------------------------------------------------------------------
CC3AnimalAIUpdate::CC3AnimalAIUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3AnimalAIUpdate(thing, moduleData) {}
CC3AnimalAIUpdate::~CC3AnimalAIUpdate() {}

//-------------------------------------------------------------------------------------------------
CC3SpawnCrateUpdate::CC3SpawnCrateUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3SpawnCrateUpdate(thing, moduleData) {}
CC3SpawnCrateUpdate::~CC3SpawnCrateUpdate() {}

//-------------------------------------------------------------------------------------------------
CC3CrateCollide::CC3CrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3CrateCollide(thing, moduleData) {}
CC3CrateCollide::~CC3CrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3HealCrateCollide::CC3HealCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3HealCrateCollide(thing, moduleData) {}
CC3HealCrateCollide::~CC3HealCrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3MoneyCrateCollide::CC3MoneyCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3MoneyCrateCollide(thing, moduleData) {}
CC3MoneyCrateCollide::~CC3MoneyCrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3VeterancyCrateCollide::CC3VeterancyCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3VeterancyCrateCollide(thing, moduleData) {}
CC3VeterancyCrateCollide::~CC3VeterancyCrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3UnitCrateCollide::CC3UnitCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3UnitCrateCollide(thing, moduleData) {}
CC3UnitCrateCollide::~CC3UnitCrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3SalvageCrateCollide::CC3SalvageCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3SalvageCrateCollide(thing, moduleData) {}
CC3SalvageCrateCollide::~CC3SalvageCrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3AttributeCrateCollide::CC3AttributeCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3AttributeCrateCollide(thing, moduleData) {}
CC3AttributeCrateCollide::~CC3AttributeCrateCollide() {}

//-------------------------------------------------------------------------------------------------
CC3RandomCrateCollide::CC3RandomCrateCollide(Thing *thing, const ModuleData *moduleData)
	: RA3RandomCrateCollide(thing, moduleData) {}
CC3RandomCrateCollide::~CC3RandomCrateCollide() {}
