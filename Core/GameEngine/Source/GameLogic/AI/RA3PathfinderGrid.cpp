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

// FILE: RA3PathfinderGrid.cpp ///////////////////////////////////////////////////////////////////////
// Desc:   what the SAGE games' pathfinder (RA3Pathfinder.h) answers for a unit, a point or a line: the claims, the goal's place, the line
//         and view tests, an aircraft's path. The addresses are Red Alert 3 1.12's
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/PerfStats.h"
#include "Common/SageGame.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "AIPathfindInternal.h"

namespace RA3AI
{
Bool unitViewBlocked( const Object *obj, const Coord3D &from, const Object *target, const Coord3D &to );	// (RA3FsmTable.cpp)
}

/// The original's way: rules 4, the switch not 1
static Bool asOriginal( const char *old )
{
	return RA3Pathfinder::ra3Rules4Game() && !( old != nullptr && old[0] == '1' );
}
/// ... for what Command & Conquer 3 does another way, or was not read in it (its cells are 10 wide: 6F94C2, 6F9460)
static Bool asRedAlert3( const char *old )
{
	return asOriginal( old ) && !Sage::tiberiumGame();
}

Bool RA3Pathfinder::ra3IdleClaimOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_IDLE_CLAIM_OLD") ); }
Bool RA3Pathfinder::ra3MoveEndClaimOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_MOVEEND_CLAIM_OLD") ); }
Bool RA3Pathfinder::ra3WayPathSnapOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_WAYPATH_SNAP_OLD") ); }
Bool RA3Pathfinder::ra3AirAttackSpotOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_AIR_ATTACK_SPOT_OLD") ); }
Bool RA3Pathfinder::ra3ExitTerrainOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_EXIT_TERRAIN_OLD") ); }
Bool RA3Pathfinder::ra3NavBridgeReachOn() { return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_NAVBRIDGE_REACH_OLD") ); }

//-------------------------------------------------------------------------------------------------
/// 6FB400 (E1): 6B1B40 with the unit's own place and layer. Not one still at 0 0 0: it is being made (7F8DC0 asks the same)
void RA3Pathfinder::ra3ClaimOwnPlace( Object *obj )
{
	if (obj == nullptr)
		return;
	const Coord3D at = *obj->getPosition();
	if (at.x != 0.0f || at.y != 0.0f || at.z != 0.0f)
		updateGoal( obj, &at, obj->getLayer() );
}

//-------------------------------------------------------------------------------------------------
/// 68B0B0 (E1): may a mover with these surfaces be over the point's cell; a structure's cell and an impassable one: yes. The original reads
/// its 20-unit cell and the mover template's own surface bits; this is our 10-unit cell and our bits
Bool RA3Pathfinder::validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos)
{
	Int x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);

	PathfindCell *toCell = nullptr;
	toCell = getCell( layer, x, y );

	if (toCell == nullptr)
		return false;
	// Only do terrain, not obstacle cells.  jba.
	if (toCell->getType()==PathfindCell::CELL_OBSTACLE) return true;
	if (toCell->getType()==PathfindCell::CELL_IMPASSABLE) return true;
	const Bool byType = asOriginal( GGC_LOGIC_ENV("GGC_RA3_TERRAINTYPE_OLD") );	// (68B0B0: the cell's bits 4-9 not 1, its type 0)
	if (toCell->getLayer()!=LAYER_GROUND && (byType ? toCell->getType() == PathfindCell::CELL_CLEAR : toCell->getLayer() == PathfindCell::CELL_CLEAR)) {
		return true;
	}
	// check validity of destination cell
	LocomotorSurfaceTypeMask acceptableSurfaces = validLocomotorSurfacesForCellType(toCell->getType());
	if ((legalSurfaces & acceptableSurfaces) == 0)
		return false;
	return true;
}

/// 696FC0 (E1) is the original's gate, on its 20-unit cells (ra3G20GateC): the ignored obstacle's cell yes, then the cell type's surfaces
/// (CB122C) against the mover's. This one serves the searches on our 10-unit cells, which the original does not have
Bool RA3Pathfinder::validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces,
																			 PathfindCell *toCell, PathfindCell *fromCell )
{
	if (toCell == nullptr)
		return false;

	// check if the destination cell is classified as an obstacle,
	// and we happen to be ignoring it
	if (toCell->isObstaclePresent( m_ignoreObstacleID ))
		return true;

	if (isCrusher && toCell->isObstacleFence()) {
		return true;
	}

	// check validity of destination cell
	LocomotorSurfaceTypeMask cellSurfaces = validLocomotorSurfacesForCellType(toCell->getType());
	if ((cellSurfaces & acceptableSurfaces) == 0)
		return false;

	return true;
}

/// The units in the way on our 10-unit cells, for the searches on them. The original's is 69BBF0 on its 20-unit cells (ra3CellUnitRule);
/// it has no such search
Bool RA3Pathfinder::checkForMovement(const Object *obj, TCheckMovementInfo &info)
{
	info.allyFixedCount = 0;
	info.allyMoving = false;
	info.allyGoal = false;
	info.enemyFixed = false;

	const Int		maxAlly = 5;
	ObjectID		allies[maxAlly];
	Int					numAlly = 0;

	if (!obj) {
		return true; // not object can move there.
	}

	ObjectID ignoreId = INVALID_ID;
	if (obj->getAIUpdateInterface()) {
		ignoreId =  obj->getAIUpdateInterface()->getIgnoredObstacleID();
	}

	Int numCellsAbove = info.radius;
	if (info.centerInCell) numCellsAbove++;
	Int i, j;
//	Bool isInfantry = obj->isKindOf(KINDOF_INFANTRY);
	for (i=info.cell.x-info.radius; i<info.cell.x+numCellsAbove; i++) {
		for (j=info.cell.y-info.radius; j<info.cell.y+numCellsAbove; j++) {
			PathfindCell	*cell = getCell(info.layer,i, j);
			if (!cell) {
				return false; // off the map, so can't move here.
			}

			PathfindCell::CellFlags flags = cell->getFlags();
			if ((flags == PathfindCell::UNIT_GOAL) || (flags == PathfindCell::UNIT_GOAL_OTHER_MOVING)) {
				info.allyGoal = true;
			} else if (flags == PathfindCell::NO_UNITS) {
				continue;  // Nobody is here, so it's ok.
			}

			ObjectID posUnit = cell->getPosUnit();
			if (posUnit == obj->getID()) {
				continue; // we got it.
			}

			if (posUnit == ignoreId) {
				continue; // we are ignoring this one.
			}

			Bool check = false;
			Object *unit = nullptr;
			if (flags == PathfindCell::UNIT_PRESENT_MOVING || flags == PathfindCell::UNIT_GOAL_OTHER_MOVING) {
				unit = TheGameLogic->findObjectByID(posUnit);
				// order matters: we want to know if I consider it to be an ally, not vice versa
				if (unit && obj->getRelationship(unit) == ALLIES) {
					info.allyMoving = true;
				}
				if (info.considerTransient) {
					check = true;
				}
			}
			if (flags == PathfindCell::UNIT_PRESENT_FIXED) {
				check = true;
				unit = TheGameLogic->findObjectByID(posUnit);
			}
			if (check && unit!=nullptr) {
				if (obj->getAIUpdateInterface() && obj->getAIUpdateInterface()->getIgnoredObstacleID()==unit->getID()) {
					// Don't check if it's the ignored obstacle.
					check = false;
				}
			}
			if (!check || !unit) {
				continue;
			}

			if (obj->isKindOf(KINDOF_INFANTRY) && unit->isKindOf(KINDOF_INFANTRY)) {
				// Infantry can run through infantry.
				continue; //
			}
			// See if it is an ally.
			// order matters: we want to know if I consider it to be an ally, not vice versa
			if (obj->getRelationship(unit) == ALLIES) {
				if (!unit->getAIUpdateInterface()) {
					return false; // can't path through not-idle units.
				}
				Bool found = false;
				Int k;
				for (k=0; k<numAlly; k++) {
					if (allies[k] == unit->getID()) {
						found = true;
					}
				}
				if (!found) {
					info.allyFixedCount++;
					if (numAlly < maxAlly) {
						allies[numAlly] = unit->getID();
						numAlly++;
					}
				}
			} else {
				Bool canCrush = obj->canCrushOrSquish( unit, TEST_CRUSH_OR_SQUISH );
				if (!canCrush) {
					info.enemyFixed = true;
				}
			}
		}
	}
	return true;
}

/// 6A7380 -> 68B140 (E1) is the original's line test (ra3LineQuery / ra3G20Line). This one is for what still walks our 10-unit cells
struct RA3LinePassableStruct
{
	const Object *obj;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	Int radius;
	Bool centerInCell;
	Bool blocked;
	Bool allowPinched;
};

/*static*/ Int RA3Pathfinder::linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	RA3Pathfinder *pf = static_cast<RA3Pathfinder *>(pathfinder);
	const RA3LinePassableStruct* d = (const RA3LinePassableStruct*)userData;

	Bool isCrusher = d->obj ? d->obj->getCrusherLevel() > 0 : false;
	TCheckMovementInfo info;
	info.cell.x = to_x;
	info.cell.y = to_y;
	info.layer = to->getLayer();
	info.centerInCell = d->centerInCell;
	info.radius = d->radius;
	info.considerTransient = d->blocked;
	info.acceptableSurfaces = d->acceptableSurfaces;
	if (!pf->checkForMovement(d->obj, info))
	{
		return 1;	// bail out
	}

	if (info.allyFixedCount || info.enemyFixed)
	{
		return 1;	// bail out
	}

	if (!d->allowPinched && to->getPinched()) {
		return 1; // bail out.
	}

	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		if (to->getType() == PathfindCell::CELL_CLEAR) {
			return 0;
		}
	}

	if (pf->validMovementPosition( isCrusher, d->acceptableSurfaces, to, from ) == false)
	{
		return 1;	// bail out
	}

	return 0;	// keep going
}

Bool RA3Pathfinder::isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
																PathfindLayerEnum layer, const Coord3D& startWorld,
																const Coord3D& endWorld, Bool blocked,
																Bool allowPinched)
{
	RA3LinePassableStruct info;

	info.obj = obj;
	info.acceptableSurfaces = acceptableSurfaces;
	getRadiusAndCenter(obj, info.radius, info.centerInCell);
	info.blocked = blocked;
	info.allowPinched = allowPinched;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, layer, linePassableCallback, (void*)&info);
	return ret == 0;
}

/// 691500 (E1) on our 10-unit cells: as before GGC_RA3_WAYPATH_SNAP_OLD and GGC_RA3_MOVEEND_CLAIM_OLD (the original's: ra3SnapToCell)
void RA3Pathfinder::snapPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *pos;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &adjustDest, &cell );
	adjustCoordToCell(cell.x, cell.y,  center, *pos, LAYER_GROUND);
}

/// 6ACF10 (E1): the point's cell, else the 3 x 3 round it (x outer, y inner), else for a one-cell unit the first without another's claim. As
/// round 23 reads it: adjustGoalRA3v23
void RA3Pathfinder::snapClosestGoalPosition(Object *obj, Coord3D *pos)
{
	if (asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_ADJUSTDEST_OLD") ))
	{
		adjustGoalRA3v23( obj, pos );	// (6ACF10)
		return;
	}
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *pos;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(pos);
	worldToCell( &adjustDest, &cell );
	adjustCoordToCell(cell.x, cell.y,  center, *pos, LAYER_GROUND);
	if (checkDestination(obj, cell.x, cell.y , layer, iRadius, center)) {
		return;
	}

	// Try adjusting by 1.
	Int i,j;
	for (i = cell.x - 1; i < cell.x + 2; i++) {
		for (j = cell.y - 1; j < cell.y + 2; j++) {
			if (checkDestination(obj, i, j, layer, iRadius, center)) {
				adjustCoordToCell(i, j, center, *pos, layer);
				return;
			}
		}
	}

	if (iRadius > 0)
		return;

	// Try to find an unoccupied cell.
	for (i = cell.x - 1; i < cell.x + 2; i++) {
		for (j = cell.y - 1; j < cell.y + 2; j++) {
			PathfindCell* newCell = getCell(layer, i, j);
			if (!newCell)
				continue;

			if (newCell->getGoalUnit() == INVALID_ID || newCell->getGoalUnit() == obj->getID()) {
				adjustCoordToCell(i, j, center, *pos, layer);
				return;
			}
		}
	}

	for (i = cell.x - 1; i < cell.x + 2; i++) {
		for (j = cell.y - 1; j < cell.y + 2; j++) {
			PathfindCell* newCell = getCell(layer, i, j);
			if (!newCell)
				continue;

			if (newCell->getFlags()!=PathfindCell::UNIT_PRESENT_FIXED) {
				adjustCoordToCell(i, j, center, *pos, layer);
				return;
			}
		}
	}
}

/// 691690 (E1): the claimed goal cell's point (the object's +268 record: its cell +32 / +36, its layer +44); FALSE without a claim.
/// The original asks it when it files an object again (6FB2F0), who gives way (694AA0) and for a formation (7066E0), never at a move's
/// end (6D9320) or for an idle one (7EEE50, 7F8DC0): ours only with GGC_RA3_IDLE_CLAIM_OLD=1 or GGC_RA3_MOVEEND_CLAIM_OLD=1
Bool RA3Pathfinder::goalPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return false; // only consider ai objects.
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell = *ai->getPathfindGoalCell();
	pos->zero();
	if (cell.x<0 || cell.y<0) return false;
	adjustCoordToCell(cell.x, cell.y,  center, *pos, LAYER_GROUND);
	return true;
}

/// 690F20 (E1; 691120 calls it for the states) is the original's search for a free place near the point (adjustGoalNearestRA3). This is the
/// spiral on our 10-unit cells
Bool RA3Pathfinder::adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest)
{
	GZTag gzTag( GZT_ADJUSTDEST );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_ADJUST);	// -perfReport (R9.5): reads only
	if( obj->isKindOf(KINDOF_PROJECTILE) )
	{
		return true; // missiles can go wherever they want to. jba.
	}
	// (1.9's, 713486, is on its cells of 10 and still has the group's place and the cost of the way to it: 713274, 70C9B0)
	if (asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_ADJUSTDEST_OLD") ))
		return adjustGoalNearestRA3( obj, locomotorSet, dest );	// (690F20: no group's place in it)

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D cellDest = *dest;
	if (!center) {
		cellDest.x += PATHFIND_CELL_SIZE_F/2;
		cellDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &cellDest, &cell );
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	if (groupDest) {
		layer = TheTerrainLogic->getLayerForDestination(groupDest);
	}

	Int i = cell.x;
	Int j = cell.y;
	// Check the center cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (checkForAdjust(obj, locomotorSet, isHuman, i, j, layer, iRadius, center, dest, groupDest)) {
		return true;
	}
#else
	Coord3D adjustDest = *dest;
	if (checkForAdjust(obj, locomotorSet, isHuman, i, j, layer, iRadius, center, &adjustDest, groupDest)) {
		// TheSuperHackers @bugfix stephanmeesters 15/06/2026 Destination adjustment always snaps to the nearest grid cell
		// even when no adjustment is necessary because there are no obstructions. For single units this adjustment
		// can be skipped in order to provide more accurate movement, which is especially noticeable for chinooks.
		const Bool singleUnit = obj && obj->getGroup() && obj->getGroup()->getCount() == 1;
		const Bool useExactDestination = isHuman && singleUnit;
		if (!useExactDestination) {
			*dest = adjustDest;
		}
		return true;
	}
#endif

	// TheSuperHackers @info Expanding counter-clockwise spiral search around center cell C. Each full lap walks right->up->left->down.
	// After every pair of directions (right+up, then left+down) length of the segment grows by 1.
	//
	//    <------  12
	//    4  3  2  11
	//    5  C  1  10
	//    6  7  8  9
	//
	Int limit = MAX_ADJUSTMENT_CELL_COUNT;
	Int segmentLength = 1;
	const ICoord2D directions[4] = {
		{1, 0},
		{0, 1},
		{-1, 0},
		{0, -1}
	};
	while (limit>0) {
		for (Int dir = 0; dir < 4; dir++) {
			for (Int count = segmentLength; count>0; count--) {
				i+=directions[dir].x;
				j+=directions[dir].y;
				limit--;
				if (checkForAdjust(obj, locomotorSet, isHuman, i, j, layer, iRadius, center, dest, groupDest)) {
					return true;
				}
			}
			if (dir & 1) {
				segmentLength++;
			}
		}
	}

	if (groupDest) {
		// Didn't work, so just do simple adjust.
		return(adjustDestination(obj, locomotorSet, dest, nullptr));
	}
	return false;
}

/// The scripts' "can it get there". 57EDC0 (E1) asks 6AF940, no search; this one searches
Bool RA3Pathfinder::slowDoesPathExist( Object *obj,
																const Coord3D *from,
																const Coord3D *to,
																ObjectID ignoreObject)
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai==nullptr) {
		return false;
	}
	if (asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_SLOWPATH_OLD") ))
		return ra3FindChainReached( ra3PointFindChain( obj, *from, *to, nullptr, ignoreObject ), obj );	// (57EDC0 -> 6AF940)
	const PathfindLocoProps locoSet = ai->getPathfindLocoProps();
	m_ignoreObstacleID = ignoreObject;
	Path *path = findPath(obj, locoSet, from, to);
	m_ignoreObstacleID = INVALID_ID;
	Bool found = (path!=nullptr);

	deleteInstance(path);
	path = nullptr;

	return found;
}

/// 69F000 (E1) takes a bridge's layer through 85FC20 and else keeps the unit's own (ra3UnitLayerStep); this one gives the ground
void RA3Pathfinder::updateLayer(Object *obj, PathfindLayerEnum layer)
{
	if (ra3Rules4Game() && !ra3UnitLayerOld())
	{
		ra3UnitLayerStep( obj, nullptr, (Int)layer );
		return;
	}
	if (layer != LAYER_GROUND) {
		if (!TheTerrainLogic->objectInteractsWithBridgeLayer(obj, layer)) {
			layer = LAYER_GROUND;
		}
	}
	obj->setLayer(layer);
}

/// 6B1B40: the goal claim (RA3PathGrid::claimGoal), and the 10-unit cells' copy
void RA3Pathfinder::updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer)
{
	if (m_isMapReady && claimsOn())
		claimGoal( obj, *newGoalPos, (Int)layer );
	updateGoal10( obj, newGoalPos, layer );
}

/// The old way of 6B1B40, one owner a cell of 10
void RA3Pathfinder::updateGoal10( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer )
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	const Bool ra3Claims = asOriginal( GGC_LOGIC_ENV("GGC_RA3_CLAIM_RULES_OLD") );
	if (ra3Claims && obj->isEffectivelyDead())
		return;	// (6B1B40: object +1137 bit 0)
	if (!ai->isDoingGroundMovement()) {
		// exception:sniped choppers are on ground
		Bool isUnmannedHelicopter = ( obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) && obj->isDisabledByType( DISABLED_UNMANNED  ) ) ;
		if (!isUnmannedHelicopter) {
			updateAircraftGoal(obj, newGoalPos);
			return;
		}
	}

	PathfindLayerEnum originalLayer = obj->getDestinationLayer();

	Bool layerChanged = originalLayer != layer;

	Bool doGround=false;
	Bool doLayer=false;
	if (layer==LAYER_GROUND) {
		doGround = true;
	} else {
		doLayer = true;
		if (TheTerrainLogic->objectInteractsWithBridgeEnd(obj, layer)) {
			doGround = true;
		}
	}

	ICoord2D goalCell = *ai->getPathfindGoalCell();

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	if (centerInCell) {
		newCell.x = REAL_TO_INT_FLOOR(newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newGoalPos->y/PATHFIND_CELL_SIZE_F);
	} else {
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newGoalPos->y/PATHFIND_CELL_SIZE_F);
	}
	if (!layerChanged && newCell.x==goalCell.x && newCell.y == goalCell.y) {
		return;
	}
	removeGoal10(obj);

	obj->setDestinationLayer(layer);
	ai->setPathfindGoalCell(newCell);
	// (6B1B40: the template's +204 bit 10) a HORDE keeps the cell and the layer, and claims nothing. (CC3's squads: not read)
	if (ra3Claims && Sage::isRedAlert3Family()
		&& RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
		return;
	if (!ra3Claims10())
		return;	// (the goal's cell and layer kept as ever; nobody reads the unit in these cells)
	Int i,j;
	ICoord2D cellNdx;

	Bool warn = true;
	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			if (doLayer) {
				cell = getCell(layer, i, j);
				if (cell) {
					if (warn && cell->getGoalUnit()!=INVALID_ID && cell->getGoalUnit() != obj->getID()) {
						warn = false;
						//Units got stuck close to each other.  jba
					}
					cellNdx.x = i;
					cellNdx.y = j;
					cell->setGoalUnit(obj->getID(), cellNdx);
				}
			}
			if (doGround) {
				cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					if (warn && cell->getGoalUnit()!=INVALID_ID && cell->getGoalUnit() != obj->getID()) {
						warn = false;
						//Units got stuck close to each other.  jba
					}
					cellNdx.x = i;
					cellNdx.y = j;
					cell->setGoalUnit(obj->getID(), cellNdx);
				}
			}
		}
	}

}

/// 6B1C90: the position claim (RA3PathGrid::claimPos), and the 10-unit cells' copy
void RA3Pathfinder::updatePos( Object *obj, const Coord3D *newPos)
{
	if (m_isMapReady && claimsOn())
		claimPos( obj, *newPos, obj->getOrientation() );
	updatePos10( obj, newPos );
}

/// The old way of 6B1C90, one owner a cell of 10
void RA3Pathfinder::updatePos10( Object *obj, const Coord3D *newPos )
{
	if (obj->isKindOf(KINDOF_IMMOBILE))
	{
		// Only consider mobile.
		return;
	}
	if (!m_isMapReady)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai)
		return; // only consider ai objects.

	ICoord2D curCell = *ai->getCurPathfindCell();
	if (asOriginal( GGC_LOGIC_ENV("GGC_RA3_CLAIM_RULES_OLD") ))
	{
		// (6B1C90) dead: its claim goes; not one to go on the ground (AI vt+628): its claim stays where it was
		if (obj->isEffectivelyDead())
		{
			if (curCell.x>=0 && curCell.y>=0)
				removePos10(obj);
			return;
		}
		if (!ai->isDoingGroundMovement())
			return;
	}
	if (!ai->isDoingGroundMovement())
	{
		if (curCell.x>=0 && curCell.y>=0)
		{
			removePos10(obj);
		}
		return;
	}

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell)
		numCellsAbove++;
	if (centerInCell)
	{
		newCell.x = REAL_TO_INT_FLOOR(newPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newPos->y/PATHFIND_CELL_SIZE_F);
	}
	else
	{
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newPos->y/PATHFIND_CELL_SIZE_F);
	}
	if (newCell.x==curCell.x && newCell.y == curCell.y)
	{
		return;
	}

	PathfindLayerEnum layer = obj->getLayer();
	Bool doGround=false;
	Bool doLayer=false;
	if (layer==LAYER_GROUND) {
		doGround = true;	// just have to do ground
	} else {
		doLayer = true; // have to do the layer
		if (TheTerrainLogic->objectInteractsWithBridgeEnd(obj, layer)) {
			doGround = true; // In this case, have to both layer & ground, as they overlap here.
		}
	}

	ai->setCurPathfindCell(newCell);
	if (!ra3Claims10())
		return;
	Int i,j;
	ICoord2D cellNdx;
	if (curCell.x>=0 && curCell.y>=0) {
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				cellNdx.x = i;
				cellNdx.y = j;
				PathfindCell	*cell = getCell(layer, i, j);
				if (cell) {
					if (cell->getPosUnit()==obj->getID()) {
						cell->setPosUnit(INVALID_ID, cellNdx);
					}
				}
				if (layer!=LAYER_GROUND) {
					// Remove from the ground, if present.
					cell = getCell(LAYER_GROUND, i, j);
					if (cell) {
						if (cell->getPosUnit()==obj->getID()) {
							cell->setPosUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			cellNdx.x = i;
			cellNdx.y = j;
			if (doLayer) {
				cell = getCell(layer, i, j);
				if (cell) {
					cell->setPosUnit(obj->getID(), cellNdx);
				}
			}
			if (doGround) {
				cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					cell->setPosUnit(obj->getID(), cellNdx);
				}
			}
		}
	}
}

/// 69D610: the position claim given back, the 10-unit cells' copy too
void RA3Pathfinder::removePos( Object *obj)
{
	if (claimsOn())
		giveBackPos( obj );
	removePos10( obj );
}

void RA3Pathfinder::removePos10( Object *obj )
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	if (!m_isMapReady) return;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	ICoord2D curCell = *ai->getCurPathfindCell();
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	PathfindLayerEnum layer = obj->getLayer();

	ICoord2D newCell;
	newCell.x = newCell.y = -1;
	ai->setCurPathfindCell(newCell);

	Int i,j;
	ICoord2D cellNdx;
	if (curCell.x>=0 && curCell.y>=0) {
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				cellNdx.x = i;
				cellNdx.y = j;
				PathfindCell	*cell = getCell(layer, i, j);
				if (cell) {
					if (cell->getPosUnit()==obj->getID()) {
						cell->setPosUnit(INVALID_ID, cellNdx);
					}
				}
				if (layer!=LAYER_GROUND) {
					// Remove from the ground, if present.
					cell = getCell(LAYER_GROUND, i, j);
					if (cell) {
						if (cell->getPosUnit()==obj->getID()) {
							cell->setPosUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
}

/// 69FED0 (E1; 6A3DB0 from the attack path's 786C80) is the original's view test, by the weapon's own line of sight flag. This is the KindOf's
static ObjectID ra3ContainerID(const Object* o)
{
	const Object* container = o ? o->getContainedBy() : nullptr;
	return container ? container->getID() : INVALID_ID;
}

struct RA3ViewAttackBlockedStruct
{
	const Object *obj;
	const Object *victim;
	const PathfindCell *victimCell;
	Int		skipCount;
};

/*static*/ Int RA3Pathfinder::attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	RA3ViewAttackBlockedStruct* d = (RA3ViewAttackBlockedStruct*)userData;

	if (d->skipCount>0) {
		d->skipCount--;
		return 0;
	}
	if (to != nullptr && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{
		// we never block our own view!
		if (to->isObstaclePresent(d->obj->getID()))
			return 0;

		if (d->victim) {
			// nor does the object we're trying to attack!
			if (to->isObstaclePresent(d->victim->getID()))
				return 0;
			// if the obstacle is the item to which objOther is slaved, ignore it as an obstacle.
			if (to->isObstaclePresent(getSlaverID(d->victim)))
				return 0;
		}

		// if the obstacle is our container, ignore it as an obstacle.
		if (to->isObstaclePresent(ra3ContainerID(d->obj)))
			return 0;

		// @todo: if the obstacle is objOther's container, AND it's a "visible" container, ignore it.

		// if the obstacle is the item to which we are slaved, ignore it as an obstacle.
		if (to->isObstaclePresent(getSlaverID(d->obj)))
			return 0;

		if (to->isObstacleTransparent())
			return 0;
		//Kris: Added the check for victimCell because in China01 -- after the intro, NW of your
		//base is a cream colored building that lies in a negative coord. When you order units to
		//force attack it, it crashes.
		if( d->victimCell && to->isObstaclePresent( d->victimCell->getObstacleID() ) )
		{
			// Victim is inside the bounds of another object.  We don't let this block us,
			// as usually it is on the edge and it looks like we should be able to shoot it. jba.
			return 0;
		}
		return 1;	// bail early
	}

	return 0;	// keep going
}

Bool RA3Pathfinder::isAttackViewBlockedByObstacle(const Object* attacker, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos)
{
	if (asOriginal( GGC_LOGIC_ENV("GGC_RA3_UNIT_VIEW_OLD") ))
		return RA3AI::unitViewBlocked( attacker, attackerPos, victim, victimPos );
	// Global switch to turn this off in case it doesn't work.
	if (!TheAI->getAiData()->m_attackUsesLineOfSight)
	{
		return false;
	}

	// If the attacker doesn't need line of sight, isn't blocked.
	if (!attacker->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT))
	{
		return false;
	}

// srj sez: this is a good start at taking terrain into account for attacks, but findAttackPath needs to be smartened also
	const Weapon* w = attacker->getCurrentWeapon();
	if (attacker->isKindOf(KINDOF_IMMOBILE)) {
		// Don't take terrain blockage into account, since we can't move around it. jba.
		w = nullptr;
	}
	if (w)
	{
#if !RETAIL_COMPATIBLE_CRC
		// TheSuperHackers @bugfix Stubbjax 23/08/2026 Don't consider the attack blocked if it is a contact weapon.
		// This allows weapons such as suicide bombs to be triggered if the unit is blocked by building geometry.
		if (w->isContactWeapon())
			return false;
#endif

		Bool viewBlocked;
		if (victim)
			viewBlocked = !w->isClearGoalFiringLineOfSightTerrain(attacker, attackerPos, victim);
		else
			viewBlocked = !w->isClearGoalFiringLineOfSightTerrain(attacker, attackerPos, victimPos);

		if (viewBlocked)
		{
			return true;
		}
	}

	RA3ViewAttackBlockedStruct info;
	info.obj = attacker;
	info.victim = victim;
	PathfindLayerEnum layer = LAYER_GROUND;
	if (victim) {
		layer = victim->getLayer();
	}
	info.victimCell = getCell(layer, &victimPos);

	info.skipCount = 0;
	if (attacker->getLayer() != LAYER_GROUND)
	{
		info.skipCount = 3;	/// srj -- someone wanna tell me what this magic number means?
												/// jba - Yes, it means that if someone is on a bridge, or rooftop, they can see
												///      3 pathfind cells out of whatever they are standing on.
												/// srj -- awesome! thank you very much :-)
		if (layer==LAYER_GROUND) {
			layer = attacker->getLayer();
		}
	}

	Int ret = iterateCellsAlongLine(attackerPos, victimPos, layer, attackBlockedByObstacleCallback, &info);
	return ret != 0;
}

/// 6A56E0 (E1): an aircraft's path round the AIRCRAFT_PATH_AROUND buildings: 692910 moves the end out of them for a mover on wings, 6A26F0
/// puts three points round one a segment crosses
struct RA3SegmentIntersectsStruct
{
	Object *theTallBuilding;
	ObjectID ignoreBuilding;
};

/*static*/ Int RA3Pathfinder::segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	RA3SegmentIntersectsStruct* d = (RA3SegmentIntersectsStruct*)userData;

	if (to != nullptr && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{
		Object *obj = TheGameLogic->findObjectByID(to->getObstacleID());
		if (obj && obj->isKindOf(KINDOF_AIRCRAFT_PATH_AROUND)) {
			if (obj->getID() == d->ignoreBuilding) {
				return 0;
			}
			d->theTallBuilding = obj;
			return 1;
		}
	}

	return 0;	// keep going
}

/// 6A26F0 / 692910: how far off a tall building's radius (40.0; Zero Hour's: two of its cells, 20; 1.9's too: 70D367, 6FF98A, and Kane's
/// Wrath's 739530)
static Real ra3TallMargin()
{
	return asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_AIRPATH_OLD") ) ? 40.0f : 2*PATHFIND_CELL_SIZE_F;
}

static void ra3NormalRadialOffset(const Coord3D& from,	Coord3D& insert, const Coord3D& to,
																			Object *obj, Real radius)
{
	Real crossProduct;
	Real dx = to.x - from.x;
	Real dy = to.y -from.y;
	Coord3D objPos = *obj->getPosition();

	Real objDx = objPos.x - from.x;
	Real objDy = objPos.y - from.y;

	crossProduct = dx*objDy - dy*objDx;

	Coord3D fromToNormal;
	fromToNormal.z = 0;
	if (crossProduct>0) {
		fromToNormal.x = dy;
		fromToNormal.y = -dx;
	}	else {
		fromToNormal.x = -dy;
		fromToNormal.y = dx;
	}
	fromToNormal.normalize();
	Real length = radius;
	insert = *obj->getPosition();
	insert.x += fromToNormal.x*length;
	insert.y += fromToNormal.y*length;

}

Bool RA3Pathfinder::segmentIntersectsTallBuilding(const PathNode *curNode,
										PathNode *nextNode,  ObjectID ignoreBuilding, Coord3D *insertPos1,  Coord3D *insertPos2,  Coord3D *insertPos3 )
{
	RA3SegmentIntersectsStruct info;
	info.theTallBuilding = nullptr;
	info.ignoreBuilding = ignoreBuilding;

	Coord3D fromPos = *curNode->getPosition();
	Coord3D toPos = *nextNode->getPosition();

	Int i;
	for (i=0; i<2; i++) {
		Int ret = 0;
		if (asRedAlert3( GGC_LOGIC_ENV("GGC_RA3_VIEW_GRID_OLD") ) && !m_ra3Cells.empty())
			// (69AE20 -> 69A430, E1) the ground's cells between them: a structure's (4) that aircraft go round, and not the one let through
			ra3WalkLine( (Int)(fromPos.x * 0.05f), (Int)(fromPos.y * 0.05f), (Int)(toPos.x * 0.05f), (Int)(toPos.y * 0.05f), [&]( Int X, Int Y ) -> Bool
			{
				const RA3Cell *cell = ra3Cell( X, Y );
				if (cell == nullptr)
					return TRUE;
				if (cell->type != RA3_TYPE_OBSTACLE || cell->owner == INVALID_ID || cell->owner == ignoreBuilding)
					return FALSE;
				Object *building = TheGameLogic->findObjectByID( cell->owner );
				if (building == nullptr || !building->isKindOf( KINDOF_AIRCRAFT_PATH_AROUND ))
					return FALSE;
				info.theTallBuilding = building;
				ret = 1;
				return TRUE;
			} );
		else
			ret = iterateCellsAlongLine(fromPos, toPos, LAYER_GROUND, segmentIntersectsBuildingCallback, &info);
		if (ret!=0 && info.theTallBuilding) {
			// see if toPos is inside the radius of the tall building.
			Coord3D bldgPos = *info.theTallBuilding->getPosition();
			Coord2D delta;
			Real radius = info.theTallBuilding->getGeometryInfo().getBoundingCircleRadius() + ra3TallMargin();
			delta.x = toPos.x - bldgPos.x;
			delta.y = toPos.y - bldgPos.y;
			if (delta.length() <= radius*0.98) {
				if (delta.length() < 0.1) {
					delta.x = 1;
				}
				delta.normalize();
				delta.x *= radius;
				delta.y *= radius;
				toPos.x = bldgPos.x+delta.x;
				toPos.y = bldgPos.y+delta.y;
				nextNode->setPosition(&toPos);
				continue;
			}
			delta.x = fromPos.x - bldgPos.x;
			delta.y = fromPos.y - bldgPos.y;
			if (delta.length() <= radius*0.98) {
				if (delta.length() < 0.1) {
					delta.x = 1;
				}
				delta.normalize();
				delta.x *= radius;
				delta.y *= radius;
				fromPos.x = bldgPos.x+delta.x;
				fromPos.y = bldgPos.y+delta.y;
			}

			ra3NormalRadialOffset(fromPos, *insertPos2, toPos, info.theTallBuilding, radius);
			ra3NormalRadialOffset(fromPos, *insertPos1, *insertPos2, info.theTallBuilding, radius);
			ra3NormalRadialOffset(*insertPos2, *insertPos3, toPos, info.theTallBuilding, radius);

			return true;
		}
	}

	return false;
}

Bool RA3Pathfinder::circleClipsTallBuilding(	const Coord3D *from, const Coord3D *to, Real circleRadius, ObjectID ignoreBuilding, Coord3D *adjustTo)
{
	PartitionFilterAcceptByKindOf filterKindof(MAKE_KINDOF_MASK(KINDOF_AIRCRAFT_PATH_AROUND), KINDOFMASK_NONE);
	PartitionFilter *filters[] = {
		&filterKindof,
		nullptr
	};
	Object* tallBuilding = ThePartitionManager->getClosestObject(to, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
	if (tallBuilding) {
		Real radius = tallBuilding->getGeometryInfo().getBoundingCircleRadius() + ra3TallMargin();
		ra3NormalRadialOffset(*from, *adjustTo, *to, tallBuilding, circleRadius+radius);
		Object* otherTallBuilding = ThePartitionManager->getClosestObject(adjustTo, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
		if (otherTallBuilding && otherTallBuilding!=tallBuilding) {
			radius = otherTallBuilding->getGeometryInfo().getBoundingCircleRadius() + ra3TallMargin();
			Coord3D tmpTo = *adjustTo;
			ra3NormalRadialOffset(*from, *adjustTo, tmpTo, otherTallBuilding, circleRadius+radius);
		}
		return true;
	}
	return false;
}

Path *RA3Pathfinder::getAircraftPath( const Object *obj, const Coord3D *to )
{
	return ra3AircraftPath( obj, to, 0.0f );
}

/** (68D960 with 689DC0, E1) the first door on the cells between, on that layer: a cell that joins another (its conn), not the same one as the
	cell before it, the first cell not one that joins except. beyond: the layer it joins. FALSE: none, or off the cells before one */
Bool RA3Pathfinder::ra3NextDoor( Int layer, Int except, ICoord2D from, const ICoord2D &to, ICoord2D &door, Int &beyond ) const
{
	const Int dx = abs( to.x - from.x ), dy = abs( to.y - from.y );
	const Bool alongX = dx >= dy;
	const Int farther = alongX ? dx : dy, nearer = alongX ? dy : dx;
	const Int stepX = from.x > to.x ? -1 : 1, stepY = from.y > to.y ? -1 : 1;
	Int off = 2 * nearer - farther;
	const RA3Cell *before = nullptr;
	for (Int i = 0; i <= farther; ++i)
	{
		const RA3Cell *cell = ra3CellL( layer, from.x, from.y );
		if (cell == nullptr)
			return FALSE;
		const Int joins = cell->conn;
		if (joins != 0 && joins != ( before != nullptr ? (Int)before->conn : except ))
		{
			door = from;
			beyond = joins;
			return TRUE;
		}
		before = cell;
		if (off >= 0)
		{
			off += 2 * ( nearer - farther );
			from.x += stepX;
			from.y += stepY;
		}
		else
		{
			off += 2 * nearer;
			if (alongX)
				from.x += stepX;
			else
				from.y += stepY;
		}
	}
	return FALSE;
}

/** (6A1B90, E1) from where it is, on its layer, straight to each waypoint (with the offset; the first link of each), 1025 at most; where the
	way there goes up on a bridge or down from it, a node in the middle of its door on the layer it leaves (its height: the layer before
	that one's, as the original), the rest on the other layer. The last one on a cell of its own (691500). Neither rounded nor straightened */
Path *RA3Pathfinder::ra3WaypointPath( Object *obj, const Waypoint *way, const Coord2D &offset )
{
	const Real CELLS_PER_UNIT = 0.05f;	// (CB11F4)
	const Int MOST_WAYPOINTS = 1025;
	Int layer = (Int)obj->getLayer();
	if (layer == 0)
		layer = 1;
	const Coord3D *at = obj->getPosition();
	Path *path = Path::create();
	path->prependNode( at, (PathfindLayerEnum)layer );
	path->markOptimized();
	ICoord2D cell;
	cell.x = (Int)( at->x * CELLS_PER_UNIT );
	cell.y = (Int)( at->y * CELLS_PER_UNIT );
	Int except = layer;
	for (Int count = 0; way != nullptr && count < MOST_WAYPOINTS; ++count)
	{
		Coord3D next = *way->getLocation();
		next.x += offset.x;
		next.y += offset.y;
		ICoord2D nextCell, door;
		nextCell.x = (Int)( next.x * CELLS_PER_UNIT );
		nextCell.y = (Int)( next.y * CELLS_PER_UNIT );
		Int beyond = 0;
		Bool found = ra3NextDoor( layer, except, cell, nextCell, door, beyond );
		while (found)
		{
			Coord3D middle;
			middle.x = ( (Real)door.x + 0.5f ) * 20.0f;
			middle.y = ( (Real)door.y + 0.5f ) * 20.0f;
			middle.z = ra3NodeZ( door.x, door.y, except );
			path->appendNode( &middle, (PathfindLayerEnum)layer );
			except = layer;
			layer = beyond;
			found = !( door.x == nextCell.x && door.y == nextCell.y ) && ra3NextDoor( layer, except, door, nextCell, door, beyond );
		}
		if (way->getLink( 0 ) == nullptr)
		{
			if (ra3WayPathSnapOn())
				ra3SnapToCell( obj, &next );	// (691500)
			else
				snapPosition( obj, &next );
		}
		path->appendNode( &next, (PathfindLayerEnum)layer );
		cell = nextCell;
		way = way->getLink( 0 );
	}
	RA3Path::of( path )->ra3KeepAsIs();
	return path;
}

Path *RA3Pathfinder::ra3AircraftPath( const Object *obj, const Coord3D *to, Real ahead )
{
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination, then avoid buildings.
	Path *thePath = Path::create();
	const AIUpdateInterface *ai = obj->getAI();
	ObjectID avoidObject = INVALID_ID;
	if (ai) {
		avoidObject = ai->getBuildingToNotPathAround();
	}

	// If it is an aircraft that circles (like raptors & migs) we need to adjust the destination
	// to one that doesn't clip buildings.
	Bool checkClips = false;
	if (ai && ai->hasCurLocomotor()) {
		if (ai->getCurLocomotorAppearance() == LOCO_WINGS) {
			checkClips = true;
		}
	}

	Real radius = 100;
	Coord3D adjDest = *to;
	if (checkClips) {
		circleClipsTallBuilding(obj->getPosition(), to, radius, avoidObject, &adjDest);
	}
	thePath->prependNode(&adjDest, LAYER_GROUND);
	Coord3D pos = *obj->getPosition();
	pos.z = to->z;
	if (ahead > 0.0f)
	{
		const Coord3D *dir = obj->getUnitDirectionVector2D();
		Coord3D first = pos;
		first.x += dir->x * ahead;
		first.y += dir->y * ahead;
		thePath->prependNode( &first, LAYER_GROUND );
	}
	thePath->prependNode( &pos, LAYER_GROUND );
	Int limit = 20;
	// (6A56E0) status 197 DO_NOT_AVOID_TALLBUILDING: straight; after the three points round a building the leg to the first of them is looked at
	// again (Zero Hour's goes on from the third)
	const Bool ra3Path = asOriginal( GGC_LOGIC_ENV("GGC_RA3_AIRPATH_OLD") );
	static const Int placed = RA3WeaponStatuses::statusIndex( "DO_NOT_AVOID_TALLBUILDING" );
	const Bool straight = ra3Path && !Sage::tiberiumGame() && placed >= 0 && RA3WeaponStatuses::isOn( obj, placed );
	PathNode *curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		Coord3D newPos1, newPos2, newPos3;
		const Bool hit = !straight && segmentIntersectsTallBuilding(curNode, curNode->getNext(), avoidObject, &newPos1, &newPos2, &newPos3);
		if (hit) {
			PathNode *newNode3 = newInstance(PathNode);
			newNode3->setPosition( &newPos3 );
			newNode3->setLayer(LAYER_GROUND);
			curNode->append(newNode3);
			PathNode *newNode2 = newInstance(PathNode);
			newNode2->setPosition( &newPos2 );
			newNode2->setLayer(LAYER_GROUND);
			curNode->append(newNode2);
			PathNode *newNode1 = newInstance(PathNode);
			newNode1->setPosition( &newPos1 );
			newNode1->setLayer(LAYER_GROUND);
			curNode->append(newNode1);
			if (!ra3Path)
				curNode = newNode2;
		}
		if (!hit || !ra3Path)
			curNode = curNode->getNext();
		limit--;
		if (limit<0) break;
	}

	curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		curNode->setNextOptimized(curNode->getNext());
		curNode = curNode->getNext();
	}
	thePath->markOptimized();
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) {
		setDebugPath(thePath);
	}

	return thePath;
}
