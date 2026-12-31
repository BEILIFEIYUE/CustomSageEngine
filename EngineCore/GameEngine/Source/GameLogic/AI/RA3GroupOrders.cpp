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

// FILE: RA3GroupOrders.cpp
// Desc: Red Alert 3's orders to several units at once (see the header)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <cmath>
#include <map>

#include "Common/ActionManager.h"
#include "Common/GameState.h"
#include "Common/LogicSwitch.h"
#include "Common/PlayerList.h"
#include "Common/RA3Player.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/SageXmlView.h"
#include "Common/Snapshot.h"
#include "Common/Xfer.h"
#include "Common/RA3Team.h"
#include "GameClient/RA3ObjectScripts.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameLogic/Module/RA3OpenContain.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3Formation.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/Module/AIUpdate.h"
#include "Common/GlobalData.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Push.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

namespace
{

const Real THERE = 20.0f;		///< 82ADD0 (400.0 squared), 832480

/// A unit of a dragged move (the order's +68 map: its place at +4, its speed at +16)
struct Dragged
{
	Coord3D place;
	Real cap = -1.0f;
	Bool left = FALSE;
};

/// A dragged move under way (C5A2D8)
struct Drag
{
	std::map<ObjectID, Dragged> units;
	UnsignedInt frame = ~0u;	///< +104
};

UnsignedInt s_lastOrder = 0;	///< CE890C
std::map<UnsignedInt, Drag> s_drags;

/// An attack (C58C60) or a way in (C58E20) under way, by its number
struct Watch
{
	ObjectID target = INVALID_ID;		///< +36
	Bool enters = FALSE;
	Bool forced = FALSE;		///< (the attack's +41)
	Bool told = FALSE;			///< (the attack's +42) the last one asked could
};
std::map<UnsignedInt, Watch> s_watches;
std::map<ObjectID, Real> s_teamSpeeds;
std::map<ObjectID, Coord2D> s_teamPlaces;		///< from the middle of those it went with, as they were sent

Bool isOld( const char *old ) { return old != nullptr && old[0] == '1'; }

/// (+620 bit 3, +192 bit 4) what cannot be told to go
Bool stays( const Object *obj )
{
	return obj->isDisabledByType( DISABLED_HELD ) || obj->isKindOf( KINDOF_IMMOBILE );
}

Real distanceSqr( const Coord3D &a, const Coord3D &b )
{
	const Real dx = a.x - b.x, dy = a.y - b.y;
	return dx * dx + dy * dy;
}

/// (831D20, 82AA10, 82B410: each looks its unit up as it is told) those still there
std::vector<Object *> livingOf( const std::vector<ObjectID> &ids )
{
	std::vector<Object *> units;
	units.reserve( ids.size() );
	for (size_t i = 0; i < ids.size(); ++i)
	{
		Object *unit = TheGameLogic->findObjectByID( ids[i] );
		if (unit != nullptr && !unit->isEffectivelyDead())
			units.push_back( unit );
	}
	return units;
}

//-------------------------------------------------------------------------------------------------
/** An order's places, the order chain's when it is a kept one (laid out once, for all its units), else for now */
//-------------------------------------------------------------------------------------------------
struct Places
{
	std::map<ObjectID, Coord3D> ownPlaces;
	std::map<ObjectID, Int> ownPriorities;
	RA3OrderChain::GroupOrder ownOrder;
	Bool ownLaidOut = FALSE;
	const std::vector<ObjectID> *participants;
	std::map<ObjectID, Coord3D> *places = &ownPlaces;
	std::map<ObjectID, Int> *priorities = &ownPriorities;	///< AI+324
	RA3OrderChain::GroupOrder *order = &ownOrder;
	Bool *laidOut = &ownLaidOut;

	explicit Places( const std::vector<ObjectID> &ids ) : participants( &ids )
	{
		if (RA3OrderChain::carryingOrder( participants, places, laidOut ))
		{
			priorities = RA3OrderChain::carryingFormationPriorities();
			order = RA3OrderChain::carryingGroupOrder();
		}
		if (order->id == 0)
			order->id = ++s_lastOrder;
	}
	Int priorityOf( ObjectID id ) const
	{
		const std::map<ObjectID, Int>::const_iterator p = priorities->find( id );
		return p != priorities->end() ? p->second : 0;
	}
};

//-------------------------------------------------------------------------------------------------
/** Command 74 (829D80): a move, and the facing to end with (FLT_MAX: none); 77 (829E20), an attack move. A command the AI drops as a
	repeated one (6EFC50) changes nothing, the facing neither */
//-------------------------------------------------------------------------------------------------
void tellToMove( Object *obj, RA3AIUpdateInterface *ai, const Coord3D &to, Real facing, Bool reverse, Bool attack = FALSE )
{
	const Bool reverseFirst = !isOld( CSE_LOGIC_ENV("CSE_RA3_REVERSE_FIRST_OLD") );
	Real was = 0.0f;
	const Bool had = ai->getRA3FinalFacing( &was );
	ai->setRA3FinalFacing( was );
	RA3AIUpdateInterface::ra3OrderFacing( facing );
	if (attack)
		ai->aiAttackMoveToPosition( &to, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
	else
	{
		// (82AD10, 82B180, E1) status 50, NEXT_MOVE_IS_REVERSE, goes on or off just before the command (6DD790: the locomotor template's +377,
		// CanReverseMove). The move takes it as it starts (83, 820DB0), so the turn its way begins with (37, 7F7400) is a backwards one already.
		// CSE_RA3_REVERSE_FIRST_OLD=1: told after the command, when it had turned its front to the place; it turned round again as it drove
		const RA3Locomotor *now = ai->getRA3CurLocomotor();
		if (reverseFirst)
			RA3WeaponStatuses::set( obj, "NEXT_MOVE_IS_REVERSE", reverse && now != nullptr && now->ra3CanReverseMove() );
		ai->aiMoveToPosition( &to, CMD_FROM_PLAYER );
	}
	RA3AIUpdateInterface::ra3OrderFacing( FLT_MAX );
	if (ai->getRA3FinalFacing( nullptr ))
	{
		// (787500 takes it off with every command that runs) dropped
		if (!had)
			ai->clearRA3FinalFacing();
		return;
	}
	if (facing != FLT_MAX)
		ai->setRA3FinalFacing( facing );
	const RA3Locomotor *how = ai->getRA3CurLocomotor();
	if (!reverseFirst && reverse && how != nullptr && how->ra3CanReverseMove())
		ai->setRA3ReverseMove( TRUE );
}

/// (82AD10, 82B180) AI+324 is kept over the new move, whose start clears it (6D9320); AI+468 is the order's number
/// (6DD2A0, before the command) the number on its goal's claim: those with the same one let each other through
void markOrder( Object *obj, const Places &laid )
{
	if (RA3Pathfinder::ra3OrderClaimOn())
		RA3Pathfinder::get()->setGoalExtra( obj, (Int)laid.order->id );
}

/// (6D92E0; AI+468) after the command
void noteOrder( Object *obj, RA3AIUpdateInterface *ai, const Places &laid )
{
	RA3Push::setFormationPriority( obj, laid.priorityOf( obj->getID() ) );
	ai->setRA3GroupOrder( laid.order->id );
}

//-------------------------------------------------------------------------------------------------
/** 82B2E0: a harvester on the cells (547F20: a cell of type 4, its owner) of a building with a dock of Generals' kind (6DDD30: the modules' +0x78; 6F7A20)
	goes by the dock's exit first, the building ignored (command 9: 74ABE0). A QueueDockBehavior, a refinery's and an ore node's, is none (8805C0): from
	there it goes as any unit. CSE_RA3_GROUPORDER_DOCKEXIT_OLD=1: straight off always */
//-------------------------------------------------------------------------------------------------
Bool leavesDock( Object *obj, RA3AIUpdateInterface *ai, const Coord3D &to )
{
	if (!obj->isKindOf( KINDOF_HARVESTER ) || RA3Pathfinder::get() == nullptr || isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPORDER_DOCKEXIT_OLD") ))
		return FALSE;
	const Coord3D at = *obj->getPosition();
	if (at.x < 0.0f || at.y < 0.0f)
		return FALSE;
	const auto *cell = RA3Pathfinder::get()->ra3CellL( static_cast<Int>(obj->getLayer()), static_cast<Int>(at.x * 0.05f), static_cast<Int>(at.y * 0.05f) );
	Object *building = cell != nullptr && cell->type == 4 ? TheGameLogic->findObjectByID( cell->owner ) : nullptr;
	if (building == nullptr)
		return FALSE;
	DockUpdateInterface *dock = nullptr;
	for (BehaviorModule **m = building->getBehaviorModules(); *m != nullptr && dock == nullptr; ++m)
		dock = (*m)->getDockUpdateInterface();
	if (dock == nullptr)
		return FALSE;
	std::vector<Coord3D> path( 1 );
	dock->getExitPosition( obj, &path[0] );
	path.push_back( to );
	ai->aiFollowPath( &path, building, CMD_FROM_PLAYER );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** 804DB0, its way 0: where a unit goes: as far from the point as it is from the first one, at most 6 of its radii. One on the ground
	where it may stand (691120), else the point; claimed (6DD270) */
//-------------------------------------------------------------------------------------------------
Coord3D placeBeside( Object *obj, AIUpdateInterface *ai, const Coord3D &to, const Coord3D &first )
{
	Real x = obj->getPosition()->x - first.x, y = obj->getPosition()->y - first.y;
	const Real most = obj->getGeometryInfo().getBoundingCircleRadius() * 6.0f;
	const Real length = sqrtf( x * x + y * y );
	if (length > most)
	{
		x = x / length * most;
		y = y / length * most;
	}
	Coord3D place;
	place.x = to.x + x;
	place.y = to.y + y;
	place.z = TheTerrainLogic->getLayerHeight( place.x, place.y, TheTerrainLogic->getLayerForDestination( &to ) );
	if (!ai->isDoingGroundMovement())
		return place;
	if (!TheAI->pathfinder()->adjustDestination( obj, ai->getPathfindLocoProps(), &place ))
		place = to;
	TheAI->pathfinder()->updateGoal( obj, &place, LAYER_GROUND );
	return place;
}

/// (LocomotorTemplate +104) whether a unit keeps its place when its team goes together
Bool keepsPlace( const RA3Locomotor *how )
{
	const Sage::XmlView data = RA3AI::findOther( "LocomotorTemplate", how->getTemplateName().str() );
	return data.valid() && data.integer( "FormationPriority" ) != 0;
}

//-------------------------------------------------------------------------------------------------
/** 697F60, 6964E0, 693720, 691150: where a place in a formation is drawn back to. From the point to the place cell by cell: the middle of
	the last cell before the first with no room; all have room: the place itself. Room (68B460): 4 cells by 4 round it, the corners left
	out, all clear; one where a unit stands at its goal only when what is on it can be run over by anything (716800: CrushableLevel 0).
	CSE_RA3_TEAMFORM_PULL_OLD=1: the place itself always */
//-------------------------------------------------------------------------------------------------
Bool hasRoom( const RA3Pathfinder &grid, Int x, Int y )
{
	for (Int i = x - 2; i <= x + 1; ++i)
	{
		const Bool edge = i == x - 2 || i == x + 1;
		for (Int k = edge ? y - 1 : y - 2; k <= (edge ? y : y + 1); ++k)
		{
			const auto *cell = grid.ra3Cell( i, k );
			if (cell == nullptr || cell->type != RA3PathGrid::RA3_TYPE_CLEAR)
				return FALSE;
			if (!grid.claimsOn())
				continue;
			Bool atGoal = FALSE, inTheWay = FALSE;
			for (const RA3PathGrid::Claim *stands = grid.firstClaim( 1, i, k, RA3PathGrid::CLAIM_POS ); stands != nullptr; stands = stands->next)
			{
				inTheWay = inTheWay || stands->obj->getCrushableLevel() > 0;
				for (const RA3PathGrid::Claim *goes = grid.firstClaim( 1, i, k, RA3PathGrid::CLAIM_GOAL ); goes != nullptr && !atGoal; goes = goes->next)
					atGoal = goes->obj == stands->obj;
			}
			if (atGoal && inTheWay)
				return FALSE;
		}
	}
	return TRUE;
}

Coord3D drawnBack( const Coord3D &to, const Coord3D &place )
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if (grid == nullptr || isOld( CSE_LOGIC_ENV("CSE_RA3_TEAMFORM_PULL_OLD") ))
		return place;
	Int x = static_cast<Int>(to.x * 0.05f), y = static_cast<Int>(to.y * 0.05f);
	const Int endX = static_cast<Int>(place.x * 0.05f), endY = static_cast<Int>(place.y * 0.05f);
	const Int dx = abs( endX - x ), dy = abs( endY - y ), sx = x > endX ? -1 : 1, sy = y > endY ? -1 : 1;
	const Bool steep = dx < dy;
	const Int longer = steep ? dy : dx, shorter = steep ? dx : dy;
	Int error = 2 * shorter - longer;
	Coord3D last = to;
	for (Int i = 0; i <= longer; ++i)
	{
		if (grid->ra3Cell( x, y ) == nullptr)
			break;
		if (!hasRoom( *grid, x, y ))
			return last;
		last.x = (static_cast<Real>(x) + 0.5f) * 20.0f;		// (68D0F0)
		last.y = (static_cast<Real>(y) + 0.5f) * 20.0f;
		last.z = TheTerrainLogic->getLayerHeight( last.x, last.y, LAYER_GROUND );
		const Bool both = error >= 0;
		error += both ? 2 * (shorter - longer) : 2 * shorter;
		if (both || !steep)
			x += sx;
		if (both || steep)
			y += sy;
	}
	return place;
}

//-------------------------------------------------------------------------------------------------
// attacks and ways in

/// its number: a kept order's, else a new one
UnsignedInt numberOfOrder()
{
	RA3OrderChain::GroupOrder *kept = RA3OrderChain::carryingGroupOrder();
	if (kept == nullptr)
		return ++s_lastOrder;
	if (kept->id == 0)
		kept->id = ++s_lastOrder;
	return kept->id;
}

void forgetEndedWatches()
{
	for (auto w = s_watches.begin(); w != s_watches.end();)
	{
		const Object *target = TheGameLogic->findObjectByID( w->second.target );
		w = target == nullptr || target->isEffectivelyDead() ? s_watches.erase( w ) : std::next( w );
	}
}

/// 83AEE0 (and 7AE610): any answer but no; 82C900: now or after a move, not one whose clip is empty (emptyToo). ORDER_CAN (E1). Before (=1): one none of
/// whose weapons can was told too (INVALID_SHOT is ours for that as well)
Bool canAttack( const Object *obj, const Object *victim, Bool forced, CommandSourceType source, Bool emptyToo = TRUE )
{
	if (obj == victim)
		return FALSE;
	const AbleToAttackType how = forced ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET;
	const CanAttackResult can = obj->getAbleToAttackSpecificObject( how, victim, source );
	if (can != ATTACKRESULT_INVALID_SHOT || Sage::tiberiumGame() || isOld( CSE_LOGIC_ENV("CSE_RA3_ORDER_CAN_OLD") ))
		return can != ATTACKRESULT_NOT_POSSIBLE;
	const RA3WeaponSet *weapons = RA3WeaponSet::cast( obj->getWeaponSet() );
	return emptyToo && weapons != nullptr && weapons->ra3OnlyEmpty( how, obj, victim );
}

/// 82A740 asks 83AEE0: those inside first, then itself
Bool canBeTold( const Object *obj, const Object *victim, Bool forced )
{
	if (!RA3WeaponSet::ra3AbleSetGateOn())
		return canAttack( obj, victim, forced, CMD_FROM_PLAYER );
	const CanAttackResult can = TheActionManager->getCanAttackObject( obj, victim, CMD_FROM_PLAYER, forced ? ATTACK_NEW_TARGET_FORCED : ATTACK_NEW_TARGET );
	return can == ATTACKRESULT_INVALID_SHOT ? canAttack( obj, victim, forced, CMD_FROM_PLAYER ) : can != ATTACKRESULT_NOT_POSSIBLE;
}

/// (82A740, 82C900) command 12 (572310) when it was forced, else 11 (572280), as many shots as it takes
void tellToAttack( AIUpdateInterface *ai, Object *victim, Bool forced, CommandSourceType source )
{
	AICommandParms order( forced ? AICMD_FORCE_ATTACK_OBJECT : AICMD_ATTACK_OBJECT, source );
	order.m_obj = victim;
	order.m_intValue = NO_MAX_SHOTS_LIMIT;
	ai->aiDoCommand( &order );
}

/// 717480: a target (nullptr: none), not a command: what it does goes on
void setTarget( Object *obj, Object *victim )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (ai == nullptr)
		return;
	const RA3TargetRecord *record = RA3TargetRecord::passengersKeepPlace() ? ai->ra3TargetRecord() : nullptr;
	if (ai->getCurrentVictim() != victim || ( record != nullptr && record->atPlace() ))		// (a point is a target too: a stop ends it)
		ai->setCurrentVictim( victim );
	const WhichTurretType turret = ai->getWhichTurretForCurWeapon();
	if (turret != TURRET_INVALID)
		ai->setTurretTargetObject( turret, victim, FALSE );
	ai->ra3SetSlotTurretTargets( victim, FALSE );
	ai->ra3WakeUpNow();
}

/** (7EF8A0, 7F2D50, 82CB60, E1) who sits in it; of a GARRISON (a house anyone may enter) only those of the one who gives the order: an ally's
	bunker shoots and stops with his men alone. CSE_RA3_ALLY_GARRISON_ORDER_OLD=1, or by == nullptr: its owner's */
std::vector<Object *> passengersOf( const Object *obj, const Player *by )
{
	if (by == nullptr || isOld( CSE_LOGIC_ENV("CSE_RA3_ALLY_GARRISON_ORDER_OLD") ))
		by = obj->getControllingPlayer();
	static const Int s_garrison = RA3GameObjectTemplate::kindOfBit( "GARRISON" );
	std::vector<Object *> passengers;
	const ContainModuleInterface *contain = obj->getContain();
	const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr;
	if (inside == nullptr)
		return passengers;
	const Bool shared = RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfBit( s_garrison );
	for (Object *passenger : *inside)
		if (!shared || passenger->getControllingPlayer() == by)
			passengers.push_back( passenger );
	return passengers;
}

/// (6FC7C0) CSE_RA3_ORDER_FORGETS_OLD=1: it remembers
void forgetLastTarget( Object *obj )
{
	if (!isOld( CSE_LOGIC_ENV("CSE_RA3_ORDER_FORGETS_OLD") ))
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			ai->ra3ForgetLastTarget();
}

/// (82B180, 7ED7E0) as an attack move begins: it and everybody in it, whoever's they are
void forgetLastTargets( Object *obj )
{
	forgetLastTarget( obj );
	const ContainModuleInterface *contain = obj->getContain();
	const ContainedItemsList *inside = contain != nullptr ? contain->getContainedItemsList() : nullptr;
	if (inside != nullptr)
		for (Object *passenger : *inside)
			forgetLastTarget( passenger );
}

/// 831E90, 82AB90: TRUE: its order is over
Bool watchedStep( Object *obj, RA3AIUpdateInterface *ai, Watch &watch )
{
	static const Int s_helipad = RA3GameObjectTemplate::kindOfBit( "PRODUCED_AT_HELIPAD" );
	Object *target = TheGameLogic->findObjectByID( watch.target );
	if (target == nullptr || target->isEffectivelyDead())
		return TRUE;
	const RA3AIUpdateInterface::Ra3DupOrderScope asOrder;
	if (!watch.enters)
	{
		if (!watch.told)
		{
			watch.told = canBeTold( obj, target, watch.forced );
			if (watch.told)
				tellToAttack( ai, target, watch.forced, CMD_FROM_PLAYER );
		}
		return FALSE;
	}
	if (obj == target || RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfBit( s_helipad ) || obj->getContainedBy() == target
		|| !TheActionManager->canEnterObject( obj, target, CMD_FROM_PLAYER, CHECK_CAPACITY ))
		return TRUE;
	if (ai->isIdle())
		ai->aiEnter( target, CMD_FROM_PLAYER );
	return FALSE;
}

const Watch *watchOf( const Object *obj )
{
	const RA3AIUpdateInterface *ai = s_watches.empty() ? nullptr : RA3AIUpdateInterface::of( obj );
	const auto w = ai != nullptr && ai->getRA3GroupOrder() != 0 ? s_watches.find( ai->getRA3GroupOrder() ) : s_watches.end();
	return w != s_watches.end() ? &w->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
// the one speed of a dragged move

/// (82ADD0 -> 75C8C0, E1) as it is now: its share in reverse, no more than its target's (status 115), its part in a ring.
/// CSE_RA3_GROUPSPEED_NOW_OLD=1: none of the three
Real topSpeedOf( const Object *obj, const RA3Locomotor *how )
{
	return isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPSPEED_NOW_OLD") ) ? how->getRA3TopSpeed( obj->getBodyModule()->getDamageState() ) : how->ra3TopSpeedNow( obj );
}

/// 6FAA50; not an aircraft that circles (7F2EE0, 81D2B0)
void setCap( Object *obj, Real cap )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	RA3Locomotor *how = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	if (how != nullptr && !(obj->isKindOf( KINDOF_AIRCRAFT ) && how->getLocomotorTemplate()->getRA3CirclingRadius() != 0.0f))
		how->setRA3SpeedCap( RA3PushMath::speedCap( cap ) );
}

/// 82ADD0: the ones still on their way, those within FormationMoveClusterRange of each other as the slowest of them
void matchSpeeds( Drag &drag )
{
	struct Goer { Object *obj; Dragged *unit; Real speed; };
	std::vector<Goer> goers;
	for (auto &u : drag.units)
	{
		u.second.cap = -1.0f;
		Object *obj = TheGameLogic->findObjectByID( u.first );
		if (obj == nullptr || obj->isEffectivelyDead() || obj->isDisabled() || distanceSqr( *obj->getPosition(), u.second.place ) < THERE * THERE)
			continue;
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if (ai != nullptr && !ai->isIdle() && ai->getRA3CurLocomotor() != nullptr)
			goers.push_back( { obj, &u.second, topSpeedOf( obj, ai->getRA3CurLocomotor() ) } );
	}
	const Real range = SageUnitAISettings::get().m_formationMoveClusterRange;
	while (!goers.empty())
	{
		std::vector<Goer> cluster( 1, goers.back() );
		goers.pop_back();
		Real slowest = cluster[0].speed;
		for (size_t i = 0; i < cluster.size(); ++i)
			for (size_t k = goers.size(); k-- > 0;)
				if (distanceSqr( *cluster[i].obj->getPosition(), *goers[k].obj->getPosition() ) < range * range)
				{
					slowest = std::min( slowest, goers[k].speed );
					cluster.push_back( goers[k] );
					goers.erase( goers.begin() + k );
				}
		for (const Goer &g : cluster)
			g.unit->cap = slowest;
	}
}

/// (832480) every one of them there, idle, or dead
Bool allThere( const Drag &drag )
{
	for (const auto &u : drag.units)
	{
		const Object *obj = TheGameLogic->findObjectByID( u.first );
		if (obj == nullptr || obj->isEffectivelyDead() || distanceSqr( *obj->getPosition(), u.second.place ) < THERE * THERE)
			continue;
		if (obj->getAI() != nullptr && !obj->getAI()->isIdle())
			return FALSE;
	}
	return TRUE;
}

void forgetEndedDrags()
{
	for (auto d = s_drags.begin(); d != s_drags.end();)
	{
		const Bool goes = std::any_of( d->second.units.begin(), d->second.units.end(), []( const std::pair<const ObjectID, Dragged> &u )
			{ return !u.second.left && TheGameLogic->findObjectByID( u.first ) != nullptr; } );
		d = goes ? std::next( d ) : s_drags.erase( d );
	}
}

}

//-------------------------------------------------------------------------------------------------
Bool RA3GroupOrders::on()
{
	return RA3Pathfinder::ra3Rules4Game() && RA3Formation::on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_AUTOFORM_OLD") )
		&& !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPORDER_OLD") );
}

Bool RA3GroupOrders::appendsOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPAPPEND_OLD") ); }
Bool RA3GroupOrders::dragsOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_DRAGFORM_OLD") ); }
Bool RA3GroupOrders::teamsOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_TEAMMOVE_OLD") ); }
Bool RA3GroupOrders::attacksOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPATTACK_OLD") ); }
Bool RA3GroupOrders::entersOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPENTER_OLD") ); }
Bool RA3GroupOrders::stopsOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPSTOP_OLD") ); }
Bool RA3GroupOrders::evacuatesOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPEVAC_OLD") ); }
Bool RA3GroupOrders::guardsOwn() { return on() && !isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPGUARD_OLD") ); }
Bool RA3GroupOrders::withoutGroups()
{
	return appendsOwn() && dragsOwn() && teamsOwn() && attacksOwn() && entersOwn() && stopsOwn() && evacuatesOwn() && guardsOwn()
		&& !isOld( CSE_LOGIC_ENV("CSE_RA3_SELECTION_GROUP_OLD") );
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::order( const std::vector<ObjectID> &ids, const Coord3D &to, How how )
{
	Places laid( ids );
	if (!*laid.laidOut)
	{
		*laid.laidOut = TRUE;
		const std::vector<Object *> all = livingOf( *laid.participants );
		std::vector<Coord3D> out;
		std::vector<Int> priorities;
		Real facing = FLT_MAX;
		if (RA3Formation::layoutMove( all, to, how == REVERSE_MOVE, out, &priorities, &facing ))
		{
			for (size_t i = 0; i < all.size(); ++i)
			{
				(*laid.places)[all[i]->getID()] = out[i];
				(*laid.priorities)[all[i]->getID()] = priorities[i];
			}
			// (832C20 leaves its angle at the order's +56, which 82B180 gives with command 74) CSE_RA3_GROUPORDER_FACING_OLD=1: none
			if (!isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPORDER_FACING_OLD") ))
				laid.order->facing = facing;
		}
	}
	for (Object *obj : livingOf( ids ))
	{
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if (ai == nullptr)
			continue;
		const Coord3D place = laid.places->insert( std::make_pair( obj->getID(), to ) ).first->second;		// (8272B0: one no cell took: the point, and kept)
		if (leavesDock( obj, ai, place ))
			continue;
		// (82A3A0: command 71, state 64, AIExitAndMoveToState) one inside something: no unit's root but the plain one (816990) has 64, so
		// nobody gets out in 1.12 either: not told
		if (obj->getContainedBy() != nullptr)
			continue;
		if (how == ATTACK_MOVE)
			forgetLastTargets( obj );
		markOrder( obj, laid );
		if (how == ATTACK_MOVE)
			ai->aiAttackMoveToPosition( &place, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );		// (5724D0, command 15: no facing)
		else
			tellToMove( obj, ai, place, laid.order->facing, how == REVERSE_MOVE );
		noteOrder( obj, ai, laid );
	}
	if (!ids.empty())
		RA3OrderChain::noteSlots( ids.front(), *laid.places );
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::drag( const std::vector<ObjectID> &ids, const Coord3D &to, Real facing, Int formation, Bool reverse, Bool attack )
{
	Places laid( ids );
	if (!*laid.laidOut)
	{
		*laid.laidOut = TRUE;
		std::vector<Object *> all;
		for (Object *obj : livingOf( *laid.participants ))
			if (RA3AIUpdateInterface::of( obj ) != nullptr)
				all.push_back( obj );
		std::vector<RA3Formation::Slot> slots;
		RA3Formation::layoutDragged( all, to, facing, formation, slots );
		forgetEndedDrags();
		// (82ADD0, 6FAA50) CSE_RA3_GROUPSPEED_OLD=1: each as fast as it can
		Drag *drag = isOld( CSE_LOGIC_ENV("CSE_RA3_GROUPSPEED_OLD") ) ? nullptr : &s_drags[laid.order->id];
		for (const RA3Formation::Slot &s : slots)
		{
			(*laid.places)[s.unit->getID()] = s.place;
			(*laid.priorities)[s.unit->getID()] = s.priority;
			if (drag != nullptr)
				drag->units[s.unit->getID()].place = s.place;
		}
	}
	for (Object *obj : livingOf( ids ))
	{
		// (8323C0) only those with a place
		const std::map<ObjectID, Coord3D>::const_iterator p = laid.places->find( obj->getID() );
		if (p == laid.places->end())
			continue;
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if (ai == nullptr)
			continue;
		markOrder( obj, laid );
		tellToMove( obj, ai, p->second, facing, reverse && !attack, attack );
		noteOrder( obj, ai, laid );
	}
	if (!ids.empty())
		RA3OrderChain::noteSlots( ids.front(), *laid.places );
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::send( const std::vector<Object *> &units, const Coord3D &to, Bool append, CommandSourceType source )
{
	std::vector<std::pair<Real, Object *>> going;
	for (Object *obj : units)
		if (!stays( obj ) && obj->getAI() != nullptr)
		{
			if (RA3Pathfinder *grid = RA3Pathfinder::get())
				grid->noteGoal( obj );		// (837C30: 6DD320)
			TheAI->pathfinder()->removeGoal( obj );		// (6DD2C0)
			going.emplace_back( distanceSqr( *obj->getPosition(), to ), obj );
		}
	std::stable_sort( going.begin(), going.end(), []( const std::pair<Real, Object *> &l, const std::pair<Real, Object *> &r ) { return l.first < r.first; } );
	if (going.empty())
		return;
	const Coord3D first = *going.front().second->getPosition();
	for (const std::pair<Real, Object *> &g : going)
	{
		Object *obj = g.second;
		AIUpdateInterface *ai = obj->getAI();
		obj->setFormationID( NO_FORMATION_ID );		// (+1112)
		const Coord3D place = placeBeside( obj, ai, to, first );
		if (append)
			ai->aiFollowPathAppend( &place, source );	// (82A0F0, command 49)
		else
			ai->aiMoveToPosition( &place, source );		// (571D90, command 0)
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3GroupOrders::sendAsTheyStand( std::vector<Object *> &units, const Coord3D &to, Bool attack, CommandSourceType source )
{
	const auto howOf = []( const Object *obj ) -> const RA3Locomotor *
	{
		const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		return ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	};
	for (size_t i = 0; i < units.size();)
	{
		if (!stays( units[i] ) && howOf( units[i] ) != nullptr)
		{
			++i;
			continue;
		}
		if (units.size() == 1)
			return TRUE;	// (8150E0: the last one is left in; 82C290 says done)
		units.erase( units.begin() + i );
	}
	if (std::none_of( units.begin(), units.end(), [&howOf]( const Object *obj ) { return keepsPlace( howOf( obj ) ); } ))
		return FALSE;

	// (805640) their places by the middle of them; (804A00) the way they go from the middle of those that can move
	Coord3D middle = { 0.0f, 0.0f, 0.0f }, from = { 0.0f, 0.0f, 0.0f };
	const Bool someMove = std::any_of( units.begin(), units.end(), []( const Object *obj ) { return obj->isMobile(); } );
	Int moving = 0;
	for (Object *obj : units)
	{
		TheAI->pathfinder()->removeGoal( obj );		// (805140)
		const Coord3D *at = obj->getPosition();
		middle.x += at->x;
		middle.y += at->y;
		if (someMove && !obj->isMobile())
			continue;
		from.x += at->x;
		from.y += at->y;
		++moving;
	}
	middle.x *= 1.0f / static_cast<Real>(units.size());
	middle.y *= 1.0f / static_cast<Real>(units.size());
	from.x *= 1.0f / static_cast<Real>(moving);
	from.y *= 1.0f / static_cast<Real>(moving);

	// (805040)
	Real along = 1.0f, across = 0.0f;
	const Real lengthSqr = distanceSqr( to, from );
	if (lengthSqr > 0.0001f)
	{
		const Real one = 1.0f / sqrtf( lengthSqr );
		along = (to.x - from.x) * one;
		across = (to.y - from.y) * one;
	}
	std::vector<Coord2D> offsets;
	for (const Object *obj : units)
		offsets.push_back( { obj->getPosition()->x - middle.x, obj->getPosition()->y - middle.y } );
	Region3D extent;
	TheTerrainLogic->getExtent( &extent );
	for (size_t i = 0; i < units.size(); ++i)
	{
		// (not here: NarrowPassageScale at a point the map calls narrow, the terrain's 0x5C6660: one Red Alert 3 map
		// has such points, 2 of them, and one of Uprising's, 15)
		Object *obj = units[i];
		AIUpdateInterface *ai = obj->getAI();
		Coord3D place = to;
		if (keepsPlace( howOf( obj ) ))
		{
			place.x += offsets[i].x * along - offsets[i].y * across;
			place.y += offsets[i].y * along + offsets[i].x * across;
		}
		place = drawnBack( to, place );
		if (!TheAI->pathfinder()->adjustDestination( obj, ai->getPathfindLocoProps(), &place )
			&& (place.x <= extent.lo.x || extent.hi.x <= place.x || place.y <= extent.lo.y || extent.hi.y <= place.y))
		{
			place = to;
			TheAI->pathfinder()->adjustDestination( obj, ai->getPathfindLocoProps(), &place );
		}
		TheAI->pathfinder()->updateGoal( obj, &place, LAYER_GROUND );		// (6DD250)
		if (attack && obj->isAbleToAttack())
		{
			// (74AC70, command 36, state 59; else command 15) CSE_RA3_TEAMFORM_ATTACK_OLD=1: 15 for all
			const RA3AIUpdateInterface *ra3 = RA3AIUpdateInterface::of( obj );
			if (ai->isDoingGroundMovement() && ra3->canAttackFollowPath() && !isOld( CSE_LOGIC_ENV("CSE_RA3_TEAMFORM_ATTACK_OLD") ))
			{
				AICommandParms order( AICMD_ATTACKMOVE_FOLLOW_PATH, source );
				order.m_coords.push_back( place );
				ai->aiDoCommand( &order );
			}
			else
				ai->aiAttackMoveToPosition( &place, NO_MAX_SHOTS_LIMIT, source );
		}
		else if (ai->isDoingGroundMovement())
		{
			std::vector<Coord3D> path( 1, place );
			ai->aiFollowPath( &path, nullptr, source );		// (82A050, command 35, state 52: the class and the machine of 6, 8026D0)
		}
		else
			ai->aiMoveToPosition( &place, source );
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::attack( const std::vector<ObjectID> &ids, Object *victim, Bool forced, const Player *by )
{
	// (82A740: 74B630, 72B220, 72B3E0, E1) not here: a victim that is a bridge's shell (BridgeBuilderBehavior alone answers 6DE120's +76, E2) gives the
	// nearer of its end caps, to one who places charges of its gatehouses, to what swims under it its middle: ours are told a piece of the bridge
	forgetEndedWatches();
	const UnsignedInt number = numberOfOrder();
	Watch &watch = s_watches[number];
	watch.target = victim->getID();
	watch.forced = forced;
	for (Object *obj : livingOf( ids ))
	{
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
		{
			watch.told = canBeTold( obj, victim, forced );
			if (watch.told)
				tellToAttack( ai, victim, forced, CMD_FROM_PLAYER );
			ai->setRA3GroupOrder( number );
		}
		// (7F2D50 leaves out an ATTACK_FROM_STRUCTURE_ONLY_WHEN_GARRISONED in a vehicle: no unit is one)
		for (Object *passenger : passengersOf( obj, by ))
			setTarget( passenger, victim );
	}
	if (!watch.told)
		for (Object *obj : livingOf( ids ))
			if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
				ai->ra3WakeUpNow();
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::attackNearestFirst( const std::vector<Object *> &units, Object *victim, CommandSourceType source, const Player *by )
{
	std::vector<std::pair<Real, Object *>> going;
	for (Object *obj : units)
		if (!obj->isDisabledByType( DISABLED_HELD ))
			going.emplace_back( distanceSqr( *obj->getPosition(), *victim->getPosition() ), obj );
	std::stable_sort( going.begin(), going.end(), []( const std::pair<Real, Object *> &l, const std::pair<Real, Object *> &r ) { return l.first < r.first; } );
	for (const std::pair<Real, Object *> &g : going)
	{
		Object *obj = g.second;
		if (const ContainModuleInterface *contain = obj->getContain())
			if (contain->isPassengerAllowedToFire())
				for (Object *passenger : passengersOf( obj, by ))
					if (canAttack( passenger, victim, FALSE, source, FALSE ))
					{
						if (!isOld( CSE_LOGIC_ENV("CSE_RA3_PASSENGER_FORCE_OLD") ))
							RA3WeaponStatuses::set( passenger, "FORCE_ATTACKING", FALSE );		// (82C900: this attack is none by force)
						setTarget( passenger, victim );
					}
		if (obj->getAI() != nullptr && canAttack( obj, victim, FALSE, source, FALSE ))
			tellToAttack( obj->getAI(), victim, FALSE, source );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::attackGround( const std::vector<ObjectID> &ids, const Coord3D &at, const Player *by )
{
	for (Object *obj : livingOf( ids ))
	{
		if (SpawnBehaviorInterface *spawns = obj->getSpawnBehaviorInterface())
			spawns->orderSlavesToAttackPosition( &at, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
		if (obj->getAI() != nullptr)
			obj->getAI()->aiAttackPosition( &at, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );		// (command 14)
		// (6DDBF0) their target is the point, in reach or not
		const ContainModuleInterface *contain = obj->getContain();
		if (contain == nullptr || !contain->isPassengerAllowedToFire())
			continue;
		for (Object *passenger : passengersOf( obj, by ))
		{
			const CanAttackResult can = passenger->getAbleToUseWeaponAgainstTarget( ATTACK_NEW_TARGET, nullptr, &at, CMD_FROM_PLAYER );
			const Bool pointOnly = RA3TargetRecord::passengersKeepPlace() && can == ATTACKRESULT_POSSIBLE;
			if (pointOnly || ( can == ATTACKRESULT_POSSIBLE_AFTER_MOVING && RA3WeaponSet::ra3CarriedReachOn() ))
			{
				// (6DDBF0, E1) out of its reach: only its target, for when it is in reach. An order would take it out of where it is
				RA3AIUpdateInterface *own = RA3AIUpdateInterface::of( passenger );
				if (RA3TargetRecord *record = own != nullptr ? own->ra3TargetRecord() : nullptr)
				{
					record->givePlace( at );
					if (RA3TargetRecord::passengersKeepPlace())
						own->ra3WakeUpNow();
				}
				continue;
			}
			if ((can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING) && passenger->getAI() != nullptr)
				passenger->getAI()->aiAttackPosition( &at, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::enter( const std::vector<ObjectID> &ids, Object *target )
{
	forgetEndedWatches();
	const UnsignedInt number = numberOfOrder();
	Watch &watch = s_watches[number];
	watch.target = target->getID();
	watch.enters = TRUE;
	for (Object *obj : livingOf( ids ))
		if (RA3AIUpdateInterface *ai = obj != target ? RA3AIUpdateInterface::of( obj ) : nullptr)
		{
			ai->aiEnter( target, CMD_FROM_PLAYER );		// (command 61)
			ai->setRA3GroupOrder( number );
		}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::stop( const std::vector<Object *> &units, CommandSourceType source, const Player *by )
{
	for (Object *obj : units)
	{
		// (82C830, 7EF8A0) by a player or a script, not by an AI: whom they had is no longer their first choice
		if (obj->getAI() != nullptr)
		{
			if (source != CMD_FROM_AI)
				forgetLastTarget( obj );
			obj->getAI()->aiIdle( source );		// (command 5)
		}
		for (Object *passenger : passengersOf( obj, by ))
		{
			setTarget( passenger, nullptr );
			if (source != CMD_FROM_AI)
				forgetLastTarget( passenger );
		}
		if (SpawnBehaviorInterface *spawns = obj->getSpawnBehaviorInterface())
			spawns->orderSlavesToGoIdle( source );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::scatter( const std::vector<ObjectID> &ids )
{
	Coord3D middle = { 0.0f, 0.0f, 0.0f };		// (804B30)
	std::vector<Object *> units;
	Int n = 0;
	for (Object *obj : livingOf( ids ))
	{
		if (obj->isDisabledByType( DISABLED_HELD ) || obj->getAI() == nullptr)
			continue;
		middle.x += obj->getPosition()->x;
		middle.y += obj->getPosition()->y;
		++n;
		if (!obj->isKindOf( KINDOF_IMMOBILE ))
			units.push_back( obj );
	}
	if (units.empty())
		return;
	middle.x /= static_cast<Real>(n);
	middle.y /= static_cast<Real>(n);
	std::vector<std::pair<Real, Object *>> going;
	for (Object *obj : units)
	{
		TheAI->pathfinder()->removeGoal( obj );
		going.emplace_back( distanceSqr( *obj->getPosition(), middle ), obj );
	}
	std::stable_sort( going.begin(), going.end(), []( const std::pair<Real, Object *> &l, const std::pair<Real, Object *> &r ) { return l.first > r.first; } );
	for (const std::pair<Real, Object *> &g : going)
	{
		Object *obj = g.second;
		middle.x -= 0.01f;
		Coord3D to = *obj->getPosition();
		Coord2D away = { to.x - middle.x, to.y - middle.y };
		away.normalize();
		// (CE9808 +136, UnitAISettings' ScatterDistance)
		const Real distance = GameLogicExtension::current().getScatterDistance( 4.0f * obj->getGeometryInfo().getBoundingCircleRadius() );
		to.x += away.x * distance;
		to.y += away.y * distance;
		obj->getAI()->aiMoveToPosition( &to, CMD_FROM_PLAYER );
	}
}

//-------------------------------------------------------------------------------------------------
/** 838580, one that does not fly: it holds something (the contain's +268), where it stands lets them out (its +56), and it does not stand under a
	* nano swarm hive that is not its own (7D1670: the hive it belongs to and the one at its place, 7C3880, are not the same one) */
static Bool mayLetOut( const Object *unit, const ContainModuleInterface *contain )
{
	if (contain->getContainCount() == 0)
		return FALSE;
	const RA3OpenContain *open = RA3OpenContain::exitOn() ? dynamic_cast<const RA3OpenContain *>( contain ) : nullptr;
	if (open == nullptr)
		return TRUE;
	return open->canLetOut() && !RA3EncloseUpdate::isPlaceBarred( unit, *unit->getPosition() );
}

/// 82CFC0's four ways, one of the units at a time: a building without an AI, an aircraft, anything else with an AI, and no way at all
void RA3GroupOrders::evacuate( const std::vector<ObjectID> &ids, CommandSourceType source )
{
	for (Object *unit : livingOf( ids ))
	{
		AIUpdateInterface *ai = unit->getAI();
		ContainModuleInterface *contain = unit->getContain();
		if (contain == nullptr || (ai == nullptr && !unit->isKindOf( KINDOF_STRUCTURE )))
			continue;
		if (ai == nullptr)
			contain->orderAllPassengersToExit( source, FALSE );		// (the contain's +136)
		else if (!unit->isKindOf( KINDOF_AIRCRAFT ))
		{
			if (mayLetOut( unit, contain ))
				ai->aiEvacuate( FALSE, source );		// (572700, command 26)
		}
		else if (unit->isAirborneTarget() && contain->getContainCount() != 0)
		{
			// straight down first, onto the uppermost layer under it (85FA40, the terrain's +36)
			Coord3D below = *unit->getPosition();
			below.z = TheTerrainLogic->getLayerHeight( below.x, below.y, TheTerrainLogic->getHighestLayerForDestination( &below ) );
			ai->aiMoveToAndEvacuate( &below, source );		// (571FE0, command 3)
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// 804CC0 (its +16): who cannot go, or has no AI, does not count, nor does one whose wounds (UnitAISettings' MovementPenaltyDamageState) slow it
void RA3GroupOrders::noteTeam( const std::vector<Object *> &units )
{
	Real together = FAST_AS_POSSIBLE;
	for (Object *unit : units)
	{
		if (stays( unit ) || unit->getAI() == nullptr)
			continue;
		const Real own = unit->getAI()->getCurLocomotorSpeed();		// (7861C0)
		if (own < together && unit->getBodyModule()->getDamageState() < TheGlobalData->m_movementPenaltyDamageState)
			together = own;
	}
	for (size_t i = 0; i < units.size(); ++i)
		s_teamSpeeds[units[i]->getID()] = together;

	// (804A00) their middle: of those that can go (717410: nothing disabled at all), or, when none can, of all that nothing holds.
	// CSE_RA3_TEAM_WAY_MIDDLE_OLD=1: of those that nothing holds
	const Bool middleOld = isOld( CSE_LOGIC_ENV("CSE_RA3_TEAM_WAY_MIDDLE_OLD") );
	Coord2D middle = { 0.0f, 0.0f };
	Int counted = 0;
	for (Int pass = 0; pass < 2 && counted == 0; ++pass)
		for (const Object *unit : units)
		{
			if (unit->isDisabledByType( DISABLED_HELD ) || ( pass == 0 && ( ( middleOld ? stays( unit ) : !unit->isMobile() ) || unit->getAI() == nullptr ) ))
				continue;
			middle.x += unit->getPosition()->x;
			middle.y += unit->getPosition()->y;
			++counted;
		}
	for (const Object *unit : units)
	{
		Coord2D &place = s_teamPlaces[unit->getID()];
		place.x = counted > 0 ? unit->getPosition()->x - middle.x / (Real)counted : 0.0f;
		place.y = counted > 0 ? unit->getPosition()->y - middle.y / (Real)counted : 0.0f;
	}
}

Bool RA3GroupOrders::teamPlacesOn()
{
	return withoutGroups() && !Sage::tiberiumGame() && !isOld( CSE_LOGIC_ENV("CSE_RA3_TEAM_WAY_PLACES_OLD") );
}

void RA3GroupOrders::teamPlaceOf( const Object *obj, Coord2D &place )
{
	const std::map<ObjectID, Coord2D>::const_iterator found = s_teamPlaces.find( obj->getID() );
	if (!teamPlacesOn())
		obj->getFormationOffset( &place );
	else if (found != s_teamPlaces.end())
		place = found->second;
}

Real RA3GroupOrders::teamSpeedOf( const Object *obj )
{
	const std::map<ObjectID, Real>::const_iterator found = s_teamSpeeds.find( obj->getID() );
	return found == s_teamSpeeds.end() || !withoutGroups() || isOld( CSE_LOGIC_ENV("CSE_RA3_TEAM_SPEED_OLD") ) ? FAST_AS_POSSIBLE : found->second;
}

//-------------------------------------------------------------------------------------------------
Bool RA3GroupOrders::endsByItself( GameMessage::Type type )
{
	return type == GameMessage::MSG_ENTER ? entersOwn()
		: (type == GameMessage::MSG_DO_ATTACK_OBJECT || type == GameMessage::MSG_DO_FORCE_ATTACK_OBJECT) && attacksOwn();
}

Bool RA3GroupOrders::underWay( const Object *obj ) { return watchOf( obj ) != nullptr; }

Bool RA3GroupOrders::needsUpdates( const Object *obj )
{
	const Watch *watch = watchOf( obj );
	return watch != nullptr && (watch->enters || !watch->told);
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::beforeAIUpdate( Object *obj )
{
	if (!s_watches.empty() && obj != nullptr)
		if (RA3AIUpdateInterface *watched = RA3AIUpdateInterface::of( obj ))
		{
			const auto w = s_watches.find( watched->getRA3GroupOrder() );
			if (w != s_watches.end())
			{
				if (obj->isEffectivelyDead() || watchedStep( obj, watched, w->second ))
					watched->setRA3GroupOrder( 0 );
				return;
			}
		}
	const RA3AIUpdateInterface *ai = s_drags.empty() || obj == nullptr ? nullptr : RA3AIUpdateInterface::of( obj );
	const auto d = ai != nullptr ? s_drags.find( ai->getRA3GroupOrder() ) : s_drags.end();
	if (d == s_drags.end())
		return;
	Drag &drag = d->second;
	const auto unit = drag.units.find( obj->getID() );
	if (unit == drag.units.end() || unit->second.left)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (drag.frame != now)
	{
		drag.frame = now;
		matchSpeeds( drag );
	}
	setCap( obj, unit->second.cap );
	if (allThere( drag ))
	{
		for (auto &u : drag.units)
			if (Object *there = u.second.left ? nullptr : TheGameLogic->findObjectByID( u.first ))
				setCap( there, -1.0f );
		s_drags.erase( d );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::leave( ObjectID id )
{
	s_teamSpeeds.erase( id );
	s_teamPlaces.erase( id );
	if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( TheGameLogic->findObjectByID( id ) ))
		ai->setRA3GroupOrder( 0 );
	for (auto &d : s_drags)
	{
		const auto unit = d.second.units.find( id );
		if (unit == d.second.units.end() || unit->second.left)
			continue;
		unit->second.left = TRUE;
		if (Object *obj = TheGameLogic->findObjectByID( id ))
			setCap( obj, -1.0f );
	}
}

//-------------------------------------------------------------------------------------------------
// A saved game
//-------------------------------------------------------------------------------------------------
namespace
{

void xferKey( Xfer *xfer, ObjectID &key ) { xfer->xferObjectID( &key ); }
void xferKey( Xfer *xfer, UnsignedInt &key ) { xfer->xferUnsignedInt( &key ); }

/// a map: how many, then each key and what one says of its value
template <class Key, class Value, class One>
void xferMap( Xfer *xfer, std::map<Key, Value> &map, One one )
{
	Int count = static_cast<Int>(map.size());
	xfer->xferInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
	{
		map.clear();
		for (Int i = 0; i < count; ++i)
		{
			Key key = Key();
			xferKey( xfer, key );
			one( map[key] );
		}
		return;
	}
	for (auto &entry : map)
	{
		Key key = entry.first;
		xferKey( xfer, key );
		one( entry.second );
	}
}

class GroupOrdersSnapshot : public Snapshot
{
protected:
	virtual void crc( Xfer * ) override { }
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;
private:
	/// a unit's last order with others (AI+468), and the one on its goal's claim (+52)
	struct Numbers
	{
		UnsignedInt order = 0;
		Int claim = 0;
	};
	std::map<UnsignedInt, Int> m_places;		///< the teams', by their IDs
	std::map<ObjectID, Numbers> m_numbers;		///< a loaded game's, till its objects have their claims again
};

/// version 5: each one's place among those it was sent with; 2: the teams a computer player has made (AIPlayer::xferOrdered); 3: the event lists given to units (RA3ObjectScripts); 4: the teams' places (RA3Team)
void GroupOrdersSnapshot::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	xfer->xferUnsignedInt( &s_lastOrder );
	xferMap( xfer, s_teamSpeeds, [xfer]( Real &speed ) { xfer->xferReal( &speed ); } );
	if (version >= 5)
		xferMap( xfer, s_teamPlaces, [xfer]( Coord2D &place ) { xfer->xferCoord2D( &place ); } );
	xferMap( xfer, s_drags, [xfer]( Drag &drag )
	{
		xfer->xferUnsignedInt( &drag.frame );
		xferMap( xfer, drag.units, [xfer]( Dragged &unit )
		{
			xfer->xferCoord3D( &unit.place );
			xfer->xferReal( &unit.cap );
			xfer->xferBool( &unit.left );
		} );
	} );
	xferMap( xfer, s_watches, [xfer]( Watch &watch )
	{
		xfer->xferObjectID( &watch.target );
		xfer->xferBool( &watch.enters );
		xfer->xferBool( &watch.forced );
		xfer->xferBool( &watch.told );
	} );

	m_numbers.clear();
	if (xfer->getXferMode() == XFER_SAVE)
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
		{
			const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
			Numbers numbers;
			numbers.order = ai != nullptr ? ai->getRA3GroupOrder() : 0;
			numbers.claim = RA3PathGrid::goalClaimExtra( obj );
			if (numbers.order != 0 || numbers.claim != 0)
				m_numbers[obj->getID()] = numbers;
		}
	xferMap( xfer, m_numbers, [xfer]( Numbers &numbers )
	{
		xfer->xferUnsignedInt( &numbers.order );
		xfer->xferInt( &numbers.claim );
	} );

	Int players = ThePlayerList->getPlayerCount();
	xfer->xferInt( &players );
	for (Int i = 0; i < players; ++i)
	{
		RA3Player *player = RA3Player::of( ThePlayerList->getNthPlayer( i ) );
		AIPlayer *maker = player != nullptr ? player->getEngineAI() : nullptr;
		Bool makes = maker != nullptr;
		xfer->xferBool( &makes );
		if (makes && maker == nullptr)
			throw SC_INVALID_DATA;		// (the players are read before: another game's)
		if (makes)
			maker->xferOrdered( xfer, version );
	}
	if (version >= 3)
		xferMap( xfer, RA3ObjectScripts::givenLists(), [xfer]( AsciiString &name ) { xfer->xferAsciiString( &name ); } );
	m_places.clear();
	if (xfer->getXferMode() == XFER_SAVE)
		m_places = RA3Team::places();
	if (version >= 4)
		xferMap( xfer, m_places, [xfer]( Int &place ) { xfer->xferInt( &place ); } );
}

/// (the objects come first: their claims, made again as they are read, have no number)
void GroupOrdersSnapshot::loadPostProcess()
{
	RA3Team::setPlaces( m_places );
	m_places.clear();
	for (const auto &entry : m_numbers)
	{
		Object *obj = TheGameLogic->findObjectByID( entry.first );
		if (RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj ))
			ai->setRA3GroupOrder( entry.second.order );
		if (obj != nullptr && entry.second.claim != 0 && RA3Pathfinder::get() != nullptr && RA3Pathfinder::ra3OrderClaimOn())
			RA3Pathfinder::get()->setGoalExtra( obj, entry.second.claim );
	}
	m_numbers.clear();
}

}

Snapshot *RA3GroupOrders::stateSnapshot()
{
	static GroupOrdersSnapshot s_snapshot;
	return &s_snapshot;
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::reset()
{
	RA3ObjectScripts::givenLists().clear();
	s_teamSpeeds.clear();
	s_teamPlaces.clear();
	s_drags.clear();
	s_watches.clear();
	s_lastOrder = 0;
}
