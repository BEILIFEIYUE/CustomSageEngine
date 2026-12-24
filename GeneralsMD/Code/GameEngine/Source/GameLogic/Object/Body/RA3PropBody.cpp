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

// FILE: RA3PropBody.cpp //////////////////////////////////////////////////////////////////////////
// Standalone Red Alert 3 / Uprising PropBody module (PropBody.xsd, retail IDA 0x007A32D0).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/BitFlagsIO.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3BuildingDestruction.h"
#include "GameLogic/Module/RA3HitReactionBehavior.h"
#include "GameLogic/Module/RA3PropBody.h"
#include "GameLogic/Object.h"

namespace
{
constexpr UnsignedInt kInvalidBodyTimestamp = ~0u;
constexpr Real kPropFullHealth = 100.0f;

Bool ra3PropBodyKillOnlyOn(const Object *obj)
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return TRUE;
	if (obj && obj->isKindOf(KINDOF_PROJECTILE))
	{
		const char *old = GGC_LOGIC_ENV("GGC_RA3_PROJ_BODY_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PROPBODY_OLD");
	return !(old != nullptr && old[0] == '1');
}
} // namespace

//-------------------------------------------------------------------------------------------------
RA3PropBody::RA3PropBody(Thing *thing, const ModuleData *moduleData) :
	BodyModule(thing, moduleData),
	m_currentHealth(kPropFullHealth),
	m_prevHealth(kPropFullHealth),
	m_maxHealth(kPropFullHealth),
	m_initialHealth(kPropFullHealth),
	m_curDamageState(BODY_PRISTINE),
	m_nextRA3DamageFXFrame(0),
	m_lastRA3DamageFXType(-1),
	m_lastDamageTimestamp(kInvalidBodyTimestamp),
	m_lastHealingTimestamp(kInvalidBodyTimestamp),
	m_frontCrushed(FALSE),
	m_backCrushed(FALSE),
	m_lastDamageCleared(FALSE),
	m_indestructible(FALSE),
	m_curArmorSet(nullptr)
{
	validateArmorAndDamageFX();
}

//-------------------------------------------------------------------------------------------------
RA3PropBody::~RA3PropBody()
{
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::validateArmorAndDamageFX() const
{
	const RA3ArmorTemplateSet *set = TheRA3ArmorTemplateStore
		? TheRA3ArmorTemplateStore->findArmorTemplateSet(getObject()->getTemplate(), m_curArmorSetFlags)
		: nullptr;
	if (set && set != m_curArmorSet)
	{
		if (set->getArmorTemplate() && TheRA3ArmorTemplateStore)
			m_curArmor = TheRA3ArmorTemplateStore->makeArmor(set->getArmorTemplate());
		else
			m_curArmor.clear();
		m_curArmorSet = set;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::doDamageFX(const DamageInfo *damageInfo)
{
	const Int hitFXType = RA3DamageHitScope::currentDamageFXType();
	if (TheGlobalData && TheGlobalData->m_ra3Only && hitFXType >= 0 && m_curArmorSet && m_curArmorSet->getDamageFX())
	{
		Object *source = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
		Coord3D hitPt;
		const Coord3D *fallbackHit = nullptr;
		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (!source && RA3Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1') &&
		    RA3BuildingDestruction::HitScope::hitPointFor(damageInfo, hitPt))
		{
			fallbackHit = &hitPt;
		}
		RA3ActiveBody::playObjectDamageFX(m_curArmorSet->getDamageFX(), hitFXType,
			damageInfo->out.m_actualDamageDealt, source, getObject(), m_nextRA3DamageFXFrame, m_lastRA3DamageFXType, fallbackHit);
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3PropBody::estimateDamage(DamageInfoInput &damageInfo) const
{
	validateArmorAndDamageFX();
	if (RA3ActiveBody::healNoArmorOn())
	{
		if (damageInfo.m_damageType == DAMAGE_HEALING && m_currentHealth >= m_maxHealth)
			return 0.0f;
		return RA3ActiveBody::computeArmorStep(getObject(), m_curArmor, damageInfo, TRUE);
	}
	return m_curArmor.adjustDamage(damageInfo.m_damageType, damageInfo.m_amount);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::attemptDamage(DamageInfo *damageInfo)
{
	validateArmorAndDamageFX();

	if (damageInfo == nullptr || m_indestructible)
		return;

	damageInfo->out.m_actualDamageDealt = 0.0f;
	damageInfo->out.m_actualDamageClipped = 0.0f;

	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;

	if (!damageInfo->in.m_kill && ra3PropBodyKillOnlyOn(obj))
	{
		damageInfo->out.m_noEffect = TRUE;
		return;
	}

	if (damageInfo->in.m_damageType == DAMAGE_HEALING && !damageInfo->in.m_kill)
	{
		attemptHealing(damageInfo);
		return;
	}

	Object *damager = TheGameLogic->findObjectByID(damageInfo->in.m_sourceID);
	if (damager)
		damageInfo->in.m_sourceTemplate = damager->getTemplate();

	Real amount = damageInfo->in.m_kill ? m_currentHealth :
		RA3ActiveBody::computeArmorStep(obj, m_curArmor, damageInfo->in, FALSE);
	if (!damageInfo->in.m_kill && damageInfo->in.m_damageType != DAMAGE_UNRESISTABLE)
		amount *= m_damageScalar;

	Bool damageFxDone = FALSE;
	if (amount > 0.0f || damageInfo->in.m_kill)
	{
		const BodyDamageType oldState = m_curDamageState;
		internalChangeHealth(-amount);

		damageInfo->out.m_actualDamageDealt = amount;
		damageInfo->out.m_actualDamageClipped = m_prevHealth - m_currentHealth;

		m_lastDamageInfo = *damageInfo;
		m_lastDamageCleared = FALSE;
		m_lastDamageTimestamp = TheGameLogic->getFrame();

		if (m_lastDamageInfo.in.m_sourceID != INVALID_ID)
		{
			if (Object *srcObj = TheGameLogic->findObjectByID(m_lastDamageInfo.in.m_sourceID))
			{
				Player *srcPlayer = srcObj->getControllingPlayer();
				obj->getControllingPlayer()->setAttackedBy(srcPlayer->getPlayerIndex());
			}
		}

		if (m_currentHealth < m_prevHealth)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onDamage(damageInfo);
			RA3HitReactionBehavior::ra3HitReaction(obj, damageInfo);
		}

		if (m_curDamageState != oldState)
		{
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
				if (DamageModuleInterface *d = (*m)->getDamage())
					d->onBodyDamageStateChange(damageInfo, oldState, m_curDamageState);
		}

		const char *hitLifeOld = GGC_LOGIC_ENV("GGC_RA3_HIT_PARTICLE_LIFE_OLD");
		if (TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(hitLifeOld != nullptr && hitLifeOld[0] == '1'))
		{
			doDamageFX(damageInfo);
			damageFxDone = TRUE;
		}

		if (m_currentHealth <= 0.0f && m_prevHealth > 0.0f)
		{
			if (damager)
				damager->scoreTheKill(obj);
			obj->onDie(damageInfo);
		}
	}

	if (!damageFxDone)
		doDamageFX(damageInfo);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::attemptHealing(DamageInfo *damageInfo)
{
	if (damageInfo == nullptr)
		return;
	if (damageInfo->in.m_damageType != DAMAGE_HEALING)
	{
		attemptDamage(damageInfo);
		return;
	}
	damageInfo->out.m_noEffect = TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::setDamageState(BodyDamageType newState)
{
	const Real desiredHealth = (newState == BODY_RUBBLE) ? 0.0f : m_maxHealth;
	internalChangeHealth(desiredHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::setInitialHealth(Int initialPercent)
{
	m_prevHealth = m_currentHealth;
	const Real newHealth = (initialPercent / 100.0f) * m_initialHealth;
	internalChangeHealth(newHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::setMaxHealth(Real maxHealth, MaxHealthChangeType)
{
	m_maxHealth = maxHealth;
	m_initialHealth = maxHealth;
	if (m_currentHealth > maxHealth)
		internalChangeHealth(maxHealth - m_currentHealth);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::internalChangeHealth(Real delta)
{
	m_prevHealth = m_currentHealth;
	m_currentHealth += delta;
	if (m_currentHealth > m_maxHealth)
		m_currentHealth = m_maxHealth;
	if (m_currentHealth < 0.0f)
		m_currentHealth = 0.0f;

	const BodyDamageType oldState = m_curDamageState;
	m_curDamageState = (m_currentHealth <= 0.0f) ? BODY_RUBBLE : BODY_PRISTINE;
	if (m_curDamageState == BODY_RUBBLE && getObject()->isKindOf(KINDOF_STRUCTURE))
		RA3ActiveBody::applyStructureRubbleTransition(getObject());

	if (m_curDamageState != oldState && !getObject()->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		evaluateVisualCondition();

	getObject()->setEffectivelyDead(m_currentHealth <= 0.0f);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::evaluateVisualCondition()
{
	if (Drawable *draw = getObject()->getDrawable())
		draw->reactToBodyDamageStateChange(m_curDamageState);
}

//-------------------------------------------------------------------------------------------------
const UnsignedInt *RA3PropBody::getLastDamageTimestamp() const
{
#if RETAIL_COMPATIBLE_CRC
	return &m_lastDamageTimestamp;
#else
	return m_lastDamageTimestamp != kInvalidBodyTimestamp ? &m_lastDamageTimestamp : nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
const UnsignedInt *RA3PropBody::getLastHealingTimestamp() const
{
#if RETAIL_COMPATIBLE_CRC
	return &m_lastHealingTimestamp;
#else
	return m_lastHealingTimestamp != kInvalidBodyTimestamp ? &m_lastHealingTimestamp : nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::crc(Xfer *xfer)
{
	BodyModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	BodyModule::xfer(xfer);

	xfer->xferReal(&m_currentHealth);
	xfer->xferReal(&m_prevHealth);
	xfer->xferReal(&m_maxHealth);
	xfer->xferReal(&m_initialHealth);
	xfer->xferUser(&m_curDamageState, sizeof(BodyDamageType));
	xfer->xferSnapshot(&m_lastDamageInfo);
	xfer->xferUnsignedInt(&m_lastDamageTimestamp);
	xfer->xferUnsignedInt(&m_lastHealingTimestamp);
	xfer->xferBool(&m_frontCrushed);
	xfer->xferBool(&m_backCrushed);
	xfer->xferBool(&m_lastDamageCleared);
	xfer->xferBool(&m_indestructible);
	m_curArmorSetFlags.xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3PropBody::loadPostProcess()
{
	BodyModule::loadPostProcess();
}
