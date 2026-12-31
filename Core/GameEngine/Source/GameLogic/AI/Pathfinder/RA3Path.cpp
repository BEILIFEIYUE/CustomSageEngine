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

// FILE: RA3Path.cpp
// Desc: Red Alert 3's path (RA3Path.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/TerrainLogic.h"

//-----------------------------------------------------------------------------------
/// Ours: which game's path. (Red Alert 3's own: 6AD3A0's this)
Path *Path::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return newInstance(RA3Path);
	return newInstance(ZHPath);
}

//-----------------------------------------------------------------------------------
RA3Path::RA3Path():
m_ra3Cursor(nullptr),
m_ra3CursorT(0.0f),
m_ra3Ring2Done(FALSE),
m_ra3Ring2From(nullptr),
m_ra3SeedCursor(nullptr),
m_ra3SeedT(0.0f),
m_ra3Raw(nullptr),
m_ra3Curved(FALSE),
m_ra3Serial(0)
{
}

//-----------------------------------------------------------------------------------
RA3Path::~RA3Path()
{
	if (m_ra3Raw != nullptr)	// (P-D PF-04) the +0x44 copy, its nodes with it
		deleteInstance( m_ra3Raw );
}

//-----------------------------------------------------------------------------------
/** (P-D PF-04) 2: the curved flag; written only with the curve in the path on (rules 4, CSE_RA3_RING2_CURVE_OLD unset:
	* RA3Pathfinder::ra3Ring2CurveOn), else 1 as before; a version-1 save: not curved. 3: how far along it is (6A3F80, E1: +24, +36, +40, +29, +30, +33, and
	* its request's +56). CSE_RA3_PATH_SAVE_OLD=1, and Command & Conquer 3's: 2, its cursor at the head and ring 2's work begun again, as before */
XferVersion RA3Path::getXferVersion( Bool load ) const
{
	if (load)
		return 3;
	return RA3Pathfinder::ra3Ring2CurveOn() ? (RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_SAVE_OLD") ) ? 3 : 2) : 1;
}

void RA3Path::xferNode( Xfer *xfer, PathNode *&node, Bool takes )
{
	Int place = -1, i = 0;
	for (PathNode *n = m_path; n != nullptr && place < 0; n = n->getNext(), ++i)
		if (n == node)
			place = i;
	xfer->xferInt( &place );
	if (!takes)
		return;
	node = place >= 0 ? m_path : nullptr;
	for (i = 0; i < place && node != nullptr; ++i)
		node = node->getNext();
}

void RA3Path::xferExtension( Xfer *xfer, XferVersion version )
{
	xfer->xferBool(&m_ra3Curved);
	if (version < 3)
		return;
	const Bool takes = xfer->getXferMode() == XFER_LOAD && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_SAVE_OLD") );
	const auto flag = [&]( Bool &member ) { Bool v = member; xfer->xferBool( &v ); if (takes) member = v; };
	xferNode( xfer, m_ra3Cursor, takes );
	Real t = m_ra3CursorT;
	xfer->xferReal( &t );
	if (takes)
		m_ra3CursorT = t;
	xferNode( xfer, m_ra3Ring2From, takes );
	flag( m_ra3Ring2Done );
	flag( m_ra3Ring2Changed );
	flag( m_ra3BrakesFirst );
	flag( m_ra3LineMoving );
}

/** 691F30 (E1): what an aircraft has yet to fly: of each leg from the head on, how far its end is ahead along it; a leg whose end it has passed
	does not count, one of no length is passed over with 0. goalPos: the end of the first leg that counts (none: of the last).
	CSE_RA3_FLIGHTDIST_SUM_OLD=1: the same with each leg made a unit first, as before. CSE_RA3_FLIGHTDIST_OLD=1, and Command & Conquer 3 (its own,
	5E93D8, not read): Zero Hour's */
Real RA3Path::computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos )
{
	const char *asBefore = CSE_LOGIC_ENV("CSE_RA3_FLIGHTDIST_OLD");
	const char *sumAsBefore = CSE_LOGIC_ENV("CSE_RA3_FLIGHTDIST_SUM_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || (asBefore != nullptr && asBefore[0] == '1') || (sumAsBefore != nullptr && sumAsBefore[0] == '1'))
		return oldFlightDistToGoal( pos, goalPos );
	if (m_path == nullptr)
	{
		goalPos.zero();
		return 0.0f;
	}
	goalPos = *m_path->getPosition();
	Real left = 0.0f;
	Bool noneAhead = TRUE;
	const PathNode *from = m_path;
	for (const PathNode *to = from->getNextOptimized(); to != nullptr; from = to, to = to->getNextOptimized())
	{
		const Coord3D &a = *from->getPosition(), &b = *to->getPosition();
		if (noneAhead)
			goalPos = b;
		const Real legX = b.x - a.x, legY = b.y - a.y;
		const Real square = legX * legX + legY * legY;
		Real ahead = 0.0f;
		if (square > 0.0001f)
		{
			const Real scale = (Real)(1.0 / sqrt( (double)square ));
			ahead = legX * scale * (b.x - pos->x) + scale * legY * (b.y - pos->y);
			if (ahead < 0.0f)
				continue;
		}
		left = ahead + left;
		noneAhead = FALSE;
	}
	return left;
}

// CustomSageEngine (rules 4, the four-switch package B; r32 B R32-06 1-3, E1: gp27.c 10354) 691A70 on the optimized chain from the
// cursor, its float steps as the mover's (RA3MoverPath::sampleAhead)
void RA3Path::ra3Lookahead( Real R, Coord3D &out )
{
	float a3 = R;
	if (a3 < 0.1f)
		a3 = 0.1f;
	if (m_path == nullptr)
	{
		out.zero();
		return;
	}
	PathNode *n = m_ra3Cursor != nullptr ? m_ra3Cursor : m_path;
	float frac = m_ra3CursorT;
	float v15 = 0.0f;
	for (;;)
	{
		if (n->getNextOptimized() == nullptr)
		{
			out = *(m_pathTail != nullptr ? m_pathTail : n)->getPosition();
			return;
		}
		const Coord3D &a = *n->getPosition(), &b = *n->getNextOptimized()->getPosition();
		const double dx = (double)b.x - (double)a.x;
		const double dy = (double)b.y - (double)a.y;
		v15 = (float)sqrt(dx * dx + dy * dy);
		const float v16 = (1.0f - frac) * v15;
		if (v16 >= a3)
			break;
		a3 = a3 - v16;
		n = n->getNextOptimized();
		frac = 0.0f;
	}
	const Coord3D &a = *n->getPosition(), &b = *n->getNextOptimized()->getPosition();
	const float t = 1.0f / v15 * a3 + frac;
	out.x = a.x + t * (b.x - a.x);
	out.y = a.y + (b.y - a.y) * t;
	out.z = a.z + (b.z - a.z) * t;
}

// (Red Alert 3 1.12: 691DA0, E1) whether what is left of the way, from the cursor on, comes within r of p, in three dimensions
Bool RA3Path::ra3PassesWithin( const Coord3D &p, Real r )
{
	const PathNode *a = ra3CursorNode();
	if (a == nullptr)
		return FALSE;
	// (E2: 691DE0-691F09) its sums in its order, and times 1 / length: the last bits. CSE_RA3_PASSES_BITS_OLD=1: divided by the length, x first, as before
	const Bool bits = RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PASSES_BITS_OLD") );
	for (const PathNode *b = a->getNextOptimized(); b != nullptr; a = b, b = b->getNextOptimized())
	{
		const Coord3D &s = *a->getPosition();
		if (bits)
		{
			const Real vx = b->getPosition()->x - s.x, vy = b->getPosition()->y - s.y, vz = b->getPosition()->z - s.z;
			const Real l2 = vz * vz + vy * vy + vx * vx;
			if (l2 < 0.0001f)
				continue;
			const Real len = sqrtf( l2 ), one = 1.0f / len;
			const Real ux = one * vx, uy = vy * one, uz = vz * one;
			Real t = (p.z - s.z) * uz + (p.y - s.y) * uy + (p.x - s.x) * ux;
			if (0.0f > t)
				t = 0.0f;
			else if (t > len)
				t = len;
			const Real dx = ux * t + s.x - p.x, dy = uy * t + s.y - p.y, dz = uz * t + s.z - p.z;
			if (r * r >= dz * dz + dy * dy + dx * dx)
				return TRUE;
			continue;
		}
		Real ux = b->getPosition()->x - s.x, uy = b->getPosition()->y - s.y, uz = b->getPosition()->z - s.z;
		const Real l2 = ux * ux + uy * uy + uz * uz;
		if (l2 < 0.0001f)
			continue;
		const Real len = sqrtf( l2 );
		ux /= len;
		uy /= len;
		uz /= len;
		Real t = (p.x - s.x) * ux + (p.y - s.y) * uy + (p.z - s.z) * uz;
		if (t < 0.0f)
			t = 0.0f;
		else if (t > len)
			t = len;
		const Real dx = s.x + ux * t - p.x, dy = s.y + uy * t - p.y, dz = s.z + uz * t - p.z;
		if (dx * dx + dy * dy + dz * dz <= r * r)
			return TRUE;
	}
	return FALSE;
}

/// 69D770 (E1)
Bool RA3Path::ra3UpdateCursor( const Coord3D &P, Bool opt )
{
	if (m_path == nullptr)
		return FALSE;
	if (m_ra3Cursor == nullptr)
		m_ra3Cursor = m_path;
	PathNode *n = m_ra3Cursor;
	float best = 1.0e10f, bt = 0.0f;
	PathNode *bn = nullptr;
	if (n->getNextOptimized() == nullptr)
		return FALSE;
	do
	{
		PathNode *e = opt ? n->getNextOptimized() : n->getNext();
		if (e == nullptr)
			break;
		const float dx = e->getPosition()->x - n->getPosition()->x;
		const float dy = e->getPosition()->y - n->getPosition()->y;
		const float l2 = dy * dy + dx * dx;
		float t = 0.0f;
		if (l2 != 0.0f)
		{
			t = ((P.y - n->getPosition()->y) * dy + (P.x - n->getPosition()->x) * dx) / l2;
			if (t < 0.0f)
				t = 0.0f;
			else if (t > 1.0f)
				t = 1.0f;
		}
		const float ey = (dy * t + n->getPosition()->y) - P.y;
		const float ex = (dx * t + n->getPosition()->x) - P.x;
		const float d2 = ey * ey + ex * ex;
		if (d2 < best)
		{
			best = d2 + 0.1f;
			bn = n;
			bt = t;
		}
		else if (best < 0.2f)
			break;
		n = opt ? n->getNextOptimized() : n->getNext();
	} while (n != nullptr && n->getNextOptimized() != nullptr);
	if (bn == nullptr)
		return FALSE;
	m_ra3CursorT = bt;
	m_ra3Cursor = bn;
	return TRUE;
}

// (B; r32 B section 6, E1: 6B4830 -> 69D770 on the +0x44 copy, whose next and nextOpt are linear: here the next links) the
// seed cursor to P's piece of the raw chain, from the seed cursor on (a tie: the later piece); speed 0 (no ring)
Bool RA3Path::ra3UpdateSeedCursor( const Coord3D &P )
{
	// (P-D PF-04) the curve in the path: the seed cursor on the +0x44 copy (6B4830's 69D770 on it), from its head
	if (m_ra3SeedCursor == nullptr && m_ra3Raw != nullptr && m_ra3Raw->m_path != nullptr)
		m_ra3SeedCursor = m_ra3Raw->m_path;
	if (m_path == nullptr)
		return FALSE;
	if (m_ra3SeedCursor == nullptr)
		m_ra3SeedCursor = m_path;
	PathNode *n = m_ra3SeedCursor;
	float best = 1.0e10f, bt = 0.0f;
	PathNode *bn = nullptr;
	if (n->getNext() == nullptr)
		return FALSE;
	do
	{
		PathNode *e = n->getNext();
		const float dx = e->getPosition()->x - n->getPosition()->x;
		const float dy = e->getPosition()->y - n->getPosition()->y;
		const float l2 = dy * dy + dx * dx;
		float t = 0.0f;
		if (l2 != 0.0f)
		{
			t = ((P.y - n->getPosition()->y) * dy + (P.x - n->getPosition()->x) * dx) / l2;
			if (t < 0.0f)
				t = 0.0f;
			else if (t > 1.0f)
				t = 1.0f;
		}
		const float ey = (dy * t + n->getPosition()->y) - P.y;
		const float ex = (dx * t + n->getPosition()->x) - P.x;
		const float d2 = ey * ey + ex * ex;
		if (d2 < best)
		{
			best = d2 + 0.1f;
			bn = n;
			bt = t;
		}
		else if (best < 0.2f)
			break;
		n = n->getNext();
	} while (n != nullptr && n->getNext() != nullptr);
	if (bn == nullptr)
		return FALSE;
	m_ra3SeedT = bt;
	m_ra3SeedCursor = bn;
	return TRUE;
}

// (B; r32 B R32-06 5, E1: 698960 / 68C720) from P to the cursor's next optimized node, then along the optimized chain
Real RA3Path::ra3LenFromCursor( const Coord3D &P )
{
	PathNode *c = m_ra3Cursor != nullptr ? m_ra3Cursor : m_path;
	PathNode *m = c != nullptr ? c->getNextOptimized() : nullptr;
	if (c == nullptr || m == nullptr || c == m)
		return 0.0f;
	auto d = []( const Coord3D &a, const Coord3D &b ) -> Real
	{
		const Real dx = (Real)fabs( a.x - b.x ), dy = (Real)fabs( a.y - b.y );
		return dx > dy ? dx + 0.25f * dy : dy + 0.25f * dx;
	};
	Real L = d( *m->getPosition(), P );
	for (PathNode *a = m; a->getNextOptimized() != nullptr; a = a->getNextOptimized())
		L += d( *a->getPosition(), *a->getNextOptimized()->getPosition() );
	return L;
}

/// Ours: a path the original makes without 6ADDD0 (the straight ones, 7866A0) or 6AD3A0 (the curve) is not to go through ours
void RA3Path::ra3KeepAsIs( Bool ring2 )
{
	for (PathNode *n = m_path; n != nullptr; n = n->getNext())
		n->setNextOptimized( n->getNext() );
	m_isOptimized = TRUE;
	m_ra3Curved = TRUE;
	m_ra3Ring2Done = !ring2;
	++m_ra3Serial;
}

// CustomSageEngine (rules 4, P-D PF-04; goal20.c 6AD3A0, ns25.c 698B70 / 698A40) the curve into the path: the nodes before it become
// the +0x40 / +0x44 copy (moved, not copied: their links and any seed pointer stay good), the chain the curve's points, +0
// and +8 linear (698A40 with the path's +28 set), each its +28 (canOptimize); the cursor the head, t 0; ring 2 anew
void RA3Path::ra3TakeCurve( const Coord3D *pos, const Int *layer, const unsigned char *canOpt, Int count, PathNode **out )
{
	if (count <= 0)
		return;
	if (!m_ra3Curved)
	{
		if (m_ra3Raw != nullptr)
			deleteInstance( m_ra3Raw );
		m_ra3Raw = newInstance(RA3Path);
		m_ra3Raw->m_path = m_path;
		m_ra3Raw->m_pathTail = m_pathTail;
		m_ra3Raw->m_isOptimized = m_isOptimized;
	}
	else
	{
		PathNode *next = nullptr;
		for (PathNode *n = m_path; n != nullptr; n = next)
		{
			next = n->getNext();
			deleteInstance( n );
		}
	}
	m_path = nullptr;
	m_pathTail = nullptr;
	for (Int i = 0; i < count; ++i)
	{
		PathNode *n = newInstance(PathNode);
		n->setPosition( &pos[i] );
		n->setLayer( (PathfindLayerEnum)layer[i] );
		n->setCanOptimize( canOpt[i] != 0 );
		if (m_pathTail == nullptr)
			m_path = n;
		else
			m_pathTail->append( n );
		m_pathTail = n;
		out[i] = n;
	}
	for (PathNode *n = m_path; n != nullptr; n = n->getNext())
		n->setNextOptimized( n->getNext() );
	m_isOptimized = TRUE;
	m_ra3Curved = TRUE;
	++m_ra3Serial;
	m_ra3Cursor = nullptr;
	m_ra3CursorT = 0.0f;
	m_ra3Ring2Done = FALSE;
	m_ra3Ring2From = nullptr;
	m_cpopValid = FALSE;
	m_cpopRecentStart = nullptr;
}
