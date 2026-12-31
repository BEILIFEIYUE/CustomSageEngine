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
// CC3DominateEnemySpecialPower.cpp -- Command & Conquer 3 / Kane's Wrath
// DominateEnemySpecialPower implementation (KW 1.02 IDA: trigger 0x0069C664,
// dominate 0x0069C532, changeHandsOrDefect 0x0069B3FF,
// HordeContain::playFXOnMembers 0x00626B07).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3DominateEnemySpecialPower.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/CC3TemporarilyDefectUpdate.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Orders.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
CC3DominateEnemySpecialPower::CC3DominateEnemySpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3DominateEnemySpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3DominateEnemySpecialPower::~CC3DominateEnemySpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
Bool CC3DominateEnemySpecialPower::cc3DominateOn()
{
	const char *old = CSE_LOGIC_ENV( "CSE_CC3_DOMINATE_ENEMY_OLD" );
	return TheGlobalData && TheGlobalData->m_ra3Only && Sage::tiberiumGame() && !( old != nullptr && old[0] == '1' );
}

//-------------------------------------------------------------------------------------------------
void CC3DominateEnemySpecialPower::trigger()
{
	if( !cc3DominateOn() )
	{
		RA3DominateEnemySpecialPower::trigger();
		return;
	}
	// Calls RA3SpecialAbilityUpdate::trigger(), which invokes onTriggered(targetObject(), m_targetPos).
	RA3SpecialAbilityUpdate::trigger();
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069C664) Direct target object -> single dominate(target, true) and return;
/// otherwise 2D radius scan around m_targetPos (at), followed by FiringFX on caster and TriggerFX at m_targetPos.
void CC3DominateEnemySpecialPower::onTriggered( Object *target, const Coord3D &at )
{
	if( !cc3DominateOn() )
		return;

	Object *caster = getObject();
	if( caster == nullptr )
		return;

	if( target != nullptr )
	{
		dominateCC3( target, TRUE );
		return;
	}

	const RA3DominateEnemySpecialPowerModuleData *d = dominateData();
	const Coord3D &center = m_atPos ? m_targetPos : at;

	// (KW 0x0069C6C2..0x0069C746) PartitionFilterAlive + PartitionFilterSameMapStatus(caster) +
	// PartitionFilterRejectByObjectStatus(HORDE_MEMBER, bit 38) + PartitionFilterRelationship(caster, ALLOW_ENEMIES = 1),
	// queried at &m_targetPos with DominateRadius (+236) and distance mode 0 (FROM_CENTER_2D).
	PartitionFilterAlive filterAlive;
	PartitionFilterSameMapStatus filterSameMap( caster );
	PartitionFilterRelationship filterEnemy( caster, PartitionFilterRelationship::ALLOW_ENEMIES );
	PartitionFilter *filters[] = { &filterEnemy, &filterAlive, &filterSameMap, nullptr };

	std::vector<Object *> victims;
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &center, d->m_dominateRadius, FROM_CENTER_2D, filters );
		MemoryPoolObjectHolder hold( iter );
		for( Object *o = iter->first(); o != nullptr; o = iter->next() )
		{
			if( RA3HordeMemberUpdate::of( o ) != nullptr || RA3WeaponStatuses::isOn( o, "HORDE_MEMBER" ) )
				continue;
			victims.push_back( o );
		}
	}

	for( Object *o : victims )
		dominateCC3( o, FALSE );

	// (KW 0x0069C76E..0x0069C781) FiringFX (+248) on caster.
	if( d->m_firingFX != nullptr )
		SageFXList::doFXObj( d->m_firingFX, caster );

	// (KW 0x0069C789..0x0069C7A5) TriggerFX (+240) at target ground location (&m_targetPos).
	if( d->m_triggerFX != nullptr )
		SageFXList::doFXPos( d->m_triggerFX, &center );
}

//-------------------------------------------------------------------------------------------------
/// (KW 0x0069C532)
void CC3DominateEnemySpecialPower::dominateCC3( Object *target, Bool isDirectTarget )
{
	const RA3DominateEnemySpecialPowerModuleData *d = dominateData();
	Object *caster = getObject();
	if( target == nullptr || caster == nullptr || target == caster )
		return;
	if( target->getTeam() == caster->getTeam() )
		return;

	// (KW 0x0069C55F..0x0069C56E) AttributeModifierAffects (+252) ObjectFilter check against caster's player.
	if( !d->m_dominateFilter.matches( target, caster ) )
		return;

	// (KW 0x0069C574..0x0069C57C) Reject UNDER_CONSTRUCTION (status bit 2 = 0x4).
	if( target->testStatus( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return;

	// (KW 0x0069C582..0x0069C5C6) Squad member handling: in AOE (!isDirectTarget) return immediately;
	// on direct target (isDirectTarget) redirect target to its KINDOF_HORDE squad.
	if( Object *squad = RA3HordeMemberUpdate::squadOf( target ) )
	{
		if( !isDirectTarget )
			return;
		target = squad;
	}

	// (KW 0x0069C5C8..0x0069C5D0) Reject AIRBORNE_TARGET (status bit 6 = 0x40).
	if( target->isAirborneTarget() )
		return;

	// (KW 0x0069C5D6..0x0069C5E8) PermanentlyConvert (+256) -> changeHandsOrDefect(target, caster, permanentlyConvert).
	if( CC3TemporarilyDefectUpdate::cc3TempDefectOn() || d->m_permanentlyConvert )
	{
		RA3TemporarilyDefectUpdate::changeHandsOrDefect( target, caster, d->m_permanentlyConvert );
	}
	else if( Player *owner = caster->getControllingPlayer() )
	{
		// Fallback when CSE_CC3_TEMP_DEFECT_OLD=1 while CSE_CC3_DOMINATE_ENEMY_OLD is unset.
		target->setTemporaryTeam( owner->getDefaultTeam() );
		if( RA3HordeContain *squad = RA3HordeContain::of( target ) )
		{
			squad->makeNow();
			for( Int i = 0; i < squad->getMemberCount(); ++i )
				if( Object *m = TheGameLogic->findObjectByID( squad->getMember( i ) ) )
					if( !m->isEffectivelyDead() )
						m->setTemporaryTeam( owner->getDefaultTeam() );
		}
	}

	// (KW 0x0069C5ED..0x0069C610) Post-defection AI idle order on target (and CustomSageEngine squad members).
	if( AIUpdateInterface *ai = target->getAI() )
		RA3Orders::aiIdle( ai, RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
	if( RA3HordeContain *squad = RA3HordeContain::of( target ) )
	{
		for( Int i = 0; i < squad->getMemberCount(); ++i )
			if( Object *m = TheGameLogic->findObjectByID( squad->getMember( i ) ) )
				if( !m->isEffectivelyDead() && m->getAI() != nullptr )
					RA3Orders::aiIdle( m->getAI(), RA3Orders::ORIGIN_ABILITY, CMD_FROM_AI );
	}

	// (KW 0x0069C615..0x0069C65A) DominatedFX (+244): if target has HordeContain (0x006383B7),
	// HordeContain(this+312) vt+0x218 (0x00626B07) plays DominatedFX on each living squad member;
	// otherwise plays DominatedFX directly on target.
	if( d->m_dominatedFX != nullptr )
	{
		if( RA3HordeContain *squad = RA3HordeContain::of( target ) )
		{
			for( Int i = 0; i < squad->getMemberCount(); ++i )
				if( Object *m = TheGameLogic->findObjectByID( squad->getMember( i ) ) )
					if( !m->isEffectivelyDead() )
						SageFXList::doFXObj( d->m_dominatedFX, m );
		}
		else
		{
			SageFXList::doFXObj( d->m_dominatedFX, target );
		}
	}
}
