/*
**	Command & Conquer Generals Zero Hour(tm) / OpenCNC
**	Navigation redesign, Phase 2 (P2-2/P2-4): tiled navmesh global layer on Detour.
**	See NavMeshSystem.h.
*/

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/RA3Bridge.h"
#include "GameLogic/AI/NavMesh/NavMeshSystem.h"

#include "Common/Debug.h"
#include "Common/GlobalData.h"
#include "Common/OpenCNCRules.h"
#include "Common/ThingTemplate.h"

#include "GameLogic/AI.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/TerrainLogic.h"

#include <set>
#include <unordered_map>
#include <vector>
#include <stdio.h>
#include <stdlib.h>

#include "Recast.h"
#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"

NavMeshSystem *TheNavMesh = nullptr;

namespace
{
	// Tile granularity: 40x40 pathfind cells = 400x400 world units.
	const Int NAVMESH_TILE_CELLS = 40;
	const Int NAVMESH_POLY_VERTS = 6;	// Detour's most (DT_VERTS_PER_POLYGON)
	const Int NAVMESH_TILES_PER_FRAME = 2;	// rebuild budget per frame (each tile: every size class)
	const Int NAVMESH_MAX_PATH_POLYS = 2048;	// (RA3 survey 2026-11-01: 512 before; GGC_NAVMESH_NODES_OLD=1)
	const Int NAVMESH_MAX_NODES = 8192;	// the search's node pool (2048 before: long paths on the large maps ran out)
	// (GGC_NAVMESH_NODES_OLD=1: the old node pool and path buffer)
	Bool navNodesOld()
	{
		const Bool old = GGC_LOGIC_ENV("GGC_NAVMESH_NODES_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_NODES_OLD")[0] == '1';
		return old;
	}
	const Int NAVMESH_MAX_STRAIGHT = 256;

	// Recast: one voxel a grid cell; the walkable spans are one voxel high at height 0..1
	const float NAVMESH_FLOOR_Y = 1.0f;	// the polygons' height (Detour's y)

	// OpenCNC (Red Alert 3, bridges item 7, 2026-11-08): the bridges' layers in the mesh (claude_docs/bridge_design_draft.md
	// commit 7): each Red Alert 3 bridge's pathfind layer has its own tiles (Detour's tile layer = the pathfind layer),
	// built from the layer's CLEAR cells as the ground's from its, at Detour height 10 x the layer (the ground's at 1: a
	// query's extents, 4, see one layer); off-mesh links both ways join each connect cell of the layer (the grid's way
	// on and off, PathfindLayer) to the ground cell under it; a path's points carry their layers; commit 3's fallback (the
	// grid for a line over a bridge) and the bridge route (findPathOverRA3Bridge) are not used. On by default in rules 4
	// (commit 2: the new physics on; the 5 bridge maps' pf_survey); rules 2 / 3 keep the old way (the user's freeze of
	// 11-02) unless GGC_RA3_BRIDGE_NAVLAYER_ON=1; GGC_RA3_BRIDGE_NAVLAYER_OFF=1: the old way in rules 4 too (no bridge
	// layers in the mesh, the fallback and the route)
	Bool navLayerOn()
	{
		const Bool on = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVLAYER_ON") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVLAYER_ON")[0] == '1';
		if (on)
			return TRUE;
		const Bool off = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVLAYER_OFF") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVLAYER_OFF")[0] == '1';
		return !off && OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS);
	}
	const float NAVMESH_LAYER_STEP = 10.0f;
	// a layer's polygons' Detour height (y); 0 or the ground: the ground's
	float layerY(Int layer)
	{
		return layer > LAYER_GROUND ? NAVMESH_LAYER_STEP * (float)layer + NAVMESH_FLOOR_Y : NAVMESH_FLOOR_Y;
	}
	// the layer of a Detour height (0: the ground)
	Int layerOfY(float y)
	{
		return y < NAVMESH_LAYER_STEP * 0.5f ? 0 : (Int)((y + NAVMESH_LAYER_STEP * 0.5f) / NAVMESH_LAYER_STEP);
	}
	// the layer if it is a Red Alert 3 bridge's (with item 7 on), else 0
	Int ra3BridgeLayer(Int layer)
	{
		if (layer <= LAYER_GROUND || layer > LAYER_LAST || TheTerrainLogic == nullptr || !navLayerOn())
			return 0;
		for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
			if (RA3Bridge::of(b) && (Int)b->getLayer() == layer)
				return layer;
		return 0;
	}
	// a path's point on a layer (0: the ground): its height there, the ground's or the deck's
	void appendNavNode(Path *path, Coord3D pos, Int layer)
	{
		const PathfindLayerEnum l = layer > LAYER_GROUND ? (PathfindLayerEnum)layer : LAYER_GROUND;
		if (TheTerrainLogic == nullptr)
			pos.z = 0.0f;
		else
			pos.z = l == LAYER_GROUND ? TheTerrainLogic->getGroundHeight(pos.x, pos.y) : TheTerrainLogic->getLayerHeight(pos.x, pos.y, l);
		path->appendNode(&pos, l);
	}
	const Int RECAST_WALKABLE_HEIGHT = 2;	// voxels of clearance a span needs (nothing is stacked: always met)
	const Int RECAST_WALKABLE_CLIMB = 1;
	const Int RECAST_MERGE_REGION_AREA = 400;	// small regions are merged into their neighbours (fewer polygons)
	// (C2) isolated pockets smaller than this many cells (between buildings, at a factory's door) are left out: a unit
	// standing in one snapped to it and got a one-polygon partial path (ai6v6: 504 of 631 partial results), so the
	// grid had to search; now it snaps to the nearest polygon of the connected area round it
	const Int RECAST_MIN_REGION_AREA = 16;
	const float RECAST_MAX_ERROR = 1.0f;		// contour simplification, in cells
	// (C2) a connected area smaller than this (in cells) is a pocket: a unit standing in one (between buildings, at
	// its factory's door) is left to the grid, which knows which building it may ignore
	const float NAVMESH_POCKET_CELLS = 400.0f;

	// (C3) land and water in one mesh: Recast area types, Detour polygon flags. A cell within the size class's radius
	// of the other kind is shore: a land unit or a ship keeps its body off the other kind there (as the erosion did
	// when only land was walkable), an amphibious unit goes everywhere
	enum { AREA_LAND = 1, AREA_LAND_SHORE = 2, AREA_WATER = 3, AREA_WATER_SHORE = 4 };
	enum { FLAG_LAND = 1, FLAG_LAND_SHORE = 2, FLAG_WATER = 4, FLAG_WATER_SHORE = 8 };
	const unsigned short s_kindFlags[NavMeshSystem::KINDS] = { FLAG_LAND, FLAG_WATER, FLAG_LAND | FLAG_LAND_SHORE | FLAG_WATER | FLAG_WATER_SHORE };
	unsigned short flagOfArea(unsigned char area)
	{
		switch (area)
		{
			case AREA_LAND: return FLAG_LAND;
			case AREA_LAND_SHORE: return FLAG_LAND_SHORE;
			case AREA_WATER: return FLAG_WATER;
			case AREA_WATER_SHORE: return FLAG_WATER_SHORE;
		}
		return 0;
	}

	const Bool s_stats = []()
	{
		const char *e = getenv("GGC_NAVMESH_STATS");
		return e != nullptr && e[0] != '0';
	}();

	const char *const s_outcomeNames[NavMeshSystem::OUTCOME_COUNT] =
	{
		"served", "no_start", "no_end", "same_poly", "partial", "failed", "to_nearest", "at_end", "bridge_grid",
		"bridge_route"
	};

	// The object's size class: the grid pathfinder's radius in cells (Pathfinder::getRadiusAndCenter, which is
	// protected there; the same arithmetic): 0 for most infantry, 1 for most vehicles, at most 2.
	Int sizeClassOf(const Object *obj)
	{
		if (obj == nullptr)
			return 0;
		// (rules 4) Red Alert 3's width in cells (RA3Pathfinder::ra3PathfindWidthCells; 5 at most, as on the grid): the
		// mesh eroded by (w - 1) / 2. Its widths are even (the unit on a cell corner), which a mesh of cell centres
		// cannot have: a 4-wide one gets the 3-wide one's mesh (one cell, not two, from obstacles), so that a 4-cell gap
		// (a Hammer in a gap of 50) is open as on the grid; a 3-cell gap is open on the mesh too (the grid's path
		// following then has its 4)
		if (const Int w = RA3Pathfinder::ra3PathfindWidthCells(obj))
			return min((min(w, 5) - 1) / 2, (Int)NavMeshSystem::SIZE_CLASSES - 1);
		Real diameter = 2 * obj->getGeometryInfo().getBoundingCircleRadius();
		if (diameter > PATHFIND_CELL_SIZE_F && diameter < 2.0f * PATHFIND_CELL_SIZE_F)
			diameter = 2.0f * PATHFIND_CELL_SIZE_F;
		Int iRadius = REAL_TO_INT_FLOOR(diameter / PATHFIND_CELL_SIZE_F + 0.3f);
		if (iRadius == 0)
			iRadius++;
		iRadius /= 2;
		return min(iRadius, (Int)NavMeshSystem::SIZE_CLASSES - 1);
	}
}

// (bridges item 7) the ground, or a Red Alert 3 bridge's layer (GGC_RA3_BRIDGE_NAVLAYER_OFF=1: the ground only)
Bool NavMeshSystem::layerServed(Int layer)
{
	return layer == LAYER_GROUND || ra3BridgeLayer(layer) != 0;
}

// (C3) which polygons the object may use, by the surfaces its locomotors take: land, water, both; -1: neither (cliffs,
// rubble, air: the grid)
Int NavMeshSystem::kindOf(const Object *obj)
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr)
		return KIND_LAND;
	switch (ai->getLocomotorSetValidSurfaces())
	{
		case LOCOMOTORSURFACE_GROUND: return KIND_LAND;
		case LOCOMOTORSURFACE_WATER: return KIND_WATER;
		case LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_WATER: return KIND_AMPHIBIOUS;
	}
	return -1;
}

// The Detour side (hidden from the engine's headers).
class NavMeshSystem::Impl
{
public:
	dtNavMesh *mesh[SIZE_CLASSES] = {};
	dtNavMeshQuery *query[SIZE_CLASSES] = {};
	std::set<std::pair<Int, Int>> dirtyTiles;	// P2-4: tiles to rebuild (every size class)
	// (C2) the connected areas of each mesh: a polygon's area number, each area's size in cells; worked out again when
	// a tile of that mesh changed (a flood over the polygons' links, tiles and polygons in order: deterministic)
	std::unordered_map<dtPolyRef, Int> component[SIZE_CLASSES][KINDS];
	std::vector<float> componentCells[SIZE_CLASSES][KINDS];
	bool componentsDirty[SIZE_CLASSES][KINDS] = { { true, true, true }, { true, true, true }, { true, true, true } };

	void computeComponents(Int c, Int kind)
	{
		std::unordered_map<dtPolyRef, Int> &component = this->component[c][kind];
		std::vector<float> &componentCells = this->componentCells[c][kind];
		component.clear();
		componentCells.clear();
		componentsDirty[c][kind] = false;
		const unsigned short include = s_kindFlags[kind];
		const dtNavMesh *m = mesh[c];
		if (m == nullptr)
			return;
		const float cs = (float)PATHFIND_CELL_SIZE;
		std::vector<dtPolyRef> stack;
		for (int i = 0; i < m->getMaxTiles(); ++i)
		{
			const dtMeshTile *tile = m->getTile(i);
			if (tile == nullptr || tile->header == nullptr)
				continue;
			const dtPolyRef base = m->getPolyRefBase(tile);
			for (int j = 0; j < tile->header->polyCount; ++j)
			{
				const dtPolyRef seed = base | (dtPolyRef)j;
				if ((tile->polys[j].flags & include) == 0 || component.count(seed) != 0)
					continue;
				const Int id = (Int)componentCells.size();
				float cells = 0;
				component[seed] = id;
				stack.assign(1, seed);
				while (!stack.empty())
				{
					const dtPolyRef ref = stack.back();
					stack.pop_back();
					const dtMeshTile *t = nullptr;
					const dtPoly *poly = nullptr;
					m->getTileAndPolyByRefUnsafe(ref, &t, &poly);
					// (its area: the shoelace formula over its vertices, Detour's x and z)
					float area2 = 0;
					for (int v = 0; v < poly->vertCount; ++v)
					{
						const float *a = &t->verts[poly->verts[v] * 3];
						const float *b = &t->verts[poly->verts[(v + 1) % poly->vertCount] * 3];
						area2 += a[0] * b[2] - b[0] * a[2];
					}
					cells += (area2 < 0 ? -area2 : area2) * 0.5f / (cs * cs);
					for (unsigned int k = poly->firstLink; k != DT_NULL_LINK; k = t->links[k].next)
					{
						const dtPolyRef nei = t->links[k].ref;
						if (nei == 0 || component.count(nei) != 0)
							continue;
						const dtMeshTile *nt = nullptr;
						const dtPoly *np = nullptr;
						m->getTileAndPolyByRefUnsafe(nei, &nt, &np);
						if ((np->flags & include) == 0)
							continue;
						component[nei] = id;
						stack.push_back(nei);
					}
				}
				componentCells.push_back(cells);
			}
		}
	}

	Int componentOf(Int c, Int kind, dtPolyRef ref)
	{
		if (componentsDirty[c][kind])
			computeComponents(c, kind);
		const std::unordered_map<dtPolyRef, Int>::const_iterator it = component[c][kind].find(ref);
		return it == component[c][kind].end() ? -1 : it->second;
	}

	void freeAll()
	{
		for (Int c = 0; c < SIZE_CLASSES; ++c)
		{
			if (query[c] != nullptr)
				dtFreeNavMeshQuery(query[c]);
			if (mesh[c] != nullptr)
				dtFreeNavMesh(mesh[c]);
			query[c] = nullptr;
			mesh[c] = nullptr;
		}
	}
};

//-------------------------------------------------------------------------------------------------
NavMeshSystem::NavMeshSystem()
{
	m_impl = new Impl;
	TheNavMesh = this;
}

//-------------------------------------------------------------------------------------------------
NavMeshSystem::~NavMeshSystem()
{
	TheNavMesh = nullptr;
	m_impl->freeAll();
	delete m_impl;
}

//-------------------------------------------------------------------------------------------------
Bool NavMeshSystem::isEnabled() const
{
	return OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVMESH);
}

//-------------------------------------------------------------------------------------------------
void NavMeshSystem::reset()
{
	if (s_stats && m_built)
		printStats();
	m_impl->freeAll();
	m_impl->dirtyTiles.clear();
	m_built = false;
	m_tileCount = 0;
	m_polyCount = 0;
	m_buildFailures = 0;
	for (Int i = 0; i < OUTCOME_COUNT; ++i)
		m_outcomes[i] = 0;
	for (Int i = 0; i < RA3_ROUTE_MAX_BRIDGES; ++i)
		m_ra3LegBlockedUntil[i] = 0;
	for (Int i = 0; i < 3; ++i)
		m_attack[i] = 0;
}

//-------------------------------------------------------------------------------------------------
void NavMeshSystem::printStats() const
{
	fprintf(stderr, "[navmesh] f%u tiles %d polys %d failures %d; queries:", TheGameLogic ? TheGameLogic->getFrame() : 0u,
		m_tileCount, m_polyCount, m_buildFailures);
	for (Int i = 0; i < OUTCOME_COUNT; ++i)
		fprintf(stderr, " %s=%d", s_outcomeNames[i], m_outcomes[i]);
	fprintf(stderr, "; paths given: land %d water %d amphibious %d; attack: stop=%d nearest=%d grid=%d\n",
		m_servedKind[KIND_LAND], m_servedKind[KIND_WATER], m_servedKind[KIND_AMPHIBIOUS], m_attack[0], m_attack[1],
		m_attack[2]);
	static const char *const kindNames[KINDS] = { "land", "water", "amphibious" };
	for (Int k = 0; k < KINDS; ++k)
	{
		fprintf(stderr, "[navmesh]   %s:", kindNames[k]);
		for (Int i = 0; i < OUTCOME_COUNT; ++i)
			fprintf(stderr, " %s=%d", s_outcomeNames[i], m_outcomesKind[k][i]);
		fprintf(stderr, "\n");
	}
}

//-------------------------------------------------------------------------------------------------
// Builds one tile of one size class's mesh with Recast from the pathfinder grid (the ground layer's CLEAR cells) and
// replaces it in the mesh. Recast's tiled build: the heightfield covers the tile and a border round it, so the regions,
// the erosion and the contours at the tile's edge see the cells beyond it; the polygons are clipped to the tile, their
// edges on the tile's border marked as portals (Detour links them to the neighbouring tiles' when they are added).
//-------------------------------------------------------------------------------------------------
Int NavMeshSystem::buildTile(Int tx, Int ty, Int sizeClass, Int layer)
{
	for (Int k = 0; k < KINDS; ++k)
		m_impl->componentsDirty[sizeClass][k] = true;
	Pathfinder *pf = TheAI->pathfinder();
	const ICoord2D extent = *pf->getExtent();
	const Int cellsX = extent.x + 1;
	const Int cellsY = extent.y + 1;
	const Int cx0 = tx * NAVMESH_TILE_CELLS;
	const Int cy0 = ty * NAVMESH_TILE_CELLS;
	if (cx0 >= cellsX || cy0 >= cellsY)
		return 0;

	const Int radius = sizeClass;		// erosion, in cells
	const Int border = radius + 3;		// as RecastDemo: the walkable radius and a few cells
	const Int size = NAVMESH_TILE_CELLS + 2 * border;
	const float cs = (float)PATHFIND_CELL_SIZE;

	const float bmin[3] = { (cx0 - border) * cs, 0.0f, (cy0 - border) * cs };
	const float bmax[3] = { (cx0 + NAVMESH_TILE_CELLS + border) * cs, layer > 0 ? layerY(layer) + 4.0f : 4.0f,
		(cy0 + NAVMESH_TILE_CELLS + border) * cs };
	// (bridges item 7) a bridge layer's spans at 10 x the layer (the ground's at 0)
	const Int spanMin = layer > 0 ? (Int)(NAVMESH_LAYER_STEP * (float)layer) : 0;

	rcContext ctx(false);
	rcHeightfield *hf = rcAllocHeightfield();
	if (hf == nullptr || !rcCreateHeightfield(&ctx, *hf, size, size, bmin, bmax, cs, 1.0f))
	{
		rcFreeHeightField(hf);
		++m_buildFailures;
		return 0;
	}
	// (C3) 1: land (CLEAR), 2: water (WATER), 0: neither or off the map. GGC_NAVMESH_WATER_OLD=1: land only, as before
	const Bool s_waterOld = GGC_LOGIC_ENV("GGC_NAVMESH_WATER_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_WATER_OLD")[0] == '1';
	auto cellKind = [&](Int gx, Int gy) -> Int
	{
		if (gx < 0 || gy < 0 || gx >= cellsX || gy >= cellsY)
			return 0;
		// (bridges item 7) a bridge layer: its own CLEAR cells (getCell gives the ground's where the layer has none)
		if (layer > 0)
		{
			const PathfindCell *b = pf->getCell((PathfindLayerEnum)layer, gx, gy);
			return b != nullptr && (Int)b->getLayer() == layer && b->getType() == PathfindCell::CELL_CLEAR ? 1 : 0;
		}
		const PathfindCell *c = pf->getCell(LAYER_GROUND, gx, gy);
		if (c == nullptr)
			return 0;
		if (c->getType() == PathfindCell::CELL_CLEAR)
			return 1;
		return c->getType() == PathfindCell::CELL_WATER && !s_waterOld ? 2 : 0;
	};
	Int walkable = 0;
	for (Int z = 0; z < size; ++z)
	{
		for (Int x = 0; x < size; ++x)
		{
			const Int gx = cx0 - border + x;
			const Int gy = cy0 - border + z;
			if (gx < 0 || gy < 0 || gx >= cellsX || gy >= cellsY)
				continue;
			const Int kind = cellKind(gx, gy);
			if (kind == 0)
				continue;
			// (C3) shore: a cell of the other kind within the radius
			Bool shore = FALSE;
			for (Int dy = -radius; dy <= radius && !shore; ++dy)
				for (Int dx = -radius; dx <= radius && !shore; ++dx)
				{
					const Int other = cellKind(gx + dx, gy + dy);
					shore = other != 0 && other != kind;
				}
			const unsigned char area = kind == 1 ? (shore ? AREA_LAND_SHORE : AREA_LAND) : (shore ? AREA_WATER_SHORE : AREA_WATER);
			rcAddSpan(&ctx, *hf, x, z, (unsigned short)spanMin, (unsigned short)(spanMin + 1), area, 1);
			if (x >= border && x < border + NAVMESH_TILE_CELLS && z >= border && z < border + NAVMESH_TILE_CELLS)
				++walkable;
		}
	}
	if (walkable == 0)
	{
		rcFreeHeightField(hf);
		return 0;
	}

	rcCompactHeightfield *chf = rcAllocCompactHeightfield();
	Bool ok = chf != nullptr && rcBuildCompactHeightfield(&ctx, RECAST_WALKABLE_HEIGHT, RECAST_WALKABLE_CLIMB, *hf, *chf);
	rcFreeHeightField(hf);
	if (ok && radius > 0)
		ok = rcErodeWalkableArea(&ctx, radius, *chf);
	if (ok)
		ok = rcBuildDistanceField(&ctx, *chf);
	if (ok)
		ok = rcBuildRegions(&ctx, *chf, border, RECAST_MIN_REGION_AREA, RECAST_MERGE_REGION_AREA);
	rcContourSet *cset = ok ? rcAllocContourSet() : nullptr;
	if (ok)
		ok = cset != nullptr && rcBuildContours(&ctx, *chf, RECAST_MAX_ERROR, 0, *cset);
	rcFreeCompactHeightfield(chf);
	rcPolyMesh *pmesh = ok ? rcAllocPolyMesh() : nullptr;
	if (ok)
		ok = pmesh != nullptr && rcBuildPolyMesh(&ctx, *cset, NAVMESH_POLY_VERTS, *pmesh);
	rcFreeContourSet(cset);
	if (!ok)
	{
		rcFreePolyMesh(pmesh);
		++m_buildFailures;
		DEBUG_LOG(("NavMeshSystem: Recast failed for tile %d,%d class %d", tx, ty, sizeClass));
		return 0;
	}
	const Int polyCount = pmesh->npolys;
	if (polyCount == 0)
	{
		rcFreePolyMesh(pmesh);	// everything eroded away
		return 0;
	}
	for (Int i = 0; i < polyCount; ++i)
		pmesh->flags[i] = flagOfArea(pmesh->areas[i]);	// (C3) land, water, their shores

	dtNavMeshCreateParams tp;
	memset(&tp, 0, sizeof(tp));
	tp.verts = pmesh->verts;
	tp.vertCount = pmesh->nverts;
	tp.polys = pmesh->polys;
	tp.polyAreas = pmesh->areas;
	tp.polyFlags = pmesh->flags;
	tp.polyCount = pmesh->npolys;
	tp.nvp = pmesh->nvp;
	tp.walkableHeight = (float)RECAST_WALKABLE_HEIGHT;
	tp.walkableRadius = radius * cs;
	tp.walkableClimb = (float)RECAST_WALKABLE_CLIMB;
	tp.tileX = tx;
	tp.tileY = ty;
	tp.tileLayer = layer;
	// (bridges item 7) a bridge layer's ways on and off: off-mesh links both ways from each of its connect cells in the
	// tile (the grid's: the layer's cell connects to the ground, PathfindLayer) to the ground cell under it
	std::vector<float> omVerts, omRad;
	std::vector<unsigned short> omFlags;
	std::vector<unsigned char> omAreas, omDir;
	std::vector<unsigned int> omIds;
	if (layer > 0)
	{
		for (Int gy = cy0; gy < min(cy0 + NAVMESH_TILE_CELLS, cellsY); ++gy)
			for (Int gx = cx0; gx < min(cx0 + NAVMESH_TILE_CELLS, cellsX); ++gx)
			{
				const PathfindCell *b = pf->getCell((PathfindLayerEnum)layer, gx, gy);
				if (b == nullptr || (Int)b->getLayer() != layer || b->getConnectLayer() != LAYER_GROUND
					|| b->getType() != PathfindCell::CELL_CLEAR)
					continue;
				const float x = ((float)gx + 0.5f) * cs, y = ((float)gy + 0.5f) * cs;
				const float v[6] = { x, layerY(layer), y, x, NAVMESH_FLOOR_Y, y };
				omVerts.insert(omVerts.end(), v, v + 6);
				omRad.push_back((float)(radius + 1) * cs);
				omFlags.push_back(FLAG_LAND);
				omAreas.push_back(AREA_LAND);
				omDir.push_back(DT_OFFMESH_CON_BIDIR);
				omIds.push_back((unsigned int)(layer * 1000000 + gy * 1000 + gx));
			}
		if (!omRad.empty())
		{
			tp.offMeshConVerts = &omVerts[0];
			tp.offMeshConRad = &omRad[0];
			tp.offMeshConFlags = &omFlags[0];
			tp.offMeshConAreas = &omAreas[0];
			tp.offMeshConDir = &omDir[0];
			tp.offMeshConUserID = &omIds[0];
			tp.offMeshConCount = (int)omRad.size();
		}
	}
	rcVcopy(tp.bmin, pmesh->bmin);
	rcVcopy(tp.bmax, pmesh->bmax);
	tp.cs = cs;
	tp.ch = 1.0f;
	tp.buildBvTree = true;

	unsigned char *data = nullptr;
	int dataSize = 0;
	ok = dtCreateNavMeshData(&tp, &data, &dataSize) && data != nullptr;
	rcFreePolyMesh(pmesh);
	if (!ok)
	{
		++m_buildFailures;	// audit A6: the tile misses from the mesh
		DEBUG_LOG(("NavMeshSystem: dtCreateNavMeshData failed for tile %d,%d class %d", tx, ty, sizeClass));
		return 0;
	}
	dtTileRef ref = 0;
	if (dtStatusFailed(m_impl->mesh[sizeClass]->addTile(data, dataSize, DT_TILE_FREE_DATA, 0, &ref)))
	{
		++m_buildFailures;	// audit A6
		DEBUG_LOG(("NavMeshSystem: addTile failed for tile %d,%d class %d", tx, ty, sizeClass));
		dtFree(data);
		return 0;
	}
	return polyCount;
}

//-------------------------------------------------------------------------------------------------
// (bridges item 7; GGC_RA3_BRIDGE_NAVLAYER_OFF=1: none) the deck tiles of the Red Alert 3 bridges whose bounds (and 3 cells) meet
// this tile, each layer once; their polygon count
//-------------------------------------------------------------------------------------------------
Int NavMeshSystem::buildBridgeTiles(Int tx, Int ty, Int sizeClass)
{
	if (!navLayerOn() || TheTerrainLogic == nullptr)
		return 0;
	const float tileWorld = (float)(NAVMESH_TILE_CELLS * PATHFIND_CELL_SIZE);
	const float margin = 3.0f * (float)PATHFIND_CELL_SIZE;
	Int polys = 0;
	std::set<Int> done;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
	{
		const Int layer = (Int)b->getLayer();
		if (!RA3Bridge::of(b) || layer <= LAYER_GROUND || layer > LAYER_LAST || done.count(layer) != 0)
			continue;
		const Region2D *r = b->getBounds();
		if (r->hi.x + margin < tx * tileWorld || r->lo.x - margin >= (tx + 1) * tileWorld
			|| r->hi.y + margin < ty * tileWorld || r->lo.y - margin >= (ty + 1) * tileWorld)
			continue;
		done.insert(layer);
		const Int p = buildTile(tx, ty, sizeClass, layer);
		if (p > 0)
		{
			++m_tileCount;
			m_polyCount += p;
			polys += p;
		}
	}
	return polys;
}

//-------------------------------------------------------------------------------------------------
void NavMeshSystem::buildIfNeeded()
{
	if (!isEnabled() || TheGameLogic == nullptr || !TheGameLogic->isInGame())
		return;

	if (!m_built)
	{
		// Initial build: the whole map.
		if (TheAI == nullptr || TheAI->pathfinder() == nullptr)
			return;
		Pathfinder *pf = TheAI->pathfinder();
		const ICoord2D extent = *pf->getExtent();
		// A map is loaded (Pathfinder::newMap ran): before that the grid is not
		// allocated and the extent is 0 (the same crash buildTerrainObstacles
		// had). Retry on a later frame.
		if (extent.x <= 0 || extent.y <= 0)
			return;
		const Int cellsX = extent.x + 1;
		const Int cellsY = extent.y + 1;
		const Int tilesX = (cellsX + NAVMESH_TILE_CELLS - 1) / NAVMESH_TILE_CELLS;
		const Int tilesY = (cellsY + NAVMESH_TILE_CELLS - 1) / NAVMESH_TILE_CELLS;

		dtNavMeshParams params;
		const float tileWorld = (float)(NAVMESH_TILE_CELLS * PATHFIND_CELL_SIZE);
		params.orig[0] = 0.0f;
		params.orig[1] = 0.0f;
		params.orig[2] = 0.0f;
		params.tileWidth = tileWorld;
		params.tileHeight = tileWorld;
		// (bridges item 7: the deck tiles, on a map with a Red Alert 3 bridge)
		params.maxTiles = tilesX * tilesY + (navLayerOn() && TheTerrainLogic != nullptr && RA3Bridge::any() ? 256 : 0);
		params.maxPolys = 4096;		// per tile

		for (Int c = 0; c < SIZE_CLASSES; ++c)
		{
			m_impl->mesh[c] = dtAllocNavMesh();
			if (m_impl->mesh[c] == nullptr || dtStatusFailed(m_impl->mesh[c]->init(&params)))
			{
				DEBUG_LOG(("NavMeshSystem: dtNavMesh init failed"));
				reset();
				return;
			}
		}

		for (Int ty = 0; ty < tilesY; ++ty)
			for (Int tx = 0; tx < tilesX; ++tx)
				for (Int c = 0; c < SIZE_CLASSES; ++c)
				{
					const Int polys = buildTile(tx, ty, c);
					if (polys > 0)
					{
						++m_tileCount;
						m_polyCount += polys;
					}
				}

		// (bridges item 7) the decks, once the ground's tiles are there (their off-mesh links land on them)
		if (navLayerOn())
			for (Int ty = 0; ty < tilesY; ++ty)
				for (Int tx = 0; tx < tilesX; ++tx)
					for (Int c = 0; c < SIZE_CLASSES; ++c)
						buildBridgeTiles(tx, ty, c);

		m_built = true;
		DEBUG_LOG(("NavMeshSystem: built %d tiles, %d polygons, %d build failures (map %dx%d cells)", m_tileCount, m_polyCount, m_buildFailures, cellsX, cellsY));
		if (s_stats)
			fprintf(stderr, "[navmesh] built: %dx%d tiles x %d size classes, %d tiles with polygons, %d polygons, %d failures\n",
				tilesX, tilesY, (Int)SIZE_CLASSES, m_tileCount, m_polyCount, m_buildFailures);

		for (Int c = 0; c < SIZE_CLASSES; ++c)
		{
			m_impl->query[c] = dtAllocNavMeshQuery();
			if (m_impl->query[c] == nullptr || dtStatusFailed(m_impl->query[c]->init(m_impl->mesh[c], navNodesOld() ? 2048 : NAVMESH_MAX_NODES)))
			{
				DEBUG_LOG(("NavMeshSystem: dtNavMeshQuery init failed"));
				dtFreeNavMeshQuery(m_impl->query[c]);
				m_impl->query[c] = nullptr;
			}
		}
		return;
	}

	if (s_stats && TheGameLogic != nullptr && TheGameLogic->getFrame() % 900 == 0)
		printStats();

	// P2-4: rebuild a few dirty tiles per frame (every size class of each).
	Int rebuilt = 0;
	while (!m_impl->dirtyTiles.empty() && rebuilt < NAVMESH_TILES_PER_FRAME)
	{
		const auto it = m_impl->dirtyTiles.begin();
		const Int tx = it->first;
		const Int ty = it->second;
		m_impl->dirtyTiles.erase(it);

		for (Int c = 0; c < SIZE_CLASSES; ++c)
		{
			// Replace: drop the old tile, then rebuild from the grid as it is now.
			const dtMeshTile *tile = const_cast<const dtNavMesh *>(m_impl->mesh[c])->getTileAt(tx, ty, 0);
			if (tile != nullptr && tile->header != nullptr)
			{
				m_polyCount -= tile->header->polyCount;
				--m_tileCount;
				m_impl->mesh[c]->removeTile(m_impl->mesh[c]->getTileRef(tile), nullptr, nullptr);
			}
			// (bridges item 7) the deck tiles there too
			if (navLayerOn())
			{
				const dtMeshTile *layers[16];
				const int n = const_cast<const dtNavMesh *>(m_impl->mesh[c])->getTilesAt(tx, ty, layers, 16);
				std::vector<dtTileRef> drop;
				for (int k = 0; k < n; ++k)
					if (layers[k] != nullptr && layers[k]->header != nullptr && layers[k]->header->layer > 0)
					{
						m_polyCount -= layers[k]->header->polyCount;
						--m_tileCount;
						drop.push_back(m_impl->mesh[c]->getTileRef(layers[k]));
					}
				for (size_t k = 0; k < drop.size(); ++k)
					m_impl->mesh[c]->removeTile(drop[k], nullptr, nullptr);
			}
			const Int polys = buildTile(tx, ty, c);
			if (polys > 0)
			{
				++m_tileCount;
				m_polyCount += polys;
			}
			buildBridgeTiles(tx, ty, c);
		}
		++rebuilt;
	}
}

//-------------------------------------------------------------------------------------------------
// P2-4: the pathfind cells in this range changed (a structure appeared or went
// away, the water moved, ...): the tiles they touch are rebuilt from the grid.
// The erosion and Recast's border reach a few cells into the neighbouring tiles.
//-------------------------------------------------------------------------------------------------
void NavMeshSystem::markDirtyCells(Int x0, Int y0, Int x1, Int y1)
{
	if (!isEnabled() || !m_built)
		return;
	const Int reach = (SIZE_CLASSES - 1) + 3;	// the largest class's border
	const Int tx0 = max(0, x0 - reach) / NAVMESH_TILE_CELLS;
	const Int ty0 = max(0, y0 - reach) / NAVMESH_TILE_CELLS;
	const Int tx1 = (x1 + reach) / NAVMESH_TILE_CELLS;
	const Int ty1 = (y1 + reach) / NAVMESH_TILE_CELLS;
	for (Int ty = ty0; ty <= ty1; ++ty)
		for (Int tx = tx0; tx <= tx1; ++tx)
			m_impl->dirtyTiles.insert(std::make_pair(tx, ty));
}

//-------------------------------------------------------------------------------------------------
// P2-4: mark everything (water level change and such).
//-------------------------------------------------------------------------------------------------
void NavMeshSystem::markAllDirty()
{
	if (!isEnabled() || !m_built)
		return;
	Pathfinder *pf = TheAI->pathfinder();
	const ICoord2D extent = *pf->getExtent();
	const Int tilesX = (extent.x + 1 + NAVMESH_TILE_CELLS - 1) / NAVMESH_TILE_CELLS;
	const Int tilesY = (extent.y + 1 + NAVMESH_TILE_CELLS - 1) / NAVMESH_TILE_CELLS;
	for (Int ty = 0; ty < tilesY; ++ty)
		for (Int tx = 0; tx < tilesX; ++tx)
			m_impl->dirtyTiles.insert(std::make_pair(tx, ty));
}

//-------------------------------------------------------------------------------------------------
// P2-3: Detour straight-line path as the engine's Path. World (x, y-plane, z-up)
// maps to Detour's (x, y=height, z=y-plane); the mesh is flat at NAVMESH_FLOOR_Y.
// Waypoint heights come from the terrain so units stay glued to the ground.
// (C2) A goal in another connected area than the unit: the path goes to the
// point of the unit's area nearest the goal (Detour's partial result), and
// *toNearest says so (the caller tries again later, as with the grid's closest
// path). A unit in a pocket (a small area, or just out of its factory) and a
// path longer than NAVMESH_MAX_PATH_POLYS go to the grid pathfinder: before, every
// unreachable goal did, and its closest-path search was the worst frame of ai6v6.
//-------------------------------------------------------------------------------------------------
// (RA3 survey, 2026-11-01) links a path's nodes as its optimized path, which is what the units follow
// (Path::computePointOnPath walks the optimized links only). appendNode links a node only when the path is already marked
// optimized, and these paths were marked after their nodes were added: so they had no links, and a unit drove straight at
// the path's last point past every corner (onto cliffs, into the side of buildings). GGC_NAVMESH_LINK_OLD=1: as before
void NavMeshSystem::linkOptimized(Path *path)
{
	const Bool s_old = GGC_LOGIC_ENV("GGC_NAVMESH_LINK_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_LINK_OLD")[0] == '1';
	if (path == nullptr || s_old)
		return;
	for (PathNode *n = path->getFirstNode(); n != nullptr && n->getNext() != nullptr; n = n->getNext())
		n->setNextOptimized(n->getNext());
	path->markOptimized();
}

/// whether the unit gets from a to b by the zones: 6AF940 on Red Alert 3's (GGC_RA3_NAVBRIDGE_REACH_OLD=1, and Command & Conquer 3's
/// games: Zero Hour's zones, which are not made in a SAGE game)
static Bool bridgeReach( const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b )
{
	if (RA3Pathfinder::ra3NavBridgeReachOn())
		return RA3Pathfinder::get()->ra3QuickReach( "navbridge", obj, set, a, b );
	return TheAI->pathfinder()->gzNotedQuick("NavMeshSystem bridges", set, a, b);
}

Path *NavMeshSystem::findPath(const Object *obj, const Coord3D *from, const Coord3D *to, Bool *toNearest)
{
	if (toNearest != nullptr)
		*toNearest = FALSE;
	if (!m_built)
		return nullptr;
	// OpenCNC (Red Alert 3, bridges, commit 3): the navmesh has no bridge layer yet (commit 7): a query whose start, goal
	// or the line between them is on a Red Alert 3 bridge's quadrangle is the old pathfinder's (nullptr: the callers ask
	// the grid, as after every miss; they already do when the unit or the goal is on a bridge's layer).
	// GGC_RA3_BRIDGE_NAVFALLBACK_OFF=1: not (the navmesh's path, over the water or round)
	const Bool s_bridgeFallbackOff = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVFALLBACK_OFF") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVFALLBACK_OFF")[0] == '1';
	// (bridges item 7) the mesh has the bridges' layers: no fallback, no bridge route (GGC_RA3_BRIDGE_NAVLAYER_OFF=1: both)
	const Bool layered = navLayerOn() && TheTerrainLogic != nullptr && RA3Bridge::any();
	if (!layered && !s_bridgeFallbackOff && TheTerrainLogic != nullptr && RA3Bridge::anyCrossesLine(from, to))
		return nullptr;
	const Int startLayer = layered && obj != nullptr ? ra3BridgeLayer((Int)obj->getLayer()) : 0;
	const Int endLayer = layered ? ra3BridgeLayer((Int)TheTerrainLogic->getLayerForDestination(to)) : 0;

	const Int sizeClass = sizeClassOf(obj);
	const Int kind = kindOf(obj);
	if (kind < 0)
		return nullptr;
	dtNavMeshQuery *query = m_impl->query[sizeClass];
	if (query == nullptr)
		return nullptr;

	dtQueryFilter filter;
	filter.setIncludeFlags(s_kindFlags[kind]);
	filter.setExcludeFlags(0);

	// a unit beside a building may stand on a cell the grid marks as the building's, or in a pocket too small to be in
	// the mesh: look up to five cells away
	const float cs = (float)PATHFIND_CELL_SIZE;
	const float extents[3] = { 5.0f * cs, 4.0f, 5.0f * cs };
	const float startPos[3] = { from->x, layerY(startLayer), from->y };
	const Bool s_sameOld = GGC_LOGIC_ENV("GGC_NAVMESH_SAME_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_SAME_OLD")[0] == '1';
	const float endPos[3] = { to->x, layerY(endLayer), to->y };

	dtPolyRef startPoly = 0, endPoly = 0;
	float startPt[3], endPt[3];
	// (C3) a ship in its naval yard, or a unit deep in a building's footprint: look further for its start
	static const float farExtents[3] = { 12.0f * (float)PATHFIND_CELL_SIZE, 4.0f, 12.0f * (float)PATHFIND_CELL_SIZE };
	Bool farStart = FALSE;
	if ((dtStatusFailed(query->findNearestPoly(startPos, extents, &filter, &startPoly, startPt)) || startPoly == 0)
		&& !s_sameOld)
	{
		query->findNearestPoly(startPos, farExtents, &filter, &startPoly, startPt);
		farStart = TRUE;
	}
	if (startPoly == 0)
	{
		++m_outcomes[OUTCOME_NO_START];
		++m_outcomesKind[kind][OUTCOME_NO_START];
		return nullptr;
	}
	// (C3) a goal where the unit cannot go (a ship's on land): the nearest point the far search finds
	Bool farGoal = FALSE;
	if ((dtStatusFailed(query->findNearestPoly(endPos, extents, &filter, &endPoly, endPt)) || endPoly == 0) && !s_sameOld)
	{
		// (a ship's target inland: the water nearest it, up to 40 cells away)
		static const float goalExtents[3] = { 40.0f * (float)PATHFIND_CELL_SIZE, 4.0f, 40.0f * (float)PATHFIND_CELL_SIZE };
		query->findNearestPoly(endPos, goalExtents, &filter, &endPoly, endPt);
		// (RA3 survey, 2026-11-01) a ship sent at a target further inland: the water nearest it up to 150 cells away
		// (before: the grid's closest path, up to 20000 cells a search). GGC_NAVMESH_FARSEA_OLD=1: 40 cells, as before
		const Bool s_farSeaOld = GGC_LOGIC_ENV("GGC_NAVMESH_FARSEA_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_FARSEA_OLD")[0] == '1';
		if (endPoly == 0 && kind == KIND_WATER && !s_farSeaOld)
		{
			static const float seaExtents[3] = { 150.0f * (float)PATHFIND_CELL_SIZE, 4.0f, 150.0f * (float)PATHFIND_CELL_SIZE };
			query->findNearestPoly(endPos, seaExtents, &filter, &endPoly, endPt);
		}
		farGoal = endPoly != 0;
	}
	if (endPoly == 0)
	{
		++m_outcomes[OUTCOME_NO_END];
		++m_outcomesKind[kind][OUTCOME_NO_END];
		return nullptr;
	}
	if (startPoly == endPoly)
	{
		++m_outcomes[OUTCOME_SAME_POLY];
		++m_outcomesKind[kind][OUTCOME_SAME_POLY];
		// (C3) a polygon is convex and all of it may be used: the straight way (before: the grid, which for ships
		// often searched the whole sea). GGC_NAVMESH_SAME_OLD=1: the grid, as before
		// (not when an end was found only by the far search: from inside a building)
		const float near2 = 25.0f * cs * cs;
		if (s_sameOld || dtVdist2DSqr(startPos, startPt) > near2 || (!farGoal && dtVdist2DSqr(endPos, endPt) > near2))
			return nullptr;
		Path *path = Path::create();
		Coord3D pos = *from;
		appendNavNode(path, pos, startLayer);
		pos = *to;
		if (farGoal)
		{
			// (to the nearest point the unit may go to)
			pos.x = endPt[0];
			pos.y = endPt[2];
			if (toNearest != nullptr)
				*toNearest = TRUE;
		}
		appendNavNode(path, pos, farGoal ? layerOfY(endPt[1]) : endLayer);
		++m_servedKind[kind];
		linkOptimized(path);
		return path;
	}

	// (C2) the goal in another connected area: to the nearest point of ours, unless ours is a pocket (or the unit is
	// just out of its factory, standing where the grid lets it ignore the building)
	const Bool s_nearestOld = GGC_LOGIC_ENV("GGC_NAVMESH_NEAREST_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_NEAREST_OLD")[0] == '1';
	const Int startArea = m_impl->componentOf(sizeClass, kind, startPoly);
	const Bool unreachable = startArea >= 0 && startArea != m_impl->componentOf(sizeClass, kind, endPoly);
	// OpenCNC (Red Alert 3, bridge 7 crossing, 2026-11-04): the navmesh has no bridge layer (bridge item 7), so to it the
	// two ends of a Red Alert 3 bridge are in different connected areas, and the test above sees only a way straight over
	// a bridge: a conscript sent from (2525, 1288) to (3407, 4314) on Secret Shrine went to the nearest point, bridge 7's
	// west end, and stayed there. A goal the navmesh cannot reach (in another area, or found only by the far search) on a
	// map with a Red Alert 3 bridge, which the grid's zones (with the bridges' layers) say may be reached, and a route of
	// bridges joins the two areas (findPathOverRA3Bridge): the navmesh to the first bridge's near end, the grid over the
	// bridge (a short search), the navmesh on from its far end; the grid the whole way when a leg is not found. Else (no
	// bridge between them, or the grid cannot reach it either) the navmesh's nearest point, as before. Only maps with a
	// Red Alert 3 bridge (Generals' never). GGC_RA3_BRIDGE_NAVPARTIAL_OFF=1: none of this (the nearest point);
	// GGC_RA3_BRIDGE_NAVROUTE_OFF=1: the grid the whole way whenever the zones say it may be reached
	const Bool s_bridgePartialOff = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVPARTIAL_OFF") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVPARTIAL_OFF")[0] == '1';
	const Bool s_bridgeRouteOff = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVROUTE_OFF") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_NAVROUTE_OFF")[0] == '1';
	if ((unreachable || farGoal) && !layered && !s_bridgePartialOff && TheTerrainLogic != nullptr && RA3Bridge::any()
		&& obj != nullptr && obj->getAI() != nullptr && TheAI != nullptr && TheAI->pathfinder() != nullptr
		&& bridgeReach(obj, obj->getAI()->getPathfindLocoProps(), from, to))
	{
		Path *route = nullptr;
		if (s_bridgeRouteOff)
		{
			++m_outcomes[OUTCOME_BRIDGE_GRID];
			++m_outcomesKind[kind][OUTCOME_BRIDGE_GRID];
			return nullptr;
		}
		if (findPathOverRA3Bridge(obj, from, to, sizeClass, kind, startArea, m_impl->componentOf(sizeClass, kind, endPoly),
			toNearest, &route) != 0)
		{
			const Outcome o = route != nullptr ? OUTCOME_BRIDGE_ROUTE : OUTCOME_BRIDGE_GRID;
			++m_outcomes[o];
			++m_outcomesKind[kind][o];
			return route;
		}
	}
	Bool goNearest = farGoal;
	if (unreachable && !s_nearestOld)
	{
		const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
		// (2026-11-02) a unit ignoring a building counts as in a pocket only when its start was found by the far search
		// (deep in the building) or its goal is near (a dock's short moves): a unit just out of its factory, attack-moving
		// at a goal it cannot reach, went to the grid and searched its whole area (16000 cells, 40 ms, the worst frames of
		// the rules-3 baseline). GGC_NAVMESH_POCKET_OLD=1: any unit ignoring a building, as before
		const Bool s_pocketOld = GGC_LOGIC_ENV("GGC_NAVMESH_POCKET_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_POCKET_OLD")[0] == '1';
		const float near30 = 30.0f * cs;
		const Bool ignoring = ai != nullptr && ai->getIgnoredObstacleID() != INVALID_ID
			&& (s_pocketOld || farStart || dtVdist2DSqr(startPos, endPos) < near30 * near30);
		const Bool pocket = m_impl->componentCells[sizeClass][kind][startArea] < NAVMESH_POCKET_CELLS || ignoring;
		goNearest = !pocket;
	}

	dtPolyRef pathPolys[NAVMESH_MAX_PATH_POLYS];
	int pathCount = 0;
	const dtStatus st = query->findPath(startPoly, endPoly, startPt, endPt, &filter, pathPolys, &pathCount,
		navNodesOld() ? 512 : NAVMESH_MAX_PATH_POLYS);
	Bool cutShort = FALSE;
	if (dtStatusFailed(st) || pathCount <= 0)
	{
		++m_outcomes[OUTCOME_FAILED];
		++m_outcomesKind[kind][OUTCOME_FAILED];
		return nullptr;
	}
	if (goNearest && !dtStatusDetail(st, DT_BUFFER_TOO_SMALL) && !dtStatusDetail(st, DT_OUT_OF_NODES))
	{
		// (the path ends on the polygon Detour found nearest the goal: its point nearest the goal is the end)
		float nearest[3];
		query->closestPointOnPoly(pathPolys[pathCount - 1], endPt, nearest, nullptr);
		dtVcopy(endPt, nearest);
		endPoly = pathPolys[pathCount - 1];
		if (toNearest != nullptr)
			*toNearest = TRUE;
	}
	else if (dtStatusDetail(st, DT_PARTIAL_RESULT) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL) || pathPolys[pathCount - 1] != endPoly)
	{
		++m_outcomes[OUTCOME_PARTIAL];
		++m_outcomesKind[kind][OUTCOME_PARTIAL];
		// (C2 diagnosis) GGC_NAVMESH_STATS=2: why: out of nodes, path too long, or the goal not connected
		static const Bool s_partialLog = getenv("GGC_NAVMESH_STATS") && getenv("GGC_NAVMESH_STATS")[0] == '2';
		if (s_partialLog)
		{
			float lastPt[3] = { 0, 0, 0 };
			query->closestPointOnPoly(pathPolys[pathCount - 1], endPt, lastPt, nullptr);
			const float gapX = lastPt[0] - endPt[0], gapY = lastPt[2] - endPt[2];
			const Int endArea = m_impl->componentOf(sizeClass, kind, endPoly);
			const AIUpdateInterface *pai = obj != nullptr ? obj->getAI() : nullptr;
			fprintf(stderr, "[navpartial] f%u %s kind %d class %d from %.0f %.0f to %.0f %.0f polys %d oon %d small %d gap %.0f goalsnap %.0f"
				" areas %d %d (cells %.0f %.0f) farstart %d startsnap %.0f ignoring %u\n",
				TheGameLogic ? TheGameLogic->getFrame() : 0u, obj ? obj->getTemplate()->getName().str() : "?", kind, sizeClass,
				from->x, from->y, to->x, to->y, pathCount, dtStatusDetail(st, DT_OUT_OF_NODES) ? 1 : 0,
				dtStatusDetail(st, DT_BUFFER_TOO_SMALL) ? 1 : 0, sqrtf(gapX * gapX + gapY * gapY),
				sqrtf((endPt[0] - to->x) * (endPt[0] - to->x) + (endPt[2] - to->y) * (endPt[2] - to->y)),
				startArea, endArea, startArea >= 0 ? m_impl->componentCells[sizeClass][kind][startArea] : -1.0f,
				endArea >= 0 ? m_impl->componentCells[sizeClass][kind][endArea] : -1.0f, farStart ? 1 : 0,
				sqrtf(dtVdist2DSqr(startPos, startPt)), pai != nullptr ? (unsigned)pai->getIgnoredObstacleID() : 0u);
		}
		// (RA3 survey, 2026-11-01) out of nodes or too many polygons (the goal is in the unit's area: a long way on a
		// large map): as far as the search came, the polygon it found nearest the goal, and try again from there (before:
		// the grid, up to 30 ms a search on the 12 players' map). GGC_NAVMESH_PARTIAL_OLD=1: the grid, as before
		const Bool s_partialOld = GGC_LOGIC_ENV("GGC_NAVMESH_PARTIAL_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_PARTIAL_OLD")[0] == '1';
		if (s_partialOld || !(dtStatusDetail(st, DT_OUT_OF_NODES) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL)))
			return nullptr;
		float nearest[3];
		query->closestPointOnPoly(pathPolys[pathCount - 1], endPt, nearest, nullptr);
		dtVcopy(endPt, nearest);
		endPoly = pathPolys[pathCount - 1];
		goNearest = TRUE;
		cutShort = TRUE;
		if (toNearest != nullptr)
			*toNearest = TRUE;
	}

	float straight[3 * NAVMESH_MAX_STRAIGHT];
	int straightCount = 0;
	const dtStatus sst = query->findStraightPath(startPt, endPt, pathPolys, pathCount, straight, nullptr, nullptr,
		&straightCount, NAVMESH_MAX_STRAIGHT);
	// (RA3 survey, 2026-11-01) one point: the unit already stands at the end, most often the nearest point of a goal it
	// cannot reach, gone there and trying again: a path to where it stands (before: the grid, which searched thousands
	// of cells for the same answer at every try). A straight path longer than the buffer: as far as it goes, and try
	// again from there. GGC_NAVMESH_ATEND_OLD=1: the grid for both, as before
	const Bool s_atEndOld = GGC_LOGIC_ENV("GGC_NAVMESH_ATEND_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_ATEND_OLD")[0] == '1';
	if (!s_atEndOld && !dtStatusFailed(sst) && straightCount >= 1
		&& (straightCount < 2 || dtStatusDetail(sst, DT_BUFFER_TOO_SMALL)))
	{
		const Bool cut = straightCount >= 2;
		Path *path = Path::create();
		Coord3D pos = *from;
		appendNavNode(path, pos, startLayer);
		for (Int i = 1; i < straightCount; ++i)
		{
			pos.x = straight[i * 3 + 0];
			pos.y = straight[i * 3 + 2];
			appendNavNode(path, pos, layerOfY(straight[i * 3 + 1]));
		}
		if (!cut)
		{
			// (the end: the goal itself when it may be reached, else the nearest point, where the unit is)
			pos.x = goNearest ? endPt[0] : to->x;
			pos.y = goNearest ? endPt[2] : to->y;
			appendNavNode(path, pos, goNearest ? layerOfY(endPt[1]) : endLayer);
		}
		if (toNearest != nullptr && (goNearest || cut))
			*toNearest = TRUE;
		++m_outcomes[OUTCOME_AT_END];
		++m_outcomesKind[kind][OUTCOME_AT_END];
		++m_servedKind[kind];
		linkOptimized(path);
		return path;
	}
	if (dtStatusFailed(sst) || straightCount < 2 || dtStatusDetail(sst, DT_BUFFER_TOO_SMALL))
	{
		++m_outcomes[OUTCOME_FAILED];
		++m_outcomesKind[kind][OUTCOME_FAILED];
		return nullptr;
	}

	Path *path = Path::create();
	for (Int i = 0; i < straightCount; ++i)
	{
		Coord3D pos;
		Int layer = layerOfY(straight[i * 3 + 1]);	// (bridges item 7: a deck point's layer; else the ground)
		// the first point is where the unit is and the last its goal (not the polygons' nearest points)
		if (i == 0)
		{
			pos.x = from->x;
			pos.y = from->y;
			layer = startLayer;
		}
		else if (i == straightCount - 1 && !goNearest)
		{
			pos.x = to->x;
			pos.y = to->y;
			layer = endLayer;
		}
		else
		{
			pos.x = straight[i * 3 + 0];
			pos.y = straight[i * 3 + 2];	// Detour z = world y
		}
		appendNavNode(path, pos, layer);
	}
	if (!cutShort)
	{
		++m_outcomes[goNearest ? OUTCOME_TO_NEAREST : OUTCOME_SERVED];
		++m_outcomesKind[kind][goNearest ? OUTCOME_TO_NEAREST : OUTCOME_SERVED];
	}
	++m_servedKind[kind];
	// (RA3 survey) GGC_NAVMESH_STATS=3: each path to the nearest point, and why (the goal where the unit cannot stand,
	// or in another connected area)
	static const Bool s_nearLog = getenv("GGC_NAVMESH_STATS") && getenv("GGC_NAVMESH_STATS")[0] == '3';
	if (s_nearLog && goNearest)
		fprintf(stderr, "[navnear] f%u %s %u kind %d class %d from %.0f %.0f to %.0f %.0f end %.0f %.0f far %d other_area %d\n",
			TheGameLogic ? TheGameLogic->getFrame() : 0u, obj ? obj->getTemplate()->getName().str() : "?",
			obj ? (unsigned)obj->getID() : 0u, kind, sizeClass, from->x, from->y, to->x, to->y, endPt[0], endPt[2],
			farGoal ? 1 : 0, unreachable ? 1 : 0);
	linkOptimized(path);
	return path;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (Red Alert 3, bridge 7 crossing, 2026-11-04): see findPath. Each Red Alert 3 bridge joins the areas of the
// navmesh points nearest its two ends (2 cells beyond the ends of its axis, off the deck); a breadth-first search over
// them from the goal's area gives each area its number of bridges to the goal; of the bridges from the start's area
// towards it, the one with the fewest, then the shortest way (start to its near end, its far end to the goal, in straight
// lines). Its path: the navmesh's to the near end, the grid's over the bridge (from end to end), the navmesh's from the
// far end to the goal when that is in the goal's area (else more bridges to go: *toNearest, and the unit asks again
// there). Returns 0 when no route of bridges joins the two areas; 1 with *path the route, or nullptr when a leg was not
// found (the grid the whole way)
Int NavMeshSystem::findPathOverRA3Bridge(const Object *obj, const Coord3D *from, const Coord3D *to, Int sizeClass,
	Int kind, Int startArea, Int endArea, Bool *toNearest, Path **path)
{
	*path = nullptr;
	if (startArea < 0 || endArea < 0 || startArea == endArea)
		return 0;
	dtNavMeshQuery *query = m_impl->query[sizeClass];
	if (query == nullptr)
		return 0;
	dtQueryFilter filter;
	filter.setIncludeFlags(s_kindFlags[kind]);
	filter.setExcludeFlags(0);
	const float cs = (float)PATHFIND_CELL_SIZE;
	const float extents[3] = { 5.0f * cs, 4.0f, 5.0f * cs };
	struct End { Coord3D at; Int area; };
	struct Span { End e[2]; Int ordinal; };
	enum { MAX_SPANS = 64 };
	Span spans[MAX_SPANS];
	Int spanCount = 0;
	const UnsignedInt frameNow = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	Int ordinal = -1;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr && spanCount < MAX_SPANS; b = b->getNext())
	{
		if (!RA3Bridge::of(b))
			continue;
		++ordinal;
		// (its grid leg found nothing a little while ago)
		if (ordinal < RA3_ROUTE_MAX_BRIDGES && m_ra3LegBlockedUntil[ordinal] > frameNow)
			continue;
		BridgeInfo info;
		b->getBridgeInfo(&info);
		const Real dx = info.to.x - info.from.x, dy = info.to.y - info.from.y;
		const Real len = sqrtf(dx * dx + dy * dy);
		if (len < 1.0f)
			continue;
		Span s;
		s.ordinal = ordinal;
		Bool ok = TRUE;
		for (Int k = 0; k < 2 && ok; ++k)
		{
			const Coord3D &p = k == 0 ? info.from : info.to;
			const Real sign = k == 0 ? -1.0f : 1.0f;
			const float pos[3] = { p.x + sign * dx / len * 2.0f * cs, NAVMESH_FLOOR_Y, p.y + sign * dy / len * 2.0f * cs };
			dtPolyRef ref = 0;
			float pt[3];
			if (dtStatusFailed(query->findNearestPoly(pos, extents, &filter, &ref, pt)) || ref == 0)
				ok = FALSE;
			else
			{
				s.e[k].at.x = pt[0];
				s.e[k].at.y = pt[2];
				s.e[k].at.z = TheTerrainLogic->getGroundHeight(pt[0], pt[2]);
				s.e[k].area = m_impl->componentOf(sizeClass, kind, ref);
				ok = s.e[k].area >= 0;
			}
		}
		// (a bridge the grid's zones do not join end to end, for this unit: not one to go over)
		if (ok && s.e[0].area != s.e[1].area
			&& bridgeReach(obj, obj->getAI()->getPathfindLocoProps(), &s.e[0].at, &s.e[1].at))
			spans[spanCount++] = s;
	}
	// (the shortest way: Dijkstra over the start (node 0), the goal (1) and the bridges' ends (2 + 2 i + k); within an area
	// the straight line between two of them, over a bridge its length)
	enum { MAX_NODES = 2 + 2 * MAX_SPANS };
	const Int nodes = 2 + 2 * spanCount;
	Real dist[MAX_NODES];
	Int prev[MAX_NODES];
	Bool done[MAX_NODES];
	auto nodeAt = [&](Int n) -> const Coord3D & { return n == 0 ? *from : n == 1 ? *to : spans[(n - 2) / 2].e[(n - 2) % 2].at; };
	auto nodeArea = [&](Int n) -> Int { return n == 0 ? startArea : n == 1 ? endArea : spans[(n - 2) / 2].e[(n - 2) % 2].area; };
	for (Int n = 0; n < nodes; ++n)
	{
		dist[n] = -1.0f;
		prev[n] = -1;
		done[n] = FALSE;
	}
	dist[0] = 0.0f;
	for (;;)
	{
		Int u = -1;
		for (Int n = 0; n < nodes; ++n)
			if (!done[n] && dist[n] >= 0.0f && (u < 0 || dist[n] < dist[u]))
				u = n;
		if (u < 0 || u == 1)
			break;
		done[u] = TRUE;
		for (Int v = 1; v < nodes; ++v)
		{
			if (done[v] || v == u)
				continue;
			Real w = -1.0f;
			const Coord3D &pu = nodeAt(u), &pv = nodeAt(v);
			const Real straight = sqrtf((pu.x - pv.x) * (pu.x - pv.x) + (pu.y - pv.y) * (pu.y - pv.y));
			if (u >= 2 && v >= 2 && (u - 2) / 2 == (v - 2) / 2)
				w = straight;	// (over the bridge)
			else if (nodeArea(u) == nodeArea(v))
				w = straight;	// (on the navmesh, in one area)
			if (w >= 0.0f && (dist[v] < 0.0f || dist[u] + w < dist[v]))
			{
				dist[v] = dist[u] + w;
				prev[v] = u;
			}
		}
	}
	if (dist[1] < 0.0f)
		return 0;
	// (the bridges on it, in order: two nodes after another that are one bridge's ends)
	Int way[MAX_NODES];
	Int wayCount = 0;
	for (Int n = 1; n >= 0 && wayCount < MAX_NODES; n = prev[n])
		way[wayCount++] = n;	// (goal first)
	Coord3D nears[MAX_SPANS], fars[MAX_SPANS];
	Int ordinals[MAX_SPANS];
	Int bridges = 0;
	for (Int j = wayCount - 1; j >= 1 && bridges < MAX_SPANS; --j)
	{
		const Int n = way[j], m = way[j - 1];
		if (n >= 2 && m >= 2 && (n - 2) / 2 == (m - 2) / 2)
		{
			nears[bridges] = nodeAt(n);
			ordinals[bridges] = spans[(n - 2) / 2].ordinal;
			fars[bridges++] = nodeAt(m);
		}
	}
	if (bridges == 0)
		return 0;
	// (the legs: the grid's from the start, then from each bridge's far end, over the next bridge to its far end (the search
	// goes straight at it); the navmesh's from the last one's far end to the goal)
	static const Bool s_routeLog = getenv("GGC_NAVMESH_STATS") && getenv("GGC_NAVMESH_STATS")[0] == '2';
	Path *route = Path::create();
	Bool cut = FALSE;
	Coord3D at = *from;
	Int crossed = 0;
	auto append = [&](Path *leg, Bool optimizedOnly)
	{
		PathNode *n0 = leg->getFirstNode();
		const Bool opt = optimizedOnly && n0->getNextOptimized() != nullptr;
		if (route->getFirstNode() == nullptr)
			route->appendNode(n0->getPosition(), n0->getLayer());
		for (PathNode *n = opt ? n0->getNextOptimized() : n0->getNext(); n != nullptr; n = opt ? n->getNextOptimized() : n->getNext())
			route->appendNode(n->getPosition(), n->getLayer());
	};
	// (a budget of grid legs a frame, so that many units asking at once do not make one long frame)
	enum { RA3_ROUTE_LEGS_PER_FRAME = 4 };
	static UnsignedInt s_legFrame = 0;
	static Int s_legs = 0;
	if (frameNow != s_legFrame)
	{
		s_legFrame = frameNow;
		s_legs = 0;
	}
	if (s_legs + bridges > RA3_ROUTE_LEGS_PER_FRAME)
	{
		deleteInstance(route);
		return 0;
	}
	const PathfindLocoProps locos = obj->getAI()->getPathfindLocoProps();
	for (Int i = 0; i < bridges && !cut; ++i)
	{
		// (the navmesh's way towards the bridge, as far as APPROACH from its near end: the grid's search starts there, on open
		// ground, and is short)
		const Real APPROACH = 30.0f * PATHFIND_CELL_SIZE_F;
		auto distNear = [&](const Coord3D &p) -> Real { return sqrtf((p.x - nears[i].x) * (p.x - nears[i].x) + (p.y - nears[i].y) * (p.y - nears[i].y)); };
		if (distNear(at) > APPROACH)
		{
			Bool legCut = FALSE;
			Path *leg = findPath(obj, &at, &nears[i], &legCut);
			if (leg != nullptr && leg->getFirstNode() != nullptr)
			{
				Coord3D split = at;
				PathfindLayerEnum splitLayer = LAYER_GROUND;
				Bool found = FALSE;
				PathNode *prevNode = nullptr;
				for (PathNode *n = leg->getFirstNode(); n != nullptr && !found; prevNode = n, n = n->getNext())
				{
					if (distNear(*n->getPosition()) > APPROACH || prevNode == nullptr)
					{
						if (route->getFirstNode() == nullptr || prevNode != nullptr)
							route->appendNode(n->getPosition(), n->getLayer());
						split = *n->getPosition();
						splitLayer = n->getLayer();
						continue;
					}
					// (the point on this segment APPROACH from the near end)
					Coord3D a = *prevNode->getPosition(), b = *n->getPosition();
					for (Int k = 0; k < 12; ++k)
					{
						Coord3D m;
						m.x = 0.5f * (a.x + b.x);
						m.y = 0.5f * (a.y + b.y);
						m.z = 0.5f * (a.z + b.z);
						if (distNear(m) > APPROACH)
							a = m;
						else
							b = m;
					}
					split = a;
					split.z = TheTerrainLogic->getGroundHeight(split.x, split.y);
					route->appendNode(&split, splitLayer);
					found = TRUE;
				}
				if (!found || legCut)
				{
					// (the navmesh's path did not come that near: its end, and ask again there)
					deleteInstance(leg);
					cut = TRUE;
					break;
				}
				at = split;
			}
			const Bool none = leg == nullptr || leg->getFirstNode() == nullptr;
			if (leg != nullptr)
				deleteInstance(leg);
			if (none)
			{
				// (no navmesh way there: not the grid from this far, whose search would be long)
				if (s_routeLog)
					fprintf(stderr, "[navbridge] f%u %u from %.0f %.0f to %.0f %.0f: no navmesh way from %.0f %.0f to the bridge end %.0f %.0f\n",
						frameNow, (unsigned)obj->getID(), from->x, from->y, to->x, to->y, at.x, at.y, nears[i].x, nears[i].y);
				cut = TRUE;
				break;
			}
		}
		// (rules 4, P0-4 aitransport, 2026-11-06) with Red Alert 3's widths (RA3Pathfinder::ra3PathfindWidthCells: even, the
		// unit on a cell corner) the far point, 2 cells beyond the bridge's end, may not take the unit's footprint, and the
		// grid's search gives nothing for a goal it cannot stand on (checkDestination): a conscript never got a leg over
		// bridge 7 and went to the navmesh's nearest point. The leg goes to the nearest point there that takes it
		// (RA3Pathfinder::nearestStandableRA3). GGC_RA3_BRIDGE_LEGFIT_OLD=1: the far point as it is, as before
		const Bool legFitOld = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_LEGFIT_OLD") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_LEGFIT_OLD")[0] == '1';
		Coord3D farAt = fars[i];
		if (!legFitOld && RA3Pathfinder::ra3PathfindWidthCells(obj) != 0)
			RA3Pathfinder::get()->nearestStandableRA3(obj, &farAt);
		// (only a leg the grid's zones join: a search that finds nothing searches its whole area)
		Path *over = nullptr;
		if (bridgeReach(obj, locos, &at, &farAt))
		{
			++s_legs;
			over = RA3Pathfinder::get()->findGridPathRA3(const_cast<Object *>(obj), locos, &at, &farAt);
		}
		if (over == nullptr || over->getFirstNode() == nullptr)
		{
			// (left out for 10 s)
			if (over != nullptr || bridgeReach(obj, locos, &at, &farAt))
				if (ordinals[i] >= 0 && ordinals[i] < RA3_ROUTE_MAX_BRIDGES)
					m_ra3LegBlockedUntil[ordinals[i]] = frameNow + 10 * LOGICFRAMES_PER_SECOND;
			if (s_routeLog)
				fprintf(stderr, "[navbridge] f%u %u from %.0f %.0f to %.0f %.0f: no grid path over the bridge %.0f %.0f - %.0f %.0f\n",
					TheGameLogic ? TheGameLogic->getFrame() : 0u, (unsigned)obj->getID(), from->x, from->y, to->x, to->y,
					nears[i].x, nears[i].y, fars[i].x, fars[i].y);
			if (over != nullptr)
				deleteInstance(over);
			cut = TRUE;
			break;
		}
		append(over, TRUE);
		deleteInstance(over);
		at = farAt;
		++crossed;
	}
	if (!cut)
	{
		Bool legCut = FALSE;
		Path *leg = findPath(obj, &at, to, &legCut);
		if (leg != nullptr && leg->getFirstNode() != nullptr)
			append(leg, FALSE);
		cut = leg == nullptr || leg->getFirstNode() == nullptr || legCut;
		if (leg != nullptr)
			deleteInstance(leg);
	}
	if (crossed == 0)
	{
		// (not even the first bridge: the navmesh's nearest point, as before; not the grid the whole way, whose search
		// would not find it either)
		deleteInstance(route);
		return 0;
	}
	if (toNearest != nullptr)
		*toNearest = cut;
	if (s_routeLog)
		fprintf(stderr, "[navbridge] f%u %s %u from %.0f %.0f to %.0f %.0f: over %d of %d bridges, the first %.0f %.0f - %.0f %.0f%s\n",
			TheGameLogic ? TheGameLogic->getFrame() : 0u, obj->getTemplate()->getName().str(), (unsigned)obj->getID(), from->x,
			from->y, to->x, to->y, crossed, bridges, nears[0].x, nears[0].y, fars[0].x, fars[0].y, cut ? ", ask again there" : "");
	linkOptimized(route);
	*path = route;
	return 1;
}

//-------------------------------------------------------------------------------------------------
Bool NavMeshSystem::findPocketExit(const Object *obj, const Coord3D *from, const Coord3D *to, Coord3D *exit)
{
	if (!m_built || obj == nullptr || from == nullptr || to == nullptr || exit == nullptr)
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	const Object *building = ai != nullptr && ai->getIgnoredObstacleID() != INVALID_ID
		? TheGameLogic->findObjectByID(ai->getIgnoredObstacleID()) : nullptr;
	if (building == nullptr)
		return FALSE;
	const Int sizeClass = sizeClassOf(obj);
	const Int kind = kindOf(obj);
	if (kind < 0)
		return FALSE;
	dtNavMeshQuery *query = m_impl->query[sizeClass];
	if (query == nullptr)
		return FALSE;
	dtQueryFilter filter;
	filter.setIncludeFlags(s_kindFlags[kind]);
	filter.setExcludeFlags(0);
	const float cs = (float)PATHFIND_CELL_SIZE;
	// (as findPath: the start up to five cells away; not a start the far search finds, deep in a building)
	const float extents[3] = { 5.0f * cs, 4.0f, 5.0f * cs };
	const float startPos[3] = { from->x, NAVMESH_FLOOR_Y, from->y };
	const float endPos[3] = { to->x, NAVMESH_FLOOR_Y, to->y };
	dtPolyRef startPoly = 0, endPoly = 0;
	float startPt[3], endPt[3];
	if (dtStatusFailed(query->findNearestPoly(startPos, extents, &filter, &startPoly, startPt)) || startPoly == 0)
		return FALSE;
	if (dtStatusFailed(query->findNearestPoly(endPos, extents, &filter, &endPoly, endPt)) || endPoly == 0)
		return FALSE;
	const Int startArea = m_impl->componentOf(sizeClass, kind, startPoly);
	const Int endArea = m_impl->componentOf(sizeClass, kind, endPoly);
	if (startArea < 0 || endArea < 0 || startArea == endArea
		|| m_impl->componentCells[sizeClass][kind][startArea] >= NAVMESH_POCKET_CELLS)
		return FALSE;
	// round the building, two cells beyond its circle, every 22.5 degrees: the nearest point (to the unit) of the goal's area
	const Coord3D *c = building->getPosition();
	const Real ring = building->getGeometryInfo().getBoundingCircleRadius() + 2.0f * cs;
	const float probe[3] = { 2.0f * cs, 4.0f, 2.0f * cs };
	Bool found = FALSE;
	float best = 0.0f;
	for (Int i = 0; i < 16; ++i)
	{
		const Real a = (Real)i * (PI / 8.0f);
		const float p[3] = { c->x + ring * Cos(a), NAVMESH_FLOOR_Y, c->y + ring * Sin(a) };
		dtPolyRef ref = 0;
		float pt[3];
		if (dtStatusFailed(query->findNearestPoly(p, probe, &filter, &ref, pt)) || ref == 0
			|| m_impl->componentOf(sizeClass, kind, ref) != endArea)
			continue;
		const float d = dtVdist2DSqr(startPos, pt);
		if (!found || d < best)
		{
			found = TRUE;
			best = d;
			exit->x = pt[0];
			exit->y = pt[2];
		}
	}
	if (!found)
		return FALSE;
	exit->z = TheTerrainLogic != nullptr ? TheTerrainLogic->getGroundHeight(exit->x, exit->y) : 0.0f;
	return TRUE;
}
