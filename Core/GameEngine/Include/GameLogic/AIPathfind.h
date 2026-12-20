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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// AIPathfind.h
// AI pathfinding system
// Author: Michael S. Booth, October 2001

#pragma once

#include <vector>	// (OpenCNC push E change 1: the search's heap)

#include "Common/GameType.h"
#include <map>	// (OpenCNC round 25 C b4: the resumed hierarchical searches)
#include <set>	// (OpenCNC e4_r28: the 20-unit route searches kept)
#include <vector>
#include "Common/Snapshot.h"
//#include "GameLogic/Locomotor.h"	// no, do not include this, unless you like long recompiles
#include "GameLogic/LocomotorSet.h"

#include "Pathfinder/Path.h"
#include "Pathfinder/PathfindCell.h"
#include "Pathfinder/PathfindCellInfo.h"
#include "Pathfinder/PathfindCellList.h"
#include "Pathfinder/PathfindConstants.h"
#include "Pathfinder/PathfindLayer.h"
#include "Pathfinder/PathfindZoneManager.h"
#include "Pathfinder/PathNode.h"
#include "Pathfinder/ZoneBlock.h"

class Bridge;
class Object;
class Weapon;
class PathfindZoneManager;
class PathfindCell;

// How close is close enough when moving.

#define PATHFIND_CLOSE_ENOUGH 1.0f
#define PATH_MAX_PRIORITY 0x7FFFFFFF

#define INFANTRY_MOVES_THROUGH_INFANTRY

#if !RETAIL_COMPATIBLE_PATHFINDING
#undef RETAIL_COMPATIBLE_PATHFINDING_ALLOCATION
#endif

  typedef UnsignedShort zoneStorageType;


//----------------------------------------------------------------------------------------------------------

// See GameType.h for
// enum {LAYER_INVALID = 0, LAYER_GROUND = 1, LAYER_TOP=2 };



struct TCheckMovementInfo;

/**
 * The pathfinding services interface provides access to the 3 expensive path find calls:
 * findPath, findClosestPath, and findAttackPath.
 * It is only available to units when their ai interface doPathfind method is called.
 * This allows the pathfinder to spread out the pathfinding over a number of frames
 * when a lot of units are trying to pathfind all at the same time.
 */
class PathfindServicesInterface {
public:
	virtual Path *findPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Coord3D *to )=0;	///< Find a short, valid path between given locations
	/** Find a short, valid path to a location NEAR the to location.
		This succeeds when the destination is unreachable (like inside a building).
		If the destination is unreachable, it will adjust the to point.  */
	virtual Path *findClosestPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies )=0;

	/** Find a short, valid path to a location that obj can attack victim from.  */
	virtual Path *findAttackPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )=0;

	/** Patch to the exiting path from the current position, either because we became blocked,
  or because we had to move off the path to avoid other units. */
	virtual Path *patchPath( const Object *obj, const LocomotorSet& locomotorSet,
		Path *originalPath, Bool blocked ) = 0;

	/** Find a short, valid path to a location that is away from the repulsors.  */
	virtual Path *findSafePath( const Object *obj, const LocomotorSet& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) = 0;

};

/**
 * The Pathfinding engine itself.
 */
class Pathfinder : PathfindServicesInterface, public Snapshot
{
// The following routines are private, but available through the doPathfind callback to aiInterface. jba.
private:
	virtual Path *findPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to) override;	///< Find a short, valid path between given locations
	/** Find a short, valid path to a location NEAR the to location.
		This succeeds when the destination is unreachable (like inside a building).
		If the destination is unreachable, it will adjust the to point.  */
	virtual Path *findClosestPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override;

	/** Find a short, valid path to a location that obj can attack victim from.  */
	virtual Path *findAttackPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon ) override;

	/** Find a short, valid path to a location that is away from the repulsors.  */
	virtual Path *findSafePath( const Object *obj, const LocomotorSet& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) override;

	/** Patch to the exiting path from the current position, either because we became blocked,
  or because we had to move off the path to avoid other units. */
	virtual Path *patchPath( const Object *obj, const LocomotorSet& locomotorSet,
		Path *originalPath, Bool blocked ) override;

public:
	Pathfinder();
	~Pathfinder() ;

	void reset();														///< Reset system in preparation for new map

	// --------------- inherited from Snapshot interface --------------
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	Bool clientSafeQuickDoesPathExist( const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to );  ///< Can we build any path at all between the locations	(terrain & buildings check - fast)
	Bool clientSafeQuickDoesPathExistForUI( const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to );  ///< Can we build any path at all between the locations	(terrain only - fast)
	Bool slowDoesPathExist( Object *obj, const Coord3D *from,
		const Coord3D *to, ObjectID ignoreObject=INVALID_ID );  ///< Can we build any path at all between the locations	(terrain, buildings & units check - slower)

	Bool queueForPath(ObjectID id);	 ///< The object wants to request a pathfind, so put it on the list to process.
	/// OpenCNC (rules 4, P2 LINE_NOW; IDA round 27 786940 -> 7866A0 -> 70D310, E1) a request served at once, outside the
	/// batches (AIUpdateInterface::requestPath, its line going through): its entry in the queue (one not yet served) goes,
	/// then its doPathfind as the queue serves one. False: no AI (nothing done)
	Bool ra3ServeNow(ObjectID id);
	void processPathfindQueue(); ///< Process some or all of the queued pathfinds.
	/// OpenCNC (rules 4, the four-switch package A; r31 trace T6 E3, 6B4C00 / 6B4F90 static): Red Alert 3 serves the queue
	/// twice a frame, after the commands and after the objects' updates; GameLogic::update calls this first batch before the
	/// objects (processPathfindQueue, from AI::update, is then the second). ra3PfTwiceOn: rules 4 and not GGC_RA3_PF_TWICE_OLD=1
	void ra3PathfindFirstBatch();
	static Bool ra3PfTwiceOn();
	/// OpenCNC (P0-5 path cap, rules 4; IDA round 23 23.1): Red Alert 3's per-search cap, partial path and frame budget
	/// (AIPathfind.cpp, before processPathfindQueue). True under rules 4 unless GGC_RA3_PATHCAP_OLD=1
	static Bool ra3PathCapOn();
	/// OpenCNC (rules 4, e14_s56: S6; IDA round 31 A 31.1.4 as the coordinator read it 11-14, E1: 8084B0 ar28.c 185-355,
	/// 786940 pq23.c, 6B0B10 gp27.c) Red Alert 3's rules for asking a path again: AIInternalMoveToState::update's
	/// re-request, requestPath's gate on a special path node, the queue's dedupe. Red Alert 3's ruleset with the new
	/// physics, unless GGC_RA3_REPATH_OLD=1 (Generals', as before)
	static Bool ra3RepathNew();
	/// (path cap) AIUpdateInterface::computePath's main grid search (findPath) may give a partial path (6B26E0)
	void ra3SetWantPartial( Bool want ) { m_ra3WantPartial = want; }
	/// (path cap) the last capped search's path is partial (cut by the cap, or to its best cell); reading clears it
	Bool ra3TakePartial() { const Bool partial = m_ra3LastPartial; m_ra3LastPartial = false; return partial; }
	/// (round 25 C b4) GGC_RA3_HIER_RESUME_OLD=1: a cut hierarchical search starts afresh next time
	static Bool ra3HierResumeOld();
	/// (round 25 C b4) the last hierarchical search for id was cut and saved: an extend is asked for at once (6D9200); read
	/// once
	Bool ra3TakeHierCut( ObjectID id ) { const Bool cut = m_ra3HierCutFor == id && id != INVALID_ID; if (cut) m_ra3HierCutFor = INVALID_ID; return cut; }
	void forceMapRecalculation();	///< Force pathfind map recomputation. If region is given, only that area is recomputed

	/** Returns an aircraft path to the goal.  */
	Path *getAircraftPath( const Object *obj, const Coord3D *to);
	Path *findGroundPath( const Coord3D *from, const Coord3D *to, Int pathRadius,
		Bool crusher);	///< Find a short, valid path of the desired width on the ground.

	void addObjectToPathfindMap( class Object *obj );				///< Classify the given object's cells in the map
	/// OpenCNC (rules 4): Red Alert 3's pathfinding width of the object in our cells (688230), 0: Generals' rule
	static Int ra3PathfindWidthCells( const Object *obj );
	/// OpenCNC (rules 4, M3): getRadiusAndCenter for Red Alert 3's cell queries (RA3PushGame.cpp: 69D240)
	void radiusAndCenterOf( const Object *obj, Int &iRadius, Bool &center ) { getRadiusAndCenter( obj, iRadius, center ); }
	/// OpenCNC (rules 4, F3-3): iterateCellsAlongLine for Red Alert 3's attack view (RA3FsmTable.cpp: 69FED0's walk,
	/// which gives the blocker's id)
	Int ra3CellsAlongLine( const Coord3D &from, const Coord3D &to, PathfindLayerEnum layer,
		Int (*proc)( Pathfinder *, PathfindCell *, PathfindCell *, Int, Int, void * ), void *userData )
		{ return iterateCellsAlongLine( from, to, layer, proc, userData ); }
	/// OpenCNC (rules 4, F3-3b): checkDestination for Red Alert 3's attack spot (RA3FsmTable.cpp: 813540's "the unit
	/// fits")
	Bool ra3CellFits( const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center )
		{ return checkDestination( obj, cellX, cellY, layer, iRadius, center ); }
	/// OpenCNC (P-B PF-08, SPOT20; IDA round 33 R33-11, r33_results_C.md section 2.5, E3) 813540's cell test on Red Alert 3's
	/// 20-unit cells for the attack spot (RA3FsmTable.cpp: 82B560 / 82B7D0): the cell through 696FC0's gate, obj's footprint
	/// there (6AC440 -> 6A6E40 -> 69FCF0's cell types); L: 1 the ground, 2..15 a bridge's layer
	Bool ra3Spot20Fits( const Object *obj, Int X, Int Y, Int L ) const;
	/// (the same) the cell's place (Point_times20 / 68D0F0: an odd footprint the centre, an even 20X + 1) at the layer's height
	Coord3D ra3Spot20Point( const Object *obj, Int X, Int Y, Int L ) const;
	Bool ra3Spot20Cells() const { return !m_ra3Cells.empty(); }
	void removeObjectFromPathfindMap( class Object *obj );	///< De-classify the given object's cells in the map

	void removeUnitFromPathfindMap( Object *obj );	///< De-classify the given mobile unit's cells in the map
	void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer);		///< Update the given mobile unit's cells in the map
	void updateAircraftGoal( Object *obj, const Coord3D *newGoalPos);		///< Update the given aircraft unit's cells in the map
	void removeGoal( Object *obj);		///< Removes the given mobile unit's goal cells in the map
	/// OpenCNC (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-10 / -12, r52_result_TA 4: 6114D0 -> 693A00 with
	/// 6A6E40 / 6D9430 / 6B1B40, E2; t52a p29's eleven aircraft, E3) an aircraft's move end is picked by the units' spiral on Red
	/// Alert 3's cells, a cell fitting when no cell of its n x n box holds ANOTHER aircraft's goal claim (the cell data's +20: nothing
	/// else is looked at), and claimed (n x n) till its next move, its landing or its death. GGC_RA3_AIR_GOAL_SPREAD_OLD=1: none of it
	static Bool ra3AirGoalSpreadOn();
	/// OpenCNC (rules 4, Route 1 R1-4 12-19: AIR_SPREAD_FALLBACK; E266-D4, 6114D0 -> 6D9BC0 -> 693A00 -> 6ACF10 -> 6B1B40, E2)
	/// when the 400-cell spiral exhausts its budget, 6ACF10 snaps by odd/even footprint (3x3 scan) and 6B1B40 still claims list 2 (+20).
	/// GGC_RA3_AIR_SPREAD_FALLBACK_OLD=1: returns FALSE unclaimed, as before
	static Bool ra3AirSpreadFallbackOn();
	/// OpenCNC (rules 4, Route 1 R1-4 12-19: EXIT_RALLY_REACH; E265-D2 / D3, 7B6A00 + 76C880 + 73A380 + 8026D0, E2)
	/// GGC_RA3_EXIT_RALLY_REACH_OLD=1: Generals' isDoingGroundMovement + adjustDestination gate and neutral 7 leg advance on failure
	static Bool ra3ExitRallyReachOn();
	/// (Route 1 R1-4, 76C880 -> 73A380 Pack_Op) adjusts or appends the exit path's end ignoring factoryID; FALSE when hard-blocked
	Bool ra3ExitPackAdjust( std::vector<Coord3D> &exitPath, Bool hasRally, Object *obj, const LocomotorSet &locoSet, ObjectID factoryID );
	/// (E266 12-16) the pick: *dest (the asked point) moved to the cell's point and claimed; FALSE: no cell in the budget, nothing done
	Bool ra3AirGoalSpread( Object *obj, Coord3D *dest );
	/// (E266 12-16) the claim: the n x n cells (ours: 2n x 2n) around the point's cell, the old claim given back first
	void ra3AirGoalClaim( Object *obj, const Coord3D &pt, Int n );
	/// (E266 12-16) an air goal's claim given back (removeGoal's first step; nothing without one)
	void ra3AirGoalUnclaim( Object *obj );
	void updatePos( Object *obj, const Coord3D *newPos);		///< Update the given mobile unit's cells in the map
	void removePos( Object *obj);		///< Removes the unit's position cells from the map

	Bool moveAllies(Object *obj, Path *path);
	/// (OpenCNC, rules 4 M3 item 3) Red Alert 3's path scan (696570 -> 694930): moveAllies for a unit that gives way as
	/// the original (AIUpdateInterface::ra3YieldOn)
	Bool moveAlliesRA3(Object *obj, Path *path);
	/// OpenCNC (rules 4, M3): the path's footprint is over a cell of a standing friendly unit (as the grid's search sees it)
	Bool ra3PathOverStandingAllies(const Object *obj, Path *path);
	/// OpenCNC (push E change 1, IDA round 24 A section 7; AIPathfind.cpp): Red Alert 3's unit rule, line query, search
	/// costs, optimizer and path scan on its 20-unit cells, from rules 3 on with its giving way (ra3E1On);
	/// GGC_RA3_PUSH_E1_OLD=1: the stand-ins before
	struct RA3CellCtx
	{
		Bool allyPassed;			///< a5[11]: a friend of another group let through
		Bool allyHigherOrEqual;		///< +48: ... whose priority is not below mine
		Bool enemyUncrushable;		///< +49: a unit not friendly that I cannot crush
		Bool goalClaim;				///< +51: a goal claimed in the cell
		Int blockedCells;			///< a5[13]: the footprint's cells I cannot stand on
		void clear() { allyPassed = allyHigherOrEqual = enemyUncrushable = goalClaim = FALSE; blockedCells = 0; }
	};
	enum { RA3Q_FRIEND = 0x02, RA3Q_TERRAIN = 0x04, RA3Q_LAYER = 0x08, RA3Q_ENEMY = 0x10, RA3Q_FRIEND_PRIO = 0x20,
		RA3Q_AVOID = 0x40,		///< (e9_stand, 69BBF0's 0x40: 6F04A0) the units of my avoid records (flagged entries) left out
		RA3Q_EXCEPT = 0x80 };	///< (e9_stand, ours) the query's exception (RA3PushState::queryExcept, AI+384) left out too
	struct RA3TerrainLineInfo { Bool isCrusher; LocomotorSurfaceTypeMask surfaces; Int radius; Bool centerInCell; Bool allowPinched;
		Bool exempt; Int exemptRX; Int exemptRY; };
	static Bool ra3PushE1Old();
	static Bool ra3E1On( const Object *obj );
	/// (round 25 A section 8.0) the parts of change 1 that hold under rules 4 only (the line query, Red Alert 3's NORMAL
	/// search, its optimizer, the extend's seeds, the count): ra3E1On with the path cap (ra3PathCapOn). Rules 3 has the
	/// scan (moveAlliesRA3E1) and the candidate test (68BCB0) only
	static Bool ra3E1R4( const Object *obj );
	/// (round 25 A 25.1.5) GGC_RA3_EXTEND_SEED_OLD=1: an extend searches afresh from the unit, in the queue's order (HEAD's)
	static Bool ra3ExtendSeedOld();
	/// (round 25 A 25.1.5 (2), 6A61A0) the next search in the cost mode is seeded with path, from node on (one search)
	void ra3SetSeed( Path *path, PathNode *node ) { m_ra3SeedPath = path; m_ra3SeedNode = node; }
	/// (e10_perf; r29 A 29.1.1 (4), 6B1820) the request's extend count (req+152: 6B4830 adds 1 an extend; a new request 0)
	void ra3SetExtendCount( Int n ) { m_ra3ExtendCount = n; }
	/// (diagnosis) the last search's count (our units: Red Alert 3's cells x 4 in the cost mode)
	Int ra3SearchCount() const { return m_ra3FrameCount - m_ra3SearchStart; }
	static Int ra3FootprintN( const Object *obj );
	static void ra3Box( Int n, const Coord3D &pos, Int &x0, Int &y0 );
	Bool ra3CellUnitRule( const Object *obj, Int rx, Int ry, PathfindLayerEnum layer, UnsignedInt flags, Bool movingToo,
		RA3CellCtx &ctx );
	Bool ra3LineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags, Bool optimizer,
		Bool *passedFriends, Bool firstCellExempt = FALSE );
	Bool ra3BandHasStandingFriends( const Object *obj, Path *path );
	/// OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 SQUEEZE_STEP_TEST: R51-15 = R51B-49 / -50) the magnetic singularity's "may it step
	/// there" (740A10): 690C20's footprint test at to and 6A7380's line query (0x3E) from where it is (RA3SqueezeFlingUpdate's pull)
	Bool ra3SqueezeStepFits( const Object *obj, const Coord3D &to );
	Bool ra3MoverCellPassable( const Object *obj, const Coord3D &p, Int layer, UnsignedInt ra3SurfaceMask ) const;
	Bool ra3MoverLineClear( const Object *obj, const Coord3D &a, const Coord3D &b, Int layer, UnsignedInt ra3SurfaceMask, Bool checkMoving );
	Locomotor* ra3ChooseBestLocomotor( const Object *obj, PathfindLayerEnum layer, LocomotorSet *locomotorSet, const Coord3D *pos, Locomotor *curLocomotor ) const;
	Bool ra3LocomotorTemplateWorksAt( PathfindLayerEnum layer, const class LocomotorTemplate *lt, const Coord3D *pos ) const;
	/// OpenCNC (rules 4, IDA displacement package 1: ra3_1.12.game.i64 0x7A7FC0 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0, E1 + E2)
	/// Chrono arrival cell legality (GGC_RA3_CHRONO_TERRAIN_KILL_OLD unset): non-IMMOBILE object with AI must pass 696FC0 on its
	/// 20-unit cell and layer, with ground cell type 4 (structure obstacle) exempted for KINDOF_HARVESTER.
	static Bool ra3ChronoTerrainKillOn();
	Bool ra3ChronoArrivalLegal( const Object *obj ) const;
	/// OpenCNC (rules 4, Allied Playtest-17 #7: ra3_1.12.game.i64 0x7D3E80 -> 0x6EAD20 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0, E1 + E2)
	/// EjectPassengers drop-cell surface & structure gate on the front FIFO passenger (GGC_RA3_EJECT_SURFACE_FIFO_OLD unset).
	static Bool ra3EjectSurfaceFifoOn();
	Bool ra3EjectDropCellLegal( const Object *caster, const Object *passenger, const Coord3D &dropPos ) const;
	/// OpenCNC (rules 4, IDA displacement package 1: ra3_1.12.game.i64 0x7BA340 -> 0x70CEB0 -> 0x6EF430, E1 + E2)
	/// Ballistic / parachute / forced-drop landing surface legality (GGC_RA3_LANDING_SURFACE_KILL_OLD unset): checks 0x70CEB0 on
	/// the 20-unit cell (type 4 mapped to 1 underwater else 0; type 9 rechecked against shallow/deep water depth) and kills with
	/// 0x79EA50(obj, DAMAGE_UNRESISTABLE, DEATH_NORMAL, killerID) when no locomotor in the active LocomotorSet supports it.
	static Bool ra3LandingSurfaceKillOn();
	Bool ra3HasLocomotorForSurfaceAt( const Object *obj, const Coord3D *posOverride = nullptr, Bool classifyPointLayer = TRUE ) const;
	Bool ra3CheckLandingSurfaceOrKill( Object *obj, ObjectID killerID, Bool classifyPointLayer = TRUE ) const;
	/// OpenCNC (rules 4, IDA displacement package 1: ra3_1.12.game.i64 TransportContain 0x708940 + 0x68B0B0, E1 + E2)
	/// Rider exit terrain test on Red Alert 3's 20-unit cells (GGC_RA3_TRANSPORT_EXIT_SURF_OLD unset).
	static Bool ra3TransportExitSurfOn();
	Bool ra3TransportRiderCanExitAt( PathfindLayerEnum layer, const Locomotor *locomotor, const Coord3D *pos ) const;
	Bool ra3SearchStep( const Object *obj, PathfindCell *parentCell, const ICoord2D &newCoord, Bool centerInCell,
		LocomotorSurfaceTypeMask surfaces, Bool isCrusher, RA3CellCtx &ctx );
	void ra3OptimizePath( const Object *obj, Path *path );
	Bool moveAlliesRA3E1( Object *obj, Path *path );
	static Int ra3TerrainLineCallback( Pathfinder *pf, PathfindCell *from, PathfindCell *to, Int to_x, Int to_y, void *userData );
	/// (push E change 1) examineNeighboringCells' cost mode: computePath's search past standing friends
	void ra3SetAllyCostMode( Bool on ) { m_ra3AllyCostMode = on; }
	/// OpenCNC (push E, IDA round 26 A section 8; AIPathfind.cpp): Red Alert 3's own classification of its 20-unit cells (a
	/// block of 2 x 2 of ours): the cell type (0 clear, 1 shallow water, 2 cliff, 4 a structure's, 5 impassable, 7 deep
	/// water, 9 a crushable obstacle's, 10 a wall piece's) and flags (0x10000 by an obstacle, 0x400000 SCALEABLE_WALL,
	/// 0x800000 the deep water's edge band), made with the map (classifyMap: 6891F0 / 6895E0 / 689A00) and kept by the
	/// structures (classifyObjectFootprint: 6A8EB0), read under rules 4 (ra3E1R4) by the NORMAL search, the optimizer's line
	/// test, the box count and the MOVE AWAY FROM search. Our cells (walkability) are not changed by it (a stand-in)
	enum { RA3_CELL_PINCHED = 0x10000, RA3_CELL_SCALEABLE = 0x400000, RA3_CELL_WATER_EDGE = 0x800000 };
	struct RA3Cell
	{
		UnsignedByte type;			///< the cell type (above)
		UnsignedByte base;			///< its terrain's type (6891F0's: 0 / 2 / 7), what a structure going leaves
		UnsignedByte ownerBits;		///< 4: its owner is a wall piece
		UnsignedInt flags;
		ObjectID owner;
		UnsignedByte layer;			///< (e6_r30, r30 A B1: cell+12 bits 4-9) 1 the ground; a bridge's layer cell: its layer L (2..15)
		UnsignedByte conn;			///< (bits 10-15) 0 none; a door: the layer cell 1, the ground cell under it L (694DE0)
		Int zone;					///< (cell+8) the raw zone (ra3ZoneRebuild; -1 none)
	};
	/// the cell of Red Alert 3 (X, Y); nullptr off the map or without the classification
	const RA3Cell *ra3Cell( Int X, Int Y ) const;
	/// the flags of the cell of Red Alert 3 our cell (i, j) is in (off the map: by an obstacle)
	UnsignedInt ra3CellFlagsOf( Int i, Int j ) const;
	/// the classification is there and read (GGC_RA3_PINCH_CLASS_OLD=1: not: e2's stand-ins on our cells)
	Bool ra3PinchClassOn() const;
	/// (26.1.5) GGC_RA3_E1_NODEBOX_OLD=1: a node's box round the corner nearest its point (e2's ra3Box)
	static Bool ra3NodeBoxOld();
	/// (26.1.5, E1: 69C2E0 / 68F260) the n x n box of a node in our cell (i, j), on its cell of Red Alert 3 (i >> 1, j >> 1):
	/// [X - n / 2, X - n / 2 + n) (n = 2: {X - 1, X}, round the cell's lower-left corner; odd n: round the cell)
	static void ra3NodeBox( Int n, Int i, Int j, Int &x0, Int &y0 ) { x0 = (i >> 1) - n / 2; y0 = (j >> 1) - n / 2; }
	/// (round 26 B 8.1) GGC_RA3_MOVEAWAY_SEARCH_OLD=1: getMoveAwayFromPath's search on our cells, as before
	static Bool ra3MoveAwaySearchOld();
	/// OpenCNC (push E rewrite 3, e4_grid20: IDA round 27 A section 8, B 8.2; rules 4 only): Red Alert 3's NORMAL search, line
	/// test (Bresenham, the whole box) and optimizer (mode 0) on its own 20-unit cells (m_ra3Cells) for a unit on the ground
	/// (AIPathfind.cpp, "e4_grid20"). GGC_RA3_GRID20_OLD=1: none of it (E on our 10-unit cells, as before)
	static Bool ra3Grid20Old();
	Bool ra3Grid20On( const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool forSearch = FALSE ) const;
	/// OpenCNC (e6_r30; IDA round 30 A section 2, B1-B9) the bridges' layers on the 20-unit cells (rules 4): GGC_RA3_G20_LAYERS_OLD=1
	/// none (the bridge's STAND-IN, as before); (B7.1) the zones: GGC_RA3_ZONE_OLD=1 E4's regions (as before)
	static Bool ra3G20LayersOld();
	/// OpenCNC (P-D PF-07 (2)) the 20-unit path's node layers as 69A070 (85F8C0 at each node's point; a door cell's two
	/// nodes one) and the optimizer's layer rules as 6A9DE0 (rules 4, the layers on); GGC_RA3_G20_NODE_LAYER_OLD=1: as before
	static Bool ra3G20NodeLayerOld();
	/// OpenCNC (P-D PF-07 (1); r31_trace_T2RR section 4, E3) a unit's layer as the original's under rules 4: 7DCFD0's path
	/// case (AIUpdateInterface::doRA3MoverStep: 6D3A60 / 85F8C0 -> 69F000 -> 6DD870 -> 695E80) and its direct move (7DD2B0);
	/// GGC_RA3_UNIT_LAYER_OLD=1: as before (the path nodes' layers, Pathfinder::updateLayer)
	static Bool ra3UnitLayerOld();
	void ra3UnitLayerStep( Object *obj, const Coord3D *sample, Int nodeLayer );
	void ra3DirectLayer( Object *obj );
	Bool ra3BridgeGate( const Object *obj, Int L ) const;	///< 85FC20
	/// OpenCNC (rules 4; IDA round 22 reader C, 22.7.1 / 22.7.2 item 6, E1: 85F8C0, 85B9D0) the layer pick counts the water:
	/// a point's ground is max(height map, water surface) (ra3PointLayer), and TerrainLogic::getLayerForDestination on a map
	/// with Red Alert 3 bridges is 85F8C0 (ra3PointLayer, its -1 toward a bridge); GGC_RA3_BRIDGE_LAYERPICK_OLD=1: as before
	static Bool ra3LayerPickOn();
	Int ra3LayerOfPoint( const Coord3D &p ) const { return ra3PointLayer( p ); }	///< 85F8C0 (for TerrainLogic)
	static Bool ra3ZoneOld();
	/// OpenCNC (e7_surf) obj's Red Alert 3 surface bits (its locomotor set's RA3Surfaces) for 696FC0 / 688C70: rules 4 and
	/// GGC_RA3_SURFACES_OLD unset; else (or none given) 0: the stand-ins on our surfaces, as before
	static Bool ra3SurfacesOld();
	UnsignedInt ra3SurfMask( const Object *obj ) const;
	/// (pt1, E14; STAND-IN) GGC_RA3_INVALIDGOAL_SURF_OLD=1: computePath's navmesh path to a goal the unit cannot stand on is
	/// not held to Red Alert 3's cells for its surfaces (ra3HoldPathToSurfaces), as before
	static Bool ra3InvalidGoalSurfOld();
	/// OpenCNC (rules 4, SG2 11-22, E30; IDA round 37 batch 1, claude_docs/r37_result_A.md) the goal snap package's switches,
	/// each =1 as before (all five =1: the HEAD's): GGC_RA3_GOAL_SURFGATE_OLD (the snap's box without 696FC0's surface gate),
	/// GGC_RA3_PICK_ASKEDZ_OLD (pick's height the goal's layer's; the formation's slots at the ground's height),
	/// GGC_RA3_MAYADJUST_OLD (no +124 "may adjust" byte on the move machines), GGC_RA3_NAVMESH_GOAL_OLD (computePath's (C3)
	/// navmesh branch for every unit), GGC_RA3_CLOSEST_SURF_OLD (the closest-path fallback not held to the cells)
	static Bool ra3GoalSurfGateOld();
	static Bool ra3PickAskedZOld();
	static Bool ra3MayAdjustOld();
	static Bool ra3NavMeshGoalOld();
	static Bool ra3ClosestSurfOld();
	/// (bridge package 2, E45 11-24) GGC_RA3_DECK_GOAL_OLD: computePath's (C3) navmesh branch kept for a goal on a bridge's
	/// layer, as before (unset: rules 4 gives it the 20-unit layered search, AIUpdate.cpp's ra3NoC3)
	static Bool ra3DeckGoalOld();
	/// (pt1, E14; STAND-IN, rules 4) a path ending on a 20-unit cell whose terrain the unit's surfaces cannot use (696FC0;
	/// types 0 / 1 / 2 / 3 / 5 / 6 / 7) cut before the first such cell past the start's own; none left: nullptr (deleted)
	/// (SG2, CLOSEST_SURF) closest: computePath's closest-path fallback (GGC_RA3_CLOSEST_SURF_OLD=1: not held), else the (C3)
	/// navmesh path (GGC_RA3_INVALIDGOAL_SURF_OLD=1: not held)
	Path *ra3HoldPathToSurfaces( const Object *obj, Path *path, Bool closest = FALSE );
	Bool ra3G20LayersBuilt() const { return m_ra3LayersBuilt; }	///< (e6_r30) the layers made with the cells (rules 4, not old)
	/// (B 8.2) our cells classified by Red Alert 3's 20-unit rule (no Generals cliff expansion); GGC_RA3_CLASSIFY20_OLD=1: not
	static Bool ra3Classify20On();
	/// (B 8.1) the move goal's snap on Red Alert 3's 20-unit cells (adjustGoalNearestRA3 for a unit ra3Grid20On serves)
	/// (c50) pick: Goal_pickPoint's test (6B1580; 83's goal: requestPath, 85's enter), else 690F20's (6B0180)
	Bool ra3G20AdjustGoal( Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest, Bool pick = FALSE );
	/// rules 4 only (decision 5, 11-09): physics on (ra3PathCapOn) and the rules version 3 or later; the E4 defaults' gate
	static Bool ra3Rules4Game();
	/// OpenCNC (P-B PF-09, the coordinator 11-16 06:0x step 2; DEFERRED 142-144 / 146) a rules-4 game without Generals' zones:
	/// its findClosestPath, findPath's Generals way and findAttackPath gone (the 20-unit search; the move to the goal), no
	/// calculateZones / updateZonesForModify after the map's, the units the 20-unit search does not serve search our cells
	/// without the zones; GGC_RA3_GENERALS_ZONES_OLD=1: Generals' zones as before
	static Bool ra3NoGeneralsZones();
	/// OpenCNC (Route 1 Batch R1-3, 0x6A8EB0 / 0x4F6490, E1 + E2) water-buildable structures stamp/unstamp water cells and check depth
	static Bool ra3WaterStructObstacleOn();
	Real ra3WadeWaterDepth() const { return m_ra3WadeWaterDepth; }
	Real ra3DeepWaterDepth() const { return m_ra3DeepWaterDepth; }
	/// (GZ2) rules 4 (GGC_RA3_GZ_QUICK_OLD unset): a quick path from a to b is 6AF940 (6AF3A0 + 68B050) for obj; else Generals'
	/// zones' (clientSafeQuickDoesPathExist). site: who asks (the diagnosis's)
	Bool ra3QuickReach( const char *site, const Object *obj, const LocomotorSet &set, const Coord3D *a, const Coord3D *b,
		ObjectID ignore = INVALID_ID );
	/// (Phase 3, 0x796D50) UI reach query with explicit override surface mask (TransportShipLocomotorForUnitInteraction: GROUND|WATER|DEEP_WATER)
	Bool ra3QuickReachInteraction( const Object *obj, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3SurfaceMask,
		const Coord3D *a, const Coord3D *b, ObjectID ignore = INVALID_ID ) const;
	/// OpenCNC (rules 4, E161 12-06, the playtest's issue 1: PT6-1) while one made with on TRUE is alive (the interface's reach query,
	/// CommandXlat's ra3SelectionCanReach; GGC_RA3_UI_ZONEBUILD_OLD is read there), a level-1 table part asked for outside the
	/// logic's update is made at once (ra3ZoneMayBuild): the same table the logic would make, so no logic answer changes
	class RA3UiZoneScope
	{
	public:
		explicit RA3UiZoneScope( Bool on );
		~RA3UiZoneScope();
	private:
		Bool m_on;
	};
	static Bool ra3GZQuickNew();
	/// (GZ5 B) the contact weapon's spot (isPathAvailable, PartitionManager::findPositionAround's quick path) by 6AF940
	/// (ra3QuickReach) under rules 4; GGC_RA3_GZ_QUICK2_OLD=1: Generals' zones' quick path
	static Bool ra3GZQuick2New();
	/// (GZ5 A) RA3AIPlayer::findPath on Red Alert 3's zones (rules 4; GGC_RA3_AI_REACH_OLD=1: Generals' zones' quick path)
	static Bool ra3AIReachNew();
	/// (GZ5 A) a way for a kind of unit (its locomotor set, no object) from one point to the other: each moved to the nearest
	/// 20-unit cell it may stand on (ra3NearestStand20), then 6AF3A0 + 68B050 (ra3PointFindChainCore, ignore 0, not human)
	Bool ra3AIReach( const LocomotorSet &set, const Coord3D &from, const Coord3D &to ) const;
	/// OpenCNC (rules 4, E89 11-29, R42A-2; GGC_RA3_AI_MICRO_STATE_OLD) 6AF910 (fc31.c, E1: 6AF3A0 with the object's own locomotor
	/// set, ignore 0): ra3PointFindChain's code for obj from one point to the other (1: no way there; a building's centre cell: 1).
	/// The skirmish AI's micromanager's walls test (8A4CB0)
	Int ra3FindChainCode( const Object *obj, const Coord3D &from, const Coord3D &to ) const
	 { return ra3PointFindChain( obj, from, to, nullptr, INVALID_ID ); }
	/// (GZ5 A) the nearest 20-unit cell around p (within radius) whose cell 69BAB0 lets these surfaces stand on (ignore 0): its
	/// centre; FALSE when none. STAND-IN (ours: rings out from p's cell, the nearest centre wins, the first found on a tie)
	Bool ra3NearestStand20( LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, const Coord3D &p, Real radius, Coord3D &out ) const;
	/// (GZ5 gzreads, reads only) who reads Generals' zones: the users (each read in PathfindZoneManager counted for the
	/// outermost tag); a rules-4 game prints them at its end (gzReadsPrint, from reset) when any is not 0
	enum GZReadTag
	{
		GZT_UNTAGGED = 0,
		GZT_FINDPATH,
		GZT_FINDCLOSEST,
		GZT_FINDATTACK,
		GZT_FINDSAFE,
		GZT_PATCH,
		GZT_MOVEAWAY,
		GZT_FINDGROUND,
		GZT_ADJUSTPOSSIBLE,
		GZT_ADJUSTDEST,
		GZT_CHECKADJUST,
		GZT_CHECKPOSSIBLE,
		GZT_QUICK,
		GZT_QUICKUI,
		GZT_BROKENBRIDGE,
		GZT_RA3AIPLAYER,
		GZT_ISPATH,
		GZT_ISQUICKPATH,
		GZT_PARTITION,
		GZT_NAVMESH,
		GZT_RALLY,
		GZT_QUICKREACH_OLD,
		GZT_NOTED_OTHER,
		GZT_INTERNALFIND,
		GZT_HIER,
		GZT_ZONEFREE,		///< (P-B PF-09) the zone-free searches (ra3NoGeneralsZones): the blocks' passable flags only
		GZT_COUNT
	};
	struct GZTag
	{
		Int m_prev;
		explicit GZTag( Int tag );
		~GZTag();
	};
	static void gzReadsPrint();
	/// (GZ2) a user of Generals' zones no rules-4 game reached (GZ0, 140 games): printed once if one does
	void gzNoted( const char *what ) const;
	Bool gzNotedQuick( const char *what, const LocomotorSet &set, const Coord3D *a, const Coord3D *b );
	/// OpenCNC (e4_r28; IDA round 28 B 8.8) the running request's req+56 (its line tests look at moving friends too: 69BBF0's
	/// ctx+17) for the unit id (INVALID_ID: none); AIUpdateInterface::computePath. GGC_RA3_LINE_MOVING_OLD=1: never
	void ra3SetLineMoving( ObjectID id ) { m_ra3LineMovingId = id; }
	ObjectID ra3LineMovingId() const { return m_ra3LineMovingId; }
	static Bool ra3LineMovingOld();
	Bool ra3LineMovingFor( const Object *obj ) const;
	/// OpenCNC (e4_r28; the coordinator's (c) of 11-12, STAND-IN) the 20-unit search's safety net: obj's requests toward goal go
	/// the way before E4 (ra3G20FallbackOn); ra3G20NoteStuck(obj, goal, stuck): a 20-unit path of obj's toward goal, stuck or
	/// not; TRUE when it turns the net on. Not saved. GGC_RA3_G20_FALLBACK_OLD=1: never
	struct RA3G20Fallback { Real gx, gy; Bool on; };
	Bool ra3G20FallbackOn( const Object *obj, const Coord3D *goal ) const;
	/// OpenCNC (e5_r29; r29 A 29.1.1) a cut 20-unit route search's extend goes to ring 1 (ra3PushRing1) and runs in the same
	/// frame: unless GGC_RA3_ROUTE_RESUME_OLD=1 (E4's, no ring 1, asked for at once through the queue; on by default in a
	/// rules-4 game since the four-switch package B: ra3FourDefaultOld)
	static Bool ra3Ring1On();
	void ra3PushRing1( ObjectID id );
	Bool ra3InRing1( ObjectID id ) const;
	/// OpenCNC (e5_r29; r29 A 29.1.3, 6B26E0 / 6988B0) GGC_RA3_G20_COMPLETE_OLD (=1 / anything but 0 the way before, a 20-unit
	/// partial path complete when it ends within 40 of the unit, P0-5's rule, with E4's safety net; =0 6B26E0 / 6988B0's
	/// rule; unset: 6B26E0's in a rules-4 game since the four-switch package B, the way before elsewhere: ra3FourDefaultOld)
	static Bool ra3G20CompleteOld();
	/// OpenCNC (the four-switch package B, the coordinator 11-16) the four route switches' (and GGC_RA3_PARTIAL_ARRIVE_OLD's)
	/// reading of their value v: set, anything but "0" the way before and "0" the E1 way; unset, the E1 way in a rules-4
	/// game (ra3Rules4Game) and the way before elsewhere (r4g2: rules 2 with the physics forced)
	static Bool ra3FourDefaultOld( const char *v );
	/// OpenCNC (the four-switch package B; r32 B R32-06 / 07) T6-1 (the root point) and T6-2 (the seeds from the path's cursor,
	/// the 600 rule from it in the move step): a rules-4 game and GGC_RA3_G20_SEED_OLD not =1
	static Bool ra3SeedCursorOn();
	/// (B; r32 B R32-06 4 / R32-08 5: 69D770 -> 695BE0, 6B1F50) ring 2 as the original's: pushed by the move steps (the 600 rule
	/// not met, the path not done), popped when run, its window from the path's cursor, the cursor then back to the head and
	/// projected; a rules-4 game and GGC_RA3_RING2_CURSOR_OLD not =1 (=1: A 4.2's stand-in)
	static Bool ra3Ring2CursorOn();
	/// OpenCNC (P-D PF-04) the curve in the path (6AD3A0: one chain, one cursor for 69D770 / 691A70 / 68C720 / 6B1F50 / 777DC0;
	/// Path::ra3TakeCurve, RA3Mover): a rules-4 game and GGC_RA3_RING2_CURVE_OLD not =1 (=1: the curve the mover's own)
	static Bool ra3Ring2CurveOn();
	void ra3PushRing2Cursor( ObjectID id );
	/// (e5_r29, STAND-IN: the net) the last 20-unit search's partial path was made complete by 6B26E0 (no way on); read once
	Bool ra3TakeG20NoProgress() { const Bool b = m_ra3G20NoProgress; m_ra3G20NoProgress = FALSE; return b; }
	/// OpenCNC (rules 4, the pathfinding small package, E49 11-27; claude_docs/pf3_1127.md) the last 20-unit search gave no path
	/// for want of a best cell (6B26E0: best 0, no path): 1; 2 when its count had reached the cap (69B68D: n 501 > 500); else
	/// 0. Read once (AIUpdateInterface::computePath: GGC_RA3_EXTEND_NONE_KEEP_OLD / GGC_RA3_NEWREQ_FAIL_IDLE_OLD)
	Int ra3TakeG20NoBest() { const Int b = m_ra3G20NoBest; m_ra3G20NoBest = 0; return b; }
	Bool ra3G20NoteStuck( const Object *obj, const Coord3D *goal, Bool stuck );
	static Bool ra3G20FallbackOld();
	/// OpenCNC (e4_bridge, STAND-IN) the running request of unit id needs a bridge's layer (the 20-unit cells have none): it takes
	/// the way before E4 (ra3G20FallbackOn says yes for it); AIUpdateInterface::computePath sets it for its own request.
	/// GGC_RA3_G20_BRIDGE_OLD=1: never (as before)
	void ra3SetBridgeRequest( ObjectID id ) { m_ra3BridgeReqFor = id; }
	ObjectID ra3BridgeRequestId() const { return m_ra3BridgeReqFor; }
	static Bool ra3G20BridgeOld();
	/// OpenCNC (e4_r28; r27 A 2.5) a point of the hierarchical route (goal first), with the next one toward the start (px, py)
	struct RA3RoutePt { Int x, y, px, py; Int l; Real z; };	///< (e6_r30) l: its layer, z: 68D0F0's height on it (6A5550)
	/// OpenCNC (e4_r28; r25 C b4's reading on the 20-unit route: 6ABD90 keeps a cut search, 6AB380 / 6AB630 resume it) a route
	/// search's node, its heap entry, and a cut search kept for the unit that asked (its goal cell, start, best node); not saved
	struct RA3RouteNode { Int g, f, parent; UnsignedByte state; };
	struct RA3RouteHeap { Int f, idx; };
	struct RA3RouteSave { Int gX, gY, sX, sY, sL, gL, bestIdx, bestH; Bool done; std::vector<RA3RoutePt> route; std::map<Int, RA3RouteNode> nodes; std::vector<RA3RouteHeap> heap; std::set<Int> closed;
		Bool r169, r181, hasRecord; Real bestD2; };	///< (e5_r29: ra3G20RouteR29) the request's +169 / +181, its record +196 (the lists, best, bestD2)
	/// OpenCNC (e5_r29) what ra3G20RouteR29 tells the NORMAL search: cut (6ABD90's ring 1 push), ranV8 (an extend that ran the
	/// hierarchical search: 6AB630's 69DB00 cuts the old path after the cursor's next node), r181 (the request's +181)
	struct RA3RouteOut { Bool cut, ranV8, r181; };
	/// OpenCNC (IDA round 28 A 6.4, e4_r28) 69D240: obj may stand at p (the N x N box of Red Alert 3's cells round p's cell;
	/// ignoreAvoid: the units of its avoid records left out). RA3PushGame.cpp: 76F200's point and the pause's early end
	Bool ra3CanStandAt( Object *obj, const Coord3D &p, Bool ignoreAvoid );
	/// OpenCNC (e9_stand; IDA round 29 B 29.2.1, round 30 B 30.3.2 / 30.3.3) GGC_RA3_CANSTAND_OLD=1: 69D240 (ra3CanStandAt),
	/// the cap's release, 76F200's type 10 unit rule and 6EF7A0's step 2 (694AA0) as before e9_stand
	static Bool ra3CanStandOld();
	/// OpenCNC (e9_stand; round 29 B 29.2.1 (2)-(4)) 690680: the unit rule of the box [c - h, c + h2)^2 of Red Alert 3's cells
	/// (skip: the box of the same size round that cell left out; noHorde: a7, the HORDE chain not read; a8: the unit left out
	/// of the first two chains): -1 a hard block, else the soft count (+2 / +4 each), 0 none
	Int ra3Units690680( Object *obj, const ICoord2D *skip, Int cX, Int cY, PathfindLayerEnum layer, Int h, Int h2, Bool noHorde,
		ObjectID a8 );
	/// OpenCNC (e9_stand; round 30 B 30.3.3) 694AA0: x stands on y's goal (x's position claim's footprint holds a cell of
	/// y's goal claim, by x's layer, within (N + 2) x 20 of y's goal point)
	Bool ra3OnGoalOf( const Object *x, const Object *y );
	/// OpenCNC (IDA round 28 A 6.1, e4_r28) 76F200's way round to tgt (6B4E90 type 10: a STAND-IN search), spliced into obj's
	/// path (69E810) and optimized again (6B0AE0); nullptr: none
	Path *ra3Detour76F( Object *obj, const Coord3D &tgt );
	/// OpenCNC (Red Alert 3, bridge 7 crossing, 2026-11-04): the grid's path (findPath: the services interface's, private
	/// here), for NavMeshSystem::findPathOverRA3Bridge's leg over a bridge
	Path *findGridPathRA3(Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to)
	{
		return findPath(obj, locomotorSet, from, to);
	}
	/// OpenCNC (rules 4, P0-4: aitransport, 2026-11-06) the point nearest pos where obj may stand (checkDestination on pos's
	/// layer: its cell, then the rings round it, 3 cells out at most); FALSE (pos unchanged) when none. For such a leg's goal
	Bool nearestStandableRA3(const Object *obj, Coord3D *pos);

	// NOTE - The object MUST NOT MOVE between the call to createAWall... and removeWall...
	// or BAD THINGS will happen.  jba.
	void createAWallFromMyFootprint( Object *obj ) {internal_classifyObjectFootprint(obj, true);}  // Temporarily treat this object as an obstacle.
	void removeWallFromMyFootprint( Object *obj ){internal_classifyObjectFootprint(obj, false);}   // Undo createAWallFromMyFootprint.

	/// (OpenCNC, rules 4 M3 item 3) ra3Reject: Red Alert 3's rejections too (6AE650, 17.1.3.4): no spot whose box covers
	/// either asker's centre (the others, the paths' segments and the start cell, are Generals' as well)
	Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2,
		Bool ra3Reject = false);

	void changeBridgeState( PathfindLayerEnum layer, Bool repaired );

	Bool findBrokenBridge(const LocomotorSet &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID *bridgeID);

	void newMap();

	PathfindCell *getCell( PathfindLayerEnum layer, Int x, Int y );							///< Return the cell at grid coords (x,y)
	PathfindCell *getCell( PathfindLayerEnum layer, const Coord3D *pos );				///< Given a position, return associated grid cell
	PathfindCell *getClippedCell( PathfindLayerEnum layer, const Coord3D *pos );				///< Given a position, return associated grid cell
	void clip(Coord3D *from, Coord3D *to);
	Bool worldToCell( const Coord3D *pos, ICoord2D *cell );	///< Given a world position, return grid cell coordinate

	const ICoord2D *getExtent() const {return &m_extent.hi;}

	void setIgnoreObstacleID( ObjectID objID );					///< if non-zero, the pathfinder will ignore the given obstacle

	Bool validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindCell *toCell, PathfindCell *fromCell = nullptr );		///< Return true if given position is a valid movement location
	Bool validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, Int x, Int y );					///< Return true if given position is a valid movement location
	Bool validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, const Coord3D *pos );		///< Return true if given position is a valid movement location
	Bool validMovementTerrain( PathfindLayerEnum layer, const Locomotor* locomotor, const Coord3D *pos );		///< Return true if given position is a valid movement location

	Locomotor* chooseBestLocomotorForPosition(PathfindLayerEnum layer,  LocomotorSet* locomotorSet, const Coord3D* pos );

	Bool isViewBlockedByObstacle(const Object* obj, const Object* objOther);	///< Return true if the straight line between the given points contains any obstacle, and thus blocks vision

	Bool isAttackViewBlockedByObstacle(const Object* obj, const Coord3D& attackerPos,  const Object* victim, const Coord3D& victimPos);	///< Return true if the straight line between the given points contains any obstacle, and thus blocks vision

	Bool isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		PathfindLayerEnum layer, const Coord3D& startWorld, const Coord3D& endWorld,
		Bool blocked, Bool allowPinched );	///< Return true if the straight line between the given points is passable

	void moveAlliesAwayFromDestination( Object *obj,const Coord3D& destination);

	Bool isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer,
		const Coord3D& endWorld, Int pathDiameter);	///< Return true if the straight line between the given points is passable

	// for debugging
	const Coord3D *getDebugPathPosition();
	void setDebugPathPosition( const Coord3D *pos );
	Path *getDebugPath();
	void setDebugPath( Path *debugpath );

#if RETAIL_COMPATIBLE_PATHFINDING
	void forceCleanCells();
#endif
	void cleanOpenAndClosedLists();

	// Adjusts the destination to a spot near dest that is not occupied by other units.
	Bool adjustDestination(Object *obj, const LocomotorSet& locomotorSet,
		Coord3D *dest, const Coord3D *groupDest=nullptr);
	/// OpenCNC (Red Alert 3, rules 4, M3 commit D2; IDA round 21 B D-4) the original's goal adjust 6ACF10: the cell's centre,
	/// or the first of the 3 x 3 cells round it that fits with no other claim (never fails). RA3Push::goalAdjust3x3 says when
	void adjustGoalRA3(Object *obj, Coord3D *dest);
	/// OpenCNC (Red Alert 3, rules 4; IDA round 23 23.2.1-23.2.3) the original's "the footprint fits" for a goal (6A6E40 ->
	/// 69FCF0): an ally's goal claim refuses, an enemy's or a neutral's only when it stands at its goal, obj cannot crush it
	/// (RA3Push::crushes) and not PATH_THROUGH_INFANTRY against INFANTRY; cliffs refuse; no status test
	Bool ra3GoalFits(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell);
	/// OpenCNC (rules 4; round 23 23.2.4) 6ACF10 as round 23 reads it: ra3GoalFits alone (its count n is 0), the one-cell
	/// passes no other goal claim then no other unit; never fails. RA3Push::goalAdjust23 says when
	void adjustGoalRA3v23(Object *obj, Coord3D *dest);
	/// OpenCNC (rules 4; round 23 23.2.4) 690F20: the nearest cell where the goal may be (68A130's lap spiral, 400 cells,
	/// 6B1A30 -> 6B0180's checks); FALSE, dest unchanged, when none (then adjustGoalRA3v23)
	/// (c50) pick: as Goal_pickPoint (6114D0 -> 6D9BC0 -> 693A00, its test 6B1580) does it for 83's goal
	Bool adjustGoalNearestRA3(Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest, Bool pick = FALSE);

	// Adjusts the destination to a spot near dest for landing that is not occupied by other units.
	Bool adjustToLandingDestination(Object *obj, Coord3D *dest);

	// Adjusts the destination to a spot that can attack target that is not occupied by other units.
	Bool adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos,
		const Weapon *weapon, Coord3D *dest);

	// Adjusts destination to a spot near dest that is possible to path to.
	Bool adjustToPossibleDestination(Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest);

	void snapPosition(Object *obj, Coord3D *pos); // Snaps the current position to it's grid location.
	void snapClosestGoalPosition(Object *obj, Coord3D *pos); // Snaps the current position to a good goal position.
	Bool goalPosition(Object *obj, Coord3D *pos); // Returns the goal position on the grid.

	PathfindLayerEnum addBridge(Bridge *theBridge); // Adds a bridge layer, and returns the layer id.
	/// OpenCNC (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's layer (TerrainLogic::addRA3BridgeToLogic): as
	/// addBridge; added after newMap (GGC_RA3_BRIDGE_AFTER=1, a load) its cells allocated and classified here
	PathfindLayerEnum addRA3Bridge(Bridge *theBridge);
	/// OpenCNC (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's layer's cells classified again (its broken
	/// stretches changed: TerrainLogic::setRA3BridgeGaps), the zones marked dirty (as changeBridgeState)
	void reclassifyRA3Bridge(Bridge *theBridge);
	/// OpenCNC (Red Alert 3, bridges; IDA round 23 reader C, 23.7.1: 6A8EB0 / 6A7900): a bridge's centre pieces and end caps
	/// take the water cells under them (at most 30 over the water's surface or the ground: test13's T7); the T7 stand-in is
	/// off by default then. Every Red Alert 3 game with the bridges; GGC_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4=1: rules 4 alone;
	/// GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1 or GGC_RA3_BRIDGE_FOOTPRINT_OLD=1: not (as before)
	static Bool ra3BridgePieceFootprint();

	void addWallPiece(Object *wallPiece); // Adds a wall piece.
	void removeWallPiece(Object *wallPiece);  // Removes a wall piece.
	Real getWallHeight() {return m_wallHeight;}
	Bool isPointOnWall(const Coord3D *pos);

	void updateLayer(Object *obj, PathfindLayerEnum layer); ///< Updates object's layer.

	static void classifyMapCell( Int x, Int y, PathfindCell *cell);					///< Classify the given map cell
	Int clearCellForDiameter( Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter );		///< Return true if given position is a valid movement location

protected:
	virtual Path *internalFindPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to);	///< Find a short, valid path between given locations
	Path *findHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to, Bool crusher);
	Path *findClosestHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from, const Coord3D *to, Bool crusher);
	Path *internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from, const Coord3D *to, Bool crusher, Bool closestOK);
	void processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &deltaPathfindCell,
																PathfindCell *parentCell,
																PathfindCell *goalCell, zoneStorageType parentZone,
																zoneStorageType *examinedZones, Int &numExZones,
																Bool crusher, Int &cellCount);
	Bool checkForAdjust(Object *, const LocomotorSet& locomotorSet, Bool isHuman, Int cellX, Int cellY,
		PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest, const Coord3D *groupDest) ;
	Bool checkForLanding(Int cellX, Int cellY,
		PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest) ;
	Bool checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon,
																const Object *victim, const Coord3D *victimPos,
																Int iRadius, Bool center,Coord3D *dest) ;
	Bool checkForPossible(const Object *obj, Bool isCrusher, Int fromZone,  Bool center, const LocomotorSet& locomotorSet,
		Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle) ;
	void getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center);
	void adjustCoordToCell(Int cellX, Int cellY, Bool centerInCell, Coord3D &pos, PathfindLayerEnum layer);
	Bool checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell);
	Path *findNavMeshAttackPath(const Object *obj, const Coord3D *from, const Object *victim, const Coord3D *victimPos,
		const Weapon *weapon, Int radius, Bool centerInCell);	///< OpenCNC (new pathfinding): the navmesh's attack path, or null
	Bool checkForMovement(const Object *obj, TCheckMovementInfo &info);
	Bool segmentIntersectsTallBuilding(const PathNode *curNode, PathNode *nextNode,
		ObjectID ignoreBuilding, Coord3D *insertPos1, Coord3D *insertPos2, Coord3D *insertPos3);	///< Return true if the straight line between the given points intersects a tall building.
	Bool circleClipsTallBuilding(const Coord3D *from, const Coord3D *to, Real radius, ObjectID ignoreBuilding, Coord3D *adjustTo);	///< Return true if the circle at the end of the line between the given points intersects a tall building.

	enum {NO_ATTACK=0};
	Int examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell,
										const LocomotorSet& locomotorSet, Bool isHumanPlayer,
										Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
										const Object *obj, Int attackDistance);

	Int checkPathCost(Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Coord3D *to);

	void tightenPath(Object *obj, const LocomotorSet& locomotorSet, Coord3D *from,
		const Coord3D *to);

	/**
		return 0 to continue iterating the line, nonzero to terminate the iteration.
		the nonzero result will be returned as the result of iterateCellsAlongLine().
		iterateCellsAlongLine will return zero if it completes.
	*/
	typedef Int (*CellAlongLineProc)(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	Int iterateCellsAlongLine(const Coord3D& startWorld, const Coord3D& endWorld,
		PathfindLayerEnum layer, CellAlongLineProc proc, void* userData);

	Int iterateCellsAlongLine(const ICoord2D &start, const ICoord2D &end,
		PathfindLayerEnum layer, CellAlongLineProc proc, void* userData);

	static Int linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int lineBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
 	static Int examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
 	static Int groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
 	static Int moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);

	static Int segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);

	void classifyMap();					///< Classify all cells in grid as obstacles, etc
	void classifyObjectFootprint( Object *obj, Bool insert );	/** Classify the cells under the given object
																																If 'insert' is true, object is being added
																																If 'insert' is false, object is being removed */
	void noteWalkabilityChange( Object *obj, Bool insert );	///< OpenCNC: its cells change: the navmesh tiles, the flow fields
	/// (OpenCNC, Red Alert 3, bridges, 23.7.1) ra3WaterOnly: a bridge's centre piece or end cap: its water cells alone (6A7900)
	void internal_classifyObjectFootprint( Object *obj, Bool insert, Bool ra3WaterOnly = false );	/** Classify the cells under the given object
																																If 'insert' is true, object is being added
																																If 'insert' is false, object is being removed */
	void classifyFence( Object *obj, Bool insert );	/** Classify the cells under the given fence object. */
	void classifyUnitFootprint( Object *obj, Bool insert, Bool remove, Bool update );	/** Classify the cells under the given object If 'insert' is true, object is being added */
	/// Convert world coordinate to array index
	void worldToGrid( const Coord3D *pos, ICoord2D *cellIndex );

	Bool evaluateCell(PathfindCell* newCell, PathfindCell *parentCell,
									const LocomotorSet& locomotorSet,
									 Bool centerInCell, Int radius,
									 const Object *obj, Int attackDistance);

	Path *buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Bool blocked );	///< Work backwards from goal cell to construct final path
	Path *buildGroundPath( Bool isCrusher,const Coord3D *fromPos, PathfindCell *goalCell,
		Bool center, Int pathDiameter );	///< Work backwards from goal cell to construct final path
	Path *buildHierarchicalPath( const Coord3D *fromPos, PathfindCell *goalCell);	///< Work backwards from goal cell to construct final path

	void  prependCells( Path *path, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center ); ///< Add pathfind cells to a path.

	void debugShowSearch( Bool pathFound );				///< Show all cells touched in the last search
	static LocomotorSurfaceTypeMask validLocomotorSurfacesForCellType(PathfindCell::CellType t);

	void checkChangeLayers(PathfindCell *parentCell);

	bool checkCellOutsideExtents(ICoord2D& cell);

#if defined(RTS_DEBUG)
	void doDebugIcons() ;
#endif

private:
	/// This uses WAY too much memory.  Should at least be array of pointers to cells w/ many fewer cells
	PathfindCell *m_blockOfMapCells;		///< Pathfinding map - contains iconic representation of the map
	PathfindCell **m_map;		///< Pathfinding map indexes - contains matrix indexing into the map.
	IRegion2D m_extent;														///< Grid extent limits
	IRegion2D m_logicalExtent;										///< Logical grid extent limits

	PathfindCellList m_openList;									///< Cells ready to be explored
	PathfindCellList m_closedList;								///< Cells already explored

	Bool m_isMapReady;														///< True if all cells of map have been classified
	Bool m_isTunneling;														///< True if path started in an obstacle

	Int m_frameToShowObstacles;										///< Time to redraw obstacles.  For debug output.

	Coord3D debugPathPos;													///< Used for visual debugging
	Path *debugPath;															///< Used for visual debugging

	ObjectID m_ignoreObstacleID;									///< Ignore the given obstacle

	PathfindZoneManager m_zoneManager;						///< Handles the pathfind zones.

	PathfindLayer m_layers[LAYER_LAST+1];

	ObjectID			m_wallPieces[MAX_WALL_PIECES];
	Int						m_numWallPieces;
	Real					m_wallHeight;

	Int						m_moveAlliesDepth;
	Bool					m_ra3AllyCostMode;	///< OpenCNC (push E change 1): ra3SetAllyCostMode; not saved
	// OpenCNC (push E, round 26 A section 8): Red Alert 3's cells (ra3Cell), row by row; not saved (made again with the
	// map and the structures)
	std::vector<RA3Cell>	m_ra3Cells;
	Int						m_ra3X0, m_ra3Y0, m_ra3X1, m_ra3Y1;	///< their range, closed (our m_extent >> 1)
	Real					m_ra3WadeWaterDepth = 0.0f;
	Real					m_ra3DeepWaterDepth = 35.0f;
	Bool ra3In( Int X, Int Y ) const { return !m_ra3Cells.empty() && X >= m_ra3X0 && X <= m_ra3X1 && Y >= m_ra3Y0 && Y <= m_ra3Y1; }
	RA3Cell *ra3CellW( Int X, Int Y ) { return ra3In( X, Y ) ? &m_ra3Cells[(size_t)((Y - m_ra3Y0) * (m_ra3X1 - m_ra3X0 + 1) + (X - m_ra3X0))] : nullptr; }
	void ra3BuildCells();
	void ra3ClassifyObject( Object *obj, Bool insert );
	Bool ra3StampRA3Cell( RA3Cell &c, const Object *obj, Bool bridgePiece, Bool wallPiece );
	/// (round 26 B 8.1) the original's MOVE AWAY FROM search (C18B60) on its cells
	Path *ra3MoveAwaySearch( Object *obj, Object *asker, Path *askerPath, Path *path2 );
	// OpenCNC (push E change 1, round 25 A section 8.1 / 8.3; AIPathfind.cpp): Red Alert 3's NORMAL search's open list (a
	// binary heap with its own tie rules) and an extend's seeds. Not saved
	struct RA3HeapEntry { UnsignedInt key; PathfindCell *cell; };
	std::vector<RA3HeapEntry> m_ra3Heap;
	Bool					m_ra3HeapOn;		///< the running search's open list is m_ra3Heap (internalFindPath)
	UnsignedInt				m_ra3PopKey;		///< the key of the cell last taken off it
	Path					*m_ra3SeedPath;		///< ra3SetSeed
	PathNode				*m_ra3SeedNode;
	void ra3HeapSiftUp( Int h, const RA3HeapEntry &e );
	void ra3HeapPush( PathfindCell *cell, UnsignedInt key );
	PathfindCell *ra3HeapPop();
	Int ra3HeapRelease();
	Bool ra3BlockFirstSeen( const ICoord2D &coord, PathfindLayerEnum layer );
	Int ra3CorridorH( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell );
	PathfindCell *ra3SeedSearch( PathfindCell *unitCell, PathfindCell *goalCell, Bool centerInCell );
	// OpenCNC (e4_grid20): the 20-unit search's nodes (index (Y - m_ra3Y0) * W + (X - m_ra3X0)), the cells it touched, its heap
	struct RA3G20Node { UnsignedShort g, f; Int parent; UnsignedByte state, mark; UnsignedShort prog; };	///< prog: 693C20's route progress (node +16)
	struct RA3G20Heap { UnsignedShort f; Int idx; };
	struct RA3G20Ctx { Bool reject; Int blocked; Bool allyPassed; Bool enemyUncrushable; };
	std::vector<RA3G20Node> m_ra3G20Nodes;
	std::vector<Int> m_ra3G20Touched;
	std::vector<RA3G20Heap> m_ra3G20Heap;
	Int ra3G20Gate( Int X, Int Y, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces = 0 ) const;
	void ra3G20Box( const Object *obj, Int n, Int X, Int Y, Bool hasP, Int pX, Int pY, UnsignedInt unitFlags, Bool movingToo,
		Bool gateCount, Bool wholeBox, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, RA3G20Ctx &out, Int L = 1,
		UnsignedInt ra3SurfOverride = 0 );
	Bool ra3G20Line( const Object *obj, const Coord3D &a, const Coord3D &b, Bool anySuccess, Bool pinchCheck,
		LocomotorSurfaceTypeMask surfaces, Bool *allyPassed, Int L = 1 );
	Int ra3G20GateC( const RA3Cell *c, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces = 0 ) const;
	// OpenCNC (e6_r30; IDA round 30 A B1-B5, 699C60 / 698520 / 694DE0 / 6A54A0) a bridge's layer of the 20-unit cells: its
	// sub-grid (cells by x columns: (x - ox) * h + (y - oy)), its end cells (rec+24..+36: -1 none); slot L = the layer (2..15)
	struct RA3Layer { Int ox, oy, w, h; std::vector<RA3Cell> cells; Int ax, ay, bx, by; Bool on; };
	RA3Layer m_ra3Layer[16];
	Bool m_ra3LayersBuilt;		///< made with the cells (rules 4, GGC_RA3_G20_LAYERS_OLD unset)
	Int m_ra3MaxL;				///< the highest layer with a sub-grid (1: none)
	Bool m_ra3Repave;			///< pf+86264: all the layers paved again before the next frame's searches
	Bool ra3LayersActive() const { return m_ra3LayersBuilt && m_ra3MaxL >= 2; }
	const RA3Cell *ra3CellL( Int L, Int X, Int Y ) const;	///< 544720 + 693DE0: the layer's cell (not 5), else the ground's
	RA3Cell *ra3LayerCellW( Int L, Int X, Int Y );
	Bridge *ra3BridgeOfLayer( Int L ) const;
	void ra3LayerAlloc( Int L );
	void ra3PaveLayer( Int L );
	Int ra3PointLayer( const Coord3D &p ) const;	///< 85F8C0
	Real ra3NodeZ( Int X, Int Y, Int L ) const;	///< 68D0F0 at the cell's centre on the layer
	// OpenCNC (e6_r30; IDA round 30 A B7.1, B 30.2.4; 6A4430 / 698CE0 / 6A0B70 / 695C10 / 68C950) the zones: the raw zone of each
	// cell (block-local, cells of one class), a block's adjacency (pairs) and bridge doors (door zone, bridge zone), the class
	// words, and the union-find tables (level 0 / 1 by the surface class 0..2)
	struct RA3ZBlock { std::vector<Int> adj; std::vector<Int> edge; std::vector<Int> portals; Bool dirty; };
	std::vector<RA3ZBlock> m_ra3ZBlocks;
	Int m_ra3ZBX, m_ra3ZBY;
	std::vector<UnsignedInt> m_ra3ZKey;
	std::vector<Int> m_ra3ZPar[2][7];	///< (e7_surf: the classes 0..6)
	Bool m_ra3ZLevel1Dirty;	///< (e7_surf) level 1 made again when first asked (ra3ZoneLevel1)
	void ra3ZoneLevel1();
	// (GZ1, a pure optimization) level 1 by part, each made when a logic path first asks for it: a class's table, the human
	// tier's scan and a class's table of it, the two extra tables (the same code as ra3ZoneLevel1, which makes all of them)
	Bool m_ra3ZL1Dirty[7], m_ra3ZL1HDirty[7], m_ra3ZHumanDirty, m_ra3ZAuxDirty;
	void ra3ZoneLevel1Class( Int k );
	void ra3ZoneHumanScan();
	void ra3ZoneLevel1Human( Int k );
	void ra3ZoneAux();
	void ra3ZoneEnsureClass( Int k );
	void ra3ZoneEnsureHuman( Int k );
	void ra3ZoneEnsureAux();
	Bool ra3ZoneMayBuild() const;	///< in the logic's update (else counted, not made)
	static Bool ra3ZL1Lazy();		///< GGC_RA3_ZL1_LAZY_OLD unset
	static Int ra3ZoneClassMask( UnsignedInt ra3Surfaces );	///< 688C70 on Red Alert 3's surface bits (e7_surf)
	Bool m_ra3ZoneBuilt, m_ra3ZoneFull, m_ra3ZoneSome;
	void ra3ZoneMarkCell( Int X, Int Y );
	void ra3ZoneRebuild();
	void ra3ZoneLabelBlock( Int b );
	void ra3ZoneEdges( Int b );
	Int ra3ZoneRoot( Int level, Int cls, Int zone ) const;	///< 68C950
	// OpenCNC (S2, e22_reach; IDA round 31 A _p1 A / B / E, the coordinator 11-15) level 1 by tier: 68C950's tiers 0..3 come down
	// to two (0 / 1 join alike: non-human, ra3ZoneRoot; 2 / 3 (human) also keep a zone of 0x40000 out of every join: m_ra3ZParH,
	// the same as the non-human's while no zone has 0x40000: m_ra3ZHumanSame); 695C10's two extra tables at level 1 (+85140:
	// one layer, both types in {0, 4}; +85160: one layer, both in {0, 1, 4, 7}) and 68C8E0 over them (TZ)
	Int ra3ZoneRootH( Int level, Int cls, Int zone, Bool human ) const;
	Int ra3ZoneTZ( Int zone, UnsignedInt mask ) const;	///< 68C8E0
	std::vector<Int> m_ra3ZParH[7];
	Bool m_ra3ZHumanSame;
	std::vector<Int> m_ra3ZT140, m_ra3ZT160;
	// OpenCNC (S1, e22_reach; IDA round 31 A _p1 B / C, _p3 (4)) 6AF3A0 Point_findChain (codes 0..9; detail 13: 6AC480's
	// stand-in said no), 68B050 (reached: 0 / 3 / 8 / 9, or 7 without ATTACHED), 68CC50 (the start and goal cells clipped to
	// the grid); GGC_RA3_REACH_ZONES_OLD=1: 6B1820 as before (s_gx2)
	Int ra3PointFindChain( const Object *obj, const Coord3D &from, const Coord3D &to, const LocomotorSet *locoSet, ObjectID ignore,
		Int *detail = nullptr ) const;
	static Bool ra3FindChainReached( Int code, const Object *obj );
	/// (GZ2) 6AF3A0's part after the object's tests (the same code; ra3PointFindChain's rest)
	Int ra3PointFindChainCore( const Coord3D &from, const Coord3D &to, ObjectID ignore, Int *detail, LocomotorSurfaceTypeMask surfaces,
		UnsignedInt mask, Int cls, Bool human ) const;

	static Bool ra3ReachZonesOld();
	/// (c50) GGC_RA3_ADJUST_REACH_OLD=1: the goal snap's reach tests (690F20 / 693A00) on our zones' quick path, as before
	static Bool ra3AdjustReachOld();
	/// (c50) GGC_RA3_PICK_POINT_OLD=1: Goal_pickPoint's snap with 690F20's test (6B0180), as before
	static Bool ra3PickPointOld();
	void ra3Clip68CC50( Coord3D &from, Coord3D &to ) const;
	Int ra3Zone0( Int cls, Int X, Int Y ) const;	///< 68CD90
	Bool ra3ZoneBlockPortal( Int bx, Int by ) const;	///< 68CA00
	static Int ra3ZoneClass( LocomotorSurfaceTypeMask surfaces );	///< 688C70 (STAND-IN: our surfaces)
	void ra3G20Optimize( const Object *obj, Path *path, LocomotorSurfaceTypeMask surfaces );
	Path *ra3Grid20Search( Object *obj, LocomotorSurfaceTypeMask surfaces, const Coord3D *from, const Coord3D *to, Bool &partial );
	void ra3G20Route( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
		ObjectID ignore, std::vector<RA3RoutePt> &route, Bool &cut, Int sL = 1, Int gL = 1 );
	void ra3G20RouteR29( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
		ObjectID ignore, std::vector<RA3RoutePt> &route, RA3RouteOut &out, Int sL = 1, Int gL = 1 );
	// (e6_r30) the bridges in the route searches: 6AE570's test with 6AB7B0 / 6A6520, 6AB630 (AIPathfind.cpp)
	struct RA3RouteBridgeCtx;
	Bool ra3RouteSuccess( RA3RouteBridgeCtx &b, Int key, Int &count );
	void ra3RoutePlace( RA3RouteBridgeCtx &b, Int fx, Int fy, Int nx, Int ny, Int k, Int parent, Int flag, Int &count );
	// (e5_r29; r29 A 29.1.1 (2), 6D9200 -> 692830 -> 6B45F0) ring 1: the units whose cut route search is extended at once,
	// after the frame's requests, while the frame's count is under its budget (ra3Ring1Run); not saved
	std::vector<ObjectID> m_ra3Ring1;
	void ra3Ring1Run();
	Bool m_ra3G20NoProgress;	///< (e5_r29) ra3TakeG20NoProgress
	Int m_ra3G20NoBest;	///< (the pathfinding small package, E49 11-27) ra3TakeG20NoBest
	Int ra3G20Window( const Object *obj, const std::vector<PathNode *> &v, Int anchor, Int W, Bool anySuccess, Path *path,
		LocomotorSurfaceTypeMask surfaces, std::vector<Int> &opt );
	// (A 4.2) ring 2: the units whose 20-unit path it straightens on (path, where it goes on from, done, last position)
	struct RA3Ring2 { ObjectID id; Path *path; PathNode *from; Bool done; Coord3D lastPos; };
	std::vector<RA3Ring2> m_ra3Ring2;
	void ra3Ring2Run();


	// Pathfind queue
	ObjectID			m_queuedPathfindRequests[PATHFIND_QUEUE_LEN];
	Int						m_queuePRHead;
	Int						m_queuePRTail;
	Int						m_cumulativeCellsAllocated;

	// OpenCNC (P0-5 path cap, rules 4): AIPathfind.cpp, before processPathfindQueue. Not saved, not in the CRC
	Int m_ra3FrameCount;					///< this frame's counted cells, every search's (RA3's pathfinder +24)
	Int m_ra3ExtraMoveAway;					///< move-away searches let through over the frame's budget (+32)
	Int m_ra3ExtraCollision;				///< (four-switch package B) detours (type 10) let through over the budget (+28)
	Int m_ra3Batch;							///< (four-switch package A) 1 while ra3PathfindFirstBatch runs, else 0
	UnsignedInt m_ra3ZonesSkipFrame;		///< (A) the frame Generals' zones were made in and its requests skipped (+1)
	Bool m_ra3CapOn;						///< the running search is capped
	Int m_ra3SearchStart;					///< m_ra3FrameCount when it began
	Int m_ra3Cap;							///< its cap
	Bool m_ra3WantPartial;					///< computePath's main findPath: a partial path is wanted
	ObjectID m_ra3LineMovingId;				///< (e4_r28, r28 B 8.8) the unit whose request has req+56 (ra3SetLineMoving); not saved
	std::map<ObjectID, RA3RouteSave> m_ra3RouteSaved;	///< (e4_r28) the cut 20-unit route searches by unit (ra3G20Route); not saved
	std::map<ObjectID, RA3G20Fallback> m_ra3G20Fallback;	///< (e4_r28) the 20-unit search's safety net by unit; not saved
	ObjectID m_ra3BridgeReqFor;				///< (e4_bridge) the unit whose running request needs a bridge (ra3SetBridgeRequest)
	Bool m_ra3TrackBest;					///< the running search keeps its best cell (6AEA20)
	Bool m_ra3LastPartial;					///< the last capped search's path is partial (ra3TakePartial)
	PathfindCell *m_ra3StartCell;			///< the running search's start (never its best cell)
	PathfindCell *m_ra3Best;				///< its best cell so far
	Real m_ra3BestScore;					///< (no route) the best cell's score
	Int m_ra3BestIndex;						///< (route) the best cell's place along the route
	// OpenCNC (round 25 C b4, E1: 6ABD90 saves, 6AB380 / 6AB630 resume): a cut hierarchical search's lists, by the unit
	// that asked (the original keeps them on the request: ours on the pathfinder by the unit's ID); not saved
	struct RA3HierResumeCell { Int x, y, px, py; PathfindLayerEnum layer, playerLayer; Bool hasParent; UnsignedInt cost, total; };
	struct RA3HierResume { Int goalX, goalY; PathfindLayerEnum goalLayer; std::vector<RA3HierResumeCell> open, closed;
		Int closestX, closestY; PathfindLayerEnum closestLayer; };
	std::map<ObjectID, RA3HierResume> m_ra3HierResume;
	ObjectID m_ra3HierObj;					///< the unit the running hierarchical search is for (findPath / findClosestPath)
	ObjectID m_ra3HierCutFor;				///< ra3TakeHierCut
	Int m_ra3ExtendCount;					///< (e10_perf) the running request's req+152 (ra3SetExtendCount)
	Coord3D m_ra3RouteFrom, m_ra3RouteTo;	///< (e10_perf) the request's start and goal points (6AB380's this+20 / +32) for the route search
	Int m_ra3DiagHier;						///< (e5_r29, GGC_RA3_PFFRAME_LOG only) this frame's route search count
	Int m_ra3DiagExtends;					///< (e5_r29, GGC_RA3_PFFRAME_LOG only) this frame's extends run (put aside, ring 1)
	Bool m_ra3HierCount24;					///< (aiwalls step 3) the running hierarchical search counts as 6A6770 (see the .cpp)
	Path *m_ra3HierPath;					///< findPath's hierarchical route, kept for internalFindPath's best cell
	void ra3BeginSearch( Real capScale, PathfindCell *start, Bool trackBest );
	/// (path cap, p05f gap i) findClosestPath at the cap takes its best cell by the hierarchical route (6AEA20's rule);
	/// GGC_RA3_PATHCAP_CLOSEST_OLD=1: Generals' closest cell, as before
	static Bool ra3ClosestByRoute();
	Bool ra3CapReached() const { return m_ra3CapOn && m_ra3FrameCount - m_ra3SearchStart >= m_ra3Cap; }
	void ra3NoteBest( const Object *obj, PathfindCell *cell, const PathfindCell *goalCell, Int radius, Bool centerInCell,
		Bool isCrusher, LocomotorSurfaceTypeMask surfaces );
	Int ra3RouteIndex( const Coord3D &pos, Real &nodeZ );
	/// (aiwalls step 1, round 24 C 24.4.2: 691730) pos's progress along m_ra3HierPath (segment x 64 + share x 64, + 128 with
	/// round 25 C b3), projected on a window round from's segment k (round 25 C b1: k-1 .. k+2 from the far end back; before:
	/// k-2 .. k+1) (from < 0: all); dist: its distance off that segment; nodeZ: the segment's start height; -1 without a route
	Int ra3RouteProgress( Int from, const Coord3D &pos, Real &dist, Real &nodeZ );
	/// (round 25 C b3, E1: 68C0C0) the start's progress: the window round the segment that ends at the route node nearest the
	/// start (within 20 in height); GGC_RA3_START_PROGRESS_OLD=1: the whole route (ra3RouteProgress(-1))
	Int ra3StartProgress( const Coord3D &from, Real &dist, Real &nodeZ );
	/// (round 25 C b1 / b3) GGC_RA3_ROUTE_WINDOW_OLD=1 / GGC_RA3_START_PROGRESS_OLD=1
	static Bool ra3RouteWindowOld();
	static Bool ra3StartProgressOld();
	/// the segment a progress is on (b3's scale: less 2)
	static Int ra3ProgressSegment( Int p ) { return p / 64 - (ra3StartProgressOld() ? 0 : 2); }
	/// (aiwalls) GGC_RA3_HIER24_OLD=1: the route rules before round 24 (ra3RouteIndex)
	static Bool ra3Hier24Old();
	/// (aiwalls step 1) a new cell's progress from its parent's (a cell changing layers keeps the parent's)
	void ra3SetCellProgress( PathfindCell *cell, PathfindCell *parent, Bool centerInCell );
	/// (aiwalls step 2, round 24 C (a) 2) the corridor's cost of stepping from parent to cell (cell at x, y): d off the
	/// route in Red Alert 3 cells over 10: (d - 10) x 100; within 3 and further along: -5 (returned as a signed amount)
	Int ra3CorridorCost( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell );
	Bool ra3MoveAwayAllowed();

#if RTS_ZEROHOUR && RETAIL_COMPATIBLE_CRC
public:
	Bool					m_classifyFenceZeroInit;
#endif
};


inline void Pathfinder::setIgnoreObstacleID( ObjectID objID )
{
	m_ignoreObstacleID = objID;
}

inline void Pathfinder::worldToGrid( const Coord3D *pos, ICoord2D *cellIndex )
{
	cellIndex->x = REAL_TO_INT(pos->x/PATHFIND_CELL_SIZE);
	cellIndex->y = REAL_TO_INT(pos->y/PATHFIND_CELL_SIZE);
}

inline Bool Pathfinder::validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, Int x, Int y )
{
	return validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), getCell( layer, x, y ) );
}

inline Bool Pathfinder::validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const LocomotorSet& locomotorSet, const Coord3D *pos )
{

	Int x = REAL_TO_INT(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT(pos->y/PATHFIND_CELL_SIZE);

	return validMovementPosition( isCrusher, layer, locomotorSet, x, y );
}

inline const Coord3D *Pathfinder::getDebugPathPosition()
{
	return &debugPathPos;
}

inline void Pathfinder::setDebugPathPosition( const Coord3D *pos )
{
	debugPathPos = *pos;
}

inline Path *Pathfinder::getDebugPath()
{
	return debugPath;
}

inline void Pathfinder::addObjectToPathfindMap( class Object *obj )
{
	classifyObjectFootprint( obj, true );
}

inline void Pathfinder::removeObjectFromPathfindMap( class Object *obj )
{
	classifyObjectFootprint( obj, false );
}

inline PathfindCell *Pathfinder::getCell( PathfindLayerEnum layer, Int x, Int y )
{
	if (m_map != nullptr &&
		x >= m_extent.lo.x && x <= m_extent.hi.x &&
		y >= m_extent.lo.y && y <= m_extent.hi.y)
	{
		PathfindCell *cell = nullptr;
		if (layer > LAYER_GROUND && layer <= LAYER_LAST)
		{
			cell = m_layers[layer].getCell(x, y);
			if (cell)
				return cell;
		}
		return &m_map[x][y];
	}
	else
	{
		return nullptr;
	}
}

inline PathfindCell *Pathfinder::getCell( PathfindLayerEnum layer, const Coord3D *pos )
{
	ICoord2D cell;
	Bool overflow = worldToCell( pos, &cell );
	if (overflow) return nullptr;
	return getCell( layer, cell.x, cell.y );
}

inline PathfindCell *Pathfinder::getClippedCell( PathfindLayerEnum layer, const Coord3D *pos)
{
	ICoord2D cell;
	worldToCell( pos, &cell );
	return getCell( layer, cell.x, cell.y );
}

inline Bool Pathfinder::worldToCell( const Coord3D *pos, ICoord2D *cell )
{
	cell->x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	cell->y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);
	Bool overflow = false;
	if (cell->x < m_extent.lo.x) {overflow = true; cell->x = m_extent.lo.x;}
	if (cell->y < m_extent.lo.y) {overflow = true; cell->y = m_extent.lo.y;}
	if (cell->x > m_extent.hi.x) {overflow = true; cell->x = m_extent.hi.x;}
	if (cell->y > m_extent.hi.y) {overflow = true; cell->y = m_extent.hi.y;}
	return overflow;
}

