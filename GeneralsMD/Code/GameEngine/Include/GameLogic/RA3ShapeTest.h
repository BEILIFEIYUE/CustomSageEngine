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

// RA3ShapeTest.h -- OpenCNC (rules 4): Red Alert 3's tests of an object's shapes against a point or another shape, as the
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
// Stand-ins: the shapes' scale (the record's +36) is not read (as everywhere: our shapes have none); the bounding sphere
// that 994770 measures (the geometry's +20, its centre at +32 over the position) is not exported: the engine's (Generals'
// formula) for an object of one shape at its position, else a sphere about all of its shapes.

#pragma once

#include "Lib/BaseType.h"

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

	/// how many shapes the object has: its Red Alert 3 shapes (GeometryInfo::getRA3Shapes), else the engine's one
	Int shapeCount( const Object *obj );
	/// its shape i where it is now
	void placeShape( const Object *obj, Int i, Placed &out );
	/// a sphere of radius r at p as 9881D0 takes it (D074B0, Major set to r: an upright cylinder from p.z - r to p.z + r)
	void sphereAt( const Coord3D &p, Real r, Placed &out );
	/// 9881D0 for one pair of shapes
	Bool touch( const Placed &a, const Placed &b );
	/// whether any shape of the one object touches any of the other (9881D0)
	Bool objectsTouch( const Object *a, const Object *b );
	/// the object's bounding sphere (stand-in, above)
	void boundingSphere( const Object *obj, Coord3D &centre, Real &radius );
	/// 994770 (SPHERE): the bounding sphere within r of p (its centre at most r plus its radius away)
	Bool sphereTest( const Object *obj, const Coord3D &p, Real r );
	/// 9969C0 (EXTENTS_3D): sphereTest, then any of its shapes touches the sphere of radius r at p (9881D0)
	Bool extentsTest( const Object *obj, const Coord3D &p, Real r );
}
