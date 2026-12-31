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

#include "Common/SageGame.h"

#include "GameLogic/Module/RA3DominateEnemySpecialPower.h"
#include "Common/Xfer.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3Player.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3ObjectFilter.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/RA3ShapeTest.h"
#include "GameLogic/RA3SpecialPowerTemplate.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Module/RA3TemporarilyDefectUpdate.h"
#include "GameLogic/Module/RA3ToggleAbilityUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"

void RA3DominateEnemySpecialPowerModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3SpecialAbilityUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "TriggerFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3DominateEnemySpecialPowerModuleData, m_triggerFX ) },
		{ "FiringFX", SageFXListStore::parseRA3FXList, nullptr, offsetof( RA3DominateEnemySpecialPowerModuleData, m_firingFX ) },
		{ "PermanentlyConvert", INI::parseBool, nullptr, offsetof( RA3DominateEnemySpecialPowerModuleData, m_permanentlyConvert ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add( dataFieldParse );
}

RA3DominateEnemySpecialPower::RA3DominateEnemySpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3SpecialAbilityUpdate( thing, moduleData )
{
}

RA3DominateEnemySpecialPower::~RA3DominateEnemySpecialPower() {}

//-------------------------------------------------------------------------------------------------
/** (7C7960) then its target is its owner's, or with none all those within DominateRadius are: those a ball of that radius round it touches (9969C0), whom
	* the power's own ObjectFilter takes as well (6DEB30). CSE_RA3_DOMINATE_AREA_OLD=1: from centre to centre, and that filter is not asked. (TriggerFX plays at its goal: with none that is the
	* map's corner, where nobody sees it. The original's, not played here) */
void RA3DominateEnemySpecialPower::trigger()
{
	RA3SpecialAbilityUpdate::trigger();
	Object *obj = getObject();
	if( Object *target = targetObject() )
	{
		dominate( target );
		return;
	}
	const Real radius = getRA3DominateEnemySpecialPowerModuleData()->m_dominateRadius;
	const Bool own = RA3ObjectExtension::isNew( CSE_LOGIC_ENV( "CSE_RA3_DOMINATE_AREA_OLD" ) );
	const RA3SpecialPowerTemplate *power = getRA3DominateEnemySpecialPowerModuleData()->m_specialPowerTemplate;
	const RA3ObjectFilter *takes = own && power != nullptr ? power->getRA3ObjectFilter() : nullptr;
	std::vector<Object *> around;
	{
		SimpleObjectIterator *iter = own ? ThePartitionManager->iterateObjectsInRange( obj->getPosition(), radius, FROM_BOUNDINGSPHERE_3D )
			: ThePartitionManager->iterateObjectsInRange( obj, radius, FROM_CENTER_2D );
		MemoryPoolObjectHolder hold( iter );
		for( Object *o = iter->first(); o != nullptr; o = iter->next() )
			if( !o->isEffectivelyDead() && ( !own || ( RA3ShapeTest::extentsTest( o, *obj->getPosition(), radius ) && ( takes == nullptr || takes->matches( o, obj ) ) ) ) )
				around.push_back( o );
	}
	for( Object *o : around )
		dominate( o );
}

/** (7C2C60, for good: PermanentlyConvert, which all of the data's have) an ability it is at is called off, it is selected no more, it is nobody's
	* slave and makes no slaves of its own; then it is in the team its new owner gets things in (7C7060 -> 83B300). It is told nothing: it does what it did. Those inside it do not
	* go over with it (7C6010: theirs is the way for a time, and none of Red Alert 3 has the TemporarilyDefectUpdate that goes with it). The count of
	* its player's power (83B580, 83B4F0) is his team's here; what it takes is never a building */
void RA3DominateEnemySpecialPower::changeHands( Object *target )
{
	if( !dominateData()->m_permanentlyConvert && RA3TemporarilyDefectUpdate::ra3TempDefectOn() )
	{
		RA3TemporarilyDefectUpdate::changeHandsOrDefect( target, getObject(), FALSE );
		return;
	}
	static const Int busy = RA3WeaponStatuses::statusIndex( "SPECIAL_ABILITY_PACKING_UNPACKING_OR_USING" );
	if( target->getAI() != nullptr && busy >= 0 && RA3WeaponStatuses::isOn( target, busy ) )
	{
		RA3SpecialAbilityUpdate::ra3CancelForFreeze( target );
		RA3ToggleAbilityUpdate::ra3FlowCancelForFreeze( target );
	}
	if( Drawable *draw = target->getDrawable() )
		if( draw->isSelected() )
			TheInGameUI->deselectDrawable( draw );
	for( BehaviorModule **m = target->getBehaviorModules(); *m != nullptr; ++m )
		if( SlavedUpdateInterface *slave = ( *m )->getSlavedUpdateInterface() )
		{
			slave->onSlaverDie( nullptr );
			break;
		}
	for( BehaviorModule **m = target->getBehaviorModules(); *m != nullptr; ++m )
		if( RA3SpawnBehavior *spawner = dynamic_cast<RA3SpawnBehavior *>( *m ) )
		{
			spawner->stopSpawning();
			break;
		}
	Team *team = RA3Player::givenTeam( getObject()->getControllingPlayer() );
	if( team != target->getTeam() )
		target->setTeam( team );
}

/// (7C77E0) not itself nor one of its own, what AttributeModifierAffects takes, done, and not in the air
void RA3DominateEnemySpecialPower::dominate( Object *target )
{
	const RA3SpecialAbilityUpdateModuleData *d = getRA3DominateEnemySpecialPowerModuleData();
	Object *obj = getObject();
	Player *owner = obj->getControllingPlayer();
	if( target == obj || owner == nullptr || target->getTeam() == obj->getTeam() || !d->m_dominateFilter.matches( target, obj ) ||
		target->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) || target->isAirborneTarget() )
		return;
	const char *old = CSE_LOGIC_ENV( "CSE_RA3_BRIBE_HANDS_OLD" );
	if( Sage::tiberiumGame() || ( old != nullptr && old[0] == '1' ) )
	{
		target->setTeam( owner->getDefaultTeam() );
		if( AIUpdateInterface *ai = target->getAI() )
			RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
	}
	else
		changeHands( target );
	if( d->m_dominatedFX != nullptr )
		SageFXList::doFXObj( d->m_dominatedFX, target );
}


void RA3DominateEnemySpecialPower::crc( Xfer *xfer ) { RA3SpecialAbilityUpdate::crc( xfer ); }
void RA3DominateEnemySpecialPower::xfer( Xfer *xfer )
{
	XferVersion v = 1;
	xfer->xferVersion( &v, 1 );
	RA3SpecialAbilityUpdate::xfer( xfer );
}
void RA3DominateEnemySpecialPower::loadPostProcess() { RA3SpecialAbilityUpdate::loadPostProcess(); }
