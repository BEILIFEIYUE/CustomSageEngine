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

// FILE: RA3ProjectedBuildabilityInfo.cpp //////////////////////////////////////////////////////////
// Desc:   where a SAGE 2 building may stand and lets its player build (XSD ProjectedBuildabilityInfo), the placement grid
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "GameLogic/Module/RA3StructurePlacementBehavior.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameLogic/Module/RA3EncloseUpdate.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/RA3BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/SageSettings/SageBuildSystemSettings.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/RA3Player.h"
#include "Common/SageGame.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageGame.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3QueueProductionExitUpdate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/SpawnBehavior.h"	// (the miner package 2, MR-12 / MR-12b: ra3WakeOnUnpack)
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include "WWMath/DetMath.h"	// CustomSageEngine (M1): the logic's transcendental functions
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Object/RA3ProjectedBuildabilityInfo.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"

//-------------------------------------------------------------------------------------------------
/*static*/ const RA3ProjectedBuildabilityInfo *RA3ProjectedBuildabilityInfo::of(const ThingTemplate *tt)
{
	return RA3GameObjectTemplate::of(tt).getProjectedBuildability();
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectedBuildabilityInfo::parseArea(INI *ini)
{
	Area a;
	a.radiusX = INI::scanReal(ini->getNextToken());
	a.radiusY = INI::scanReal(ini->getNextToken());
	std::vector<AsciiString> *into = &a.types;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "HEIGHT") == 0)
		{
			a.heightVariation = INI::scanReal(ini->getNextToken());
			continue;
		}
		if (stricmp(token, "EXCEPT") == 0 || stricmp(token, "ONLY") == 0)
		{
			a.only = stricmp(token, "ONLY") == 0;
			into = &a.objects;
			continue;
		}
		into->push_back(AsciiString(token));
	}
	m_areas.push_back(a);
}

//-------------------------------------------------------------------------------------------------
void RA3ProjectedBuildabilityInfo::parseBuildOn(INI *ini)
{
	m_buildOn = 0;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "LAND") == 0)
			m_buildOn |= BUILD_ON_LAND;
		else if (stricmp(token, "WATER") == 0)
			m_buildOn |= BUILD_ON_WATER;
		else if (stricmp(token, "DEEP_WATER") == 0)
			m_buildOn |= BUILD_ON_DEEP_WATER;
		else if (stricmp(token, "NOWHERE") != 0)
			throw INI_INVALID_DATA;
	}
}

//-------------------------------------------------------------------------------------------------
UnsignedInt RA3BuildabilityGrid::buildOnOf(const ThingTemplate *t)
{
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(t);
	return d ? d->m_buildOn : RA3ProjectedBuildabilityInfo::BUILD_ON_LAND;
}

/** (7411C0, 6F72E0, E1) StructureUnpackUpdate puts what it is on above the water by its OffsetHeightAboveWater: the building, and with it
	* its bones (an airfield's places). RA3UnitUnpackUpdate does so itself. CSE_RA3_WATER_BUILDING_HEIGHT_OLD=1: at the water's height */
static Real heightOverWater(const Object *obj)
{
	const RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj);
	if (unpack == nullptr || unpack->isUnitUnpack() ||
		!RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_WATER_BUILDING_HEIGHT_OLD")))
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *d = RA3StructureUnpackUpdate::dataOf(obj->getTemplate());
	return d != nullptr ? d->m_offsetHeightAboveWater : 0.0f;
}

/// (758F70 / 7411C0, E1; test19: buildings on the sea at 205 over a sea of 200, E3) only what has a StructureUnpackUpdate takes to the
/// sea, in the frame it is made (heightOverWater over it). CSE_RA3_WATER_SETTLE_OLD=1: what BuildOn lets on water, a frame later, once it is
/// not disabled
static Bool waterSettleOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WATER_SETTLE_OLD");
	return !(old != nullptr && old[0] == '1') && TheGlobalData != nullptr && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!Sage::tiberiumGame();
}

Real RA3BuildabilityGrid::floatHeight(const Object *obj, Real waterZ)
{
	return waterSettleOn() ? waterZ + heightOverWater(obj) : waterZ;
}

Bool RA3BuildabilityGrid::settleOnWater(Object *obj)
{
	if (!obj || !TheTerrainLogic)
		return FALSE;
	if (waterSettleOn() && RA3StructureUnpackUpdate::dataOf(obj->getTemplate()) == nullptr)
		return FALSE;
	Coord3D pos = *obj->getPosition();
	Real waterZ = 0;
	if (!TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) || waterZ <= TheTerrainLogic->getGroundHeight(pos.x, pos.y))
		return FALSE;
	const Real height = waterZ + heightOverWater(obj);
	if (pos.z != height)
	{
		pos.z = height;
		obj->setPosition(&pos);
	}
	obj->setModelConditionState(MODELCONDITION_OVER_WATER);
	RA3WeaponStatuses::set(obj, "OVER_WATER", TRUE);
	return TRUE;
}

Bool RA3BuildabilityGrid::allows(const Object *me, const ThingTemplate *what, const AsciiString &placementType, const Coord3D &pos)
{
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(me->getTemplate());
	if (!d)
		return FALSE;
	// (in its own frame: an oblong area lies along the building)
	const Real dx = pos.x - me->getPosition()->x, dy = pos.y - me->getPosition()->y;
	const Real c = DETMATH_cosf(-me->getOrientation()), s = DETMATH_sinf(-me->getOrientation());
	const Real lx = dx * c - dy * s, ly = dx * s + dy * c;
	// (test8) the area is a rectangle along the building (half its sides Radius, RadiusY), not an ellipse: the original
	// draws it so while a building is put down (dashed straight edges, parallel to the building's sides) and let the
	// player put a power plant 297.3 from a war factory's centre (radius 240) -- in its corner, 216.6 and 203.6 along
	// the factory's sides. The original lays a grid of 30 over it when a building is put down (which cells must be
	// inside: IDA round 12); here its centre must be. CSE_RA3_BUILDAREA_OLD=1: the ellipse, as before
	const bool areaOld = CSE_LOGIC_ENV("CSE_RA3_BUILDAREA_OLD") && CSE_LOGIC_ENV("CSE_RA3_BUILDAREA_OLD")[0] == '1';
	for (const RA3ProjectedBuildabilityInfo::Area &a : d->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0)
			continue;
		if (areaOld ? (lx * lx) / (a.radiusX * a.radiusX) + (ly * ly) / (a.radiusY * a.radiusY) > 1.0f
		            : fabsf(lx) > a.radiusX || fabsf(ly) > a.radiusY)
			continue;
		Bool typeOK = FALSE;
		for (const AsciiString &t : a.types)
			if (t.compareNoCase(placementType) == 0)
				typeOK = TRUE;
		if (!typeOK)
			continue;
		Bool listed = FALSE;
		for (const AsciiString &o : a.objects)
			if (o.compareNoCase(what->getName()) == 0)
				listed = TRUE;
		if (a.only ? !listed : listed)
			continue;
		return TRUE;
	}
	return FALSE;
}

// --- (IDA round 12) the placement grid -------------------------------------------------------------
//
// The original decides where a building may stand on a grid of 30 by 30 cells, fixed on the map and turned 45 degrees
// (qx = cos45 x - sin45 y + H sin45, qy = sin45 x + cos45 y, H the map's height; the usual set-up of its matrix). An
// area (ProjectedBuildabilityInfo) is a box, Radius along its building's x and RadiusY along its y, from the building's
// centre; on the grid it takes the cells whose centres lie in the box's bounding box in grid axes (with 0.51 of a cell
// to spare; for the buildings' usual headings, 45 + 90n degrees, that is the box itself), less the cells whose ground is
// more than AllowedBuildabilityHeightVariation from the building's height. A new building's every footprint cell (the
// cells of each of its shapes, rasterised the same way; a cylinder's: the centres within its radius) must be in an area
// of one of the player's buildings that takes it (its placement type, the area's filter); different cells may be in
// different buildings' areas. Checked against test2-test8: the original's 46 placements all pass, with the grid's x
// translation they imply (4.11 mod 30: H = 4800 on map_mp_2_feasel1). With the centre in the area alone, three of the
// round's sample sites the original refuses would pass. CSE_RA3_BUILDGRID_OLD=1: the centre in the rectangle, as
// before; CSE_RA3_BUILDGRID_LOG=1: each check's cells
namespace RA3BuildGrid
{
static const Real SQRT_HALF = 0.70710677f;   // (float) cos 45 = (float) sin 45, as the original's
static const Real INV_CELL = 1.0f / 30.0f;
static const Real EDGE = 0.51f;

/// Red Alert 3's and Uprising's own steps, but for a switch that asks for those before
Bool ownStep(const char *old)
{
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// the grid's x translation: the map's height times sin 45. (4FBCF0 -> 4FB2C0, E1) worked out once, as the map is opened, from the terrain's slot 56
/// (5C6290: the largest of all its borders), so a script's MAP_SWITCH_BORDER does not move the grid. CSE_RA3_GRID_ORIGIN_OLD=1: the border in force
Real translation()
{
	Region3D e;
	if (ownStep(CSE_LOGIC_ENV("CSE_RA3_GRID_ORIGIN_OLD")))
		TheTerrainLogic->getMaximumPathfindExtent(&e);
	else
		TheTerrainLogic->getExtent(&e);
	return e.hi.y * SQRT_HALF;
}

void toGrid(Real x, Real y, Real tx, Real &qx, Real &qy)
{
	qx = (-SQRT_HALF * y + SQRT_HALF * x) + tx;
	qy = SQRT_HALF * x + SQRT_HALF * y;
}

void toWorld(Real qx, Real qy, Real tx, Real &x, Real &y)
{
	const Real u = qx - tx;
	x = SQRT_HALF * (u + qy);
	y = SQRT_HALF * (qy - u);
}

struct Span
{
	Int ilo, jlo, ihi, jhi;   ///< the cells ilo <= i < ihi, jlo <= j < jhi
	Bool has(Int i, Int j) const { return i >= ilo && i < ihi && j >= jlo && j < jhi; }
};

/// (4EB070, E1) a box (half sides rx along its x, ry along its y) at x, y facing heading: the cells it takes
Span span(Real x, Real y, Real heading, Real rx, Real ry, Real tx)
{
	Real qx, qy;
	toGrid(x, y, tx, qx, qy);
	Real d = heading - PI / 4;
	while (d > PI)
		d -= 2 * PI;
	while (d <= -PI)
		d += 2 * PI;
	const Real cs = fabsf(DETMATH_cosf(d)), sn = fabsf(DETMATH_sinf(d));
	const Real hx = sn * rx + cs * ry, hy = cs * rx + sn * ry;
	Span s;
	s.ilo = (Int)ceilf((qx - hx) * INV_CELL - EDGE);
	s.jlo = (Int)ceilf((qy - hy) * INV_CELL - EDGE);
	s.ihi = (Int)((qx + hx) * INV_CELL + EDGE);
	s.jhi = (Int)((qy + hy) * INV_CELL + EDGE);
	return s;
}

typedef std::vector<std::pair<Int, Int> > Cells;

/// (4EB070's shape type 3, E1) the Nanoswarm Hive's dome is a RING, which our geometry has as a sphere (its RA3EncloseUpdate knows). It takes only the
/// cells along its edge: one may build inside. CSE_RA3_GRID_RING_OLD=1: all the cells in it
Bool isRing(const ThingTemplate *what)
{
	if (!ownStep(CSE_LOGIC_ENV("CSE_RA3_GRID_RING_OLD")))
		return FALSE;
	const ModuleInfo &modules = what->getBehaviorModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
		if (const RA3EncloseUpdateModuleData *dome = dynamic_cast<const RA3EncloseUpdateModuleData *>(modules.getNthData(i)))
			return dome->m_ra3RingInnerRadius > 0.0f;
	return FALSE;
}

/// (4EB070, E1) one shape's cells: a box's span; a round one's, those of the span with their middle within its radius; a ring's, of those the ones
/// more than its radius less 30.1 from its middle (its MinorRadius is not asked). The original's squared distance has 1 too many (4EB3F9: the third
/// element of the place on the grid, always 1, is squared too): kept. CSE_RA3_GRID_ROUND_OLD=1: without it
void addShape(GeometryType type, Real major, Real minor, const Coord3D &at, Real angle, Real tx, Cells &out, Bool ring = FALSE)
{
	if (type == GEOMETRY_BOX)
	{
		const Span s = span(at.x, at.y, angle, major, minor, tx);
		for (Int j = s.jlo; j < s.jhi; ++j)
			for (Int i = s.ilo; i < s.ihi; ++i)
				out.push_back(std::make_pair(i, j));
		return;
	}
	// (a cylinder or a sphere: the cells of its bounding box whose centres are within its radius)
	Real qx, qy;
	toGrid(at.x, at.y, tx, qx, qy);
	const Span s = span(at.x, at.y, angle, major, major, tx);
	const Bool oneMore = ownStep(CSE_LOGIC_ENV("CSE_RA3_GRID_ROUND_OLD"));
	const Real hole = (major - 30.1f) * (major - 30.1f);
	for (Int j = s.jlo; j < s.jhi; ++j)
		for (Int i = s.ilo; i < s.ihi; ++i)
		{
			const Real dx = 30.0f * i + 15.0f - qx, dy = 30.0f * j + 15.0f - qy;
			const Real away = oneMore ? (dy * dy + 1.0f) + dx * dx : dx * dx + dy * dy;
			if (away <= major * major && (!ring || hole < away))
				out.push_back(std::make_pair(i, j));
		}
}

/// CustomSageEngine (rules 4, terrain package R40C-5 / M-42; IDA round 40 4F6940 / 98C300 / 4F6490, E1) Geometry's PlacementShape is a
/// building's footprint in place of all its Shapes (the placement's areas and ground, the StructurePlacementBehavior and BLOCKED
/// areas, the cells a building put down keeps, the grid): rules 4, CSE_RA3_PLACESHAPE_OLD not 1. Collision, the pathfinder's
/// classification and the object overlap test keep the Shapes
Bool placeShapeOn()
{
	if (!RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_PLACESHAPE_OLD");
	return !(v && v[0] == '1');
}
/// (4EB070, 4EFEC0, E1) a footprint may take no cell; the check asks each cell it has, so nothing refuses that one
Bool noCellIsFree()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_NOCELL_FREE_OLD"));
}

/// (4F6490, 4F6940, E1) the cells a building's footprint takes: its PlacementShape alone, else each of its shapes
void footprint(const ThingTemplate *what, const Coord3D &pos, Real angle, Real tx, Cells &out)
{
	out.clear();
	const GeometryInfo &g = what->getTemplateGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	// (rules 4, R40C-5) its PlacementShape, its Offset turned with it, alone
	const RA3GeometryInfo::PlacementShape &a = RA3GeometryInfo::of(what).getPlacementShape();
	if (a.shape != 0 && placeShapeOn())
	{
		const Real cs = DETMATH_cosf(angle), sn = DETMATH_sinf(angle);
		Coord3D at = pos;
		at.x += a.x * cs - a.y * sn;
		at.y += a.x * sn + a.y * cs;
		addShape(a.shape == 3 ? GEOMETRY_BOX : a.shape == 2 ? GEOMETRY_CYLINDER : GEOMETRY_SPHERE, a.major, a.minor, at, angle, tx, out);
	}
	else if (!shapes || shapes->empty())
		addShape(g.getGeomType(), g.getMajorRadius(), g.getMinorRadius(), pos, angle, tx, out, g.getGeomType() == GEOMETRY_SPHERE && isRing(what));
	else
		for (size_t i = 0; i < shapes->size(); ++i)
		{
			GeometryInfo one = g;
			Coord3D at;
			RA3GeometryInfo::placeShape(g, i, pos, angle, one, at);
			addShape(one.getGeomType(), one.getMajorRadius(), one.getMinorRadius(), at, angle, tx, out, one.getGeomType() == GEOMETRY_SPHERE && isRing(what));
		}
	// (2026-11-02) a footprint smaller than a cell can miss every cell's centre (a wall piece, 30 apart along a line
	// that is not along the grid: every other one had no cell and could not be put down, walls had half their pieces):
	// it takes the cell its centre is in. The original's answer for such a footprint is not known (round 12 had no
	// sample with one). CSE_RA3_BUILDCELL_OLD=1: no cells, as before
	const bool cellOld = CSE_LOGIC_ENV("CSE_RA3_BUILDCELL_OLD") && CSE_LOGIC_ENV("CSE_RA3_BUILDCELL_OLD")[0] == '1';
	if (out.empty() && !cellOld && !noCellIsFree())
	{
		Real qx, qy;
		toGrid(pos.x, pos.y, tx, qx, qy);
		out.push_back(std::make_pair((Int)floorf(qx * INV_CELL), (Int)floorf(qy * INV_CELL)));
		return;
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
}

/// the ground's height at a cell's centre (the sea's surface where it is over the ground)
Real cellHeight(Int i, Int j, Real tx)
{
	Real x, y;
	toWorld(30.0f * i + 15.0f, 30.0f * j + 15.0f, tx, x, y);
	Real z = TheTerrainLogic->getGroundHeight(x, y);
	Real water = 0;
	if (TheTerrainLogic->isUnderwater(x, y, &water) && water > z)
		z = water;
	return z;
}

/// The build areas in the original's own steps (4F6490, 4F6880, 4E7480). CSE_RA3_AREA_STEPS_OLD=1, Command & Conquer 3 and Kane's Wrath: as before
Bool areaStepsOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_AREA_STEPS_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// (4F6490, E1) under it more water than AIData's WadeWaterDepth / DeepWaterDepth, and it is not of the kind that may be built there
Bool standsTooDeep(const Object *obj)
{
	const Coord3D *pos = obj->getPosition();
	Real waterZ = 0.0f, terrainZ = 0.0f;
	if (TheTerrainLogic == nullptr || !TheTerrainLogic->isUnderwater(pos->x, pos->y, &waterZ, &terrainZ))
		return FALSE;
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	const Real wade = grid != nullptr ? grid->ra3WadeWaterDepth() : 0.0f, deep = grid != nullptr ? grid->ra3DeepWaterDepth() : 35.0f;
	const Real depth = waterZ - terrainZ;
	const RA3GameObjectTemplate &its = RA3GameObjectTemplate::of(obj->getTemplate());
	return (depth > wade && !its.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_WATER)) ||
	       (depth > deep && !its.hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_DEEP_WATER));
}

/// Whose areas are on the grid (E1): a building's when it has unpacked (6F71C0 -> 4F6880); one that never unpacks (no StructureUnpackUpdate) only as
/// one of the map's (4F6490). Off it with its death (79ECB0, but KEEP_CLASSIFIED_WHEN_DEAD) and while it is out of the world (75D0B0)
Bool givesRoom(const Object *obj)
{
	const Bool dead = obj->isEffectivelyDead(), goesUp = obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
	if (!areaStepsOn())
		return !dead && !goesUp;
	if (goesUp || (dead && !RA3BuildabilityGrid::keepsClassifiedWhenDead(obj)) || RA3WeaponStatuses::isOn(obj, "UNPACKING") ||
	    RA3WeaponStatuses::isOn(obj, "NOT_IN_WORLD"))
		return FALSE;
	if (RA3StructureUnpackUpdate::of(obj) != nullptr)
		return TRUE;
	// (4F6490) CSE_RA3_MAP_AREA_DEPTH_OLD=1: how deep it stands is not asked
	return obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_CLEARED_BY_BUILD) && RA3WeaponStatuses::isOn(obj, "LOADED_FROM_MAP") &&
	       !(RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_MAP_AREA_DEPTH_OLD")) && standsTooDeep(obj));
}

/// 4E7480 -> 4E4120 (E1): through the things of each player whose build areas are his to build in
void throughRoomGivers(const Player *player, Bool notHumans, ObjectIterateFunc look, void *query)
{
	const RA3Player *who = RA3Player::of(player);
	if (who == nullptr)
	{
		player->iterateObjects(look, query);
		return;
	}
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *owner = ThePlayerList->getNthPlayer(i);
		// (4E4120's 0x2000, 83C1A0: a computer whose AIPersonality has not CanBuildInAlliedBuildRadii leaves the people's alone)
		if (owner != nullptr && notHumans && owner->getPlayerType() == PLAYER_HUMAN && owner->getPlayerTemplate() != nullptr &&
		    owner->getPlayerTemplate()->isPlayableSide())
			continue;
		if (owner != nullptr && who->mayBuildBy(owner))
			owner->iterateObjects(look, query);
	}
}

struct CoverQuery
{
	const ThingTemplate *what;
	AsciiString type;
	const Cells *cells;
	std::vector<Bool> covered;
	Int left;
	Real tx;
};

void coverCells(Object *obj, void *userData)
{
	CoverQuery *q = static_cast<CoverQuery *>(userData);
	if (q->left == 0 || !givesRoom(obj))
		return;
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(obj->getTemplate());
	if (!d)
		return;
	for (const RA3ProjectedBuildabilityInfo::Area &a : d->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0 || !RA3BuildabilityGrid::areaTakes(a, q->what, q->type))
			continue;
		const Span s = span(obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(), a.radiusX, a.radiusY, q->tx);
		static const bool gridLog = getenv("CSE_RA3_BUILDGRID_LOG") && getenv("CSE_RA3_BUILDGRID_LOG")[0] == '2';
		Int inSpan = 0, tooHigh = 0;
		for (size_t k = 0; k < q->cells->size(); ++k)
		{
			if (q->covered[k])
				continue;
			const Int i = (*q->cells)[k].first, j = (*q->cells)[k].second;
			if (!s.has(i, j))
				continue;
			++inSpan;
			if (a.heightVariation >= 0 && fabsf(cellHeight(i, j, q->tx) - obj->getPosition()->z) > a.heightVariation)
			{
				++tooHigh;
				continue;
			}
			q->covered[k] = TRUE;
			if (--q->left == 0)
				break;
		}
		if (gridLog)
			fprintf(stderr, "[ra3grid]   %s %u at %.1f %.1f %.1f facing %.1f, area %.0f x %.0f: cells %d,%d .. %d,%d; %d of ours in it, %d too high or low\n",
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), obj->getPosition()->x, obj->getPosition()->y,
			        obj->getPosition()->z, obj->getOrientation() * 180.0f / PI, a.radiusX, a.radiusY, s.ilo, s.jlo, s.ihi - 1, s.jhi - 1,
			        inSpan, tooHigh);
		if (q->left == 0)
			return;
	}
}

/// (2026-11-02, RA3BuildabilityGrid::Search) the areas that take a building: their cells' span, their height limit, their
/// building's height
struct AreaOf
{
	Span s;
	Real heightVariation;
	Real z;
};
struct GatheredFor
{
	Bool valid = FALSE;
	const Player *player = nullptr;
	Bool notHumans = FALSE;
	const ThingTemplate *what = nullptr;
	std::string type;		///< (not an AsciiString: this outlives the engine's memory pools)
	Real tx = 0.0f;
	std::vector<AreaOf> areas;
};
/// (one look at a place asks with the people's areas and without them, so more than one is kept)
struct Gathered
{
	Int depth = 0;			///< (Search objects alive)
	Int next = 0;
	GatheredFor kept[4];
};
Gathered &gathered()
{
	static Gathered g;
	return g;
}
struct GatherQuery
{
	const ThingTemplate *what;
	const AsciiString *type;
	Real tx;
	std::vector<AreaOf> *out;
};
/// (4EFCC0, E1: 1.12 keeps them on the grid; ours asks each time) as coverCells takes an object's areas
void gatherAreas(Object *obj, void *userData)
{
	GatherQuery *q = static_cast<GatherQuery *>(userData);
	if (!givesRoom(obj))
		return;
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(obj->getTemplate());
	if (!d)
		return;
	for (const RA3ProjectedBuildabilityInfo::Area &a : d->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0 || !RA3BuildabilityGrid::areaTakes(a, q->what, *q->type))
			continue;
		AreaOf one;
		one.s = span(obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(), a.radiusX, a.radiusY, q->tx);
		one.heightVariation = a.heightVariation;
		one.z = obj->getPosition()->z;
		q->out->push_back(one);
	}
}

/// how many of the cells no area he may build in takes for that building
Int uncovered(const ThingTemplate *what, const AsciiString &type, const Cells &cells, const Player *player, Real tx, Bool notHumans = FALSE)
{
	// (in a Search: from the areas gathered once; a cell is taken when any area takes it, as below)
	static const bool gridLog2 = getenv("CSE_RA3_BUILDGRID_LOG") && getenv("CSE_RA3_BUILDGRID_LOG")[0] == '2';
	Gathered &all = gathered();
	if (all.depth > 0 && !gridLog2 && !cells.empty())
	{
		GatheredFor *known = std::find_if(std::begin(all.kept), std::end(all.kept), [&](const GatheredFor &k) {
			return k.valid && k.player == player && k.notHumans == notHumans && k.what == what && k.tx == tx && k.type == type.str(); });
		const Bool isNew = known == std::end(all.kept);
		if (isNew)
		{
			known = &all.kept[all.next];
			all.next = (all.next + 1) % (Int)ARRAY_SIZE(all.kept);
		}
		GatheredFor &g = *known;
		if (isNew)
		{
			g.areas.clear();
			g.player = player;
			g.notHumans = notHumans;
			g.what = what;
			g.tx = tx;
			g.type = type.str();
			GatherQuery gq = {what, &type, tx, &g.areas};
			throughRoomGivers(player, notHumans, gatherAreas, &gq);
			g.valid = TRUE;
		}
		Int left = 0;
		for (const std::pair<Int, Int> &c : cells)
		{
			Bool covered = FALSE;
			for (const AreaOf &a : g.areas)
				if (a.s.has(c.first, c.second) &&
				    !(a.heightVariation >= 0 && fabsf(cellHeight(c.first, c.second, tx) - a.z) > a.heightVariation))
				{
					covered = TRUE;
					break;
				}
			if (!covered)
				++left;
		}
		return left;
	}
	CoverQuery q;
	q.what = what;
	q.type = type;
	q.cells = &cells;
	q.covered.assign(cells.size(), FALSE);
	q.left = (Int)cells.size();
	q.tx = tx;
	if (q.left > 0)
		throughRoomGivers(player, notHumans, coverCells, &q);
	return q.left;
}

Bool oldRule()
{
	const bool gridOld = CSE_LOGIC_ENV("CSE_RA3_BUILDGRID_OLD") && CSE_LOGIC_ENV("CSE_RA3_BUILDGRID_OLD")[0] == '1';
	const bool areaOld = CSE_LOGIC_ENV("CSE_RA3_BUILDAREA_OLD") && CSE_LOGIC_ENV("CSE_RA3_BUILDAREA_OLD")[0] == '1';
	return gridOld || areaOld;
}
// --- CustomSageEngine (rules 4, the terrain package; claude_docs/terrain_1128.md; IDA round 40 C: claude_docs/r40_result_C.md and its second part) ---

/// the cells in the original's order (4EFEC0's list): by j, then by i, each once
void sortJI(Cells &c)
{
	std::sort(c.begin(), c.end(), [](const std::pair<Int, Int> &a, const std::pair<Int, Int> &b)
	          { return a.second != b.second ? a.second < b.second : a.first < b.first; });
	c.erase(std::unique(c.begin(), c.end()), c.end());
}

/// (R40C-1 / R40C-4; 4E7590's second step, E1) the cell's four corners strictly inside the map (as groundFlatEnough's)
Bool cornersInside(Int i, Int j, Real tx, const Region3D &extent)
{
	for (Int k = 0; k < 4; ++k)
	{
		Real x, y;
		toWorld(30.0f * (i + (k & 1)), 30.0f * (j + (k >> 1)), tx, x, y);
		if (x <= extent.lo.x || y <= extent.lo.y || x >= extent.hi.x || y >= extent.hi.y)
			return FALSE;
	}
	return TRUE;
}

/// (4E7590's third step) the cell's centre within AllowedHeightVariationForBuildingPlacement (3.0; the data never sets it) of
/// each of its 8 neighbours' (as groundFlatEnough's)
Bool cellFlat(Int i, Int j, Real tx)
{
	const Real h = cellHeight(i, j, tx);
	for (Int dj = -1; dj <= 1; ++dj)
		for (Int di = -1; di <= 1; ++di)
			if ((di != 0 || dj != 0) && fabsf(cellHeight(i + di, j + dj, tx) - h) > SageBuildSystemSettings::get().m_allowedHeightVariation)
				return FALSE;
	return TRUE;
}

/// a corner of a shape on the 20-unit lattice
struct LatticeCorner
{
	Int x, y;
};

/// One side of a shape, followed from corner to corner down its rows. Where it is in the row's middle, in 1/256 of a cell
class LatticeSide
{
public:
	LatticeSide(const std::vector<LatticeCorner> &ring, size_t from, Bool backwards) : m_ring(ring), m_at(from), m_backwards(backwards) {}

	/// takes its next leg that goes down, past those along a row; FALSE: the side ends here, and it goes on as it did
	Bool takeLeg()
	{
		for (;;)
		{
			const LatticeCorner &top = m_ring[m_at], &foot = m_ring[after(m_at)];
			const Int rows = foot.y - top.y;
			if (rows < 0)
				return FALSE;
			m_at = after(m_at);
			m_rowsLeft = rows;
			if (rows == 0)
				continue;
			m_perRow = (foot.x - top.x) * FINE / rows;
			m_x = top.x * FINE + m_perRow / 2;
			return TRUE;
		}
	}

	void nextRow()
	{
		m_x += m_perRow;
		if (--m_rowsLeft == 0)
			takeLeg();
	}

	/// the lattice point nearest to it
	Int column() const { return (m_x + FINE / 2) / FINE; }

	Bool startsAlongRow() const { return m_ring[after(m_at)].y == m_ring[m_at].y; }

private:
	enum { FINE = 256 };

	size_t after(size_t k) const { return m_backwards ? (k == 0 ? m_ring.size() : k) - 1 : (k + 1) % m_ring.size(); }

	const std::vector<LatticeCorner> &m_ring;
	size_t m_at;		///< the corner its leg goes to
	Bool m_backwards;
	Int m_rowsLeft = 0, m_x = 0, m_perRow = 0;
};

/// (R40C-2; 4DD250, E1; every cell 0..259 x 0..259 of map_mp_2_feasel1's grid is what its replay gives) the lattice points a
/// shape covers, row by row, both ends in. Its two sides go down from its first corner, the one before it being on the left.
/// Its last row is the lowest corner's, where both have gone on past their end, so mostly nothing is there
void fillShape(std::vector<LatticeCorner> ring, Cells &out)
{
	const auto same = [](const LatticeCorner &a, const LatticeCorner &b) { return a.x == b.x && a.y == b.y; };
	ring.erase(std::unique(ring.begin(), ring.end(), same), ring.end());
	while (ring.size() > 2 && same(ring.front(), ring.back()))
		ring.pop_back();
	if (ring.size() < 3)
		return;
	const auto higher = [](const LatticeCorner &a, const LatticeCorner &b) { return a.y != b.y ? a.y < b.y : a.x < b.x; };
	const size_t first = std::min_element(ring.begin(), ring.end(), higher) - ring.begin();
	Int lastRow = 0;	// (its first corner is not asked: never the lowest of those we hand it)
	for (size_t k = 1; k < ring.size(); ++k)
		lastRow = max(lastRow, ring[k].y);
	Int row = ring[first].y;
	if (row == lastRow)
		return;

	LatticeSide left(ring, first, TRUE), right(ring, first, FALSE);
	if (left.startsAlongRow() || !left.takeLeg() || !right.takeLeg())
		return;
	for (; row <= lastRow; ++row)
	{
		for (Int x = left.column(); x <= right.column(); ++x)
			out.push_back(std::make_pair(x, row));
		left.nextRow();
		right.nextRow();
	}
}

/// (R40C-2; 4E08F0, E1: ter40.c) the 20-unit cells a cell (i, j) of 30 asks about: its corners P1, P2, P3, P0 on the map by
/// the grid's matrix (x = S v + S u - S tx, y = S v - S u + S tx, the floats in that order: toWorld's matrix; 4FB2C0 with
/// 4F63C0, E1: tx the map's height x sin 45, nothing in y), each to the 20-unit lattice ((int)(c * 0.05 + 0.5)), filled by fillShape
void cells20(Int i, Int j, Real tx, Cells &out)
{
	out.clear();
	const Real left = -(SQRT_HALF * tx), up = SQRT_HALF * tx;
	const Real u = (Real)(30 * i), v = (Real)(30 * j), u1 = u + 30.0f, v1 = v + 30.0f;
	const Real corners[4][2] = { { u1, v }, { u1, v1 }, { u, v1 }, { u, v } };
	std::vector<LatticeCorner> ring;
	ring.reserve(4);
	for (const Real (&c)[2] : corners)
	{
		const Real alongU = SQRT_HALF * c[0], alongV = SQRT_HALF * c[1];
		const Real x = (alongV + alongU) + left, y = (alongV + -alongU) + up;
		ring.push_back({ (Int)(x * 0.05f + 0.5f), (Int)(y * 0.05f + 0.5f) });
	}
	fillShape(ring, out);
}

/// (R40C-3 / R40C-4; 4D9550's ground part, E1) whether a 20-unit cell (of the ground: 4E08F0 asks for layer 1) refuses a
/// building that may stand where buildOn says: the map's buildability plane at (20X, 20Y) (plane: CSE_RA3_BUILD_PLANE_OLD not
/// 1), the cell's bit 0x40000 (never set in our cells: R31-1), its type 0 / 3 / 9 without land, 1 without water, 7 without
/// deep water, 2 always; the other types are ground nobody minds. Who stands in it is asked after this (4D9550's end: isStoodOn,
/// RA3BuildAssistant's isKeptOutByUnits). A cell off the pathfinder's cells: not looked at
Bool cell20Refuses(const RA3Pathfinder *pf, Int X, Int Y, UnsignedInt buildOn, Bool plane)
{
	const RA3Pathfinder::RA3Cell *c = pf->ra3Cell(X, Y);
	if (!c)
		return FALSE;
	if (plane && TheTerrainLogic->isNoBuildCell((Real)(20 * X), (Real)(20 * Y)))
		return TRUE;
	if ((c->flags & 0x40000) != 0)
		return TRUE;
	switch (c->type & 0xF)
	{
		case 0:
		case 3:
		case 9:
			return (buildOn & RA3ProjectedBuildabilityInfo::BUILD_ON_LAND) == 0;
		case 1:
			return (buildOn & RA3ProjectedBuildabilityInfo::BUILD_ON_WATER) == 0;
		case 7:
			return (buildOn & RA3ProjectedBuildabilityInfo::BUILD_ON_DEEP_WATER) == 0;
		case 2:
			return TRUE;
		default:
			return FALSE;
	}
}

/// (R40C-4) the 30 -> 20 ground step of a cell (i, j): whether one of its 20-unit cells refuses (the first: X, Y); none looked
/// at without the pathfinder's cells (4DD250's gate: TheAI's pathfinder with its map made)
Bool terrain30(Int i, Int j, Real tx, UnsignedInt buildOn, Bool plane, Int *X, Int *Y)
{
	const RA3Pathfinder *pf = RA3Pathfinder::get();
	if (!pf || !pf->ra3Spot20Cells())
		return FALSE;
	Cells c20;
	c20.reserve(8);
	cells20(i, j, tx, c20);
	for (const std::pair<Int, Int> &c : c20)
		if (cell20Refuses(pf, c.first, c.second, buildOn, plane))
		{
			*X = c.first;
			*Y = c.second;
			return TRUE;
		}
	return FALSE;
}

/// (R40C-17; 4F6490 / 4F6880 / 7EF570, E1 + E2; Route 1 Batch R1-3 CSE_RA3_WATER_STRUCT_OBSTACLE_OLD) an object that keeps its footprint's
/// cells from the next building: a live structure (STRUCTURE, not CLEARED_BY_BUILD), from its creation (under construction too), passing
/// 0x4F6490's water depth check against WadeWaterDepth / DeepWaterDepth and KindOf 264/265 when underwater.
Bool takesCells(const Object *o)
{
	const char *riftColOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
	    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD"))
		return FALSE;
	// (rules 4, E88 11-29, R41C-4; 79ECB0, E1) a dead one of KEEP_CLASSIFIED_WHEN_DEAD (129) too, until it is deleted
	if (!((!o->isEffectivelyDead() || RA3BuildabilityGrid::keepsClassifiedWhenDead(o)) && o->isKindOf(KINDOF_STRUCTURE) &&
	      !o->isKindOf(KINDOF_CLEARED_BY_BUILD)))
		return FALSE;
	return !(RA3Pathfinder::ra3WaterStructObstacleOn() && standsTooDeep(o));
}

/// (R40C-6; 4DFF50 through 4E7480, E1 + E2) a BLOCKED area's filter refuses that building: those its EXCEPT list names (or
/// their equivalents: 4DFF50's ExcludeThing), those its ONLY list does not; no list: none
Bool areaRefuses(const RA3ProjectedBuildabilityInfo::Area &a, const ThingTemplate *what)
{
	Bool listed = FALSE;
	for (const AsciiString &o : a.objects)
	{
		if (o.compareNoCase(what->getName()) == 0)
			listed = TRUE;
		else if (const ThingTemplate *t = TheThingFactory ? TheThingFactory->findTemplate(o, FALSE) : nullptr)
			listed = what->isEquivalentTo(t);
		if (listed)
			break;
	}
	return a.only ? !listed : listed;
}

/// (R40C-6; 4EFCC0, E1) an area of the BLOCKED placement type (BuildPlacementTypes & 0x10: the ore nodes')
Bool blockedArea(const RA3ProjectedBuildabilityInfo::Area &a)
{
	if (a.radiusX <= 0 || a.radiusY <= 0)
		return FALSE;
	for (const AsciiString &t : a.types)
		if (t.compareNoCase("BLOCKED") == 0)
			return TRUE;
	return FALSE;
}

/// (R40C-6; 4F6490 / 7EF540, E1) an object whose BLOCKED areas are on the grid: a live structure, not CLEARED_BY_BUILD, not
/// under construction. One with a StructureUnpackUpdate puts them there as it has unpacked (6F71C0 -> 4F6880); 4F6490 does it for one of the
/// map's (LOADED_FROM_MAP) that has no such module: nothing in the data, whose one BLOCKED area is BaseOreNode's, with the module. Its cells
/// are worked out when asked (the original's as it goes on the grid: the same ground unless a building flattened it since)
Bool blocksCells(const Object *o)
{
	return !o->isEffectivelyDead() && o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_CLEARED_BY_BUILD) &&
	       !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
}

/// (R40C-6; 4EFCC0, E1) whether the cell (i, j) is one of that object's BLOCKED area's: the box along the object's axes
/// (span: 4EB070's box), less the cells whose centre's height is further from the object's than the area's
/// AllowedBuildabilityHeightVariation (50)
Bool inBlocked(const Object *o, const RA3ProjectedBuildabilityInfo::Area &a, const Span &s, Int i, Int j, Real tx)
{
	return s.has(i, j) && !(a.heightVariation >= 0 && fabsf(cellHeight(i, j, tx) - o->getPosition()->z) > a.heightVariation);
}

/// (R40C-1) for the grid: the cells near pos that other structures' footprints take (taken, R40C-17) and those of the
/// BLOCKED areas whose filters refuse that building (blocked, R40C-6), each sorted
void gatherKept(const ThingTemplate *what, const Coord3D &pos, Real reach, Real tx, Bool footprints, Bool areas, Cells &taken,
                Cells &blocked)
{
	taken.clear();
	blocked.clear();
	if (!ThePartitionManager || (!footprints && !areas))
		return;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, reach, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	Cells theirs;
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (footprints && takesCells(o))
		{
			footprint(o->getTemplate(), *o->getPosition(), o->getOrientation(), tx, theirs);
			taken.insert(taken.end(), theirs.begin(), theirs.end());
		}
		const RA3ProjectedBuildabilityInfo *d =
		    areas && blocksCells(o) ? RA3ProjectedBuildabilityInfo::of(o->getTemplate()) : nullptr;
		if (!d)
			continue;
		for (const RA3ProjectedBuildabilityInfo::Area &a : d->m_areas)
		{
			if (!blockedArea(a) || (what != nullptr && !areaRefuses(a, what)))
				continue;
			const Span s = span(o->getPosition()->x, o->getPosition()->y, o->getOrientation(), a.radiusX, a.radiusY, tx);
			for (Int j = s.jlo; j < s.jhi; ++j)
				for (Int i = s.ilo; i < s.ihi; ++i)
					if (inBlocked(o, a, s, i, j, tx))
						blocked.push_back(std::make_pair(i, j));
		}
	}
	std::sort(taken.begin(), taken.end());
	std::sort(blocked.begin(), blocked.end());
}
} // namespace RA3BuildGrid

RA3BuildabilityGrid::Search::Search()
{
	RA3BuildGrid::Gathered &g = RA3BuildGrid::gathered();
	if (g.depth++ == 0)
		for (RA3BuildGrid::GatheredFor &k : g.kept)
			k.valid = FALSE;
}

RA3BuildabilityGrid::Search::~Search()
{
	RA3BuildGrid::Gathered &g = RA3BuildGrid::gathered();
	if (--g.depth == 0)
		for (RA3BuildGrid::GatheredFor &k : g.kept)
		{
			k.valid = FALSE;
			k.areas.clear();
		}
}

/// An area's filter: the ones it names or what is equivalent to one, or all but those (4E06D0 -> 4DFF50, E1). Its BuildPlacementTypes only say
/// BLOCKED or not (4EFCC0), and nothing reads the building's own BuildPlacementTypeFlag: one of OTHER_STRUCTURE's takes a MAIN_STRUCTURE
Bool RA3BuildabilityGrid::areaTakes(const RA3ProjectedBuildabilityInfo::Area &a, const ThingTemplate *what, const AsciiString &placementType)
{
	if (ownAreaSteps())
		return !RA3BuildGrid::areaRefuses(a, what);
	Bool typeOK = FALSE;
	for (const AsciiString &t : a.types)
		if (t.compareNoCase(placementType) == 0)
			typeOK = TRUE;
	if (!typeOK)
		return FALSE;
	Bool listed = FALSE;
	for (const AsciiString &o : a.objects)
		if (o.compareNoCase(what->getName()) == 0)
			listed = TRUE;
	return a.only ? listed : !listed;
}

namespace
{
struct PlaceQuery
{
	const ThingTemplate *what;
	AsciiString type;
	Coord3D pos;
	Bool ok;
};

void checkPlace(Object *obj, void *userData)
{
	PlaceQuery *q = static_cast<PlaceQuery *>(userData);
	if (q->ok || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;   // (Red Alert 3: a building gives no room to build until it has unpacked)
	if (RA3BuildabilityGrid::allows(obj, q->what, q->type, q->pos))
		q->ok = TRUE;
}
} // namespace

namespace
{
// (test8) where our rule refuses a building the original put down: the nearest area (its centre to the new one), how far
struct NearQuery
{
	const Coord3D *pos;
	Real bestE;           ///< the rectangle's measure of the centre (1 = on its edge)
	Real centre, radius;  ///< the centres' distance, the area's radius that way
	Real fromFootprint;   ///< how far outside the rectangle's sides (along the building)
	const Object *source;
};

void nearArea(Object *obj, void *userData)
{
	NearQuery *q = static_cast<NearQuery *>(userData);
	if (obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(obj->getTemplate());
	if (!d)
		return;
	const Real dx = q->pos->x - obj->getPosition()->x, dy = q->pos->y - obj->getPosition()->y;
	const Real c = cosf(-obj->getOrientation()), sn = sinf(-obj->getOrientation());
	const Real lx = dx * c - dy * sn, ly = dx * sn + dy * c;
	for (const RA3ProjectedBuildabilityInfo::Area &a : d->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0 || a.only)
			continue;
		const Real ex = fabsf(lx) / a.radiusX, ey = fabsf(ly) / a.radiusY;
		const Real e = ex > ey ? ex : ey;   // (1: on the rectangle's edge)
		if (e >= q->bestE)
			continue;
		q->bestE = e;
		q->centre = sqrtf(dx * dx + dy * dy);
		q->radius = q->centre / e;
		q->fromFootprint = fabsf(lx) - a.radiusX > fabsf(ly) - a.radiusY ? fabsf(lx) - a.radiusX : fabsf(ly) - a.radiusY;
		q->source = obj;
	}
}
} // namespace

/// (4F6940 -> 4EFEC0 -> 4E7590, E1) every cell of its footprint lies in an area of the player's that takes it
Bool RA3BuildabilityGrid::canPlace(const ThingTemplate *what, const Coord3D &pos, const Player *player, Real angle)
{
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(what);
	if (!d || !player)
		return FALSE;
	PlaceQuery q = {what, d->m_placementType, pos, FALSE};
	Int missing = 0, cellCount = 0;
	if (RA3BuildGrid::oldRule())
		player->iterateObjects(checkPlace, &q);
	else
	{
		// (IDA round 12) every cell of its footprint in an area
		const Real tx = RA3BuildGrid::translation();
		RA3BuildGrid::Cells cells;
		RA3BuildGrid::footprint(what, pos, angle, tx, cells);
		cellCount = (Int)cells.size();
		missing = RA3BuildGrid::uncovered(what, d->m_placementType, cells, player, tx);
		q.ok = missing == 0 && (cellCount > 0 || RA3BuildGrid::noCellIsFree());
		static const bool gridLog = getenv("CSE_RA3_BUILDGRID_LOG") && getenv("CSE_RA3_BUILDGRID_LOG")[0] != '0';
		if (gridLog)
			fprintf(stderr, "[ra3grid] frame %u: %s at %.2f %.2f facing %.1f: %d cells (%d,%d .. %d,%d), %d not in an area (grid x %.2f)\n",
			        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, angle * 180.0f / PI, cellCount,
			        cells.empty() ? 0 : cells.front().first, cells.empty() ? 0 : cells.front().second,
			        cells.empty() ? 0 : cells.back().first, cells.empty() ? 0 : cells.back().second, missing, tx);
	}
	// (test8, V1) an original replay's player: the original put it there, so it may stand; our rule's answer and how far it
	// missed go to the log, for the rule's comparison (the original measures more leniently than our centre in the area:
	// a question for IDA). Only in the comparison with an original replay; the games and their replays as before.
	if (!q.ok && RA3OriginalReplay::active() && ThePlayerList && player == ThePlayerList->getLocalPlayer())
	{
		NearQuery n = {&pos, 1e30f, 0, 0, 0, nullptr};
		player->iterateObjects(nearArea, &n);
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: our rule refuses, the original put it there; the nearest area: %s, "
		        "centres %.1f apart, its edge that way %.1f (%.1f over), outside its sides by %.1f; %d of %d grid cells not in an area\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y,
		        n.source ? n.source->getTemplate()->getName().str() : "none", n.centre, n.radius, n.centre - n.radius,
		        n.fromFootprint, missing, cellCount);
		return TRUE;
	}
	return q.ok;
}

Bool RA3BuildabilityGrid::coversCell(const ThingTemplate *what, const Coord3D &pos, const Player *player)
{
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(what);
	if (!d || !player)
		return FALSE;
	if (RA3BuildGrid::oldRule())
	{
		PlaceQuery q = {what, d->m_placementType, pos, FALSE};
		player->iterateObjects(checkPlace, &q);
		return q.ok;
	}
	const Real tx = RA3BuildGrid::translation();
	Real qx, qy;
	RA3BuildGrid::toGrid(pos.x, pos.y, tx, qx, qy);
	RA3BuildGrid::Cells one(1, std::make_pair((Int)floorf(qx / 30.0f), (Int)floorf(qy / 30.0f)));
	return RA3BuildGrid::uncovered(what, d->m_placementType, one, player, tx) == 0;
}

//-------------------------------------------------------------------------------------------------
Real RA3BuildabilityGrid::gridTranslation()
{
	return RA3BuildGrid::translation();
}

//-------------------------------------------------------------------------------------------------
/** The template's +80 and +84, its geometry's +36 and +40: 987FE0 (E1) writes them each time a shape is changed, for a template at the end of 98C300, which
	* 7EC920 calls with the data's Geometry: the farther side, from its middle, of the box around all its active shapes (987B70; ours has only the active ones).
	* CSE_RA3_SNAP_BOX_OLD=1: the first shape's sides */
static void sidesOfAll(const GeometryInfo &g, Real &major, Real &minor)
{
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	if (shapes == nullptr || shapes->empty() || !RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SNAP_BOX_OLD")))
		return;
	major = minor = 0.0f;
	for (const RA3GeometryShape &s : *shapes)
	{
		major = std::max(major, (Real)fabsf(s.x) + s.majorRadius);
		minor = std::max(minor, (Real)fabsf(s.y) + (s.type == GEOMETRY_BOX ? s.minorRadius : s.majorRadius));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3BuildabilityGrid::snapToGrid(const ThingTemplate *what, Coord3D &pos, Real &angle)
{
	if (!what)
		return;
	// (4E0720) the sides: the PlacementShape's (a round one's twice its radius), else the geometry's (sidesOfAll)
	const RA3GeometryInfo::PlacementShape &own = RA3GeometryInfo::of(what).getPlacementShape();
	const GeometryInfo &g = what->getTemplateGeometryInfo();
	const Bool placed = own.shape != 0 && RA3BuildGrid::placeShapeOn();
	Real major = placed ? own.major : g.getMajorRadius();
	Real minor = placed ? (own.shape == 3 ? own.minor : own.major) : g.getMinorRadius();
	if (!placed)
		sidesOfAll(g, major, minor);
	Coord3D middle = pos;
	Real turned = angle;
	snapToGrid(middle, turned);	// (for the angle)
	const Real cs = DETMATH_cosf(turned), sn = DETMATH_sinf(turned);
	const Real cx = cs * major - sn * minor, cy = cs * minor + sn * major;
	Coord3D corner = pos;
	corner.x += cx;
	corner.y += cy;
	angle = turned;
	snapToGrid(corner, turned);
	pos.x = corner.x - cx;
	pos.y = corner.y - cy;
}

//-------------------------------------------------------------------------------------------------
/** (4D6180, E1 + E2) less 45 degrees, into (-pi, pi], to 0 / 90 / -90 / 180 degrees by 45 / 135 / -45 / -135, 45 back. One right between two goes away
	* from 0 there: 0 to -45, 90 to 135, -90 to -135, 180 to -135 degrees */
static Real nearestStanding(Real angle)
{
	const Real eighth = PI / 4, quarter = PI / 2;
	Real a = angle - eighth;
	while (a > PI)
		a -= 2 * PI;
	while (a <= -PI)
		a += 2 * PI;
	if (a >= 0.0f)
		a = a < eighth ? 0.0f : a < quarter + eighth ? quarter : PI;
	else
		a = a > -eighth ? 0.0f : a > -(quarter + eighth) ? -quarter : PI;
	a += eighth;
	while (a > PI)
		a -= 2 * PI;
	while (a <= -PI)
		a += 2 * PI;
	return a;
}

/** (4DC9E0, E1) the nearest crossing of the grid's lines; (544E30) the nearest of 45 + 90 n degrees. CSE_RA3_SNAP_TIE_OLD=1: 0 goes to 45 and
	* -90 to -45 degrees */
void RA3BuildabilityGrid::snapToGrid(Coord3D &pos, Real &angle)
{
	const bool snapOld = CSE_LOGIC_ENV("CSE_RA3_BUILDSNAP_OLD") && CSE_LOGIC_ENV("CSE_RA3_BUILDSNAP_OLD")[0] == '1';
	if (RA3BuildGrid::oldRule() || snapOld)
		return;
	const Real tx = RA3BuildGrid::translation();
	Real qx, qy;
	RA3BuildGrid::toGrid(pos.x, pos.y, tx, qx, qy);
	qx = floorf(qx / 30.0f + 0.5f) * 30.0f;
	qy = floorf(qy / 30.0f + 0.5f) * 30.0f;
	RA3BuildGrid::toWorld(qx, qy, tx, pos.x, pos.y);
	if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SNAP_TIE_OLD")))
	{
		angle = nearestStanding(angle);
		return;
	}
	// (45 + 90 n degrees: the nearest)
	const Real quarter = PI / 2;
	const Real n = floorf((angle - PI / 4) / quarter + 0.5f);
	angle = PI / 4 + n * quarter;
	while (angle > PI)
		angle -= 2 * PI;
	while (angle <= -PI)
		angle += 2 * PI;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, base package 1 / M-43; claude_docs/base1_1123.md) StructurePlacementBehavior: the original's
	* StructureUnpackUpdate (4F6490, E2 capstone: at 4F6771 it calls 6E5950 Object_findStructurePlacementBehavior and hands the
	* module's RestrictedAreaShape, its +0x10, 40 bytes, at the object's place and angle to 4EB070 / 4EFB80, the calls it makes
	* just before for the object's own shapes) puts the area into the placement grid as it puts the building's footprint.
	* Ours: a building is kept out where a cell of its footprint (RA3BuildGrid::footprint) is one of such an area's cells (its
	* shape at the object's place and angle, rasterised as a footprint's shape: addShape). (4E7480, 4E7590, 4F6940, 4EB070, E1) they keep
	* everybody's buildings out, whoever owns the area; the new building's own area is not asked for; the area's height counts for nothing.
	* (Ours looks at the objects within 400: the data's one area, the refineries' BOX, ends 144 from its object.)
	* CSE_RA3_REFINERY_ZONE_OLD=1: no area, as before */
/// CustomSageEngine (Allied Playtest-17 #2, CSE_RA3_FOOTPRINT_EXIT_GRID_OLD: 0x004D9430 / 0x004F6940 / 0x004F6490 / 0x004E0720, E1 + E2)
Bool RA3BuildabilityGrid::footprintExitGridOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_EXIT_GRID_OLD");
	return !(v && v[0] == '1');
}

/// (0x004D9430 StructureUnpackU_Math, E1 + E2): QueueProductionExitUpdate's exit box in world space:
/// center = pos + rot(angle, create + 0.5 * (rally - create)), MajorRadius = |rally - create|, MinorRadius = 15.0f, Height = 15.0f.
static Bool ra3ExitBoxOf(const ThingTemplate *what, const Coord3D &pos, Real angle, Coord3D &outAt, Real &outMajor, Real &outMinor)
{
	if (!what || !RA3BuildabilityGrid::footprintExitGridOn())
		return FALSE;
	const ModuleInfo &mi = what->getBehaviorModuleInfo();
	Coord3D createPt;
	Coord3D rallyPt;
	Bool hasExit = FALSE;
	for (Int i = 0; i < mi.getCount(); ++i)
	{
		if (const RA3QueueProductionExitUpdateModuleData *rqmd = dynamic_cast<const RA3QueueProductionExitUpdateModuleData *>(mi.getNthData(i)))
		{
			createPt = rqmd->m_unitCreatePoint;
			rallyPt = rqmd->m_naturalRallyPoint;
			hasExit = TRUE;
			break;
		}
		if (const QueueProductionExitUpdateModuleData *qmd = dynamic_cast<const QueueProductionExitUpdateModuleData *>(mi.getNthData(i)))
		{
			createPt = qmd->m_unitCreatePoint;
			rallyPt = qmd->m_naturalRallyPoint;
			hasExit = TRUE;
			break;
		}
	}
	if (!hasExit)
		return FALSE;
	const Real dx = rallyPt.x - createPt.x;
	const Real dy = rallyPt.y - createPt.y;
	const Real dz = rallyPt.z - createPt.z;
	const Real len = sqrtf(dx * dx + dy * dy + dz * dz);
	if (!(len > 0.001f))
		return FALSE;
	const Real lx = createPt.x + 0.5f * dx;
	const Real ly = createPt.y + 0.5f * dy;
	const Real cs = DETMATH_cosf(angle), sn = DETMATH_sinf(angle);
	outAt.x = pos.x + lx * cs - ly * sn;
	outAt.y = pos.y + lx * sn + ly * cs;
	outAt.z = pos.z + createPt.z + 0.5f * dz;
	outMajor = len;
	outMinor = 15.0f;
	return TRUE;
}

/// 4F6490 (E1): the way out of its units and its restricted area go on the grid with its footprint, in one step: where the one is not there (water
/// too deep for it, no STRUCTURE), or still is (a dead one that stays classified), so are the others. CSE_RA3_ZONE_AS_FOOTPRINT_OLD=1, and Command &
/// Conquer 3's games: those of every living object
static Bool hasZones(const Object *o)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ZONE_AS_FOOTPRINT_OLD");
	if (!Sage::tiberiumGame() && !(old != nullptr && old[0] == '1'))
		return RA3BuildGrid::takesCells(o);
	const char *riftColOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	const Bool away = TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		!(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD");
	return !o->isEffectivelyDead() && !away;
}

const Object *RA3BuildabilityGrid::restrictedBy(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	const bool zoneOld = CSE_LOGIC_ENV("CSE_RA3_REFINERY_ZONE_OLD") && CSE_LOGIC_ENV("CSE_RA3_REFINERY_ZONE_OLD")[0] == '1';
	if (zoneOld || !what || !RA3Pathfinder::ra3Rules4Game() || RA3BuildGrid::oldRule() || !ThePartitionManager)
		return nullptr;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells mine, theirs;
	RA3BuildGrid::footprint(what, pos, angle, tx, mine);
	if (mine.empty())
		return nullptr;
	const Bool checkExit = footprintExitGridOn();
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, 400.0f, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (!hasZones(o))
			continue;
		theirs.clear();
		const RA3StructurePlacementBehaviorModuleData *spd = RA3StructurePlacementBehavior::dataOf(o->getTemplate());
		if (spd && spd->m_restrictedArea.shape != 0)
		{
			const RA3StructurePlacementBehaviorModuleData::RestrictedAreaShape &a = spd->m_restrictedArea;
			const Real oa = o->getOrientation();
			const Real cs = DETMATH_cosf(oa), sn = DETMATH_sinf(oa);
			Coord3D at = *o->getPosition();
			at.x += a.x * cs - a.y * sn;
			at.y += a.x * sn + a.y * cs;
			RA3BuildGrid::addShape(a.shape == 3 ? GEOMETRY_BOX : a.shape == 2 ? GEOMETRY_CYLINDER : GEOMETRY_SPHERE, a.major, a.minor, at, oa,
			                       tx, theirs);
		}
		if (checkExit && RA3BuildGrid::takesCells(o))
		{
			Coord3D exitAt;
			Real exitMaj = 0.0f, exitMin = 0.0f;
			if (ra3ExitBoxOf(o->getTemplate(), *o->getPosition(), o->getOrientation(), exitAt, exitMaj, exitMin))
				RA3BuildGrid::addShape(GEOMETRY_BOX, exitMaj, exitMin, exitAt, o->getOrientation(), tx, theirs);
		}
		if (theirs.empty())
			continue;
		for (const std::pair<Int, Int> &cell : mine)
			if (std::find(theirs.begin(), theirs.end(), cell) != theirs.end())
				return o;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, base package 1, BASE1-5) restrictedBy's test for the one placement grid cell at pos (the interface's grid shows
	* such a cell as one the player may not build on: what is shown is what whyNotHere refuses); reads only */
const Object *RA3BuildabilityGrid::restrictedCellAt(const Coord3D &pos)
{
	const bool zoneOld = CSE_LOGIC_ENV("CSE_RA3_REFINERY_ZONE_OLD") && CSE_LOGIC_ENV("CSE_RA3_REFINERY_ZONE_OLD")[0] == '1';
	if (zoneOld || !RA3Pathfinder::ra3Rules4Game() || RA3BuildGrid::oldRule() || !ThePartitionManager)
		return nullptr;
	const Real tx = RA3BuildGrid::translation();
	Real qx, qy;
	RA3BuildGrid::toGrid(pos.x, pos.y, tx, qx, qy);
	const std::pair<Int, Int> cell((Int)floorf(qx / 30.0f), (Int)floorf(qy / 30.0f));
	const Bool checkExit = footprintExitGridOn();
	RA3BuildGrid::Cells theirs;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, 400.0f, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (!hasZones(o))
			continue;
		theirs.clear();
		const RA3StructurePlacementBehaviorModuleData *spd = RA3StructurePlacementBehavior::dataOf(o->getTemplate());
		if (spd && spd->m_restrictedArea.shape != 0)
		{
			const RA3StructurePlacementBehaviorModuleData::RestrictedAreaShape &a = spd->m_restrictedArea;
			const Real oa = o->getOrientation();
			const Real cs = DETMATH_cosf(oa), sn = DETMATH_sinf(oa);
			Coord3D at = *o->getPosition();
			at.x += a.x * cs - a.y * sn;
			at.y += a.x * sn + a.y * cs;
			RA3BuildGrid::addShape(a.shape == 3 ? GEOMETRY_BOX : a.shape == 2 ? GEOMETRY_CYLINDER : GEOMETRY_SPHERE, a.major, a.minor, at, oa,
			                       tx, theirs);
		}
		if (checkExit && RA3BuildGrid::takesCells(o))
		{
			Coord3D exitAt;
			Real exitMaj = 0.0f, exitMin = 0.0f;
			if (ra3ExitBoxOf(o->getTemplate(), *o->getPosition(), o->getOrientation(), exitAt, exitMaj, exitMin))
				RA3BuildGrid::addShape(GEOMETRY_BOX, exitMaj, exitMin, exitAt, o->getOrientation(), tx, theirs);
		}
		if (!theirs.empty() && std::find(theirs.begin(), theirs.end(), cell) != theirs.end())
			return o;
	}
	return nullptr;
}


//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, the terrain package; claude_docs/terrain_1128.md; IDA round 40 C: claude_docs/r40_result_C.md and its second part)
namespace
{
// (BuildSystemSettings' BuildabilityDisplayRadius; its BuildabilityDisplayShape: CYLINDER)

Bool switchOld(const char *v)
{
	return v && v[0] == '1';
}

/// (4E7590, E1: the terrain's virtual +56, 5C6290, E2) a cell's corners have to be within the largest of the map's borders, whichever is in force.
/// CSE_RA3_GRID_BORDER_OLD=1, and Command & Conquer 3's games: within the one in force
void mapOfCorners(Region3D &extent)
{
	if (Sage::tiberiumGame() || switchOld(CSE_LOGIC_ENV("CSE_RA3_GRID_BORDER_OLD")))
		TheTerrainLogic->getExtent(&extent);
	else
		TheTerrainLogic->getMaximumPathfindExtent(&extent);
}

/// (R40C-6) the ore nodes' BLOCKED areas keep out the buildings their filters refuse (rules 4, the grid rule;
/// CSE_RA3_ORE_BLOCKED_OLD=1: not, as before)
Bool oreBlockedOn()
{
	return RA3Pathfinder::ra3Rules4Game() && RA3BuildabilityGrid::gridRule() && !switchOld(CSE_LOGIC_ENV("CSE_RA3_ORE_BLOCKED_OLD"));
}

/// (R40C-17) the structures' footprint cells keep the next building out (rules 4, the grid rule; CSE_RA3_FOOTPRINT_BLOCK_OLD=1:
/// not, as before)
Bool footprintBlockOn()
{
	return RA3Pathfinder::ra3Rules4Game() && RA3BuildabilityGrid::gridRule() && !switchOld(CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_BLOCK_OLD"));
}

/// (R40C-3) the 30 -> 20 step reads the map's buildability plane (CSE_RA3_BUILD_PLANE_OLD=1: not)
Bool planeOn()
{
	return !switchOld(CSE_LOGIC_ENV("CSE_RA3_BUILD_PLANE_OLD"));
}

/// while whyNotHere judges an original replay's player's building (the original put it there): the 30 -> 20 ground rule's
/// refusal goes to the log and it stands, as canPlace's
} // namespace

Bool RA3BuildabilityGrid::cell20On()
{
	return RA3Pathfinder::ra3Rules4Game() && gridGroundRule() && !switchOld(CSE_LOGIC_ENV("CSE_RA3_BUILD_CELL20_OLD"));
}

void RA3BuildabilityGrid::footprintCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out)
{
	out.clear();
	if (!what || !TheTerrainLogic)
		return;
	RA3BuildGrid::footprint(what, pos, angle, RA3BuildGrid::translation(), out);
	RA3BuildGrid::sortJI(out);
}

void RA3BuildabilityGrid::exitCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out)
{
	out.clear();
	if (!what || !TheTerrainLogic || !footprintExitGridOn())
		return;
	Coord3D exitAt;
	Real exitMaj = 0.0f, exitMin = 0.0f;
	if (!ra3ExitBoxOf(what, pos, angle, exitAt, exitMaj, exitMin))
		return;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells raw, foot;
	RA3BuildGrid::addShape(GEOMETRY_BOX, exitMaj, exitMin, exitAt, angle, tx, raw);
	RA3BuildGrid::footprint(what, pos, angle, tx, foot);
	for (const std::pair<Int, Int> &c : raw)
		if (!std::binary_search(foot.begin(), foot.end(), c))
			out.push_back(c);
	RA3BuildGrid::sortJI(out);
}

void RA3BuildabilityGrid::exitCellVerdicts(const ThingTemplate *what, const Coord3D &pos, Real /*angle*/,
                                       const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out)
{
	out.assign(cells.size(), 0);
	if (cells.empty() || !what || !TheTerrainLogic)
		return;
	const UnsignedInt buildOn = buildOnOf(what);
	const Real tx = RA3BuildGrid::translation();
	Region3D extent;
	mapOfCorners(extent);
	const Bool cell20 = cell20On(), plane = planeOn();
	const Real reach = what->getTemplateGeometryInfo().getBoundingCircleRadius() + SageBuildSystemSettings::get().m_buildabilityDisplayRadius + 300.0f;
	RA3BuildGrid::Cells taken, dummyBlocked;
	// (0x004F6940 a6 | 0x18800, E1 + E2): exit cells skip 0x800 (build-area range), 0x8000 (ore BLOCKED), and 0x10000 (Chain-2 restricted);
	// they STILL check Chain-1 primary footprints (taken), map corners, slope (3.0), and 30->20 terrain.
	RA3BuildGrid::gatherKept(what, pos, reach, tx, footprintBlockOn(), FALSE, taken, dummyBlocked);
	for (size_t k = 0; k < cells.size(); ++k)
	{
		const Int i = cells[k].first, j = cells[k].second;
		Int X = 0, Y = 0;
		UnsignedByte code = 0;
		Bool kept = std::binary_search(taken.begin(), taken.end(), cells[k]);
		if (kept && ownAreaSteps())
		{
			// (4E7480's 0x10000: a cell of another's own way out, or of what it keeps free, is not asked whose it is)
			Coord3D centre;
			RA3BuildGrid::toWorld(30.0f * i + 15.0f, 30.0f * j + 15.0f, tx, centre.x, centre.y);
			centre.z = 0;
			kept = restrictedCellAt(centre) == nullptr;
		}
		if (kept)
			code = 1;
		else if (!RA3BuildGrid::cornersInside(i, j, tx, extent))
			code = 1;
		else if (!RA3BuildGrid::cellFlat(i, j, tx))
			code = 2;
		else if (cell20 && RA3BuildGrid::terrain30(i, j, tx, buildOn, plane, &X, &Y))
			code = 1;
		out[k] = code;
	}
}

void RA3BuildabilityGrid::displayCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out)
{
	out.clear();
	if (!what || !TheTerrainLogic)
		return;
	const Real tx = RA3BuildGrid::translation();
	const Real r = what->getTemplateGeometryInfo().getBoundingCircleRadius() + SageBuildSystemSettings::get().m_buildabilityDisplayRadius;
	RA3BuildGrid::Cells all, foot, ex;
	RA3BuildGrid::addShape(GEOMETRY_CYLINDER, r, r, pos, angle, tx, all);
	RA3BuildGrid::footprint(what, pos, angle, tx, foot);
	if (footprintExitGridOn())
	{
		Coord3D exitAt;
		Real exitMaj = 0.0f, exitMin = 0.0f;
		if (ra3ExitBoxOf(what, pos, angle, exitAt, exitMaj, exitMin))
		{
			RA3BuildGrid::addShape(GEOMETRY_BOX, exitMaj, exitMin, exitAt, angle, tx, ex);
			std::sort(ex.begin(), ex.end());
		}
	}
	for (const std::pair<Int, Int> &c : all)
		if (!std::binary_search(foot.begin(), foot.end(), c) && !std::binary_search(ex.begin(), ex.end(), c))
			out.push_back(c);
	RA3BuildGrid::sortJI(out);
}

void RA3BuildabilityGrid::cellVerdicts(const ThingTemplate *what, const Player *player, const Coord3D &pos, Real /*angle*/,
                                  const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out,
                                  Bool anyRange, Bool notHumans)
{
	out.assign(cells.size(), 3);
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(what);
	if (!d || !player || !TheTerrainLogic)
		return;
	const Real tx = RA3BuildGrid::translation();
	Region3D extent;
	mapOfCorners(extent);
	const Bool cell20 = cell20On(), plane = planeOn();
	// (what keeps a cell out: other structures' footprints, the BLOCKED areas that refuse it; gathered once, as the areas)
	const Real reach = what->getTemplateGeometryInfo().getBoundingCircleRadius() + SageBuildSystemSettings::get().m_buildabilityDisplayRadius + 300.0f;
	RA3BuildGrid::Cells taken, blocked, one(1);
	RA3BuildGrid::gatherKept(what, pos, reach, tx, footprintBlockOn(), oreBlockedOn(), taken, blocked);
	Search search;
	for (size_t k = 0; k < cells.size(); ++k)
	{
		const Int i = cells[k].first, j = cells[k].second;
		one[0] = cells[k];
		Coord3D centre;
		RA3BuildGrid::toWorld(30.0f * i + 15.0f, 30.0f * j + 15.0f, tx, centre.x, centre.y);
		centre.z = 0;
		Int X = 0, Y = 0;
		UnsignedByte code = 0;
		// 4E7480: in an area of the player's that takes it, not kept out; then 4E7590's corners, slope, 30 -> 20
		// (E229 12-11, UI-3: issue 21) anyRange (the interface's grid of a unit's unpacking): not looked at
		if (!anyRange && RA3BuildGrid::uncovered(what, d->m_placementType, one, player, tx, notHumans) != 0)
			code = 3;
		else if (std::binary_search(taken.begin(), taken.end(), cells[k]) || std::binary_search(blocked.begin(), blocked.end(), cells[k]) ||
		         restrictedCellAt(centre))
			code = 1;
		else if (!RA3BuildGrid::cornersInside(i, j, tx, extent))
			code = 1;
		else if (!RA3BuildGrid::cellFlat(i, j, tx))
			code = 2;
		else if (cell20 && RA3BuildGrid::terrain30(i, j, tx, d->m_buildOn, plane, &X, &Y))
			code = 1;
		out[k] = code;
	}
}

namespace RA3BuildGrid
{
/// (4F6880, 4E7480, E1) the cells of a building's areas but the BLOCKED ones, whatever type and filter they have: without a building nobody asks
static void collectAreas(Object *obj, void *userData)
{
	const RA3ProjectedBuildabilityInfo *info = RA3ProjectedBuildabilityInfo::of(obj->getTemplate());
	if (info == nullptr)
		return;
	// (4E7950 reads the grid that 4F6490 and 4F6880 fill, E1) CSE_RA3_COUNT_ROOM_OLD=1: any building that lives and is finished
	if (RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_COUNT_ROOM_OLD")) ? !givesRoom(obj)
			: obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const Real tx = translation();
	for (const RA3ProjectedBuildabilityInfo::Area &a : info->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0 || blockedArea(a))
			continue;
		const Span s = span(obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(), a.radiusX, a.radiusY, tx);
		for (Int j = s.jlo; j < s.jhi; ++j)
			for (Int i = s.ilo; i < s.ihi; ++i)
				if (a.heightVariation < 0 || fabsf(cellHeight(i, j, tx) - obj->getPosition()->z) <= a.heightVariation)
					static_cast<Cells *>(userData)->push_back(std::make_pair(i, j));
	}
}

/// (4D9550's end, E1) one who stands there keeps it: an enemy, or a friend who is frozen or disabled
static Bool isStoodOn(const std::pair<Int, Int> &cell, const Player *player)
{
	const RA3Pathfinder *grid = RA3Pathfinder::get();
	if (grid == nullptr || !grid->claimsOn())
		return FALSE;
	Cells under;
	RA3BuildabilityGrid::pathCellsUnder(cell, under);
	for (const std::pair<Int, Int> &c : under)
		for (const RA3PathGrid::Claim *claim = grid->firstClaim(LAYER_GROUND, c.first, c.second, RA3PathGrid::CLAIM_POS); claim != nullptr; claim = claim->next)
			if (RA3BuildAssistant::isUnitInTheWay(claim->obj, player->getRelationship(claim->obj->getTeam())))
				return TRUE;
	return FALSE;
}

/// (4E7480, E1) a building's footprint, and what a building keeps free (its StructurePlacementBehavior). A BLOCKED area keeps nothing free when no
/// building is asked for (it jumps over the filter, E2; 884820 asks for none). CSE_RA3_OPEN_BLOCKED_OLD=1: it does
static Bool isKept(const std::pair<Int, Int> &cell, const Coord3D &middle, Real tx)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_OPEN_BLOCKED_OLD");
	Cells taken, blocked;
	gatherKept(nullptr, middle, 300.0f, tx, TRUE, !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'), taken, blocked);
	return std::binary_search(taken.begin(), taken.end(), cell) || std::binary_search(blocked.begin(), blocked.end(), cell)
		|| RA3BuildabilityGrid::restrictedCellAt(middle) != nullptr;
}
}

/** (4E7950, 4E7590, E1) every cell of the grid that is in an area of his or of a friend's (839170 with 3; a script may take one friend's out,
	* PLAYER_SET_ALLY_BUILDABILITY, 83C170: not read by ours) and is not kept, has its corners on the map, is flat, lies on ground of the kind asked for,
	* and has nobody on it who would not go. (The order of the questions is ours: the answer is the same) */
Int RA3BuildabilityGrid::countOpenCells(const Player *player, UnsignedInt buildOn, Int most)
{
	RA3BuildGrid::Cells cells;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *owner = ThePlayerList->getNthPlayer(i);
		if (owner == player || (owner != nullptr && player->getRelationship(owner->getDefaultTeam()) == ALLIES))
			owner->iterateObjects(RA3BuildGrid::collectAreas, &cells);
	}
	RA3BuildGrid::sortJI(cells);

	const Real tx = RA3BuildGrid::translation();
	const Bool plane = planeOn();
	Region3D extent;
	mapOfCorners(extent);
	Int open = 0, X = 0, Y = 0;
	for (const std::pair<Int, Int> &cell : cells)
	{
		const Int i = cell.first, j = cell.second;
		if (!RA3BuildGrid::cornersInside(i, j, tx, extent) || RA3BuildGrid::terrain30(i, j, tx, buildOn, plane, &X, &Y) || !RA3BuildGrid::cellFlat(i, j, tx))
			continue;
		Coord3D middle;
		RA3BuildGrid::toWorld(30.0f * i + 15.0f, 30.0f * j + 15.0f, tx, middle.x, middle.y);
		middle.z = 0.0f;
		if (RA3BuildGrid::isKept(cell, middle, tx) || RA3BuildGrid::isStoodOn(cell, player))
			continue;
		if (++open > most)
			break;
	}
	return open;
}

Int RA3BuildabilityGrid::terrainCells(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	if (!what || !TheTerrainLogic)
		return 0;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells cells;
	RA3BuildGrid::footprint(what, pos, angle, tx, cells);
	RA3BuildGrid::sortJI(cells);
	Region3D extent;
	mapOfCorners(extent);
	const UnsignedInt buildOn = buildOnOf(what);
	const Bool plane = planeOn();
	static const bool gridLog = getenv("CSE_RA3_BUILDGRID_LOG") && getenv("CSE_RA3_BUILDGRID_LOG")[0] != '0';
	for (const std::pair<Int, Int> &c : cells)
	{
		Int code = 0, X = -1, Y = -1;
		const char *why = "";
		if (!RA3BuildGrid::cornersInside(c.first, c.second, tx, extent))
			code = 1, why = "a corner off the map";
		else if (!RA3BuildGrid::cellFlat(c.first, c.second, tx))
			code = 2, why = "not flat enough";
		else if (RA3BuildGrid::terrain30(c.first, c.second, tx, buildOn, plane, &X, &Y))
			code = 1, why = "a 20-unit cell refuses it";
		if (code == 0)
			continue;
		// (as canPlace: an original replay's player's building stands where the original put it, the log says so)
		if (RA3BuildabilityGrid::s_originalsPlace || gridLog)
			fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f facing %.1f: %s (the ground, 30 -> 20: cell %d,%d %s, 20-unit cell %d,%d)%s\n",
			        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, angle * 180.0f / PI,
			        RA3BuildabilityGrid::s_originalsPlace ? "our rule refuses" : "refused", c.first, c.second, why, X, Y,
			        RA3BuildabilityGrid::s_originalsPlace ? ", the original put it there" : "");
		if (!RA3BuildabilityGrid::s_originalsPlace)
			return code;
	}
	return 0;
}

/// (79ECB0, 7AE580, E1) KindOf 129
Bool RA3BuildabilityGrid::keepsClassifiedWhenDead(const Object *obj)
{
	return obj != nullptr && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(129) && RA3Pathfinder::ra3Rules4Game() &&
	       !switchOld(CSE_LOGIC_ENV("CSE_RA3_KEEP_CLASSIFIED_OLD"));
}

const Object *RA3BuildabilityGrid::footprintBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	if (!what || !footprintBlockOn() || !ThePartitionManager || !TheTerrainLogic)
		return nullptr;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells mine, theirs;
	RA3BuildGrid::footprint(what, pos, angle, tx, mine);	// (by i, then j)
	if (mine.empty())
		return nullptr;
	// (their cells lie within their bounding circles and a cell's corner: those near enough)
	const Real reach = what->getTemplateGeometryInfo().getBoundingCircleRadius() + 150.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, reach, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (!RA3BuildGrid::takesCells(o))
			continue;
		RA3BuildGrid::footprint(o->getTemplate(), *o->getPosition(), o->getOrientation(), tx, theirs);
		for (const std::pair<Int, Int> &cell : theirs)
			if (std::binary_search(mine.begin(), mine.end(), cell))
				return o;
	}
	return nullptr;
}

const Object *RA3BuildabilityGrid::oreBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	if (!what || !oreBlockedOn() || !ThePartitionManager || !TheTerrainLogic)
		return nullptr;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells mine;
	RA3BuildGrid::footprint(what, pos, angle, tx, mine);
	if (mine.empty())
		return nullptr;
	// (the data's BLOCKED areas: the ore nodes' 120 x 105, within 170 of their objects)
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, 400.0f, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (!RA3BuildGrid::blocksCells(o))
			continue;
		const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(o->getTemplate());
		if (!d)
			continue;
		for (const RA3ProjectedBuildabilityInfo::Area &a : d->m_areas)
		{
			if (!RA3BuildGrid::blockedArea(a) || !RA3BuildGrid::areaRefuses(a, what))
				continue;
			const RA3BuildGrid::Span s = RA3BuildGrid::span(o->getPosition()->x, o->getPosition()->y, o->getOrientation(), a.radiusX,
			                                                a.radiusY, tx);
			for (const std::pair<Int, Int> &cell : mine)
				if (RA3BuildGrid::inBlocked(o, a, s, cell.first, cell.second, tx))
					return o;
		}
	}
	return nullptr;
}
//-------------------------------------------------------------------------------------------------
Bool RA3BuildabilityGrid::gridGroundRule()
{
	const bool groundOld = CSE_LOGIC_ENV("CSE_RA3_BUILDGROUND_OLD") && CSE_LOGIC_ENV("CSE_RA3_BUILDGROUND_OLD")[0] == '1';
	return gridRule() && !groundOld;
}

Bool RA3BuildabilityGrid::gridRule()
{
	return TheGlobalData->m_ra3Only && !RA3BuildGrid::oldRule();
}

//-------------------------------------------------------------------------------------------------
Bool RA3BuildabilityGrid::groundFlatEnough(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	const Real ALLOWED = SageBuildSystemSettings::get().m_allowedHeightVariation;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells cells;
	RA3BuildGrid::footprint(what, pos, angle, tx, cells);
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	static const bool gridLog = getenv("CSE_RA3_BUILDGRID_LOG") && getenv("CSE_RA3_BUILDGRID_LOG")[0] != '0';
	for (const std::pair<Int, Int> &c : cells)
	{
		// (its four corners strictly inside the map)
		for (Int k = 0; k < 4; ++k)
		{
			Real x, y;
			RA3BuildGrid::toWorld(30.0f * (c.first + (k & 1)), 30.0f * (c.second + (k >> 1)), tx, x, y);
			if (x <= extent.lo.x || y <= extent.lo.y || x >= extent.hi.x || y >= extent.hi.y)
			{
				if (gridLog)
					fprintf(stderr, "[ra3grid] %s at %.1f %.1f: cell %d,%d not inside the map\n", what->getName().str(), pos.x, pos.y, c.first, c.second);
				return FALSE;
			}
		}
		const Real h = RA3BuildGrid::cellHeight(c.first, c.second, tx);
		for (Int dj = -1; dj <= 1; ++dj)
			for (Int di = -1; di <= 1; ++di)
			{
				if (di == 0 && dj == 0)
					continue;
				const Real n = RA3BuildGrid::cellHeight(c.first + di, c.second + dj, tx);
				if (fabsf(n - h) > ALLOWED)
				{
					if (gridLog)
						fprintf(stderr, "[ra3grid] %s at %.1f %.1f: cell %d,%d (%.2f) and %d,%d (%.2f) differ by more than %.1f\n",
						        what->getName().str(), pos.x, pos.y, c.first, c.second, h, c.first + di, c.second + dj, n, ALLOWED);
					return FALSE;
				}
			}
	}
	return TRUE;
}

Bool RA3BuildabilityGrid::s_originalsPlace = FALSE;
Bool RA3BuildabilityGrid::ownAreaSteps() { return RA3BuildGrid::areaStepsOn(); }
Bool RA3BuildabilityGrid::footprintBlockOn() { return ::footprintBlockOn(); }
void RA3BuildabilityGrid::pathCellsUnder(const std::pair<Int, Int> &cell, std::vector<std::pair<Int, Int> > &out) { RA3BuildGrid::cells20(cell.first, cell.second, RA3BuildGrid::translation(), out); }
Bool RA3BuildabilityGrid::takesCells(const Object *o) { return RA3BuildGrid::takesCells(o); }
void RA3BuildabilityGrid::gridToWorld(Real qx, Real qy, Real tx, Real &x, Real &y) { RA3BuildGrid::toWorld(qx, qy, tx, x, y); }

static const Real RA3_FOUNDATION = 6.0f;
static void tallShapes(const GeometryInfo &g, const Coord3D &pos, Real angle, std::vector<std::pair<GeometryInfo, Coord3D>> &out)
{
	out.clear();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(g);
	if (!shapes || shapes->empty())
	{
		out.push_back(std::make_pair(g, pos));
		return;
	}
	for (int pass = 0; pass < 2 && out.empty(); ++pass)
		for (size_t i = 0; i < shapes->size(); ++i)
			if (pass == 1 || (*shapes)[i].height > RA3_FOUNDATION)
			{
				GeometryInfo one = g;
				Coord3D at;
				RA3GeometryInfo::placeShape(g, i, pos, angle, one, at);
				out.push_back(std::make_pair(one, at));
			}
}

/** CustomSageEngine (Red Alert 3, test4: the original put its Soviet airfield where the bases of the airfield and the refinery next
	* to it overlap, f1935): the place is clear when nothing is in the way as the engine's check says
	* (BuildAssistant::isLocationClearOfObjects), but for buildings whose shapes standing up from the ground do not meet
	* the new building's (the foundations may overlap). CSE_RA3_FOUNDATIONS=0: as the engine's
	* (2026-11-02) The builder (the yard) is in the way as any other building is: it was skipped, so a building could be put
	* down on its own yard (the engine's check skips it only with IGNORE_BUILDER, which the yard does not ask for).
	* CSE_RA3_FOUNDATIONS_YARD_OLD=1: skipped as before */
Bool RA3BuildabilityGrid::clearOfObjects(const ThingTemplate *what, const Coord3D &pos, Real angle, const Object *builder)
{
	const Bool yardOld = CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS_YARD_OLD") && CSE_LOGIC_ENV("CSE_RA3_FOUNDATIONS_YARD_OLD")[0] == '1';
	const GeometryInfo &g = what->getTemplateGeometryInfo();
	std::vector<std::pair<GeometryInfo, Coord3D>> mine, theirs;
	tallShapes(g, pos, angle, mine);
	ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions(&pos, g, angle);
	MemoryPoolObjectHolder hold(iter);
	for (Object *them = iter->first(); them; them = iter->next())
	{
		const char *riftColOld = CSE_LOGIC_ENV("CSE_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() &&
		    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(them, "NOT_IN_WORLD"))
			continue;
		if ((yardOld && them == builder) || TheBuildAssistant->isRemovableForConstruction(them) || them->isKindOf(KINDOF_MINE) ||
		    them->isKindOf(KINDOF_INERT))
			continue;
		const Relationship rel = builder ? builder->getRelationship(them) : NEUTRAL;
		const Bool ownOverlap = RA3BuildAssistant::ownOverlapOn();
		if (!ownOverlap && rel == ALLIES && (them->testStatus(OBJECT_STATUS_IS_USING_ABILITY) || (them->getAI() && them->getAI()->isBusy())))
			return FALSE;
		if (them->isKindOf(KINDOF_IMMOBILE))
		{
			// (0x004F6940, E1 + E2): grid-registered structures are checked on the 30x30 placement grid by footprintBlockedBy;
			// adjacent 1x1 cell centers (30 * 0.70710677f -> dist^2 = 899.99997f < (15+15)^2 = 900.0f) must not false-collide here.
			if ((RA3BuildabilityGrid::footprintExitGridOn() || (RA3WallPiece::wallBuilderConnectOn() && RA3WallPiece::of(them))) &&
			    RA3BuildabilityGrid::footprintBlockOn() && RA3BuildGrid::takesCells(them))
				continue;
			tallShapes(them->getGeometryInfo(), *them->getPosition(), them->getOrientation(), theirs);
			for (const auto &a : mine)
				for (const auto &b : theirs)
					if (ThePartitionManager->geomCollidesWithGeom(&a.second, a.first, angle, &b.second, b.first, them->getOrientation()))
						return FALSE;
			continue;
		}
		if (ownOverlap ? RA3BuildAssistant::isUnitInTheWay(them, rel) : (them->isDisabled() || rel == ENEMIES))
			return FALSE;
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// the objects made since the last updates that may stand on water, by the frame of their first look
//-------------------------------------------------------------------------------------------------
static std::vector<std::pair<ObjectID, UnsignedInt> > &createdOnes()
{
	static std::vector<std::pair<ObjectID, UnsignedInt> > ones;
	return ones;
}

void RA3BuildabilityGrid::created(const Object *obj)
{
	if (waterSettleOn())
	{
		if (RA3StructureUnpackUpdate::dataOf(obj->getTemplate()) != nullptr)
			createdOnes().push_back(std::make_pair(obj->getID(), TheGameLogic->getFrame()));
		return;
	}
	const RA3ProjectedBuildabilityInfo *d = RA3ProjectedBuildabilityInfo::of(obj->getTemplate());
	const UnsignedInt water = RA3ProjectedBuildabilityInfo::BUILD_ON_WATER | RA3ProjectedBuildabilityInfo::BUILD_ON_DEEP_WATER;
	if (d != nullptr && (d->m_buildOn & water) != 0 && TheGlobalData->m_ra3Only)
		createdOnes().push_back(std::make_pair(obj->getID(), TheGameLogic->getFrame() + 1));
}

void RA3BuildabilityGrid::settleCreated(UnsignedInt now)
{
	std::vector<std::pair<ObjectID, UnsignedInt> > &ones = createdOnes();
	if (ones.empty())
		return;
	std::vector<std::pair<ObjectID, UnsignedInt> > due;
	due.swap(ones);
	for (const std::pair<ObjectID, UnsignedInt> &one : due)
	{
		Object *obj = TheGameLogic->findObjectByID(one.first);
		if (obj == nullptr || obj->isDestroyed())
			continue;
		if (one.second > now || (!waterSettleOn() && obj->isDisabled()))	// (a disabled one: when it no longer is)
			ones.push_back(one);
		else
			settleOnWater(obj);
	}
}

void RA3BuildabilityGrid::resetCreated()
{
	createdOnes().clear();
}

Bool RA3BuildabilityGrid::isUnsettled(const Object *obj)
{
	for (const std::pair<ObjectID, UnsignedInt> &one : createdOnes())
		if (one.first == obj->getID())
			return TRUE;
	return FALSE;
}

void RA3BuildabilityGrid::setUnsettled(const Object *obj, Bool unsettled)
{
	std::vector<std::pair<ObjectID, UnsignedInt> > &ones = createdOnes();
	for (size_t i = ones.size(); i-- > 0; )
		if (ones[i].first == obj->getID())
			ones.erase(ones.begin() + i);
	if (unsettled)
		ones.push_back(std::make_pair(obj->getID(), TheGameLogic->getFrame() + 1));
}
