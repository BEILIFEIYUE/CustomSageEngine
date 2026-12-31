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
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "Common/SageGame.h"
#include "Common/GlobalData.h"

#include "GameLogic/Module/RA3WeaponFireSpecialAbilityUpdate.h"
#include "Common/LogicSwitch.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3BezierProjectileUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameClient/RA3DrawableExtension.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"

#include <algorithm>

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
/// (7CBBE5-7CBBED, E2) 719BF0: before each shot at an object the clip is filled. CSE_RA3_ABILITY_REFILL_OLD=1: it is not, so a ClipSize of 1 did for one shot
/// at an object in a life (a Burst Drone held on to something once and never again)
static Bool refills()
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_REFILL_OLD" );
	return !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

/** Its weapon is its own, one from its making on (76C250), and fires when it is ready (its machine in state 0) and its clip not empty (790D80). At an object the
	* clip is filled first (719BF0). After a shot at no object it is loaded (790FB0, 725830, 7BDF60), had it a round or not: the clip is full at once, and it is
	* ready after ClipReloadTime, or at once without one. After a shot at an object nothing loads it (75A460, 6DC190).
	* The time of the loading is seen only while the ability goes on. CSE_RA3_ABILITY_CLIP_OLD=1: a new weapon for each shot, as before */
Bool RA3WeaponFireSpecialAbilityUpdate::mayFire() const
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_CLIP_OLD" );
	return Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) || ( !m_loads && m_shots != 0 );
}

void RA3WeaponFireSpecialAbilityUpdate::load()
{
	const WeaponTemplate *weapon = getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_weapon;
	if( m_shots < 0 || m_shots >= weapon->getClipSize() )
		return;
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_RELOADING_OLD" );
	const Bool states = RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
	WeaponBonus bonus;
	if( const SageAttributeModifierPool *pool = states ? SageAttributeModifierPool::of( getObject() ) : nullptr )		// (6F8FE0, as RA3Weapon::computeBonus)
	{
		const Real rate = pool->multiplier( SageAttributeModifierPool::RATE_OF_FIRE );
		bonus.setField( WeaponBonus::RATE_OF_FIRE, rate < 0.01f && !SageAttributeModifierPool::zeroOn() ? 0.01f : rate );
	}
	if( states )
		RA3ObjectScripts::clipEvent( getObject(), FALSE );		// (7BDF60: event 17, before the draw)
	const Int frames = RA3WeaponTemplate::of( weapon ).getClipReloadTimeForReload( bonus );
	m_shots = weapon->getClipSize();
	m_loads = frames > 0;
	m_loadedOn = TheGameLogic->getFrame() + (UnsignedInt)std::max( frames, 0 );
	// ABILITY_RELOADING (7BDF60, 742590; E1): its status meanwhile, event 18 at its end. CSE_RA3_ABILITY_RELOADING_OLD=1: neither, nor event 17, nor its rate of fire
	static const Int s_reloading = RA3WeaponStatuses::statusIndex( "IS_RELOADING_WEAPON" );
	if( states && !m_loads )
		RA3ObjectScripts::clipEvent( getObject(), TRUE );
	if( m_loads && s_reloading >= 0 && states )
		RA3WeaponStatuses::setTimedStatus( getObject(), s_reloading, TheGameLogic->getFrame(), m_loadedOn );
}

/// (7CBD90) its weapon's frame; with FaceTarget it goes on turning to its goal where it stands while it unpacks: with no goal, to the map's corner
Bool RA3WeaponFireSpecialAbilityUpdate::step()
{
	if( m_loads && TheGameLogic->getFrame() >= m_loadedOn )
	{
		m_loads = FALSE;
		const char *old = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_RELOADING_OLD" );
		if( RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' ) )
			RA3ObjectScripts::clipEvent( getObject(), TRUE );		// (742590)
	}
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
/** (6F9550, 713BD0) a leap has a weapon's rolls too: with HitPercentage 0 (two of the data, only used as abilities) it is
	* aimed at a place beside the target; not at a bridge. CSE_RA3_ABILITY_LEAP_MISS_OLD=1: always at the target */
static Bool leapMisses( const Object *leaper, const Object *target, const WeaponTemplate *weapon, Coord3D &lands )
{
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_ABILITY_LEAP_MISS_OLD" );
	if( !TheGlobalData->m_ra3Only || Sage::tiberiumGame() || !RA3Pathfinder::ra3Rules4Game() || ( old != nullptr && old[0] == '1' ) )
		return FALSE;
	auto isBridge = [target]()
	{
		for( const char *kind : { "BRIDGE", "BRIDGE_ENDCAP", "BRIDGE_GATEHOUSE", "BRIDGE_SEGMENT" } )
			if( RA3GameObjectTemplate::isNamedKindOf( target->getTemplate(), kind ) )
				return TRUE;
		return FALSE;
	};
	if( !refills() && isBridge() )
		return FALSE;
	Coord3D beside;
	if( !RA3WeaponTemplate::of( weapon ).ra3RollMiss( leaper, target, beside ) || isBridge() )		// (747810 rolls for a bridge too; 75A7B2-75A7D9 keeps it)
		return FALSE;
	lands = beside;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (7CBA60) its weapon at the target, or at the place, or where it stands. Whatever the weapon's own range is: StartAbilityRange was the ability's.
	* A weapon whose projectile is its unit: that flies there. Then BusyForDuration. When it may not fire, none of that. The charge anew in any case.
	* (Not here, for no data of Red Alert 3 has it: DestealthClosestObjectMatchingFilter, 738380) */
void RA3WeaponFireSpecialAbilityUpdate::trigger()
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3WeaponFireSpecialAbilityUpdateModuleData();
	Object *obj = getObject();
	if( uprisingSteps() && targetObject() == nullptr && obj->isEffectivelyDead() )		// (7D472A)
		return;
	if( refills() && targetObject() != nullptr && m_shots >= 0 && !m_loads && d->m_weapon != nullptr )
		m_shots = d->m_weapon->getClipSize();
	if( d->m_weapon != nullptr && mayFire() )
	{
		Object *target = targetObject();
		Coord3D at = target != nullptr ? *target->getPosition() : m_atPos || m_target != INVALID_ID ? m_targetPos : *obj->getPosition();
		if( target == nullptr )
			scatter( at, d->m_weapon );
		RA3BezierProjectileUpdate *flies = RA3WeaponTemplate::of( d->m_weapon ).isRA3ProjectileSelf() ? RA3BezierProjectileUpdate::of( obj ) : nullptr;
		if( flies != nullptr )
		{
			const Bool misses = target != nullptr && leapMisses( obj, target, d->m_weapon, at );
			flies->launch( d->m_weapon, misses ? nullptr : target, at, FALSE );
		}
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
		if( d->m_weapon->getClipSize() > 0 )
		{
			m_shots = ( m_shots < 0 ? d->m_weapon->getClipSize() : m_shots ) - 1;
			if( target == nullptr )
				load();
		}
		if( d->m_busyTimeR4 > 0 )
			busyTill( TheGameLogic->getFrame() + d->m_busyTimeR4 );
	}
	else if( refills() && d->m_weapon != nullptr && !m_loads )
	{
		// (790FB0, 725830) at a place, what the shot at an object before left was nothing: no shot; loaded, and busy
		load();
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
	// (its slot's WEAPONSLOTID_n off too, whatever weapon of the unit put it on)
	static const ModelConditionFlagType SLOT[] = { MODELCONDITION_WEAPONSLOTID_01, MODELCONDITION_WEAPONSLOTID_02, MODELCONDITION_WEAPONSLOTID_03,
		MODELCONDITION_WEAPONSLOTID_04, MODELCONDITION_WEAPONSLOTID_05, MODELCONDITION_WEAPONSLOTID_06, MODELCONDITION_WEAPONSLOTID_07,
		MODELCONDITION_WEAPONSLOTID_08, MODELCONDITION_WEAPONSLOTID_09, MODELCONDITION_WEAPONSLOTID_10 };
	const Int given = getRA3WeaponFireSpecialAbilityUpdateModuleData()->m_weaponSlotId, slot = given >= 1 ? given : 1;		// (WeaponSlotID's default: 1)
	if( slot <= 10 )
		getObject()->clearModelConditionState( SLOT[slot - 1] );
}


void RA3WeaponFireSpecialAbilityUpdate::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3WeaponFireSpecialAbilityUpdate::xfer( Xfer *xfer )
{
	XferVersion v = 2;		// 2: its weapon's clip
	xfer->xferVersion( &v, 2 );
	RA3SpecialAbilityUpdate::xfer( xfer );
	if( v >= 2 )
	{
		xfer->xferInt( &m_shots );
		xfer->xferBool( &m_loads );
		xfer->xferUnsignedInt( &m_loadedOn );
	}
}
void RA3WeaponFireSpecialAbilityUpdate::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
