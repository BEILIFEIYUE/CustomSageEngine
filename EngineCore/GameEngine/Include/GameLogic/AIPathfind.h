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

#include <vector>	// (CustomSageEngine push E change 1: the search's heap)

#include "Common/GameType.h"
#include <map>	// (CustomSageEngine round 25 C b4: the resumed hierarchical searches)
#include <set>	// (CustomSageEngine e4_r28: the 20-unit route searches kept)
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
	virtual Path *findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Coord3D *to )=0;	///< Find a short, valid path between given locations
	virtual Path *findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies )=0;
	virtual Path *findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )=0;
	virtual Path *patchPath( const Object *obj, const PathfindLocoProps& locomotorSet,
		Path *originalPath, Bool blocked ) = 0;
	virtual Path *findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) = 0;
};

/**
 * What every game's pathfinder has: the queue, the map's extent, the walls' list, and the questions the rest of the game asks (virtual).
 * The cells it searches and how a unit is served are the game's: ZHPathfinder (Zero Hour), RA3Pathfinder (Red Alert 3's cells of 20),
 * SageOldCells (the other SAGE games' cells of 10, and Red Alert 3's old ways)
 */
class Pathfinder : public PathfindServicesInterface, public Snapshot
{
protected:
	virtual Path *findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to) override = 0;
	virtual Path *findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		Coord3D *to, Bool blocked, Real pathCostMultiplier, Bool moveAllies ) override = 0;
	virtual Path *findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon ) override = 0;
	virtual Path *findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius ) override = 0;
	virtual Path *patchPath( const Object *obj, const PathfindLocoProps& locomotorSet,
		Path *originalPath, Bool blocked ) override = 0;

public:
	/// a path found elsewhere (the navmesh), cut where the unit cannot go by this pathfinder's cells
	virtual Path *holdPathToSurfaces( const Object *obj, Path *path ) { return path; }
	/// the layer a point is on, by this pathfinder's own rule; FALSE: Generals' (TerrainLogic::getLayerForDestination)
	virtual Bool pickLayer( const Coord3D *pos, PathfindLayerEnum &layer ) { return FALSE; }
	/// ... the highest one that is not above it (TerrainLogic::getHighestLayerForDestination)
	virtual Bool pickHighestLayer( const Coord3D *pos, PathfindLayerEnum &layer ) { return FALSE; }
	static Pathfinder *create();
	virtual Int getCustomPathfindWidthCells( const Object *obj ) const { return 0; }
	virtual Bool hasBridgeNavLayers() const;
	virtual Bool isCustomBridge( const Bridge *bridge ) const { return FALSE; }
	virtual Bool anyCustomBridge() const { return FALSE; }
	virtual Bool anyCustomBridgeCrossesLine( const Coord3D *from, const Coord3D *to ) const { return FALSE; }
	virtual Bool refusesBridgeNavFallback() const { return FALSE; }
	virtual Bool refusesBridgeNavPartial() const { return FALSE; }
	virtual Bool forcesBridgeNavGridRoute() const { return FALSE; }
	virtual Bool checkBridgeNavReach( const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b )
	{
		return gzNotedQuick( "NavMeshSystem bridges", set, a, b );
	}
	virtual void snapBridgeLegEnd( const Object *obj, Coord3D *pos ) { }
	virtual Path *findBridgeLegPath( Object *obj, const PathfindLocoProps &locomotorSet, const Coord3D *from, const Coord3D *to ) { return nullptr; }
	virtual void debugCellsOfTen( const Object *obj, ICoord2D &atCell, ICoord2D &toCell ) const;
	virtual Bool debugUnitHoldsCell10( const Object *obj, Int x, Int y, Bool goal ) const;
	virtual Bool debugBuildingHoldsCell10( const Object *obj, Int x, Int y ) const;
	Pathfinder();
	virtual ~Pathfinder() ;

	virtual void reset() = 0;														///< Reset system in preparation for new map

	// --------------- inherited from Snapshot interface --------------
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	virtual Bool clientSafeQuickDoesPathExist( const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to ) = 0;  ///< Can we build any path at all between the locations	(terrain & buildings check - fast)
	virtual Bool clientSafeQuickDoesPathExistForUI( const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *to ) = 0;  ///< Can we build any path at all between the locations	(terrain only - fast)
	virtual Bool slowDoesPathExist( Object *obj, const Coord3D *from,
		const Coord3D *to, ObjectID ignoreObject=INVALID_ID ) = 0;  ///< Can we build any path at all between the locations	(terrain, buildings & units check - slower)

	virtual Bool queueForPath(ObjectID id) = 0;	 ///< The object wants to request a pathfind, so put it on the list to process.
	virtual void processPathfindQueue() = 0; ///< Process some or all of the queued pathfinds.
	virtual void forceMapRecalculation() = 0;	///< Force pathfind map recomputation. If region is given, only that area is recomputed

	/** Returns an aircraft path to the goal.  */
	virtual Path *getAircraftPath( const Object *obj, const Coord3D *to) = 0;
	virtual Path *findGroundPath( const Coord3D *from, const Coord3D *to, Int pathRadius,
		Bool crusher) = 0;	///< Find a short, valid path of the desired width on the ground.

	void addObjectToPathfindMap( class Object *obj );				///< Classify the given object's cells in the map
	/// CustomSageEngine (rules 4, M3): getRadiusAndCenter for Red Alert 3's cell queries (RA3PushGame.cpp: 69D240)
	void radiusAndCenterOf( const Object *obj, Int &iRadius, Bool &center ) { getRadiusAndCenter( obj, iRadius, center ); }
	void removeObjectFromPathfindMap( class Object *obj );	///< De-classify the given object's cells in the map

	void removeUnitFromPathfindMap( Object *obj );	///< De-classify the given mobile unit's cells in the map
	virtual void updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer) = 0;		///< Update the given mobile unit's cells in the map
	virtual void removeGoal( Object *obj) = 0;		///< Removes the given mobile unit's goal cells in the map
	virtual void updatePos( Object *obj, const Coord3D *newPos) = 0;		///< Update the given mobile unit's cells in the map
	virtual void removePos( Object *obj) = 0;		///< Removes the unit's position cells from the map

	virtual Bool moveAllies(Object *obj, Path *path) = 0;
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
		GZT_AIPLAYER,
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
	static void gzReadsPrint( Bool print );	///< the reads of the game that ended (printed or not), then none
	/// (GZ2) a user of Generals' zones no rules-4 game reached (GZ0, 140 games): printed once if one does
	virtual void gzNoted( const char * /*what*/ ) const { }
	Bool gzNotedQuick( const char *what, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b );

	// NOTE - The object MUST NOT MOVE between the call to createAWall... and removeWall...
	// or BAD THINGS will happen.  jba.
	void createAWallFromMyFootprint( Object *obj ) {internal_classifyObjectFootprint(obj, true);}  // Temporarily treat this object as an obstacle.
	void removeWallFromMyFootprint( Object *obj ){internal_classifyObjectFootprint(obj, false);}   // Undo createAWallFromMyFootprint.

	virtual Path *getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2) = 0;

	virtual void changeBridgeState( PathfindLayerEnum layer, Bool repaired ) = 0;

	virtual Bool findBrokenBridge(const PathfindLocoProps &locomotorSet, const Coord3D *from, const Coord3D *to, ObjectID *bridgeID) = 0;

	virtual void newMap() = 0;

	virtual PathfindCell *getCell( PathfindLayerEnum layer, Int x, Int y ) { return nullptr; }	///< the cell of 10 at grid coords (x,y), where the game has them
	PathfindCell *getCell( PathfindLayerEnum layer, const Coord3D *pos );				///< Given a position, return associated grid cell
	PathfindCell *getClippedCell( PathfindLayerEnum layer, const Coord3D *pos );				///< Given a position, return associated grid cell
	void clip(Coord3D *from, Coord3D *to);
	Bool worldToCell( const Coord3D *pos, ICoord2D *cell );	///< Given a world position, return grid cell coordinate

	const ICoord2D *getExtent() const {return &m_extent.hi;}

	void setIgnoreObstacleID( ObjectID objID );					///< if non-zero, the pathfinder will ignore the given obstacle

	virtual Bool validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces, PathfindCell *toCell, PathfindCell *fromCell = nullptr ) = 0;		///< Return true if given position is a valid movement location
	Bool validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const PathfindLocoProps& locomotorSet, Int x, Int y );					///< Return true if given position is a valid movement location
	Bool validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const PathfindLocoProps& locomotorSet, const Coord3D *pos );		///< Return true if given position is a valid movement location
	virtual Bool validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos ) = 0;		///< Return true if given position is a valid movement location
	Bool validMovementTerrain( PathfindLayerEnum layer, const Locomotor* locomotor, const Coord3D *pos );		///< Return true if given position is a valid movement location

	Bool isViewBlockedByObstacle(const Object* obj, const Object* objOther);	///< Return true if the straight line between the given points contains any obstacle, and thus blocks vision

	virtual Bool isAttackViewBlockedByObstacle(const Object* obj, const Coord3D& attackerPos,  const Object* victim, const Coord3D& victimPos) = 0;	///< Return true if the straight line between the given points contains any obstacle, and thus blocks vision

	virtual Bool isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
		PathfindLayerEnum layer, const Coord3D& startWorld, const Coord3D& endWorld,
		Bool blocked, Bool allowPinched ) = 0;	///< Return true if the straight line between the given points is passable

	virtual void moveAlliesAwayFromDestination( Object *obj,const Coord3D& destination) = 0;

	virtual Bool isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer,
		const Coord3D& endWorld, Int pathDiameter) = 0;	///< Return true if the straight line between the given points is passable

	// for debugging
	const Coord3D *getDebugPathPosition();
	void setDebugPathPosition( const Coord3D *pos );
	Path *getDebugPath();
	void setDebugPath( Path *debugpath );

	// Adjusts the destination to a spot near dest that is not occupied by other units.
	virtual Bool adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet,
		Coord3D *dest, const Coord3D *groupDest=nullptr) = 0;

	// Adjusts the destination to a spot that can attack target that is not occupied by other units.
	virtual Bool adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos,
		const Weapon *weapon, Coord3D *dest) = 0;

	// Adjusts destination to a spot near dest that is possible to path to.
	virtual Bool adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest) = 0;

	virtual void snapPosition(Object *obj, Coord3D *pos) = 0; // Snaps the current position to it's grid location.
	virtual void snapClosestGoalPosition(Object *obj, Coord3D *pos) = 0; // Snaps the current position to a good goal position.
	virtual Bool goalPosition(Object *obj, Coord3D *pos) = 0; // Returns the goal position on the grid.

	virtual PathfindLayerEnum addBridge(Bridge *theBridge) = 0; // Adds a bridge layer, and returns the layer id.

	void addWallPiece(Object *wallPiece); // Adds a wall piece.
	void removeWallPiece(Object *wallPiece);  // Removes a wall piece.
	Real getWallHeight() {return m_wallHeight;}
	virtual Bool isPointOnWall(const Coord3D *pos) = 0;

	virtual void updateLayer(Object *obj, PathfindLayerEnum layer) = 0; ///< Updates object's layer.

protected:

	virtual void getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center) = 0;
	void adjustCoordToCell(Int cellX, Int cellY, Bool centerInCell, Coord3D &pos, PathfindLayerEnum layer);
	/** what a walk along a line of cells asks of each: 0 to go on, else the walk's answer */
	typedef Int (*CellAlongLineProc)(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData);

	virtual void classifyObjectFootprint( Object *obj, Bool insert ) = 0;	///< Classify the cells under the given object If 'insert' is true, object is being added If 'insert' is false, object is being removed
	virtual void internal_classifyObjectFootprint( Object *obj, Bool insert ) = 0;	///< Classify the cells under the given object If 'insert' is true, object is being added If 'insert' is false, object is being removed
	/// Convert world coordinate to array index
	void worldToGrid( const Coord3D *pos, ICoord2D *cellIndex );

#if defined(RTS_DEBUG)
	virtual void doDebugIcons() { }
#endif

protected:
	IRegion2D m_extent;														///< Grid extent limits
	IRegion2D m_logicalExtent;										///< Logical grid extent limits

	Bool m_isMapReady;														///< True if all cells of map have been classified
	Bool m_isTunneling;														///< True if path started in an obstacle

	Int m_frameToShowObstacles;										///< Time to redraw obstacles.  For debug output.

	Coord3D debugPathPos;													///< Used for visual debugging
	Path *debugPath;															///< Used for visual debugging

	ObjectID m_ignoreObstacleID;									///< Ignore the given obstacle

	ObjectID			m_wallPieces[MAX_WALL_PIECES];
	Int						m_numWallPieces;
	Real					m_wallHeight;

	Int						m_moveAlliesDepth;


	// Pathfind queue
	ObjectID			m_queuedPathfindRequests[PATHFIND_QUEUE_LEN];
	Int						m_queuePRHead;
	Int						m_queuePRTail;
	Int						m_cumulativeCellsAllocated;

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

inline Bool Pathfinder::validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const PathfindLocoProps& locomotorSet, Int x, Int y )
{
	return validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), getCell( layer, x, y ) );
}

inline Bool Pathfinder::validMovementPosition( Bool isCrusher, PathfindLayerEnum layer, const PathfindLocoProps& locomotorSet, const Coord3D *pos )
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

