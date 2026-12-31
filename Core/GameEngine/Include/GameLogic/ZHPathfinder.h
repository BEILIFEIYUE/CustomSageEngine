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

// FILE: ZHPathfinder.h ////////////////////////////////////////////////////////////////////////////
// Desc:   Zero Hour's pathfinder: its cells of 10, their zones and the bridges' layers, its search, its claims, its goal places. Pathfinder
//         (AIPathfind.h) is what every game's has: the queue, the questions the rest of the game asks. A SAGE game's is RA3Pathfinder
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/AIPathfind.h"

//-------------------------------------------------------------------------------------------------
class ZHPathfinder final : public Pathfinder
{
public:
	ZHPathfinder();
	virtual ~ZHPathfinder() override;
	using Pathfinder::getCell;

	/// a Zero Hour game's (RA3Pathfinder::create); the SAGE games have none, nor who asks it
	static ZHPathfinder *get();

	Locomotor *chooseBestLocomotorForPosition( PathfindLayerEnum layer, LocomotorSet *locomotorSet, const Coord3D *pos );
	/// a spot near dest to land on that no other unit has
	Bool adjustToLandingDestination( Object *obj, Coord3D *dest );

	virtual void reset() override;
	virtual Bool slowDoesPathExist( Object *obj, const Coord3D *from, const Coord3D *to, ObjectID ignoreObject=INVALID_ID ) override;
	virtual Bool queueForPath(ObjectID id) override;
	virtual void processPathfindQueue() override;
	virtual Path *getAircraftPath( const Object *obj, const Coord3D *to) override;
	virtual void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer) override;
	void updateAircraftGoal( Object *obj, const Coord3D *newGoalPos);
	virtual void removeGoal( Object *obj) override;
	virtual void updatePos( Object *obj, const Coord3D *newPos) override;
	virtual void removePos( Object *obj) override;
	virtual Bool moveAllies(Object *obj, Path *path) override;
	virtual Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2) override;
	using Pathfinder::validMovementPosition;
	virtual Bool validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindCell *toCell, PathfindCell *fromCell = nullptr ) override;
	using Pathfinder::validMovementTerrain;
	virtual Bool validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos ) override;
	virtual Bool isAttackViewBlockedByObstacle(const Object* obj, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos) override;
	virtual Bool isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindLayerEnum layer, const Coord3D& startWorld,
		const Coord3D& endWorld, Bool blocked, Bool allowPinched ) override;
	virtual void cleanOpenAndClosedLists();
	virtual Bool adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest=nullptr) override;
	virtual Bool adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest) override;
	virtual void snapPosition(Object *obj, Coord3D *pos) override;
	virtual void snapClosestGoalPosition(Object *obj, Coord3D *pos) override;
	virtual Bool goalPosition(Object *obj, Coord3D *pos) override;
	virtual void updateLayer(Object *obj, PathfindLayerEnum layer) override;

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


	virtual Path *findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to) override;
	virtual Path *findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override;
	virtual Path *findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon ) override;
	virtual Path *findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) override;
	virtual Path *patchPath( const Object *obj, const PathfindLocoProps& locomotorSet,
		Path *originalPath, Bool blocked ) override;
	virtual Path *internalFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to);
	virtual Path *internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from, const Coord3D *to, Bool crusher, Bool closestOK);
	virtual void processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &deltaPathfindCell,
																PathfindCell *parentCell,
																PathfindCell *goalCell, zoneStorageType parentZone,
																zoneStorageType *examinedZones, Int &numExZones,
																Bool crusher, Int &cellCount);
	virtual Bool checkForAdjust(Object *, const PathfindLocoProps& locomotorSet, Bool isHuman, Int cellX, Int cellY,
		PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest, const Coord3D *groupDest);
	virtual Bool checkForPossible(const Object *obj, Bool isCrusher, Int fromZone,  Bool center, const PathfindLocoProps& locomotorSet,
		Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle);
	virtual void getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center) override;
	virtual Bool checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell);
	virtual Bool checkForMovement(const Object *obj, TCheckMovementInfo &info);
	virtual Int examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell,
										const PathfindLocoProps& locomotorSet, Bool isHumanPlayer,
										Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
										const Object *obj, Int attackDistance);
	virtual void classifyMap();
	virtual void classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual void internal_classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual void classifyFence( Object *obj, Bool insert );
	virtual Path *buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Bool blocked );
	virtual void checkChangeLayers(PathfindCell *parentCell);

	Bool checkForLanding( Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center, Coord3D *dest );
	Bool segmentIntersectsTallBuilding(const PathNode *curNode, PathNode *nextNode,
		ObjectID ignoreBuilding, Coord3D *insertPos1, Coord3D *insertPos2, Coord3D *insertPos3);	///< Return true if the straight line between the given points intersects a tall building.
	Bool circleClipsTallBuilding(const Coord3D *from, const Coord3D *to, Real radius, ObjectID ignoreBuilding, Coord3D *adjustTo);	///< Return true if the circle at the end of the line between the given points intersects a tall building.

	static Int linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
};

inline PathfindCell *ZHPathfinder::getCell( PathfindLayerEnum layer, Int x, Int y )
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
