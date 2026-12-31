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
// RA3SlowDeathBehavior.h -- 1:1 module for SlowDeath.xsd (completely decoupled
// from Zero Hour SlowDeathBehavior).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/SlowDeathBehavior.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3OCL/RA3ObjectCreationList.h"

#include <vector>

class SageFXList;
class WeaponTemplate;
class DamageInfo;

//-------------------------------------------------------------------------------------------------
class RA3SlowDeathBehaviorModuleData : public UpdateModuleData
{
public:
	RA3DieMuxData m_dieMuxData;
	Real m_sinkRate = 0.0f;
	Int m_probabilityModifier = 10;
	Real m_modifierBonusPerOverkillPercent = 0.0f;
	UnsignedInt m_sinkDelay = 0;
	UnsignedInt m_sinkDelayVariance = 0;
	Real m_destructionAltitude = -10.0f;
	UnsignedInt m_destructionDelay = 0;
	UnsignedInt m_destructionDelayVariance = 0;
	std::vector<const SageFXList *> m_fx[SD_PHASE_COUNT];
	RA3OCLVec m_ocls[SD_PHASE_COUNT];
	WeaponTemplateVec m_weapons[SD_PHASE_COUNT];
	Real m_flingForce = 0.0f;
	Real m_flingForceVariance = 0.0f;
	Real m_flingPitch = 0.0f;
	Real m_flingPitchVariance = 0.0f;
	ModelConditionFlags m_deathFlags;
	std::vector<AsciiString> m_sounds[SD_PHASE_COUNT];
	Bool m_fade = FALSE;
	UnsignedInt m_fadeTime = 0;
	UnsignedInt m_fadeDelay = 0;
	UnsignedInt m_sinkDelayR4 = UINT_MAX;
	UnsignedInt m_destructionDelayR4 = UINT_MAX;
	UnsignedInt m_fadeDelayR4 = UINT_MAX;
	Real m_sinkRatePerFrame = -1.0f;

	enum
	{
		HAS_FX = 1,
		HAS_OCL = 2,
		HAS_WEAPON = 4,
		HAS_NON_LOD_EFFECTS = (HAS_OCL | HAS_WEAPON)
	};
	Byte m_maskOfLoadedEffects = 0;

	RA3SlowDeathBehaviorModuleData();
	static void buildFieldParse(MultiIniFieldParse &p);
	Bool hasNonLodEffects() const
	{
		return (m_maskOfLoadedEffects & HAS_NON_LOD_EFFECTS) != 0;
	}
};

//-------------------------------------------------------------------------------------------------
class RA3SlowDeathBehavior : public UpdateModule,
                             public DieModuleInterface,
                             public SlowDeathBehaviorInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SlowDeathBehavior, "RA3SlowDeathBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SlowDeathBehavior, RA3SlowDeathBehaviorModuleData)

public:
	RA3SlowDeathBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_DIE; }

	virtual DieModuleInterface *getDie() override { return this; }

	virtual UpdateSleepTime update() override;
	virtual SlowDeathBehaviorInterface *getSlowDeathBehaviorInterface() override { return this; }
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

	virtual void onDie(const DamageInfo *damageInfo) override;

	virtual void beginSlowDeath(const DamageInfo *damageInfo) override;
	virtual Int getProbabilityModifier(const DamageInfo *damageInfo) const override;
	virtual Bool isDieApplicable(const DamageInfo *damageInfo) const override
	{
		return getRA3SlowDeathBehaviorModuleData()->m_dieMuxData.isDieApplicable(getObject(), damageInfo);
	}

protected:
	enum
	{
		SLOW_DEATH_ACTIVATED,
		MIDPOINT_EXECUTED,
		FLUNG_INTO_AIR,
		BOUNCED,
		FADING
	};

	void doPhaseStuff(SlowDeathPhaseType sdphase);
	void flungStep();
	void sinkStep();
	void fadeStep(UnsignedInt now);
	Bool isSlowDeathActivated() const { return (m_flags & (1 << SLOW_DEATH_ACTIVATED)) != 0; }
	UnsignedInt getDestructionFrame() const { return m_destructionFrame; }

	UnsignedInt m_sinkFrame = 0;
	UnsignedInt m_midpointFrame = 0;
	UnsignedInt m_destructionFrame = 0;
	Real m_acceleratedTimeScale = 1.0f;
	UnsignedInt m_flags = 0;
	UnsignedInt m_fadeStart = 0;
};
