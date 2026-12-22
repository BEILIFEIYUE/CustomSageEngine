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
// 5. RA3ReactionFXOnDamage (ReactionFXOnDamage, RAU 0x007AAF80 / 0x007AB070 / 0x006E6630)
// =================================================================================================
class RA3ReactionFXOnDamageModuleData : public DamageModuleData
{
public:
	struct TriggerEntry
	{
		Bool isHealing = FALSE;
		Real percentDamagedThreshold = 0.0f; ///< 0..1 ratio (100% -> 1.0)
		UnsignedInt cooldownFrames = 0;
		Bool resetTimerWhenBlocked = FALSE;
		AsciiString voiceName;
		AsciiString soundName;
		WeaponObjectFilter sourceFilter;
	};
	std::vector<TriggerEntry> m_triggers;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseTrigger(INI *ini, void *instance, void *store, const void *userData);
};

class RA3ReactionFXOnDamage : public DamageModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ReactionFXOnDamage, "RA3ReactionFXOnDamage")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ReactionFXOnDamage, RA3ReactionFXOnDamageModuleData)

public:
	RA3ReactionFXOnDamage(Thing *thing, const ModuleData *moduleData);

	virtual void onDamage(DamageInfo *damageInfo) override;
	virtual void onHealing(DamageInfo *damageInfo) override;
	virtual void onBodyDamageStateChange(const DamageInfo *, BodyDamageType, BodyDamageType) override {}

private:
	void evaluate(Bool healing, const DamageInfo *damageInfo);
	std::vector<UnsignedInt> m_readyFrames;
};

