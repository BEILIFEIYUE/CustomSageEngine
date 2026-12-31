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

// FILE: RA3ProjectedBuildabilityInfo.h ////////////////////////////////////////////////////////////
// Desc:   where a SAGE 2 building may stand and lets its player build (XSD ProjectedBuildabilityInfo), the placement grid
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <utility>
#include <vector>
#include "Common/AsciiString.h"

class INI;
class Object;
class Player;
class ThingTemplate;
struct Coord3D;

//-------------------------------------------------------------------------------------------------
/** What a building is when it is put down, the queue that builds it, the areas where it lets its player build (one per
	* ProjectedBuildabilityInfo of the object) */
//-------------------------------------------------------------------------------------------------
class RA3ProjectedBuildabilityInfo
{
public:

	struct Area
	{
		Real radiusX = 0, radiusY = 0;       ///< Radius along the building's x, RadiusY along its y
		Real heightVariation = 50;           ///< (IDA round 12) AllowedBuildabilityHeightVariation: a cell whose ground is
		                                     ///< further from the building's height is not in the area; negative: no limit
		std::vector<AsciiString> types;      ///< BuildPlacementTypes: the placement types it allows
		std::vector<AsciiString> objects;    ///< AllowedObjectFilter: EXCEPT / ONLY these objects
		std::vector<AsciiString> statusToReject;          ///< CC3 1.9 0x5EE91F / 0x7DDDB1: StatusToReject
		std::vector<AsciiString> modelConditionsToReject; ///< CC3 1.9 0x5EE91F / 0x7DDDB1: ModelConditionsToReject
		Bool only = FALSE;
	};
	enum { BUILD_ON_LAND = 1, BUILD_ON_WATER = 2, BUILD_ON_DEEP_WATER = 4 };

	/// a template's, nullptr: it is not put down and has no area
	static const RA3ProjectedBuildabilityInfo *of(const ThingTemplate *tt);

	void parseArea(INI *ini);		///< "<radius x> <radius y> [HEIGHT <variation>] <placement types...> [EXCEPT | ONLY <objects...>]"
	void parseBuildOn(INI *ini);	///< "LAND WATER DEEP_WATER" (NOWHERE: none of them)

	AsciiString m_placementType;
	AsciiString m_queueType;
	std::vector<Area> m_areas;
	UnsignedInt m_buildOn = BUILD_ON_LAND;
	Bool m_buildInProximityToSamePlayerStructure = TRUE;        ///< CC3 1.9 0x66DF4D (+593): BuildInProximityToSamePlayerStucture
	std::vector<AsciiString> m_buildOnRequiredObjectKindOf;     ///< CC3 1.9 0x574068 (+328): BuildOnRequiredObjectKindOf
};

//-------------------------------------------------------------------------------------------------
/** The original's placement grid (0x004F6940 / 0x004E7590 / 0x004D9430): cells of 30, turned 45 degrees */
//-------------------------------------------------------------------------------------------------
class RA3BuildabilityGrid
{
public:

	/// whether the player's finished buildings let him put that building there, facing angle (IDA round 12: every cell of
	/// its footprint on the placement grid in one of their areas)
	static Bool canPlace(const ThingTemplate *what, const Coord3D &pos, const Player *player, Real angle = 0.0f);
	/// (2026-11-02) while one is alive, canPlace gathers the areas that take a building once (per player and building)
	/// and answers from them, instead of going through all the player's objects for each place: for a caller that asks
	/// about many places in a row with nothing built, sold or destroyed between (the computer's search for a place).
	/// The same answers
	class Search
	{
	public:
		Search();
		~Search();
		Search(const Search &) = delete;
		Search &operator=(const Search &) = delete;
	};
	/// (IDA round 12) whether the placement grid's cell at pos is in one of the player's areas for that building (the
	/// interface's grid of where the player may build)
	static Bool coversCell(const ThingTemplate *what, const Coord3D &pos, const Player *player);
	/// (IDA round 12) the placement grid's x translation (the map's playable height times sin 45)
	static Real gridTranslation();
	static Bool ownAreaSteps();		///< the areas in the original's own steps: not CSE_RA3_AREA_STEPS_OLD=1
	/// (IDA round 12, 12.2.2) where the original's interface and computer put a building: on the nearest point of the
	/// grid, turned to the nearest of 45 + 90 n degrees. CSE_RA3_BUILDGRID_OLD=1 or CSE_RA3_BUILDSNAP_OLD=1: as it is
	static void snapToGrid(Coord3D &pos, Real &angle);
	/// (544E30, 544E40 -> 4E0720, 4DC9E0) turned to 45 + 90 n degrees, then the corner of its footprint on the grid's lines, not its
	/// middle: one whose half side is no whole number of cells stands half a cell from where the other one puts it
	static void snapToGrid(const ThingTemplate *what, Coord3D &pos, Real &angle);
	/// (IDA round 12, 12.2.5) the ground: no cell of its footprint more than AllowedHeightVariationForBuildingPlacement
	/// (3.0; the data never sets it) above or below any of its 8 neighbours (their centres; the sea's surface over the
	/// ground), every cell's corners inside the map. Instead of Generals' flatness (the whole footprint within 10)
	static Bool groundFlatEnough(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// whether the ground rule above stands in for Generals' flatness (Red Alert 3 mode; CSE_RA3_BUILDGRID_OLD=1 or
	/// CSE_RA3_BUILDGROUND_OLD=1: not)
	static Bool gridGroundRule();
	/// whether the placement grid is the original's (Red Alert 3 mode; CSE_RA3_BUILDGRID_OLD=1: not)
	static Bool gridRule();
	/// CustomSageEngine (rules 4, base package 1 / M-43) the live object whose StructurePlacementBehavior area keeps that building out
	/// there (a cell of its footprint among the area's cells on the placement grid), nullptr: none. Rules 4 only (else
	/// nullptr); CSE_RA3_REFINERY_ZONE_OLD=1: none, as before
	static const Object *restrictedBy(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// CustomSageEngine (rules 4, base package 1, BASE1-5; the interface's placement grid) the live object whose StructurePlacementBehavior
	/// area takes the placement grid's cell at pos (restrictedBy's test, for that one cell), nullptr: none. As restrictedBy: rules 4
	/// only, CSE_RA3_REFINERY_ZONE_OLD=1: none. Reads only
	static const Object *restrictedCellAt(const Coord3D &pos);
	/// CustomSageEngine (rules 4, the terrain package; claude_docs/terrain_1128.md; IDA round 40 C, claude_docs/r40_result_C.md and its second part)
	/// (R40C-1) the placement grid's cells of that building's footprint there (RA3BuildGrid::footprint: its PlacementShape
	/// under rules 4, R40C-5), in the original's order (by j, then by i)
	static void footprintCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out);
	/// CustomSageEngine (Allied Playtest-17 #2, CSE_RA3_FOOTPRINT_EXIT_GRID_OLD: 0x004D9430 / 0x004F6940 / 0x004F6490, E1 + E2)
	/// whether retail PlacementShape/multi-shape corner snap, DecalBuildableSegment 2x2 half-UV, and QueueProductionExitUpdate exit cells are active
	static Bool footprintExitGridOn();
	/// (0x004D9430, E1 + E2) extra placement-grid cells of QueueProductionExitUpdate's exit box (create->rally midpoint, MajorRadius=len, MinorRadius=15)
	/// outside primary footprintCells, in (j, i) order
	static void exitCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out);
	/// (0x004F6940 a6 | 0x18800, E1 + E2) verdicts for QueueProductionExitUpdate exit cells (skips build-area range 0x800, ore BLOCKED 0x8000, and Chain-2 restricted 0x10000)
	static void exitCellVerdicts(const ThingTemplate *what, const Coord3D &pos, Real angle,
	                             const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out);
	/// (R40C-1; 4F6940, E1) the display cells round it: the cells of the circle of its bounding radius (its geometry's +16, 987FE0: the
	/// circle round all of its shapes, RA3GeometryInfo's) + BuildabilityDisplayRadius (90; BuildabilityDisplayShape CYLINDER) whose centres
	/// are in it, less its footprint's, by j then i
	static void displayCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out);
	/// (R40C-1; 4E7590 / 4EFEC0, E1 + E2) each cell's verdict for that building as the original's: 3 not in an area of the
	/// player's that takes it, 1 kept out (another building's footprint cell, a StructurePlacementBehavior area, an ore node's
	/// BLOCKED area that refuses it), 1 a corner off the map, 2 the slope, 1 the 30 -> 20 ground (R40C-4; not looked at under
	/// CSE_RA3_BUILD_CELL20_OLD=1: the caller's), else 0. What stands in the cell: not looked at (the caller's). Reads only
	/// CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 21) anyRange: the player's build areas not looked at (no 3): the
	/// interface's grid of a unit placing what it unpacks into (RA3GameAPI makeGridCells); the logic never asks so
	static void cellVerdicts(const ThingTemplate *what, const Player *player, const Coord3D &pos, Real angle,
	                          const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out,
	                          Bool anyRange = FALSE, Bool notHumans = FALSE);
	/// (R40C-4) the ground test is the original's 30 -> 20 one (rules 4, the ground rule, CSE_RA3_BUILD_CELL20_OLD not 1)
	static Bool cell20On();
	/// (R40C-4; 4E7590 / 4E08F0 / 4DD250 / 4D9550, E1) the footprint's cells one by one, by j then i: the four corners inside
	/// the map, the slope (3.0 against the 8 neighbours), the 20-unit cells the corners span (the map's buildability plane,
	/// R40C-3; their type against where it may stand): 0 it may stand, 1 restricted terrain, 2 not flat enough
	static Int terrainCells(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// (4E7950, 4E7590 without a building, E1) on how many cells of his and his allies' build areas something may stand that stands where `buildOn`
	/// (BUILD_ON_*) says; it stops at the first beyond `most`
	static Int countOpenCells(const Player *player, UnsignedInt buildOn, Int most);
	/// (R40C-17; 4F6490 / 4E7480, E1) the live structure one of whose footprint cells that building's footprint there takes,
	/// nullptr: none. Rules 4 only; CSE_RA3_FOOTPRINT_BLOCK_OLD=1: none, as before
	static const Object *footprintBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// CustomSageEngine (rules 4, E88 11-29, R41C-4; 79ECB0 / 7AE580, E1: 7EF570 only without KindOf 129) a dead object of KEEP_CLASSIFIED_WHEN_DEAD
	/// (129: the civilian buildings) keeps its cells on the pathfinding grid (ActiveBody: no rubble re-classification) and the
	/// placement grid (footprintBlockedBy) until it is deleted. Rules 4 only; CSE_RA3_KEEP_CLASSIFIED_OLD=1: no, as before
	static Bool keepsClassifiedWhenDead(const Object *obj);
	/// (R40C-6; 4EFCC0 / 4E7480 / 4DFF50, E1 + E2) the object (an ore node) whose BLOCKED area's cells that building's footprint
	/// there takes, its filter refusing it (the three refineries), nullptr: none. Rules 4 only; CSE_RA3_ORE_BLOCKED_OLD=1: none
	static const Object *oreBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle);
	/// whether an area takes that building (its placement type, the area's filter)
	static Bool areaTakes(const RA3ProjectedBuildabilityInfo::Area &a, const ThingTemplate *what, const AsciiString &placementType);
	/// whether a building's areas take that building there (its centre in one: the rule before IDA round 12)
	static Bool allows(const Object *building, const ThingTemplate *what, const AsciiString &placementType, const Coord3D &pos);
	/// (R7.8 (2)) where a template may stand (BUILD_ON_* bits; LAND when it has no RA3ProjectedBuildabilityInfo)
	static UnsignedInt buildOnOf(const ThingTemplate *t);
	/// (R7.8 (2)) a building put down where the sea is over the ground: at the sea's height, OVER_WATER; FALSE when
	/// it is not on water
	static Bool settleOnWater(Object *obj);
	/// the height of a building on a sea of waterZ (6F72E0: its StructureUnpackUpdate's OffsetHeightAboveWater over it)
	static Real floatHeight(const Object *obj, Real waterZ);

	/// an object just made: one that may stand on water looks, before the next frame's updates, whether it is on water
	/// (settleOnWater); settleCreated: that look; resetCreated: none waits
	static void created(const Object *obj);
	static void settleCreated(UnsignedInt now);
	static void resetCreated();
	static Bool isUnsettled(const Object *obj);	///< its first look is still to come (saved with it)
	static void setUnsettled(const Object *obj, Bool unsettled);

	/// Shared internal helpers for RA3ConstructionQueue & RA3WallPiece
	static Bool s_originalsPlace;
	static Bool footprintBlockOn();
	static void pathCellsUnder(const std::pair<Int, Int> &cell, std::vector<std::pair<Int, Int> > &out);	///< 4E08F0: the 20-unit cells one of its cells lies on
	static Bool takesCells(const Object *o);
	static void gridToWorld(Real qx, Real qy, Real tx, Real &x, Real &y);
	static Bool clearOfObjects(const ThingTemplate *what, const Coord3D &pos, Real angle, const Object *builder);
};
