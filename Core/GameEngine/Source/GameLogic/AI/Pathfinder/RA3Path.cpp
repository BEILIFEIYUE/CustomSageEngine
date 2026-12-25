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

void RA3Path::optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked )
{
	PathNode *node, *anchor;

	// start with first node in the path
	anchor = getFirstNode();

	Bool firstNode = true;
	PathfindLayerEnum firstLayer = anchor->getLayer();

	// backwards.

	//
	// For each node in the path, check LOS from last node in path, working forward.
	// When a clear LOS is found, keep the resulting straight line segment.
	//
	while( anchor != getLastNode() )
	{
		// find the farthest node in the path that has a clear line-of-sight to this anchor
		Bool optimizedSegment = false;
		PathfindLayerEnum layer = anchor->getLayer();
		PathfindLayerEnum curLayer = anchor->getLayer();
		Int count = 0;
		const Int ALLOWED_STEPS = 3; // we can optimize 3 steps to or from a bridge.  Otherwise, we need to insert a point. jba.
		for (node = anchor->getNext(); node->getNext(); node=node->getNext()) {
			count++;
			if (curLayer==LAYER_GROUND) {
				if (node->getLayer() != curLayer) {
					layer = node->getLayer();
					curLayer = layer;
					if (count > ALLOWED_STEPS) break;
				}
			}	else {
				if (node->getNext()->getLayer() != curLayer) {
					if (count > ALLOWED_STEPS) break;
				}
			}
			curLayer = node->getLayer();
			if (node->getCanOptimize()==false) {
				break;
			}
		}
		if (firstNode) {
			layer = firstLayer;
			firstNode = false;
		}
		//PathfindLayerEnum curLayer = LAYER_GROUND;
		for( ; node != anchor; node = node->getPrevious() )
		{
			Bool isPassable = false;
			if (TheAI->pathfinder()->isLinePassable( obj, acceptableSurfaces, layer, *anchor->getPosition(),
				*node->getPosition(), blocked, false))
			{
				isPassable = true;
			}
			PathfindCell* cell = TheAI->pathfinder()->getCell( layer, node->getPosition());
			if (cell && cell->getType()==PathfindCell::CELL_CLIFF && !cell->getPinched()) {
				isPassable = true;
			}
			// Horizontal, diagonal, and vertical steps are passable.
			if (!isPassable) {
				Int dx = node->getPosition()->x - anchor->getPosition()->x;
				Int dy = node->getPosition()->y - anchor->getPosition()->y;
				Bool mightBePassable = false;
				if (IABS(dx)==PATHFIND_CELL_SIZE && IABS(dy)==PATHFIND_CELL_SIZE) {
					isPassable = true;
				}
				PathNode *tmpNode;
				if (dx==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						if (dx!=0) mightBePassable = false;
					}
				}
				if (dy==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=0) mightBePassable = false;
					}
				}
				if (dx == dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=dx) mightBePassable = false;
					}
				}
				if (dx == -dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=-dx) mightBePassable = false;
					}
				}
				if (mightBePassable) {
					isPassable = true;
				}
			}
			if (isPassable)
			{
				// anchor can directly see this node, make it next in the optimized path
				anchor->setNextOptimized( node );
				anchor = node;
				optimizedSegment = true;
				break;
			}
		}

		if (optimizedSegment == false)
		{
			// for some reason, there is no clear LOS between the anchor node and the very next node
			anchor->setNextOptimized( anchor->getNext() );
			anchor = anchor->getNext();
		}
	}

	// the path has been optimized
	m_isOptimized = true;
}

/// (0.1 is the same place)
static Bool ra3ReallyClose(const Coord3D& a, const Coord3D& b)
{
	return fabs(a.x-b.x) <= 0.1f && fabs(a.y-b.y) <= 0.1f && fabs(a.z-b.z) <= 0.1f;
}

void RA3Path::computePointOnPath(
	const Object* obj,
	const PathfindLocoProps& locomotorSet,
	const Coord3D& pos,
	ClosestPointOnPathInfo& out
)
{

	out.layer = LAYER_GROUND;
	out.posOnPath.zero();
	out.distAlongPath = 0;

	if (m_path == nullptr)
	{
		m_cpopValid = false;
		return;
	}
	out.layer = m_path->getLayer();

	if (m_cpopValid && m_cpopCountdown>0 && ra3ReallyClose(pos, m_cpopIn))
	{
		out = m_cpopOut;
		m_cpopCountdown--;
		return;
	}
	m_cpopCountdown = MAX_CPOP;

	// default pathPos to end of the path
	out.posOnPath = *getLastNode()->getPosition();

	const PathNode* closeNode = nullptr;
	Coord2D toPos;
	Real closeDistSqr = 99999999.9f;
	Real totalPathLength = 0.0f;
	Real lengthAlongPathToPos = 0.0f;

	//
	// Find the closest segment of the path
	//
	const PathNode* prevNode = m_path;
	Coord2D segmentDirNorm;
	Real segmentLength;

	// note that the seg dir and len returned by this is the dist & vec from 'prevNode' to 'node'
	for ( const PathNode* node = prevNode->getNextOptimized(&segmentDirNorm, &segmentLength);
				node != nullptr;
				node = node->getNextOptimized(&segmentDirNorm, &segmentLength) )
	{
		const Coord3D* prevNodePos = prevNode->getPosition();
		const Coord3D* nodePos = node->getPosition();

		// compute vector from start of segment to pos
		toPos.x = pos.x - prevNodePos->x;
		toPos.y = pos.y - prevNodePos->y;

		// compute distance projection of 'toPos' onto segment
		Real alongPathDist = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;

		Coord3D pointOnPath;
		if (alongPathDist < 0.0f)
		{
			// projected point is before start of segment, use starting point
			alongPathDist = 0.0f;
			pointOnPath = *prevNodePos;
		}
		else if (alongPathDist > segmentLength)
		{
			// projected point is beyond end of segment, use end point
			if (node->getNextOptimized() == nullptr)
			{
				alongPathDist = segmentLength;
				pointOnPath = *nodePos;
			}
			else
			{
				// beyond the end of this segment, skip this segment
				// if bend is sharp, start of next segment will grab this point
				// if bend is gradual, the point will project into the next segment
				totalPathLength += segmentLength;
				prevNode = node;
				continue;
			}
		}
		else
		{
			// projected point is on this segment, compute it
			pointOnPath.x = prevNodePos->x + alongPathDist * segmentDirNorm.x;
			pointOnPath.y = prevNodePos->y + alongPathDist * segmentDirNorm.y;
			pointOnPath.z = 0;
		}

		// compute distance to point on path, and track the closest we've found so far
		Coord2D offset;
		offset.x = pos.x - pointOnPath.x;
		offset.y = pos.y - pointOnPath.y;

		Real offsetDistSqr = offset.x*offset.x + offset.y*offset.y;
		if (offsetDistSqr < closeDistSqr)
		{
			closeDistSqr = offsetDistSqr;
			closeNode = prevNode;
			out.posOnPath = pointOnPath;

			lengthAlongPathToPos = totalPathLength + alongPathDist;
		}

		// add this segment's length to find total path length
		/// @todo Precompute this and store in path
		totalPathLength += segmentLength;
		prevNode = node;
	}

	//
	// Compute the goal movement position for this agent
	//
	if (closeNode && closeNode->getNextOptimized())
	{
		// note that the seg dir and len returned by this is the dist & vec from 'closeNode' to 'closeNext'
		const PathNode* closeNext = closeNode->getNextOptimized(&segmentDirNorm, &segmentLength);
		const Coord3D* nextNodePos = closeNext->getPosition();
		const Coord3D* closeNodePos = closeNode->getPosition();

		const PathNode* closePrev = closeNode->getPrevious();
		if (closePrev && closePrev->getLayer() > LAYER_GROUND)
		{
			out.layer = closeNode->getLayer();
		}
		if (closeNode->getLayer() > LAYER_GROUND)
		{
			out.layer = closeNode->getLayer();
		}

		if (closeNext->getLayer() > LAYER_GROUND)
		{
			out.layer = closeNext->getLayer();
		}

		// compute vector from start of segment to pos
		toPos.x = pos.x - closeNodePos->x;
		toPos.y = pos.y - closeNodePos->y;

		// compute distance projection of 'toPos' onto segment
		Real alongPathDist = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;

		// we know this is the closest segment, so don't allow farther back than the start node
		if (alongPathDist < 0.0f)
			alongPathDist = 0.0f;

		// compute distance of point from this path segment
		Real toDistSqr = sqr(toPos.x) + sqr(toPos.y);
		Real offsetDistSq = toDistSqr - sqr(alongPathDist);
		Real offsetDist = (offsetDistSq <= 0.0) ? 0.0 : sqrt(offsetDistSq);

		// If we are basically on the path, return the next path node as the movement goal.
		// However, the farther off the path we get, the movement goal becomes closer to our
		// projected position on the path.  If we are very far off the path, we will move
		// directly towards the nearest point on the path, and not the next path node.
		const Real maxPathError = 3.0f * PATHFIND_CELL_SIZE_F;
		const Real maxPathErrorInv = 1.0 / maxPathError;
		Real k = offsetDist * maxPathErrorInv;
		if (k > 1.0f)
			k = 1.0f;

		Bool gotPos = false;
		if (TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos, *nextNodePos,
			false, true ))
		{
			out.posOnPath = *nextNodePos;
			gotPos = true;

			Bool tryAhead = alongPathDist > segmentLength * 0.5;
			if (closeNext->getCanOptimize() == false)
			{
				tryAhead = false; // don't go past no-opt nodes.
			}
			if (closeNode->getLayer() != closeNext->getLayer())
			{
				tryAhead = false; // don't go past layers.
			}
			if (obj->getLayer()!=LAYER_GROUND) {
				tryAhead = false;
			}
			Bool veryClose = false;
			if (segmentLength-alongPathDist<1.0f) {
				tryAhead = true;
				veryClose = true;
			}
			if (tryAhead)
			{
				// try next segment middle.
				const PathNode *next = closeNext->getNextOptimized();
				if (next)
				{
					Coord3D tryPos;
					tryPos.x = (nextNodePos->x + next->getPosition()->x) * 0.5;
					tryPos.y = (nextNodePos->y + next->getPosition()->y) * 0.5;
					tryPos.z = nextNodePos->z;
					if (veryClose || TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), closeNext->getLayer(), pos, tryPos, false, true ))
					{
						gotPos = true;
						out.posOnPath = tryPos;
					}
				}
			}
		}
		else if (k > 0.5f)
		{
			Real tryDist = alongPathDist + (0.5) * (segmentLength - alongPathDist);

			// projected point is on this segment, compute it
			out.posOnPath.x = closeNodePos->x + tryDist * segmentDirNorm.x;
			out.posOnPath.y = closeNodePos->y + tryDist * segmentDirNorm.y;
			out.posOnPath.z = closeNodePos->z;

			if (TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos, out.posOnPath, false, true ))
			{
				k = 0.5f;
				gotPos = true;
			}
		}

		// if we are on the path (k == 0), then alongPathDist == segmentLength
		// if we are way off the path (k == 1), then alongPathDist is unchanged, and it projection of actual pos
		alongPathDist += (1.0f - k) * (segmentLength - alongPathDist);

		if (!gotPos)
		{
			if (alongPathDist > segmentLength)
			{
				alongPathDist = segmentLength;
				out.posOnPath = *nextNodePos;
			}
			else
			{
				// projected point is on this segment, compute it
				out.posOnPath.x = closeNodePos->x + alongPathDist * segmentDirNorm.x;
				out.posOnPath.y = closeNodePos->y + alongPathDist * segmentDirNorm.y;
				out.posOnPath.z = closeNodePos->z;
				Real dx = fabs(pos.x - out.posOnPath.x);
				Real dy = fabs(pos.y - out.posOnPath.y);
				if (dx<1 && dy<1 && closeNode->getNextOptimized() && closeNode->getNextOptimized()->getNextOptimized()) {
					out.posOnPath = *closeNode->getNextOptimized()->getNextOptimized()->getPosition();
				}
			}
		}
	}

	TheAI->pathfinder()->setDebugPathPosition( &out.posOnPath );

	out.distAlongPath = totalPathLength - lengthAlongPathToPos;

	Coord3D delta;
	delta.x = out.posOnPath.x - pos.x;
	delta.y = out.posOnPath.y - pos.y;
	delta.z = 0;
	Real lenDelta = delta.length();
	if (lenDelta > out.distAlongPath && out.distAlongPath > PATHFIND_CLOSE_ENOUGH)
	{
		out.distAlongPath = lenDelta;
	}

	m_cpopIn = pos;
	m_cpopOut = out;
	m_cpopValid = true;

}

Real RA3Path::computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos )
{
	if (m_path == nullptr)
	{
		goalPos.x = 0.0f;
		goalPos.y = 0.0f;
		goalPos.z = 0.0f;
		return 0.0f;
	}
	const char *flightOld = GGC_LOGIC_ENV("GGC_RA3_FLIGHTDIST_OLD");
	// (691F30; Command & Conquer 3's not read: 5E93D8, the distance's own code there, is only a jump)
	const Bool fromHead = RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(flightOld != nullptr && flightOld[0] == '1');
	const PathNode *curNode = getFirstNode();
	if (!fromHead && m_cpopRecentStart) {
		curNode = m_cpopRecentStart;
	} else {
		m_cpopRecentStart = curNode;
	}
	const PathNode *nextNode = curNode->getNextOptimized();
	goalPos = *curNode->getPosition();
	Real distance = 0;
	Bool useNext = true;
	while (nextNode) {

		if (useNext) {
			goalPos = *nextNode->getPosition();
		}

		Coord3D startPos = *curNode->getPosition();
		Coord3D endPos = *nextNode->getPosition();

		Coord2D posToGoalVector;
		// posToGoalVector is pos to goalPos vector.
		posToGoalVector.x = endPos.x - pos->x;
		posToGoalVector.y = endPos.y - pos->y;

		// pathVector is the startPos to goal pos vector.
		Coord2D pathVector;
		pathVector.x = endPos.x - startPos.x;
		pathVector.y = endPos.y - startPos.y;

		const Bool noLength = pathVector.x*pathVector.x + pathVector.y*pathVector.y <= 0.0001f;
		// Normalize pathVector
		pathVector.normalize();

		// Dot product is the posToGoal vector projected onto the path vector.
		const Real dotProduct = fromHead && noLength ? 0.0f : posToGoalVector.x*pathVector.x	+ posToGoalVector.y*pathVector.y;
		if (dotProduct>=0) {
			distance += dotProduct;
			useNext = false;
		}	else if (useNext && !fromHead) {
			m_cpopRecentStart = nextNode;
		}
		curNode = nextNode;
		nextNode = curNode->getNextOptimized();
	}
	return distance;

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
Bool RA3Path::ra3PassesWithin( const Coord3D &p, Real r )
{
	const PathNode *a = ra3CursorNode();
	if (a == nullptr)
		return FALSE;
	for (const PathNode *b = a->getNextOptimized(); b != nullptr; a = b, b = b->getNextOptimized())
	{
		const Coord3D &s = *a->getPosition();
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

void RA3Path::ra3KeepAsIs( Bool ring2 )
{
	for (PathNode *n = m_path; n != nullptr; n = n->getNext())
		n->setNextOptimized( n->getNext() );
	m_isOptimized = TRUE;
	m_ra3Curved = TRUE;
	m_ra3Ring2Done = !ring2;
	++m_ra3Serial;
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
