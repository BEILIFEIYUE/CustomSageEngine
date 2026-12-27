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

// RA3PrematureDischargeSpecialPower.cpp -- see RA3PrematureDischargeSpecialPower.h.

#include "PreRTS.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "GameLogic/RA3Pathfinder.h"

#include "GameLogic/Module/RA3PrematureDischargeSpecialPower.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"

#include <algorithm>

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialPowerModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "MinFraction", INI::parsePercentToReal, nullptr, offsetof(RA3PrematureDischargeSpecialPowerModuleData, m_minFraction) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3PrematureDischargeSpecialPower::RA3PrematureDischargeSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialPowerModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
RA3PrematureDischargeSpecialPower::~RA3PrematureDischargeSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
Bool RA3PrematureDischargeSpecialPower::executeDischarge()
{
	const RA3PrematureDischargeSpecialPowerModuleData *d = getRA3PrematureDischargeSpecialPowerModuleData();
	Object *obj = getObject();
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	Weapon *weapon = obj->getCurrentWeapon();
	if (!weapon || weapon->getStatus() != PRE_ATTACK)
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const AIUpdateInterface *ai = obj->getAI();
	const Int total = RA3Weapon::orNone(weapon).getRA3PreAttackTotal(obj, ai ? ai->getCurrentVictim() : nullptr);
	const UnsignedInt finish = weapon->getPreAttackFinishedFrame();
	Real fraction = 1.0f;
	if (total > 0 && finish > now)
		fraction = (Real)(total - (Int)(finish - now)) / (Real)total;
	fraction = std::min(1.0f, std::max(d->m_minFraction, fraction));
	weapon->setPreAttackFinishedFrame(now);
	if (RA3Weapon::ra3ChargeScalarOn())
	{
		const Real raw = total > 0 && finish > now ? (Real)(total - (Int)(finish - now)) / (Real)total : 1.0f;
		RA3Weapon::orNone(weapon).ra3SetPreProgress(std::min(1.0f, std::max(0.0f, raw)));
		RA3WeaponStatuses::set(obj, "PREEMPT_PRE_ATTACK", TRUE);
		return TRUE;
	}
	if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(obj))
		pool->scaleDamageFor(fraction, 5);
	return TRUE;
}

/// GGC_RA3_DISCHARGE_POWER_OLD=1, and Command & Conquer 3's games: the bodies ...Old
Bool RA3PrematureDischargeSpecialPower::ownSteps()
{
	const char *old = GGC_LOGIC_ENV( "GGC_RA3_DISCHARGE_POWER_OLD" );
	return TheGlobalData->m_ra3Only && !Sage::tiberiumGame() && RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}

#include "RA3PrematureDischargeSpecialPowerOld.inl"

/// (7C97D0) the power goes off, and its object has PREEMPT_PRE_ATTACK: what its weapon charges now it lets go (6F9100: RA3Weapon), or its next one
void RA3PrematureDischargeSpecialPower::doSpecialPower( UnsignedInt commandOptions )
{
	if( !ownSteps() )
	{
		doSpecialPowerOld( commandOptions );
		return;
	}
	RA3SpecialPowerModule::doSpecialPower( commandOptions );
	RA3WeaponStatuses::set( getObject(), "PREEMPT_PRE_ATTACK", TRUE );
	for( Int slot = 0; slot < RA3_WEAPONSLOT_COUNT; ++slot )
		if( RA3Weapon *weapon = RA3Weapon::of( getObject()->getWeaponInWeaponSlot( (WeaponSlotType)slot ) ) )
			weapon->ra3LetGo();
}

/// (6D7510, 6D7470) with a target or a place: the same, that is dropped
void RA3PrematureDischargeSpecialPower::doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions )
{
	if( ownSteps() )
		doSpecialPower( commandOptions );
	else
		doSpecialPowerAtObjectOld( obj, commandOptions );
}

void RA3PrematureDischargeSpecialPower::doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions )
{
	if( ownSteps() )
		doSpecialPower( commandOptions );
	else
		doSpecialPowerAtLocationOld( loc, angle, commandOptions );
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPower::crc( Xfer *xfer )
{
	RA3SpecialPowerModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPower::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	RA3SpecialPowerModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3PrematureDischargeSpecialPower::loadPostProcess()
{
	RA3SpecialPowerModule::loadPostProcess();
}
