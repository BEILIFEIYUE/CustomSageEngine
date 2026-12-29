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

// FILE: RA3GroupOrders.h
// Desc: Red Alert 3's orders to several units at once: who goes where, in which order they are told, how fast. The addresses
//       are Red Alert 3 1.12's. Generals' are AIGroup's

#pragma once

#include <vector>
#include "Common/GameType.h"
#include "Common/MessageStream.h"

class Object;
class Player;
class Snapshot;

namespace RA3GroupOrders
{

/// Red Alert 3's (and Uprising's) rules, the formations' data, and not GGC_RA3_GROUPORDER_OLD=1 (Generals' group moves, as before)
Bool on();
Bool appendsOwn();		///< and not GGC_RA3_GROUPAPPEND_OLD=1
Bool dragsOwn();		///< and not GGC_RA3_DRAGFORM_OLD=1
Bool teamsOwn();		///< and not GGC_RA3_TEAMMOVE_OLD=1 (the map scripts' teams)
Bool attacksOwn();		///< and not GGC_RA3_GROUPATTACK_OLD=1
Bool entersOwn();		///< and not GGC_RA3_GROUPENTER_OLD=1
Bool stopsOwn();		///< and not GGC_RA3_GROUPSTOP_OLD=1
Bool evacuatesOwn();	///< and not GGC_RA3_GROUPEVAC_OLD=1
Bool guardsOwn();		///< and not GGC_RA3_GROUPGUARD_OLD=1
/// all of the above, and not GGC_RA3_SELECTION_GROUP_OLD=1: nothing makes an AIGroup, the orders go by the units' IDs
Bool withoutGroups();

enum How { MOVE, ATTACK_MOVE, REVERSE_MOVE };

/** The order of a player's messages 532 (move), 533 (attack move), 534 (force move: its flag, +62, is read by nobody) and 566
	(reverse), and of the script MOVE_TEAM_TO (579EE0): 837D00, vtable C5A328. As it first starts for one of its units its places are
	laid out for all of them, when it has more than one (82B410, 832C20); each is then told by itself, in the units' order (82B180) */
void order( const std::vector<ObjectID> &ids, const Coord3D &to, How how );

/** The move dragged to face, a player's message 556: 832290, vtable C5A2D8. Only the units its formation takes go; they keep to one
	speed (82ADD0) until all are there. attack: (the order's +64, its first flag) they fight on the way (command 77) */
void drag( const std::vector<ObjectID> &ids, const Coord3D &to, Real facing, Int formation, Bool reverse, Bool attack );

/** 833E80 without a formation: a player's waypoint (535, append) and the scripts' moves of a team. The nearest first; each keeps its
	place by the nearest one, at most 6 of its radii off (804DB0) */
void send( const std::vector<Object *> &units, const Coord3D &to, Bool append, CommandSourceType source );

/** 82C290, 82BDD0: as they stand, turned the way they go, when one of them has a locomotor with a FormationPriority; one without goes to
	the point itself. FALSE: none has one, nobody told. The ones that cannot move are taken out of units (8150E0) */
Bool sendAsTheyStand( std::vector<Object *> &units, const Coord3D &to, Bool attack, CommandSourceType source );

/** 525 and 526: 831CD0, vtable C58C60. Told in the units' order (831D20), those that can attack it (83AEE0); who sits in one of them gets
	it as a target and stays there (7F2D50). While nobody could, each asks again at each of its updates (831E90) */
void attack( const std::vector<ObjectID> &ids, Object *victim, Bool forced, const Player *by );
/// 82C900: a script's team; the nearest first
void attackNearestFirst( const std::vector<Object *> &units, Object *victim, CommandSourceType source, const Player *by = nullptr );
/// 527: 82CB60
void attackGround( const std::vector<ObjectID> &ids, const Coord3D &at, const Player *by );
/** 528: 832200, vtable C58E20 (82AA10). One that is idle again and could still get in is sent again (82AB90) */
void enter( const std::vector<ObjectID> &ids, Object *target );
/** 82C830: who sits in one of them loses his target and stays there (7EF8A0). by (here, in attack and in attackGround): whose order it is; of a
	GARRISON only his own are told. nullptr: its owner's */
void stop( const std::vector<Object *> &units, CommandSourceType source, const Player *by = nullptr );
/// 539: 82C320
void scatter( const std::vector<ObjectID> &ids );
/// 524: 82CFC0. source: who says so (57A270: a script)
void evacuate( const std::vector<ObjectID> &ids, CommandSourceType source = CMD_FROM_PLAYER );

/** (804CC0) a script tells these to go a way as one: from then on each keeps to the slowest one's speed, but for who cannot move, is held in
	something, or is slowed by its wounds. GGC_RA3_TEAM_SPEED_OLD=1: everyone his own */
void noteTeam( const std::vector<Object *> &units );
Real teamSpeedOf( const Object *obj );
/// (804A00, 81AB30, 81ADD0) how far from the middle of those it was sent with it stood then; none: nothing.
/// GGC_RA3_TEAM_WAY_PLACES_OLD=1: the place its formation gives it, none without one
void teamPlaceOf( const Object *obj, Coord2D &place );
Bool teamPlacesOn();

/// (for the order chain) an order of its kind goes on till it says so itself (831E90, 82AB90), not till the unit is idle
Bool endsByItself( GameMessage::Type type );
Bool underWay( const Object *obj );
Bool needsUpdates( const Object *obj );		///< it asks again at each update: its AI must not sleep

/// 832480, 831E90, 82AB90, before each of a unit's AI updates: the one speed of its dragged move, what it asks again
void beforeAIUpdate( Object *obj );
/// 81D2B0: another order for it, or none
void leave( ObjectID id );
void reset();
/// a saved game's (GameState: CHUNK_RA3GroupOrders): all of the above that is under way, and what the computer players' teams are still to get
Snapshot *stateSnapshot();

}
