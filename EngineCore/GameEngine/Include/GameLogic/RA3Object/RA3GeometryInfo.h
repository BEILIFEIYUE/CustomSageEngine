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

// FILE: RA3GeometryInfo.h /////////////////////////////////////////////////////////////////////////
// Desc:   a SAGE 2 object's shapes and contact points (XSD Geometry) beyond GeometryInfo's one shape
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <vector>
#include "Common/Geometry.h"

class INI;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
/** (IDA round 5, 4.4.1, 4.4.3) one of an object's shapes: its type, height, radii, and its offset from the object's position,
	* in the object's frame (it turns with the object); its name (0: none), for Uprising's ActiveGeometry */
//-------------------------------------------------------------------------------------------------
struct RA3GeometryShape
{
	GeometryType type;
	Real height;
	Real majorRadius;
	Real minorRadius;
	Real x, y, z;
	Int nameKey = 0;
};

//-------------------------------------------------------------------------------------------------
/** The shapes hang on the engine's GeometryInfo (whose own fields are the first one) when an object has more than one or one
	* off its position; the lists are never changed and are kept for the session, so a geometry is as cheap to copy as before.
	* Whatever changes a geometry afterwards (set, setMajorRadius...) leaves the one of the engine's fields */
//-------------------------------------------------------------------------------------------------
class RA3GeometryInfo
{
	friend class SageBinaryBinder;
	friend class RA3GameObjectTemplate;

public:

	static const RA3GeometryInfo &of(const ThingTemplate *tt);

	/// (98C300) its contact points, in its frame: the data's, and those each shape with a ContactPointGeneration makes (SageBinaryBinder)
	const std::vector<Coord3D> &getContactPoints() const { return m_contactPoints; }
	/// (98C300's end, E1: the geometry's +128) its HighestContactPoint: the highest the data itself has, at least 0.67 of the top of its shapes
	Real getHighestContactPoint(Real top) const { return 0.67f * top > m_highestOwnPoint ? 0.67f * top : m_highestOwnPoint; }
	/// each of the data's shapes, the inactive too: its Offset, Height, Active, and whether it has a ContactPointGeneration (98C300: +34)
	struct AimShape
	{
		Coord3D at;
		Real height = 0.0f;
		Bool active = TRUE;
		Bool points = FALSE;
	};
	const std::vector<AimShape> &getAimShapes() const { return m_aimShapes; }

	/// (R40C-5 / M-42; 4F6940 / 98C300 / 4F6490, E1) PlacementShape, its offset in the building's frame; none: shape 0. Under
	/// rules 4 the building's footprint on the placement grid in place of all its shapes (CSE_RA3_PLACESHAPE_OLD=1: the shapes)
	struct PlacementShape
	{
		Int shape = 0;                         ///< 0 none, 1 sphere, 2 cylinder, 3 box
		Real major = 0, minor = 0, height = 0;
		Real x = 0, y = 0, z = 0;
	};
	const PlacementShape &getPlacementShape() const { return m_placementShape; }

	/// a geometry's shapes (nullptr: just the one of the engine's fields)
	static const std::vector<RA3GeometryShape> *shapesOf(const GeometryInfo &g)
		{ return g.getShapes() ? &static_cast<const ShapeList *>(g.getShapes())->shapes : nullptr; }
	/// shape i's Offset's z as the data has it, whatever the scale: what its lower end goes by (9881D0's v49, 985D70). CSE_RA3_SHAPE_SCALE_OLD=1:
	/// scaled
	static Real wholeOffsetZ(const GeometryInfo &g, size_t i);
	/// (985EC0) all its shapes as one, at the object's place: the cells it covers, the ground it flattens
	static void asOneShape(const GeometryInfo &whole, GeometryType &type, Real &major, Real &minor);
	/// one of its shapes as a geometry of its own and where it is, for an object at pos facing angle
	static void placeShape(const GeometryInfo &g, size_t i, const Coord3D &pos, Real angle, GeometryInfo &geom, Coord3D &at);
	/// a geometry with these values as they are (no radius or height clamped) and these shapes
	static void setRaw(GeometryInfo &g, GeometryType type, Bool isSmall, Real height, Real majorRadius, Real minorRadius,
		const std::vector<RA3GeometryShape> &shapes);
	/// (GEOM_SCALE; R33-11 / R33-15 (4): 989690 sets each shape's +36, then 987FE0) a copy with every shape's offset, radii
	/// and height (and the engine's fields) times scale, its bounding circle and sphere made again
	static GeometryInfo scaled(const GeometryInfo &g, Real scale);
	/// (after a load) g's shapes are those of made (scaled): they are these again, with their whole ones
	static void relink(GeometryInfo &g, const GeometryInfo &made);
	/// (989760) a copy with every cylinder and box that high, a sphere as it is, its bounds made again
	static GeometryInfo withHeight(const GeometryInfo &g, Real height);
	/// Uprising's ActiveGeometry (0x7D42D0 -> 0x6FEBF0): a copy with the unnamed shapes and those of these names
	static GeometryInfo filteredByNames(const GeometryInfo &g, const std::vector<Int> &activeNameKeys);
	/// (989730: a shape's Active) a copy with the shapes whose place in kept is TRUE (beyond its end: TRUE); none left: FALSE, out as g
	static Bool withShapes(const GeometryInfo &g, const std::vector<Bool> &kept, GeometryInfo &out);
	/// "RA3GeometryShape = <SPHERE | CYLINDER | BOX> <height> <major> <minor> <x> <y> <z> [name]", one for each shape
	static void parseShape(INI *ini, GeometryInfo &g);

private:

	struct ShapeList : public GeometryShapes
	{
		std::vector<RA3GeometryShape> shapes;
		const ShapeList *whole = nullptr;		///< the ones these were scaled from, by
		Real scale = 1.0f;
	};
	static const ShapeList *listOf(const GeometryInfo &g) { return static_cast<const ShapeList *>(g.getShapes()); }
	static Bool scaleApart();		///< CSE_RA3_SHAPE_SCALE_OLD is not 1
	class Extension;	///< what GeometryInfo asks about the shapes

	static const ShapeList *keep(const std::vector<RA3GeometryShape> &shapes);

	void parsePlacementShape(INI *ini);	///< "<BOX | CYLINDER | SPHERE> <major> <minor> <height> <x> <y> <z>"

	std::vector<Coord3D> m_contactPoints;
	Real m_highestOwnPoint = 0.0f;
	std::vector<AimShape> m_aimShapes;
	PlacementShape m_placementShape;
};
