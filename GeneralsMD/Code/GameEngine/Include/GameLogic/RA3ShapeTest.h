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

// RA3ShapeTest.h -- CustomSageEngine (rules 4): Red Alert 3's tests of an object's shapes against a point or another shape, as the
// original measures them (IDA round 29 C 29.3.1: 9970F0's five ways, the distance table CB85E0; round 30 C 30.4.2: 9881D0).
//
// A shape (Geometry.xsd: SPHERE, BOX, CYLINDER; the original's 40-byte record) sits at its object's position plus its
// Offset turned by the object's facing (it has no turn of its own). 9881D0 takes two geometries and tells whether any
// active shape of the one touches any of the other: their z intervals meet (a sphere's: its centre's z less / plus its
// radius, a box's or a cylinder's: from its Offset's z up its Height), and in XY, exactly, circle against circle
// (986A30), circle against a turned box (9868F0) or box against box by their separating axes (986790 / 986A90). A
// sphere is so an upright cylinder of its radius and twice its radius high, not a ball. E1 (r27 cp27.c 2852-3065, nu30
// 1327-1519) and E2 (986790's machine code). Not in PartitionManager.cpp (the coordinator's rule).
//
// The shapes' scale (the record's +36, set by 989690) is in our shapes' own measures (RA3GeometryInfo::scaled); but 9881D0 and 985D70
// take a shape's low side from its Offset's z unscaled (9881D0's v49; RA3GeometryInfo::wholeOffsetZ). The bounding sphere
// that 994770 measures (the geometry's +20, its centre at +32 over the position) is 987FE0's (IDA round 31 C p2 3, E2).

#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"

class Object;

namespace RA3ShapeTest
{
	/// one shape where it is
	struct Placed
	{
		Int type;        ///< GeometryType: GEOMETRY_SPHERE, GEOMETRY_CYLINDER or GEOMETRY_BOX
		Real x, y;       ///< its centre
		Real c, s;       ///< its object's facing: cosine and sine
		Real major;      ///< a box's half length (along its facing); else its radius
		Real minor;      ///< a box's half width; else its radius
		Real zLo, zHi;   ///< its z interval
	};

	/// how many shapes the object has: its Red Alert 3 shapes (RA3GeometryInfo::shapesOf), else the engine's one
	Int shapeCount( const Object *obj );
	Int shapeCount( const GeometryInfo &geom );
	/// its shape i where it is now
	void placeShape( const Object *obj, Int i, Placed &out );
	/// shape i of a geometry at that place
	void placeShape( const GeometryInfo &geom, const Coord3D &at, Real angle, Int i, Placed &out );
	/// the object's shape i where it is now for a line (986130): its low side scaled too
	void placeForLine( const Object *obj, Int i, Placed &out );
	/// a sphere of radius r at p as 9881D0 takes it (D074B0, Major set to r: an upright cylinder from p.z - r to p.z + r)
	void sphereAt( const Coord3D &p, Real r, Placed &out );
	/// 9881D0 for one pair of shapes
	Bool touch( const Placed &a, const Placed &b );
	/// whether any shape of the one object touches any of the other (9881D0)
	Bool objectsTouch( const Object *a, const Object *b );
	/// the same for two geometries, each at its place
	Bool geometriesTouch( const GeometryInfo &a, const Coord3D &posA, Real angleA, const GeometryInfo &b, const Coord3D &posB, Real angleB );
	/// the object's bounding sphere (987FE0: +20, its centre +32 over the position)
	void boundingSphere( const Object *obj, Coord3D &centre, Real &radius );
	/// 994770 (SPHERE): the bounding sphere within r of p (its centre at most r plus its radius away)
	Bool sphereTest( const Object *obj, const Coord3D &p, Real r );
	/// 9969C0 (EXTENTS_3D): sphereTest, then any of its shapes touches the sphere of radius r at p (9881D0)
	Bool extentsTest( const Object *obj, const Coord3D &p, Real r );
}
