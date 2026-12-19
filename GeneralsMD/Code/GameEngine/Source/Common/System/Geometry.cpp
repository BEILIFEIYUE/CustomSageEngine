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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Geometry.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, Aug 2002
// Desc:
///////////////////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_GEOMETRY_NAMES

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Common/Geometry.h"
#include "Common/INI.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "Common/GlobalData.h"	// (P-B PF-08: ra3SphereOn)
#include "Common/LogicSwitch.h"
#include "GameLogic/AIPathfind.h"

#include <deque>
#include <map>
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions


///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//=============================================================================
/*static*/ void GeometryInfo::parseGeometryType( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	((GeometryInfo*)store)->m_type = (GeometryType)INI::scanIndexList(ini->getNextToken(), GeometryNames);
	((GeometryInfo*)store)->calcBoundingStuff();
}

//=============================================================================
/*static*/ void GeometryInfo::parseGeometryIsSmall( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	((GeometryInfo*)store)->m_isSmall = INI::scanBool(ini->getNextToken());
	((GeometryInfo*)store)->calcBoundingStuff();
}

//=============================================================================
/*static*/ void GeometryInfo::parseGeometryHeight( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	((GeometryInfo*)store)->m_height = INI::scanReal(ini->getNextToken());
	((GeometryInfo*)store)->calcBoundingStuff();
}

//=============================================================================
/*static*/ void GeometryInfo::parseGeometryMajorRadius( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	((GeometryInfo*)store)->m_majorRadius = INI::scanReal(ini->getNextToken());
	((GeometryInfo*)store)->calcBoundingStuff();
}

//=============================================================================
/*static*/ void GeometryInfo::parseGeometryMinorRadius( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	((GeometryInfo*)store)->m_minorRadius = INI::scanReal(ini->getNextToken());
	((GeometryInfo*)store)->calcBoundingStuff();
}

//=============================================================================
/** OpenCNC (R11.5 (5)): the shapes, kept for the session: a geometry points at them, its copies (each object's) too */
static std::deque< std::vector<GeometryInfo::RA3Shape> > &ra3ShapeLists()
{
	static std::deque< std::vector<GeometryInfo::RA3Shape> > lists;
	return lists;
}

/*static*/ void GeometryInfo::parseRA3Shape( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	GeometryInfo *self = (GeometryInfo*)store;
	RA3Shape shape;
	shape.type = (GeometryType)INI::scanIndexList(ini->getNextToken(), GeometryNames);
	shape.height = INI::scanReal(ini->getNextToken());
	shape.majorRadius = INI::scanReal(ini->getNextToken());
	shape.minorRadius = INI::scanReal(ini->getNextToken());
	shape.x = INI::scanReal(ini->getNextToken());
	shape.y = INI::scanReal(ini->getNextToken());
	shape.z = INI::scanReal(ini->getNextToken());
	if (const char *nameTok = ini->getNextTokenOrNull())
		shape.nameKey = TheNameKeyGenerator ? (Int)TheNameKeyGenerator->nameToKey(nameTok) : 0;
	std::vector<RA3Shape> shapes;
	if (self->m_ra3Shapes)
		shapes = *self->m_ra3Shapes;
	shapes.push_back(shape);
	ra3ShapeLists().push_back(shapes);
	self->m_ra3Shapes = &ra3ShapeLists().back();
	self->calcBoundingStuff();
}

//=============================================================================
void GeometryInfo::getRA3Shape(size_t i, const Coord3D& pos, Real angle, GeometryInfo& geom, Coord3D& at) const
{
	const RA3Shape &s = (*m_ra3Shapes)[i];
	geom.set(s.type, m_isSmall, s.height, s.majorRadius, s.minorRadius);
	const Real c = Cos(angle), sn = Sin(angle);
	at.x = pos.x + s.x * c - s.y * sn;
	at.y = pos.y + s.x * sn + s.y * c;
	at.z = pos.z + s.z;
}

//-----------------------------------------------------------------------------
void GeometryInfo::set(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius)
{
	m_ra3Shapes = nullptr;
	m_type = type;
	m_isSmall = isSmall;

	switch(m_type)
	{
		case GEOMETRY_SPHERE:
			m_majorRadius = majorRadius;
			m_minorRadius = majorRadius;
			m_height = majorRadius;
			break;

		case GEOMETRY_CYLINDER:
			m_majorRadius = majorRadius;
			m_minorRadius = majorRadius;
			m_height = height;
			break;

		case GEOMETRY_BOX:
			m_majorRadius = majorRadius;
			m_minorRadius = minorRadius;
			m_height = height;
			break;
	};

	calcBoundingStuff();
}

//-----------------------------------------------------------------------------
void GeometryInfo::setRawFromSage(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius,
	const std::vector<RA3Shape> *shapes)
{
	m_type = type;
	m_isSmall = isSmall;
	m_height = height;
	m_majorRadius = majorRadius;
	m_minorRadius = minorRadius;
	if (shapes != nullptr && !shapes->empty())
	{
		ra3ShapeLists().push_back(*shapes);
		m_ra3Shapes = &ra3ShapeLists().back();
	}
	else
	{
		m_ra3Shapes = nullptr;
	}
	calcBoundingStuff();
}

//-----------------------------------------------------------------------------
static Real calcDotProduct(const Coord3D& a, const Coord3D& b)
{
	return a.x*b.x + a.y*b.y + a.z*b.z;
}

//-----------------------------------------------------------------------------
static Real calcDistSquared(const Coord3D& a, const Coord3D& b)
{
	return sqr(a.x - b.x) + sqr(a.y - b.y) + sqr(a.z - b.z);
}

//-----------------------------------------------------------------------------
static Real calcPointToLineDistSquared(const Coord3D& pt, const Coord3D& lineStart, const Coord3D& lineEnd)
{
	Coord3D line, lineToPt, closest;

	line.x = lineEnd.x - lineStart.x;
	line.y = lineEnd.y - lineStart.y;
	line.z = lineEnd.z - lineStart.z;

	lineToPt.x = pt.x - lineStart.x;
	lineToPt.y = pt.y - lineStart.y;
	lineToPt.z = pt.z - lineStart.z;

	Real dot = calcDotProduct(lineToPt, line);
	if (dot <= 0.0f)
	{
		// angle is obtuse
		return calcDistSquared(pt, lineStart);
	}

	Real lineLenSqr = calcDistSquared(lineStart, lineEnd);
	DEBUG_ASSERTCRASH(lineLenSqr==calcDotProduct(line,line),("hmm"));
	if (lineLenSqr <= dot)
	{
		return calcDistSquared(pt, lineEnd);
	}

  Real tmp = dot / lineLenSqr;

	closest.x = lineStart.x + tmp * line.x;
	closest.y = lineStart.y + tmp * line.y;
	closest.z = lineStart.z + tmp * line.z;

  return calcDistSquared(pt, closest);
}

//=============================================================================
Bool GeometryInfo::isIntersectedByLineSegment(const Coord3D& loc, const Coord3D& from, const Coord3D& to) const
{
	DEBUG_CRASH(("this call does not work properly for nonspheres yet. use with caution."));

	/// @todo srj -- treats everything as a sphere for now. fix.
	Real distSquared = calcPointToLineDistSquared(loc, from, to);
	return distSquared <= sqr(getBoundingSphereRadius());
}

//=============================================================================
// given an object with this geom, located at 'pos', and another obj with the given
// pos & geom, calc the min and max pitches from this to that.
void GeometryInfo::calcPitches(const Coord3D& thisPos, const GeometryInfo& that, const Coord3D& thatPos,
	Real& minPitch, Real& maxPitch) const
{
	Coord3D thisCenter;
	getCenterPosition(thisPos, thisCenter);

	Real dxy = sqrt(sqr(thatPos.x - thisCenter.x) + sqr(thatPos.y - thisCenter.y));

	Real dz;

	/** @todo srj -- this could be better, by calcing it for all the corners, not just top-center
		and bottom-center... oh well */
	dz = (thatPos.z + that.getMaxHeightAbovePosition()) - thisCenter.z;
	maxPitch = DETMATH_atan2(dz, dxy);

	dz = (thatPos.z - that.getMaxHeightBelowPosition()) - thisCenter.z;
	minPitch = DETMATH_atan2(dz, dxy);
}

//=============================================================================
// given an object with this geom, SET how far above the object's canonical position its max z should extend.
void GeometryInfo::setMaxHeightAbovePosition(Real z)
{
	m_ra3Shapes = nullptr;
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
			m_majorRadius = z;
			break;

		case GEOMETRY_BOX:
		case GEOMETRY_CYLINDER:
			m_height = z;
			break;
	};

	calcBoundingStuff();
}

//=============================================================================
// given an object with this geom, how far above the object's canonical position does its max z extend?
Real GeometryInfo::getMaxHeightAbovePosition() const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
			return m_majorRadius;

		case GEOMETRY_BOX:
		case GEOMETRY_CYLINDER:
			return m_height;
	};

	return 0.0f;
}

//=============================================================================
// given an object with this geom, how far below the object's canonical position does its max z extend?
Real GeometryInfo::getMaxHeightBelowPosition() const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
			return m_majorRadius;

		case GEOMETRY_BOX:
		case GEOMETRY_CYLINDER:
			return 0.0f;
	};

	return 0.0f;
}

//=============================================================================
// given an object with this geom, located at 'pos', where is the "center" of the geometry?
Real GeometryInfo::getZDeltaToCenterPosition() const
{
	if (ra3SphereOn())
		return m_ra3CenterZ;	// (P-B PF-08, GEOM_SPHERE: 987B70's +0x20)
	return (m_type == GEOMETRY_SPHERE) ? 0.0f : (m_height * 0.5f);
}

//=============================================================================
// given an object with this geom, located at 'pos', where is the "center" of the geometry?
void GeometryInfo::getCenterPosition(const Coord3D& pos, Coord3D& center) const
{
	center = pos;
	center.z += getZDeltaToCenterPosition();
}

//=============================================================================
void GeometryInfo::expandFootprint(Real radius)
{
	m_ra3Shapes = nullptr;
	m_majorRadius += radius;
	m_minorRadius += radius;
	calcBoundingStuff();
}

//=============================================================================
void GeometryInfo::get2DBounds(const Coord3D& geomCenter, Real angle, Region2D& bounds) const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		case GEOMETRY_CYLINDER:
		{
			bounds.lo.x = geomCenter.x - m_majorRadius;
			bounds.lo.y = geomCenter.y - m_majorRadius;
			bounds.hi.x = geomCenter.x + m_majorRadius;
			bounds.hi.y = geomCenter.y + m_majorRadius;
			break;
		}

		case GEOMETRY_BOX:
		{
			Real c = (Real)DETMATH_cos(angle);
			Real s = (Real)DETMATH_sin(angle);
			Real exc = m_majorRadius*c;
			Real eyc = m_minorRadius*c;
			Real exs = m_majorRadius*s;
			Real eys = m_minorRadius*s;
			Real x,y;
			x = geomCenter.x - exc - eys;
			y = geomCenter.y + eyc - exs;
			bounds.lo.x = x;
			bounds.lo.y = y;
			bounds.hi.x = x;
			bounds.hi.y = y;

			x = geomCenter.x + exc - eys;
			y = geomCenter.y + eyc + exs;
			if (bounds.lo.x > x) bounds.lo.x = x;
			if (bounds.lo.y > y) bounds.lo.y = y;
			if (bounds.hi.x < x) bounds.hi.x = x;
			if (bounds.hi.y < y) bounds.hi.y = y;

			x = geomCenter.x + exc + eys;
			y = geomCenter.y - eyc + exs;
			if (bounds.lo.x > x) bounds.lo.x = x;
			if (bounds.lo.y > y) bounds.lo.y = y;
			if (bounds.hi.x < x) bounds.hi.x = x;
			if (bounds.hi.y < y) bounds.hi.y = y;

			x = geomCenter.x - exc + eys;
			y = geomCenter.y - eyc - exs;
 			if (bounds.lo.x > x) bounds.lo.x = x;
			if (bounds.lo.y > y) bounds.lo.y = y;
			if (bounds.hi.x < x) bounds.hi.x = x;
			if (bounds.hi.y < y) bounds.hi.y = y;

			break;
		}
	}
}

//=============================================================================
void GeometryInfo::clipPointToFootprint(const Coord3D& geomCenter, Coord3D& ptToClip) const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		case GEOMETRY_CYLINDER:
		{
			Real dx = ptToClip.x - geomCenter.x;
			Real dy = ptToClip.y - geomCenter.y;
			Real radius = sqrt(sqr(dx) + sqr(dy));
			if (radius > m_majorRadius)
			{
				Real ratio = m_majorRadius / radius;
				ptToClip.x = geomCenter.x + dx * ratio;
				ptToClip.y = geomCenter.y + dy * ratio;
			}
			break;
		}

		case GEOMETRY_BOX:
		{
			ptToClip.x = clamp(geomCenter.x - m_majorRadius, ptToClip.x, geomCenter.x + m_majorRadius);
			ptToClip.y = clamp(geomCenter.y - m_minorRadius, ptToClip.y, geomCenter.y + m_minorRadius);
			break;
		}
	};
}

//=============================================================================
inline Bool isWithin(Real a, Real b, Real c) { return a<=b && b<=c; }

//=============================================================================
Bool GeometryInfo::isPointInFootprint(const Coord3D& geomCenter, const Coord3D& pt) const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		case GEOMETRY_CYLINDER:
		{
			Real dx = pt.x - geomCenter.x;
			Real dy = pt.y - geomCenter.y;
			Real radius = sqrt(sqr(dx) + sqr(dy));
			return (radius <= m_majorRadius);
			break;
		}

		case GEOMETRY_BOX:
		{
			return isWithin(geomCenter.x - m_majorRadius, pt.x, geomCenter.x + m_majorRadius) &&
							isWithin(geomCenter.y - m_minorRadius, pt.y, geomCenter.y + m_minorRadius);
		}
	};
	return false;
}

//=============================================================================
void GeometryInfo::makeRandomOffsetWithinFootprint(Coord3D& pt, const RandomValueClass& random) const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		case GEOMETRY_CYLINDER:
		{
#if 1
			// this is a better technique than the more obvious radius-and-angle
			// one, below, because the latter tends to clump more towards the center.
			Real maxDistSqr = sqr(m_majorRadius);
			Real distSqr;
			do
			{
				pt.x = RandomValueReal(random, -m_majorRadius, m_majorRadius);
				pt.y = RandomValueReal(random, -m_majorRadius, m_majorRadius);
				pt.z = 0.0f;
				distSqr = sqr(pt.x) + sqr(pt.y);
			} while (distSqr > maxDistSqr);
#else
			Real radius = RandomValueReal(random, 0.0f, m_boundingCircleRadius);
			Real angle = RandomValueReal(random, -PI, PI);
			pt.x = radius * Cos(angle);
			pt.y = radius * Sin(angle);
			pt.z = 0.0f;
#endif
			break;
		}

		case GEOMETRY_BOX:
		{
			pt.x = RandomValueReal(random, -m_majorRadius, m_majorRadius);
			pt.y = RandomValueReal(random, -m_minorRadius, m_minorRadius);
			pt.z = 0.0f;
			break;
		}
	};
}

//=============================================================================
void GeometryInfo::makeRandomOffsetOnPerimeter(Coord3D& pt) const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		case GEOMETRY_CYLINDER:
		{
			DEBUG_CRASH( ("GeometryInfo::makeRandomOffsetOnPerimeter() not implemented for SPHERE or CYLINDER extents. Using position.") );

			//Kris: Did not have time nor need to support non-box extents. I added this feature for script placement
			//      of boobytraps.
			pt.x = 0.0f;
			pt.y = 0.0f;
			break;
		}

		case GEOMETRY_BOX:
		{
			if( GameLogicRandomValueReal( 0.0f, 1.0f ) < 0.5f )
			{
				//Pick random point on x axis.
				pt.x = GameLogicRandomValueReal(-m_majorRadius, m_majorRadius);

				//Min or max the y axis value
				if( GameLogicRandomValueReal( 0.0f, 1.0f ) < 0.5f )
					pt.y = -m_minorRadius;
				else
					pt.y = m_minorRadius;
			}
			else
			{
				//Pick random point on y axis.
				pt.y = GameLogicRandomValueReal(-m_minorRadius, m_minorRadius);

				//Min or max the x axis value
				if( GameLogicRandomValueReal( 0.0f, 1.0f ) < 0.5f )
					pt.x = -m_majorRadius;
				else
					pt.x = m_majorRadius;
			}
			pt.z = 0.0f;
			break;
		}
	};
}

//=============================================================================
Real GeometryInfo::getFootprintArea() const
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		case GEOMETRY_CYLINDER:
		{
			return PI * sqr(m_boundingCircleRadius);
		}

		case GEOMETRY_BOX:
		{
			return 4.0f * m_majorRadius * m_minorRadius;
		}
	};

	DEBUG_CRASH(("should never get here"));
	return 0.0f;
}

//=============================================================================
void GeometryInfo::calcBoundingStuff()
{
	switch(m_type)
	{
		case GEOMETRY_SPHERE:
		{
			m_boundingSphereRadius = m_majorRadius;
			m_boundingCircleRadius = m_majorRadius;
			break;
		}
		case GEOMETRY_CYLINDER:
		{
			m_boundingCircleRadius = m_majorRadius;

			m_boundingSphereRadius = m_height*0.5;
			if (m_boundingSphereRadius < m_majorRadius)
				m_boundingSphereRadius = m_majorRadius;
			break;
		}

		case GEOMETRY_BOX:
		{
			m_boundingCircleRadius = sqrt(sqr(m_majorRadius) + sqr(m_minorRadius));
			m_boundingSphereRadius = sqrt(sqr(m_majorRadius) + sqr(m_minorRadius) + sqr(m_height*0.5));
			break;
		}
	};
	// OpenCNC (R11.5 (5); IDA round 5, 4.4.1: the original's 0x987FE0): the bounding circle is the largest of its shapes',
	// from the object's position: a sphere's or a cylinder's its offset's length and its radius, a box's that far to the
	// corner furthest out. (Its sphere: the first one's, as before; the original's is not known)
	if (m_ra3Shapes && !m_ra3Shapes->empty())
	{
		Real r = 0.0f;
		for (const RA3Shape &s : *m_ra3Shapes)
		{
			const Real one = s.type == GEOMETRY_BOX ? (Real)sqrt(sqr(fabs(s.x) + s.majorRadius) + sqr(fabs(s.y) + s.minorRadius))
			                                        : (Real)sqrt(sqr(s.x) + sqr(s.y)) + s.majorRadius;
			if (one > r)
				r = one;
		}
		m_boundingCircleRadius = r;
	}
	calcRA3Sphere();	// (P-B PF-08, GEOM_SPHERE)
}

// OpenCNC (P-B PF-08, GEOM_SPHERE; IDA round 33 R33-11, r33_results_C.md section 2.2, E1 + E2: 987FE0 -> 987E80 / 987B70) over the
// shapes (m_ra3Shapes; else the one of the engine's fields at the position), each with its offset o:
//   the sphere (+0x14, from 0, the largest): a sphere |o| + R; a box sqrt((|ox| + R)^2 + (|oy| + r)^2 + (|oz| + h / 2)^2); a
//   cylinder |o| + sqrt((|oxy| + R)^2 + (|oz| + h / 2)^2) (the offset counted twice: the original's way, copied);
//   the box's heights (987B70, from 0: the origin always in): a sphere [oz - R, oz + R], the others [oz, oz + h]; the centre's
//   height (+0x20) their middle.
// A single shape at the position: the centre's height as the engine's (0 / h / 2); the sphere as the engine's but for a
// cylinder (sqrt(R^2 + (h / 2)^2), the engine's max(R, h / 2)). STAND-IN: +0x18 / +0x1C (the centre's x / y) not kept (only
// +0x14 and +0x20 are read, 994770)
void GeometryInfo::calcRA3Sphere()
{
	RA3Shape one;
	one.type = m_type;
	one.height = m_height;
	one.majorRadius = m_majorRadius;
	one.minorRadius = m_minorRadius;
	one.x = one.y = one.z = 0.0f;
	const Bool many = m_ra3Shapes != nullptr && !m_ra3Shapes->empty();
	const size_t count = many ? m_ra3Shapes->size() : 1;
	Real sphere = 0.0f, lo = 0.0f, hi = 0.0f;
	for (size_t i = 0; i < count; ++i)
	{
		const RA3Shape &s = many ? (*m_ra3Shapes)[i] : one;
		const Real oxy = (Real)sqrt(sqr(s.x) + sqr(s.y));
		const Real o = (Real)sqrt(sqr(s.x) + sqr(s.y) + sqr(s.z));
		Real one3d, zlo, zhi;
		if (s.type == GEOMETRY_SPHERE)
		{
			one3d = o + s.majorRadius;
			zlo = s.z - s.majorRadius;
			zhi = s.z + s.majorRadius;
		}
		else if (s.type == GEOMETRY_BOX)
		{
			one3d = (Real)sqrt(sqr(fabs(s.x) + s.majorRadius) + sqr(fabs(s.y) + s.minorRadius) + sqr(fabs(s.z) + s.height * 0.5f));
			zlo = s.z;
			zhi = s.z + s.height;
		}
		else
		{
			one3d = o + (Real)sqrt(sqr(oxy + s.majorRadius) + sqr(fabs(s.z) + s.height * 0.5f));
			zlo = s.z;
			zhi = s.z + s.height;
		}
		if (one3d > sphere)
			sphere = one3d;
		if (zlo < lo)
			lo = zlo;
		if (zhi > hi)
			hi = zhi;
	}
	m_ra3SphereRadius = sphere;
	m_ra3CenterZ = (lo + hi) * 0.5f;
}

/*static*/ Bool GeometryInfo::ra3SphereOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	// (GGC_LOGIC_ENV keeps each site's answer for the game: as cheap as a const)
	return !(GGC_LOGIC_ENV("GGC_RA3_GEOM_SPHERE_OLD") && GGC_LOGIC_ENV("GGC_RA3_GEOM_SPHERE_OLD")[0] == '1');
}

// OpenCNC (P-B PF-08, GEOM_SCALE; IDA round 33 R33-11 3 (3) / R33-15 (4), E1 + E2: 989690 sets each shape's +36, then 987FE0)
// this geometry with every shape's offset, radii and height times scale; its shapes made once for each (shapes, scale) and
// kept for the session (as parseRA3Shape's)
GeometryInfo GeometryInfo::scaledRA3(Real scale) const
{
	GeometryInfo out = *this;
	if (scale == 1.0f)
		return out;
	out.m_height *= scale;
	out.m_majorRadius *= scale;
	out.m_minorRadius *= scale;
	if (m_ra3Shapes != nullptr && !m_ra3Shapes->empty())
	{
		static std::map<std::pair<const void *, Real>, const std::vector<RA3Shape> *> s_scaled;
		const std::pair<const void *, Real> key((const void *)m_ra3Shapes, scale);
		std::map<std::pair<const void *, Real>, const std::vector<RA3Shape> *>::const_iterator it = s_scaled.find(key);
		if (it != s_scaled.end())
			out.m_ra3Shapes = it->second;
		else
		{
			std::vector<RA3Shape> shapes = *m_ra3Shapes;
			for (RA3Shape &s : shapes)
			{
				s.height *= scale;
				s.majorRadius *= scale;
				s.minorRadius *= scale;
				s.x *= scale;
				s.y *= scale;
				s.z *= scale;
			}
			ra3ShapeLists().push_back(shapes);
			out.m_ra3Shapes = &ra3ShapeLists().back();
			s_scaled[key] = out.m_ra3Shapes;
		}
	}
	out.calcBoundingStuff();
	return out;
}

#if defined(RTS_DEBUG)
//=============================================================================
void GeometryInfo::tweakExtents(ExtentModType extentModType, Real extentModAmount)
{
	m_ra3Shapes = nullptr;
	switch(extentModType)
	{
		case EXTENTMOD_HEIGHT:
			m_height += extentModAmount;
			break;
		case EXTENTMOD_MAJOR:
			m_majorRadius += extentModAmount;
			break;
		case EXTENTMOD_MINOR:
			m_minorRadius += extentModAmount;
			break;
		case EXTENTMOD_TYPE:
			m_type = (GeometryType)((m_type + ((extentModType == EXTENTMOD_TYPE)?1:0)) % GEOMETRY_NUM_TYPES);
			break;
	}
	m_isSmall = false;
	calcBoundingStuff();
}
#endif

#if defined(RTS_DEBUG)
//=============================================================================
AsciiString GeometryInfo::getDescriptiveString() const
{
	AsciiString msg;
	msg.format("%d/%d(%g %g %g)", (Int)m_type, (Int)m_isSmall, m_majorRadius, m_minorRadius, m_height);
	return msg;
}
#endif

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void GeometryInfo::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void GeometryInfo::xfer( Xfer *xfer )
{

	// version
#if RETAIL_COMPATIBLE_XFER_SAVE
	XferVersion currentVersion = 1;
#else
	// 2: (OpenCNC, R11.5 (5)) a Red Alert 3 object's shapes
	XferVersion currentVersion = 2;
#endif
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// type
	xfer->xferUser( &m_type, sizeof( GeometryType ) );

	// is small
	xfer->xferBool( &m_isSmall );

	// height
	xfer->xferReal( &m_height );

	// major radius
	xfer->xferReal( &m_majorRadius );

	// minor radius
	xfer->xferReal( &m_minorRadius );

	// bouncing circle radius
	xfer->xferReal( &m_boundingCircleRadius );

	// bounding sphere radius
	xfer->xferReal( &m_boundingSphereRadius );

	if( version >= 2 )
	{
		UnsignedShort count = m_ra3Shapes ? (UnsignedShort)m_ra3Shapes->size() : 0;
		xfer->xferUnsignedShort( &count );
		std::vector<RA3Shape> shapes;
		if( xfer->getXferMode() != XFER_LOAD && m_ra3Shapes )
			shapes = *m_ra3Shapes;
		shapes.resize( count );
		for( UnsignedShort i = 0; i < count; ++i )
		{
			xfer->xferUser( &shapes[i].type, sizeof( GeometryType ) );
			xfer->xferReal( &shapes[i].height );
			xfer->xferReal( &shapes[i].majorRadius );
			xfer->xferReal( &shapes[i].minorRadius );
			xfer->xferReal( &shapes[i].x );
			xfer->xferReal( &shapes[i].y );
			xfer->xferReal( &shapes[i].z );
		}
		if( xfer->getXferMode() == XFER_LOAD )
		{
			if( count == 0 )
				m_ra3Shapes = nullptr;
			else
			{
				ra3ShapeLists().push_back( shapes );
				m_ra3Shapes = &ra3ShapeLists().back();
			}
		}
	}
	if( xfer->getXferMode() == XFER_LOAD )
		calcRA3Sphere();	// (P-B PF-08, GEOM_SPHERE: not saved, made from what was loaded)

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void GeometryInfo::loadPostProcess()
{

}

// ------------------------------------------------------------------------------------------------
GeometryInfo GeometryInfo::filteredRA3ByName(Int activeNameKey) const
{
	if (activeNameKey == (Int)NAMEKEY_INVALID)
		return *this;
	std::vector<Int> keys(1, activeNameKey);
	return filteredRA3ByNames(keys);
}

GeometryInfo GeometryInfo::filteredRA3ByNames(const std::vector<Int> &activeNameKeys) const
{
	if (!m_ra3Shapes || m_ra3Shapes->empty() || activeNameKeys.empty())
		return *this;
	static std::map<std::pair<const std::vector<RA3Shape> *, std::vector<Int>>, const std::vector<RA3Shape> *> s_cache;
	const auto key = std::make_pair(m_ra3Shapes, activeNameKeys);
	const std::vector<RA3Shape> *listPtr = nullptr;
	auto it = s_cache.find(key);
	if (it != s_cache.end())
	{
		listPtr = it->second;
	}
	else
	{
		std::vector<RA3Shape> filtered;
		for (const RA3Shape &s : *m_ra3Shapes)
		{
			Bool keep = (s.nameKey == (Int)NAMEKEY_INVALID);
			if (!keep)
				for (Int ak : activeNameKeys)
					if (s.nameKey == ak)
					{
						keep = TRUE;
						break;
					}
			if (keep)
				filtered.push_back(s);
		}
		if (!filtered.empty())
		{
			ra3ShapeLists().push_back(filtered);
			listPtr = &ra3ShapeLists().back();
		}
		s_cache[key] = listPtr;
	}
	if (!listPtr || listPtr->empty())
		return *this;
	GeometryInfo out = *this;
	const RA3Shape &first = (*listPtr)[0];
	out.set(first.type, m_isSmall, first.height, first.majorRadius, first.minorRadius);
	out.m_ra3Shapes = listPtr;
	out.calcBoundingStuff();
	return out;
}
