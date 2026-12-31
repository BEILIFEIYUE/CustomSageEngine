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

// RA3PartitionTree.h -- Red Alert 3's index of the objects for its queries (its PartitionManager's own part, 995F90's 408 bytes): a
// quadtree of seven steps over the square of the map for each owner.
//
// An object is in the smallest square that holds its bounding circle, in the tree of its owner; a square's list has the last one in
// first. It is put in when it comes, and again at the update after it moved, when it covers other squares. A query takes the trees in the
// owners' order, in a tree each square before its four (by y, then x), its reach against each object's place now; so what it finds comes
// in that order, and the objects as near as each other keep it when it is sorted. (994210 - 994F50, 996AD0, 996FC0, 9970F0, 996020, E1)

#pragma once

#include <vector>

#include "Lib/BaseType.h"

class Object;
class PartitionFilter;

class RA3PartitionTree
{
public:
	/// how a query measures (the table CB85E0): from its place to the object's, or less the object's bounding circle or sphere
	enum Measure CPP_11(: Int)
	{
		CENTER_2D = 0,		///< 994690
		CIRCLE = 1,				///< 9946B0
		CENTER_3D = 2,		///< 994740
		SPHERE = 3,				///< 994770
	};

	struct Query
	{
		Coord3D pos;
		Real radius;
		Measure measure;
		PartitionFilter **filters;	///< nullptr ends them; nullptr: none
		const Object *except;				///< not this one
		Bool props;									///< the props' tree too
		const Region2D *box;				///< (9970F0, 996020) only those whose place is in it; nullptr: wherever
	};

	struct Found
	{
		Object *object;
		Real key;										///< the measure's, only to be compared: less is nearer
	};

	/// an object's place in the trees (994210's 48 bytes)
	struct Node
	{
		Object *object;
		Node *next, **link;					///< the square's list
		Node *nextOfAll, **linkOfAll;
		Node *nextMoved, **linkMoved;	///< link nullptr: it has not moved
		Int tree;
		Int x, y;										///< the square it is in: the cell, less the bit it straddles
		Int straddled;							///< the bits in which its near and far cells differ
	};

	RA3PartitionTree();
	~RA3PartitionTree();
	RA3PartitionTree( const RA3PartitionTree & ) = delete;
	RA3PartitionTree &operator=( const RA3PartitionTree & ) = delete;

	/// 994DD0: the map's area; every object is put in anew
	void setRegion( const Region3D &region );

	Node *add( Object *object );				///< 994EF0
	void remove( Node *node );					///< 994F50
	void noteMoved( Node *node );				///< 994250: looked at again by the next update
	void putAt( Node *node, const Coord3D &at );		///< put in anew as if it were at that place
	void update();											///< 994E50

	static Int treesFor( const Query &query ) { return query.props ? TREES : TREES - 1; }		///< (the props' is the last)
	void findInRange( const Query &query, std::vector<Found> &found ) const;		///< 9970F0, not sorted
	void findInBox( const Query &query, std::vector<Found> &found ) const;			///< 9970F0 with a box and no place (997820): neither the place nor the radius counts
	Object *findClosest( const Query &query ) const;														///< 996020
	const Node *getFirst() const { return m_all; }		///< every object, the last one in first (996FC0)

	static void sort( std::vector<Found> &found, Bool farthestFirst );		///< 995E80, 995F00
	static Int treeOf( const Object *object );														///< 6FCE50

private:
	enum
	{
		SIDE = 128,							///< (995F80 with 7) cells along the map
		SQUARES = 21845,				///< in a tree: 1 + 4 + ... + 128 x 128
		TREES = 22,							///< nobody's, the twenty players' and the props'
	};

	struct Square
	{
		Int below;							///< objects in the squares inside it
		Node *first;
	};

	struct Walk;

	Int cellX( Real x ) const;
	Int cellY( Real y ) const;
	void measure( const Node *node, const Coord3D &at, Int &x, Int &y, Int &straddled ) const;		///< 994A20
	void putIn( Node *node, const Coord3D &at );		///< 994BB0
	void takeOut( Node *node );					///< 994C70
	Square *squareOf( const Node *node, Int change );

	std::vector<Square> m_squares;
	Node *m_all;
	Node *m_moved;
	Real m_loX, m_loY;
	Real m_sideInv;									///< 1 / the longer side of the map
};
