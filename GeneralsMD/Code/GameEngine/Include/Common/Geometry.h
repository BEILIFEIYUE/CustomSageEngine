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

// FILE: Geometry.h ///////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:	 Geometry descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/RandomValue.h"
#include "Common/Snapshot.h"

class INI;

//-------------------------------------------------------------------------------------------------
/** Geometry type descriptions, keep this in the same order as GeometryNames[] below
	*
	* NOTE: Do *NOT* change the order of these defines unless you update the
	* partition manager ... in particular theCollideTestProcs depend on the
	* order of this geometry and the fact that the values start at 1
	*/
//-------------------------------------------------------------------------------------------------
enum GeometryType CPP_11(: Int)
{
	GEOMETRY_SPHERE,			///< partition/collision testing as sphere. (majorRadius = radius)
	GEOMETRY_CYLINDER,		///< partition/collision testing as cylinder. (majorRadius = radius, height = height)
	GEOMETRY_BOX,					///< partition/collision testing as rectangular box (majorRadius = half len in forward dir; minorRadius = half len in side dir; height = height)

	GEOMETRY_NUM_TYPES,
	GEOMETRY_FIRST = 0
};

#ifdef DEFINE_GEOMETRY_NAMES
static const char *const GeometryNames[] =
{
	"SPHERE",
	"CYLINDER",
	"BOX",
	nullptr
};
static_assert(ARRAY_SIZE(GeometryNames) == GEOMETRY_NUM_TYPES + 1, "Incorrect array size");
#endif  // end DEFINE_GEOMETRY_NAMES

//-------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)
enum ExtentModType CPP_11(: Int)
{
	EXTENTMOD_INVALID = 0,
	EXTENTMOD_TYPE = 1,
	EXTENTMOD_MAJOR = 2,
	EXTENTMOD_MINOR = 3,
	EXTENTMOD_HEIGHT = 4,
};
static const Real EXTENT_BIG_CHANGE = 10.0f;
#endif

class GeometryInfo;

/** Several shapes of an object, of a later engine (kept by it for the session, never changed) */
class GeometryShapes
{
public:
	virtual ~GeometryShapes() {}
};

/** What such an engine does with them */
class GeometryExtension
{
public:
	virtual ~GeometryExtension() {}
	/// whether the bounding sphere and its centre are the shapes' in this game
	virtual Bool usesShapeBounds() const = 0;
	/// the bounding circle (as it is, without shapes), the sphere and its centre's height
	virtual void calcBounds(const GeometryInfo &g, Real &circleRadius, Real &sphereRadius, Real &centerZ) const = 0;
	/// saves or loads the shapes; the ones the geometry has then
	virtual const GeometryShapes *xferShapes(Xfer *xfer, const GeometryShapes *shapes) const = 0;
	virtual Int getShapeCount(const GeometryInfo &g) const = 0;
	/// how high its shapes reach above its position; FALSE: the engine's own fields say
	virtual Bool getTop(const GeometryInfo &g, Real &top) const = 0;
	/// how far they reach below it, at least 0; FALSE: the engine's own fields say
	virtual Bool getBelow(const GeometryInfo &g, Real &below) const = 0;
	/// one of the shapes as a geometry of its own and where it is, for an object at pos facing angle
	virtual void placeShape(const GeometryInfo &g, Int i, const Coord3D &pos, Real angle, GeometryInfo &geom, Coord3D &at) const = 0;
};

//-------------------------------------------------------------------------------------------------
/** Geometry information */
//-------------------------------------------------------------------------------------------------
class GeometryInfo : public Snapshot
{
private:
	GeometryType m_type;
	Bool m_isSmall;						///< if true, geometry is assumed to fit in a single partition cell
	Real m_height;
	Real m_majorRadius;
	Real m_minorRadius;

	Real m_boundingCircleRadius;	///< not in INI file -- size of bounding circle (2d)
	Real m_boundingSphereRadius;	///< not in INI -- size of bounding sphere (3d)
	/// all of the object's shapes, for an engine whose objects may have several (this one's fields are the first); not owned.
	/// Whatever changes the geometry afterwards (set, setMajorRadius...) leaves the one of the fields
	const GeometryShapes *m_shapes = nullptr;
	Real m_shapesSphereRadius = 0.0f;		///< the bounding sphere and its centre's height over the shapes (GeometryExtension)
	Real m_shapesCenterZ = 0.0f;
	static const GeometryExtension *s_extension;
	static Bool usesShapeBounds() { return s_extension != nullptr && s_extension->usesShapeBounds(); }

	void calcBoundingStuff();

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

	static void parseGeometryType( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ );
	static void parseGeometryIsSmall( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ );
	static void parseGeometryHeight( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ );
	static void parseGeometryMajorRadius( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ );
	static void parseGeometryMinorRadius( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ );
	static void setExtension(const GeometryExtension *extension) { s_extension = extension; }
	const GeometryShapes *getShapes() const { return m_shapes; }
	void setShapes(const GeometryShapes *shapes);
	Int getShapeCount() const { return m_shapes ? s_extension->getShapeCount(*this) : 1; }
	void placeShape(Int i, const Coord3D &pos, Real angle, GeometryInfo &geom, Coord3D &at) const { s_extension->placeShape(*this, i, pos, angle, geom, at); }	///< (with shapes only)

	GeometryInfo(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius)
	{
		m_boundingCircleRadius = 0.0f;
		m_boundingSphereRadius = 0.0f;
		set(type, isSmall, height, majorRadius, minorRadius);
	}

	void set(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius);
	/// the values as they are (no radius or height clamped), and the shapes
	void setRaw(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius, const GeometryShapes *shapes);
	Real getRawHeight() const { return m_height; }

	// bleah, icky but needed for legacy code
	void setMajorRadius(Real majorRadius)
	{
		m_shapes = nullptr;
		m_majorRadius = majorRadius;
		calcBoundingStuff();
	}

	// bleah, icky but needed for legacy code
	void setMinorRadius(Real minorRadius)
	{
		m_shapes = nullptr;
		m_minorRadius = minorRadius;
		calcBoundingStuff();
	}

	GeometryType getGeomType() const { return m_type; }
	Bool getIsSmall() const { return m_isSmall; }
	Real getMajorRadius() const { return m_majorRadius; }	// x-axis
	Real getMinorRadius() const { return m_minorRadius; }	// y-axis

	// this has been removed and should never need to be called...
	// you should generally call getMaxHeightAbovePosition() instead. (srj)
	//inline Real getGeomHeight() const { return m_height; }				// z-axis

	Real getBoundingCircleRadius() const { return m_boundingCircleRadius; }
	Real getBoundingSphereRadius() const { return usesShapeBounds() ? m_shapesSphereRadius : m_boundingSphereRadius; }

	Bool isIntersectedByLineSegment(const Coord3D& loc, const Coord3D& from, const Coord3D& to) const;

	Real getFootprintArea() const;

	// given an object with this geom, how far above the object's canonical position does its max z extend?
	Real getMaxHeightAbovePosition() const;

	// given an object with this geom, how far below the object's canonical position does its max z extend?
	Real getMaxHeightBelowPosition() const;

	// given an object with this geom, how far above/below the object's canonical position is its center?
	Real getZDeltaToCenterPosition() const;

	// given an object with this geom, located at 'pos', where is the "center" of the geometry?
	void getCenterPosition(const Coord3D& pos, Coord3D& center) const;

	// given an object with this geom, located at 'pos', and another obj with the given
	// pos & geom, calc the min and max pitches from this to that.
	void calcPitches(const Coord3D& thisPos, const GeometryInfo& that, const Coord3D& thatPos,
		Real& minPitch, Real& maxPitch) const;

	/// expand the 2d footprint
	void expandFootprint(Real radius);

	/// get the 2d bounding box
	void get2DBounds(const Coord3D& geomCenter, Real angle, Region2D& bounds	) const;

	void makeRandomOffsetWithinFootprint(Coord3D& pt, const RandomValueClass& random = LogicRandomValueClass()) const;
	void makeRandomOffsetOnPerimeter(Coord3D& pt) const; ///< Chooses a random point on the extent border. Uses game logic random!

	void clipPointToFootprint(const Coord3D& geomCenter, Coord3D& ptToClip) const;

	Bool isPointInFootprint(const Coord3D& geomCenter, const Coord3D& pt) const;

	// given an object with this geom, SET how far above the object's canonical position its max z should extend.
	void setMaxHeightAbovePosition(Real z);

#if defined(RTS_DEBUG)
	void tweakExtents(ExtentModType extentModType, Real extentModAmount);
	AsciiString getDescriptiveString() const;
#endif

};
