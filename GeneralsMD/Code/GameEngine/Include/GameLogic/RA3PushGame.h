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
// Item 1: the disturbance. A moving unit that is no infantryman, bumping into a moving infantryman (the classifier not 0
// or 1) writes into the infantryman's queue (AI+340, AIUpdateInterface::getRA3Disturbances; 76D230 with the bumper as
// the source). The infantryman's own step reads the queue (RA3MoverStep::move, 7559A0).
//
// Item 2: the rest of 786210 (our check 3 of the round's results: its jump table and constants from the original's
// code). Every collision of such an object with another that has an AI is handled here: no Generals blocking
// (processCollision, calculateMaxBlockedSpeed), no spring (pushApart), and the object is not steered by ORCA. By how the
// other lies (classify): a detour round it (76F200: AIUpdateInterface::ra3RequestDetour, Generals' blocked-and-stuck
// path that goes round units), a pause of 15 or 7 frames (73B040), or, following it, the locomotor's speed cap (Loc36:
// Locomotor::setRA3SpeedCap) at its speed (x 0.9 when not faster than it); aircraft against aircraft only that cap (x 0.8,
// 76CCC0). The counts and flags are the AI's (RA3PushState); the AI's move update counts the blocked frames and holds a
// pausing unit (beforeStep, 7DCFD0's start). Against an immobile object (a building) or one without an AI: Generals' bounce
// (17.1.2.4 is not closed).
//
// Test switches (single player; read once): GGC_RA3_PUSH_OFF=1: the push part off (physics on: the M2 movement alone);
// GGC_RA3_PUSH_LOG=1 (or an ObjectID): every write, consume and response ("[push] ..."); GGC_RA3_PUSH_CAP_OLD=1: a unit
// following another is held down as Generals' (calculateMaxBlockedSpeed, the bump limit) instead of the speed cap.
//
// Not mapped, or mapped to the nearest the engine has (each in RA3PushGame.cpp where it is used): 7B78D0's AI+1044 / 1045
// flags and its rider / container cases beyond Generals' own; 796AA0's loco +64 0x80, AI virtual +628 (taken as "not
// dead"), 6EF8A0, state 18; 76CEB0's 716850 and AI+1086; 75CE20 (with 2) taken as "can crush"; the priorities (template
// +20 -> +300, +100 moving to a rally point: not known which field) taken as equal, 6EF7A0 as Generals'
// hasHigherPathPriority; 76F200's detour search (6B4E90) as Generals' path round units; 69D240's cell query as "no other
// ground unit overlaps the point"; who clears AI+0x1A9 (not in the export) taken as the move states' exits; who counts 73B040's
// pause down (not in the export) taken as the AI's move update. Object+288 (whose radius is not known) is the bounding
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

/// 7DCFD0's start, in AIUpdateInterface::doRA3MoverStep before the step: the blocked frames counted (a mark: one more,
/// none: 0), a pause counted down. FALSE: it pauses (the step is not taken this frame). *blocked: AI+400 > 0
Bool beforeStep( Object *obj, Bool *blocked );

/// (AIUpdateInterface::doLocomotor, each frame) the cap behind another goes the frame after the last collision with it
void releaseCap( Object *obj );

/// a move on a path or a path follow ended (AIMoveToState, AIMoveOutOfTheWayState, AIFollowPathState onExit): the speed
/// cap goes (802FD0, the onExit of UnitAIMoveOnPathState 86; 80BA70, of AIFollowPathState: round 17's state_defs.tsv, E2),
/// and the "tried" flag AI+0x1A9 (an inference: its clearing is not in the export)
void onMoveStateExit( Object *obj );

}
