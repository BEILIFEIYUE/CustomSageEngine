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
// 12. RA3SelectiveVisibilityBehavior (SelectiveVisibilityBehavior, RAU 0x00730750 / 0x00716E90)
// =================================================================================================
class RA3SelectiveVisibilityBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_allowedMask = 0xFFFFFFFFu; ///< bit 0 ALLIES, bit 1 ENEMIES, bit 2 NEUTRAL, bit 3 SAME_PLAYER
	UnsignedInt m_updateRate = 15;

	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3SelectiveVisibilityBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SelectiveVisibilityBehavior, "RA3SelectiveVisibilityBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SelectiveVisibilityBehavior, RA3SelectiveVisibilityBehaviorModuleData)

public:
	RA3SelectiveVisibilityBehavior(Thing *thing, const ModuleData *moduleData);

	virtual UpdateSleepTime update() override;
};

