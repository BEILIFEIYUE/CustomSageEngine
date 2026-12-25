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

class Object;

namespace RA3GroupOrders
{

/// Red Alert 3's (and Uprising's) rules, the formations' data, and not GGC_RA3_GROUPORDER_OLD=1 (Generals' group moves, as before)
Bool on();
Bool appendsOwn();		///< and not GGC_RA3_GROUPAPPEND_OLD=1
Bool dragsOwn();		///< and not GGC_RA3_DRAGFORM_OLD=1
Bool teamsOwn();		///< and not GGC_RA3_TEAMMOVE_OLD=1 (the map scripts' teams)

enum How { MOVE, ATTACK_MOVE, REVERSE_MOVE };

/** The order of a player's messages 532 (move), 533 (attack move), 534 (force move: its flag, +62, is read by nobody) and 566
	(reverse), and of the script MOVE_TEAM_TO (579EE0): 837D00, vtable C5A328. As it first starts for one of its units its places are
	laid out for all of them, when it has more than one (82B410, 832C20); each is then told by itself, in the units' order (82B180) */
void order( const std::vector<ObjectID> &ids, const Coord3D &to, How how );

/** The move dragged to face, a player's message 556: 832290, vtable C5A2D8. Only the units its formation takes go; they keep to one
	speed (82ADD0) until all are there */
void drag( const std::vector<ObjectID> &ids, const Coord3D &to, Real facing, Int formation, Bool reverse );

/** 833E80 without a formation: a player's waypoint (535, append) and the scripts' moves of a team. The nearest first; each keeps its
	place by the nearest one, at most 6 of its radii off (804DB0) */
void send( const std::vector<Object *> &units, const Coord3D &to, Bool append, CommandSourceType source );

/** 82C290, 82BDD0: as they stand, turned the way they go, when one of them has a locomotor with a FormationPriority; one without goes to
	the point itself. FALSE: none has one, nobody told. The ones that cannot move are taken out of units (8150E0) */
Bool sendAsTheyStand( std::vector<Object *> &units, const Coord3D &to, Bool attack, CommandSourceType source );

/// 832480, before each of a unit's AI updates: the one speed of its dragged move
void beforeAIUpdate( Object *obj );
/// 81D2B0: another order for it, or none
void leave( ObjectID id );
void reset();

}
