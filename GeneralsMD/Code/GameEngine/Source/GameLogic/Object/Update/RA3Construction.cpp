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

// RA3Construction.cpp -- Red Alert 3's construction yards and the buildings they put down (RA3Construction.h, R6.4)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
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
#include "GameLogic/Module/RA3Construction.h"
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

// --- RA3Buildability -----------------------------------------------------------------------------

void RA3BuildabilityModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "PlacementType", INI::parseAsciiString, nullptr, offsetof(RA3BuildabilityModuleData, m_placementType) },
		{ "QueueType", INI::parseAsciiString, nullptr, offsetof(RA3BuildabilityModuleData, m_queueType) },
		{ "Area", RA3BuildabilityModuleData::parseArea, nullptr, offsetof(RA3BuildabilityModuleData, m_areas) },
		{ "BuildOn", RA3BuildabilityModuleData::parseBuildOn, nullptr, offsetof(RA3BuildabilityModuleData, m_buildOn) },
		{ "RA3RestrictedArea", RA3BuildabilityModuleData::parseRestrictedArea, nullptr, offsetof(RA3BuildabilityModuleData, m_restrictedArea) },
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
	const QueueProductionExitUpdateModuleData *qmd = nullptr;
	for (Int i = 0; i < mi.getCount(); ++i)
	{
		if ((qmd = dynamic_cast<const QueueProductionExitUpdateModuleData *>(mi.getNthData(i))) != nullptr)
			break;
	}
	if (!qmd)
		return FALSE;
	const Real dx = qmd->m_naturalRallyPoint.x - qmd->m_unitCreatePoint.x;
	const Real dy = qmd->m_naturalRallyPoint.y - qmd->m_unitCreatePoint.y;
	const Real dz = qmd->m_naturalRallyPoint.z - qmd->m_unitCreatePoint.z;
	const Real len = sqrtf(dx * dx + dy * dy + dz * dz);
	if (!(len > 0.001f))
		return FALSE;
	const Real lx = qmd->m_unitCreatePoint.x + 0.5f * dx;
	const Real ly = qmd->m_unitCreatePoint.y + 0.5f * dy;
	const Real cs = DETMATH_cosf(angle), sn = DETMATH_sinf(angle);
	outAt.x = pos.x + lx * cs - ly * sn;
	outAt.y = pos.y + lx * sn + ly * cs;
	outAt.z = pos.z + qmd->m_unitCreatePoint.z + 0.5f * dz;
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
		const RA3BuildabilityModuleData *d = dataOf(o->getTemplate());
		if (d && d->m_restrictedArea.shape != 0)
		{
			const RA3BuildabilityModuleData::RestrictedArea &a = d->m_restrictedArea;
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
		const RA3BuildabilityModuleData *d = dataOf(o->getTemplate());
		if (d && d->m_restrictedArea.shape != 0)
		{
			const RA3BuildabilityModuleData::RestrictedArea &a = d->m_restrictedArea;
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
Bool s_originalsPlace = FALSE;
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
		if (s_originalsPlace || gridLog)
			fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f facing %.1f: %s (the ground, 30 -> 20: cell %d,%d %s, 20-unit cell %d,%d)%s\n",
			        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, angle * 180.0f / PI,
			        s_originalsPlace ? "our rule refuses" : "refused", c.first, c.second, why, X, Y,
			        s_originalsPlace ? ", the original put it there" : "");
		if (!s_originalsPlace)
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

// --- RA3ConstructionQueue ------------------------------------------------------------------------

void RA3ConstructionQueueModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Queues", INI::parseAsciiStringVector, nullptr, offsetof(RA3ConstructionQueueModuleData, m_queues) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E134 12-01, the yard package: claude_docs/yardpkg_1201.md; r43_result_C-cont 9, r44_result_A-cont 9S,
// t24y_decode 4). The original's queue entry (723F50 / 70F440 / 7993D0 / 7BA770, E1 + E2; t42u / t43y / t24-y / t44y, E3):
// queued without the money and not paid then; each frame a step (7BA770 -> 70F440): p += 100 / frames (single precision),
// paid what p comes to (min(price, ceil(f32(f32(price x p) x 0.01f))), as E90's units) less what is paid; short of that the
// step is not made. A BuildTime 0 building (the Soviets') is ready at once and not paid; put down, its entry stays and is paid
// by its unpack's fraction (6F6E80); short, its unpack is paused (the gate 0), paid again, resumed (the gate 0 only: a
// player's pause sets none). GGC_RA3_YARD_PAY_OLD=1: as before (all paid when it starts, all back when cancelled);
// GGC_RA3_YARD_UNPACK_OLD=1: a BuildTime 0 building paid in its one step, the entry gone when it is put down
//-------------------------------------------------------------------------------------------------
Bool RA3ConstructionQueue::ra3YardPayOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_YARD_PAY_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3ConstructionQueue::ra3YardUnpackOn()
{
	if (!ra3YardPayOn())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_YARD_UNPACK_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3ConstructionQueue::instantBuildPlaceOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_INSTANT_BUILD_PLACE_OLD");
	return !(old != nullptr && old[0] == '1');
}

namespace
{
/// (E134, STAND-IN: the original pays by its update arrays' order, t44y: 976 before 977) every queue, so that a player's
/// queues step in their yards' IDs' order (RA3ConstructionQueue::ra3Update)
std::vector<RA3ConstructionQueue *> s_ra3Queues;

/// (E134; 7BA770 / 7993D0 test +0xD0 bit 21, E2) KindOf ACTIVATE_AFTER_UNPACK (149) in the current game's table
Bool ra3ActivateAfterUnpack(const ThingTemplate *t)
{
	static const Sage::EnumName *s_kinds = nullptr;
	static Int s_bit = -1;
	if (s_kinds != Sage::KindOfNames)
	{
		s_kinds = Sage::KindOfNames;
		s_bit = ThingTemplate::ra3KindOfBit("ACTIVATE_AFTER_UNPACK");
	}
	return t != nullptr && t->hasRA3KindOfBit(s_bit);
}

/// (E134; 70F440, as E90's units in ProductionUpdate::update) what p (0..100) comes to of the price: the x87 at single
/// precision, never more than the price
Int ra3Due(UnsignedInt cost, Real p)
{
	Real share = INT_TO_REAL((Int)cost) * p;
	share = share * 0.01f;
	Int due = (Int)(Real)ceil((double)share);
	if (due > (Int)cost)
		due = (Int)cost;
	return due;
}
}

RA3ConstructionQueue::RA3ConstructionQueue( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	const std::vector<AsciiString> &queues = getRA3ConstructionQueueModuleData()->m_queues;
	m_slotCount = 0;
	for (size_t i = 0; i < queues.size() && m_slotCount < MAX_QUEUES; ++i)
	{
		m_slots[m_slotCount].queue = queues[i];
		m_slots[m_slotCount].what = nullptr;
		m_slots[m_slotCount].progress = 0;
		m_slots[m_slotCount].held = FALSE;
		++m_slotCount;
	}
	s_ra3Queues.push_back(this);	// (E134, the payment's order)
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3ConstructionQueue::~RA3ConstructionQueue()
{
	s_ra3Queues.erase(std::remove(s_ra3Queues.begin(), s_ra3Queues.end(), this), s_ra3Queues.end());	// (E134)
}

RA3ConstructionQueue *RA3ConstructionQueue::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3ConstructionQueue");
	return obj ? static_cast<RA3ConstructionQueue *>(obj->findUpdateModule(key)) : nullptr;
}

namespace
{
const char *const QUEUE_BUSY = "its queue is busy";
const char *const QUEUE_BUSY_RESEARCHING = "its queue is busy researching";
}

const char *RA3ConstructionQueue::whyNot(const ThingTemplate *what, Int *slotIndex) const
{
	const RA3BuildabilityModuleData *d = RA3Buildability::dataOf(what);
	if (!what || !d)
		return "not a building";
	Int found = -1;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].queue.compareNoCase(d->m_queueType) == 0)
			found = i;
	if (found < 0)
		return "no queue for it";
	if (slotIndex)
		*slotIndex = found;
	const Slot *slot = &m_slots[found];
	Object *yard = const_cast<Object *>(getObject());	// (only read)
	if (slot->what || (found == 0 && yard->getProductionUpdateInterface() &&
	                   yard->getProductionUpdateInterface()->getProductionCount() > 0))
	{
		// (R6.5) the first queue also researches the yard's upgrades (its ProductionUpdate: the Allied security clearance)
		return slot->what ? QUEUE_BUSY : QUEUE_BUSY_RESEARCHING;
	}
	if (yard->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || yard->isDisabled())
		return "the yard is not working";
	if (!TheBuildAssistant->isPossibleToMakeUnit(yard, what))
		return "no command for it or a prerequisite missing";
	Player *player = yard->getControllingPlayer();
	// (rules 4, E134; 723F50, E1: no money read) under ra3YardPayOn queued without the money (paid step by step: update)
	if (!ra3YardPayOn() && (UnsignedInt)what->calcCostToBuild(player) > player->getMoney()->countMoney())
		return "not enough money";
	return nullptr;
}

const char *RA3ConstructionQueue::start(const ThingTemplate *what)
{
	Int found = -1;
	const char *why = whyNot(what, &found);
	if (why)
	{
		// (R6.10 (3)) the announcer: its queue busy
		if ((why == QUEUE_BUSY || why == QUEUE_BUSY_RESEARCHING) && TheEva)
			TheEva->playRA3Of(what, "cannotBuildDueToFullBuildQueue", getObject()->getControllingPlayer());
		return why;
	}
	Slot *slot = &m_slots[found];
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	const UnsignedInt cost = what->calcCostToBuild(player);
	// (rules 4, E134; 723F50, E1) under ra3YardPayOn nothing paid now: the price noted (+0x30), paid step by step (update)
	if (!ra3YardPayOn())
		player->getMoney()->withdraw(cost);
	slot->what = what;
	slot->progress = 0;
	slot->held = FALSE;
	slot->ra3P = 0.0f;
	slot->ra3Cost = cost;
	slot->ra3Paid = 0;
	slot->ra3Placed = INVALID_ID;
	slot->ra3Entry = ++slot->ra3NextEntry;
	// OpenCNC (Allied Playtest-17 #1, GGC_RA3_INSTANT_BUILD_PLACE_OLD: 0x723F50 / 0x70F440, E1 + E2)
	// BuildTime <= 0 structures require 0 payment before placement and are 100% ready immediately on queue creation.
	if (instantBuildPlaceOn() && ra3YardUnpackOn() && what->calcTimeToBuild(player) <= 0)
	{
		slot->ra3P = 100.0f;
		slot->progress = 1.0f;
	}
	setWakeFrame(yard, UPDATE_SLEEP_NONE);
	refreshConstructing();
	// (R6.9 (3)) the announcer: its construction started (its EvaEventArray)
	if (TheEva)
		TheEva->playRA3Of(what, "productionStarted", player);
	return nullptr;
}

RA3ConstructionQueue::State RA3ConstructionQueue::stateOf(const ThingTemplate *what, Real *progress) const
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			if (progress)
				*progress = m_slots[i].progress;
			return m_slots[i].progress >= 1.0f ? READY : BUILDING;
		}
	if (progress)
		*progress = 0;
	return NONE;
}

const char *RA3ConstructionQueue::cancel(const ThingTemplate *what)
{
	// (rules 4, E134; 7993D0 with a = 1, E1 + E2) what is paid back (one put down: 7ABA60: paused, cancelled; else paused)
	if (ra3YardPayOn())
	{
		Slot *s = ra3SlotFor(what);
		if (!s)
			return "not building it";
		ra3Cancel(*s, 1);
		return nullptr;
	}
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			Player *player = getObject()->getControllingPlayer();
			if (player)
				player->getMoney()->deposit(m_slots[i].what->calcCostToBuild(player), FALSE, FALSE);
			// (R6.9 (3)) the announcer: cancelled
			if (TheEva && player && !getObject()->testStatus(OBJECT_STATUS_SOLD))
				TheEva->playRA3Of(m_slots[i].what, "buildCancelled", player);
			m_slots[i].what = nullptr;
			m_slots[i].progress = 0;
			m_slots[i].held = FALSE;
			refreshConstructing();
			return nullptr;
		}
	return "not building it";
}

const char *RA3ConstructionQueue::hold(const ThingTemplate *what, Bool onHold)
{
	// (rules 4, E134) on: the right click (4F23E0 case 520: one put down 7ABA60, else 6DA800: one going on hold, else cancelled);
	// off: 757AD0 (the left click's first half: one paused goes on)
	if (ra3YardPayOn())
	{
		Slot *s = ra3SlotFor(what);
		if (!s)
			return "not building it";
		if (onHold)
			return ra3RightClick(*s);
		return ra3Resume757(what) ? nullptr : "not on hold";
	}
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
		{
			if (m_slots[i].progress >= 1.0f)
				return "built already";
			if (m_slots[i].held == onHold)
				return onHold ? "on hold already" : "not on hold";
			m_slots[i].held = onHold;
			// (R6.10 (3)) the announcer: on hold
			if (onHold && TheEva)
				TheEva->playRA3Of(m_slots[i].what, "buildOnHold", getObject()->getControllingPlayer());
			if (!onHold)
				setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
			return nullptr;
		}
	return "not building it";
}

Bool RA3ConstructionQueue::isOnHold(const ThingTemplate *what) const
{
	// (rules 4, E134) one put down: its building's unpack paused (the yard's pause or a disable's)
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].ra3Placed != INVALID_ID)
			return ra3PlacedPaused(m_slots[i]);
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
			return m_slots[i].held;
	return FALSE;
}

void RA3ConstructionQueue::cancelAll()
{
	// (rules 4, E134; 7993D0 with +0x113: a = 3, r44 9S.4, E2) all cancelled, one put down too (killed, its paid back by health)
	if (ra3YardPayOn())
	{
		for (Int i = 0; i < m_slotCount; ++i)
			if (m_slots[i].what)
				ra3Cancel(m_slots[i], 3);
		return;
	}
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what)
			cancel(m_slots[i].what);
}

void RA3ConstructionQueue::refreshConstructing()
{
	Bool any = FALSE;
	for (Int i = 0; i < m_slotCount; ++i)
		any = any || (m_slots[i].what != nullptr && m_slots[i].ra3Placed == INVALID_ID);	// (E134: until it is put down)
	Object *yard = getObject();
	const Drawable *draw = yard->getDrawable();
	const Bool now = draw && draw->getModelConditionFlags().test(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	if (any && !now)
		yard->setModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
	else if (!any && now)
		yard->clearModelConditionState(MODELCONDITION_ACTIVELY_CONSTRUCTING);
}

UpdateSleepTime RA3ConstructionQueue::update()
{
	// (rules 4, E134) a step a frame as the original's (ra3Update); GGC_RA3_YARD_PAY_OLD=1: as before
	if (ra3YardPayOn())
		return ra3Update();
	Bool building = FALSE;
	Player *player = getObject()->getControllingPlayer();
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		// ((R6.10 (3)) not while on hold)
		if (!s.what || s.progress >= 1.0f || s.held)
			continue;
		// (its BuildTime, slower at low power: ThingTemplate::calcTimeToBuild; none: at once)
		const Int frames = s.what->calcTimeToBuild(player);
		s.progress = frames <= 0 ? 1.0f : s.progress + 1.0f / frames;
		if (s.progress >= 1.0f)
		{
			s.progress = 1.0f;
			const char *evaOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const Bool deferOnSiteComplete = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(evaOld != nullptr && evaOld[0] == '1') && (frames <= 0 && ra3YardUnpackOn());
			// (R6.9 (3)) the announcer: construction complete (for BuildTime 0 on-site buildings, announce when on-site unpack reaches 100%)
			if (TheEva && !deferOnSiteComplete)
				TheEva->playRA3Of(s.what, "productionComplete", player);
		}
		else
			building = TRUE;
	}
	return building ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

const char *RA3ConstructionQueue::place(const ThingTemplate *what, const Coord3D &pos, Real angle, Object **placed)
{
	if (placed)
		*placed = nullptr;
	Slot *slot = nullptr;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].progress >= 1.0f)
			slot = &m_slots[i];
	if (!slot)
		return "not built yet";
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	// (R6.10 (3)) the announcer: not there
	const char *why = whyNotHere(what, pos, angle);
	if (why)
	{
		if (TheEva)
			TheEva->playRA3Of(what, "placementFailed", player);
		return why;
	}
	// (as a dozer puts a building down: its place cleared -- shrubs gone, units told to move off --, under construction
	// from the start, so its power and the rest come when it is finished)
	TheBuildAssistant->clearForConstruction(what, &pos, angle, player);
	Object *obj = TheThingFactory->newObject(what, player->getDefaultTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	if (Object::ra3PurchasePriceOn())
		obj->setRA3PurchasePrice((Real)(slot->ra3Cost > 0 ? slot->ra3Cost : what->calcCostToBuild(player)));
	obj->setProducer(yard);
	obj->setBuilder(yard);
	obj->setPosition(&pos);
	obj->setOrientation(angle);
	TheTerrainLogic->flattenTerrain(obj);
	Coord3D ground = pos;
	ground.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
	obj->setPosition(&ground);
	TheAI->pathfinder()->addObjectToPathfindMap(obj);
	player->onStructureCreated(yard, obj);
	// (rules 4, E134; 7CE3C0, E2) a BuildTime 0 building under ra3YardUnpackOn: its entry stays, the building noted (+0xEC),
	// the gate its number (7CE51E); paid as it unpacks (ra3StepPlaced). Else gone, as before
	if (ra3YardUnpackOn() && what->calcTimeToBuild(player) <= 0)
	{
		slot->ra3Placed = obj->getID();
		slot->ra3Gate = slot->ra3Entry;
		slot->ra3P = 0.0f;
		slot->progress = 0;
		setWakeFrame(yard, UPDATE_SLEEP_NONE);
	}
	else
	{
		slot->what = nullptr;
		slot->progress = 0;
	}
	refreshConstructing();
	if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
		unpack->begin(yard, 0, what->calcTimeToBuild(player) <= 0 ? RA3StructureUnpackUpdate::RA3_FULLHP_SOVIET : RA3StructureUnpackUpdate::RA3_FULLHP_OTHER);	// (rules 4, E147 RP11 12)
	else
		RA3StructureUnpackUpdate::complete(obj, yard);
	// OpenCNC (Allied Playtest-17 #4, GGC_RA3_WALL_BUILDER_CONNECT_OLD: 0x793400 -> 0x77DAF0, E1 + E2)
	if (RA3WallPiece::wallBuilderConnectOn() && RA3WallPiece::of(obj))
		RA3WallPiece::autoConnectPlacedHub(obj, yard);
	if (placed)
		*placed = obj;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, test4): a building's shapes that stand up from the ground (an object's shapes: GeometryInfo's
	* RA3 shapes, else its one geometry), at pos facing angle. The low base of a building (a foundation box at most
	* RA3_FOUNDATION high: 5 for the Soviet airfield and refinery) is left out, unless it has nothing else */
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
static Bool ra3ClearOfObjects(const ThingTemplate *what, const Coord3D &pos, Real angle, const Object *builder)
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
			    footprintBlockOn() && RA3BuildGrid::takesCells(them))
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

const char *RA3ConstructionQueue::whyNotHere(const ThingTemplate *what, const Coord3D &pos, Real angle) const
{
	const Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	if (!what || !player)
		return "no such object";
	if (!RA3Buildability::canPlace(what, pos, player, angle))
		return "not where the player may build";
	// OpenCNC (rules 4, base package 1 / M-43) not on ground another building keeps free (its StructurePlacementBehavior area: the
	// refineries' in front of their door; RA3Buildability::restrictedBy, GGC_RA3_REFINERY_ZONE_OLD=1: not looked at). As canPlace:
	// where an original replay's player put it, it stands (the log says so)
	if (const Object *keeper = RA3Buildability::restrictedBy(what, pos, angle))
	{
		if (!(RA3OriginalReplay::active() && ThePlayerList && player == ThePlayerList->getLocalPlayer()))
			return "the ground is not free: another building keeps it free (its StructurePlacementBehavior area)";
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: in the restricted area of %s %u; the original put it there\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, keeper->getTemplate()->getName().str(),
		        (unsigned)keeper->getID());
	}
	// OpenCNC (rules 4, terrain package R40C-6 / R40C-17; claude_docs/terrain_1128.md) not where an ore node's BLOCKED area keeps
	// it out (its filter: the three refineries; RA3Buildability::oreBlockedBy, GGC_RA3_ORE_BLOCKED_OLD=1: not looked at), nor on
	// a cell of another structure's footprint on the placement grid (RA3Buildability::footprintBlockedBy,
	// GGC_RA3_FOOTPRINT_BLOCK_OLD=1: not looked at). As above: where an original replay's player put it, it stands (the log says
	// so); and the 30 -> 20 ground rule's refusal too (RA3Buildability::terrainCells)
	const Bool original = RA3OriginalReplay::active() && ThePlayerList && player == ThePlayerList->getLocalPlayer();
	if (const Object *node = RA3Buildability::oreBlockedBy(what, pos, angle))
	{
		if (!original)
			return "the ground is not free: an ore node keeps it free for its miners (BLOCKED area)";
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: our rule refuses (the BLOCKED area of %s %u), the original put it there\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, node->getTemplate()->getName().str(),
		        (unsigned)node->getID());
	}
	if (const Object *other = RA3Buildability::footprintBlockedBy(what, pos, angle))
	{
		if (!original)
			return "the ground is not free: a cell of another building's footprint (the placement grid)";
		fprintf(stderr, "[ra3build] frame %u: %s at %.1f %.1f: our rule refuses (a footprint cell of %s %u), the original put it there\n",
		        TheGameLogic ? TheGameLogic->getFrame() : 0u, what->getName().str(), pos.x, pos.y, other->getTemplate()->getName().str(),
		        (unsigned)other->getID());
	}
	// OpenCNC (Allied Playtest-17 #2, GGC_RA3_FOOTPRINT_EXIT_GRID_OLD: 0x004F6940 -> 0x004D9430 with a6 | 0x18800, E1 + E2)
	// QueueProductionExitUpdate exit cells must not overlap another structure's primary footprint, map edge, steep slope, restricted 20-unit terrain, or immobile/enemy blockers.
	if (RA3Buildability::footprintExitGridOn() && !original)
	{
		std::vector<std::pair<Int, Int> > exitFoot;
		RA3Buildability::exitCells(what, pos, angle, exitFoot);
		if (!exitFoot.empty())
		{
			std::vector<UnsignedByte> exitCodes;
			RA3Buildability::exitCellVerdicts(what, pos, angle, exitFoot, exitCodes);
			for (UnsignedByte ec : exitCodes)
			{
				if (ec == 2)
					return "the ground is not free: exit space is not flat enough";
				if (ec != 0)
					return "the ground is not free: exit space is blocked";
			}
			const Real tx = RA3Buildability::gridTranslation();
			static const GeometryInfo cellGeom(GEOMETRY_BOX, FALSE, 1.0f, 14.0f, 14.0f);
			const Bool yardOld = GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS_YARD_OLD") && GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS_YARD_OLD")[0] == '1';
			for (const std::pair<Int, Int> &ec : exitFoot)
			{
				Coord3D cPos;
				RA3BuildGrid::toWorld(30.0f * ec.first + 15.0f, 30.0f * ec.second + 15.0f, tx, cPos.x, cPos.y);
				cPos.z = TheTerrainLogic->getGroundHeight(cPos.x, cPos.y);
				SimpleObjectIterator *cIter = ThePartitionManager->iterateObjectsInRange(&cPos, 45.0f, FROM_BOUNDINGSPHERE_2D);
				MemoryPoolObjectHolder cHold(cIter);
				for (Object *them = cIter->first(); them; them = cIter->next())
				{
					const char *riftColOld = GGC_LOGIC_ENV("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD");
					if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
					    !(riftColOld != nullptr && riftColOld[0] == '1') && RA3WeaponStatuses::isOn(them, "NOT_IN_WORLD"))
						continue;
					if ((yardOld && them == yard) || TheBuildAssistant->ra3IsRemovableForConstruction(them) ||
					    them->isKindOf(KINDOF_MINE) || them->isKindOf(KINDOF_INERT) || them->isAirborneTarget())
						continue;
					const Relationship rel = yard ? yard->getRelationship(them) : NEUTRAL;
					if (them->isKindOf(KINDOF_IMMOBILE) || them->isDisabled() || rel == ENEMIES)
					{
						cPos.z = them->getPosition()->z;
						if (ThePartitionManager->geomCollidesWithGeom(&cPos, cellGeom, 0.785398163f, them->getPosition(),
						                                              them->getGeometryInfo(), them->getOrientation()))
							return "the ground is not free: something is in the exit space";
					}
				}
			}
		}
	}
	struct OriginalsPlace
	{
		Bool was;
		explicit OriginalsPlace(Bool on) : was(s_originalsPlace) { s_originalsPlace = on; }
		~OriginalsPlace() { s_originalsPlace = was; }
	} originalsPlace(original);
	switch (TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle,
	                                                  BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
	                                                  yard, player))
	{
		case LBC_OK:
			return nullptr;
		// (R7.8 (2)) why, for the interface and the tests
		case LBC_RESTRICTED_TERRAIN:
			return "the ground is not free: it may not stand there (land, water, a cliff, the map's edge)";
		case LBC_NOT_FLAT_ENOUGH:
			return "the ground is not free: not flat enough";
		case LBC_OBJECTS_IN_THE_WAY:
		{
			// (test4) only the foundations overlap: it may stand there (the ground as the engine's check says)
			const bool foundations = !GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS") || GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS")[0] != '0';
			if (foundations && ra3ClearOfObjects(what, pos, angle, yard) &&
			    TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle, BuildAssistant::TERRAIN_RESTRICTIONS, yard, player) == LBC_OK)
				return nullptr;
			// GGC_RA3_PLACELOG=1: what is in the way
			static const bool log = getenv("GGC_RA3_PLACELOG") && getenv("GGC_RA3_PLACELOG")[0] == '1';
			if (log)
			{
				ObjectIterator *iter = ThePartitionManager->iteratePotentialCollisions(&pos, what->getTemplateGeometryInfo(), angle);
				MemoryPoolObjectHolder hold(iter);
				for (Object *o = iter->first(); o; o = iter->next())
					fprintf(stderr, "[ra3place] %s at %.0f,%.0f: in its way %s (id %u) at %.0f,%.0f%s%s%s%s rel %d\n", what->getName().str(), pos.x, pos.y,
						o->getTemplate()->getName().str(), (unsigned)o->getID(), o->getPosition()->x, o->getPosition()->y,
						o->isKindOf(KINDOF_IMMOBILE) ? " immobile" : "", o->isDisabled() ? " disabled" : "",
						o->testStatus(OBJECT_STATUS_IS_USING_ABILITY) ? " using an ability" : "",
						o->getAI() && o->getAI()->isBusy() ? " busy" : "", (int)yard->getRelationship(o));
			}
			return "the ground is not free: something is in the way";
		}
		default:
			return "the ground is not free";
	}
}

const char *RA3ConstructionQueue::placeLine(const ThingTemplate *what, const Coord3D &from, const Coord3D &to, Object **first,
                                            Int *count)
{
	if (first)
		*first = nullptr;
	if (count)
		*count = 0;
	Slot *slot = nullptr;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what) && m_slots[i].progress >= 1.0f)
			slot = &m_slots[i];
	if (!slot)
		return "not built yet";
	const RA3WallPieceModuleData *wall = RA3WallPiece::dataOf(what);
	if (!wall)
		return "not a wall piece";
	Object *yard = getObject();
	Player *player = yard->getControllingPlayer();
	// a piece every piece's width from 'from' towards 'to', at most MaxSegments of them
	const Real spacing = RA3WallPiece::spacingOf(what);
	const Real dx = to.x - from.x, dy = to.y - from.y;
	const Real length = sqrtf(dx * dx + dy * dy);
	const Real angle = length > 0 ? DETMATH_atan2f(dy, dx) : 0.0f;
	Int pieces = (Int)floorf(length / spacing) + 1;
	if (wall->m_maxSegments > 0 && pieces > wall->m_maxSegments)
		pieces = wall->m_maxSegments;
	Int placed = 0;
	for (Int i = 0; i < pieces; ++i)
	{
		Coord3D pos = from;
		if (length > 0)
		{
			pos.x += dx / length * spacing * i;
			pos.y += dy / length * spacing * i;
		}
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		// (where the player may not build, or the ground is not free: no piece there)
		if (!RA3Buildability::canPlace(what, pos, player, angle) ||
		    TheBuildAssistant->isLocationLegalToBuild(&pos, what, angle, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP,
		                                              yard, player) != LBC_OK)
			continue;
		// (the first piece is the one the yard built; the others are paid now)
		if (placed > 0)
		{
			const UnsignedInt cost = what->calcCostToBuild(player);
			if (cost > player->getMoney()->countMoney())
				break;
			player->getMoney()->withdraw(cost);
		}
		// (rules 4, E134, STAND-IN: the original's wall builder and 7A3130 not mapped) the first piece: what is not paid yet
		// (a BuildTime 0 piece under ra3YardUnpackOn), now; short of it, none put down
		else if (ra3YardPayOn() && slot->ra3Paid < slot->ra3Cost)
		{
			const UnsignedInt rest = slot->ra3Cost - slot->ra3Paid;
			if (rest > player->getMoney()->countMoney())
				return "not enough money";
			player->getMoney()->withdraw(rest, FALSE);
			slot->ra3Paid += rest;
		}
		TheBuildAssistant->clearForConstruction(what, &pos, angle, player);
		Object *obj = TheThingFactory->newObject(what, player->getDefaultTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
		if (Object::ra3PurchasePriceOn())
			obj->setRA3PurchasePrice((Real)((placed == 0 && slot->ra3Cost > 0) ? slot->ra3Cost : what->calcCostToBuild(player)));
		obj->setProducer(yard);
		obj->setBuilder(yard);
		obj->setPosition(&pos);
		obj->setOrientation(angle);
		TheTerrainLogic->flattenTerrain(obj);
		pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y);
		obj->setPosition(&pos);
		TheAI->pathfinder()->addObjectToPathfindMap(obj);
		player->onStructureCreated(yard, obj);
		if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(obj))
			unpack->begin(yard, 0, RA3StructureUnpackUpdate::RA3_FULLHP_WALL);	// (rules 4, E218 10'-c: GGC_RA3_WALL_FULLHP_OLD)
		else
			RA3StructureUnpackUpdate::complete(obj, yard);
		if (placed == 0 && first)
			*first = obj;
		if (RA3WallPiece *w = RA3WallPiece::of(obj))
			w->wake();
		++placed;
	}
	if (placed == 0)
		return "nowhere on that line";
	slot->what = nullptr;
	slot->progress = 0;
	refreshConstructing();
	if (count)
		*count = placed;
	return nullptr;
}

const ThingTemplate *RA3ConstructionQueue::queueWhat(Int i, Real *progress, Bool *held, Bool withPlaced) const
{
	const Slot &s = m_slots[i];
	// (rules 4, E134) one put down and unpacking: only when asked (the interface's button: how far, paused); the rest (the
	// AI, the counts) see the building itself, as before
	if (s.ra3Placed != INVALID_ID && !withPlaced)
	{
		if (progress)
			*progress = 0;
		if (held)
			*held = FALSE;
		return nullptr;
	}
	if (progress)
		*progress = s.progress;
	if (held)
		*held = s.ra3Placed != INVALID_ID ? ra3PlacedPaused(s) : s.held;
	return s.what;
}

void RA3ConstructionQueue::onDie( const DamageInfo * /*damageInfo*/ )
{
	// (rules 4, E134; 6DA9A0 -> 7993D0 with +0x113, r44 9S.4, E2) the yard destroyed: everything cancelled (a = 3). STAND-IN:
	// when (our die modules' turn)
	if (ra3YardPayOn())
		cancelAll();
}

const char *RA3ConstructionQueue::ra3LeftClick(const ThingTemplate *what)
{
	// (rules 4, E134; 4F23E0 case 519 / 517 -> 757AD0 first, E1 + E2: changed, nothing queued)
	if (ra3YardPayOn() && ra3Resume757(what))
		return nullptr;
	return start(what);
}

/// (rules 4, E134; 7BA770, E1 + E2) a step of each queue a frame; a player's queues in their yards' IDs' order (STAND-IN: those
/// of smaller IDs not stepped this frame first; t44y E3: 976's before 977's)
UpdateSleepTime RA3ConstructionQueue::ra3Update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_ra3StepFrame != now)
	{
		Object *me = getObject();
		const Player *player = me->getControllingPlayer();
		std::vector<RA3ConstructionQueue *> first;
		for (RA3ConstructionQueue *q : s_ra3Queues)
		{
			const Object *o = q->getObject();
			if (q != this && q->m_ra3StepFrame != now && o != nullptr && o->getControllingPlayer() == player &&
				o->getID() < me->getID() && !o->isDestroyed() && !o->getDisabledFlags().any() && q->ra3HasWork())
				first.push_back(q);
		}
		std::sort(first.begin(), first.end(), [](const RA3ConstructionQueue *a, const RA3ConstructionQueue *b)
			{ return a->getObject()->getID() < b->getObject()->getID(); });
		for (RA3ConstructionQueue *q : first)
			q->ra3StepQueues();
		ra3StepQueues();
	}
	return ra3HasWork() ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER;
}

Bool RA3ConstructionQueue::ra3HasWork() const
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && (m_slots[i].ra3Placed != INVALID_ID || (!m_slots[i].held && m_slots[i].progress < 1.0f)))
			return TRUE;
	return FALSE;
}

/// (rules 4, E134; 70F440, E1 + E2: upg42 / bridge20; t42u E3: the Allied power plant's 6 / 11 / ... / 48) each queue's step
void RA3ConstructionQueue::ra3StepQueues()
{
	m_ra3StepFrame = TheGameLogic->getFrame();
	Player *player = getObject()->getControllingPlayer();
	if (!player)
		return;
	Money *money = player->getMoney();
	for (Int i = 0; i < m_slotCount; ++i)
	{
		Slot &s = m_slots[i];
		if (!s.what)
			continue;
		if (s.ra3Placed != INVALID_ID)
		{
			ra3StepPlaced(s, player);
			continue;
		}
		// (6F4B10 held; at 100 it waits to be put down, 70F440 still run: nothing more to pay)
		if (s.held || s.progress >= 1.0f)
			continue;
		// (6F4870: 100 / the frames now, low power or not; BuildTime 0: 100 at once)
		const Int frames = s.what->calcTimeToBuild(player);
		Real next = s.ra3P + (frames <= 0 ? 100.0f : 100.0f / INT_TO_REAL(frames));
		if (next >= 100.0f)
			next = 100.0f;
		// (70F440's first branch, T42-4 / t24-y E3: a BuildTime 0 building not put down is not paid for)
		if (!(frames <= 0 && ra3YardUnpackOn()))
		{
			const Int due = ra3Due(s.ra3Cost, next);
			if ((Int)s.ra3Paid < due)
			{
				const UnsignedInt need = (UnsignedInt)due - s.ra3Paid;
				// (short of it: no step, nothing paid; the announcer's "not enough money" is the local player's: not here)
				if (money->countMoney() < need)
					continue;
				money->withdraw(need, FALSE);
				s.ra3Paid += need;
			}
		}
		s.ra3P = next;
		s.progress = next / 100.0f;
		if (s.progress >= 1.0f)
		{
			s.progress = 1.0f;
			const char *evaOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const Bool deferOnSiteComplete = TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
				!(evaOld != nullptr && evaOld[0] == '1') && (frames <= 0 && ra3YardUnpackOn());
			// (R6.9 (3)) the announcer: construction complete (for BuildTime 0 on-site buildings, announce when on-site unpack reaches 100%)
			if (TheEva && !deferOnSiteComplete)
				TheEva->playRA3Of(s.what, "productionComplete", player);
		}
	}
}

/// (rules 4, E134; 7BA770 / 70F440, r44 9S.2, E1 + E2; t24-y / t44y E3) one put down: p = its unpack's fraction x 100, paid by
/// the same formula; short: the gate 0, its unpack paused (KindOf ACTIVATE_AFTER_UNPACK), p and paid as they were (the
/// building a step ahead of what is paid); paid: a building paused with the gate 0 goes on, the gate its number (a player's
/// pause keeps its gate: not resumed); at 100 the entry ends. The building gone, dead or sold (799390, E2): the entry ends,
/// nothing back (STAND-IN: seen here)
void RA3ConstructionQueue::ra3StepPlaced(Slot &s, Player *player)
{
	Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
	if (!b || b->isEffectivelyDead() || b->testStatus(OBJECT_STATUS_SOLD))
	{
		ra3ClearSlot(s);
		refreshConstructing();
		return;
	}
	RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b);
	// (STAND-IN: one with no unpack, 1)
	Real p = (u ? u->ra3Fraction() : 1.0f) * 100.0f;
	if (p <= 0.0f)
		p = 0.0f;
	if (p >= 100.0f)
		p = 100.0f;
	const Bool aau = ra3ActivateAfterUnpack(b->getTemplate());
	const Int due = ra3Due(s.ra3Cost, p);
	if ((Int)s.ra3Paid < due)
	{
		const UnsignedInt need = (UnsignedInt)due - s.ra3Paid;
		Money *money = player->getMoney();
		if (money->countMoney() < need)
		{
			s.ra3Gate = 0;
			if (aau && u && !u->ra3YardPaused())
			{
				if (RA3WallPiece::wallBuilderConnectOn())
					if (RA3WallPiece *wp = RA3WallPiece::of(b))
						wp->pauseSpawnedSegments();
				u->ra3YardPause();
			}
			return;
		}
		money->withdraw(need, FALSE);
		s.ra3Paid += need;
	}
	s.ra3P = p;
	s.progress = p / 100.0f;
	if (aau && u && u->ra3YardPaused() && s.ra3Gate == 0)
	{
		if (RA3WallPiece::wallBuilderConnectOn())
			if (RA3WallPiece *wp = RA3WallPiece::of(b))
				wp->resumeSpawnedSegments();
		u->ra3YardResume();
		s.ra3Gate = s.ra3Entry;
	}
	if (p >= 100.0f)
	{
		const char *evaOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
		if (TheEva && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
		    !(evaOld != nullptr && evaOld[0] == '1') && RA3WallPiece::of(b) == nullptr)
			TheEva->playRA3Of(b->getTemplate(), "productionComplete", player);
		ra3ClearSlot(s);
		refreshConstructing();
	}
}

Bool RA3ConstructionQueue::ra3PlacedPaused(const Slot &s) const
{
	const Object *b = s.ra3Placed != INVALID_ID ? TheGameLogic->findObjectByID(s.ra3Placed) : nullptr;
	const RA3StructureUnpackUpdate *u = b ? RA3StructureUnpackUpdate::of(b) : nullptr;
	return u != nullptr && u->ra3YardPaused();
}

RA3ConstructionQueue::Slot *RA3ConstructionQueue::ra3SlotFor(const ThingTemplate *what)
{
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].what && what && m_slots[i].what->isEquivalentTo(what))
			return &m_slots[i];
	return nullptr;
}

/// (rules 4, E134; 4F23E0 case 520, E1: r44 9S.4) BuildTime 0 and put down: 7ABA60(a = 1); else 6DA800: one going (not held,
/// not done) held; none: cancelled (7993D0)
const char *RA3ConstructionQueue::ra3RightClick(Slot &s)
{
	Player *player = getObject()->getControllingPlayer();
	if (s.ra3Placed != INVALID_ID && player && s.what->calcTimeToBuild(player) <= 0)
	{
		ra3CancelOrPause(s, 1);
		return nullptr;
	}
	if (s.ra3Placed == INVALID_ID && !s.held && s.progress < 1.0f)
	{
		s.held = TRUE;
		// (R6.10 (3)) the announcer: on hold
		if (TheEva)
			TheEva->playRA3Of(s.what, "buildOnHold", player);
		return nullptr;
	}
	ra3Cancel(s, 1);
	return nullptr;
}

/// (rules 4, E134; 757AD0(the building, 0), E2: r44 9S.5) its queue's gate = the entry going (not held), else 0; BuildTime 0
/// and a building of the queue unpacking paused: it goes on (no money read, its kind not compared); the same building held:
/// not held. Whether anything changed
Bool RA3ConstructionQueue::ra3Resume757(const ThingTemplate *what)
{
	const RA3BuildabilityModuleData *d = what ? RA3Buildability::dataOf(what) : nullptr;
	if (!d)
		return FALSE;
	Int found = -1;
	for (Int i = 0; i < m_slotCount; ++i)
		if (m_slots[i].queue.compareNoCase(d->m_queueType) == 0)
			found = i;
	if (found < 0)
		return FALSE;
	Slot &s = m_slots[found];
	s.ra3Gate = s.what && !s.held ? s.ra3Entry : 0;
	Bool changed = FALSE;
	Player *player = getObject()->getControllingPlayer();
	if (s.ra3Placed != INVALID_ID && player && what->calcTimeToBuild(player) <= 0)
		if (Object *b = TheGameLogic->findObjectByID(s.ra3Placed))
			if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b))
				if (u->ra3YardPaused())
				{
					if (RA3WallPiece::wallBuilderConnectOn())
						if (RA3WallPiece *wp = RA3WallPiece::of(b))
							wp->resumeSpawnedSegments();
					u->ra3YardResume();
					changed = TRUE;
				}
	if (s.what && s.held && s.what->isEquivalentTo(what))
	{
		s.held = FALSE;
		changed = TRUE;
	}
	if (changed)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	return changed;
}

/// (rules 4, E134; 7993D0, E1 + E2: r43 4-(b)) put down with KindOf ACTIVATE_AFTER_UNPACK: 7ABA60(a); else what is paid back
/// (the reason 9; the human player's factor 1: 841250, the computers' STAND-IN 1 too) and the entry out
void RA3ConstructionQueue::ra3Cancel(Slot &s, Int a)
{
	if (s.ra3Placed != INVALID_ID && ra3ActivateAfterUnpack(s.what))
	{
		ra3CancelOrPause(s, a);
		return;
	}
	Player *player = getObject()->getControllingPlayer();
	if (player && s.ra3Paid > 0)
		player->getMoney()->deposit(s.ra3Paid, FALSE, FALSE);
	// (R6.9 (3)) the announcer: cancelled
	if (TheEva && player && !getObject()->testStatus(OBJECT_STATUS_SOLD))
		TheEva->playRA3Of(s.what, "buildCancelled", player);
	ra3ClearSlot(s);
	refreshConstructing();
}

/// (rules 4, E134; 7ABA60, E1: r44 9S.4 / R44A-10; t44y E3: 406 / 496 / 272 back) its building paused (any pause) or a = 3:
/// back (Int)trunc(paid x min(1, health / full health)) (the reason 15), the entry out, the building killed (UNRESISTABLE,
/// PRODUCTION_CANCELLED: its death modules run; UNPACKING spares the crew). Else paused (the player's: the gate kept).
/// STAND-IN: the full health is ra3UndamagedHealth (ours grows as it unpacks); the wall builder's pieces (7A3130) not mapped
void RA3ConstructionQueue::ra3CancelOrPause(Slot &s, Int a)
{
	Object *b = TheGameLogic->findObjectByID(s.ra3Placed);
	if (!b || b->isEffectivelyDead())
	{
		ra3ClearSlot(s);
		refreshConstructing();
		return;
	}
	RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(b);
	if (a != 3 && !(u && u->ra3YardPaused()))
	{
		if (RA3WallPiece::wallBuilderConnectOn())
			if (RA3WallPiece *wp = RA3WallPiece::of(b))
				wp->pauseSpawnedSegments();
		if (u)
			u->ra3YardPause();
		return;
	}
	Real ratio = 0.0f;
	if (BodyModuleInterface *body = b->getBodyModule())
	{
		const Real full = u ? u->ra3UndamagedHealth() : body->getMaxHealth();
		ratio = full > 0.0f ? std::min(1.0f, body->getHealth() / full) : 0.0f;
	}
	const UnsignedInt back = (UnsignedInt)(Int)((double)s.ra3Paid * (double)ratio);
	Player *player = getObject()->getControllingPlayer();
	if (player && back > 0)
		player->getMoney()->deposit(back, FALSE, FALSE);
	if (TheEva && player && !getObject()->testStatus(OBJECT_STATUS_SOLD))
		TheEva->playRA3Of(s.what, "buildCancelled", player);
	ra3ClearSlot(s);
	refreshConstructing();
	// (0x7ABA60 -> 0x7A3130, E1 + E2): cancel and refund spawned intermediate wall segments before killing hub
	if (RA3WallPiece::wallBuilderConnectOn())
		if (RA3WallPiece *wp = RA3WallPiece::of(b))
			wp->cancelSpawnedSegments();
	b->kill(DAMAGE_UNRESISTABLE, DEATH_PRODUCTION_CANCELLED);
}

void RA3ConstructionQueue::ra3ClearSlot(Slot &s)
{
	s.what = nullptr;
	s.progress = 0;
	s.held = FALSE;
	s.ra3P = 0.0f;
	s.ra3Cost = 0;
	s.ra3Paid = 0;
	s.ra3Placed = INVALID_ID;
}

void RA3ConstructionQueue::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: each queue's building (its name) and how far it is
	* 2: (R6.10 (3)) whether it is on hold
	* 3: (rules 4, E134) the original's entry: p, the price, paid, the building put down, the numbers, the gate; the step's frame */
void RA3ConstructionQueue::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferInt( &m_slotCount );
	for (Int i = 0; i < m_slotCount && i < MAX_QUEUES; ++i)
	{
		AsciiString name = m_slots[i].what ? m_slots[i].what->getName() : AsciiString::TheEmptyString;
		xfer->xferAsciiString( &m_slots[i].queue );
		xfer->xferAsciiString( &name );
		xfer->xferReal( &m_slots[i].progress );
		// (2: on hold)
		if (version >= 2)
			xfer->xferBool( &m_slots[i].held );
		else
			m_slots[i].held = FALSE;
		// (3: rules 4, E134)
		if (version >= 3)
		{
			xfer->xferReal( &m_slots[i].ra3P );
			xfer->xferUnsignedInt( &m_slots[i].ra3Cost );
			xfer->xferUnsignedInt( &m_slots[i].ra3Paid );
			xfer->xferObjectID( &m_slots[i].ra3Placed );
			xfer->xferUnsignedInt( &m_slots[i].ra3Entry );
			xfer->xferUnsignedInt( &m_slots[i].ra3Gate );
			xfer->xferUnsignedInt( &m_slots[i].ra3NextEntry );
		}
		else if (xfer->getXferMode() == XFER_LOAD)
		{
			m_slots[i].ra3P = m_slots[i].progress * 100.0f;
			m_slots[i].ra3Cost = m_slots[i].ra3Paid = 0;
			m_slots[i].ra3Placed = INVALID_ID;
			m_slots[i].ra3Entry = m_slots[i].ra3Gate = m_slots[i].ra3NextEntry = 0;
		}
		if (xfer->getXferMode() == XFER_LOAD)
			m_slots[i].what = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name);
	}
	if (version >= 3)
		xfer->xferUnsignedInt( &m_ra3StepFrame );	// (E134)
}

void RA3ConstructionQueue::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3StructureUnpackUpdate --------------------------------------------------------------------

/// (S-A3b; Red Alert 3, rules 4; DEFERRED 238) the unpack counts frames from its begin, as the original's 758F70 (E2: N
/// truncated at +0x38, the begin's frame at +0x3C, woken at the begin + N), unless GGC_RA3_UNPACK_FRAMES_OLD=1: the float
/// sum of 100 / N a frame, as before (a frame more where it falls short of 100: 23, 38, 45, 60, 150, 450)
static Bool ra3UnpackFramesOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNPACK_FRAMES_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (S-A3; Red Alert 3, rules 4) a building's unpack and sale times as the original's frames, truncated (UnpackTimeR4 /
/// SellTimeR4, the import's; IDA R34-06, E2: 1.5 s 22 frames, before 23; G, the game speed factor, STAND-IN 1), unless
/// GGC_RA3_TIME_TRUNC_OLD=1; not given (~0u): as before
static UnsignedInt ra3TruncTime(UnsignedInt before, UnsignedInt r4)
{
	if (r4 == ~0u || !Pathfinder::ra3Rules4Game())
		return before;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_TIME_TRUNC_OLD");
	return (old != nullptr && old[0] == '1') ? before : r4;
}

/// (rules 4, S-A3c; r35 B R35-07, E1 + E2: 705F00, 741020 / 7410F0, 6F70A0 / 6F7160, 758F70 / 775270) the unpack's pause,
/// its types and its model conditions as the original's, unless GGC_RA3_UNPACK_PAUSE_OLD=1 (as S-A3b left it: every
/// disabled type processed, no pause, the four construction model conditions)
static Bool ra3UnpackPauseOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNPACK_PAUSE_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E147 12-04, the RP11 package 12: claude_docs/rp11pkg_1204.md; DEFERRED YD12 / update YD12) a Soviet building
/// put down unpacks at its full health: the user's test in the original (12-04 13:43, E3: full health while it unpacks); the
/// original's unpack (758F70 / 775270) does not touch the health (r35 B R35-07, E1). GGC_RA3_UNPACK_FULLHP_OLD=1: from 1 up by its
/// full health / its frames, as before (Generals' dozer construction)
static Bool ra3UnpackFullHpOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNPACK_FULLHP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E147 12-04, RP11 12; the coordinator 12-04) the others likewise: a BuildTime > 0 building put down (the
/// Allies': their placement is the Soviets' 7CE3C0), what a ReplaceSelf becomes (7D8FA0 writes no health of the new object, E1);
/// no InitialHealth in the data (E2). Not the wall pieces nor the bunker (E0). GGC_RA3_UNPACK_FULLHP_ALL_OLD=1: as before
static Bool ra3UnpackFullHpAllOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNPACK_FULLHP_ALL_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E218 12-08, the 10' leftovers package 10'-c; R47B-8, E1: 7C6690 -> 7694F0 makes the bunker by Object_create, no
/// health written, not UNDER_CONSTRUCTION) the bunker an AssembleStructure ability puts up unpacks at its full health (RA3_FULLHP_ASSEMBLE).
/// GGC_RA3_ASSEMBLE_FULLHP_OLD=1: from 1 up, as before
/// (E249 12-13, the third cycle's group 2 no. 20 L9: t50e W-b = r50_trace_result-cont R50T-13, the user's screen recording, E3: the
/// bunker full as it comes up, no one let in while it is built) E1 -> E3 (the comment only)
static Bool ra3AssembleFullHpOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_ASSEMBLE_FULLHP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, E218 12-08, 10'-c; R47B-8 / R48C-27, E1: the pieces go by the yard's placement 7CE3C0 -> 7AB840, whose 15 callees
/// write no health; the coordinator 12-08: in, not waiting for E3) the wall pieces a yard puts down along a line unpack at their full
/// health (RA3_FULLHP_WALL). GGC_RA3_WALL_FULLHP_OLD=1: from 1 up, as before
/// (E249 12-13, the third cycle's group 2 no. 20 L9: the user 12-11, test28-1-wa.mp4, R50T-14's question, E3: the wall pieces full as
/// they are put down) E1 -> E3 (the comment only)
static Bool ra3WallFullHpOn()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WALL_FULLHP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (S-A3c; 758F70 / 775270, E1: Object+0x90 bits 6 / 21) statuses 134 LOADED_FROM_MAP / 149 IS_MOVING_TO_RALLY_POINT: the
/// unpack neither begins nor finishes (134: under rules 4 the map's objects and the start yards, GameLogic's ra3LoadedFromMap, E207
/// 12-08, 9-6: never begun, R48C-20; 149: nothing of ours sets it yet)
static Bool ra3UnpackHeld(const Object *obj)
{
	return RA3WeaponStatuses::isOn(obj, "LOADED_FROM_MAP") || RA3WeaponStatuses::isOn(obj, "IS_MOVING_TO_RALLY_POINT");
}

static Bool rauUnitUnpackOn()
{
	const char *compatOld = GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD");
	const char *unpackOld = GGC_LOGIC_ENV("GGC_RAU_UNIT_UNPACK_OLD");
	return !(compatOld && compatOld[0] == '1') && !(unpackOld && unpackOld[0] == '1');
}

void RA3StructureUnpackUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "UnpackTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackTime) },
		{ "UnpackTimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackTimeR4) },	// (S-A3)
		{ "UnitUnpack", INI::parseBool, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unitUnpack) },
		{ "OffsetHeightAboveWater", INI::parseReal, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_offsetHeightAboveWater) },
		{ "UnpackCompleteSound", INI::parseAsciiString, nullptr, offsetof(RA3StructureUnpackUpdateModuleData, m_unpackCompleteSound) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3StructureUnpackUpdate::RA3StructureUnpackUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_active = FALSE;
	m_builder = INVALID_ID;
	m_frames = 0;
	m_startFrame = ~0u;	// (S-A3b)
	m_paused = FALSE;	// (S-A3c)
	m_pauseFrame = 0;
	m_ra3BaseFrames = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

/// (rules 4, S-A3c; 705F00 -> 4DABC0(6, 8, 1, 2), E2) the types it is updated under: UNDERPOWERED, TEMPORARILY_BUSY (no
/// bit of ours: a deadline on the AI), USER_PARALYZED (ours PARALYZED), EMP; GGC_RA3_UNPACK_PAUSE_OLD=1: all, as before
DisabledMaskType RA3StructureUnpackUpdate::getDisabledTypesToProcess() const
{
	if (!ra3UnpackPauseOn())
		return DISABLEDMASK_ALL;
	// OpenCNC (rules 4, E205 12-08, the damage leftovers 8f-2: FREEZE_TYPE; DMG-8) type 1 is the freeze too
	if (Object::ra3FreezeTypeOn())
		return MAKE_DISABLED_MASK4(DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNDERPOWERED, DISABLED_SUBDUED);
	return MAKE_DISABLED_MASK3(DISABLED_PARALYZED, DISABLED_EMP, DISABLED_UNDERPOWERED);
}

/// (rules 4, S-A3c; 741020 / 7410F0, E1; 6F70A0 / 6F7160, E2) a disable's start / end, by type: while it unpacks, any
/// type but UNDERPOWERED (TEMPORARILY_BUSY: no bit of ours) pauses it (paused, the frame; asleep) or resumes it (not
/// paused; if 0 < the pause's frame < now, the begin moves on by the frames between, the frame 0; woken: finished at the
/// begin + the time). As the original: a second start moves the pause's frame on, any end resumes it. STAND-IN: the
/// producer's exception (717A60, its vt+152 / vt+144: not known, r36 10 (c)) not mapped (always); 6F6F20 not read;
/// told only as the type comes on / goes off (r36 12 (a))
void RA3StructureUnpackUpdate::ra3NoteDisabled( Object *obj, DisabledType type, Bool on )
{
	if (obj == nullptr || type == DISABLED_UNDERPOWERED || !ra3UnpackPauseOn())
		return;
	RA3StructureUnpackUpdate *u = of(obj);
	if (u == nullptr || !u->m_active)
		return;
	if (u->getRA3StructureUnpackUpdateModuleData()->m_unitUnpack && !rauUnitUnpackOn())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (on)
	{
		u->m_paused = TRUE;
		u->m_pauseFrame = now;
		if (u->getRA3StructureUnpackUpdateModuleData()->m_unitUnpack)
			if (AIUpdateInterface *ai = obj->getAI())
				ai->ra3StartFreeze(FOREVER);
		return;
	}
	u->m_paused = FALSE;
	if (u->m_pauseFrame > 0 && u->m_pauseFrame < now)
	{
		if (u->m_startFrame != ~0u)
			u->m_startFrame += now - u->m_pauseFrame;
		u->m_pauseFrame = 0;
	}
	u->ra3RecomputeForPower();
	u->setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

RA3StructureUnpackUpdate::~RA3StructureUnpackUpdate()
{
}

RA3StructureUnpackUpdate *RA3StructureUnpackUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StructureUnpackUpdate");
	return obj ? static_cast<RA3StructureUnpackUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

const RA3StructureUnpackUpdateModuleData *RA3StructureUnpackUpdate::dataOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3StructureUnpackUpdate") == 0)
			return static_cast<const RA3StructureUnpackUpdateModuleData *>(mi.getNthData(i));
	return nullptr;
}

void RA3StructureUnpackUpdate::begin(Object *builder, UnsignedInt frames, Int ra3FullHealth)
{
	// (S-A3c; 758F70, E1) not with 134 / 149 on, not while paused
	if (ra3UnpackPauseOn() && (m_paused || ra3UnpackHeld(getObject())))
		return;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	m_frames = frames;
	m_ra3BaseFrames = frames > 0 ? frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	m_startFrame = TheGameLogic->getFrame();	// (S-A3b)
	Object *obj = getObject();
	obj->setConstructionPercent(0.0f);
	// OpenCNC (rules 4, E147 RP11 12; ra3UnpackFullHpOn / ra3UnpackFullHpAllOn) its health as it was made (full), not 1
	m_ra3FullHealth = (ra3FullHealth == RA3_FULLHP_SOVIET && ra3UnpackFullHpOn()) || (ra3FullHealth == RA3_FULLHP_OTHER && ra3UnpackFullHpAllOn());
	// OpenCNC (rules 4, E218 12-08, 10'-c) the bunker (ra3AssembleFullHpOn) and the wall pieces (ra3WallFullHpOn) likewise
	if ((ra3FullHealth == RA3_FULLHP_ASSEMBLE && ra3AssembleFullHpOn()) || (ra3FullHealth == RA3_FULLHP_WALL && ra3WallFullHpOn()))
		m_ra3FullHealth = TRUE;
	if (BodyModuleInterface *body = m_ra3FullHealth ? nullptr : obj->getBodyModule())
		body->internalChangeHealth(-body->getHealth() + 1.0f);
	m_ra3RampHealth = 1.0f;	// (E134: ra3UndamagedHealth)
	// (S-A3c; 758F70, E1) STRUCTURE_UNPACKING only (OVER_WATER: RA3Buildability::settleOnWater); the old way the four
	if (ra3UnpackPauseOn())
		obj->setModelConditionState(MODELCONDITION_STRUCTURE_UNPACKING);
	else
		obj->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_AWAITING_CONSTRUCTION),
		                                    MAKE_MODELCONDITION_MASK3(MODELCONDITION_PARTIALLY_CONSTRUCTED,
		                                                              MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED,
		                                                              MODELCONDITION_STRUCTURE_UNPACKING));
	m_active = TRUE;
	m_builder = builder ? builder->getID() : INVALID_ID;
	// (Red Alert 3's UNPACKING status: destroyed meanwhile, no one comes out)
	RA3WeaponStatuses::set(obj, "UNPACKING", TRUE);
	if (getRA3StructureUnpackUpdateModuleData()->m_unitUnpack)
	{
		if (!rauUnitUnpackOn())
		{
			m_active = FALSE;
			complete(obj, builder);
			return;
		}
		// Uprising UnitUnpackUpdate (0x00752720 / 0x0076F5A0): settle on water (+OffsetHeightAboveWater) and set NO_ATTACK, NO_SPECIAL_ABILITY, IMMOBILE
		RA3Buildability::settleOnWater(obj);
		Real waterZ = 0.0f;
		const Real offWater = getRA3StructureUnpackUpdateModuleData()->m_offsetHeightAboveWater;
		if (offWater != 0.0f && TheTerrainLogic && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y, &waterZ))
		{
			Coord3D wp = *obj->getPosition();
			wp.z = waterZ + offWater;
			obj->setPosition(&wp);
		}
		obj->setStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_IMMOBILE));
		RA3WeaponStatuses::set(obj, "NO_ATTACK", TRUE);
		RA3WeaponStatuses::set(obj, "NO_SPECIAL_ABILITY", TRUE);
		RA3WeaponStatuses::set(obj, "IMMOBILE", TRUE);
		if (AIUpdateInterface *ai = obj->getAI())
			ai->ra3StartFreeze(TheGameLogic->getFrame() + 2u);
	}
	else
	{
		static const Sage::EnumName *s_kinds = nullptr;
		static Int s_activateAfterUnpack = -1;
		if (s_kinds != Sage::KindOfNames)
		{
			s_kinds = Sage::KindOfNames;
			s_activateAfterUnpack = ThingTemplate::ra3KindOfBit("ACTIVATE_AFTER_UNPACK");
		}
		if (obj->getTemplate()->hasRA3KindOfBit(s_activateAfterUnpack))
			ra3RecomputeForPower();
	}
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

UpdateSleepTime RA3StructureUnpackUpdate::update()
{
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (obj->testStatus(OBJECT_STATUS_SOLD))
	{
		// (sold while it unpacks: it unpacks no further)
		m_active = FALSE;
		return UPDATE_SLEEP_FOREVER;
	}
	// (S-A3c; 775270, E1) paused (ra3NoteDisabled) or 134 / 149 on: nothing, asleep (a disable's end wakes it)
	if (ra3UnpackPauseOn() && (m_paused || ra3UnpackHeld(obj)))
	{
		if (getRA3StructureUnpackUpdateModuleData()->m_unitUnpack && rauUnitUnpackOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y, &waterZ))
			{
				Coord3D wp = *obj->getPosition();
				wp.z = waterZ + getRA3StructureUnpackUpdateModuleData()->m_offsetHeightAboveWater;
				obj->setPosition(&wp);
				if (PhysicsBehavior *phys = obj->getPhysics())
					phys->scrubVelocityZ(0.0f);
			}
			return UPDATE_SLEEP_NONE;
		}
		return UPDATE_SLEEP_FOREVER;
	}
	// (rules 4, E134) the yard's pause (ra3YardPause) under GGC_RA3_UNPACK_PAUSE_OLD=1 too
	if (m_paused && RA3ConstructionQueue::ra3YardUnpackOn())
		return UPDATE_SLEEP_FOREVER;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);	// (S-A3)
	const Int frames = time > 0 ? (Int)time : 1;
	// (S-A3b; 758F70, E2) rules 4: the frames since begin() against the time, the percentage from them; finished in
	// the update at the begin + the time (E1, r35 B R35-07: 775270 finishes in the one call it is woken for; S-A3c)
	const Bool byFrames = m_startFrame != ~0u && ra3UnpackFramesOn();
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt elapsed = now > m_startFrame ? now - m_startFrame : 0;
	if (byFrames)
		obj->setConstructionPercent(elapsed >= (UnsignedInt)frames ? 100.0f : (Real)elapsed * 100.0f / frames);
	else
		obj->setConstructionPercent(obj->getConstructionPercent() + 100.0f / frames);
	// OpenCNC (rules 4, E147 RP11 12) at its full health: no ramp (hurt meanwhile it keeps its loss, finished it keeps what it has)
	if (BodyModuleInterface *body = m_ra3FullHealth ? nullptr : obj->getBodyModule())
		body->internalChangeHealth(body->getMaxHealth() / frames);
	if (BodyModuleInterface *body = obj->getBodyModule())
		m_ra3RampHealth = std::min(body->getMaxHealth(), m_ra3RampHealth + body->getMaxHealth() / frames);	// (E134)
	if (byFrames ? elapsed < (UnsignedInt)frames : obj->getConstructionPercent() < 100.0f)
	{
		if (ud->m_unitUnpack && rauUnitUnpackOn())
		{
			Real waterZ = 0.0f;
			if (TheTerrainLogic && TheTerrainLogic->isUnderwater(obj->getPosition()->x, obj->getPosition()->y, &waterZ))
			{
				Coord3D wp = *obj->getPosition();
				wp.z = waterZ + ud->m_offsetHeightAboveWater;
				obj->setPosition(&wp);
				if (PhysicsBehavior *phys = obj->getPhysics())
					phys->scrubVelocityZ(0.0f);
			}
			if (AIUpdateInterface *ai = obj->getAI())
				ai->ra3StartFreeze(now + 2u);
		}
		return UPDATE_SLEEP_NONE;
	}
	m_active = FALSE;
	complete(obj, TheGameLogic->findObjectByID(m_builder));
	return UPDATE_SLEEP_FOREVER;
}

/// (rules 4, E134; 6F6E80, E1 + E2) 0 not begun; (now - begin, or the pause's frame - begin while paused) / its frames, the
/// unsigned frames divided as doubles, stored as a float, within 0..1
Real RA3StructureUnpackUpdate::ra3Fraction() const
{
	if (m_startFrame == ~0u)
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	const UnsignedInt n = time > 0 ? time : 1;
	const UnsignedInt e = m_paused ? m_pauseFrame - m_startFrame : TheGameLogic->getFrame() - m_startFrame;
	Real f = (Real)((double)e / (double)n);
	if (f < 0.0f)
		f = 0.0f;
	if (f > 1.0f)
		f = 1.0f;
	return f;
}

/// Retail RA3 1.12 IDA 0x006FD550 -> 0x006F6CB0 (StructureUnpackUpdate::getUnpackProgress with a3=0 render-clock query):
/// interpolates unpack progress smoothly across render frames between 15 Hz GameLogic ticks while active and unpaused.
Real RA3StructureUnpackUpdate::ra3ClientSmoothFraction(Real subFrameAlpha) const
{
	if (m_startFrame == ~0u || !TheGameLogic)
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	const UnsignedInt n = time > 0 ? time : 1;
	const Object *obj = getObject();
	const Bool halted = !m_active || m_paused || (obj && (obj->testStatus(OBJECT_STATUS_SOLD) || ra3UnpackHeld(obj)));
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt baseElapsed = m_paused
		? (m_pauseFrame > m_startFrame ? m_pauseFrame - m_startFrame : 0u)
		: (now > m_startFrame ? now - m_startFrame : 0u);
	const double alpha = halted ? 0.0 : (double)std::max(0.0f, std::min(1.0f, subFrameAlpha));
	Real f = (Real)(((double)baseElapsed + alpha) / (double)n);
	if (f < 0.0f)
		f = 0.0f;
	if (f > 1.0f)
		f = 1.0f;
	return f;
}

/// Retail RA3 1.12 IDA 0x008F3850 -> 0x006DD920 -> 0x007E2E90: construction percent delta per 15 Hz logic tick (0 when paused).
Real RA3StructureUnpackUpdate::ra3ClientPercentPerFrame() const
{
	const Object *obj = getObject();
	if (!m_active || m_paused || !obj || obj->testStatus(OBJECT_STATUS_SOLD) || ra3UnpackHeld(obj))
		return 0.0f;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	const UnsignedInt time = m_frames > 0 ? m_frames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	const UnsignedInt n = time > 0 ? time : 1;
	return 100.0f / (Real)n;
}

/// (rules 4, E134; 746730 -> 6F70D0, E1) paused, the frame noted; its update sleeps (as a disable's pause, S-A3c)
void RA3StructureUnpackUpdate::ra3YardPause()
{
	m_paused = TRUE;
	m_pauseFrame = TheGameLogic->getFrame();
}

/// (rules 4, E134; 7467A0 -> 6F7160, E1) as a disable's end (ra3NoteDisabled): not paused; the begin moved on by the pause's
/// frames; woken (finished at the begin + its time)
void RA3StructureUnpackUpdate::ra3YardResume()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	m_paused = FALSE;
	if (m_pauseFrame > 0 && m_pauseFrame < now)
	{
		if (m_startFrame != ~0u)
			m_startFrame += now - m_pauseFrame;
		m_pauseFrame = 0;
	}
	ra3RecomputeForPower();
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

void RA3StructureUnpackUpdate::ra3RecomputeForPower()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_UNPACK_LOWPOWER_OLD");
	if (!m_active || m_paused || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game() || (old != nullptr && old[0] == '1'))
		return;
	const RA3StructureUnpackUpdateModuleData *ud = getRA3StructureUnpackUpdateModuleData();
	if (ud->m_unitUnpack)
		return;
	const UnsignedInt baseFrames = m_ra3BaseFrames > 0 ? m_ra3BaseFrames : ra3TruncTime(ud->m_unpackTime, ud->m_unpackTimeR4);
	if (baseFrames == 0)
		return;
	Object *obj = getObject();
	const Player *p = obj ? obj->getControllingPlayer() : nullptr;
	const Real rate = p ? p->ra3PowerRate() : 1.0f;
	const Real fraction = ra3Fraction();
	const UnsignedInt newFrames = (UnsignedInt)((double)baseFrames + (1.0 - (double)rate) * (double)baseFrames);
	m_frames = newFrames;
	const UnsignedInt elapsedNew = (UnsignedInt)((double)newFrames * (double)fraction);
	const UnsignedInt now = TheGameLogic->getFrame();
	m_startFrame = now > elapsedNew ? (now - elapsedNew) : 0u;
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
}

Real RA3StructureUnpackUpdate::ra3UndamagedHealth() const
{
	const BodyModuleInterface *body = getObject()->getBodyModule();
	if (!body)
		return 0.0f;
	// (rules 4, E147 RP11 12) at its full health (m_ra3FullHealth): its maximum, so the cancel's ratio is health / max (7ABA60)
	return m_active && !m_ra3FullHealth ? m_ra3RampHealth : body->getMaxHealth();
}

void RA3StructureUnpackUpdate::complete(Object *obj, Object *builder)
{
	RA3WeaponStatuses::set(obj, "UNPACKING", FALSE);
	if (const RA3StructureUnpackUpdate *u = of(obj))
		if (u->getRA3StructureUnpackUpdateModuleData()->m_unitUnpack)
		{
			obj->clearStatus(MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_NO_ATTACK, OBJECT_STATUS_IMMOBILE));
			RA3WeaponStatuses::set(obj, "NO_ATTACK", FALSE);
			RA3WeaponStatuses::set(obj, "NO_SPECIAL_ABILITY", FALSE);
			RA3WeaponStatuses::set(obj, "IMMOBILE", FALSE);
			RA3Buildability::settleOnWater(obj);
			if (PhysicsBehavior *phys = obj->getPhysics())
				phys->scrubVelocityZ(0.0f);
			if (AIUpdateInterface *ai = obj->getAI())
				ai->ra3ClearFreeze();
		}
	const Bool ra3WasBuilding = obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION);	// (rules 4, E248 12-13, BUILT_POWER_CHARGE) put down under construction
	obj->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
	// (S-A3c; 775270, E1) STRUCTURE_UNPACKING only; the old way the four
	if (ra3UnpackPauseOn())
		obj->clearModelConditionState(MODELCONDITION_STRUCTURE_UNPACKING);
	else
		obj->clearModelConditionFlags(MAKE_MODELCONDITION_MASK4(MODELCONDITION_AWAITING_CONSTRUCTION, MODELCONDITION_PARTIALLY_CONSTRUCTED,
		                                                        MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED, MODELCONDITION_STRUCTURE_UNPACKING));
	obj->setConstructionPercent(CONSTRUCTION_COMPLETE);
	if (BodyModuleInterface *body = obj->getBodyModule())
		body->evaluateVisualCondition();
	if (Player *player = obj->getControllingPlayer())
	{
		if (obj->isKindOf(KINDOF_STRUCTURE))
			player->onStructureConstructionComplete(builder, obj, FALSE);
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (CreateModuleInterface *create = (*m)->getCreate())
				create->onBuildComplete();
		// OpenCNC (rules 4, E248 12-13, the third cycle's group 2 no. 18: BUILT_POWER_CHARGE; R50-12: 775270 -> 6FB280 -> 737EE0 -> 720300, E2 +
		// E1) its powers' charge from its finish (its constructor skipped them: under construction; Red Alert 3's data has no
		// SpecialPowerCreate). GGC_RA3_BUILT_POWER_CHARGE_OLD=1: not (ready at once, as before)
		if (ra3WasBuilding)
		{
			SpecialPowerModule::ra3ChargeOnBuilt(obj);
			const char *evaOld = GGC_LOGIC_ENV("GGC_RA3_EVA_BUILD_COMPLETE_OPTIONS_OLD");
			const char *tname = obj->getTemplate() ? obj->getTemplate()->getName().str() : "";
			const Bool isEmpireEggStructure = (builder == nullptr && RA3ConstructionQueue::of(obj) == nullptr &&
			                                   (_strnicmp(tname, "Japan", 5) == 0 || _strnicmp(tname, "RAU_Japan", 9) == 0));
			if (TheEva && TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() &&
			    !(evaOld != nullptr && evaOld[0] == '1') && obj->isKindOf(KINDOF_STRUCTURE) && isEmpireEggStructure)
				TheEva->playRA3Of(obj->getTemplate(), "productionComplete", player);
		}
	}
	if (const RA3StructureUnpackUpdate *u = of(obj))
		if (u->getRA3StructureUnpackUpdateModuleData()->m_unpackCompleteSound.isNotEmpty() && TheAudio)
		{
			AudioEventRTS ev(u->getRA3StructureUnpackUpdateModuleData()->m_unpackCompleteSound);
			ev.setObjectID(obj->getID());
			TheAudio->addAudioEvent(&ev);
		}
	obj->handlePartitionCellMaintenance();
	obj->updateUpgradeModules();
	// OpenCNC (rules 4, MR-12; IDA round 38 R38-03 (b): 775270 -> 6FB280 -> each module's build interface vt+12, 6E5470:
	// a SpawnOnUnpack spawner wakes at now + InitialDelay (0 for the refineries), its first run checks at once, E1; the
	// free miners 3/3 at the placing + 300, E3) the spawners woken here, not at their next 7-frame poll (ours 3/3 at +304);
	// MR-12b: their check run here at once (7B1AC0 in the same frame), not left to the modules' order in the frame.
	// GGC_RA3_SPAWN_UNPACK_WAKE_OLD=1 (and rules 2 / 3): as before
	if (Pathfinder::ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_SPAWN_UNPACK_WAKE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SPAWN_UNPACK_WAKE_OLD")[0] == '1'))
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (SpawnBehavior *spawn = dynamic_cast<SpawnBehavior *>(*m))
				spawn->ra3WakeOnUnpack(TheGameLogic->getFrame());
}

void RA3StructureUnpackUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: unpacking, who put it down, how long this time
	* 2: (S-A3b) the frame it began
	* 3: (S-A3c) paused, the pause's frame
	* 4: (rules 4, E134) its health undamaged (ra3UndamagedHealth)
	* 5: (rules 4, E147 12-04, RP11 12) at its full health (m_ra3FullHealth) */
void RA3StructureUnpackUpdate::xfer( Xfer *xfer )
{
	const char *lowPowOld = GGC_LOGIC_ENV("GGC_RA3_UNPACK_LOWPOWER_OLD");
	const Bool lowPowOn = TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(lowPowOld != nullptr && lowPowOld[0] == '1');
	XferVersion currentVersion = (xfer->getXferMode() == XFER_LOAD || (lowPowOn && m_ra3BaseFrames > 0)) ? 6 : 5;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferObjectID( &m_builder );
	xfer->xferUnsignedInt( &m_frames );
	if (version >= 2)
		xfer->xferUnsignedInt( &m_startFrame );	// (S-A3b)
	else if (xfer->getXferMode() == XFER_LOAD)
		m_startFrame = ~0u;	// (S-A3b) not known: this unpack the old way
	if (version >= 3)
	{
		xfer->xferBool( &m_paused );	// (S-A3c)
		xfer->xferUnsignedInt( &m_pauseFrame );
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_paused = FALSE;
		m_pauseFrame = 0;
	}
	// (4: rules 4, E134)
	if (version >= 4)
		xfer->xferReal( &m_ra3RampHealth );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3RampHealth = getObject()->getBodyModule() ? getObject()->getBodyModule()->getHealth() : 0.0f;
	// (5: rules 4, E147 RP11 12)
	if (version >= 5)
		xfer->xferBool( &m_ra3FullHealth );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3FullHealth = FALSE;
	if (version >= 6)
		xfer->xferUnsignedInt( &m_ra3BaseFrames );
	else if (xfer->getXferMode() == XFER_LOAD)
		m_ra3BaseFrames = m_frames;
}

void RA3StructureUnpackUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3StructureSellUpdate ----------------------------------------------------------------------

void RA3StructureSellUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "SellTime", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureSellUpdateModuleData, m_sellTime) },
		{ "SellTimeR4", INI::parseDurationUnsignedInt, nullptr, offsetof(RA3StructureSellUpdateModuleData, m_sellTimeR4) },	// (S-A3)
		{ "ActiveCondition", INI::parseAsciiString, nullptr, offsetof(RA3StructureSellUpdateModuleData, m_activeCondition) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3StructureSellUpdate::RA3StructureSellUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_doneFrame = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3StructureSellUpdate::~RA3StructureSellUpdate()
{
}

RA3StructureSellUpdate *RA3StructureSellUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3StructureSellUpdate");
	return obj ? static_cast<RA3StructureSellUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

static Bool ra3RefundHealthPay( Object *obj );	// (rules 4, G2-6) below
Bool RA3StructureSellUpdate::begin()
{
	if (m_doneFrame != 0)
		return FALSE;
	const RA3StructureSellUpdateModuleData *d = getRA3StructureSellUpdateModuleData();
	Object *obj = getObject();
	const UnsignedInt sellTime = ra3TruncTime(d->m_sellTime, d->m_sellTimeR4);	// (S-A3)
	m_doneFrame = TheGameLogic->getFrame() + (sellTime > 0 ? sellTime : 1);
	// (R6.9 (3)) the announcer: sold (its EvaEventArray)
	if (TheEva)
		TheEva->playRA3Of(getObject()->getTemplate(), "soldOwner", getObject()->getControllingPlayer());
	const Int bit = d->m_activeCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_activeCondition.str());
	if (bit >= 0)
		obj->setModelConditionState((ModelConditionFlagType)bit);
	// (what a yard was building: its money back now; a repair stops)
	if (RA3ConstructionQueue *cq = RA3ConstructionQueue::of(obj))
		cq->cancelAll();
	// OpenCNC (rules 4, G2-6) the money now, by its health (ra3RefundHealthPay; GGC_RA3_REFUND_HEALTH_OLD=1: at the end, as before)
	ra3RefundHealthPay(obj);
	setWakeFrame(obj, UPDATE_SLEEP(m_doneFrame - TheGameLogic->getFrame()));
	return TRUE;
}

/// OpenCNC (Red Alert 3, rules 4; XSD fixes package 1, M-08): a sale gives back the data's RefundValue when it has one
/// (ThingTemplate::getRA3RefundValue: the refineries 500 / 300 / 550, the Soviet bunker 250), under rules 4 only
/// (Pathfinder::ra3Rules4Game, Red Alert 3 mode); GGC_RA3_REFUND_OLD=1: the SellPercentage of its cost, as before. First
/// version: the value as it is (IDA R34-12: whether the original scales it)
static Bool ra3RefundValueNew()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REFUND_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// OpenCNC (rules 4, G2-6 / R41B-19; IDA round 41 B 1.7, E2: 544D10's machine code: the base its RefundValue, else int(the cost
/// kept at its making x SellPercentage), times the body's vt+0x40 (6D5BC0: health / max health; 1.0 with no body), truncated;
/// 54E400 pays it as the order is carried out, 84CA30 -> 8493A0, E1; t23c, E3: a whole battle lab (3000) sold at f8001, +1500
/// at f8003) the sale's money at the order, by its health, and none at its end (update). STAND-IN: the cost kept at its making
/// is not kept: the template's cost for the player now (as update's). Red Alert 3 under rules 4 unless GGC_RA3_REFUND_HEALTH_OLD=1
/// (the whole of it at the end, as before)
static Bool ra3RefundHealthOn()
{
	if (!TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REFUND_HEALTH_OLD");
	return !(old != nullptr && old[0] == '1');
}

static Bool ra3RefundHealthPay( Object *obj )
{
	if (!ra3RefundHealthOn())
		return FALSE;
	Player *player = obj->getControllingPlayer();
	if (player == nullptr)
		return TRUE;
	// the base as update's: its refund value, else the SellPercentage of its cost; the data's RefundValue under rules 4 (M-08)
	const Real recordedCost = Object::ra3PurchasePriceOn() ? obj->getRA3PurchasePrice() : (Real)obj->getTemplate()->calcCostToBuild(player);
	UnsignedInt base = obj->getTemplate()->getRefundValue() != 0 ? obj->getTemplate()->getRefundValue() :
	                 REAL_TO_UNSIGNEDINT(recordedCost * TheGlobalData->m_sellPercentage);
	if (obj->getTemplate()->getRA3RefundValue() != 0 && ra3RefundValueNew())
		base = obj->getTemplate()->getRA3RefundValue();
	Real share = 1.0f;
	if (const BodyModuleInterface *body = obj->getBodyModule())
		if (body->getMaxHealth() > 0.0f)
			share = body->getHealth() / body->getMaxHealth();
	const UnsignedInt refund = REAL_TO_UNSIGNEDINT((Real)base * share);
	player->getMoney()->deposit(refund, TRUE, FALSE);
	// OpenCNC (Soviet Playtest-20 S20b: retail 0x0054E400 -> 0x007524C0 -> 0x0086A630 "+$%d" floating callout on structure sell)
	if (refund > 0 && TheInGameUI)
		TheInGameUI->addRA3CashFloatingText(obj, (Int)refund, player);
	return TRUE;
}

UpdateSleepTime RA3StructureSellUpdate::update()
{
	if (m_doneFrame == 0)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_doneFrame)
		return UPDATE_SLEEP(m_doneFrame - now);
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	// (as BuildAssistant gives back a sold building's money: its refund value, else the SellPercentage of its cost)
	// (rules 4, G2-6) not when it was paid at the order (begin: ra3RefundHealthPay)
	if (Player *player = ra3RefundHealthOn() ? nullptr : obj->getControllingPlayer())
	{
		const Real recordedCost = Object::ra3PurchasePriceOn() ? obj->getRA3PurchasePrice() : (Real)obj->getTemplate()->calcCostToBuild(player);
		UnsignedInt refund = obj->getTemplate()->getRefundValue() != 0 ? obj->getTemplate()->getRefundValue() :
		                     REAL_TO_UNSIGNEDINT(recordedCost * TheGlobalData->m_sellPercentage);
		// (XSD fixes package 1, M-08) the data's RefundValue, under rules 4
		if (obj->getTemplate()->getRA3RefundValue() != 0 && ra3RefundValueNew())
			refund = obj->getTemplate()->getRA3RefundValue();
		player->getMoney()->deposit(refund, TRUE, FALSE);
		if (refund > 0 && TheInGameUI)
			TheInGameUI->addRA3CashFloatingText(obj, (Int)refund, player);
	}
	if (ProductionUpdateInterface *pui = obj->getProductionUpdateInterface())
		pui->cancelAndRefundAllProduction();
	// (Red Alert 3 ends a sale as a death of its own, SUICIDED: the building's "suicide" CreateObjectDie lets out an
	// infantryman -- the construction yard an engineer --, its BuildingDestruction does not happen)
	obj->kill(DAMAGE_UNRESISTABLE, DEATH_SUICIDED);
	// (V3 of the comparison with the original) and then it is gone: nothing of a sold building stays. It stayed dead in
	// the world, drawn as its RUBBLE state -- on the water the packed crate, floating there for good (the original's
	// test2: the naval yard's crate gone 32 frames after the order, ours never). GGC_RA3_SOLDRUBBLE=1: as before
	const Bool soldRubble = GGC_LOGIC_ENV("GGC_RA3_SOLDRUBBLE") && GGC_LOGIC_ENV("GGC_RA3_SOLDRUBBLE")[0] == '1';
	if (!soldRubble)
		TheGameLogic->destroyObject(obj);
	return UPDATE_SLEEP_FOREVER;
}

void RA3StructureSellUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferUnsignedInt( &m_doneFrame );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: when it is gone */
void RA3StructureSellUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferUnsignedInt( &m_doneFrame );
}

void RA3StructureSellUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3RepairUpdate -----------------------------------------------------------------------------

RA3RepairUpdateModuleData::RA3RepairUpdateModuleData() : m_healPerSecond(10.0f), m_toggleable(TRUE)
{
	for (Real &p : m_costPercent)
		p = 50.0f;
}

void RA3RepairUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "HealPerSecond", INI::parseReal, nullptr, offsetof(RA3RepairUpdateModuleData, m_healPerSecond) },
		{ "CostPercent", RA3RepairUpdateModuleData::parseCostPercent, nullptr, offsetof(RA3RepairUpdateModuleData, m_costPercent) },
		{ "Toggleable", INI::parseBool, nullptr, offsetof(RA3RepairUpdateModuleData, m_toggleable) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// CostPercent = <pristine> <damaged> <really damaged> <rubble>
void RA3RepairUpdateModuleData::parseCostPercent(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	Real *p = static_cast<Real *>(store);
	for (Int i = 0; i < 4; ++i)
		p[i] = INI::scanReal(ini->getNextToken());
}

RA3RepairUpdate::RA3RepairUpdate( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_active = FALSE;
	m_cost = 0;
	m_owed = 0;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3RepairUpdate::~RA3RepairUpdate()
{
}

RA3RepairUpdate *RA3RepairUpdate::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3RepairUpdate");
	return obj ? static_cast<RA3RepairUpdate *>(obj->findUpdateModule(key)) : nullptr;
}

const char *RA3RepairUpdate::toggle()
{
	Object *obj = getObject();
	if (m_active)
	{
		if (!getRA3RepairUpdateModuleData()->m_toggleable)
			return "it cannot be stopped";
		stop();
		return nullptr;
	}
	BodyModuleInterface *body = obj->getBodyModule();
	if (!body || obj->isEffectivelyDead())
		return "no body";
	if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
		return "not finished, or being sold";
	if (body->getHealth() >= body->getMaxHealth())
		return "not damaged";
	Player *player = obj->getControllingPlayer();
	if (!player)
		return "no player";
	// (0x006F52E0: costPercent[state] / 100 * (1 - curHealth / maxHealth) * buildCost under !GGC_RA3_REPAIR_SPEED_OLD)
	static auto ra3RepairSpeedOn = []() -> Bool
	{
		if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
			return FALSE;
		const char *v = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
		return !(v && v[0] == '1');
	};
	Int state = 0;
	switch (body->getDamageState())
	{
		case BODY_PRISTINE: state = 0; break;
		case BODY_DAMAGED: state = 1; break;
		case BODY_REALLYDAMAGED: state = 2; break;
		default: state = 3; break;
	}
	const Real buildCost = (Real)obj->getTemplate()->calcCostToBuild(player);
	const Real pct = getRA3RepairUpdateModuleData()->m_costPercent[state] / 100.0f;
	if (ra3RepairSpeedOn() && body->getMaxHealth() > 0.0f)
	{
		const Real missingFrac = 1.0f - (body->getHealth() / body->getMaxHealth());
		m_cost = (Int)(pct * missingFrac * buildCost);
	}
	else
	{
		m_cost = REAL_TO_INT_FLOOR(buildCost * pct);
	}
	m_owed = 0;
	m_pendingHeal = 0.0f;
	m_active = TRUE;
	obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR));
	setWakeFrame(obj, UPDATE_SLEEP_NONE);
	// (R6.9 (3)) the announcer: repairing (its EvaEventArray)
	if (TheEva)
		TheEva->playRA3Of(obj->getTemplate(), "repairingOwner", player);
	return nullptr;
}

DisabledMaskType RA3RepairUpdate::getDisabledTypesToProcess() const
{
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game())
	{
		const char *v = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
		if (!(v && v[0] == '1'))
			return MAKE_DISABLED_MASK(DISABLED_UNDERPOWERED); // 0x0070E190: 0x40 (DISABLED_UNDERPOWERED only)
	}
	return DISABLEDMASK_ALL;
}

void RA3RepairUpdate::stop()
{
	m_active = FALSE;
	m_cost = 0;
	m_owed = 0;
	m_pendingHeal = 0.0f;
	getObject()->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDERGOING_REPAIR));
}

UpdateSleepTime RA3RepairUpdate::update()
{
	if (!m_active)
		return UPDATE_SLEEP_FOREVER;
	Object *obj = getObject();
	BodyModuleInterface *body = obj->getBodyModule();
	Player *player = obj->getControllingPlayer();
	if (!body || !player || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_SOLD))
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}
	const Real maxHealth = body->getMaxHealth();
	if (maxHealth <= 0 || body->getHealth() >= maxHealth)
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}
	const char *repairOld = GGC_LOGIC_ENV("GGC_RA3_REPAIR_SPEED_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(repairOld && repairOld[0] == '1'))
	{
		// Retail 0x00772480: accumulate credit debt and pending HP per frame; only apply healing when >= 1 credit is withdrawn
		// (or when m_cost == 0 / reaching full health).
		const Real curHealth = body->getHealth();
		const Real share = getRA3RepairUpdateModuleData()->m_healPerSecond / LOGICFRAMES_PER_SECOND / maxHealth;
		const Real curRatio = curHealth / maxHealth;
		const Bool finishes = (curRatio + share >= 1.0f);
		const Real effShare = finishes ? (1.0f - curRatio) : share;
		if (m_cost <= 0)
		{
			obj->attemptHealing(effShare * maxHealth, obj);
		}
		else
		{
			m_owed += (Real)m_cost * effShare;
			m_pendingHeal += maxHealth * effShare;
			const UnsignedInt take = (UnsignedInt)floorf(m_owed);
			if (take > 0)
			{
				const UnsignedInt avail = player->getMoney()->countMoney();
				const UnsignedInt pay = avail < take ? avail : take;
				if (pay > 0 && m_owed > 0.0f)
				{
					const Real frac = (Real)pay / m_owed;
					const Real healNow = frac * m_pendingHeal;
					player->getMoney()->withdraw(pay, FALSE);
					m_owed -= (Real)pay;
					m_pendingHeal -= healNow;
					obj->attemptHealing(healNow, obj);
				}
			}
			else if (finishes && m_pendingHeal > 0.0f)
			{
				const Real healNow = m_pendingHeal;
				m_owed = 0.0f;
				m_pendingHeal = 0.0f;
				obj->attemptHealing(healNow, obj);
			}
		}
		if (body->getHealth() >= maxHealth)
		{
			stop();
			return UPDATE_SLEEP_FOREVER;
		}
		return UPDATE_SLEEP_NONE;
	}
	// this frame's share of its health, and of the price; the money taken in whole credits as it adds up
	Real share = getRA3RepairUpdateModuleData()->m_healPerSecond / LOGICFRAMES_PER_SECOND / maxHealth;
	const Real missing = (maxHealth - body->getHealth()) / maxHealth;
	if (share > missing)
		share = missing;
	const Real owed = m_owed + m_cost * share;
	const UnsignedInt take = (UnsignedInt)owed;
	if (take > 0)
	{
		if (player->getMoney()->countMoney() < take)
			return UPDATE_SLEEP_NONE;   // (without the money it waits)
		player->getMoney()->withdraw(take, FALSE);
	}
	m_owed = owed - take;
	obj->attemptHealing(share * maxHealth, obj);
	if (body->getHealth() >= maxHealth)
	{
		stop();
		return UPDATE_SLEEP_FOREVER;
	}
	return UPDATE_SLEEP_NONE;
}

void RA3RepairUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_active );
	xfer->xferInt( &m_cost );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: repairing, its price, what is owed */
void RA3RepairUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_active );
	xfer->xferInt( &m_cost );
	xfer->xferReal( &m_owed );
}

void RA3RepairUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3WallPiece --------------------------------------------------------------------------------

void RA3WallPieceModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Connects", INI::parseAsciiStringVector, nullptr, offsetof(RA3WallPieceModuleData, m_connects) },
		{ "MaxSegments", INI::parseInt, nullptr, offsetof(RA3WallPieceModuleData, m_maxSegments) },
		{ "SegmentCondition", INI::parseAsciiString, nullptr, offsetof(RA3WallPieceModuleData, m_segmentCondition) },
		{ "SegmentStatus", INI::parseAsciiString, nullptr, offsetof(RA3WallPieceModuleData, m_segmentStatus) },
		{ "StartAsSegment", INI::parseBool, nullptr, offsetof(RA3WallPieceModuleData, m_startAsSegment) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

RA3WallPiece::RA3WallPiece( Thing *thing, const ModuleData *moduleData ) : UpdateModule( thing, moduleData )
{
	m_segment = FALSE;
	for (Int i = 0; i < 4; ++i)
		m_neighbors[i] = INVALID_ID;
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

RA3WallPiece::~RA3WallPiece()
{
}

Bool RA3WallPiece::wallBuilderConnectOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_WALL_BUILDER_CONNECT_OLD");
	return !(v && v[0] == '1');
}

RA3WallPiece *RA3WallPiece::of(const Object *obj)
{
	static const NameKeyType key = NAMEKEY("RA3WallPiece");
	return obj ? static_cast<RA3WallPiece *>(obj->findUpdateModule(key)) : nullptr;
}

const RA3WallPieceModuleData *RA3WallPiece::dataOf(const ThingTemplate *t)
{
	if (!t)
		return nullptr;
	const ModuleInfo &mi = t->getBehaviorModuleInfo();
	for (Int i = 0; i < mi.getCount(); ++i)
		if (mi.getNthName(i).compareNoCase("RA3WallPiece") == 0)
			return static_cast<const RA3WallPieceModuleData *>(mi.getNthData(i));
	return nullptr;
}

Real RA3WallPiece::spacingOf(const ThingTemplate *t)
{
	const Real d = t ? 2.0f * t->getTemplateGeometryInfo().getMajorRadius() : 0.0f;
	return d > 1.0f ? d : 1.0f;
}

void RA3WallPiece::onObjectCreated()
{
	UpdateModule::onObjectCreated();
	if (getRA3WallPieceModuleData()->m_startAsSegment)
		setSegment(TRUE);
}

Bool RA3WallPiece::connectsTo(const Object *other) const
{
	if (!other || other == getObject() || other->isEffectivelyDead() || !of(other))
		return FALSE;
	if (other->getControllingPlayer() != getObject()->getControllingPlayer())
		return FALSE;
	const std::vector<AsciiString> &names = getRA3WallPieceModuleData()->m_connects;
	if (names.empty())
		return other->getTemplate()->isEquivalentTo(getObject()->getTemplate());
	for (const AsciiString &n : names)
		if (n.compareNoCase(other->getTemplate()->getName()) == 0)
			return TRUE;
	return FALSE;
}

void RA3WallPiece::setSegment(Bool segment)
{
	m_segment = segment;
	Object *obj = getObject();
	const RA3WallPieceModuleData *d = getRA3WallPieceModuleData();
	const Int bit = d->m_segmentCondition.isEmpty() ? -1 : ModelConditionFlags::getSingleBitFromName(d->m_segmentCondition.str());
	if (bit >= 0)
	{
		if (segment)
			obj->setModelConditionState((ModelConditionFlagType)bit);
		else
			obj->clearModelConditionState((ModelConditionFlagType)bit);
	}
	if (!d->m_segmentStatus.isEmpty())
		RA3WeaponStatuses::set(obj, d->m_segmentStatus.str(), segment);
}

namespace
{
struct WallQuery
{
	Coord3D pos;
	Real radius;
	std::vector<Object *> found;
};

void findWallPiece(Object *obj, void *userData)
{
	WallQuery *q = static_cast<WallQuery *>(userData);
	if (obj->isEffectivelyDead() || !RA3WallPiece::of(obj))
		return;
	const Real dx = obj->getPosition()->x - q->pos.x, dy = obj->getPosition()->y - q->pos.y;
	if (dx * dx + dy * dy <= q->radius * q->radius)
		q->found.push_back(obj);
}

/// the player's living wall pieces near a place (from the player's own list: a piece put down this frame is not in the
/// partition yet)
std::vector<Object *> wallPiecesNear(Player *player, const Coord3D &pos, Real radius)
{
	WallQuery q;
	q.pos = pos;
	q.radius = radius;
	if (player)
		player->iterateObjects(findWallPiece, &q);
	return q.found;
}

/// (0x004E0720 AptRenderItem_Math_4E0720, E1 + E2): snap template corner onto 30-unit placement grid
void ra3SnapWallCorner(const ThingTemplate *t, Coord3D &pos, Real angle)
{
	if (!t)
		return;
	const GeometryInfo &g = t->getTemplateGeometryInfo();
	const Real scale = t->getAssetScale();
	Real a = g.getMajorRadius() * scale;
	Real b = (g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius()) * scale;
	const char *specSnapOld = GGC_LOGIC_ENV("GGC_RA3_SPECTRUM_SNAP_OLD");
	if (TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(specSnapOld && specSnapOld[0] == '1'))
	{
		if (const std::vector<GeometryInfo::RA3Shape> *shapes = g.getRA3Shapes())
		{
			Real maxA = 0.0f, maxB = 0.0f;
			for (const GeometryInfo::RA3Shape &sh : *shapes)
			{
				const Real shA = (fabsf(sh.x) + sh.majorRadius) * scale;
				const Real shB = (fabsf(sh.y) + (sh.type == GEOMETRY_BOX ? sh.minorRadius : sh.majorRadius)) * scale;
				if (shA > maxA) maxA = shA;
				if (shB > maxB) maxB = shB;
			}
			if (maxA > 0.0f) a = maxA;
			if (maxB > 0.0f) b = maxB;
		}
	}
	if (RA3Buildability::footprintExitGridOn())
	{
		const RA3BuildabilityModuleData *pd = RA3Buildability::dataOf(t);
		if (pd && pd->m_placementShape.shape != 0)
		{
			a = pd->m_placementShape.major * scale;
			b = (pd->m_placementShape.shape == 3 ? pd->m_placementShape.minor : pd->m_placementShape.major) * scale;
		}
	}
	const Real c = DETMATH_cosf(angle), s = DETMATH_sinf(angle);
	const Real ox = c * a - s * b, oy = s * a + c * b;
	const Real x = pos.x + ox, y = pos.y + oy;
	const Real h = 0.70710677f, tx = RA3Buildability::gridTranslation();
	Real qx = (-h * y + h * x) + tx, qy = h * x + h * y;
	qx = (Real)((Int)(qx * (1.0f / 30.0f) + 0.5f) * 30);
	qy = (Real)((Int)(qy * (1.0f / 30.0f) + 0.5f) * 30);
	const Real u = qx - tx;
	pos.x = h * (u + qy) - ox;
	pos.y = h * (qy - u) - oy;
}

Bool wallTemplateConnectsTo(const ThingTemplate *what, const RA3WallPieceModuleData *wd, const Object *other, const Player *player, const Object *ignoreSelf)
{
	if (!what || !wd || !other || other == ignoreSelf || other->isEffectivelyDead() || other->testStatus(OBJECT_STATUS_SOLD) || !RA3WallPiece::of(other))
		return FALSE;
	if (other->getControllingPlayer() != player)
		return FALSE;
	if (wd->m_connects.empty())
		return other->getTemplate()->isEquivalentTo(what);
	for (const AsciiString &n : wd->m_connects)
		if (n.compareNoCase(other->getTemplate()->getName()) == 0)
			return TRUE;
	return FALSE;
}

/// (0x006E6900 AptMath_FloatCalc_6E6900, E1 + E2): check 4-axis 45-degree grid alignment from hubPos to targetPos -> dir in {0..3}
Bool wallCheck4DirAlign(const Coord3D &hubPos, const Coord3D &targetPos, Int &outDir)
{
	const Real dx = targetPos.x - hubPos.x;
	const Real dy = targetPos.y - hubPos.y;
	if (dx * dx + dy * dy < 0.0001f)
		return FALSE;
	Real ang = DETMATH_atan2f(dy, dx) - 0.785398163f;
	while (ang > PI)
		ang -= 2.0f * PI;
	while (ang <= -PI)
		ang += 2.0f * PI;
	const Real eps = 0.002f;
	const Real halfPi = 0.5f * PI;
	if (ang > -eps && ang < eps)
	{
		outDir = 3;
		return TRUE;
	}
	if (ang > halfPi - eps && ang < halfPi + eps)
	{
		outDir = 0;
		return TRUE;
	}
	if (ang > PI - eps || ang < -PI + eps)
	{
		outDir = 2;
		return TRUE;
	}
	if (ang > -halfPi - eps && ang < -halfPi + eps)
	{
		outDir = 1;
		return TRUE;
	}
	return FALSE;
}

/// (0x004F6940 with flags 788512 = 0xC0820, E1 + E2): legality test for an intermediate wall segment cell
Bool wallSegmentLegalAt(const ThingTemplate *what, const Coord3D &pt, Real segAngle, Player *player,
                        const Object *ignoreHub, const Object *targetHub)
{
	if (!what || !player || !TheTerrainLogic || !TheBuildAssistant)
		return FALSE;
	if (RA3Buildability::restrictedBy(what, pt, segAngle))
		return FALSE;
	if (RA3Buildability::oreBlockedBy(what, pt, segAngle))
		return FALSE;
	if (const Object *fb = RA3Buildability::footprintBlockedBy(what, pt, segAngle))
	{
		if (fb != ignoreHub && fb != targetHub)
			return FALSE;
	}
	LegalBuildCode lbc = TheBuildAssistant->isLocationLegalToBuild(
	    &pt, what, segAngle, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, ignoreHub, player);
	if (lbc == LBC_OK)
		return TRUE;
	if (lbc == LBC_OBJECTS_IN_THE_WAY)
	{
		const bool foundations = !GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS") || GGC_LOGIC_ENV("GGC_RA3_FOUNDATIONS")[0] != '0';
		if (foundations && ra3ClearOfObjects(what, pt, segAngle, ignoreHub) &&
		    TheBuildAssistant->isLocationLegalToBuild(&pt, what, segAngle, BuildAssistant::TERRAIN_RESTRICTIONS, ignoreHub, player) == LBC_OK)
			return TRUE;
	}
	return FALSE;
}

/// (0x00764990 AptRenderItem_Op_764990, E1 + E2): trace intermediate segments from targetHub toward hubPos
Bool wallTraceSegments(const ThingTemplate *what, const RA3WallPieceModuleData *wd, const Coord3D &hubPos,
                       const Object *targetHub, Player *player, const Object *ignoreHub,
                       Real &outAngle, std::vector<Coord3D> &outPts)
{
	outPts.clear();
	if (!what || !wd || !targetHub)
		return FALSE;
	const Coord3D *tp = targetHub->getPosition();
	const Real vx = hubPos.x - tp->x;
	const Real vy = hubPos.y - tp->y;
	const Real d2 = vx * vx + vy * vy;
	if (d2 < 0.0001f)
		return FALSE;
	const Real dist = sqrtf(d2);
	const Real step = 2.0f * what->getTemplateGeometryInfo().getMajorRadius();
	if (!(step > 0.001f))
		return FALSE;
	const Int nSteps = (Int)(dist / step + 0.5f);
	if (wd->m_maxSegments > 0 && nSteps > wd->m_maxSegments)
		return FALSE;
	outAngle = DETMATH_atan2f(vy, vx);
	if (nSteps <= 1)
		return TRUE;
	const Real invDist = 1.0f / dist;
	const Real stepX = (vx * invDist) * step;
	const Real stepY = (vy * invDist) * step;
	outPts.reserve(nSteps - 1);
	for (Int k = 1; k < nSteps; ++k)
	{
		Coord3D pt;
		pt.x = tp->x + stepX * (Real)k;
		pt.y = tp->y + stepY * (Real)k;
		pt.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pt.x, pt.y) : tp->z;
		ra3SnapWallCorner(what, pt, outAngle);
		pt.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pt.x, pt.y) : tp->z;
		if (!wallSegmentLegalAt(what, pt, outAngle, player, ignoreHub, targetHub))
		{
			outPts.clear();
			return FALSE;
		}
		outPts.push_back(pt);
	}
	return TRUE;
}

Int wallOppositeDir(Int dir)
{
	switch (dir)
	{
		case 0: return 1;
		case 1: return 0;
		case 2: return 3;
		case 3: return 2;
		default: return -1;
	}
}
} // namespace

void RA3WallPiece::refresh()
{
	Object *obj = getObject();
	if (obj->isEffectivelyDead())
		return;
	// its neighbours a piece's width away (a little more); a segment when two of them lie on opposite sides
	const Real reach = spacingOf(obj->getTemplate()) * 1.25f;
	std::vector<Coord2D> dirs;
	for (Object *o : wallPiecesNear(obj->getControllingPlayer(), *obj->getPosition(), reach))
		if (connectsTo(o))
		{
			Coord2D v;
			v.x = o->getPosition()->x - obj->getPosition()->x;
			v.y = o->getPosition()->y - obj->getPosition()->y;
			const Real len = v.length();
			if (len > 0)
			{
				v.x /= len;
				v.y /= len;
				dirs.push_back(v);
			}
		}
	if (getenv("GGC_RA3_WALL"))
		fprintf(stderr, "[ra3wall] frame %u %s (id %u) at %.0f %.0f: %d neighbours\n", TheGameLogic->getFrame(),
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), obj->getPosition()->x, obj->getPosition()->y, (int)dirs.size());
	Bool segment = FALSE;
	for (size_t i = 0; i < dirs.size() && !segment; ++i)
		for (size_t j = i + 1; j < dirs.size() && !segment; ++j)
			if (dirs[i].x * dirs[j].x + dirs[i].y * dirs[j].y < -0.9f)
				segment = TRUE;
	if (segment != m_segment)
		setSegment(segment);
}

void RA3WallPiece::refreshAround(Player *player, const Coord3D &pos, Real radius)
{
	for (Object *o : wallPiecesNear(player, pos, radius))
		if (RA3WallPiece *w = of(o))
			w->refresh();
}

void RA3WallPiece::previewAutoConnectCells(const ThingTemplate *what, const Coord3D &pos, Player *player,
                                          std::vector<std::pair<Int, Int> > &outCells)
{
	outCells.clear();
	if (!wallBuilderConnectOn() || !what || !player || !TheTerrainLogic)
		return;
	const RA3WallPieceModuleData *wd = dataOf(what);
	if (!wd || wd->m_maxSegments <= 0)
		return;
	const Real radius = 2.0f * what->getTemplateGeometryInfo().getMajorRadius() * (Real)wd->m_maxSegments + 1.0f;
	const Real tx = RA3Buildability::gridTranslation();
	std::vector<Object *> cands = wallPiecesNear(player, pos, radius);
	std::sort(cands.begin(), cands.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
	std::vector<Coord3D> pts;
	std::vector<std::pair<Int, Int> > segFoot;
	for (Object *cand : cands)
	{
		if (!wallTemplateConnectsTo(what, wd, cand, player, nullptr))
			continue;
		Int dir = -1;
		if (!wallCheck4DirAlign(pos, *cand->getPosition(), dir))
			continue;
		Real segAngle = 0.0f;
		if (!wallTraceSegments(what, wd, pos, cand, player, nullptr, segAngle, pts))
			continue;
		for (const Coord3D &pt : pts)
		{
			RA3Buildability::footprintCells(what, pt, segAngle, segFoot);
			outCells.insert(outCells.end(), segFoot.begin(), segFoot.end());
		}
	}
	(void)tx;
	std::sort(outCells.begin(), outCells.end());
	outCells.erase(std::unique(outCells.begin(), outCells.end()), outCells.end());
}

void RA3WallPiece::autoConnectPlacedHub(Object *hub, Object *yard)
{
	if (!wallBuilderConnectOn() || !hub)
		return;
	RA3WallPiece *hubWp = of(hub);
	if (!hubWp)
		return;
	const ThingTemplate *what = hub->getTemplate();
	const RA3WallPieceModuleData *wd = hubWp->getRA3WallPieceModuleData();
	Player *player = hub->getControllingPlayer();
	if (!what || !wd || !player || wd->m_maxSegments <= 0)
		return;
	const Coord3D hubPos = *hub->getPosition();
	const Real radius = 2.0f * what->getTemplateGeometryInfo().getMajorRadius() * (Real)wd->m_maxSegments + 1.0f;
	std::vector<Object *> cands = wallPiecesNear(player, hubPos, radius);
	std::sort(cands.begin(), cands.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
	const UnsignedInt costPerPiece = (UnsignedInt)what->calcCostToBuild(player);
	std::vector<Coord3D> pts;
	for (Object *targetHub : cands)
	{
		if (!wallTemplateConnectsTo(what, wd, targetHub, player, hub))
			continue;
		RA3WallPiece *targetWp = of(targetHub);
		if (!targetWp)
			continue;
		Int dir = -1;
		if (!wallCheck4DirAlign(hubPos, *targetHub->getPosition(), dir))
			continue;
		Real segAngle = 0.0f;
		if (!wallTraceSegments(what, wd, hubPos, targetHub, player, hub, segAngle, pts))
			continue;
		const UnsignedInt totalCost = costPerPiece * (UnsignedInt)pts.size();
		if (totalCost > player->getMoney()->countMoney())
			continue;
		std::vector<Object *> spawned;
		spawned.reserve(pts.size());
		for (Coord3D pt : pts)
		{
			TheBuildAssistant->clearForConstruction(what, &pt, segAngle, player);
			Object *seg = TheThingFactory->newObject(what, player->getDefaultTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
			if (!seg)
				continue;
			if (Object::ra3PurchasePriceOn())
				seg->setRA3PurchasePrice((Real)costPerPiece);
			if (yard)
			{
				seg->setProducer(yard);
				seg->setBuilder(yard);
			}
			seg->setPosition(&pt);
			seg->setOrientation(segAngle);
			TheTerrainLogic->flattenTerrain(seg);
			pt.z = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
			seg->setPosition(&pt);
			TheAI->pathfinder()->addObjectToPathfindMap(seg);
			player->onStructureCreated(yard, seg);
			if (RA3StructureUnpackUpdate *unpack = RA3StructureUnpackUpdate::of(seg))
				unpack->begin(yard, 0, RA3StructureUnpackUpdate::RA3_FULLHP_WALL);
			else
				RA3StructureUnpackUpdate::complete(seg, yard);
			if (RA3WallPiece *segWp = of(seg))
				segWp->setSegment(TRUE);
			spawned.push_back(seg);
			hubWp->m_spawnedSegments.push_back(seg->getID());
		}
		if (totalCost > 0)
			player->getMoney()->withdraw(totalCost, FALSE);
		// (0x006E6750 WallBuilderBehav_dispatchChain, E1 + E2): link 4-dir neighbor chain between targetHub, spawned[0..N-1], and hub
		const Int opp = wallOppositeDir(dir);
		if (spawned.empty())
		{
			if (dir >= 0 && dir < 4)
				targetWp->m_neighbors[dir] = hub->getID();
			if (opp >= 0 && opp < 4)
				hubWp->m_neighbors[opp] = targetHub->getID();
		}
		else
		{
			for (size_t idx = 0; idx < spawned.size(); ++idx)
			{
				RA3WallPiece *segWp = of(spawned[idx]);
				if (!segWp)
					continue;
				if (idx == 0)
				{
					if (dir >= 0 && dir < 4)
					{
						targetWp->m_neighbors[dir] = spawned[0]->getID();
						segWp->m_neighbors[dir] = targetHub->getID();
					}
				}
				else if (dir >= 0 && dir < 4)
				{
					segWp->m_neighbors[dir] = spawned[idx - 1]->getID();
				}
				if (idx + 1 == spawned.size())
				{
					if (opp >= 0 && opp < 4)
					{
						hubWp->m_neighbors[opp] = spawned[idx]->getID();
						segWp->m_neighbors[opp] = hub->getID();
					}
				}
				else if (opp >= 0 && opp < 4)
				{
					segWp->m_neighbors[opp] = spawned[idx + 1]->getID();
				}
			}
		}
		// (0x0077DAF0 lines 1296-1297, E1 + E2): both endpoints are hubs (posts), clearing WALL_SEGMENT on targetHub (e.g. T-junction)
		targetWp->setSegment(FALSE);
		hubWp->setSegment(FALSE);
	}
}

void RA3WallPiece::pauseSpawnedSegments()
{
	for (ObjectID id : m_spawnedSegments)
		if (Object *seg = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr)
			if (!seg->isEffectivelyDead())
				if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(seg))
					u->ra3YardPause();
}

void RA3WallPiece::resumeSpawnedSegments()
{
	for (ObjectID id : m_spawnedSegments)
		if (Object *seg = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr)
			if (!seg->isEffectivelyDead())
				if (RA3StructureUnpackUpdate *u = RA3StructureUnpackUpdate::of(seg))
					u->ra3YardResume();
}

void RA3WallPiece::cancelSpawnedSegments()
{
	Object *hub = getObject();
	Player *player = hub ? hub->getControllingPlayer() : nullptr;
	const UnsignedInt cost = (hub && player) ? (UnsignedInt)hub->getTemplate()->calcCostToBuild(player) : 0;
	for (ObjectID id : m_spawnedSegments)
	{
		if (id == INVALID_ID)
			continue;
		Object *seg = TheGameLogic->findObjectByID(id);
		if (seg && !seg->isEffectivelyDead())
		{
			seg->kill(DAMAGE_UNRESISTABLE, DEATH_PRODUCTION_CANCELLED);
			if (player && cost > 0)
				player->getMoney()->deposit(cost, FALSE, FALSE);
		}
	}
	m_spawnedSegments.clear();
}

void RA3WallPiece::wake()
{
	setWakeFrame(getObject(), UPDATE_SLEEP(1));
}

UpdateSleepTime RA3WallPiece::update()
{
	// (segments between posts: this piece and those it joins)
	refreshAround(getObject()->getControllingPlayer(), *getObject()->getPosition(), spacingOf(getObject()->getTemplate()) * 1.5f);
	return UPDATE_SLEEP_FOREVER;
}

void RA3WallPiece::onDie( const DamageInfo * /*damageInfo*/ )
{
	if (wallBuilderConnectOn())
	{
		const ObjectID myId = getObject()->getID();
		Bool hadLinkedNeighbor = FALSE;
		for (Int d = 0; d < 4; ++d)
		{
			const ObjectID nid = m_neighbors[d];
			m_neighbors[d] = INVALID_ID;
			if (nid == INVALID_ID)
				continue;
			hadLinkedNeighbor = TRUE;
			Object *nb = TheGameLogic->findObjectByID(nid);
			RA3WallPiece *nbWp = nb && !nb->isEffectivelyDead() ? of(nb) : nullptr;
			if (!nbWp)
				continue;
			for (Int k = 0; k < 4; ++k)
				if (nbWp->m_neighbors[k] == myId)
					nbWp->m_neighbors[k] = INVALID_ID;
			// A remaining neighbor with <= 1 surviving link becomes a post (hub)
			Int aliveLinks = 0;
			for (Int k = 0; k < 4; ++k)
			{
				if (nbWp->m_neighbors[k] != INVALID_ID)
				{
					Object *other = TheGameLogic->findObjectByID(nbWp->m_neighbors[k]);
					if (other && !other->isEffectivelyDead())
						++aliveLinks;
					else
						nbWp->m_neighbors[k] = INVALID_ID;
				}
			}
			const Bool straightTwo = (aliveLinks == 2) &&
			    ((nbWp->m_neighbors[0] != INVALID_ID && nbWp->m_neighbors[1] != INVALID_ID) ||
			     (nbWp->m_neighbors[2] != INVALID_ID && nbWp->m_neighbors[3] != INVALID_ID));
			if (!straightTwo && nbWp->m_segment)
				nbWp->setSegment(FALSE);
		}
		if (hadLinkedNeighbor)
			return;
	}
	// (it is dead now: its neighbours look again without it)
	refreshAround(getObject()->getControllingPlayer(), *getObject()->getPosition(), spacingOf(getObject()->getTemplate()) * 1.5f);
}

void RA3WallPiece::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
	xfer->xferBool( &m_segment );
}

/** Xfer method
	* Version Info:
	* 1: Initial version: a segment or a post
	* 2: 4-dir neighbors and spawned intermediate wall segments */
void RA3WallPiece::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	UpdateModule::xfer( xfer );
	xfer->xferBool( &m_segment );
	if (version >= 2)
	{
		for (Int i = 0; i < 4; ++i)
			xfer->xferObjectID( &m_neighbors[i] );
		UnsignedShort n = (UnsignedShort)m_spawnedSegments.size();
		xfer->xferUnsignedShort( &n );
		if (xfer->getXferMode() == XFER_LOAD)
			m_spawnedSegments.assign(n, INVALID_ID);
		for (UnsignedShort i = 0; i < n; ++i)
			xfer->xferObjectID( &m_spawnedSegments[i] );
	}
}

void RA3WallPiece::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

// --- RA3BuildingDestruction ----------------------------------------------------------------------

void RA3BuildingDestructionModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	DieModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Item", RA3BuildingDestructionModuleData::parseItem, nullptr, offsetof(RA3BuildingDestructionModuleData, m_items) },
		{ "RA3Debris", RA3BuildingDestructionModuleData::parseDebris, nullptr, offsetof(RA3BuildingDestructionModuleData, m_debris) },
		{ "RA3DebrisPerSecond", INI::parseReal, nullptr, offsetof(RA3BuildingDestructionModuleData, m_debrisPerSecond) },
		{ "RA3DebrisDraw", INI::parseInt, nullptr, offsetof(RA3BuildingDestructionModuleData, m_debrisDraw) },	// (rules 4, E154 12-05, A2)
		{ "RA3FillerMesh", INI::parseAsciiString, nullptr, offsetof(RA3BuildingDestructionModuleData, m_fillerMesh) },	// (Phase 6, 703200 / 6E1C40)
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

/// Item = <bone prefix> <FXList>
void RA3BuildingDestructionModuleData::parseItem(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Item> *items = static_cast<std::vector<Item> *>(store);
	Item item;
	item.bonePrefix = ini->getNextToken();
	if (const char *fx = ini->getNextTokenOrNull())
		item.fx = TheFXListStore ? TheFXListStore->findFXList(fx) : nullptr;
	items->push_back(item);
}

/// (rules 4, E48 11-27, M-31) RA3Debris = <bone prefix> <the debris object, None: none> [<fling velocity>]
void RA3BuildingDestructionModuleData::parseDebris(INI *ini, void * /*instance*/, void *store, const void * /*userData*/)
{
	std::vector<Debris> *all = static_cast<std::vector<Debris> *>(store);
	Debris d;
	d.bonePrefix = ini->getNextToken();
	if (const char *o = ini->getNextTokenOrNull())
	{
		d.object = o;
		if (d.object.compareNoCase("None") == 0)
			d.object.clear();
	}
	if (const char *f = ini->getNextTokenOrNull())
		d.fling = (Real)atof(f);
	all->push_back(d);
}

// OpenCNC (rules 4, E48 11-27, M-31 = base package 2b; claude_docs/base2b_1127.md; R39-01 / R39-02 (r39_result_A.md), E1 +
// t39b / t22g-2 E3) the original's BuildingDestructionBehavior is a damage module too (6E1BA0; C20ED0: 74B900 onDamage,
// 7C3860 onHealing): the building is cut into pieces, one at each bone <BonePrefix>01, 02 ... of each Item (at most 28 an
// Item), set up as it is made (703200), each with its initial health / (pieces + 1); damage goes to the nearest piece with
// health left (from the hit point), the rest of it to the next; a piece emptied breaks and makes its Item's CreationObject
// at its bone (a neutral logic object: an ObjectID), unless the building made one fewer than trunc(15 /
// MaxDebrisCloudsPerSecond) frames ago (7: the piece breaks, no debris, none made later); healing fills the pieces in
// their order and kills the debris of a piece full again, in the same call. GGC_RA3_BUILDING_DEBRIS_OLD=1 (or not rules
// 4): none of it, as before (the pieces are still set up: data only)
static Bool debrisNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BUILDING_DEBRIS_OLD");
	return TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}
/// OpenCNC (rules 4, E154 12-05, the package 10 A2: DRW-9; 703200 / 6E1E20, E1; claude_docs/pkg10_1205.md) the pieces' bones from the
/// draw module the AssociatedModule names (RA3DebrisDraw; none: the first) in its default states (all-zero conditions), in the logic's
/// pose; GGC_RA3_DEBRIS_BONES_OLD=1 (or not rules 4): the Drawable's first module with them in its state now, as before
static Bool debrisBonesNew()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_DEBRIS_BONES_OLD");
	return Pathfinder::ra3Rules4Game() && !(v && v[0] == '1');
}
/// GGC_RA3_DESTRUCTION=1: the pieces set up ([ra3pieces]), broken, healed and their debris ([ra3destruction])
static Bool logDestruction()
{
	const char *v = getenv("GGC_RA3_DESTRUCTION");
	return v && v[0] == '1';
}

/// the hit point of the damage a DamageEffect deals now (HitScope), and for which DamageInfo
static const DamageInfo *s_hitInfo = nullptr;
static Coord3D s_hitAt;

RA3BuildingDestruction::HitScope::HitScope( const DamageInfo *info, const Coord3D &at ) : m_prevInfo(s_hitInfo), m_prevAt(s_hitAt)
{
	s_hitInfo = info;
	s_hitAt = at;
}

RA3BuildingDestruction::HitScope::~HitScope()
{
	s_hitInfo = m_prevInfo;
	s_hitAt = m_prevAt;
}

Bool RA3BuildingDestruction::HitScope::hitPointFor( const DamageInfo *info, Coord3D &out )
{
	if (info != nullptr && info == s_hitInfo)
	{
		out = s_hitAt;
		return TRUE;
	}
	return FALSE;
}

/// the object a weapon centred on its shooter was fired at (AimScope), that weapon and shooter
static const WeaponTemplate *s_aimWeapon = nullptr;
static ObjectID s_aimSource = INVALID_ID;
static ObjectID s_aimed = INVALID_ID;

RA3BuildingDestruction::AimScope::AimScope( const WeaponTemplate *weapon, ObjectID source, ObjectID aimed ) :
	m_prevWeapon(s_aimWeapon), m_prevSource(s_aimSource), m_prevAimed(s_aimed)
{
	s_aimWeapon = weapon;
	s_aimSource = source;
	s_aimed = aimed;
}

RA3BuildingDestruction::AimScope::~AimScope()
{
	s_aimWeapon = m_prevWeapon;
	s_aimSource = m_prevSource;
	s_aimed = m_prevAimed;
}

ObjectID RA3BuildingDestruction::AimScope::aimedFor( const WeaponTemplate *weapon, ObjectID source )
{
	return weapon != nullptr && weapon == s_aimWeapon && source == s_aimSource ? s_aimed : INVALID_ID;
}

RA3BuildingDestruction::RA3BuildingDestruction( Thing *thing, const ModuleData *moduleData ) : DieModule( thing, moduleData )
{
	m_pieceHealth = 0.0f;
	m_nextDebrisFrame = 0;
}

RA3BuildingDestruction::~RA3BuildingDestruction()
{
}

void RA3BuildingDestruction::onDie( const DamageInfo *damageInfo )
{
	if (!isDieApplicable(damageInfo))
		return;
	const Object *obj = getObject();
	const Drawable *draw = obj->getDrawable();
	if (!draw)
		return;
	enum { MAX_BONES = 32 };
	for (const RA3BuildingDestructionModuleData::Item &item : getRA3BuildingDestructionModuleData()->m_items)
	{
		if (!item.fx || item.bonePrefix.isEmpty())
			continue;
		Coord3D bones[MAX_BONES];
		const Int n = draw->getPristineBonePositions(item.bonePrefix.str(), 1, bones, nullptr, MAX_BONES);
		if (getenv("GGC_RA3_DESTRUCTION"))
			fprintf(stderr, "[ra3destruction] %s: %d bones %s\n", obj->getTemplate()->getName().str(), (int)n, item.bonePrefix.str());
		const Matrix3D *mtx = obj->getTransformMatrix();
		for (Int i = 0; i < n; ++i)
		{
			Vector3 local(bones[i].x, bones[i].y, bones[i].z), world;
			Matrix3D::Transform_Vector(*mtx, local, &world);
			Coord3D at;
			at.x = world.X;
			at.y = world.Y;
			at.z = world.Z;
			FXList::doFXPos(item.fx, &at);
		}
	}
}

/** (rules 4, E48, M-31; R39-02 (a), E1: 703200, called by Object_create 4D8420's second module loop (after Object_postCtor;
	* its return 4D84AB), t39b E3: 41 calls, one an object, at its making: the map's at frame 0, the start's construction yard,
	* a building in the frame it is put down; never again) each of the object's RA3BuildingDestruction sets up its pieces */
std::vector<AsciiString> RA3BuildingDestruction::debrisObjectsOf( const ThingTemplate *tt )
{
	std::vector<AsciiString> out;
	if (!tt)
		return out;
	const ModuleInfo &info = tt->getBehaviorModuleInfo();
	for (Int i = 0; i < info.getCount(); ++i)
		if (const RA3BuildingDestructionModuleData *d = dynamic_cast<const RA3BuildingDestructionModuleData *>(info.getNthData(i)))
			for (const RA3BuildingDestructionModuleData::Debris &x : d->m_debris)
				if (x.object.isNotEmpty())
					out.push_back(x.object);
	return out;
}

void RA3BuildingDestruction::setUpPieces( Object *obj )
{
	if (!obj || !TheGlobalData->m_ra3Only)
		return;
	for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		if (RA3BuildingDestruction *d = dynamic_cast<RA3BuildingDestruction *>(*m))
			d->setUp();
}

/** 703200 (debris34, E1): nothing without a Drawable; each Item's bones <prefix>01, 02 ... (at most 28) of the Drawable's
	* model, a piece each (its place and transform in the object's frame); then each piece's health = the body's initial
	* health (InitialHealth, MaxHealth when it has none: body vt+0x50, R39-02 (b); not the max health an upgrade changes) /
	* (pieces + 1): the pieces hold less than the whole, all broken before it dies. (The bones from the model of the
	* Drawable's state now, our RA3ModelDraw's rest pose: the same without graphics) */
void RA3BuildingDestruction::setUp()
{
	m_pieces.clear();
	m_pieceHealth = 0.0f;
	m_nextDebrisFrame = 0;
	const Object *obj = getObject();
	const Drawable *draw = obj->getDrawable();
	const BodyModuleInterface *body = obj->getBodyModule();
	if (!draw || !body)
		return;
	enum { MAX_BONES = 28 };
	const std::vector<RA3BuildingDestructionModuleData::Debris> &items = getRA3BuildingDestructionModuleData()->m_debris;
	for (Int k = 0; k < (Int)items.size(); ++k)
	{
		if (items[k].bonePrefix.isEmpty())
			continue;
		Coord3D pos[MAX_BONES];
		Matrix3D mtx[MAX_BONES];
		// OpenCNC (rules 4, E154 12-05, the package 10 A2: DRW-9) the AssociatedModule's draw module, its default states
		const Int n = debrisBonesNew()
			? draw->ra3DefaultBonePositions(getRA3BuildingDestructionModuleData()->m_debrisDraw, items[k].bonePrefix.str(), pos, mtx, MAX_BONES)
			: draw->getPristineBonePositions(items[k].bonePrefix.str(), 1, pos, mtx, MAX_BONES);
		for (Int b = 0; b < n; ++b)
		{
			Piece p;
			p.item = k;
			p.bone = b + 1;
			p.local = pos[b];
			p.mtx = mtx[b];
			m_pieces.push_back(p);
		}
	}
	m_pieceHealth = body->getInitialHealth() / (Real)(m_pieces.size() + 1);
	for (Piece &p : m_pieces)
		p.health = m_pieceHealth;
	// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 703200 -> 6E1C40, E1) on initial setup all pieces are intact:
	// reset piece bone visibility to shown and hide FillerMesh on the associated draw module (0-CRC client visual).
	if (!m_pieces.empty() && RA3VisualSettings6::drawParityOn() && TheRA3DestructionVisual)
	{
		const RA3BuildingDestructionModuleData *md = getRA3BuildingDestructionModuleData();
		Drawable *mutDraw = const_cast<Drawable *>(draw);
		for (const Piece &p : m_pieces)
		{
			char boneBuf[128];
			snprintf(boneBuf, sizeof(boneBuf), "%s%02d", items[p.item].bonePrefix.str(), (int)p.bone);
			TheRA3DestructionVisual(mutDraw, md->m_debrisDraw, boneBuf, TRUE, TRUE);
		}
		if (md->m_fillerMesh.isNotEmpty())
			TheRA3DestructionVisual(mutDraw, md->m_debrisDraw, md->m_fillerMesh.str(), FALSE, FALSE);
	}
	if (logDestruction() && !m_pieces.empty())
	{
		fprintf(stderr, "[ra3pieces] f=%u %s id=%u: %d pieces of %.4f (initial health %.1f)\n", TheGameLogic->getFrame(),
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (int)m_pieces.size(), m_pieceHealth, body->getInitialHealth());
		for (size_t i = 0; i < m_pieces.size(); ++i)
			fprintf(stderr, "[ra3pieces]   %d: %s%02d at %.2f %.2f %.2f (%.1f from the centre)\n", (int)i,
			        items[m_pieces[i].item].bonePrefix.str(), m_pieces[i].bone, m_pieces[i].local.x, m_pieces[i].local.y, m_pieces[i].local.z,
			        sqrtf(m_pieces[i].local.x * m_pieces[i].local.x + m_pieces[i].local.y * m_pieces[i].local.y + m_pieces[i].local.z * m_pieces[i].local.z));
		fflush(stderr);
	}
}

/** 74B900 -> 72BAC0 (deb39, E1; base2_plan six (1), E2): the hit point (DamageInfo +0x24: HitScope's, else the world's
	* origin) into the object's frame; the amount = the damage after the armour (+0x8C: m_actualDamageDealt, not clipped to the
	* health); 6E1D00 the nearest piece with health left (the squared distance in 3-D, a nearer one only when strictly
	* nearer: the first of equals, in the Items' order then the pieces'); its health less the amount: above 0, done; else 0,
	* it breaks (71BFD0), and what was left over goes on to the next nearest. Only when the health went down (ActiveBody),
	* before onDie: the debris of a killing blow is made before the rubble (R39-01 (b), E1); not while it is sold */
void RA3BuildingDestruction::onDamage( DamageInfo *damageInfo )
{
	if (!damageInfo || m_pieces.empty() || !debrisNew())
		return;
	const Object *obj = getObject();
	// a sale's end (RA3StructureSellUpdate: a death of its own, through kill) breaks no piece: the original's test6 (solo, E3)
	// made 994 right after 993 across the naval yard's sale (f1943; its DieMux takes SUICIDED). STAND-IN: how the
	// original's sale ends without hurting the pieces is not known
	if (obj->testStatus(OBJECT_STATUS_SOLD))
		return;
	Vector3 world(0.0f, 0.0f, 0.0f), local;
	if (damageInfo == s_hitInfo)
		world.Set(s_hitAt.x, s_hitAt.y, s_hitAt.z);
	Matrix3D::Inverse_Transform_Vector(*obj->getTransformMatrix(), world, &local);
	Real amount = damageInfo->out.m_actualDamageDealt;
	for (;;)
	{
		Int best = -1;
		Real bestD2 = 0.0f;
		for (Int i = 0; i < (Int)m_pieces.size(); ++i)
		{
			const Piece &p = m_pieces[i];
			if (!(p.health > 0.0f))
				continue;
			const Real dx = p.local.x - local.X, dy = p.local.y - local.Y, dz = p.local.z - local.Z;
			const Real d2 = dx * dx + dy * dy + dz * dz;
			if (best < 0 || bestD2 > d2)
			{
				best = i;
				bestD2 = d2;
			}
		}
		if (best < 0)
			return;
		Piece &p = m_pieces[best];
		const Real left = p.health - amount;
		p.health = left;
		if (left > 0.0f)
			return;
		p.health = 0.0f;
		if (logDestruction())
			fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d/%d broken (hit %.1f %.1f %.1f, here %.1f %.1f %.1f)\n",
			        TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), best, (int)m_pieces.size(),
			        world.X, world.Y, world.Z, local.X, local.Y, local.Z);
		breakPiece(best);
		const Real rest = fabsf(left);
		if (!(rest > 0.0f))
			return;
		amount = rest;
	}
}

/** 71BFD0 (deb39, E1): a piece broken. Before the frame the last debris allowed (now < +0x28): no debris (the piece stays
	* broken, none made later); else 702F90 makes its Item's CreationObject (by its name; none without one) at the piece's
	* bone (the object's transform times the bone's), for no team (R39-02 (c), E1 + E3: the descriptor's team 0; STAND-IN:
	* ours the neutral player's default team), its ObjectID kept in the piece, and the next debris not before now +
	* trunc(1 / MaxDebrisCloudsPerSecond * 15) (fldcw 0xC00: 7 for 2). The FX (client: 71BFD0 plays the Item's FX here) and
	* the fling (the debris' DynamicsDraw) not yet: onDie still plays every Item's FX at every bone (BASE2-16, M-81) */
void RA3BuildingDestruction::breakPiece( Int index )
{
	const RA3BuildingDestructionModuleData *d = getRA3BuildingDestructionModuleData();
	Piece &p = m_pieces[index];
	const UnsignedInt now = TheGameLogic->getFrame();
	Object *obj = getObject();
	// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 71BFD0 lines 514-515 before rate check, E1):
	// hide the broken piece bone (<BonePrefix><NN>, visibility=0) and show FillerMesh (6E1C40(..., 0), 0-CRC).
	if (RA3VisualSettings6::drawParityOn() && TheRA3DestructionVisual)
	{
		if (Drawable *draw = obj->getDrawable())
		{
			char boneBuf[128];
			snprintf(boneBuf, sizeof(boneBuf), "%s%02d", d->m_debris[p.item].bonePrefix.str(), (int)p.bone);
			TheRA3DestructionVisual(draw, d->m_debrisDraw, boneBuf, TRUE, FALSE);
			if (d->m_fillerMesh.isNotEmpty())
				TheRA3DestructionVisual(draw, d->m_debrisDraw, d->m_fillerMesh.str(), FALSE, TRUE);
		}
	}
	if (now < m_nextDebrisFrame)
	{
		if (logDestruction())
			fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d: no debris (the rate: not before %u)\n", now,
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), index, m_nextDebrisFrame);
		return;
	}
	const Real rate = d->m_debrisPerSecond;
	m_nextDebrisFrame = now + (rate > 0.0f ? (UnsignedInt)(Int)(1.0 / (double)rate * 15.0) : 0x80000000u);
	const AsciiString &name = d->m_debris[p.item].object;
	const ThingTemplate *tt = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name, FALSE);
	Player *neutral = ThePlayerList ? ThePlayerList->getNeutralPlayer() : nullptr;
	if (!tt || !neutral)
		return;
	Object *debris = TheThingFactory->newObject(tt, neutral->getDefaultTeam());
	if (!debris)
		return;
	Matrix3D m;
	Matrix3D::Multiply(*obj->getTransformMatrix(), p.mtx, &m);
	debris->setTransformMatrix(&m);
	p.debris = debris->getID();
	if (logDestruction())
	{
		fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d -> debris %s %u at %.2f %.2f %.2f (next %u)\n", now,
		        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), index, tt->getName().str(), (unsigned)p.debris,
		        debris->getPosition()->x, debris->getPosition()->y, debris->getPosition()->z, m_nextDebrisFrame);
		fflush(stderr);
	}
}

/** 7C3860 -> 7B10B0 (dset39, E1; t39b E3: f4058 an engineer's 2000 in one call, f4164 four pieces in one frame): the
	* amount asked (DamageInfo +0x38: m_amount, not the health it gave); 6D42B0 the first piece (the Items' order, then the
	* pieces') not full: the amount added; full or more: full, 7A0810 (its debris, when it has one still alive, killed:
	* 79EA50's kill; forgotten), and what was over goes on to the next one not full. Only when the health went up
	* (ActiveBody) */
void RA3BuildingDestruction::onHealing( DamageInfo *damageInfo )
{
	if (!damageInfo || m_pieces.empty() || !debrisNew())
		return;
	const Object *obj = getObject();
	Real amount = damageInfo->in.m_amount;
	for (;;)
	{
		Int i = 0;
		while (i < (Int)m_pieces.size() && !(m_pieces[i].health < m_pieceHealth))
			++i;
		if (i >= (Int)m_pieces.size())
			return;
		Piece &p = m_pieces[i];
		const Real sum = p.health + amount;
		if (sum < m_pieceHealth)
		{
			p.health = sum;
			return;
		}
		p.health = m_pieceHealth;
		// OpenCNC (Phase 6, GGC_RA3_DRAW_PARITY_P6_OLD: 7A0810 -> 6D4250 -> 6E1C40, E1):
		// restore healed piece bone visibility (1.0f), and once all pieces are back at full health hide FillerMesh again (0-CRC).
		if (RA3VisualSettings6::drawParityOn() && TheRA3DestructionVisual)
		{
			if (Drawable *mutDraw = const_cast<Drawable *>(obj->getDrawable()))
			{
				const RA3BuildingDestructionModuleData *d = getRA3BuildingDestructionModuleData();
				char boneBuf[128];
				snprintf(boneBuf, sizeof(boneBuf), "%s%02d", d->m_debris[p.item].bonePrefix.str(), (int)p.bone);
				TheRA3DestructionVisual(mutDraw, d->m_debrisDraw, boneBuf, TRUE, TRUE);
				if (d->m_fillerMesh.isNotEmpty())
				{
					Bool allIntact = TRUE;
					for (const Piece &q : m_pieces)
					{
						if (q.health < m_pieceHealth)
						{
							allIntact = FALSE;
							break;
						}
					}
					if (allIntact)
						TheRA3DestructionVisual(mutDraw, d->m_debrisDraw, d->m_fillerMesh.str(), FALSE, FALSE);
				}
			}
		}
		const ObjectID had = p.debris;
		Object *debris = had != INVALID_ID ? TheGameLogic->findObjectByID(had) : nullptr;
		if (debris && !debris->isEffectivelyDead())
			debris->kill();
		p.debris = INVALID_ID;
		if (logDestruction())
			fprintf(stderr, "[ra3destruction] f=%u %s id=%u piece %d full again (debris %u%s)\n", TheGameLogic->getFrame(),
			        obj->getTemplate()->getName().str(), (unsigned)obj->getID(), i, (unsigned)had, debris ? " killed" : "");
		amount = sum - m_pieceHealth;
		if (!(amount > 0.0f))
			return;
	}
}

void RA3BuildingDestruction::crc( Xfer *xfer )
{
	DieModule::crc( xfer );
	// (rules 4, E48) its pieces: their health and debris, the next debris' frame
	if (debrisNew())
	{
		for (Piece &p : m_pieces)
		{
			xfer->xferObjectID(&p.debris);
			xfer->xferReal(&p.health);
		}
		xfer->xferUnsignedInt(&m_nextDebrisFrame);
	}
}

/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: (rules 4, E48, M-31) the pieces' health and debris, the next debris' frame */
void RA3BuildingDestruction::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DieModule::xfer( xfer );
	if (version >= 2)
	{
		// (the pieces' places come from the bones again as the object is made: only what changes)
		UnsignedInt count = (UnsignedInt)m_pieces.size();
		xfer->xferUnsignedInt(&count);
		for (UnsignedInt n = 0; n < count; ++n)
		{
			Piece spare;
			Piece &p = n < m_pieces.size() ? m_pieces[n] : spare;
			xfer->xferObjectID(&p.debris);
			xfer->xferReal(&p.health);
		}
		xfer->xferReal(&m_pieceHealth);
		xfer->xferUnsignedInt(&m_nextDebrisFrame);
	}
}

void RA3BuildingDestruction::loadPostProcess()
{
	DieModule::loadPostProcess();
}
