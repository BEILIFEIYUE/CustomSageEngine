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
	7B78D0's filters; here the rest that the engine can tell: both aircraft (76CCC0: item 2), the same HORDE,
	PATH_THROUGH_INFANTRY against infantry. Then 796AA0: other's AI; obj crushes other (enemy); HORDE among allies;
	other going for obj (its goal object), or both for one goal with obj within 20 of it; a dead AI; obj not moving
	(755BD0, taken as isMoving): nothing. Then 786210: class 0 nothing; MOVE_FOR_NOONE nothing; [item 2: the block
	count]; class not 1, other infantry and obj not: other's AI 76D230(obj) -- other's locomotor, obj's, and other's
	path there -- and done. */
Bool onCollide( Object *obj, Object *other )
{
	AIUpdateInterface *ai = obj->getAI();
	AIUpdateInterface *aiOther = other->getAI();
	if (ai == nullptr || aiOther == nullptr)
		return FALSE;
	// 7B78D0
	if (obj->isKindOf( KINDOF_AIRCRAFT ) && other->isKindOf( KINDOF_AIRCRAFT ))
		return FALSE;	// (76CCC0: item 2)
	if (extraKind( obj, ThingTemplate::RA3_KIND_HORDE ) && extraKind( other, ThingTemplate::RA3_KIND_HORDE ))
		return FALSE;
	if (extraKind( obj, ThingTemplate::RA3_KIND_PATH_THROUGH_INFANTRY ) && other->isKindOf( KINDOF_INFANTRY ))
		return FALSE;
	// 796AA0
	const Relationship rel = obj->getRelationship( other );
	if (rel == ENEMIES && obj->canCrushOrSquish( other, TEST_CRUSH_ONLY ))
		return FALSE;
	if (extraKind( obj, ThingTemplate::RA3_KIND_HORDE ) && rel == ALLIES)
		return FALSE;
	Object *otherGoal = aiOther->getGoalObject();
	if (otherGoal == obj)
		return FALSE;
	if (otherGoal != nullptr && otherGoal == ai->getGoalObject())
	{
		const Coord3D *a = obj->getPosition(), *b = otherGoal->getPosition();
		if ((a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y) < 400.0f)
			return FALSE;
	}
	if (ai->isAiInDeadState() || aiOther->isAiInDeadState())
		return FALSE;
	if (!ai->isMoving())
		return FALSE;	// (796AA0's branch for a standing obj answers 7B78D0, which drops the answer)
	const Int cls = classify( obj, other );
	if (cls == 0)
		return FALSE;
	// 786210
	if (extraKind( obj, ThingTemplate::RA3_KIND_MOVE_FOR_NOONE ))
		return FALSE;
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
			if (logs( obj ) || logs( other ))
				fprintf(stderr, "[push] f%u %u %s -> %u %s: class %d, apart %.3f of %.3f -> %.9g %.9g (%u queued)\n",
					TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)other->getID(),
					other->getTemplate()->getName().str(), cls, sqrt((double)((sp->x - rp->x) * (sp->x - rp->x) + (sp->y - rp->y) *
					(sp->y - rp->y) + (sp->z - rp->z) * (sp->z - rp->z))), rr + sr, w.x, w.y, (unsigned)q.count());
			return TRUE;
		}
	}
	return FALSE;	// (item 2: the rest of 786210)
}

}
