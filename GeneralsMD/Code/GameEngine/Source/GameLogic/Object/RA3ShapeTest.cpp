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

// RA3ShapeTest.cpp -- CustomSageEngine (rules 4): see GameLogic/RA3ShapeTest.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3ShapeTest.h"
#include "Common/Geometry.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"

#include <cmath>
#include <vector>

namespace RA3ShapeTest
{

//-------------------------------------------------------------------------------------------------
Int shapeCount( const GeometryInfo &geom )
{
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(geom);
	return ( shapes != nullptr && !shapes->empty() ) ? (Int)shapes->size() : 1;
}

Int shapeCount( const Object *obj )
{
	return shapeCount( obj->getGeometryInfo() );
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
	placeShape( obj->getGeometryInfo(), *obj->getPosition(), obj->getOrientation(), i, out );
}

static void placeScaled( const GeometryInfo &g, const Coord3D &at, Real angle, Int i, Placed &out )
{
	const Real c = Cos( angle ), s = Sin( angle );
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	if ( shapes == nullptr || shapes->empty() )
	{
		// the engine's one at the position. A template without a Geometry has the engine's default, a sphere of radius 1:
		// so has the original at run time (7EC920 / 98C240: one SPHERE, height 1, radius 1, active; IDA round 30 C
		// 30.4.2, which corrects round 29 C's "no shapes")
		place( out, g.getGeomType(), g.getMaxHeightAbovePosition(), g.getMajorRadius(), g.getMinorRadius(), 0.0f, 0.0f, 0.0f,
			at, c, s );
		return;
	}
	const RA3GeometryShape &r = (*shapes)[i];
	place( out, r.type, r.height, r.majorRadius, r.minorRadius, r.x, r.y, r.z, at, c, s );
}

void placeForLine( const Object *obj, Int i, Placed &out )
{
	placeScaled( obj->getGeometryInfo(), *obj->getPosition(), obj->getOrientation(), i, out );
}

/// (988110, 9881D0, E1) the heights as it adds them up: high, the place's and (the measure and the offset); low, the place's less (a sphere's radius less the
/// offset unscaled). CSE_RA3_SHAPE_SCALE_OLD=1: from the offset scaled
void placeShape( const GeometryInfo &g, const Coord3D &at, Real angle, Int i, Placed &out )
{
	placeScaled( g, at, angle, i, out );
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SHAPE_SCALE_OLD");
	if ( shapes == nullptr || shapes->empty() || (old != nullptr && old[0] == '1') )
		return;
	const RA3GeometryShape &r = (*shapes)[i];
	const Bool sphere = r.type == GEOMETRY_SPHERE;
	out.zHi = at.z + ((sphere ? r.majorRadius : r.height) + r.z);
	out.zLo = at.z - ((sphere ? r.majorRadius : 0.0f) - RA3GeometryInfo::wholeOffsetZ( g, i ));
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
	return geometriesTouch( a->getGeometryInfo(), *a->getPosition(), a->getOrientation(), b->getGeometryInfo(), *b->getPosition(),
		b->getOrientation() );
}

Bool geometriesTouch( const GeometryInfo &a, const Coord3D &posA, Real angleA, const GeometryInfo &b, const Coord3D &posB, Real angleB )
{
	const Int na = shapeCount( a ), nb = shapeCount( b );
	Placed pa, pb;
	for ( Int i = 0; i < na; ++i )
	{
		placeShape( a, posA, angleA, i, pa );
		for ( Int j = 0; j < nb; ++j )
		{
			placeShape( b, posB, angleB, j, pb );
			if ( touch( pa, pb ) )
				return TRUE;
		}
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
/** (e13_dmgc; IDA round 31 C p2 3, E2: 987FE0 / 987E80 / 987B70) the geometry's bounding sphere as 987FE0 makes it: +20 the
	largest of the shapes' 987E80, measured from the object's origin (a sphere: |offset| + radius; a box: sqrt((|ox| + major)^2
	+ (|oy| + minor)^2 + (|oz| + height / 2)^2); a cylinder: |offset| + sqrt((|oxy| + radius)^2 + (|oz| + height / 2)^2), its
	offset counted twice, as the original), at least 0; +32 the z of the middle of their local box (987B70; a sphere from
	its centre less to plus its radius, a box or a cylinder from its offset's z up its height), which starts as the
	origin's (so it holds it). The engine's one shape (no Red Alert 3 shapes) the same way (a cylinder's radius then
	sqrt(r^2 + (h / 2)^2), not Generals' max(h / 2, r)). A scale (+36) is in the shapes' measures (RA3GeometryInfo::scaled) */
void boundingSphere( const Object *obj, Coord3D &centre, Real &radius )
{
	const GeometryInfo &g = obj->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	Real lo = 0.0f, hi = 0.0f;
	radius = 0.0f;
	auto one = [&]( Int type, Real h, Real r, Real m, Real ox, Real oy, Real oz )
	{
		Real rr;
		if ( type == GEOMETRY_BOX )
		{
			const Real a = (Real)fabs( ox ) + r, b = (Real)fabs( oy ) + m, z = (Real)fabs( oz ) + 0.5f * h;
			rr = (Real)sqrt( a * a + b * b + z * z );
		}
		else if ( type == GEOMETRY_SPHERE )
			rr = (Real)sqrt( ox * ox + oy * oy + oz * oz ) + r;
		else
		{
			const Real a = (Real)sqrt( ox * ox + oy * oy ) + r, z = (Real)fabs( oz ) + 0.5f * h;
			rr = (Real)sqrt( ox * ox + oy * oy + oz * oz ) + (Real)sqrt( a * a + z * z );
		}
		if ( rr > radius )
			radius = rr;
		const Real zLo = type == GEOMETRY_SPHERE ? oz - r : oz;
		const Real zHi = type == GEOMETRY_SPHERE ? oz + r : oz + h;
		if ( zLo < lo )
			lo = zLo;
		if ( zHi > hi )
			hi = zHi;
	};
	if ( shapes == nullptr || shapes->empty() )
		one( g.getGeomType(), g.getMaxHeightAbovePosition(), g.getMajorRadius(), g.getMinorRadius(), 0.0f, 0.0f, 0.0f );
	else
		for ( size_t i = 0; i < shapes->size(); ++i )
		{
			const RA3GeometryShape &s = (*shapes)[i];
			one( s.type, s.height, s.majorRadius, s.minorRadius, s.x, s.y, s.z );
		}
	centre = *obj->getPosition();
	centre.z += 0.5f * ( lo + hi );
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
