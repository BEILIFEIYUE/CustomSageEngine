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

#include "Common/GameType.h"
#include <map>	// (OpenCNC round 25 C b4: the resumed hierarchical searches)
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
	void processPathfindQueue(); ///< Process some or all of the queued pathfinds.
	/// OpenCNC (P0-5 path cap, rules 4; IDA round 23 23.1): Red Alert 3's per-search cap, partial path and frame budget
	/// (AIPathfind.cpp, before processPathfindQueue). True under rules 4 unless GGC_RA3_PATHCAP_OLD=1
	static Bool ra3PathCapOn();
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
	void removeObjectFromPathfindMap( class Object *obj );	///< De-classify the given object's cells in the map

	void removeUnitFromPathfindMap( Object *obj );	///< De-classify the given mobile unit's cells in the map
	void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer);		///< Update the given mobile unit's cells in the map
	void updateAircraftGoal( Object *obj, const Coord3D *newGoalPos);		///< Update the given aircraft unit's cells in the map
	void removeGoal( Object *obj);		///< Removes the given mobile unit's goal cells in the map
	void updatePos( Object *obj, const Coord3D *newPos);		///< Update the given mobile unit's cells in the map
	void removePos( Object *obj);		///< Removes the unit's position cells from the map

	Bool moveAllies(Object *obj, Path *path);
	/// (OpenCNC, rules 4 M3 item 3) Red Alert 3's path scan (696570 -> 694930): moveAllies for a unit that gives way as
	/// the original (AIUpdateInterface::ra3YieldOn)
	Bool moveAlliesRA3(Object *obj, Path *path);
	/// OpenCNC (rules 4, M3): the path's footprint is over a cell of a standing friendly unit (as the grid's search sees it)
	Bool ra3PathOverStandingAllies(const Object *obj, Path *path);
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
	Bool adjustGoalNearestRA3(Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest);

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
	Bool checkForPossible(Bool isCrusher, Int fromZone,  Bool center, const LocomotorSet& locomotorSet,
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


	// Pathfind queue
	ObjectID			m_queuedPathfindRequests[PATHFIND_QUEUE_LEN];
	Int						m_queuePRHead;
	Int						m_queuePRTail;
	Int						m_cumulativeCellsAllocated;

	// OpenCNC (P0-5 path cap, rules 4): AIPathfind.cpp, before processPathfindQueue. Not saved, not in the CRC
	Int m_ra3FrameCount;					///< this frame's counted cells, every search's (RA3's pathfinder +24)
	Int m_ra3ExtraMoveAway;					///< move-away searches let through over the frame's budget (+32)
	Bool m_ra3CapOn;						///< the running search is capped
	Int m_ra3SearchStart;					///< m_ra3FrameCount when it began
	Int m_ra3Cap;							///< its cap
	Bool m_ra3WantPartial;					///< computePath's main findPath: a partial path is wanted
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
	if (x >= m_extent.lo.x && x <= m_extent.hi.x &&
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

