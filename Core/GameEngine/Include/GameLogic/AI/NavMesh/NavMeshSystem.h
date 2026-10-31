/*
**	Command & Conquer Generals Zero Hour(tm) / OpenCNC
**	Navigation redesign, Phase 2 (P2-2): tiled navmesh global layer on Detour.
**
**	See NAVIGATION-REDESIGN.md section 3.1. The map's pathfind grid (a 10-unit
**	cell sampling of the world) is turned into a tiled Detour navmesh: the
**	walkable cells of each 40x40-cell tile are greedily merged into rectangles
**	(maximal-rectangle grid merge), each rectangle one convex polygon, and
**	handed to dtCreateNavMeshData / dtNavMesh::addTile. Detour's runtime builds
**	the tile-to-tile links itself. Gated by OpenCNCRules::pathPart(PATH_NAVMESH)
**	(FEATURE_NEW_PATHFINDING; -ra3navmesh on one machine; default off); the old
**	Pathfinder keeps serving every query until P2-3 switches the interface.
*/

#pragma once

#include "Common/GameType.h"

class NavMeshSystem
{
public:
	NavMeshSystem();
	~NavMeshSystem();

	/// Zeroes everything (new map).
	void reset();

	/// Builds the ground-layer navmesh from the pathfinder grid. Flag off or
	/// grid not ready: returns at once. Called lazily (the grid is classified
	/// only after Pathfinder::newMap finishes).
	void buildIfNeeded();

	/// P2-3: a straight-line waypoint path from the Detour navmesh, as the
	/// engine's Path (the caller owns it). Null: no path (caller falls back to
	/// the grid pathfinder). Height per waypoint from the terrain.
	class Path *findPath(const Coord3D *from, const Coord3D *to);

	/// P2-4: the pathfind cells in this range changed (structure added/removed,
	/// water moved): the tiles they touch are rebuilt, a few per frame.
	void markDirtyCells(Int x0, Int y0, Int x1, Int y1);

	/// P2-4: rebuild every tile (water level change and such).
	void markAllDirty();

	Bool isEnabled() const;
	Bool isBuilt() const { return m_built; }

	/// Debug stats of the last build.
	Int getTileCount() const { return m_tileCount; }
	Int getPolyCount() const { return m_polyCount; }
	/// Audit A6: tiles that could not be built (dtCreateNavMeshData/addTile
	/// failed). They are silently missing from the mesh, so watch this number.
	Int getBuildFailures() const { return m_buildFailures; }

private:
	class Impl;
	Impl *m_impl = nullptr;
	bool m_built = false;
	Int m_tileCount = 0;
	Int m_polyCount = 0;
	Int m_buildFailures = 0;

	/// Builds (or replaces) one tile from the pathfinder grid as it is now;
	/// returns its polygon count (0: empty tile).
	Int buildTile(Int tx, Int ty);
};

/// The one navmesh system (created by GameLogic::init; see NavMeshSystem.cpp).
extern NavMeshSystem *TheNavMesh;
