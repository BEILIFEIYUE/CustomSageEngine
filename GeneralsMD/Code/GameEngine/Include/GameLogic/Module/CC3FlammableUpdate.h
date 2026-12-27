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
// CC3FlammableUpdate.h -- Command & Conquer 3 1.9 FlammableUpdate
// (FlammableUpdate.xsd, GDIDropShip / GDIFireHawk / GDIV35Ox;
// IDA 0x66F6C5 ctor, 0x662537 onDamage, 0x60CA34 onHealing, 0x60CA8B tryToIgnite,
// 0x667035 update, 0x60111B quench, 0x5C6FE5 calcSleepTime, 0x5D927A xfer).
// Standalone SAGE 2.0 module (15 FPS), completely independent of ZH FlammableUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AudioEventRTS.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/Module/UpdateModule.h"

class SageFXList;

enum CC3FlammabilityStatusType CPP_11(: Int)
{
	CC3_FS_NORMAL = 0,
	CC3_FS_AFLAME = 1,
	CC3_FS_BURNED = 2
};

class CC3FlammableUpdateModuleData : public UpdateModuleData
{
public:
	Real m_burnedDelaySeconds = 0.0f;
	Real m_aflameDurationSeconds = 0.0f;
	Int m_aflameDamageAmount = 0;
	Real m_aflameDamageDelaySeconds = 0.0f;
	AsciiString m_burningSoundName;
	Real m_flameDamageLimit = 20.0f;
	Real m_flameDamageExpirationSeconds = 10.0f;
	Real m_runToWaterDepth = 0.0f;
	Real m_runToWaterSearchRadius = 200.0f;
	Real m_runToWaterSearchIncrement = 60.0f;
	Bool m_anyDamageType = TRUE;
	DamageType m_damageType = DAMAGE_FLAME;
	AsciiString m_fireFXBone;
	const SageFXList *m_fireFX = nullptr;
	RA3UpgradeMuxData::CustomAnim m_customAnim;
	Bool m_setBurnedStatus = TRUE;
	Bool m_swapModelWhenAflame = FALSE;
	Bool m_swapModelWhenQuenched = FALSE;
	Bool m_swapTextureWhenAflame = FALSE;
	Bool m_swapTextureWhenQuenched = FALSE;
	Bool m_burnContained = FALSE;
	Bool m_runToWater = FALSE;

	CC3FlammableUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseCustomAnim(INI *ini, void *instance, void *store, const void *userData);
};

class CC3FlammableUpdate : public UpdateModule, public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3FlammableUpdate, "CC3FlammableUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3FlammableUpdate, CC3FlammableUpdateModuleData)

public:
	CC3FlammableUpdate(Thing *thing, const ModuleData *moduleData);

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DAMAGE); }
	virtual DamageModuleInterface *getDamage() override { return this; }

	static CC3FlammableUpdate *of(const Object *obj);

	void tryToIgnite();
	void quench();
	Bool wouldIgnite() const;

	// UpdateModuleInterface
	virtual UpdateSleepTime update() override;

	// DamageModuleInterface
	virtual void onDamage(DamageInfo *damageInfo) override;
	virtual void onHealing(DamageInfo *damageInfo) override;
	virtual void onBodyDamageStateChange(const DamageInfo *, BodyDamageType, BodyDamageType) override {}

private:
	UpdateSleepTime calcSleepTime() const;
	void doAflameDamage();
	void startBurningSound();
	void stopBurningSound();
	Bool isStandingInWater() const;

	CC3FlammabilityStatusType m_status = CC3_FS_NORMAL;
	UnsignedInt m_aflameEndFrame = 0;
	UnsignedInt m_burnedEndFrame = 0;
	UnsignedInt m_damageEndFrame = 0;
	AudioHandle m_audioHandle = 0;
	Real m_flameDamageRemaining = 20.0f;
	UnsignedInt m_lastFlameDamageDealt = 0;
	Bool m_runningToWater = FALSE;
	UnsignedInt m_customAnimEndFrame = 0;
	ObjectID m_flameSource = INVALID_ID;
};
