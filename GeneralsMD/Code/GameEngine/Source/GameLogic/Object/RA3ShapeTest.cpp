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

// RA3ShapeTest.cpp -- OpenCNC (rules 4): see GameLogic/RA3ShapeTest.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3ShapeTest.h"
#include "Common/Geometry.h"
#include "GameLogic/Object.h"

#include <cmath>
#include <vector>

namespace RA3ShapeTest
{

//-------------------------------------------------------------------------------------------------
Int shapeCount( const Object *obj )
{
	const std::vector<GeometryInfo::RA3Shape> *shapes = obj->getGeometryInfo().getRA3Shapes();
	return ( shapes != nullptr && !shapes->empty() ) ? (Int)shapes->size() : 1;
}

//-------------------------------------------------------------------------------------------------
static void place( Placed &p, Int type, Real height, Real major, Real minor, Real ox, Real oy, Real oz, const Coord3D &at,
	Real c, Real s )
{
	p.type = type;
	p.x = at.x + ox * c - oy * s;
	p.y = at.y + ox * s + oy * c;
	p.c = c;
	p.s = s;
	p.major = major;
	p.minor = type == GEOMETRY_BOX ? minor : major;
	const Real z = at.z + oz;
	if ( type == GEOMETRY_SPHERE )
	{
		p.zLo = z - major;
		p.zHi = z + major;
	}
	else
	{
		p.zLo = z;
		p.zHi = z + height;
	}
}

//-------------------------------------------------------------------------------------------------
void placeShape( const Object *obj, Int i, Placed &out )
{
	const GeometryInfo &g = obj->getGeometryInfo();
	const Coord3D &at = *obj->getPosition();
	const Real angle = obj->getOrientation();
	const Real c = Cos( angle ), s = Sin( angle );
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
	if ( shapes == nullptr || shapes->empty() )
	{
		// the engine's one at the position. A template without a Geometry has the engine's default, a sphere of radius 1:
		// so has the original at run time (7EC920 / 98C240: one SPHERE, height 1, radius 1, active; IDA round 30 C
		// 30.4.2, which corrects round 29 C's "no shapes")
		place( out, g.getGeomType(), g.getMaxHeightAbovePosition(), g.getMajorRadius(), g.getMinorRadius(), 0.0f, 0.0f, 0.0f,
			at, c, s );
		return;
	}
	const GeometryInfo::RA3Shape &r = (*shapes)[i];
	place( out, r.type, r.height, r.majorRadius, r.minorRadius, r.x, r.y, r.z, at, c, s );
}

//-------------------------------------------------------------------------------------------------
void sphereAt( const Coord3D &p, Real r, Placed &out )
{
	out.type = GEOMETRY_SPHERE;
	out.x = p.x;
	out.y = p.y;
	out.c = 1.0f;
	out.s = 0.0f;
	out.major = r;
	out.minor = r;
	out.zLo = p.z - r;
	out.zHi = p.z + r;
}

//-------------------------------------------------------------------------------------------------
/** 986790: two turned boxes overlap unless one of their four axes separates them */
static Bool boxesTouch( const Placed &a, const Placed &b )
{
	const Real dx = b.x - a.x, dy = b.y - a.y;
	const Real axes[4][2] = { { a.c, a.s }, { -a.s, a.c }, { b.c, b.s }, { -b.s, b.c } };
	for ( Int k = 0; k < 4; ++k )
	{
		const Real ux = axes[k][0], uy = axes[k][1];
		const Real ra = a.major * fabs( a.c * ux + a.s * uy ) + a.minor * fabs( -a.s * ux + a.c * uy );
		const Real rb = b.major * fabs( b.c * ux + b.s * uy ) + b.minor * fabs( -b.s * ux + b.c * uy );
		if ( fabs( dx * ux + dy * uy ) > ra + rb )
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
Bool touch( const Placed &a, const Placed &b )
{
	if ( a.zHi < b.zLo || b.zHi < a.zLo )
		return FALSE;
	const Bool boxA = a.type == GEOMETRY_BOX, boxB = b.type == GEOMETRY_BOX;
	if ( !boxA && !boxB )
	{
		// 986A30: circle against circle
		const Real dx = a.x - b.x, dy = a.y - b.y, rr = a.major + b.major;
		return dx * dx + dy * dy <= rr * rr;
	}
	if ( boxA && boxB )
		return boxesTouch( a, b );
	// 9868F0: the circle's centre in the box's frame, its distance from the box
	const Placed &box = boxA ? a : b;
	const Placed &circle = boxA ? b : a;
	const Real dx = circle.x - box.x, dy = circle.y - box.y;
	const Real lx = dx * box.c + dy * box.s, ly = -dx * box.s + dy * box.c;
	Real qx = fabs( lx ) - box.major, qy = fabs( ly ) - box.minor;
	qx = qx > 0.0f ? qx : 0.0f;
	qy = qy > 0.0f ? qy : 0.0f;
	return qx * qx + qy * qy <= circle.major * circle.major;
}

//-------------------------------------------------------------------------------------------------
Bool objectsTouch( const Object *a, const Object *b )
{
	const Int na = shapeCount( a ), nb = shapeCount( b );
	Placed pa, pb;
	for ( Int i = 0; i < na; ++i )
	{
		placeShape( a, i, pa );
		for ( Int j = 0; j < nb; ++j )
		{
			placeShape( b, j, pb );
			if ( touch( pa, pb ) )
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void boundingSphere( const Object *obj, Coord3D &centre, Real &radius )
{
	const GeometryInfo &g = obj->getGeometryInfo();
	const Coord3D &at = *obj->getPosition();
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
	centre = at;
	if ( shapes == nullptr || shapes->empty() )
	{
		centre.z += g.getZDeltaToCenterPosition();
		radius = g.getBoundingSphereRadius();
		return;
	}
	// about the position's upright line, from the lowest of the shapes to the highest
	Real lo = 0.0f, hi = 0.0f;
	for ( size_t i = 0; i < shapes->size(); ++i )
	{
		const GeometryInfo::RA3Shape &r = (*shapes)[i];
		const Real zLo = r.type == GEOMETRY_SPHERE ? r.z - r.majorRadius : r.z;
		const Real zHi = r.type == GEOMETRY_SPHERE ? r.z + r.majorRadius : r.z + r.height;
		if ( i == 0 || zLo < lo )
			lo = zLo;
		if ( i == 0 || zHi > hi )
			hi = zHi;
	}
	const Real mid = 0.5f * ( lo + hi );
	centre.z = at.z + mid;
	radius = 0.0f;
	for ( size_t i = 0; i < shapes->size(); ++i )
	{
		const GeometryInfo::RA3Shape &r = (*shapes)[i];
		const Real across = r.type == GEOMETRY_BOX
			? (Real)sqrt( ( fabs( r.x ) + r.majorRadius ) * ( fabs( r.x ) + r.majorRadius ) + ( fabs( r.y ) + r.minorRadius ) * ( fabs( r.y ) + r.minorRadius ) )
			: (Real)sqrt( r.x * r.x + r.y * r.y ) + r.majorRadius;
		const Real zLo = r.type == GEOMETRY_SPHERE ? r.z - r.majorRadius : r.z;
		const Real zHi = r.type == GEOMETRY_SPHERE ? r.z + r.majorRadius : r.z + r.height;
		const Real up = fabs( zHi - mid ) > fabs( zLo - mid ) ? fabs( zHi - mid ) : fabs( zLo - mid );
		const Real one = (Real)sqrt( across * across + up * up );
		if ( one > radius )
			radius = one;
	}
}

//-------------------------------------------------------------------------------------------------
Bool sphereTest( const Object *obj, const Coord3D &p, Real r )
{
	Coord3D centre;
	Real radius;
	boundingSphere( obj, centre, radius );
	const Real dx = p.x - centre.x, dy = p.y - centre.y, dz = p.z - centre.z;
	const Real reach = r + radius;
	return dx * dx + dy * dy + dz * dz <= reach * reach;
}

//-------------------------------------------------------------------------------------------------
Bool extentsTest( const Object *obj, const Coord3D &p, Real r )
{
	if ( !sphereTest( obj, p, r ) )
		return FALSE;
	Placed blast, shape;
	sphereAt( p, r, blast );
	const Int n = shapeCount( obj );
	for ( Int i = 0; i < n; ++i )
	{
		placeShape( obj, i, shape );
		if ( touch( shape, blast ) )
			return TRUE;
	}
	return FALSE;
}

}	// namespace RA3ShapeTest
