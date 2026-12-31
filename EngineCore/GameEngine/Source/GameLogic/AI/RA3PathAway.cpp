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

// FILE: RA3PathAway.cpp ///////////////////////////////////////////////////////////////////////////
// Desc:   the searches that end wherever they may: out of a unit's way (MOVE AWAY FROM, type 7, class C18B60) and away from two places
//         (SAFE, type 3, class C18C50). The addresses are Red Alert 3 1.12's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include <algorithm>
#include <unordered_map>
#include "Common/LogicSwitch.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3PushGame.h"
#include "GameLogic/TerrainLogic.h"

namespace
{

const Real CELL = 20.0f;

/// a cell the search has met
struct Met
{
	Int parent;
	UnsignedShort g, f;
	Bool throughFriend;
	UnsignedShort prog;		///< (+16) how far along the route
};

/// (85B610) the path, as it is driven, goes through the box
Bool meets( Path *path, const Region2D &box )
{
	for (PathNode *node = path != nullptr ? path->getFirstNode() : nullptr; node != nullptr && node->getNextOptimized() != nullptr;
		node = node->getNextOptimized())
	{
		const Coord2D a = node->getPosition()->asCoord2D(), b = node->getNextOptimized()->getPosition()->asCoord2D();
		if (LineInRegion( &a, &b, &box ))
			return TRUE;
	}
	return FALSE;
}

Bool inside( const Coord3D &p, const Region2D &box )
{
	return p.x > box.lo.x && p.x < box.hi.x && p.y > box.lo.y && p.y < box.hi.y;
}

/// 6AE650, with 6A6CC0's half width: neither unit nor path in the box of both their widths round the cell, and room for obj there
struct OutOfTheWay : public RA3Pathfinder::RA3SearchEnd
{
	const RA3Pathfinder *pf;
	const Object *obj, *asker;
	Path *paths[2];
	Int startX, startY;
	Real half;
	Bool odd;

	virtual Bool at( Int X, Int Y, Int L ) override
	{
		const Real x = RA3PathGrid::ra3PointOf( X, odd ), y = RA3PathGrid::ra3PointOf( Y, odd );
		Region2D box;
		box.lo.x = x - half;
		box.lo.y = y - half;
		box.hi.x = x + half;
		box.hi.y = y + half;
		if (inside( *obj->getPosition(), box ) || meets( paths[0], box ) || inside( *asker->getPosition(), box ) || meets( paths[1], box ))
			return FALSE;
		return !(X == startX && Y == startY) && pf->ra3G20Fit( obj, X, Y, L );
	}
};

/// 68F5E0: further than the radius from both (nothing about room there)
struct FarFromBoth : public RA3Pathfinder::RA3SearchEnd
{
	const Coord3D *places[2];
	Real radius;
	Bool odd;

	virtual Bool at( Int X, Int Y, Int L ) override
	{
		const Real x = RA3PathGrid::ra3PointOf( X, odd ), y = RA3PathGrid::ra3PointOf( Y, odd );
		Real least = 0.0f;
		for (Int k = 0; k < 2; ++k)
		{
			const Real dx = x - places[k]->x, dy = y - places[k]->y, d = dx * dx + dy * dy;
			least = k == 0 ? d : std::min( least, d );
		}
		return least > radius * radius;
	}
};

}

//-------------------------------------------------------------------------------------------------
/** 69B5E0 with 6AA960's steps (69FA40, 69C2E0; 68A9C0, 687F80): from obj's cell to the first one taken off the open list where end says so,
	nullptr after 500. toCorner (type 3): the map's first cell is its goal, so it goes that way first (693C20); it has to be there and,
	when obj ignores nothing, obj has to have room on it (69F990). The path as 69A070 and 6ADDD0 (mode 0) make it.
	(6A2350, 6B3C90, 68A720, 68F480, 6A61A0, E1) a search of type 3 has its route to that corner first, as any other of the queue (one of type 7 has none:
	6B4CF0), keeps to it, and goes on from the path it is to make longer (ra3SetSeed). CSE_RA3_SAFE_ROUTE_OLD=1: neither, as before */
//-------------------------------------------------------------------------------------------------
Path *RA3Pathfinder::ra3SearchOut( const Object *obj, const Coord3D &from, RA3SearchEnd &end, Bool toCorner )
{
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || m_ra3Cells.empty())
		return nullptr;
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const UnsignedInt ra3Surfaces = ra3SurfMask( obj );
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

	const Bool withRoute = toCorner && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SAFE_ROUTE_OLD") );
	Coord3D corner, begin = from;
	corner.zero();
	if (withRoute)
		ra3Clip68CC50( begin, corner );	// (68F480)
	// 696880
	const Int sX = ra3CellOf( begin.x, odd ), sY = ra3CellOf( begin.y, odd ), sL = layers ? ra3PointLayer( begin ) : 1;
	const RA3Cell *start = cellAt( sL, sX, sY );
	if (start == nullptr)
		return nullptr;
	// 69F990
	const Int gX = ra3CellOf( corner.x, odd ), gY = ra3CellOf( corner.y, odd ), gL = layers ? ra3PointLayer( corner ) : 1;
	// (69B5E0 asks 69F990 before 696880, E1: the unit's own cell is not known yet, so one on the goal's cell is not refused.
	// CSE_RA3_SAFE_CORNER_OLD=1: it is, as before)
	std::vector<RA3RoutePt> route;
	RA3RouteOut routeOut;
	routeOut.ranV8 = FALSE;
	if (withRoute && cellAt( gL, gX, gY ) != nullptr)
		ra3RouteFor( obj, begin, corner, sX, sY, sL, gX, gY, gL, route, routeOut );
	if (toCorner && (cellAt( gL, gX, gY ) == nullptr || (gX == sX && gY == sY && gL == sL && !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SAFE_CORNER_OLD") ))
		|| (ignore == INVALID_ID && !ra3CanStandAt( const_cast<Object *>( obj ), corner, FALSE ))))
		return nullptr;
	const Bool exact = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_CORRIDOR_PREC_OLD") );
	auto guess = [&]( Int X, Int Y, Bool hasParent, UnsignedShort parentProg, UnsignedShort &prog ) -> Int	// 693C20
	{
		const Int dx = abs( X - gX ), dy = abs( Y - gY );
		return toCorner ? ra3RouteCost( route, X, Y, hasParent, parentProg, prog, exact ) + 10 * std::max( dx, dy ) + 4 * std::min( dx, dy ) : (prog = 0);
	};

	std::unordered_map<Int, Met> met;
	std::vector<Int> waiting;
	// the least f is taken first (6A5B30: a std heap), as it is by now (68A370, 68DE70, E2)
	auto later = [&met]( Int a, Int b ) -> Bool { return met.find( a )->second.f > met.find( b )->second.f; };
	auto put = [&]( Int key, Int parent, Int g, Int f, Bool throughFriend, UnsignedShort prog )
	{
		const Met m = { parent, (UnsignedShort)g, (UnsignedShort)std::min( f, 0xFFFF ), throughFriend, prog };
		met[key] = m;
		waiting.push_back( key );
		std::push_heap( waiting.begin(), waiting.end(), later );
	};
	Int first = keyOf( sL, sX, sY ), before = -1;
	if (withRoute && m_ra3SeedPath != nullptr)
	{
		// 6A61A0, as ra3Grid20Search has it: the cells of the old path's points from the cursor on, each the one before's child; the last one is where the
		// search begins. One whose route was cut goes on from the cursor's piece (69DB00)
		if (m_ra3SeedNode == nullptr)
			return nullptr;
		auto cellIn = []( Int c, Int least, Int most ) -> Int { return c < least ? least : c > most ? most : c; };
		PathNode *const last = !routeOut.ranV8 ? nullptr : m_ra3SeedNode->getNext() != nullptr ? m_ra3SeedNode->getNext() : m_ra3SeedNode;
		UnsignedShort along = 0;
		first = -1;
		for (PathNode *q = m_ra3SeedNode; q != nullptr; q = q->getNext())
		{
			const Int L = layers && q->getLayer() >= 2 ? (Int)q->getLayer() : 1;
			const Int atX = ra3CellOf( q->getPosition()->x, odd ), atY = ra3CellOf( q->getPosition()->y, odd );
			if (q == m_ra3SeedNode)
				along = ra3RouteStart( route, atX, atY, L, TRUE );
			const Int X = cellIn( atX, m_ra3X0, m_ra3X1 ), Y = cellIn( atY, m_ra3Y0, m_ra3Y1 );
			const RA3Cell *cell = cellAt( L, X, Y );
			first = cell != nullptr ? keyOf( L, X, Y ) : -1;
			if (cell != nullptr && first != before)
			{
				if (met.count( first ) != 0 || q->getNext() == nullptr || q == last)
					break;
				// (68A9C0, 687F80 from itself)
				const Bool pinched = (cell->flags & RA3_CELL_PINCHED) != 0;
				Int extra = 0;
				if (cell->type == RA3_TYPE_CLIFF && !pinched)
					extra = 98;
				else if ((pinched || (cell->flags & RA3_CELL_WATER_EDGE) != 0) && abs( X - gX ) + abs( Y - gY ) > 3)
					extra = 10;
				if (cell->type == RA3_TYPE_OBSTACLE && cell->owner != ignore)
					extra += 1000;
				if ((cell->flags & RA3_CELL_ROAD) != 0)
					extra >>= 1;
				const Int g = 10 + (pinched ? 14 : 0) + extra;
				UnsignedShort prog = 0;
				const Int f = std::min( g + guess( X, Y, before >= 0, before >= 0 ? met[before].prog : (UnsignedShort)0, prog ), 0xFFFF );
				ra3RouteCost( route, X, Y, FALSE, along, prog, exact );
				put( first, before, g, f == 0xFF9B ? 0xFFFF : (f + 100) & 0xFFFF, FALSE, prog );
				along = prog;
				before = first;
			}
			if (q == last)
				break;
		}
		if (first < 0)
			return nullptr;
	}
	// 6AA8E0
	const Int beginL = first / all + 1, beginX = m_ra3X0 + (first % all) % width, beginY = m_ra3Y0 + (first % all) / width;
	const ObjectID startOwner = cellAt( beginL, beginX, beginY )->owner;
	const Bool again = met.count( first ) != 0;
	if (again)
		before = met[first].parent;
	UnsignedShort startProg = again ? met[first].prog : ra3RouteStart( route, beginX, beginY, beginL );
	const Int startF = guess( beginX, beginY, before >= 0, before >= 0 ? met[before].prog : startProg, startProg );
	// one of the old path's cells already: it stays where it is in the list, its f alone made anew; any other goes in with an f of 0, before all of those
	// (E2, as ra3Grid20Search's: CSE_RA3_HEAP_LIVE_F_OLD)
	if (!again)
		put( first, before, 0, 0, FALSE, startProg );
	met[first].f = (UnsignedShort)std::min( startF, 0xFFFF );
	met[first].prog = startProg;

	Int minX = 0, minY = 0, maxX = 0, maxY = 0;
	const Bool human = ra3HumanCells( obj, minX, minY, maxX, maxY );	// 68A870
	static const Int DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 };	// (CB12A0, CB12C0) E N W S, NE NW SW SE
	static const Int DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	enum { MOST_CELLS = 500 };	// (CB11BC, times AI+396: 1)
	Int count = 0, found = -1;
	while (!waiting.empty())
	{
		std::pop_heap( waiting.begin(), waiting.end(), later );
		const Int key = waiting.back();
		waiting.pop_back();
		const Met here = met[key];
		const Int L = key / all + 1, X = m_ra3X0 + (key % all) % width, Y = m_ra3Y0 + (key % all) / width;
		if (end.at( X, Y, L ))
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
				put( keyOf( other, X, Y ), key, here.g, here.f, FALSE, here.prog );
		}

		Bool opened[4] = { FALSE, FALSE, FALSE, FALSE };
		for (Int i = 0; i < 8; ++i)
		{
			if (i >= 4 && !opened[i & 3] && !opened[(i + 1) & 3])
				continue;
			const Int x = X + DX[i], y = Y + DY[i];
			Int to = L;
			const RA3Cell *cell = layers ? ra3StepTo( L, x, y ) : cellAt( L, x, y );
			if (cell == nullptr || met.count( keyOf( to, x, y ) ) != 0 || (human && (x < minX || y < minY || x > maxX || y > maxY)))
				continue;
			++count;
			// 69FA40: the cell's ground, then what comes newly under the footprint
			RA3G20Ctx box;
			box.reject = TRUE;
			if (ra3GateObj( obj, cell, ignore, startOwner, surfaces, ra3Surfaces ) == 0)
				ra3G20Box( obj, n, x, y, TRUE, X, Y, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, TRUE, ignore, surfaces, box, L );
			if (box.reject)
			{
				const Met refused = { key, 0, 0, FALSE, 0 };
				met[keyOf( to, x, y )] = refused;
				continue;
			}
			if (i < 4)
				opened[i] = TRUE;
			// 687F80
			const Bool pinched = (cell->flags & RA3_CELL_PINCHED) != 0;
			Int extra = 10 * box.blocked;
			if (cell->type == RA3_TYPE_CLIFF && !pinched)
			{
				if (fabs( TheTerrainLogic->getGroundHeight( CELL * X, CELL * Y ) - TheTerrainLogic->getGroundHeight( CELL * x, CELL * y ) ) < 20.0f)
					extra += 98;
			}
			else if ((pinched || (cell->flags & RA3_CELL_WATER_EDGE) != 0) && (!toCorner || abs( x - gX ) + abs( y - gY ) > 3))
				extra += 10;
			if (box.allyPassed)
				extra += 50;
			if (box.enemyUncrushable)
				extra += 100;
			if (cell->type == RA3_TYPE_OBSTACLE && cell->owner != ignore)
				extra += 1000;
			if ((cell->flags & RA3_CELL_ROAD) != 0)
				extra >>= 1;
			const Int g = (here.g + (i < 4 ? 10 : 14) + (pinched ? 14 : 0) + extra) & 0xFFFF;	// (68A9C0)
			UnsignedShort prog = 0;
			const Int left = guess( x, y, TRUE, here.prog, prog );
			put( keyOf( to, x, y ), key, g, g + left, box.allyPassed, prog );
		}
	}
	ra3CountSearched( count );
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[out] f%u %u %s: %s from %d %d L%d (n %d): %s, count %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			obj->getTemplate()->getName().str(), toCorner ? "to safety" : "out of the way", sX, sY, sL, n, found >= 0 ? "found" : "none", count );
	if (found < 0)
		return nullptr;

	// 69A070: its points, the last first; the cell obj is on is none of them (but alone), obj's own place is
	Path *path = Path::create();
	Bool throughFriend = FALSE;
	std::vector<PathNode *> kept;
	Int built = -1, root = found;
	for (Int key = found; key >= 0; key = met[key].parent)
	{
		root = key;
		if (met[key].parent < 0 && key != found)
			break;
		const Int L = key / all + 1, X = m_ra3X0 + (key % all) % width, Y = m_ra3Y0 + (key % all) / width;
		if (built >= 0 && built % all == key % all)	// a door: one point, the bridge's
		{
			const Int other = built / all + 1;
			path->getFirstNode()->setLayer( (PathfindLayerEnum)(L != 1 ? L : other) );
			continue;
		}
		const Coord3D p = ra3Spot20Point( obj, X, Y, L );
		PathNode *after = path->getFirstNode();
		path->prependNode( &p, (PathfindLayerEnum)(layers && met[key].parent >= 0 ? ra3PointLayer( p ) : L) );
		throughFriend = throughFriend || met[key].throughFriend;
		// (+28) where the way goes onto a cliff's cells or off them, the node off them stays
		if (built >= 0)
		{
			const RA3Cell *cell = cellAt( L, X, Y );
			const RA3Cell *next = cellAt( built / all + 1, m_ra3X0 + (built % all) % width, m_ra3Y0 + (built % all) / width );
			const Bool cliff = cell->type == RA3_TYPE_CLIFF;
			if (cliff != (next->type == RA3_TYPE_CLIFF))
				kept.push_back( cliff ? after : path->getFirstNode() );
		}
		built = key;
	}
	const Coord3D *head = path->getFirstNode()->getPosition();
	if (head->x != from.x || head->y != from.y)
		path->prependNode( &from, (PathfindLayerEnum)(root / all + 1) );
	for (PathNode *node = path->getFirstNode(); node != nullptr; node = node->getNext())
		node->setCanOptimize( TRUE );
	for (size_t k = 0; k < kept.size(); ++k)
		kept[k]->setCanOptimize( FALSE );
	if (throughFriend)
		path->setBlockedByAlly( TRUE );
	ra3G20Optimize( obj, path, surfaces );
	return path;
}

//-------------------------------------------------------------------------------------------------
Path *RA3Pathfinder::ra3AwayPath( Object *obj, const Object *asker, Path *askerPath, Path *path2 )
{
	OutOfTheWay end;
	const Int n = ra3FootprintN( obj );
	end.pf = this;
	end.obj = obj;
	end.asker = asker;
	end.paths[0] = askerPath;
	end.paths[1] = path2;
	end.odd = (n & 1) != 0;
	end.startX = ra3CellOf( obj->getPosition()->x, end.odd );
	end.startY = ra3CellOf( obj->getPosition()->y, end.odd );
	end.half = 10.0f * (Real)(n + ra3FootprintN( asker )) - 5.0f;
	return ra3SearchOut( obj, *obj->getPosition(), end, FALSE );
}

//-------------------------------------------------------------------------------------------------
Path *RA3Pathfinder::ra3SafePath( const Object *obj, const Coord3D &from, const Coord3D &place1, const Coord3D &place2, Real radius )
{
	FarFromBoth end;
	end.places[0] = &place1;
	end.places[1] = &place2;
	end.radius = radius;
	end.odd = (ra3FootprintN( obj ) & 1) != 0;
	Path *way = ra3SearchOut( obj, from, end, TRUE );
	if (way == nullptr)
		ra3TakeHierCut( obj->getID() );		// (a cut route is told with the path: RA3AIUpdateInterface::ra3NoteSafePath)
	return way;
}
