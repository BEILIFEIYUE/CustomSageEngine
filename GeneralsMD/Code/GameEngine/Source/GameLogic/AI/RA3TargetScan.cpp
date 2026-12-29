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

// FILE: RA3TargetScan.cpp
// Desc: see RA3TargetScan.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>
#include <memory>

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/SageGame.h"
#include "GameClient/Drawable.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3StancesBehavior.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/RA3PartitionTree.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3TargetScan.h"
#include "GameLogic/RA3Visibility.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Weapon.h"

namespace RA3AI { Bool weaponsReachNow( const Object *obj, const Object *target ); }	// RA3FsmTable.cpp

namespace
{

Bool isOld( const char *value )
{
	return value != nullptr && value[0] == '1';
}

/// whom a unit does not take by itself, before another filter
class LeftAloneFilter : public PartitionFilter
{
public:
	explicit LeftAloneFilter( PartitionFilter *next ) : m_next( next ) { }
	virtual Bool allow( Object *other ) override
	{
		return !RA3WeaponStatuses::isOn( other, "INSIDE_GARRISON" ) && !RA3WeaponStatuses::isOn( other, "NON_AUTOACQUIRABLE" )
			&& ( m_next == nullptr || m_next->allow( other ) );
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "RA3TargetScan, left alone"; }
#endif
private:
	PartitionFilter *const m_next;
};

/// who does not run off the map, before another filter
class StayingFilter : public PartitionFilter
{
public:
	explicit StayingFilter( PartitionFilter *next ) : m_next( next ) { }
	virtual Bool allow( Object *other ) override { return !RA3WeaponStatuses::isOn( other, "FLEE_OFF_MAP" ) && m_next->allow( other ); }
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "RA3TargetScan, staying"; }
#endif
private:
	PartitionFilter *const m_next;
};

struct Worth
{
	const AttackPriorityInfo *priorities;
	Int most;
};

void weighPassenger( Object *passenger, void *data )
{
	Worth *worth = static_cast<Worth *>(data);
	worth->most = std::max( worth->most, worth->priorities->getPriority( passenger->getTemplate() ) );
}

/// whom it can attack: from where it is, or once it has moved if it can
class AttackableFilter : public PartitionFilter
{
public:
	explicit AttackableFilter( const Object *me ) : m_me( me ), m_moves( canGo( me ) ) { }
	virtual Bool allow( Object *other ) override
	{
		const CanAttackResult result = m_me->getAbleToAttackSpecificObject( ATTACK_NEW_TARGET, other, CMD_FROM_AI );
		return result == ATTACKRESULT_POSSIBLE || (result == ATTACKRESULT_POSSIBLE_AFTER_MOVING && m_moves);
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "RA3TargetScan, attackable"; }
#endif
private:
	/// (7454F0's end) a human player's unit that is to stay where it is, on its own account, with a weapon that goes after no one
	static Bool staysPut( const Object *me )
	{
		if (isOld( GGC_LOGIC_ENV("GGC_RA3_SCAN_STANCE_OLD") ))
			return FALSE;
		// SCAN_FIRST_WEAPON (7454F0, E1): its first weapon, whichever it has in hand. Before (=1): the one in hand
		const Bool inHand = Sage::tiberiumGame() || isOld( GGC_LOGIC_ENV("GGC_RA3_SCAN_FIRST_WEAPON_OLD") );
		const Weapon *weapon = inHand ? me->getCurrentWeapon() : me->getWeaponInWeaponSlot( PRIMARY_WEAPON );
		if (weapon != nullptr)
		{
			const RA3WeaponTemplate &kind = RA3WeaponTemplate::of( weapon->getTemplate() );
			if (kind.isRA3MeleeWeapon() || kind.isRA3ChaseWeapon())
				return FALSE;
		}
		if (me->getControllingPlayer()->getPlayerType() != PLAYER_HUMAN)
			return FALSE;
		const RA3StancesBehavior *stances = RA3StancesBehavior::of( me );
		if (stances != nullptr && stances->currentStance() != RA3AIUpdateInterface::RA3_STANCE_HOLD_POSITION
			&& stances->currentStance() != RA3AIUpdateInterface::RA3_STANCE_HOLD_FIRE)
			return FALSE;
		return me->getAI() != nullptr && me->getAI()->getLastCommandSource() == CMD_FROM_AI;
	}

	/// (7454F0) neither it nor the outermost thing it is in is IMMOBILE, nor is it to stay put
	static Bool canGo( const Object *me )
	{
		if (!Sage::isRedAlert3Family() || isOld( GGC_LOGIC_ENV("GGC_RA3_SCAN_MOVES_OLD") ))
			return TRUE;
		if (me->isKindOf( KINDOF_IMMOBILE ))
			return FALSE;
		const Object *outer = me;
		while (outer->getContainedBy() != nullptr)
			outer = outer->getContainedBy();
		return !outer->isKindOf( KINDOF_IMMOBILE ) && !staysPut( me );
	}
	const Object *const m_me;
	const Bool m_moves;
};

/// what is no target at all: dead, on the other side of the map's edge, no enemy; out of every weapon's range if that is asked
class CandidateFilter : public PartitionFilter
{
public:
	CandidateFilter( const Object *me, Bool inWeaponRange ) : m_me( me ), m_inWeaponRange( inWeaponRange ) { }
	virtual Bool allow( Object *other ) override
	{
		return !other->isEffectivelyDead() && other->isOffMap() == m_me->isOffMap() && m_me->getRelationship( other ) == ENEMIES
			&& ( !m_inWeaponRange || RA3AI::weaponsReachNow( m_me, other ) );		// (813A70)
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "RA3TargetScan"; }
#endif
private:
	const Object *const m_me;
	const Bool m_inWeaponRange;
};

/// 814480's list (C51EDC, BEF5C0, C202F4, C202E4, C20738), but for the area
class AreaFoeFilter : public PartitionFilter
{
public:
	explicit AreaFoeFilter( const Object *me ) : m_me( me ) { }
	virtual Bool allow( Object *other ) override
	{
		return RA3TargetScan::isFoe( m_me, other ) && RA3TargetRecord::mayAttackByItself( m_me, other ) && takesBuilding( other )
			&& !RA3Visibility::hiddenInScan( other, m_me ) && !RA3WeaponStatuses::isOn( other, "FLEE_OFF_MAP" );
	}
#if defined(RTS_DEBUG)
	virtual const char *debugGetName() override { return "RA3TargetScan, an area's"; }
#endif
private:
	/// 746E80: a structure (9) is some player's, or looks like it; a computer takes any, a man an FS_BASE_DEFENSE (64), or one that holds men and can attack
	Bool takesBuilding( const Object *other ) const
	{
		if (!other->isKindOf( KINDOF_STRUCTURE ))
			return TRUE;
		const Player *mine = m_me->getControllingPlayer();
		if (mine == nullptr)
			return FALSE;
		const ContainModuleInterface *contain = other->getContain();
		if ((contain == nullptr || contain->getApparentControllingPlayer( mine ) == nullptr) && other->getControllingPlayer() == nullptr)
			return FALSE;
		return mine->getPlayerType() == PLAYER_COMPUTER || other->isKindOf( KINDOF_FS_BASE_DEFENSE ) || (contain != nullptr && other->isAbleToAttack());
	}
	const Object *const m_me;
};

/// (814480's end) what is left of a priority at the target's distance, both circles off it
Real leftOfPriority( const Object *me, const Object *other, Real most )
{
	const Real dy = me->getPosition()->y - other->getPosition()->y, dx = me->getPosition()->x - other->getPosition()->x;
	const Real way = (Real)(sqrt( (double)(dx * dx + dy * dy) ) - me->getGeometryInfo().getBoundingCircleRadius()
		- other->getGeometryInfo().getBoundingCircleRadius());
	return (Real)std::max( 1, (Int)(most - (Real)(Int)((way >= 0.0f ? way : 0.0f) * 0.0125f)) );
}

/// 814480
Object *pickInArea( const Object *me, const AttackPriorityInfo *priorities, const PolygonTrigger *area )
{
	if (!me->isAbleToAttack())
		return nullptr;
	AreaFoeFilter foe( me );
	PartitionFilterPolygonTrigger inside( area );
	const IRegion2D &bounds = area->getBounds();
	Region2D box;
	box.lo.x = (Real)bounds.lo.x;
	box.lo.y = (Real)bounds.lo.y;
	box.hi.x = (Real)bounds.hi.x;
	box.hi.y = (Real)bounds.hi.y;
	PartitionFilter *filters[] = { &foe, &inside, nullptr };
	if (priorities == nullptr)
		return RA3PartitionManager::get()->findClosestInBox( *me->getPosition(), box, 9999.9f, filters );

	std::vector<Object *> found;
	RA3PartitionManager::get()->findInBox( box, filters, found );
	Object *best = nullptr;
	Real bestLeft = 0.0f, bestWorth = 0.0f;
	for (Object *other : found)
	{
		Worth worth = { priorities, priorities->getPriority( other->getTemplate() ) };
		if (worth.most == 0)
			continue;
		if (ContainModuleInterface *contain = other->getContain())
			contain->iterateContained( weighPassenger, &worth, false );
		const Real most = (Real)worth.most, left = leftOfPriority( me, other, most );
		if (left > bestLeft || (left == bestLeft && most > bestWorth))
		{
			best = other;
			bestLeft = left;
			bestWorth = most;
		}
	}
	return best;
}

}

//-------------------------------------------------------------------------------------------------
Bool RA3TargetScan::isFoe( const Object *me, const Object *other )
{
	if (other->isEffectivelyDead() || other->isOffMap())
		return FALSE;
	const Drawable *draw = other->getPhysics() != nullptr ? other->getDrawable() : nullptr;
	if (draw != nullptr && (draw->getModelConditionFlags().test( MODELCONDITION_STUNNED_FLAILING ) || draw->getModelConditionFlags().test( MODELCONDITION_FREEFALL )))
		return FALSE;
	return !other->isKindOf( KINDOF_UNATTACKABLE ) && !RA3GameObjectTemplate::isNamedKindOf( other->getTemplate(), "HORDE" ) &&
		me->getRelationship( other ) == ENEMIES &&
		( RA3PartitionTree::treeOf( other ) == 0 || me->getControllingPlayer() == nullptr || RA3TargetRecord::isEnemyPlayers( me->getControllingPlayer(), other ) );
}

//-------------------------------------------------------------------------------------------------
Bool RA3TargetScan::on()
{
	return RA3Pathfinder::ra3Rules4Game();
}

//-------------------------------------------------------------------------------------------------
Object *RA3TargetScan::find( const Object *me, Real range, UnsignedInt qualifiers, PartitionFilter *extra )
{
	if ((qualifiers & AI::CAN_ATTACK) && !me->isAbleToAttack())
		return nullptr;
	CandidateFilter candidate( me, (qualifiers & AI::WITHIN_ATTACK_RANGE) != 0 );
	const std::unique_ptr<PartitionFilter> ownAcquire( ThePartitionManager->newAutoAcquireFilter( me ) );
	PartitionFilterRejectBuildings noBuildings( me );
	PartitionFilterLineOfSight seen( me );
	AttackableFilter attackable( me );
	PartitionFilterFreeOfFog unfogged( me->getControllingPlayer()->getPlayerIndex() );
	PartitionFilterInsignificantBuildings significant( true, false );
	PartitionFilterStealthedAndUndetected visible( me, false );

	PartitionFilter *filters[9];
	Int count = 0;
	const auto use = [&filters, &count]( PartitionFilter *filter, Bool wanted )
	{
		if (wanted)
			filters[count++] = filter;
	};
	use( &candidate, TRUE );
	use( ownAcquire ? ownAcquire.get() : &noBuildings, (qualifiers & AI::ATTACK_BUILDINGS) == 0 );
	use( &seen, (qualifiers & AI::CAN_SEE) != 0 );
	use( &attackable, (qualifiers & AI::CAN_ATTACK) != 0 );
	use( &unfogged, (qualifiers & AI::UNFOGGED) != 0 );
	use( &significant, (qualifiers & AI::IGNORE_INSIGNIFICANT_BUILDINGS) != 0 );
	use( &visible, TRUE );
	use( extra, extra != nullptr );
	filters[count] = nullptr;

	Object *chosen = nullptr;
	if (GameLogicExtension::current().chooseEnemy( me, range, filters, chosen ))
		return chosen;
	return ThePartitionManager->getClosestObject( me, range, FROM_BOUNDINGSPHERE_2D, filters );
}

//-------------------------------------------------------------------------------------------------
Object *RA3TargetScan::findByItself( const Object *me, Real range, UnsignedInt qualifiers, PartitionFilter *extra )
{
	if (isOld( GGC_LOGIC_ENV("GGC_RA3_SCAN_STATUS_OLD") ))
		return find( me, range, qualifiers, extra );
	LeftAloneFilter others( extra );
	return find( me, range, qualifiers, &others );
}

Bool RA3TargetScan::ignoresPriorities()
{
	return on() && !isOld( GGC_LOGIC_ENV("GGC_RA3_SCAN_PRIORITY_OLD") );
}

//-------------------------------------------------------------------------------------------------
Object *RA3TargetScan::findByPriority( const Object *me, Real range, const AttackPriorityInfo &priorities, PartitionFilter *extra )
{
	if (isOld( GGC_LOGIC_ENV("GGC_RA3_AREA_PRIORITY_OLD") ))
		return TheAI->findClosestEnemy( me, range, AI::CAN_ATTACK, &priorities, extra );
	if (!me->isAbleToAttack())
		return nullptr;
	CandidateFilter candidate( me, FALSE );
	const std::unique_ptr<PartitionFilter> ownAcquire( ThePartitionManager->newAutoAcquireFilter( me ) );
	PartitionFilterRejectBuildings noBuildings( me );
	AttackableFilter attackable( me );
	PartitionFilterStealthedAndUndetected visible( me, false );
	PartitionFilter *filters[] = { &candidate, ownAcquire ? ownAcquire.get() : &noBuildings, &attackable, &visible, extra, nullptr };

	ObjectIterator *found = ThePartitionManager->iterateObjectsInRange( me, range, FROM_BOUNDINGSPHERE_2D, filters, ITER_SORTED_NEAR_TO_FAR );
	MemoryPoolObjectHolder holder( found );
	Object *best = nullptr;
	Int bestLeft = 0, bestWorth = 0;
	for (Object *other = found->first(); other != nullptr; other = found->next())
	{
		Worth worth = { &priorities, priorities.getPriority( other->getTemplate() ) };
		if (worth.most == 0)
			continue;
		if (ContainModuleInterface *contain = other->getContain())
			contain->iterateContained( weighPassenger, &worth, false );
		const Real way = sqrtf( ThePartitionManager->getDistanceSquared( me, other, FROM_BOUNDINGSPHERE_2D ) );
		const Int left = std::max( 1, worth.most - static_cast<Int>(way * 0.0125f) );
		if (left > bestLeft || (left == bestLeft && worth.most > bestWorth))
		{
			best = other;
			bestLeft = left;
			bestWorth = worth.most;
		}
	}
	return best;
}

//-------------------------------------------------------------------------------------------------
Object *RA3TargetScan::findInArea( const Object *me, const AttackPriorityInfo *priorities, const PolygonTrigger *area )
{
	if (!Sage::tiberiumGame() && !isOld( GGC_LOGIC_ENV("GGC_RA3_AREA_PICK_OLD") ))
		return pickInArea( me, priorities, area );
	// (as before. GGC_RA3_AREA_FLEEING_OLD=1: one that runs off the map too. GGC_RA3_AREA_CLOSEST_OLD=1: without priorities find)
	const Real anywhere = 9999.9f;
	PartitionFilterPolygonTrigger inside( area );
	StayingFilter staying( &inside );
	PartitionFilter *const there = isOld( GGC_LOGIC_ENV("GGC_RA3_AREA_FLEEING_OLD") ) ? static_cast<PartitionFilter *>( &inside ) : &staying;
	if (priorities != nullptr)
		return findByPriority( me, anywhere, *priorities, there );
	if (isOld( GGC_LOGIC_ENV("GGC_RA3_AREA_CLOSEST_OLD") ))
		return find( me, anywhere, AI::CAN_ATTACK, there );
	if (!me->isAbleToAttack())
		return nullptr;
	CandidateFilter candidate( me, FALSE );
	const std::unique_ptr<PartitionFilter> ownAcquire( ThePartitionManager->newAutoAcquireFilter( me ) );
	PartitionFilterRejectBuildings noBuildings( me );
	AttackableFilter attackable( me );
	PartitionFilterStealthedAndUndetected visible( me, false );
	PartitionFilter *filters[] = { &candidate, ownAcquire ? ownAcquire.get() : &noBuildings, &attackable, &visible, there, nullptr };
	return ThePartitionManager->getClosestObject( me, anywhere, FROM_BOUNDINGSPHERE_2D, filters );
}

//-------------------------------------------------------------------------------------------------
Object *RA3TargetScan::findForAreaAttack( const Object *me, const AttackPriorityInfo *priorities, const PolygonTrigger *area )
{
	const Bool asked = Sage::tiberiumGame() || isOld( GGC_LOGIC_ENV("GGC_RA3_AREA_PICK_OLD") );
	return findInArea( me, asked ? priorities : nullptr, area );
}

//-------------------------------------------------------------------------------------------------
/// Only the looks of before RA3TargetRecord and the guard machines of before RA3FsmTable ask. The original's look (836A80, E1) goes 6FCA80, its vision
/// range, far, in a container too: RA3TargetRecord's does so
Real RA3TargetScan::vision( const Object *obj, Int factors )
{
	if (!on())
		return AI::getAdjustedVisionRangeForObject( obj, factors );
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return 0.0f;
	if (obj->getContainedBy() != nullptr)
		return RA3ObjectExtension::longestReach( obj );
	const Player *player = obj->getControllingPlayer();
	if ((factors & AI_VISIONFACTOR_MOOD) && player != nullptr && player->getPlayerType() != PLAYER_HUMAN && RA3AIUpdateInterface::fromAI( ai )->isAsleep())
		return 0.0f;
	return obj->getVisionRange();
}
