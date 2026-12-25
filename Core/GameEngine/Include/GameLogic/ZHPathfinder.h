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
// Desc:   Zero Hour's pathfinder: its search, its cells' classification, its claims, its goal places. Pathfinder (AIPathfind.h) is what every
//         game's has: the grid, the bridges' layers, the queue. A SAGE game's is RA3Pathfinder
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/AIPathfind.h"

//-------------------------------------------------------------------------------------------------
class ZHPathfinder final : public Pathfinder
{
public:
	ZHPathfinder();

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
	virtual void updateAircraftGoal( Object *obj, const Coord3D *newGoalPos) override;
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
	virtual void cleanOpenAndClosedLists() override;
	virtual Bool adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest=nullptr) override;
	virtual Bool adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest) override;
	virtual void snapPosition(Object *obj, Coord3D *pos) override;
	virtual void snapClosestGoalPosition(Object *obj, Coord3D *pos) override;
	virtual Bool goalPosition(Object *obj, Coord3D *pos) override;
	virtual void updateLayer(Object *obj, PathfindLayerEnum layer) override;

protected:
	virtual Path *findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to) override;
	virtual Path *findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override;
	virtual Path *findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon ) override;
	virtual Path *findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) override;
	virtual Path *patchPath( const Object *obj, const PathfindLocoProps& locomotorSet,
		Path *originalPath, Bool blocked ) override;
	virtual Path *internalFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to) override;
	virtual Path *internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from, const Coord3D *to, Bool crusher, Bool closestOK) override;
	virtual void processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &deltaPathfindCell,
																PathfindCell *parentCell,
																PathfindCell *goalCell, zoneStorageType parentZone,
																zoneStorageType *examinedZones, Int &numExZones,
																Bool crusher, Int &cellCount) override;
	virtual Bool checkForAdjust(Object *, const PathfindLocoProps& locomotorSet, Bool isHuman, Int cellX, Int cellY,
		PathfindLayerEnum layer, Int iRadius, Bool center,Coord3D *dest, const Coord3D *groupDest) override;
	virtual Bool checkForPossible(const Object *obj, Bool isCrusher, Int fromZone,  Bool center, const PathfindLocoProps& locomotorSet,
		Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle) override;
	virtual void getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center) override;
	virtual Bool checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell) override;
	virtual Bool checkForMovement(const Object *obj, TCheckMovementInfo &info) override;
	virtual Int examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell,
										const PathfindLocoProps& locomotorSet, Bool isHumanPlayer,
										Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
										const Object *obj, Int attackDistance) override;
	virtual void classifyMap() override;
	virtual void classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual void internal_classifyObjectFootprint( Object *obj, Bool insert ) override;
	virtual void classifyFence( Object *obj, Bool insert ) override;
	virtual Path *buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Bool blocked ) override;
	virtual void checkChangeLayers(PathfindCell *parentCell) override;

	Bool checkForLanding( Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center, Coord3D *dest );
	Bool segmentIntersectsTallBuilding(const PathNode *curNode, PathNode *nextNode,
		ObjectID ignoreBuilding, Coord3D *insertPos1, Coord3D *insertPos2, Coord3D *insertPos3);	///< Return true if the straight line between the given points intersects a tall building.
	Bool circleClipsTallBuilding(const Coord3D *from, const Coord3D *to, Real radius, ObjectID ignoreBuilding, Coord3D *adjustTo);	///< Return true if the circle at the end of the line between the given points intersects a tall building.

	static Int linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
	static Int segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);
};
