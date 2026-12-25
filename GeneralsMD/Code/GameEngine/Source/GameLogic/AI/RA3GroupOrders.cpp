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

#include "Common/LogicSwitch.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/SageXmlView.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/RA3Formation.h"
#include "GameLogic/RA3GroupOrders.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3OrderChain.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Push.h"
#include "GameLogic/RA3PushGame.h"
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

/// A dragged move under way (C5A2D8). Not saved, as the order chains
struct Drag
{
	std::map<ObjectID, Dragged> units;
	UnsignedInt frame = ~0u;	///< +104
};

UnsignedInt s_lastOrder = 0;	///< CE890C
std::map<UnsignedInt, Drag> s_drags;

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

std::vector<Object *> livingOf( const std::vector<ObjectID> &ids )
{
	std::vector<Object *> units;
	for (const ObjectID id : ids)
		if (Object *obj = TheGameLogic->findObjectByID( id ))
			if (!obj->isEffectivelyDead())
				units.push_back( obj );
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
/** Command 74 (829D80): a move, and the facing to end with (FLT_MAX: none). A command the AI drops as a repeated one (6EFC50) changes
	nothing, the facing neither */
//-------------------------------------------------------------------------------------------------
void tellToMove( RA3AIUpdateInterface *ai, const Coord3D &to, Real facing, Bool reverse )
{
	Real was = 0.0f;
	const Bool had = ai->getRA3FinalFacing( &was );
	ai->setRA3FinalFacing( was );
	ai->aiMoveToPosition( &to, CMD_FROM_PLAYER );
	if (ai->getRA3FinalFacing( nullptr ))
	{
		// (787500 takes it off with every command that runs) dropped
		if (!had)
			ai->clearRA3FinalFacing();
		return;
	}
	if (facing != FLT_MAX)
		ai->setRA3FinalFacing( facing );
	// (status 50, NEXT_MOVE_IS_REVERSE; 6DD790: the locomotor template's +377, CanReverseMove)
	const RA3Locomotor *how = ai->getRA3CurLocomotor();
	if (reverse && how != nullptr && how->ra3CanReverseMove())
		ai->setRA3ReverseMove( TRUE );
}

/// (82AD10, 82B180) AI+324 is kept over the new move, whose start clears it (6D9320); AI+468 is the order's number
void noteOrder( Object *obj, RA3AIUpdateInterface *ai, const Places &laid )
{
	RA3Push::setFormationPriority( obj, laid.priorityOf( obj->getID() ) );
	ai->setRA3GroupOrder( laid.order->id );
}

//-------------------------------------------------------------------------------------------------
/** 82B2E0: a harvester on a refinery's cells (547F20: a cell of type 4, its owner) goes by the dock's exit first, the refinery ignored
	(command 9: 74ABE0). GGC_RA3_GROUPORDER_DOCKEXIT_OLD=1: straight off */
//-------------------------------------------------------------------------------------------------
Bool leavesDock( Object *obj, RA3AIUpdateInterface *ai, const Coord3D &to )
{
	if (!obj->isKindOf( KINDOF_HARVESTER ) || RA3Pathfinder::get() == nullptr || isOld( GGC_LOGIC_ENV("GGC_RA3_GROUPORDER_DOCKEXIT_OLD") ))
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
// the one speed of a dragged move

Real topSpeedOf( const Object *obj, const RA3Locomotor *how )
{
	return how->getRA3TopSpeed( obj->getBodyModule()->getDamageState() );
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
	return RA3Pathfinder::ra3Rules4Game() && RA3Formation::on() && !isOld( GGC_LOGIC_ENV("GGC_RA3_AUTOFORM_OLD") )
		&& !isOld( GGC_LOGIC_ENV("GGC_RA3_GROUPORDER_OLD") );
}

Bool RA3GroupOrders::appendsOwn() { return on() && !isOld( GGC_LOGIC_ENV("GGC_RA3_GROUPAPPEND_OLD") ); }
Bool RA3GroupOrders::dragsOwn() { return on() && !isOld( GGC_LOGIC_ENV("GGC_RA3_DRAGFORM_OLD") ); }
Bool RA3GroupOrders::teamsOwn() { return on() && !isOld( GGC_LOGIC_ENV("GGC_RA3_TEAMMOVE_OLD") ); }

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
			// (832C20 leaves its angle at the order's +56, which 82B180 gives with command 74) GGC_RA3_GROUPORDER_FACING_OLD=1: none
			if (!isOld( GGC_LOGIC_ENV("GGC_RA3_GROUPORDER_FACING_OLD") ))
				laid.order->facing = facing;
		}
	}
	for (Object *obj : livingOf( ids ))
	{
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
		if (ai == nullptr)
			continue;
		const std::map<ObjectID, Coord3D>::const_iterator p = laid.places->find( obj->getID() );
		const Coord3D place = p != laid.places->end() ? p->second : to;		// (8272B0: one no cell took)
		if (leavesDock( obj, ai, place ))
			continue;
		// (82A3A0: command 71, state 64, AIExitAndMoveToState: not here yet) one inside something is not told
		if (obj->getContainedBy() != nullptr)
			continue;
		if (how == ATTACK_MOVE)
			ai->aiAttackMoveToPosition( &place, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER );		// (5724D0, command 15: no facing)
		else
			tellToMove( ai, place, laid.order->facing, how == REVERSE_MOVE );
		noteOrder( obj, ai, laid );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::drag( const std::vector<ObjectID> &ids, const Coord3D &to, Real facing, Int formation, Bool reverse )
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
		// (82ADD0, 6FAA50) GGC_RA3_GROUPSPEED_OLD=1: each as fast as it can
		Drag *drag = isOld( GGC_LOGIC_ENV("GGC_RA3_GROUPSPEED_OLD") ) ? nullptr : &s_drags[laid.order->id];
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
		tellToMove( ai, p->second, facing, reverse );
		noteOrder( obj, ai, laid );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3GroupOrders::send( const std::vector<Object *> &units, const Coord3D &to, Bool append, CommandSourceType source )
{
	std::vector<std::pair<Real, Object *>> going;
	for (Object *obj : units)
		if (!stays( obj ) && obj->getAI() != nullptr)
		{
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
		// (not here: NarrowPassageScale where the map says it is narrow, the terrain's 0x5C6660; and the place drawn back toward the
		// point to where 4 cells are free, 0x697F60: both need cells of the original's grid)
		Object *obj = units[i];
		AIUpdateInterface *ai = obj->getAI();
		Coord3D place = to;
		if (keepsPlace( howOf( obj ) ))
		{
			place.x += offsets[i].x * along - offsets[i].y * across;
			place.y += offsets[i].y * along + offsets[i].x * across;
		}
		if (!TheAI->pathfinder()->adjustDestination( obj, ai->getPathfindLocoProps(), &place )
			&& (place.x <= extent.lo.x || extent.hi.x <= place.x || place.y <= extent.lo.y || extent.hi.y <= place.y))
		{
			place = to;
			TheAI->pathfinder()->adjustDestination( obj, ai->getPathfindLocoProps(), &place );
		}
		TheAI->pathfinder()->updateGoal( obj, &place, LAYER_GROUND );		// (6DD250)
		if (attack && obj->isAbleToAttack())
		{
			// (one on the ground: 74AC70, command 36, state 59; here command 15 for all, as before: we have no command for 59)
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
void RA3GroupOrders::beforeAIUpdate( Object *obj )
{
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
void RA3GroupOrders::reset()
{
	s_drags.clear();
	s_lastOrder = 0;
}
