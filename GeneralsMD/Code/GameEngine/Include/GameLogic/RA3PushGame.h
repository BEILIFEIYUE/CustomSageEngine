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

// RA3PushGame.h -- OpenCNC (rules 4, M3): Red Alert 3's pushing in the engine (the algorithm: GameLogic/RA3Push.h).
// IDA round 17 (17.1.1, 17.1.2, 17.1.4; our checks 1-4 and 8 of its results, the project doc of them).
//
// On with the physics' push part (OpenCNCRules::physicsPart(PHYS_PUSH, obj): GGC_RULES_ON=physics). A collision of
// such an object goes first to onCollide here (PhysicsBehavior::onCollide), the original's chain 7B78D0 (the AI's
// collision interface) -> 796AA0 -> 76CEB0 (classify) -> 786210.
//
// Item 1 (this step): the disturbance. A moving unit that is no infantryman, bumping into a moving infantryman (the
// classifier not 0 or 1) writes into the infantryman's queue (AI+340, AIUpdateInterface::getRA3Disturbances; 76D230 with
// the bumper as the source) and that is all of its response: no Generals blocking (processCollision) and no spring
// (pushApart). The infantryman's own step reads the queue (RA3MoverStep::move, 7559A0). Every other collision still
// gets Generals' response for now (item 2: the rest of 786210).
//
// Test switches (single player; read once): GGC_RA3_PUSH_OFF=1: the push part off (physics on: the M2 movement alone);
// GGC_RA3_PUSH_LOG=1 (or an ObjectID): every write and consume ("[push] ...").
//
// Not mapped (see the comments in RA3PushGame.cpp): 7B78D0's AI+1044 / 1045 flags and its rider / container cases
// beyond Generals' own; 796AA0's loco +64 0x80, AI virtual +628 (taken as "not dead"), 6EF8A0, state 18; 76CEB0's
// 716850 and AI+1086. 75CE20 (with 2) is taken as "can crush". Object+288 (whose radius is not known) is the bounding
// circle's radius.

#pragma once

#include "Lib/BaseType.h"

class Object;
struct RA3PushVec;

namespace RA3Push
{

/// the push part is on for this object: physicsPart(PHYS_PUSH) and not GGC_RA3_PUSH_OFF=1
Bool active( const Object *obj );

/// PhysicsBehavior::onCollide's Red Alert 3 response (7B78D0 -> 796AA0 -> 76CEB0 -> 786210) to obj bumping into other.
/// TRUE: it was handled (no Generals response follows); FALSE: Generals' (item 1: all but the disturbance)
Bool onCollide( Object *obj, Object *other );

/// 76CEB0: how other lies to obj (0: no response; 1: other stands; 2 head-on; 3 ahead across; 4 ahead going away (obj
/// follows it); 5 beside and toward; 6 beside across; 7 beside going away; 8-10 behind)
Int classify( const Object *obj, const Object *other );

/// GGC_RA3_PUSH_LOG: 1 every object, an ObjectID that one
Bool logs( const Object *obj );

/// a consume's log line (RA3Mover::step)
void logConsume( const Object *obj, size_t before, size_t after, const RA3PushVec &out );

}
