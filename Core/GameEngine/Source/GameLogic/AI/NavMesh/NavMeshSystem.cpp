/*
**	Command & Conquer Generals Zero Hour(tm) / OpenCNC
**	Navigation redesign, Phase 2 (P2-2/P2-4): tiled navmesh global layer on Detour.
**	See NavMeshSystem.h.
*/

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/AI/NavMesh/NavMeshSystem.h"

#include "Common/Debug.h"
#include "Common/GlobalData.h"
#include "Common/OpenCNCRules.h"
#include "Common/ThingTemplate.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/TerrainLogic.h"

#include <set>
#include <vector>
#include <stdio.h>
#include <stdlib.h>

#include "Recast.h"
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
	const Int NAVMESH_MAX_PATH_POLYS = 512;
	const Int NAVMESH_MAX_STRAIGHT = 256;

	// Recast: one voxel a grid cell; the walkable spans are one voxel high at height 0..1
	const float NAVMESH_FLOOR_Y = 1.0f;	// the polygons' height (Detour's y)
	const Int RECAST_WALKABLE_HEIGHT = 2;	// voxels of clearance a span needs (nothing is stacked: always met)
	const Int RECAST_WALKABLE_CLIMB = 1;
	const Int RECAST_MERGE_REGION_AREA = 400;	// small regions are merged into their neighbours (fewer polygons)
	// (C2) isolated pockets smaller than this many cells (between buildings, at a factory's door) are left out: a unit
	// standing in one snapped to it and got a one-polygon partial path (ai6v6: 504 of 631 partial results), so the
	// grid had to search; now it snaps to the nearest polygon of the connected area round it
	const Int RECAST_MIN_REGION_AREA = 16;
	const float RECAST_MAX_ERROR = 1.0f;		// contour simplification, in cells

	const Bool s_stats = []()
	{
		const char *e = getenv("GGC_NAVMESH_STATS");
		return e != nullptr && e[0] != '0';
	}();

	const char *const s_outcomeNames[NavMeshSystem::OUTCOME_COUNT] =
	{
		"served", "no_start", "no_end", "same_poly", "partial", "failed"
	};

	// The object's size class: the grid pathfinder's radius in cells (Pathfinder::getRadiusAndCenter, which is
	// protected there; the same arithmetic): 0 for most infantry, 1 for most vehicles, at most 2.
	Int sizeClassOf(const Object *obj)
	{
		if (obj == nullptr)
			return 0;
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

// The Detour side (hidden from the engine's headers).
class NavMeshSystem::Impl
{
public:
	dtNavMesh *mesh[SIZE_CLASSES] = {};
	dtNavMeshQuery *query[SIZE_CLASSES] = {};
	std::set<std::pair<Int, Int>> dirtyTiles;	// P2-4: tiles to rebuild (every size class)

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
}

//-------------------------------------------------------------------------------------------------
void NavMeshSystem::printStats() const
{
	fprintf(stderr, "[navmesh] f%u tiles %d polys %d failures %d; queries:", TheGameLogic ? TheGameLogic->getFrame() : 0u,
		m_tileCount, m_polyCount, m_buildFailures);
	for (Int i = 0; i < OUTCOME_COUNT; ++i)
		fprintf(stderr, " %s=%d", s_outcomeNames[i], m_outcomes[i]);
	fprintf(stderr, "\n");
}

//-------------------------------------------------------------------------------------------------
// Builds one tile of one size class's mesh with Recast from the pathfinder grid (the ground layer's CLEAR cells) and
// replaces it in the mesh. Recast's tiled build: the heightfield covers the tile and a border round it, so the regions,
// the erosion and the contours at the tile's edge see the cells beyond it; the polygons are clipped to the tile, their
// edges on the tile's border marked as portals (Detour links them to the neighbouring tiles' when they are added).
//-------------------------------------------------------------------------------------------------
Int NavMeshSystem::buildTile(Int tx, Int ty, Int sizeClass)
{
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
	const float bmax[3] = { (cx0 + NAVMESH_TILE_CELLS + border) * cs, 4.0f, (cy0 + NAVMESH_TILE_CELLS + border) * cs };

	rcContext ctx(false);
	rcHeightfield *hf = rcAllocHeightfield();
	if (hf == nullptr || !rcCreateHeightfield(&ctx, *hf, size, size, bmin, bmax, cs, 1.0f))
	{
		rcFreeHeightField(hf);
		++m_buildFailures;
		return 0;
	}
	Int walkable = 0;
	for (Int z = 0; z < size; ++z)
	{
		for (Int x = 0; x < size; ++x)
		{
			const Int gx = cx0 - border + x;
			const Int gy = cy0 - border + z;
			if (gx < 0 || gy < 0 || gx >= cellsX || gy >= cellsY)
				continue;
			const PathfindCell *c = pf->getCell(LAYER_GROUND, gx, gy);
			if (c == nullptr || c->getType() != PathfindCell::CELL_CLEAR)
				continue;
			rcAddSpan(&ctx, *hf, x, z, 0, 1, RC_WALKABLE_AREA, 1);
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
		pmesh->flags[i] = 1;	// walkable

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
	tp.tileLayer = 0;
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
void NavMeshSystem::buildIfNeeded()
{
	if (!isEnabled())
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
		params.maxTiles = tilesX * tilesY;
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

		m_built = true;
		DEBUG_LOG(("NavMeshSystem: built %d tiles, %d polygons, %d build failures (map %dx%d cells)", m_tileCount, m_polyCount, m_buildFailures, cellsX, cellsY));
		if (s_stats)
			fprintf(stderr, "[navmesh] built: %dx%d tiles x %d size classes, %d tiles with polygons, %d polygons, %d failures\n",
				tilesX, tilesY, (Int)SIZE_CLASSES, m_tileCount, m_polyCount, m_buildFailures);

		for (Int c = 0; c < SIZE_CLASSES; ++c)
		{
			m_impl->query[c] = dtAllocNavMeshQuery();
			if (m_impl->query[c] == nullptr || dtStatusFailed(m_impl->query[c]->init(m_impl->mesh[c], 2048)))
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
			const Int polys = buildTile(tx, ty, c);
			if (polys > 0)
			{
				++m_tileCount;
				m_polyCount += polys;
			}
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
// A goal that cannot be reached (Detour's partial result: the path ends at the
// polygon nearest the goal) or a path longer than NAVMESH_MAX_PATH_POLYS goes to
// the grid pathfinder, which has its own rules for the closest reachable spot.
//-------------------------------------------------------------------------------------------------
Path *NavMeshSystem::findPath(const Object *obj, const Coord3D *from, const Coord3D *to)
{
	if (!m_built)
		return nullptr;

	const Int sizeClass = sizeClassOf(obj);
	dtNavMeshQuery *query = m_impl->query[sizeClass];
	if (query == nullptr)
		return nullptr;

	dtQueryFilter filter;
	filter.setIncludeFlags(1);
	filter.setExcludeFlags(0);

	// a unit beside a building may stand on a cell the grid marks as the building's, or in a pocket too small to be in
	// the mesh: look up to five cells away
	const float cs = (float)PATHFIND_CELL_SIZE;
	const float extents[3] = { 5.0f * cs, 4.0f, 5.0f * cs };
	const float startPos[3] = { from->x, NAVMESH_FLOOR_Y, from->y };
	const float endPos[3] = { to->x, NAVMESH_FLOOR_Y, to->y };

	dtPolyRef startPoly = 0, endPoly = 0;
	float startPt[3], endPt[3];
	if (dtStatusFailed(query->findNearestPoly(startPos, extents, &filter, &startPoly, startPt)) || startPoly == 0)
	{
		++m_outcomes[OUTCOME_NO_START];
		return nullptr;
	}
	if (dtStatusFailed(query->findNearestPoly(endPos, extents, &filter, &endPoly, endPt)) || endPoly == 0)
	{
		++m_outcomes[OUTCOME_NO_END];
		return nullptr;
	}
	if (startPoly == endPoly)
	{
		++m_outcomes[OUTCOME_SAME_POLY];
		return nullptr;	// trivial: the grid's isLinePassable / quick path handles it
	}

	dtPolyRef pathPolys[NAVMESH_MAX_PATH_POLYS];
	int pathCount = 0;
	const dtStatus st = query->findPath(startPoly, endPoly, startPt, endPt, &filter, pathPolys, &pathCount,
		NAVMESH_MAX_PATH_POLYS);
	if (dtStatusFailed(st) || pathCount <= 0)
	{
		++m_outcomes[OUTCOME_FAILED];
		return nullptr;
	}
	if (dtStatusDetail(st, DT_PARTIAL_RESULT) || dtStatusDetail(st, DT_BUFFER_TOO_SMALL) || pathPolys[pathCount - 1] != endPoly)
	{
		++m_outcomes[OUTCOME_PARTIAL];
		// (C2 diagnosis) GGC_NAVMESH_STATS=2: why: out of nodes, path too long, or the goal not connected
		static const Bool s_partialLog = getenv("GGC_NAVMESH_STATS") && getenv("GGC_NAVMESH_STATS")[0] == '2';
		if (s_partialLog)
		{
			float lastPt[3] = { 0, 0, 0 };
			query->closestPointOnPoly(pathPolys[pathCount - 1], endPt, lastPt, nullptr);
			const float gapX = lastPt[0] - endPt[0], gapY = lastPt[2] - endPt[2];
			fprintf(stderr, "[navpartial] f%u %s class %d from %.0f %.0f to %.0f %.0f polys %d oon %d small %d gap %.0f goalsnap %.0f\n",
				TheGameLogic ? TheGameLogic->getFrame() : 0u, obj ? obj->getTemplate()->getName().str() : "?", sizeClass,
				from->x, from->y, to->x, to->y, pathCount, dtStatusDetail(st, DT_OUT_OF_NODES) ? 1 : 0,
				dtStatusDetail(st, DT_BUFFER_TOO_SMALL) ? 1 : 0, sqrtf(gapX * gapX + gapY * gapY),
				sqrtf((endPt[0] - to->x) * (endPt[0] - to->x) + (endPt[2] - to->y) * (endPt[2] - to->y)));
		}
		return nullptr;
	}

	float straight[3 * NAVMESH_MAX_STRAIGHT];
	int straightCount = 0;
	const dtStatus sst = query->findStraightPath(startPt, endPt, pathPolys, pathCount, straight, nullptr, nullptr,
		&straightCount, NAVMESH_MAX_STRAIGHT);
	if (dtStatusFailed(sst) || straightCount < 2 || dtStatusDetail(sst, DT_BUFFER_TOO_SMALL))
	{
		++m_outcomes[OUTCOME_FAILED];
		return nullptr;
	}

	Path *path = newInstance(Path);
	for (Int i = 0; i < straightCount; ++i)
	{
		Coord3D pos;
		// the first point is where the unit is and the last its goal (not the polygons' nearest points)
		if (i == 0)
		{
			pos.x = from->x;
			pos.y = from->y;
		}
		else if (i == straightCount - 1)
		{
			pos.x = to->x;
			pos.y = to->y;
		}
		else
		{
			pos.x = straight[i * 3 + 0];
			pos.y = straight[i * 3 + 2];	// Detour z = world y
		}
		pos.z = TheTerrainLogic != nullptr ? TheTerrainLogic->getGroundHeight(pos.x, pos.y) : 0.0f;
		path->appendNode(&pos, LAYER_GROUND);
	}
	++m_outcomes[OUTCOME_SERVED];
	return path;
}
