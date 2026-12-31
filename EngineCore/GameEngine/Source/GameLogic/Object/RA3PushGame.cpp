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

// RA3PushGame.cpp -- CustomSageEngine (rules 4, M3): Red Alert 3's pushing in the engine. See GameLogic/RA3PushGame.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3PushGame.h"
#include "Common/CustomSageRules.h"
#include "Common/SageGame.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3StateMachine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3Push.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/RA3Mover.h"
#include "GameLogic/RA3PartitionManager.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <map>

namespace
{

/// (M3 commit C) a test switch: envOn( CSE_LOGIC_ENV("CSE_RA3_..._OLD") ), =1 (net0: read in each game, off in a
/// network game: Common/LogicSwitch.h)
Bool envOn( const char *v )
{
	return v != nullptr && v[0] == '1';
}

/// Red Alert 3's own way, unless its switch is 1. Not Command & Conquer 3's nor Kane's Wrath's: their code is not read for it
Bool ra3Way( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !envOn( old );
}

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
Bool extraKind( const Object *obj, RA3GameObjectTemplate::RA3KindOfExtra k )
{
	return RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( k );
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
	if (ai == nullptr || !ai->hasCurLocomotor())
		return 0.0f;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	const RA3Mover *m = ra3Ai != nullptr ? ra3Ai->getRA3Mover() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m != nullptr && (RA3Mover::keepsSpeed() ||	// (whatever it did last: SPEED_KEPT)
			m->steppedBefore( now ) || m->steppedBefore( now + 1 ) ||	// (it stepped this frame or the last)
			m->pausedOn( now ) || m->pausedBefore( now )))	// (or paused: 7DCFD0)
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
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	if (loco == nullptr)
		return 0.0f;
	// (75C8C0, E1) as it is now: its share in reverse (+208), no more than its target's (status 115), its part in a ring.
	// CSE_RA3_PUSH_SPEED_NOW_OLD=1: none of the three
	return ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_SPEED_NOW_OLD") ) ? loco->ra3TopSpeedNow( obj ) : loco->getRA3TopSpeed( obj->getBodyModule()->getDamageState() );
}
Real effectiveTopSpeed( const Object *obj )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	if (loco == nullptr)
		return 0.0f;
	Real s = topSpeed( obj );
	const Real cap = loco->getRA3SpeedCap();
	if (cap != -1.0f && cap < s)
		s = cap;
	return s;
}

/// 6FAA50 on obj's locomotor
void setCap( Object *obj, Real v )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	RA3Locomotor *loco = ai ? ai->getRA3CurLocomotor() : nullptr;
	if (loco != nullptr)
		loco->setRA3SpeedCap( RA3PushMath::speedCap( v ) );
}

/// 73B040: a pause of so many frames: the object's status 53 PAUSING, AI+0x1A4 the frames and AI+0x43A (the blocked
/// mark, AI+1082: one byte), each call anew (round 17 fresh check, E2 73B040). The AI's update counts it down and ends it
/// early when the way a footprint ahead is free (RA3Push::aiUpdate, 7D9F10). (M3 commit D, round 20 A item 10: checked)
/// every call renews the frames in full, so every class-3 contact does (73B040, rescue_786210.c 73-80: unless 6F04D0)
void pause( Object *obj, Int frames )
{
	RA3PushState &st = RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3PushState();
	st.pausing = TRUE;
	st.pauseFrames = frames;
	st.blockedMark = TRUE;
	// (M3 commit C; round 19 A correction 4: 73B040, headon.c 2210-2214, E1) and AI+0x190 1 when it is 0: the others see
	// it blocked at once (786210's v24, 6FB3D0). CSE_RA3_BLOCKMARK_OLD=1: the mark only (the count from its next step)
	const Bool markOld = envOn( CSE_LOGIC_ENV("CSE_RA3_BLOCKMARK_OLD") );
	if (!markOld && st.blockCount == 0)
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
	RA3PushState &st = RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3PushState();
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

/// Cell_squareQueryStep (69D240; with a path, its unit query: E2, its machine code read, 2026-11-04) as the
/// engine can: obj's footprint at p (the grid's cells of its width, laid as Pathfinder::updatePos lays a unit's) holds
/// no other unit (a cell's posUnit: units in the air are not on the grid). skipIgnored: the units of obj's ignore table
/// (AI+1140) do not count (the pause's early end and the cap's release; not in 76F200: round 18, E1). Before: no other
/// ground unit's circle over obj's circle at p. (M3 commit C) Nor the unit AI+0x180 names (RA3PushState::queryExcept: 6F0360,
/// 690680's two `id != a8`, headon.c 4056; round 19 A correction 1, E1); its fallback AI+0x184 is not mapped
Bool pointFree( const Object *obj, const Coord3D &p, Bool skipIgnored = FALSE )
{
	RA3Pathfinder *pf = RA3Pathfinder::get();
	const RA3PushState &st = RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	Int radius = 0;
	Bool center = FALSE;
	pf->radiusAndCenterOf( obj, radius, center );
	const Int above = center ? radius + 1 : radius;
	ICoord2D c;
	if (center)
	{
		c.x = REAL_TO_INT_FLOOR( p.x / PATHFIND_CELL_SIZE_F );
		c.y = REAL_TO_INT_FLOOR( p.y / PATHFIND_CELL_SIZE_F );
	}
	else
	{
		c.x = REAL_TO_INT_FLOOR( 0.5f + p.x / PATHFIND_CELL_SIZE_F );
		c.y = REAL_TO_INT_FLOOR( 0.5f + p.y / PATHFIND_CELL_SIZE_F );
	}
	for (Int i = c.x - radius; i < c.x + above; ++i)
	{
		for (Int j = c.y - radius; j < c.y + above; ++j)
		{
			const PathfindCell *cell = pf->getCell( obj->getLayer(), i, j );
			if (cell == nullptr)
				return FALSE;
			const ObjectID u = cell->getPosUnit();
			if (u != INVALID_ID && u != obj->getID() && !(skipIgnored && st.ignoring( (unsigned int)u, now )) &&
				!(st.queryExcept != 0 && (unsigned int)u == st.queryExcept))
			{
				if (RA3Pathfinder::ra3Rules4Game() &&
					!envOn( CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_PATH_OLD") ) &&
					!envOn( CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") ))
					if (const Object *uo = TheGameLogic->findObjectByID( u ))
					{
						const Bool mySub = RA3WeaponStatuses::isOn( obj, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( obj, "SURFACED" );
						const Bool hisSub = RA3WeaponStatuses::isOn( uo, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( uo, "SURFACED" );
						if (mySub != hisSub)
							continue;
					}
				return FALSE;
			}
		}
	}
	return TRUE;
}

/// 688230: the original's path width in its cells (20 each): the diameter (above 20 and below 40: 40) x 0.05 + 0.3,
/// truncated; at least 1
Int originalWidthCells( const Object *obj )
{
	float d = obj->getGeometryInfo().getBoundingCircleRadius() * 2.0f;
	if (d > 20.0f && d < 40.0f)
		d = 40.0f;
	const Int cells = (Int)(d * 0.050000001f + 0.30000001f);
	return cells == 0 ? 1 : cells;
}

/// 6EF670 (E2, its machine code read, 2026-11-04): the point 688230's cells x 10 (BE66D4 in the original's .rdata: 20 for a Hammer, 10 for a Conscript)
/// ahead on its path (691A70), or along its facing when it has no mover path. (Before: the engine's width x 10, 50)
Coord3D aheadPoint( const Object *obj )
{
	const Real d = (Real)originalWidthCells( obj ) * 10.0f;
	const AIUpdateInterface *ai = obj->getAI();
	RA3Mover *m = ai ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
	Coord3D out = *obj->getPosition();
	if (m != nullptr && m->getPath().head() >= 0)
	{
		RA3MoverGameEnv env;
		const RA3PathSample s = m->getPath().sampleAhead( d, env );
		out.x = s.pos.x;
		out.y = s.pos.y;
		if (ra3Way( CSE_LOGIC_ENV("CSE_RA3_AHEAD_Z_OLD") ))	// (691A70: all three; 85F8C0 takes the layer by it) =1: its own height
			out.z = s.pos.z;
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

/// a leg of the detour (detourPath): every 5 along it obj's centre and the two edges of its width on ground it can go
/// on (Pathfinder::validMovementPosition), its centre never inside the other's circle
Bool legClear( const Object *obj, const Coord3D &a, const Coord3D &b, const Coord3D &o, Real otherRadius )
{
	const AIUpdateInterface *ai = obj->getAI();
	const Real r = obj->getGeometryInfo().getBoundingCircleRadius();
	const Real dx = b.x - a.x, dy = b.y - a.y;
	const Real len = (Real)sqrt((double)(dx * dx + dy * dy));
	const Int steps = 1 + (Int)(len / 5.0f);
	const Real half = r > 1.0f ? r - 1.0f : 0.0f;
	const Real ex = len > 0.0f ? -dy / len * half : 0.0f, ey = len > 0.0f ? dx / len * half : 0.0f;
	const Bool crusher = obj->getCrusherLevel() > 0;
	for (Int i = 0; i <= steps; ++i)
	{
		const Real t = (Real)i / (Real)steps;
		Coord3D p = a;
		p.x += dx * t;
		p.y += dy * t;
		if ((p.x - o.x) * (p.x - o.x) + (p.y - o.y) * (p.y - o.y) < otherRadius * otherRadius)
			return FALSE;
		for (Int k = -1; k <= 1; ++k)
		{
			Coord3D q = p;
			q.x += ex * (Real)k;
			q.y += ey * (Real)k;
			if (!TheAI->pathfinder()->validMovementPosition( crusher, obj->getLayer(), ai->getPathfindLocoProps(), &q ))
				return FALSE;
		}
	}
	return TRUE;
}

/** 6B4E90 (76F200's search) as the engine can: a way to the free point round the other, near it. One point beside the
	other (its circle and obj's half a cell apart; first on the side the other is less over), free of ground units
	(pointFree), both legs clear (legClear). The original's search (its range, its cells) is not in the export (round 18,
	18.1.2): here that one point either side and nothing farther (round a wall's end is no detour). Found: obj's path
	through it to the free point and on along its old path (from the node after the old path's segment nearest the free
	point); else null */
Path *detourPath( Object *obj, const Object *other, const Coord3D &to )
{
	AIUpdateInterface *ai = obj->getAI();
	Path *old = ai->getPath();
	if (old == nullptr || old->getFirstNode() == nullptr)
		return nullptr;
	const Coord3D s = *obj->getPosition();
	const Coord3D o = *other->getPosition();
	const Real rs = obj->getGeometryInfo().getBoundingCircleRadius();
	const Real ro = other->getGeometryInfo().getBoundingCircleRadius();
	Real ux = to.x - s.x, uy = to.y - s.y;
	const Real len = (Real)sqrt((double)(ux * ux + uy * uy));
	if (len < 1.0f)
		return nullptr;
	ux /= len;
	uy /= len;
	const Real nx = -uy, ny = ux;
	const Real along = (o.x - s.x) * ux + (o.y - s.y) * uy;
	const Real across = (o.x - s.x) * nx + (o.y - s.y) * ny;
	const Real apart = rs + ro + PATHFIND_CELL_SIZE_F * 0.5f;
	Real side[2] = { across - apart, across + apart };
	if (fabs(side[1]) < fabs(side[0]))
	{
		const Real t = side[0];
		side[0] = side[1];
		side[1] = t;
	}
	for (Int i = 0; i < 2; ++i)
	{
		Coord3D w = s;
		w.x += ux * along + nx * side[i];
		w.y += uy * along + ny * side[i];
		w.z = TheTerrainLogic->getGroundHeight( w.x, w.y );
		if (!pointFree( obj, w ) || !legClear( obj, s, w, o, ro ) || !legClear( obj, w, to, o, ro ))
			continue;
		PathNode *after = nullptr;
		Real best = 1.0e30f;
		for (PathNode *n = old->getFirstNode(); n != nullptr && n->getNext() != nullptr; n = n->getNext())
		{
			const Coord3D *a = n->getPosition(), *b = n->getNext()->getPosition();
			const Real sx = b->x - a->x, sy = b->y - a->y, l2 = sx * sx + sy * sy;
			Real t = l2 > 0.0f ? ((to.x - a->x) * sx + (to.y - a->y) * sy) / l2 : 0.0f;
			t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
			const Real qx = a->x + sx * t - to.x, qy = a->y + sy * t - to.y;
			if (qx * qx + qy * qy < best)
			{
				best = qx * qx + qy * qy;
				after = n->getNext();
			}
		}
		Path *way = Path::create();
		way->markOptimized();	// (first: appendNode links each node as the path to follow, Path::computePointOnPath)
		Coord3D p = to;
		p.z = TheTerrainLogic->getGroundHeight( p.x, p.y );
		way->appendNode( &s, obj->getLayer() );
		way->appendNode( &w, obj->getLayer() );
		way->appendNode( &p, obj->getLayer() );
		for (PathNode *n = after; n != nullptr; n = n->getNext())
		{
			const Coord3D *q = n->getPosition();
			if (n == after && (q->x - p.x) * (q->x - p.x) + (q->y - p.y) * (q->y - p.y) < 1.0f)
				continue;
			way->appendNode( q, n->getLayer() );
		}
		return way;
	}
	return nullptr;
}

/// (IDA round 28 A 6.6, e4_r28) where each unit stood as its AI update began (aiUpdateBefore): the start of this frame's
/// step for the contact bound (RA3Push::contactBound): with CSE_RA3_PART_CONTACT_OLD=1 and in Command & Conquer 3 alone. Not saved; entries of another frame are taken as "not moved by its AI this frame"
struct PrePos { UnsignedInt frame; Real x, y; };
std::map<ObjectID, PrePos> s_prePos;

/// (IDA round 28 A section 6, e4_r28) rules 4 (RA3Pathfinder::ra3E1R4) for a unit on Red Alert 3's 20-unit cells (ra3Grid20On),
/// or whatever it is on: 69D240 is all there is (CSE_RA3_STAND_TEST_OLD=1: the cells of the ground, and those that cannot fly, as before)
Bool onGrid20R4( Object *obj )
{
	AIUpdateInterface *ai = obj->getAI();
	if (ra3Way( CSE_LOGIC_ENV("CSE_RA3_STAND_TEST_OLD") ))
		return ai != nullptr && RA3Pathfinder::ra3E1R4( obj );
	return ai != nullptr && RA3Pathfinder::ra3E1R4( obj ) && RA3Pathfinder::get()->ra3Grid20On( obj, ai->getLocomotorSetValidSurfaces() );
}

/// the way round searched for as the original does (RA3Pathfinder::ra3DetourPath). CSE_RA3_DETOUR_SEARCH_OLD=1: ra3Detour76F, as before
Bool detourSearchOn()
{
	return ra3Way( CSE_LOGIC_ENV("CSE_RA3_DETOUR_SEARCH_OLD") );
}

/// (IDA round 28 A 6.1) 76F200 as round 28 reads it (repath76F) under onGrid20R4; CSE_RA3_DETOUR76F_OLD=1: repath's
/// own (a free point before the last segment, detourPath's one point beside the other, the stalled-on ignore), as before
Bool detour76FOn( Object *obj )
{
	const Bool old = envOn( CSE_LOGIC_ENV("CSE_RA3_DETOUR76F_OLD") );
	if (detourSearchOn())
		return !old && RA3Pathfinder::ra3E1R4( obj );
	return !old && obj->getLayer() == LAYER_GROUND && onGrid20R4( obj );
}

/// the contacts are told before the frame's updates (999000, then the phases: RA3GameLogic::runFrame's contactsFirst)
Bool contactsBeforeUpdates()
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !envOn( CSE_LOGIC_ENV("CSE_RA3_FRAME_CONTACTS_OLD") ) &&
		RA3PartitionManager::hasOwnContacts();
}

/// (IDA round 28 A 6.2; E1: 76F100, r27 gp27.c 12934; 7560C0, gs27.c 27087) the avoid record of a detour round other (AI+1140:
/// our ignore table, flagged): {its x, y, ID, 2 x 15 = 30 AI updates, 1}, pushed without taking out an older one of its ID;
/// 7560C0 drops it at the 30th AI update, the first of them this very frame's, which comes after the contacts: until = now + 30, as
/// aiUpdateBefore culls it once now + 1 >= until. CSE_RA3_AVOID_COUNT_OLD=1, or the contacts at the frame's end: now + 31. Under onGrid20R4;
/// CSE_RA3_AVOIDREC_OLD=1 (or else): addIgnore's, until now + 30 and one entry an ID, as before
void addAvoid( Object *obj, RA3PushState &st, const Object *other, UnsignedInt now )
{
	const Bool old = envOn( CSE_LOGIC_ENV("CSE_RA3_AVOIDREC_OLD") );
	if (old || !onGrid20R4( obj ))
	{
		st.addIgnore( (unsigned int)other->getID(), now + 2 * kFrames, now, TRUE, other->getPosition()->x, other->getPosition()->y );
		return;
	}
	for (size_t i = 0; i < st.ignore.size();)
	{
		if (st.ignore[i].until <= now)
			st.ignore.erase( st.ignore.begin() + i );
		else
			++i;
	}
	const Bool thisFrameCounts = ra3Way( CSE_LOGIC_ENV("CSE_RA3_AVOID_COUNT_OLD") ) && contactsBeforeUpdates();
	RA3PushState::Ignore e = { (unsigned int)other->getID(), now + 2 * kFrames + (thisFrameCounts ? 0 : 1), true, other->getPosition()->x,
		other->getPosition()->y };
	st.ignore.push_back( e );
}

/// (7D9F10: 7DA19C-7DA1DF, E1) a pause's early end: the point a footprint ahead (6EF670: aheadPoint) where 69D240 lets it stand, the units of
/// its avoid records left out (a3 = 1), 690680's moving ones by when they get there too (ra3CanStandAt)
/// (the push package P-C, 6.4; the coordinator 11-18; t20p1_decode_p2 5, E3: P1's 8 pauses end 7 times early, once run out,
/// each by whether the point 20 ahead's 2 x 2 box meets the other's claim, 110 / 110; a frame entered pausing does not move
/// even when it ends early: ours counts down after the move, aiUpdateAfter) ON by default under onGrid20R4, in one commit with
/// POSCLAIM / CLAIM_OBST; CSE_RA3_PAUSE_EARLYEND_OLD=1: pointFree, as before (CSE_RA3_PAUSE_EARLYEND=1 still turns it on)
Bool aheadFree( Object *obj )
{
	const Bool on = !envOn( CSE_LOGIC_ENV("CSE_RA3_PAUSE_EARLYEND_OLD") ) || envOn( CSE_LOGIC_ENV("CSE_RA3_PAUSE_EARLYEND") );
	if (on && onGrid20R4( obj ))
		return RA3Pathfinder::get()->ra3CanStandAt( obj, aheadPoint( obj ), TRUE );
	return pointFree( obj, aheadPoint( obj ), TRUE );
}

/** (IDA round 28 A 6.1; E1: 76F200, r27 gp27.c 12383-12550; e4_r28) after the latch (AI+0x1A9: gaveUp) and the 15-frame
	throttle (AI+416: lastRepathFrame), both repath's as before: no path -> 2 (no status 201, the throttle not written);
	along its path from the cursor (691A70: the mover's sampleAhead) at 40, 60, 80 ... the first point it may stand on
	(69D240 with 0: RA3Pathfinder::ra3CanStandAt), or past the path's end its end, not tested; no node -> 1. Then the way round
	to that point (6B4E90 type 10, 69E810, 6B0AE0: RA3Pathfinder::ra3DetourPath): found -> the avoid
	record (76F100: addAvoid), the path handed over (its curve made anew, 6AD3A0, and the scan, 70CD00: ra3SetDetourPath),
	the blocked count and mark cleared, the throttle written, 4; none -> status 201 (its path made again), the throttle
	written, 2 (nobody is ignored for it: round 20 A 20.1.3; r28 A 6.8).
	3 (the frame's budget refusing the search) never */
Int repath76F( Object *obj, Object *other, AIUpdateInterface *ai, RA3PushState &st, UnsignedInt now )
{
	RA3Pathfinder *pf = RA3Pathfinder::get();
	if (ai->getPath() == nullptr)
	{
		st.obstacle = 0;
		if (RA3Push::logs( obj ))
			say( obj, other, -1, "76F200: no path, result", 2.0f );
		return 2;
	}
	RA3Mover *m = RA3AIUpdateInterface::fromAI(ai)->getRA3Mover();
	Bool haveNode = FALSE, pastEnd = FALSE;
	Real dAt = 0.0f;
	Coord3D to = *obj->getPosition();
	if (m != nullptr && m->getPath().head() >= 0)
	{
		RA3MoverGameEnv env;
		for (Real d = 40.0f; d < 100000.0f; d += 20.0f)
		{
			const RA3PathSample s = m->getPath().sampleAhead( d, env );
			if (s.node < 0)
				break;
			haveNode = TRUE;
			dAt = d;
			to.x = s.pos.x;
			to.y = s.pos.y;
			to.z = detourSearchOn() ? s.pos.z : TheTerrainLogic->getGroundHeight( to.x, to.y );	// (85F8C0 takes its layer by it)
			if (m->getPath().node( s.node ).next < 0)
			{
				pastEnd = TRUE;
				break;
			}
			if (pf->ra3CanStandAt( obj, to, FALSE ))
				break;
		}
	}
	if (!haveNode)
	{
		st.obstacle = 0;
		return 1;
	}
	if (RA3Push::logs( obj ))
		fprintf(stderr, "[push] f%u %u %s vs %u %s: 76F200 point %.1f %.1f (%s %.0f)\n", now, (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), (unsigned)other->getID(), other->getTemplate()->getName().str(), to.x, to.y,
			pastEnd ? "past the end, at" : "may stand, at", dAt);
	Path *way = nullptr;
	if (detourSearchOn())
	{
		// 6F0360: the one it bumped into while classes 5 and 6 ask (70CA90), else the one it ignores
		const ObjectID ignore = st.queryExcept != 0 ? (ObjectID)st.queryExcept : ai->getIgnoredObstacleID();
		RA3Pathfinder::DetourAnswer answer;
		way = pf->ra3DetourPath( obj, to, ignore, answer );
		if (answer == RA3Pathfinder::DETOUR_NOT_NOW)	// (6B3C90) this frame's searches are over: nothing is noted, the next contact asks again
		{
			st.obstacle = 0;
			return 3;
		}
		if (answer == RA3Pathfinder::DETOUR_PATH_KEPT)	// (69E810) it is on its path's last node: no way is put in, the rest as with one
		{
			st.obstacle = 0;
			st.lastRepathFrame = now;
			addAvoid( obj, st, other, now );
			st.blockCount = 0;
			st.blockedMark = FALSE;
			// (70CD00) those in the way of that path are asked again. CSE_RA3_DETOUR_LASTNODE_OLD=1: not, as before
			if (RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_DETOUR_LASTNODE_OLD") ) && !obj->isKindOf( KINDOF_NO_COLLIDE ))
				pf->moveAllies( obj, ai->getPath() );
			return 4;
		}
	}
	else
		way = pf->ra3Detour76F( obj, to );
	st.obstacle = 0;
	st.lastRepathFrame = now;
	if (way == nullptr)
	{
		st.rebuildPath = TRUE;
		if (RA3Push::logs( obj ))
			say( obj, other, -1, "76F200: no way round: status 201, its path made again" );
		return 2;
	}
	addAvoid( obj, st, other, now );
	RA3AIUpdateInterface::fromAI(ai)->ra3SetDetourPath( way );
	st.blockCount = 0;
	st.blockedMark = FALSE;
	return 4;
}

/** 76F200 (round 17 fresh check, E1 fsm_frame.c 3997-4119): a detour round the other (AI+0x470). 0: no obstacle; 5:
	tried already (AI+0x1A9) or within 15 frames of the last; else AI+0x1A9 is set and it looks along its path from 40
	on, every 20, for a free point before the last segment: none, 1. Else a way to it round the other (6B4E90,
	detourPath). Found: spliced in, its curve made anew (6AD3A0: RA3AIUpdateInterface::ra3SetDetourPath), the other ignored
	for 2 seconds, the blocked count and mark cleared, 4. None: 2 and the object's status 201 (803CB0's 37 / 86 go back
	to 83: its path made again, RA3PushState::rebuildPath), no ignore. (3, the search's own wait, is not here.) Before,
	always taken as found (Generals' blocked-and-stuck path round units); test12 H (E3): in a one-tank gap both Hammers
	stand 13-15 frames, then (0x1A9 set: no more responses) drive through each other */
Int repath( Object *obj, Object *other )
{
	AIUpdateInterface *ai = obj->getAI();
	RA3PushState &st = RA3AIUpdateInterface::fromAI(ai)->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	st.obstacle = (unsigned int)other->getID();
	if (st.gaveUp)
		return 5;
	if (now - st.lastRepathFrame < (UnsignedInt)kFrames)
		return 5;
	st.gaveUp = TRUE;
	// CustomSageEngine (IDA round 28 A 6.1, e4_r28) rules 4 on Red Alert 3's cells: 76F200 as round 28 reads it (repath76F);
	// CSE_RA3_DETOUR76F_OLD=1 and rules 3: ours below
	if (detour76FOn( obj ))
		return repath76F( obj, other, ai, st, now );
	RA3Mover *m = RA3AIUpdateInterface::fromAI(ai)->getRA3Mover();
	Bool found = FALSE;
	Coord3D to = *obj->getPosition();
	if (m != nullptr && m->getPath().head() >= 0)
	{
		RA3MoverGameEnv env;
		for (Real d = 40.0f; d < 100000.0f; d += 20.0f)
		{
			const RA3PathSample s = m->getPath().sampleAhead( d, env );
			if (s.node < 0 || m->getPath().node( s.node ).next < 0)
				break;    // (the last segment)
			Coord3D p = *obj->getPosition();
			p.x = s.pos.x;
			p.y = s.pos.y;
			if (pointFree( obj, p ))
			{
				to = p;
				found = TRUE;
				break;
			}
		}
	}
	if (!found)
	{
		st.obstacle = 0;
		return 1;
	}
	Path *way = detourPath( obj, other, to );
	st.obstacle = 0;
	st.lastRepathFrame = now;
	if (way == nullptr)
	{
		st.rebuildPath = TRUE;
		// Ours (E3, test12 H), nothing of the original's (round 20 A 20.1.3): when this pause ends the other is ignored 2 s. Off in a rules-4 game
		if (RA3Push::logs( obj ))
			say( obj, other, -1, "no way round: status 201, its path made again" );
		// (the push package P-C; t20p1_decode_p3 6-4, E3: after a pause the contacts go on as before, no ignore) rules 4: off
		// unless CSE_RA3_STALL_IGNORE_OLD=1; CSE_RA3_STALL_IGNORE_OFF=1 still turns it off (rules 3: as before)
		const Bool stallOff = (CSE_LOGIC_ENV("CSE_RA3_STALL_IGNORE_OFF") && CSE_LOGIC_ENV("CSE_RA3_STALL_IGNORE_OFF")[0] == '1')
			|| (RA3Pathfinder::ra3Rules4Game() && !envOn( CSE_LOGIC_ENV("CSE_RA3_STALL_IGNORE_OLD") ));
		if (!stallOff)
			st.stalledOn = (unsigned int)other->getID();
		return 2;
	}
	RA3AIUpdateInterface::fromAI(ai)->ra3SetDetourPath( way );
	addAvoid( obj, st, other, now );	// (r28 A 6.2; CSE_RA3_AVOIDREC_OLD=1: addIgnore's, as before)
	st.blockCount = 0;
	st.blockedMark = FALSE;
	return 4;
}

/// 786210's detour step (classes 1, 2, 5 and 6): 76F200, then 73B0A0 unless it spliced one in (keep: its answer kept,
/// class 1 only; classes 5 and 6: not while any flagged entry of its ignore table runs, 6F04D0); a result 1 the answer
/// was not 1 to adds 2n + 1 to the blocked count
void detour( Object *obj, Object *other, Int cls, Bool keep, Bool reactIfIgnored )
{
	RA3PushState &st = RA3AIUpdateInterface::fromAI(obj->getAI())->getRA3PushState();
	const Int r = repath( obj, other );
	Int v = 0;
	if (r != 4 && (reactIfIgnored || !st.ignoringAny( TheGameLogic->getFrame() )))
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
	// (AI+428, E1) not one that circles round a place with others; whom it was selected with is not asked. CSE_RA3_AIRCAP_RING_OLD=1: not one of a
	// group of more than one, as before
	if (ra3Way( CSE_LOGIC_ENV("CSE_RA3_AIRCAP_RING_OLD") ))
	{
		const RA3Locomotor *mine = RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor(), *his = RA3AIUpdateInterface::fromAI(aiOther)->getRA3CurLocomotor();
		if ((mine != nullptr && mine->ra3CirclesWithOthers()) || (his != nullptr && his->ra3CirclesWithOthers()))
			return;
	}
	else
	{
		AIGroup *g = ai->getGroup(), *go = aiOther->getGroup();
		if ((g != nullptr && g->getCount() > 1) || (go != nullptr && go->getCount() > 1))
			return;
	}
	if (!RA3Push::stillMoving( obj ) || !RA3Push::stillMoving( other ))	// (M3 commit D: 755BD0)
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
		RA3AIUpdateInterface::fromAI(ai)->getRA3PushState().capReason = 2;
		if (logsPair( obj, other ))
			say( obj, other, -1, "aircraft cap", otherSpeed * 0.80000001f );
	}
}

/// 786210 class 4: following it
void follow( Object *obj, Object *other, Int cls )
{
	AIUpdateInterface *ai = obj->getAI(), *aiOther = other->getAI();
	// 6FB3D0: it is IMMOBILE or PAUSING, or blocked: a pause of 15 x 0.5 frames
	if (RA3AIUpdateInterface::fromAI(aiOther)->getRA3PushState().pausing || RA3AIUpdateInterface::fromAI(aiOther)->getRA3PushState().blockCount > 0 || other->testStatus( OBJECT_STATUS_IMMOBILE ))
	{
		pause( obj, (Int)(15.0f * 0.5f) );
		if (logsPair( obj, other ))
			say( obj, other, cls, "pause", 7.0f );
		return;
	}
	const Real mine = topSpeed( obj ), his = effectiveTopSpeed( other ), cur = currentSpeed( other );
	const Real cap = mine > his ? cur : cur * 0.89999998f;	// (BE6B84)
	setCap( obj, cap );
	RA3AIUpdateInterface::fromAI(ai)->getRA3PushState().capReason = 2;
	if (logsPair( obj, other ))
		say( obj, other, cls, "cap", RA3PushMath::speedCap( cap ) );
}

/// (M3 commit C) 694AA0 (headon.c 3769-3816, E1; the mapping ours): x stands on y's goal. The original: x's pathfinding
/// record (Object+268: +4 / +8 its cell, -666666 none) set, x within (its cells + 2) x 20 of y's goal point (6DD2D0),
/// then its footprint walked at its cell (by its 20-cells, its angle +12 and layer +16; 693000) with a visitor (68C060,
/// not read) taken as "this is y's goal cell". Ours: y's goal cell (AIUpdateInterface::getPathfindGoalCell, as
/// Pathfinder::updateGoal sets it) inside x's footprint at its cell (getCurPathfindCell, the grid's radius, as
/// Pathfinder::updatePos lays it); the distance test holds then already (not done)
Bool onGoalOf( const Object *x, const Object *y )
{
	// (e9_stand; IDA round 30 B 30.3.3, E1 + E2) rules 4: 694AA0 on Red Alert 3's cells (RA3Pathfinder::ra3OnGoalOf: x's position
	// claim, the distance gate, its footprint, y's goal claim by x's layer). CSE_RA3_CANSTAND_OLD=1: as below, as before
	if (!RA3Pathfinder::ra3CanStandOld() && RA3Pathfinder::ra3E1R4( x ))
		return RA3Pathfinder::get()->ra3OnGoalOf( x, y );
	const AIUpdateInterface *ax = x->getAI(), *ay = y->getAI();
	if (ax == nullptr || ay == nullptr)
		return FALSE;
	const ICoord2D c = *ax->getCurPathfindCell(), g = *ay->getPathfindGoalCell();
	if (c.x < 0 || c.y < 0 || g.x < 0 || g.y < 0)
		return FALSE;
	Int radius = 0;
	Bool center = FALSE;
	TheAI->pathfinder()->radiusAndCenterOf( x, radius, center );
	const Int above = center ? radius + 1 : radius;
	return g.x >= c.x - radius && g.x < c.x + above && g.y >= c.y - radius && g.y < c.y + above;
}

/// (M3 commit C) 68C030 (headon.c 3818-3827, E1): x at its goal cell (its record's +32 / +36 the same as +4 / +8, set)
Bool atGoalCell( const Object *x )
{
	const AIUpdateInterface *ax = x->getAI();
	if (ax == nullptr)
		return FALSE;
	if (RA3Pathfinder::get()->claimsOn())
		return RA3PathGrid::standsOnGoalCell( x );
	const ICoord2D *c = ax->getCurPathfindCell(), *g = ax->getPathfindGoalCell();
	return c->x >= 0 && g->x >= 0 && c->x == g->x && c->y == g->y;
}

#include "RA3PushGameOld.inl"	// (a switch's old way)

/// (M3 commit D; IDA round 20 A, 20.2.3, E1 + E2: 796AA0 prio20.c 1094-1100, the parser 4B0350 at 4B1AEC) a6 / a7 are
/// the template's PathPriority (+0x12C: priorityValue; the XSD's default 25, BaseVehicle 30), plus 100 with the status 149
/// IS_MOVING_TO_RALLY_POINT (Object+144 0x200000; set as it leaves its factory); the larger goes on (a dozer has no rank of
/// its own: the kinds refuted). CSE_RA3_PATHPRIO_OLD=1: the kinds, as before
Int priorityValue( const Object *obj )
{
	static const Int rally = RA3WeaponStatuses::statusIndex( "IS_MOVING_TO_RALLY_POINT" );
	Int v = RA3GameObjectTemplate::of(obj->getTemplate()).getPathPriority();
	if (rally >= 0 && RA3WeaponStatuses::isOn( obj, rally ))
		v += 100;
	return v;
}
/// 796AA0, 786210 (E1): mine against its, the larger goes on; a tie is 6EF7A0's
Int priorityOrder( const Object *me, const Object *other )
{
	if (envOn( CSE_LOGIC_ENV("CSE_RA3_PRIO_KINDS_OFF") ))
		return 0;
	if (envOn( CSE_LOGIC_ENV("CSE_RA3_PATHPRIO_OLD") ))
		return ra3OldPriorityOrder( me, other );
	return priorityValue( me ) - priorityValue( other );
}

/// (e9_stand; IDA round 29 B 29.2.2 (4), E1) 716850: I am in 205 UNDER_RUSH_ATTACK and other may give way: not IMMOBILE (the
/// kind, and the status as ra3CellUnitRule's rushPass has it), not disabled at all, not using an ability (73), not
/// MOVE_FOR_NOONE, and a friend (6FB8D0 == 2)
Bool rushPass76( const Object *obj, const Object *other )
{
	static const Int s_rush = RA3WeaponStatuses::statusIndex( "UNDER_RUSH_ATTACK" );
	static const Int s_immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	if (!(s_rush >= 0 && RA3WeaponStatuses::isOn( obj, s_rush )))
		return FALSE;
	return !other->isKindOf( KINDOF_IMMOBILE ) && !(s_immobile >= 0 && RA3WeaponStatuses::isOn( other, s_immobile ))
		&& !other->isDisabled() && !other->testStatus( OBJECT_STATUS_IS_USING_ABILITY )
		&& !RA3GameObjectTemplate::of(other->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_MOVE_FOR_NOONE ) && obj->getRelationship( other ) == ALLIES;
}

/** (M3 commit C) 6EF7A0 (this = other's AI, a2 = me; headon.c 2095-2168, E1; round 19 A correction 2): other beats me (I
	give way: 786210 classes 2 and 6 when the priorities tie). In order: (1) both AI+0x144 set and not the same: the larger
	wins (2116-2124). (M3 commit D, round 20 A 20.2.1: AI+324 = RA3PushState::formationPrio, the formation slot
	priority: rows + 1 - r for the slot's row r, round 21 B 21.5.4. CSE_RA3_FORMPRIO_OFF=1: skipped.) (2) one stands
	on the other's goal and not the other way round (694AA0 both ways, 2125-2142): the one on the other's goal gives way.
	(3) each "at its goal" (68C030, or 694AA0 on its own goal; 2143-2167): one at it and not the other: the one at it wins;
	(4) else the larger ObjectID wins (test12 H, E3: 1026 against 1032, 1026 stops first). Reader A's summary leaves step 3
	out; it is in the code. Before: Generals' hasHigherPathPriority (head-on: the smaller ID wins: the other way round) */
Bool beatsMe( const Object *other, const Object *me )
{
	// (M3 commit D, round 20 A item 5: prio20.c 489-554 step 1, E1) both AI+324 set and not the same: the larger wins
	const Bool formOff = envOn( CSE_LOGIC_ENV("CSE_RA3_FORMPRIO_OFF") );
	const Int hisF = other->getAI() ? RA3AIUpdateInterface::fromAI(other->getAI())->getRA3PushState().formationPrio : 0;
	const Int mineF = me->getAI() ? RA3AIUpdateInterface::fromAI(me->getAI())->getRA3PushState().formationPrio : 0;
	if (!formOff && hisF != 0 && mineF != 0 && hisF != mineF)
		return hisF > mineF;
	const Bool hisOnMine = onGoalOf( other, me ), mineOnHis = onGoalOf( me, other );
	if (hisOnMine != mineOnHis)
		return mineOnHis;
	const Bool hisAt = atGoalCell( other ) || onGoalOf( other, other );
	const Bool mineAt = atGoalCell( me ) || onGoalOf( me, me );
	if (hisAt == mineAt)
		return (UnsignedInt)other->getID() > (UnsignedInt)me->getID();
	return hisAt;
}

/// (vtable +588 = 6F0380, E2) 7B78D0 and 796AA0 ask what a unit is on its way into, not whom it attacks, follows or guards.
/// CSE_RA3_PUSH_ENTER_OLD=1: its goal object, whatever it wants of it
Object *entersWhat( AIUpdateInterface *ai )
{
	return ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_ENTER_OLD") ) ? ai->getEnterTarget() : ai->getGoalObject();
}

/// (7B78D0, E1: 716660) one is the one the other attacks as it moves, or is in it. CSE_RA3_PUSH_VICTIM_OLD=1: not asked
Bool isItsVictim( const Object *obj, const Object *other )
{
	if (!ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_VICTIM_OLD") ))
		return FALSE;
	const Object *mine = RA3Push::victimOnItsWay( obj ), *its = RA3Push::victimOnItsWay( other );
	return (mine != nullptr && (other == mine || other->getContainedBy() == mine)) || (its != nullptr && (obj == its || obj->getContainedBy() == its));
}

/// (7B78D0's end) a is attached to b (status 102 ATTACHED, and a is in b's list, +1208)
Bool attachedTo( const Object *a, const Object *b )
{
	static const Int attached = RA3WeaponStatuses::statusIndex( "ATTACHED" );
	if (attached < 0 || !RA3WeaponStatuses::isOn( a, attached ))
		return FALSE;
	for (BehaviorModule **m = a->getBehaviorModules(); m != nullptr && *m != nullptr; ++m)
	{
		const RA3AttachUpdate *update = dynamic_cast<const RA3AttachUpdate *>( *m );
		if (update != nullptr && update->getParentID() == b->getID())
			return TRUE;
	}
	return FALSE;
}

/// 68A450: how far their bounding circles are apart, squared (0: they touch)
Real gapSquared( const Object *a, const Object *b )
{
	const Coord3D *p = a->getPosition(), *q = b->getPosition();
	const double dx = p->x - q->x, dy = p->y - q->y;
	const Real gap = (Real)(sqrt( dx * dx + dy * dy ) - a->getGeometryInfo().getBoundingCircleRadius() - b->getGeometryInfo().getBoundingCircleRadius());
	return gap < 0.0f ? 0.0f : gap * gap;
}

/** 7B78D0: obj does nothing about other. It is the one it looks past (AI+384; CSE_RA3_PUSH_OBSTACLE_OLD=1: not asked). Its AI goes through units (+1084: out of a factory, at a dock, along an exact path; or one it asked
	to give way refused, 755CD0), is at a special node of its path (+1085), takes no notice for now (+412), is combined with other (+1296,
	+1300), goes into other, which takes it, or one is attached to the other.
	CSE_RA3_PUSH_FILTERS_OLD=1: not looked at, as before */
Bool passes( const Object *obj, RA3AIUpdateInterface *ai, const Object *other )
{
	const RA3AIUpdateInterface *aiOther = RA3AIUpdateInterface::of( other );
	// (Command & Conquer 3 and Kane's Wrath: as before. 1.9's 655A83 asks 5ED226 first, whose test of the AI, vt+488, is not read)
	if (!ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_FILTERS_OLD") ))
		return FALSE;
	const char *obstacleOld = CSE_LOGIC_ENV("CSE_RA3_PUSH_OBSTACLE_OLD");
	if (ai->getIgnoredObstacleID() == other->getID() && !(obstacleOld != nullptr && obstacleOld[0] == '1'))
		return TRUE;
	if (ai->getCombineParent() == other->getID() || (aiOther != nullptr && aiOther->getCombineParent() == obj->getID()))
		return TRUE;
	// (out of a factory only as long as its status 93 lasts, 746B00: ra3Ai1084; ours goes through units to the end of the state)
	if (ai->ra3Ai1084() || (ai->canPathThroughUnits() && ai->getCurrentStateID() != AI_FOLLOW_EXITPRODUCTION_PATH))
		return TRUE;
	if (RA3Push::onSpecialNode( obj ) || ai->ra3IgnoresCollisions())
		return TRUE;
	const ContainModuleInterface *contain = other->getContain();
	if (contain != nullptr && entersWhat( ai ) == other && contain->isValidContainerFor( obj, TRUE ))
		return TRUE;
	// (7B78D0, E1) nor about one that is coming into it. CSE_RA3_PUSH_BOARDER_OLD=1: it does, as before
	const ContainModuleInterface *own = obj->getContain();
	if (own != nullptr && aiOther != nullptr && entersWhat( const_cast<RA3AIUpdateInterface *>( aiOther ) ) == obj && own->isValidContainerFor( other, TRUE )
		&& ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_BOARDER_OLD") ))
		return TRUE;
	return attachedTo( obj, other ) || attachedTo( other, obj );
}

}

namespace RA3Push
{

//-------------------------------------------------------------------------------------------------
// (e9_stand) for the pathfinder's 690680 / 694AA0 (RA3PushGame.h)
Bool beatsMe( const Object *other, const Object *me )
{
	return ::beatsMe( other, me );
}
Real arrivalSpeed( const Object *obj )
{
	return effectiveTopSpeed( obj );
}
/// (the push package P-C, POSCLAIM; the coordinator 11-18) rules 4 unless CSE_RA3_POSCLAIM_OLD=1
Bool posClaimOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !envOn( CSE_LOGIC_ENV("CSE_RA3_POSCLAIM_OLD") );
}
/// (the push package P-C, CLAIM_OBST; R34-42) rules 4 unless CSE_RA3_CLAIM_OBST_OLD=1
Bool claimObstOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !envOn( CSE_LOGIC_ENV("CSE_RA3_CLAIM_OBST_OLD") );
}
/// (the push package P-C, POSCLAIM; r32 B R32-12 1, E1 w27.c + E2; t20p1_decode 2-2: 732 / 732 steps false, E3) 6EFAC0: a
/// locomotor (AI+0x21C), AI+0x224 1 or 4 (ours: the path's goal, not while a path is asked for), a path with nodes, a cursor
/// (none: a new path not stepped on: false), and its node or the next (optimized) one special (+0x20 != 0x7FFFFFFF). Ours:
/// the mover's path, its cursor and the node after it (the cursor's own at the end), as ra3StoredWaits; no mover: false
Bool onSpecialNode( const Object *obj )
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr || !ai->hasCurLocomotor() || !ai->isLocomotorGoalOnPath() || ai->isWaitingForPath())
		return FALSE;
	Path *path = const_cast<AIUpdateInterface *>( ai )->getPath();
	if (path == nullptr || path->getFirstNode() == nullptr)
		return FALSE;
	const RA3Mover *m = RA3AIUpdateInterface::fromAI(ai)->getRA3Mover();
	if (m == nullptr)
		return FALSE;
	const RA3MoverPath &p = m->getPath();
	if (p.head() < 0 || p.cursor() < 0)
		return FALSE;
	const Int c = p.cursor();
	const Int nx = p.node( c ).next;
	if (p.node( nx >= 0 ? nx : c ).special != RA3_NODE_NORMAL)
		return TRUE;
	return p.node( c ).special != RA3_NODE_NORMAL;
}
/// (the push package P-C, POSCLAIM; t20p1_decode 2-2, E3 + E2: 78E670 -> 6B1C90 right after each 777DC0, when (int) x / y
/// changed; its cell 68EFE0's, moved when the cell, the 12-step facing or the layer changed) where obj's position claim is:
/// after its move step this frame the mover's pose (the physics puts it on the object later in the frame), else where it is.
/// The square N x N box makes the facing and the int test change nothing here; the layer: the object's
void claimPos( const Object *obj, Coord3D &out )
{
	out = *obj->getPosition();
	const AIUpdateInterface *ai = obj->getAI();
	const RA3Mover *m = ai != nullptr ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
	Coord3D p;
	Real ax, ay;
	if (m != nullptr && m->takePose( TheGameLogic->getFrame(), &p, &ax, &ay ))
	{
		out.x = p.x;
		out.y = p.y;
	}
}
/// (the push package P-C, CLAIM_OBST; R34-42, t20p1_decode 2-5 114 / 114, E3; CB11C0 = 1 by r29 B E2) 6883B0 for me: U still
/// moving (755BD0) and not the unit I am getting round (AI+1136: RA3PushState::obstacle) unless it is my ignored obstacle (6F0360: the one
/// classes 5 and 6 look past while they ask, +384, first. CSE_RA3_PUSH_IGNORED_OLD=1: its own alone).
/// CSE_RA3_CLAIM_OBST_OLD=1: stillMoving(U), as before
Bool stillMoving6883( const Object *me, const Object *u )
{
	if (!stillMoving( u ))
		return FALSE;
	const AIUpdateInterface *ai = me != nullptr ? me->getAI() : nullptr;
	if (ai == nullptr || !claimObstOn())
		return TRUE;
	const RA3PushState &st = RA3AIUpdateInterface::fromAI(ai)->getRA3PushState();
	const unsigned int ob = st.obstacle;
	const ObjectID past = st.queryExcept != 0 && ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_IGNORED_OLD") ) ? (ObjectID)st.queryExcept : ai->getIgnoredObstacleID();
	return !(ob != 0 && ob == (unsigned int)u->getID() && u->getID() != past);
}
Bool movingOnPath( const Object *obj )
{
	// (the push package P-C, POSCLAIM) 6EFAC0 as read again (onSpecialNode): a ground unit driving on its path holds its
	// position claim unless at a special node; CSE_RA3_POSCLAIM_OLD=1: r30's reading below, as before
	if (posClaimOn())
		return onSpecialNode( obj );
	// (round 30 A / B 30.3.2, w27.c 23834-23856, E1) 6EFAC0: a locomotor (AI+540), AI+548 1 or 4 (ours: the path's goal,
	// not while a path is asked for: the original drops AI+548 then, round 21 B D-1), a path (AI+336) with nodes, its node
	// not the last (+32 != 0x7FFFFFFF; ours: the mover's path not run out, head >= 0)
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr || !ai->hasCurLocomotor() || !ai->isLocomotorGoalOnPath() || ai->isWaitingForPath())
		return FALSE;
	Path *path = const_cast<AIUpdateInterface *>( ai )->getPath();
	if (path == nullptr || path->getFirstNode() == nullptr)
		return FALSE;
	RA3Mover *m = RA3AIUpdateInterface::fromAI(ai)->getRA3Mover();
	return m == nullptr || m->getPath().head() >= 0;
}
Bool canMoveOnGround( const Object *obj )
{
	// (round 26 B / 29 B 29.2.2 (4), ai26.c 3438-3446, E1) 6EFC10: AI+528 != 8 (not the air's surface alone), a locomotor,
	// the locomotor template's +8 bit 3 (its surfaces' AIR: one that flies just now), not HELD (+620 bit 3). CSE_RA3_GROUND_AIRLOCO_OLD=1: that not asked
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr || !ai->hasCurLocomotor())
		return FALSE;
	if (ai->getLocomotorSetValidSurfaces() == LOCOMOTORSURFACE_AIR)
		return FALSE;
	if ((ai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0 && ra3Way( CSE_LOGIC_ENV("CSE_RA3_GROUND_AIRLOCO_OLD") ))
		return FALSE;
	return !obj->isDisabledByType( DISABLED_HELD );
}

//-------------------------------------------------------------------------------------------------
Bool active( const Object *obj )
{
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_PUSH_OFF") && CSE_LOGIC_ENV("CSE_RA3_PUSH_OFF")[0] == '1';
	return !off && obj != nullptr && CustomSageRules::physicsPart( CustomSageRules::PHYS_PUSH, obj );
}

//-------------------------------------------------------------------------------------------------
Bool logs( const Object *obj )
{
	static const Int whom = getenv("CSE_RA3_PUSH_LOG") ? (atoi(getenv("CSE_RA3_PUSH_LOG")) > 1 ? atoi(getenv("CSE_RA3_PUSH_LOG")) : -1) : 0;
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
	// (e9_stand; IDA round 29 B 29.2.2 (4), round 30 B 30.3.1 / 30.3.4, E1 + E2) rules 4: the goal (the root machine's +44:
	// cleared by a stop, StateMachine::clear: the lock's exception ours too, no temporary state of ours with +0x8C == -1)
	// in Red Alert 3's cells by my N's parity (688400: odd truncated, even rounded), above 0 and within 20 -> 0; crushes ->
	// 0; 716850 (rushPass76) -> 0; other with an AI that cannot go on the ground (6EFC10) or whose AI is dead (AI+1086) ->
	// 0; my locomotor backing up (+64 0x80: RA3_LOCO_BACKWARDS) -> 0, no locomotor going on. CSE_RA3_CLASSIFY76C_OLD=1:
	// as before (our cells of 10, 716850 not, the dead AI alone, no locomotor -> 0)
	const Bool c76 = !envOn( CSE_LOGIC_ENV("CSE_RA3_CLASSIFY76C_OLD") ) && RA3Pathfinder::ra3E1R4( obj );
	const Coord3D *pos = obj->getPosition();
	const Coord3D *goal = SageStateKernel::point( *ai->getRootStateMachine() );
	if (c76)
	{
		const Bool odd = (originalWidthCells( obj ) & 1) != 0;
		if (goal != nullptr)
		{
			const Int gx = odd ? (Int)(goal->x * 0.05f) : (Int)(goal->x * 0.05f + 0.5f);
			const Int gy = odd ? (Int)(goal->y * 0.05f) : (Int)(goal->y * 0.05f + 0.5f);
			if (gx > 0 && gy > 0 && fabs(goal->x - pos->x) < 20.0f && fabs(goal->y - pos->y) < 20.0f)
				return 0;
		}
	}
	else if (goal != nullptr && (Int)(goal->x / PATHFIND_CELL_SIZE_F + 0.5f) > 0 && (Int)(goal->y / PATHFIND_CELL_SIZE_F + 0.5f) > 0
		&& fabs(goal->x - pos->x) < 20.0f && fabs(goal->y - pos->y) < 20.0f)
		return 0;
	if (crushes( obj, other, FALSE ))	// (round 23: 75CE20 with 2, RA3Push::crushes; CSE_RA3_EXTRACRUSH_OLD=1: as before)
		return 0;
	const AIUpdateInterface *aiOther = other->getAI();
	if (c76)
	{
		if (rushPass76( obj, other ))
			return 0;
		if (aiOther != nullptr && (!canMoveOnGround( other ) || aiOther->isAiInDeadState()))
			return 0;
		const RA3Mover *m = ai->hasCurLocomotor() ? RA3AIUpdateInterface::fromAI(ai)->getRA3Mover() : nullptr;
		if (m != nullptr && (m->getLoco().flags & RA3_LOCO_BACKWARDS) != 0)
			return 0;
	}
	else
	{
		if (aiOther != nullptr && aiOther->isAiInDeadState())
			return 0;
		if (!ai->hasCurLocomotor())
			return 0;
	}
	if (aiOther == nullptr || !stillMoving( other ))	// (M3 commit D: 755BD0(other, 0), pause20.c 2670)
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
	not moving (755BD0: stillMoving, M3 commit D): nothing. Then 786210 (our check 3). An immobile other (a building) or one
	without an AI: FALSE (Generals' bounce). */
/// Retail RA3 1.12 IDA:
/// - 0x0076CCC0 (AI_aircraftCollide): treats an object as airborne aircraft if KINDOF_AIRCRAFT OR
///   (ai && ai->curLocomotor && (ai->curLocomotor->legalSurfaces & LOCOMOTORSURFACE_AIR)).
/// - 0x006EFC10 (AIUpdate::canMoveOnGround) & 0x00796AA0 (AI_collide): returns false when curLocomotor uses
///   LOCOMOTORSURFACE_AIR (e.g. Jet Tengu / Chopper VX / Sky-Wing in air mode), skipping all ground push/crush/detour.
Bool airborneTransformCollideNew()
{
	return RA3Pathfinder::ra3Rules4Game() && !envOn( CSE_LOGIC_ENV("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") );
}

Bool isAirLocomotorOrAircraft( const Object *u )
{
	if (u == nullptr)
		return FALSE;
	if (u->isKindOf( KINDOF_AIRCRAFT ))
		return TRUE;
	const AIUpdateInterface *uai = u->getAI();
	return uai != nullptr && (uai->getCurLocomotorLegalSurfaces() & LOCOMOTORSURFACE_AIR) != 0;
}

Bool onCollide( Object *obj, Object *other )
{
	AIUpdateInterface *ai = obj->getAI();
	AIUpdateInterface *aiOther = other->getAI();
	if (ai == nullptr)
		return FALSE;
	if (passes( obj, RA3AIUpdateInterface::fromAI( ai ), other ))
		return TRUE;
	const Bool filters = ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_FILTERS_OLD") );
	if (airborneTransformCollideNew() && !ai->isDoingGroundMovement())
	{
		if (aiOther != nullptr && isAirLocomotorOrAircraft( obj ) && isAirLocomotorOrAircraft( other ))
			aircraft( obj, other );
		return TRUE;
	}
	// (796AA0 has no test of IMMOBILE: one that can go on the ground stands in the way like any other, 755BD0)
	if (aiOther == nullptr || (other->isKindOf( KINDOF_IMMOBILE ) && !(filters && canMoveOnGround( other ))))
		return FALSE;
	if (airborneTransformCollideNew() && !aiOther->isDoingGroundMovement())
	{
		if (isAirLocomotorOrAircraft( obj ) && isAirLocomotorOrAircraft( other ))
			aircraft( obj, other );
		return TRUE;
	}
	RA3PushState &st = RA3AIUpdateInterface::fromAI(ai)->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	// (IDA round 28 A 6.6, e4_r28; a log only, with the push's logs) where our collision reports a pair (cf. the original's trace)
	if (logsPair( obj, other ))
	{
		const Coord3D *pa = obj->getPosition(), *pb = other->getPosition();
		const double ddx = fabs( (double)(pa->x - pb->x) ), ddy = fabs( (double)(pa->y - pb->y) );
		fprintf(stderr, "[contact] f%u %u vs %u: d %.2f |dx| %.2f |dy| %.2f; radius %.2f / %.2f, major %.2f / %.2f\n", now,
			(unsigned)obj->getID(), (unsigned)other->getID(), sqrt( ddx * ddx + ddy * ddy ), ddx, ddy,
			(double)obj->getGeometryInfo().getBoundingCircleRadius(), (double)other->getGeometryInfo().getBoundingCircleRadius(),
			(double)obj->getGeometryInfo().getMajorRadius(), (double)other->getGeometryInfo().getMajorRadius());
	}
	// (7B78D0 has no such test: a boat and what is under it do not touch, 9980E0. CSE_RA3_COLLIDE_OLD=1, Command & Conquer 3's: tested)
	if (RA3Pathfinder::ra3Rules4Game() && !(filters && !envOn( CSE_LOGIC_ENV("CSE_RA3_COLLIDE_OLD") )) &&
		!envOn( CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_PATH_OLD") ) &&
		!envOn( CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") ))
	{
		const Bool mySub = RA3WeaponStatuses::isOn( obj, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( obj, "SURFACED" );
		const Bool hisSub = RA3WeaponStatuses::isOn( other, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( other, "SURFACED" );
		if (mySub != hisSub)
			return TRUE;
	}
	if (st.ignoring( (unsigned int)other->getID(), now ))
		return TRUE;
	if ((obj->isKindOf( KINDOF_AIRCRAFT ) && other->isKindOf( KINDOF_AIRCRAFT )) ||
	    (airborneTransformCollideNew() && isAirLocomotorOrAircraft( obj ) && isAirLocomotorOrAircraft( other )))
	{
		aircraft( obj, other );
		return TRUE;
	}
	if (extraKind( obj, RA3GameObjectTemplate::RA3_KIND_HORDE ) && extraKind( other, RA3GameObjectTemplate::RA3_KIND_HORDE ))
		return TRUE;
	if (extraKind( obj, RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY ) && other->isKindOf( KINDOF_INFANTRY ))
		return TRUE;
	if (isItsVictim( obj, other ))
		return TRUE;
	if (extraKind( obj, RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES ) &&
		!(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD") && CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD")[0] == '1') &&
		other->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( other ) == ENEMIES)
		return TRUE;
	// 796AA0
	const Relationship rel = obj->getRelationship( other );
	if (rel == ENEMIES && crushes( obj, other, FALSE ))	// (round 23: 75CE20 with 2, RA3Push::crushes)
		return TRUE;
	if (extraKind( obj, RA3GameObjectTemplate::RA3_KIND_HORDE ) && rel == ALLIES)
		return TRUE;
	Object *otherGoal = entersWhat( aiOther );
	if (otherGoal == obj)
		return TRUE;
	if (otherGoal != nullptr && otherGoal == entersWhat( ai ))
	{
		const Coord3D *a = obj->getPosition(), *b = otherGoal->getPosition();
		if ((filters ? gapSquared( obj, otherGoal ) : (a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y)) < 400.0f)
			return TRUE;
	}
	// 796AA0: infantry in a panic (state 18), and either at a special node of its path (6EF8A0)
	if (filters && ((obj->isKindOf( KINDOF_INFANTRY ) && ai->getCurrentStateID() == AI_PANIC) || onSpecialNode( obj ) || onSpecialNode( other )))
		return TRUE;
	if (ai->isAiInDeadState() || aiOther->isAiInDeadState())
		return TRUE;
	if (!stillMoving( obj ))
	{
		// (796AA0's branch for a standing obj answers 7B78D0, which drops the answer.) (M3 commit D, round 20 A item 4:
		// prio20.c 1137-1152, E1) it answers 1 (ignore) when the other is moving, or my priority is the larger, or they
		// tie and 6EF7A0 (mine against it) says I win; else its own checks (state 42, 0x200, 1137 & 8, template +214).
		// Nothing is done either way: a 0 is only logged
		if (logsPair( obj, other ))
		{
			const Int p = priorityOrder( obj, other );
			if (!(stillMoving( other ) || p > 0 || (p == 0 && beatsMe( obj, other ))))
				say( obj, other, 0, "standing: 796AA0 would not ignore it, priority order", (Real)p );
		}
		return TRUE;
	}
	const Int cls = classify( obj, other );
	if (cls == 0)
		return TRUE;
	// 786210
	if (extraKind( obj, RA3GameObjectTemplate::RA3_KIND_MOVE_FOR_NOONE ) || st.gaveUp)
		return TRUE;
	if (st.blockCount > 2 * kFrames + 1)
	{
		// (6D8E40 = 15: more than 2n + 1 blocked) it gives up: the counts cleared, no pause, no cap, AI+0x1A9 set; (M3
		// commit C; round 19 A correction 4: rescue_786210.c 29, E1) the blocked mark AI+0x43A cleared first
		// (CSE_RA3_BLOCKMARK_OLD=1: not)
		const Bool markOld = envOn( CSE_LOGIC_ENV("CSE_RA3_BLOCKMARK_OLD") );
		if (!markOld)
			st.blockedMark = FALSE;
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
		// (76D230 as is, round 17 fresh check E2: 0 dead ahead; test12 G's one dead-ahead shove, E3, has another source not
		// known, round 18 18.1.13. The infantry's waits come from its own collision: 73B040 and the early end)
		// 76D230 (this = other's AI, the source obj): other's locomotor, obj's AI and locomotor, other's path
		if (aiOther->hasCurLocomotor() && ai->hasCurLocomotor() && aiOther->getPath() != nullptr)
		{
			const Coord3D *rp = other->getPosition(), *sp = obj->getPosition();
			const Vector3 x = obj->getTransformMatrix()->Get_X_Vector();
			const RA3PushVec rcvPos = { rp->x, rp->y, rp->z }, srcPos = { sp->x, sp->y, sp->z }, axis = { x.X, x.Y, x.Z };
			const Real rr = other->getGeometryInfo().getBoundingCircleRadius();
			const Real sr = obj->getGeometryInfo().getBoundingCircleRadius();
			const RA3PushVec w = RA3PushMath::disturbanceOf( rcvPos, rr, srcPos, axis, sr );
			RA3DisturbanceQueue &q = RA3AIUpdateInterface::fromAI(aiOther)->getRA3Disturbances();
			q.add( w.x, w.y, (unsigned int)obj->getID() );
			if (logsPair( obj, other ))
				fprintf(stderr, "[push] f%u %u %s -> %u %s: class %d, apart %.3f of %.3f -> %.9g %.9g (%u queued)\n",
					now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)other->getID(),
					other->getTemplate()->getName().str(), cls, sqrt((double)((sp->x - rp->x) * (sp->x - rp->x) + (sp->y - rp->y) *
					(sp->y - rp->y) + (sp->z - rp->z) * (sp->z - rp->z))), rr + sr, w.x, w.y, (unsigned)q.count());
			return TRUE;
		}
	}
	const Bool otherBlocked = RA3AIUpdateInterface::fromAI(aiOther)->getRA3PushState().blockCount > 0;
	// (M3 commit C, round 19 A correction 2; rescue_786210.c 65 / 98, E1) I give way: my priority lower (priorityOrder), or a
	// tie and 6EF7A0 (it beats me: beatsMe)
	const Int prio = priorityOrder( obj, other );
	const Bool iYield = prio < 0 || (prio == 0 && beatsMe( other, obj ));
	if ((cls == 2 || cls == 6) && logsPair( obj, other ))	// (M3 commit D) the priorities (PathPriority + 100: priorityValue)
		fprintf(stderr, "[push] f%u %u %s vs %u %s: class %d, %s, priorities %d / %d (PathPriority + 100 to a rally point)\n",
			now, (unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)other->getID(),
			other->getTemplate()->getName().str(), cls, iYield ? "it gives way" : "it goes on", (int)priorityValue( obj ),
			(int)priorityValue( other ));
	switch (cls)
	{
	case 1:	// it stands: unless my path ends within 10, a detour
		if (!nearPathEnd( obj ))
			detour( obj, other, cls, TRUE, TRUE );
		break;
	case 2:	// head-on: the lower (or with the other blocked) looks for a way round (76F200; in a one-tank gap none: a pause
			// of 15, then 0x1A9 set, through each other: test12 H, E3); the higher does nothing (E2 786210)
		if (iYield || otherBlocked)
			detour( obj, other, cls, FALSE, TRUE );
		else if (logsPair( obj, other ))
			say( obj, other, cls, "waits for it" );
		break;
	case 3:	// ahead of me, across: a pause of 15 frames (not while any flagged entry of my ignore table runs: 6F04D0, round 18)
		if (!st.ignoringAny( now ))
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
			const RA3DisturbanceQueue &q = RA3AIUpdateInterface::fromAI(ai)->getRA3Disturbances();
			Bool source = FALSE;
			for (size_t i = 0; i < q.count(); ++i)
				if (q.entry( i ).sourceID == (unsigned int)other->getID())
					source = TRUE;
			if (source)
				break;
		}
		if (!otherBlocked && iYield)
		{
			if (!st.ignoringAny( now ))
			{
				pause( obj, kFrames );
				if (logsPair( obj, other ))
					say( obj, other, cls, "pause", (Real)kFrames );
			}
			break;
		}
		// (else as 5)
	case 5:	// beside me, toward me: if the way a footprint ahead is not clear, a detour
		{
			// (M3 commit C; round 19 A correction 1, E1: rescue_786210.c 101-110, 70CA90 headon.c 2302-2323) AI+0x180 = the
			// other round the check and 76F200 (its free point, its way round): neither counts it there. The original puts
			// back the old +0x180, or +0x184 when that was 0 (70CA90, 786532, E2): so the one it lets go of as it starts (820CB0) is looked past for
			// good. CSE_RA3_PUSH_IGNORED_OLD=1: till its path is there. CSE_RA3_AHEAD_EXCEPT_OLD=1:
			// counted. The check is 69D240's (7864F9), with nobody else left out; CSE_RA3_STAND_TEST_OLD=1: pointFree, as before
			const Bool exceptOld = envOn( CSE_LOGIC_ENV("CSE_RA3_AHEAD_EXCEPT_OLD") );
			const unsigned int was = st.queryExcept;
			if (!exceptOld)
				st.queryExcept = (unsigned int)other->getID();
			const Bool stand = ra3Way( CSE_LOGIC_ENV("CSE_RA3_STAND_TEST_OLD") ) && RA3Pathfinder::ra3E1R4( obj );
			const Coord3D ahead = aheadPoint( obj );
			if (!(stand ? RA3Pathfinder::get()->ra3CanStandAt( obj, ahead, FALSE ) : pointFree( obj, ahead )))
				detour( obj, other, cls, FALSE, FALSE );
			st.queryExcept = was;
			if (!exceptOld && ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_IGNORED_OLD") ))
				ai->ignoreObstacleID( ai->getIgnoredObstacleID() );
		}
		break;
	default:	// 7-10: beside me going away, behind me: nothing
		break;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Real speedNow( const Object *obj )
{
	return effectiveTopSpeed( obj );
}

Real locomotorSpeed( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAI();
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	const RA3Mover *m = ra3Ai != nullptr ? ra3Ai->getRA3Mover() : nullptr;
	const UnsignedInt now = TheGameLogic->getFrame();
	// (7DCFD0's case 0 -> 7D8120, E1) it moved the frame before, and stands now without a goal and without a pause: 0
	if (m != nullptr && !RA3Mover::keepsSpeed() && RA3Mover::keepsPausedSpeed() && m->steppedBefore( now ) && !m->pausedOn( now ) && !ai->hasLocomotorGoal())
		return 0.0f;
	return currentSpeed( obj );
}

//-------------------------------------------------------------------------------------------------
/** (IDA round 28 A 6.6; E3: trace 20261111T215126Z, every 796AA0 / 7B78D0 of the three windows: H-c7 from f24724, c3-c5
	from f25610, none for H with c6 / c2 / c4 passing 24.9-27.0 off nor in A's window; the model E0 (r28 A's reader,
	r28_tools_A/r28_contact_A.py, K = 2): each unit's shape oriented by its velocity (a BOX: half its MajorRadius forward,
	its MinorRadius sideways: the Hammer 20 x 14; else a circle of its MajorRadius: a conscript 5), swept along its velocity
	two frames from where it stood at the frame's start; a pair meets when the swept shapes overlap.) Ours, at the
	collision pass (after the step; the step v = where it is less where its AI update began, s_prePos): each shape at
	p + t v for t in [-1, 1] (9 samples each, every pair of samples), a still unit's BOX by its facing; both still: no.
	The original's own test (9980E0's A vt+32 = 6FD170 -> 6FBE70: both moved on 2 frames, their geometries over one another) is
	RA3ContactManager::meet; this one is CSE_RA3_PART_CONTACT_OLD=1's and Command & Conquer 3's. Only two units under rules 4 (RA3Pathfinder::ra3E1R4)
	with the push (active) and an AI and physics, on the ground, neither IMMOBILE nor NO_COLLIDE nor aircraft: then
	PartitionContactList::processContactList gives a pair whose shapes do not meet to their physics' onCollide (the push's
	response: nothing of Generals' bounce, no other collide module). CSE_RA3_CONTACT_BOUND_OLD=1: the shapes alone, as
	before. (The first reading, a swept box of the bounding circles, met the men t17b_A's Hammer passes: dropped) */
Bool contactBound( Object *a, Object *b )
{
	if (a == nullptr || b == nullptr || a == b)
		return FALSE;
	const Bool old = envOn( CSE_LOGIC_ENV("CSE_RA3_CONTACT_BOUND_OLD") );
	if (old || !active( a ) || !active( b ) || !RA3Pathfinder::ra3E1R4( a ) || !RA3Pathfinder::ra3E1R4( b ))
		return FALSE;
	if (a->getAI() == nullptr || b->getAI() == nullptr || a->getPhysics() == nullptr || b->getPhysics() == nullptr)
		return FALSE;
	if (a->isKindOf( KINDOF_IMMOBILE ) || b->isKindOf( KINDOF_IMMOBILE ) || a->isKindOf( KINDOF_NO_COLLIDE ) || b->isKindOf( KINDOF_NO_COLLIDE ))
		return FALSE;
	if (a->getLayer() != LAYER_GROUND || b->getLayer() != LAYER_GROUND || a->isKindOf( KINDOF_AIRCRAFT ) || b->isKindOf( KINDOF_AIRCRAFT ))
		return FALSE;
	// Retail RA3 1.12 IDA:
	// - 0x00997E60 / 0x00998880 / 0x00998680: 3-axis (X, Y, Z) broadphase AABB Sweep-and-Prune + 3D narrowphase 0x009980E0.
	// - 0x006EFC10 / 0x00796AA0: transforming units in air mode (!isDoingGroundMovement / LOCOMOTORSURFACE_AIR) never
	//   participate in ground-unit contactBound sweeps, and ground units at separated Z altitudes do not overlap in 3D.
	if (airborneTransformCollideNew())
	{
		if (!a->getAI()->isDoingGroundMovement() || !b->getAI()->isDoingGroundMovement() ||
		    isAirLocomotorOrAircraft( a ) || isAirLocomotorOrAircraft( b ))
			return FALSE;
		const Coord3D *pa = a->getPosition(), *pb = b->getPosition();
		const Real ha = std::max( 5.0f, a->getGeometryInfo().getMaxHeightAbovePosition() );
		const Real hb = std::max( 5.0f, b->getGeometryInfo().getMaxHeightAbovePosition() );
		const Real zaMin = pa->z - a->getGeometryInfo().getMaxHeightBelowPosition();
		const Real zaMax = pa->z + ha;
		const Real zbMin = pb->z - b->getGeometryInfo().getMaxHeightBelowPosition();
		const Real zbMax = pb->z + hb;
		if (zaMax < zbMin || zbMax < zaMin)
			return FALSE;
	}
	if (RA3Pathfinder::ra3Rules4Game() &&
		!envOn( CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_PATH_OLD") ) &&
		!envOn( CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") ))
	{
		const Bool aSub = RA3WeaponStatuses::isOn( a, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( a, "SURFACED" );
		const Bool bSub = RA3WeaponStatuses::isOn( b, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( b, "SURFACED" );
		if (aSub != bSub)
			return FALSE;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	struct Shape { Real cx, cy, vx, vy, fx, fy, hl, hw; Bool box; };
	Shape s[2];
	const Object *o[2] = { a, b };
	Bool moving = FALSE;
	for (Int k = 0; k < 2; ++k)
	{
		const Coord3D *p = o[k]->getPosition();
		Shape &q = s[k];
		q.cx = p->x;
		q.cy = p->y;
		q.vx = q.vy = 0.0f;
		std::map<ObjectID, PrePos>::const_iterator it = s_prePos.find( o[k]->getID() );
		if (it != s_prePos.end() && it->second.frame == now)
		{
			q.vx = p->x - it->second.x;
			q.vy = p->y - it->second.y;
		}
		const Real v = (Real)sqrt( (double)(q.vx * q.vx + q.vy * q.vy) );
		if (v > 0.01f)
		{
			moving = TRUE;
			q.fx = q.vx / v;
			q.fy = q.vy / v;
		}
		else
		{
			const Real ang = o[k]->getOrientation();
			q.fx = (Real)cos( (double)ang );
			q.fy = (Real)sin( (double)ang );
		}
		const GeometryInfo &g = o[k]->getGeometryInfo();
		q.box = g.getGeomType() == GEOMETRY_BOX;
		q.hl = g.getMajorRadius();
		q.hw = q.box ? g.getMinorRadius() : g.getMajorRadius();
	}
	if (!moving)
		return FALSE;
	// a box (centre c, forward f, half hl x hw) against a circle (centre p, radius r)
	auto boxCircle = []( Real cx, Real cy, Real fx, Real fy, Real hl, Real hw, Real px, Real py, Real r ) -> Bool
	{
		const Real rx = px - cx, ry = py - cy;
		const Real lf = rx * fx + ry * fy, ls = -rx * fy + ry * fx;
		const Real qf = lf < -hl ? -hl : (lf > hl ? hl : lf), qs = ls < -hw ? -hw : (ls > hw ? hw : ls);
		return (lf - qf) * (lf - qf) + (ls - qs) * (ls - qs) < r * r;
	};
	// two boxes: the separating axes (each box's forward and side)
	auto boxBox = []( const Shape &A, Real ax, Real ay, const Shape &B, Real bx, Real by ) -> Bool
	{
		const Real axes[4][2] = { { A.fx, A.fy }, { -A.fy, A.fx }, { B.fx, B.fy }, { -B.fy, B.fx } };
		const Real dx = bx - ax, dy = by - ay;
		for (Int i = 0; i < 4; ++i)
		{
			const Real ux = axes[i][0], uy = axes[i][1];
			const Real ra = A.hl * (Real)fabs( (double)(A.fx * ux + A.fy * uy) ) + A.hw * (Real)fabs( (double)(-A.fy * ux + A.fx * uy) );
			const Real rb = B.hl * (Real)fabs( (double)(B.fx * ux + B.fy * uy) ) + B.hw * (Real)fabs( (double)(-B.fy * ux + B.fx * uy) );
			if ((Real)fabs( (double)(dx * ux + dy * uy) ) >= ra + rb)
				return FALSE;
		}
		return TRUE;
	};
	Bool meet = FALSE;
	for (Int i = 0; i <= 8 && !meet; ++i)
	{
		const Real ti = -1.0f + 0.25f * (Real)i;
		const Real ax = s[0].cx + s[0].vx * ti, ay = s[0].cy + s[0].vy * ti;
		for (Int j = 0; j <= 8 && !meet; ++j)
		{
			const Real tj = -1.0f + 0.25f * (Real)j;
			const Real bx = s[1].cx + s[1].vx * tj, by = s[1].cy + s[1].vy * tj;
			if (s[0].box && s[1].box)
				meet = boxBox( s[0], ax, ay, s[1], bx, by );
			else if (s[0].box)
				meet = boxCircle( ax, ay, s[0].fx, s[0].fy, s[0].hl, s[0].hw, bx, by, s[1].hl );
			else if (s[1].box)
				meet = boxCircle( bx, by, s[1].fx, s[1].fy, s[1].hl, s[1].hw, ax, ay, s[0].hl );
			else
				meet = (ax - bx) * (ax - bx) + (ay - by) * (ay - by) < (s[0].hl + s[1].hl) * (s[0].hl + s[1].hl);
		}
	}
	if (meet && logsPair( a, b ))
		fprintf(stderr, "[contact] f%u %u vs %u: the contact bound (shapes swept a step back and ahead; apart now)\n", now,
			(unsigned)a->getID(), (unsigned)b->getID());
	return meet;
}

//-------------------------------------------------------------------------------------------------
static Bool countsWithoutPath()
{
	return ra3Way( CSE_LOGIC_ENV("CSE_RA3_BLOCK_COUNT_OLD") );
}

static void countMark( RA3PushState &st )
{
	st.blockCount = st.blockedMark ? st.blockCount + 1 : 0;
	st.blockedMark = FALSE;
}

void countBlocked( Object *obj )
{
	if (RA3AIUpdateInterface *ai = countsWithoutPath() && active( obj ) ? RA3AIUpdateInterface::of( obj ) : nullptr)
		countMark( ai->getRA3PushState() );
}

//-------------------------------------------------------------------------------------------------
Bool beforeStep( Object *obj, Bool *blocked )
{
	RA3AIUpdateInterface *ra3Ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr;
	if (ra3Ai == nullptr)
	{
		if (blocked != nullptr)
			*blocked = FALSE;
		return TRUE;
	}
	RA3PushState &st = ra3Ai->getRA3PushState();
	if (!countsWithoutPath())
		countMark( st );
	*blocked = st.blockCount > 0;
	return !st.pausing;	// (status 53: no step; the pause is counted down by the AI's update, aiUpdate, and the speed
							// kept meanwhile: RA3Mover::ra3Paused)
}

//-------------------------------------------------------------------------------------------------
Bool aiUpdateOrderOld()
{
	const Bool old = envOn( CSE_LOGIC_ENV("CSE_RA3_AIUPD_ORDER_OLD") );
	return old;
}

//-------------------------------------------------------------------------------------------------
/** (M3 commit D; IDA round 20 A, 20.1.1 and item 2: 755BD0, pause20.c 2616-2666, E1) "still moving" for the push. 0 when
	its disabled bits are not all ones its AI allows (ours: disabled at all); else AI+1081 (onPathFlag: following a path;
	ours only with a path, so a flag left set never counts), or its locomotor's +88 above 0 (IDA round 23 C rows 4 / 10:
	+88 is the locomotor template's CirclingRadius, 44C0DD E2, and 755BD0 tests it first, E1: ours m_ra3CirclingRadius of
	the current locomotor, tested right after the disabled test, before our waiting-for-a-path one;
	CSE_RA3_STILLMOVING_CIRCLING_OLD=1: left out, as before), or, not idle (AI virtual +520 taken as isIdle), a locomotor goal (AI+548: m_locomotorGoalType)
	not the angle (3) when lv1. Not mapped: template +192 0x10, the walk up to a container's AI. Every caller in the
	round-20 export passes lv1 0 (76CEB0, 796AA0, 68BCB0, 697FE0). Before: Generals' isMoving() (not idle, and a locomotor
	goal or m_isMoving: friend_startingMove, which our 85 calls too). CSE_RA3_STILLMOVING_OLD=1, or before rules 3 (rules3Up: rules 2 as it was): isMoving().
	(Round 21 B, D-1, E1: 86's exit 802FD0 drops the path and AI+1081 (70D440 -> vt+624), 85's request drops it again
	(6EFA70); AI+548 is set again only as the new path is delivered (70D310 -> vt+604): while a path is asked for 755BD0 is
	FALSE. (CSE_RA3_MOVE86_DROP_OLD=1: ours keeps the path at 86's exit and the POSITION_ON_PATH goal through requestPath.)
	so FALSE while waiting for a path (AI+0x430: m_waitingForPath), and the path's goal counts only with AI+1081 where our
	mover sets it (the physics' mover part: onPathEnter; elsewhere nothing sets it, so it counts as before).
	CSE_RA3_STILLMOVING_REPLAN_OLD=1: round 20's reading, without the two.) The AI's virtual +520 is isIdle (76C560 in all
	ten AI classes, round 21 B 21.4.1); in the original a unit in UnitAIMoveToRallyPointState counts as idle */
Bool stillMoving( const Object *obj, Bool lv1 )
{
	// STILL_CARRIER (755BD0, E1): whoever is inside something with an AI, no HORDE, goes by that, a turn on the spot too; nothing IMMOBILE moves
	if (obj != nullptr && obj->getAI() != nullptr && !Sage::tiberiumGame() && ra3Way( CSE_LOGIC_ENV("CSE_RA3_STILL_CARRIER_OLD") ))
		while (TRUE)
		{
			if (obj->isKindOf( KINDOF_IMMOBILE ))
				return FALSE;
			const Object *carrier = obj->getContainedBy();
			if (carrier == nullptr || carrier->getAI() == nullptr || RA3GameObjectTemplate::isNamedKindOf( carrier->getTemplate(), "HORDE" ))
				break;
			obj = carrier;
			lv1 = FALSE;
		}
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr)
		return FALSE;
	const Bool old = envOn( CSE_LOGIC_ENV("CSE_RA3_STILLMOVING_OLD") );
	if (old || !rules3Up( obj ))
		return ai->isMoving();
	// (not by what its AI goes on through) CSE_RA3_STILLMOVING_MASK_OLD=1: by anything, as before
	if (obj->isDisabled() && !(ra3Way( CSE_LOGIC_ENV("CSE_RA3_STILLMOVING_MASK_OLD") ) && ai->getDisabledTypesToProcess().testForAll( obj->getDisabledFlags() )))
		return FALSE;
	// (IDA round 23 C rows 4 / 10) a circling locomotor (CirclingRadius > 0: the jets) is always still moving
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI(ai);
	if (!envOn( CSE_LOGIC_ENV("CSE_RA3_STILLMOVING_CIRCLING_OLD") ) && ra3Ai != nullptr && ra3Ai->getRA3CurLocomotor() != nullptr
		&& ra3Ai->getRA3CurLocomotor()->getLocomotorTemplate() != nullptr
		&& ra3Ai->getRA3CurLocomotor()->getLocomotorTemplate()->getRA3CirclingRadius() > 0.0f)
		return TRUE;
	const Bool replanOld = envOn( CSE_LOGIC_ENV("CSE_RA3_STILLMOVING_REPLAN_OLD") );
	if (!replanOld && ai->isWaitingForPath())
		return FALSE;
	if (ra3Ai == nullptr)
		return ai->isMoving();
	const Bool onPath = ra3Ai->getRA3PushState().onPathFlag;
	if (onPath && ai->getPath() != nullptr)
		return TRUE;
	if (ai->isIdle() || !ai->hasLocomotorGoal() || (lv1 && ai->isLocomotorGoalAngle()))
		return FALSE;
	if (!replanOld && !onPath && ai->isLocomotorGoalOnPath() && CustomSageRules::physicsPart( CustomSageRules::PHYS_MOVER, obj ))
		return FALSE;
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** (M3 commit D2, round 21 B D-4) CSE_RA3_GOAL_ADJUST_OLD: 1 Generals' spiral (Pathfinder::adjustDestination), 0 6ACF10's
	3 x 3 (RA3Pathfinder::adjustGoalRA3); unset: the default (chosen after the steer / push / t11 runs, DEVLOG) */
Bool goalAdjust3x3( const Object *obj )
{
	const char *e = CSE_LOGIC_ENV("CSE_RA3_GOAL_ADJUST_OLD");
	static const Bool old = e != nullptr && e[0] != 0 ? e[0] == '1' : TRUE;
	return !old && active( obj );
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, IDA round 23 23.2.4) CSE_RA3_GOAL_ADJUST23_OLD: unset, the original's goal adjust as round 23 reads it
	(RA3Pathfinder::adjustGoalRA3v23: 6ACF10 with 69FCF0's test; RA3Pathfinder::adjustGoalNearestRA3: 690F20, before it where the
	original's AIInternalMoveToState enter 817C90 has it) for Red Alert 3's rule set with rules 4's physics or state machine
	on; it comes before D-4 (goalAdjust3x3) and Generals' spiral. =1: those, as before */
Bool goalAdjust23( const Object *obj )
{
	if (obj == nullptr || envOn( CSE_LOGIC_ENV("CSE_RA3_GOAL_ADJUST23_OLD") ))
		return FALSE;
	return CustomSageRules::ruleSetOf( obj ) == CustomSageRules::RULESET_RA3
		&& (CustomSageRules::has( CustomSageRules::FEATURE_NEW_PHYSICS ) || CustomSageRules::has( CustomSageRules::FEATURE_RA3_STATE_MACHINE ));
}

//-------------------------------------------------------------------------------------------------
/** (rules 4, round 23; test16-1, E3) 85's enter and requestPath scan for the nearest cell
	first (690F20, 817C90; 693A00 for the machine's point): the original recording test16-1 (claude_docs/test16_1_decode.md) has a player's move onto
	a dug-in Tank Buster stop at the nearest free cell (-1, 0), 33 and 38 from it, whichever way the Guardian came (round
	23 read 6114D0 as 6ACF10 alone, sh23.c 4929, E1: its 3 x 3 with (-1, -1) first does not match the recording).
	CSE_RA3_GOAL_ADJUST23_NEAREST_OLD=1: 6ACF10 alone (sh23f's first default) */
Bool goalAdjust23Nearest()
{
	return !envOn( CSE_LOGIC_ENV("CSE_RA3_GOAL_ADJUST23_NEAREST_OLD") );
}

//-------------------------------------------------------------------------------------------------
/** (rules 4; IDA round 23 23.2.3: the goal test 69FCF0, sh23.c 1382, E1; 75CE20 / 75CD30: round 18 push.c 2172 / 2383, E1;
	the crush levels 716690 / 716700, capstone on the original's code, E2) 75CE20(obj, other, 2), "obj may crush other", as
	the goal test (69FCF0: RA3Pathfinder::ra3GoalFits), the collision's classifier (76CEB0: classify) and its response (796AA0:
	onCollide) ask it:
	- 75CD30: other not inside a container (its statuses 61 INSIDE_GARRISON / 64 ENCLOSED; ours: contained); obj's crusher
	  level above 0 and above other's crushable level. Both levels with ExtraCrushLevels, as Object::getCrusherLevel /
	  getCrushableLevel already take them (R5.10): the first entry whose model condition the object is in, else the
	  CrusherInfo's own, which is 716700 / 716690's rule (the template's CrusherInfo +0x22c, its list at +0x18 of 8-byte
	  entries, Object+0xA0's model-condition bits; no CrusherInfo: 0 / 127). Then obj moving on its path at a special node (755BD0 with
	  6D3AD0: onSpecialNode) or a quick path from obj to other (6AF940: clientSafeQuickDoesPathExist with obj's locomotors);
	  code 2's last test (other+1232, or the levels again) holds;
	- 75CE20: and other is obj's enemy (6FB8D0 == 0): a neutral or an ally is not crushed here.
	(CSE_RA3_PUSH_CRUSH_OLD: canCrush has 75CD30's first test, obj's status 205 with other's 206, too.) Not mapped with it =1: that one, 75CE20's other+620 0x20 with its
	template's +216 0x1000, 716770's zero cases (template +778, Object+0xB0 / +0x88 bits), the attribute modifiers
	CRUSHER_LEVEL (24) / CRUSHABLE_LEVEL (26) that 716770 / 716800 add (no Red Alert 3 AttributeModifier has them:
	GlobalData/AttributeModifier.xml); without an AI, obj crushes nothing here (no locomotors for the quick path).
	Not Red Alert 3's rule set, or CSE_RA3_EXTRACRUSH_OLD=1: Generals' canCrushOrSquish (TEST_CRUSH_OR_SQUISH when
	squishToo, else TEST_CRUSH_ONLY), as before */
Bool crushes( const Object *obj, const Object *other, Bool squishToo )
{
	if (obj == nullptr || other == nullptr)
		return FALSE;
	const Bool old = envOn( CSE_LOGIC_ENV("CSE_RA3_EXTRACRUSH_OLD") );
	if (old || CustomSageRules::ruleSetOf( obj ) != CustomSageRules::RULESET_RA3)
		return obj->canCrushOrSquish( const_cast<Object *>(other), squishToo ? TEST_CRUSH_OR_SQUISH : TEST_CRUSH_ONLY );
	Bool can = FALSE;
	const RA3ObjectExtension *its = envOn( CSE_LOGIC_ENV("CSE_RA3_PUSH_CRUSH_OLD") ) ? nullptr : RA3ObjectExtension::get( obj );
	if (its != nullptr && !Sage::tiberiumGame() && its->canCrush( other, can ))
	{
		if (!can || (RA3WeaponStatuses::isOn( obj, "UNDER_RUSH_ATTACK" ) && RA3WeaponStatuses::isOn( other, "UNDER_FROZEN" )))
			return can;
		const AIUpdateInterface *his = obj->getAI();
		// (75CD30: 755BD0, and 6D3AD0: at a special node of its path) under way as any other it asks the way too. CSE_RA3_CRUSH_REACH_OLD=1: not
		const Bool asks = ra3Way( CSE_LOGIC_ENV("CSE_RA3_CRUSH_REACH_OLD") );
		return his != nullptr && ((stillMoving( obj ) && his->getPath() != nullptr && (!asks || onSpecialNode( obj ))) ||
			RA3Pathfinder::get()->ra3QuickReach( "crushes", obj, his->getPathfindLocoProps(), obj->getPosition(), other->getPosition() ));
	}
	if (other->isContained())
		return FALSE;
	const UnsignedByte crusher = obj->getCrusherLevel();
	if (crusher == 0 || other->getCrushableLevel() >= crusher)
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return FALSE;
	const Bool onPath = stillMoving( obj ) && ai->getPath() != nullptr;
	if (!onPath && !RA3Pathfinder::get()->ra3QuickReach( "crushes", obj, ai->getPathfindLocoProps(), obj->getPosition(), other->getPosition() ))
		return FALSE;
	// (round 24 C 24.6.1, E1: 75CE20 = 75CD30 && (an UNMANNED VEHICLE || 6FB8D0 == 0)): an UNMANNED vehicle too (rules 4's
	// push part; CSE_RA3_CRUSH_ALLY_OLD=1: enemies only, as before)
	const Bool allyOld = envOn( CSE_LOGIC_ENV("CSE_RA3_CRUSH_ALLY_OLD") );
	if (!allyOld && CustomSageRules::physicsPart( CustomSageRules::PHYS_PUSH, obj ) && other->isDisabledByType( DISABLED_UNMANNED )
		&& other->isKindOf( KINDOF_VEHICLE ))
		return TRUE;
	return obj->getRelationship( other ) == ENEMIES;
}

//-------------------------------------------------------------------------------------------------
Int pathPriority( const Object *obj )
{
	return priorityValue( obj );
}

Bool standsAtGoal( const Object *obj )
{
	// (IDA round 28 B 28.2.1 / 8.7, E1 + E2) 6DD350: the goal cell is the unit's cell. 755F70 is no per-frame update (a
	// module's one-off callback): the goal cell is set to where the unit is only with a new path (70D310 -> 6B3100), on
	// entering the idle-type states (6FB400) and by 7AE860 (setDisabledUntil); a standing unit pushed off its cell does not
	// stand again until then. Ours the same: the goal cell is set as a path is handed over, on the idle's first update and on
	// the stance roots' enter (RA3FsmTable's standHere), never each frame, and by 7AE860 (RA3ObjectExtension)
	// (a unit given no goal yet, spawned and never moved; round 26 B 26.2.2, E1: the original sets the goal
	// cell to the unit's own cell when it is not moving (755F70, the AI's vtable slot 1: 6B3100 -> 6B1B40, mv26.c 3537-3555) and
	// on entering UnitAIIdleState / ParkedState / AimFire / WaitForOccupants (6FB400, mv26.c 4575-4582; ai26.c 12045-12065),
	// so a unit spawned and never moved answers 6DD350 with 1, as here)
	const AIUpdateInterface *ai = obj->getAI();
	// (68C030, E1) and one with no such cell, as what a script makes, does not stand. CSE_RA3_STAND_GOAL_OLD=1, and CSE_RA3_GOAL_CHAIN_OLD=1 (not
	// all have it at birth): it does
	if (RA3Pathfinder::get()->claimsOn())
		return RA3PathGrid::standsOnGoalCell( obj ) || (RA3PathGrid::posClaimOf( obj ) != nullptr && RA3PathGrid::goalClaimOf( obj ) == nullptr &&
			!(ra3Way( CSE_LOGIC_ENV("CSE_RA3_STAND_GOAL_OLD") ) && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_GOAL_CHAIN_OLD") )));
	if (ai != nullptr && ai->getCurPathfindCell()->x >= 0 && ai->getPathfindGoalCell()->x < 0)
		return TRUE;
	return atGoalCell( obj );
}

Bool rules3Up( const Object *obj )
{
	return obj != nullptr && CustomSageRules::ruleSetOf( obj ) == CustomSageRules::RULESET_RA3 && CustomSageRules::version() >= 3;	// RULES_CSE_3
}

//-------------------------------------------------------------------------------------------------
/** (M3 commit D; round 20 A items 2 and 3: 76D470, pause20.c 1235-1267, E1) the path following starts: AI+1080 0 (not
	mapped), AI+1081 1, AI+400 (0x190) 0, AI+1082 (0x43A) 0. The original calls it from the enter of 86 (8136B0) and of
	the other path-following states; ours as a new path is handed to the mover (RA3AIUpdateInterface::ra3MoverNewPath, or
	doRA3MoverStep for a path made another way): after a re-plan that is as 85 gets its path, 37's turn earlier than
	the original (a detour spliced in comes here too: 76F200 clears the same counts then). CSE_RA3_PATHENTER_RESET_OLD=1:
	the counts not cleared (the flag is set all the same: only stillMoving reads it) */
void onPathEnter( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr;
	if (ra3Ai == nullptr || !rules3Up( obj ))
		return;
	RA3PushState &st = ra3Ai->getRA3PushState();
	st.onPathFlag = TRUE;	// (from rules 3 on: stillMoving reads it; the counts below are the push's)
	const Bool resetOld = envOn( CSE_LOGIC_ENV("CSE_RA3_PATHENTER_RESET_OLD") );
	if (resetOld || !active( obj ))
		return;
	if (logs( obj ) && (st.blockCount != 0 || st.blockedMark))
		say( obj, nullptr, -1, "path entered (76D470): blocked count cleared, it was", (Real)st.blockCount );
	st.blockCount = 0;
	st.blockedMark = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (M3 commit D; round 20 A 20.1.1 / 20.2.1: 6D9320, pause20.c 151-158, E1) the move ended (86's exit 802FD0, the move
	root's 7F6D30; ours: AIUpdateInterface::friend_endingMove and onMoveStateExit): AI+1081 0 (so after a status 201 the
	unit is not "moving" by it while it re-plans: stillMoving), AI+324 0; AI+1080 1 and AI+496 0 not mapped */
void onMoveEnd( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr;
	if (ra3Ai == nullptr)
		return;
	RA3PushState &st = ra3Ai->getRA3PushState();
	st.onPathFlag = FALSE;
	st.formationPrio = 0;
}

//-------------------------------------------------------------------------------------------------
/** (M3 commit D; round 20 A 20.2.1 and item 5: 6D92E0, prio20.c 765-768, E1) AI+324: 54E780 sets it as a formation is
	assigned (each member its entry's +32: 550C00 gives row r of the layout rows + 1 - r, round 21 B 21.5.4, E2 + E1), 54E810 swaps it with the slot,
	82AD10 / 82B180 keep it round a re-issued move (ours: set after each member's move is issued, as issuing it ends the
	old move, 6D9320: GameLogicDispatch.cpp, the plain move's auto formation and the move dragged to face).
	CSE_RA3_FORMPRIO_OFF=1: 0 */
void setFormationPriority( Object *obj, Int prio )
{
	const Bool off = envOn( CSE_LOGIC_ENV("CSE_RA3_FORMPRIO_OFF") );
	if (RA3AIUpdateInterface *ra3Ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr)
		ra3Ai->getRA3PushState().formationPrio = off ? 0 : prio;
}

//-------------------------------------------------------------------------------------------------
/** (M3 commit C; round 19 A corrections 3 and 6) 7D9F10's first part (aiupd.c 391-392, E1): 7D9F99 clears AI+0x1A9;
	then 7560C0 (aiupd.c 511-600, E1) culls the ignore table (AI+1140): an entry goes when its ID is 0, its object is gone,
	its count (2 x 15, one off each AI update) runs out, or its object is more than 1.0 from where 76F100 saw it (XY, the
	squares' sum above 1: 583-587). The count as our frames: the update of frame until - 1 is its last, and until goes on by the frames its AI
	slept through (CSE_RA3_AVOID_COUNT_OLD=1: not). So "2 s" holds only for one standing still. stalledOn's entries (ours, off in a rules-4 game: not flagged; 76F100 always
	flags) only by time, as before. CSE_RA3_IGNORE_CULL_OLD=1: no cull (the entries end by time alone) */
void aiUpdateBefore( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr;
	if (ra3Ai == nullptr)
		return;
	RA3PushState &st = ra3Ai->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (Sage::tiberiumGame() || envOn( CSE_LOGIC_ENV("CSE_RA3_PART_CONTACT_OLD") ))
	{
		// (r28 A 6.6, e4_r28) the step's start for the contact bound; old entries pruned now and then
		static UnsignedInt s_lastFrame = 0;
		if (now < s_lastFrame)
			s_prePos.clear();	// (a new game)
		s_lastFrame = now;
		const PrePos pp = { now, obj->getPosition()->x, obj->getPosition()->y };
		s_prePos[obj->getID()] = pp;
		if ((now & 255) == 0)
			for (std::map<ObjectID, PrePos>::iterator it = s_prePos.begin(); it != s_prePos.end();)
				it = it->second.frame + 2 < now ? s_prePos.erase( it ) : ++it;
	}
	st.gaveUp = FALSE;
	const Bool cullOld = envOn( CSE_LOGIC_ENV("CSE_RA3_IGNORE_CULL_OLD") );
	st.countsUpdates = !cullOld && ra3Way( CSE_LOGIC_ENV("CSE_RA3_AVOID_COUNT_OLD") );
	const UnsignedInt slept = st.lastUpdate != 0 && now > st.lastUpdate + 1 ? now - st.lastUpdate - 1 : 0;
	st.lastUpdate = now;
	if (cullOld)
		return;
	if (st.countsUpdates && slept > 0)
		for (RA3PushState::Ignore &e : st.ignore)
			if (e.flagged)
				e.until += slept;
	for (size_t i = 0; i < st.ignore.size();)
	{
		const RA3PushState::Ignore &e = st.ignore[i];
		Bool drop = FALSE;
		if (e.flagged)
		{
			const Object *o = e.id != 0 ? TheGameLogic->findObjectByID( (ObjectID)e.id ) : nullptr;
			drop = o == nullptr || now + 1 >= e.until;
			if (!drop)
			{
				const Real dy = o->getPosition()->y - e.y, dx = o->getPosition()->x - e.x;
				drop = dy * dy + dx * dx > 1.0f;
			}
			if (drop && logs( obj ))
				say( obj, o, -1, "ignore entry culled, id", (Real)e.id );
		}
		if (drop)
			st.ignore.erase( st.ignore.begin() + i );
		else
			++i;
	}
}

//-------------------------------------------------------------------------------------------------
/** 7D9F10, Red Alert 3's AI update, its parts for the pushing after the machine and the move (M3 commit C, aiupd.c
	466-491 after 7215B0, the move, whose sleep is taken with the machine's as Generals' doLocomotor's; before, with
	AI+0x1A9's clearing before the machine; round 17 fresh check and round 18,
	E1 / E2 machine code): 7D9F99 clears AI+0x1A9 (a detour tried this frame: 76F200 sets it again when it runs); then
	7DA19C-7DA1DF the pause (73B040) counted down, a frame each, ended early once the point a footprint ahead on its path
	is free (6EF670 aheadPoint, 69D240 pointFree, my ignore table's units not counted); then 7DA1E4-7DA240 the cap behind
	another (AI+0x1A8 = 2) counted down, and at 0 let go (Loc36 -1) only with that point free, else 2 again (template
	+0xC0 bit 14, which skips that test, not mapped). test12 (E3): of two merging the straight one restarts once the other
	is 55-60 away (D). Ours: when a pause after a failed detour (76F200's 2) ends, that unit is ignored for 2 s (off in a rules-4
	game: see repath) */
void aiUpdateAfter( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = obj != nullptr ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr;
	if (ra3Ai == nullptr)
		return;
	RA3PushState &st = ra3Ai->getRA3PushState();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (st.pausing)
	{
		if (ra3Ai->getRA3Mover() != nullptr)
			ra3Ai->getRA3Mover()->ra3Paused( now );
		if (st.pauseFrames > 0)
			--st.pauseFrames;
		// (M3 commit D, round 20 A item 10: checked) 69D240 with flag 1 (query bit 0x40, goal20.c 1062-1070) leaves out only
		// the units of my ignore table (69BBF0, goal20.c 126); moving units count, as here (a cell's unit, moving or not)
		// (IDA round 28 A 6.4, e4_r28) rules 4 on Red Alert 3's cells: 69D240 (ra3CanStandAt) at that point; aheadFree
		const Bool early = st.pauseFrames > 0 && aheadFree( obj );
		if (st.pauseFrames <= 0 || early)
		{
			st.pausing = FALSE;
			st.pauseFrames = 0;
			if (st.stalledOn != 0)
			{
				st.addIgnore( st.stalledOn, now + 2 * kFrames, now, FALSE );
				if (logs( obj ))
					say( obj, nullptr, 2, "ignores the one it could not get round, id", (Real)st.stalledOn );
				st.stalledOn = 0;
			}
			if (logs( obj ))
				say( obj, nullptr, -1, early ? "pause ends early" : "pause ends" );
		}
	}
	if (st.capReason > 0 && --st.capReason == 0)
	{
		// (e9_stand; IDA round 29 B 29.2.3 (1), E2: 7DA1E4-7DA240) rules 4: template +0xC0 bit 14 (KindOf 14 AIRCRAFT) lets go
		// at once, else 69D240(obj, the point ahead, 1) (ra3CanStandAt, on Red Alert 3's cells); CSE_RA3_CANSTAND_OLD=1:
		// pointFree, as before
		const Bool standNew = !RA3Pathfinder::ra3CanStandOld() && RA3Pathfinder::ra3E1R4( obj );
		Bool freeAhead;
		if (standNew && obj->isKindOf( KINDOF_AIRCRAFT ))
			freeAhead = TRUE;
		else if (standNew && onGrid20R4( obj ))
			freeAhead = RA3Pathfinder::get()->ra3CanStandAt( obj, aheadPoint( obj ), TRUE );
		else
			freeAhead = pointFree( obj, aheadPoint( obj ), TRUE );
		if (!freeAhead)
		{
			st.capReason = 2;
			if (logs( obj ))	// (M3 commit D, round 20 A item 10: t12_merge b's late start)
				say( obj, nullptr, 4, "cap kept: the point ahead is not free" );
		}
		else
		{
			setCap( obj, -1.0f );
			if (logs( obj ))
				say( obj, nullptr, 4, "cap released" );
		}
	}
}

//-------------------------------------------------------------------------------------------------
void onFollowPathExit( Object *obj )
{
	RA3AIUpdateInterface *ai = obj != nullptr ? RA3AIUpdateInterface::fromAI( obj->getAI() ) : nullptr;
	if (ai != nullptr && ra3Way( CSE_LOGIC_ENV("CSE_RA3_PUSH_FILTERS_OLD") ))
		ai->getRA3PushState().yieldRefused = FALSE;
}

//-------------------------------------------------------------------------------------------------
Bool attacksOnItsWay( const Object *obj )
{
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ai->getMachineStateID() == RA3States::ATTACK_MOVE_TO && !obj->isKindOf( KINDOF_AIRCRAFT );
}

Object *victimOnItsWay( const Object *obj )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	return ai != nullptr && attacksOnItsWay( obj ) ? ai->ra3ChosenTarget() : nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool moveExitSteps()
{
	return ra3Way( CSE_LOGIC_ENV("CSE_RA3_MOVEEXIT_STEPS_OLD") );
}

//-------------------------------------------------------------------------------------------------
void onMoveStateExit( Object *obj )
{
	RA3AIUpdateInterface *ra3Ai = (obj != nullptr && active( obj )) ? RA3AIUpdateInterface::fromAI(obj->getAI()) : nullptr;
	if (ra3Ai == nullptr)
		return;
	setCap( obj, -1.0f );
	// (802FD0, 80BA70, E1) no more than that here: whom it met (AI+1136) and what the cap was for (AI+424) stay (76F200, 7861C0 and 76CCC0
	// alone write them, E2), and it is 86 and the root that end the move (6D9320: friend_endingMove).
	// CSE_RA3_MOVEEXIT_STEPS_OLD=1: all three here, as before
	if (moveExitSteps())
		return;
	RA3PushState &st = ra3Ai->getRA3PushState();
	st.obstacle = 0;
	st.capReason = 0;
	onMoveEnd( obj );	// (M3 commit D) 6D9320's AI+1081 / AI+324 (friend_endingMove does it too)
}

}
