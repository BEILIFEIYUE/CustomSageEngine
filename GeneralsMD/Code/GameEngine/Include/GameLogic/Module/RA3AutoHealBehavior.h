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
// RA3AutoHealBehavior.h -- 1:1 Red Alert 3 module for AutoHealBehavior.xsd
// (completely decoupled from Zero Hour AutoHealBehavior).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/BitFlagsIO.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

#include <vector>

class ParticleSystem;
class ParticleSystemTemplate;

//-------------------------------------------------------------------------------------------------
class RA3AutoHealBehaviorModuleData : public UpdateModuleData
{
public:
	RA3UpgradeMuxData m_upgradeMuxData;
	Bool m_initiallyActive;
	Bool m_singleBurst;
	Int m_healingAmount;
	UnsignedInt m_healingDelay;
	UnsignedInt m_startHealingDelay;
	Real m_radius;
	Bool m_affectsWholePlayer;
	Bool m_skipSelfForHealing;
	Bool m_healOnlyIfNotUnderAttack;
	Bool m_healOnlyIfNotInCombat;
	std::vector<AsciiString> m_ra3RequiredStatus;
	AsciiString m_ra3ModuleId;	///< its id in the data (RA3ActivateModuleSpecialPower)
	UnsignedInt m_healingDelayR4;
	UnsignedInt m_startHealingDelayR4;
	KindOfMaskType m_kindOf;
	KindOfMaskType m_forbiddenKindOf;
	const ParticleSystemTemplate *m_radiusParticleSystemTmpl;
	const ParticleSystemTemplate *m_unitHealPulseParticleSystemTmpl;

	RA3AutoHealBehaviorModuleData()
	{
		m_initiallyActive = false;
		m_singleBurst = FALSE;
		m_healingAmount = 0;
		m_healingDelay = UINT_MAX;
		m_startHealingDelay = 0;
		m_radius = 0.0f;
		m_radiusParticleSystemTmpl = nullptr;
		m_unitHealPulseParticleSystemTmpl = nullptr;
		m_affectsWholePlayer = FALSE;
		m_skipSelfForHealing = FALSE;
		m_healOnlyIfNotUnderAttack = FALSE;
		m_healOnlyIfNotInCombat = FALSE;
		m_healingDelayR4 = UINT_MAX;
		m_startHealingDelayR4 = UINT_MAX;
		SET_ALL_KINDOFMASK_BITS(m_kindOf);
		m_forbiddenKindOf.clear();
	}

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		static const FieldParse dataFieldParse[] =
		{
			{ "StartsActive", INI::parseBool, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_initiallyActive) },
			{ "SingleBurst", INI::parseBool, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_singleBurst) },
			{ "HealingAmount", INI::parseInt, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_healingAmount) },
			{ "HealingDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_healingDelay) },
			{ "Radius", INI::parseReal, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_radius) },
			{ "KindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_kindOf) },
			{ "ForbiddenKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_forbiddenKindOf) },
			{ "RadiusParticleSystemName", INI::parseParticleSystemTemplate, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_radiusParticleSystemTmpl) },
			{ "UnitHealPulseParticleSystemName", INI::parseParticleSystemTemplate, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_unitHealPulseParticleSystemTmpl) },
			{ "StartHealingDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_startHealingDelay) },
			{ "AffectsWholePlayer", INI::parseBool, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_affectsWholePlayer) },
			{ "SkipSelfForHealing", INI::parseBool, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_skipSelfForHealing) },
			{ "HealOnlyIfNotUnderAttack", INI::parseBool, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_healOnlyIfNotUnderAttack) },
			{ "HealOnlyIfNotInCombat", INI::parseBool, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_healOnlyIfNotInCombat) },
			{ "RA3RequiredStatus", INI::parseAsciiStringVectorAppend, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_ra3RequiredStatus) },
			{ "RA3ModuleId", INI::parseAsciiString, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_ra3ModuleId) },
			{ "HealingDelayR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_healingDelayR4) },
			{ "StartHealingDelayR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3AutoHealBehaviorModuleData, m_startHealingDelayR4) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		UpdateModuleData::buildFieldParse(p);
		p.add(dataFieldParse);
		p.add(RA3UpgradeMuxData::getFieldParse(), offsetof(RA3AutoHealBehaviorModuleData, m_upgradeMuxData));
	}
};

//-------------------------------------------------------------------------------------------------
class RA3AutoHealBehavior : public UpdateModule,
                            public RA3UpgradeMux,
                            public DamageModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3AutoHealBehavior, "RA3AutoHealBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3AutoHealBehavior, RA3AutoHealBehaviorModuleData)

public:
	RA3AutoHealBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3AutoHealBehavior *of(Object *obj);

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | MODULEINTERFACE_DAMAGE; }

	virtual DamageModuleInterface *getDamage() override { return this; }

	virtual void onDamage(DamageInfo *damageInfo) override;
	virtual void onHealing(DamageInfo *damageInfo) override {}
	virtual void onBodyDamageStateChange(const DamageInfo *damageInfo, BodyDamageType oldState, BodyDamageType newState) override {}

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK(DISABLED_HELD); }

	void stopHealing();
	void undoUpgrade();
	/// (7098A0) a power that names it: it looks again next frame; deactivated: never by itself
	static void activate(Object *obj, const AsciiString &moduleId, Bool deactivate);

protected:
	virtual void upgradeImplementation() override
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	}

	virtual void getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const override
	{
		getRA3AutoHealBehaviorModuleData()->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	}

	virtual void performUpgradeFX() override
	{
		getRA3AutoHealBehaviorModuleData()->m_upgradeMuxData.performUpgradeFX(getObject());
	}

	virtual void processUpgradeRemoval() override
	{
		getRA3AutoHealBehaviorModuleData()->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
	}

	virtual Bool requiresAllActivationUpgrades() const override
	{
		return getRA3AutoHealBehaviorModuleData()->m_upgradeMuxData.m_requiresAllTriggers;
	}

	Bool isUpgradeActive() const { return isAlreadyUpgraded(); }

	virtual Bool isSubObjectsUpgrade() override { return false; }

private:
	Int oneHeal() const;
	Bool heldBackOld() const;
	UnsignedInt effectiveHealingDelay() const;
	UnsignedInt effectiveStartHealingDelay() const;

	ParticleSystemID m_radiusParticleSystemID;
	UnsignedInt m_soonestHealFrame;
	Bool m_stopped;
};
