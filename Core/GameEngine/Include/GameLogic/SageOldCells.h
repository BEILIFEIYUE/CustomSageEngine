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

// FILE: SageOldCells.h ////////////////////////////////////////////////////////////////////////////
// Desc:   the SAGE games' pathfinder with Zero Hour's cells of 10 beside Red Alert 3's of 20: Command & Conquer 3's and Kane's Wrath's (their
//         cells are 10 wide), Command & Conquer 4's walls, and a game that goes back to an old way (a CSE_*_OLD switch). Red Alert 3's and
//         Uprising's own is RA3Pathfinder, which has none of this
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/RA3Pathfinder.h"

/// 6A56E0 (E1): an aircraft's path round the AIRCRAFT_PATH_AROUND buildings: 692910 moves the end out of them for a mover on wings, 6A26F0
/// puts three points round one a segment crosses
struct RA3SegmentIntersectsStruct
{
	Object *theTallBuilding;
	ObjectID ignoreBuilding;
};

//-------------------------------------------------------------------------------------------------
/** Made in RA3Pathfinder's place for a game that wants it (RA3Pathfinder::chooseForGame) */
//-------------------------------------------------------------------------------------------------
class SageOldCells : public RA3Pathfinder
{
public:
	SageOldCells();
	virtual ~SageOldCells() override;

	/// the game about to be played may want the cells of 10 (its walls are not known yet: ra3Map10Wanted says it for good, with the map)
	static Bool wanted();

	using RA3Pathfinder::getCell;
	using RA3Pathfinder::validMovementPosition;
	using RA3Pathfinder::validMovementTerrain;
	virtual Bool ra3Map10() const override { return m_ra3Map10; }
	virtual Bool ra3KeepsCells10() const override { return TRUE; }
	virtual RA3Locomotor* ra3ChooseBestLocomotor( const Object *obj, PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet, const Coord3D *pos, RA3Locomotor *curLocomotor ) const override;
	virtual Bool ra3LocomotorTemplateWorksAt( PathfindLayerEnum layer, const RA3LocomotorTemplate *lt, const Coord3D *pos ) const override;
	virtual Bool queueForPath( ObjectID id ) override;
	virtual Bool ra3NoRequests() const override;
	virtual Int ra3RequestCount() const override;
	virtual void ra3TakeRequest( ObjectID id ) override;
	virtual ObjectID ra3NextRequest() override;
	virtual void ra3RequestDone() override;
	virtual void ra3RequestsFirst( const std::vector<ObjectID> &ids, size_t from ) override;
	virtual void crc( Xfer *xfer ) override;
	virtual void snapPosition( Object *obj, Coord3D *pos ) override;
	virtual Bool goalPosition( Object *obj, Coord3D *pos ) override;
	virtual void snapClosestGoalPosition( Object *obj, Coord3D *pos ) override;
	virtual Bool adjustDestination( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest = nullptr ) override;
	virtual Bool slowDoesPathExist( Object *obj, const Coord3D *from, const Coord3D *to, ObjectID ignoreObject = INVALID_ID ) override;
	virtual void updateLayer( Object *obj, PathfindLayerEnum layer ) override;
	virtual void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer ) override;
	virtual void updatePos( Object *obj, const Coord3D *newPos ) override;
	virtual void removeGoal( Object *obj ) override;
	virtual void removePos( Object *obj ) override;
	virtual void getRadiusAndCenter( const Object *obj, Int &iRadius, Bool &center ) override;
	virtual void adjustGoalRA3v23( Object *obj, Coord3D *dest ) override;
	virtual Path *ra3AircraftPath( const Object *obj, const Coord3D *to, Real ahead ) override;
	virtual void ra3AirGoalClaim( Object *obj, const Coord3D &pt, Int n ) override;
	void ra3AirGoalUnclaim( Object *obj );		///< that claim given back
	virtual Bool oldGoalCellOf( const Object *u, Int &gX, Int &gY ) const override;
	// the claims, one unit a cell of 10, and an aircraft's goal in its own way
	void updateAircraftGoal( Object *obj, const Coord3D *newGoalPos );
	void updateGoal10( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer );
	void removeGoal10( Object *obj );
	void updatePos10( Object *obj, const Coord3D *newPos );
	void removePos10( Object *obj );
	Bool segmentIntersectsTallBuilding( const PathNode *curNode, PathNode *nextNode, ObjectID ignoreBuilding, Coord3D *insertPos1,
		Coord3D *insertPos2, Coord3D *insertPos3 );
	Bool circleClipsTallBuilding( const Coord3D *from, const Coord3D *to, Real radius, ObjectID ignoreBuilding, Coord3D *adjustTo );
	virtual void internal_classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual Path *patchPath( const Object *obj, const PathfindLocoProps& locomotorSet, Path *originalPath, Bool blocked ) override;
	virtual Path *findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override;
	virtual Bool validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindCell *toCell, PathfindCell *fromCell = nullptr ) override;
	virtual Bool validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos ) override;
	virtual Bool isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindLayerEnum layer, const Coord3D& startWorld,
		const Coord3D& endWorld, Bool blocked, Bool allowPinched ) override;
	virtual Bool adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest) override;
	virtual void classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual void reset() override;
	virtual Bool ra3PathOverStandingAllies(const Object *obj, Path *path) override;
	virtual Bool nearestStandableRA3(const Object *obj, Coord3D *pos) override;
	virtual void adjustGoalRA3(Object *obj, Coord3D *dest) override;
	virtual Bool ra3GoalFits(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell) override;
	virtual void reclassifyRA3Bridge(Bridge *theBridge) override;

	// (RA3Pathfinder's, on them)
	virtual PathfindLayerEnum oldAddRA3Bridge( PathfindLayerEnum layer ) override;
	virtual Bool oldCellsReady() const override;
	virtual void oldSample( Int X, Int Y, Bool &cliff, Bool &water ) const override;
	virtual Bool oldStampedBy( ObjectID id, Int X, Int Y ) override;
	virtual Bool oldZonesMade() override;
	void oldClaimAircraftGoal( Object *obj, const ICoord2D &newCell, Int radius, Int numCellsAbove );
	void oldUnclaimGoal( Object *obj, const ICoord2D &goalCell, Int radius, Int numCellsAbove );
	void oldClaimGoal( Object *obj, PathfindLayerEnum layer, const ICoord2D &newCell, Int radius, Int numCellsAbove, Bool doLayer, Bool doGround );
	void oldClaimPos( Object *obj, PathfindLayerEnum layer, const ICoord2D &curCell, const ICoord2D &newCell, Int radius, Int numCellsAbove, Bool doLayer, Bool doGround );
	void oldUnclaimPos( Object *obj, PathfindLayerEnum layer, const ICoord2D &curCell, Int radius, Int numCellsAbove );
	void oldUnclaimAirGoal( Object *obj, const ICoord2D &gc, Int n );
	void oldClaimAirGoal( Object *obj, const ICoord2D &gc, Int n );
	virtual Bool oldAirGoalFree( Int X, Int Y, Int h, Bool odd, ObjectID me ) override;
	virtual Bool oldAirCellFree( const Object *obj, Int i, Int j ) const override;
	virtual Bool oldAirSpotFree( const Object *obj, Int i, Int j ) override;
	virtual Int oldUnitsInCell( Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut ) override;
	virtual Int oldGoalUnitsInCell( Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut ) override;
	virtual Bool oldSqueezeStepFits( const Object *obj, PathfindLayerEnum layer, Int n, Int x0, Int y0, const Object *rideIn, Bool horde, Bool throughInfantry, Bool throughEnemyVehicles ) override;
	virtual Bool oldStandClaim( Object *obj, Int stCi, Int stCj, PathfindLayerEnum stLayer, ObjectID ignore, Bool standPTI, Bool standPTEV ) override;
	void oldAdjustGoalRA3v23( Object *obj, Coord3D *dest, Int iRadius, Bool center, Int w, Bool ra3Grid, Int step, PathfindLayerEnum layer, const ICoord2D &cell );
	virtual const char *oldGoalClaimed( Object *obj, PathfindLayerEnum bl, Int i, Int j ) override;
	virtual Bool oldAdjustGoalNearestRA3( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick ) override;
	void oldSnapClosestGoalPosition( Object *obj, Coord3D *pos );
	Bool oldAdjustDestination( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest );
	RA3Locomotor *oldBestLocomotor( PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet, const Coord3D *pos ) const;
	virtual Bool oldLineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags, Bool optimizer, Bool *passedFriends, Bool firstCellExempt, Bool lineMoving, PathfindLayerEnum layer, LocomotorSurfaceTypeMask surfaces ) override;
	virtual Int oldCellsAlongLine( const Coord3D &from, const Coord3D &to, PathfindLayerEnum layer, Int (*proc)( Pathfinder *, PathfindCell *, PathfindCell *, Int, Int, void * ), void *userData ) override;
	virtual Bool oldCellFits( const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center ) override;
	Int oldSegmentIntersects( const Coord3D &fromPos, const Coord3D &toPos, RA3SegmentIntersectsStruct &info );
	virtual Bool oldViewBlocked( const Object *attacker, const Coord3D &attackerPos, const Object *victim, const Coord3D &victimPos ) override;
	virtual Bool oldMoveAllies( Object *obj, Path *path ) override;
	virtual Bool oldMoveAlliesRA3( Object *obj, Path *path ) override;
	virtual Path *oldFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *rawTo, Bool ra3NoGZ ) override;
	virtual Path *oldMoveAwayFromPath( Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2, Bool ra3Reject ) override;
	virtual Path *oldFindAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Object *victim, const Coord3D *victimPos, const Weapon *weapon ) override;
	virtual Path *oldFindSafePath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *repulsorPos1, const Coord3D *repulsorPos2, Real repulsorRadius ) override;

	virtual void cleanOpenAndClosedLists();
	virtual Path *internalFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to);
	virtual Path *internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from, const Coord3D *to, Bool crusher, Bool closestOK);
	virtual void processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &deltaPathfindCell, PathfindCell *parentCell, PathfindCell *goalCell, zoneStorageType parentZone, zoneStorageType *examinedZones, Int &numExZones, Bool crusher, Int &cellCount);
	virtual Bool checkForAdjust(Object *, const PathfindLocoProps& locomotorSet, Bool isHuman, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest, const Coord3D *groupDest);
	virtual Bool checkForPossible(const Object *obj, Bool isCrusher, Int fromZone, Bool center, const PathfindLocoProps& locomotorSet, Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle);
	virtual Bool checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell);
	virtual Bool checkForMovement(const Object *obj, TCheckMovementInfo &info);
	virtual Int examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell, const PathfindLocoProps& locomotorSet, Bool isHumanPlayer, Bool centerInCell, Int radius, const ICoord2D &startCellNdx, const Object *obj, Int attackDistance);
	virtual void classifyMap();
	virtual void classifyFence( Object *obj, Bool insert );
	virtual Path *buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Bool blocked );
	virtual void checkChangeLayers(PathfindCell *parentCell);
	// --- the cells of 10
	virtual PathfindCell *getCell( PathfindLayerEnum layer, Int x, Int y ) override;
	virtual Bool clientSafeQuickDoesPathExist( const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to ) override;
	virtual Bool clientSafeQuickDoesPathExistForUI( const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to ) override;
	virtual void forceMapRecalculation() override;
	virtual Path *findGroundPath( const Coord3D *from, const Coord3D *to, Int pathRadius, Bool crusher) override;
	virtual void changeBridgeState( PathfindLayerEnum layer, Bool repaired ) override;
	virtual Bool findBrokenBridge(const PathfindLocoProps &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID *bridgeID) override;
	virtual void newMap() override;
	virtual void moveAlliesAwayFromDestination( Object *obj,const Coord3D& destination) override;
	virtual Bool isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer, const Coord3D& endWorld, Int pathDiameter) override;
	virtual Bool adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos, const Weapon *weapon, Coord3D *dest) override;
	virtual PathfindLayerEnum addBridge(Bridge *theBridge) override;
	virtual Bool isPointOnWall(const Coord3D *pos) override;
	static void classifyMapCell( Int x, Int y, PathfindCell *cell);					///< Classify the given map cell
	Int clearCellForDiameter( Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter );		///< Return true if given position is a valid movement location
#if RETAIL_COMPATIBLE_PATHFINDING
	void forceCleanCells();
#endif

protected:
	Path *findHierarchicalPath( Bool isHuman, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to, Bool crusher);
	Path *findClosestHierarchicalPath( Bool isHuman, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to, Bool crusher);
	Bool checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon, const Object *victim, const Coord3D *victimPos, Int iRadius, Bool center,Coord3D *dest) ;
	Path *findNavMeshAttackPath(const Object *obj, const Coord3D *from, const Object *victim, const Coord3D *victimPos,
		const Weapon *weapon, Int radius, Bool centerInCell);	///< CustomSageEngine (new pathfinding): the navmesh's attack path, or null
	enum {NO_ATTACK=0};
	Int checkPathCost(Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to);
	void tightenPath(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *from, const Coord3D *to);
	/**
		return 0 to continue iterating the line, nonzero to terminate the iteration.
		the nonzero result will be returned as the result of iterateCellsAlongLine().
		iterateCellsAlongLine will return zero if it completes.
	*/
	Int iterateCellsAlongLine(const Coord3D& startWorld, const Coord3D& endWorld, PathfindLayerEnum layer, CellAlongLineProc proc, void* userData);
	Int iterateCellsAlongLine(const ICoord2D &start, const ICoord2D &end, PathfindLayerEnum layer, CellAlongLineProc proc, void* userData);
	static Int groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	void noteWalkabilityChange( Object *obj, Bool insert );	///< CustomSageEngine: its cells change: the navmesh tiles, the flow fields
	Path *buildGroundPath( Bool isCrusher,const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Int pathDiameter );	///< Work backwards from goal cell to construct final path
	Path *buildHierarchicalPath( const Coord3D *fromPos, PathfindCell *goalCell);	///< Work backwards from goal cell to construct final path
	void  prependCells( Path *path, const Coord3D *fromPos, PathfindCell *goalCell, Bool center ); ///< Add pathfind cells to a path.
	void debugShowSearch( Bool pathFound );				///< Show all cells touched in the last search
	static LocomotorSurfaceTypeMask validLocomotorSurfacesForCellType(PathfindCell::CellType t);
	bool checkCellOutsideExtents(ICoord2D& cell);
#if defined(RTS_DEBUG)
	virtual void doDebugIcons() override;
#endif

	/// This uses WAY too much memory.  Should at least be array of pointers to cells w/ many fewer cells
	PathfindCell *m_blockOfMapCells;		///< Pathfinding map - contains iconic representation of the map
	PathfindCell **m_map;		///< Pathfinding map indexes - contains matrix indexing into the map.

	PathfindCellList m_openList;									///< Cells ready to be explored
	PathfindCellList m_closedList;								///< Cells already explored

	PathfindZoneManager m_zoneManager;						///< Handles the pathfind zones.

	PathfindLayer m_layers[LAYER_LAST+1];

	void oldNewMap();
	void oldChangeBridgeState( PathfindLayerEnum layer, Bool repaired );

	// CustomSageEngine (push E change 1, round 25 A section 8.1 / 8.3): Red Alert 3's NORMAL search's open list (a
	// binary heap with its own tie rules) and an extend's seeds. Not saved
	struct RA3HeapEntry { UnsignedInt key; PathfindCell *cell; };
	struct RA3TerrainLineInfo { Bool isCrusher; LocomotorSurfaceTypeMask surfaces; Int radius; Bool centerInCell; Bool allowPinched;
		Bool exempt; Int exemptRX; Int exemptRY; };
	// CustomSageEngine (round 25 C b4, E1: 6ABD90 saves, 6AB380 / 6AB630 resume): a cut hierarchical search's lists, by the unit
	// that asked (the original keeps them on the request: ours on the pathfinder by the unit's ID); not saved
	struct RA3HierResumeCell { Int x, y, px, py; PathfindLayerEnum layer, playerLayer; Bool hasParent; UnsignedInt cost, total; };
	struct RA3HierResume { Int goalX, goalY; PathfindLayerEnum goalLayer; std::vector<RA3HierResumeCell> open, closed;
		Int closestX, closestY; PathfindLayerEnum closestLayer; };

	Bool ra3SearchStep( const Object *obj, PathfindCell *parentCell, const ICoord2D &newCoord, Bool centerInCell,
		LocomotorSurfaceTypeMask surfaces, Bool isCrusher, RA3CellCtx &ctx );
	void ra3OptimizePath( const Object *obj, Path *path );
	static Int ra3TerrainLineCallback( Pathfinder *pf, PathfindCell *from, PathfindCell *to, Int to_x, Int to_y, void *userData );
 	static Int examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	/// (CustomSageEngine, Red Alert 3, bridges, 23.7.1) ra3WaterOnly: a bridge's centre piece or end cap: its water cells alone (6A7900)
	void internal_classifyObjectFootprint( Object *obj, Bool insert, Bool ra3WaterOnly);	///< Classify the cells under the given object If 'insert' is true, object is being added If 'insert' is false, object is being removed
	/// (round 26 B 8.1) the original's MOVE AWAY FROM search (C18B60) on its cells
	Path *ra3MoveAwaySearch( Object *obj, Object *asker, Path *askerPath, Path *path2 );
	void ra3HeapSiftUp( Int h, const RA3HeapEntry &e );
	void ra3HeapPush( PathfindCell *cell, UnsignedInt key );
	PathfindCell *ra3HeapPop();
	Int ra3HeapRelease();
	Bool ra3BlockFirstSeen( const ICoord2D &coord, PathfindLayerEnum layer );
	Int ra3CorridorH( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell );
	PathfindCell *ra3SeedSearch( PathfindCell *unitCell, PathfindCell *goalCell, Bool centerInCell );
	void ra3BeginSearch( Real capScale, PathfindCell *start, Bool trackBest );
	/// (path cap, p05f gap i) findClosestPath at the cap takes its best cell by the hierarchical route (6AEA20's rule);
	/// CSE_RA3_PATHCAP_CLOSEST_OLD=1: Generals' closest cell, as before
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
	/// start (within 20 in height); CSE_RA3_START_PROGRESS_OLD=1: the whole route (ra3RouteProgress(-1))
	Int ra3StartProgress( const Coord3D &from, Real &dist, Real &nodeZ );
	/// (round 25 C b1 / b3) CSE_RA3_ROUTE_WINDOW_OLD=1 / CSE_RA3_START_PROGRESS_OLD=1
	static Bool ra3RouteWindowOld();
	static Bool ra3StartProgressOld();
	/// the segment a progress is on (b3's scale: less 2)
	static Int ra3ProgressSegment( Int p ) { return p / 64 - (ra3StartProgressOld() ? 0 : 2); }
	/// (aiwalls) CSE_RA3_HIER24_OLD=1: the route rules before round 24 (ra3RouteIndex)
	static Bool ra3Hier24Old();
	/// (aiwalls step 1) a new cell's progress from its parent's (a cell changing layers keeps the parent's)
	void ra3SetCellProgress( PathfindCell *cell, PathfindCell *parent, Bool centerInCell );
	/// (aiwalls step 2, round 24 C (a) 2) the corridor's cost of stepping from parent to cell (cell at x, y): d off the
	/// route in Red Alert 3 cells over 10: (d - 10) x 100; within 3 and further along: -5 (returned as a signed amount)
	Int ra3CorridorCost( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell );
	/// (round 25 C b4) CSE_RA3_HIER_RESUME_OLD=1: a cut hierarchical search starts afresh next time
	static Bool ra3HierResumeOld();
	static Int linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	/// a goal claim of another's on the cell of 20 over that cell of 10 refuses obj the place: by 69FCF0's rule (original), or
	/// checkDestination's
	Bool ra3GoalRefused( const Object *obj, Int x, Int y, PathfindLayerEnum layer, Bool aircraft, Bool original ) const;
	Bool ra3Map10Wanted() const;

	Bool					m_ra3Map10 = TRUE;	///< ra3Map10: read with the map; not saved
	std::vector<RA3HeapEntry> m_ra3Heap;
	Bool					m_ra3HeapOn;		///< the running search's open list is m_ra3Heap (internalFindPath)
	UnsignedInt				m_ra3PopKey;		///< the key of the cell last taken off it
	Bool m_ra3CapOn;						///< the running search is capped
	Int m_ra3Cap;							///< its cap
	Bool m_ra3TrackBest;					///< the running search keeps its best cell (6AEA20)
	PathfindCell *m_ra3StartCell;			///< the running search's start (never its best cell)
	PathfindCell *m_ra3Best;				///< its best cell so far
	Real m_ra3BestScore;					///< (no route) the best cell's score
	Int m_ra3BestIndex;						///< (route) the best cell's place along the route
	std::map<ObjectID, RA3HierResume> m_ra3HierResume;
	ObjectID m_ra3HierObj;					///< the unit the running hierarchical search is for (findPath / findClosestPath)
	Bool m_ra3HierCount24;					///< (aiwalls step 3) the running hierarchical search counts as 6A6770 (see the .cpp)
	Path *m_ra3HierPath;					///< findPath's hierarchical route, kept for internalFindPath's best cell
};

inline PathfindCell *SageOldCells::getCell( PathfindLayerEnum layer, Int x, Int y )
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
