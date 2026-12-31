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

// RA3PartitionTree.cpp -- see RA3PartitionTree.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <cmath>

#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/RA3PartitionTree.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
/// (985060, E1: controlfp( _PC_24 ), at the start and each frame) what the original's FPU works out it rounds to a float at each step.
/// CSE_RA3_PART_X87_OLD=1: it is worked out in doubles
static Bool inFloats()
{
	return Sage::isRedAlert3Family() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_PART_X87_OLD") );
}

/// the cell of a place in cells from the edge, those outside in the cells at the edge
static Int cellAt( double cells, Int side )
{
	if( !(cells > 0.0) )
		return 0;
	return cells >= (double)side ? side - 1 : (Int)cells;
}

Int RA3PartitionTree::cellX( Real x ) const
{
	return cellAt( ((x - m_loX) * m_sideInv) * (Real)SIDE, SIDE );
}

Int RA3PartitionTree::cellY( Real y ) const
{
	return cellAt( ((y - m_loY) * m_sideInv) * (Real)SIDE, SIDE );
}

//-------------------------------------------------------------------------------------------------
RA3PartitionTree::RA3PartitionTree() :
	m_all( nullptr ),
	m_moved( nullptr ),
	m_loX( 0.0f ),
	m_loY( 0.0f ),
	m_sideInv( 1.0f )
{
	m_squares.resize( SQUARES * TREES, Square{ 0, nullptr } );
}

RA3PartitionTree::~RA3PartitionTree()
{
	while( m_all )
		remove( m_all );
}

//-------------------------------------------------------------------------------------------------
/** 6FCE50 (E1; this = the object + 0x6C): a prop's tree is the last; that of nobody's: no owner, a defector not found out, a mine; else
	* its player's. TREE_TEAM: one of a team with a relationship of its own to a team or a player (a map's scripts give it: 83CBB0, 83CBD0, 84ED60, E1) is
	* nobody's there too, so it is found before every player's. CSE_RA3_TREE_TEAM_OLD=1, and the other games: in its player's */
//-------------------------------------------------------------------------------------------------
Int RA3PartitionTree::treeOf( const Object *object )
{
	const Player *player = object->getControllingPlayer();
	if( player == nullptr )
		return 0;
	if( RA3GameObjectTemplate::of( object->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_SIMPLE_OBJECT_PROP ) )
		return TREES - 1;
	if( object->getIsUndetectedDefector() || object->isKindOf( KINDOF_MINE ) )
		return 0;
	if( const Team *team = object->getTeam() )
		if( team->hasOverrideRelationship() && RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_TREE_TEAM_OLD") ) )
			return 0;
	const Int tree = player->getPlayerIndex() + 1;
	return tree > 0 && tree < TREES - 1 ? tree : 0;
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionTree::measure( const Node *node, const Coord3D &at, Int &x, Int &y, Int &straddled ) const
{
	const Real r = node->object->getGeometryInfo().getBoundingCircleRadius();
	if( inFloats() )
	{
		x = cellAt( ((at.x - r) - m_loX) * (Real)SIDE * m_sideInv, SIDE );
		y = cellAt( ((at.y - r) - m_loY) * (Real)SIDE * m_sideInv, SIDE );
	}
	else
	{
		x = cellAt( ((double)at.x - r - m_loX) * SIDE * m_sideInv, SIDE );
		y = cellAt( ((double)at.y - r - m_loY) * SIDE * m_sideInv, SIDE );
	}
	straddled = (x ^ cellX( at.x + r )) | (y ^ cellY( at.y + r ));
	if( straddled != 0 )
	{
		Int top = 1;
		while( (straddled >> 1) >= top )
			top <<= 1;
		x &= ~top;
		y &= ~top;
	}
}

//-------------------------------------------------------------------------------------------------
/// the square the node is in: down from the whole map while its circle is on one side of the middles; the squares round it are told
RA3PartitionTree::Square *RA3PartitionTree::squareOf( const Node *node, Int change )
{
	Square *square = &m_squares[node->tree * SQUARES];
	Int inside = SQUARES >> 2;
	for( Int bit = SIDE >> 1; inside != 0 && (bit & node->straddled) == 0; bit >>= 1, inside >>= 2 )
	{
		square->below += change;
		square += 1 + inside * (((bit & node->y) != 0 ? 2 : 0) + ((bit & node->x) != 0 ? 1 : 0));
	}
	return square;
}

void RA3PartitionTree::putIn( Node *node, const Coord3D &at )
{
	node->tree = treeOf( node->object );
	measure( node, at, node->x, node->y, node->straddled );
	Square *square = squareOf( node, 1 );
	node->next = square->first;
	node->link = &square->first;
	if( node->next )
		node->next->link = &node->next;
	square->first = node;
}

void RA3PartitionTree::takeOut( Node *node )
{
	squareOf( node, -1 );
	if( node->next )
		node->next->link = node->link;
	*node->link = node->next;
	node->link = nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3PartitionTree::Node *RA3PartitionTree::add( Object *object )
{
	Node *node = NEW Node();
	node->object = object;
	node->nextOfAll = m_all;
	node->linkOfAll = &m_all;
	if( m_all )
		m_all->linkOfAll = &node->nextOfAll;
	m_all = node;
	putIn( node, *object->getPosition() );
	return node;
}

void RA3PartitionTree::putAt( Node *node, const Coord3D &at )
{
	takeOut( node );
	putIn( node, at );
}

void RA3PartitionTree::remove( Node *node )
{
	takeOut( node );
	if( node->linkMoved )
	{
		if( node->nextMoved )
			node->nextMoved->linkMoved = node->linkMoved;
		*node->linkMoved = node->nextMoved;
	}
	if( node->nextOfAll )
		node->nextOfAll->linkOfAll = node->linkOfAll;
	*node->linkOfAll = node->nextOfAll;
	delete node;
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionTree::noteMoved( Node *node )
{
	if( node->linkMoved )
		return;
	node->nextMoved = m_moved;
	node->linkMoved = &m_moved;
	if( m_moved )
		m_moved->linkMoved = &node->nextMoved;
	m_moved = node;
}

//-------------------------------------------------------------------------------------------------
/// the last one to have moved first; one that covers other cells is put in anew, though its square may be the same: it is first there now
void RA3PartitionTree::update()
{
	while( m_moved )
	{
		Node *node = m_moved;
		m_moved = node->nextMoved;
		if( m_moved )
			m_moved->linkMoved = &m_moved;
		node->linkMoved = nullptr;
		if( node->tree == treeOf( node->object ) )
		{
			Int x, y, straddled;
			measure( node, *node->object->getPosition(), x, y, straddled );
			if( x == node->x && y == node->y && straddled == node->straddled )
				continue;
		}
		putAt( node, *node->object->getPosition() );
	}
}

//-------------------------------------------------------------------------------------------------
void RA3PartitionTree::setRegion( const Region3D &region )
{
	for( Square &square : m_squares )
		square = Square{ 0, nullptr };
	m_loX = region.lo.x;
	m_loY = region.lo.y;
	const Real width = region.hi.x - region.lo.x, height = region.hi.y - region.lo.y;
	const Real side = width <= height ? height : width;
	m_sideInv = side > 0.0f ? 1.0f / side : 1.0f;
	for( Node *node = m_all; node; node = node->nextOfAll )
		putIn( node, *node->object->getPosition() );
}

//-------------------------------------------------------------------------------------------------
/// what the object measures from the query's place; FALSE: out of its reach
static Bool measureOf( const RA3PartitionTree::Query &query, const Object *object, double &key )
{
	const Coord3D &at = *object->getPosition();
	const GeometryInfo &geometry = object->getGeometryInfo();
	switch( query.measure )
	{
		case RA3PartitionTree::CENTER_2D:
		case RA3PartitionTree::CENTER_3D:
		{
			if( inFloats() )
			{
				const Real fx = at.x - query.pos.x, fy = at.y - query.pos.y, fz = at.z - query.pos.z;
				const Real flat = fx * fx + fy * fy;
				key = query.measure == RA3PartitionTree::CENTER_3D ? fz * fz + flat : flat;
				return TRUE;
			}
			const double dx = (double)at.x - query.pos.x, dy = (double)at.y - query.pos.y, dz = (double)at.z - query.pos.z;
			key = dx * dx + dy * dy;
			if( query.measure == RA3PartitionTree::CENTER_3D )
				key += dz * dz;
			return TRUE;
		}
		case RA3PartitionTree::CIRCLE:
		case RA3PartitionTree::SPHERE:
		{
			const Real dx = at.x - query.pos.x, dy = at.y - query.pos.y;
			Real reach, sqr2;
			if( query.measure == RA3PartitionTree::CIRCLE )
			{
				reach = geometry.getBoundingCircleRadius() + query.radius;
				sqr2 = dy * dy + dx * dx;
			}
			else
			{
				const Real dz = (at.z - query.pos.z) + geometry.getZDeltaToCenterPosition();
				reach = geometry.getBoundingSphereRadius() + query.radius;
				sqr2 = (dz * dz + dy * dy) + dx * dx;
			}
			if( sqr2 - reach * reach > 0.0f )
				return FALSE;
			const Real dist = (Real)sqrt( sqr2 );
			key = -((reach * reach - (dist * reach + dist * reach)) + sqr2);
			return TRUE;
		}
	}
	return FALSE;
}

/// (996AD0, 996020) its edges are in it
static Bool isInBox( const RA3PartitionTree::Query &query, const Object *object )
{
	if( query.box == nullptr )
		return TRUE;
	const Coord3D &at = *object->getPosition();
	return query.box->lo.x <= at.x && at.x <= query.box->hi.x && query.box->lo.y <= at.y && at.y <= query.box->hi.y;
}

static Bool isWanted( const RA3PartitionTree::Query &query, Object *object )
{
	if( object == query.except )
		return FALSE;
	for( PartitionFilter **filter = query.filters; filter && *filter; ++filter )
	{
		if( !(*filter)->allow( object ) )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/// 996AD0
struct RA3PartitionTree::Walk
{
	const Query &query;
	std::vector<Found> &found;
	Int x0, y0, x1, y1;			///< the cells it reaches
	Bool byBox;							///< findInBox

	void go( const Square *square, Int inside, Int x, Int y, Int side ) const
	{
		for( const Node *node = square->first; node; node = node->next )
		{
			double key = 0.0;		// (by a box: the way to its middle, squared, which only a sorted query looks at)
			if( ( byBox ? isInBox( query, node->object ) : measureOf( query, node->object, key ) && key <= query.radius * query.radius ) &&
				isWanted( query, node->object ) )
				found.push_back( Found{ node->object, (Real)key } );
		}
		if( square->below == 0 )
			return;
		side /= 2;
		const Int midX = x + side, midY = y + side;
		const Square *first = square + 1;
		if( y0 < midY )
		{
			if( x0 < midX )
				go( first, inside >> 2, x, y, side );
			if( x1 >= midX )
				go( first + inside, inside >> 2, midX, y, side );
		}
		if( y1 >= midY )
		{
			if( x0 < midX )
				go( first + 2 * inside, inside >> 2, x, midY, side );
			if( x1 >= midX )
				go( first + 3 * inside, inside >> 2, midX, midY, side );
		}
	}
};

//-------------------------------------------------------------------------------------------------
/** (9970F0, E1) the players its filters cannot take (their +8) are left out there; here the filters say no: every player's tree is gone through. The
	* order is the same */
//-------------------------------------------------------------------------------------------------
void RA3PartitionTree::findInRange( const Query &query, std::vector<Found> &found ) const
{
	const Real r = query.radius;
	const Walk walk = { query, found, cellX( query.pos.x - r ), cellY( query.pos.y - r ), cellX( query.pos.x + r ), cellY( query.pos.y + r ), FALSE };
	for( Int tree = 0; tree < treesFor( query ); ++tree )
		walk.go( &m_squares[tree * SQUARES], SQUARES >> 2, 0, 0, SIDE );
}

void RA3PartitionTree::findInBox( const Query &query, std::vector<Found> &found ) const
{
	const Region2D &box = *query.box;
	const Walk walk = { query, found, cellX( box.lo.x ), cellY( box.lo.y ), cellX( box.hi.x ), cellY( box.hi.y ), TRUE };
	for( Int tree = 0; tree < treesFor( query ); ++tree )
		walk.go( &m_squares[tree * SQUARES], SQUARES >> 2, 0, 0, SIDE );
}

//-------------------------------------------------------------------------------------------------
/** 996020 (E1; its heap, 994340 / 995020 / 995320, E2): the squares it has still to look into are taken the farthest first, so all those in
	* reach are looked into; of objects as near as each other the last one it comes to is taken */
//-------------------------------------------------------------------------------------------------
Object *RA3PartitionTree::findClosest( const Query &query ) const
{
	struct Pending
	{
		Int away;							///< cells from the query's, squared
		const Square *square;
		Int inside, x, y, side;
	};
	std::vector<Pending> heap;

	// 994340: up from the hole while those over it are nearer
	auto promote = [&heap]( Int hole, const Pending &value )
	{
		for( Int over = (hole - 1) >> 1; hole > 0 && heap[over].away < value.away; over = (hole - 1) >> 1 )
		{
			heap[hole] = heap[over];
			hole = over;
		}
		heap[hole] = value;
	};

	if( query.radius < 0.0000099999997f )
		return nullptr;
	for( Int tree = 0; tree < treesFor( query ); ++tree )
		heap.push_back( Pending{ 0, &m_squares[tree * SQUARES], SQUARES >> 2, 0, 0, SIDE } );

	const double cellsPerUnit = (double)SIDE * m_sideInv;
	const auto cellsOf = [cellsPerUnit]( Real radius ) { return inFloats() ? (double)((Real)cellsPerUnit * radius) : cellsPerUnit * radius; };
	Query q = query;
	if( cellsOf( q.radius ) > 32766.0 )
		q.radius = (Real)(32766.0 / (Real)cellsPerUnit);
	Object *closest = nullptr;
	Real best = q.radius * q.radius;
	Int reach = (Int)ceil( cellsOf( q.radius ) ) + 1;
	Int farthest = reach * reach;
	const Int atX = cellX( q.pos.x ), atY = cellY( q.pos.y );
	const Region2D *box = q.box;
	const Int boxLoX = box ? cellX( box->lo.x ) : 0, boxHiX = box ? cellX( box->hi.x ) : 0;
	const Int boxLoY = box ? cellY( box->lo.y ) : 0, boxHiY = box ? cellY( box->hi.y ) : 0;

	while( !heap.empty() && heap[0].away <= farthest )
	{
		// 995320, 995020: the first goes, the last fills its hole from the bottom
		const Pending now = heap[0];
		const Pending last = heap.back();
		heap.pop_back();
		const Int size = (Int)heap.size();
		if( size > 0 )
		{
			Int hole = 0, child = 2;
			for( ; child < size; child = 2 * child + 2 )
			{
				if( heap[child].away < heap[child - 1].away )
					--child;
				heap[hole] = heap[child];
				hole = child;
			}
			if( child == size )
			{
				heap[hole] = heap[child - 1];
				hole = child - 1;
			}
			promote( hole, last );
		}

		for( const Node *node = now.square->first; node; node = node->next )
		{
			double key;
			if( !measureOf( q, node->object, key ) || key > best || !isInBox( q, node->object ) || !isWanted( q, node->object ) )
				continue;
			closest = node->object;
			best = (Real)key;
			// how many cells off the farther side of its circle is each way (a side behind the query's cell is the farther one)
			const Coord3D &at = *closest->getPosition();
			const Real r = closest->getGeometryInfo().getBoundingCircleRadius();
			const UnsignedInt nearX = (UnsignedInt)(cellX( at.x - r ) - atX), farX = (UnsignedInt)(cellX( at.x + r ) - atX);
			const UnsignedInt nearY = (UnsignedInt)(cellY( at.y - r ) - atY), farY = (UnsignedInt)(cellY( at.y + r ) - atY);
			const UnsignedInt x = farX > nearX ? farX : nearX, y = farY > nearY ? farY : nearY;
			farthest = (Int)(x * x + y * y);
		}

		if( now.square->below == 0 )
			continue;
		const Int side = now.side / 2;
		for( Int i = 0; i < 4; ++i )
		{
			const Square *square = now.square + 1 + i * now.inside;
			if( square->first == nullptr && square->below == 0 )
				continue;
			const Int x = now.x + ((i & 1) != 0 ? side : 0), y = now.y + ((i & 2) != 0 ? side : 0);
			const Int offX = atX < x ? x - atX - 1 : (atX < x + side ? 0 : atX - x - side);
			const Int offY = atY < y ? y - atY - 1 : (atY < y + side ? 0 : atY - y - side);
			const Pending next = { offX * offX + offY * offY, square, now.inside >> 2, x, y, side };
			if( next.away > farthest || ( box && ( x > boxHiX || y > boxHiY || x + side < boxLoX || y + side < boxLoY ) ) )
				continue;
			heap.push_back( next );
			promote( (Int)heap.size() - 1, next );
		}
	}
	return closest;
}

//-------------------------------------------------------------------------------------------------
// 995E80 (the nearest first) and 995F00: a quick sort down to runs of 28, then an insertion sort over all; where it goes too deep, a heap
// sort (995810 / 995890). Up to 28 of them those as near as each other keep their order

namespace
{

typedef RA3PartitionTree::Found Found;

struct Before
{
	Bool farthestFirst;
	Bool operator()( const Found &a, const Found &b ) const { return farthestFirst ? a.key > b.key : a.key < b.key; }
};

enum { RUN = 28 };

/// 9945D0
void promoteFound( Found *first, Int top, Int hole, const Found &value, const Before &before )
{
	for( Int over = (hole - 1) >> 1; hole > top && before( first[over], value ); over = (hole - 1) >> 1 )
	{
		first[hole] = first[over];
		hole = over;
	}
	first[hole] = value;
}

/// 995110
void settleFound( Found *first, Int top, Int size, Int hole, const Found &value, const Before &before )
{
	Int child = 2 * hole + 2;
	for( ; child < size; child = 2 * child + 2 )
	{
		if( before( first[child], first[child - 1] ) )
			--child;
		first[hole] = first[child];
		hole = child;
	}
	if( child == size )
	{
		first[hole] = first[child - 1];
		hole = child - 1;
	}
	promoteFound( first, top, hole, value, before );
}

/// 9953C0, 995410
void heapSortFound( Found *first, Found *last, const Before &before )
{
	const Int size = (Int)(last - first);
	if( size >= 2 )
	{
		for( Int hole = ((size - 2) >> 1); hole >= 0; --hole )
		{
			const Found value = first[hole];
			settleFound( first, hole, size, hole, value, before );
		}
	}
	for( Int left = size; left > 1; --left )
	{
		const Found value = first[left - 1];
		first[left - 1] = first[0];
		settleFound( first, 0, left - 1, 0, value, before );
	}
}

/// 995A50, 995B10 (E2: 995AE8, 995BA8): with the depth used up what is left is sorted as a heap, however short it is.
/// CSE_RA3_SORT_SHORT_OLD=1: not what became short by the last step (then CSE_RA3_SORT_DEEP_OLD=1: that too)
void quickSortFound( Found *first, Found *last, Int depth, const Before &before )
{
	const Int given = depth;
	while( last - first > RUN && depth > 0 )
	{
		const Found &middle = first[(last - first) / 2], &end = last[-1];
		const Found *median = &middle;
		if( before( *first, middle ) )
		{
			if( !before( middle, end ) )
				median = before( *first, end ) ? &end : first;
		}
		else if( before( *first, end ) )
			median = first;
		else if( before( middle, end ) )
			median = &end;
		--depth;

		// 9957B0
		const Found pivot = *median;
		Found *low = first, *high = last;
		for( ;; )
		{
			while( before( *low, pivot ) )
				++low;
			do
				--high;
			while( before( pivot, *high ) );
			if( low >= high )
				break;
			const Found was = *low;
			*low = *high;
			*high = was;
			++low;
		}
		quickSortFound( low, last, depth, before );
		last = low;
	}
	if( depth == 0 && ( given == 0 || last - first > RUN || Sage::tiberiumGame() || RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SORT_SHORT_OLD") ) ||
		!RA3ObjectExtension::isNew( CSE_LOGIC_ENV("CSE_RA3_SORT_DEEP_OLD") ) ) )
		heapSortFound( first, last, before );
}

/// 9943D0, and past the first run 994440
void insertFound( Found *first, Found *from, Found *last, const Before &before )
{
	for( Found *it = from; it < last; ++it )
	{
		const Found value = *it;
		Found *hole = it;
		for( ; hole != first && before( value, hole[-1] ); --hole )
			hole[0] = hole[-1];
		*hole = value;
	}
}

}	// namespace

//-------------------------------------------------------------------------------------------------
void RA3PartitionTree::sort( std::vector<Found> &found, Bool farthestFirst )
{
	if( found.empty() )
		return;
	const Before before = { farthestFirst };
	Found *first = &found[0], *last = first + found.size();
	Int depth = 0;
	for( size_t n = found.size(); n != 0; n >>= 1 )
		++depth;
	quickSortFound( first, last, 2 * depth - 2, before );
	insertFound( first, first, last, before );
}
