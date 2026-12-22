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
// 11. RA3EnergyDisablingBehavior (EnergyDisablingBehavior, RAU 0x006F2700)
// =================================================================================================
class RA3EnergyDisablingBehaviorModuleData : public CreateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p) { CreateModuleData::buildFieldParse(p); }
};

class RA3EnergyDisablingBehavior : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3EnergyDisablingBehavior, "RA3EnergyDisablingBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3EnergyDisablingBehavior, RA3EnergyDisablingBehaviorModuleData)

public:
	RA3EnergyDisablingBehavior(Thing *thing, const ModuleData *moduleData);

	virtual void onCreate() override;
	virtual void onBuildComplete() override;
	virtual void onDelete() override;
	virtual void onCapture(Player *oldOwner, Player *newOwner) override;

private:
	void applyDisable(Player *p, Bool disable);
	Int m_disabledPlayerIdx = -1;
};

