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

#include "PreRTS.h"

#include "GameLogic/Module/RA3Buildability.h"
#include "GameLogic/Module/RA3StructurePlacementBehavior.h"
#include "GameLogic/Module/RA3ConstructionQueue.h"
#include "GameLogic/Module/RA3WallPiece.h"
#include "GameLogic/Module/RA3StructureUnpackUpdate.h"
#include "GameClient/InGameUI.h"
#include "Common/LogicSwitch.h"
#include "Common/AudioEventRTS.h"
#include "Common/BuildAssistant.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3OriginalReplay.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/SageEnums.h"	// (rules 4, E134: KindOf ACTIVATE_AFTER_UNPACK in the current game's table)
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/FXList.h"
#include "GameClient/RA3VisualSettings6.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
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
#include "GameLogic/Module/SpecialPowerModule.h"	// (rules 4, E248 12-13, BUILT_POWER_CHARGE: ra3ChargeOnBuilt)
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
#include "WWMath/DetMath.h"	// OpenCNC (M1): the logic's transcendental functions

void RA3BuildabilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "PlacementType", INI::parseAsciiString, nullptr, offsetof(RA3BuildabilityModuleData, m_placementType) },
		{ "QueueType", INI::parseAsciiString, nullptr, offsetof(RA3BuildabilityModuleData, m_queueType) },
		{ "Area", RA3BuildabilityModuleData::parseArea, nullptr, offsetof(RA3BuildabilityModuleData, m_areas) },
		{ "BuildOn", RA3BuildabilityModuleData::parseBuildOn, nullptr, offsetof(RA3BuildabilityModuleData, m_buildOn) },
		{ "RA3PlacementShape", RA3BuildabilityModuleData::parseRestrictedArea, nullptr, offsetof(RA3BuildabilityModuleData, m_placementShape) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// Area = <radius x> <radius y> [HEIGHT <variation>] <placement types...> [EXCEPT | ONLY <objects...>]
void RA3BuildabilityModuleData::parseArea(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Area> *areas = static_cast<std::vector<Area> *>(store);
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
	areas->push_back(a);
}

/// BuildOn = LAND WATER DEEP_WATER (NOWHERE: none of them)
void RA3BuildabilityModuleData::parseBuildOn(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	UnsignedInt on = 0;
	for (const char *token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "LAND") == 0)
			on |= BUILD_ON_LAND;
		else if (stricmp(token, "WATER") == 0)
			on |= BUILD_ON_WATER;
		else if (stricmp(token, "DEEP_WATER") == 0)
			on |= BUILD_ON_DEEP_WATER;
		else if (stricmp(token, "NOWHERE") != 0)
			throw INI_INVALID_DATA;
	}
	*static_cast<UnsignedInt *>(store) = on;
}

/// (rules 4, base package 1 / M-43) RA3RestrictedArea = <BOX | CYLINDER | SPHERE> <major> <minor> <height> <x> <y> <z>
void RA3BuildabilityModuleData::parseRestrictedArea(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	RestrictedArea *a = static_cast<RestrictedArea *>(store);
	const char *type = ini->getNextToken();
	a->shape = stricmp(type, "BOX") == 0 ? 3 : stricmp(type, "CYLINDER") == 0 ? 2 : 1;
	a->major = INI::scanReal(ini->getNextToken());
	a->minor = INI::scanReal(ini->getNextToken());
	a->height = INI::scanReal(ini->getNextToken());
	a->x = INI::scanReal(ini->getNextToken());
	a->y = INI::scanReal(ini->getNextToken());
	a->z = INI::scanReal(ini->getNextToken());
}

RA3Buildability::RA3Buildability( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	// (R7.8 (2)) one that may stand on water looks, once it is put down, whether it is on water
	const UnsignedInt water = RA3BuildabilityModuleData::BUILD_ON_WATER | RA3BuildabilityModuleData::BUILD_ON_DEEP_WATER;
	setWakeFrame(getObject(), TheGlobalData->m_ra3Only && (getRA3BuildabilityModuleData()->m_buildOn & water)
	                                ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

UpdateSleepTime RA3Buildability::update()
{
	settleOnWater(getObject());
	return UPDATE_SLEEP_FOREVER;
}

UnsignedInt RA3Buildability::buildOnOf(const ThingTemplate *t)
{
	const RA3BuildabilityModuleData *d = dataOf(t);
	return d ? d->m_buildOn : RA3BuildabilityModuleData::BUILD_ON_LAND;
}

Bool RA3Buildability::settleOnWater(Object *obj)
{
	if (!obj || !TheTerrainLogic)
		return FALSE;
	Coord3D pos = *obj->getPosition();
	Real waterZ = 0;
	if (!TheTerrainLogic->isUnderwater(pos.x, pos.y, &waterZ) || waterZ <= TheTerrainLogic->getGroundHeight(pos.x, pos.y))
		return FALSE;
	if (pos.z != waterZ)
	{
		pos.z = waterZ;
		obj->setPosition(&pos);
	}
	obj->setModelConditionState(MODELCONDITION_OVER_WATER);
	RA3WeaponStatuses::set(obj, "OVER_WATER", TRUE);
	return TRUE;
}

RA3Buildability::~RA3Buildability()
{
}

const RA3BuildabilityModuleData *RA3Buildability::dataOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3Buildability") == 0)
			return static_cast<const RA3BuildabilityModuleData *>(mi.getNthData(i));
	return nullptr;
}

Bool RA3Buildability::allows(const ThingTemplate *what, const AsciiString &placementType, const Coord3D &pos) const
{
	const Object *me = getObject();
	// (in its own frame: an oblong area lies along the building)
	const Real dx = pos.x - me->getPosition()->x, dy = pos.y - me->getPosition()->y;
	const Real c = DETMATH_cosf(-me->getOrientation()), s = DETMATH_sinf(-me->getOrientation());
	const Real lx = dx * c - dy * s, ly = dx * s + dy * c;
	// (test8) the area is a rectangle along the building (half its sides Radius, RadiusY), not an ellipse: the original
	// draws it so while a building is put down (dashed straight edges, parallel to the building's sides) and let the
	// player put a power plant 297.3 from a war factory's centre (radius 240) -- in its corner, 216.6 and 203.6 along
	// the factory's sides. The original lays a grid of 30 over it when a building is put down (which cells must be
	// inside: IDA round 12); here its centre must be. GGC_RA3_BUILDAREA_OLD=1: the ellipse, as before
	const bool areaOld = GGC_LOGIC_ENV("GGC_RA3_BUILDAREA_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDAREA_OLD")[0] == '1';
	for (const RA3BuildabilityModuleData::Area &a : getRA3BuildabilityModuleData()->m_areas)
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
// round's sample sites the original refuses would pass. GGC_RA3_BUILDGRID_OLD=1: the centre in the rectangle, as
// before; GGC_RA3_BUILDGRID_LOG=1: each check's cells
namespace RA3BuildGrid
{
static const Real SQRT_HALF = 0.70710677f;   // (float) cos 45 = (float) sin 45, as the original's
static const Real INV_CELL = 1.0f / 30.0f;
static const Real EDGE = 0.51f;

/// the grid's x translation: the map's height (its playable area, TerrainLogic::getExtent) times sin 45
Real translation()
{
	Region3D e;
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

/// a box (half sides rx along its x, ry along its y) at x, y facing heading: the cells it takes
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

void addShape(GeometryType type, Real major, Real minor, const Coord3D &at, Real angle, Real tx, Cells &out)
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
	for (Int j = s.jlo; j < s.jhi; ++j)
		for (Int i = s.ilo; i < s.ihi; ++i)
		{
			const Real dx = 30.0f * i + 15.0f - qx, dy = 30.0f * j + 15.0f - qy;
			if (dx * dx + dy * dy <= major * major)
				out.push_back(std::make_pair(i, j));
		}
}

/// OpenCNC (rules 4, terrain package R40C-5 / M-42; IDA round 40 4F6940 / 98C300 / 4F6490, E1) Geometry's PlacementShape is a
/// building's footprint in place of all its Shapes (the placement's areas and ground, the StructurePlacementBehavior and BLOCKED
/// areas, the cells a building put down keeps, the grid): rules 4, GGC_RA3_PLACESHAPE_OLD not 1. Collision, the pathfinder's
/// classification and the object overlap test keep the Shapes
Bool placeShapeOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_PLACESHAPE_OLD");
	return !(v && v[0] == '1');
}
/// the cells a building's footprint takes: each of its shapes
void footprint(const ThingTemplate *what, const Coord3D &pos, Real angle, Real tx, Cells &out)
{
	out.clear();
	const GeometryInfo &g = what->getTemplateGeometryInfo();
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
	// (rules 4, R40C-5) its PlacementShape, its Offset turned with it, alone
	const RA3BuildabilityModuleData *pd = placeShapeOn() ? RA3Buildability::dataOf(what) : nullptr;
	if (pd && pd->m_placementShape.shape != 0)
	{
		const RA3BuildabilityModuleData::RestrictedArea &a = pd->m_placementShape;
		const Real cs = DETMATH_cosf(angle), sn = DETMATH_sinf(angle);
		Coord3D at = pos;
		at.x += a.x * cs - a.y * sn;
		at.y += a.x * sn + a.y * cs;
		addShape(a.shape == 3 ? GEOMETRY_BOX : a.shape == 2 ? GEOMETRY_CYLINDER : GEOMETRY_SPHERE, a.major, a.minor, at, angle, tx, out);
	}
	else if (!shapes || shapes->empty())
		addShape(g.getGeomType(), g.getMajorRadius(), g.getMinorRadius(), pos, angle, tx, out);
	else
		for (size_t i = 0; i < shapes->size(); ++i)
		{
			GeometryInfo one = g;
			Coord3D at;
			g.getRA3Shape(i, pos, angle, one, at);
			addShape(one.getGeomType(), one.getMajorRadius(), one.getMinorRadius(), at, angle, tx, out);
		}
	// (2026-11-02) a footprint smaller than a cell can miss every cell's centre (a wall piece, 30 apart along a line
	// that is not along the grid: every other one had no cell and could not be put down, walls had half their pieces):
	// it takes the cell its centre is in. The original's answer for such a footprint is not known (round 12 had no
	// sample with one). GGC_RA3_BUILDCELL_OLD=1: no cells, as before
	const bool cellOld = GGC_LOGIC_ENV("GGC_RA3_BUILDCELL_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDCELL_OLD")[0] == '1';
	if (out.empty() && !cellOld)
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
	if (q->left == 0 || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;   // (Red Alert 3: a building gives no room to build until it has unpacked)
	// (2026-11-02) the module by its name key first, the template's data only for those that have it: dataOf compares
	// every module's name as text, and this runs for each of the player's objects at each place the computer tries
	// (its placement took up to 32 ms a frame late in a 12-AI game). The same answer
	static const NameKeyType key = NAMEKEY("RA3Buildability");
	if (!obj->findUpdateModule(key))
		return;
	const RA3BuildabilityModuleData *d = RA3Buildability::dataOf(obj->getTemplate());
	if (!d)
		return;
	for (const RA3BuildabilityModuleData::Area &a : d->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0 || !RA3Buildability::areaTakes(a, q->what, q->type))
			continue;
		const Span s = span(obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(), a.radiusX, a.radiusY, q->tx);
		static const bool gridLog = getenv("GGC_RA3_BUILDGRID_LOG") && getenv("GGC_RA3_BUILDGRID_LOG")[0] == '2';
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

/// (2026-11-02, RA3Buildability::Search) the areas that take a building: their cells' span, their height limit, their
/// building's height
struct AreaOf
{
	Span s;
	Real heightVariation;
	Real z;
};
struct Gathered
{
	Int depth = 0;			///< (Search objects alive)
	Bool valid = FALSE;
	const Player *player = nullptr;
	const ThingTemplate *what = nullptr;
	std::string type;		///< (not an AsciiString: this outlives the engine's memory pools)
	Real tx = 0.0f;
	std::vector<AreaOf> areas;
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
/// as coverCells takes an object's areas
void gatherAreas(Object *obj, void *userData)
{
	GatherQuery *q = static_cast<GatherQuery *>(userData);
	if (obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	static const NameKeyType key = NAMEKEY("RA3Buildability");
	if (!obj->findUpdateModule(key))
		return;
	const RA3BuildabilityModuleData *d = RA3Buildability::dataOf(obj->getTemplate());
	if (!d)
		return;
	for (const RA3BuildabilityModuleData::Area &a : d->m_areas)
	{
		if (a.radiusX <= 0 || a.radiusY <= 0 || !RA3Buildability::areaTakes(a, q->what, *q->type))
			continue;
		AreaOf one;
		one.s = span(obj->getPosition()->x, obj->getPosition()->y, obj->getOrientation(), a.radiusX, a.radiusY, q->tx);
		one.heightVariation = a.heightVariation;
		one.z = obj->getPosition()->z;
		q->out->push_back(one);
	}
}

/// how many of the cells no area of the player's takes for that building
Int uncovered(const ThingTemplate *what, const AsciiString &type, const Cells &cells, const Player *player, Real tx)
{
	// (in a Search: from the areas gathered once; a cell is taken when any area takes it, as below)
	static const bool gridLog2 = getenv("GGC_RA3_BUILDGRID_LOG") && getenv("GGC_RA3_BUILDGRID_LOG")[0] == '2';
	Gathered &g = gathered();
	if (g.depth > 0 && !gridLog2 && !cells.empty())
	{
		if (!g.valid || g.player != player || g.what != what || g.tx != tx || g.type != type.str())
		{
			g.areas.clear();
			g.player = player;
			g.what = what;
			g.tx = tx;
			g.type = type.str();
			GatherQuery gq = {what, &type, tx, &g.areas};
			player->iterateObjects(gatherAreas, &gq);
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
		player->iterateObjects(coverCells, &q);
	return q.left;
}

Bool oldRule()
{
	const bool gridOld = GGC_LOGIC_ENV("GGC_RA3_BUILDGRID_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDGRID_OLD")[0] == '1';
	const bool areaOld = GGC_LOGIC_ENV("GGC_RA3_BUILDAREA_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDAREA_OLD")[0] == '1';
	return gridOld || areaOld;
}
// --- OpenCNC (rules 4, the terrain package; claude_docs/terrain_1128.md; IDA round 40 C: claude_docs/r40_result_C.md and its second part) ---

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
			if ((di != 0 || dj != 0) && fabsf(cellHeight(i + di, j + dj, tx) - h) > 3.0f)
				return FALSE;
	return TRUE;
}

/// (R40C-2; 4DD250, E1: gs27.c, replayed line by line in claude_docs/r40_C_tools/fill4dd250.py; this code gives the same as it
/// for every cell 0..259 x 0..259 of map_mp_2_feasel1's grid: diag/e63/ut) the original's polygon fill on the 20-unit lattice:
/// the repeated points dropped; from the highest point (y least, then x least) the left edge backwards and the right edge
/// forwards, their x in 1/256 from half a row on; each row's X from the left edge rounded to the right edge rounded (both
/// in); the last row as the edges go on (mostly empty). The guards (8) only stop what the points 4E08F0 hands it never make
void fill4DD250(Int *a1, Int *a2, Int n, Cells &out)
{
	Int v7 = 1;
	for (Int k = 1; k < n; ++k)
		if (a1[k] != a1[v7 - 1] || a2[k] != a2[v7 - 1])
		{
			a1[v7] = a1[k];
			a2[v7] = a2[k];
			++v7;
		}
	Int v13 = v7;
	while (v13 > 2 && a1[0] == a1[v13 - 1] && a2[0] == a2[v13 - 1])
		--v13;
	if (v13 < 3)
		return;
	Int v15 = 0, v49 = 0;
	for (Int k = 1; k < v13; ++k)
	{
		if (a2[k] < a2[v15] || (a2[k] == a2[v15] && a1[k] < a1[v15]))
			v15 = k;
		if (a2[k] > v49)
			v49 = a2[k];
	}
	Int v48 = a2[v15];
	if (v48 == v49)
		return;
	auto prev = [v13](Int k) { return k != 0 ? k - 1 : v13 - 1; };
	auto next = [v13](Int k) { return k + 1 != v13 ? k + 1 : 0; };
	const Int v23 = prev(v15), v24 = a1[v15];
	Int v54 = a2[v23] - v48, v53 = 0, v52 = 0;
	Bool left = FALSE, right = FALSE;
	if (v54 > 0)
	{
		v53 = ((a1[v23] - v24) * 256) / v54;
		v52 = v53 / 2 + v24 * 256;
		left = TRUE;
	}
	Int v55 = v23;
	for (Int guard = 0; a2[v15] == a2[next(v15)] && guard < 8; ++guard)
		v15 = next(v15);
	const Int v27 = a2[next(v15)] - a2[v15], v28 = a1[v15];
	Int v58 = v27, v57 = 0, v56 = 0;
	if (v27 > 0)
	{
		v57 = ((a1[next(v15)] - v28) * 256) / v27;
		v56 = v57 / 2 + v28 * 256;
		right = TRUE;
	}
	Int v30 = next(v15);
	if (!left || !right)
		return;
	while (v48 <= v49)
	{
		const Int lx = (v52 + 128) / 256, rx = (v56 + 128) / 256;
		for (Int x = lx; x <= rx; ++x)
			out.push_back(std::make_pair(x, v48));
		v52 += v53;
		++v48;
		if (--v54 == 0)
			for (Int guard = 0; guard < 8; ++guard)
			{
				const Int v40 = prev(v55), v42 = a2[v40] - a2[v55];
				if (v42 < 0)
					break;
				const Int v44 = a1[v55];
				v54 = v42;
				if (v42 > 0)
				{
					v53 = ((a1[v40] - v44) * 256) / v42;
					v52 = v53 / 2 + v44 * 256;
				}
				v55 = prev(v55);
				if (v42 != 0)
					break;
			}
		v56 += v57;
		if (--v58 == 0)
			for (Int guard = 0; guard < 8; ++guard)
			{
				const Int v46 = a2[next(v30)] - a2[v30];
				if (v46 < 0)
					break;
				const Int v47 = a1[v30];
				v58 = v46;
				if (v46 > 0)
				{
					v57 = ((a1[next(v30)] - v47) * 256) / v46;
					v56 = v57 / 2 + v47 * 256;
				}
				v30 = next(v30);
				if (v46 != 0)
					break;
			}
	}
}

/// (R40C-2; 4E08F0, E1: ter40.c) the 20-unit cells a cell (i, j) of 30 asks about: its corners P1, P2, P3, P0 on the map by
/// the grid's matrix (x = S v + S u - S tx, y = S v - S u + S tx, the floats in that order: toWorld's matrix; STAND-IN, the
/// original's this[46] / this[47] not read, R40C-20), each to the 20-unit lattice ((int)(c * 0.05 + 0.5)), filled by 4DD250
void cells20(Int i, Int j, Real tx, Cells &out)
{
	out.clear();
	const Real m46 = -(SQRT_HALF * tx), m47 = SQRT_HALF * tx;
	const Real u = (Real)(30 * i), v = (Real)(30 * j), u1 = u + 30.0f, v1 = v + 30.0f;
	const Real a[4] = {u1, u1, u, u}, b[4] = {v, v1, v1, v};
	Int xs[4], ys[4];
	for (Int k = 0; k < 4; ++k)
	{
		const Real sb = SQRT_HALF * b[k], sa = SQRT_HALF * a[k];
		const Real x = (sb + sa) + m46, y = (sb + -sa) + m47;
		xs[k] = (Int)(x * 0.05f + 0.5f);
		ys[k] = (Int)(y * 0.05f + 0.5f);
	}
	fill4DD250(xs, ys, 4, out);
}

/// (R40C-3 / R40C-4; 4D9550's ground part, E1) whether a 20-unit cell (of the ground: 4E08F0 asks for layer 1) refuses a
/// building that may stand where buildOn says: the map's buildability plane at (20X, 20Y) (plane: GGC_RA3_BUILD_PLANE_OLD not
/// 1), the cell's bit 0x40000 (never set in our cells: R31-1), its type 0 / 3 / 9 without land, 1 without water, 7 without
/// deep water, 2 always; the other types go on to the objects' part (ours: the object overlap test, STAND-IN). A cell off the
/// pathfinder's cells: not looked at
Bool cell20Refuses(const Pathfinder *pf, Int X, Int Y, UnsignedInt buildOn, Bool plane)
{
	const Pathfinder::RA3Cell *c = pf->ra3Cell(X, Y);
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
			return (buildOn & RA3BuildabilityModuleData::BUILD_ON_LAND) == 0;
		case 1:
			return (buildOn & RA3BuildabilityModuleData::BUILD_ON_WATER) == 0;
		case 7:
			return (buildOn & RA3BuildabilityModuleData::BUILD_ON_DEEP_WATER) == 0;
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
	const Pathfinder *pf = TheAI ? TheAI->pathfinder() : nullptr;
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

/// (R40C-17; 4F6490 / 4F6880 / 7EF570, E1 + E2; Route 1 Batch R1-3 GGC_RA3_WATER_STRUCT_OBSTACLE_OLD) an object that keeps its footprint's
/// cells from the next building: a live structure (STRUCTURE, not CLEARED_BY_BUILD), from its creation (under construction too), passing
/// 0x4F6490's water depth check against WadeWaterDepth / DeepWaterDepth and KindOf 264/265 when underwater.
Bool takesCells(const Object *o)
{
	const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
	    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD"))
		return FALSE;
	// (rules 4, E88 11-29, R41C-4; 79ECB0, E1) a dead one of KEEP_CLASSIFIED_WHEN_DEAD (129) too, until it is deleted
	if (!((!o->isEffectivelyDead() || RA3Buildability::keepsClassifiedWhenDead(o)) && o->isKindOf(KINDOF_STRUCTURE) &&
	      !o->isKindOf(KINDOF_CLEARED_BY_BUILD)))
		return FALSE;
	if (Pathfinder::ra3WaterStructObstacleOn() && TheTerrainLogic != nullptr)
	{
		const Coord3D *pos = o->getPosition();
		Real waterZ = 0.0f, terrainZ = 0.0f;
		if (pos != nullptr && TheTerrainLogic->isUnderwater(pos->x, pos->y, &waterZ, &terrainZ))
		{
			const Pathfinder *pf = TheAI ? TheAI->pathfinder() : nullptr;
			const Real wadeDepth = pf ? pf->ra3WadeWaterDepth() : 0.0f;
			const Real deepDepth = pf ? pf->ra3DeepWaterDepth() : 35.0f;
			const ThingTemplate *t = o->getTemplate();
			const Real depth = waterZ - terrainZ;
			if ((depth > deepDepth && (t == nullptr || !t->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_CAN_BUILD_ON_DEEP_WATER))) ||
			    (depth > wadeDepth && (t == nullptr || !t->hasRA3KindOfExtra(ThingTemplate::RA3_KIND_CAN_BUILD_ON_WATER))))
				return FALSE;
		}
	}
	return TRUE;
}

/// (R40C-6; 4DFF50 through 4E7480, E1 + E2) a BLOCKED area's filter refuses that building: those its EXCEPT list names (or
/// their equivalents: 4DFF50's ExcludeThing), those its ONLY list does not; no list: none
Bool areaRefuses(const RA3BuildabilityModuleData::Area &a, const ThingTemplate *what)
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
Bool blockedArea(const RA3BuildabilityModuleData::Area &a)
{
	if (a.radiusX <= 0 || a.radiusY <= 0)
		return FALSE;
	for (const AsciiString &t : a.types)
		if (t.compareNoCase("BLOCKED") == 0)
			return TRUE;
	return FALSE;
}

/// (R40C-6; 4F6490 / 7EF540, E1) an object whose BLOCKED areas are on the grid: a live structure, not CLEARED_BY_BUILD, not
/// under construction (one with a StructureUnpackUpdate from its unpack's end, 4F6490: the ore nodes have one, UnpackTime 0;
/// one loaded from the map without it at its creation, 7EF540). STAND-IN: LOADED_FROM_MAP not looked at (set since E207 12-08,
/// 9-6: GameLogic's ra3LoadedFromMap; the original's way for a map building, 4F6490, is E0: R48C-20, round 49; only the ore nodes
/// have such an area); its cells worked out when asked (the original's at its registration: the same ground unless a
/// building flattened it since)
/// (E249 12-13, the third cycle's group 2 no. 20 L9: R50-12 = r50_result_D R50D-4, E2 + E1: a building with a StructureUnpackUpdate
/// registers its BLOCKED areas at its unpack's finish, 6F71C0 -> 4F6880, whatever 134, STRUCTURE or CLEARED_BY_BUILD; 4F6490, 134 only,
/// is for one without; the data's only BLOCKED area BaseOreNode's, a STRUCTURE with one, not CLEARED_BY_BUILD, E2) LOADED_FROM_MAP not
/// looked at: the original's, no longer a STAND-IN (the comment only)
Bool blocksCells(const Object *o)
{
	return !o->isEffectivelyDead() && o->isKindOf(KINDOF_STRUCTURE) && !o->isKindOf(KINDOF_CLEARED_BY_BUILD) &&
	       !o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);
}

/// (R40C-6; 4EFCC0, E1) whether the cell (i, j) is one of that object's BLOCKED area's: the box along the object's axes
/// (span: 4EB070's box), less the cells whose centre's height is further from the object's than the area's
/// AllowedBuildabilityHeightVariation (50)
Bool inBlocked(const Object *o, const RA3BuildabilityModuleData::Area &a, const Span &s, Int i, Int j, Real tx)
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
	static const NameKeyType key = NAMEKEY("RA3Buildability");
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
		const RA3BuildabilityModuleData *d =
		    areas && blocksCells(o) && o->findUpdateModule(key) ? RA3Buildability::dataOf(o->getTemplate()) : nullptr;
		if (!d)
			continue;
		for (const RA3BuildabilityModuleData::Area &a : d->m_areas)
		{
			if (!blockedArea(a) || !areaRefuses(a, what))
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

RA3Buildability::Search::Search()
{
	RA3BuildGrid::Gathered &g = RA3BuildGrid::gathered();
	if (g.depth++ == 0)
		g.valid = FALSE;
}

RA3Buildability::Search::~Search()
{
	RA3BuildGrid::Gathered &g = RA3BuildGrid::gathered();
	if (--g.depth == 0)
	{
		g.valid = FALSE;
		g.areas.clear();
	}
}

Bool RA3Buildability::areaTakes(const RA3BuildabilityModuleData::Area &a, const ThingTemplate *what, const AsciiString &placementType)
{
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
	static const NameKeyType key = NAMEKEY("RA3Buildability");
	const RA3Buildability *b = static_cast<const RA3Buildability *>(obj->findUpdateModule(key));
	if (b && b->allows(q->what, q->type, q->pos))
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
	static const NameKeyType key = NAMEKEY("RA3Buildability");
	const RA3Buildability *b = static_cast<const RA3Buildability *>(obj->findUpdateModule(key));
	if (!b)
		return;
	const RA3BuildabilityModuleData *d = RA3Buildability::dataOf(obj->getTemplate());
	if (!d)
		return;
	const Real dx = q->pos->x - obj->getPosition()->x, dy = q->pos->y - obj->getPosition()->y;
	const Real c = cosf(-obj->getOrientation()), sn = sinf(-obj->getOrientation());
	const Real lx = dx * c - dy * sn, ly = dx * sn + dy * c;
	for (const RA3BuildabilityModuleData::Area &a : d->m_areas)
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

Bool RA3Buildability::canPlace(const ThingTemplate *what, const Coord3D &pos, const Player *player, Real angle)
{
	const RA3BuildabilityModuleData *d = dataOf(what);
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
		q.ok = cellCount > 0 && missing == 0;
		static const bool gridLog = getenv("GGC_RA3_BUILDGRID_LOG") && getenv("GGC_RA3_BUILDGRID_LOG")[0] != '0';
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

Bool RA3Buildability::coversCell(const ThingTemplate *what, const Coord3D &pos, const Player *player)
{
	const RA3BuildabilityModuleData *d = dataOf(what);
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
Real RA3Buildability::gridTranslation()
{
	return RA3BuildGrid::translation();
}

//-------------------------------------------------------------------------------------------------
void RA3Buildability::snapToGrid(Coord3D &pos, Real &angle)
{
	const bool snapOld = GGC_LOGIC_ENV("GGC_RA3_BUILDSNAP_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDSNAP_OLD")[0] == '1';
	if (RA3BuildGrid::oldRule() || snapOld)
		return;
	const Real tx = RA3BuildGrid::translation();
	Real qx, qy;
	RA3BuildGrid::toGrid(pos.x, pos.y, tx, qx, qy);
	qx = floorf(qx / 30.0f + 0.5f) * 30.0f;
	qy = floorf(qy / 30.0f + 0.5f) * 30.0f;
	RA3BuildGrid::toWorld(qx, qy, tx, pos.x, pos.y);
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
/** OpenCNC (rules 4, base package 1 / M-43; claude_docs/base1_1123.md) StructurePlacementBehavior: the original's
	* StructureUnpackUpdate (4F6490, E2 capstone: at 4F6771 it calls 6E5950 Object_findStructurePlacementBehavior and hands the
	* module's RestrictedAreaShape, its +0x10, 40 bytes, at the object's place and angle to 4EB070 / 4EFB80, the calls it makes
	* just before for the object's own shapes) puts the area into the placement grid as it puts the building's footprint.
	* Ours: a building is kept out where a cell of its footprint (RA3BuildGrid::footprint) is one of such an area's cells (its
	* shape at the object's place and angle, rasterised as a footprint's shape: addShape) of a live object. STAND-IN
	* (4EB070 / 4EFB80 not exported: round 39): that those cells keep any building out (every player's), that the area counts
	* from the object's creation (not from a step of its unpacking), that the new building's own area is not looked at; the
	* area's height not looked at; objects further than 400 from the place not looked at (the data's areas reach 144 from
	* their object). GGC_RA3_REFINERY_ZONE_OLD=1: no area, as before */
/// OpenCNC (Allied Playtest-17 #2, GGC_RA3_FOOTPRINT_EXIT_GRID_OLD: 0x004D9430 / 0x004F6940 / 0x004F6490 / 0x004E0720, E1 + E2)
Bool RA3Buildability::footprintExitGridOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_EXIT_GRID_OLD");
	return !(v && v[0] == '1');
}

/// (0x004D9430 StructureUnpackU_Math, E1 + E2): QueueProductionExitUpdate's exit box in world space:
/// center = pos + rot(angle, create + 0.5 * (rally - create)), MajorRadius = |rally - create|, MinorRadius = 15.0f, Height = 15.0f.
static Bool ra3ExitBoxOf(const ThingTemplate *what, const Coord3D &pos, Real angle, Coord3D &outAt, Real &outMajor, Real &outMinor)
{
	if (!what || !RA3Buildability::footprintExitGridOn())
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

const Object *RA3Buildability::restrictedBy(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	const bool zoneOld = GGC_LOGIC_ENV("GGC_RA3_REFINERY_ZONE_OLD") && GGC_LOGIC_ENV("GGC_RA3_REFINERY_ZONE_OLD")[0] == '1';
	if (zoneOld || !what || !Pathfinder::ra3Rules4Game() || RA3BuildGrid::oldRule() || !ThePartitionManager)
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
		if (o->isEffectivelyDead())
			continue;
		const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD"))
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
/** OpenCNC (rules 4, base package 1, BASE1-5) restrictedBy's test for the one placement grid cell at pos (the interface's grid shows
	* such a cell as one the player may not build on: what is shown is what whyNotHere refuses); reads only */
const Object *RA3Buildability::restrictedCellAt(const Coord3D &pos)
{
	const bool zoneOld = GGC_LOGIC_ENV("GGC_RA3_REFINERY_ZONE_OLD") && GGC_LOGIC_ENV("GGC_RA3_REFINERY_ZONE_OLD")[0] == '1';
	if (zoneOld || !Pathfinder::ra3Rules4Game() || RA3BuildGrid::oldRule() || !ThePartitionManager)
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
		if (o->isEffectivelyDead())
			continue;
		const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD"))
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
// OpenCNC (rules 4, the terrain package; claude_docs/terrain_1128.md; IDA round 40 C: claude_docs/r40_result_C.md and its second part)
namespace
{
const Real DISPLAY_RADIUS = 90.0f;	// (BuildSystemSettings' BuildabilityDisplayRadius; its BuildabilityDisplayShape: CYLINDER)

Bool switchOld(const char *v)
{
	return v && v[0] == '1';
}

/// (R40C-6) the ore nodes' BLOCKED areas keep out the buildings their filters refuse (rules 4, the grid rule;
/// GGC_RA3_ORE_BLOCKED_OLD=1: not, as before)
Bool oreBlockedOn()
{
	return Pathfinder::ra3Rules4Game() && RA3Buildability::gridRule() && !switchOld(GGC_LOGIC_ENV("GGC_RA3_ORE_BLOCKED_OLD"));
}

/// (R40C-17) the structures' footprint cells keep the next building out (rules 4, the grid rule; GGC_RA3_FOOTPRINT_BLOCK_OLD=1:
/// not, as before)
Bool footprintBlockOn()
{
	return Pathfinder::ra3Rules4Game() && RA3Buildability::gridRule() && !switchOld(GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_BLOCK_OLD"));
}

/// (R40C-3) the 30 -> 20 step reads the map's buildability plane (GGC_RA3_BUILD_PLANE_OLD=1: not)
Bool planeOn()
{
	return !switchOld(GGC_LOGIC_ENV("GGC_RA3_BUILD_PLANE_OLD"));
}

/// while whyNotHere judges an original replay's player's building (the original put it there): the 30 -> 20 ground rule's
/// refusal goes to the log and it stands, as canPlace's
// RA3Buildability::s_originalsPlace moved to RA3Buildability::RA3Buildability::s_originalsPlace
} // namespace

Bool RA3Buildability::cell20On()
{
	return Pathfinder::ra3Rules4Game() && gridGroundRule() && !switchOld(GGC_LOGIC_ENV("GGC_RA3_BUILD_CELL20_OLD"));
}

void RA3Buildability::footprintCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out)
{
	out.clear();
	if (!what || !TheTerrainLogic)
		return;
	RA3BuildGrid::footprint(what, pos, angle, RA3BuildGrid::translation(), out);
	RA3BuildGrid::sortJI(out);
}

void RA3Buildability::exitCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out)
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

void RA3Buildability::exitCellVerdicts(const ThingTemplate *what, const Coord3D &pos, Real /*angle*/,
                                       const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out)
{
	out.assign(cells.size(), 0);
	if (cells.empty() || !what || !TheTerrainLogic)
		return;
	const UnsignedInt buildOn = buildOnOf(what);
	const Real tx = RA3BuildGrid::translation();
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const Bool cell20 = cell20On(), plane = planeOn();
	const Real reach = what->getTemplateGeometryInfo().getBoundingCircleRadius() + DISPLAY_RADIUS + 300.0f;
	RA3BuildGrid::Cells taken, dummyBlocked;
	// (0x004F6940 a6 | 0x18800, E1 + E2): exit cells skip 0x800 (build-area range), 0x8000 (ore BLOCKED), and 0x10000 (Chain-2 restricted);
	// they STILL check Chain-1 primary footprints (taken), map corners, slope (3.0), and 30->20 terrain.
	RA3BuildGrid::gatherKept(what, pos, reach, tx, footprintBlockOn(), FALSE, taken, dummyBlocked);
	for (size_t k = 0; k < cells.size(); ++k)
	{
		const Int i = cells[k].first, j = cells[k].second;
		Int X = 0, Y = 0;
		UnsignedByte code = 0;
		if (std::binary_search(taken.begin(), taken.end(), cells[k]))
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

void RA3Buildability::displayCells(const ThingTemplate *what, const Coord3D &pos, Real angle, std::vector<std::pair<Int, Int> > &out)
{
	out.clear();
	if (!what || !TheTerrainLogic)
		return;
	const Real tx = RA3BuildGrid::translation();
	const Real r = what->getTemplateGeometryInfo().getBoundingCircleRadius() + DISPLAY_RADIUS;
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

void RA3Buildability::cellVerdicts(const ThingTemplate *what, const Player *player, const Coord3D &pos, Real /*angle*/,
                                  const std::vector<std::pair<Int, Int> > &cells, std::vector<UnsignedByte> &out,
                                  Bool anyRange)
{
	out.assign(cells.size(), 3);
	const RA3BuildabilityModuleData *d = dataOf(what);
	if (!d || !player || !TheTerrainLogic)
		return;
	const Real tx = RA3BuildGrid::translation();
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const Bool cell20 = cell20On(), plane = planeOn();
	// (what keeps a cell out: other structures' footprints, the BLOCKED areas that refuse it; gathered once, as the areas)
	const Real reach = what->getTemplateGeometryInfo().getBoundingCircleRadius() + DISPLAY_RADIUS + 300.0f;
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
		if (!anyRange && RA3BuildGrid::uncovered(what, d->m_placementType, one, player, tx) != 0)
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

Int RA3Buildability::terrainCells(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	if (!what || !TheTerrainLogic)
		return 0;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells cells;
	RA3BuildGrid::footprint(what, pos, angle, tx, cells);
	RA3BuildGrid::sortJI(cells);
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	const UnsignedInt buildOn = buildOnOf(what);
	const Bool plane = planeOn();
	static const bool gridLog = getenv("GGC_RA3_BUILDGRID_LOG") && getenv("GGC_RA3_BUILDGRID_LOG")[0] != '0';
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
		if (RA3Buildability::s_originalsPlace || gridLog)
			fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f facing %.1f: %s (the ground, 30 -> 20: cell %d,%d %s, 20-unit cell %d,%d)%s\n",
			        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, angle * 180.0f / PI,
			        RA3Buildability::s_originalsPlace ? "our rule refuses" : "refused", c.first, c.second, why, X, Y,
			        RA3Buildability::s_originalsPlace ? ", the original put it there" : "");
		if (!RA3Buildability::s_originalsPlace)
			return code;
	}
	return 0;
}

Bool RA3Buildability::keepsClassifiedWhenDead(const Object *obj)
{
	return obj != nullptr && obj->getTemplate()->hasRA3KindOfBit(129) && Pathfinder::ra3Rules4Game() &&
	       !switchOld(GGC_LOGIC_ENV("GGC_RA3_KEEP_CLASSIFIED_OLD"));
}

const Object *RA3Buildability::footprintBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle)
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

const Object *RA3Buildability::oreBlockedBy(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	if (!what || !oreBlockedOn() || !ThePartitionManager || !TheTerrainLogic)
		return nullptr;
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells mine;
	RA3BuildGrid::footprint(what, pos, angle, tx, mine);
	if (mine.empty())
		return nullptr;
	// (the data's BLOCKED areas: the ore nodes' 120 x 105, within 170 of their objects)
	static const NameKeyType key = NAMEKEY("RA3Buildability");
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&pos, 400.0f, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o; o = iter->next())
	{
		if (!RA3BuildGrid::blocksCells(o) || !o->findUpdateModule(key))
			continue;
		const RA3BuildabilityModuleData *d = dataOf(o->getTemplate());
		if (!d)
			continue;
		for (const RA3BuildabilityModuleData::Area &a : d->m_areas)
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
Bool RA3Buildability::gridGroundRule()
{
	const bool groundOld = GGC_LOGIC_ENV("GGC_RA3_BUILDGROUND_OLD") && GGC_LOGIC_ENV("GGC_RA3_BUILDGROUND_OLD")[0] == '1';
	return gridRule() && !groundOld;
}

Bool RA3Buildability::gridRule()
{
	return TheGlobalData->m_ra3Only && !RA3BuildGrid::oldRule();
}

//-------------------------------------------------------------------------------------------------
Bool RA3Buildability::groundFlatEnough(const ThingTemplate *what, const Coord3D &pos, Real angle)
{
	const Real ALLOWED = 3.0f;	// (BuildSystemSettings' AllowedHeightVariationForBuildingPlacement: its default)
	const Real tx = RA3BuildGrid::translation();
	RA3BuildGrid::Cells cells;
	RA3BuildGrid::footprint(what, pos, angle, tx, cells);
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	static const bool gridLog = getenv("GGC_RA3_BUILDGRID_LOG") && getenv("GGC_RA3_BUILDGRID_LOG")[0] != '0';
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

void RA3Buildability::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

void RA3Buildability::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
}

void RA3Buildability::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}


Bool RA3Buildability::s_originalsPlace = FALSE;
Bool RA3Buildability::footprintBlockOn() { return ::footprintBlockOn(); }
Bool RA3Buildability::takesCells(const Object *o) { return RA3BuildGrid::takesCells(o); }
void RA3Buildability::gridToWorld(Real qx, Real qy, Real tx, Real &x, Real &y) { RA3BuildGrid::toWorld(qx, qy, tx, x, y); }

static const Real RA3_FOUNDATION = 6.0f;
static void tallShapes(const GeometryInfo &g, const Coord3D &pos, Real angle, std::vector<std::pair<GeometryInfo, Coord3D>> &out)
{
	out.clear();
	const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes();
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
				g.getRA3Shape(i, pos, angle, one, at);
				out.push_back(std::make_pair(one, at));
			}
}

/** OpenCNC (Red Alert 3, test4: the original put its Soviet airfield where the bases of the airfield and the refinery next
	* to it overlap, f1935): the place is clear when nothing is in the way as the engine's check says
	* (BuildAssistant::isLocationClearOfObjects), but for buildings whose shapes standing up from the ground do not meet
	* the new building's (the foundations may overlap). GGC_RA3_FOUNDATIONS=0: as the engine's
	* (2026-11-02) The builder (the yard) is in the way as any other building is: it was skipped, so a building could be put
	* down on its own yard (the engine's check skips it only with IGNORE_BUILDER, which the yard does not ask for).
	* GGC_RA3_FOUNDATIONS_YARD_OLD=1: skipped as before */
Bool RA3Buildability::clearOfObjects(const ThingTemplate *what, const Coord3D &pos, Real angle, const Object *builder)
{
	const Bool yardOld = GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS_YARD_OLD") && GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS_YARD_OLD")[0] == '1';
	const GeometryInfo &g = what->getTemplateGeometryInfo();
	std::vector<std::pair<GeometryInfo, Coord3D>> mine, theirs;
	tallShapes(g, pos, angle, mine);
	ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions(&pos, g, angle);
	MemoryPoolObjectHolder hold(iter);
	for (Object *them = iter->first(); them; them = iter->next())
	{
		const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
		if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(them, "NOT_IN_WORLD"))
			continue;
		if ((yardOld && them == builder) || TheBuildAssistant->ra3IsRemovableForConstruction(them) || them->isKindOf(KINDOF_MINE) ||
		    them->isKindOf(KINDOF_INERT))
			continue;
		const Relationship rel = builder ? builder->getRelationship(them) : NEUTRAL;
		if (rel == ALLIES && (them->testStatus(OBJECT_STATUS_IS_USING_ABILITY) || (them->getAI() && them->getAI()->isBusy())))
			return FALSE;
		if (them->isKindOf(KINDOF_IMMOBILE))
		{
			// (0x004F6940, E1 + E2): grid-registered structures are checked on the 30x30 placement grid by footprintBlockedBy;
			// adjacent 1x1 cell centers (30 * 0.70710677f -> dist^2 = 899.99997f < (15+15)^2 = 900.0f) must not false-collide here.
			if ((RA3Buildability::footprintExitGridOn() || (RA3WallPiece::wallBuilderConnectOn() && RA3WallPiece::of(them))) &&
			    RA3Buildability::footprintBlockOn() && RA3BuildGrid::takesCells(them))
				continue;
			tallShapes(them->getGeometryInfo(), *them->getPosition(), them->getOrientation(), theirs);
			for (const auto &a : mine)
				for (const auto &b : theirs)
					if (ThePartitionManager->geomCollidesWithGeom(&a.second, a.first, angle, &b.second, b.first, them->getOrientation()))
						return FALSE;
			continue;
		}
		if (them->isDisabled() || rel == ENEMIES)
			return FALSE;
	}
	return TRUE;
}
