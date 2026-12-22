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
// 13. RA3UnitVisionBehavior (UnitVisionBehavior, RAU 0x007435B0)
// =================================================================================================
class RA3UnitVisionBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_updateRate = 15;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3UnitVisionBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3UnitVisionBehavior, "RA3UnitVisionBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3UnitVisionBehavior, RA3UnitVisionBehaviorModuleData)

public:
	RA3UnitVisionBehavior(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void clearSpied();
	Int m_spiedForPlayer = -1;
	std::vector<ObjectID> m_spied;
};

