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

// RA3PushGame.cpp -- OpenCNC (rules 4, M3): Red Alert 3's pushing in the engine. See GameLogic/RA3PushGame.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3PushGame.h"
#include "Common/OpenCNCRules.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Push.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

namespace
{

/// 6FD230: the angle (radians, -pi..pi) from obj's facing to the point (XY; 0 when it is at the point)
Real angleTo( const Object *obj, const Coord3D &p )
{
	const Coord3D *pos = obj->getPosition();
	const Real lx = p.x - pos->x, ly = p.y - pos->y;
	const Real l2 = lx * lx + ly * ly;
	if (l2 == 0.0f)
		return 0.0f;
	const Real len = (Real)sqrt((double)l2);
	const Real nx = lx * (Real)(1.0 / len), ny = ly * (Real)(1.0 / len);
	const Coord3D *dir = obj->getUnitDirectionVector2D();
	Real c = dir->x * nx + dir->y * ny;
	if (c < -1.0f)
		c = -1.0f;
	else if (c > 1.0f)
		c = 1.0f;
	const Real a = (Real)acos((double)c);
	return (dir->x * ny - dir->y * nx < 0.0f) ? -a : a;
}

/// the KindOfs the engine has not got (ThingTemplate::hasRA3KindOfExtra)
Bool extraKind( const Object *obj, ThingTemplate::RA3KindOfExtra k )
{
	return obj->getTemplate()->hasRA3KindOfExtra( k );
}


/// the original's frames a second (CAF9D0 = 15; CDBC58 its float; times the game speed CD8CE4 +0x1BC, none here)
const Int kFrames = 15;

Bool logsPair( const Object *a, const Object *b )
{
	return RA3Push::logs( a ) || RA3Push::logs( b );
}

void say( const Object *obj, const Object *other, Int cls, const char *what, Real value = 0.0f )
{
	fprintf(stderr, "[push] f%u %u %s vs %u %s: class %d, %s %.4g\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
		obj->getTemplate()->getName().str(), other ? (unsigned)other->getID() : 0u, other ? other->getTemplate()->getName().str() : "-",
		cls, what, value);
}

/// 6DD1C0: the object's current speed (its AI's locomotor +56: the mover's speed; others: its physics' speed), 0 if none
Real currentSpeed( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || ai->getCurLocomotor() == nullptr)
		return 0.0f;
	const RA3Mover *m = ai->getRA3Mover();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m != nullptr && (m->steppedBefore( now ) || m->steppedBefore( now + 1 )))	// (it stepped this frame or the last)
		return m->getLoco().speed > 0.0f ? m->getLoco().speed : 0.0f;
	const PhysicsBehavior *ph = obj->getPhysics();
	if (ph == nullptr)
		return 0.0f;
	const Coord3D *v = ph->getVelocity();
	const Real s = (Real)sqrt((double)(v->x * v->x + v->y * v->y));
	return s > 0.0f ? s : 0.0f;
}

/// 75C8C0: its top speed (no cap); 777A40: that within its Loc36
Real topSpeed( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAI();
	const Locomotor *loco = ai ? ai->getCurLocomotor() : nullptr;
	return loco ? loco->getRA3TopSpeed( obj->getBodyModule()->getDamageState() ) : 0.0f;
}
Real effectiveTopSpeed( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAI();
	const Locomotor *loco = ai ? ai->getCurLocomotor() : nullptr;
	if (loco == nullptr)
		return 0.0f;
	Real s = loco->getRA3TopSpeed( obj->getBodyModule()->getDamageState() );
	const Real cap = loco->getRA3SpeedCap();
	if (cap != -1.0f && cap < s)
		s = cap;
	return s;
}

/// 6FAA50 on obj's locomotor
void setCap( Object *obj, Real v )
{
	Locomotor *loco = obj->getAI() ? obj->getAI()->getCurLocomotor() : nullptr;
	if (loco != nullptr)
		loco->setRA3SpeedCap( RA3PushMath::speedCap( v ) );
}

/// 73B040: a pause (the object's PAUSING, AI+0x1A4 the frames, AI+0x43A); blocked from now if it was not
void pause( Object *obj, Int frames )
{
	RA3PushState &st = obj->getAI()->getRA3PushState();
	st.pausing = TRUE;
	st.pauseFrames = frames;
	if (st.blockCount == 0)
		st.blockCount = 1;
}

/// 73B0A0's mark (blocked this frame)
void mark( RA3PushState &st )
{
	st.blockedMark = TRUE;
	if (st.blockCount == 0)
		st.blockCount = 1;
}

/// 73B0A0 (this = obj's AI): after a detour search that did not splice one in (r): among allies 1 marks it blocked, 3
/// pauses 15 frames and marks it, 5 nothing, 2 pauses 15 and marks it (when not pausing already), others mark it; 2.
/// Others than allies: a pause of 15, blocked, 1
Int react( Object *obj, Object *other, Int r )
{
	RA3PushState &st = obj->getAI()->getRA3PushState();
	if (obj->getRelationship( other ) == ALLIES)
	{
		switch (r)
		{
		case 1:
			break;
		case 3:
			pause( obj, kFrames );
			break;
		case 5:
			return 2;
		default:
			if (r == 2 && !st.pausing)
				pause( obj, kFrames );
			break;
		}
		mark( st );
		return 2;
	}
	pause( obj, kFrames );
	st.blockCount = 1;
	return 1;
}

/// Cell_squareQueryStep (69D240) as the engine can ask it: no other ground unit (an object with an AI, not obj, not
/// airborne) overlaps obj's circle at p
Bool pointFree( const Object *obj, const Coord3D &p )
{
	const Real r = obj->getGeometryInfo().getBoundingCircleRadius();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange( &p, r + 40.0f, FROM_CENTER_2D );
	MemoryPoolObjectHolder hold( iter );
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
	{
		if (o == obj || o->getAI() == nullptr || o->isAirborneTarget() || o->isEffectivelyDead())
			continue;
		const Coord3D *q = o->getPosition();
		const Real rr = r + o->getGeometryInfo().getBoundingCircleRadius();
		if ((q->x - p.x) * (q->x - p.x) + (q->y - p.y) * (q->y - p.y) < rr * rr)
			return FALSE;
	}
	return TRUE;
}

/// 6EF670: the point a footprint ahead on its path (688230's cells x 10; the engine: the circle's width in cells), or
/// along its facing when it has no mover path
Coord3D aheadPoint( const Object *obj )
{
	const Real d = (Real)((Int)(obj->getGeometryInfo().getBoundingCircleRadius() * 2.0f / PATHFIND_CELL_SIZE_F) + 1) * 10.0f;
	const AIUpdateInterface *ai = obj->getAI();
	RA3Mover *m = ai ? ai->getRA3Mover() : nullptr;
	Coord3D out = *obj->getPosition();
	if (m != nullptr && m->getPath().head() >= 0)
	{
		RA3MoverGameEnv env;
		const RA3PathSample s = m->getPath().sampleAhead( d, env );
		out.x = s.pos.x;
		out.y = s.pos.y;
		return out;
	}
	const Coord3D *dir = obj->getUnitDirectionVector2D();
	out.x += dir->x * d;
	out.y += dir->y * d;
	return out;
}

/// 6EF8F0: the end of its path within 10 of it
Bool nearPathEnd( const Object *obj )
{
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAI();
	Path *path = ai ? ai->getPath() : nullptr;
	if (path == nullptr || path->getLastNode() == nullptr)
		return FALSE;
	const Coord3D *e = path->getLastNode()->getPosition(), *p = obj->getPosition();
	const Real dz = e->z - p->z, dy = e->y - p->y, dx = e->x - p->x;
	return 100.0f >= (dz * dz + dy * dy) + dx * dx;
}

/** 76F200: a detour round the other (AI+0x470). 0: no obstacle; 5: tried already (AI+0x1A9) or within 15 frames of the
	last; else AI+0x1A9 is set and it looks along its path from 40 on, every 20, for a free point before the last
	segment: none, 1 (the other is in the way to the end). Else the original searches a path to that point round the
	other (6B4E90) and splices it in: here Generals' blocked-and-stuck path (round units) to its goal
	(AIUpdateInterface::ra3RequestDetour), taken as found: the other ignored for 2 seconds, the blocked count and mark
	cleared, 4. (2 and 3, no path or the search's failure, come later in the engine, not as a result here.) */
Int repath( Object *obj, Object *other )
{
	AIUpdateInterface *ai = obj->getAI();
	RA3PushState &st = ai->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	st.obstacle = (unsigned int)other->getID();
	if (st.gaveUp)
		return 5;
	if (now - st.lastRepathFrame < (UnsignedInt)kFrames)
		return 5;
	st.gaveUp = TRUE;
	RA3Mover *m = ai->getRA3Mover();
	if (m != nullptr && m->getPath().head() >= 0)
	{
		RA3MoverGameEnv env;
		Bool found = FALSE;
		for (Real d = 40.0f; d < 100000.0f; d += 20.0f)
		{
			const RA3PathSample s = m->getPath().sampleAhead( d, env );
			if (s.node < 0 || m->getPath().node( s.node ).next < 0)
				break;	// (the last segment)
			Coord3D p = *obj->getPosition();
			p.x = s.pos.x;
			p.y = s.pos.y;
			if (pointFree( obj, p ))
			{
				found = TRUE;
				break;
			}
		}
		if (!found)
		{
			st.obstacle = 0;
			return 1;
		}
	}
	ai->ra3RequestDetour();
	st.addIgnore( (unsigned int)other->getID(), now + 2 * kFrames, now );
	st.blockCount = 0;
	st.blockedMark = FALSE;
	st.obstacle = 0;
	st.lastRepathFrame = now;
	return 4;
}

/// 786210's detour step (classes 1, 2, 5 and 6): 76F200, then 73B0A0 unless it spliced one in (keep: its answer kept,
/// class 1 only); a result 1 the answer was not 1 to adds 2n + 1 to the blocked count
void detour( Object *obj, Object *other, Int cls, Bool keep, Bool reactIfIgnored )
{
	RA3PushState &st = obj->getAI()->getRA3PushState();
	const Int r = repath( obj, other );
	Int v = 0;
	if (r != 4 && (reactIfIgnored || !st.ignoring( (unsigned int)other->getID(), TheGameLogic->getFrame() )))
	{
		const Int a = react( obj, other, r );
		if (keep)
			v = a;
	}
	if (r == 1 && v != 1)
		st.blockCount += 2 * kFrames + 1;
	if (logsPair( obj, other ))
		say( obj, other, cls, "detour, result", (Real)r );
}

/// 76CCC0 (both aircraft): only the cap behind another flying the same way ahead of it
void aircraft( Object *obj, Object *other )
{
	AIUpdateInterface *ai = obj->getAI(), *aiOther = other->getAI();
	if (ai == nullptr || aiOther == nullptr)
		return;
	AIGroup *g = ai->getGroup(), *go = aiOther->getGroup();
	if ((g != nullptr && g->getCount() > 1) || (go != nullptr && go->getCount() > 1))
		return;
	if (!ai->isMoving() || !aiOther->isMoving())
		return;
	const Coord3D *a = obj->getUnitDirectionVector2D(), *b = other->getUnitDirectionVector2D();
	if (!(a->x * b->x + a->y * b->y > 0.70710677f))
		return;
	const Coord3D *p = obj->getPosition(), *q = other->getPosition();
	if (!((a->x + b->x) * (q->x - p->x) + (a->y + b->y) * (q->y - p->y) > 0.0f))
		return;
	const Real otherSpeed = currentSpeed( other );
	if (topSpeed( obj ) >= otherSpeed)
	{
		setCap( obj, otherSpeed * 0.80000001f );
		ai->getRA3PushState().capReason = 2;
		ai->getRA3PushState().capFrame = TheGameLogic->getFrame();
		if (logsPair( obj, other ))
			say( obj, other, -1, "aircraft cap", otherSpeed * 0.80000001f );
	}
}

/// 786210 class 4: following it
void follow( Object *obj, Object *other, Int cls )
{
	AIUpdateInterface *ai = obj->getAI(), *aiOther = other->getAI();
	// 6FB3D0: it is IMMOBILE or PAUSING, or blocked: a pause of 15 x 0.5 frames
	if (aiOther->getRA3PushState().pausing || aiOther->getRA3PushState().blockCount > 0 || other->testStatus( OBJECT_STATUS_IMMOBILE ))
	{
		pause( obj, (Int)(15.0f * 0.5f) );
		if (logsPair( obj, other ))
			say( obj, other, cls, "pause", 7.0f );
		return;
	}
	static const Bool capOld = getenv("GGC_RA3_PUSH_CAP_OLD") && getenv("GGC_RA3_PUSH_CAP_OLD")[0] == '1';
	if (capOld)
	{
		ai->ra3OldBlockedSpeed( other );
		return;
	}
	const Real mine = topSpeed( obj ), his = effectiveTopSpeed( other ), cur = currentSpeed( other );
	const Real cap = mine > his ? cur : cur * 0.89999998f;	// (BE6B84)
	setCap( obj, cap );
	ai->getRA3PushState().capReason = 2;
	ai->getRA3PushState().capFrame = TheGameLogic->getFrame();
	if (logsPair( obj, other ))
		say( obj, other, cls, "cap", RA3PushMath::speedCap( cap ) );
}

}

namespace RA3Push
{

//-------------------------------------------------------------------------------------------------
Bool active( const Object *obj )
{
	static const Bool off = getenv("GGC_RA3_PUSH_OFF") && getenv("GGC_RA3_PUSH_OFF")[0] == '1';
	return !off && obj != nullptr && OpenCNCRules::physicsPart( OpenCNCRules::PHYS_PUSH, obj );
}

//-------------------------------------------------------------------------------------------------
Bool logs( const Object *obj )
{
	static const Int whom = getenv("GGC_RA3_PUSH_LOG") ? (atoi(getenv("GGC_RA3_PUSH_LOG")) > 1 ? atoi(getenv("GGC_RA3_PUSH_LOG")) : -1) : 0;
	return whom != 0 && obj != nullptr && (whom < 0 || (Int)obj->getID() == whom);
}

//-------------------------------------------------------------------------------------------------
void logConsume( const Object *obj, size_t before, size_t after, const RA3PushVec &out )
{
	fprintf(stderr, "[push] f%u %u %s consume: %u entries, %u left -> %.9g %.9g\n", TheGameLogic->getFrame(),
		(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)before, (unsigned)after, out.x, out.y);
}

//-------------------------------------------------------------------------------------------------
/** 76CEB0 (this = obj's AI). 0 when: obj is within 20 (X and Y) of its goal (the machine's goal position, a cell above
	0); obj can crush other (75CE20 with 2, taken so); other's AI is dead (its virtual +628, taken so); obj's
	locomotor is gone. 1 when other has no AI, is not moving, or they are at one point (XY within 0.2). Else by the
	angles, the gate pi / 4 (CB1668, read from the original's .data: our check 8): theta mine from obj's facing to other,
	theta his from other's facing to obj. Not mapped: 716850, AI+1086, the locomotor's +64 0x80. */
Int classify( const Object *obj, const Object *other )
{
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return 0;
	const Coord3D *pos = obj->getPosition();
	const Coord3D *goal = ai->getGoalPosition();
	if (goal != nullptr && (Int)(goal->x / PATHFIND_CELL_SIZE_F + 0.5f) > 0 && (Int)(goal->y / PATHFIND_CELL_SIZE_F + 0.5f) > 0
		&& fabs(goal->x - pos->x) < 20.0f && fabs(goal->y - pos->y) < 20.0f)
		return 0;
	if (obj->canCrushOrSquish( const_cast<Object *>(other), TEST_CRUSH_ONLY ))
		return 0;
	const AIUpdateInterface *aiOther = other->getAI();
	if (aiOther != nullptr && aiOther->isAiInDeadState())
		return 0;
	if (ai->getCurLocomotor() == nullptr)
		return 0;
	if (aiOther == nullptr || !aiOther->isMoving())
		return 1;
	const Coord3D *op = other->getPosition();
	const Real dx = pos->x - op->x, dy = pos->y - op->y;
	if (dy * dy + dx * dx < 0.039999999f)
		return 1;
	const Real gate = 0.78539819f;			// CB1668
	const Real back = 3.1415927f - gate;	// (as float)
	const Real mine = (Real)fabs((double)angleTo( obj, *op ));
	const Real his = (Real)fabs((double)angleTo( other, *pos ));
	if (gate <= mine)
	{
		if (mine <= back)
		{
			if (gate <= his)
				return his <= back ? 6 : 7;
			return 5;
		}
		if (gate <= his)
			return back <= his ? 10 : 9;
		return 8;
	}
	if (gate <= his)
		return his <= back ? 3 : 4;
	return 2;
}

//-------------------------------------------------------------------------------------------------
/** 7B78D0 -> 796AA0 -> 76CEB0 -> 786210. What Generals' onCollide checked before this (containers, parachutes, the
	ignored obstacle both ways, the ignored collisions, other's physics, overlaps and crushing) stands for most of
	7B78D0's filters; here the rest the engine can tell: the ignore table (AI+1140), both aircraft (76CCC0: the cap
	only), the same HORDE, PATH_THROUGH_INFANTRY against infantry. Then 796AA0: obj crushes other (an enemy); HORDE
	among allies; other going for obj (its goal object), or both for one goal with obj within 20 of it; a dead AI; obj
	not moving (755BD0, taken as isMoving): nothing. Then 786210 (our check 3). An immobile other (a building) or one
	without an AI: FALSE (Generals' bounce). */
Bool onCollide( Object *obj, Object *other )
{
	AIUpdateInterface *ai = obj->getAI();
	AIUpdateInterface *aiOther = other->getAI();
	if (ai == nullptr || aiOther == nullptr || other->isKindOf( KINDOF_IMMOBILE ))
		return FALSE;
	RA3PushState &st = ai->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	// 7B78D0
	if (st.ignoring( (unsigned int)other->getID(), now ))
		return TRUE;
	if (obj->isKindOf( KINDOF_AIRCRAFT ) && other->isKindOf( KINDOF_AIRCRAFT ))
	{
		aircraft( obj, other );
		return TRUE;
	}
	if (extraKind( obj, ThingTemplate::RA3_KIND_HORDE ) && extraKind( other, ThingTemplate::RA3_KIND_HORDE ))
		return TRUE;
	if (extraKind( obj, ThingTemplate::RA3_KIND_PATH_THROUGH_INFANTRY ) && other->isKindOf( KINDOF_INFANTRY ))
		return TRUE;
	// 796AA0
	const Relationship rel = obj->getRelationship( other );
	if (rel == ENEMIES && obj->canCrushOrSquish( other, TEST_CRUSH_ONLY ))
		return TRUE;
	if (extraKind( obj, ThingTemplate::RA3_KIND_HORDE ) && rel == ALLIES)
		return TRUE;
	Object *otherGoal = aiOther->getGoalObject();
	if (otherGoal == obj)
		return TRUE;
	if (otherGoal != nullptr && otherGoal == ai->getGoalObject())
	{
		const Coord3D *a = obj->getPosition(), *b = otherGoal->getPosition();
		if ((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) < 400.0f)
			return TRUE;
	}
	if (ai->isAiInDeadState() || aiOther->isAiInDeadState())
		return TRUE;
	if (!ai->isMoving())
		return TRUE;	// (796AA0's branch for a standing obj answers 7B78D0, which drops the answer)
	const Int cls = classify( obj, other );
	if (cls == 0)
		return TRUE;
	// 786210
	if (extraKind( obj, ThingTemplate::RA3_KIND_MOVE_FOR_NOONE ) || st.gaveUp)
		return TRUE;
	if (st.blockCount > 2 * kFrames + 1)
	{
		// (6D8E40 = 15: more than 2n + 1 blocked) it gives up: the counts cleared, no pause, no cap, AI+0x1A9 set
		st.blockCount = 0;
		st.pauseFrames = 0;
		st.pausing = FALSE;
		setCap( obj, -1.0f );
		st.capReason = 0;
		st.gaveUp = TRUE;
		if (logsPair( obj, other ))
			say( obj, other, cls, "gave up" );
		return TRUE;
	}
	if (cls != 1 && other->isKindOf( KINDOF_INFANTRY ) && !obj->isKindOf( KINDOF_INFANTRY ))
	{
		// 76D230 (this = other's AI, the source obj): other's locomotor, obj's AI and locomotor, other's path
		if (aiOther->getCurLocomotor() != nullptr && ai->getCurLocomotor() != nullptr && aiOther->getPath() != nullptr)
		{
			const Coord3D *rp = other->getPosition(), *sp = obj->getPosition();
			const Vector3 x = obj->getTransformMatrix()->Get_X_Vector();
			const RA3PushVec rcvPos = { rp->x, rp->y, rp->z }, srcPos = { sp->x, sp->y, sp->z }, axis = { x.X, x.Y, x.Z };
			const Real rr = other->getGeometryInfo().getBoundingCircleRadius();
			const Real sr = obj->getGeometryInfo().getBoundingCircleRadius();
			const RA3PushVec w = RA3PushMath::disturbanceOf( rcvPos, rr, srcPos, axis, sr );
			RA3DisturbanceQueue &q = aiOther->getRA3Disturbances();
			q.add( w.x, w.y, (unsigned int)obj->getID() );
			if (logsPair( obj, other ))
				fprintf(stderr, "[push] f%u %u %s -> %u %s: class %d, apart %.3f of %.3f -> %.9g %.9g (%u queued)\n",
					now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)other->getID(),
					other->getTemplate()->getName().str(), cls, sqrt((double)((sp->x - rp->x) * (sp->x - rp->x) + (sp->y - rp->y) *
					(sp->y - rp->y) + (sp->z - rp->z) * (sp->z - rp->z))), rr + sr, w.x, w.y, (unsigned)q.count());
			return TRUE;
		}
	}
	const Bool otherBlocked = aiOther->getRA3PushState().blockCount > 0;
	// (the priorities: not known which field; taken as equal, 6EF7A0 (it beats me) as Generals' hasHigherPathPriority)
	const Bool iYield = aiOther->hasHigherPathPriority( ai );
	switch (cls)
	{
	case 1:	// it stands: unless my path ends within 10, a detour
		if (!nearPathEnd( obj ))
			detour( obj, other, cls, TRUE, TRUE );
		break;
	case 2:	// head-on: the lower (or the other already blocked) goes round; the higher waits
		if (iYield || otherBlocked)
			detour( obj, other, cls, FALSE, TRUE );
		else if (logsPair( obj, other ))
			say( obj, other, cls, "waits for it" );
		break;
	case 3:	// ahead of me, across: a pause of 15 frames (not when I ignore it)
		if (!st.ignoring( (unsigned int)other->getID(), now ))
		{
			pause( obj, kFrames );
			if (logsPair( obj, other ))
				say( obj, other, cls, "pause", (Real)kFrames );
		}
		break;
	case 4:	// ahead of me, going away: I follow it
		follow( obj, other, cls );
		break;
	case 6:	// beside me, across
		{
			// 6EF960: it is a source in my queue: nothing
			const RA3DisturbanceQueue &q = ai->getRA3Disturbances();
			Bool source = FALSE;
			for (size_t i = 0; i < q.count(); ++i)
				if (q.entry( i ).sourceID == (unsigned int)other->getID())
					source = TRUE;
			if (source)
				break;
		}
		if (!otherBlocked && iYield)
		{
			if (!st.ignoring( (unsigned int)other->getID(), now ))
			{
				pause( obj, kFrames );
				if (logsPair( obj, other ))
					say( obj, other, cls, "pause", (Real)kFrames );
			}
			break;
		}
		// (else as 5)
	case 5:	// beside me, toward me: if the way a footprint ahead is not clear, a detour
		if (!pointFree( obj, aheadPoint( obj ) ))
			detour( obj, other, cls, FALSE, FALSE );
		break;
	default:	// 7-10: beside me going away, behind me: nothing
		break;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool beforeStep( Object *obj, Bool *blocked )
{
	RA3PushState &st = obj->getAI()->getRA3PushState();
	st.blockCount = st.blockedMark ? st.blockCount + 1 : 0;
	st.blockedMark = FALSE;
	if (st.pausing)
	{
		// (who counts 73B040's frames down is not in the export: here, a frame each move update)
		if (st.pauseFrames > 0)
			--st.pauseFrames;
		if (st.pauseFrames > 0)
		{
			*blocked = st.blockCount > 0;
			return FALSE;
		}
		st.pausing = FALSE;
	}
	*blocked = st.blockCount > 0;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** The cap behind another (AI+0x1A8 = 2) lasts while it keeps bumping into the one it follows: released the frame after
	the last such collision. (An inference: the original marks the cap with AI+0x1A8 = 2, and what reads that mark is not
	in the export; kept until the move's end, a cap set while the other was still starting, 0.1, holds it at a crawl
	for good.) */
void releaseCap( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return;
	RA3PushState &st = ai->getRA3PushState();
	if (st.capReason == 2 && TheGameLogic->getFrame() > st.capFrame + 1)
	{
		setCap( obj, -1.0f );
		st.capReason = 0;
		if (logs( obj ))
			say( obj, nullptr, 4, "cap released" );
	}
}

//-------------------------------------------------------------------------------------------------
void onMoveStateExit( Object *obj )
{
	if (!active( obj ) || obj->getAI() == nullptr)
		return;
	setCap( obj, -1.0f );
	RA3PushState &st = obj->getAI()->getRA3PushState();
	st.gaveUp = FALSE;
	st.obstacle = 0;
	st.capReason = 0;
}

}
