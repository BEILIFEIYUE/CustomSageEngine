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


// RA3PrematureDischargeUpdate.cpp -- the Wave-force artillery's premature discharge (RA3PrematureDischargeUpdate.h, R5.10)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Module/RA3PrematureDischargeUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (E145 12-04, BHR-2: PREEMPT_PRE_ATTACK)
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SpecialPowerTemplate", INI::parseSpecialPowerTemplate, nullptr, offsetof(RA3PrematureDischargeUpdateModuleData, m_specialPowerTemplate) },
		{ "MinFraction", INI::parsePercentToReal, nullptr, offsetof(RA3PrematureDischargeUpdateModuleData, m_minFraction) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PrematureDischargeUpdate::RA3PrematureDischargeUpdate( Thing *thing, const ModuleData *moduleData )
	: SpecialPowerUpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

//-------------------------------------------------------------------------------------------------
RA3PrematureDischargeUpdate::~RA3PrematureDischargeUpdate()
{
}

//-------------------------------------------------------------------------------------------------
/** Its special power: if its weapon is charging, the shot now, its damage in proportion to the charge */
//-------------------------------------------------------------------------------------------------
Bool RA3PrematureDischargeUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *,
	const Coord3D *, const Waypoint *, UnsignedInt )
{
	const RA3PrematureDischargeUpdateModuleData *d = getRA3PrematureDischargeUpdateModuleData();
	Object *obj = getObject();
	if (!specialPowerTemplate || specialPowerTemplate != d->m_specialPowerTemplate || obj->isEffectivelyDead())
		return FALSE;
	Weapon *weapon = obj->getCurrentWeapon();
	if (!weapon || weapon->getStatus() != PRE_ATTACK)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const AIUpdateInterface *ai = obj->getAI();
	const Int total = weapon->getRA3PreAttackTotal(obj, ai ? ai->getCurrentVictim() : nullptr);
	const UnsignedInt finish = weapon->getPreAttackFinishedFrame();
	Real fraction = 1.0f;
	if (total > 0 && finish > now)
		fraction = (Real)(total - (Int)(finish - now)) / (Real)total;
	fraction = std::min(1.0f, std::max(d->m_minFraction, fraction));
	weapon->setPreAttackFinishedFrame(now);
	// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2 / R45C-5; C3D8E0 +0x2C 7C97D0, E1 + E2) PREEMPT_PRE_ATTACK on its
	// owner (the shot now: its PreFire ended above) and the shot's multiplier the PreFire's progress (Weapon::ra3SetPreProgress;
	// MinFraction is not the original's). GGC_RA3_CHARGE_SCALAR_OLD=1: the damage modifier below, as before
	if (Weapon::ra3ChargeScalarOn())
	{
		const Real raw = total > 0 && finish > now ? (Real)(total - (Int)(finish - now)) / (Real)total : 1.0f;
		weapon->ra3SetPreProgress(std::min(1.0f, std::max(0.0f, raw)));
		RA3WeaponStatuses::set(obj, "PREEMPT_PRE_ATTACK", TRUE);
		return TRUE;
	}
	// (the shot comes within the next frames)
	if (RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj))
		pool->scaleDamageFor(fraction, 5);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeUpdate::crc( Xfer *xfer )
{
	SpecialPowerUpdateModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	SpecialPowerUpdateModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeUpdate::loadPostProcess()
{
	SpecialPowerUpdateModule::loadPostProcess();
}
