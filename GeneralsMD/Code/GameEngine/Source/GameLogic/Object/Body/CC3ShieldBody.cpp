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
// CC3ShieldBody.cpp -- the Scrin's force field (CC3ShieldBody.h, multi-game 1.3.15)
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/Armor.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CC3ShieldBody.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
void CC3ShieldBodyModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ActiveBodyModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ShieldAmount", INI::parseReal, nullptr, offsetof(CC3ShieldBodyModuleData, m_shieldAmount) },
		{ "ShieldArmor", INI::parseAsciiString, nullptr, offsetof(CC3ShieldBodyModuleData, m_shieldArmor) },
		{ "ShieldRechargeIdleTime", INI::parseDurationUnsignedInt, nullptr, offsetof(CC3ShieldBodyModuleData, m_rechargeIdleTime) },
		{ "ShieldActiveModelCondition", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof(CC3ShieldBodyModuleData, m_activeCondition) },
		{ "ShieldEnabledFX", INI::parseFXList, nullptr, offsetof(CC3ShieldBodyModuleData, m_enabledFX) },
		{ "ShieldDepleteFX", INI::parseFXList, nullptr, offsetof(CC3ShieldBodyModuleData, m_depleteFX) },
		{ "ShieldRechargeEndFX", INI::parseFXList, nullptr, offsetof(CC3ShieldBodyModuleData, m_rechargeEndFX) },
		{ "ShieldTakeDamageFX", INI::parseFXList, nullptr, offsetof(CC3ShieldBodyModuleData, m_takeDamageFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBody::CC3ShieldBody( Thing *thing, const ModuleData *moduleData )
	: ActiveBody( thing, moduleData ), m_shield(0.0f), m_enabled(FALSE), m_up(FALSE), m_lastHitFrame(0)
{
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBody::~CC3ShieldBody()
{
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBody *CC3ShieldBody::of(const Object *obj)
{
	return obj ? dynamic_cast<CC3ShieldBody *>(obj->getBodyModule()) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/** its shield's model condition and armor set */
//-------------------------------------------------------------------------------------------------
void CC3ShieldBody::setUp(Bool up)
{
	if (up == m_up)
		return;
	m_up = up;
	const CC3ShieldBodyModuleData *d = getCC3ShieldBodyModuleData();
	Object *obj = getObject();
	if (d->m_activeCondition >= 0 && d->m_activeCondition < MODELCONDITION_COUNT)
	{
		if (up)
			obj->setModelConditionState((ModelConditionFlagType)d->m_activeCondition);
		else
			obj->clearModelConditionState((ModelConditionFlagType)d->m_activeCondition);
	}
	if (up)
		setArmorSetFlag(ARMORSET_SHIELDBODY_ENABLED);
	else
		clearArmorSetFlag(ARMORSET_SHIELDBODY_ENABLED);
}

//-------------------------------------------------------------------------------------------------
/** what the shield takes of `amount`; the rest for its health */
//-------------------------------------------------------------------------------------------------
Real CC3ShieldBody::absorbDamage( const DamageInfo *damageInfo, Real amount )
{
	if (amount <= 0.0f || damageInfo == nullptr || damageInfo->in.m_kill || damageInfo->in.m_damageType == DAMAGE_UNRESISTABLE ||
	    damageInfo->in.m_damageType == DAMAGE_HEALING)
		return amount;
	// (a hit while it is down puts the recharge off too)
	if (m_enabled)
		m_lastHitFrame = TheGameLogic->getFrame();
	if (!m_up || m_shield <= 0.0f)
		return amount;
	const CC3ShieldBodyModuleData *d = getCC3ShieldBodyModuleData();
	Object *obj = getObject();
	Real toShield = amount;
	if (d->m_shieldArmor.isNotEmpty() && TheArmorStore)
		if (const ArmorTemplate *a = TheArmorStore->findArmorTemplate(d->m_shieldArmor))
			toShield = a->adjustDamage(damageInfo->in.m_damageType, amount);
	FXList::doFXObj(d->m_takeDamageFX, obj);
	if (toShield <= m_shield)
	{
		m_shield -= toShield;
		return 0.0f;
	}
	// what it could not take, in proportion
	const Real left = amount * (toShield - m_shield) / toShield;
	m_shield = 0.0f;
	setUp(FALSE);
	FXList::doFXObj(d->m_depleteFX, obj);
	return left;
}

//-------------------------------------------------------------------------------------------------
/** every second: on or off by the status; full again after a while without hits */
//-------------------------------------------------------------------------------------------------
void CC3ShieldBody::think()
{
	const CC3ShieldBodyModuleData *d = getCC3ShieldBodyModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;
	const Bool enabled = RA3WeaponStatuses::isOn(obj, "SHIELDBODY_ENABLED") && d->m_shieldAmount > 0.0f;
	if (enabled != m_enabled)
	{
		m_enabled = enabled;
		m_shield = enabled ? d->m_shieldAmount : 0.0f;
		setUp(enabled);
		if (enabled)
			FXList::doFXObj(d->m_enabledFX, obj);
		return;
	}
	if (!m_enabled || m_shield >= d->m_shieldAmount || d->m_rechargeIdleTime == 0)
		return;
	if (TheGameLogic->getFrame() < m_lastHitFrame + d->m_rechargeIdleTime)
		return;
	const Bool wasDown = !m_up;
	m_shield = d->m_shieldAmount;
	setUp(TRUE);
	FXList::doFXObj(d->m_rechargeEndFX ? d->m_rechargeEndFX : (wasDown ? d->m_enabledFX : nullptr), obj);
}

//-------------------------------------------------------------------------------------------------
void CC3ShieldBody::crc( Xfer *xfer )
{
	ActiveBody::crc( xfer );
	xfer->xferReal( &m_shield );
	xfer->xferBool( &m_enabled );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version: the shield, whether it is enabled and up, when it was last hit */
//-------------------------------------------------------------------------------------------------
void CC3ShieldBody::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	ActiveBody::xfer( xfer );
	xfer->xferReal( &m_shield );
	xfer->xferBool( &m_enabled );
	xfer->xferBool( &m_up );
	xfer->xferUnsignedInt( &m_lastHitFrame );
}

//-------------------------------------------------------------------------------------------------
void CC3ShieldBody::loadPostProcess()
{
	ActiveBody::loadPostProcess();
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBodyUpdate::CC3ShieldBodyUpdate( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
CC3ShieldBodyUpdate::~CC3ShieldBodyUpdate()
{
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime CC3ShieldBodyUpdate::update()
{
	CC3ShieldBody *body = CC3ShieldBody::of(getObject());
	if (body == nullptr || getObject()->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	body->think();
	return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
void CC3ShieldBodyUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void CC3ShieldBodyUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void CC3ShieldBodyUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
