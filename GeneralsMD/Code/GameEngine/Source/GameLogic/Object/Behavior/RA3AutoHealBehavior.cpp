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
// RA3AutoHealBehavior.cpp -- 1:1 Red Alert 3 module for AutoHealBehavior.xsd
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AutoHealBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

namespace
{
Bool ra3AutoHealTruncOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_AUTOHEAL_TRUNC_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (760850 -> 6FC780, E1) in combat: it has somebody to shoot at, a target of its AI's or of one of its weapons. GGC_RA3_HEAL_TARGET_OLD=1: it IS_ATTACKING
Bool inCombat(const Object *obj)
{
	if (!RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_TARGET_OLD")))
		return obj->getStatusBits().test(OBJECT_STATUS_IS_ATTACKING);
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->getCurrentVictim() != nullptr;
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3AutoHealBehavior *RA3AutoHealBehavior::of(Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3AutoHealBehavior");
	return obj ? static_cast<RA3AutoHealBehavior *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3AutoHealBehavior::activate(Object *obj, const AsciiString &moduleId, Bool deactivate)
{
	if (!obj || moduleId.isEmpty() || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_WAKE_OLD")))
		return;
	static const NameKeyType key = NAMEKEY("RA3AutoHealBehavior");
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
	{
		if ((*m)->getModuleNameKey() != key)
			continue;
		RA3AutoHealBehavior *heal = static_cast<RA3AutoHealBehavior *>(*m);
		if (heal->getRA3AutoHealBehaviorModuleData()->m_ra3ModuleId.compareNoCase(moduleId) == 0)
			heal->setWakeFrame(obj, deactivate ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AutoHealBehavior::effectiveHealingDelay() const
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	return d->m_healingDelayR4 != UINT_MAX && ra3AutoHealTruncOn() ? d->m_healingDelayR4 : d->m_healingDelay;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3AutoHealBehavior::effectiveStartHealingDelay() const
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	return d->m_startHealingDelayR4 != UINT_MAX && ra3AutoHealTruncOn() ? d->m_startHealingDelayR4 : d->m_startHealingDelay;
}

//-------------------------------------------------------------------------------------------------
/** (702770, E1) one that is active from the start: its upgrade is there, and its first look comes by chance within one
	* HealingDelay */
RA3AutoHealBehavior::RA3AutoHealBehavior(Thing *thing, const ModuleData *moduleData) : UpdateModule(thing, moduleData)
{
	m_radiusParticleSystemID = INVALID_PARTICLE_SYSTEM_ID;	// (the save's: no emitter in 1.12)
	m_soonestHealFrame = 0;
	m_stopped = false;
	if (!getRA3AutoHealBehaviorModuleData()->m_initiallyActive)
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
		return;
	}
	giveSelfUpgrade();
	const UnsignedInt within = effectiveHealingDelay();
	setWakeFrame(getObject(), UPDATE_SLEEP(GameLogicRandomValue(1, within)));
}

//-------------------------------------------------------------------------------------------------
RA3AutoHealBehavior::~RA3AutoHealBehavior()
{
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::stopHealing()
{
	m_stopped = true;
	m_soonestHealFrame = FOREVER;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::undoUpgrade()
{
	m_soonestHealFrame = 0;
	setUpgradeExecuted(FALSE);
}

//-------------------------------------------------------------------------------------------------
/** (6E0AC0, E1) hit: its next heal is StartHealingDelay from now; without one, the next frame, but not before the last heal's
	* delay is over. A hit of its own (DamageSubType SELF) puts nothing off. GGC_RA3_HEAL_SELF_HIT_OLD=1: it does */
void RA3AutoHealBehavior::onDamage(DamageInfo *damageInfo)
{
	if (m_stopped || !isUpgradeActive() || getRA3AutoHealBehaviorModuleData()->m_radius != 0.0f)
		return;
	const Int SELF_INFLICTED = 2;
	const Bool own = damageInfo != nullptr && damageInfo->in.m_ra3SubType == SELF_INFLICTED && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_SELF_HIT_OLD"));
	const UnsignedInt pause = own ? 0 : effectiveStartHealingDelay();
	if (pause > 0)
		setWakeFrame(getObject(), UPDATE_SLEEP(pause));
	else if (TheGameLogic->getFrame() > m_soonestHealFrame)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
/** (760850, 74AE00: Float_foldMods 20, E1) what one heal is, whole points: HealingAmount by the AUTO_HEAL modifiers on it */
Int RA3AutoHealBehavior::oneHeal() const
{
	const Int amount = getRA3AutoHealBehaviorModuleData()->m_healingAmount;
	const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(getObject());
	Real by = 1.0f;
	if (!pool || !RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_AUTO_HEAL_MOD_OLD")) || !pool->fold(SageAttributeModifierPool::AUTO_HEAL, by))
		return amount;
	return (Int)((Real)amount * by);
}

//-------------------------------------------------------------------------------------------------
/** ours before 760850 was read, and Command & Conquer 3's: asked at each heal */
Bool RA3AutoHealBehavior::heldBackOld() const
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	const char *old = GGC_LOGIC_ENV("GGC_RAU_BEHAVIORS_XSD_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (old && old[0] == '1'))
		return FALSE;
	if (d->m_healOnlyIfNotInCombat && getObject()->getStatusBits().test(OBJECT_STATUS_IS_ATTACKING))
		return TRUE;
	const BodyModuleInterface *body = d->m_healOnlyIfNotUnderAttack ? getObject()->getBodyModule() : nullptr;
	const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
	const UnsignedInt pause = effectiveStartHealingDelay();
	return hit && *hit != 0 && TheGameLogic->getFrame() < *hit + (pause > 0 ? pause : 30);
}

//-------------------------------------------------------------------------------------------------
/** (760850, E1) asleep without its upgrade, dead, or with all its health; put off by StartHealingDelay (or a second) while it
	* fights, if it heals only out of combat; else one heal each HealingDelay. Without its ObjectStatusValidation: asleep */
UpdateSleepTime RA3AutoHealBehavior::update()
{
	const RA3AutoHealBehaviorModuleData *d = getRA3AutoHealBehaviorModuleData();
	Object *obj = getObject();
	if (m_stopped || !isUpgradeActive() || obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt interval = effectiveHealingDelay();

	Bool allowed = d->m_ra3RequiredStatus.empty();
	for (const AsciiString &status : d->m_ra3RequiredStatus)
		allowed = allowed || RA3WeaponStatuses::isOn(obj, status.str());
	if (!allowed)	// (until something wakes it: a hit, the upgrade, the power that names it)
		return RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_WAKE_OLD")) ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP(interval > 0 ? interval : 1);

	const Bool own = RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_HEAL_COMBAT_OLD"));
	if (own && d->m_healOnlyIfNotInCombat && inCombat(obj))
	{
		const UnsignedInt pause = effectiveStartHealingDelay();
		return UPDATE_SLEEP(pause > 0 ? pause : LOGICFRAMES_PER_SECOND);
	}
	const Int amount = oneHeal();
	if (amount <= 0 && RA3ObjectExtension::isNew(GGC_LOGIC_ENV("GGC_RA3_AUTO_HEAL_MOD_OLD")))
		return UPDATE_SLEEP_NONE;
	const BodyModuleInterface *body = obj->getBodyModule();
	if (body->getHealth() >= body->getMaxHealth())
		return UPDATE_SLEEP_FOREVER;	// (onDamage wakes it)
	if (own || !heldBackOld())
	{
		obj->attemptHealing(amount, obj);
		m_soonestHealFrame = TheGameLogic->getFrame() + interval;
	}
	return UPDATE_SLEEP(interval);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	RA3UpgradeMux::upgradeMuxCRC(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	UpdateModule::xfer(xfer);
	RA3UpgradeMux::upgradeMuxXfer(xfer);
	xfer->xferUser(&m_radiusParticleSystemID, sizeof(ParticleSystemID));
	xfer->xferUnsignedInt(&m_soonestHealFrame);
	xfer->xferBool(&m_stopped);
}

//-------------------------------------------------------------------------------------------------
void RA3AutoHealBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	RA3UpgradeMux::upgradeMuxLoadPostProcess();
}

