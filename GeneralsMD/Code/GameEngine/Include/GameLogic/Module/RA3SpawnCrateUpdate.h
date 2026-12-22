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

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/GameAudio.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/WeaponEffect.h"

#include <utility>
#include <vector>

class FXList;
class ObjectCreationList;
class Team;


// =================================================================================================
// 9. RA3SpawnCrateUpdate (SpawnCrateUpdate, RAU 0x00784600 / 0x007849C0)
// =================================================================================================
class RA3SpawnCrateUpdateModuleData : public UpdateModuleData
{
public:
	Int m_maxCrates = 10;
	UnsignedInt m_createFrequency = 90;
	UnsignedInt m_crateLifetime = 3600;
	Real m_mapExclusionMargin = 50.0f;
	Real m_blockingUnitRange = 100.0f;
	Real m_blockingStartRange = 200.0f;
	Bool m_deleteExpiredCrates = FALSE;
	std::vector<AsciiString> m_crateList;
	WeaponObjectFilter m_blockingFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3SpawnCrateUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SpawnCrateUpdate, "RA3SpawnCrateUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SpawnCrateUpdate, RA3SpawnCrateUpdateModuleData)

public:
	RA3SpawnCrateUpdate(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;

private:
	struct SpawnedCrate
	{
		ObjectID id = INVALID_ID;
		UnsignedInt expireFrame = 0;
	};
	std::vector<SpawnedCrate> m_crates;
};

