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
// RA3ShieldBody.cpp -- Red Alert 3 1.12 & Command & Conquer 3 1.9 ShieldBody
// & ShieldBodyUpdate (RA3 0x7E20A0, 0x7D3390, 0x71E210, 0x705FC0, 0x724570;
// CC3 0x671E7E, 0x65D54E, 0x5F0966, 0x5F0919, 0x5E4582, 0x5D1A9A, 0x5F3C74).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Armor.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3ShieldBody.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3ArmorTemplate.h"
#include "GameLogic/RA3ArmorTemplateSet.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3ShieldBodyModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3ActiveBodyModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "ShieldAmount", INI::parseReal, nullptr, offsetof(RA3ShieldBodyModuleData, m_shieldAmount) },
		{ "ShieldArmor", INI::parseAsciiString, nullptr, offsetof(RA3ShieldBodyModuleData, m_shieldArmor) },
		{ "ShieldRechargeIdleTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3ShieldBodyModuleData, m_rechargeIdleTime) },
		{ "ShieldActiveModelCondition", ModelConditionFlags::parseSingleBitFromINI, nullptr, offsetof(RA3ShieldBodyModuleData, m_activeCondition) },
		{ "ShieldEnabledFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ShieldBodyModuleData, m_enabledFX) },
		{ "ShieldDepleteFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ShieldBodyModuleData, m_depleteFX) },
		{ "ShieldRechargeEndFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ShieldBodyModuleData, m_rechargeEndFX) },
		{ "ShieldTakeDamageFX", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3ShieldBodyModuleData, m_takeDamageFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBody::RA3ShieldBody(Thing *thing, const ModuleData *moduleData)
	: RA3ActiveBody(thing, moduleData), m_shield(0.0f), m_enabled(FALSE), m_up(FALSE), m_lastHitFrame(0)
{
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBody::~RA3ShieldBody()
{
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBody *RA3ShieldBody::of(const Object *obj)
{
	return obj ? dynamic_cast<RA3ShieldBody *>(obj->getBodyModule()) : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldBody::retailShieldOn()
{
	if (Sage::tiberiumGame())
	{
		const char *old = GGC_LOGIC_ENV("GGC_CC3_SHIELD_BODY_OLD");
		return !(old != nullptr && old[0] == '1');
	}
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHIELD_BODY_OLD");
	return !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::notifyShieldStatusChanged(Object *obj)
{
	if (!retailShieldOn())
		return;
	if (RA3ShieldBody *sb = of(obj))
		sb->onShieldStatusChanged();
}

//-------------------------------------------------------------------------------------------------
/// 0x5D1A9A / 0x71E210: SHIELDBODY_ENABLED must be ON and CLONED must be OFF.
Bool RA3ShieldBody::isShieldStatusActive() const
{
	const Object *obj = getObject();
	return obj != nullptr && !obj->isEffectivelyDead() &&
		RA3WeaponStatuses::isOn(obj, "SHIELDBODY_ENABLED") &&
		!RA3WeaponStatuses::isOn(obj, "CLONED");
}

//-------------------------------------------------------------------------------------------------
Bool RA3ShieldBody::isShieldUp() const
{
	return isShieldStatusActive() && m_shield > 0.0f;
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBodyUpdate *RA3ShieldBody::findShieldUpdate() const
{
	return RA3ShieldBodyUpdate::of(getObject());
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::scheduleRechargeWake(UnsignedInt delayFrames)
{
	Object *obj = getObject();
	RA3ShieldBodyUpdate *upd = findShieldUpdate();
	if (obj == nullptr || upd == nullptr || TheGameLogic == nullptr)
		return;
	if (delayFrames == 0)
	{
		TheGameLogic->friend_awakenUpdateModule(obj, upd, UPDATE_SLEEP_FOREVER);
		return;
	}
	TheGameLogic->friend_awakenUpdateModule(obj, upd, TheGameLogic->getFrame() + delayFrames);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::sleepRechargeUpdate()
{
	Object *obj = getObject();
	RA3ShieldBodyUpdate *upd = findShieldUpdate();
	if (obj != nullptr && upd != nullptr && TheGameLogic != nullptr)
		TheGameLogic->friend_awakenUpdateModule(obj, upd, UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
/// 0x5E4582 (CC3 E2) / 0x705FC0 (RA3 E2): synchronize RA3_ARMORSET_SHIELDBODY_ENABLED (22) and
/// ShieldActiveModelCondition with (SHIELDBODY_ENABLED && !CLONED && m_shield > 0.0f).
void RA3ShieldBody::syncArmorAndModelCond()
{
	const Bool active = isShieldUp();
	m_up = active;
	setRA3ArmorSetFlag(RA3_ARMORSET_SHIELDBODY_ENABLED, active);
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	Object *obj = getObject();
	if (obj != nullptr && d->m_activeCondition >= 0 && d->m_activeCondition < MODELCONDITION_COUNT)
	{
		if (active)
			obj->setModelConditionState((ModelConditionFlagType)d->m_activeCondition);
		else
			obj->clearModelConditionState((ModelConditionFlagType)d->m_activeCondition);
	}
}

//-------------------------------------------------------------------------------------------------
/// 0x5F0966 (CC3 E2): immediate transition when SHIELDBODY_ENABLED or CLONED changes on the object.
void RA3ShieldBody::onShieldStatusChanged()
{
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	Object *obj = getObject();
	if (obj == nullptr || obj->isEffectivelyDead())
		return;
	const Bool enabled = isShieldStatusActive() && d->m_shieldAmount > 0.0f;
	if (enabled == m_enabled)
		return;
	m_enabled = enabled;
	if (enabled)
	{
		m_shield = d->m_shieldAmount;
		syncArmorAndModelCond();
		sleepRechargeUpdate();
		SageFXList::doFXObj(d->m_enabledFX, obj);
	}
	else
	{
		m_shield = 0.0f;
		syncArmorAndModelCond();
		sleepRechargeUpdate();
	}
}

//-------------------------------------------------------------------------------------------------
/// 0x5F0919 (CC3 E2) / 0x71E210 (RA3 E2): recharge shield to full after ShieldRechargeIdleTime.
void RA3ShieldBody::recharge()
{
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	Object *obj = getObject();
	if (obj == nullptr || obj->isEffectivelyDead())
		return;
	if (isShieldStatusActive() && d->m_shieldAmount > m_shield)
	{
		const Bool wasDown = !m_up;
		SageFXList::doFXObj(d->m_rechargeEndFX ? d->m_rechargeEndFX : (wasDown ? d->m_enabledFX : nullptr), obj);
		m_shield = d->m_shieldAmount;
		m_enabled = TRUE;
		syncArmorAndModelCond();
	}
}

//-------------------------------------------------------------------------------------------------
/// 0x65D54E (CC3 E2) / 0x7D3390 (RA3 E2): evaluate ShieldArmor BEFORE ActiveBody::attemptDamage,
/// absorb up to min(rawIn, m_shield, shieldAdjusted), call RA3ActiveBody::attemptDamage on the
/// overflow WHILE RA3_ARMORSET_SHIELDBODY_ENABLED is still active, then deduct m_shield, sync
/// armor/modelcondition, play TakeDamage/Deplete FX, and schedule ShieldRechargeIdleTime wake.
void RA3ShieldBody::attemptDamage(DamageInfo *damageInfo)
{
	if (!retailShieldOn())
	{
		RA3ActiveBody::attemptDamage(damageInfo);
		return;
	}
	if (damageInfo == nullptr)
		return;

	Object *obj = getObject();
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	if (!m_enabled && isShieldStatusActive() && d->m_shieldAmount > 0.0f && m_lastHitFrame == 0)
		onShieldStatusChanged();

	Real absorbed = 0.0f;
	const Real rawAmount = damageInfo->in.m_amount;
	const DamageType dtype = damageInfo->in.m_damageType;

	if (!obj->isEffectivelyDead() && !damageInfo->in.m_kill && isShieldUp() &&
	    rawAmount > 0.0f && dtype != DAMAGE_HEALING && dtype != DAMAGE_UNRESISTABLE)
	{
		Real shieldAdjusted = rawAmount;
		if (d->m_shieldArmor.isNotEmpty())
		{
			const RA3ArmorTemplate *ra3Tmpl = TheRA3ArmorTemplateStore
				? TheRA3ArmorTemplateStore->findArmorTemplate(d->m_shieldArmor)
				: nullptr;
			if (ra3Tmpl != nullptr)
			{
				shieldAdjusted = RA3ActiveBody::computeArmorStep(
					obj, TheRA3ArmorTemplateStore->makeArmor(ra3Tmpl), damageInfo->in, FALSE);
			}
			else if (TheArmorStore != nullptr)
			{
				if (const ArmorTemplate *zhTmpl = TheArmorStore->findArmorTemplate(d->m_shieldArmor))
					shieldAdjusted = zhTmpl->adjustDamage(dtype, rawAmount);
			}
		}
		absorbed = std::min(rawAmount, std::min(m_shield, shieldAdjusted));
		if (absorbed < 0.0f)
			absorbed = 0.0f;
	}

	damageInfo->in.m_amount = rawAmount - absorbed;
	RA3ActiveBody::attemptDamage(damageInfo);

	if (absorbed != 0.0f)
	{
		SageFXList::doFXObj(d->m_takeDamageFX, obj);
		m_shield = std::max(0.0f, m_shield - absorbed);
		syncArmorAndModelCond();
		if (m_shield <= 0.0f)
			SageFXList::doFXObj(d->m_depleteFX, obj);
		m_lastHitFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
		scheduleRechargeWake(d->m_rechargeIdleTime);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::setUpOld(Bool up)
{
	if (up == m_up)
		return;
	m_up = up;
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	Object *obj = getObject();
	if (d->m_activeCondition >= 0 && d->m_activeCondition < MODELCONDITION_COUNT)
	{
		if (up)
			obj->setModelConditionState((ModelConditionFlagType)d->m_activeCondition);
		else
			obj->clearModelConditionState((ModelConditionFlagType)d->m_activeCondition);
	}
}

//-------------------------------------------------------------------------------------------------
Real RA3ShieldBody::absorbDamage(const DamageInfo *damageInfo, Real amount)
{
	if (retailShieldOn())
		return amount;
	if (amount <= 0.0f || damageInfo == nullptr || damageInfo->in.m_kill ||
	    damageInfo->in.m_damageType == DAMAGE_UNRESISTABLE || damageInfo->in.m_damageType == DAMAGE_HEALING)
		return amount;
	if (m_enabled)
		m_lastHitFrame = TheGameLogic->getFrame();
	if (!m_up || m_shield <= 0.0f)
		return amount;
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	Object *obj = getObject();
	Real toShield = amount;
	if (d->m_shieldArmor.isNotEmpty() && TheArmorStore != nullptr)
	{
		if (const ArmorTemplate *a = TheArmorStore->findArmorTemplate(d->m_shieldArmor))
			toShield = a->adjustDamage(damageInfo->in.m_damageType, amount);
	}
	SageFXList::doFXObj(d->m_takeDamageFX, obj);
	if (toShield <= m_shield)
	{
		m_shield -= toShield;
		return 0.0f;
	}
	const Real left = amount * (toShield - m_shield) / toShield;
	m_shield = 0.0f;
	setUpOld(FALSE);
	SageFXList::doFXObj(d->m_depleteFX, obj);
	return left;
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::thinkOld()
{
	const RA3ShieldBodyModuleData *d = getRA3ShieldBodyModuleData();
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;
	const Bool enabled = RA3WeaponStatuses::isOn(obj, "SHIELDBODY_ENABLED") && d->m_shieldAmount > 0.0f;
	if (enabled != m_enabled)
	{
		m_enabled = enabled;
		m_shield = enabled ? d->m_shieldAmount : 0.0f;
		setUpOld(enabled);
		if (enabled)
			SageFXList::doFXObj(d->m_enabledFX, obj);
		return;
	}
	if (!m_enabled || m_shield >= d->m_shieldAmount || d->m_rechargeIdleTime == 0)
		return;
	if (TheGameLogic->getFrame() < m_lastHitFrame + d->m_rechargeIdleTime)
		return;
	const Bool wasDown = !m_up;
	m_shield = d->m_shieldAmount;
	setUpOld(TRUE);
	SageFXList::doFXObj(d->m_rechargeEndFX ? d->m_rechargeEndFX : (wasDown ? d->m_enabledFX : nullptr), obj);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::crc(Xfer *xfer)
{
	RA3ActiveBody::crc(xfer);
	xfer->xferReal(&m_shield);
	xfer->xferBool(&m_enabled);
}

//-------------------------------------------------------------------------------------------------
/// 0x765C30 (RA3 E2) / 0x5F8EAE (CC3 E2)
void RA3ShieldBody::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3ActiveBody::xfer(xfer);
	xfer->xferReal(&m_shield);
	xfer->xferBool(&m_enabled);
	xfer->xferBool(&m_up);
	xfer->xferUnsignedInt(&m_lastHitFrame);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBody::loadPostProcess()
{
	RA3ActiveBody::loadPostProcess();
	if (retailShieldOn())
		syncArmorAndModelCond();
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBodyUpdate::RA3ShieldBodyUpdate(Thing *thing, const ModuleData *moduleData)
	: UpdateModule(thing, moduleData)
{
	setWakeFrame(getObject(), RA3ShieldBody::retailShieldOn() ? UPDATE_SLEEP_FOREVER : UPDATE_SLEEP_NONE);
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBodyUpdate::~RA3ShieldBodyUpdate()
{
}

//-------------------------------------------------------------------------------------------------
RA3ShieldBodyUpdate *RA3ShieldBodyUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ShieldBodyUpdate");
	return obj ? static_cast<RA3ShieldBodyUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

//-------------------------------------------------------------------------------------------------
/// 0x5F3C74 (CC3 E2) / 0x724570 (RA3 E2): sleeps forever until woken by attemptDamage, then recharges once.
UpdateSleepTime RA3ShieldBodyUpdate::update()
{
	RA3ShieldBody *body = RA3ShieldBody::of(getObject());
	if (body == nullptr || getObject()->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (RA3ShieldBody::retailShieldOn())
	{
		body->recharge();
		return UPDATE_SLEEP_FOREVER;
	}
	body->thinkOld();
	return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBodyUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBodyUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3ShieldBodyUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
