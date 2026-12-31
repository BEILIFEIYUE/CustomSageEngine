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
// CC3SharedSubmodules.h -- Command & Conquer 3 1.9 derived classes for shared
// SAGE 2.0 modules whose RA3* base classes already exist in CustomSageEngine (Rule 8):
//   - CC3ArmorUpgrade (: RA3ArmorUpgrade, 0x670F8D)
//   - CC3AudioLoopUpgrade (: RA3AudioLoopUpgrade + KillAfterMS/KillOnDeath, 0x6710AD / 0x5C8D5A / 0x5C8E23)
//   - CC3ToppleUpdate (: RA3ToppleUpdate)
//   - CC3AnimalAIUpdate (: RA3AnimalAIUpdate)
//   - CC3SpawnCrateUpdate (: RA3SpawnCrateUpdate)
//   - CC3CrateCollide, CC3HealCrateCollide, CC3MoneyCrateCollide,
//     CC3VeterancyCrateCollide, CC3UnitCrateCollide, CC3SalvageCrateCollide,
//     CC3AttributeCrateCollide, CC3RandomCrateCollide
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/RA3AnimalAIUpdate.h"
#include "GameLogic/Module/RA3ArmorUpgrade.h"
#include "GameLogic/Module/RA3AttributeCrateCollide.h"
#include "GameLogic/Module/RA3AudioLoopUpgrade.h"
#include "GameLogic/Module/RA3CrateCollide.h"
#include "GameLogic/Module/RA3HealCrateCollide.h"
#include "GameLogic/Module/RA3MoneyCrateCollide.h"
#include "GameLogic/Module/RA3RandomCrateCollide.h"
#include "GameLogic/Module/RA3SalvageCrateCollide.h"
#include "GameLogic/Module/RA3SpawnCrateUpdate.h"
#include "GameLogic/Module/RA3ToppleUpdate.h"
#include "GameLogic/Module/RA3UnitCrateCollide.h"
#include "GameLogic/Module/RA3VeterancyCrateCollide.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class CC3ArmorUpgrade : public RA3ArmorUpgrade
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ArmorUpgrade, "CC3ArmorUpgrade")
	MAKE_CC3_MODULE_MACRO(CC3ArmorUpgrade)

public:
	CC3ArmorUpgrade(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x6710AD / 0x5C8D5A / 0x5C8DF5 / 0x5C8E23: AudioLoopUpgrade with
// KillAfterMS timer (UpdateModuleInterface) and KillOnDeath (DieModuleInterface, default FALSE in CC3).
class CC3AudioLoopUpgrade : public RA3AudioLoopUpgrade,
                            public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3AudioLoopUpgrade, "CC3AudioLoopUpgrade")
	MAKE_CC3_MODULE_MACRO(CC3AudioLoopUpgrade)

public:
	CC3AudioLoopUpgrade(Thing *thing, const ModuleData *moduleData);

	static Int getInterfaceMask() { return RA3AudioLoopUpgrade::getInterfaceMask() | MODULEINTERFACE_DIE; }
	virtual DieModuleInterface *getDie() override { return this; }

	virtual void onDie(const DamageInfo *damageInfo) override;
};

//-------------------------------------------------------------------------------------------------
class CC3ToppleUpdate : public RA3ToppleUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ToppleUpdate, "CC3ToppleUpdate")
	MAKE_CC3_MODULE_MACRO(CC3ToppleUpdate)

public:
	CC3ToppleUpdate(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3AnimalAIUpdate : public RA3AnimalAIUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3AnimalAIUpdate, "CC3AnimalAIUpdate")
	MAKE_CC3_MODULE_MACRO(CC3AnimalAIUpdate)

public:
	CC3AnimalAIUpdate(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3SpawnCrateUpdate : public RA3SpawnCrateUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3SpawnCrateUpdate, "CC3SpawnCrateUpdate")
	MAKE_CC3_MODULE_MACRO(CC3SpawnCrateUpdate)

public:
	CC3SpawnCrateUpdate(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3CrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3CrateCollide, "CC3CrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3CrateCollide)

public:
	CC3CrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3HealCrateCollide : public RA3HealCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3HealCrateCollide, "CC3HealCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3HealCrateCollide)

public:
	CC3HealCrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3MoneyCrateCollide : public RA3MoneyCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3MoneyCrateCollide, "CC3MoneyCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3MoneyCrateCollide)

public:
	CC3MoneyCrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3VeterancyCrateCollide : public RA3VeterancyCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3VeterancyCrateCollide, "CC3VeterancyCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3VeterancyCrateCollide)

public:
	CC3VeterancyCrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3UnitCrateCollide : public RA3UnitCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3UnitCrateCollide, "CC3UnitCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3UnitCrateCollide)

public:
	CC3UnitCrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3SalvageCrateCollide : public RA3SalvageCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3SalvageCrateCollide, "CC3SalvageCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3SalvageCrateCollide)

public:
	CC3SalvageCrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3AttributeCrateCollide : public RA3AttributeCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3AttributeCrateCollide, "CC3AttributeCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3AttributeCrateCollide)

public:
	CC3AttributeCrateCollide(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3RandomCrateCollide : public RA3RandomCrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3RandomCrateCollide, "CC3RandomCrateCollide")
	MAKE_CC3_MODULE_MACRO(CC3RandomCrateCollide)

public:
	CC3RandomCrateCollide(Thing *thing, const ModuleData *moduleData);
};
