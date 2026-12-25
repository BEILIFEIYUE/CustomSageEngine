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

#include "PreRTS.h"

#include "GameLogic/Module/RA3WeaponFireSpecialAbilityUpdate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameClient/RA3DrawableExtension.h"

void RA3WeaponFireSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
}

RA3WeaponFireSpecialAbilityUpdate::RA3WeaponFireSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

RA3WeaponFireSpecialAbilityUpdate::~RA3WeaponFireSpecialAbilityUpdate() {}

//-------------------------------------------------------------------------------------------------
/// (7CBD90) with FaceTarget it goes on turning to its goal where it stands while it unpacks: with no goal, to the map's corner
Bool RA3WeaponFireSpecialAbilityUpdate::step()
{
	AIUpdateInterface *ai = getObject()->getAI();
	if( m_stage == STAGE_UNPACKING && ai != nullptr && getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_faceTarget )
		if( RA3Locomotor *locomotor = RA3AIUpdateInterface::fromAI( ai )->getRA3CurLocomotor() )
		{
			const Object *target = targetObject();
			locomotor->turnTowards( getObject(), target != nullptr ? *target->getPosition() : m_targetPos );
		}
	return RA3SpecialAbilityUpdate::step();
}

/// (76C3E0) ModelConditionsOnUnpack, WhichSpecialWeapon's SPECIAL_WEAPON_n
void RA3WeaponFireSpecialAbilityUpdate::startUnpacking()
{
	RA3SpecialAbilityUpdate::startUnpacking();
	getObject()->setModelConditionFlags( getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_unpackConditions );
	getObject()->setModelConditionFlags( getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_specialWeaponConditions );
}

/// (785840)
void RA3WeaponFireSpecialAbilityUpdate::startPacking()
{
	getObject()->clearModelConditionFlags( getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_unpackConditions );
	RA3SpecialAbilityUpdate::startPacking();
}

/// (76C540) neither unpacking nor packing up goes on while its unit flies
Bool RA3WeaponFireSpecialAbilityUpdate::stepAnimation()
{
	return isThrown( getObject() ) || RA3SpecialAbilityUpdate::stepAnimation();
}

//-------------------------------------------------------------------------------------------------
/** (7CBA60) its weapon at the target, or at the place, or where it stands. Whatever the weapon's own range is: StartAbilityRange was the ability's.
	* A weapon whose projectile is its unit: that flies there. Then BusyForDuration, and the charge anew.
	* (Its weapon there is one it keeps, that fires only while its clip is not empty: ours is new for each shot) */
void RA3WeaponFireSpecialAbilityUpdate::trigger()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3WeaponFireSpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	if( d->m_weapon != nullptr )
	{
		Object *target = targetObject();
		Coord3D at = target != nullptr ? *target->getPosition() : m_atPos || m_target != INVALID_ID ? m_targetPos : *obj->getPosition();
		if( target == nullptr )
			scatter( at, d->m_weapon );
		RA3BezierProjectileUpdate *flies = RA3WeaponTemplate::of( d->m_weapon ).isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of( obj ) : nullptr;
		if( flies != nullptr )
			flies->launch( d->m_weapon, target, at, FALSE );
		else
		{
			Int *firing = RA3DrawableExtension::firingSlot();
			if( d->m_weaponSlotId >= 0 )
			{
				firing[0] = d->m_weaponSlotId;
				firing[1] = d->m_weaponSlotOrdering;
				firing[2] = (Int)obj->getID();
			}
			const RA3WeaponTemplateStore::RA3AbilityWeaponScope itsContactPoint;		// (747810)
			if( target != nullptr )
				TheRA3WeaponStore->createAndForceFireTempWeapon( d->m_weapon, obj, target );
			else
				TheWeaponStore->createAndFireTempWeapon( d->m_weapon, obj, &at );
			firing[0] = -1;
		}
		if( d->m_busyTimeR4 > 0 )
			busyTill( TheGameLogic->getFrame() + d->m_busyTimeR4 );
	}
	RA3SpecialAbilityUpdate::trigger();
	if( RA3SpecialPowerModule *module = powerModule() )
		module->startPowerRecharge();
}

/// (785870)
void RA3WeaponFireSpecialAbilityUpdate::end( Bool over, Bool aborted )
{
	RA3SpecialAbilityUpdate::end( over, aborted );
	getObject()->clearModelConditionFlags( getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_specialWeaponConditions );
}


void RA3WeaponFireSpecialAbilityUpdate::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3WeaponFireSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3WeaponFireSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
