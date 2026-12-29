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
// RA3ShieldBody.h -- Red Alert 3 1.12 ShieldBody & ShieldBodyUpdate
// (0x7E20A0 create, 0x765C30 xfer, 0x7D3390 attemptDamage, 0x71E210 recharge,
// 0x705FC0 syncArmorAndModelCond, 0x7E10A0 / 0x724570 ShieldBodyUpdate;
// CC3 1.9 0x671E7E create, 0x5F8EAE xfer, 0x65D54E attemptDamage,
// 0x5F0966 onStatusChanged, 0x5F0919 recharge, 0x5E4582 syncArmorAndModelCond,
// 0x67044D / 0x5F3C74 ShieldBodyUpdate).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/UpdateModule.h"

class SageFXList;
class RA3ShieldBodyUpdate;

//-------------------------------------------------------------------------------------------------
class RA3ShieldBodyModuleData : public RA3ActiveBodyModuleData
{
public:
	Real m_shieldAmount = 0.0f;
	AsciiString m_shieldArmor;
	UnsignedInt m_rechargeIdleTime = 0;
	Int m_activeCondition = -1;
	const SageFXList *m_enabledFX = nullptr;
	const SageFXList *m_depleteFX = nullptr;
	const SageFXList *m_rechargeEndFX = nullptr;
	const SageFXList *m_takeDamageFX = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ShieldBody : public RA3ActiveBody
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ShieldBody, "RA3ShieldBody")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3ShieldBody, RA3ShieldBodyModuleData)

public:
	RA3ShieldBody(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3ShieldBody *of(const Object *obj);
	static Bool retailShieldOn();
	static void notifyShieldStatusChanged(Object *obj);

	Real getShield() const { return m_shield; }
	Real getMaxShield() const { return getRA3ShieldBodyModuleData() ? getRA3ShieldBodyModuleData()->m_shieldAmount : 0.0f; }
	Bool isShieldEnabled() const { return m_enabled; }

	virtual void attemptDamage(DamageInfo *damageInfo) override;

	/// Retail 0x5F0919 / 0x71E210: called when RA3ShieldBodyUpdate wakes after ShieldRechargeIdleTime
	void recharge();
	/// Legacy 1-second poll when GGC_CC3_SHIELD_BODY_OLD=1
	void thinkOld();

protected:
	virtual Real absorbDamage(const DamageInfo *damageInfo, Real amount) override;

private:
	Bool isShieldStatusActive() const;
	Bool isShieldUp() const;
	void syncArmorAndModelCond();
	void onShieldStatusChanged();
	void scheduleRechargeWake(UnsignedInt delayFrames);
	void sleepRechargeUpdate();
	RA3ShieldBodyUpdate *findShieldUpdate() const;
	void setUpOld(Bool up);

	Real m_shield;
	Bool m_enabled;
	Bool m_up;
	UnsignedInt m_lastHitFrame;
};

//-------------------------------------------------------------------------------------------------
class RA3ShieldBodyUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3ShieldBodyUpdate, "RA3ShieldBodyUpdate")
	MAKE_STANDARD_MODULE_MACRO(RA3ShieldBodyUpdate)

public:
	RA3ShieldBodyUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3ShieldBodyUpdate *of(const Object *obj);

	virtual UpdateSleepTime update() override;
};
