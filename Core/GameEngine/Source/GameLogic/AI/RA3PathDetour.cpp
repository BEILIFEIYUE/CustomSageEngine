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

// FILE: RA3PathDetour.cpp /////////////////////////////////////////////////////////////////////////
// Desc:   the way round a unit that is in the way (76F200's). The addresses are Red Alert 3 1.12's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include <algorithm>
#include <unordered_map>
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/TerrainLogic.h"

namespace
{

/// a cell the search has met
struct Met
{
	Int parent;
	UnsignedShort g, f;
	Bool closed;
};

struct Waiting
{
	UnsignedShort f;
	Int key;
};

/// the least f is taken first, and nothing else is looked at (6A5B30: a std heap)
Bool later( const Waiting &a, const Waiting &b )
{
	return a.f > b.f;
}

}

//-------------------------------------------------------------------------------------------------
/** 6B4E90: the search for the way round (a request of type 10, COLLISION FREE QUICK; class C18A70, its steps run by 69B5E0). cells: from the
	goal's to the one obj is on, z the layer. FALSE: there is none within 500 cells.
	Units alone close a cell, and the cell's own ground (69FC20): not the ground of the rest of obj's width */
Bool RA3Pathfinder::ra3DetourSearch( Object *obj, const Coord3D &tgt, ObjectID ignore, std::vector<ICoord3D> &cells )
{
	AIUpdateInterface *ai = obj->getAI();
	if (m_ra3Cells.empty())
		return FALSE;
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int lo = n / 2, hi = n / 2 + (odd ? 1 : 0);
	Coord3D from = *obj->getPosition(), to = tgt;
	ra3Clip68CC50( from, to );	// 68F480

	const Bool layers = ra3LayersActive();
	const Int width = m_ra3X1 - m_ra3X0 + 1, all = width * (m_ra3Y1 - m_ra3Y0 + 1);
	auto keyOf = [&]( Int L, Int X, Int Y ) -> Int { return (L - 1) * all + (Y - m_ra3Y0) * width + (X - m_ra3X0); };
	auto cellAt = [&]( Int L, Int X, Int Y ) -> const RA3Cell *	// 693DE0: only one that is of that layer
	{
		if (!ra3In( X, Y ) || L > (layers ? m_ra3MaxL : 1))
			return nullptr;
		const RA3Cell *c = ra3CellL( L, X, Y );
		return c != nullptr && (!layers || c->layer == L) ? c : nullptr;
	};

	// 69F990: where it goes. With nothing to ignore obj must have room there
	const Int gX = ra3CellOf( to.x, odd ), gY = ra3CellOf( to.y, odd ), gL = layers ? ra3PointLayer( to ) : 1;
	if (cellAt( gL, gX, gY ) == nullptr || (ignore == INVALID_ID && !ra3CanStandAt( obj, to, FALSE )))
		return FALSE;
	// 696880, 6AA8E0: where it begins
	const Int sX = ra3CellOf( from.x, odd ), sY = ra3CellOf( from.y, odd ), sL = layers ? ra3PointLayer( from ) : 1;
	if (cellAt( sL, sX, sY ) == nullptr)
		return FALSE;
	// (69F990 would refuse the cell it is on, but 69B5E0 asks that before the unit's own cell is known, +10h before +0Ch, E2: found at once.)
	// CSE_RA3_DETOUR_STEPS_OLD=1: the playable cells' far end, and where the straightening begins, as before
	const Bool steps = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_DETOUR_STEPS_OLD") );

	std::unordered_map<Int, Met> met;
	std::vector<Waiting> waiting;
	auto put = [&]( Int key, Int parent, Int g, Int f )
	{
		const Met m = { parent, (UnsignedShort)g, (UnsignedShort)std::min( f, 0xFFFF ), FALSE };
		met[key] = m;
		const Waiting w = { m.f, key };
		waiting.push_back( w );
		std::push_heap( waiting.begin(), waiting.end(), later );
	};
	auto guess = [&]( Int X, Int Y ) -> Int	// 693C20
	{
		const Int dx = abs( X - gX ), dy = abs( Y - gY );
		return 10 * std::max( dx, dy ) + 4 * std::min( dx, dy );
	};
	put( keyOf( sL, sX, sY ), -1, 0, guess( sX, sY ) );

	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const UnsignedInt ra3Surfaces = ra3SurfMask( obj );
	const Bool hasPath = ai->getPath() != nullptr;
	// 693D20 gives 690680 nobody to leave out, so the unit obj ignores costs it 500 a cell too (693D52, E2). =1: it is left out
	const char *old = CSE_LOGIC_ENV("CSE_RA3_DETOUR_COST_IGNORE_OLD");
	const ObjectID costIgnore = old != nullptr && old[0] == '1' ? ignore : INVALID_ID;

	// 68A870: a human player's unit keeps to the playable cells
	Region3D playable;
	const Bool human = obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN;
	TheTerrainLogic->getExtent( &playable );
	Int minX = (Int)floorf( playable.lo.x * 0.05f ), minY = (Int)floorf( playable.lo.y * 0.05f );
	Int maxX = (Int)ceilf( playable.hi.x * 0.05f ) - 1, maxY = (Int)ceilf( playable.hi.y * 0.05f ) - 1;
	if (steps)
		ra3HumanCells( obj, minX, minY, maxX, maxY );	// (6A8AB0)

	static const Int DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 };	// (CB12A0, CB12C0) E N W S, NE NW SW SE
	static const Int DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	enum { MOST_CELLS = 500 };	// (CB11BC, times AI+396: 1)
	Int count = 0, found = -1;
	while (!waiting.empty())
	{
		std::pop_heap( waiting.begin(), waiting.end(), later );
		const Int key = waiting.back().key;
		waiting.pop_back();
		met[key].closed = TRUE;
		const Met here = met[key];
		const Int L = key / all + 1, X = m_ra3X0 + (key % all) % width, Y = m_ra3Y0 + (key % all) / width;
		if (X == gX && Y == gY && L == gL)
		{
			found = key;
			break;
		}
		if (count >= MOST_CELLS)
			break;

		// 6AA850: a bridge's door is on two layers
		const Int door = layers ? (Int)cellAt( L, X, Y )->conn : 0;
		if (door != 0)
		{
			const Int other = door == 1 || door >= 17 ? 1 : door;
			if (cellAt( other, X, Y ) != nullptr && met.count( keyOf( other, X, Y ) ) == 0)
				put( keyOf( other, X, Y ), key, here.g, here.f );
		}

		// 6AA960: its neighbours; a corner only between two it has just opened (76C230)
		const ICoord2D leaving = { X, Y };
		Bool opened[8] = { FALSE };
		for (Int i = 0; i < 8; ++i)
		{
			if (i >= 4 && !(opened[i & 3] && opened[(i + 1) & 3]))
				continue;
			const Int x = X + DX[i], y = Y + DY[i];
			Int to = L;
			const RA3Cell *cell = layers ? ra3StepTo( L, x, y ) : cellAt( L, x, y );
			if (cell == nullptr || met.count( keyOf( to, x, y ) ) != 0 || (human && (x < minX || y < minY || x > maxX || y > maxY)))
				continue;
			++count;
			// 69FC20
			const Bool enters = (x == gX && y == gY && hasPath) ||
				(ra3Units690680( obj, &leaving, x, y, (PathfindLayerEnum)to, lo, hi, TRUE, ignore ) >= 0 &&
				 ra3G20GateC( cell, INVALID_ID, surfaces, ra3Surfaces ) == 0);
			if (!enters)
			{
				const Met refused = { key, 0, 0, TRUE };
				met[keyOf( to, x, y )] = refused;
				continue;
			}
			opened[i] = TRUE;
			// 693D20
			const Bool pinched = (cell->flags & RA3_CELL_PINCHED) != 0;
			const Int units = ra3Units690680( obj, &leaving, x, y, (PathfindLayerEnum)to, lo, hi, TRUE, costIgnore );
			Int g = here.g + (i < 4 ? 10 : 14) + (pinched ? 14 : 0);
			g += units >= 0 ? units : 500;
			if (pinched && abs( x - gX ) + abs( y - gY ) > 3)
				g += 10;
			if (cell->type == RA3_TYPE_OBSTACLE)
				g += 1000;
			g &= 0xFFFF;
			put( keyOf( to, x, y ), key, g, g + guess( x, y ) );
		}
	}
	ra3CountSearched( count );
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[r28] f%u %u %s: 76F200 type-10 search %d %d L%d -> %d %d L%d (n %d) to %.1f %.1f, ignores %u: %s, count %d\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), sX, sY, sL, gX, gY, gL, n, tgt.x, tgt.y,
			(unsigned)ignore, found >= 0 ? "found" : "none", count );
	cells.clear();
	for (Int key = found; key >= 0; key = met[key].parent)
	{
		ICoord3D c;
		c.x = m_ra3X0 + (key % all) % width;
		c.y = m_ra3Y0 + (key % all) / width;
		c.z = key / all + 1;
		cells.push_back( c );
	}
	return found >= 0;
}

//-------------------------------------------------------------------------------------------------
/** 76F200 from 6B4E90 on: the way to tgt put before what is left of obj's path (69E810), and straightened (6B0AE0). nullptr: none, and
	answer says why */
Path *RA3Pathfinder::ra3DetourPath( Object *obj, const Coord3D &tgt, ObjectID ignore, DetourAnswer &answer )
{
	answer = DETOUR_NONE;
	AIUpdateInterface *ai = obj->getAI();
	Path *old = ai != nullptr ? ai->getPath() : nullptr;
	if (old == nullptr || old->getFirstNode() == nullptr)
		return nullptr;
	if (!ra3DetourAllowed())
	{
		answer = DETOUR_NOT_NOW;
		return nullptr;
	}
	std::vector<ICoord3D> cells;
	if (!ra3DetourSearch( obj, tgt, ignore, cells ))
		return nullptr;

	// 69A070: its points, the last first. The cell obj is on is none of them; obj's own place is
	struct Point { Coord3D at; Int layer; };
	std::vector<Point> points;
	const Bool layers = ra3LayersActive();
	for (size_t i = 0; i < cells.size(); ++i)
	{
		const ICoord3D &c = cells[i];
		if (i > 0 && i + 1 == cells.size())
			break;
		if (i > 0 && c.x == cells[i - 1].x && c.y == cells[i - 1].y)	// a door: one point, the bridge's
		{
			points.back().layer = c.z != 1 ? c.z : cells[i - 1].z;
			continue;
		}
		Point p;
		p.at = ra3Spot20Point( obj, c.x, c.y, c.z );
		p.layer = layers ? ra3PointLayer( p.at ) : 1;
		points.push_back( p );
	}
	const Coord3D tail = points.front().at;
	const Coord3D *here = obj->getPosition();
	if (here->x != points.back().at.x || here->y != points.back().at.y)
	{
		const Point p = { *here, cells.back().z };
		points.push_back( p );
	}

	// 69D770: the piece of the old path the way comes back to, from the one obj is on
	PathNode *piece = nullptr;
	Real best = 1.0e10f;
	for (PathNode *a = RA3Path::of( old )->ra3CursorNode(); a != nullptr && a->getNextOptimized() != nullptr && a->getNext() != nullptr; a = a->getNext())
	{
		const Coord3D &p = *a->getPosition(), &q = *a->getNext()->getPosition();
		const Real dx = q.x - p.x, dy = q.y - p.y, sq = dy * dy + dx * dx;
		Real t = 0.0f;
		if (sq != 0.0f)
			t = std::min( std::max( ((tail.y - p.y) * dy + (tail.x - p.x) * dx) / sq, 0.0f ), 1.0f );
		const Real oy = dy * t + p.y - tail.y, ox = dx * t + p.x - tail.x;
		const Real d = oy * oy + ox * ox;
		if (d < best)
		{
			best = d + 0.1f;
			piece = a;
		}
		else if (best < 0.2f)
			break;
	}
	if (piece == nullptr)	// obj is on its last node: the way found is dropped, and the path stays
	{
		answer = DETOUR_PATH_KEPT;
		return nullptr;
	}

	Path *way = Path::create();
	auto add = [way]( const Coord3D &at, PathfindLayerEnum layer ) -> PathNode *
	{
		PathNode *last = way->getLastNode();
		if (last != nullptr && fabs( at.x - last->getPosition()->x ) < 0.01f && fabs( at.y - last->getPosition()->y ) < 0.01f)
			return last;
		way->appendNode( &at, layer );
		return way->getLastNode();
	};
	for (size_t i = points.size(); i-- > 0; )
		add( points[i].at, (PathfindLayerEnum)points[i].layer );
	// what is left of the old path as it is, its straightened links too
	std::vector<std::pair<PathNode *, PathNode *>> left;
	for (PathNode *node = piece->getNext(); node != nullptr; node = node->getNext())
		left.push_back( std::make_pair( node, add( *node->getPosition(), node->getLayer() ) ) );
	for (PathNode *node = way->getFirstNode(); node != nullptr; node = node->getNext())
	{
		node->setNextOptimized( node->getNext() );
		node->setCanOptimize( TRUE );
	}
	for (size_t i = 0; i < left.size(); ++i)
		for (size_t j = i + 1; j < left.size(); ++j)
			if (left[j].first == left[i].first->getNextOptimized())
			{
				if (left[j].second != left[i].second)
					left[i].second->setNextOptimized( left[j].second );
				break;
			}

	// 688B10, 6B0AE0 (6ADDD0, windows of 12): from the node after the first; those two stay. The lines look at moving friends too (+17)
	std::vector<PathNode *> chain;
	for (PathNode *node = way->getFirstNode(); node != nullptr; node = node->getNextOptimized())
		chain.push_back( node );
	for (size_t i = 0; i < chain.size() && i < 2; ++i)
		chain[i]->setCanOptimize( FALSE );
	Bool changed = FALSE;
	// (689D50) or, when that is still ahead, from where the path's last straightening stopped (6B1F50)
	Int begin = 1;
	if (RA3Path::of( old )->ra3Ring2From() != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_DETOUR_STEPS_OLD") ))
		for (size_t i = 0; i < left.size(); ++i)
			if (left[i].first == RA3Path::of( old )->ra3Ring2From())
				for (size_t k = 2; k < chain.size(); ++k)
					if (chain[k] == left[i].second)
						begin = (Int)k;
	if (chain.size() > 2)
	{
		std::vector<Int> links( chain.size(), -1 );
		ra3SetLineMoving( obj->getID() );
		ra3G20Window( obj, chain, begin, 12, FALSE, way, ai->getLocomotorSetValidSurfaces(), links );
		ra3SetLineMoving( INVALID_ID );
		for (size_t i = 0; i < chain.size(); ++i)
			if (links[i] > (Int)i + 1)
			{
				chain[i]->setNextOptimized( chain[links[i]] );
				changed = TRUE;
			}
	}
	way->markOptimized();
	if (!changed)
		RA3Path::of( way )->ra3SetRing2Done();
	answer = DETOUR_FOUND;
	if (RA3Push::logs( obj ))
	{
		fprintf( stderr, "[r28] f%u %u: 76F200 spliced%s:", TheGameLogic->getFrame(), (unsigned)obj->getID(), changed ? " optimized" : "" );
		for (const PathNode *node = way->getFirstNode(); node != nullptr; node = node->getNextOptimized())
			fprintf( stderr, " (%.1f %.1f L%d)", node->getPosition()->x, node->getPosition()->y, (Int)node->getLayer() );
		fprintf( stderr, "\n" );
	}
	return way;
}
