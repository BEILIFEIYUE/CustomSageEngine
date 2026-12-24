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
#include "Common/Xfer.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/TerrainLogic.h"

//-----------------------------------------------------------------------------------
Path *Path::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return newInstance(RA3Path);
	return newInstance(Path);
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
/** (P-D PF-04) 2: the curved flag; written only with the curve in the path on (rules 4, GGC_RA3_RING2_CURVE_OLD unset:
	* RA3Pathfinder::ra3Ring2CurveOn), else 1 as before; a version-1 save: not curved */
XferVersion RA3Path::getXferVersion( Bool load ) const
{
	return load || RA3Pathfinder::ra3Ring2CurveOn() ? 2 : 1;
}

void RA3Path::xferExtension( Xfer *xfer, XferVersion version )
{
	xfer->xferBool(&m_ra3Curved);
}

// OpenCNC (rules 4, the four-switch package B; r32 B R32-06 1-3, E1: gp27.c 10354) 691A70 on the optimized chain from the
// cursor, its float steps as the mover's (RA3MoverPath::sampleAhead); the special nodes (rec+0x60 1 / 3) not mapped here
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

// (B; r32 B R32-06 4, E1 + E2: gp27.asm 69D770, 1e10 / 0.1 / 0.2) the cursor to P's segment: from the cursor on only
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

// OpenCNC (rules 4, P-D PF-04; goal20.c 6AD3A0, ns25.c 698B70 / 698A40) the curve into the path: the nodes before it become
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
