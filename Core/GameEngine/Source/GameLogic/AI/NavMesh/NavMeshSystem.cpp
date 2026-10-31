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

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/TerrainLogic.h"

#include <set>
#include <vector>

#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "DetourNavMeshQuery.h"

NavMeshSystem *TheNavMesh = nullptr;

namespace
{
	// Tile granularity: 40x40 pathfind cells = 400x400 world units.
	const Int NAVMESH_TILE_CELLS = 40;
	const Int NAVMESH_POLY_VERTS = 6;	// rectangles need 4; Detour pads to nvp
	const Int NAVMESH_TILES_PER_FRAME = 2;	// rebuild budget per frame

	// A merged walkable rectangle of grid cells (cell coordinates).
	struct Rect
	{
		Int x0, y0, x1, y1;	// inclusive cell bounds
	};
}

// The Detour side (hidden from the engine's headers).
class NavMeshSystem::Impl
{
public:
	dtNavMesh *mesh = nullptr;
	dtNavMeshQuery *query = nullptr;
	std::set<std::pair<Int, Int>> dirtyTiles;	// P2-4: tiles to rebuild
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
	if (m_impl->query != nullptr)
		dtFreeNavMeshQuery(m_impl->query);
	if (m_impl->mesh != nullptr)
		dtFreeNavMesh(m_impl->mesh);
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
	if (m_impl->query != nullptr)
	{
		dtFreeNavMeshQuery(m_impl->query);
		m_impl->query = nullptr;
	}
	if (m_impl->mesh != nullptr)
	{
		dtFreeNavMesh(m_impl->mesh);
		m_impl->mesh = nullptr;
	}
	m_impl->dirtyTiles.clear();
	m_built = false;
	m_tileCount = 0;
	m_polyCount = 0;
	m_buildFailures = 0;
}

//-------------------------------------------------------------------------------------------------
// Builds one tile's data from the pathfinder grid (the walkable CLEAR cells,
// greedily merged into rectangles) and replaces it in the mesh.
//-------------------------------------------------------------------------------------------------
Int NavMeshSystem::buildTile(Int tx, Int ty)
{
	Pathfinder *pf = TheAI->pathfinder();
	const ICoord2D extent = *pf->getExtent();
	const Int cellsX = extent.x + 1;
	const Int cellsY = extent.y + 1;
	const Int cx0 = tx * NAVMESH_TILE_CELLS;
	const Int cy0 = ty * NAVMESH_TILE_CELLS;
	if (cx0 >= cellsX || cy0 >= cellsY)
		return 0;
	const Int cx1 = min(cx0 + NAVMESH_TILE_CELLS, cellsX) - 1;
	const Int cy1 = min(cy0 + NAVMESH_TILE_CELLS, cellsY) - 1;

	// Walkable bitmap of this tile.
	std::vector<Bool> walk((cx1 - cx0 + 1) * (cy1 - cy0 + 1), FALSE);
	Int walkable = 0;
	for (Int y = cy0; y <= cy1; ++y)
		for (Int x = cx0; x <= cx1; ++x)
		{
			const PathfindCell *c = pf->getCell(LAYER_GROUND, x, y);
			const Bool w = c != nullptr && c->getType() == PathfindCell::CELL_CLEAR;
			walk[(y - cy0) * (cx1 - cx0 + 1) + (x - cx0)] = w;
			if (w)
				++walkable;
		}
	if (walkable == 0)
	{
		// An empty tile still replaces whatever was there before.
		return 0;
	}

	// Greedy maximal-rectangle merge of the walkable cells.
	std::vector<Rect> rects;
	const Int w = cx1 - cx0 + 1, h = cy1 - cy0 + 1;
	for (Int y = 0; y < h; ++y)
	{
		for (Int x = 0; x < w; ++x)
		{
			if (!walk[y * w + x])
				continue;
			Int xEnd = x;
			while (xEnd < w && walk[y * w + xEnd])
				++xEnd;
			Int yEnd = y;
			Bool grow = TRUE;
			while (grow && yEnd + 1 < h)
			{
				for (Int xx = x; xx < xEnd; ++xx)
					if (!walk[(yEnd + 1) * w + xx])
					{
						grow = FALSE;
						break;
					}
				if (grow)
					++yEnd;
			}
			rects.push_back({cx0 + x, cy0 + y, cx0 + xEnd - 1, cy0 + yEnd});
			for (Int yy = y; yy <= yEnd; ++yy)
				for (Int xx = x; xx < xEnd; ++xx)
					walk[yy * w + xx] = FALSE;
		}
	}

	// Rectangle corners as quantized ushort voxels from the tile's bmin (cs=1).
	std::vector<unsigned short> verts;
	std::vector<unsigned short> polys;
	std::vector<unsigned short> polyFlags;
	std::vector<unsigned char> polyAreas;
	const float bx = (float)(cx0 * PATHFIND_CELL_SIZE);
	const float by = (float)(cy0 * PATHFIND_CELL_SIZE);
	for (size_t r = 0; r < rects.size(); ++r)
	{
		const Rect &rc = rects[r];
		const float x0 = (float)(rc.x0 * PATHFIND_CELL_SIZE) - bx;
		const float x1 = (float)((rc.x1 + 1) * PATHFIND_CELL_SIZE) - bx;
		const float y0 = (float)(rc.y0 * PATHFIND_CELL_SIZE) - by;
		const float y1 = (float)((rc.y1 + 1) * PATHFIND_CELL_SIZE) - by;
		const unsigned short base = (unsigned short)(verts.size() / 3);
		const float quad[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};	// CCW in xz
		for (Int q = 0; q < 4; ++q)
		{
			verts.push_back((unsigned short)(quad[q][0] + 0.5f));
			verts.push_back(10);	// y (height) 10 voxels above bmin[1]
			verts.push_back((unsigned short)(quad[q][1] + 0.5f));
		}
		unsigned short p[NAVMESH_POLY_VERTS * 2];
		for (Int q = 0; q < NAVMESH_POLY_VERTS; ++q)
			p[q] = q < 4 ? (unsigned short)(base + q) : 0xffff;
		for (Int q = 0; q < NAVMESH_POLY_VERTS; ++q)
			p[NAVMESH_POLY_VERTS + q] = 0xffff;	// border edges: Detour links tiles itself
		for (Int q = 0; q < NAVMESH_POLY_VERTS * 2; ++q)
			polys.push_back(p[q]);
		polyFlags.push_back(1);		// walkable
		polyAreas.push_back(0);		// ground
	}

	dtNavMeshCreateParams tp;
	memset(&tp, 0, sizeof(tp));
	tp.verts = verts.data();
	tp.vertCount = (int)(verts.size() / 3);
	tp.polys = polys.data();
	tp.polyCount = (int)rects.size();
	tp.nvp = NAVMESH_POLY_VERTS;
	tp.polyFlags = polyFlags.data();
	tp.polyAreas = polyAreas.data();
	tp.walkableHeight = 20.0f;
	tp.walkableRadius = 5.0f;
	tp.walkableClimb = 10.0f;
	tp.bmin[0] = (float)(cx0 * PATHFIND_CELL_SIZE);
	tp.bmin[1] = -10.0f;
	tp.bmin[2] = (float)(cy0 * PATHFIND_CELL_SIZE);
	tp.bmax[0] = (float)((cx1 + 1) * PATHFIND_CELL_SIZE);
	tp.bmax[1] = 10.0f;
	tp.bmax[2] = (float)((cy1 + 1) * PATHFIND_CELL_SIZE);
	tp.cs = 1.0f;
	tp.ch = 1.0f;
	tp.buildBvTree = true;

	unsigned char *data = nullptr;
	int dataSize = 0;
	if (!dtCreateNavMeshData(&tp, &data, &dataSize) || data == nullptr)
	{
		++m_buildFailures;	// audit A6: the tile silently misses from the mesh
		DEBUG_LOG(("NavMeshSystem: dtCreateNavMeshData failed for tile %d,%d", tx, ty));
		return 0;
	}
	dtTileRef ref = 0;
	if (dtStatusFailed(m_impl->mesh->addTile(data, dataSize, DT_TILE_FREE_DATA, 0, &ref)))
	{
		++m_buildFailures;	// audit A6
		DEBUG_LOG(("NavMeshSystem: addTile failed for tile %d,%d", tx, ty));
		dtFree(data);
		return 0;
	}
	return (Int)rects.size();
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

		dtNavMeshParams params;
		const float tileWorld = (float)(NAVMESH_TILE_CELLS * PATHFIND_CELL_SIZE);
		params.orig[0] = 0.0f;
		params.orig[1] = 0.0f;
		params.orig[2] = 0.0f;
		params.tileWidth = tileWorld;
		params.tileHeight = tileWorld;
		params.maxTiles = (cellsX / NAVMESH_TILE_CELLS + 2) * (cellsY / NAVMESH_TILE_CELLS + 2);
		params.maxPolys = 4096;

		m_impl->mesh = dtAllocNavMesh();
		if (m_impl->mesh == nullptr || dtStatusFailed(m_impl->mesh->init(&params)))
		{
			DEBUG_LOG(("NavMeshSystem: dtNavMesh init failed"));
			reset();
			return;
		}

		const Int tilesX = (cellsX + NAVMESH_TILE_CELLS - 1) / NAVMESH_TILE_CELLS;
		const Int tilesY = (cellsY + NAVMESH_TILE_CELLS - 1) / NAVMESH_TILE_CELLS;
		for (Int ty = 0; ty < tilesY; ++ty)
			for (Int tx = 0; tx < tilesX; ++tx)
			{
				const Int polys = buildTile(tx, ty);
				if (polys > 0)
				{
					++m_tileCount;
					m_polyCount += polys;
				}
			}

		m_built = true;
		DEBUG_LOG(("NavMeshSystem: built %d tiles, %d polygons, %d build failures (map %dx%d cells)", m_tileCount, m_polyCount, m_buildFailures, cellsX, cellsY));

		m_impl->query = dtAllocNavMeshQuery();
		if (m_impl->query == nullptr || dtStatusFailed(m_impl->query->init(m_impl->mesh, 2048)))
		{
			DEBUG_LOG(("NavMeshSystem: dtNavMeshQuery init failed"));
			dtFreeNavMeshQuery(m_impl->query);
			m_impl->query = nullptr;
		}
		return;
	}

	// P2-4: rebuild a few dirty tiles per frame.
	Int rebuilt = 0;
	while (!m_impl->dirtyTiles.empty() && rebuilt < NAVMESH_TILES_PER_FRAME)
	{
		const auto it = m_impl->dirtyTiles.begin();
		const Int tx = it->first;
		const Int ty = it->second;
		m_impl->dirtyTiles.erase(it);

		// Replace: drop the old tile, then rebuild from the grid as it is now.
		const dtMeshTile *tile = const_cast<const dtNavMesh *>(m_impl->mesh)->getTileAt(tx, ty, 0);
		if (tile != nullptr)
		{
			m_polyCount -= tile->header->polyCount;
			--m_tileCount;
			m_impl->mesh->removeTile(m_impl->mesh->getTileRef(tile), nullptr, nullptr);
		}
		const Int polys = buildTile(tx, ty);
		if (polys > 0)
		{
			++m_tileCount;
			m_polyCount += polys;
		}
		++rebuilt;
	}
}

//-------------------------------------------------------------------------------------------------
// P2-4: the pathfind cells in this range changed (a structure appeared or went
// away, the water moved, ...): the tiles they touch are rebuilt from the grid.
//-------------------------------------------------------------------------------------------------
void NavMeshSystem::markDirtyCells(Int x0, Int y0, Int x1, Int y1)
{
	if (!isEnabled() || !m_built)
		return;
	const Int tx0 = x0 / NAVMESH_TILE_CELLS;
	const Int ty0 = y0 / NAVMESH_TILE_CELLS;
	const Int tx1 = x1 / NAVMESH_TILE_CELLS;
	const Int ty1 = y1 / NAVMESH_TILE_CELLS;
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
	for (Int i = 0; i < m_impl->mesh->getMaxTiles(); ++i)
	{
		const dtMeshTile *tile = const_cast<const dtNavMesh *>(m_impl->mesh)->getTile(i);
		if (tile != nullptr && tile->header != nullptr)
			m_impl->dirtyTiles.insert(std::make_pair(tile->header->x, tile->header->y));
	}
}

//-------------------------------------------------------------------------------------------------
// P2-3: Detour straight-line path as the engine's Path. World (x, y-plane, z-up)
// maps to Detour's (x, y=height, z=y-plane). Waypoint heights come from the
// terrain so units stay glued to the ground.
//-------------------------------------------------------------------------------------------------
Path *NavMeshSystem::findPath(const Coord3D *from, const Coord3D *to)
{
	if (!m_built || m_impl->query == nullptr)
		return nullptr;

	static const float extents[3] = { 50.0f, 50.0f, 50.0f };
	const float startPos[3] = { from->x, from->z, from->y };
	const float endPos[3] = { to->x, to->z, to->y };

	dtPolyRef startPoly = 0, endPoly = 0;
	if (dtStatusFailed(m_impl->query->findNearestPoly(startPos, extents, nullptr, &startPoly, nullptr)) || startPoly == 0)
		return nullptr;
	if (dtStatusFailed(m_impl->query->findNearestPoly(endPos, extents, nullptr, &endPoly, nullptr)) || endPoly == 0)
		return nullptr;
	if (startPoly == endPoly)
		return nullptr;	// trivial: the grid's isLinePassable / quick path handles it

	dtPolyRef pathPolys[128];
	int pathCount = 0;
	if (dtStatusFailed(m_impl->query->findPath(startPoly, endPoly, startPos, endPos, nullptr, pathPolys, &pathCount, 128)) || pathCount <= 0)
		return nullptr;

	float straight[3 * 128];
	int straightCount = 0;
	if (dtStatusFailed(m_impl->query->findStraightPath(startPos, endPos, pathPolys, pathCount, straight, nullptr, nullptr, &straightCount, 128)) || straightCount < 2)
		return nullptr;

	Path *path = newInstance(Path);
	for (Int i = 0; i < straightCount; ++i)
	{
		const float sx = straight[i * 3 + 0];
		const float sy = straight[i * 3 + 2];	// Detour z = world y
		Coord3D pos;
		pos.x = sx;
		pos.y = sy;
		pos.z = TheTerrainLogic != nullptr ? TheTerrainLogic->getGroundHeight(sx, sy) : 0.0f;
		path->appendNode(&pos, LAYER_GROUND);
	}
	return path;
}
