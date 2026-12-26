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

// FILE: RA3GeometryInfo.cpp ///////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 object's shapes and contact points (XSD Geometry) beyond GeometryInfo's one shape
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <deque>
#include <map>
#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions

#define DEFINE_GEOMETRY_NAMES	// for GeometryNames[]
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/LogicSwitch.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3GeometryInfo &RA3GeometryInfo::of(const ThingTemplate *tt)
{
	return RA3GameObjectTemplate::of(tt).getGeometryInfo();
}

//-------------------------------------------------------------------------------------------------
/** A list for the session */
//-------------------------------------------------------------------------------------------------
/*static*/ const RA3GeometryInfo::ShapeList *RA3GeometryInfo::keep(const std::vector<RA3GeometryShape> &shapes)
{
	static std::deque<ShapeList> lists;
	lists.emplace_back();
	lists.back().shapes = shapes;
	return &lists.back();
}

//-------------------------------------------------------------------------------------------------
/** What GeometryInfo asks when a geometry changes, is saved or is asked for its bounds */
//-------------------------------------------------------------------------------------------------
class RA3GeometryInfo::Extension : public GeometryExtension
{
public:
	Extension() { GeometryInfo::setExtension(this); }
	virtual Int getShapeCount(const GeometryInfo &g) const override { return (Int)shapesOf(g)->size(); }
	virtual void placeShape(const GeometryInfo &g, Int i, const Coord3D &pos, Real angle, GeometryInfo &geom, Coord3D &at) const override
	{
		RA3GeometryInfo::placeShape(g, (size_t)i, pos, angle, geom, at);
	}
	virtual Bool usesShapeBounds() const override;
	virtual Bool getTop(const GeometryInfo &g, Real &top) const override;
	virtual Bool getBelow(const GeometryInfo &g, Real &below) const override;
	virtual void calcBounds(const GeometryInfo &g, Real &circleRadius, Real &sphereRadius, Real &centerZ) const override;
	virtual const GeometryShapes *xferShapes(Xfer *xfer, const GeometryShapes *shapes) const override;

	static const Extension s_instance;
};

const RA3GeometryInfo::Extension RA3GeometryInfo::Extension::s_instance;

//-------------------------------------------------------------------------------------------------
/** (P-B PF-08, GEOM_SPHERE) a Red Alert 3 game of rules 4 and GGC_RA3_GEOM_SPHERE_OLD unset: the bounding sphere and the
	* centre's height are the original's (987E80 / 987B70); else the engine's */
//-------------------------------------------------------------------------------------------------
Bool RA3GeometryInfo::Extension::usesShapeBounds() const
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	// (GGC_LOGIC_ENV keeps each site's answer for the game: as cheap as a const)
	return !(GGC_LOGIC_ENV("GGC_RA3_GEOM_SPHERE_OLD") && GGC_LOGIC_ENV("GGC_RA3_GEOM_SPHERE_OLD")[0] == '1');
}

// (R11.5 (5); IDA round 5, 4.4.1: the original's 0x987FE0) the bounding circle is the largest of the shapes', from the object's
// position: a sphere's or a cylinder's its offset's length and its radius, a box's that far to the corner furthest out.
// (P-B PF-08, GEOM_SPHERE; IDA round 33 R33-11, r33_results_C.md section 2.2, E1 + E2: 987FE0 -> 987E80 / 987B70) over the
// shapes (the list; else the one of the engine's fields at the position), each with its offset o:
//   the sphere (+0x14, from 0, the largest): a sphere |o| + R; a box sqrt((|ox| + R)^2 + (|oy| + r)^2 + (|oz| + h / 2)^2); a
//   cylinder |o| + sqrt((|oxy| + R)^2 + (|oz| + h / 2)^2) (the offset counted twice: the original's way, copied);
//   the box's heights (987B70, from 0: the origin always in): a sphere [oz - R, oz + R], the others [oz, oz + h]; the centre's
//   height (+0x20) their middle.
// A single shape at the position: the centre's height as the engine's (0 / h / 2); the sphere as the engine's but for a
// cylinder (sqrt(R^2 + (h / 2)^2), the engine's max(R, h / 2)). +0x18 / +0x1C (the centre's x / y) are not kept: the test of the sphere
// reads +0x14 and +0x20 alone (994770)
void RA3GeometryInfo::Extension::calcBounds(const GeometryInfo &g, Real &circleRadius, Real &sphereRadius, Real &centerZ) const
{
	const std::vector<RA3GeometryShape> *shapes = shapesOf(g);
	const Bool many = shapes != nullptr && !shapes->empty();
	if (many)
	{
		Real r = 0.0f;
		for (const RA3GeometryShape &s : *shapes)
		{
			const Real one = s.type == GEOMETRY_BOX ? (Real)sqrt(sqr(fabs(s.x) + s.majorRadius) + sqr(fabs(s.y) + s.minorRadius))
			                                        : (Real)sqrt(sqr(s.x) + sqr(s.y)) + s.majorRadius;
			if (one > r)
				r = one;
		}
		circleRadius = r;
	}

	RA3GeometryShape one;
	one.type = g.getGeomType();
	one.height = g.getRawHeight();
	one.majorRadius = g.getMajorRadius();
	one.minorRadius = g.getMinorRadius();
	one.x = one.y = one.z = 0.0f;
	const size_t count = many ? shapes->size() : 1;
	Real sphere = 0.0f, lo = 0.0f, hi = 0.0f;
	for (size_t i = 0; i < count; ++i)
	{
		const RA3GeometryShape &s = many ? (*shapes)[i] : one;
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
	sphereRadius = sphere;
	centerZ = (lo + hi) * 0.5f;
}

//-------------------------------------------------------------------------------------------------
/** (985C70, E1) the highest of its shapes: a sphere's radius, else its height, above its offset; at least 0.
	* GGC_RA3_SHAPES_TOP_OLD=1: the first shape's height, whatever its offset */
Bool RA3GeometryInfo::Extension::getTop(const GeometryInfo &g, Real &top) const
{
	const std::vector<RA3GeometryShape> *shapes = shapesOf( g );
	if (shapes == nullptr || shapes->empty() || !RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_SHAPES_TOP_OLD") ))
		return FALSE;
	top = 0.0f;
	for (const RA3GeometryShape &s : *shapes)
		top = std::max( top, s.z + (s.type == GEOMETRY_SPHERE ? s.majorRadius : s.height) );
	return TRUE;
}

/** (985D70, E1) the lowest of its shapes: a sphere's radius, else nothing, less its offset; at least 0. Command & Conquer 3's and Kane's Wrath's
	* have a rule of their own (1.9's 80CDAA: the sphere's radius alone). GGC_RA3_SHAPES_LOW_OLD=1: the first shape's, whatever its offset */
Bool RA3GeometryInfo::Extension::getBelow(const GeometryInfo &g, Real &below) const
{
	const std::vector<RA3GeometryShape> *shapes = shapesOf( g );
	if (shapes == nullptr || shapes->empty() || !RA3ObjectExtension::isNew( GGC_LOGIC_ENV("GGC_RA3_SHAPES_LOW_OLD") ))
		return FALSE;
	below = 0.0f;
	for (size_t i = 0; i < shapes->size(); ++i)
		below = std::max( below, ((*shapes)[i].type == GEOMETRY_SPHERE ? (*shapes)[i].majorRadius : 0.0f) - wholeOffsetZ( g, i ) );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool RA3GeometryInfo::scaleApart()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_SHAPE_SCALE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/*static*/ Real RA3GeometryInfo::wholeOffsetZ(const GeometryInfo &g, size_t i)
{
	const ShapeList *own = listOf( g );
	return (own->whole != nullptr && scaleApart() ? own->whole : own)->shapes[i].z;
}

/*static*/ void RA3GeometryInfo::relink(GeometryInfo &g, const GeometryInfo &made)
{
	const std::vector<RA3GeometryShape> *a = shapesOf( g ), *b = shapesOf( made );
	if (a == nullptr || b == nullptr || a->size() != b->size())
		return;
	for (size_t i = 0; i < a->size(); ++i)
	{
		const RA3GeometryShape &s = (*a)[i], &t = (*b)[i];
		if (s.type != t.type || s.height != t.height || s.majorRadius != t.majorRadius || s.minorRadius != t.minorRadius || s.x != t.x || s.y != t.y || s.z != t.z)
			return;
	}
	g.setShapes( made.getShapes() );
}

//-------------------------------------------------------------------------------------------------
const GeometryShapes *RA3GeometryInfo::Extension::xferShapes(Xfer *xfer, const GeometryShapes *old) const
{
	std::vector<RA3GeometryShape> shapes;
	if (xfer->getXferMode() != XFER_LOAD && old != nullptr)
		shapes = static_cast<const ShapeList *>(old)->shapes;
	UnsignedShort count = (UnsignedShort)shapes.size();
	xfer->xferUnsignedShort(&count);
	shapes.resize(count);
	for (RA3GeometryShape &s : shapes)
	{
		xfer->xferUser(&s.type, sizeof(GeometryType));
		xfer->xferReal(&s.height);
		xfer->xferReal(&s.majorRadius);
		xfer->xferReal(&s.minorRadius);
		xfer->xferReal(&s.x);
		xfer->xferReal(&s.y);
		xfer->xferReal(&s.z);
	}
	if (xfer->getXferMode() != XFER_LOAD)
		return old;
	return shapes.empty() ? nullptr : keep(shapes);
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GeometryInfo::placeShape(const GeometryInfo &g, size_t i, const Coord3D &pos, Real angle, GeometryInfo &geom, Coord3D &at)
{
	const RA3GeometryShape &s = (*shapesOf(g))[i];
	geom.set(s.type, g.getIsSmall(), s.height, s.majorRadius, s.minorRadius);
	const Real c = Cos(angle), sn = Sin(angle);
	at.x = pos.x + s.x * c - s.y * sn;
	at.y = pos.y + s.x * sn + s.y * c;
	at.z = pos.z + s.z;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GeometryInfo::setRaw(GeometryInfo &g, GeometryType type, Bool isSmall, Real height, Real majorRadius,
	Real minorRadius, const std::vector<RA3GeometryShape> &shapes)
{
	g.setRaw(type, isSmall, height, majorRadius, minorRadius, shapes.empty() ? nullptr : keep(shapes));
}

//-------------------------------------------------------------------------------------------------
/*static*/ GeometryInfo RA3GeometryInfo::scaled(const GeometryInfo &g, Real scale)
{
	GeometryInfo out = g;
	if (scale == 1.0f)
		return out;
	const GeometryShapes *list = nullptr;
	const std::vector<RA3GeometryShape> *own = shapesOf(g);
	if (own != nullptr && !own->empty())
	{
		static std::map<std::pair<const void *, Real>, const ShapeList *> s_scaled;	// each made once
		const ShapeList *&made = s_scaled[std::pair<const void *, Real>(own, scale)];
		if (made == nullptr)
		{
			std::vector<RA3GeometryShape> shapes = *own;
			for (RA3GeometryShape &s : shapes)
			{
				s.height *= scale;
				s.majorRadius *= scale;
				s.minorRadius *= scale;
				s.x *= scale;
				s.y *= scale;
				s.z *= scale;
			}
			ShapeList *kept = const_cast<ShapeList *>(keep(shapes));
			kept->whole = listOf(g);
			kept->scale = scale;
			made = kept;
		}
		list = made;
	}
	out.setRaw(g.getGeomType(), g.getIsSmall(), g.getRawHeight() * scale, g.getMajorRadius() * scale, g.getMinorRadius() * scale, list);
	return out;
}

//-------------------------------------------------------------------------------------------------
/*static*/ GeometryInfo RA3GeometryInfo::withHeight(const GeometryInfo &g, Real height)
{
	const std::vector<RA3GeometryShape> *own = shapesOf( g );
	const GeometryShapes *list = nullptr;
	if (own != nullptr && !own->empty())
	{
		static std::map<std::pair<const void *, Real>, const ShapeList *> s_made;	// (lists are kept for the session: each made once)
		const ShapeList *&made = s_made[std::pair<const void *, Real>( own, height )];
		if (made == nullptr)
		{
			std::vector<RA3GeometryShape> shapes = *own;
			for (RA3GeometryShape &s : shapes)
				if (s.type != GEOMETRY_SPHERE)
					s.height = height;
			made = keep( shapes );
		}
		list = made;
	}
	GeometryInfo out = g;
	out.setRaw( g.getGeomType(), g.getIsSmall(), g.getGeomType() == GEOMETRY_SPHERE ? g.getRawHeight() : height, g.getMajorRadius(), g.getMinorRadius(), list );
	return out;
}

//-------------------------------------------------------------------------------------------------
/*static*/ GeometryInfo RA3GeometryInfo::filteredByNames(const GeometryInfo &g, const std::vector<Int> &activeNameKeys)
{
	const std::vector<RA3GeometryShape> *own = shapesOf(g);
	if (own == nullptr || own->empty() || activeNameKeys.empty())
		return g;
	static std::map<std::pair<const void *, std::vector<Int> >, const ShapeList *> s_filtered;	// each made once (nullptr: none left)
	const std::pair<const void *, std::vector<Int> > key(own, activeNameKeys);
	std::map<std::pair<const void *, std::vector<Int> >, const ShapeList *>::const_iterator it = s_filtered.find(key);
	if (it == s_filtered.end())
	{
		std::vector<RA3GeometryShape> shapes;
		for (const RA3GeometryShape &s : *own)
			if (s.nameKey == (Int)NAMEKEY_INVALID || std::find(activeNameKeys.begin(), activeNameKeys.end(), s.nameKey) != activeNameKeys.end())
				shapes.push_back(s);
		it = s_filtered.insert(std::make_pair(key, shapes.empty() ? nullptr : keep(shapes))).first;
	}
	if (it->second == nullptr)
		return g;
	GeometryInfo out = g;
	const RA3GeometryShape &first = it->second->shapes[0];
	out.set(first.type, g.getIsSmall(), first.height, first.majorRadius, first.minorRadius);
	out.setShapes(it->second);
	return out;
}

//-------------------------------------------------------------------------------------------------
/// (985EC0) an object's shapes as one, at the object's own place. One: itself. Several, those that count all boxes: the box round them; else a
/// circle. One less than 1 in all its measures does not count. One that is shrunk (E1; who asks takes the measures times the shape's scale, which is 1 for the
/// box and the geometry's for the circle): the box is of its whole size, the circle's scaled radius is scaled once more. The original's oddity, kept.
/// GGC_RA3_SHAPE_SCALE_OLD=1: both scaled once
/*static*/ void RA3GeometryInfo::asOneShape( const GeometryInfo &whole, GeometryType &type, Real &major, Real &minor )
{
	const std::vector<RA3GeometryShape> *shapes = shapesOf( whole );
	if( shapes == nullptr || shapes->empty() )
		return;
	if( shapes->size() == 1 )
	{
		type = shapes->front().type;
		major = shapes->front().majorRadius;
		minor = shapes->front().minorRadius;
		return;
	}
	Real again = 1.0f;
	if( listOf( whole )->whole != nullptr && scaleApart() )
	{
		again = listOf( whole )->scale;
		shapes = &listOf( whole )->whole->shapes;
	}
	Real loX = FLT_MAX, loY = FLT_MAX, hiX = -FLT_MAX, hiY = -FLT_MAX;
	for( const RA3GeometryShape &s : *shapes )
	{
		if( s.majorRadius < 1.0f && s.minorRadius < 1.0f && s.height < 1.0f )
			continue;
		if( s.type != GEOMETRY_BOX )
		{
			type = GEOMETRY_CYLINDER;
			major = minor = whole.getBoundingCircleRadius() * again;
			return;
		}
		loX = std::min<Real>( loX, s.x - s.majorRadius );
		loY = std::min<Real>( loY, s.y - s.minorRadius );
		hiX = std::max<Real>( hiX, s.x + s.majorRadius );
		hiY = std::max<Real>( hiY, s.y + s.minorRadius );
	}
	type = GEOMETRY_BOX;
	major = hiX < loX ? -1.0f : (hiX - loX) * 0.5f;		// (none that counts: it covers nothing)
	minor = hiY < loY ? -1.0f : (hiY - loY) * 0.5f;
}

/*static*/ Bool RA3GeometryInfo::withShapes(const GeometryInfo &g, const std::vector<Bool> &kept, GeometryInfo &out)
{
	out = g;
	const std::vector<RA3GeometryShape> *own = shapesOf(g);
	if (own == nullptr || own->empty())
		return kept.empty() || kept[0];	// the one of the engine's fields
	static std::map<std::pair<const void *, std::vector<Bool> >, const ShapeList *> s_kept;	// each made once (nullptr: none left)
	const std::pair<const void *, std::vector<Bool> > key(own, kept);
	std::map<std::pair<const void *, std::vector<Bool> >, const ShapeList *>::const_iterator it = s_kept.find(key);
	if (it == s_kept.end())
	{
		std::vector<RA3GeometryShape> shapes;
		for (size_t i = 0; i < own->size(); ++i)
			if (i >= kept.size() || kept[i])
				shapes.push_back((*own)[i]);
		it = s_kept.insert(std::make_pair(key, shapes.empty() ? nullptr : keep(shapes))).first;
	}
	if (it->second == nullptr)
		return FALSE;
	const RA3GeometryShape &first = it->second->shapes[0];
	out.set(first.type, g.getIsSmall(), first.height, first.majorRadius, first.minorRadius);
	out.setShapes(it->second);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3GeometryInfo::parseShape(INI *ini, GeometryInfo &g)
{
	RA3GeometryShape shape;
	shape.type = (GeometryType)INI::scanIndexList(ini->getNextToken(), GeometryNames);
	shape.height = INI::scanReal(ini->getNextToken());
	shape.majorRadius = INI::scanReal(ini->getNextToken());
	shape.minorRadius = INI::scanReal(ini->getNextToken());
	shape.x = INI::scanReal(ini->getNextToken());
	shape.y = INI::scanReal(ini->getNextToken());
	shape.z = INI::scanReal(ini->getNextToken());
	if (const char *name = ini->getNextTokenOrNull())
		shape.nameKey = TheNameKeyGenerator ? (Int)TheNameKeyGenerator->nameToKey(name) : 0;
	std::vector<RA3GeometryShape> shapes;
	if (const std::vector<RA3GeometryShape> *own = shapesOf(g))
		shapes = *own;
	shapes.push_back(shape);
	g.setShapes(keep(shapes));
}

//-------------------------------------------------------------------------------------------------
void RA3GeometryInfo::parsePlacementShape(INI *ini)
{
	const char *type = ini->getNextToken();
	m_placementShape.shape = stricmp(type, "BOX") == 0 ? 3 : stricmp(type, "CYLINDER") == 0 ? 2 : 1;
	m_placementShape.major = INI::scanReal(ini->getNextToken());
	m_placementShape.minor = INI::scanReal(ini->getNextToken());
	m_placementShape.height = INI::scanReal(ini->getNextToken());
	m_placementShape.x = INI::scanReal(ini->getNextToken());
	m_placementShape.y = INI::scanReal(ini->getNextToken());
	m_placementShape.z = INI::scanReal(ini->getNextToken());
}
