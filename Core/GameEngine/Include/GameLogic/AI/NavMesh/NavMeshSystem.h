/*
**	Command & Conquer Generals Zero Hour(tm) / OpenCNC
**	Navigation redesign, Phase 2 (P2-2): tiled navmesh global layer on Detour.
**
**	The map's pathfind grid (a 10-unit cell sampling of the world) is turned
**	into a tiled Detour navmesh, 40x40 cells a tile. Each tile is built with
**	Recast from the grid as it is (OpenCNC batch B1, 2026-10-31): the ground
**	layer's CLEAR cells become one-voxel spans of a flat heightfield, eroded by
**	the size class's radius, partitioned into regions, traced into contours and
**	polygons (Recast's tiled build: a border round the tile, the polygons'
**	shared edges linked, the tile-border edges marked as portals so Detour
**	links the tiles). The first version merged cells into rectangles by hand,
**	without tile coordinates or any links: no path was ever found (pathfinding
**	bugs 2-4 in the project doc "pathfinding group progress check").
**
**	Three size classes, as the grid pathfinder's radius (Pathfinder::
**	getRadiusAndCenter: 0, 1, 2 cells): each its own mesh, eroded by that many
**	cells, so a tank does not get a path through a one-cell gap.
**
**	The mesh is flat (height 0, Detour's y); waypoint heights come from the
**	terrain. Gated by OpenCNCRules::pathPart(PATH_NAVMESH)
**	(FEATURE_NEW_PATHFINDING; -ra3navmesh on one machine; default off).
**	GGC_NAVMESH_STATS=1 prints the queries' outcomes every 900 frames.
*/

#pragma once

#include "Common/GameType.h"

class Object;
class Path;

class NavMeshSystem
{
public:
	enum { SIZE_CLASSES = 3 };	///< the grid pathfinder's radii 0, 1, 2
	/// (C3) which polygons a unit may use: land, water (ships), both (amphibious)
	enum { KIND_LAND = 0, KIND_WATER, KIND_AMPHIBIOUS, KINDS };
	/// the kind by the object's locomotor surfaces; -1: the navmesh does not serve it (cliffs, rubble, air)
	static Int kindOf(const Object *obj);
	/// (RA3 survey) links a path's nodes as its optimized path (what the units follow) and marks it optimized
	static void linkOptimized(Path *path);
	/// (Red Alert 3, bridges item 7) the mesh serves a unit or a goal on this pathfind layer: the ground, and in rules 4 a
	/// Red Alert 3 bridge's layer (its deck tiles; GGC_RA3_BRIDGE_NAVLAYER_OFF / _ON=1: the ground only / also rules 2-3)
	static Bool layerServed(Int layer);

	/// what became of the path queries (GGC_NAVMESH_STATS)
	enum Outcome
	{
		OUTCOME_SERVED = 0,		///< the navmesh gave the path
		OUTCOME_NO_START,		///< no polygon near the start
		OUTCOME_NO_END,			///< no polygon near the goal
		OUTCOME_SAME_POLY,		///< start and goal in one polygon (the grid's quick path handles it)
		OUTCOME_PARTIAL,		///< the goal cannot be reached (or the path is too long): the grid finds the closest way
		OUTCOME_FAILED,			///< Detour failed
		OUTCOME_TO_NEAREST,		///< (C2) the goal in another connected area: a path to the nearest point of the unit's
		OUTCOME_AT_END,			///< (RA3 survey) the unit already at the end (or the straight path cut short): served
		OUTCOME_BRIDGE_GRID,	///< (RA3 bridges) the goal in another area joined by a bridge: the grid the whole way
		OUTCOME_BRIDGE_ROUTE,	///< (RA3 bridges) the same: the navmesh to the bridge, the grid over it, the navmesh on
		OUTCOME_COUNT
	};

	NavMeshSystem();
	~NavMeshSystem();

	/// Zeroes everything (new map).
	void reset();

	/// Builds the ground-layer navmeshes from the pathfinder grid. Flag off or
	/// grid not ready: returns at once. Called lazily (the grid is classified
	/// only after Pathfinder::newMap finishes); afterwards rebuilds a few dirty
	/// tiles a frame.
	void buildIfNeeded();

	/// P2-3: a straight-line waypoint path for this object (its size class)
	/// from the Detour navmesh, as the engine's Path (the caller owns it).
	/// Null: no path (the caller falls back to the grid pathfinder). Height per
	/// waypoint from the terrain. *toNearest (if given): the goal cannot be
	/// reached, the path ends at the nearest point the unit can reach (C2).
	class Path *findPath(const Object *obj, const Coord3D *from, const Coord3D *to, Bool *toNearest = nullptr);

	/// (2026-11-02) a unit just out of its factory (the building it ignores) in a pocket its own base closes in, the goal
	/// in another area: the nearest point just beyond that building from which the goal's area goes on. The caller has
	/// the grid walk it there (through the building, a short search) and the navmesh on from there; before, the grid
	/// searched the whole way (about 18000 cells, 40-50 ms in the rules-3 baseline). FALSE: not that case, or no such point
	Bool findPocketExit(const Object *obj, const Coord3D *from, const Coord3D *to, Coord3D *exit);

	/// P2-4: the pathfind cells in this range changed (structure added/removed,
	/// water moved): the tiles they touch are rebuilt, a few per frame.
	void markDirtyCells(Int x0, Int y0, Int x1, Int y1);

	/// P2-4: rebuild every tile (water level change and such).
	void markAllDirty();

	Bool isEnabled() const;
	Bool isBuilt() const { return m_built; }

	/// Debug stats of the last build (all size classes).
	Int getTileCount() const { return m_tileCount; }
	Int getPolyCount() const { return m_polyCount; }
	/// Audit A6: tiles that could not be built (Recast, dtCreateNavMeshData or
	/// addTile failed). They are missing from the mesh, so watch this number.
	Int getBuildFailures() const { return m_buildFailures; }
	Int getOutcomeCount(Outcome outcome) const { return m_outcomes[outcome]; }
	/// (RA3 survey) the attack paths: 0 stopped at a point to attack from, 1 as near as it goes, 2 left to the grid
	void noteAttack(Int what) { if (what >= 0 && what < 3) ++m_attack[what]; }

private:
	/// OpenCNC (Red Alert 3, bridge 7 crossing): the goal in another area that a Red Alert 3 bridge route joins to the
	/// start's: 0 no route (*path untouched), 1 a route and *path its path (nullptr: the grid's), see findPath
	Int findPathOverRA3Bridge(const Object *obj, const Coord3D *from, const Coord3D *to, Int sizeClass, Int kind,
		Int startArea, Int endArea, Bool *toNearest, class Path **path);
	/// (findPathOverRA3Bridge) the frame until which each Red Alert 3 bridge (in the bridge list's order) is left out of the
	/// routes: its grid leg found nothing
	enum { RA3_ROUTE_MAX_BRIDGES = 64 };
	UnsignedInt m_ra3LegBlockedUntil[RA3_ROUTE_MAX_BRIDGES] = {};
	class Impl;
	Impl *m_impl = nullptr;
	bool m_built = false;
	Int m_tileCount = 0;
	Int m_polyCount = 0;
	Int m_buildFailures = 0;
	Int m_outcomes[OUTCOME_COUNT] = {};
	Int m_servedKind[KINDS] = {};
	Int m_outcomesKind[KINDS][OUTCOME_COUNT] = {};
	Int m_attack[3] = {};

	/// Builds (or replaces) one tile of one size class's mesh from the
	/// pathfinder grid as it is now; returns its polygon count (0: empty tile).
	/// (Red Alert 3, bridges item 7) layer 0: the ground; else a Red Alert 3 bridge's pathfind layer (its deck's tile)
	Int buildTile(Int tx, Int ty, Int sizeClass, Int layer = 0);
	/// (bridges item 7; GGC_RA3_BRIDGE_NAVLAYER_OFF=1: none) the deck tiles of the Red Alert 3 bridges at this tile
	Int buildBridgeTiles(Int tx, Int ty, Int sizeClass);

	void printStats() const;
};

/// The one navmesh system (created by GameLogic::init; see NavMeshSystem.cpp).
extern NavMeshSystem *TheNavMesh;
