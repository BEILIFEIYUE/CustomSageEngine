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
#include <vector>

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

//-------------------------------------------------------------------------------------------------
/** Geometry information */
//-------------------------------------------------------------------------------------------------
class GeometryInfo : public Snapshot
{
public:
	/// OpenCNC (Red Alert 3, R11.5 (5); IDA round 5, 4.4.1, 4.4.3): one of an object's shapes: its type, height, radii, and
	/// its offset from the object's position, in the object's frame (it turns with the object)
	struct RA3Shape
	{
		GeometryType type;
		Real height;
		Real majorRadius;
		Real minorRadius;
		Real x, y, z;
		Int nameKey = 0;
	};

private:
	GeometryType m_type;
	Bool m_isSmall;						///< if true, geometry is assumed to fit in a single partition cell
	Real m_height;
	Real m_majorRadius;
	Real m_minorRadius;

	Real m_boundingCircleRadius;	///< not in INI file -- size of bounding circle (2d)
	Real m_boundingSphereRadius;	///< not in INI -- size of bounding sphere (3d)
	/// OpenCNC (R11.5 (5)): all of a Red Alert 3 object's (active) shapes, when it has more than one or one off its position
	/// (the engine's fields are the first one); not owned, kept for the session (parseRA3Shape); nullptr: just the one.
	/// Whatever changes the geometry afterwards (set, setMajorRadius...) leaves the one of the engine's fields
	const std::vector<RA3Shape> *m_ra3Shapes = nullptr;
	/// OpenCNC (P-B PF-08, GEOM_SPHERE; IDA round 33 R33-11, r33_results_C.md section 2.2, E1 + E2: 987E80 / 987B70) the original's
	/// bounding sphere (+0x14) and its centre's height (+0x20) over the shapes (calcRA3Sphere); read under rules 4 (ra3SphereOn)
	Real m_ra3SphereRadius = 0.0f;
	Real m_ra3CenterZ = 0.0f;
	void calcRA3Sphere();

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
	/// OpenCNC (R11.5 (5)): "RA3GeometryShape = <SPHERE | CYLINDER | BOX> <height> <major> <minor> <x> <y> <z>", one for each
	/// of an object's shapes, the first one being the engine's
	static void parseRA3Shape( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ );
	/// (R11.5 (5)) the object's shapes (nullptr: just the one of the engine's fields)
	const std::vector<RA3Shape> *getRA3Shapes() const { return m_ra3Shapes; }
	/// (R11.5 (5)) each of its shapes as a geometry of its own and where it is, for an object at pos facing angle
	void getRA3Shape(size_t i, const Coord3D& pos, Real angle, GeometryInfo& geom, Coord3D& at) const;
	/// OpenCNC (P-B PF-08, GEOM_SPHERE) a Red Alert 3 game of rules 4 (Pathfinder::ra3Rules4Game) and GGC_RA3_GEOM_SPHERE_OLD
	/// unset: the bounding sphere and the centre's height are the original's (987E80 / 987B70); else the engine's, as before
	static Bool ra3SphereOn();
	/// OpenCNC (P-B PF-08, GEOM_SCALE; R33-11 / R33-15 (4), E1 + E2: 989690) a copy with every shape's offset, radii and
	/// height (and the engine's fields) times scale, its bounding circle and sphere made again (the shapes kept for the session)
	GeometryInfo scaledRA3(Real scale) const;
	/// Uprising ActiveGeometry (0x7D42D0 -> 0x6FEBF0): copy keeping unnamed shapes and shapes matching activeNameKeys
	GeometryInfo filteredRA3ByName(Int activeNameKey) const;
	GeometryInfo filteredRA3ByNames(const std::vector<Int> &activeNameKeys) const;

	GeometryInfo(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius)
	{
		m_boundingCircleRadius = 0.0f;
		m_boundingSphereRadius = 0.0f;
		set(type, isSmall, height, majorRadius, minorRadius);
	}

	void set(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius);
	/// OpenCNC (SAGE 2.0 binary direct bind): set raw geometry fields and optional multi-shape list without clamping minorRadius/height
	void setRawFromSage(GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius,
		const std::vector<RA3Shape> *shapes = nullptr);

	// bleah, icky but needed for legacy code
	void setMajorRadius(Real majorRadius)
	{
		m_ra3Shapes = nullptr;
		m_majorRadius = majorRadius;
		calcBoundingStuff();
	}

	// bleah, icky but needed for legacy code
	void setMinorRadius(Real minorRadius)
	{
		m_ra3Shapes = nullptr;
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
	Real getBoundingSphereRadius() const { return ra3SphereOn() ? m_ra3SphereRadius : m_boundingSphereRadius; }	// (P-B PF-08, GEOM_SPHERE)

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
