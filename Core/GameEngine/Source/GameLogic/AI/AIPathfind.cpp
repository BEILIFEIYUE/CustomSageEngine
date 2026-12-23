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

// AIPathfind.cpp
// AI pathfinding system
// Author: Michael S. Booth, October 2001
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/AI/Steering/SteeringBaseline.h" // P1-S1 baseline instrumentation
#include "GameLogic/AI/Steering/SteeringSystem.h" // OpenCNC nav redesign P1
#include "GameLogic/AI/NavMesh/NavMeshSystem.h" // OpenCNC nav redesign P2
#include "GameLogic/AI/FlowField/FlowFieldCache.h" // OpenCNC nav redesign P3
#include "Common/OpenCNCRules.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/SageSettings/SagePathfindSettings.h"
#include "GameLogic/RA3PushGame.h"	// (rules 4, M3 commit D2: RA3Push::rules3Up)
#include "GameLogic/RA3AIData.h"	// (OpenCNC, e4_r28: AIData's WadeWaterDepth / DeepWaterDepth for Red Alert 3's cells)
#include "GameLogic/Module/RA3WeaponStatuses.h"	// (push E change 1: statuses 205 / 60 / 54 / 51)
#include "GameLogic/Pathfinder/PathfindConstants.h"

#include "Common/PerfStats.h"
#include <string>	// (GZ2)
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/CRCDebug.h"
#include "Common/GlobalData.h"
#include "Common/LatchRestore.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"

#include "GameClient/Line2D.h"

#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/RA3Locomotor.h"
#include "GameLogic/RA3LocomotorSet.h"
#include "GameLogic/RA3LocomotorTemplate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#if RETAIL_COMPATIBLE_PATHFINDING
#include "GameClient/InGameUI.h"
#include "GameClient/GameText.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
#endif

#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.

#define no_INTENSE_DEBUG

#define DEBUG_QPF

#ifdef INTENSE_DEBUG
#include "GameLogic/ScriptEngine.h"
#endif

#include "Common/Xfer.h"
#include <algorithm>
#include <map>	// (OpenCNC push E, round 26 B 8.1: ra3MoveAwaySearch)
#include <functional>	// (OpenCNC e6_r30: the route searches' bridge context)
#include <set>	// (OpenCNC e4_r28: the hierarchical route, ra3G20Route)
#include "Common/XferCRC.h"

//------------------------------------------------------------------------------ Performance Timers
#include "Common/PerfMetrics.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

//-------------------------------------------------------------------------------------------------


static inline Bool IS_IMPASSABLE(PathfindCell::CellType type) {
	// Return true if cell is impassable to ground units. jba. [8/18/2003]
	if (type==PathfindCell::CELL_IMPASSABLE) {
		return true;
	}
	if (type==PathfindCell::CELL_OBSTACLE) {
		return true;
	}
	if (type==PathfindCell::CELL_BRIDGE_IMPASSABLE) {
		return true;
	}
	return false;
}


struct TCheckMovementInfo
{
	// Input
	ICoord2D					cell;
	PathfindLayerEnum layer;
	Int								radius;
	Bool							centerInCell;
	Bool							considerTransient;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	// Output
	Int								allyFixedCount;
	Bool							enemyFixed;
	Bool							allyMoving;
	Bool							allyGoal;
};

//-----------------------------------------------------------------------------------
static Int frameToShowObstacles;


#if RETAIL_COMPATIBLE_PATHFINDING

void Pathfinder::forceCleanCells()
{
	UnicodeString pathfinderFailoverMessage = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:PathfindingCrashPrevented", L"A pathfinding crash was prevented at frame %u, now switching to the crash fixed pathfinding.", TheGameLogic->getFrame());
	TheInGameUI->message(pathfinderFailoverMessage);

	printf("%ls\n", pathfinderFailoverMessage.str());

	TheAudio->addAudioEvent(&TheAudio->getMiscAudio()->m_allCheerSound);

	PathfindCellInfo::forceCleanPathFindCellInfos();
	m_openList.reset();
	m_closedList.reset();

	for (int j = 0; j <= m_extent.hi.y; ++j) {
		for (int i = 0; i <= m_extent.hi.x; ++i) {
#if RETAIL_COMPATIBLE_PATHFINDING_ALLOCATION
			// TheSuperHackers @bugfix Mauller/DrGoldFish 20/01/2026 when pathfinding resources cannot be allocated to a pathfindCell,
			// The function to remove an obstacle returns early and PathfindCells remain flagged as obstacles.
			// We need to make sure to reset pathfindCells with a set m_obstacleID and no m_info.
			// The use of PathfindCellInfo data for obstacle handling also exausted them resulting in pathfinding lockups.
			if (m_map[i][j].isObstructionInvalid()) {
				m_map[i][j].clearObstruction();
			}
#endif
			if (m_map[i][j].hasInfo()) {
				m_map[i][j].releaseInfo();
			}
		}
	}
}
#endif

//----------------------- Pathfinder ---------------------------------------

Pathfinder::Pathfinder() :m_map(nullptr)
{
	debugPath = nullptr;
	PathfindCellInfo::allocateCellInfos();
	reset();
}

Pathfinder::~Pathfinder()
{
	PathfindCellInfo::releaseCellInfos();
}

void Pathfinder::reset()
{
	if (TheSteering)
		TheSteering->reset();
	if (TheNavMesh)
		TheNavMesh->reset();
	if (TheFlowField)
		TheFlowField->reset();
	gzReadsPrint();	// (GZ5 gzreads)
	frameToShowObstacles = 0;
	DEBUG_LOG(("Pathfind cell is %d bytes, PathfindCellInfo is %d bytes", sizeof(PathfindCell), sizeof(PathfindCellInfo)));

	delete [] m_blockOfMapCells;
	m_blockOfMapCells = nullptr;

	delete [] m_map;
	m_map = nullptr;

	Int i;
	for (i=0; i<=LAYER_LAST; i++) {
		m_layers[i].reset();
	}

	// reset the pathfind grid
	m_extent.lo.x=m_extent.lo.y=m_extent.hi.x=m_extent.hi.y=0;
	m_logicalExtent.lo.x=m_logicalExtent.lo.y=m_logicalExtent.hi.x=m_logicalExtent.hi.y=0;
	m_openList.reset();
	m_closedList.reset();

	m_ignoreObstacleID = INVALID_ID;
	m_isTunneling = false;

	m_moveAlliesDepth = 0;
	m_ra3AllyCostMode = false;
	m_ra3HeapOn = false;
	m_ra3PopKey = 0;
	m_ra3SeedPath = nullptr;
	m_ra3SeedNode = nullptr;
	m_ra3Cells.clear();	// (push E, round 26 A section 8)
	m_ra3X0 = m_ra3Y0 = 0;
	m_ra3X1 = m_ra3Y1 = -1;
	for (Int L = 0; L < 16; ++L)	// (e6_r30: the bridges' layers and the zones)
	{
		m_ra3Layer[L].on = FALSE;
		m_ra3Layer[L].cells.clear();
		m_ra3Layer[L].ox = m_ra3Layer[L].oy = m_ra3Layer[L].w = m_ra3Layer[L].h = 0;
		m_ra3Layer[L].ax = m_ra3Layer[L].ay = m_ra3Layer[L].bx = m_ra3Layer[L].by = -1;
	}
	m_ra3LayersBuilt = FALSE;
	m_ra3MaxL = 1;
	m_ra3Repave = FALSE;
	m_ra3ZBlocks.clear();
	m_ra3ZBX = m_ra3ZBY = 0;
	m_ra3ZKey.clear();
	for (Int l = 0; l < 2; ++l)
		for (Int k = 0; k < 7; ++k)
			m_ra3ZPar[l][k].clear();
	for (Int k = 0; k < 7; ++k)
		m_ra3ZParH[k].clear();	// (S2, e22_reach)
	m_ra3ZHumanSame = TRUE;
	m_ra3ZT140.clear();
	m_ra3ZT160.clear();
	m_ra3ZLevel1Dirty = FALSE;
	for (Int k = 0; k < 7; ++k)
		m_ra3ZL1Dirty[k] = m_ra3ZL1HDirty[k] = FALSE;	// (GZ1)
	m_ra3ZHumanDirty = m_ra3ZAuxDirty = FALSE;
	m_ra3ZoneBuilt = m_ra3ZoneFull = m_ra3ZoneSome = FALSE;

	// pathfind grid cells have not been classified yet
	m_isMapReady = false;
	m_cumulativeCellsAllocated = 0;

	// OpenCNC (P0-5 path cap): nothing counted, no search running
	m_ra3FrameCount = 0;
	m_ra3ExtraMoveAway = 0;
	m_ra3ExtraCollision = 0;
	m_ra3Batch = 0;
	m_ra3ZonesSkipFrame = 0;
	m_ra3CapOn = false;
	m_ra3SearchStart = 0;
	m_ra3Cap = 0;
	m_ra3WantPartial = false;
	m_ra3LineMovingId = INVALID_ID;	// (e4_r28, r28 B 8.8)
	m_ra3RouteSaved.clear();	// (e4_r28: the cut route searches)
	m_ra3Ring1.clear();	// (e5_r29: ring 1)
	m_ra3ExtendCount = 0;	// (e10_perf)
	m_ra3RouteFrom.zero();
	m_ra3RouteTo.zero();
	m_ra3DiagHier = 0;
	m_ra3DiagExtends = 0;
	m_ra3G20NoProgress = FALSE;
	m_ra3G20NoBest = 0;	// (the pathfinding small package)
	m_ra3G20Fallback.clear();	// (e4_r28: the 20-unit search's safety net)
	m_ra3BridgeReqFor = INVALID_ID;	// (e4_bridge)
	m_ra3TrackBest = false;
	m_ra3LastPartial = false;
	m_ra3HierResume.clear();	// (round 25 C b4)
	m_ra3HierObj = INVALID_ID;
	m_ra3HierCutFor = INVALID_ID;
	m_ra3StartCell = nullptr;
	m_ra3Best = nullptr;
	m_ra3BestScore = FLT_MAX;
	m_ra3BestIndex = -1;
	m_ra3HierPath = nullptr;
	m_ra3HierCount24 = false;

	debugPathPos.x = 0.0f;
	debugPathPos.y = 0.0f;
	debugPathPos.z = 0.0f;

	deleteInstance(debugPath);
	debugPath = nullptr;

	m_frameToShowObstacles = 0;

	for (m_queuePRHead=0; m_queuePRHead<PATHFIND_QUEUE_LEN; m_queuePRHead++) {
		m_queuedPathfindRequests[m_queuePRHead] = INVALID_ID;
	}
	m_queuePRHead = 0;
	m_queuePRTail = 0;

	m_numWallPieces = 0;
	for (i=0; i<MAX_WALL_PIECES; ++i)
	{
		m_wallPieces[i] = INVALID_ID;
	}

	if (TheAI && TheAI->getAiData()) {
		m_wallHeight = TheAI->getAiData()->m_wallHeight;
	}
	else
	{
		m_wallHeight = 0.0f;
	}
	m_zoneManager.reset();

#if RETAIL_COMPATIBLE_PATHFINDING
	s_useFixedPathfinding = false;
	s_forceCleanCells = false;
#endif

#if RTS_ZEROHOUR && RETAIL_COMPATIBLE_CRC
	m_classifyFenceZeroInit = false;
#endif
}

/**
 * Adds a piece of a wall.
 */
void Pathfinder::addWallPiece(Object *wallPiece)
{
	if (m_numWallPieces<MAX_WALL_PIECES-1) {
		m_wallPieces[m_numWallPieces] = wallPiece->getID();
		m_numWallPieces++;
	}
}

/**
 * Removes a piece of a wall
 */
void Pathfinder::removeWallPiece(Object *wallPiece)
{

	// sanity
  if( wallPiece == nullptr )
		return;

	// find entry
	for( Int i = 0; i < m_numWallPieces; ++i )
	{

		// match by id
		if( m_wallPieces[ i ] == wallPiece->getID() )
		{

			// put the last id in the wall piece array here
			m_wallPieces[ i ] = m_wallPieces[ m_numWallPieces - 1 ];

			// we now have one less entry
			m_numWallPieces--;

			// all done
			return;

		}

	}

}

/**
 * Checks if a point is on the wall.
 */
Bool Pathfinder::isPointOnWall(const Coord3D *pos)
{
	if (m_numWallPieces==0) return false;
	if (m_layers[LAYER_WALL].isUnused()) return false;
	PathfindLayerEnum layer = (PathfindLayerEnum)LAYER_WALL;
	PathfindCell *cell = getCell(layer, pos);
	// make sure the layer matches, since getCell can return ground layer cells if the pos is 'off' the bridge/wall
	if (cell && cell->getLayer() == layer) {
		if (cell->getType() == PathfindCell::CELL_CLEAR) {
			return true;
		}
	}
	return false;
}

/**
 * Adds a bridge & returns the layer.
 */
PathfindLayerEnum Pathfinder::addBridge(Bridge *theBridge)
{
	Int layer = LAYER_GROUND+1;
	while (layer<=LAYER_WALL) {
		if (m_layers[layer].isUnused()) {
			if (m_layers[layer].init(theBridge, (PathfindLayerEnum)layer) ) {
				return (PathfindLayerEnum)layer;
			}
			DEBUG_LOG(("WARNING: Bridge failed to init in pathfinder"));
			return LAYER_GROUND; // failed to init, usually cause off of the map.  jba.
		}
		layer++;
	}
	DEBUG_CRASH(("Ran out of bridge layers."));
	return LAYER_GROUND;
}

/**
 * OpenCNC (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's layer (TerrainLogic::addRA3BridgeToLogic): addBridge
 * (the first free from 2, as the original's 699C60). Before newMap (the bridges built before the map objects, the
 * default) that is all: newMap allocates and classifies it with the others. After it (GGC_RA3_BRIDGE_AFTER=1, or again
 * after a load) the layer's cells are allocated and classified here and the zones calculated again, as newMap and
 * classifyMap do; the navmesh and the flow fields as forceMapRecalculation (the ground cells under the deck change)
 */
PathfindLayerEnum Pathfinder::addRA3Bridge(Bridge *theBridge)
{
	const PathfindLayerEnum layer = addBridge(theBridge);
	// OpenCNC (e6_r30; r30 A B2 / B5, 699C60) after the cells: the layer's sub-grid now (698520), all the layers paved again
	// before the next frame's searches (pf+86264 -> 6A54A0) and the zones made again (pf+85265)
	if (m_ra3LayersBuilt && layer != LAYER_GROUND && !m_ra3Cells.empty())
	{
		ra3LayerAlloc( (Int)layer );
		m_ra3Repave = TRUE;
		m_ra3ZoneFull = TRUE;
	}
	if (layer == LAYER_GROUND || m_map == nullptr)
		return layer;
	m_layers[layer].allocateCells(&m_extent);
	m_layers[layer].classifyCells();
	if (!ra3NoGeneralsZones())	// (P-B PF-09: none under rules 4)
		m_zoneManager.calculateZones(m_map, m_layers, m_extent);
	if (TheNavMesh)
		TheNavMesh->markAllDirty();
	if (TheFlowField)
		TheFlowField->reset();
	return layer;
}

/**
 * OpenCNC (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's layer's cells classified again after its broken
 * stretches changed (TerrainLogic::setRA3BridgeGaps): the deck's cells over them off the bridge, the ground or water
 * cells under them free (PathfindLayer::classifyLayerMapCell); the zones marked dirty as changeBridgeState does, the
 * navmesh's tiles over it and the flow fields as an obstacle's change (classifyObjectFootprint)
 */
void Pathfinder::reclassifyRA3Bridge(Bridge *theBridge)
{
	if (theBridge == nullptr || m_map == nullptr)
		return;
	// OpenCNC (e6_r30; r30 A B5: 863210 / 8632E0 -> 695E40) a stretch broken or the bridge repaired: its layer paved again at
	// once (694DE0; the zones made again before the next frame's searches)
	if (m_ra3LayersBuilt && (Int)theBridge->getLayer() >= 2)
		ra3PaveLayer( (Int)theBridge->getLayer() );
	const PathfindLayerEnum layer = theBridge->getLayer();
	if (layer <= LAYER_GROUND || layer >= LAYER_LAST || m_layers[layer].isUnused())
		return;
	m_layers[layer].classifyCells();
	m_zoneManager.markZonesDirty();
	if (TheNavMesh)
	{
		// the tiles over the bridge's cells (a margin of 2), as an obstacle's
		const Region2D *bounds = theBridge->getBounds();
		TheNavMesh->markDirtyCells(REAL_TO_INT_FLOOR(bounds->lo.x / PATHFIND_CELL_SIZE_F) - 2,
			REAL_TO_INT_FLOOR(bounds->lo.y / PATHFIND_CELL_SIZE_F) - 2, REAL_TO_INT_FLOOR(bounds->hi.x / PATHFIND_CELL_SIZE_F) + 2,
			REAL_TO_INT_FLOOR(bounds->hi.y / PATHFIND_CELL_SIZE_F) + 2);
	}
	if (TheFlowField)
		TheFlowField->reset();
}

/**
 * Updates an object's layer, making sure the object is actually on the bridge first.
 */
void Pathfinder::updateLayer(Object *obj, PathfindLayerEnum layer)
{
	if (layer != LAYER_GROUND) {
		if (!TheTerrainLogic->objectInteractsWithBridgeLayer(obj, layer)) {
			layer = LAYER_GROUND;
		}
	}
	//DEBUG_LOG(("Object layer is %d", layer));
	obj->setLayer(layer);
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
void Pathfinder::classifyFence( Object *obj, Bool insert )
{
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
	m_zoneManager.markZonesDirty();
#endif

	const Coord3D *pos = obj->getPosition();
  Real angle = obj->getOrientation();

 	Real halfsizeX = obj->getTemplate()->getFenceWidth()/2;
 	Real halfsizeY = PATHFIND_CELL_SIZE_F/10.0f;
 	Real fenceOffset = obj->getTemplate()->getFenceXOffset();

 	Real c = (Real)Cos(angle);
 	Real s = (Real)Sin(angle);

 	const Real STEP_SIZE = PATHFIND_CELL_SIZE_F * 0.5f;	// in theory, should be PATHFIND_CELL_SIZE_F exactly, but needs to be smaller to avoid aliasing problems
 	Real ydx = s * STEP_SIZE;
 	Real ydy = -c * STEP_SIZE;
 	Real xdx = c * STEP_SIZE;
 	Real xdy = s * STEP_SIZE;

 	Int numStepsX = REAL_TO_INT_CEIL(2.0f * halfsizeX / STEP_SIZE);
 	Int numStepsY = REAL_TO_INT_CEIL(2.0f * halfsizeY / STEP_SIZE);

 	Real tl_x = pos->x - fenceOffset*c - halfsizeY*s;
 	Real tl_y = pos->y + halfsizeY*c - fenceOffset*s;

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
	IRegion2D cellBounds;
	cellBounds.lo.x = REAL_TO_INT_FLOOR((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.lo.y = REAL_TO_INT_FLOOR((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	// TheSuperHackers @fix Mauller 16/06/2025 Fixes uninitialized variables.
#if RETAIL_COMPATIBLE_CRC
	//CRCDEBUG_LOG(("Pathfinder::classifyFence - (%d,%d)", cellBounds.hi.x, cellBounds.hi.y));

	// For retail the values on the stack are often either 0 or larger than the map size.
	// We initialize them to reduce the likelihood of a mismatch.
	if (m_classifyFenceZeroInit)
	{
		cellBounds.hi.x = 0;
		cellBounds.hi.y = 0;
	}
	else
	{
		cellBounds.hi.x = 1000000;
		cellBounds.hi.y = 1000000;
	}
#else
	cellBounds.hi.x = REAL_TO_INT_CEIL((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.hi.y = REAL_TO_INT_CEIL((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
#endif
	Bool didAnything = false;
#endif // !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)

 	for (Int iy = 0; iy < numStepsY; ++iy, tl_x += ydx, tl_y += ydy)
 	{
 		Real x = tl_x;
 		Real y = tl_y;
 		for (Int ix = 0; ix < numStepsX; ++ix, x += xdx, y += xdy)
 		{
 			Int cx = REAL_TO_INT_FLOOR((x + 0.5f)/PATHFIND_CELL_SIZE_F);
 			Int cy = REAL_TO_INT_FLOOR((y + 0.5f)/PATHFIND_CELL_SIZE_F);
 			if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
 			{
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
 				if (insert) {
 					ICoord2D pos;
 					pos.x = cx;
 					pos.y = cy;
 					m_map[cx][cy].setTypeAsObstacle( obj, true, pos );
 				}
 				else
 					m_map[cx][cy].removeObstacle(obj);
#else
 				if (insert) {
 					ICoord2D pos;
 					pos.x = cx;
 					pos.y = cy;
					if (m_map[cx][cy].setTypeAsObstacle( obj, true, pos )) {
						didAnything = true;
 						m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
					}
 				}
				else {
					if (m_map[cx][cy].removeObstacle(obj)) {
						didAnything = true;
 						m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
					}
				}
				if (cellBounds.lo.x>cx) cellBounds.lo.x = cx;
 				if (cellBounds.lo.y>cy) cellBounds.lo.y = cy;
 				if (cellBounds.hi.x<cx) cellBounds.hi.x = cx;
 				if (cellBounds.hi.y<cy) cellBounds.hi.y = cy;
#endif
 			}
 		}
 	}
#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
	if (didAnything) {
		m_zoneManager.markZonesDirty();
		if (!ra3NoGeneralsZones())	// (P-B PF-09: none under rules 4)
			m_zoneManager.updateZonesForModify(m_map, m_layers, cellBounds, m_extent);
	}
#endif
}

/**
 * OpenCNC (Red Alert 3, bridges; IDA round 23 reader C, 23.7.1: 6A8EB0, 7E2A90, 6A7900, E1): test13's T7. The original puts
 * a structure's footprint into the grid when it stands at most 20 over the water's surface (where the water is over the
 * height map) or the ground, 30 for a BRIDGE_SEGMENT or BRIDGE_ENDCAP, NO_COLLIDE or not; a centre piece or end cap (in the
 * data KindOf CAN_BUILD_ON_WATER and CAN_BUILD_ON_DEEP_WATER) takes the water cells alone (6A7900: cell types 1 and 7),
 * never land. So Snow Plow's low bridge (its deck 10 over the water) keeps the ships back, the high one (80) does not, a
 * broken stretch lets them through, a repaired one stops them again (test13 D, H, J, L: E3), and the end caps on the banks
 * never close the way onto the bridge. On in every Red Alert 3 game with the bridges (the rules' "bridge", whatever the
 * rules version, as commits 4 and 4b); GGC_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4=1: rules 4 alone (physicsPart(PHYS_SHAPES)).
 * Off with GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1 (as before: commit 3's exemption, the T7 stand-in) or commit 3's
 * GGC_RA3_BRIDGE_FOOTPRINT_OLD=1. When it is on the T7 stand-in (PathfindLayer.cpp) is off unless GGC_RA3_BRIDGE_T7_STANDIN=1
 */
Bool Pathfinder::ra3BridgePieceFootprint()
{
	const char *pieceOld = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD");
	const char *footprintOld = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_FOOTPRINT_OLD");
	const char *rules4 = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4");
	if ((pieceOld != nullptr && pieceOld[0] == '1') || (footprintOld != nullptr && footprintOld[0] == '1'))
		return FALSE;
	if (!OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_BRIDGES) || OpenCNCRules::ruleSetOf(nullptr) != OpenCNCRules::RULESET_RA3)
		return FALSE;
	return !(rules4 != nullptr && rules4[0] == '1') || OpenCNCRules::physicsPart(OpenCNCRules::PHYS_SHAPES, nullptr);
}

/**
 * OpenCNC (rules 4; IDA round 23 reader C, 23.7.1: 6A8EB0, 7E2A90, E1): the original's height limit for Red Alert 3's other
 * structures: at most 20 over the water's surface or the ground (Thing::getHeightAboveTerrainOrWater, 7E2A90's measure),
 * not Zero Hour's 10 over the ground (and no blast crater's exception). Rules 4 (physicsPart(PHYS_SHAPES), as the
 * pathfinding width); GGC_RA3_FOOTPRINT_HEIGHT_OLD=1 or GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1: Zero Hour's, as before. Not
 * done: the original stamps each of the object's shapes at its offset (those at most 20 up), ours the first shape at the
 * object's position (a gatehouse's box is 105 to the side of it in the data: ours sits on the bridge's axis)
 */
static Bool ra3StructureHeightRule(const Object *obj)
{
	const char *pieceOld = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_PIECE_FOOTPRINT_OLD");
	const char *heightOld = GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_HEIGHT_OLD");
	if ((pieceOld != nullptr && pieceOld[0] == '1') || (heightOld != nullptr && heightOld[0] == '1'))
		return FALSE;
	return OpenCNCRules::physicsPart(OpenCNCRules::PHYS_SHAPES, obj);
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
static Bool ra3PinchStampOld();	// (push E, round 26 A section 8: below)

void Pathfinder::classifyObjectFootprint( Object *obj, Bool insert )
{
	// Audit A5: the steering/navmesh/flow-field hooks sit AFTER the junk
	// filters: a mine or a projectile never changes walkability, so it must not
	// mark tiles dirty or invalidate a flow field.
	if (obj->isKindOf(KINDOF_MINE)) {
		return;  // don't pathfind around mines.
	}

	if (obj->isKindOf(KINDOF_PROJECTILE)) {
		return;  // don't care about projectiles.
	}

	if (obj->isKindOf(KINDOF_BRIDGE_TOWER)) {
		return;  // It is important to not abuse bridge towers.
	}

	// OpenCNC (push E, IDA round 26 A section 8.3: 6A8EB0) Red Alert 3's own cells of a structure (ra3ClassifyObject: its
	// gates, its stamp, its three passes); ours below, as before. GGC_RA3_PINCH_STAMP_OLD=1: after ours, from our cells
	if (!ra3PinchStampOld())
		ra3ClassifyObject(obj, insert);

	// OpenCNC (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's parts with NO_COLLIDE (the centre pieces and the end
	// caps: the deck, which is the bridge's own layer) take no ground cells and are no steering obstacles, as the bridge
	// towers above; ships pass under them. The gatehouses (no NO_COLLIDE) take theirs. With the rules' "bridge" and Red
	// Alert 3's rule set; GGC_RA3_BRIDGE_FOOTPRINT_OLD=1: as before
	const Bool s_ra3BridgeFootprintOld = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_FOOTPRINT_OLD") && GGC_LOGIC_ENV("GGC_RA3_BRIDGE_FOOTPRINT_OLD")[0] == '1';
	// (IDA round 23 reader C, 23.7.1) with ra3BridgePieceFootprint the centre pieces and end caps are not exempt (6A8EB0 does
	// not look at NO_COLLIDE): they take the water cells under them (below: ra3StampCell); still no steering obstacles
	const Bool ra3PieceFootprint = (obj->isKindOf(KINDOF_BRIDGE_SEGMENT) || obj->isKindOf(KINDOF_BRIDGE_ENDCAP))
		&& OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3 && ra3BridgePieceFootprint();
	if (!s_ra3BridgeFootprintOld && obj->isKindOf(KINDOF_NO_COLLIDE)
		&& (obj->isKindOf(KINDOF_BRIDGE_SEGMENT) || obj->isKindOf(KINDOF_BRIDGE_ENDCAP) || obj->isKindOf(KINDOF_BRIDGE_GATEHOUSE))
		&& OpenCNCRules::has(OpenCNCRules::FEATURE_RA3_BRIDGES) && OpenCNCRules::ruleSetOf(obj) == OpenCNCRules::RULESET_RA3
		&& !ra3PieceFootprint) {
		return;
	}

	// OpenCNC nav redesign P1-S3: the same structure (its true geometry, not the
	// grid's rasterisation of it) as an ORCA obstacle. No-ops when the steering
	// layer is off; structures only (registerObstacle filters the rest).
	if (TheSteering && !(ra3PieceFootprint && obj->isKindOf(KINDOF_NO_COLLIDE)))	// (23.7.1: a piece, as commit 3: none)
	{
		if (insert)
			TheSteering->registerObstacle(obj);
		else
			TheSteering->unregisterObstacle(obj->getID());
	}

	// OpenCNC nav redesign P2-4 / audit A4: the navmesh tiles under the object are rebuilt and the flow fields cleared.
	// (2026-11-01) Only when its cells change: a fence, or a structure's footprint (below, where the grid is changed);
	// before, every object removed (each unit dying in battle5k: 2.4 ms a frame of tiles rebuilt from an unchanged
	// grid). GGC_NAVMESH_DIRTY_OLD=1: every object, as before
	const Bool s_dirtyOld = GGC_LOGIC_ENV("GGC_NAVMESH_DIRTY_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_DIRTY_OLD")[0] == '1';
	if (s_dirtyOld)
		noteWalkabilityChange(obj, insert);

	if (obj->getTemplate()->getFenceWidth() > 0.0f)
	{
		if (!obj->isKindOf(KINDOF_DEFENSIVE_WALL))
		{
			if (!s_dirtyOld)
				noteWalkabilityChange(obj, insert);
			classifyFence(obj, insert);
			return;
		}
	}

	if (!insert) {
		// Just in case, remove the object.  Remove checks that the object has been added before
		// removing, so it's safer to just remove it, as by the time some units "die", they've become
		// lifeless immobile husks of debris, but we still need to remove them.  jba.

#if !RTS_GENERALS
    if ( obj->isKindOf( KINDOF_BLAST_CRATER ) ) // since these footprints are permanent, never remove them
      return;
#endif

		removeUnitFromPathfindMap(obj);
		if (obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL)) {
			if (!m_layers[LAYER_WALL].isUnused()) {
				Int i;
				ObjectID curID = obj->getID();
				for (i=0; i<m_numWallPieces; i++) {
					if (curID == m_wallPieces[i]) {
						m_wallPieces[i]=INVALID_ID;
					}
				}
				// Kill anybody on the wall.
				Object *obj;
				for (obj = TheGameLogic->getFirstObject(); obj; obj=obj->getNextObject()) {
					if (obj->getLayer() == LAYER_WALL) {
						if (m_layers[LAYER_WALL].isPointOnWall(&curID, 1, obj->getPosition()))
						{
							// The object fell off the wall.
							// Destroy it.
							DamageInfo extraDamageInfo;
							extraDamageInfo.in.m_damageType = DAMAGE_FALLING;
							extraDamageInfo.in.m_deathType = DEATH_SPLATTED;
							extraDamageInfo.in.m_sourceID = obj->getID();
							extraDamageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
							obj->attemptDamage(&extraDamageInfo);
						}
					}
				}
				// recalc the wall.
				m_layers[LAYER_WALL].classifyWallCells(m_wallPieces, m_numWallPieces);
			}
		}
	}
	if (!obj->isKindOf(KINDOF_STRUCTURE)) {
		return;  // Only path around structures.
	}
	if (obj->isMobile()) {
		return; // mobile aren't obstacles.
	}
	/// For now, all small objects will not be obstacles
	if (obj->getGeometryInfo().getIsSmall()) {
		return;
	}

#if RTS_GENERALS
	if (obj->getHeightAboveTerrain() > PATHFIND_CELL_SIZE_F) {
		return; // Don't add bounds that are up in the air.
	}
#else
	// OpenCNC (Red Alert 3; IDA round 23 reader C, 23.7.1: 6A8EB0 / 7E2A90, E1): the original's limit, over the water's
	// surface or the ground: 30 for a bridge's centre piece or end cap (ra3BridgePieceFootprint), 20 for the other structures
	// under rules 4 (ra3StructureHeightRule); else Zero Hour's, as before
	const Bool ra3Height = ra3PieceFootprint || ra3StructureHeightRule(obj);
	const Real ra3Up = ra3Height ? obj->getHeightAboveTerrainOrWater() : 0.0f;
	// (a log, not a logic switch) GGC_RA3_BRIDGE_PIECE_LOG=1: each bridge piece in or out, its height, whether it takes cells
	if (ra3PieceFootprint && getenv("GGC_RA3_BRIDGE_PIECE_LOG") != nullptr)
		fprintf(stderr, "[ra3bridge] f%u piece %s %u %s: %.1f over the water or ground: %s\n",
			TheGameLogic ? TheGameLogic->getFrame() : 0u, obj->getTemplate()->getName().str(), (unsigned)obj->getID(),
			insert ? "in" : "out", ra3Up, ra3Up > 30.0f ? "no cells (over 30)" : "its water cells");
	if (ra3Height ? (ra3Up > (ra3PieceFootprint ? 30.0f : 20.0f)) :
		(obj->getHeightAboveTerrain() > PATHFIND_CELL_SIZE_F && ( ! obj->isKindOf( KINDOF_BLAST_CRATER ) ) ) )
  {
		return; // Don't add bounds that are up in the air.... unless a blast crater wants to do just that
	}
#endif
	if (!s_dirtyOld)
		noteWalkabilityChange(obj, insert);
	// (23.7.1, 6A7900) a bridge's centre piece or end cap: its water cells alone
	internal_classifyObjectFootprint(obj, insert, ra3PieceFootprint);
	if (ra3PinchStampOld())	// (push E, round 26 A section 8: GGC_RA3_PINCH_STAMP_OLD=1) Red Alert 3's cells from ours
		ra3ClassifyObject(obj, insert);
}

//-------------------------------------------------------------------------------------------------
// OpenCNC nav redesign P2-4 / audit A4: an object's cells are about to change (classifyObjectFootprint): the navmesh
// tiles under it are rebuilt, the cached flow fields cleared (a new wall would still be routed through; they rebuild
// lazily on the next update() of a group that needs one)
//-------------------------------------------------------------------------------------------------
void Pathfinder::noteWalkabilityChange( Object *obj, Bool insert )
{
	if (TheNavMesh)
	{
		// (2026-11-01) GGC_NAVMESH_STATS=2: which objects make tiles dirty (reads only)
		static const Bool s_dirtyLog = getenv("GGC_NAVMESH_STATS") && getenv("GGC_NAVMESH_STATS")[0] == '2';
		if (s_dirtyLog)
			fprintf(stderr, "[navmesh] f%u dirty: %s %u %s\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
				obj->getTemplate()->getName().str(), (unsigned)obj->getID(), insert ? "in" : "out");
		const Real r = obj->getGeometryInfo().getBoundingCircleRadius();
		const Coord3D *p = obj->getPosition();
		TheNavMesh->markDirtyCells(
			REAL_TO_INT_FLOOR((p->x - r) / PATHFIND_CELL_SIZE_F),
			REAL_TO_INT_FLOOR((p->y - r) / PATHFIND_CELL_SIZE_F),
			REAL_TO_INT_FLOOR((p->x + r) / PATHFIND_CELL_SIZE_F),
			REAL_TO_INT_FLOOR((p->y + r) / PATHFIND_CELL_SIZE_F));
	}
	if (TheFlowField)
		TheFlowField->reset();
}

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
Bool Pathfinder::ra3WaterStructObstacleOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_WATER_STRUCT_OBSTACLE_OLD");
	return !(old != nullptr && old[0] == '1');
}

static Bool ra3ObjCanTakeWaterCell(const Object *obj, const ICoord2D &pos)
{
	if (obj == nullptr || TheTerrainLogic == nullptr)
		return FALSE;
	const ThingTemplate *t = obj->getTemplate();
	if (t == nullptr)
		return FALSE;
	const Bool canWater = RA3GameObjectTemplate::of(t).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_WATER);
	const Bool canDeep = RA3GameObjectTemplate::of(t).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_DEEP_WATER);
	if (!canWater && !canDeep)
		return FALSE;
	const Pathfinder *pf = TheAI ? TheAI->pathfinder() : nullptr;
	const Real wadeDepth = pf ? pf->ra3WadeWaterDepth() : 0.0f;
	const Real deepDepth = pf ? pf->ra3DeepWaterDepth() : 35.0f;
	const Real wx = ((Real)pos.x + 0.5f) * PATHFIND_CELL_SIZE_F;
	const Real wy = ((Real)pos.y + 0.5f) * PATHFIND_CELL_SIZE_F;
	Real waterZ = 0.0f, terrainZ = 0.0f;
	if (!TheTerrainLogic->isUnderwater(wx, wy, &waterZ, &terrainZ))
		return TRUE;
	const Real depth = waterZ - terrainZ;
	if (depth > deepDepth)
		return canDeep;
	if (depth > wadeDepth)
		return canWater;
	return TRUE;
}

/**
 * OpenCNC (Red Alert 3, bridges; IDA round 23 reader C, 23.7.1: 6A7900, E1): a cell under a bridge's centre piece or end
 * cap (waterOnly): a water cell alone is taken (the original's cell types 1 and 7 for the pieces' KindOf CAN_BUILD_ON_WATER
 * and CAN_BUILD_ON_DEEP_WATER; never land), and not for a dying piece's rubble (its cells stay water: it is gone at once);
 * (Route 1 Batch R1-3, 0x6A8EB0, E1 + E2: GGC_RA3_WATER_STRUCT_OBSTACLE_OLD) a water-buildable structure (!waterOnly) also
 * stamps water cells whose water depth matches CAN_BUILD_ON_WATER / CAN_BUILD_ON_DEEP_WATER as CELL_OBSTACLE.
 */
static Bool ra3StampCell(PathfindCell &cell, Object *obj, const ICoord2D &pos, Bool waterOnly)
{
	if (!waterOnly)
	{
		if (cell.getType() == PathfindCell::CELL_WATER && Pathfinder::ra3WaterStructObstacleOn() && ra3ObjCanTakeWaterCell(obj, pos))
		{
			cell.setType(PathfindCell::CELL_CLEAR);
			if (cell.setTypeAsObstacle(obj, false, pos) && cell.getType() == PathfindCell::CELL_OBSTACLE)
				return true;
			cell.setType(PathfindCell::CELL_WATER);
			return false;
		}
		return cell.setTypeAsObstacle(obj, false, pos);
	}
	if (cell.getType() != PathfindCell::CELL_WATER)
		return false;
	cell.setType(PathfindCell::CELL_CLEAR);	// (setTypeAsObstacle takes a clear cell)
	if (cell.setTypeAsObstacle(obj, false, pos) && cell.getType() == PathfindCell::CELL_OBSTACLE)
		return true;
	cell.setType(PathfindCell::CELL_WATER);	// (rubble, or no cell info left: water again)
	return false;
}

/** (23.7.1; Route 1 Batch R1-3 0x6A8EB0) a piece's or water structure's cell taken off: re-classify terrain/water cell */
static Bool ra3UnstampCell(Int i, Int j, PathfindCell &cell, Object *obj, Bool waterOnly)
{
	if (!cell.removeObstacle(obj))
		return false;
	const ThingTemplate *t = obj ? obj->getTemplate() : nullptr;
	const Bool waterStruct = !waterOnly && Pathfinder::ra3WaterStructObstacleOn() && t != nullptr &&
		(RA3GameObjectTemplate::of(t).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_WATER) ||
		 RA3GameObjectTemplate::of(t).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_DEEP_WATER));
	if (waterOnly || waterStruct)
		Pathfinder::classifyMapCell(i, j, &cell);
	return true;
}
#endif

void Pathfinder::internal_classifyObjectFootprint( Object *obj, Bool insert, Bool ra3WaterOnly )
{
	const Coord3D *pos = obj->getPosition();

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
	IRegion2D cellBounds;
	cellBounds.lo.x = REAL_TO_INT_FLOOR((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.lo.y = REAL_TO_INT_FLOOR((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.hi = cellBounds.lo;
#endif

	switch(obj->getGeometryInfo().getGeomType())
	{
		case GEOMETRY_BOX:
		{
			m_zoneManager.markZonesDirty();
			Real angle = obj->getOrientation();

			Real halfsizeX = obj->getGeometryInfo().getMajorRadius();
			Real halfsizeY = obj->getGeometryInfo().getMinorRadius();

			Real c = (Real)Cos(angle);
			Real s = (Real)Sin(angle);

			const Real STEP_SIZE = PATHFIND_CELL_SIZE_F * 0.5f;	// in theory, should be PATHFIND_CELL_SIZE_F exactly, but needs to be smaller to avoid aliasing problems
			Real ydx = s * STEP_SIZE;
			Real ydy = -c * STEP_SIZE;
			Real xdx = c * STEP_SIZE;
			Real xdy = s * STEP_SIZE;

			Int numStepsX = REAL_TO_INT_CEIL(2.0f * halfsizeX / STEP_SIZE);
			Int numStepsY = REAL_TO_INT_CEIL(2.0f * halfsizeY / STEP_SIZE);

			Real tl_x = pos->x - halfsizeX*c - halfsizeY*s;
			Real tl_y = pos->y + halfsizeY*c - halfsizeX*s;

			for (Int iy = 0; iy < numStepsY; ++iy, tl_x += ydx, tl_y += ydy)
			{
				Real x = tl_x;
				Real y = tl_y;
				for (Int ix = 0; ix < numStepsX; ++ix, x += xdx, y += xdy)
				{
					Int cx = REAL_TO_INT_FLOOR((x + 0.5f)/PATHFIND_CELL_SIZE_F);
					Int cy = REAL_TO_INT_FLOOR((y + 0.5f)/PATHFIND_CELL_SIZE_F);

#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
					if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
					{
						if (insert) {
							ICoord2D pos;
							pos.x = cx;
							pos.y = cy;
							m_map[cx][cy].setTypeAsObstacle( obj, false, pos );
						}
						else
							m_map[cx][cy].removeObstacle(obj);
					}
#else
					if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
					{
						if (insert) {
							ICoord2D pos;
							pos.x = cx;
							pos.y = cy;
							if (ra3StampCell(m_map[cx][cy], obj, pos, ra3WaterOnly)) {
 								m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
							}
						}
						else {
							if (ra3UnstampCell(cx, cy, m_map[cx][cy], obj, ra3WaterOnly)) {
 								m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
							}
						}
 						if (cellBounds.lo.x>cx) cellBounds.lo.x = cx;
 						if (cellBounds.lo.y>cy) cellBounds.lo.y = cy;
 						if (cellBounds.hi.x<cx) cellBounds.hi.x = cx;
 						if (cellBounds.hi.y<cy) cellBounds.hi.y = cy;
					}
#endif
				}
			}
		}
		break;

		case GEOMETRY_SPHERE:	// not quite right, but close enough
		case GEOMETRY_CYLINDER:
		{
			m_zoneManager.markZonesDirty();
			// fill in all cells that overlap as obstacle cells
			/// @todo This is a very inefficient circle-rasterizer
			ICoord2D topLeft, bottomRight;
			Coord2D center, delta;
			Real radius = obj->getGeometryInfo().getMajorRadius();
			Real r2, size;

			topLeft.x = REAL_TO_INT_FLOOR(0.5f + (pos->x - radius)/PATHFIND_CELL_SIZE_F)-1;
			topLeft.y = REAL_TO_INT_FLOOR(0.5f + (pos->y - radius)/PATHFIND_CELL_SIZE_F)-1;
			size = (radius/PATHFIND_CELL_SIZE_F);
			center.x = (pos->x/PATHFIND_CELL_SIZE_F);
			center.y = (pos->y/PATHFIND_CELL_SIZE_F);

			size += 0.4f;
			r2 = size*size;

			bottomRight.x = topLeft.x + 2*size + 2;
			bottomRight.y = topLeft.y + 2*size + 2;

			for( int j = topLeft.y; j < bottomRight.y; j++ )
			{
				for( int i = topLeft.x; i < bottomRight.x; i++ )
				{
					delta.x = i+0.5f - center.x;
					delta.y = j+0.5f - center.y;

					if (delta.x*delta.x + delta.y*delta.y <= r2)
					{
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
						if (i >= 0 && j >= 0 && i < m_extent.hi.x && j < m_extent.hi.y)
						{
							if (insert)	{
								ICoord2D pos;
								pos.x = i;
								pos.y = j;
								m_map[i][j].setTypeAsObstacle( obj, false, pos );
							}
							else
								m_map[i][j].removeObstacle( obj );
						}
#else
						if (i >= 0 && j >= 0 && i < m_extent.hi.x && j < m_extent.hi.y)
						{
							if (insert) {
								ICoord2D pos;
								pos.x = i;
								pos.y = j;
								if (ra3StampCell(m_map[i][j], obj, pos, ra3WaterOnly)) {
 									m_map[i][j].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
								}
							}
							else {
								if (ra3UnstampCell(i, j, m_map[i][j], obj, ra3WaterOnly)) {
 									m_map[i][j].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
								}
							}
 							if (cellBounds.lo.x>i) cellBounds.lo.x = i;
 							if (cellBounds.lo.y>j) cellBounds.lo.y = j;
 							if (cellBounds.hi.x<i) cellBounds.hi.x = i;
 							if (cellBounds.hi.y<j) cellBounds.hi.y = j;
						}
#endif
					}
				}
			}
		}
		break;
	}

#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
	Region2D bounds;
	obj->getGeometryInfo().get2DBounds(*obj->getPosition(), obj->getOrientation(), bounds);
	IRegion2D cellBounds;
	cellBounds.lo.x = REAL_TO_INT_FLOOR(bounds.lo.x/PATHFIND_CELL_SIZE_F)-1;
	cellBounds.lo.y = REAL_TO_INT_FLOOR(bounds.lo.y/PATHFIND_CELL_SIZE_F)-1;
	cellBounds.hi.x = REAL_TO_INT_CEIL(bounds.hi.x/PATHFIND_CELL_SIZE_F)+1;
	cellBounds.hi.y = REAL_TO_INT_CEIL(bounds.hi.y/PATHFIND_CELL_SIZE_F)+1;
#else
	if (!ra3NoGeneralsZones())	// (P-B PF-09: none under rules 4)
		m_zoneManager.updateZonesForModify(m_map, m_layers, cellBounds, m_extent);
	// OpenCNC (Red Alert 3, bridges, 23.7.1): a bridge piece took water cells alone (ra3StampCell): no land cell round it
	// changed, so the passes below (pinched clear cells closed, the clear cells next to a building marked) are not run for it
	if (ra3WaterOnly)
		return;

	cellBounds.lo.x -= 2;
	cellBounds.lo.y -= 2;
	cellBounds.hi.x += 2;
	cellBounds.hi.y += 2;
#endif

	Int i, j;

	cellBounds.intersectWith(m_extent);

	if (!insert) {
		for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
		{
			for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
			{
				if (m_map[i][j].getType()==PathfindCell::CELL_IMPASSABLE) {
					m_map[i][j].setType(PathfindCell::CELL_CLEAR);
				}
			}
		}
	}
	// Check for pinched cells, and close them off.

	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			m_map[i][j].setPinched(false);
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Int totalCount = 0;
				Int orthogonalCount = 0;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (j==l)) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							totalCount++;
							if ((k==i) || (l==j)) {
								orthogonalCount++;
							}
						}

					}
				}
				// If the total open cells are < 2 or total cells < 4, we are pinched.
				if (orthogonalCount<2 || totalCount<4) {
					m_map[i][j].setPinched(true);
				}
			}
		}
	}

#if RETAIL_COMPATIBLE_PATHFINDING
	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			if (m_map[i][j].getPinched() && (m_map[i][j].getType() == PathfindCell::CELL_CLEAR)) {
				m_map[i][j].setType(PathfindCell::CELL_IMPASSABLE);
				m_map[i][j].setPinched(false);
			}
		}
	}
#endif

	// Expand building bounds 1 cell.
	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Bool objectAdjacent = false;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (l==j)) continue;
						if ((k!=i) && (l!=j)) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_OBSTACLE) {
							objectAdjacent = true;
							break;
						}

					}
				}
				if (objectAdjacent) {
					m_map[i][j].setPinched(true);
				}
			}
		}
	}
}

/**
 * Classify the given map cell as WATER, CLIFF, etc.
 * Note that this does NOT classify cells as OBSTACLES.
 * OBSTACLE cells are classified only via objects.
 * @todo optimize this - lots of redundant computation
 */
void Pathfinder::classifyMapCell( Int i, Int j , PathfindCell *cell)
{
	Coord3D topLeftCorner, bottomRightCorner;


	Bool hasObstacle =  (cell->getType() == PathfindCell::CELL_OBSTACLE) ;

	topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F;

	topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F;

	cell->setPinched(false);

	PathfindCell::CellType type = PathfindCell::CELL_CLEAR;
	if (TheTerrainLogic->isCliffCell(topLeftCorner.x, topLeftCorner.y))
	{
		type = PathfindCell::CELL_CLIFF;
	}

	//
	// If any corners are underwater, this is a water cell
	//
	if (TheTerrainLogic->isUnderwater( topLeftCorner.x, topLeftCorner.y ) ) type = PathfindCell::CELL_WATER;
	if (TheTerrainLogic->isUnderwater( topLeftCorner.x, bottomRightCorner.y) ) type = PathfindCell::CELL_WATER;
	if (TheTerrainLogic->isUnderwater( bottomRightCorner.x, bottomRightCorner.y ) ) type = PathfindCell::CELL_WATER;
	if (TheTerrainLogic->isUnderwater( bottomRightCorner.x, topLeftCorner.y ) ) type = PathfindCell::CELL_WATER;

	if (hasObstacle) {
		type =  PathfindCell::CELL_OBSTACLE;
	}
	cell->setType( type );
	cell->releaseInfo();
}

/**
 * Set up for a new map.
 */
void Pathfinder::newMap()
{
	SteeringBaseline::reset(); // P1-S1 baseline instrumentation
	if (TheSteering)
		TheSteering->reset(); // OpenCNC nav redesign P1
	if (TheNavMesh)
		TheNavMesh->reset(); // OpenCNC nav redesign P2
	if (TheFlowField)
		TheFlowField->reset(); // OpenCNC nav redesign P3
	m_wallHeight = TheAI->getAiData()->m_wallHeight; // may be updated by map.ini.
	Region3D terrainExtent;
	TheTerrainLogic->getMaximumPathfindExtent( &terrainExtent );
	IRegion2D bounds;
	bounds.lo.x = REAL_TO_INT_FLOOR(terrainExtent.lo.x / PATHFIND_CELL_SIZE_F);
	bounds.hi.x = REAL_TO_INT_FLOOR(terrainExtent.hi.x / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR(terrainExtent.lo.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.y = REAL_TO_INT_FLOOR(terrainExtent.hi.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.x--;
	bounds.hi.y--;
	Bool dataAllocated = false;
	if (m_extent.hi.x==bounds.hi.x && m_extent.hi.y==bounds.hi.y) {
		if (m_blockOfMapCells != nullptr && m_map!=nullptr) {
			dataAllocated = true;
		}
	}
	// For map load from file, we have to call newMap twice to do sequencing issues.
	// so the second time through, dataAllocated==TRUE, so we skip the allocate.
	if (!dataAllocated) {
		m_extent = bounds;
		DEBUG_ASSERTCRASH(m_map == nullptr, ("Can't reallocate pathfind cells."));
 		m_zoneManager.allocateBlocks(m_extent);
		// Allocate cells.
		m_blockOfMapCells = MSGNEW("PathfindMapCells") PathfindCell[(bounds.hi.x+1)*(bounds.hi.y+1)];
		m_map = MSGNEW("PathfindMapCells") PathfindCellP[bounds.hi.x+1];
		Int i;
		for (i=0; i<=bounds.hi.x; i++) {
			m_map[i] = &m_blockOfMapCells[i*(bounds.hi.y+1)];
		}
		for (i=0; i<LAYER_LAST; i++) {
			if (!m_layers[i].isUnused()) {
				m_layers[i].allocateCells(&m_extent);
			}
		}
		if (m_numWallPieces>0) {
			m_layers[LAYER_WALL].init(nullptr, LAYER_WALL);
			m_layers[LAYER_WALL].allocateCellsForWallLayer(&m_extent, m_wallPieces, m_numWallPieces);
		}
	}
	classifyMap();
	// Add existing objects.
	Object *obj;
	for( obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		classifyObjectFootprint(obj, true);
	}

	m_isMapReady = true;
}

/**
 * Classify all cells in grid as obstacles, etc.
 */
void Pathfinder::classifyMap()
{

	Int i, j;
	// for now, sample cell corners and classify cell accordingly
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			classifyMapCell( i, j, &m_map[i][j]);
		}
	}
	// OpenCNC (push E, IDA round 26 A section 8.2: 6A8B60) Red Alert 3's own cells, from our cells as classified before
	// Generals' cliff rings below (the original has none)
	ra3BuildCells();
	// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 B 8.2, 6891F0, rules 4 only: ra3Classify20On): our cells take Red
	// Alert 3's 20-unit rule: a block of 2 x 2 of ours is a cliff when its cell of Red Alert 3 is (any of its four samples a
	// cliff; deep water's clear neighbours), and Generals' three passes below (the 8-neighbour expansion, pinched -> cliff,
	// the pinched border) are not done. STAND-IN: our water cells stay as classifyMapCell made them (the depths not
	// exported). GGC_RA3_CLASSIFY20_OLD=1: Generals' passes, as before
	const Bool ra3C20 = ra3Classify20On() && !m_ra3Cells.empty();
	if (ra3C20)
	{
		for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
			for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
			{
				if (ra3CellW( X, Y )->type != 2)
					continue;
				for (Int l = 2 * Y; l <= 2 * Y + 1; ++l)
					for (Int k = 2 * X; k <= 2 * X + 1; ++k)
						if (k >= m_extent.lo.x && k <= m_extent.hi.x && l >= m_extent.lo.y && l <= m_extent.hi.y
							&& m_map[k][l].getType() == PathfindCell::CELL_CLEAR)
							m_map[k][l].setType( PathfindCell::CELL_CLIFF );
			}
	}
#if 1
	if (!ra3C20) {
	// Expand all cliff cells one step (mark pinched)
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getType() & PathfindCell::CELL_CLIFF) {
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							m_map[k][l].setPinched(true);
						}

					}
				}
			}
		}
	}
	// Convert pinched to cliff.
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getPinched()) {
				if (m_map[i][j].getType()==PathfindCell::CELL_CLEAR) {
					m_map[i][j].setType(PathfindCell::CELL_CLIFF);
				}
			}
		}
	}
	// Add a border of pinched cells to cliffs.
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getType() & PathfindCell::CELL_CLIFF) {
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							m_map[k][l].setPinched(true);
						}

					}
				}
			}
		}
	}
	}	// (e4_grid20: !ra3C20)
#endif
	for (i=0; i<LAYER_LAST; i++) {
		if (!m_layers[i].isUnused()) {
			m_layers[i].classifyCells();
		}
	}
	if (!m_layers[LAYER_WALL].isUnused()) {
		m_layers[LAYER_WALL].classifyWallCells(m_wallPieces, m_numWallPieces);
	}
	m_zoneManager.calculateZones(m_map, m_layers, m_extent);
}


/**
 * Force pathfind map recomputation.
 */
void Pathfinder::forceMapRecalculation()
{
	classifyMap();
	if (TheNavMesh)
		TheNavMesh->markAllDirty(); // OpenCNC nav redesign P2-4
	if (TheFlowField)
		TheFlowField->reset(); // OpenCNC nav redesign P3: the map changed
}

/**
 * Show all cells touched in the last search
 */
void Pathfinder::debugShowSearch(  Bool pathFound  )
{
	if (!TheGlobalData->m_debugAI) {
		return;
	}
#if defined(RTS_DEBUG)
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);

	// show all explored cells for debugging
	PathfindCell *s;
	RGBColor color;
	color.red = color.blue = color.green = 1;
	if (!pathFound) {
		addIcon(nullptr, 0, 0, color);	 // erase.
	}

	for( s = m_openList.getHead(); s; s=s->getNextOpen() )
	{
		// create objects to show path - they decay
		RGBColor color;
		color.red = color.green = 0;
		color.blue = 1;

		Coord3D pos;
		pos.x = ((Real)s->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)s->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, s->getLayer() ) + 0.5f;
		addIcon(&pos, PATHFIND_CELL_SIZE_F*.6f, 200, color);
	}

	for( s = m_closedList.getHead(); s; s=s->getNextOpen() )
	{
		// create objects to show path - they decay
		RGBColor color;
		color.red = color.blue = 1;
		color.green = 0;
		if (!pathFound)	color.blue = 0;

		Int length=200;
		if (!pathFound)
			length *= 2;

		Coord3D pos;
		pos.x = ((Real)s->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)s->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, s->getLayer()) + 0.5f;
		addIcon(&pos, PATHFIND_CELL_SIZE_F*.6f, length, color);
	}
#endif
}

Locomotor* Pathfinder::chooseBestLocomotorForPosition(PathfindLayerEnum layer, LocomotorSet* locomotorSet, const Coord3D* pos )
{
	Int x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);
	PathfindCell* cell = getCell(layer, x, y );
	// off the map? call it CELL_CLEAR...
	PathfindCell::CellType celltype = cell ? cell->getType() : PathfindCell::CELL_CLEAR;

	LocomotorSurfaceTypeMask acceptableSurfaces = validLocomotorSurfacesForCellType(celltype);
	return locomotorSet->findLocomotor(acceptableSurfaces);
}

/*static*/ LocomotorSurfaceTypeMask Pathfinder::validLocomotorSurfacesForCellType(PathfindCell::CellType t)
{
	switch (t)
	{
		case PathfindCell::CELL_CLEAR:
			return LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_WATER:
			return LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_CLIFF:
			return LOCOMOTORSURFACE_CLIFF | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_RUBBLE:
			return LOCOMOTORSURFACE_RUBBLE | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_OBSTACLE:
		case PathfindCell::CELL_BRIDGE_IMPASSABLE:
		case PathfindCell::CELL_IMPASSABLE:
			return LOCOMOTORSURFACE_AIR;

		default:
			return NO_SURFACES;
	}
}

//
// Return true if we can move onto this position
//
Bool Pathfinder::validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos)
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
	if (toCell->getLayer()!=LAYER_GROUND && toCell->getLayer() == PathfindCell::CELL_CLEAR) {
		return true;
	}
	// check validity of destination cell
	LocomotorSurfaceTypeMask acceptableSurfaces = validLocomotorSurfacesForCellType(toCell->getType());
	if ((legalSurfaces & acceptableSurfaces) == 0)
		return false;
	return true;
}

Bool Pathfinder::validMovementTerrain( PathfindLayerEnum layer, const Locomotor* locomotor, const Coord3D *pos)
{
	return locomotor != nullptr && validMovementTerrain( layer, locomotor->getLegalSurfaces(), pos );
}

//
// Releases the cells on the open & closed lists.
//
void Pathfinder::cleanOpenAndClosedLists() {
	PerfStats::PathScope perfScope(PerfStats::PP_CLEAN);	// -perfReport (R9.5): reads only
	Int count = 0;
	// OpenCNC (push E change 1): the cells left in Red Alert 3's heap (open, not linked)
	if (!m_ra3Heap.empty())
		count += ra3HeapRelease();
	if (!m_openList.empty()) {
		count += PathfindCell::releaseOpenList(m_openList);
		m_openList.reset();
	}

#if RETAIL_COMPATIBLE_PATHFINDING
	// TheSuperHackers @info this is here as the map cells are contained within the pathfinder and cannot be cleaned externally.
	// If the crash mode within PathfindCell::releaseOpenList is hit, it will set s_forceCleanCells to allow the system to cleanly recover.
	if (s_forceCleanCells) {
		forceCleanCells();
		// TheSuperHackers @info cells on the closed list are forcefully cleaned up by this point
		s_forceCleanCells = false;
	}
#endif

	if (!m_closedList.empty()) {
		count += PathfindCell::releaseClosedList(m_closedList);
		m_closedList.reset();
	}

#if RETAIL_COMPATIBLE_PATHFINDING
	// TheSuperHackers @info this is here and performs the same function as the above block, but for when the crash occurs within the closed list.
	// If the crash mode within PathfindCell::releaseClosedList is hit, it will set s_forceCleanCells to allow the system to cleanly recover.
	if (s_forceCleanCells) {
		forceCleanCells();
		s_forceCleanCells = false;
	}
#endif

	m_cumulativeCellsAllocated += count;
}


//
// Return true if we can move onto this position
//
Bool Pathfinder::validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces,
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

static ObjectID getSlaverID(const Object* o);

/** OpenCNC (multi-game 1.3.2): a Command & Conquer 3 / Kane's Wrath infantry squad and its members (KindOf
	IGNORED_IN_GUI, slaved to it: CC3HordeMemberUpdate) do not keep one another from their places. The members stand
	closer than goal cells allow (10 apart, each taking 2 x 2 cells; the squad 5 x 5). Only in the SAGE games' rules, where
	only those members are IGNORED_IN_GUI (no game's data has it). */
static Bool sameSquad(const Object *a, const Object *b)
{
	if (!TheGlobalData->m_ra3Only || a == nullptr || b == nullptr)
		return FALSE;
	const ObjectID sa = a->isKindOf(KINDOF_IGNORED_IN_GUI) ? getSlaverID(a) : INVALID_ID;
	const ObjectID sb = b->isKindOf(KINDOF_IGNORED_IN_GUI) ? getSlaverID(b) : INVALID_ID;
	return (sa != INVALID_ID && (sa == sb || sa == b->getID())) || (sb != INVALID_ID && sb == a->getID());
}

/**
 * Checks to see if obj can occupy the pathfind cell at x,y.
 * Returns false if there is another unit's goal already there.
 * Assumes your locomotor already said you can go there.
 */
Bool Pathfinder::checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell)
{
	// If obj==nullptr, means we are checking for any ground units present.  jba.
	Int numCellsAbove = iRadius;
	if (centerInCell) numCellsAbove++;
	Bool checkForAircraft = false;
	Int i, j;
	ObjectID ignoreId = INVALID_ID;
	ObjectID objID = INVALID_ID;
	if (obj && obj->getAIUpdateInterface()) {
		ignoreId =  obj->getAIUpdateInterface()->getIgnoredObstacleID();
		checkForAircraft = obj->getAI()->isAircraftThatAdjustsDestination();
		objID = obj->getID();
	}
	for (i=cellX-iRadius; i<cellX+numCellsAbove; i++) {
		for (j=cellY-iRadius; j<cellY+numCellsAbove; j++) {
			PathfindCell	*cell = getCell(layer, i, j);
			if (!cell) {
				return false; // off the map, so can't place here.
			}

			if (checkForAircraft) {
				if (!cell->isAircraftGoal()) {
					continue;
				}
				if (cell->getGoalAircraft() == objID) {
					continue;
				}
				return false;
			}

			if (cell->getType()==PathfindCell::CELL_OBSTACLE) {
				if (cell->isObstaclePresent( ignoreId ))
					continue;
				return false;
			}

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
			if (IS_IMPASSABLE(cell->getType())) {
				return false;
			}
#endif

			if (cell->getFlags() == PathfindCell::NO_UNITS) {
				continue;  // Nobody is here, so it's ok.
			}

			ObjectID goalUnitID = cell->getGoalUnit();
			if (goalUnitID == objID) {
				continue; // we got it.
			}

			if (goalUnitID == ignoreId) {
				continue; // we are ignoring it.
			}

			if (goalUnitID == INVALID_ID) {
				continue;
			}

			if (!obj) {
				return false;
			}
			Object *unit = TheGameLogic->findObjectByID(goalUnitID);
			if (!unit) {
				continue;
			}

			// OpenCNC (1.3.2): a squad's members and the squad share their places
			if (sameSquad(obj, unit)) {
				continue;
			}

			// order matters: we want to know if I consider it to be an ally, not vice versa
			if (obj->getRelationship(unit) == ALLIES) {
				return false; 	// Don't usurp your allies goals.  jba.
			}
			if (cell->getFlags()==PathfindCell::UNIT_PRESENT_FIXED) {
				Bool canCrush = obj->canCrushOrSquish(unit, TEST_CRUSH_OR_SQUISH);
				if (!canCrush) {
					return false; // Don't move to an occupied cell.
				}
			}
		}
	}
	return true;
}

/**
 * Checks to see if obj can move through the pathfind cell at x,y.
 * Returns false if there are other units already there.
 * Assumes your locomotor already said you can go there.
 */
Bool Pathfinder::checkForMovement(const Object *obj, TCheckMovementInfo &info)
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

#ifdef INFANTRY_MOVES_THROUGH_INFANTRY
			if (obj->isKindOf(KINDOF_INFANTRY) && unit->isKindOf(KINDOF_INFANTRY)) {
				// Infantry can run through infantry.
				continue; //
			}
#endif
			// See if it is an ally.
			// order matters: we want to know if I consider it to be an ally, not vice versa
			if (obj->getRelationship(unit) == ALLIES) {
				if (!unit->getAIUpdateInterface()) {
					return false; // can't path through not-idle units.
				}
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
				if (!unit->getAIUpdateInterface()->isIdle()) {
					return false; // can't path through not-idle units.
				}
#endif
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

/**
 * Adjusts a coordinate to the center of it's cell.
 */
// Snaps the current position to it's grid location.
void Pathfinder::snapPosition(Object *obj, Coord3D *pos)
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

/**
 * Adjusts a goal position to the center of it's cell.
 */
// Snaps the current position to it's grid location.
void Pathfinder::snapClosestGoalPosition(Object *obj, Coord3D *pos)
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

/**
 * Returns coordinates of goal.
 *
 */
Bool Pathfinder::goalPosition(Object *obj, Coord3D *pos)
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


Bool Pathfinder::checkForAdjust(Object *obj, const PathfindLocoProps& locomotorSet, Bool isHuman,
																Int cellX, Int cellY, PathfindLayerEnum layer,
																Int iRadius, Bool center, Coord3D *dest, const Coord3D *groupDest)
{
	GZTag gzTag( GZT_CHECKADJUST );	// (GZ5 gzreads)
	Coord3D adjustDest;
	PathfindCell *cellP = getCell(layer, cellX, cellY);
	if (cellP==nullptr) return false;
	if (cellP && cellP->getType() == PathfindCell::CELL_CLIFF) {
		return false;  // no final destinations on cliffs.
	}
	if (isHuman) {
		// check if new cell is in logical map.	(computer can move off logical map)
		if (cellX < m_logicalExtent.lo.x ||
				cellY < m_logicalExtent.lo.y ||
				cellX > m_logicalExtent.hi.x ||
				cellY > m_logicalExtent.hi.y) return false;
	}
	if (checkDestination(obj, cellX, cellY, layer, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  center, adjustDest, cellP->getLayer());
		Bool adjustedPathExists;
		if (obj->isKindOf(KINDOF_AIRCRAFT)) {
			adjustedPathExists = true;
		}	else {
			// (GZ2) rules 4: 6AF940 (ra3QuickReach)
			Bool pathExists = ra3QuickReach( "checkForAdjust", obj, locomotorSet, obj->getPosition(), dest);
			if (!pathExists && ra3QuickReach( "checkForAdjust", obj, locomotorSet, dest, &adjustDest)) {
				adjustedPathExists = true;
			} else {
				adjustedPathExists = ra3QuickReach( "checkForAdjust", obj, locomotorSet, obj->getPosition(), &adjustDest);
			}
		}
		if ( adjustedPathExists	) {
			if (groupDest) {
				tightenPath(obj, locomotorSet, &adjustDest, groupDest);
				// Check to see if it is a long way to get to the adjusted destination.
				Int cost = checkPathCost(obj, locomotorSet, groupDest, &adjustDest);
				Int dx = IABS(groupDest->x-adjustDest.x);
				Int dy = IABS(groupDest->y-adjustDest.y);
				if (1.4f*(dx+dy)<cost) {
					return false;
				}
			}
			*dest = adjustDest;
			return true;
		}
	}
	return false;
}

Bool Pathfinder::checkForLanding(Int cellX, Int cellY, PathfindLayerEnum layer,
																Int iRadius, Bool center, Coord3D *dest)
{
	Coord3D adjustDest;
	PathfindCell *cellP = getCell(layer, cellX, cellY);
	if (cellP==nullptr) return false;
	switch (cellP->getType())
	{
		case PathfindCell::CELL_CLIFF:
		case PathfindCell::CELL_WATER:
		case PathfindCell::CELL_IMPASSABLE:
			return false;  // no final destinations on cliffs, water, etc.
	}
	if (checkDestination(nullptr, cellX, cellY, layer, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  center, adjustDest, cellP->getLayer());
		*dest = adjustDest;
		return true;
	}
	return false;
}

/**
 * Find an unoccupied spot for a unit to land at.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustToLandingDestination(Object *obj, Coord3D *dest)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *dest;

	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	// If the object is off the map & the goal is off the map, it is a scripted setup, so just
	// go to the dest.
	if (!extent.containsWithin(dest->asCoord2D())) {
		if (!extent.containsWithin(obj->getPosition()->asCoord2D())) {
			return true;
		}
	}

	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &adjustDest, &cell );

	Int limit = MAX_ADJUSTMENT_CELL_COUNT;
	Int i, j;
	i = cell.x;
	j = cell.y;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	if (checkForLanding(i,j, layer, iRadius, center, dest)) {
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
	}
	return false;
}


/**
 * Find an unoccupied spot for a unit to move to.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest)
{
	GZTag gzTag( GZT_ADJUSTDEST );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_ADJUST);	// -perfReport (R9.5): reads only
	if( obj->isKindOf(KINDOF_PROJECTILE) )
	{
		return true; // missiles can go wherever they want to. jba.
	}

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

/**
 * OpenCNC (Red Alert 3, rules 4, M3 commit D2; IDA round 21 B 21.5.2 and "CHANGE FOR PUSH D" 4, E1 push21.c 2040-2252):
 * 6ACF10, the original's goal adjust (callers: 817C90, the enter of AIInternalMoveToState; 6114D0, Goal_pickPoint).
 * 1. The point to the centre of its cell for the footprint, on the original's grid of 20 (2 of our cells): a footprint of
 *    an odd count of its cells in the middle of one, an even count on a corner (ra3PathfindWidthCells; without it, or
 *    above 5 of our cells, Generals' snap on ours).
 * 2. Kept if the footprint fits there with no other unit's claim (6A6E40 with n == 0: ours checkDestination, which
 *    also refuses an ally's claim, and no other unit's goal on its cells).
 * 3. Else the first of the 3 x 3 cells round it (its cells: 2 of ours) that does, x outer (x-1..x+1), y inner.
 * 4. Else, for a one-cell unit (its radius 0: infantry), the first of the 3 x 3 whose units are none or only itself
 *    (our cells' unit present), then the first no other unit claims.
 * 5. Else the centred point (no wider search: it never fails).
 * Not mapped: PathfindSettings' byte ([CE3E30]+40 -> +8: the adjust skipped when off; the asset system's, taken as on).
 *   (Round 26 B 26.2.3, round 27 D 27.6.5, E1 + E2: settled) CE3E30 is the pathfinder's holder: 627A20 registers &CE3E30
 *   (628D84) with 60AE80, which writes only that one dword. The byte after it, CE3E34, is read at one place only (6A9EAD,
 *   in 6A9DE0's optimizer: a line 6A7400 refuses would pass when exactly 20 x windows long, straight or at 45 degrees)
 *   and never written: always 0, so that branch is dead in the retail game; no optimizer of ours has it.
 * Generals' adjustDestination (the spiral) differs: up to MAX_ADJUSTMENT_CELL_COUNT cells, quick path checks, the
 * logical map's edge for a human player, cliffs.
 */
void Pathfinder::adjustGoalRA3(Object *obj, Coord3D *dest)
{
	if (obj == nullptr || dest == nullptr)
		return;
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	const Int w = ra3PathfindWidthCells(obj);
	const Bool ra3Grid = w != 0 && !center;
	const Int step = ra3Grid ? 2 : 1;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	ICoord2D cell;
	if (ra3Grid)
	{
		const Real g = 2.0f * PATHFIND_CELL_SIZE_F;
		const Bool odd = ((w / 2) & 1) != 0;
		const Real gx = odd ? (Real)floor(dest->x / g) * g + 0.5f * g : (Real)floor(dest->x / g + 0.5f) * g;
		const Real gy = odd ? (Real)floor(dest->y / g) * g + 0.5f * g : (Real)floor(dest->y / g + 0.5f) * g;
		cell.x = REAL_TO_INT_FLOOR(gx / PATHFIND_CELL_SIZE_F + 0.5f);
		cell.y = REAL_TO_INT_FLOOR(gy / PATHFIND_CELL_SIZE_F + 0.5f);
	}
	else
	{
		Coord3D cellDest = *dest;
		if (!center)
		{
			cellDest.x += PATHFIND_CELL_SIZE_F/2;
			cellDest.y += PATHFIND_CELL_SIZE_F/2;
		}
		worldToCell(&cellDest, &cell);
	}
	const ObjectID me = obj->getID();
	const Int above = iRadius + (center ? 1 : 0);
	// the footprint's cells: none holds another unit's goal claim (claims), none another unit (units)
	auto none = [&](Int x, Int y, Bool claims) -> Bool {
		for (Int i = x - iRadius; i < x + above; ++i)
			for (Int j = y - iRadius; j < y + above; ++j)
			{
				PathfindCell *c = getCell(layer, i, j);
				if (c == nullptr)
					return FALSE;
				const ObjectID id = claims ? c->getGoalUnit() : c->getPosUnit();
				if (id != INVALID_ID && id != me)
					return FALSE;
			}
		return TRUE;
	};
	auto place = [&](Int x, Int y) {
		PathfindCell *c = getCell(layer, x, y);
		adjustCoordToCell(x, y, center, *dest, c ? c->getLayer() : layer);
	};
	if (checkDestination(obj, cell.x, cell.y, layer, iRadius, center) && none(cell.x, cell.y, TRUE))
	{
		place(cell.x, cell.y);
		return;
	}
	for (Int dx = -1; dx <= 1; ++dx)
		for (Int dy = -1; dy <= 1; ++dy)
		{
			const Int x = cell.x + dx * step, y = cell.y + dy * step;
			if (checkDestination(obj, x, y, layer, iRadius, center) && none(x, y, TRUE))
			{
				place(x, y);
				return;
			}
		}
	const Bool oneCell = ra3Grid ? w == 2 : iRadius == 0;
	if (oneCell)
	{
		for (Int pass = 0; pass < 2; ++pass)
			for (Int dx = -1; dx <= 1; ++dx)
				for (Int dy = -1; dy <= 1; ++dy)
				{
					const Int x = cell.x + dx * step, y = cell.y + dy * step;
					if (none(x, y, pass == 1))
					{
						place(x, y);
						return;
					}
				}
	}
	place(cell.x, cell.y);
}

/**
 * OpenCNC (Red Alert 3, rules 4; IDA round 23 23.2.1-23.2.3, E1: sh23.c 6A6E40 (422), 69FCF0 (1382); 6DD350 -> 68C030: E2)
 * the original's "the footprint fits" for a goal: 6A6E40 walks the footprint's cells through 69FCF0 (its count n is always
 * 0: the context's +8 byte is 0, so 6ACF10's and 6B1A30's "n == 0" test nothing). A cell does not fit when it is off the
 * map, a cliff (type 2), impassable (5 / 6), or a structure's (4) that is not the ignored obstacle; else the goal claims on
 * it decide (69FCF0 reads only the claim list 0, the goal claims: a standing unit claims its own cells, 755F70 -> 6B3100 ->
 * 6B1B40), other than obj's own and the ignored obstacle's:
 *  - an ally's (6FB8D0 == 2): no (69FCF0's template +216 0x400 rule, KindOf bit 202, not mapped);
 *  - an enemy's or a neutral's: no only when all three hold: it stands at its own goal (6DD350 -> 68C030, its goal cell is
 *    its position cell; ours: the cell UNIT_PRESENT_FIXED, its goal and position claims both on it), obj cannot crush it
 *    (75CE20 with 2: RA3Push::crushes, the crush levels with ExtraCrushLevels: a tank buster idle in its hole, USER_6, is
 *    30), and not obj PATH_THROUGH_INFANTRY while it is INFANTRY.
 * No status is tested (NO_COLLISIONS 4, IMMOBILE 51, IN_SPIDER_HOLE 222: none in the original's pathfinder, round 23's
 * bit_readers.tsv). Kept from checkDestination: an aircraft that adjusts its goal tests the aircraft goals alone; a squad and
 * its members share their places (1.3.2). Not mapped: 69FCF0's gate (+0x14, Cell_gateCode), the cell bit 0x40000 with
 * 6DD470, the units not looked at (6A6E40's a8: AI+1084), the count mode. Differs from checkDestination in the cliff, in
 * the neutral claimant, in PATH_THROUGH_INFANTRY and in the crush test (75CE20 for Generals' canCrushOrSquish).
 * (Round 27 D 27.5.6, E1 + E2) 6DD350's record is the object's +0x10C (its goal cell), made in the Object constructor
 * (7C1C90 7C236E-7C2391, 68BF90) only when the template is not KindOf IMMOBILE (+0xC0 bit 4) and the body (+0x33C, filed
 * there by 79D530) answers true at its vt+0xB8 (its name not known): an IMMOBILE thing, or one whose body says no, has no
 * record and so no goal cell (755BD0 begins with the same "IMMOBILE -> false"). Ours reads the cell's flags.
 * (E257 12-14, the 51st round, comment only: R51-24 = R51A-23, r51_result_A-cont 5-2, E2 machine code / E1) the three readings above are the
 * original's: 6DD350 = the other's pathfinding record (+0x10C) has its goal cell as its current cell (one on the move does not stop us),
 * 75CE20(., ., 2) = we can crush it (75CD30, then 6FB8D0 / its +0x26C bit 5 with VEHICLE), 687D10 = a structure cell of the ignored
 * obstacle (the building it goes into). Still ours (E244-D5 / D6): the ally rule (69FE2C: a HEAVY_MELEE_HITTER, KindOf 202, is stopped by
 * the same kind only), 696FC0's surface layer (its locomotor's surfaces by the cell type), Red Alert 3's 20-unit cells and footprint
 */
Bool Pathfinder::ra3GoalFits(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell)
{
	const Int numCellsAbove = iRadius + (centerInCell ? 1 : 0);
	Bool checkForAircraft = false;
	ObjectID ignoreId = INVALID_ID;
	ObjectID objID = INVALID_ID;
	if (obj && obj->getAIUpdateInterface()) {
		ignoreId = obj->getAIUpdateInterface()->getIgnoredObstacleID();
		checkForAircraft = obj->getAI()->isAircraftThatAdjustsDestination();
		objID = obj->getID();
	}
	const Bool rauPtevOn = !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD")[0] == '1');
	const Bool pathThroughInfantry = obj != nullptr && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY);
	const Bool pathThroughEnemyVehicles = rauPtevOn && obj != nullptr && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES);
	for (Int i = cellX - iRadius; i < cellX + numCellsAbove; i++) {
		for (Int j = cellY - iRadius; j < cellY + numCellsAbove; j++) {
			PathfindCell *cell = getCell(layer, i, j);
			if (!cell) {
				return false;
			}
			if (checkForAircraft) {
				if (!cell->isAircraftGoal() || cell->getGoalAircraft() == objID) {
					continue;
				}
				return false;
			}
			if (cell->getType() == PathfindCell::CELL_OBSTACLE) {
				if (cell->isObstaclePresent(ignoreId)) {
					continue;
				}
				return false;
			}
			if (cell->getType() == PathfindCell::CELL_CLIFF || IS_IMPASSABLE(cell->getType())) {
				return false;	// (69FCF0: types 2, 5, 6)
			}
			if (cell->getFlags() == PathfindCell::NO_UNITS) {
				continue;
			}
			const ObjectID goalUnitID = cell->getGoalUnit();
			if (goalUnitID == objID || goalUnitID == ignoreId || goalUnitID == INVALID_ID) {
				continue;
			}
			if (!obj) {
				return false;
			}
			Object *unit = TheGameLogic->findObjectByID(goalUnitID);
			if (!unit) {
				continue;
			}
			if (sameSquad(obj, unit)) {
				continue;
			}
			if (obj->getRelationship(unit) == ALLIES) {
				return false;	// (an ally's goal claim)
			}
			if (cell->getFlags() != PathfindCell::UNIT_PRESENT_FIXED) {
				continue;	// (6DD350: it does not stand at its goal)
			}
			if (RA3Push::crushes(obj, unit, TRUE)) {
				continue;	// (75CE20 with 2)
			}
			if (pathThroughInfantry && unit->isKindOf(KINDOF_INFANTRY)) {
				continue;
			}
			if (pathThroughEnemyVehicles && unit->isKindOf(KINDOF_VEHICLE) && obj->getRelationship(unit) == ENEMIES) {
				continue;
			}
			return false;
		}
	}
	return true;
}

/** OpenCNC (rules 4; IDA round 21 B, round 23) the start cell of the original's goal adjust (6ACF10 / 690F20: Point_scale
	with Count_halfOdd's parity) as adjustGoalRA3 takes it: on the original's grid of 20 for a Red Alert 3 width (an odd
	count of its cells: the middle of one; even: a corner), else Generals' snap on ours */
static ICoord2D ra3GoalStartCell(Pathfinder *pf, const Coord3D &dest, Int w, Bool ra3Grid, Bool center)
{
	ICoord2D cell;
	if (ra3Grid)
	{
		const Real g = 2.0f * PATHFIND_CELL_SIZE_F;
		const Bool odd = ((w / 2) & 1) != 0;
		const Real gx = odd ? (Real)floor(dest.x / g) * g + 0.5f * g : (Real)floor(dest.x / g + 0.5f) * g;
		const Real gy = odd ? (Real)floor(dest.y / g) * g + 0.5f * g : (Real)floor(dest.y / g + 0.5f) * g;
		cell.x = REAL_TO_INT_FLOOR(gx / PATHFIND_CELL_SIZE_F + 0.5f);
		cell.y = REAL_TO_INT_FLOOR(gy / PATHFIND_CELL_SIZE_F + 0.5f);
	}
	else
	{
		Coord3D cellDest = dest;
		if (!center)
		{
			cellDest.x += PATHFIND_CELL_SIZE_F/2;
			cellDest.y += PATHFIND_CELL_SIZE_F/2;
		}
		pf->worldToCell(&cellDest, &cell);
	}
	return cell;
}

/**
 * OpenCNC (Red Alert 3, rules 4; IDA round 23 23.2.1 / 23.2.4, E1: sh23.c 6ACF10 (4-215)) 6ACF10 as round 23 reads it: the
 * goal adjust of a move's start (83's enter 820DB0 -> 6114D0 -> 6ACF10, sh23.c 4929: ours 85's enter and requestPath) and
 * 817C90's after 690F20 found nothing (ours AIInternalMoveToState::onEnter):
 * 1. the point to its cell's point for the footprint (the original's grid of 20 for a Red Alert 3 width: ra3GoalStartCell);
 * 2. kept if the footprint fits there (6A6E40: ra3GoalFits; its count n is always 0, so nothing else is asked);
 * 3. else the first of the 3 x 3 cells round it that fits, x outer (x-1..x+1), y inner;
 * 4. else, for a one-cell unit (Count_halfOdd's half 0), the first of the 3 x 3 whose goal claims (the cell's claim list 0)
 *    are none or its own, then the first whose Grid_Accessor(cell, id) is 0 (not known; ours: no other unit present);
 * 5. else the point of 1 (it never fails).
 * D-4 (adjustGoalRA3) differs in 2-3 (another unit's goal claim refused as well: round 21's reading of n) and in 4's order.
 */
void Pathfinder::adjustGoalRA3v23(Object *obj, Coord3D *dest)
{
	if (obj == nullptr || dest == nullptr)
		return;
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	const Int w = ra3PathfindWidthCells(obj);
	const Bool ra3Grid = w != 0 && !center;
	const Int step = ra3Grid ? 2 : 1;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	const ICoord2D cell = ra3GoalStartCell(this, *dest, w, ra3Grid, center);
	const ObjectID me = obj->getID();
	// (the user's option (a), 2026-11-07) only an occupied goal is adjusted: when the footprint fits at the asked point's
	// own cell (ours, the 10-grid), the goal stays exactly where it was asked. The original's goals sit on its 20-grid,
	// but ours claim, push and crush on the 10-grid: snapping a free goal moved the encounters (t12_head, t12_merge,
	// voices); an occupied one goes to the 20-grid as round 23 reads 6ACF10 (spiderhole, test16-1)
	// (e4_grid20, IDA round 27 B 8.1: 6ACF10 has no such test) GGC_RA3_GOAL_SNAP_ALWAYS_OLD=1: option (a), as before
	if ((GGC_LOGIC_ENV("GGC_RA3_GOAL_SNAP_ALWAYS_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_SNAP_ALWAYS_OLD")[0] == '1') || !ra3Rules4Game())
	{
		const ICoord2D own = ra3GoalStartCell(this, *dest, w, FALSE, center);
		if (ra3GoalFits(obj, own.x, own.y, layer, iRadius, center))
			return;
	}
	const Int above = iRadius + (center ? 1 : 0);
	// the footprint's cells: none holds another unit's goal claim (claims), none another unit (units)
	auto none = [&](Int x, Int y, Bool claims) -> Bool {
		for (Int i = x - iRadius; i < x + above; ++i)
			for (Int j = y - iRadius; j < y + above; ++j)
			{
				PathfindCell *c = getCell(layer, i, j);
				if (c == nullptr)
					return FALSE;
				const ObjectID id = claims ? c->getGoalUnit() : c->getPosUnit();
				if (id != INVALID_ID && id != me)
					return FALSE;
			}
		return TRUE;
	};
	auto place = [&](Int x, Int y) {
		PathfindCell *c = getCell(layer, x, y);
		adjustCoordToCell(x, y, center, *dest, c ? c->getLayer() : layer);
	};
	if (ra3GoalFits(obj, cell.x, cell.y, layer, iRadius, center))
	{
		place(cell.x, cell.y);
		return;
	}
	for (Int dx = -1; dx <= 1; ++dx)
		for (Int dy = -1; dy <= 1; ++dy)
		{
			const Int x = cell.x + dx * step, y = cell.y + dy * step;
			if (ra3GoalFits(obj, x, y, layer, iRadius, center))
			{
				place(x, y);
				return;
			}
		}
	const Bool oneCell = ra3Grid ? w == 2 : iRadius == 0;
	if (oneCell)
	{
		for (Int pass = 0; pass < 2; ++pass)
			for (Int dx = -1; dx <= 1; ++dx)
				for (Int dy = -1; dy <= 1; ++dy)
				{
					const Int x = cell.x + dx * step, y = cell.y + dy * step;
					if (none(x, y, pass == 0))
					{
						place(x, y);
						return;
					}
				}
	}
	place(cell.x, cell.y);
}

/**
 * OpenCNC (Red Alert 3, rules 4; IDA round 23 23.2.4, E1: pq23.c 690F20 (11434); 68D810: round 22 f3e22.c 2950; 68A130's
 * spiral and 6B1A30: capstone on the original's code, E2; 6B0180: sh23.c 7818, E1) 690F20, the goal adjust of the original's
 * AIInternalMoveToState enter (817C90: AI_moveTo, AI_moveAside, AI_tighten, AI_panic... ; ours AIInternalMoveToState::onEnter,
 * so also AIMoveOutOfTheWayState's give-way), before 6ACF10:
 * - the start cell as 6ACF10's (ra3GoalStartCell); the goal's height (its layer's) and layer;
 * - 68D810: the start cell, then 68A130's square spiral (+x, +y, -x, -y; laps of four runs of s, s, s+1, s+1 cells,
 *   s = 1, 3, 5, ...; one of the original's cells a step: 2 of ours for a Red Alert 3 width). PathfindSettings'
 *   MaxCellsAdjustToNearestValidCell (CE3E2C +40: 400, our MAX_ADJUSTMENT_CELL_COUNT) less 4s + 2 before each lap, laps while
 *   some is left: 10 laps, 420 cells. Once a cell passes, the rest of its lap is still walked and a later cell passes only
 *   nearer (dx^2 + dy^2 smaller, in cells); the lap's best is taken at its end;
 * - a cell passes (6B1A30 -> 6B0180; its quick-path rule is Generals' checkForAdjust's): it is on the map; not a cliff (type
 *   2) for a ground unit; inside the logical map for a human player (6B0180's a3: the player not a computer); the footprint
 *   fits (6A6E40: ra3GoalFits; its count n being 0, 6B1A30's fewest-units fallback, +0x20 / +0x28, is never used); an
 *   aircraft then passes; else its point not over 100 above or below the goal's height (when that is above 0), and a quick
 *   path from the object to it, or, when there is none to the goal, from the goal to it (6AF940: clientSafeQuickDoesPathExist);
 * - found: the goal is that cell's point (Point_times20), TRUE; none: the goal as it was, FALSE (then 6ACF10).
 * Not mapped: AI+1084 (6A6E40's a8, the units not looked at: taken as 0), the height for template +212 0x200000
 * (Sample_below15), 6B0180's layer test of each footprint cell (our cells are the layer's own). Generals' adjustDestination
 * differs: the first cell that passes (no lap), checkDestination's test, the exact point kept for a human's single unit.
 */
static Int ra3UnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut );	// (below)
// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 B 8.1: 690F20 / 68D810 / 68A130, fits = 6B0180 + 6A6E40 + 69FCF0) the
// goal snapped on Red Alert 3's 20-unit cells, always: the start cell (odd N truncated, even rounded) when it fits, else
// the square spiral (a3 +x, a3 +y, a3 + 1 -x, a3 + 1 -y; a3 += 2; budget 400 - (2 + 4 a3) a ring), the nearest of a ring
// (the first on a tie); the point (20 X + 10 odd, 20 X + 1 even). FALSE: adjustGoalRA3v23 (6ACF10).
// STAND-INs: the goal claims are our cells' goal units in the box's cells of ours (2 x 2 each); the 0x400 exception not
// mapped; "another's structure" = a type 4 cell not owned by the object the unit ignores; the logical edge on our cells
// OpenCNC (rules 4, SG2 11-22, E30; IDA r35 goal35.c 693A00, r27 gs27.c 6DDAC0 / 6FC5D0, E1; claude_docs/r37_result_A.md 2.4)
// 693A00's height for the pick (GGC_RA3_PICK_ASKEDZ_OLD): 6DDAC0 (the current locomotor goes on water: its Red Alert 3
// surfaces & 0x82) or 6FC5D0 (SUBMERGED, status 192): 85A780 at the point, the water's level where the point is under water,
// else 0 (no height window; STAND-IN: our water by its polygons, the original's one level, R37-10); else the asked point's
// own z (the formation's slot: the click's, 832C20). 6DDAC0's second half (R38A R38-01, E1 + E2): the locomotor's
// PreferredHeight (+0x44) + (+0x54, taken 0) > -19 (the Akula -40, the Yari -25, the Sea-wing -35 do not go "on" water)
static Real ra3PickHeight( const Object *obj, const Coord3D &pt )
{
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *cur = ra3Ai != nullptr ? ra3Ai->getRA3CurLocomotor() : nullptr;
	const Bool onWaterSurf = cur != nullptr && cur->getLocomotorTemplate() != nullptr && (cur->getLocomotorTemplate()->getRA3Surfaces() & 0x82u) != 0;
	Bool water = onWaterSurf && cur->getPreferredHeight() > -19.0f;
	static const Int submerged = RA3WeaponStatuses::statusIndex( "SUBMERGED" );
	static const Int surfaced = RA3WeaponStatuses::statusIndex( "SURFACED" );
	if (!water && obj != nullptr && submerged >= 0 && RA3WeaponStatuses::isOn( obj, submerged ))
		water = TRUE;
	const Bool subMoveOld = (GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_MOVE_OLD")[0] == '1') ||
		(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1');
	if (!water && !subMoveOld && onWaterSurf && obj != nullptr && surfaced >= 0 && RA3WeaponStatuses::isOn( obj, surfaced ))
		water = TRUE;
	if (!water)
		return pt.z;
	Real w = 0.0f;
	return TheTerrainLogic->isUnderwater( pt.x, pt.y, &w ) ? w : 0.0f;
}

Bool Pathfinder::ra3G20AdjustGoal(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick)
{
	const Int n = ra3FootprintN(obj);
	const Bool odd = (n & 1) != 0;
	const Int h = n / 2;
	const Real o = odd ? 0.5f : 0.05f;
	const Int sX = odd ? (Int)(dest->x * 0.05f) : (Int)(dest->x * 0.05f + 0.5f);
	const Int sY = odd ? (Int)(dest->y * 0.05f) : (Int)(dest->y * 0.05f + 0.5f);
	Bool isHuman = true;
	if (obj->getControllingPlayer() && obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER)
		isHuman = false;
	const Coord3D goal = *dest;
	// (e6_r30, the bridges' layers: STAND-IN, above adjustGoalNearestRA3) the goal's layer by 85F8C0; its cells, heights and units
	// on it
	const Int gL = ra3LayersActive() ? ra3PointLayer(goal) : 1;
	Bridge *gBridge = gL >= 2 ? ra3BridgeOfLayer(gL) : nullptr;
	auto layerZ = [&](Real x, Real y) -> Real
	{
		if (gBridge != nullptr)
		{
			Coord3D q;
			q.set(x, y, 0.0f);
			return gBridge->getBridgeHeight(&q, nullptr);
		}
		return TheTerrainLogic->getLayerHeight(x, y, LAYER_GROUND);
	};
	// (SG2, PICK_ASKEDZ) pick's height 693A00's (ra3PickHeight: the asked point's z, a unit on water the water's level or 0);
	// GGC_RA3_PICK_ASKEDZ_OLD=1, not pick, not rules 4: the goal's layer's height, as before (690F20's)
	const Bool askedZ = pick && !ra3PickPointOld() && ra3Rules4Game() && !ra3PickAskedZOld();
	const Real goalZ = askedZ ? ra3PickHeight(obj, goal) : layerZ(goal.x, goal.y);
	AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const RA3AIUpdateInterface *ra3Ai0 = RA3AIUpdateInterface::fromAI(ai);
	const Bool ignoreUnits = ra3Ai0 != nullptr && ra3Ai0->getRA3PushState().yieldRefused;
	Coord3D crit = goal;
	// (e6_r30, STAND-IN: 6AF940's body not read; the zones' level 1 is what joins a bridge's ends, r30 A B7.1) a point on a
	// bridge's layer, either end: the two points' 20-unit cells (on their 85F8C0 layers) in one level-1 zone (ZONE on); else
	// our 10-unit cells' quick test, as before (whose zones do not take Red Alert 3's bridges' layers: every test onto a deck
	// failed, Snow Plow's bridge 1)
	const Bool zone1 = gL >= 2 && m_ra3ZoneBuilt && ra3Rules4Game() && !ra3ZoneOld();
	const UnsignedInt zsurf = ra3SurfMask(obj);	// (e7_surf)
	const Bool surfGateOld = ra3GoalSurfGateOld();	// (SG2: 69FCF0's 696FC0 on the box, below)
	const Int zcls = zsurf != 0 ? ra3ZoneClassMask(zsurf) : ra3ZoneClass(locomotorSet.getValidSurfaces());
	auto quickOld = [&](const Coord3D &a, const Coord3D &b) -> Bool
	{
		if (zone1)
		{
			const Int la = ra3PointLayer(a), lb = ra3PointLayer(b);
			if (la >= 2 || lb >= 2)
			{
				const RA3Cell *ca = ra3CellL(la, (Int)(a.x * 0.05f), (Int)(a.y * 0.05f));
				const RA3Cell *cb = ra3CellL(lb, (Int)(b.x * 0.05f), (Int)(b.y * 0.05f));
				if (ca == nullptr || cb == nullptr || ca->layer != la || cb->layer != lb)
					return FALSE;
				return ra3ZoneRoot(1, zcls, ca->zone) == ra3ZoneRoot(1, zcls, cb->zone);
			}
		}
		return clientSafeQuickDoesPathExist(locomotorSet, &a, &b);
	};
	// (c50, ADJUST_REACH; IDA round 31 A fix: 690F20's cell test 6B1A30 -> 6B0180, r27 gs27.c 3817-3936; the coordinator 11-15)
	// the reach tests are 6AF940 (6AF3A0 + 68B050: ra3PointFindChain, ra3FindChainReached; a4 0: the object's own locomotors; no
	// 68CC50 clip), on Red Alert 3's level-1 zones, a bridge's layer by 85F8C0 in them. GGC_RA3_ADJUST_REACH_OLD=1, or not
	// rules 4: as before (our zones' quick path; a point on a bridge's layer by the level-1 zones of its cell)
	const Bool reachNew = !ra3AdjustReachOld() && ra3Rules4Game();
	auto quick = [&](const Coord3D &a, const Coord3D &b, ObjectID ign) -> Bool
	{
		if (reachNew)
			return ra3FindChainReached(ra3PointFindChain(obj, a, b, nullptr, ign), obj);
		return quickOld(a, b);
	};
	// (c50, PICK_POINT; IDA round 31 A fix: Goal_pickPoint 6114D0 -> 6D9BC0 (AI+0x508's predicate C1ED94) -> 693A00 -> 68A690 /
	// 68DC60 -> C1ED94[1] 6B1580, r27 gs27.c 5353-5660, w27.c 19707-19860) pick (83's goal: requestPath and 85's enter, ours)
	// takes 6B1580, which differs from 6B0180 (690F20, AIInternalMoveToState's enter) in two things: the height window 60 (6B0180:
	// 100), and 6F0360(AI) (AI+384, else +388: ours the ignored obstacle, as the gate's and the box's here; STAND-IN) as the
	// ignore of the object->cell and goal->cell tests (object->goal: 0). The rest is the same: 68DC60 walks 68D810's laps (budget
	// [CE3E2C]+0x10, MaxCellsAdjustDestination: 400, as +0x28's), 693A00's start cell is ours, 6A6E40 takes a8 0 (ours always).
	// Not mapped (round 32): 693A00's height (Sample_below15 for a unit on the water, else the asked point's z; ours the layer's,
	// as 690F20's), 68A690's fewest-units cell (6A6E40's count: the record's +28 / +32 / +36; ours counts none).
	// GGC_RA3_PICK_POINT_OLD=1, or not rules 4: 6B0180's test, as before
	const Bool pickNew = pick && !ra3PickPointOld() && ra3Rules4Game();
	const Real heightWindow = pickNew ? 60.0f : 100.0f;
	const ObjectID pickIgnore = pickNew ? ignore : INVALID_ID;
	const Bool glog = RA3Push::logs(obj);
	Int gtests = 0;
	if (glog)
		fprintf(stderr, "[g20goal] f%u %u: asked %.2f %.2f (z %.1f, layer %d) -> start cell %d %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			goal.x, goal.y, goal.z, gL, sX, sY);
	auto why = [&](Int X, Int Y, const char *r) -> Bool {
		if (glog && gtests++ < 12)
			fprintf(stderr, "[g20goal] f%u %u: cell %d %d: %s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), X, Y, r);
		return r[0] == 'o';
	};
	auto pointOf = [&](Int X, Int Y, Coord3D &p) {
		p.x = ((Real)X + o) * 20.0f;
		p.y = ((Real)Y + o) * 20.0f;
		p.z = layerZ(p.x, p.y);
	};
	auto fits = [&](Int X, Int Y, Coord3D &p) -> Bool {
		const RA3Cell *c = ra3CellL(gL, X, Y);
		if (c == nullptr || c->type == 2)
			return why(X, Y, "the cell: off or a cliff");
		if (c->layer != gL)
			return why(X, Y, "the cell: not on the goal's layer");
		if (isHuman && (2 * X < m_logicalExtent.lo.x || 2 * Y < m_logicalExtent.lo.y || 2 * X + 1 > m_logicalExtent.hi.x || 2 * Y + 1 > m_logicalExtent.hi.y))
			return why(X, Y, "the logical edge");
		for (Int i = X - h; i <= X + h - 1 + (odd ? 1 : 0); ++i)
			for (Int j = Y - h; j <= Y + h - 1 + (odd ? 1 : 0); ++j)
			{
				const RA3Cell *b = ra3CellL(gL, i, j);
				const PathfindLayerEnum bl = b != nullptr && b->layer >= 2 ? (PathfindLayerEnum)b->layer : LAYER_GROUND;
				if (b == nullptr || b->type == 2 || b->type == 5 || b->type == 6)
				{
					if (glog)	// (a log only, e4_bridge) which box cell, its type and flags
						fprintf(stderr, "[g20goal]   box cell %d %d: %s type %d flags %x\n", i, j, b == nullptr ? "off" : "on",
							b != nullptr ? (int)b->type : -1, b != nullptr ? (unsigned)b->flags : 0u);
					return why(X, Y, "a box cell: off / cliff / 5 / 6");
				}
				if (b->type == 4 && (b->owner == INVALID_ID || b->owner != ignore))
					return why(X, Y, "a box cell: another's structure");
				// OpenCNC (rules 4, SG2 11-22, E30; IDA r27 gs27.c 6A6E40 / 69FCF0 / 696FC0, E1; r37_result_A.md 2.2) each box cell
				// through 696FC0 first: CB122C[type] & the locomotor set's surfaces (AI+508 +20, their union: ra3SurfMask) == 0 -> 5,
				// refused (t21r5 step 5: 8 / 8 clicks by the water moved a cell inland, E3). GGC_RA3_GOAL_SURFGATE_OLD=1: not
				if (zsurf != 0 && !surfGateOld && ra3G20GateC(b, ignore, locomotorSet.getValidSurfaces(), zsurf) != 0)
					return why(X, Y, "a box cell: not for its surfaces (696FC0)");
				if (ignoreUnits)
					continue;
				for (Int l = 2 * j; l <= 2 * j + 1; ++l)
					for (Int k = 2 * i; k <= 2 * i + 1; ++k)
					{
						PathfindCell *pc = getCell(bl, k, l);
						const ObjectID g = pc != nullptr ? pc->getGoalUnit() : INVALID_ID;
						if (g == INVALID_ID || g == obj->getID())
							continue;
						Object *u = TheGameLogic->findObjectByID(g);
						if (u == nullptr)
							continue;
						if (obj->getRelationship(u) == ALLIES)
							return why(X, Y, "a friend's goal claim");
						if (RA3Push::standsAtGoal(u) && !obj->canCrushOrSquish(u, TEST_CRUSH_ONLY))
							return why(X, Y, "a standing enemy's goal claim");
					}
				// a unit standing in the cell claims it (r26 B 8.2 / B 8.5: 755F70 / 6FB400): ours drops an idle unit's goal claim,
				// so a standing unit registered there by its position counts (STAND-IN); GGC_RA3_GOAL_STANDCLAIM_OLD=1: not
				if (!(GGC_LOGIC_ENV("GGC_RA3_GOAL_STANDCLAIM_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_STANDCLAIM_OLD")[0] == '1'))
				{
					ObjectID ids[16];
					const Int nu = ra3UnitsInCell(this, i, j, bl, ids, 16);
					for (Int k = 0; k < nu; ++k)
					{
						Object *u = ids[k] != obj->getID() ? TheGameLogic->findObjectByID(ids[k]) : nullptr;
						if (u == nullptr || u->isEffectivelyDead() || RA3Push::stillMoving(u))
							continue;
						if (obj->getRelationship(u) == ALLIES)
							return why(X, Y, "a standing friend in the box");
						if (!obj->canCrushOrSquish(u, TEST_CRUSH_ONLY))
							return why(X, Y, "a standing enemy in the box");
					}
				}
			}
		pointOf(X, Y, p);
		// (SG2, PICK_ASKEDZ) the candidate's point as Point_times20: a ground cell of type 1 / 7 under water at the water's surface
		// (6B1580 tests that z against 693A00's height; the goal takes it too)
		if (askedZ && gBridge == nullptr)
		{
			const RA3Cell *wc = ra3Cell(X, Y);
			Real wz = 0.0f;
			if (wc != nullptr && (wc->type == 1 || wc->type == 7) && TheTerrainLogic->isUnderwater(p.x, p.y, &wz) && wz > p.z)
				p.z = wz;
		}
		const Real dz = p.z - goalZ;
		if (goalZ > 0.0f && (dz > heightWindow || dz < -heightWindow))
			return why(X, Y, "the height");
		const Bool C = quick(*obj->getPosition(), p, pickIgnore);
		const Bool A = quick(*obj->getPosition(), crit, INVALID_ID);
		const Bool B = quick(crit, p, pickIgnore);
		if ((A || !B) && !C)
			return why(X, Y, A ? "no quick path (A)" : "no quick path (B)");
		crit = p;
		return why(X, Y, "ok");
	};
	Coord3D p;
	if (fits(sX, sY, p))
	{
		*dest = p;
		return TRUE;
	}
	// (693A00: MaxCellsAdjustDestination; 690F20: MaxCellsAdjustToNearestValidCell)
	Int budget = pickNew ? SagePathfindSettings::get().m_maxCellsAdjustDestination : SagePathfindSettings::get().m_maxCellsAdjustToNearestValidCell, a3 = 1, dx = 0, dy = 0;
	static const Int dirX[4] = { 1, 0, -1, 0 };
	static const Int dirY[4] = { 0, 1, 0, -1 };
	for (;;)
	{
		budget -= 2 + 4 * a3;
		Int best = 0;
		Coord3D bp = goal;
		for (Int run = 0; run < 4; ++run)
		{
			const Int len = run < 2 ? a3 : a3 + 1;
			for (Int k = 0; k < len; ++k)
			{
				dx += dirX[run];
				dy += dirY[run];
				const Int d2 = dx * dx + dy * dy;
				if ((best == 0 || d2 < best) && fits(sX + dx, sY + dy, p))
				{
					best = d2;
					bp = p;
				}
			}
		}
		if (best != 0)
		{
			*dest = bp;
			return TRUE;
		}
		a3 += 2;
		if (budget <= 0)
		{
			PerfStats::count(PerfStats::CNT_SNAP_EXHAUSTED);	// (c51, reads only)
			return FALSE;
		}
	}
}

Bool Pathfinder::adjustGoalNearestRA3(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick)
{
	if (obj == nullptr || dest == nullptr)
		return FALSE;
	PerfStats::SubScope snapScope(PerfStats::SUB_GOALSNAP);	// (c51, reads only)
	PerfStats::count(PerfStats::CNT_SNAP_CALLS);
	// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 B 8.1): a unit the 20-unit search serves snaps on Red Alert 3's cells
	// (GGC_RA3_GOAL_GRID20_OLD=1: on our cells below, as before)
	// (e6_r30) with the bridges' layers (r30 A B6 9: the requests on and over the bridges take the 20-unit search) its goal snap
	// too, a unit on a bridge or a goal on one (ra3G20AdjustGoal on the goal's layer)
	if (ra3Grid20On(obj, locomotorSet.getValidSurfaces(), m_ra3LayersBuilt)
		&& (TheTerrainLogic->getLayerForDestination(dest) == LAYER_GROUND || m_ra3LayersBuilt)
		&& !(GGC_LOGIC_ENV("GGC_RA3_GOAL_GRID20_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_GRID20_OLD")[0] == '1'))
		return ra3G20AdjustGoal(obj, locomotorSet, dest, pick);
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	const Int w = ra3PathfindWidthCells(obj);
	const Bool ra3Grid = w != 0 && !center;
	const Int step = ra3Grid ? 2 : 1;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	const ICoord2D start = ra3GoalStartCell(this, *dest, w, ra3Grid, center);
	const Bool isAircraft = obj->isKindOf(KINDOF_AIRCRAFT);
	Bool isHuman = true;
	if (obj->getControllingPlayer() && obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER)
		isHuman = false;
	const Coord3D goal = *dest;
	// (SG2, PICK_ASKEDZ; see ra3G20AdjustGoal) pick's height 693A00's; GGC_RA3_PICK_ASKEDZ_OLD=1: the layer's height, as before
	const Bool askedZ = pick && !ra3PickPointOld() && ra3Rules4Game() && !ra3PickAskedZOld();
	const Real goalZ = askedZ ? ra3PickHeight(obj, goal) : TheTerrainLogic->getLayerHeight(goal.x, goal.y, layer);
	// (c50, ADJUST_REACH / PICK_POINT: see ra3G20AdjustGoal) the stand-in on our cells (in a rules-4 game: the units without
	// the ground, ships) with the same tests: 6AF940 for the reach (GGC_RA3_ADJUST_REACH_OLD=1: our quick path), and for pick
	// 6B1580's window 60 and ignore (GGC_RA3_PICK_POINT_OLD=1: 6B0180's)
	const Bool reachNew = !ra3AdjustReachOld() && ra3Rules4Game();
	const Bool pickNew = pick && !ra3PickPointOld() && ra3Rules4Game();
	const Real heightWindow = pickNew ? 60.0f : 100.0f;
	const ObjectID pickIgnore = pickNew && obj->getAI() != nullptr ? obj->getAI()->getIgnoredObstacleID() : INVALID_ID;
	auto reach10 = [&](const Coord3D &a, const Coord3D &b, ObjectID ign) -> Bool
	{
		if (reachNew)
			return ra3FindChainReached(ra3PointFindChain(obj, a, b, nullptr, ign), obj);
		return clientSafeQuickDoesPathExist(locomotorSet, &a, &b);
	};
	const Bool pathToGoal = isAircraft || reach10(*obj->getPosition(), goal, INVALID_ID);
	// OpenCNC (rules 4, SG2 11-22, E30; 69FCF0's 696FC0, E1: see ra3G20AdjustGoal) the stand-in's footprint on the 20-unit
	// cells under it for the unit's surfaces (a ship's goal on the land: pt1 3350, t21r5 step 3); GGC_RA3_GOAL_SURFGATE_OLD=1: not
	const UnsignedInt gateSurf = ra3SurfMask(obj);
	const Bool gate10 = gateSurf != 0 && !ra3GoalSurfGateOld() && !m_ra3Cells.empty();
	const ObjectID gateIgnore = obj->getAI() != nullptr ? obj->getAI()->getIgnoredObstacleID() : INVALID_ID;
	auto passes = [&](Int x, Int y, Coord3D &out) -> Bool {
		PathfindCell *c = getCell(layer, x, y);
		if (c == nullptr)
			return FALSE;
		if (!isAircraft && c->getType() == PathfindCell::CELL_CLIFF)
			return FALSE;
		if (isHuman && (x < m_logicalExtent.lo.x || y < m_logicalExtent.lo.y || x > m_logicalExtent.hi.x || y > m_logicalExtent.hi.y))
			return FALSE;
		if (!ra3GoalFits(obj, x, y, layer, iRadius, center))
			return FALSE;
		// (SG2) the 20-unit cell under each of the footprint's cells, for the unit's surfaces (not an aircraft's; the ground's
		// layer only); GGC_RA3_GOAL_SURFGATE_OLD=1: not, as before
		if (gate10 && !isAircraft && layer == LAYER_GROUND)
			for (Int i = x - iRadius; i < x + iRadius + (center ? 1 : 0); ++i)
				for (Int j = y - iRadius; j < y + iRadius + (center ? 1 : 0); ++j)
					if (i < 0 || j < 0
						|| ra3G20GateC(ra3Cell(i / 2, j / 2), gateIgnore, locomotorSet.getValidSurfaces(), gateSurf) != 0)
						return FALSE;
		adjustCoordToCell(x, y, center, out, c->getLayer());
		if (isAircraft)
			return TRUE;
		// (SG2, PICK_ASKEDZ) the point at the water's surface where the 20-unit cell under it is of type 1 / 7 and under water
		// (Point_times20's: 6B1580's candidate; the goal takes it too)
		if (askedZ && layer == LAYER_GROUND && x >= 0 && y >= 0)
		{
			const RA3Cell *wc = ra3Cell(x / 2, y / 2);
			Real wz = 0.0f;
			if (wc != nullptr && (wc->type == 1 || wc->type == 7) && TheTerrainLogic->isUnderwater(out.x, out.y, &wz) && wz > out.z)
				out.z = wz;
		}
		const Real dz = out.z - goalZ;
		if (goalZ > 0.0f && (dz > heightWindow || dz < -heightWindow))
			return FALSE;
		if (reach10(*obj->getPosition(), out, pickIgnore))
			return TRUE;
		return !pathToGoal && reach10(goal, out, pickIgnore);
	};
	Coord3D p;
	// (the user's option (a), 2026-11-07) only an occupied goal is adjusted: when the asked point's own cell (ours, the
	// 10-grid) passes, the goal stays exactly where it was asked (see adjustGoalRA3v23)
	// (e4_grid20, B 8.1: always snapped) GGC_RA3_GOAL_SNAP_ALWAYS_OLD=1: option (a), as before
	if ((GGC_LOGIC_ENV("GGC_RA3_GOAL_SNAP_ALWAYS_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_SNAP_ALWAYS_OLD")[0] == '1') || !ra3Rules4Game())
	{
		const ICoord2D own = ra3GoalStartCell(this, goal, w, FALSE, center);
		if (passes(own.x, own.y, p))
			return TRUE;
	}
	if (passes(start.x, start.y, p))
	{
		*dest = p;
		return TRUE;
	}
	static const Int dirX[4] = { 1, 0, -1, 0 };
	static const Int dirY[4] = { 0, 1, 0, -1 };
	// (naval / aiwalls triage, 2026-11-07) a Red Alert 3 width walked on our 10-wide cells (a centred footprint: step 1)
	// takes the original's area, 4 times the cells (its 400 are 20 wide; as RA3_PATH_CELL_CAP); before, half its radius:
	// the Naginata's goal on land (naval) found no water 115 away. GGC_RA3_GOAL_NEAREST_AREA_OLD=1: 400 cells, as before
	const Bool areaOld = GGC_LOGIC_ENV("GGC_RA3_GOAL_NEAREST_AREA_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_NEAREST_AREA_OLD")[0] == '1';
	Int remaining = SagePathfindSettings::get().m_maxCellsAdjustToNearestValidCell * ((step == 1 && w != 0 && !areaOld) ? 4 : 1);
	Int dx = 0, dy = 0;
	// (test16-1, E3) a tie of the nearest: the smaller x offset first (both recorded stops took (-1, 0) where (0, -1) and
	// (0, +1) also fitted). GGC_RA3_GOAL_NEAREST_TIE_OLD=1: the spiral's first, as before
	// (e4_grid20, B 8.1: 68D810 keeps the spiral's first, d2 < best) the -x rule only with GGC_RA3_GOAL_TIE_WEST_OLD=1;
	// GGC_RA3_GOAL_NEAREST_TIE_OLD (the spiral's first) is the default now: retired (a notice when it is set)
	// (rules 4 only, ra3Rules4Game; otherwise as HEAD: the -x rule unless GGC_RA3_GOAL_NEAREST_TIE_OLD=1)
	const Bool tieOld = ra3Rules4Game() ? !(GGC_LOGIC_ENV("GGC_RA3_GOAL_TIE_WEST_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_TIE_WEST_OLD")[0] == '1')
		: (GGC_LOGIC_ENV("GGC_RA3_GOAL_NEAREST_TIE_OLD") && GGC_LOGIC_ENV("GGC_RA3_GOAL_NEAREST_TIE_OLD")[0] == '1');
	{
		static Bool s_noted = FALSE;
		if (!s_noted && ra3Rules4Game() && GGC_LOGIC_ENV("GGC_RA3_GOAL_NEAREST_TIE_OLD") != nullptr)
		{
			s_noted = TRUE;
			fprintf(stderr, "[ra3] GGC_RA3_GOAL_NEAREST_TIE_OLD is retired (the spiral's first is the default; GGC_RA3_GOAL_TIE_WEST_OLD=1: the -x rule)\n");
		}
	}
	for (Int side = 1; remaining > 0; side += 2)
	{
		remaining -= 4 * side + 2;
		Int bestD2 = 0;	// (0: none yet)
		Int bestDx = 0;
		Coord3D best = goal;
		for (Int run = 0; run < 4; ++run)
		{
			const Int len = run < 2 ? side : side + 1;
			for (Int k = 0; k < len; ++k)
			{
				dx += dirX[run];
				dy += dirY[run];
				const Int d2 = dx * dx + dy * dy;
				if (bestD2 != 0 && (d2 > bestD2 || (d2 == bestD2 && (tieOld || dx >= bestDx))))
					continue;
				if (passes(start.x + dx * step, start.y + dy * step, p))
				{
					best = p;
					bestD2 = d2;
					bestDx = dx;
				}
			}
		}
		if (bestD2 != 0)
		{
			*dest = best;
			return TRUE;
		}
	}
	PerfStats::count(PerfStats::CNT_SNAP_EXHAUSTED);	// (c51, reads only)
	return FALSE;
}

Bool Pathfinder::checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon,
																const Object *victim, const Coord3D *victimPos,
																Int iRadius, Bool center,Coord3D *dest)
{
	Coord3D adjustDest;
	if (checkDestination(obj, cellX, cellY, LAYER_GROUND, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  center, adjustDest, LAYER_GROUND);
		if (weapon->isGoalPosWithinAttackRange( obj, &adjustDest, victim, victimPos ))	{
			*dest = adjustDest;
			return true;
		}
	}
	return false;
}

/**
 * Find an unoccupied spot for a unit to move to that can fire at victim.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos,
																				 const Weapon *weapon, Coord3D *dest)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *dest;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	if (worldToCell( &adjustDest, &cell )) {
		return false; // outside of bounds.
	}

	Int limit = MAX_ADJUSTMENT_CELL_COUNT;
	Int i, j;
	i = cell.x;
	j = cell.y;
	if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
	}
	return false;
}

Bool Pathfinder::checkForPossible(const Object *obj, Bool isCrusher, Int fromZone,  Bool center, const PathfindLocoProps& locomotorSet,
																	Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle)
{
	GZTag gzTag( GZT_CHECKPOSSIBLE );	// (GZ5 gzreads)
	PathfindCell *goalCell = getCell(layer, cellX, cellY);
	if (!goalCell) return false;
	// (GZ2) rules 4: the cell's point reached from the object by 6AF940 (ra3QuickReach), not Generals' zones
	if (obj != nullptr && ra3GZQuickNew())
	{
		if (IS_IMPASSABLE(goalCell->getType())) return false;
		Coord3D at;
		adjustCoordToCell(cellX, cellY, center, at, layer);
		if (!ra3QuickReach("checkForPossible", obj, locomotorSet, obj->getPosition(), &at))
			return false;
		*dest = at;
		return true;
	}
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
	if (goalCell->getType() == PathfindCell::CELL_OBSTACLE) return false;
#else
	if (IS_IMPASSABLE(goalCell->getType())) return false;
#endif
	Int zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());
	if (startingInObstacle) {
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	}
	if (fromZone==zone2) {
		adjustCoordToCell(cellX, cellY,  center, *dest, layer);
		return true;
	}
	return false;
}

/**
 * Find a pathable spot near the destination.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet,
																						 Coord3D *dest)
{
	GZTag gzTag( GZT_ADJUSTPOSSIBLE );	// (GZ5 gzreads)
	Int radius;
	Bool center;
	getRadiusAndCenter(obj, radius, center);
	ICoord2D goalCellNdx;
	Coord3D adjustDest = *dest;
	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	if (worldToCell( &adjustDest, &goalCellNdx )) {
		return false; // outside of bounds.
	}

	// determine goal cell
	PathfindCell *goalCell;
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(dest);

	goalCell = getCell(destinationLayer, goalCellNdx.x, goalCellNdx.y);


	Coord3D from = *obj->getPosition();

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(&from, &startCellNdx);
	PathfindLayerEnum layer = LAYER_GROUND;
	if (obj) {
		layer = obj->getLayer();
	}
	PathfindCell *parentCell = getClippedCell( layer, &from );
	if (parentCell == nullptr) {
		return false;
	}

	Int zone1 = 0, zone2 = 0;
	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	Bool isObstacle = false;
	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE)	{
		isObstacle = true;
	}
	Bool goalReached;
	if (ra3GZQuick2New() && ra3GZQuickNew())
	{
		// OpenCNC (GZ5 step 1 B, rules 4 without Generals' zones; the coordinator 11-16) the goal cell reached from the object by
		// 6AF940 (ra3QuickReach, ignore 0), as GZ2's checkForPossible in the spiral below (which then needs no zone1). The
		// original's counterpart is not known: STAND-IN. GGC_RA3_GZ_QUICK2_OLD=1 (or GGC_RA3_GZ_QUICK_OLD=1): the zones, as before
		Coord3D at;
		adjustCoordToCell(goalCellNdx.x, goalCellNdx.y, center, at, destinationLayer);
		goalReached = ra3QuickReach("adjustToPossibleDestination", obj, locomotorSet, obj->getPosition(), &at);
	}
	else
	{
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, parentCell->getZone());
	if (isObstacle) {
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone1);
	}

	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());
	goalReached = zone1 == zone2;
	}

	if (goalReached) {
		if (checkDestination(obj, goalCellNdx.x, goalCellNdx.y, destinationLayer, radius, center)) {
			return true;
		}
	}

	Int limit = MAX_ADJUSTMENT_CELL_COUNT;
	Int i, j;
	i = goalCellNdx.x;
	j = goalCellNdx.y;

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForPossible(obj, isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForPossible(obj, isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForPossible(obj, isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForPossible(obj, isCrusher, zone1, center, locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		delta++;
	}
	return false;
}


/**
 * Queues an object to do a pathfind.
 * It will call the object's ai update->doPathfind() during processPathfindQueue().
 */
Bool Pathfinder::queueForPath(ObjectID id)
{
	PerfStats::count(PerfStats::CNT_PATH_QUEUED);	// (e12_ai) -perfReport (reads only)
#ifdef DEBUG_LOGGING
	{
		Object *tmpObj = TheGameLogic->findObjectByID(id);
		if (tmpObj) {
			AIUpdateInterface *tmpAI = tmpObj->getAIUpdateInterface();
			if (tmpAI) {
				const Coord3D* pos = tmpAI->friend_getRequestedDestination();
				DEBUG_ASSERTLOG(pos->x != 0.0 && pos->y != 0.0, ("Queueing pathfind to (0, 0), usually a bug. (Unit Name: '%s', Type: '%s')", tmpObj->getName().str(), tmpObj->getTemplate()->getName().str()));
			}
		}
	}
#endif

	/* Check & see if we are already queued. */
	Int slot = m_queuePRHead;
	while (slot != m_queuePRTail) {
		if (m_queuedPathfindRequests[slot] == id) {
			PerfStats::count(PerfStats::CNT_QUEUE_DUP);	// (e14_s56) -perfReport (reads only)
			// OpenCNC (rules 4, e14_s56: S6; IDA round 27 6B0B10, gp27.c E1) an object already queued: its old entry goes and
			// the new one is queued at the tail (the original's type 5 PATCH request keeps the old one instead: ours has no
			// PATCH request); GGC_RA3_REPATH_OLD=1: the old place kept, as before
			if (!ra3RepathNew())
				return true;
			Int to = slot;
			Int from = slot + 1;
			if (from >= PATHFIND_QUEUE_LEN) {
				from = 0;
			}
			while (from != m_queuePRTail) {
				m_queuedPathfindRequests[to] = m_queuedPathfindRequests[from];
				to = from;
				from++;
				if (from >= PATHFIND_QUEUE_LEN) {
					from = 0;
				}
			}
			m_queuePRTail = to;
			break;
		}
		slot++;
		if (slot >= PATHFIND_QUEUE_LEN) {
			slot = 0;
		}
	}

	// Tail is the first available slot.
	Int nextSlot = m_queuePRTail+1;
	if (nextSlot >= PATHFIND_QUEUE_LEN) {
		nextSlot = 0;
	}
	if (nextSlot==m_queuePRHead) {
		DEBUG_CRASH(("Ran out of pathfind queue slots."));
		PerfStats::pathfindQueueFull();
		return false;
	}
	m_queuedPathfindRequests[m_queuePRTail] = id;
	m_queuePRTail = nextSlot;
	return true;
}

// OpenCNC (rules 4, P2 LINE_NOW; AIUpdate.cpp ra3LineCase's note) a request served at once: its old entry out of the queue (as
// queueForPath's dedupe takes it out), then doPathfind with this request's own partial flag (as processPathfindQueue)
Bool Pathfinder::ra3ServeNow(ObjectID id)
{
	Object *obj = TheGameLogic->findObjectByID(id);
	AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
	if (ai == nullptr)
		return false;
	Int slot = m_queuePRHead;
	while (slot != m_queuePRTail) {
		if (m_queuedPathfindRequests[slot] == id) {
			Int to = slot;
			Int from = slot + 1;
			if (from >= PATHFIND_QUEUE_LEN) {
				from = 0;
			}
			while (from != m_queuePRTail) {
				m_queuedPathfindRequests[to] = m_queuedPathfindRequests[from];
				to = from;
				from++;
				if (from >= PATHFIND_QUEUE_LEN) {
					from = 0;
				}
			}
			m_queuePRTail = to;
			break;
		}
		slot++;
		if (slot >= PATHFIND_QUEUE_LEN) {
			slot = 0;
		}
	}
	const Bool lastPartial = m_ra3LastPartial;
	m_ra3LastPartial = false;
	ai->doPathfind(this);
	m_ra3LastPartial = lastPartial;
	return true;
}

#if defined(RTS_DEBUG)
void Pathfinder::doDebugIcons() {
	const Int FRAMES_TO_SHOW_OBSTACLES = 100;
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	// render AI debug information
	if (TheGlobalData->m_debugAI!=AI_DEBUG_CELLS && TheGlobalData->m_debugAI!=AI_DEBUG_TERRAIN) {
		return;
	}

		RGBColor color;
		color.red = color.green = color.blue = 0;
		addIcon(nullptr, 0, 0, color);	 // clear.
		Coord3D topLeftCorner;
		Bool showCells = TheGlobalData->m_debugAI==AI_DEBUG_CELLS;
		Int i;
		for (i=0; i<=LAYER_LAST; i++) {
			m_layers[i].doDebugIcons();
		}
		if (!showCells)	{
			frameToShowObstacles = TheGameLogic->getFrame()+FRAMES_TO_SHOW_OBSTACLES;
			//return;
		}
		// show the pathfind grid
		for( int j=0; j<getExtent()->y; j++ )
		{
			topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;

			for( int i=0; i<getExtent()->x; i++ )
			{
				topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;

				color.red = color.green = color.blue = 0;
				Bool empty = true;

				const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, i, j );
				if (cell)
				{
					switch (cell->getType())
					{
						case PathfindCell::CELL_CLIFF:
							color.red = 1;
							empty = false;
							break;
						case PathfindCell::CELL_BRIDGE_IMPASSABLE:
							color.blue = color.red = 1;
							empty = false;
							break;
						case PathfindCell::CELL_IMPASSABLE:
							color.green = 1;
							empty = false;
							break;

						case PathfindCell::CELL_WATER:
							color.blue = 1;
							empty = false;
							break;

						case PathfindCell::CELL_RUBBLE:
							color.red = 1;
							color.green = 0.5;
							empty = false;
							break;

						case PathfindCell::CELL_OBSTACLE:
							color.red = color.green = 1;
							empty = false;
							break;
						default:
							if (cell->getPinched()) {
								color.blue = color.green = 0.7f;
								empty = false;
							}
							break;
					}
				}
				if (showCells) {
					empty = true;
					color.red = color.green = color.blue = 0;
					if (empty && cell) {
						if (cell->getFlags()!=PathfindCell::NO_UNITS) {
							empty = false;
							if (cell->getFlags() == PathfindCell::UNIT_GOAL) {
								color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED) {
								color.green = color.blue = color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_MOVING) {
								color.green = 1;
							}	else {
								color.green = color.red = 1;
							}
						}
						if (cell->isAircraftGoal()) {
							empty = false;
							color.red = 0;
							color.green = color.blue = 1;
						}
					}
				}
				if (!empty) {
					Coord3D loc;
					loc.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F/2.0f;
					loc.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F/2.0f;
					loc.z = TheTerrainLogic->getGroundHeight(loc.x , loc.y);
					addIcon(&loc, PATHFIND_CELL_SIZE_F*0.8f, FRAMES_TO_SHOW_OBSTACLES-1, color);
				}
			}

	}
}
#endif


//-------------------------------------------------------------------------------------------------
/**
 * Create an aircraft path.  Just jogs around tall buildings marked with KINDOF_AIRCRAFT_PATH_AROUND.
 */
Path *Pathfinder::getAircraftPath( const Object *obj, const Coord3D *to )
{
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination, then avoid buildings.
	Path *thePath = newInstance(Path);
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
	thePath->prependNode( &pos, LAYER_GROUND );
	Int limit = 20;
	PathNode *curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		Coord3D newPos1, newPos2, newPos3;
		if (segmentIntersectsTallBuilding(curNode, curNode->getNext(), avoidObject, &newPos1, &newPos2, &newPos3)) {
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
			curNode = newNode2;
		}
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
		TheAI->pathfinder()->setDebugPath(thePath);
	}

	return thePath;
}


// ---------------------------------------------------------------------------------------------------------------------
// OpenCNC (P0-5 path cap, rules 4 only; IDA round 23 23.1 (pq23, E1 / E2), the user's OK of 2026-11-06; replaces the
// resumable search, which the original does not have). Red Alert 3's search limits:
// - every grid search object (69B450) has a cap of 500 (dword CB11BC) counted neighbours: unvisited neighbour cells
//   (68A870: not yet on the open / closed list, the layer and extent tests), counted before the passability test, at most 8
//   an expansion; times AI+396 (7EE790: MinimumAttackRange - 5 > 50 ? (MinimumAttackRange - 5) * 0.02 : 1.0, set for 85's
//   attack path). At the cap the expansion (6AA960) refuses (-1) and the driver (69B5E0) takes its failure branch, as when
//   the open list runs out: NORMAL / ATTACK (6B26E0 / 6B24E0) give a partial path to the best cell seen (6AEA20: the
//   furthest along the hierarchical route, else the least distance^2 + cost^2 * 0.01 * factor), the other kinds none
//   (5FF8A0 = ret; a collision reaction cut also sets status 201 EXCEEDED_PATH_NEIGHBOR_COUNT);
// - the hierarchical search (6AB980) has the same cap but cuts only once its closest node is 17 cells or more from the
//   start (else it goes on); then the route to that node;
// - a partial path is not searched on: the same request is made again later from where the unit is (ring 1 -> 70D950 ->
//   6B4830, "extend"; RA3AIUpdateInterface::ra3MaybeExtendPath here);
// - the frame's budget (MaxPathfindCellsPerFrame 2000) is looked at between requests only; over it one move-away (+56)
//   and five collision-reaction (+52) searches a frame still pass.
// Ours, in our cells (Red Alert 3's are 20 wide, ours 10: its numbers x 4 by area; a stand-in, see DESIGN.md):
// - the count: m_ra3FrameCount, where 68A870 counts (examineNeighboringCells, after the open / closed and diagonal tests,
//   before the passability ones) and for each cell the line walk (examineCellsCallback, ours) opens or re-opens, so that
//   the cap bounds the work; one search's count is m_ra3FrameCount - m_ra3SearchStart (ra3BeginSearch);
// - the cap RA3_PATH_CELL_CAP for internalFindPath, findClosestPath, findAttackPath (with AI+396's rule on the weapon's
//   MinimumAttackRange), getMoveAwayFromPath, patchPath and findSafePath: at it the search stops before its next
//   expansion. internalFindPath for computePath's main search (m_ra3WantPartial) keeps its best cell (ra3NoteBest) and
//   gives the partial path to it at the cap and when its open list runs out; findClosestPath and findAttackPath give
//   their closest cell's path (Generals' closest cell as the stand-in); the others none. ra3TakePartial tells computePath;
// - the hierarchical search: RA3_HIER_CELL_CAP and the 17-cell rule (34 of ours), then its closest route;
// - the budget: ra3PathCellsPerFrame instead of Generals' PATHFIND_CELLS_PER_FRAME, between requests; over it one
//   getMoveAwayFromPath a frame. The five collision reactions have no grid search here (RA3PushGame's detourPath).
// Red Alert 3's rule set with the new physics (rules 4) only; GGC_RA3_PATHCAP_OLD=1: as before. Rules 2 / 3 and Generals
// as before (m_ra3FrameCount is counted in every game, read only under rules 4).
// ---------------------------------------------------------------------------------------------------------------------
/// PathfindSettings' MaxPathfindCellsPerFrame (2000 of the original's cells) in our cells
static Int ra3PathCellsPerFrame()
{
	return SagePathfindSettings::get().m_maxPathfindCellsPerFrame * SagePathfindSettings::CELLS_PER_CELL;
}
static const Int RA3_PATH_CELL_CAP = 2000;			///< 500 (CB11BC) x 4
static const Int RA3_HIER_CELL_CAP = 5120;			///< 500 x (320 / 100)^2: RA3's blocks are 16 of its cells, ours 10 of ours
static const Int RA3_HIER_CUT_DIST_SQR = 34 * 34;	///< 6AB980's 289 (17 RA3 cells) in our cells
/// (aiwalls step 3, round 24 C 24.4.3 (2), hp24 E1: 6A6770) the original counts each opposite cell that is there, not
/// open nor closed and in range, before the zone tests (about 45 a 320 x 320 block, 500 its cap: about 11 blocks); ours
/// so counted, about 28 a 100 x 100 block: the cap by area, 500 x (102400 / 45) / (10000 / 28) ~ 3200 (a stand-in: our
/// blocks stay Generals' 10 cells, ZONE_BLOCK_SIZE is Generals' zone constant)
static const Int RA3_HIER_CELL_CAP24 = 3200;
static const Real RA3_ROUTE_NEAR = 60.0f;			///< 6AEA20: 3.0 (RA3 cells) off the route
static const Real RA3_ROUTE_DZ = 20.0f;				///< 6AEA20: 20 in height
static const Real RA3_BEST_COST_FACTOR = 0.0f;		///< 6AEA20's req+60 for a move: not known (Generals' closest path uses 0)

// ---------------------------------------------------------------------------------------------------------------------
// OpenCNC (push E change 1 rewrite, IDA round 25 A section 8, r25_results_A.md; E1 / E2). Red Alert 3's NORMAL search
// (6B3150 / 69B5E0 / 6AA960) as examineNeighboringCells / internalFindPath run it in the cost mode (m_ra3AllyCostMode:
// computePath's search past standing friends, rules 4 only: Pathfinder::ra3E1R4):
// - no straight line to the goal walked (examineCellsCallback); neighbours E N W S NE NW SW SE (CB12A0 / CB12C0, as
//   Generals'); a diagonal needs one of its two sides newly opened in the same expansion;
// - a neighbour refused (the ground, or the unit rule ra3SearchStep) is closed at once and not looked at again (69FA40);
// - the count: each of Red Alert 3's cells (our 2 x 2 blocks) once, when the search first sees one of its cells (counted
//   4 in m_ra3FrameCount, so that the cap and the frame's budget stay 2000 / 8000: 500 / 2000 of its cells);
// - g: the parent's + 10 / 14 + 14 pinched (no turn costs); a friend newly under the footprint +100 (its +50), an enemy I
//   cannot crush +200, each footprint cell I cannot stand on +20, no +60 for a claimed goal; a cliff +98, pinched +10
//   when more than 3 of its cells from the goal, another's obstacle +1000 (Generals' constants: ours are 10 a 10-unit
//   step); no +42 for friends nor +1000 off the zones;
// - h: 10 x the larger cell difference + 4 x the smaller, plus the corridor (in h, not g): d = off the route / 20; over
//   10: (d - 10) x 100 x 2; within 3 of it and further along: -10 (both for 10 < d <= 13); totals not capped at 0xFFFF;
// - the open list a binary heap (its own sift rules: up stops at a parent not above; down takes the right child on a
//   tie), no re-parenting;
// - an extend's search seeded with the old path (ra3SeedSearch).
// Its switches (each takes one rule back to e1_partial's / Generals' way): GGC_RA3_E1_LINEWALK_OLD, _HEAP_OLD (with the
// diagonal rule), _COST_OLD (Generals' h and turn costs, the corridor in g, +60; GGC_RA3_CORRIDOR_G_OLD=1: the corridor in
// g alone), _CAPCOUNT_OLD (our cells, refused ones not closed, cap 2000 of them), _ANCHOR_OLD, _PINCH20_OLD (the
// optimizer), GGC_RA3_EXTEND_SEED_OLD (the extend)
// ---------------------------------------------------------------------------------------------------------------------
static Bool e1LinewalkOld() { const char *v = GGC_LOGIC_ENV("GGC_RA3_E1_LINEWALK_OLD"); return v != nullptr && v[0] == '1'; }
static Bool e1HeapOld() { const char *v = GGC_LOGIC_ENV("GGC_RA3_E1_HEAP_OLD"); return v != nullptr && v[0] == '1'; }
static Bool e1CostOld() { const char *v = GGC_LOGIC_ENV("GGC_RA3_E1_COST_OLD"); return v != nullptr && v[0] == '1'; }
static Bool e1CorridorGOld() { const char *v = GGC_LOGIC_ENV("GGC_RA3_CORRIDOR_G_OLD"); return v != nullptr && v[0] == '1'; }
static Bool e1CapCountOld() { const char *v = GGC_LOGIC_ENV("GGC_RA3_E1_CAPCOUNT_OLD"); return v != nullptr && v[0] == '1'; }
static Bool e1AnchorOld() { const char *v = GGC_LOGIC_ENV("GGC_RA3_E1_ANCHOR_OLD"); return v != nullptr && v[0] == '1'; }
static Bool e1Pinch20Old() { const char *v = GGC_LOGIC_ENV("GGC_RA3_E1_PINCH20_OLD"); return v != nullptr && v[0] == '1'; }
static const Int RA3_BLOCK_COUNT = 4;	///< one of Red Alert 3's cells in m_ra3FrameCount (our cells' count: 4 of ours)
// (diagnosis) GGC_RA3_E1_LOG=<id> with GGC_RA3_E1_CELLS=x0,y0,x1,y1 (our cells): each cell of the box the cost mode's
// search looks at, opened or refused, with its costs ("[e1cell]"); only prints (so getenv, not GGC_LOGIC_ENV: the logs
// GGC_RA3_E1_LOG / _CELLS change nothing of the logic, here and in "[e1band]" / the optimizer's log below)
static Bool ra3CellLogOn( const Object *obj, Int x, Int y )
{
	static const UnsignedInt s_id = getenv("GGC_RA3_E1_LOG") ? (UnsignedInt)atoi(getenv("GGC_RA3_E1_LOG")) : 0u;
	static Int s_box[4] = { 0, 0, -1, -1 };
	static Bool s_read = FALSE;
	if (!s_read)
	{
		s_read = TRUE;
		const char *b = getenv("GGC_RA3_E1_CELLS");
		if (b != nullptr)
			sscanf(b, "%d,%d,%d,%d", &s_box[0], &s_box[1], &s_box[2], &s_box[3]);
	}
	return s_id != 0u && obj != nullptr && (UnsignedInt)obj->getID() == s_id && x >= s_box[0] && x <= s_box[2] && y >= s_box[1]
		&& y <= s_box[3];
}

Bool Pathfinder::ra3ExtendSeedOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_EXTEND_SEED_OLD");
	return v != nullptr && v[0] == '1';
}

Bool Pathfinder::ra3E1R4( const Object *obj )
{
	return ra3E1On( obj ) && ra3PathCapOn();
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (push E, IDA round 26 A sections 2-6 / 8, E1: pin26.c): Red Alert 3's own classification of its 20-unit cells
// (ra3Cell: a block of 2 x 2 of ours). Made with the map (ra3BuildCells: 6A8B60 = 6891F0 each cell, 6895E0, 689A00) and
// kept by the structures (ra3ClassifyObject: 6A8EB0's gates, stamp and three passes); read under rules 4 only (ra3E1R4:
// the NORMAL search's g, the optimizer's line test, the box count, the MOVE AWAY FROM search), so it changes nothing in
// rules 2 / 3 or Generals. Stand-ins (labelled): the water depth (CE8908 +96 / +100 not exported: all our water is deep,
// 7), the road bit 0x200000 (not mapped), the layers (the ground only), fences (owner bit 1 only, nothing reads it: not
// stamped), and our walkability, which stays ours (the first pass's cells merged into a structure and the second pass's
// impassable cells are Red Alert 3's alone). Switches (=1, read once a call): GGC_RA3_PINCH_CLASS_OLD (no reader reads it:
// e2's stand-ins on our cells), GGC_RA3_PINCH_STAMP_OLD (a structure's cells from ours), GGC_RA3_PINCH_WALLPIECE_OLD (a
// wall piece as any structure), GGC_RA3_PINCH_PASS1_OLD (the first pass as Generals': by an obstacle when fewer than 2
// clear sides or 4 clear around), GGC_RA3_PINCH_WATER_OLD (no 0x800000 band)
//-------------------------------------------------------------------------------------------------
static Bool ra3PinchEnv( const char *v ) { return v != nullptr && v[0] == '1'; }
static Bool ra3PinchClassOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PINCH_CLASS_OLD") ); }
static Bool ra3PinchStampOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PINCH_STAMP_OLD") ); }
static Bool ra3PinchWallPieceOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PINCH_WALLPIECE_OLD") ); }
static Bool ra3CliffPlaneOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_CLIFFPLANE_OLD") ); }
static Bool ra3PinchPass1Old() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PINCH_PASS1_OLD") ); }
static Bool ra3PinchWaterOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PINCH_WATER_OLD") ); }
Bool Pathfinder::ra3NodeBoxOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_E1_NODEBOX_OLD") ); }
Bool Pathfinder::ra3MoveAwaySearchOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_MOVEAWAY_SEARCH_OLD") ); }

static const Real RA3_CELL_UNITS = 20.0f;	// Red Alert 3's pathfinding cell

const Pathfinder::RA3Cell *Pathfinder::ra3Cell( Int X, Int Y ) const
{
	if (!ra3In( X, Y ))
		return nullptr;
	return &m_ra3Cells[(size_t)((Y - m_ra3Y0) * (m_ra3X1 - m_ra3X0 + 1) + (X - m_ra3X0))];
}

UnsignedInt Pathfinder::ra3CellFlagsOf( Int i, Int j ) const
{
	const RA3Cell *c = ra3Cell( i >> 1, j >> 1 );
	return c != nullptr ? c->flags : (UnsignedInt)RA3_CELL_PINCHED;
}

Bool Pathfinder::ra3PinchClassOn() const
{
	return !m_ra3Cells.empty() && !ra3PinchClassOld();
}

void Pathfinder::ra3BuildCells()
{
	m_ra3Cells.clear();
	m_ra3X0 = m_ra3Y0 = 0;
	m_ra3X1 = m_ra3Y1 = -1;
	if (!TheGlobalData->m_ra3Only || m_map == nullptr)
		return;
	m_ra3X0 = m_extent.lo.x >> 1;
	m_ra3Y0 = m_extent.lo.y >> 1;
	m_ra3X1 = m_extent.hi.x >> 1;
	m_ra3Y1 = m_extent.hi.y >> 1;
	const Int w = m_ra3X1 - m_ra3X0 + 1, h = m_ra3Y1 - m_ra3Y0 + 1;
	if (w <= 0 || h <= 0)
		return;
	m_ra3Cells.resize( (size_t)w * (size_t)h );
	// 6891F0, each cell: its four of ours its samples: a cliff (ours: CELL_CLIFF, before Generals' rings) makes it a cliff
	// (2); else the first water one deep water (7; the depths not exported: all ours deep); else clear (0). The road bit:
	// not mapped.
	// OpenCNC (e4_r28; IDA round 26 export pin26.c 2240-2345, E1) rules 4 (ra3Rules4Game): the water by its depth as 6891F0
	// has it: its 10-unit sub-blocks in order (x outer, y inner), each while the cell has no type yet, its corners in order
	// (x0 y0, x0 y1, x1 y1, x1 y0): the first under water (85A780: the water's height less the ground's) decides: deeper than
	// the record's +100 -> deep (7), than its +96 -> shallow (1), else on to the next corner; a cliff sub-block (ours:
	// CELL_CLIFF) makes it 2 whatever came before. The record (**(CE8908 + 52)) is the AIData asset: our compiled layout of
	// it has WadeWaterDepth at +96 and DeepWaterDepth at +100 (RA3AILayout.inl, E2); Red Alert 3's SkirmishAI/AIData.xml sets
	// them 0.0 / 35.0. With every water sample deep, as before, every shore had a band of cliffs (6895E0 (1)): an amphibious
	// unit could not reach the water (dogwater), the guard point by the bay was in it (test9), and our cells took the band
	// too (CLASSIFY20: the AI's land path to the enemy gone, an island opening: ai2, aiemergency; aiwalls). No AIData
	// (another game's data), or GGC_RA3_WATERDEPTH_OLD=1: every water sample deep, as before
	Real wadeDepth = 0.0f, deepDepth = -1.0f;
	m_ra3WadeWaterDepth = 0.0f;
	m_ra3DeepWaterDepth = 35.0f;
	if (ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_WATERDEPTH_OLD") ))
	{
		const SageAIDataSettings &aiData = SageAIDataSettings::get();
		if (aiData.isLoaded())
		{
			wadeDepth = aiData.m_wadeWaterDepth;
			deepDepth = aiData.m_deepWaterDepth;
			m_ra3WadeWaterDepth = wadeDepth;
			m_ra3DeepWaterDepth = deepDepth;
		}
	}
	// OpenCNC (e6_r30; IDA round 30 A 30.1.6 / C1, E2 6891F0's machine code; the plane's layout as 8E5330 / 5C4DB0 reads it,
	// 30.1.5) rules 4 (ra3Rules4Game): the cliff from the map's plane, sub-block by sub-block (x outer, y inner; x0 = 20X + 10i,
	// y0 = 20Y + 10j, x1 = x0 + 10, y1 = y0 + 10): its bit at the sub-block's left-bottom corner only (isCliffCell: the same
	// plane as the original's +0x58, E1 + E2; which plane of the file it is: E0 until round 31's R31-1) and NOT all four corners
	// under water (85A780) -> a cliff (2), over the water's 1 / 7 whatever came before. Our 10-unit cells (classifyMapCell) take
	// the bit too, but any corner under water turns them water: a cliff sub-block on a shore was deep water to us, and 6895E0
	// (1) then made its clear neighbour a cliff (test16_9 g2: (38, 276) 7 for 2, so (39, 276) 2 for 0; e6a / e6b). The bits
	// 0x40000 (vt+96, the plane at +0x98) and 0x200000 (vt+104, the road): not read (R31-1). GGC_RA3_CLIFFPLANE_OLD=1: our
	// 10-unit cells' CELL_CLIFF as before
	const Bool cliffPlane = ra3Rules4Game() && !ra3CliffPlaneOld();
	for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
		for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
		{
			UnsignedByte t = 0;
			Bool cliff = FALSE, water = FALSE;
			for (Int j = 2 * Y; j <= 2 * Y + 1; ++j)
				for (Int i = 2 * X; i <= 2 * X + 1; ++i)
				{
					if (i < m_extent.lo.x || i > m_extent.hi.x || j < m_extent.lo.y || j > m_extent.hi.y)
						continue;
					const PathfindCell::CellType ct = m_map[i][j].getType();
					if (ct == PathfindCell::CELL_CLIFF)
						cliff = TRUE;
					else if (ct == PathfindCell::CELL_WATER)
						water = TRUE;
				}
			if (cliffPlane)
			{
				cliff = FALSE;
				for (Int i = 0; i < 2 && !cliff; ++i)
					for (Int j = 0; j < 2 && !cliff; ++j)
					{
						const Real x0 = (Real)(20 * X + 10 * i), y0 = (Real)(20 * Y + 10 * j);
						const Real x1 = x0 + PATHFIND_CELL_SIZE_F, y1 = y0 + PATHFIND_CELL_SIZE_F;
						if (TheTerrainLogic->isCliffCell( x0, y0 )
							&& !(TheTerrainLogic->isUnderwater( x0, y0 ) && TheTerrainLogic->isUnderwater( x0, y1 )
								&& TheTerrainLogic->isUnderwater( x1, y0 ) && TheTerrainLogic->isUnderwater( x1, y1 )))
							cliff = TRUE;
					}
			}
			if (deepDepth >= 0.0f)
			{
				UnsignedByte w = 0;
				for (Int i = 2 * X; i <= 2 * X + 1 && w == 0; ++i)
					for (Int j = 2 * Y; j <= 2 * Y + 1 && w == 0; ++j)
					{
						if (i < m_extent.lo.x || i > m_extent.hi.x || j < m_extent.lo.y || j > m_extent.hi.y)
							continue;
						const Real x0 = (Real)i * PATHFIND_CELL_SIZE_F, y0 = (Real)j * PATHFIND_CELL_SIZE_F;
						const Real cx[4] = { x0, x0, x0 + PATHFIND_CELL_SIZE_F, x0 + PATHFIND_CELL_SIZE_F };
						const Real cy[4] = { y0, y0 + PATHFIND_CELL_SIZE_F, y0 + PATHFIND_CELL_SIZE_F, y0 };
						for (Int k = 0; k < 4 && w == 0; ++k)
						{
							Real wz = 0.0f, gz = 0.0f;
							if (TheTerrainLogic->isUnderwater( cx[k], cy[k], &wz, &gz ))
								w = wz - gz > deepDepth ? 7 : (wz - gz > wadeDepth ? 1 : 0);
						}
					}
				t = cliff ? 2 : w;
			}
			else if (cliff)
				t = 2;
			else if (water)
				t = 7;
			RA3Cell &c = *ra3CellW( X, Y );
			c.type = c.base = t;
			c.ownerBits = 0;
			c.flags = 0;
			c.owner = INVALID_ID;
			c.layer = 1;	// (e6_r30) the ground
			c.conn = 0;
			c.zone = -1;
		}
	// 6895E0 (1): deep water's clear neighbours (left X > X0, right X < X1, down, up likewise: strictly) become cliffs
	for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
		for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
		{
			if (ra3CellW( X, Y )->type != 7)
				continue;
			if (X > m_ra3X0 && ra3CellW( X - 1, Y )->type == 0)
				ra3CellW( X - 1, Y )->type = 2;
			if (X < m_ra3X1 && ra3CellW( X + 1, Y )->type == 0)
				ra3CellW( X + 1, Y )->type = 2;
			if (Y > m_ra3Y0 && ra3CellW( X, Y - 1 )->type == 0)
				ra3CellW( X, Y - 1 )->type = 2;
			if (Y < m_ra3Y1 && ra3CellW( X, Y + 1 )->type == 0)
				ra3CellW( X, Y + 1 )->type = 2;
		}
	// 6895E0 (2): the leak between two cliffs touching corner to corner: its two clear cells by an obstacle (a neighbour off
	// the map, x < X0 or x >= X1 (sic), counts as a cliff)
	auto typeAt = [this]( Int X, Int Y ) -> Int
	{
		if (X < m_ra3X0 || X >= m_ra3X1 || Y < m_ra3Y0 || Y >= m_ra3Y1)
			return 2;
		return ra3CellW( X, Y )->type;
	};
	auto pinch = [this]( Int X, Int Y ) { RA3Cell *c = ra3CellW( X, Y ); if (c != nullptr) c->flags |= RA3_CELL_PINCHED; };
	for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
		for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
		{
			if (ra3CellW( X, Y )->type != 2)
				continue;
			if (typeAt( X + 1, Y + 1 ) == 2 && typeAt( X, Y + 1 ) == 0 && typeAt( X + 1, Y ) == 0)
				pinch( X + 1, Y );
			if (typeAt( X + 1, Y - 1 ) == 2 && typeAt( X + 1, Y ) == 0 && typeAt( X, Y - 1 ) == 0)
				pinch( X, Y - 1 );
			if (typeAt( X - 1, Y - 1 ) == 2 && typeAt( X, Y - 1 ) == 0 && typeAt( X - 1, Y ) == 0)
				pinch( X - 1, Y );
			if (typeAt( X - 1, Y + 1 ) == 2 && typeAt( X - 1, Y ) == 0 && typeAt( X, Y + 1 ) == 0)
				pinch( X, Y + 1 );
		}
	// 6895E0 (3): those closed: a structure's (a wall piece's 10, else 4) when owned, else a cliff; the flag stays
	for (size_t k = 0; k < m_ra3Cells.size(); ++k)
	{
		RA3Cell &c = m_ra3Cells[k];
		if ((c.flags & RA3_CELL_PINCHED) && c.type == 0)
			c.type = c.owner != INVALID_ID ? ((c.ownerBits & 4) ? 10 : 4) : 2;
	}
	// OpenCNC (e6_r30; r30 A B4 order, 6A8B60: 6891F0, 6895E0, then 6A54A0, then 689A00) the bridges' layers (rules 4,
	// GGC_RA3_G20_LAYERS_OLD unset): each Red Alert 3 bridge's sub-grid (its layer the bridge's, from 2: 699C60's slot) and
	// 694DE0 over it, which sets the doors on the ground (conn) and the ground under a low deck (6 / 0); the zones then made
	m_ra3LayersBuilt = ra3Rules4Game() && !ra3G20LayersOld();
	m_ra3ZoneFull = TRUE;
	if (m_ra3LayersBuilt && TheTerrainLogic != nullptr)
	{
		for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
			if (b->isRA3() && (Int)b->getLayer() >= 2)
				ra3LayerAlloc( (Int)b->getLayer() );
		for (Int L = 2; L <= 14; ++L)
			ra3PaveLayer( L );
	}
	// 689A00: the deep water's edge (a deep cell with a side neighbour, in the range, not deep) and a band 6 cells into the
	// water (deep or shallow): 0x800000. GGC_RA3_PINCH_WATER_OLD=1: none
	if (ra3PinchWaterOld())
		return;
	for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
		for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
		{
			RA3Cell &c = *ra3CellW( X, Y );
			if (c.type != 7)
				continue;
			if ((X > m_ra3X0 && ra3CellW( X - 1, Y )->type != 7) || (X < m_ra3X1 && ra3CellW( X + 1, Y )->type != 7)
				|| (Y > m_ra3Y0 && ra3CellW( X, Y - 1 )->type != 7) || (Y < m_ra3Y1 && ra3CellW( X, Y + 1 )->type != 7))
				c.flags |= RA3_CELL_WATER_EDGE;
		}
	for (Int pass = 0; pass < 6; ++pass)
	{
		for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
			for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
			{
				if (!(ra3CellW( X, Y )->flags & RA3_CELL_WATER_EDGE))
					continue;
				const Int nx[4] = { X - 1, X + 1, X, X }, ny[4] = { Y, Y, Y - 1, Y + 1 };
				for (Int k = 0; k < 4; ++k)
				{
					RA3Cell *n = ra3CellW( nx[k], ny[k] );
					if (n != nullptr && (n->type == 7 || n->type == 1))
						n->flags |= RA3_CELL_SCALEABLE;	// (the temporary mark)
				}
			}
		for (size_t k = 0; k < m_ra3Cells.size(); ++k)
		{
			RA3Cell &c = m_ra3Cells[k];
			if ((c.flags & RA3_CELL_SCALEABLE) && (c.type == 7 || c.type == 1))
				c.flags = (c.flags & ~(UnsignedInt)RA3_CELL_SCALEABLE) | RA3_CELL_WATER_EDGE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (e6_r30; IDA round 30 A section 2 B1-B5, _p1 30.1.1 (a)-(e), 30.1.3 (4); E1 + E2, E3: the trace's Snow Plow bridge 1:
// layer 2, its ends (50, 196) / (47, 162)) the bridges' layers of the 20-unit cells, rules 4 (m_ra3LayersBuilt):
// - 699C60: a Red Alert 3 bridge's layer is its slot, the first free from 2 (ours: the bridge's PathfindLayerEnum, addBridge's
//   own rule, from 2 to 15; none left: the ground, no layer); 698520 its sub-grid once: the bridge's box (min - 0.2) x 0.05
//   truncated - 1 to ceil((max + 0.2) x 0.05) + 1, inside the cells (the last column / row the grid's last, not taken);
// - 694DE0 (each paving; x outside, y inside) below; 6A54A0 paves the records 0..14 only: layer 15's sub-grid is made but
//   never paved (its cells the ground's: none on it). As the original;
// - when: with the cells (after 6895E0, before 689A00); a bridge built: all the layers before the next frame's searches
//   (6A8AB0); a stretch broken / the bridge repaired: its layer at once (695E40). The zones made again after each;
// - a structure's stamp on a layer cell: none, as the original's (P-D PF-07 (3); r31_results_B_p2 31.1.8 (1), E1 + E2: 6A8EB0
//   reaches the ground's cells only, those whose layer field is 1; ours has no layer 17 / >= 18, so every ground cell). Its
//   other gates are ra3ClassifyObject's (no PROJECTILE / DO_NOT_CLASSIFY, STRUCTURE only, at most 20 up, a bridge piece 30);
//   not done: its v6 (WALK_ON_TOP_OF_WALL, not WALL_UPGRADE: stamped at any height; DEFERRED, walls have no sample).
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3G20LayersOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_LAYERS_OLD") ); }
Bool Pathfinder::ra3G20NodeLayerOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_NODE_LAYER_OLD") ); }	// (P-D PF-07 (2))

Bridge *Pathfinder::ra3BridgeOfLayer( Int L ) const
{
	if (TheTerrainLogic == nullptr || L < 2)
		return nullptr;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
		if (b->isRA3() && (Int)b->getLayer() == L)
			return b;
	return nullptr;
}

void Pathfinder::ra3LayerAlloc( Int L )
{
	if (L < 2 || L > 15 || m_ra3Layer[L].on || m_ra3Cells.empty())
		return;
	Bridge *B = ra3BridgeOfLayer( L );
	if (B == nullptr)
		return;
	const Region2D *bb = B->getBounds();
	Int ox = (Int)((bb->lo.x - 0.2f) * 0.05f) - 1, oy = (Int)((bb->lo.y - 0.2f) * 0.05f) - 1;
	Int x1 = (Int)ceilf( (bb->hi.x + 0.2f) * 0.05f ) + 1, y1 = (Int)ceilf( (bb->hi.y + 0.2f) * 0.05f ) + 1;
	if (ox < m_ra3X0) ox = m_ra3X0;
	if (oy < m_ra3Y0) oy = m_ra3Y0;
	if (x1 > m_ra3X1) x1 = m_ra3X1;
	if (y1 > m_ra3Y1) y1 = m_ra3Y1;
	if (x1 <= ox || y1 <= oy)
		return;
	RA3Layer &ly = m_ra3Layer[L];
	ly.ox = ox;
	ly.oy = oy;
	ly.w = x1 - ox;
	ly.h = y1 - oy;
	RA3Cell c0;
	c0.type = c0.base = 0;	// (6984D0: layer 1, type 0, no door; its zone the record's, -1)
	c0.ownerBits = 0;
	c0.flags = 0;
	c0.owner = INVALID_ID;
	c0.layer = 1;
	c0.conn = 0;
	c0.zone = -1;
	ly.cells.assign( (size_t)ly.w * (size_t)ly.h, c0 );
	ly.ax = ly.ay = ly.bx = ly.by = -1;
	ly.on = TRUE;
	if (L > m_ra3MaxL)
		m_ra3MaxL = L;
}

Pathfinder::RA3Cell *Pathfinder::ra3LayerCellW( Int L, Int X, Int Y )
{
	if (L < 2 || L > 15 || !m_ra3Layer[L].on)
		return nullptr;
	RA3Layer &ly = m_ra3Layer[L];
	if (X < ly.ox || X >= ly.ox + ly.w || Y < ly.oy || Y >= ly.oy + ly.h)
		return nullptr;
	return &ly.cells[(size_t)((X - ly.ox) * ly.h + (Y - ly.oy))];
}

// 544720 + 693DE0: on a layer 2..15 its sub-grid's cell when there and not 5 (no bridge there), else the ground's; a node of
// layer L is only where this cell's layer is L
const Pathfinder::RA3Cell *Pathfinder::ra3CellL( Int L, Int X, Int Y ) const
{
	if (L >= 2 && L <= 15 && m_ra3Layer[L].on)
	{
		const RA3Layer &ly = m_ra3Layer[L];
		if (X >= ly.ox && X < ly.ox + ly.w && Y >= ly.oy && Y < ly.oy + ly.h)
		{
			const RA3Cell &lc = ly.cells[(size_t)((X - ly.ox) * ly.h + (Y - ly.oy))];
			if (lc.type != 5)
				return &lc;
		}
	}
	return ra3Cell( X, Y );
}

// 85B610: the segment a-b meets the closed rectangle [x0, x1] x [y0, y1] (Cohen-Sutherland, the bounds included)
static Bool ra3SegRect( float ax, float ay, float bx, float by, float x0, float y0, float x1, float y1 )
{
	auto code = [&]( float x, float y ) -> Int
	{
		Int k = 0;
		if (x < x0) k |= 1; else if (x > x1) k |= 2;
		if (y < y0) k |= 4; else if (y > y1) k |= 8;
		return k;
	};
	Int ca = code( ax, ay ), cb = code( bx, by );
	for (Int it = 0; it < 16; ++it)
	{
		if ((ca | cb) == 0)
			return TRUE;
		if ((ca & cb) != 0)
			return FALSE;
		const Int o = ca != 0 ? ca : cb;
		float x = 0.0f, y = 0.0f;
		if (o & 8) { x = ax + (bx - ax) * (y1 - ay) / (by - ay); y = y1; }
		else if (o & 4) { x = ax + (bx - ax) * (y0 - ay) / (by - ay); y = y0; }
		else if (o & 2) { y = ay + (by - ay) * (x1 - ax) / (bx - ax); x = x1; }
		else { y = ay + (by - ay) * (x0 - ax) / (bx - ax); x = x0; }
		if (o == ca) { ax = x; ay = y; ca = code( ax, ay ); }
		else { bx = x; by = y; cb = code( bx, by ); }
	}
	return FALSE;
}

// 694DE0 (gs27.c 11514-12006): the layer's cells again, each (x outside, y inside), lc the layer's, gc the ground's there:
// c0 / c1 the bridge's "from" end (ours: from-left, from-right), c2 / c3 its "to" end (to-left, to-right); u = c0 -> c1, w =
// c1 -> c3 (unit); rect the cell's closed square. The cell reset (layer L, type 0, no door, no zone); then
// - its lower-left corner strictly inside c0 -> c2 -> c3 -> c1 (68C350): 5 (no bridge here); its four corners on the deck
//   not over a gap (85F060: isPointOnBridge): 4 -> 0; else 1..3 -> 6, the rails (85D970: the long sides' parallels 10.2 and
//   20.4 out) -> 6, else the end sides less 20 at each end (85D6E0) -> 0 and those pushed 10 out (85DC30) -> 0 and a door
//   (conn 1; the ground cell's conn L, only set). A cell not 5 nor a door: the ground's height (no water) at its centre
//   + 10 above the deck there (strictly) -> the ground cell 6 (a gap on the bridge: 0) unless 2 / 4 / 9 / 10 or owned;
// - else (B): the end sides or pushed out: 0 and a door (the ground's conn L), else 6;
// its end cells A (the from end's middle 14 out) and B (the to end's 14 out). The zones made again.
void Pathfinder::ra3PaveLayer( Int L )
{
	if (L < 2 || L > 14 || !m_ra3Layer[L].on)
		return;
	Bridge *B = ra3BridgeOfLayer( L );
	if (B == nullptr)
		return;
	RA3Layer &ly = m_ra3Layer[L];
	const BridgeInfo *bi = B->peekBridgeInfo();
	const Coord3D *cc[4] = { &bi->fromLeft, &bi->fromRight, &bi->toLeft, &bi->toRight };
	float cx[4], cy[4];
	for (Int k = 0; k < 4; ++k)
	{
		cx[k] = cc[k]->x;
		cy[k] = cc[k]->y;
	}
	auto unit3 = []( const Coord3D *a, const Coord3D *b, float &ux, float &uy )
	{
		const float dx = b->x - a->x, dy = b->y - a->y, dz = b->z - a->z;
		const float l = sqrtf( dx * dx + dy * dy + dz * dz );
		ux = l > 0.0f ? dx / l : 0.0f;
		uy = l > 0.0f ? dy / l : 0.0f;
	};
	float ux, uy, wx, wy, w2x, w2y;
	unit3( cc[0], cc[1], ux, uy );
	unit3( cc[1], cc[3], wx, wy );
	unit3( cc[0], cc[2], w2x, w2y );
	const Bool gaps = !B->ra3Gaps().empty();
	auto cross = []( float ax, float ay, float bx, float by, float px, float py ) { return (bx - ax) * (py - ay) - (by - ay) * (px - ax); };
	auto inQuadStrict = [&]( float px, float py ) -> Bool
	{
		const float k0 = cross( cx[0], cy[0], cx[2], cy[2], px, py );
		const float k1 = cross( cx[2], cy[2], cx[3], cy[3], px, py );
		const float k2 = cross( cx[3], cy[3], cx[1], cy[1], px, py );
		const float k3 = cross( cx[1], cy[1], cx[0], cy[0], px, py );
		if (k0 > 0.0f)
			return k1 > 0.0f && k2 > 0.0f && k3 > 0.0f;
		return k1 < 0.0f && k2 < 0.0f && k3 < 0.0f;
	};
	// the segments: the rails (85D970), the end sides less 20 (85D6E0), pushed 10 out (85DC30)
	float rl[4][4], en[2][4], bo[2][4];
	for (Int s = 0; s < 4; ++s)
	{
		const float d = (s < 2 ? 10.2f : 20.4f) * ((s & 1) == 0 ? -1.0f : 1.0f);
		const Int a = (s & 1) == 0 ? 0 : 1, b = (s & 1) == 0 ? 2 : 3;
		rl[s][0] = cx[a] + d * ux; rl[s][1] = cy[a] + d * uy; rl[s][2] = cx[b] + d * ux; rl[s][3] = cy[b] + d * uy;
	}
	en[0][0] = cx[0] + 20.0f * ux; en[0][1] = cy[0] + 20.0f * uy; en[0][2] = cx[1] - 20.0f * ux; en[0][3] = cy[1] - 20.0f * uy;
	en[1][0] = cx[2] + 20.0f * ux; en[1][1] = cy[2] + 20.0f * uy; en[1][2] = cx[3] - 20.0f * ux; en[1][3] = cy[3] - 20.0f * uy;
	bo[0][0] = cx[0] - 10.0f * wx + 20.0f * ux; bo[0][1] = cy[0] - 10.0f * wy + 20.0f * uy;
	bo[0][2] = cx[1] - 10.0f * wx - 20.0f * ux; bo[0][3] = cy[1] - 10.0f * wy - 20.0f * uy;
	bo[1][0] = cx[2] + 10.0f * wx + 20.0f * ux; bo[1][1] = cy[2] + 10.0f * wy + 20.0f * uy;
	bo[1][2] = cx[3] + 10.0f * wx - 20.0f * ux; bo[1][3] = cy[3] + 10.0f * wy - 20.0f * uy;
	auto anySeg = []( const float (*sg)[4], Int n, float x0, float y0, float x1, float y1 ) -> Bool
	{
		for (Int s = 0; s < n; ++s)
			if (ra3SegRect( sg[s][0], sg[s][1], sg[s][2], sg[s][3], x0, y0, x1, y1 ))
				return TRUE;
		return FALSE;
	};
	for (Int x = 0; x < ly.w; ++x)
		for (Int y = 0; y < ly.h; ++y)
		{
			const Int X = ly.ox + x, Y = ly.oy + y;
			RA3Cell &lc = ly.cells[(size_t)(x * ly.h + y)];
			RA3Cell *gc = ra3CellW( X, Y );
			lc.type = lc.base = 0;
			lc.ownerBits = 0;
			lc.flags = 0;
			lc.owner = INVALID_ID;
			lc.layer = (UnsignedByte)L;
			lc.conn = 0;
			lc.zone = -1;
			if (gc == nullptr)
				continue;
			const float x0 = 20.0f * X, y0 = 20.0f * Y, x1 = x0 + 20.0f, y1 = y0 + 20.0f;
			if (inQuadStrict( x0, y0 ))
			{
				lc.type = 5;
				Int n = 0;
				const float qx[4] = { x0, x0, x1, x1 }, qy[4] = { y0, y1, y1, y0 };
				for (Int k = 0; k < 4; ++k)
				{
					Coord3D q;
					q.set( qx[k], qy[k], 0.0f );
					if (B->isPointOnBridge( &q ))
						++n;
				}
				if (n == 4)
					lc.type = 0;
				else
				{
					if (n > 0)
						lc.type = 6;
					if (anySeg( rl, 4, x0, y0, x1, y1 ))
						lc.type = 6;
					else
					{
						if (anySeg( en, 2, x0, y0, x1, y1 ))
							lc.type = 0;
						if (anySeg( bo, 2, x0, y0, x1, y1 ))
						{
							lc.type = 0;
							lc.conn = 1;
							if (gc->conn != (UnsignedByte)L)
							{
								gc->conn = (UnsignedByte)L;
								ra3ZoneMarkCell( X, Y );
							}
						}
					}
				}
				if (lc.type != 5 && lc.conn != 1)
				{
					const Real hx = x0 + 10.0f, hy = y0 + 10.0f;
					const Real hg = TheTerrainLogic->getGroundHeight( hx, hy );
					Coord3D q;
					q.set( hx, hy, 0.0f );
					if ((double)10.0f + (double)hg > (double)B->getBridgeHeight( &q, nullptr )
						&& gc->type != 2 && gc->type != 4 && gc->type != 9 && gc->type != 10 && gc->owner == INVALID_ID)
					{
						const UnsignedByte gt = gaps ? 0 : 6;
						if (gc->type != gt)
						{
							gc->type = gt;
							ra3ZoneMarkCell( X, Y );
						}
					}
				}
			}
			else
			{
				if (anySeg( en, 2, x0, y0, x1, y1 ) || anySeg( bo, 2, x0, y0, x1, y1 ))
				{
					lc.type = 0;
					lc.conn = 1;
					gc->conn = (UnsignedByte)L;
				}
				else
					lc.type = 6;
				ra3ZoneMarkCell( X, Y );
			}
		}
	ly.ax = (Int)(((cx[0] + cx[1]) * 0.5f - 14.0f * w2x) * 0.05f);
	ly.ay = (Int)(((cy[0] + cy[1]) * 0.5f - 14.0f * w2y) * 0.05f);
	ly.bx = (Int)(((cx[2] + cx[3]) * 0.5f + 14.0f * w2x) * 0.05f);
	ly.by = (Int)(((cy[2] + cy[3]) * 0.5f + 14.0f * w2y) * 0.05f);
	m_ra3ZoneFull = TRUE;
	if (getenv( "GGC_RA3_LAYERLOG" ) != nullptr)	// (diagnosis only: prints)
	{
		Int n0 = 0, n5 = 0, n6 = 0, nd = 0;
		for (size_t k = 0; k < ly.cells.size(); ++k)
		{
			n0 += ly.cells[k].type == 0;
			n5 += ly.cells[k].type == 5;
			n6 += ly.cells[k].type == 6;
			nd += ly.cells[k].conn == 1;
		}
		fprintf( stderr, "[g20layer] f%u layer %d: sub-grid %d %d %d x %d, cells 0 %d / 5 %d / 6 %d, doors %d, ends %d %d / %d %d%s\n",
			TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0, L, ly.ox, ly.oy, ly.w, ly.h, n0, n5, n6, nd, ly.ax, ly.ay, ly.bx, ly.by,
			gaps ? ", broken" : "" );
	}
}

// OpenCNC (rules 4; IDA round 22 reader C, 22.7.1 / 22.7.2 item 6, E1) the layer pick with the water (ra3PointLayer) and
// TerrainLogic::getLayerForDestination as 85F8C0 on a map with Red Alert 3 bridges; GGC_RA3_BRIDGE_LAYERPICK_OLD=1: as before
// (the user's replay player1121: a dog under bridge 1 sent to its end over the bank came up through the deck)
Bool Pathfinder::ra3LayerPickOn() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_BRIDGE_LAYERPICK_OLD") ); }

// 85F8C0 (cp27.c 1505-1579): a point's layer: at or under the ground (ground - 1 >= z) the ground's; else the bridge (its
// quadrangle, not over a gap) whose deck is nearest z (|z - deck| - 1 below the best, the ground's |z - ground| first): its
// layer (a bridge with none: the ground). Layer 17's objects: none
Int Pathfinder::ra3PointLayer( const Coord3D &p ) const
{
	if (TheTerrainLogic == nullptr)
		return 1;
	Real g = TheTerrainLogic->getGroundHeight( p.x, p.y );
	// OpenCNC (rules 4; IDA round 22 reader C, 22.7.1, E1: 85F8C0's ground is 85B9D0 = max(height map, the map's water level))
	// the water counts: a unit swimming under a bridge, or a point on the water, is on the ground. STAND-IN: the water's
	// surface where the point is (isUnderwater), not the map's one level (+0x3C; E0 that it is Snow Plow's 200).
	// GGC_RA3_BRIDGE_LAYERPICK_OLD=1: the height map alone, as before
	Real waterZ = 0.0f;
	if (ra3LayerPickOn() && TheTerrainLogic->isUnderwater( p.x, p.y, &waterZ ) && waterZ > g)
		g = waterZ;
	if (g - 1.0f >= p.z)
		return 1;
	Real best = fabs( p.z - g );
	Int L = 1;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
	{
		if (!b->isRA3())
			continue;
		Coord3D q = p;
		if (!b->isPointOnBridge( &q ))
			continue;
		const Real d = fabs( p.z - b->getBridgeHeight( &q, nullptr ) ) - 1.0f;
		if (best > d)
		{
			best = d;
			L = (Int)b->getLayer() >= 2 ? (Int)b->getLayer() : 1;
		}
	}
	return L;
}

// 68D0F0 at the cell's centre: a bridge's layer its deck; the ground's: the water's surface on 1 / 7, else the ground
Real Pathfinder::ra3NodeZ( Int X, Int Y, Int L ) const
{
	const Real x = ((Real)X + 0.5f) * 20.0f, y = ((Real)Y + 0.5f) * 20.0f;
	if (L >= 2)
	{
		Bridge *b = ra3BridgeOfLayer( L );
		if (b != nullptr)
		{
			Coord3D q;
			q.set( x, y, 0.0f );
			return b->getBridgeHeight( &q, nullptr );
		}
	}
	const RA3Cell *c = ra3Cell( X, Y );
	if (c != nullptr && (c->type == 1 || c->type == 7))
	{
		Real wz = 0.0f, gz = 0.0f;
		if (TheTerrainLogic->isUnderwater( x, y, &wz, &gz ))
			return wz;
	}
	return TheTerrainLogic->getGroundHeight( x, y );
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (e6_r30; IDA round 30 A B7.1 / _p1 30.1.1 (f), B _p1 30.2.4; r29 A 29.1.6; E1 + E2, E3: the trace's layer 2 zone 0,
// the ground's 76 and up) the zones of the 20-unit cells, rules 4 (GGC_RA3_ZONE_OLD=1: none; the route searches keep E4's
// regions):
// - a raw zone (cell+8): the bridges' layers 2..15 one each, numbered first (0..13, a layer unused too); the ground's: in each
//   block of 16 x 16 cells the 4-connected parts whose cells are of one class: type, layer, conn, 0x40000, 0x180000, 0x400000
//   alike (698CE0; a door, its conn another, is its own zone). Ours numbered 14 + block x 256 + its label (the numbers only
//   compared: the original's free list not copied);
// - the adjacency (6A0B70): cells side by side in another zone, in the block and across its edges; a block's bridge doors (its
//   ground cells of conn 2..15 and type 0, the bridge not broken: none on a broken one) pair the door's zone with the bridge's;
// - the tables (695C10 / 688F30 / 688FE0) by the surface class: two zones join when of one type and their layers agree (one
//   layer, or one's conn the other's layer, or both conn 17), or (class 1..6) of one layer with both types in the class's set
//   (1 {0, 1, 7}, 2 {1, 7}); level 0 joins in a block only (a bridge's zone alone), level 1 along all the adjacency (a door's
//   zone to its bridge's). Only the classes 0..2 (688C70 on our surfaces, STAND-IN: ours have no CRUSHABLE bits: 3..6
//   never asked); the unit size classes v5 (S+48 / S+49 / S+52) alike for us (0x40000 never set: R31-1);
// - made again: the whole (the cells made, a layer paved: 694DE0 / 699C60 / 863210 / 8632E0) or the dirty blocks (a cell's
//   type or 0x400000 changed: 688ED0 from 6A8EB0 / 6A8E00), before each frame's searches (6A8AB0 -> 6A4430). A dirty block's
//   level 0 made again; level 1 joined again over the whole (the original's part-rebuild gives the same).
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3ZoneOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ZONE_OLD") ); }

// 688C70 on our surfaces (STAND-IN: GROUND 1, WATER 0x82 (shallow and deep), CLIFF 4; RUBBLE out): 1 / 2 / 4 / 0x80 alone 0,
// 0x83 1, 0x82 2, others -666 (-1: 68C950 says 0 for every zone); AIR (-2: 68C950 says 1)
Int Pathfinder::ra3ZoneClass( LocomotorSurfaceTypeMask s )
{
	if ((s & LOCOMOTORSURFACE_AIR) != 0)
		return -2;
	UnsignedInt m = 0;
	if ((s & LOCOMOTORSURFACE_GROUND) != 0)
		m |= 1;
	if ((s & LOCOMOTORSURFACE_WATER) != 0)
		m |= 0x82;
	if ((s & LOCOMOTORSURFACE_CLIFF) != 0)
		m |= 4;
	switch (m)
	{
	case 1: case 2: case 4: case 0x80: return 0;
	case 0x83: return 1;
	case 0x82: return 2;
	default: return -1;
	}
}

// (e7_surf; r29 A 29.1.6 / pf28.c 688C70, E1) on Red Alert 3's surface bits: AIR (8): -2 (68C950: 1, one zone); m = bits &
// 0x687: 1 / 2 / 4 / 0x80 alone 0, 0x83 1, 0x82 2, 0x201 3, 0x283 4, 0x601 5, 0x683 6, others -1 (-666: 68C950 says 0)
Int Pathfinder::ra3ZoneClassMask( UnsignedInt s )
{
	if ((s & 8) != 0)
		return -2;
	switch (s & 0x687)
	{
	case 1: case 2: case 4: case 0x80: return 0;
	case 0x83: return 1;
	case 0x82: return 2;
	case 0x201: return 3;
	case 0x283: return 4;
	case 0x601: return 5;
	case 0x683: return 6;
	default: return -1;
	}
}

Int Pathfinder::ra3ZoneRoot( Int level, Int cls, Int zone ) const
{
	if (cls == -2)
		return 1;
	if (cls < 0 || !m_ra3ZoneBuilt)
		return 0;
	if ((level & 1) != 0)
	{
		if (ra3ZL1Lazy())
		{
			// (GZ1) the class's table when first asked (from outside the logic's update: not made, the zone itself)
			const Int k = cls > 6 ? 0 : cls;
			if (m_ra3ZL1Dirty[k])
			{
				if (!ra3ZoneMayBuild())
					return zone;
				const_cast<Pathfinder *>( this )->ra3ZoneEnsureClass( k );
			}
		}
		else if (m_ra3ZLevel1Dirty)
			const_cast<Pathfinder *>( this )->ra3ZoneLevel1();	// (e7_surf: made when first asked; the zones change only before the frame's searches)
	}
	const std::vector<Int> &par = m_ra3ZPar[level & 1][cls > 6 ? 0 : cls];
	if (zone < 0 || zone >= (Int)par.size())
		return zone;
	return par[(size_t)zone];
}

Int Pathfinder::ra3Zone0( Int cls, Int X, Int Y ) const
{
	const RA3Cell *g = ra3Cell( X, Y );
	return ra3ZoneRoot( 0, cls, g != nullptr ? g->zone : -1 );
}

Bool Pathfinder::ra3ZoneBlockPortal( Int bx, Int by ) const
{
	if (!m_ra3ZoneBuilt || bx < 0 || by < 0 || bx >= m_ra3ZBX || by >= m_ra3ZBY)
		return FALSE;
	return !m_ra3ZBlocks[(size_t)(by * m_ra3ZBX + bx)].portals.empty();
}

void Pathfinder::ra3ZoneMarkCell( Int X, Int Y )
{
	if (!m_ra3ZoneBuilt || m_ra3ZBlocks.empty() || X < 0 || Y < 0 || X / 16 >= m_ra3ZBX || Y / 16 >= m_ra3ZBY)
	{
		m_ra3ZoneFull = TRUE;
		return;
	}
	m_ra3ZBlocks[(size_t)((Y / 16) * m_ra3ZBX + X / 16)].dirty = TRUE;
	m_ra3ZoneSome = TRUE;
}

static UnsignedInt ra3ZoneKeyOf( const Pathfinder::RA3Cell &c )
{
	return (UnsignedInt)(c.type & 15) | ((UnsignedInt)(c.layer & 63) << 4) | ((UnsignedInt)(c.conn & 63) << 10)
		| ((c.flags & 0x40000) != 0 ? 0x10000u : 0u) | (((c.flags >> 19) & 3u) << 17) | ((c.flags & 0x400000) != 0 ? 0x80000u : 0u);
}

// 695C10 / 688FE0's join of two zones for the surface class k
// (P-E PF-14, the coordinator 11-18; DEFERRED 161, r33_static_zone_p2.md 6-12 / r33_static_zone.md 3.2, E2 695CAF-695D9A)
// 695C10 joins two zones of the same type with the layers agreeing for k = 0 only; for k >= 1 by "(the same layer, or the
// same type with the layers agreeing) and both types in k's set". Ours joined the same type for every k. Rules 4 (the
// zones are); GGC_RA3_ZONE_JOIN_OLD=1: as before
static Bool ra3ZoneJoinOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ZONE_JOIN_OLD") ); }
static Bool ra3ZoneJoin( Int k, UnsignedInt ka, UnsignedInt kc )
{
	const UnsignedInt ta = ka & 15, tc = kc & 15, la = (ka >> 4) & 63, lc = (kc >> 4) & 63, ca = (ka >> 10) & 63, cc = (kc >> 10) & 63;
	const Bool sameType = ta == tc && (la == lc || ca == lc || cc == la || (ca == 17 && cc == 17));
	if (sameType && (k < 1 || ra3ZoneJoinOld()))
		return TRUE;
	if (k >= 1 && (la == lc || sameType))
	{
		// the class's types (688F30): 1 {0, 1, 7}, 2 {1, 7}, 3 {0, 9}, 4 {0, 1, 7, 9}, 5 {0, 9, 10}, 6 {0, 1, 7, 9, 10}
		static const UnsignedInt SETS[7] = { 0, 0x83, 0x82, 0x201, 0x283, 0x601, 0x683 };
		const UnsignedInt set = SETS[k > 6 ? 0 : k];
		return ta < 16 && tc < 16 && ((set >> ta) & 1) != 0 && ((set >> tc) & 1) != 0;
	}
	return FALSE;
}

// (B4 item 2, the coordinator 11-17; IDA round 33 R33-04, r33_static_zone_p2.md 1.1, E2 689130-6891D5) 689130(class record,
// the edge cell, the neighbour cell): AIR (+0 & 8) -> 1; k = 688C70(+0) < 0 -> 0; the cells' raw zones ze / za (cell +8);
// v5 = (+8 >= 0 ? +8 + 1 : 0) + (+4 ? 1 : 0) + (+5 ? 2 : 0), and for v5 2 / 3 a zone with bit 16 (cell bit 18, 0x40000) -> 0
// (the edge's first, then the neighbour's); then 688F30(k, ze) && 688F30(k, za) && 688FE0(k, ze, za): 688F30 the zone's type
// in k's set (1 {0, 1, 7}, 2 {1, 7}, 3 {0, 9}, 4 {0, 1, 7, 9}, 5 {0, 9, 10}, 6 {0, 1, 7, 9, 10}; k 0 or others: any);
// 688FE0 the same type with the layers agreeing -> 1, else k 0 -> 0, k >= 1: the same layer and the neighbour's (b's) type in
// k's set. A zone's dword is its cells' (ra3ZoneKeyOf). STAND-IN: v5 taken as 0 (ours have no unit size class: the class
// record's +4 / +5 / +8 not kept; the bit 0x40000 is never set in our cells, R31-1, so the test would not fire either)
static Bool ra3Link689130( Int k, const Pathfinder::RA3Cell *e, const Pathfinder::RA3Cell *a )
{
	if (k == -2)
		return TRUE;	// (AIR)
	if (k < 0 || e == nullptr || a == nullptr)
		return FALSE;
	static const UnsignedInt SETS[7] = { 0xFFFFu, 0x83, 0x82, 0x201, 0x283, 0x601, 0x683 };
	const UnsignedInt set = SETS[k > 6 ? 0 : k];
	const UnsignedInt ke = ra3ZoneKeyOf( *e ), ka = ra3ZoneKeyOf( *a );
	const UnsignedInt te = ke & 15, ta = ka & 15;
	if (k >= 1 && k <= 6 && (((set >> te) & 1) == 0 || ((set >> ta) & 1) == 0))
		return FALSE;	// (688F30 on each)
	const UnsignedInt le = (ke >> 4) & 63, la = (ka >> 4) & 63, ce = (ke >> 10) & 63, ca = (ka >> 10) & 63;
	if (te == ta && (le == la || ce == la || ca == le || (ce == 17 && ca == 17)))
		return TRUE;	// (688FE0: one type, the layers agreeing)
	if (k < 1 || k > 6)
		return FALSE;
	return le == la && ((set >> ta) & 1) != 0;
}

static Int ra3ZFind( std::vector<Int> &par, Int a )
{
	while (par[(size_t)a] != a)
	{
		par[(size_t)a] = par[(size_t)par[(size_t)a]];
		a = par[(size_t)a];
	}
	return a;
}
static void ra3ZUnion( std::vector<Int> &par, Int a, Int b )
{
	a = ra3ZFind( par, a );
	b = ra3ZFind( par, b );
	if (a < b)
		par[(size_t)b] = a;
	else if (b < a)
		par[(size_t)a] = b;
}

// 698CE0 over block b: its raw zones, the adjacency in it, its bridge doors, its level 0
void Pathfinder::ra3ZoneLabelBlock( Int b )
{
	RA3ZBlock &blk = m_ra3ZBlocks[(size_t)b];
	const Int bx = b % m_ra3ZBX, by = b / m_ra3ZBX;
	const Int x0 = std::max( bx * 16, m_ra3X0 ), y0 = std::max( by * 16, m_ra3Y0 );
	const Int x1 = std::min( bx * 16 + 15, m_ra3X1 ), y1 = std::min( by * 16 + 15, m_ra3Y1 );
	const Int base = 14 + b * 256;
	blk.adj.clear();
	blk.portals.clear();
	for (Int q = 0; q < 256; ++q)
		m_ra3ZKey[(size_t)(base + q)] = 0xFFFFFFFFu;
	if (x0 > x1 || y0 > y1)
		return;
	for (Int Y = y0; Y <= y1; ++Y)
		for (Int X = x0; X <= x1; ++X)
			ra3CellW( X, Y )->zone = -1;
	Int label = 0;
	std::vector<Int> stack;
	for (Int Y = y0; Y <= y1; ++Y)
		for (Int X = x0; X <= x1; ++X)
		{
			RA3Cell &s = *ra3CellW( X, Y );
			if (s.zone >= 0)
				continue;
			const UnsignedInt key = ra3ZoneKeyOf( s );
			const Int z = base + label++;
			m_ra3ZKey[(size_t)z] = key;
			s.zone = z;
			stack.push_back( X );
			stack.push_back( Y );
			while (!stack.empty())
			{
				const Int cy = stack.back(); stack.pop_back();
				const Int cx = stack.back(); stack.pop_back();
				const Int nx[4] = { cx - 1, cx + 1, cx, cx }, ny[4] = { cy, cy, cy - 1, cy + 1 };
				for (Int k = 0; k < 4; ++k)
				{
					if (nx[k] < x0 || nx[k] > x1 || ny[k] < y0 || ny[k] > y1)
						continue;
					RA3Cell &n = *ra3CellW( nx[k], ny[k] );
					if (n.zone >= 0 || ra3ZoneKeyOf( n ) != key)
						continue;
					n.zone = z;
					stack.push_back( nx[k] );
					stack.push_back( ny[k] );
				}
			}
		}
	for (Int Y = y0; Y <= y1; ++Y)
		for (Int X = x0; X <= x1; ++X)
		{
			const RA3Cell &s = *ra3CellW( X, Y );
			if (X < x1 && ra3CellW( X + 1, Y )->zone != s.zone)
			{
				blk.adj.push_back( std::min( s.zone, ra3CellW( X + 1, Y )->zone ) );
				blk.adj.push_back( std::max( s.zone, ra3CellW( X + 1, Y )->zone ) );
			}
			if (Y < y1 && ra3CellW( X, Y + 1 )->zone != s.zone)
			{
				blk.adj.push_back( std::min( s.zone, ra3CellW( X, Y + 1 )->zone ) );
				blk.adj.push_back( std::max( s.zone, ra3CellW( X, Y + 1 )->zone ) );
			}
			if (s.conn >= 2 && s.conn <= 15 && s.type == 0)
			{
				Bridge *br = ra3BridgeOfLayer( s.conn );
				if (br != nullptr && !br->ra3Gaps().empty())
					continue;	// (85B5C0: a broken bridge has no doors)
				Bool had = FALSE;
				for (size_t q = 0; q + 1 < blk.portals.size(); q += 2)
					if (blk.portals[q] == s.zone && blk.portals[q + 1] == s.conn - 2)
						had = TRUE;
				if (!had)
				{
					blk.portals.push_back( s.zone );
					blk.portals.push_back( s.conn - 2 );
				}
			}
		}
	for (Int k = 0; k < 7; ++k)
	{
		std::vector<Int> &par = m_ra3ZPar[0][k];
		for (Int q = 0; q < 256; ++q)
			par[(size_t)(base + q)] = base + q;
		for (size_t q = 0; q + 1 < blk.adj.size(); q += 2)
			if (ra3ZoneJoin( k, m_ra3ZKey[(size_t)blk.adj[q]], m_ra3ZKey[(size_t)blk.adj[q + 1]] ))
				ra3ZUnion( par, blk.adj[q], blk.adj[q + 1] );
		for (Int q = 0; q < 256; ++q)
			par[(size_t)(base + q)] = ra3ZFind( par, base + q );
	}
}

// 6A0B70 across block b's right and top edges
void Pathfinder::ra3ZoneEdges( Int b )
{
	if (b < 0 || b >= (Int)m_ra3ZBlocks.size())
		return;
	RA3ZBlock &blk = m_ra3ZBlocks[(size_t)b];
	blk.edge.clear();
	const Int bx = b % m_ra3ZBX, by = b / m_ra3ZBX;
	const Int x0 = std::max( bx * 16, m_ra3X0 ), y0 = std::max( by * 16, m_ra3Y0 );
	const Int x1 = std::min( bx * 16 + 15, m_ra3X1 ), y1 = std::min( by * 16 + 15, m_ra3Y1 );
	if (x0 > x1 || y0 > y1)
		return;
	if (x1 == bx * 16 + 15 && x1 < m_ra3X1)
		for (Int Y = y0; Y <= y1; ++Y)
		{
			const Int a = ra3CellW( x1, Y )->zone, c = ra3CellW( x1 + 1, Y )->zone;
			if (a != c)
			{
				blk.edge.push_back( std::min( a, c ) );
				blk.edge.push_back( std::max( a, c ) );
			}
		}
	if (y1 == by * 16 + 15 && y1 < m_ra3Y1)
		for (Int X = x0; X <= x1; ++X)
		{
			const Int a = ra3CellW( X, y1 )->zone, c = ra3CellW( X, y1 + 1 )->zone;
			if (a != c)
			{
				blk.edge.push_back( std::min( a, c ) );
				blk.edge.push_back( std::max( a, c ) );
			}
		}
}

namespace { struct RA3ZoneBuildTime	// (c51, reads only) a zone build's time for -perfReport
{
	Int which; Int64 t0;
	explicit RA3ZoneBuildTime(Int w) : which(w), t0(PerfStats::g_enabled ? PerfStats::now() : 0) {}
	~RA3ZoneBuildTime() { if (t0 != 0) PerfStats::zoneBuild(which, PerfStats::now() - t0); }
}; }
void Pathfinder::ra3ZoneRebuild()
{
	const Bool on = ra3Rules4Game() && !ra3ZoneOld() && !m_ra3Cells.empty() && m_ra3X0 >= 0 && m_ra3Y0 >= 0;
	if (!on)
	{
		m_ra3ZoneFull = m_ra3ZoneSome = FALSE;
		return;
	}
	const Int zbx = m_ra3X1 / 16 + 1, zby = m_ra3Y1 / 16 + 1;
	const Bool full = m_ra3ZoneFull || !m_ra3ZoneBuilt || zbx != m_ra3ZBX || zby != m_ra3ZBY;
	if (!full && !m_ra3ZoneSome)
		return;
	RA3ZoneBuildTime buildTime(PerfStats::ZB_RA3_REBUILD);	// (c51, reads only)
	const Int nb = zbx * zby, nz = 14 + nb * 256;
	if (full)
	{
		m_ra3ZBX = zbx;
		m_ra3ZBY = zby;
		m_ra3ZBlocks.assign( (size_t)nb, RA3ZBlock() );
		for (Int b = 0; b < nb; ++b)
			m_ra3ZBlocks[(size_t)b].dirty = TRUE;
		m_ra3ZKey.assign( (size_t)nz, 0xFFFFFFFFu );
		for (Int l = 0; l < 2; ++l)
			for (Int k = 0; k < 7; ++k)
			{
				m_ra3ZPar[l][k].resize( (size_t)nz );
				for (Int z = 0; z < nz; ++z)
					m_ra3ZPar[l][k][(size_t)z] = z;
			}
		// 688730: each layer's zone (its record's +44, each of its cells' +8)
		for (Int L = 2; L <= 15; ++L)
		{
			m_ra3ZKey[(size_t)(L - 2)] = (UnsignedInt)L << 4;
			for (size_t q = 0; q < m_ra3Layer[L].cells.size(); ++q)
				m_ra3Layer[L].cells[q].zone = L - 2;
		}
	}
	std::vector<Int> dirty;
	for (Int b = 0; b < nb; ++b)
		if (m_ra3ZBlocks[(size_t)b].dirty)
			dirty.push_back( b );
	for (size_t q = 0; q < dirty.size(); ++q)
		ra3ZoneLabelBlock( dirty[q] );
	std::vector<UnsignedByte> edgeAgain( (size_t)nb, 0 );
	for (size_t q = 0; q < dirty.size(); ++q)
	{
		const Int b = dirty[q], bx = b % zbx, by = b / zbx;
		edgeAgain[(size_t)b] = 1;
		if (bx > 0)
			edgeAgain[(size_t)(b - 1)] = 1;
		if (by > 0)
			edgeAgain[(size_t)(b - zbx)] = 1;
	}
	for (Int b = 0; b < nb; ++b)
		if (edgeAgain[(size_t)b])
			ra3ZoneEdges( b );
	m_ra3ZLevel1Dirty = TRUE;	// (e7_surf: level 1 made when first asked, ra3ZoneLevel1)
	for (Int k = 0; k < 7; ++k)
		m_ra3ZL1Dirty[k] = m_ra3ZL1HDirty[k] = TRUE;	// (GZ1: each part when first asked)
	m_ra3ZHumanDirty = m_ra3ZAuxDirty = TRUE;
	for (size_t q = 0; q < dirty.size(); ++q)
		m_ra3ZBlocks[(size_t)dirty[q]].dirty = FALSE;
	m_ra3ZoneFull = m_ra3ZoneSome = FALSE;
	m_ra3ZoneBuilt = TRUE;
	if (getenv( "GGC_RA3_ZONELOG" ) != nullptr)	// (diagnosis only: prints)
	{
		Int nzUsed = 0;
		for (Int z = 0; z < nz; ++z)
			nzUsed += m_ra3ZKey[(size_t)z] != 0xFFFFFFFFu;
		fprintf( stderr, "[g20zone] f%u: %s, %d blocks again, %d zones\n", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0,
			full ? "whole" : "blocks", (Int)dirty.size(), nzUsed );
	}
}

// (e7_surf) the zones' level 1 (695C10 (1, ...) along the adjacency), all the classes, when first asked after the zones were
// made again: the same tables as making it with them (nothing else changes the zones between)
void Pathfinder::ra3ZoneLevel1()
{
	RA3ZoneBuildTime buildTime(PerfStats::ZB_RA3_LEVEL1);	// (c51, reads only)
	m_ra3ZLevel1Dirty = FALSE;
	// (GZ1) its three parts in their order, as before
	for (Int k = 0; k < 7; ++k)
		ra3ZoneLevel1Class( k );
	ra3ZoneHumanScan();
	for (Int k = 0; k < 7; ++k)
		ra3ZoneLevel1Human( k );
	{
		RA3ZoneBuildTime auxTime(PerfStats::ZB_RA3_AUX);	// (c51, reads only)
		ra3ZoneAux();
	}
	for (Int k = 0; k < 7; ++k)
		m_ra3ZL1Dirty[k] = m_ra3ZL1HDirty[k] = FALSE;
	m_ra3ZHumanDirty = m_ra3ZAuxDirty = FALSE;
}

// (GZ1) a class's level-1 table: ra3ZoneLevel1's first part, unchanged
void Pathfinder::ra3ZoneLevel1Class( Int k )
{
	const Int nb = (Int)m_ra3ZBlocks.size(), nz = (Int)m_ra3ZKey.size();
	{
		std::vector<Int> &par = m_ra3ZPar[1][k];
		if ((Int)par.size() != nz)
			par.resize( (size_t)nz );
		for (Int z = 0; z < nz; ++z)
			par[(size_t)z] = z;
		for (Int b = 0; b < nb; ++b)
		{
			const RA3ZBlock &blk = m_ra3ZBlocks[(size_t)b];
			const std::vector<Int> *lists[3] = { &blk.adj, &blk.edge, &blk.portals };
			for (Int l = 0; l < 3; ++l)
				for (size_t q = 0; q + 1 < lists[l]->size(); q += 2)
				{
					const Int a = (*lists[l])[q], c = (*lists[l])[q + 1];
					if (a >= 0 && c >= 0 && ra3ZoneJoin( k, m_ra3ZKey[(size_t)a], m_ra3ZKey[(size_t)c] ))
						ra3ZUnion( par, a, c );
				}
		}
		for (Int z = 0; z < nz; ++z)
			par[(size_t)z] = ra3ZFind( par, z );
	}
}

// (GZ1) whether some zone has 0x40000: ra3ZoneLevel1's second part's scan, unchanged
void Pathfinder::ra3ZoneHumanScan()
{
	const Int nz = (Int)m_ra3ZKey.size();
	// (S2, e22_reach; r31 A _p1 A / E, 695C10 at level 1, E1) the human tier (tiers 2 / 3: a zone of 0x40000, key bit 16, joins
	// nothing): made only when some zone has it; while none does (0x40000 is never set on our cells, R31-1) it is the
	// non-human's table, the same answers (m_ra3ZHumanSame). Later: HUMAN_ONLY into +0x98 (the B list) makes it differ
	Bool anyHuman = FALSE;
	for (Int z = 0; z < nz && !anyHuman; ++z)
		anyHuman = m_ra3ZKey[(size_t)z] != 0xFFFFFFFFu && (m_ra3ZKey[(size_t)z] & 0x10000u) != 0;
	m_ra3ZHumanSame = !anyHuman;
}

// (GZ1) a class's human-tier table: ra3ZoneLevel1's second part, unchanged (none while no zone has 0x40000)
void Pathfinder::ra3ZoneLevel1Human( Int k )
{
	const Int nb = (Int)m_ra3ZBlocks.size(), nz = (Int)m_ra3ZKey.size();
	const Bool anyHuman = !m_ra3ZHumanSame;
	{
		std::vector<Int> &par = m_ra3ZParH[k];
		if (!anyHuman)
		{
			par.clear();
			return;
		}
		par.resize( (size_t)nz );
		for (Int z = 0; z < nz; ++z)
			par[(size_t)z] = z;
		for (Int b = 0; b < nb; ++b)
		{
			const RA3ZBlock &blk = m_ra3ZBlocks[(size_t)b];
			const std::vector<Int> *lists[3] = { &blk.adj, &blk.edge, &blk.portals };
			for (Int l = 0; l < 3; ++l)
				for (size_t q = 0; q + 1 < lists[l]->size(); q += 2)
				{
					const Int a = (*lists[l])[q], c = (*lists[l])[q + 1];
					if (a < 0 || c < 0)
						continue;
					const UnsignedInt ka = m_ra3ZKey[(size_t)a], kc = m_ra3ZKey[(size_t)c];
					if (((ka | kc) & 0x10000u) == 0 && ra3ZoneJoin( k, ka, kc ))
						ra3ZUnion( par, a, c );
				}
		}
		for (Int z = 0; z < nz; ++z)
			par[(size_t)z] = ra3ZFind( par, z );
	}
}

// (GZ1) the two extra tables: ra3ZoneLevel1's third part, unchanged
void Pathfinder::ra3ZoneAux()
{
	const Int nb = (Int)m_ra3ZBlocks.size(), nz = (Int)m_ra3ZKey.size();
	// the two extra tables (695C10's level-1 branch, its end: one layer and both types in {0, 4} -> +85140, in {0, 1, 4, 7} ->
	// +85160): the terrain's zones taking a structure's cells for open (Generals' terrain equivalents)
	m_ra3ZT140.resize( (size_t)nz );
	m_ra3ZT160.resize( (size_t)nz );
	for (Int z = 0; z < nz; ++z)
		m_ra3ZT140[(size_t)z] = m_ra3ZT160[(size_t)z] = z;
	for (Int b = 0; b < nb; ++b)
	{
		const RA3ZBlock &blk = m_ra3ZBlocks[(size_t)b];
		const std::vector<Int> *lists[3] = { &blk.adj, &blk.edge, &blk.portals };
		for (Int l = 0; l < 3; ++l)
			for (size_t q = 0; q + 1 < lists[l]->size(); q += 2)
			{
				const Int a = (*lists[l])[q], c = (*lists[l])[q + 1];
				if (a < 0 || c < 0 || m_ra3ZKey[(size_t)a] == 0xFFFFFFFFu || m_ra3ZKey[(size_t)c] == 0xFFFFFFFFu)
					continue;
				const UnsignedInt ka = m_ra3ZKey[(size_t)a], kc = m_ra3ZKey[(size_t)c];
				const UnsignedInt ta = ka & 15, tc = kc & 15, la = (ka >> 4) & 63, lc = (kc >> 4) & 63;
				if (la != lc)
					continue;
				if ((ta == 0 || ta == 4) && (tc == 0 || tc == 4))
					ra3ZUnion( m_ra3ZT140, a, c );
				const UnsignedInt set = 0x93u;	// {0, 1, 4, 7}
				if (ta < 16 && tc < 16 && ((set >> ta) & 1) != 0 && ((set >> tc) & 1) != 0)
					ra3ZUnion( m_ra3ZT160, a, c );
			}
	}
	for (Int z = 0; z < nz; ++z)
	{
		m_ra3ZT140[(size_t)z] = ra3ZFind( m_ra3ZT140, z );
		m_ra3ZT160[(size_t)z] = ra3ZFind( m_ra3ZT160, z );
	}
}

//-------------------------------------------------------------------------------------------------
// (GZ1, the coordinator 11-15: a pure optimization; GGC_RA3_ZL1_LAZY_OLD=1: level 1 all at once when first asked, as before)
// Level 1 by part, each when a logic path first asks for it. The same tables as before: a part's only inputs are the blocks'
// adjacency, edges and doors and the zones' keys (m_ra3ZBlocks' adj / edge / portals, m_ra3ZKey), which only ra3ZoneRebuild
// writes (ra3ZoneLabelBlock, ra3ZoneEdges), at the head of the pathfind queue's processing; it marks every part dirty as it
// ends. So a part made at any moment before the next rebuild is the one made right after the rebuild: the moment does not
// matter, nor which machine asks first. A cell's change (a structure placed or gone: ra3ClassifyObject; a bridge broken or
// mended; the cells made: ra3BuildCells) only marks its block (ra3ZoneMarkCell: m_ra3ZoneSome / Full) and changes no input
// until that rebuild. Determinism: a part is made only inside the logic's update (GameLogic::isInGameLogicUpdate); asked from
// anywhere else (a client's own query) it is not made and the answer is the zone itself (no joining: "not reached"), counted
// ("summary zonebuilds ... nonlogic", must be 0)
// OpenCNC (rules 4, E161 12-06, the playtest's issue 1: PT6-1; the user's 12-06 leave, through the coordinator, to lift the 11-15 "the
// interface makes no table") but for the interface's reach query (RA3UiZoneScope, CommandXlat's ra3SelectionCanReach): asked outside
// the logic's update, the part is made then too, the same part as above (made at another moment), counted apart ("summary zoneui
// uibuild"). Making one draws no random value, writes only the tables and their dirty flags (neither saved nor in the CRC: xfer /
// crc have no zone) and is the same for every tier (the human tier's and the computers'); before, the zone itself answered ("not
// reached" between blocks: the forbidden cursor, the order not sent). GGC_RA3_UI_ZONEBUILD_OLD=1: as before (no scope)
static Int s_ra3UiZoneBuild = 0;
Pathfinder::RA3UiZoneScope::RA3UiZoneScope( Bool on ) : m_on( on )
{
	if (m_on)
		++s_ra3UiZoneBuild;
}

Pathfinder::RA3UiZoneScope::~RA3UiZoneScope()
{
	if (m_on)
		--s_ra3UiZoneBuild;
}

Bool Pathfinder::ra3ZL1Lazy() { return !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ZL1_LAZY_OLD") ); }

Bool Pathfinder::ra3ZoneMayBuild() const
{
	if (TheGameLogic != nullptr && TheGameLogic->isInGameLogicUpdate())
		return TRUE;
	// (E161 12-06, PT6-1) the interface's reach query (RA3UiZoneScope): made now, counted apart
	if (s_ra3UiZoneBuild > 0 && ra3Rules4Game())
	{
		PerfStats::count( PerfStats::CNT_ZONE_UIBUILD );
		return TRUE;
	}
	PerfStats::count( PerfStats::CNT_ZONE_NONLOGIC );
	static Int s_told = 0;
	if (s_told++ < 3)
		fprintf( stderr, "[ra3zone] a level-1 table asked for outside the logic's update: not made\n" );
	return FALSE;
}

void Pathfinder::ra3ZoneEnsureClass( Int k )
{
	RA3ZoneBuildTime buildTime(PerfStats::ZB_RA3_LEVEL1);	// (c51, reads only: one class)
	ra3ZoneLevel1Class( k );
	m_ra3ZL1Dirty[k] = FALSE;
}

void Pathfinder::ra3ZoneEnsureHuman( Int k )
{
	if (m_ra3ZHumanDirty)
	{
		ra3ZoneHumanScan();
		m_ra3ZHumanDirty = FALSE;
	}
	if (m_ra3ZL1HDirty[k])
	{
		ra3ZoneLevel1Human( k );
		m_ra3ZL1HDirty[k] = FALSE;
	}
}

void Pathfinder::ra3ZoneEnsureAux()
{
	RA3ZoneBuildTime auxTime(PerfStats::ZB_RA3_AUX);	// (c51, reads only)
	ra3ZoneAux();
	m_ra3ZAuxDirty = FALSE;
}

Int Pathfinder::ra3ZoneRootH( Int level, Int cls, Int zone, Bool human ) const
{
	if (!human || (level & 1) == 0 || cls < 0 || cls > 6)
		return ra3ZoneRoot( level, cls, zone );
	if (ra3ZL1Lazy())
	{
		// (GZ1) the scan, then the class's human table, when first asked (outside the logic's update: the zone itself)
		if (m_ra3ZHumanDirty || m_ra3ZL1HDirty[cls])
		{
			if (!ra3ZoneMayBuild())
				return zone;
			const_cast<Pathfinder *>( this )->ra3ZoneEnsureHuman( cls );
		}
	}
	else if (m_ra3ZLevel1Dirty)
		const_cast<Pathfinder *>( this )->ra3ZoneLevel1();
	if (m_ra3ZHumanSame || !m_ra3ZoneBuilt)
		return ra3ZoneRoot( level, cls, zone );
	const std::vector<Int> &par = m_ra3ZParH[cls];
	if (zone < 0 || zone >= (Int)par.size())
		return zone;
	return par[(size_t)zone];
}

// 68C8E0 (E2): no zone -> 0; GROUND: with WATER the +85160 table's root, else the +85140 table's; no GROUND: up the +85140 table's
// parents to its root (the same root: ours are flattened)
Int Pathfinder::ra3ZoneTZ( Int zone, UnsignedInt mask ) const
{
	if (zone < 0)
		return 0;
	if (ra3ZL1Lazy())
	{
		// (GZ1) the two extra tables when first asked (outside the logic's update: the zone itself)
		if (m_ra3ZAuxDirty)
		{
			if (!ra3ZoneMayBuild())
				return zone;
			const_cast<Pathfinder *>( this )->ra3ZoneEnsureAux();
		}
	}
	else if (m_ra3ZLevel1Dirty)
		const_cast<Pathfinder *>( this )->ra3ZoneLevel1();
	const std::vector<Int> &tab = ((mask & 1) != 0 && (mask & 2) != 0) ? m_ra3ZT160 : m_ra3ZT140;
	if (zone >= (Int)tab.size())
		return zone;
	return tab[(size_t)zone];
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (S1, e22_reach; IDA round 31 A _p1 B (6AF3A0, r29 hp29.c 1458-1683) / C (6AC480) / D (68B050), the coordinator 11-15)
// Point_findChain: can obj get from `from` to `to`; the codes in 6AF3A0's order:
//  6 no grid; 2 immobile (IMMOBILE / IMMOBILE_ALLOW_ROTATE) or no surface in the low byte's 0x8F; 4 no locomotor set (nor an AI) or
//  no object to ask whether its player is human; 5 a surface mask 688C70 knows no class for (AIR passes); 7 the start's cell one it
//  may not stand on (69BAB0: the cell by truncation, no clamp; 696FC0 = ra3G20GateC with the surface mask); 1 the goal's cell a
//  cliff (not for the air) or one it may not stand on; 0 the two cells' level-1 zones the same (68F0B0: the cells clamped to the
//  grid; when either cell is a structure's (type 4) both are TZ(L1(TZ(zone)))); 8 / 9 the goal / the start on a bridge (2..15)
//  with a broken stretch (85E240: the first bridge whose quad holds the point; 85B5C0: ra3Gaps not empty) one of whose ends'
//  ground cells is in the other end's zone; else 6AC480 (another way between the zones through the connectors of CE8F64:
//  STAND-IN, we have none of them: never) -> 1 (detail 13); no object -> 1. Every zone query at level 1, by the tier (human:
//  the controlling player a human; ra3ZoneRootH). Code 3 comes only from 6AFAE0 (to an object): not here
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3ReachZonesOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_REACH_ZONES_OLD") ); }

//-------------------------------------------------------------------------------------------------
// OpenCNC (GZ2, rules 4 without Generals' zones, step 2; the coordinator 11-15) the quick reach tests the original makes with
// 6AF940 (6AF3A0 + 68B050): ra3QuickReach for an object (adjustDestination's checkForAdjust, adjustToPossibleDestination's
// checkForPossible, the crush test 75CE20), each with the ignore the original's 6AF940 callers pass, 0 (6B0180, 6B0420, 75CD30,
// the scripts' 57EDC0 ...: r31 fc31.c). Kept on Generals' zones (GZ4: computed only when one of them asks), with no original
// 6AF940 call to follow: our AI's own question (RA3AIPlayer::findPath, a way for a kind of unit from its base to an enemy's
// buildings: its points are valid on our 10-unit cells, and for a ship by a shore or a yard the 20-unit cell under it is land, a
// cliff or a structure's, so Red Alert 3's zones said "no way" for ships: ai2 failed, e26e) and the partition's "a place it can
// get to" (DockUpdate's approach positions, our stand-in for the dock's bones: the dock package).
// GGC_RA3_GZ_QUICK_OLD=1, or not rules 4: Generals' zones' quick path, as before
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3GZQuickNew() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_GZ_QUICK_OLD") ); }

//-------------------------------------------------------------------------------------------------
// OpenCNC (GZ5 step 1 A, rules 4 without Generals' zones; the coordinator 11-16) RA3AIPlayer::findPath (our AI's question: a
// way for a kind of unit from its base to an enemy's buildings) on Red Alert 3's zones. GZ2 left it on Generals' zones: its
// points are nearestValid's on our 10-unit cells, and for a ship by a shore or in a yard the 20-unit cell under such a point is
// land, a cliff or a structure's, so 6AF3A0 said 1 (the goal cell not one to stand on) for ships (ai2 failed, e26e). Here each
// point first goes to the nearest 20-unit cell the kind may stand on (69BAB0's test, ignore 0), out to the same 1500 the 10-unit
// search uses; then 6AF3A0 (ra3PointFindChainCore: no object, the locomotor's surfaces as ra3PointFindChain makes its mask
// without one, its class (688C70), not human) and 68B050's reached. STAND-IN: RA3AIPlayer is ours (the original AI's question
// is not known) and so is the spiral. GGC_RA3_AI_REACH_OLD=1, or not rules 4: Generals' zones' quick path, as before
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3AIReachNew() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_AI_REACH_OLD") ); }

//-------------------------------------------------------------------------------------------------
// OpenCNC (GZ5 step 1 B, rules 4 without Generals' zones; the coordinator 11-16) the contact weapon's spot: the contact weapon's
// attack asks AIUpdateInterface::isPathAvailable (AIUpdate.cpp) and the partition's findPositionAround its quick path (its last
// rules-4 user after the dock package: a contact weapon's spot, Generals' dozers): both by 6AF940 (ra3QuickReach: the object,
// ignore 0, as GZ2's) under rules 4. STAND-IN: how the original's contact weapon finds its spot is not known (a round 32
// question). GGC_RA3_GZ_QUICK2_OLD=1, or not rules 4: Generals' zones' quick path, as before
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3GZQuick2New() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_GZ_QUICK2_OLD") ); }

Bool Pathfinder::ra3NearestStand20( LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, const Coord3D &p, Real radius,
	Coord3D &out ) const
{
	if (m_ra3Cells.empty())
		return FALSE;
	const Int X0 = (Int)(p.x * 0.05f), Y0 = (Int)(p.y * 0.05f);
	const Int R = (Int)ceilf( radius * 0.05f );
	Real best = -1.0f;
	for (Int r = 0; r <= R; ++r)
	{
		// a cell of ring r is at least (r - 0.5) cells from p: no nearer one beyond
		if (best >= 0.0f && (r - 0.5f) * 20.0f > best)
			break;
		for (Int dy = -r; dy <= r; ++dy)
			for (Int dx = -r; dx <= r; ++dx)
			{
				if (dx != -r && dx != r && dy != -r && dy != r)
					continue;
				const Int X = X0 + dx, Y = Y0 + dy;
				if (!ra3In( X, Y ))
					continue;
				Coord3D at;
				at.x = 20.0f * X + 10.0f;
				at.y = 20.0f * Y + 10.0f;
				at.z = p.z;
				const Real d = sqrtf( (at.x - p.x) * (at.x - p.x) + (at.y - p.y) * (at.y - p.y) );
				if (d > radius || (best >= 0.0f && d >= best))
					continue;
				const Int L = ra3LayersActive() ? ra3PointLayer( at ) : 1;
				if (ra3G20GateC( ra3CellL( L, X, Y ), INVALID_ID, surfaces, mask ) != 0)	// 69BAB0
					continue;
				best = d;
				out = at;
			}
	}
	return best >= 0.0f;
}

Bool Pathfinder::ra3AIReach( const PathfindLocoProps &set, const Coord3D &from, const Coord3D &to ) const
{
	if (m_ra3Cells.empty() || !m_ra3ZoneBuilt)
		return FALSE;	// (6AF3A0's 6)
	const LocomotorSurfaceTypeMask surfaces = set.getValidSurfaces();
	const UnsignedInt mask = ((surfaces & LOCOMOTORSURFACE_GROUND) ? 1u : 0u) | ((surfaces & LOCOMOTORSURFACE_WATER) ? 0x82u : 0u) |
		((surfaces & LOCOMOTORSURFACE_CLIFF) ? 4u : 0u) | ((surfaces & LOCOMOTORSURFACE_AIR) ? 8u : 0u);
	if ((mask & 0x8Fu) == 0)
		return FALSE;	// (6AF3A0's 2)
	const Int cls = ra3ZoneClassMask( mask );
	if (cls == -1)
		return FALSE;	// (6AF3A0's 5)
	const Real RADIUS = 1500.0f;	// (as RA3AIPlayer::findPath's nearestValid)
	Coord3D a, b;
	if (!ra3NearestStand20( surfaces, mask, from, RADIUS, a ) || !ra3NearestStand20( surfaces, mask, to, RADIUS, b ))
		return FALSE;
	return ra3FindChainReached( ra3PointFindChainCore( a, b, INVALID_ID, nullptr, surfaces, mask, cls, FALSE ), nullptr );
}

Bool Pathfinder::ra3QuickReach( const char *site, const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b,
	ObjectID ignore )
{
	(void)site;
	if (obj != nullptr && a != nullptr && b != nullptr && ra3GZQuickNew())
		return ra3FindChainReached( ra3PointFindChain( obj, *a, *b, &set, ignore ), obj );
	GZTag gzTag( GZT_QUICKREACH_OLD );	// (GZ5 gzreads)
	return clientSafeQuickDoesPathExist( set, a, b );
}

Bool Pathfinder::ra3QuickReachInteraction( const Object *obj, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3SurfaceMask,
	const Coord3D *a, const Coord3D *b, ObjectID ignore ) const
{
	if (obj == nullptr || a == nullptr || b == nullptr || m_ra3Cells.empty() || !m_ra3ZoneBuilt)
		return FALSE;
	static const Int immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	static const Int allowRotate = RA3WeaponStatuses::statusIndex( "IMMOBILE_ALLOW_ROTATE" );
	if ((immobile >= 0 && RA3WeaponStatuses::isOn( obj, immobile )) || (allowRotate >= 0 && RA3WeaponStatuses::isOn( obj, allowRotate )))
		return FALSE;
	const Int cls = ra3ZoneClassMask( ra3SurfaceMask );
	if (cls == -1)
		return FALSE;
	const Bool human = obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN;
	return ra3FindChainReached( ra3PointFindChainCore( *a, *b, ignore, nullptr, surfaces, ra3SurfaceMask, cls, human ), obj );
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (GZ5 step 1, the coordinator 11-16) gzreads, reads only: each read of Generals' zones (PathfindZoneManager's
// isPassable, clipIsPassable, getBlockZone, getEffectiveTerrainZone, getEffectiveZone: ggcGZRead) counted for the outermost user
// tag (GZTag: Generals' path searches, the quick path's callers); a rules-4 game prints the counts at its end (reset) when any
// is not 0. Not in the CRC. Step 2 (rules 4 without calculateZones) needs every rules-4 game at 0
//-------------------------------------------------------------------------------------------------
static Int s_gzTag = 0;
static long long s_gzReads[Pathfinder::GZT_COUNT];
static const char *const s_gzTagNames[Pathfinder::GZT_COUNT] =
{
	"untagged",
	"findPath (Generals way)",
	"findClosestPath",
	"findAttackPath",
	"findSafePath",
	"patchPath",
	"getMoveAwayFromPath",
	"findGroundPath",
	"adjustToPossibleDestination",
	"adjustDestination",
	"checkForAdjust",
	"checkForPossible",
	"clientSafeQuickDoesPathExist",
	"clientSafeQuickDoesPathExistForUI",
	"findBrokenBridge",
	"RA3AIPlayer::findPath",
	"AIUpdateInterface::isPathAvailable",
	"AIUpdateInterface::isQuickPathAvailable",
	"PartitionManager::findPositionAround",
	"NavMeshSystem bridges",
	"GameLogicDispatch rally point",
	"ra3QuickReach (GGC_RA3_GZ_QUICK_OLD=1)",
	"gzNotedQuick (other)",
	"internalFindPath",
	"findHierarchicalPath",
	"zone-free (P-B PF-09: the blocks' passable flags only)"
};
void ggcGZRead() { ++s_gzReads[s_gzTag]; }
Pathfinder::GZTag::GZTag( Int tag ) : m_prev( s_gzTag ) { if (s_gzTag == 0) s_gzTag = tag; }
Pathfinder::GZTag::~GZTag() { s_gzTag = m_prev; }
void Pathfinder::gzReadsPrint()
{
	Bool any = FALSE;
	for (Int i = 0; i < GZT_COUNT; ++i)
		any = any || s_gzReads[i] != 0;
	if (any && ra3Rules4Game())
	{
		fprintf( stderr, "[gzreads] rules 4 f%u:", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u );
		for (Int i = 0; i < GZT_COUNT; ++i)
			if (s_gzReads[i] != 0)
				fprintf( stderr, " %s=%lld", s_gzTagNames[i], s_gzReads[i] );
		fprintf( stderr, "\n" );
		fflush( stderr );
	}
	for (Int i = 0; i < GZT_COUNT; ++i)
		s_gzReads[i] = 0;
}

// (GZ2) the users of Generals' zones no rules-4 game reached in GZ0 (140 games: the xr4 set, the ai set's, four bridge maps,
// ai6v6): each printed once when a rules-4 game does reach it (the evidence; no assertion)
void Pathfinder::gzNoted( const char *what ) const
{
	if (!ra3Rules4Game() || what == nullptr)
		return;
	static std::vector<std::string> s_seen;
	for (size_t i = 0; i < s_seen.size(); ++i)
		if (s_seen[i] == what)
			return;
	s_seen.push_back( what );
	fprintf( stderr, "[gz] rules 4: %s reached (a user of Generals' zones no rules-4 game had reached)\n", what );
}

Bool Pathfinder::gzNotedQuick( const char *what, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b )
{
	// (GZ5 gzreads) the user by name
	const Int tag = what == nullptr ? GZT_NOTED_OTHER : strcmp( what, "AIUpdateInterface::isPathAvailable" ) == 0 ? GZT_ISPATH :
		strcmp( what, "NavMeshSystem bridges" ) == 0 ? GZT_NAVMESH : strcmp( what, "GameLogicDispatch rally point" ) == 0 ? GZT_RALLY :
		GZT_NOTED_OTHER;
	GZTag gzTag( tag );
	gzNoted( what );
	return clientSafeQuickDoesPathExist( set, a, b );
}
Bool Pathfinder::ra3AdjustReachOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ADJUST_REACH_OLD") ); }
Bool Pathfinder::ra3PickPointOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PICK_POINT_OLD") ); }

Bool Pathfinder::ra3FindChainReached( Int code, const Object *obj )
{
	if (code == 0 || code == 3 || code == 8 || code == 9)
		return TRUE;
	// (68B050) 7 (the start's cell not one to stand on) counts unless it is ATTACHED (ObjectStatus 102)
	static const Int attached = RA3WeaponStatuses::statusIndex( "ATTACHED" );
	return code == 7 && !(obj != nullptr && attached >= 0 && RA3WeaponStatuses::isOn( obj, attached ));
}

// 68CC50 (r29 hp29.c 1366-1410): the start's and the goal's cells ((int)(x * 0.05)) clipped to the grid's rectangle
// (Cohen-Sutherland, 51C160); a point moved is (20 X + 0.05, 20 Y + 0.05)
void Pathfinder::ra3Clip68CC50( Coord3D &from, Coord3D &to ) const
{
	if (m_ra3Cells.empty())
		return;
	Int x0 = (Int)(from.x * 0.05f), y0 = (Int)(from.y * 0.05f), x1 = (Int)(to.x * 0.05f), y1 = (Int)(to.y * 0.05f);
	const Int xl = m_ra3X0, xh = m_ra3X1, yl = m_ra3Y0, yh = m_ra3Y1;
	auto code = [&]( Int x, Int y ) -> Int { return (x < xl ? 1 : 0) | (x > xh ? 2 : 0) | (y < yl ? 4 : 0) | (y > yh ? 8 : 0); };
	Int c0 = code( x0, y0 ), c1 = code( x1, y1 );
	const Int ox0 = x0, oy0 = y0, ox1 = x1, oy1 = y1;
	for (Int guard = 0; guard < 8 && (c0 | c1) != 0 && (c0 & c1) == 0; ++guard)
	{
		const Int co = c0 != 0 ? c0 : c1;
		Int x = 0, y = 0;
		if (co & 8) { x = x0 + (Int)((Real)(x1 - x0) * (Real)(yh - y0) / (Real)(y1 - y0)); y = yh; }
		else if (co & 4) { x = x0 + (Int)((Real)(x1 - x0) * (Real)(yl - y0) / (Real)(y1 - y0)); y = yl; }
		else if (co & 2) { y = y0 + (Int)((Real)(y1 - y0) * (Real)(xh - x0) / (Real)(x1 - x0)); x = xh; }
		else { y = y0 + (Int)((Real)(y1 - y0) * (Real)(xl - x0) / (Real)(x1 - x0)); x = xl; }
		if (co == c0) { x0 = x; y0 = y; c0 = code( x0, y0 ); }
		else { x1 = x; y1 = y; c1 = code( x1, y1 ); }
	}
	if (x0 != ox0 || y0 != oy0)
	{
		from.x = 20.0f * x0 + 0.05f;
		from.y = 20.0f * y0 + 0.05f;
	}
	if (x1 != ox1 || y1 != oy1)
	{
		to.x = 20.0f * x1 + 0.05f;
		to.y = 20.0f * y1 + 0.05f;
	}
}

Int Pathfinder::ra3PointFindChain( const Object *obj, const Coord3D &from, const Coord3D &to, const PathfindLocoProps *locoSet,
	ObjectID ignore, Int *detail ) const
{
	if (detail != nullptr)
		*detail = 0;
	if (m_ra3Cells.empty() || !m_ra3ZoneBuilt)
		return 6;
	if (obj != nullptr)
	{
		static const Int immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
		static const Int allowRotate = RA3WeaponStatuses::statusIndex( "IMMOBILE_ALLOW_ROTATE" );
		if ((immobile >= 0 && RA3WeaponStatuses::isOn( obj, immobile )) || (allowRotate >= 0 && RA3WeaponStatuses::isOn( obj, allowRotate )))
			return 2;
	}
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (locoSet == nullptr && ai == nullptr)
		return 4;
	const LocomotorSurfaceTypeMask surfaces = locoSet != nullptr ? locoSet->getValidSurfaces() : ai->getLocomotorSetValidSurfaces();
	UnsignedInt mask = obj != nullptr ? ra3SurfMask( obj ) : 0;
	if (mask == 0)
		mask = ((surfaces & LOCOMOTORSURFACE_GROUND) ? 1u : 0u) | ((surfaces & LOCOMOTORSURFACE_WATER) ? 0x82u : 0u) |
			((surfaces & LOCOMOTORSURFACE_CLIFF) ? 4u : 0u) | ((surfaces & LOCOMOTORSURFACE_AIR) ? 8u : 0u);
	if ((mask & 0x8Fu) == 0)
		return 2;
	const Int cls = ra3ZoneClassMask( mask );
	if (cls == -1)
		return 5;
	if (obj == nullptr)
		return 4;
	const Bool human = obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN;
	return ra3PointFindChainCore( from, to, ignore, detail, surfaces, mask, cls, human );
}

// (GZ2) 6AF3A0 after the object's tests: ra3PointFindChain's rest, unchanged (no object in it)
Int Pathfinder::ra3PointFindChainCore( const Coord3D &from, const Coord3D &to, ObjectID ignore, Int *detail,
	LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, Int cls, Bool human ) const
{
	PerfStats::SubScope chainScope( PerfStats::SUB_REACHCHAIN );	// (GZ2, reads only)
	PerfStats::count( PerfStats::CNT_CHAIN_CALLS );
	const Int zs = ra3LayersActive() ? ra3PointLayer( from ) : 1, zg = ra3LayersActive() ? ra3PointLayer( to ) : 1;
	auto stand = [&]( const Coord3D &p, Int L ) -> Bool	// 69BAB0
	{
		const Int X = (Int)(p.x * 0.05f), Y = (Int)(p.y * 0.05f);
		if (!ra3In( X, Y ))
			return FALSE;
		return ra3G20GateC( ra3CellL( L, X, Y ), ignore, surfaces, mask ) == 0;
	};
	auto cellAt = [&]( const Coord3D &p, Int L ) -> const RA3Cell *	// 68F0B0
	{
		Int X = (Int)(p.x * 0.05f), Y = (Int)(p.y * 0.05f);
		X = std::max( m_ra3X0, std::min( m_ra3X1, X ) );
		Y = std::max( m_ra3Y0, std::min( m_ra3Y1, Y ) );
		return ra3CellL( L, X, Y );
	};
	if (!stand( from, zs ))
		return 7;
	const RA3Cell *cs = cellAt( from, zs ), *cg = cellAt( to, zg );
	if (cg != nullptr && (cg->type & 15) == 2 && (mask & 8) == 0)
		return 1;
	if (!stand( to, zg ))
		return 1;
	if (cls == -2)
		return 0;	// (the air: 68C950 says 1 for every zone)
	auto L1 = [&]( Int z ) -> Int { return ra3ZoneRootH( 1, cls, z, human ); };
	const Int rs = cs != nullptr ? cs->zone : -1, rg = cg != nullptr ? cg->zone : -1;
	Int Z1 = L1( rs ), Z2 = L1( rg );
	if ((cs != nullptr && cs->type == 4) || (cg != nullptr && cg->type == 4))
	{
		Z1 = ra3ZoneTZ( L1( ra3ZoneTZ( rs, mask ) ), mask );
		Z2 = ra3ZoneTZ( L1( ra3ZoneTZ( rg, mask ) ), mask );
	}
	if (Z1 == Z2)
		return 0;
	// (8 / 9) a broken bridge: the first Red Alert 3 bridge whose quad holds the point (85E240, no height test), a broken stretch
	// on it (85B5C0), and one of its ends' ground cells ((c0 + c1) / 2, (c2 + c3) / 2) in the other end's level-1 zone
	auto brokenBridgeTo = [&]( const Coord3D &p, Int other ) -> Bool
	{
		if (TheTerrainLogic == nullptr)
			return FALSE;
		for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
		{
			if (!b->isRA3())
				continue;
			const BridgeInfo *bi = b->peekBridgeInfo();
			const Coord3D q[4] = { bi->fromLeft, bi->fromRight, bi->toRight, bi->toLeft };
			Int pos = 0, neg = 0;
			for (Int k = 0; k < 4; ++k)
			{
				const Coord3D &a = q[k], &e = q[(k + 1) & 3];
				const Real cr = (e.x - a.x) * (p.y - a.y) - (e.y - a.y) * (p.x - a.x);
				pos += cr > 0.0f;
				neg += cr < 0.0f;
			}
			if (pos != 0 && neg != 0)
				continue;
			if (b->ra3Gaps().empty())
				return FALSE;
			Coord3D m[2];
			m[0].x = (bi->fromLeft.x + bi->fromRight.x) * 0.5f;
			m[0].y = (bi->fromLeft.y + bi->fromRight.y) * 0.5f;
			m[1].x = (bi->toLeft.x + bi->toRight.x) * 0.5f;
			m[1].y = (bi->toLeft.y + bi->toRight.y) * 0.5f;
			m[0].z = m[1].z = 0.0f;
			for (Int k = 0; k < 2; ++k)
			{
				const RA3Cell *e = cellAt( m[k], 1 );
				if (e != nullptr && L1( e->zone ) == other)
					return TRUE;
			}
			return FALSE;
		}
		return FALSE;
	};
	if (zg >= 2 && zg <= 15 && brokenBridgeTo( to, Z1 ))
		return 8;
	if (zs >= 2 && zs <= 15 && brokenBridgeTo( from, Z2 ))
		return 9;
	// (6AC480: STAND-IN, none of its connectors with us) another way between the zones: never
	if (detail != nullptr)
		*detail = 13;
	return 1;
}

/// (6A8EB0's stamp, a cell) types 0 / 1 / 5 / 7 / 9 / 10 are taken (1 with CAN_BUILD_ON_WATER, 7 with
/// CAN_BUILD_ON_DEEP_WATER; a bridge piece takes 1 / 7 alone): a crushable obstacle's 9, a wall piece's 10, else 4; the flag
/// by an obstacle cleared, the owner the object, 0x400000 with SCALEABLE_WALL
Bool Pathfinder::ra3StampRA3Cell( RA3Cell &c, const Object *obj, Bool bridgePiece, Bool wallPiece )
{
	const ThingTemplate *t = obj->getTemplate();
	switch (c.type)
	{
	case 0: case 5: case 9: case 10:
		if (bridgePiece)
			return FALSE;
		break;
	case 1:
		if (!RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_WATER ))
			return FALSE;
		break;
	case 7:
		if (!RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_DEEP_WATER ))
			return FALSE;
		break;
	default:
		return FALSE;
	}
	c.type = RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_OBSTACLE ) ? 9 : (wallPiece ? 10 : 4);
	c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
	c.owner = obj->getID();
	c.ownerBits = wallPiece ? 4 : 0;
	if (RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_SCALEABLE_WALL ))
		c.flags |= RA3_CELL_SCALEABLE;
	return TRUE;
}

void Pathfinder::ra3ClassifyObject( Object *obj, Bool insert )
{
	if (m_ra3Cells.empty() || obj == nullptr)
		return;
	const ThingTemplate *t = obj->getTemplate();
	// 6A8EB0's gates: no projectile, nothing DO_NOT_CLASSIFY; a fence (FenceWidth, not WALK_ON_TOP_OF_WALL nor
	// DEFENSIVE_WALL) marks its cells with owner bit 1 alone, which nothing here reads (not stamped: a stand-in); a structure
	// only, no higher than 20 over the ground or water (a bridge's centre piece or end cap 30)
	if (obj->isKindOf( KINDOF_PROJECTILE ) || RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_DO_NOT_CLASSIFY ))
		return;
	if (t->getFenceWidth() > 0.0f && !obj->isKindOf( KINDOF_WALK_ON_TOP_OF_WALL ) && !obj->isKindOf( KINDOF_DEFENSIVE_WALL ))
		return;
	if (!obj->isKindOf( KINDOF_STRUCTURE ))
		return;
	const Bool bridgePiece = obj->isKindOf( KINDOF_BRIDGE_SEGMENT ) || obj->isKindOf( KINDOF_BRIDGE_ENDCAP );
	const Bool wallPiece = RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_WALL_PIECE ) && !ra3PinchWallPieceOld();
	const ObjectID id = obj->getID();
	// the range: the geometry's 2-d box (all its shapes) in cells of Red Alert 3, one more on each side, in the map
	const GeometryInfo &geom = obj->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf(geom);
	const size_t numShapes = shapes != nullptr ? shapes->size() : 1;
	Region2D bounds;
	Bool haveBounds = FALSE;
	for (size_t k = 0; k < numShapes; ++k)
	{
		GeometryInfo g = geom;
		Coord3D at = *obj->getPosition();
		if (shapes != nullptr)
			RA3GeometryInfo::placeShape(geom, k, *obj->getPosition(), obj->getOrientation(), g, at );
		Region2D b;
		g.get2DBounds( at, obj->getOrientation(), b );
		if (!haveBounds)
			bounds = b;
		else
		{
			bounds.lo.x = std::min( bounds.lo.x, b.lo.x );
			bounds.lo.y = std::min( bounds.lo.y, b.lo.y );
			bounds.hi.x = std::max( bounds.hi.x, b.hi.x );
			bounds.hi.y = std::max( bounds.hi.y, b.hi.y );
		}
		haveBounds = TRUE;
	}
	const Int lx = std::max( m_ra3X0, (Int)floorf( bounds.lo.x / RA3_CELL_UNITS ) - 1 );
	const Int ly = std::max( m_ra3Y0, (Int)floorf( bounds.lo.y / RA3_CELL_UNITS ) - 1 );
	const Int hx = std::min( m_ra3X1, (Int)ceilf( bounds.hi.x / RA3_CELL_UNITS ) + 1 );
	const Int hy = std::min( m_ra3Y1, (Int)ceilf( bounds.hi.y / RA3_CELL_UNITS ) + 1 );
	if (lx > hx || ly > hy)
		return;
	// OpenCNC (e6_r30; r30 B 30.2.4: 688ED0 from 6A8EB0 / 6A8E00, "only when a cell really changed") a cell of the range whose
	// type or 0x400000 changed here: its block's zones made again before the next frame's searches
	struct RA3ZoneWatch
	{
		Pathfinder *pf;
		Int lx, ly, hx, hy;
		std::vector<UnsignedInt> was;
		RA3ZoneWatch( Pathfinder *p, Int a, Int b, Int c, Int d ) : pf( p ), lx( a ), ly( b ), hx( c ), hy( d )
		{
			for (Int Y = ly; Y <= hy; ++Y)
				for (Int X = lx; X <= hx; ++X)
				{
					const RA3Cell *c0 = pf->ra3Cell( X, Y );
					was.push_back( c0 != nullptr ? (UnsignedInt)c0->type | (c0->flags & 0x400000u) : 0u );
				}
		}
		~RA3ZoneWatch()
		{
			size_t q = 0;
			for (Int Y = ly; Y <= hy; ++Y)
				for (Int X = lx; X <= hx; ++X, ++q)
				{
					const RA3Cell *c0 = pf->ra3Cell( X, Y );
					if (c0 != nullptr && ((UnsignedInt)c0->type | (c0->flags & 0x400000u)) != was[q])
						pf->ra3ZoneMarkCell( X, Y );
				}
		}
	};
	RA3ZoneWatch ra3ZoneWatch( this, lx, ly, hx, hy );
	if (insert)
	{
		if (obj->getHeightAboveTerrainOrWater() > (bridgePiece ? 30.0f : 20.0f))
			return;
		if (ra3PinchStampOld())
		{
			// (GGC_RA3_PINCH_STAMP_OLD=1) a cell of Red Alert 3 with one of ours this structure's obstacle
			for (Int Y = ly; Y <= hy; ++Y)
				for (Int X = lx; X <= hx; ++X)
				{
					Bool mine = FALSE;
					for (Int j = 2 * Y; j <= 2 * Y + 1 && !mine; ++j)
						for (Int i = 2 * X; i <= 2 * X + 1; ++i)
						{
							PathfindCell *cell = getCell( LAYER_GROUND, i, j );
							if (cell != nullptr && cell->getType() == PathfindCell::CELL_OBSTACLE && cell->isObstaclePresent( id ))
							{
								mine = TRUE;
								break;
							}
						}
					if (mine)
						ra3StampRA3Cell( *ra3CellW( X, Y ), obj, bridgePiece, wallPiece );
				}
		}
		else
		{
			// the stamp, each shape (those over 20 up skipped): a box sampled every 2 units along its sides, a sample taking
			// the cell it is in only near that cell's middle (its centre +-7 units: trunc(x / 20 - 0.35) == trunc(x / 20 +
			// 0.35)) unless CLASSIFY_ENTIRE_FOOTPRINT; a round one the cells whose centres are within R / 20 + 0.4 cells of
			// its centre. Cells at 0 <= X < X1 (sic: the last one not)
			const Bool entire = RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CLASSIFY_ENTIRE_FOOTPRINT );
			auto stampAt = [&]( Int X, Int Y )
			{
				if (X < 0 || Y < 0 || X < m_ra3X0 || Y < m_ra3Y0 || X >= m_ra3X1 || Y >= m_ra3Y1)
					return;
				ra3StampRA3Cell( *ra3CellW( X, Y ), obj, bridgePiece, wallPiece );
			};
			for (size_t k = 0; k < numShapes; ++k)
			{
				GeometryInfo g = geom;
				Coord3D at = *obj->getPosition();
				if (shapes != nullptr)
				{
					if ((*shapes)[k].z > 20.0f)
						continue;
					RA3GeometryInfo::placeShape(geom, k, *obj->getPosition(), obj->getOrientation(), g, at );
				}
				if (g.getGeomType() == GEOMETRY_BOX)
				{
					const Real a = obj->getOrientation();
					const Real c = (Real)cos( a ), sn = (Real)sin( a );
					const Real major = g.getMajorRadius(), minor = g.getMinorRadius();
					const Real x0 = at.x - major * c - minor * sn, y0 = at.y + minor * c - major * sn;
					const Int na = (Int)ceilf( major ), nb = (Int)ceilf( minor );
					for (Int b = 0; b < nb; ++b)
						for (Int s = 0; s < na; ++s)
						{
							const Real x = x0 + 2.0f * s * c + 2.0f * b * sn;
							const Real y = y0 + 2.0f * s * sn - 2.0f * b * c;
							if (!entire && !((Int)(x / RA3_CELL_UNITS - 0.35f) == (Int)(x / RA3_CELL_UNITS + 0.35f)
								&& (Int)(y / RA3_CELL_UNITS - 0.35f) == (Int)(y / RA3_CELL_UNITS + 0.35f)))
								continue;
							stampAt( (Int)(x / RA3_CELL_UNITS), (Int)(y / RA3_CELL_UNITS) );
						}
				}
				else
				{
					const Real rad = g.getMajorRadius();
					const Real r = rad / RA3_CELL_UNITS + 0.4f;
					const Int X0 = (Int)((at.x - rad) / RA3_CELL_UNITS + 0.5f) - 1, Y0 = (Int)((at.y - rad) / RA3_CELL_UNITS + 0.5f) - 1;
					const Int X1 = (Int)(X0 + 2.0f * r + 2.0f), Y1 = (Int)(Y0 + 2.0f * r + 2.0f);
					const Real cx = at.x / RA3_CELL_UNITS, cy = at.y / RA3_CELL_UNITS;
					for (Int Y = Y0; Y < Y1; ++Y)
						for (Int X = X0; X < X1; ++X)
						{
							const Real dx = X + 0.5f - cx, dy = Y + 0.5f - cy;
							if (dx * dx + dy * dy <= r * r)
								stampAt( X, Y );
						}
				}
			}
		}
	}
	else
	{
		// (6A9CF0 / 6A9CD0) its cells clear and ownerless, then 6891F0 over the range: back to the terrain (the structures'
		// 4 / 10 kept), the flag by an obstacle cleared. Nothing of its: nothing done
		Bool owned = FALSE;
		for (Int Y = ly; Y <= hy; ++Y)
			for (Int X = lx; X <= hx; ++X)
			{
				RA3Cell &c = *ra3CellW( X, Y );
				if (c.owner == id)
				{
					owned = TRUE;
					c.owner = INVALID_ID;
					c.ownerBits = 0;
					c.type = 0;
				}
			}
		if (!owned)
			return;
		for (Int Y = ly; Y <= hy; ++Y)
			for (Int X = lx; X <= hx; ++X)
			{
				RA3Cell &c = *ra3CellW( X, Y );
				if (!((c.type == 4 || c.type == 10) && c.owner != INVALID_ID))
					c.type = c.base;
				c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
			}
	}
	// the three passes over the range, rows (Y) outside, X inside (the first changes types as it goes); a wall piece the
	// third alone. Neighbours off the map skipped
	const Bool pass1Old = ra3PinchPass1Old();
	if (!wallPiece)
	{
		// 1: a clear cell with fewer than 2 clear sides is by an obstacle; else with fewer than 4 clear around it, when two
		// of the others are one owner's (no owner: 0) it is merged into this structure (on insert), else by an obstacle
		for (Int Y = ly; Y <= hy; ++Y)
			for (Int X = lx; X <= hx; ++X)
			{
				RA3Cell &c = *ra3CellW( X, Y );
				c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
				if (c.type != 0)
					continue;
				Int total = 0, orth = 0, numIds = 0;
				ObjectID ids[8];
				for (Int X2 = X - 1; X2 <= X + 1; ++X2)
					for (Int Y2 = Y - 1; Y2 <= Y + 1; ++Y2)
					{
						if ((X2 == X && Y2 == Y) || !ra3In( X2, Y2 ))
							continue;
						const RA3Cell &n = *ra3CellW( X2, Y2 );
						if (n.type == 0)
						{
							++total;
							if (X2 == X || Y2 == Y)
								++orth;
						}
						else
							ids[numIds++] = n.owner;
					}
				if (pass1Old)
				{
					if (orth < 2 || total < 4)
						c.flags |= RA3_CELL_PINCHED;
					continue;
				}
				if (orth < 2)
					c.flags |= RA3_CELL_PINCHED;
				else if (total >= 4)
					;
				else
				{
					Bool twice = FALSE;
					for (Int a = 0; a < numIds && !twice; ++a)
						for (Int b = a + 1; b < numIds; ++b)
							if (ids[a] == ids[b])
							{
								twice = TRUE;
								break;
							}
					if (!twice)
						c.flags |= RA3_CELL_PINCHED;
					else if (insert)
						ra3StampRA3Cell( c, obj, bridgePiece, wallPiece );
				}
			}
		// 2: those left by an obstacle closed: a crushable building's own (on insert), else an owner's 10 / 4, else 5
		const Bool crushableBuilding = RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_BUILDING );
		for (Int Y = ly; Y <= hy; ++Y)
			for (Int X = lx; X <= hx; ++X)
			{
				RA3Cell &c = *ra3CellW( X, Y );
				if (c.type != 0 || !(c.flags & RA3_CELL_PINCHED))
					continue;
				if (!(insert && crushableBuilding && ra3StampRA3Cell( c, obj, bridgePiece, wallPiece )))
					c.type = c.owner != INVALID_ID ? ((c.ownerBits & 4) ? 10 : 4) : 5;
				c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
			}
	}
	// 3: a clear cell with a structure's (4) or a crushable obstacle's (9) cell at a side is by an obstacle (a wall piece's,
	// 10, is not)
	for (Int Y = ly; Y <= hy; ++Y)
		for (Int X = lx; X <= hx; ++X)
		{
			RA3Cell &c = *ra3CellW( X, Y );
			if (c.type != 0)
				continue;
			const Int nx[4] = { X - 1, X + 1, X, X }, ny[4] = { Y, Y, Y - 1, Y + 1 };
			for (Int k = 0; k < 4; ++k)
			{
				const RA3Cell *n = ra3Cell( nx[k], ny[k] );
				if (n != nullptr && (n->type == 4 || n->type == 9))
				{
					c.flags |= RA3_CELL_PINCHED;
					break;
				}
			}
		}
}

// 693C20's estimate in our cells: 10 x the larger difference + 4 x the smaller (Generals': 10 + 5)
static Int ra3CostToGoalXY( Int x, Int y, Int gx, Int gy )
{
	Int dx = x - gx, dy = y - gy;
	if (dx < 0)
		dx = -dx;
	if (dy < 0)
		dy = -dy;
	return dx > dy ? 10 * dx + 4 * dy : 10 * dy + 4 * dx;
}

void Pathfinder::ra3HeapSiftUp( Int h, const RA3HeapEntry &e )
{
	while (h > 0)
	{
		const Int p = (h - 1) >> 1;
		if (m_ra3Heap[p].key <= e.key)
			break;
		m_ra3Heap[h] = m_ra3Heap[p];
		h = p;
	}
	m_ra3Heap[h] = e;
}

void Pathfinder::ra3HeapPush( PathfindCell *cell, UnsignedInt key )
{
	RA3HeapEntry e;
	e.key = key;
	e.cell = cell;
	m_ra3Heap.push_back( e );
	ra3HeapSiftUp( (Int)m_ra3Heap.size() - 1, e );
}

PathfindCell *Pathfinder::ra3HeapPop()
{
	while (!m_ra3Heap.empty())
	{
		const RA3HeapEntry top = m_ra3Heap[0];
		const RA3HeapEntry last = m_ra3Heap.back();
		m_ra3Heap.pop_back();
		const Int n = (Int)m_ra3Heap.size();
		if (n > 0)
		{
			// (68DE70) the hole goes down to a leaf by the smaller child (the right one on a tie), then the last entry goes
			// up from there
			Int h = 0, k = 2;
			while (k < n)
			{
				if (m_ra3Heap[k].key > m_ra3Heap[k - 1].key)
					--k;
				m_ra3Heap[h] = m_ra3Heap[k];
				h = k;
				k = 2 * k + 2;
			}
			if (k == n)
			{
				m_ra3Heap[h] = m_ra3Heap[n - 1];
				h = n - 1;
			}
			ra3HeapSiftUp( h, last );
		}
		PathfindCell *cell = top.cell;
		// (an older entry of a cell put in again by the line walk, GGC_RA3_E1_LINEWALK_OLD=1: passed over)
		if (cell == nullptr || !cell->hasInfo() || !cell->getOpen())
			continue;
		cell->ra3UnmarkOpen();
		m_ra3PopKey = top.key;
		return cell;
	}
	return nullptr;
}

Int Pathfinder::ra3HeapRelease()
{
	Int count = 0;
	for (size_t i = 0; i < m_ra3Heap.size(); ++i)
	{
		PathfindCell *cell = m_ra3Heap[i].cell;
		if (cell != nullptr && cell->hasInfo() && cell->getOpen())
		{
			cell->ra3UnmarkOpen();
			cell->releaseInfo();
			++count;
		}
	}
	m_ra3Heap.clear();
	return count;
}

// (round 25 A 25.1.3) the 2 x 2 block (Red Alert 3's cell) of a cell about to be counted is seen for the first time in
// this search: none of its other cells is open or closed (each cell counted is opened or closed, 69FA40)
Bool Pathfinder::ra3BlockFirstSeen( const ICoord2D &coord, PathfindLayerEnum layer )
{
	const Int bx = coord.x & ~1, by = coord.y & ~1;
	for (Int j = by; j <= by + 1; ++j)
		for (Int i = bx; i <= bx + 1; ++i)
		{
			if (i == coord.x && j == coord.y)
				continue;
			PathfindCell *c = getCell( layer, i, j );
			if (c != nullptr && c->hasInfo() && (c->getOpen() || c->getClosed()))
				return FALSE;
		}
	return TRUE;
}

// (round 25 A 25.1.1, E1: 693C20) the corridor's part of h for a cell at x, y from parent (none: the start): d off the
// route in Red Alert 3's cells; over 10: (d - 10) x 100, doubled into our units; within 3 (of d - 10 when over 10) and
// further along the route than the parent: -10
Int Pathfinder::ra3CorridorH( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell )
{
	if (m_ra3HierPath == nullptr || ra3Hier24Old() || (parent != nullptr && layer != parent->getLayer()))
		return 0;
	Coord3D pos;
	adjustCoordToCell( x, y, centerInCell, pos, layer );
	Real dist = 0.0f, nodeZ = 0.0f;
	const Int progress = ra3RouteProgress( parent != nullptr ? parent->getRA3Progress() : -1, pos, dist, nodeZ );
	const Real d = dist / 20.0f;
	Int t = 0;
	Real dd = d;
	if (d > 10.0f)
	{
		dd = d - 10.0f;
		t = (Int)((d - 10.0f) * 100.0f) * 2;
	}
	if (parent != nullptr && dd <= 3.0f && progress > parent->getRA3Progress())
		t -= 10;
	return t;
}

// (round 25 A 25.1.5 (2), E1: 6A61A0) an extend's search seeded with the old path (ra3SetSeed): its cells from the node the
// unit's piece of it starts at to its last node, in order (a cell met again, or one already open or closed, ends them);
// each one's parent the one before; all but the last g = 10 (+14 pinched), total g + h + 200 (Red Alert 3's +100 in our
// units), not counted; the last one the start (g = 0, total h). Returns the start (nullptr: no seeds); the unit's own
// cell, not a seed, gives its info back
PathfindCell *Pathfinder::ra3SeedSearch( PathfindCell *unitCell, PathfindCell *goalCell, Bool centerInCell )
{
	Path *old = m_ra3SeedPath;
	PathNode *fromNode = m_ra3SeedNode;
	m_ra3SeedPath = nullptr;
	m_ra3SeedNode = nullptr;
	if (old == nullptr || fromNode == nullptr)
		return nullptr;
	std::vector<PathfindCell *> seeds;
	for (PathNode *node = fromNode; node != nullptr; node = node->getNext())
	{
		PathfindCell *cell = getCell( node->getLayer(), node->getPosition() );
		if (cell == nullptr)
			continue;
		if (!seeds.empty() && seeds.back() == cell)
			continue;
		if (std::find( seeds.begin(), seeds.end(), cell ) != seeds.end()
			|| (cell != unitCell && cell->hasInfo() && (cell->getOpen() || cell->getClosed())))
			break;
		ICoord2D c;
		worldToCell( node->getPosition(), &c );
		if (!cell->allocateInfo( c ))
			break;
		seeds.push_back( cell );
	}
	if (seeds.empty())
		return nullptr;
	const Bool route = m_ra3HierPath != nullptr && !ra3Hier24Old();
	PathfindCell *prev = nullptr;
	for (size_t k = 0; k < seeds.size(); ++k)
	{
		PathfindCell *cell = seeds[k];
		const Bool start = k + 1 == seeds.size();
		if (prev != nullptr)
			cell->setParentCellHierarchical( prev );
		else
			cell->clearParentCell();
		if (route)
		{
			if (prev == nullptr)
			{
				Coord3D pos;
				adjustCoordToCell( cell->getXIndex(), cell->getYIndex(), centerInCell, pos, cell->getLayer() );
				Real dist = 0.0f, nodeZ = 0.0f;
				// (merge onto round 25 C b3) the seed's start as the search's start: 68C0C0 (ra3StartProgress), on b3's +128
				// scale with its window (GGC_RA3_START_PROGRESS_OLD=1: the whole route, as e2 had it)
				cell->setRA3Progress( ra3StartProgress( pos, dist, nodeZ ) );
			}
			else
				ra3SetCellProgress( cell, prev, centerInCell );
		}
		const Bool seedPinched = ra3PinchClassOn()	// (round 26 A 8.4: Red Alert 3's cell's flag; GGC_RA3_PINCH_CLASS_OLD=1: ours)
			? (ra3CellFlagsOf( cell->getXIndex(), cell->getYIndex() ) & RA3_CELL_PINCHED) != 0 : cell->getPinched();
		const Int g = start ? 0 : COST_ORTHOGONAL + (seedPinched ? COST_DIAGONAL : 0);
		Int total = g + ra3CostToGoalXY( cell->getXIndex(), cell->getYIndex(), goalCell->getXIndex(), goalCell->getYIndex() )
			+ ra3CorridorH( prev, cell->getXIndex(), cell->getYIndex(), cell->getLayer(), centerInCell ) + (start ? 0 : 200);
		if (total < 0)
			total = 0;
		cell->setCostSoFar( g );
		cell->setTotalCost( total > 0xFFFF ? 0xFFFF : total );
		cell->setBlockedByAlly( false );
		cell->ra3MarkOpen();
		ra3HeapPush( cell, (UnsignedInt)total );
		prev = cell;
	}
	if (unitCell != goalCell && !(unitCell->hasInfo() && (unitCell->getOpen() || unitCell->getClosed())))
		unitCell->releaseInfo();
	return seeds.back();
}

Bool Pathfinder::ra3RepathNew()
{
	if (!OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::ruleSetOf(nullptr) != OpenCNCRules::RULESET_RA3)
		return false;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REPATH_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool Pathfinder::ra3PathCapOn()
{
	if (!OpenCNCRules::has(OpenCNCRules::FEATURE_NEW_PHYSICS) || OpenCNCRules::ruleSetOf(nullptr) != OpenCNCRules::RULESET_RA3)
		return false;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PATHCAP_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (path cap, p05f gap i; the user's decision of 2026-11-07) findClosestPath at the cap: its best cell by its hierarchical
/// route, as computePath's main search (6AEA20: the furthest along the route), not Generals' closest cell (aitransport:
/// c5 went to the river bank west of bridge 7 and stayed). GGC_RA3_PATHCAP_CLOSEST_OLD=1: Generals' closest, as before
Bool Pathfinder::ra3ClosestByRoute()
{
	if (!ra3PathCapOn())
		return false;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_PATHCAP_CLOSEST_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (path cap) a search begins: its cap (times capScale: AI+396), its start, whether it keeps its best cell
void Pathfinder::ra3BeginSearch( Real capScale, PathfindCell *start, Bool trackBest )
{
	m_ra3CapOn = ra3PathCapOn();
	m_ra3SearchStart = m_ra3FrameCount;
	m_ra3Cap = (Int)(RA3_PATH_CELL_CAP * capScale);
	m_ra3TrackBest = m_ra3CapOn && trackBest;
	m_ra3LastPartial = false;
	m_ra3StartCell = start;
	m_ra3Best = nullptr;
	m_ra3BestScore = FLT_MAX;
	m_ra3BestIndex = -1;
}

/// (path cap) 6AEA20, each cell taken off the open list: the best cell for a partial path. With a hierarchical route
/// (findPath's, m_ra3HierPath) the furthest along it: within RA3_ROUTE_NEAR of one of its segments, within RA3_ROUTE_DZ in
/// height (or on the ground with the route below), at the best's place or later; without, the least distance^2 to the
/// goal (+ cost^2 * 0.01 * RA3_BEST_COST_FACTOR). Either way a spot it may stop on (checkDestination: 6A6E40's family;
/// validMovementPosition: the terrain gate), not the start, and on a bridge's layer only when the goal is on one.
/// Not mapped: 6AEA20's radius test (Radius_dispatchChain) and its line test for a height step over 20
void Pathfinder::ra3NoteBest( const Object *obj, PathfindCell *cell, const PathfindCell *goalCell, Int radius,
	Bool centerInCell, Bool isCrusher, LocomotorSurfaceTypeMask surfaces )
{
	if (m_isTunneling || cell == m_ra3StartCell || obj == nullptr || goalCell == nullptr)
		return;
	const Bool cellOnBridge = cell->getLayer() != LAYER_GROUND && cell->getLayer() != LAYER_WALL;
	const Bool goalOnBridge = goalCell->getLayer() != LAYER_GROUND && goalCell->getLayer() != LAYER_WALL;
	if (cellOnBridge && !goalOnBridge)
		return;
	if (m_ra3HierPath != nullptr)
	{
		Coord3D pos;
		adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), centerInCell, pos, cell->getLayer());
		Real nodeZ = pos.z;
		Int index;
		if (ra3Hier24Old())
			index = ra3RouteIndex(pos, nodeZ);
		else
		{
			// (aiwalls step 1, round 24 C 24.4.2, E1: 6AEA20 with 691730) the cell's own progress (inherited along the
			// search), within RA3_ROUTE_NEAR of its segment
			index = cell->getRA3Progress();
			if (index < 0)
				return;
			Real d2 = 0.0f, z2 = nodeZ;
			const Int seg = ra3ProgressSegment(index);	// (round 25 C b3: the +128 scale)
			Int k = 0;
			for (PathNode *node = m_ra3HierPath->getFirstNode(); node != nullptr; node = node->getNext(), ++k)
			{
				if (k != seg)
					continue;
				const Coord3D *a = node->getPosition();
				const Coord3D *b = node->getNext() != nullptr ? node->getNext()->getPosition() : a;
				const Real abx = b->x - a->x, aby = b->y - a->y, apx = pos.x - a->x, apy = pos.y - a->y;
				const Real len2 = abx * abx + aby * aby;
				Real t = len2 > 0.0f ? (apx * abx + apy * aby) / len2 : 0.0f;
				t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
				d2 = sqrtf((apx - t * abx) * (apx - t * abx) + (apy - t * aby) * (apy - t * aby));
				z2 = a->z;
				break;
			}
			nodeZ = z2;
			if (d2 > RA3_ROUTE_NEAR)
				return;
		}
		if (index < 0 || index < m_ra3BestIndex)
			return;
		if (fabs(nodeZ - pos.z) > RA3_ROUTE_DZ && (cell->getLayer() != LAYER_GROUND || nodeZ > pos.z))
			return;
		if (!checkDestination(obj, cell->getXIndex(), cell->getYIndex(), cell->getLayer(), radius, centerInCell)
			|| !validMovementPosition(isCrusher, surfaces, cell))
			return;
		m_ra3Best = cell;
		m_ra3BestIndex = index;
		return;
	}
	const Int dx = goalCell->getXIndex() - cell->getXIndex();
	const Int dy = goalCell->getYIndex() - cell->getYIndex();
	const Real cost = (Real)cell->getCostSoFar();
	const Real score = (Real)(dx * dx + dy * dy) + cost * cost * COST_TO_DISTANCE_FACTOR_SQR * RA3_BEST_COST_FACTOR;
	if (score >= m_ra3BestScore)
		return;
	if (!checkDestination(obj, cell->getXIndex(), cell->getYIndex(), cell->getLayer(), radius, centerInCell)
		|| !validMovementPosition(isCrusher, surfaces, cell))
		return;
	m_ra3Best = cell;
	m_ra3BestScore = score;
}

/// (aiwalls) GGC_RA3_HIER24_OLD=1: the route rules before round 24
Bool Pathfinder::ra3Hier24Old()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_HIER24_OLD") && GGC_LOGIC_ENV("GGC_RA3_HIER24_OLD")[0] == '1';
	return old;
}

Bool Pathfinder::ra3HierResumeOld()
{
	return GGC_LOGIC_ENV("GGC_RA3_HIER_RESUME_OLD") && GGC_LOGIC_ENV("GGC_RA3_HIER_RESUME_OLD")[0] == '1';
}

Bool Pathfinder::ra3RouteWindowOld()
{
	return GGC_LOGIC_ENV("GGC_RA3_ROUTE_WINDOW_OLD") && GGC_LOGIC_ENV("GGC_RA3_ROUTE_WINDOW_OLD")[0] == '1';
}

Bool Pathfinder::ra3StartProgressOld()
{
	return GGC_LOGIC_ENV("GGC_RA3_START_PROGRESS_OLD") && GGC_LOGIC_ENV("GGC_RA3_START_PROGRESS_OLD")[0] == '1';
}

/// (aiwalls step 1, round 24 C 24.4.2, E1: 691730) see the header. (Round 25 C b1, E1: 691730) the window is the segments
/// k-1 .. k+2 (in the route), looked at from k+2 back, a nearer one taking over only when strictly nearer (a tie keeps the
/// one further along); the route's last node is no segment. (Round 25 C b3) the progress is on the original's scale: +128,
/// so that the segment before the first (68C0C0's start) is not negative; k = from / 64 - 2
Int Pathfinder::ra3RouteProgress( Int from, const Coord3D &pos, Real &dist, Real &nodeZ )
{
	dist = 1.0e9f;
	if (m_ra3HierPath == nullptr || m_ra3HierPath->getFirstNode() == nullptr)
		return -1;
	const Bool b3 = !ra3StartProgressOld();
	const Int scale = b3 ? 128 : 0;
	Int numNodes = 0;
	for (PathNode *node = m_ra3HierPath->getFirstNode(); node != nullptr; node = node->getNext())
		++numNodes;
	if (!ra3RouteWindowOld() && numNodes >= 2)
	{
		Int lo = 0, hi = numNodes - 2;
		if (from >= 0)
		{
			const Int k = b3 ? from / 64 - 2 : from / 64;
			lo = k - 1 < 0 ? 0 : (k - 1 > numNodes - 2 ? numNodes - 2 : k - 1);
			hi = k + 2 < 0 ? 0 : (k + 2 > numNodes - 2 ? numNodes - 2 : k + 2);
		}
		std::vector<PathNode *> nodes;
		nodes.reserve( (size_t)numNodes );
		for (PathNode *node = m_ra3HierPath->getFirstNode(); node != nullptr; node = node->getNext())
			nodes.push_back( node );
		Int best = -1;
		for (Int seg = hi; seg >= lo; --seg)
		{
			const Coord3D *a = nodes[seg]->getPosition(), *b = nodes[seg + 1]->getPosition();
			const Real abx = b->x - a->x, aby = b->y - a->y;
			const Real apx = pos.x - a->x, apy = pos.y - a->y;
			const Real len2 = abx * abx + aby * aby;
			Real t = len2 > 0.0f ? (apx * abx + apy * aby) / len2 : 0.0f;
			t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
			const Real ox = apx - t * abx, oy = apy - t * aby;
			const Real d = sqrtf(ox * ox + oy * oy);
			if (d < dist)
			{
				dist = d;
				nodeZ = a->z;
				best = seg * 64 + (Int)(t * 64.0f) + scale;
			}
		}
		return best;
	}
	// (GGC_RA3_ROUTE_WINDOW_OLD=1, or a route of one node) as before
	const Int k = from >= 0 ? (b3 ? from / 64 - 2 : from / 64) : -1;
	Int best = -1;
	Int index = 0;
	for (PathNode *node = m_ra3HierPath->getFirstNode(); node != nullptr; node = node->getNext(), ++index)
	{
		if (from >= 0 && (index < k - 2 || index > k + 1))
			continue;
		const Coord3D *a = node->getPosition();
		const Coord3D *b = node->getNext() != nullptr ? node->getNext()->getPosition() : a;
		const Real abx = b->x - a->x, aby = b->y - a->y;
		const Real apx = pos.x - a->x, apy = pos.y - a->y;
		const Real len2 = abx * abx + aby * aby;
		Real t = len2 > 0.0f ? (apx * abx + apy * aby) / len2 : 0.0f;
		if (t < 0.0f)
			t = 0.0f;
		if (t > 1.0f)
			t = 1.0f;
		const Real ox = apx - t * abx, oy = apy - t * aby;
		const Real d = sqrtf(ox * ox + oy * oy);
		if (d < dist)
		{
			dist = d;
			nodeZ = a->z;
			best = index * 64 + (Int)(t * 64.0f) + scale;
		}
	}
	return best;
}

/// (round 25 C b3, E1: 68C0C0) see the header: the route's nodes from the last back, the nearest (squared distance in the
/// plane, strictly nearer; the original's integer cells of its own: a stand-in) of those within 20 of the start in height;
/// none: the last; the window round the segment that ends at it ((n + 1) x 64 on the +128 scale: the original's (N - j) <<
/// 6), and the start projected in it
Int Pathfinder::ra3StartProgress( const Coord3D &from, Real &dist, Real &nodeZ )
{
	if (ra3StartProgressOld() || m_ra3HierPath == nullptr || m_ra3HierPath->getFirstNode() == nullptr)
		return ra3RouteProgress( -1, from, dist, nodeZ );
	std::vector<PathNode *> nodes;
	for (PathNode *node = m_ra3HierPath->getFirstNode(); node != nullptr; node = node->getNext())
		nodes.push_back( node );
	const Int numNodes = (Int)nodes.size();
	if (numNodes < 2)
		return ra3RouteProgress( -1, from, dist, nodeZ );
	Real best = 1.0e30f;
	Int nearest = -1;
	for (Int n = numNodes - 1; n >= 0; --n)
	{
		const Coord3D *p = nodes[n]->getPosition();
		if (fabs( p->z - from.z ) > 20.0f)
			continue;
		const Real d2 = (p->x - from.x) * (p->x - from.x) + (p->y - from.y) * (p->y - from.y);
		if (d2 < best)
		{
			best = d2;
			nearest = n;
		}
	}
	if (nearest < 0)
		nearest = numNodes - 1;
	return ra3RouteProgress( (nearest + 1) * 64, from, dist, nodeZ );
}

Int Pathfinder::ra3CorridorCost( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell )
{
	if (m_ra3HierPath == nullptr || ra3Hier24Old() || parent == nullptr || layer != parent->getLayer())
		return 0;
	Coord3D pos;
	adjustCoordToCell(x, y, centerInCell, pos, layer);
	Real dist = 0.0f, nodeZ = 0.0f;
	const Int progress = ra3RouteProgress(parent->getRA3Progress(), pos, dist, nodeZ);
	const Real d = dist / 20.0f;
	if (d > 10.0f)
		return (Int)((d - 10.0f) * 100.0f);
	if (d <= 3.0f && progress > parent->getRA3Progress())
		return -5;
	return 0;
}

void Pathfinder::ra3SetCellProgress( PathfindCell *cell, PathfindCell *parent, Bool centerInCell )
{
	if (m_ra3HierPath == nullptr || ra3Hier24Old())
		return;
	if (parent == nullptr || cell->getLayer() != parent->getLayer())
	{
		if (parent != nullptr)
			cell->setRA3Progress(parent->getRA3Progress());
		return;
	}
	Coord3D pos;
	adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), centerInCell, pos, cell->getLayer());
	Real dist = 0.0f, nodeZ = 0.0f;
	cell->setRA3Progress(ra3RouteProgress(parent->getRA3Progress(), pos, dist, nodeZ));
}

/// (path cap) the last segment of m_ra3HierPath within RA3_ROUTE_NEAR of pos (its index, its start's height), or -1
Int Pathfinder::ra3RouteIndex( const Coord3D &pos, Real &nodeZ )
{
	Int found = -1;
	Int index = 0;
	for (PathNode *node = m_ra3HierPath->getFirstNode(); node != nullptr; node = node->getNext(), ++index)
	{
		const Coord3D *a = node->getPosition();
		const Coord3D *b = node->getNext() != nullptr ? node->getNext()->getPosition() : a;
		const Real abx = b->x - a->x;
		const Real aby = b->y - a->y;
		const Real apx = pos.x - a->x;
		const Real apy = pos.y - a->y;
		const Real len2 = abx * abx + aby * aby;
		Real t = len2 > 0.0f ? (apx * abx + apy * aby) / len2 : 0.0f;
		if (t < 0.0f)
			t = 0.0f;
		if (t > 1.0f)
			t = 1.0f;
		const Real ox = apx - t * abx;
		const Real oy = apy - t * aby;
		if (ox * ox + oy * oy <= RA3_ROUTE_NEAR * RA3_ROUTE_NEAR)
		{
			found = index;
			nodeZ = a->z;
		}
	}
	return found;
}

static Bool ra3PfGateOld();
/// (path cap) 6B3C90's gate for a move-away search: under the frame's budget always, over it SagePathfindSettings::get().m_maxExtraMoveAwayFromPathPathsPerFrame a frame.
/// (the four-switch package B; r32 B R32-09, E1: 6B3C90 gp27.c 5862) "count > 2000" is over it, then "++(+0x20) <= 1"
/// searches (the count goes on up when refused); GGC_RA3_PF_GATE_OLD=1 (or not rules 4): ">= 8000" over, as before
Bool Pathfinder::ra3MoveAwayAllowed()
{
	if (ra3PathCapOn() && ra3Rules4Game() && !ra3PfGateOld())
		return m_ra3FrameCount <= ra3PathCellsPerFrame() || ++m_ra3ExtraMoveAway <= SagePathfindSettings::get().m_maxExtraMoveAwayFromPathPathsPerFrame;
	if (!ra3PathCapOn() || m_ra3FrameCount < ra3PathCellsPerFrame())
		return true;
	if (m_ra3ExtraMoveAway >= SagePathfindSettings::get().m_maxExtraMoveAwayFromPathPathsPerFrame)
		return false;
	++m_ra3ExtraMoveAway;
	return true;
}

/**
 * Process some path requests in the pathfind queue.
 */
//DECLARE_PERF_TIMER(processPathfindQueue)
// OpenCNC (rules 4, the four-switch package A, the coordinator 11-16; r31 trace T6 (E3): 6B45F0 runs twice a frame, 6B4160
// 3732 = 2 x 1866, the first from 6B4C00 before the AI's updates (the new requests), the second after them (all 200
// extends); static: 6B45F0's second caller 6B4F90, a slot of the table C18E34, as 6B4C00 6A8AB0 then 6B45F0, and 6B45F0
// clears its counts (+24 / +28 / +32) first, so each batch has its own 2000 (6B3C90's gate, between requests: r29 A p1
// 61, p2 97, E1). Ours: the first batch after the commands, before the objects' updates (GameLogic::update), the second
// processPathfindQueue from AI::update as before; each the whole routine (the queue, the extends put aside, ring 1, ring 2),
// its counts cleared, its budget ra3PathCellsPerFrame (2000 of Red Alert 3's cells). STAND-IN: where the second
// batch runs exactly (6B4F90's slot in the logic's order: round 32 question 4); ours after all the objects' updates.
// Where ours are queued (the B3 package, E6's prints e6q1, 11-16; this corrects A's note that ours were queued in the
// objects' updates, the first batch serving only the frame before's leftovers): a player's command (the interface's message,
// or a scenario's with "messages: on") in the commands (processCommandList), so served by that frame's first batch, as the
// original's (787500 -> 786940 -> 6B3150, in the frame it runs); the move states' extends and re-requests in the objects'
// updates, served by that frame's second batch, as the original's; a scenario's direct command at the frame's end
// (RA3Game::update), so by the next frame's first batch (tools/ra3/README.md: a scenario's frame s = the original's s + 1).
// Generals' zones made in a batch with GGC_RA3_ZONE_SAMEFRAME_ON unset: no requests in the rest of that frame (both
// batches), as before. GGC_RA3_PF_TWICE_OLD=1: once a frame (after the objects), as before. GGC_RA3_PF_BUDGET_OLD=1: the
// second batch goes on with the first's count (one budget a frame)
Bool Pathfinder::ra3PfTwiceOn() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PF_TWICE_OLD") ); }
// OpenCNC (P-B PF-09; the coordinator 11-16 06:0x, step 2 of "rules 4 without Generals' zones"; DEFERRED 142-144 / 146;
// the pathfinding closing list (p2) PF-09) the original has no Generals' zones (its zones are its own, ra3ZoneRebuild): in a rules-4 game
// findClosestPath's users take the 20-unit search's back-off (6B1820) and partial path (AIUpdate.cpp), findPath's Generals way
// the 20-unit search for every unit it serves (any request, a bridge's too with the layers built), findAttackPath's the move
// to the goal (85 without a spot: 82B930 -> AIInternal_moveShared; RA3FsmTable.cpp, AIUpdate.cpp computeAttackPath); then no
// calculateZones / updateZonesForModify after the map's (the zones the map was loaded with stay, read by nobody: gzreads);
// the units the 20-unit search does not serve (water only, air: ra3Grid20On) search our cells without the zones (no quick
// test, no hierarchical search, no zone screen: STAND-IN, the original's 20-unit search serves them too). GGC_RA3_GENERALS_ZONES_OLD=1:
// Generals' zones as before
Bool Pathfinder::ra3NoGeneralsZones() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_GENERALS_ZONES_OLD") ); }
static Bool ra3PfBudgetOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PF_BUDGET_OLD") ); }
// (the four-switch package B; r32 B R32-09) the gate's comparators: 6B4160 "> 2000" between requests, ring 2 under ">= 2000";
// GGC_RA3_PF_GATE_OLD=1 (or GGC_RA3_PF_BUDGET_OLD=1): A's (the queue while under the budget, ring 2 not under it)
static Bool ra3PfGateOld() { return ra3PfBudgetOld() || ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PF_GATE_OLD") ); }

void Pathfinder::ra3PathfindFirstBatch()
{
	m_ra3Batch = 1;
	processPathfindQueue();
	m_ra3Batch = 0;
}

void Pathfinder::processPathfindQueue()
{
	//USE_PERF_TIMER(processPathfindQueue)
	// (four-switch package A) the second batch of a frame whose first ran (ra3PathfindFirstBatch)
	const Bool ra3Second = m_ra3Batch == 0 && ra3PfTwiceOn();
	// OpenCNC (P0-5 path cap): a new frame's count (6B45F0: +24 / +28 / +32 = 0); (A) each batch's
	if (!ra3Second || !ra3PfBudgetOld())
	{
		m_ra3FrameCount = 0;
		m_ra3ExtraMoveAway = 0;
		m_ra3ExtraCollision = 0;
		m_ra3DiagHier = 0;
		m_ra3DiagExtends = 0;
	}
	if (!m_isMapReady) {
		return;
	}
	// (A) Generals' zones made in this frame's first batch, its requests skipped: none in the second either (as before)
	if (ra3Second && m_ra3ZonesSkipFrame == TheGameLogic->getFrame() + 1)
		return;
	// OpenCNC (e6_r30; r30 A B5, B 30.2.4: 6B4C00 -> 6A8AB0 before 6B45F0) a bridge built: all the layers paved again; then the
	// zones made again when dirty: before this frame's searches
	if (m_ra3LayersBuilt && m_ra3Repave)
	{
		m_ra3Repave = FALSE;
		for (Int L = 2; L <= 14; ++L)
			ra3PaveLayer( L );
	}
	if (m_ra3ZoneFull || m_ra3ZoneSome)
		ra3ZoneRebuild();
#ifdef DEBUG_QPF
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
	__int64 startTime64;
	double timeToUpdate=0.0f;
	__int64 endTime64,freq64;
	QueryPerformanceFrequency((LARGE_INTEGER *)&freq64);
	QueryPerformanceCounter((LARGE_INTEGER *)&startTime64);
#endif
#endif

	if (m_zoneManager.needToCalculateZones() && !ra3NoGeneralsZones()) {	// (P-B PF-09: none under rules 4)
		const Int64 zb0 = PerfStats::g_enabled ? PerfStats::now() : 0;	// (c51, reads only)
		m_zoneManager.calculateZones(m_map, m_layers, m_extent);
		if (zb0 != 0)
			PerfStats::zoneBuild(PerfStats::ZB_GENERALS, PerfStats::now() - zb0);
		PerfStats::pathfindZones();	// -perfReport: count it (reads only)
		// OpenCNC (rules 4, the dock package, the coordinator 11-15) the original makes its zones and serves the requests
		// in one frame: 6B4C00 (GameLogic_update's) calls 6A8AB0 (6A54A0 when +86264 / +86265, then 6A4430 each frame) and
		// then 6B45F0; 6B3C90 (a request's dispatch) has only the budget gate (r27 gs27.c, r19 goal.c, E1). So under rules
		// 4 the frame Generals' zones are made goes on to the requests (perf: "summary zoneframes", those frames'
		// pathfinding). Default OFF (GGC_RA3_ZONE_SAMEFRAME_ON=1 turns it on; rules 2 / 3: never): none that frame, as Generals',
		// until the budget package brings 6B3C90's budget gate with it: without it c54p's r4_2 frame 14162 (a zones frame: the
		// zones 18.04 ms, the requests about 5.4) took 34.69 ms, about 29.3 without the requests (the coordinator 11-15)
		// (P-B PF-09) the four-switch package A has the budget gate (6B4160): served in that frame by default under rules 4;
		// GGC_RA3_ZONE_SAMEFRAME_OLD=1: none that frame, as before (GGC_RA3_ZONE_SAMEFRAME_ON=1 still serves them; with
		// GGC_RA3_GENERALS_ZONES_OLD unset no rules-4 frame makes Generals' zones, so this holds for that switch =1)
		if (!ra3Rules4Game() || (ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ZONE_SAMEFRAME_OLD") ) && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ZONE_SAMEFRAME_ON") )))
		{
			m_ra3ZonesSkipFrame = TheGameLogic->getFrame() + 1;	// (A: the frame's other batch skips too)
			return;
		}
	}

	// Get the current logical extent.
	Region3D terrainExtent;
	TheTerrainLogic->getExtent( &terrainExtent );
	IRegion2D bounds;
	bounds.lo.x = REAL_TO_INT_FLOOR(terrainExtent.lo.x / PATHFIND_CELL_SIZE_F);
	bounds.hi.x = REAL_TO_INT_FLOOR(terrainExtent.hi.x / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR(terrainExtent.lo.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.y = REAL_TO_INT_FLOOR(terrainExtent.hi.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.x--;
	bounds.hi.y--;
	m_logicalExtent = bounds;

	m_cumulativeCellsAllocated = 0;	// Number of pathfind cells examined.
	Int pathsFound = 0;
	// OpenCNC (P0-5 path cap, rules 4): Red Alert 3's budget in our cells, looked at between requests (6B4160)
	const Bool ra3Budget = ra3PathCapOn();
	// OpenCNC (push E change 1, round 25 A 25.1.5 (4), E1: 6B45F0 / 6B4160, ring 1 after the requests): the extends are put
	// aside and run after the frame's other requests, while the count is under the budget; GGC_RA3_EXTEND_SEED_OLD=1: in
	// the queue's order, as before (and with GGC_RA3_PUSH_E1_OLD=1, and in a game not of rules 4: ra3Rules4Game, e4_r28,
	// so r4g2, rules 2 with the physics forced, keeps its order)
	const Bool ra3ExtendsLast = ra3Budget && !ra3ExtendSeedOld() && !ra3PushE1Old() && ra3Rules4Game();
	std::vector<ObjectID> ra3Extends;
	// (the four-switch package B; r32 B R32-09, E1: 6B4160 gp27.c 6535) each request run, its cells added, then "> 2000" stops:
	// the next runs while the count is not over the budget (ring 1 / ring 2 stop at ">= 2000"); GGC_RA3_PF_GATE_OLD=1 (or
	// GGC_RA3_PF_BUDGET_OLD=1, or not rules 4): while under it, as before
	const Bool ra3OverStops = ra3Budget && ra3Rules4Game() && !ra3PfGateOld();
	while ((ra3Budget ? (ra3OverStops ? m_ra3FrameCount <= ra3PathCellsPerFrame() : m_ra3FrameCount < ra3PathCellsPerFrame())
		: m_cumulativeCellsAllocated < PATHFIND_CELLS_PER_FRAME) && m_queuePRTail!=m_queuePRHead) {
		Object *obj = TheGameLogic->findObjectByID(m_queuedPathfindRequests[m_queuePRHead]);
		m_queuedPathfindRequests[m_queuePRHead] = INVALID_ID;
		if (ra3ExtendsLast && RA3AIUpdateInterface::of(obj) != nullptr && RA3AIUpdateInterface::of(obj)->ra3ExtendQueued()) {
			ra3Extends.push_back(obj->getID());
			obj = nullptr;
		}
		if (obj) {
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if (ai) {
				// -perfReport (R9.5): the slowest request of the frame (reads only)
				const Int64 requestStart = PerfStats::g_enabled ? PerfStats::now() : 0;
				const Int cellsBefore = m_cumulativeCellsAllocated;
				const Int64 stepsBefore = PerfStats::g_openListSteps;
				Int64 partsBefore[PerfStats::PP_COUNT];
				memcpy(partsBefore, PerfStats::g_pathPartTicks, sizeof(partsBefore));
				const Bool slowWasStuck = ai->isBlockedAndStuck(), slowHadPath = ai->getPath() != nullptr;
				m_ra3LastPartial = false;	// (OpenCNC P0-5 path cap) only this request's searches tell computePath
				ai->doPathfind(this);
				pathsFound++;
				// (C2 diagnosis) GGC_PATH_SLOWLOG=<cells>: who asked for a grid path that took that many cells or more
				static const Int s_slowCells = getenv("GGC_PATH_SLOWLOG") ? atoi(getenv("GGC_PATH_SLOWLOG")) : 0;
				if (s_slowCells > 0 && m_cumulativeCellsAllocated - cellsBefore >= s_slowCells)
				{
					const Coord3D *dest = ai->getGoalPosition();
					// (which search took the time, with -perfReport: find, closest, ground, hier, attack, safe, patch, away...)
					static const char *const partNames[PerfStats::PP_COUNT] =
						{ "find", "closest", "ground", "hier", "attack", "safe", "patch", "away", "clean", "build", "adjust" };
					Int part = -1;
					Int64 most = 0;
					for (Int i = 0; i < PerfStats::PP_COUNT; ++i)
						if (PerfStats::g_pathPartTicks[i] - partsBefore[i] > most)
						{
							most = PerfStats::g_pathPartTicks[i] - partsBefore[i];
							part = i;
						}
					fprintf(stderr, "[pathslow] f%u %s %u layer %d surfaces %d state %d cells %d at %.0f %.0f to %.0f %.0f part %s stuck %d path %d\n",
						TheGameLogic->getFrame(), obj->getTemplate()->getName().str(), (unsigned)obj->getID(), (Int)obj->getLayer(),
						(Int)ai->getLocomotorSetValidSurfaces(), (Int)ai->getCurrentStateID(),
						m_cumulativeCellsAllocated - cellsBefore, obj->getPosition()->x, obj->getPosition()->y, dest->x, dest->y,
						part >= 0 ? partNames[part] : "?", slowWasStuck ? 1 : 0, slowHadPath ? 1 : 0);
				}
				if (requestStart != 0)
				{
					for (Int i = 0; i < PerfStats::PP_COUNT; ++i)
						partsBefore[i] = PerfStats::g_pathPartTicks[i] - partsBefore[i];
					PerfStats::pathfindRequest(PerfStats::now() - requestStart, m_cumulativeCellsAllocated - cellsBefore,
						PerfStats::g_openListSteps - stepsBefore, partsBefore);
				}
			}
		}
		m_queuePRHead = m_queuePRHead+1;
		if (m_queuePRHead >= PATHFIND_QUEUE_LEN) {
			m_queuePRHead = 0;
		}
	}
	// (push E change 1) the extends put aside: run if every other request has, while under the budget; the rest back to the
	// queue's head, in their order
	if (!ra3Extends.empty())
	{
		size_t k = 0;
		if (m_queuePRTail == m_queuePRHead)
			for (; k < ra3Extends.size() && m_ra3FrameCount < ra3PathCellsPerFrame(); ++k)
			{
				Object *obj = TheGameLogic->findObjectByID(ra3Extends[k]);
				AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
				if (ai == nullptr)
					continue;
				m_ra3LastPartial = false;
				ai->doPathfind(this);
				pathsFound++;
				++m_ra3DiagExtends;
			}
		for (size_t j = ra3Extends.size(); j > k; --j)
		{
			m_queuePRHead = m_queuePRHead > 0 ? m_queuePRHead - 1 : PATHFIND_QUEUE_LEN - 1;
			m_queuedPathfindRequests[m_queuePRHead] = ra3Extends[j - 1];
		}
	}
	if (pathsFound > 0) {
		PROFILER_PLOT("PathfindCells", (double)m_cumulativeCellsAllocated);
		PROFILER_PLOT("PathfindPaths", (double)pathsFound);
	}
	// OpenCNC (e5_r29) ring 1: the cut route searches' extends, in this frame (ra3Ring1Run; empty but under rules 4's 20-unit
	// search with GGC_RA3_ROUTE_RESUME_OLD unset)
	ra3Ring1Run();
	// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 A 4.2): ring 2 after the queue (and ring 1, the extends, in it)
	ra3Ring2Run();
	// (e5_r29, diagnosis: prints only) GGC_RA3_PFFRAME_LOG=1: this frame's count, route count, extends, ring 1 left
	static const Bool s_pfFrameLog = getenv("GGC_RA3_PFFRAME_LOG") != nullptr && getenv("GGC_RA3_PFFRAME_LOG")[0] == '1';
	if (s_pfFrameLog && (m_ra3FrameCount > 0 || m_ra3DiagExtends > 0 || !m_ra3Ring1.empty()))
		fprintf(stderr, "[pfframe] f%u count %d hier %d requests %d extends %d ring1 %d%s\n", TheGameLogic->getFrame(), m_ra3FrameCount,
			m_ra3DiagHier, pathsFound, m_ra3DiagExtends, (int)m_ra3Ring1.size(), m_ra3Batch == 1 ? " (batch 1)" : ra3Second ? " (batch 2)" : "");
	// -perfReport: what the queue did this frame (reads only); (e12_ai) the 20-unit search's cells
	PerfStats::count(PerfStats::CNT_RA3_CELLS, m_ra3FrameCount);
	PerfStats::pathfindQueue(pathsFound, m_cumulativeCellsAllocated,
		(m_queuePRTail - m_queuePRHead + PATHFIND_QUEUE_LEN) % PATHFIND_QUEUE_LEN);
#ifdef DEBUG_QPF
	if (pathsFound>0) {
#ifdef DEBUG_LOGGING
		QueryPerformanceCounter((LARGE_INTEGER *)&endTime64);
		timeToUpdate = ((double)(endTime64-startTime64) / (double)(freq64));
		if (timeToUpdate>0.01f)
		{
			DEBUG_LOG(("%d Pathfind queue: %d paths, %d cells --", TheGameLogic->getFrame(), pathsFound, m_cumulativeCellsAllocated));
			DEBUG_LOG(("time %f (%f)", timeToUpdate, (::GetTickCount()-startTimeMS)/1000.0f));
		}
#endif
	}	
#endif
#if defined(RTS_DEBUG)
	doDebugIcons();
#endif

}


void Pathfinder::checkChangeLayers(PathfindCell *parentCell)
{
	if (parentCell->getConnectLayer() == LAYER_INVALID)
		return;

	ICoord2D newCellCoord = { parentCell->getXIndex(), parentCell->getYIndex() };
	PathfindCell *newCell = getCell(parentCell->getConnectLayer(), newCellCoord.x, newCellCoord.y );

	if (!newCell) {
		DEBUG_CRASH(("Couldn't find cell."));
		return;
	}

	// already on one of the lists
	if (newCell->hasInfo() && (newCell->getOpen() || newCell->getClosed())) {
		return;
	}

	if (!newCell->allocateInfo(newCellCoord)) {
		// Out of cells for pathing...
		return;
	}
	// compute cost of path thus far
	// keep track of path we're building - point back to cell we moved here from
	newCell->setParentCell(parentCell) ;
	if (m_ra3HierPath != nullptr && !ra3Hier24Old())
		newCell->setRA3Progress(parentCell->getRA3Progress());	// (OpenCNC aiwalls step 1: layers changed, the parent's)
	// store cost of this path
	newCell->setCostSoFar(parentCell->getCostSoFar()); // same as parent cost
	newCell->setTotalCost(parentCell->getTotalCost());
	if (m_ra3HeapOn) {
		// OpenCNC (push E change 1): into Red Alert 3's heap, with its parent's key
		newCell->ra3MarkOpen();
		ra3HeapPush(newCell, m_ra3PopKey);
		return;
	}
	// insert newCell in open list such that open list is sorted, smallest total path cost first
	newCell->putOnSortedOpenList( m_openList );
}

bool Pathfinder::checkCellOutsideExtents(ICoord2D& cell) {
	return 	cell.x < m_logicalExtent.lo.x ||
					cell.x > m_logicalExtent.hi.x ||
					cell.y < m_logicalExtent.lo.y ||
					cell.y > m_logicalExtent.hi.y;
}


struct ExamineCellsStruct
{
	Pathfinder					*thePathfinder;
	const PathfindLocoProps	*theLoco;
	Bool								centerInCell;
	Bool								isHuman;
	Bool								isCrusher;
	Int									radius;
	const Object				*obj;
	PathfindCell				*goalCell;
};

/*static*/ Int Pathfinder::examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ExamineCellsStruct* d = (ExamineCellsStruct*)userData;
	if (d->thePathfinder->m_isTunneling) return 1; // abort.
	if (from && to) {
		// OpenCNC (R9.5): the lines from the cells examined to the goal cross the same cells again and again (on Red Alert
		// 3's big maps a search of 29000 cells walked 2.3 million line cells, 140 ms); the checks up to the cliff below
		// read only the cell and the search's settings (and its layer: on the ground only), so a cell that passed them
		// once in this search passes again without them
		const Bool lineMemo = from->getLayer() == LAYER_GROUND && to->getLayer() == LAYER_GROUND;
		if (!lineMemo || !to->isLineChecked())
		{
			if (!d->thePathfinder->validMovementPosition( d->isCrusher, d->theLoco->getValidSurfaces(), to, from )) {
				return 1;
			}
			if ( (to->getLayer() == LAYER_GROUND) && !d->thePathfinder->m_zoneManager.isPassable(to_x, to_y) ) {
				return 1;
			}

			if (to->getPinched()) {
				return 1; // abort.
			}
			if (d->isHuman) {
				// check if new cell is in logical map.	(computer can move off logical map)
				if (to_x < d->thePathfinder->m_logicalExtent.lo.x) return 1; // abort
				if (to_y < d->thePathfinder->m_logicalExtent.lo.y) return 1; // abort
				if (to_x > d->thePathfinder->m_logicalExtent.hi.x) return 1; // abort
				if (to_y > d->thePathfinder->m_logicalExtent.hi.y) return 1; // abort
			}
			TCheckMovementInfo info;
			info.cell.x = to_x;
			info.cell.y = to_y;
			info.layer = from->getLayer();
			info.centerInCell = d->centerInCell;
			info.radius = d->radius;
			info.considerTransient = false;
			info.acceptableSurfaces = d->theLoco->getValidSurfaces();
			if (!d->thePathfinder->checkForMovement(d->obj, info)) {
				return 1; //abort.
			}

			if (info.enemyFixed) {
				return 1; //abort.
			}

			if (info.allyFixedCount) {
				return 1; //abort.
			}

			if (to->getType() == PathfindCell::CELL_CLIFF ) {
				return 1;
			}
		}
			// (OpenCNC R9.5: in integers: a cost so far is 16 bits, exact in a float, plus 0.5f * COST_ORTHOGONAL is plus 5)
			static_assert(COST_ORTHOGONAL == 10, "0.5f * COST_ORTHOGONAL");
			UnsignedInt newCostSoFar = from->getCostSoFar() + COST_ORTHOGONAL/2;

			if (!to->hasInfo()) {
				ICoord2D newCellCoord;
				newCellCoord.x = to_x;
				newCellCoord.y = to_y;

				if (!to->allocateInfo(newCellCoord)) {
					// Out of cells for pathing...
 					return 1;
				}
			}
			if (lineMemo)
				to->setLineChecked();	// OpenCNC (R9.5): passed
			to->setBlockedByAlly(false);

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if ( to->hasInfo() && (to->getOpen() || to->getClosed()) )
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (to->getCostSoFar() <= newCostSoFar)
					return 0; // keep going.
			}

			// OpenCNC (P0-5 path cap): each cell the line walk opens or re-opens counts (ours: so the cap bounds the work)
			++d->thePathfinder->m_ra3FrameCount;

			// (OpenCNC R9.5: computed only when needed)
			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );

			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			// if to was on closed list, remove it from the list
			if (to->getClosed())
				to->removeFromClosedList( d->thePathfinder->m_closedList );

			if (d->thePathfinder->m_ra3HeapOn) {
				// OpenCNC (push E change 1, GGC_RA3_E1_LINEWALK_OLD=1 with Red Alert 3's heap): put in again (an older entry is
				// passed over when it comes out)
				to->ra3MarkOpen();
				d->thePathfinder->ra3HeapPush( to, to->getTotalCost() );
				return 0;
			}

			// if the to was already on the open list, remove it so it can be re-inserted in order
			if (to->getOpen())
				to->removeFromOpenList( d->thePathfinder->m_openList );

			// insert to in open list such that open list is sorted, smallest total path cost first
			to->putOnSortedOpenList( d->thePathfinder->m_openList );
	}

	return 0;	// keep going
}


Int Pathfinder::examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell, const PathfindLocoProps& locomotorSet,
																				 Bool isHuman, Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
																				 const Object *obj, Int attackDistance)
{
		Bool canPathThroughUnits = false;
		if (obj && obj->getAIUpdateInterface()) {
			canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
		}
		Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
		{
			// OpenCNC (R9.5): the line checks passed (PathfindCell::isLineChecked) count for these settings only
			static const Object *s_lineObj = nullptr;
			static LocomotorSurfaceTypeMask s_lineSurfaces = 0;
			static Int s_lineRadius = -1;
			static Bool s_lineCenter = FALSE, s_lineHuman = FALSE, s_lineCrusher = FALSE;
			static ObjectID s_lineIgnore = INVALID_ID;
			static IRegion2D s_lineExtent = { { 0, 0 }, { 0, 0 } };
			const LocomotorSurfaceTypeMask surfaces = locomotorSet.getValidSurfaces();
			if (obj != s_lineObj || surfaces != s_lineSurfaces || radius != s_lineRadius || centerInCell != s_lineCenter
				|| isHuman != s_lineHuman || isCrusher != s_lineCrusher || m_ignoreObstacleID != s_lineIgnore
				|| m_logicalExtent.lo.x != s_lineExtent.lo.x || m_logicalExtent.lo.y != s_lineExtent.lo.y
				|| m_logicalExtent.hi.x != s_lineExtent.hi.x || m_logicalExtent.hi.y != s_lineExtent.hi.y)
			{
				s_lineObj = obj;
				s_lineSurfaces = surfaces;
				s_lineRadius = radius;
				s_lineCenter = centerInCell;
				s_lineHuman = isHuman;
				s_lineCrusher = isCrusher;
				s_lineIgnore = m_ignoreObstacleID;
				s_lineExtent = m_logicalExtent;
				PathfindCell::newLineSearch();
			}
		}
		// OpenCNC (push E change 1 rewrite, round 25 A section 8.1): Red Alert 3's NORMAL search in the cost mode (see
		// before ra3PathCapOn): it walks no line to the goal (25.1.2 (4): GGC_RA3_E1_LINEWALK_OLD=1: it does)
		const Bool ra3Mode = m_ra3AllyCostMode && obj != nullptr;
		const Bool ra3NewCost = ra3Mode && !e1CostOld();
		const Bool ra3CorrH = ra3NewCost && !e1CorridorGOld();
		const Bool ra3BlockCount = ra3Mode && !e1CapCountOld();
		const Bool ra3Diag = ra3Mode && !e1HeapOld();
		if (attackDistance==NO_ATTACK && !m_isTunneling && !locomotorSet.isDownhillOnly() && goalCell
			&& !(ra3Mode && !e1LinewalkOld())) {
			ExamineCellsStruct info;
			info.thePathfinder = this;
			info.theLoco = &locomotorSet;
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.obj = obj;
			info.isHuman = isHuman;
			info.isCrusher = isCrusher;
			info.goalCell = goalCell;
			ICoord2D start, end;
			start.x = parentCell->getXIndex();
			start.y = parentCell->getYIndex();
			end.x = goalCell->getXIndex();
			end.y = goalCell->getYIndex();
			iterateCellsAlongLine(start, end, parentCell->getLayer(), examineCellsCallback, &info);
		}

		Int cellCount = 0;
		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] =
		{
			{ 1, 0 },
			{ 0, 1 },
			{ -1, 0 },
			{ 0, -1 },
			{ 1, 1 },
			{ -1, 1 },
			{ -1, -1 },
			{ 1, -1 }
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = { 0 };

		UnsignedInt newCostSoFar = 0;

		Coord3D fromPos;
		fromPos.x = parentCell->getXIndex() * PATHFIND_CELL_SIZE_F ;
		fromPos.y = parentCell->getYIndex() * PATHFIND_CELL_SIZE_F ;
		// OpenCNC (R9.5): its height only when needed (the downhill and cliff checks)
		Bool haveFromZ = false;
		auto fromZ = [&]() -> Real {
			if (!haveFromZ) {
				fromPos.z = TheTerrainLogic->getGroundHeight(fromPos.x , fromPos.y);
				haveFromZ = true;
			}
			return fromPos.z;
		};

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (!newCell)
				continue;

			// check if new cell is in logical map.	(computer can move off logical map)
			if (isHuman && checkCellOutsideExtents(newCellCoord))
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if ( newCell->hasInfo() && (newCell->getOpen() || newCell->getClosed()) )
				continue;

			// (OpenCNC R9.5: after the cells already looked at, which most neighbors are)
			Bool notZonePassable = false;
			if ((newCell->getLayer()==LAYER_GROUND) && !m_zoneManager.isPassable(newCellCoord.x, newCellCoord.y)) {
				notZonePassable = true;
			}

			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}

			// OpenCNC (P0-5 path cap): Red Alert 3 counts the neighbour here (68A870: not looked at yet, before the passability
			// tests; 6AA960 adds them to the search's count). (push E change 1, 25.1.3) its search counts its own cells, each
			// once, when first seen (RA3_BLOCK_COUNT in our count); GGC_RA3_E1_CAPCOUNT_OLD=1: our cells, as before
			if (!ra3BlockCount)
				++m_ra3FrameCount;
			else if (ra3BlockFirstSeen(newCellCoord, parentCell->getLayer()))
				m_ra3FrameCount += RA3_BLOCK_COUNT;

			// do the gravity check here
			if ( locomotorSet.isDownhillOnly() )
			{
				Coord3D toPos;
				toPos.x = newCellCoord.x * PATHFIND_CELL_SIZE_F ;
				toPos.y = newCellCoord.y * PATHFIND_CELL_SIZE_F ;
				toPos.z = TheTerrainLogic->getGroundHeight(toPos.x , toPos.y);

				if ( fromZ() < toPos.z )
					continue;
			}

			Bool movementValid = validMovementPosition(isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell);
			Bool dozerHack = false;
			if (!movementValid && obj->isKindOf(KINDOF_DOZER) && newCell->getType() == PathfindCell::CELL_OBSTACLE) {
				Object* obstacle = TheGameLogic->findObjectByID(newCell->getObstacleID());
				if (obstacle && !(obj->getRelationship(obstacle) == ENEMIES)) {
					movementValid = true;
					dozerHack = true;
				}
			}

			if (!movementValid && !m_isTunneling) {
				if (ra3Mode && ra3CellLogOn(obj, newCellCoord.x, newCellCoord.y))
					fprintf(stderr, "[e1cell] f%u %d %d from %d %d: refused (ground) pinched %d type %d\n", TheGameLogic->getFrame(),
						newCellCoord.x, newCellCoord.y, parentCell->getXIndex(), parentCell->getYIndex(), (int)newCell->getPinched(),
						(int)newCell->getType());
				// (push E change 1, 25.1.3 / 69FA40) Red Alert 3 closes a neighbour it refuses: not looked at (nor counted) again
				if (ra3BlockCount) {
					if (!newCell->hasInfo()) {
						if (!newCell->allocateInfo(newCellCoord))
							return cellCount;
						cellCount++;
					}
					newCell->putOnClosedList( m_closedList );
				}
				continue;
			}

			// (push E change 1, 25.1.2: with Red Alert 3's open list a side counts for a diagonal when it was newly opened in
			// this expansion: below)
			if (!dozerHack && !ra3Diag)
				neighborFlags[i] = true;

			TCheckMovementInfo info;
			info.cell = newCellCoord;
			info.layer = parentCell->getLayer();
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.considerTransient = false;
			info.acceptableSurfaces = locomotorSet.getValidSurfaces();
			Int dx = newCellCoord.x-startCellNdx.x;
			Int dy = newCellCoord.y-startCellNdx.y;
			if (dx<0) dx = -dx;
			if (dy<0) dy = -dy;
			if (dx>1+radius) info.considerTransient = false;
			if (dy>1+radius) info.considerTransient = false;
			// OpenCNC (push E change 1, round 24 A 24.1.2: the NORMAL search, 687F30's flags 0x0C, E1): in the cost mode
			// (ra3SetAllyCostMode: computePath's search past standing friends) a unit blocks only by Red Alert 3's rule on
			// its cells (ra3SearchStep); the others cost (below)
			const Bool ra3Cost = m_ra3AllyCostMode && obj != nullptr;
			RA3CellCtx ra3Ctx;
			ra3Ctx.clear();
			if (!checkForMovement(obj, info) || (info.enemyFixed && !ra3Cost)
				|| (ra3Cost && !ra3SearchStep(obj, parentCell, newCellCoord, centerInCell, locomotorSet.getValidSurfaces(), isCrusher, ra3Ctx))) {
				if (!m_isTunneling) {
					if (ra3Mode && ra3CellLogOn(obj, newCellCoord.x, newCellCoord.y))
						fprintf(stderr, "[e1cell] f%u %d %d from %d %d: refused (units)\n", TheGameLogic->getFrame(),
							newCellCoord.x, newCellCoord.y, parentCell->getXIndex(), parentCell->getYIndex());
					if (ra3BlockCount) {	// (push E change 1: closed, as above)
						if (!newCell->hasInfo()) {
							if (!newCell->allocateInfo(newCellCoord))
								return cellCount;
							cellCount++;
						}
						newCell->putOnClosedList( m_closedList );
					}
					continue;
				}
				movementValid = false;
			}

			if (movementValid && !newCell->getPinched()) {
				//Note to self - only turn off tunneling after check for movement.jba.
				m_isTunneling = false;
			}

			if (!newCell->hasInfo()) {
				if (!newCell->allocateInfo(newCellCoord)) {
					// Out of cells for pathing...
 					return cellCount;
				}
				cellCount++;
			}

			// (push E, round 26 A section 8.4) by an obstacle: the new cell's cell of Red Alert 3 (its flag 0x10000; with
			// 0x800000 for the +10), read alone (68A9C0 / 687F80: the new cell itself, no layer, no box);
			// GGC_RA3_PINCH_CLASS_OLD=1: our cell's pinched (e2's stand-in)
			const Bool ra3Class = ra3NewCost && ra3PinchClassOn();
			const UnsignedInt ra3Flags = ra3Class ? ra3CellFlagsOf(newCellCoord.x, newCellCoord.y) : 0u;
			const Bool ra3Pinched = ra3Class ? (ra3Flags & RA3_CELL_PINCHED) != 0 : newCell->getPinched();
			const Bool ra3PinchedOrEdge = ra3Class
				? (ra3Flags & (RA3_CELL_PINCHED | (ra3PinchWaterOld() ? 0u : (UnsignedInt)RA3_CELL_WATER_EDGE))) != 0 : newCell->getPinched();
			// (push E change 1, 25.1.1: 68A960's g, E1) the parent's + 10 / 14 + 14 pinched, no turn costs (costSoFar's);
			// GGC_RA3_E1_COST_OLD=1: Generals' costSoFar
			if (ra3NewCost)
				newCostSoFar = parentCell->getCostSoFar() + (i >= firstDiagonal ? COST_DIAGONAL : COST_ORTHOGONAL)
					+ (ra3Pinched ? COST_DIAGONAL : 0);
			else
				newCostSoFar = newCell->costSoFar( parentCell );
			if (ra3Cost) {
				// (687F80, E1) doubled (its 10 a 20-unit step, ours 10 a 10-unit cell): a friend +100, an enemy I cannot crush
				// +200, each footprint cell I cannot stand on +20 (NORMAL: no +30 for a goal claimed, 25.1.1; the +60 only
				// with GGC_RA3_E1_COST_OLD=1)
				if (ra3Ctx.allyPassed || ra3Ctx.allyHigherOrEqual)
					newCostSoFar += 100;
				if (ra3Ctx.goalClaim && !ra3NewCost)
					newCostSoFar += 60;
				if (ra3Ctx.enemyUncrushable)
					newCostSoFar += 200;
				newCostSoFar += 20 * ra3Ctx.blockedCells;
			} else if (info.allyMoving && dx<10 && dy<10) {
				newCostSoFar += 3*COST_DIAGONAL;
			}

			// (round 26 A 8.4: 687F80) a cliff +98 only when not by an obstacle (else the +10); ra3Pinched is our cell's
			// pinched outside the rules-4 search, as before
			if (newCell->getType() == PathfindCell::CELL_CLIFF && !ra3Pinched ) {
				Coord3D toPos;
				toPos.x = newCellCoord.x * PATHFIND_CELL_SIZE_F ;
				toPos.y = newCellCoord.y * PATHFIND_CELL_SIZE_F ;
				toPos.z = TheTerrainLogic->getGroundHeight(toPos.x , toPos.y);

				if ( fabs(fromZ() - toPos.z)<PATHFIND_CELL_SIZE_F) {
					newCostSoFar += 7*COST_DIAGONAL;
				}
			} else if (ra3PinchedOrEdge) {
				// (push E change 1, 25.1.1) Red Alert 3's +5 by an obstacle only more than 3 of its cells from the goal
				if (!ra3NewCost || goalCell == nullptr
					|| abs((newCellCoord.x >> 1) - (goalCell->getXIndex() >> 1)) + abs((newCellCoord.y >> 1) - (goalCell->getYIndex() >> 1)) > 3)
					newCostSoFar += COST_ORTHOGONAL;
			}

			newCell->setBlockedByAlly(false);
			if (ra3Cost) {
				// (6AA960: the cell marked where a friend of another group was let through; 69A070 flags the path over it)
				if (ra3Ctx.allyPassed)
					newCell->setBlockedByAlly(true);
			} else if (info.allyFixedCount>0) {
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
				newCostSoFar += 3*COST_DIAGONAL*info.allyFixedCount;
#else
				newCostSoFar += 3*COST_DIAGONAL;
#endif
				if (!canPathThroughUnits)
					newCell->setBlockedByAlly(true);
			}

			Int costRemaining = 0;
			if (goalCell) {
				if (attackDistance == NO_ATTACK)  {
					// (push E change 1, 25.1.1: 693C20) Red Alert 3's estimate: 10 x the larger + 4 x the smaller
					costRemaining = ra3NewCost ? ra3CostToGoalXY(newCellCoord.x, newCellCoord.y, goalCell->getXIndex(), goalCell->getYIndex())
						: (Int)newCell->costToGoal( goalCell );
				}	else {
					dx = newCellCoord.x - goalCell->getXIndex();
					dy = newCellCoord.y - goalCell->getYIndex();
					costRemaining = COST_ORTHOGONAL*sqrt(dx*dx + dy*dy);
					costRemaining -= attackDistance/2;
					if (costRemaining<0)
						costRemaining=0;
					if (info.allyGoal) {
						if (obj->isKindOf(KINDOF_VEHICLE)) {
							newCostSoFar += 3*COST_ORTHOGONAL;
						}	else {
							// Infantry can pass through infantry.
							newCostSoFar += COST_ORTHOGONAL;
						}
					}
				}
			}

			// OpenCNC (aiwalls step 2, round 24 C (a) 2): with a route, the corridor's cost instead of Generals' "only the
			// route's blocks" (GGC_RA3_HIER24_OLD=1: Generals', as before)
			// (push E change 1, 25.1.1: 693C20) Red Alert 3's corridor is part of h, doubled (ra3CorridorH); there is no zone cost
			// in its search; GGC_RA3_E1_COST_OLD=1 (or GGC_RA3_CORRIDOR_G_OLD=1, the corridor alone): in g, as before
			Int ra3HTerm = 0;
			if (m_ra3HierPath != nullptr && !ra3Hier24Old()) {
				if (ra3CorrH)
					ra3HTerm = ra3CorridorH(parentCell, newCellCoord.x, newCellCoord.y, parentCell->getLayer(), centerInCell);
				else {
				const Int corridor = ra3CorridorCost(parentCell, newCellCoord.x, newCellCoord.y, parentCell->getLayer(), centerInCell);
				if (corridor < 0 && newCostSoFar > (UnsignedInt)(-corridor))
					newCostSoFar -= (UnsignedInt)(-corridor);
				else if (corridor > 0)
					newCostSoFar += (UnsignedInt)corridor;
				}
			} else if (notZonePassable && !ra3NewCost) {
				newCostSoFar += 100*COST_ORTHOGONAL;
			}

			if (newCell->getType()==PathfindCell::CELL_OBSTACLE) {
				newCostSoFar += 100*COST_ORTHOGONAL;
			}

			if (m_isTunneling) {
				if (!validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
					newCostSoFar += 10*COST_ORTHOGONAL;
				}
			}

			newCell->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;
			ra3SetCellProgress(newCell, parentCell, centerInCell);	// (OpenCNC aiwalls step 1: with a route only)
			if (m_isTunneling) {
				costRemaining = 0; // find the closest valid cell.
				ra3HTerm = 0;
			}
			if (ra3NewCost) {
				// (push E change 1, 25.1.1) g + h + the corridor, not capped (a total below 0, by the goal: 0)
				Int total = (Int)newCell->getCostSoFar() + costRemaining + ra3HTerm;
				if (total < 0)
					total = 0;
				newCell->setTotalCost(total > 0xFFFF ? 0xFFFF : total);
				if (ra3CellLogOn(obj, newCellCoord.x, newCellCoord.y))
					fprintf(stderr, "[e1cell] f%u %d %d from %d %d: g %u h %d corr %d total %d pinched %d type %d ally %d enemy %d blocked %d ra3 %x\n",
						TheGameLogic->getFrame(), newCellCoord.x, newCellCoord.y, parentCell->getXIndex(), parentCell->getYIndex(),
						newCell->getCostSoFar(), costRemaining, ra3HTerm, total, (int)ra3Pinched, (int)newCell->getType(),
						(int)(ra3Ctx.allyPassed || ra3Ctx.allyHigherOrEqual), (int)ra3Ctx.enemyUncrushable, ra3Ctx.blockedCells,
						ra3Flags);
				if (m_ra3HeapOn) {
					// (25.1.2 (1)) into Red Alert 3's heap (a neighbour here is never open nor closed: no re-parenting)
					newCell->ra3MarkOpen();
					ra3HeapPush(newCell, (UnsignedInt)total);
					if (ra3Diag && movementValid && !dozerHack)
						neighborFlags[i] = true;
					continue;
				}
			} else
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;
			if (m_ra3HeapOn) {
				newCell->ra3MarkOpen();
				ra3HeapPush(newCell, newCell->getTotalCost());
				if (ra3Diag && movementValid && !dozerHack)
					neighborFlags[i] = true;
				continue;
			}
			if (ra3Diag && movementValid && !dozerHack)
				neighborFlags[i] = true;

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			newCell->putOnSortedOpenList( m_openList );
		}
	return cellCount;
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo)
{
	// OpenCNC (push E rewrite 3, e4_grid20; rules 4: ra3Grid20On): the cost mode's search (computePath's NORMAL search) on
	// Red Alert 3's 20-unit cells (ra3Grid20Search), ground to ground; an extend's seed (ra3SetSeed) is the old path it
	// searches on from there unless GGC_RA3_G20_SEED_OLD=1 (e5_r29, 6A61A0; =1: a fresh search from the unit; the four-switch
	// package B: on by default in a rules-4 game, ra3FourDefaultOld).
	// GGC_RA3_GRID20_OLD=1: as before
	// (e6_r30; r30 A B6 9) with the bridges' layers a goal on a bridge too (its layer 85F8C0's)
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): any request of a unit the 20-unit search serves (not only
	// computePath's cost mode), a bridge's too with the layers built
	const Bool ra3NoGZ = ra3NoGeneralsZones();
	if ((m_ra3AllyCostMode || ra3NoGZ) && obj != nullptr && ra3Grid20On( obj, locomotorSet.getValidSurfaces(), TRUE )
		&& (TheTerrainLogic->getLayerForDestination( rawTo ) == LAYER_GROUND || m_ra3LayersBuilt)
		&& (!ra3G20FallbackOn( obj, rawTo ) || (ra3NoGZ && m_ra3LayersBuilt)))
	{
		Bool partial = FALSE;
		Path *g20 = ra3Grid20Search( obj, locomotorSet.getValidSurfaces(), from, rawTo, partial );
		m_ra3LastPartial = m_ra3WantPartial && ra3PathCapOn() && partial && g20 != nullptr;
		return g20;
	}
	// (P-B PF-09) without Generals' zones the others search our cells without them: no quick test, no hierarchical search
	// (all blocks passable), no zone screen (internalFindPath)
	GZTag gzTag( ra3NoGZ ? GZT_ZONEFREE : GZT_FINDPATH );	// (GZ5 gzreads)
	if (!ra3NoGZ && !clientSafeQuickDoesPathExist(locomotorSet, from, rawTo)) {
		return nullptr;
	}
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	m_zoneManager.clearPassableFlags();
	m_ra3HierObj = obj != nullptr ? obj->getID() : INVALID_ID;	// (round 25 C b4: whose search may resume)
	Path *hPat = ra3NoGZ ? nullptr : findHierarchicalPath(isHuman, locomotorSet, from, rawTo, false);	// (P-B PF-09)
	m_ra3HierObj = INVALID_ID;
	if (hPat) {
		// OpenCNC (P0-5 path cap, rules 4): computePath's search keeps the route for its best cell (6AEA20)
		if (m_ra3WantPartial && ra3PathCapOn())
			m_ra3HierPath = hPat;
		else
			deleteInstance(hPat);
	}	else {
		m_zoneManager.setAllPassable();
	}

	Path *pat = internalFindPath(obj, locomotorSet, from, rawTo);
	if (m_ra3HierPath != nullptr)
	{
		deleteInstance(m_ra3HierPath);
		m_ra3HierPath = nullptr;
	}
	if (pat!=nullptr) {
		return pat;
	}

	return nullptr;
}
/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::internalFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo)
{
	GZTag gzTag( GZT_INTERNALFIND );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_FIND);	// -perfReport (R9.5): reads only
	// OpenCNC (push E change 1, round 25 A 25.1.2 (1)): in the cost mode Red Alert 3's open list, a heap (m_ra3Heap);
	// GGC_RA3_E1_HEAP_OLD=1: Generals' sorted list (ties first in, first out), as before
	LatchRestore<Bool> ra3HeapLatch(m_ra3HeapOn, m_ra3AllyCostMode && obj != nullptr && !e1HeapOld());
	//CRCDEBUG_LOG(("Pathfinder::findPath()"));
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("internal find path..."));
#endif

#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	Bool centerInCell = true;
	Int radius = 0;
	if (obj) {
		getRadiusAndCenter(obj, radius, centerInCell);
	}

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug."));
		return nullptr;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (m_isMapReady == false) {
		return nullptr;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	if (!centerInCell) {
		adjustTo.x += PATHFIND_CELL_SIZE_F/2;
		adjustTo.y += PATHFIND_CELL_SIZE_F/2;
	}

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, to );
	if (goalCell == nullptr) {
		return nullptr;
	}

	ICoord2D cell;
	worldToCell( to, &cell );

	if (!checkDestination(obj, cell.x, cell.y, destinationLayer, radius, centerInCell)) {
		return nullptr;
	}
	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(&clipFrom, &startCellNdx);
	PathfindLayerEnum layer = LAYER_GROUND;
	if (obj) {
		layer = obj->getLayer();
	}
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == nullptr) {
		return nullptr;
	}

	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}
	//
	// Determine if this pathfind is "tunneling" or not.
	// A tunneling pathfind starts from within an obstacle, and is allowed
	// to ignore obstacle cells until it reaches a cell that is no longer
	// classified as an obstacle.  At that point, the pathfind behaves normally.
	//
	m_isTunneling = parentCell->getType() == PathfindCell::CELL_OBSTACLE;

	Int zone1 = 0, zone2 = 0;
	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): no zone screen (the zones are the map's, not kept)
	const Bool ra3NoGZScreen = ra3NoGeneralsZones();
	if (!ra3NoGZScreen) {
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, parentCell->getZone());
		zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());
	}

	if ( !ra3NoGZScreen && ((layer==LAYER_WALL && zone1 == 0) || (destinationLayer==LAYER_WALL && zone2 == 0)) ) {
#if RETAIL_COMPATIBLE_PATHFINDING
		if (s_useFixedPathfinding)
#endif
		{
			goalCell->releaseInfo();
			parentCell->releaseInfo();
		}
		return nullptr;
	}

	if (!ra3NoGZScreen && (goalCell->isObstaclePresent(m_ignoreObstacleID) || m_isTunneling)) {
		// Use terrain zones instead of building zones, since we are moving into or out of a building.
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
		zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone2);
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone1);
	}

	//DEBUG_LOG(("Zones %d to %d", zone1, zone2));

	if ( zone1 != zone2) {
		//DEBUG_LOG(("Intense Debug Info - Pathfind Zone screen failed-cannot reach desired location."));
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}

	// sanity check - if destination is invalid, can't path there
	if (!validMovementPosition( isCrusher, destinationLayer, locomotorSet, to ))	{
		m_isTunneling = false;
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}

	// sanity check - if source is invalid, we have to cheat
	if (!validMovementPosition( isCrusher, layer, locomotorSet, from ))	{
		// somehow we got to an impassable location.
		m_isTunneling = true;
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	PathfindCell *ra3Seeded = nullptr;
	if (m_ra3HeapOn)
	{
		// OpenCNC (push E change 1): Red Alert 3's heap; an extend's seeds (ra3SeedSearch, 6A61A0), the old path's last cell
		// the start; none: the unit's cell
		m_openList.reset();
		if (!ra3ExtendSeedOld())
			ra3Seeded = ra3SeedSearch(parentCell, goalCell, centerInCell);
		if (ra3Seeded == nullptr)
		{
			parentCell->ra3MarkOpen();
			ra3HeapPush(parentCell, parentCell->getTotalCost());
		}
	}
	else
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}
	m_ra3SeedPath = nullptr;
	m_ra3SeedNode = nullptr;

	// "closed" list is initially empty
	m_closedList.reset();

	Int cellCount = 0;
	// OpenCNC (P0-5 path cap): Red Alert 3's NORMAL search (C18BB0)
	ra3BeginSearch(1.0f, ra3Seeded != nullptr ? ra3Seeded : parentCell, m_ra3WantPartial);
	// (aiwalls step 1, round 24 C 24.4.2: the start's progress; round 25 C b3, E1: 68C0C0's: ra3StartProgress; push E: the
	// seeds have theirs)
	if (m_ra3HierPath != nullptr && !ra3Hier24Old() && ra3Seeded == nullptr)
	{
		Real dist = 0.0f, nodeZ = 0.0f;
		parentCell->setRA3Progress(ra3StartProgress(*from, dist, nodeZ));
	}

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( m_ra3HeapOn ? !m_ra3Heap.empty() : !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		if (m_ra3HeapOn) {
			PathfindCell *popped = ra3HeapPop();	// (push E change 1)
			if (popped == nullptr)
				break;
			parentCell = popped;
		} else {
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);
		}

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
#ifdef INTENSE_DEBUG
			DEBUG_LOG(("internal find path SUCCESS..."));
			Int count = 0;
			if (cellCount>1000 && obj) {
				show = true;
				DEBUG_LOG(("cells %d obj %s %x from (%f,%f) to(%f, %f)", count, obj->getTemplate()->getName().str(), obj, from->x, from->y, to->x, to->y));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big path", false);
			}
#endif
			if (show)
				debugShowSearch(true);

			m_isTunneling = false;
			// construct and return path
			Path *path =  buildActualPath( obj, locomotorSet.getValidSurfaces(), from, goalCell, centerInCell, false );
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding)
			{
				parentCell->releaseInfo();
				cleanOpenAndClosedLists();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return path;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		// OpenCNC (P0-5 path cap, rules 4): the best cell (6AEA20), then the cap (6AA960: no expansion at it)
		if (m_ra3TrackBest)
			ra3NoteBest(obj, parentCell, goalCell, radius, centerInCell, isCrusher, locomotorSet.getValidSurfaces());
		if (ra3CapReached())
			break;

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		cellCount += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);

	}

	// failure - goal cannot be reached
#if defined(RTS_DEBUG)
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("internal find path FAILURE..."));
#endif
	if (TheGlobalData->m_debugAI == AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(nullptr, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = sqrt(dx*dx+dy*dy)/(PATHFIND_CELL_SIZE_F/2);
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}

	if (obj) {
#ifdef DUMP_PERF_STATS
		TheGameLogic->incrementOverallFailedPathfinds();
#endif
#ifdef STATE_MACHINE_DEBUG
		if( obj->getAIUpdateInterface() )
		{
			DEBUG_LOG(("state %s", obj->getAIUpdateInterface()->getCurrentStateName().str()));
		}
#endif
	}
#endif

#ifdef DEBUG_LOGGING
	if (obj)
	{
		Bool valid;
		valid = validMovementPosition( isCrusher, obj->getLayer(), locomotorSet, to ) ;

		DEBUG_LOG(("%d Pathfind failed from (%f,%f) to (%f,%f), OV %d --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y, valid));
		DEBUG_LOG(("Unit '%s', time %f, cells %d", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f,cellCount));
	}
#endif

	// OpenCNC (P0-5 path cap, rules 4; 6B26E0): computePath's search, cut by the cap or with its open list run out (the
	// same failure branch, 69B5E0), gives the partial path to its best cell; none: no path, as before
	if (m_ra3TrackBest && m_ra3Best != nullptr)
	{
		PathfindCell *best = m_ra3Best;
		m_ra3Best = nullptr;
		m_isTunneling = false;
		Path *partial = buildActualPath( obj, locomotorSet.getValidSurfaces(), from, best, centerInCell, false );
		m_ra3LastPartial = partial != nullptr;
#if RETAIL_COMPATIBLE_PATHFINDING
		if (!s_useFixedPathfinding)
		{
			goalCell->releaseInfo();
			cleanOpenAndClosedLists();
		}
		else
#endif
		{
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
		}
		return partial;
	}
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding)
	{
		goalCell->releaseInfo();
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}

/**
 * Checks to see if there is enough path width at this cell for ground
 * movement.  Returns the width available.
 */
Int Pathfinder::clearCellForDiameter(Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter)
{
	Int radius = pathDiameter/2;
	Int numCellsAbove = radius;
	if (radius==0) numCellsAbove++;
	Int i, j;
	Bool clear = true;
	Bool cutCorners = false;
	if (radius>1) {
		cutCorners = true;
		// We remove the outside corner cells from the check.
	}
	for (i=cellX-radius; i<cellX+numCellsAbove; i++) {
		Bool xMinOrMax = (i==cellX-radius) || (i==cellX+numCellsAbove-1);
		for (j=cellY-radius; j<cellY+numCellsAbove; j++) {
			Bool yMinOrMax = (j==cellY-radius) || (j==cellY+numCellsAbove-1);
			if (xMinOrMax && yMinOrMax && cutCorners) {
				continue; // this is an outside corner cell, and we are cutting corners. jba. :)
			}
			PathfindCell	*cell = getCell(layer, i, j);
			if (cell) {
				if (cell->getType() != PathfindCell::CELL_CLEAR) {
					if (cell->getType() == PathfindCell::CELL_OBSTACLE) {
						if (cell->isObstacleFence()) {
							if (!crusher) {
								clear = false;
							}
						} else {
							clear = false;
						}
					} else {
						clear = false;
					}
				}
				if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED && pathDiameter>=2) {
					Object *obj = TheGameLogic->findObjectByID(cell->getPosUnit());
					if (obj) {
						if (crusher) {
							if (obj->getCrushableLevel()>1) {
								clear = false;
							}
						} else {
							if (obj->getCrushableLevel()>0) {
								clear = false;
							}
						}
					}
				}
			} else {
				return false; // off the map.
			}
			if (!clear) break;
		}
	}
	if (clear) {
		if (radius==0) return 1;
		return 2*radius;
	}
	if (pathDiameter < 2) return 0;
	return clearCellForDiameter(crusher, cellX, cellY, layer, pathDiameter-2);
}

/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildGroundPath(Bool isCrusher, const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Int pathDiameter )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == nullptr") );

	Path *path = newInstance(Path);

	prependCells(path, fromPos, goalCell, center);

	// cleanup the path by checking line of sight
	path->optimizeGroundPath( isCrusher, pathDiameter );


#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		PathNode *node = path->getFirstNode();
		for( ; node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = color.green = 1;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( node = path->getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}

/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildHierarchicalPath( const Coord3D *fromPos, PathfindCell *goalCell )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildHierarchicalPath: goalCell == nullptr") );

	Path *path = newInstance(Path);

	prependCells(path, fromPos, goalCell, true);

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
	// Expand the hierarchical path around the starting point. jba [8/24/2003]
	// This allows the unit to get around friendly units that may be near it.
	Coord3D pos = *path->getFirstNode()->getPosition();
	Coord3D minPos = pos;
	minPos.x -= PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	minPos.y -= PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	Coord3D maxPos = pos;
	maxPos.x += PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	maxPos.y += PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	ICoord2D cellNdxMin, cellNdxMax;
	worldToCell(&minPos, &cellNdxMin);
	worldToCell(&maxPos, &cellNdxMax);
	Int i, j;
	for (i=cellNdxMin.x; i<=cellNdxMax.x; i++) {
		for (j=cellNdxMin.y; j<=cellNdxMax.y; j++) {
			m_zoneManager.setPassable(i, j, true);
		}
	}
#endif

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		Int i;
		for (i=0; i<3; i++)
		for( PathNode *node = path->getFirstNode(); node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = 1;
			color.green = 0.4f;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}


struct MADStruct
{
	Pathfinder					*thePathfinder;
	Object							*obj;
	ObjectID						ignoreID;
};

/*static*/ Int Pathfinder::moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	MADStruct* d = (MADStruct*)userData;
	if (to) {
		if (to->getPosUnit()==INVALID_ID) {
			return 0;
		}
		if (to->getPosUnit()==d->obj->getID()) {
			return 0;	// It's us.
		}
		if (to->getPosUnit()==d->ignoreID) {
			return 0;	 // It's the one we are ignoring.
		}
		Object *otherObj = TheGameLogic->findObjectByID(to->getPosUnit());
		if (otherObj==nullptr) return 0;
		if (d->obj->getRelationship(otherObj)!=ALLIES) {
			return 0;  // Only move allies.
		}
		if (otherObj && otherObj->getAI() && !otherObj->getAI()->isMoving()) {
#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
			//Kris: Patch 1.01 November 3, 2003
			//Black Lotus exploit fix -- moving while hacking.
			if( otherObj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || otherObj->getAI()->isBusy() )
			{
				return 0; // Packing or unpacking objects for example
			}
#endif
			//DEBUG_LOG(("Moving ally"));
			otherObj->getAI()->aiMoveAwayFromUnit(d->obj, CMD_FROM_AI);
		}
	}

	return 0;	// keep going
}

void Pathfinder::moveAlliesAwayFromDestination(Object *obj,const Coord3D& destination)
{
	MADStruct info;
	info.obj = obj;
	info.ignoreID = obj->getAI()->getIgnoredObstacleID();
	info.thePathfinder = this;
	PathfindLayerEnum layer = obj->getLayer();
	if (layer==LAYER_GROUND) {
		layer = TheTerrainLogic->getLayerForDestination(&destination);
	}
	iterateCellsAlongLine(*obj->getPosition(), destination, layer, moveAlliesDestinationCallback, &info);

}


struct GroundCellsStruct
{
	Pathfinder					*thePathfinder;
	Bool								centerInCell;
	Int									pathDiameter;
	PathfindCell				*goalCell;
	Bool								crusher;
};

/*static*/ Int Pathfinder::groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	GroundCellsStruct* d = (GroundCellsStruct*)userData;
	if (from && to) {
			if (to->hasInfo()) {
				if (to->getOpen() || to->getClosed())
				{
					// already on one of the lists
					return 1; // abort.
				}
			}
			// See how wide the cell is.
			Int clearDiameter = d->thePathfinder->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->pathDiameter);
			if (clearDiameter != d->pathDiameter) {
				return 1;
			}
			ICoord2D newCellCoord;
			newCellCoord.x = to_x;
			newCellCoord.y = to_y;
			if (!to->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
 				return 1;
			}

			UnsignedInt newCostSoFar = from->getCostSoFar() + 0.5f*COST_ORTHOGONAL;
			to->setBlockedByAlly(false);

			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );
			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			// insert to in open list such that open list is sorted, smallest total path cost first
			to->putOnSortedOpenList( d->thePathfinder->m_openList );
	}

	return 0;	// keep going
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findGroundPath( const Coord3D *from,
													 const Coord3D *rawTo, Int pathDiameter, Bool crusher)
{
	GZTag gzTag( GZT_FINDGROUND );	// (GZ5 gzreads)
	gzNoted( "findGroundPath" );	// (GZ2)
	PerfStats::PathScope perfScope(PerfStats::PP_GROUND);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("Pathfinder::findGroundPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("Find ground path..."));
#endif
	Bool centerInCell = false;

	m_zoneManager.clearPassableFlags();
	Bool isHuman = true;

	Path *hPat = internal_findHierarchicalPath(isHuman, LOCOMOTORSURFACE_GROUND, from, rawTo, false, false);
	if (hPat) {
		deleteInstance(hPat);
	}	else {
		m_zoneManager.setAllPassable();
	}

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug."));
		return nullptr;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (m_isMapReady == false) {
		return nullptr;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);

	ICoord2D cell;
	worldToCell( to, &cell );

	if (pathDiameter!=clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)) {
		Int offset=1;
		ICoord2D newCell;
		const Int MAX_OFFSET = 8;
		while (offset<MAX_OFFSET) {
			newCell = cell;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			offset++;
			cell = newCell;
		}
		if (offset >= MAX_OFFSET) {
			return nullptr;
		}
	}

	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, cell.x, cell.y );
	if (goalCell == nullptr) {
		return nullptr;
	}
	if (!goalCell->allocateInfo(cell)) {
		return nullptr;
	}

	// determine start cell
	ICoord2D startCellNdx;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == nullptr) {
#if RETAIL_COMPATIBLE_PATHFINDING
		if (s_useFixedPathfinding)
#endif
		{
			goalCell->releaseInfo();
		}
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &startCellNdx);
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}


	Int zone1, zone2;
	// m_isCrusher = false;
	zone1 = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, goalCell->getZone());

	//DEBUG_LOG(("Zones %d to %d", zone1, zone2));

	if ( zone1 != zone2) {
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}
	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	// TheSuperHackers @fix helmutbuhler This was originally uninitialized and in the loop below.
#if RETAIL_COMPATIBLE_CRC
	UnsignedInt newCostSoFar = 0;
#endif

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	Int cellCount = 0;
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
#ifdef INTENSE_DEBUG
	DEBUG_LOG((" time %d msec %d cells", (::GetTickCount()-startTimeMS), cellCount));
	DEBUG_LOG((" SUCCESS"));
#endif
#if defined(RTS_DEBUG)
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS;
			if (show)
				debugShowSearch(true);
#endif
			m_isTunneling = false;
			// construct and return path
			Path *path =  buildGroundPath(crusher, from, goalCell, centerInCell, pathDiameter );
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding)
			{
				parentCell->releaseInfo();
				cleanOpenAndClosedLists();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return path;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		GroundCellsStruct info;
		info.thePathfinder = this;
		info.centerInCell = centerInCell;
		info.pathDiameter = pathDiameter;
		info.goalCell = goalCell;
		info.crusher = crusher;
		ICoord2D start, end;
		start.x = parentCell->getXIndex();
		start.y = parentCell->getYIndex();
		end.x = goalCell->getXIndex();
		end.y = goalCell->getYIndex();
		iterateCellsAlongLine(start, end, parentCell->getLayer(), groundCellsCallback, &info);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] =
		{
			{ 1, 0 },
			{ 0, 1 },
			{ -1, 0 },
			{ 0, -1 },
			{ 1, 1 },
			{ -1, 1 },
			{ -1, -1 },
			{ 1, -1 }
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = { 0 };

		// TheSuperHackers @fix Mauller 23/05/2025 Fixes uninitialized variable.
#if RETAIL_COMPATIBLE_CRC
		// newCostSoFar defined in outer block.
#else
		UnsignedInt newCostSoFar = 0;
#endif

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == nullptr)
				continue;

			if ((newCell->getLayer()==LAYER_GROUND) && !m_zoneManager.isPassable(newCellCoord.x, newCellCoord.y)) {
				// check if we are within 3.
				Bool passable = false;
				if (m_zoneManager.clipIsPassable(newCellCoord.x+3, newCellCoord.y+3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x-3, newCellCoord.y+3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x+3, newCellCoord.y-3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x-3, newCellCoord.y-3)) passable = true;
				if (!passable) continue;
			}

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists
					onList = true;
				}
			}
			Int clearDiameter = 0;
			if (newCell!=goalCell) {

				if (i>=firstDiagonal) {
					// make sure one of the adjacent sides is open.
					if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
						continue;
					}
				}

				// See how wide the cell is.
				clearDiameter = clearCellForDiameter(crusher, newCellCoord.x, newCellCoord.y, newCell->getLayer(), pathDiameter);
				if (newCell->getType() != PathfindCell::CELL_CLEAR) {
					continue;
				}
				if (newCell->getPinched()) {
					continue;
				}
				neighborFlags[i] = true;

				if (!newCell->allocateInfo(newCellCoord)) {
					// Out of cells for pathing...
 					continue;
				}
				cellCount++;

#if RETAIL_COMPATIBLE_CRC
				// TheSuperHackers @fix helmutbuhler 11/06/2025 The indentation was wrong on retail here.
				newCostSoFar = newCell->costSoFar( parentCell );
				if (clearDiameter<pathDiameter) {
					int delta = pathDiameter-clearDiameter;
					newCostSoFar += 0.6f*(delta*COST_ORTHOGONAL);
				}
				newCell->setBlockedByAlly(false);
			}
#else
			}
			newCostSoFar = newCell->costSoFar( parentCell );
			if (clearDiameter<pathDiameter) {
				int delta = pathDiameter-clearDiameter;
				newCostSoFar += 0.6f*(delta*COST_ORTHOGONAL);
			}
			newCell->setBlockedByAlly(false);
#endif
			Int costRemaining = 0;
			costRemaining = newCell->costToGoal( goalCell );

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}
			newCell->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			newCell->putOnSortedOpenList( m_openList );
		}
	}
	// failure - goal cannot be reached
#ifdef INTENSE_DEBUG
	DEBUG_LOG((" FAILURE"));
#endif
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(nullptr, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = sqrt(dx*dx+dy*dy)/(PATHFIND_CELL_SIZE_F/2);
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}
#endif

	DEBUG_LOG(("%d FindGroundPath failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y));
	DEBUG_LOG(("time %f", (::GetTickCount()-startTimeMS)/1000.0f));

#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding)
	{
		goalCell->releaseInfo();
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
void Pathfinder::processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &delta, PathfindCell *parentCell,
																				 PathfindCell *goalCell, zoneStorageType parentZone,
																				 zoneStorageType *examinedZones, Int &numExZones,
																				 Bool crusher, Int &cellCount)
{
	if (scanCell.x<m_extent.lo.x || scanCell.x>m_extent.hi.x ||
		scanCell.y<m_extent.lo.y || scanCell.y>m_extent.hi.y) {
		return;
	}
#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
	if (parentZone == PathfindZoneManager::UNINITIALIZED_ZONE) {
		return;
	}
#endif
	if (parentZone == m_zoneManager.getBlockZone(LOCOMOTORSURFACE_GROUND,
		crusher, scanCell.x, scanCell.y, m_map)) {
		PathfindCell *newCell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
		if (newCell->hasInfo() && (newCell->getOpen() || newCell->getClosed())) return; // already looked at this one.
#else
		if( !newCell->hasInfo() )
		{
 			return;
		}

		if( newCell->getOpen() || newCell->getClosed() )
			return; // already looked at this one.
#endif

		ICoord2D adjacentCell = scanCell;
		//DEBUG_ASSERTCRASH(parentZone==newCell->getZone(), ("Different zones?"));
		if (parentZone!=newCell->getZone()) return;
		adjacentCell.x += delta.x;
		adjacentCell.y += delta.y;
		if (adjacentCell.x<m_extent.lo.x || adjacentCell.x>m_extent.hi.x ||
			adjacentCell.y<m_extent.lo.y || adjacentCell.y>m_extent.hi.y) {
			return;
		}
		PathfindCell *adjNewCell = getCell(LAYER_GROUND, adjacentCell.x, adjacentCell.y);
		if (adjNewCell->hasInfo() && (adjNewCell->getOpen() || adjNewCell->getClosed())) return; // already looked at this one.
		// (aiwalls step 3, 6A6770) counted here, before the zone tests, not once opened (m_ra3HierCount24)
		if (m_ra3HierCount24)
			cellCount++;
		zoneStorageType parentGlobalZone = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, crusher, parentZone);

		/// @todo - somehow out of bounds or bogus newZone.
		zoneStorageType newZone = m_zoneManager.getBlockZone(LOCOMOTORSURFACE_GROUND,
							crusher, adjacentCell.x, adjacentCell.y, m_map);
		zoneStorageType newGlobalZone = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, crusher, newZone);
		if (newGlobalZone != parentGlobalZone) {
			return; // can't step over. jba.
		}
		Int j;
		Bool found=false;
		for (j=0; j<numExZones; j++) {
			if (examinedZones[j] == newZone) {
				found = true;
				break;
			}
		}
		if (found) {
			return;
		}

#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
		// TheSuperHackers @bugfix Caball009 14/09/2026 Check newCell->m_info before accessing it to prevent a possible crash.
		// The Zero Hour / non-retail compatible pathfinding code performs this check earlier in the function.
		if (newCell->allocateInfo(scanCell) && !newCell->getOpen() && !newCell->getClosed())
#endif
		{
			newCell->putOnClosedList(m_closedList);
		}

		if (adjNewCell->allocateInfo(adjacentCell))
		{

			if (!m_ra3HierCount24)
				cellCount++;
			Int curCost = adjNewCell->costToHierGoal(parentCell);
			Int remCost = adjNewCell->costToHierGoal(goalCell);
			if (adjNewCell->getPinched() || newCell->getPinched()) {
				curCost += 2*COST_ORTHOGONAL;
			}	else {
				examinedZones[numExZones] = newZone;
				numExZones++;
			}

			adjNewCell->setCostSoFar(parentCell->getCostSoFar() + curCost);
			adjNewCell->setTotalCost(adjNewCell->getCostSoFar()+remCost);
			adjNewCell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			adjNewCell->putOnSortedOpenList( m_openList );
		}

	}
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findHierarchicalPath( Bool isHuman, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *to, Bool crusher)
{
	GZTag gzTag( GZT_HIER );	// (GZ5 gzreads)
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, FALSE);
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findClosestHierarchicalPath( Bool isHuman, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *to, Bool crusher)
{
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, TRUE);
}



/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from,
													 const Coord3D *rawTo, Bool crusher, Bool closestOK)
{
	PerfStats::PathScope perfScope(PerfStats::PP_HIER);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("Pathfinder::findGroundPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug."));
		return nullptr;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (m_isMapReady == false) {
		return nullptr;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);

	ICoord2D cell;
	worldToCell( to, &cell );

	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, cell.x, cell.y );
	if (!goalCell) {
		return nullptr;
	}

	if (!goalCell->allocateInfo(cell)) {
		return nullptr;
	}

	// determine start cell
	ICoord2D startCellNdx;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (!parentCell) {
		return nullptr;
	}

	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &startCellNdx);
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}

	Int zone1, zone2;
	// m_isCrusher = false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSurface, false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSurface, false, goalCell->getZone());

	if ( zone1 != zone2) {
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}

	parentCell->startPathfind(goalCell);

	// "closed" list is initially empty
	m_closedList.reset();

	Int cellCount = 0;

	zoneStorageType goalBlockZone;
	ICoord2D goalBlockNdx;
	if (goalCell->getLayer()==LAYER_GROUND) {
		goalBlockZone = m_zoneManager.getBlockZone(locomotorSurface,
			crusher, goalCell->getXIndex(), goalCell->getYIndex(), m_map);

		goalBlockNdx.x = goalCell->getXIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		goalBlockNdx.y = goalCell->getYIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
	}	else {
		goalBlockZone = goalCell->getZone();
		goalBlockNdx.x = -1;
		goalBlockNdx.y = -1;
	}

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	if (parentCell->getLayer()!=LAYER_GROUND) {
		PathfindLayerEnum layer = parentCell->getLayer();
		// We're starting on a bridge, so link to land at the bridge end points.
		ICoord2D ndx;
		ICoord2D toNdx;
		m_layers[layer].getStartCellIndex(&ndx);
		m_layers[layer].getEndCellIndex(&toNdx);
 		PathfindCell *cell = getCell(LAYER_GROUND, toNdx.x, toNdx.y);
		PathfindCell *startCell = getCell(LAYER_GROUND, ndx.x, ndx.y);
		if (cell && startCell) {
			// Close parent cell;
			parentCell->removeFromOpenList(m_openList);
			parentCell->putOnClosedList(m_closedList);
			if (!startCell->allocateInfo(ndx)) {
				// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
				// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
#if RETAIL_COMPATIBLE_PATHFINDING
				if (!s_useFixedPathfinding) {
					s_useFixedPathfinding = true;
					forceCleanCells();
				}
				else
#endif
				{
					cleanOpenAndClosedLists();
					goalCell->releaseInfo();
				}
				return nullptr;
			}
			startCell->setParentCellHierarchical(parentCell);
			cellCount++;
			Int curCost = startCell->costToHierGoal(parentCell);
			Int remCost = startCell->costToHierGoal(goalCell);
			startCell->setCostSoFar(curCost);
			startCell->setTotalCost(remCost);
			startCell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			startCell->putOnSortedOpenList( m_openList );

			cellCount++;
			if(!cell->allocateInfo(toNdx)) {
				// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
				// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
#if RETAIL_COMPATIBLE_PATHFINDING
				if (!s_useFixedPathfinding) {
					s_useFixedPathfinding = true;
					forceCleanCells();
				}
				else
#endif
				{
					cleanOpenAndClosedLists();
					goalCell->releaseInfo();
				}
				return nullptr;
			}
			curCost = cell->costToHierGoal(parentCell);
			remCost = cell->costToHierGoal(goalCell);
			cell->setCostSoFar(curCost);
			cell->setTotalCost(remCost);
			cell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			cell->putOnSortedOpenList( m_openList );
		}
	}

	PathfindCell *closestCell = nullptr;
	Real closestDistSqr = sqr(HUGE_DIST);
	const Bool ra3HierCap = ra3PathCapOn();	// OpenCNC (P0-5 path cap): 6AB980's cut
	Bool ra3HierCut = false;
	// (aiwalls steps 3 + 4, round 24 C 24.4.1 (4) / 24.4.3 (2), hp24 E1) 6A6770's count (processHierarchicalCell) with
	// its cap, and 6AB980's order (the cut tested before the popped node may become the closest). GGC_RA3_HIER34_OLD=1
	// (or GGC_RA3_HIER24_OLD=1): as before
	const Bool ra3Hier34 = ra3HierCap && !ra3Hier24Old()
		&& !( GGC_LOGIC_ENV("GGC_RA3_HIER34_OLD") && GGC_LOGIC_ENV("GGC_RA3_HIER34_OLD")[0] == '1' );
	m_ra3HierCount24 = ra3Hier34;
	const Int ra3HierCellCap = ra3Hier34 ? RA3_HIER_CELL_CAP24 : RA3_HIER_CELL_CAP;
	// OpenCNC (round 25 C b4, E1: 6AB380 / 6AB630; GGC_RA3_HIER_RESUME_OLD=1: afresh) the unit's search cut last time toward
	// the same goal goes on: its open list put back in its order (sorted in: ours is no heap here, a stand-in for the
	// original's push_back + make_heap 692C00), its closed list in its order (each to the head: the original's order the
	// other way round), the closest so far kept and measured again to this goal; the count from 0 (69B450); the new start
	// only when in neither list (else its restored values); the cut's 17 cells measured from the new start. Another goal,
	// a start off the ground, or a cell it cannot have: afresh
	const Bool ra3Resume = ra3Hier34 && !ra3HierResumeOld() && m_ra3HierObj != INVALID_ID;
	if (!ra3Resume && m_ra3HierObj != INVALID_ID)
		m_ra3HierResume.erase(m_ra3HierObj);
	if (ra3Resume)
	{
		std::map<ObjectID, RA3HierResume>::iterator it = m_ra3HierResume.find(m_ra3HierObj);
		if (it != m_ra3HierResume.end())
		{
			const RA3HierResume r = it->second;
			m_ra3HierResume.erase(it);
			Bool ok = r.goalX == goalCell->getXIndex() && r.goalY == goalCell->getYIndex() && r.goalLayer == goalCell->getLayer()
				&& parentCell->getLayer() == LAYER_GROUND;
			std::vector<PathfindCell *> cells;
			for (Int pass = 0; pass < 2 && ok; ++pass)
			{
				const std::vector<RA3HierResumeCell> &list = pass == 0 ? r.open : r.closed;
				for (size_t k = 0; k < list.size() && ok; ++k)
				{
					PathfindCell *c = getCell(list[k].layer, list[k].x, list[k].y);
					ICoord2D xy;
					xy.x = list[k].x;
					xy.y = list[k].y;
					if (c == nullptr || (c != parentCell && c != goalCell && c->hasInfo() && (c->getOpen() || c->getClosed())))
						ok = FALSE;
					else if (!c->allocateInfo(xy))
						ok = FALSE;
					else
						cells.push_back(c);
				}
			}
			if (ok)
			{
				Bool startRestored = FALSE;
				for (size_t k = 0; k < cells.size(); ++k)
					if (cells[k] == parentCell)
						startRestored = TRUE;
				if (startRestored && parentCell->getOpen())
					parentCell->removeFromOpenList(m_openList);
				size_t n = 0;
				for (Int pass = 0; pass < 2; ++pass)
				{
					const std::vector<RA3HierResumeCell> &list = pass == 0 ? r.open : r.closed;
					for (size_t k = 0; k < list.size(); ++k, ++n)
					{
						PathfindCell *c = cells[n];
						c->setCostSoFar(list[k].cost);
						c->setTotalCost(list[k].total);
						PathfindCell *p = list[k].hasParent ? getCell(list[k].playerLayer, list[k].px, list[k].py) : nullptr;
						if (p != nullptr && p->hasInfo())
							c->setParentCellHierarchical(p);
						else
							c->clearParentCell();
					}
				}
				n = 0;
				for (size_t k = 0; k < r.open.size(); ++k, ++n)
					cells[n]->putOnSortedOpenList(m_openList);
				for (size_t k = 0; k < r.closed.size(); ++k, ++n)
					cells[n]->putOnClosedList(m_closedList);
				closestCell = getCell(r.closestLayer, r.closestX, r.closestY);
				if (closestCell != nullptr && closestCell->hasInfo())
				{
					const Real cdx = IABS(goalCell->getXIndex() - closestCell->getXIndex());
					const Real cdy = IABS(goalCell->getYIndex() - closestCell->getYIndex());
					closestDistSqr = cdx * cdx + cdy * cdy;
				}
				else
					closestCell = nullptr;
				if (getenv("GGC_PATH_LOG") != nullptr)
					fprintf(stderr, "[hier] f%u %u: resumed (open %d, closed %d)\n", TheGameLogic->getFrame(), (unsigned)m_ra3HierObj,
						(int)r.open.size(), (int)r.closed.size());
			}
			else
			{
				// (a cell it could not have back: the ones it took are given back; afresh)
				for (size_t k = 0; k < cells.size(); ++k)
					if (cells[k] != parentCell && cells[k] != goalCell && !cells[k]->getOpen() && !cells[k]->getClosed())
						cells[k]->releaseInfo();
			}
		}
	}

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		zoneStorageType parentZone;
		if (parentCell->getLayer()==LAYER_GROUND) {
			parentZone = m_zoneManager.getBlockZone(locomotorSurface,
				crusher, parentCell->getXIndex(), parentCell->getYIndex(), m_map);
		}	else {
			parentZone = parentCell->getZone();
		}

		Bool reachedGoal = false;

		Int blockX = parentCell->getXIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		Int blockY = parentCell->getYIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		if (parentZone == goalBlockZone) {
			if (goalBlockNdx.x == -1 || (blockX==goalBlockNdx.x && blockY == goalBlockNdx.y)) {
				reachedGoal = true;
			} else {
				DEBUG_LOG(("Hmm, got match before correct cell."));
			}
		}

		ICoord2D zoneBlockExtent;
		m_zoneManager.getExtent(zoneBlockExtent);

		if (!reachedGoal && m_zoneManager.interactsWithBridge(parentCell->getXIndex(), parentCell->getYIndex())) {
			Int i;
			for (i=0; i<=LAYER_LAST; i++) {
				if (m_layers[i].isUnused() || m_layers[i].isDestroyed()) {
					continue;
				}
				ICoord2D ndx;
				ICoord2D toNdx;
				m_layers[i].getStartCellIndex(&ndx);
				m_layers[i].getEndCellIndex(&toNdx);
				if (ndx.x/PathfindZoneManager::ZONE_BLOCK_SIZE != blockX ||
						ndx.y/PathfindZoneManager::ZONE_BLOCK_SIZE != blockY) {
					m_layers[i].getStartCellIndex(&toNdx);
					m_layers[i].getEndCellIndex(&ndx);
				}
				if (ndx.x<0 || ndx.y<0) continue;
				if (toNdx.x<0 || toNdx.y<0) continue;
				if (ndx.x/PathfindZoneManager::ZONE_BLOCK_SIZE == blockX &&
						ndx.y/PathfindZoneManager::ZONE_BLOCK_SIZE == blockY) {
					// Bridge connects to this block.
					Int bridgeZone = m_zoneManager.getBlockZone(locomotorSurface, crusher, ndx.x, ndx.y, m_map);
					if (bridgeZone != parentZone) {
						continue;
					}
					// We have a winner.
					if (m_layers[i].getZone() == goalBlockZone) {
						reachedGoal = true;
						break;
					}
 					PathfindCell *cell = getCell(LAYER_GROUND, toNdx.x, toNdx.y);
					if (!cell)
						continue;

					if (cell->hasInfo() && (cell->getClosed() || cell->getOpen()))
						continue;

					PathfindCell *startCell = getCell(LAYER_GROUND, ndx.x, ndx.y);
					if (!startCell)
						continue;

					if (startCell != parentCell) {
						if(!startCell->allocateInfo(ndx)) {
							// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
							// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
#if RETAIL_COMPATIBLE_PATHFINDING
							if (!s_useFixedPathfinding) {
								s_useFixedPathfinding = true;
								forceCleanCells();
							}
							else
#endif
							{
								cleanOpenAndClosedLists();
								goalCell->releaseInfo();
							}
							return nullptr;
						}
						startCell->setParentCellHierarchical(parentCell);
						if (!startCell->getClosed() && !startCell->getOpen()) {
							startCell->putOnClosedList(m_closedList);
						}
					}
					if(!cell->allocateInfo(toNdx)) {
						// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
						// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
#if RETAIL_COMPATIBLE_PATHFINDING
						if (!s_useFixedPathfinding) {
							s_useFixedPathfinding = true;
							forceCleanCells();
						}
						else
#endif
						{
							cleanOpenAndClosedLists();
							goalCell->releaseInfo();
						}
						return nullptr;
					}
					cell->setParentCellHierarchical(startCell);

					cellCount++;
					Int curCost = cell->costToHierGoal(startCell);
					Int remCost = cell->costToHierGoal(goalCell);

					cell->setCostSoFar(startCell->getCostSoFar() + curCost);
					cell->setTotalCost(cell->getCostSoFar()+remCost);
					cell->setParentCellHierarchical(startCell);
					// insert newCell in open list such that open list is sorted, smallest total path cost first
					cell->putOnSortedOpenList( m_openList );

				}
			}
		}

		if (reachedGoal)
		{
			if (parentCell != goalCell) {
				goalCell->setParentCellHierarchical(parentCell);
			}
			// success - found a path to the goal

			m_isTunneling = false;
			// construct and return path
			Path *path =  buildHierarchicalPath( from, goalCell );
#if defined(RTS_DEBUG)
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
			show |= (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS);
			if (show)	{
				debugShowSearch(true);
			}
#endif
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding)
			{
				if (goalCell->hasInfo() && !goalCell->getClosed() && !goalCell->getOpen()) {
					goalCell->releaseInfo();
				}
				parentCell->releaseInfo();
				cleanOpenAndClosedLists();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
			}
			return path;
		}

#if defined(RTS_DEBUG)
#if 0
		Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
		show |= (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS);
		if (show)	{
			extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 			RGBColor color;
			color.blue = 1;
			color.red = 1;
			color.green = 0;
			Coord3D pos;
			pos.x = ((blockX+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
			pos.y = ((blockY+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, 5*PATHFIND_CELL_SIZE_F, 300, color);
		}
#endif
#endif
		// (aiwalls step 4) 6AB980 tests its cut first, with the closest so far (this node not yet among them)
		if (ra3Hier34 && cellCount >= ra3HierCellCap && closestCell != nullptr)
		{
			ICoord2D ra3From;
			worldToCell(&clipFrom, &ra3From);
			const Int ex = closestCell->getXIndex() - ra3From.x;
			const Int ey = closestCell->getYIndex() - ra3From.y;
			if (ex * ex + ey * ey >= RA3_HIER_CUT_DIST_SQR)
			{
				ra3HierCut = true;
				break;
			}
		}

		Real dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
		Real dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
		Real distSqr = dx*dx+dy*dy;
		if (distSqr < closestDistSqr) {
			closestCell = parentCell;
			closestDistSqr = distSqr;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		// OpenCNC (P0-5 path cap, rules 4; 6AB980): past its cap the search stops once its closest node is 17 RA3 cells
		// (34 of ours) or more from the start, and gives the route to it (6ABD90); nearer, it goes on
		if (ra3HierCap && !ra3Hier34 && cellCount >= RA3_HIER_CELL_CAP && closestCell != nullptr)
		{
			ICoord2D ra3From;
			worldToCell(&clipFrom, &ra3From);
			const Int ex = closestCell->getXIndex() - ra3From.x;
			const Int ey = closestCell->getYIndex() - ra3From.y;
			if (ex * ex + ey * ey >= RA3_HIER_CUT_DIST_SQR)
			{
				ra3HierCut = true;
				break;
			}
		}

		Int i;
		zoneStorageType examinedZones[PathfindZoneManager::ZONE_BLOCK_SIZE];
		Int numExZones = 0;
		// Left side.
		if (blockX>0) {
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.x = blockX*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.y = (blockY*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.y += offset;
				ICoord2D delta;
				delta.x = -1; // left side moves -1.
				delta.y = 0;

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if ( cell->hasInfo() && (cell->getClosed() || cell->getOpen()) ) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
		// Right side.
		if (blockX<zoneBlockExtent.x-1) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.x = blockX*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE-1;
				scanCell.y = (blockY*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.y += offset;
				ICoord2D delta;
				delta.x = 1; // right side moves +1.
				delta.y = 0;

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if ( cell->hasInfo() && (cell->getClosed() || cell->getOpen()) ) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
		// Top side.
		if (blockY>0) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.y = blockY*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.x = (blockX*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.x += offset;
				ICoord2D delta;
				delta.x = 0;
				delta.y = -1;	// Top side moves -1.

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if ( cell->hasInfo() && (cell->getClosed() || cell->getOpen()) ) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
		// Bottom side.
		if (blockY<zoneBlockExtent.y-1) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.y = blockY*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE-1;
				scanCell.x = (blockX*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.x += offset;
				ICoord2D delta;
				delta.x = 0;
				delta.y = 1; // Top side moves +1.

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if ( cell->hasInfo() && (cell->getClosed() || cell->getOpen()) ) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, crusher, cellCount);
			}
		}
	}

	// OpenCNC (round 25 C b4, E1: 6ABD90) cut: its lists and closest kept for the unit's next search toward this goal, and
	// an extend asked for at once (6D9200: ra3TakeHierCut); not cut: nothing kept (the original keeps them but resumes only
	// a cut one: req+169; its other two bits, +181 / +183, not known: E0)
	if (ra3Resume)
	{
		if (ra3HierCut && closestCell != nullptr)
		{
			RA3HierResume r;
			r.goalX = goalCell->getXIndex();
			r.goalY = goalCell->getYIndex();
			r.goalLayer = goalCell->getLayer();
			r.closestX = closestCell->getXIndex();
			r.closestY = closestCell->getYIndex();
			r.closestLayer = closestCell->getLayer();
			for (Int pass = 0; pass < 2; ++pass)
			{
				std::vector<RA3HierResumeCell> &list = pass == 0 ? r.open : r.closed;
				for (PathfindCell *c = (pass == 0 ? m_openList : m_closedList).getHead(); c != nullptr; c = c->getNextOpen())
				{
					RA3HierResumeCell e;
					e.x = c->getXIndex();
					e.y = c->getYIndex();
					e.layer = c->getLayer();
					PathfindCell *p = c->getParentCell();
					e.hasParent = p != nullptr;
					e.px = p != nullptr ? p->getXIndex() : 0;
					e.py = p != nullptr ? p->getYIndex() : 0;
					e.playerLayer = p != nullptr ? p->getLayer() : LAYER_GROUND;
					e.cost = c->getCostSoFar();
					e.total = c->getTotalCost();
					list.push_back(e);
				}
			}
			m_ra3HierResume[m_ra3HierObj] = r;
			m_ra3HierCutFor = m_ra3HierObj;
			if (getenv("GGC_PATH_LOG") != nullptr)
				fprintf(stderr, "[hier] f%u %u: cut, kept (open %d, closed %d)\n", TheGameLogic->getFrame(), (unsigned)m_ra3HierObj,
					(int)r.open.size(), (int)r.closed.size());
		}
		else
			m_ra3HierResume.erase(m_ra3HierObj);
	}

	if ((closestOK || ra3HierCut) && closestCell) {	// (OpenCNC P0-5 path cap: or cut)
		m_isTunneling = false;
		// construct and return path (round 25 C b4 3, round 26 C 26.5.5 (3): a resumed search's chain still runs back to the
		// old start; 6A5550 (gl26.c 5206) walks the parents to the end and cuts nothing, so the prefix stays; the grid search's
		// start progress (b3) takes the route point nearest the unit, so it does not go back)
		Path *path =  buildHierarchicalPath( from, closestCell );

#if RETAIL_COMPATIBLE_PATHFINDING
		if (!s_useFixedPathfinding)
		{
			if (goalCell->hasInfo() && !goalCell->getClosed() && !goalCell->getOpen()) {
				goalCell->releaseInfo();
			}
			cleanOpenAndClosedLists();
		}
		else
#endif
		{
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
		}
		return path;
	}

	// failure - goal cannot be reached
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(nullptr, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = sqrt(dx*dx+dy*dy)/(PATHFIND_CELL_SIZE_F/2);
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}
#endif

	DEBUG_LOG(("%d FindHierarchicalPath failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y));
	DEBUG_LOG(("time %f", (::GetTickCount()-startTimeMS)/1000.0f));

#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding)
	{
		goalCell->releaseInfo();
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}

	return nullptr;
}


/**
 * Does any broken bridge join from and to?
 * True means that if bridge BridgeID is repaired, there is a land path from to to..
 */
Bool Pathfinder::findBrokenBridge(const PathfindLocoProps& locoSet,
																	const Coord3D *from, const Coord3D *to, ObjectID *bridgeID)
{
	GZTag gzTag( GZT_BROKENBRIDGE );	// (GZ5 gzreads)
	gzNoted( "findBrokenBridge" );	// (GZ2)
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);

	Int zone1, zone2;
	*bridgeID = INVALID_ID;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	zone1 = m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, goalCell->getZone());
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	zone1 = m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, zone1);
	zone2 =  m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, zone2);

	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return false;
	}

	// Check broken bridges.
	Int i;
	for (i=0; i<=LAYER_LAST; i++) {
		if (m_layers[i].isDestroyed()) {
			if (m_layers[i].connectsZones(&m_zoneManager, locoSet, zone1, zone2)) {
				*bridgeID = m_layers[i].getBridgeID();
				return true;
			}
		}
	}
	return false;
}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the quick check, only looks at whether the terrain is possible or
 * impossible to path over.  Doesn't take other units into account.
 * False means it is impossible to path.
 * True means it is possible given the terrain, but there may be units in the way.
 */
Bool Pathfinder::clientSafeQuickDoesPathExist( const PathfindLocoProps& locomotorSet,
																const Coord3D *from,
																const Coord3D *to )
{
	GZTag gzTag( GZT_QUICK );	// (GZ5 gzreads)
	PerfStats::SubScope quickScope( PerfStats::SUB_QUICKPATH );	// (GZ2, reads only)
	PerfStats::count( PerfStats::CNT_QUICK_CALLS );
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	if (!validMovementPosition(false, destinationLayer, locomotorSet, to)) {
		return false;
	}
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	Int zone1, zone2;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	if (goalCell->getType()==PathfindCell::CELL_CLIFF) {
		return false; // No goals on cliffs.
	}
	Bool doingTerrainZone = false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, parentCell->getZone());

	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE) {
		doingTerrainZone = true;
#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
		if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE) {
			// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
			// It is better to return a false positive than a false negative. jba.
			return true;
		}
#endif
	}
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, goalCell->getZone());
	if (goalCell->getType() == PathfindCell::CELL_OBSTACLE) {
		doingTerrainZone = true;
	}
	if (doingTerrainZone) {
		zone1 = parentCell->getZone();
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone1);
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone2 = goalCell->getZone();
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
		zone2 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone2);
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	}
	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return true;
	}
	return FALSE;  // no path exists

}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the quick check, only looks at whether the terrain is possible or
 * impossible to path over.  Doesn't take other units into account.
 * False means it is impossible to path.
 * True means it is possible given the terrain, but there may be units in the way.
 */
Bool Pathfinder::clientSafeQuickDoesPathExistForUI( const PathfindLocoProps& locomotorSet,
																const Coord3D *from,
																const Coord3D *to )
{
	GZTag gzTag( GZT_QUICKUI );	// (GZ5 gzreads)
	gzNoted( "clientSafeQuickDoesPathExistForUI" );	// (GZ2)
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	Int zone1, zone2;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	if (goalCell->getType()==PathfindCell::CELL_CLIFF) {
		return false; // No goals on cliffs.
	}

	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, goalCell->getZone());

	if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE ||
			zone2 == PathfindZoneManager::UNINITIALIZED_ZONE) {
		// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
		// It is better to return a false positive than a false negative. jba.
		return true;
	}
	/* Do the effective terrain zone.  This feedback is for the ui, so we won't take structures into account,
		because if they are visible it will be obvious, and if they are stealthed they should be invisible to the
		pathing as well. jba. */
	zone1 = parentCell->getZone();
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone1);
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone2 = goalCell->getZone();
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	zone2 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone2);
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);

	if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE) {
		// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
		// It is better to return a false positive than a false negative. jba.
		return true;
	}
	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return true;
	}
	return FALSE;  // no path exists

}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the careful check, looks at whether the terrain, buindings and units are possible or
 * impossible to path over.  Takes other units into account.
 * False means it is impossible to path.
 * True means it is possible to path.
 */
Bool Pathfinder::slowDoesPathExist( Object *obj,
																const Coord3D *from,
																const Coord3D *to,
																ObjectID ignoreObject)
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai==nullptr) {
		return false;
	}
	const PathfindLocoProps locoSet = ai->getPathfindLocoProps();
	m_ignoreObstacleID = ignoreObject;
	Path *path = findPath(obj, locoSet, from, to);
	m_ignoreObstacleID = INVALID_ID;
	Bool found = (path!=nullptr);

	deleteInstance(path);
	path = nullptr;

	return found;
}

void Pathfinder::clip( Coord3D *from, Coord3D *to )
{
	ICoord2D fromCell, toCell;
	ICoord2D clipFromCell, clipToCell;
	fromCell.x = REAL_TO_INT_FLOOR(from->x/PATHFIND_CELL_SIZE);
	fromCell.y = REAL_TO_INT_FLOOR(from->y/PATHFIND_CELL_SIZE);
	toCell.x = REAL_TO_INT_FLOOR(to->x/PATHFIND_CELL_SIZE);
	toCell.y = REAL_TO_INT_FLOOR(to->y/PATHFIND_CELL_SIZE);
	if (ClipLine2D(&fromCell, &toCell, &clipFromCell, &clipToCell,&m_extent)) {
		if (fromCell.x!=clipFromCell.x || fromCell.y != clipFromCell.y) {
			from->x = clipFromCell.x*PATHFIND_CELL_SIZE_F + 0.05f;
			from->y = clipFromCell.y*PATHFIND_CELL_SIZE_F + 0.05f;
		}
		if (toCell.x!=clipToCell.x || toCell.y != clipToCell.y) {
			to->x = clipToCell.x*PATHFIND_CELL_SIZE_F + 0.05f;
			to->y = clipToCell.y*PATHFIND_CELL_SIZE_F + 0.05f;
		}
	}

}

struct TightenPathStruct
{
	Object *obj;
	const PathfindLocoProps *locomotorSet;
	PathfindLayerEnum layer;
	Int		radius;
	Bool	center;
	Bool	foundNewDest;
	Coord3D orgDestPos;
	Coord3D newDestPos;
};


/*static*/ Int Pathfinder::tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	TightenPathStruct* d = (TightenPathStruct*)userData;
	if (from == nullptr || to==nullptr) return 0; // failure
	if (d->layer != to->getLayer()) {
		return 0; // failure
	}

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @bugfix Caball009 27/02/2026 This was originally uninitialized.
	// The uninitialized values that retail uses here are usually close to zero as long as foundNewDest == false, otherwise it uses the new values of newDestPos.
	// newDestPos is zero initialized by the caller, so there is no need to check foundNewDest here.
	Coord3D pos = d->newDestPos;
#else
	Coord3D pos = d->orgDestPos;
#endif

	if (!TheAI->pathfinder()->checkForAdjust(d->obj, *d->locomotorSet, true, to_x, to_y, to->getLayer(), d->radius, d->center, &pos, nullptr))
	{
		return 0; // failure
	}
	d->foundNewDest = true;
	d->newDestPos = pos;

	return 0; // success but continue
}

/* Returns the cost, which is in the same units as coord3d distance. */
void Pathfinder::tightenPath(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *from,
		const Coord3D *to)
{
	TightenPathStruct info;

	getRadiusAndCenter(obj, info.radius, info.center);
	info.layer = TheTerrainLogic->getLayerForDestination(from);
	info.obj = obj;
	info.locomotorSet = &locomotorSet;
	info.foundNewDest = false;
	info.orgDestPos = *to;
#if RETAIL_COMPATIBLE_CRC
	info.newDestPos.zero();
#endif
	iterateCellsAlongLine(*from, *to, info.layer, tightenPathCallback, &info);
	if (info.foundNewDest) {
		*from = info.newDestPos;
	}
}


/* Returns the cost, which is in the same units as coord3d distance. */
Int Pathfinder::checkPathCost(Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Coord3D *rawTo)
{
	//CRCDEBUG_LOG(("Pathfinder::checkPathCost()"));
	if (m_isMapReady == false) return 0;
	enum {MAX_COST = 0x7fff0000};
	if (!obj) return MAX_COST;

	Int cellCount = 0;

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( goalLayer,  to );
	if (goalCell == nullptr)
		return MAX_COST;


	Bool center;
	Int radius;
	getRadiusAndCenter(obj, radius, center);

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(from, &startCellNdx);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getCell( fromLayer, from );
	if (parentCell == nullptr)
		return MAX_COST;
	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return MAX_COST;
	}

	if (parentCell!=goalCell) {
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return MAX_COST;
		}
	}

	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return MAX_COST;
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		// put parent cell onto closed list - its evaluation is finished - Retail compatible behaviour
#if RETAIL_COMPATIBLE_PATHFINDING
		if (!s_useFixedPathfinding) {
			parentCell->putOnClosedList( m_closedList );
		}
#endif

		if (parentCell==goalCell) {
			Int cost = parentCell->getTotalCost();
			m_isTunneling = false;
			cleanOpenAndClosedLists();
#if RETAIL_COMPATIBLE_PATHFINDING
			if (s_useFixedPathfinding)
#endif
			{
				parentCell->releaseInfo();
			}
			return cost;
		}

		// put parent cell onto closed list - its evaluation is finished - Fixed behaviour
#if RETAIL_COMPATIBLE_PATHFINDING
		if (s_useFixedPathfinding)
#endif
		{
			parentCell->putOnClosedList( m_closedList );
		}

		if (cellCount > MAX_CELL_COUNT) {
			continue;
		}
		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] =
		{
			{ 1, 0 },
			{ 0, 1 },
			{ -1, 0 },
			{ 0, -1 },
			{ 1, 1 },
			{ -1, 1 },
			{ -1, -1 },
			{ 1, -1 }
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = { 0 };

		UnsignedInt newCostSoFar = 0;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == nullptr)
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists
					onList = true;
				}
			}
			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}

			if (!validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
				continue;
			}

			neighborFlags[i] = true;

			if (!newCell->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
#if RETAIL_COMPATIBLE_PATHFINDING
				if (s_useFixedPathfinding)
#endif
				{
					cleanOpenAndClosedLists();
					parentCell->releaseInfo();
					goalCell->releaseInfo();
				}
 				return cellCount;
			}
			cellCount++;

			newCostSoFar = newCell->costSoFar( parentCell );
			newCell->setBlockedByAlly(false);

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}

			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;

			// store cost of this path
			newCell->setCostSoFar(newCostSoFar);

			Int costRemaining = 0;
			if (goalCell) {
				costRemaining = newCell->costToGoal( goalCell );
			}

			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				newCell->removeFromOpenList( m_openList );

#if RETAIL_COMPATIBLE_PATHFINDING
			// TheSuperHacker @info This is here to catch a retail pathfinding crash point and to recover from it
			// A cell has gotten onto the open list without pathfinding info due to a danling m_open pointer on the previous listed cell so we need to force a cleanup
			if (!s_useFixedPathfinding && m_openList.getHead() && !m_openList.getHead()->hasInfo()) {
				s_useFixedPathfinding = true;
				forceCleanCells();
				return MAX_COST;
			}
#endif

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			newCell->putOnSortedOpenList( m_openList );
		}
	}

	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		if (goalCell->hasInfo() && !goalCell->getClosed() && !goalCell->getOpen()) {
			goalCell->releaseInfo();
		}
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return MAX_COST;
}


/**
 * Find a short, valid path between the FROM location and a location NEAR the to location.
 * Uses A* algorithm.
 */
Path *Pathfinder::findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
																	Coord3D *rawTo, Bool blocked, Real pathCostMultiplier, Bool moveAllies)
{
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): only the units the 20-unit search does not serve come here
	// (AIUpdate.cpp); no hierarchical search (all blocks passable)
	const Bool ra3NoGZ = ra3NoGeneralsZones();
	GZTag gzTag( ra3NoGZ ? GZT_ZONEFREE : GZT_FINDCLOSEST );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_CLOSEST);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("Pathfinder::findClosestPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	if (locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
		return nullptr;
	}

	if (m_isMapReady == false) return nullptr;

	m_isTunneling = false;

	if (!obj) return nullptr;

	Bool canPathThroughUnits = false;
	if (obj && obj->getAIUpdateInterface()) {
		canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
	}
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	if (!centerInCell) {
		adjustTo.x += PATHFIND_CELL_SIZE_F/2;
		adjustTo.y += PATHFIND_CELL_SIZE_F/2;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;


	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( destinationLayer,  to );
	if (goalCell == nullptr)
		return nullptr;

	if (goalCell->getZone()==0 && destinationLayer==LAYER_WALL) {
		return nullptr;
	}

	Bool goalOnObstacle = false;
	if (m_ignoreObstacleID != INVALID_ID) {
		// Check for object on structure.
		// srj sez: check for obstacle on AIRFIELD... only want to do this for things
		// that are "parked" on the airfield, but not for things hovering over an obstacle
		// (eg, a chinook over a supply dock).
		Object *goalObj = TheGameLogic->findObjectByID(m_ignoreObstacleID);
		if (goalObj) {
			PathfindCell *ignoreCell = getClippedCell(goalObj->getLayer(), goalObj->getPosition());
			if ( (goalCell->getObstacleID()==ignoreCell->getObstacleID()) && (goalCell->getObstacleID() != INVALID_ID) ) {
				Object* newObstacle = TheGameLogic->findObjectByID(goalCell->getObstacleID());
				if (newObstacle != nullptr && newObstacle->isKindOf(KINDOF_FS_AIRFIELD))
				{
					m_ignoreObstacleID = goalCell->getObstacleID();
					goalOnObstacle = true;
				}
				else
				{
					if (m_ignoreObstacleID == goalCell->getObstacleID()) {
						goalOnObstacle = true;
					}
				}
			}
		}
	}

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(from, &startCellNdx);
 	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &clipFrom );
	if (parentCell == nullptr)
		return nullptr;

	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}
	TCheckMovementInfo info;
	info.cell = startCellNdx;
	info.layer = obj->getLayer();
	info.centerInCell = centerInCell;
	info.radius = radius;
	info.considerTransient = blocked;
	info.acceptableSurfaces = locomotorSet.getValidSurfaces();
	if (!checkForMovement(obj, info) || info.enemyFixed) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	Bool gotHierarchicalPath = false;
	if (m_isTunneling || ra3NoGZ) {	// (P-B PF-09: no hierarchical search without Generals' zones)
		m_zoneManager.setAllPassable(); // can't optimize.
	}	else {
		m_zoneManager.clearPassableFlags();
		m_ra3HierObj = obj != nullptr ? obj->getID() : INVALID_ID;	// (round 25 C b4: whose search may resume)
		Path *hPat = findClosestHierarchicalPath(isHuman, locomotorSet, from, rawTo, false);
		m_ra3HierObj = INVALID_ID;
		if (hPat) {
			// OpenCNC (P0-5 path cap, p05f gap i): the route kept for the best cell at the cap (6AEA20)
			if (m_ra3HierPath == nullptr && ra3ClosestByRoute())
				m_ra3HierPath = hPat;
			else
				deleteInstance(hPat);
			gotHierarchicalPath = true;
		}	else {
			m_zoneManager.setAllPassable();
		}
	}
	// (p05f gap i) the kept route goes with this search, whichever way it ends
	struct RA3ClosestRoute
	{
		Pathfinder *pf;
		Path *route;
		~RA3ClosestRoute() { if (route != nullptr && pf->m_ra3HierPath == route) { deleteInstance(route); pf->m_ra3HierPath = nullptr; } }
	} ra3ClosestRoute = { this, m_ra3HierPath };
	const Bool startedStuck = m_isTunneling;

	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
#if RETAIL_COMPATIBLE_PATHFINDING
			if (s_useFixedPathfinding)
#endif
			{
				goalCell->releaseInfo();
			}
			return nullptr;
		}
	}
	parentCell->startPathfind(goalCell);

	PathfindCell *closesetCell = nullptr;
	Real closestDistanceSqr = FLT_MAX;
	Real closestDistScreenSqr = FLT_MAX;

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();
	Int count = 0;
	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	Bool foundGoal = false;
	ra3BeginSearch(1.0f, parentCell, ra3ClosestRoute.route != nullptr);	// OpenCNC (P0-5 path cap): a NORMAL-like search
	if (m_ra3HierPath != nullptr && !ra3Hier24Old())	// (aiwalls step 1: the start's progress; round 25 C b3: 68C0C0's)
	{
		Real dist = 0.0f, nodeZ = 0.0f;
		parentCell->setRA3Progress(ra3StartProgress(*from, dist, nodeZ));
	}
	while( !m_openList.empty() )
	{
		Real dx;
		Real dy;
		Real distSqr;
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
			if (!goalOnObstacle) {
				// See if the goal is a valid destination.  If not, accept closest cell.
				if (closesetCell!=nullptr && !canPathThroughUnits && !checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), radius, centerInCell)) {
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
					break;
#else
					foundGoal = true;
					// Continue processing the open list to find a possibly closer cell. jba. [8/25/2003]
					continue;
#endif
				}
			}

			Bool show = TheGlobalData->m_debugAI;
#ifdef INTENSE_DEBUG
			Int count = 0;
			PathfindCell *cur;
			for (cur = m_closedList.getHead(); cur; cur=cur->getNextOpen()) {
				count++;
			}
			if (count>1000) {
				show = true;
				DEBUG_LOG(("FCP - cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big path FCP", false);
			}
#endif
			if (show)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), from, goalCell, centerInCell, blocked);
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding) {
				parentCell->releaseInfo();
				goalCell->releaseInfo();
				cleanOpenAndClosedLists();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
			}

			return path;
		}
		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );
		if (!m_isTunneling && checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), radius, centerInCell)) {
			if (!startedStuck || validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell )) {
				dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
				dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
				distSqr = dx*dx+dy*dy;
				if (distSqr<closestDistScreenSqr) {
					closestDistScreenSqr = distSqr;
				}
				distSqr += (parentCell->getCostSoFar()*(parentCell->getCostSoFar()*COST_TO_DISTANCE_FACTOR_SQR))*pathCostMultiplier;
				if (distSqr < closestDistanceSqr) {
					closesetCell = parentCell;
					closestDistanceSqr = distSqr;
				}
			}
		}
		// OpenCNC (P0-5 path cap, p05f gap i): the best cell by the route (6AEA20), for the cap
		if (m_ra3TrackBest)
			ra3NoteBest(obj, parentCell, goalCell, radius, centerInCell, isCrusher, locomotorSet.getValidSurfaces());

		dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
		dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
		distSqr = dx*dx+dy*dy;
		// If we are 2x farther than the closest location already found, don't continue.
		if (distSqr > closestDistScreenSqr*4) {
			Bool skip = false;
			if (!gotHierarchicalPath) {
				skip = true;
			}
			if (count>2000) {
				skip = true;
			}
			if (closestDistScreenSqr < 10*10*PATHFIND_CELL_SIZE_F) {
				skip = true;
			}
			if (skip) {
				continue;
			}
		}
		// OpenCNC (P0-5 path cap, rules 4): at the cap the closest cell's path, as when the open list runs out (partial);
		// with a route (p05f gap i) its best cell by the route
		if (ra3CapReached()) {
			if (m_ra3TrackBest && m_ra3Best != nullptr)
				closesetCell = m_ra3Best;
			m_ra3LastPartial = closesetCell != nullptr;
			break;
		}
		// If we haven't already found the goal cell, continue examining. [8/25/2003]
		if (!foundGoal) {
			// Check to see if we can change layers in this cell.
			checkChangeLayers(parentCell);
			count += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);
		}
	}

	if (closesetCell) {
		// success - found a path to near the goal

		Bool show = TheGlobalData->m_debugAI;

#ifdef INTENSE_DEBUG
		if (count>5000) {
			show = true;
			DEBUG_LOG(("FCP CC cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
			if( obj->getAIUpdateInterface() )
			{
				DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
			}
#endif

			DEBUG_LOG(("%d Pathfind(findClosestPath) chugged from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y));
			DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#ifdef INTENSE_DEBUG
			TheScriptEngine->AppendDebugMessage("Big path FCP CC", false);
#endif
		}
#endif
		if (show)
			debugShowSearch(true);

		m_isTunneling = false;
		rawTo->x = closesetCell->getXIndex()*PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F/2.0f;
		rawTo->y = closesetCell->getYIndex()*PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F/2.0f;
		// construct and return path
		Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), from, closesetCell, centerInCell, blocked );
#if RETAIL_COMPATIBLE_PATHFINDING
		if (!s_useFixedPathfinding) {
			goalCell->releaseInfo();
			cleanOpenAndClosedLists();
		}
		else
#endif
		{
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
		}
		return path;
	}

	// failure - goal cannot be reached
#ifdef DEBUG_LOGGING
	Bool valid;
	valid = validMovementPosition( isCrusher, obj->getLayer(), locomotorSet, to ) ;

	DEBUG_LOG(("Pathfind(findClosestPath) failed from (%f,%f) to (%f,%f), original valid %d --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y, valid));
	DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#endif
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI)
		debugShowSearch(false);
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		goalCell->releaseInfo();
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}


void Pathfinder::adjustCoordToCell(Int cellX, Int cellY, Bool centerInCell, Coord3D &pos, PathfindLayerEnum layer)
{
	if (centerInCell) {
		pos.x = ((Real)cellX + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)cellY + 0.5f) * PATHFIND_CELL_SIZE_F;
	} else {
		pos.x = ((Real)cellX+0.05) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)cellY+0.05) * PATHFIND_CELL_SIZE_F;
	}
	pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer );
}


/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center, Bool blocked )
{
	PerfStats::PathScope perfScope(PerfStats::PP_BUILD);	// -perfReport (R9.5): reads only
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == nullptr") );

	Path *path = newInstance(Path);

	if (goalCell->getPinched() && goalCell->getParentCell() && !goalCell->getParentCell()->getPinched()) {
		goalCell = goalCell->getParentCell();
	}

	prependCells(path, fromPos, goalCell, center);

	// cleanup the path by checking line of sight
	// OpenCNC (push E change 1, round 24 A 24.1.2.3, E2): the cost mode's path straightened by Red Alert 3's optimizer
	// (ra3OptimizePath); GGC_RA3_E1_OPTIMIZER_OLD=1: Generals' optimize
	const Bool s_e1OptOld = GGC_LOGIC_ENV("GGC_RA3_E1_OPTIMIZER_OLD") && GGC_LOGIC_ENV("GGC_RA3_E1_OPTIMIZER_OLD")[0] == '1';
	if (m_ra3AllyCostMode && obj != nullptr && !s_e1OptOld)
		ra3OptimizePath(obj, path);
	else
		path->optimize(obj, acceptableSurfaces, blocked);

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		PathNode *node = path->getFirstNode();
		for( ; node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = color.green = 1;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( node = path->getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}

/**
 * Work backwards from goal cell to construct final path.
 */
void Pathfinder::prependCells( Path *path, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center )
{
	// traverse path cells in REVERSE order, creating path in desired order
	// skip the LAST node, as that will be in the same cell as the unit itself - so use the unit's position
	Coord3D pos;
	PathfindCell *cell, *prevCell = nullptr;
	Bool goalCellNull = (goalCell->getParentCell()==nullptr);
	for( cell = goalCell; cell->getParentCell(); cell = cell->getParentCell() )
	{
		m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
		adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
		if (prevCell && cell->getXIndex()==prevCell->getXIndex() && cell->getYIndex()==prevCell->getYIndex()) {
			// transitioning layers.
			PathfindLayerEnum layer = cell->getLayer();
			if (layer==LAYER_GROUND) {
				layer = prevCell->getLayer();
			}
			DEBUG_ASSERTCRASH(layer!=LAYER_GROUND, ("Should have at 1 non-ground layer. jba"));
			path->getFirstNode()->setLayer(layer);
			continue;
		}

		Bool canOptimize = true;
		if (cell->getType() == PathfindCell::CELL_CLIFF) {
			if (prevCell && prevCell->getType() != PathfindCell::CELL_CLIFF) {
				if (path->getFirstNode()) {
					path->getFirstNode()->setCanOptimize(false);
				}
			}
		}	else {
			if (prevCell && prevCell->getType() == PathfindCell::CELL_CLIFF) {
				canOptimize = false;
			}
		}

		path->prependNode( &pos, cell->getLayer() );
		path->getFirstNode()->setCanOptimize(canOptimize);
		if (cell->isBlockedByAlly()) {
			path->setBlockedByAlly(true);
		}
		if (prevCell) {
			prevCell->clearParentCell();
		}
		prevCell = cell;
	}

#if RETAIL_COMPATIBLE_PATHFINDING
	// TheSuperHackers @info This pathway is here for retail compatibility, it is to catch when a starting cell has a dangling parent that contains no pathing information
	// Beyond this point a retail client will crash due to a null pointer access within cell->getXIndex()
	// To recover from this we set the cell to the previous cell, which should be the actual starting cell then set to use the fixed pathing and perform a forced cleanup
	if (!s_useFixedPathfinding) {
		if (!cell->hasInfo()) {
			cell = prevCell;

			m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
			if (goalCellNull) {
				// Very short path.
				adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
				path->prependNode( &pos, cell->getLayer() );
			}
			// put actual start position as first node on the path, so it begins right at the unit's feet
			if (fromPos->x != path->getFirstNode()->getPosition()->x || fromPos->y != path->getFirstNode()->getPosition()->y) {
				path->prependNode( fromPos, cell->getLayer() );
			}

			s_useFixedPathfinding = true;
			forceCleanCells();
			return;
		}
	}
#endif

	m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
	if (goalCellNull) {
		// Very short path.
		adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
		path->prependNode( &pos, cell->getLayer() );
	}
	// put actual start position as first node on the path, so it begins right at the unit's feet
	if (fromPos->x != path->getFirstNode()->getPosition()->x || fromPos->y != path->getFirstNode()->getPosition()->y) {
		path->prependNode( fromPos, cell->getLayer() );
	}

}

void Pathfinder::setDebugPath(Path *newDebugpath)
{
	if (TheGlobalData->m_debugAI)
	{
		// copy the path for debugging
		deleteInstance(debugPath);
		debugPath = newInstance(Path);

		for( PathNode *copyNode = newDebugpath->getFirstNode(); copyNode; copyNode = copyNode->getNextOptimized() )
			debugPath->appendNode( copyNode->getPosition(), copyNode->getLayer() );
	}

}

/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int Pathfinder::iterateCellsAlongLine( const Coord3D& startWorld, const Coord3D& endWorld,
																			PathfindLayerEnum layer, CellAlongLineProc proc, void* userData )
{
	ICoord2D start, end;
	worldToCell( &startWorld, &start );
	worldToCell( &endWorld, &end );
	return iterateCellsAlongLine(start, end, layer, proc, userData);
}
/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int Pathfinder::iterateCellsAlongLine( const ICoord2D &start, const ICoord2D &end,
																			PathfindLayerEnum layer, CellAlongLineProc proc, void* userData )
{
	Int delta_x = abs(end.x - start.x);			// The difference between the x's
	Int delta_y = abs(end.y - start.y);			// The difference between the y's
	Int x = start.x;												// Start x off at the first pixel
	Int y = start.y;												// Start y off at the first pixel

	Int xinc1, xinc2;
	if (end.x >= start.x)								// The x-values are increasing
	{
		xinc1 = 1;
		xinc2 = 1;
	}
	else																// The x-values are decreasing
	{
		xinc1 = -1;
		xinc2 = -1;
	}

	Int yinc1, yinc2;
	if (end.y >= start.y)               // The y-values are increasing
	{
		yinc1 = 1;
		yinc2 = 1;
	}
	else																// The y-values are decreasing
	{
		yinc1 = -1;
		yinc2 = -1;
	}

	Bool checkY = true;
	Int den, num, numadd, numpixels;
	if (delta_x >= delta_y)							// There is at least one x-value for every y-value
	{
		xinc1 = 0;												// Don't change the x when numerator >= denominator
		yinc2 = 0;												// Don't change the y for every iteration
		den = delta_x;
		num = delta_x / 2;
		numadd = delta_y;
		numpixels = delta_x;							// There are more x-values than y-values
	}
	else																// There is at least one y-value for every x-value
	{
		checkY = false;
		xinc2 = 0;												// Don't change the x for every iteration
		yinc1 = 0;												// Don't change the y when numerator >= denominator
		den = delta_y;
		num = delta_y / 2;
		numadd = delta_x;
		numpixels = delta_y;							// There are more y-values than x-values
	}

	PathfindCell* from = nullptr;
	for (Int curpixel = 0; curpixel <= numpixels; curpixel++)
	{
		PathfindCell* to = getCell( layer, x, y );
		if (to==nullptr) return 0;

		Int ret = (*proc)(this, from, to, x, y, userData);
		if (ret != 0)
			return ret;

		num += numadd;										// Increase the numerator by the top of the fraction
		if (num >= den)										// Check if numerator >= denominator
		{
			num -= den;											// Calculate the new numerator value
			x += xinc1;											// Change the x as appropriate
			y += yinc1;											// Change the y as appropriate
			from = to;
			to = getCell( layer, x, y );
			if (to==nullptr) return 0;
			Int ret = (*proc)(this, from, to, x, y, userData);
			if (ret != 0)
				return ret;
		}
		x += xinc2;												// Change the x as appropriate
		y += yinc2;												// Change the y as appropriate

		from = to;
	}

	return 0;
}

//-----------------------------------------------------------------------------

static ObjectID getSlaverID(const Object* o)
{
	for (BehaviorModule** update = o->getBehaviorModules(); *update; ++update)
	{
		SlavedUpdateInterface* sdu = (*update)->getSlavedUpdateInterface();
		if (sdu != nullptr)
		{
			return sdu->getSlaverID();
		}
	}

	return INVALID_ID;
}

static ObjectID getContainerID(const Object* o)
{
	const Object* container = o ? o->getContainedBy() : nullptr;
	return container ? container->getID() : INVALID_ID;
}

struct segmentIntersectsStruct
{
	Object *theTallBuilding;
	ObjectID ignoreBuilding;
};

/*static*/ Int Pathfinder::segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	segmentIntersectsStruct* d = (segmentIntersectsStruct*)userData;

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



struct ViewBlockedStruct
{
	const Object *obj;
	const Object *objOther;
};


/*static*/ Int Pathfinder::lineBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const ViewBlockedStruct* d = (const ViewBlockedStruct*)userData;

	if (to != nullptr && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{

		// we never block our own view!
		if (to->isObstaclePresent(d->obj->getID()))
			return 0;

		// nor does the object we're trying to see!
		if (to->isObstaclePresent(d->objOther->getID()))
			return 0;

		// if the obstacle is our container, ignore it as an obstacle.
		if (to->isObstaclePresent(getContainerID(d->obj)))
			return 0;

		// @todo: if the obstacle is objOther's container, AND it's a "visible" container, ignore it.

		// if the obstacle is the item to which we are slaved, ignore it as an obstacle.
		if (to->isObstaclePresent(getSlaverID(d->obj)))
			return 0;

		// if the obstacle is the item to which objOther is slaved, ignore it as an obstacle.
		if (to->isObstaclePresent(getSlaverID(d->objOther)))
			return 0;

		// if the obstacle is transparent, ignore it, since this callback is only used for line-of-sight. (srj)
		if (to->isObstacleTransparent())
			return 0;

		return 1;	// bail early
	}

	return 0;	// keep going
}

struct ViewAttackBlockedStruct
{
	const Object *obj;
	const Object *victim;
	const PathfindCell *victimCell;
	Int		skipCount;
};

/*static*/ Int Pathfinder::attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ViewAttackBlockedStruct* d = (ViewAttackBlockedStruct*)userData;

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
		if (to->isObstaclePresent(getContainerID(d->obj)))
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

//-----------------------------------------------------------------------------
Bool Pathfinder::isViewBlockedByObstacle(const Object* obj, const Object* objOther)
{
	ViewBlockedStruct info;
	info.obj = obj;
	info.objOther = objOther;
	if (objOther && objOther->isSignificantlyAboveTerrain()) {
		return false; // We don't check los to flying objects.  jba.
	}
#if 1
	return isAttackViewBlockedByObstacle(obj, *obj->getPosition(), objOther, *objOther->getPosition());
#else
	PathfindLayerEnum layer = objOther->getLayer();
	if (layer==LAYER_GROUND) {
		layer = obj->getLayer();
	}
	Int ret = iterateCellsAlongLine(*obj->getPosition(), *objOther->getPosition(),
		layer, lineBlockedByObstacleCallback, &info);
	return ret != 0;
#endif
}


//-----------------------------------------------------------------------------
Bool Pathfinder::isAttackViewBlockedByObstacle(const Object* attacker, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos)
{
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() - attackerPos is (%g,%g,%g) (%X,%X,%X)",
	//	attackerPos.x, attackerPos.y, attackerPos.z,
	//	AS_INT(attackerPos.x),AS_INT(attackerPos.y),AS_INT(attackerPos.z)));
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() - victimPos is (%g,%g,%g) (%X,%X,%X)",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	// Global switch to turn this off in case it doesn't work.
	if (!TheAI->getAiData()->m_attackUsesLineOfSight)
	{
		//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 1"));
		return false;
	}

	// If the attacker doesn't need line of sight, isn't blocked.
	if (!attacker->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT))
	{
		//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 2"));
		return false;
	}

// srj sez: this is a good start at taking terrain into account for attacks, but findAttackPath needs to be smartened also
#define LOS_TERRAIN
#ifdef LOS_TERRAIN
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
			//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 3"));
			return true;
		}
	}
#endif

	ViewAttackBlockedStruct info;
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
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 4"));
	return ret != 0;
}

static void computeNormalRadialOffset(const Coord3D& from,	Coord3D& insert, const Coord3D& to,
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

//-----------------------------------------------------------------------------
Bool Pathfinder::segmentIntersectsTallBuilding(const PathNode *curNode,
										PathNode *nextNode,  ObjectID ignoreBuilding, Coord3D *insertPos1,  Coord3D *insertPos2,  Coord3D *insertPos3 )
{
	segmentIntersectsStruct info;
	info.theTallBuilding = nullptr;
	info.ignoreBuilding = ignoreBuilding;

	Coord3D fromPos = *curNode->getPosition();
	Coord3D toPos = *nextNode->getPosition();

	Int i;
	for (i=0; i<2; i++) {
		Int ret = iterateCellsAlongLine(fromPos, toPos, LAYER_GROUND, segmentIntersectsBuildingCallback, &info);
		if (ret!=0 && info.theTallBuilding) {
			// see if toPos is inside the radius of the tall building.
			Coord3D bldgPos = *info.theTallBuilding->getPosition();
			Coord2D delta;
			Real radius = info.theTallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F;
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


			computeNormalRadialOffset(fromPos, *insertPos2, toPos, info.theTallBuilding, radius);
			computeNormalRadialOffset(fromPos, *insertPos1, *insertPos2, info.theTallBuilding, radius);
			computeNormalRadialOffset(*insertPos2, *insertPos3, toPos, info.theTallBuilding, radius);

			return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
Bool Pathfinder::circleClipsTallBuilding(	const Coord3D *from, const Coord3D *to, Real circleRadius, ObjectID ignoreBuilding, Coord3D *adjustTo)
{
	PartitionFilterAcceptByKindOf filterKindof(MAKE_KINDOF_MASK(KINDOF_AIRCRAFT_PATH_AROUND), KINDOFMASK_NONE);
	PartitionFilter *filters[] = {
		&filterKindof,
		nullptr
	};
	Object* tallBuilding = ThePartitionManager->getClosestObject(to, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
	if (tallBuilding) {
		Real radius = tallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F;
		computeNormalRadialOffset(*from, *adjustTo, *to, tallBuilding, circleRadius+radius);
		Object* otherTallBuilding = ThePartitionManager->getClosestObject(adjustTo, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
		if (otherTallBuilding && otherTallBuilding!=tallBuilding) {
			radius = otherTallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F;
			Coord3D tmpTo = *adjustTo;
			computeNormalRadialOffset(*from, *adjustTo, tmpTo, otherTallBuilding, circleRadius+radius);
		}
		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------

struct LinePassableStruct
{
	const Object *obj;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	Int radius;
	Bool centerInCell;
	Bool blocked;
	Bool allowPinched;
};

/*static*/ Int Pathfinder::linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const LinePassableStruct* d = (const LinePassableStruct*)userData;

	Bool isCrusher = d->obj ? d->obj->getCrusherLevel() > 0 : false;
	TCheckMovementInfo info;
	info.cell.x = to_x;
	info.cell.y = to_y;
	info.layer = to->getLayer();
	info.centerInCell = d->centerInCell;
	info.radius = d->radius;
	info.considerTransient = d->blocked;
	info.acceptableSurfaces = d->acceptableSurfaces;
	if (!pathfinder->checkForMovement(d->obj, info))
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

	if (pathfinder->validMovementPosition( isCrusher, d->acceptableSurfaces, to, from ) == false)
	{
		return 1;	// bail out
	}

	return 0;	// keep going
}

//-----------------------------------------------------------------------------

struct GroundPathPassableStruct
{
	Int		diameter;
	Bool	crusher;
};

/*static*/ Int Pathfinder::groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const GroundPathPassableStruct* d = (const GroundPathPassableStruct*)userData;

	Int curDiameter = pathfinder->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->diameter);
	if (curDiameter==d->diameter) return 0;	//  good to go.
	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		return 0;
	}

	return 1;	// failed.
}

//-----------------------------------------------------------------------------

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool Pathfinder::isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
																PathfindLayerEnum layer, const Coord3D& startWorld,
																const Coord3D& endWorld, Bool blocked,
																Bool allowPinched)
{
	LinePassableStruct info;
	//CRCDEBUG_LOG(("Pathfinder::isLinePassable(): %d %d %d ", m_ignoreObstacleID, m_isMapReady, m_isTunneling));

	info.obj = obj;
	info.acceptableSurfaces = acceptableSurfaces;
	getRadiusAndCenter(obj, info.radius, info.centerInCell);
	info.blocked = blocked;
	info.allowPinched = allowPinched;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, layer, linePassableCallback, (void*)&info);
	return ret == 0;
}

//-----------------------------------------------------------------------------

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool Pathfinder::isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer,
		const Coord3D& endWorld, Int pathDiameter)
{
	GroundPathPassableStruct info;

	info.diameter = pathDiameter;
	info.crusher = isCrusher;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, startLayer, groundPathPassableCallback, (void*)&info);
	return ret == 0;
}

/**
 * Classify the cells under the bridge
 * If 'repaired' is true, bridge is repaired
 * If 'repaired' is false, bridge has been damaged to be impassable
 */
void Pathfinder::changeBridgeState( PathfindLayerEnum layer, Bool repaired)
{
	if (m_layers[layer].isUnused()) return;
	if (m_layers[layer].setDestroyed(!repaired)) {
		m_zoneManager.markZonesDirty();
	}
}

/** OpenCNC (rules 4): Red Alert 3's pathfinding size (688230; IDA round 15, 15.3.4, E2): the diameter twice the
	bounding circle's radius (the object's cached radius, +288), raised to 40 when 20 < d < 40; a positive
	PathfindDiameter (template +272, default -1) instead (not imported: no SDK data sets one); then trunc(d x 0.05 + 0.3)
	cells of the original's grid of 20, 0 -> 1. In our cells of 10: twice that (a Hammer, d 48.8: 2 cells, 40 wide, 4 of
	ours; Generals' rule below gives it 5, which a 50 gap on our grid does not have; a Conscript, d 10: 1 cell, 20 wide,
	2 of ours, Generals' 1). For Red Alert 3's objects with the physics' shapes part on (rules 4);
	GGC_RA3_PATHDIAM_OLD=1: Generals' rule. 0: Generals' rule */
/** OpenCNC (rules 4, P0-4 rules-4 health check, aitransport, 2026-11-06): the point nearest pos where obj's footprint may
	stand, as findPath asks of its goal (checkDestination on pos's layer, with the object's radius and centring): pos's own
	cell, then the rings round it (3 cells out at most), each in a fixed order (rows up, cells left to right); the point is
	the cell's as findPath reads a goal (its centre, or its corner when the width is even). FALSE, pos unchanged, when none.
	For NavMeshSystem::findPathOverRA3Bridge's grid leg over a bridge, whose far point (2 cells beyond the bridge's end)
	may not take an even-width footprint */
Bool Pathfinder::nearestStandableRA3(const Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	Coord3D c = *pos;
	if (!center)
	{
		c.x += PATHFIND_CELL_SIZE_F / 2;
		c.y += PATHFIND_CELL_SIZE_F / 2;
	}
	ICoord2D cell;
	worldToCell(&c, &cell);
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(pos);
	for (Int r = 0; r <= 3; ++r)
		for (Int dy = -r; dy <= r; ++dy)
			for (Int dx = -r; dx <= r; ++dx)
			{
				if (dx != -r && dx != r && dy != -r && dy != r)
					continue;	// (inside the ring: done)
				if (!checkDestination(obj, cell.x + dx, cell.y + dy, layer, iRadius, center))
					continue;
				if (r == 0)
					return TRUE;	// (pos itself)
				pos->x = (Real)(cell.x + dx) * PATHFIND_CELL_SIZE_F + (center ? PATHFIND_CELL_SIZE_F / 2 : 0.0f);
				pos->y = (Real)(cell.y + dy) * PATHFIND_CELL_SIZE_F + (center ? PATHFIND_CELL_SIZE_F / 2 : 0.0f);
				pos->z = TheTerrainLogic->getLayerHeight(pos->x, pos->y, layer);
				return TRUE;
			}
	return FALSE;
}

Int Pathfinder::ra3PathfindWidthCells(const Object *obj)
{
	const Bool s_old = GGC_LOGIC_ENV("GGC_RA3_PATHDIAM_OLD") != nullptr && GGC_LOGIC_ENV("GGC_RA3_PATHDIAM_OLD")[0] == '1';
	if (s_old || obj == nullptr || !OpenCNCRules::physicsPart(OpenCNCRules::PHYS_SHAPES, obj))
		return 0;
	// (2026-11-06, P0-4 rules-4 health check: airfield, slaves) aircraft keep Generals' rule: 688230 is the size on the
	// ground grid (15.3.4); with it a Vindicator's landing on its pad and its take-off each came ~30 frames late and a
	// leeched drone's circling drifted out of 90 (the mechanism not traced; an even width, on a cell corner); a stand-in until IDA
	// shows how the original sizes aircraft. GGC_RA3_PATHDIAM_AIR_OLD=1: aircraft get the width too, as before
	if (obj->isKindOf(KINDOF_AIRCRAFT) && !(GGC_LOGIC_ENV("GGC_RA3_PATHDIAM_AIR_OLD") && GGC_LOGIC_ENV("GGC_RA3_PATHDIAM_AIR_OLD")[0] == '1'))
		return 0;
	float d = obj->getGeometryInfo().getBoundingCircleRadius() * 2.0f;
	if (d > 20.0f && d < 40.0f)
		d = 40.0f;
	Int cells = (Int)(d * 0.050000001f + 0.30000001f);	// cvttss2si
	if (cells == 0)
		cells = 1;
	return cells * 2;	// the original's cell is 20, ours PATHFIND_CELL_SIZE_F (10)
}

void Pathfinder::getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center)
{
	enum {MAX_RADIUS = 2};
	if (!obj)
	{
		center = true;
		iRadius = 0;
		return;
	}
	// (rules 4) Red Alert 3's width (always an even number of our cells: the unit on a cell corner); above
	// 2 x MAX_RADIUS + 1 cells as Generals' rule: 5, centred
	if (const Int w = ra3PathfindWidthCells(obj))
	{
		iRadius = w / 2;
		center = (w & 1) != 0;
		if (iRadius > MAX_RADIUS)
		{
			iRadius = MAX_RADIUS;
			center = true;
		}
		return;
	}
	Real diameter = 2*obj->getGeometryInfo().getBoundingCircleRadius();
	if (diameter>PATHFIND_CELL_SIZE_F && diameter<2.0f*PATHFIND_CELL_SIZE_F) {
		diameter = 2.0f*PATHFIND_CELL_SIZE_F;
	}
	iRadius = REAL_TO_INT_FLOOR(diameter/PATHFIND_CELL_SIZE_F+0.3f);
	center = false;
	if (iRadius==0) iRadius++;
	if (iRadius&1)
	{
		center = true;
	}
	iRadius /= 2;
	if (iRadius > MAX_RADIUS)
	{
		iRadius = MAX_RADIUS;
		center = true;
	}
}

/**
 * Updates the goal cell for an ai unit.
 */
void Pathfinder::updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer)
{
	// OpenCNC nav redesign P3-3: DISABLED (2026-10-30): retiring cell occupancy collapsed the choke scenario; revisit after P1-S5.
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	if (!ai->isDoingGroundMovement()) {
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
		Bool isUnmannedHelicopter = false;
#else
		// exception:sniped choppers are on ground
		Bool isUnmannedHelicopter = ( obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) && obj->isDisabledByType( DISABLED_UNMANNED  ) ) ;
#endif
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
	removeGoal(obj);

	obj->setDestinationLayer(layer);
	ai->setPathfindGoalCell(newCell);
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

/**
 * Updates the goal cell for an ai unit.
 */
void Pathfinder::updateAircraftGoal( Object *obj, const Coord3D *newGoalPos)
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	// OpenCNC (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-12: the claim stays where the aircraft stops) one
	// that holds an air goal's claim (ra3AirGoalSpread's) and still flies: its claim moved there in the same shape (the n x n box of
	// Red Alert 3's cells), not Generals' radius below. Never with GGC_RA3_AIR_GOAL_SPREAD_OLD=1 (no such claim is made)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj))
		if (ra3Ai->ra3AirClaimN() != 0 && !ra3Ai->isDoingGroundMovement() && ra3AirGoalSpreadOn())
		{
			ra3AirGoalClaim( obj, *newGoalPos, ra3Ai->ra3AirClaimN() );
			return;
		}
	removeGoal(obj);
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	if (ai->isDoingGroundMovement()) {
		return;  // shouldn't really happen, but just in case.
	}

	// For now, we are only doing HOVER, and WINGS.
	if (!ai->isAircraftThatAdjustsDestination()) return;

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
	if (newCell.x==goalCell.x && newCell.y == goalCell.y) {
		return;
	}

	ai->setPathfindGoalCell(newCell);
	Int i,j;
	ICoord2D cellNdx;

	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			cell = getCell(LAYER_GROUND, i, j);
			if (cell) {
				cellNdx.x = i;
				cellNdx.y = j;
				cell->setGoalAircraft(obj->getID(), cellNdx);
			}
		}
	}

}

/**
 * Removes the goal cell for an ai unit.
 * Used for a unit that is going to be moving several times, like following a waypoint path,
 * or intentionally collides with other units (like a car bomb). jba
 */
void Pathfinder::removeGoal( Object *obj)
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	ICoord2D goalCell = *ai->getPathfindGoalCell();
	// OpenCNC (rules 4, E266 12-16, AIR_GOAL_SPREAD) an air goal's claim (ra3AirGoalClaim: wider than the loop below) goes first
	ra3AirGoalUnclaim( obj );

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	if (radius==0) {
		radius++;
	}
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	newCell.x = newCell.y = -1;
	if (newCell.x==goalCell.x && newCell.y == goalCell.y) {
		return;
	}
	ICoord2D cellNdx;
	ai->setPathfindGoalCell(newCell);
	Int i,j;
	if (goalCell.x>=0 && goalCell.y>=0) {
		for (i=goalCell.x-radius; i<goalCell.x+numCellsAbove; i++) {
			for (j=goalCell.y-radius; j<goalCell.y+numCellsAbove; j++) {
				PathfindCell	*cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					if (cell->getGoalUnit()==obj->getID()) {
						cellNdx.x = i;
						cellNdx.y = j;
						cell->setGoalUnit(INVALID_ID, cellNdx);
					}
					if (cell->getGoalAircraft()==obj->getID()) {
						cellNdx.x = i;
						cellNdx.y = j;
						cell->setGoalAircraft(INVALID_ID, cellNdx);
					}
				}
				if (obj->getDestinationLayer()!=LAYER_GROUND) {
					cell = getCell( obj->getDestinationLayer(), i, j);
					if (cell) {
						if (cell->getGoalUnit()==obj->getID()) {
							cellNdx.x = i;
							cellNdx.y = j;
							cell->setGoalUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
}

/**
 * Updates the position cell for an ai unit.
 */
void Pathfinder::updatePos( Object *obj, const Coord3D *newPos)
{
	// OpenCNC nav redesign P3-3: DISABLED (2026-10-30): retiring cell occupancy collapsed the choke scenario; revisit after P1-S5.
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
	if (!ai->isDoingGroundMovement())
	{
		if (curCell.x>=0 && curCell.y>=0)
		{
			removePos(obj);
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
	Int i,j;
	ICoord2D cellNdx;
	//DEBUG_LOG(("Updating unit pos at cell %d, %d", newCell.x, newCell.y));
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

/**
 * Removes the position cell flags for an ai unit.
 */
void Pathfinder::removePos( Object *obj)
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
	//DEBUG_LOG(("Updating unit pos at cell %d, %d", newCell.x, newCell.y));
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

/**
 * Removes a mobile unit from the pathfind grid.
 */
void Pathfinder::removeUnitFromPathfindMap(  Object *obj )
{
	removePos(obj);
	removeGoal(obj);
}

Bool Pathfinder::moveAllies(Object *obj, Path *path)
{
	// OpenCNC (rules 4, M3 item 3): Red Alert 3's scan for a unit that gives way as the original
	if (RA3AIUpdateInterface::of(obj) != nullptr && RA3AIUpdateInterface::of(obj)->ra3YieldOn())
		return moveAlliesRA3(obj, path);

#ifdef DO_UNIT_TIMINGS
#pragma MESSAGE("*** WARNING *** DOING DO_UNIT_TIMINGS!!!!")
extern Bool g_UT_startTiming;
if (g_UT_startTiming) return false;
#endif
	if (!obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER)) {
		// Harvesters & dozers want a clear path.
		if (!path->getBlockedByAlly()) {
			return FALSE; // Only move units if it is required.
		}
	}
	LatchRestore<Int> recursiveDepth(m_moveAlliesDepth, m_moveAlliesDepth+1);
	if (m_moveAlliesDepth > 2) {
		return false;
	}

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	PathNode *node;
	ObjectID ignoreId = INVALID_ID;
	if (obj->getAIUpdateInterface()) {
		ignoreId = obj->getAIUpdateInterface()->getIgnoredObstacleID();
	}
	for( node = path->getLastNode(); node && node != path->getFirstNode(); node = node->getPrevious() )	{
		ICoord2D curCell;
		worldToCell(node->getPosition(), &curCell);
		Int i, j;
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				PathfindCell	*cell = getCell(node->getLayer(), i, j);
				if (!cell) {
					continue; // Cell is not on the pathfinding grid
				}

				ObjectID unitId = cell->getPosUnit();
				if (unitId==INVALID_ID) {
					continue;
				}

				if (unitId==obj->getID()) {
					continue;	// It's us.
				}

				if (unitId==ignoreId) {
					continue;	 // It's the one we are ignoring.
				}

				Object *otherObj = TheGameLogic->findObjectByID(unitId);
				if (!otherObj) {
					continue;
				}

				if (obj->getRelationship(otherObj)!=ALLIES) {
					continue;  // Only move allies.
				}

				if (obj->isKindOf(KINDOF_INFANTRY) && otherObj->isKindOf(KINDOF_INFANTRY)) {
					continue;  // infantry can walk through other infantry, so just let them.
				}
				if (obj->isKindOf(KINDOF_INFANTRY) && !otherObj->isKindOf(KINDOF_INFANTRY)) {
					// If this is a general clear operation, don't let infantry push vehicles.
					if (!path->getBlockedByAlly()) {
						continue;
					}
				}

				if (!otherObj->getAI() || otherObj->getAI()->isMoving()) {
					continue;
				}

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
				if (otherObj->getAI()->isAttacking()) {
					continue; // Don't move units that are attacking. [8/14/2003]
				}

				//Kris: Patch 1.01 November 3, 2003
				//Black Lotus exploit fix -- moving while hacking.
				if( otherObj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || otherObj->getAI()->isBusy() ) {
					continue; // Packing or unpacking objects for example
				}
#endif

				//DEBUG_LOG(("Moving ally"));
				otherObj->getAI()->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
			}
		}
	}
	return true;
}


/**
 * OpenCNC (rules 4, M3 item 3; IDA round 17, 17.1.3.1, our check 5; its fresh check, E1 fsm_frame.c 216-262 (70CD00)
 * and E2 6A0905, 696570, 694930): Red Alert 3's path scan. Only on a new path (70CD00) flagged blocked by an ally (the
 * path's +31: Path::getBlockedByAlly, set when the planner had to go over a standing friend:
 * AIUpdateInterface::computePath, ra3PathOverStandingAllies), or for a PATH_THROUGH_INFANTRY unit. 696570 walks the
 * path's footprint cell by cell and 694930 looks at each cell's two lists of units: every one along the whole path that
 * passes 68BCB0 (RA3AIUpdateInterface::ra3YieldCandidate: one giving way already does not) gets command 48
 * (aiMoveAwayFromUnit, source 2); 694930 always answers 0. test12 B (E3): both Hammers parked in the gap moved, 3-6
 * frames apart. (Before: no gate, and the first one asked ended the scan, as test11 S2 was read.) Here: the segments of
 * the path cell by cell from its start, each cell's unit and goal unit. The depth limit (2) is Generals' (the original
 * has no field for it: 17.1.3.8).
 */
Bool Pathfinder::moveAlliesRA3(Object *obj, Path *path)
{
	if (path == nullptr || path->getFirstNode() == nullptr)
		return FALSE;
	// OpenCNC (push E change 1, round 24 A 24.1.3, E1): the original's scan (moveAlliesRA3E1); GGC_RA3_E1_BAND_OLD=1:
	// this one (Generals' band, item 7's first per cell)
	const Bool s_e1BandOld = GGC_LOGIC_ENV("GGC_RA3_E1_BAND_OLD") && GGC_LOGIC_ENV("GGC_RA3_E1_BAND_OLD")[0] == '1';
	if (ra3E1On(obj) && !s_e1BandOld)
		return moveAlliesRA3E1(obj, path);
	// (M3 commit D2, round 20 A 20.4.2 and item 7, E1: 694930 / 68BCB0) the asking is this walk, for any idle, pathless
	// friend on the footprint, with no crush or type test (item 7, GGC_RA3_FOOTPRINT_YIELD_ON=1, off by
	// default: E1 mechanism, but something else in the original produces test11 S2, asked in IDA round 22; with it
	// ra3ForwardYield is off); in each cell
	// the first that passes 68BCB0 is asked (below). When 6A05F0 runs is open (round 21, request 5): round 17's gate
	// (70CD00, E1: a path flagged blocked by an ally) is kept. GGC_RA3_FOOTPRINT_YIELD_ANYPATH=1 (a test): every new path
	const Bool s_anyPath = GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_YIELD_ANYPATH") && GGC_LOGIC_ENV("GGC_RA3_FOOTPRINT_YIELD_ANYPATH")[0] == '1';
	const Bool newYield = RA3AIUpdateInterface::ra3FootprintYieldOn() && RA3Push::rules3Up(obj);
	if (!(newYield && s_anyPath) && !path->getBlockedByAlly() && !RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY))
		return FALSE;
	LatchRestore<Int> recursiveDepth(m_moveAlliesDepth, m_moveAlliesDepth+1);
	if (m_moveAlliesDepth > 2)
		return FALSE;
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	std::vector<ObjectID> asked;
	PathNode *node = path->getFirstNode();
	for (PathNode *next = node->getNext(); node != nullptr; node = next, next = next ? next->getNext() : nullptr)
	{
		const Coord3D *a = node->getPosition();
		const Coord3D *b = next ? next->getPosition() : a;
		const Real dx = b->x - a->x, dy = b->y - a->y;
		const Int steps = 1 + (Int)(sqrtf(dx * dx + dy * dy) / PATHFIND_CELL_SIZE_F);
		for (Int s = 0; s <= steps; ++s)
		{
			Coord3D p = *a;
			p.x += dx * (Real)s / (Real)steps;
			p.y += dy * (Real)s / (Real)steps;
			ICoord2D curCell;
			worldToCell(&p, &curCell);
			for (Int i = curCell.x - radius; i < curCell.x + numCellsAbove; i++)
			{
				for (Int j = curCell.y - radius; j < curCell.y + numCellsAbove; j++)
				{
					PathfindCell *cell = getCell(node->getLayer(), i, j);
					if (!cell)
						continue;
					const ObjectID ids[2] = { cell->getPosUnit(), cell->getGoalUnit() };
					for (Int k = 0; k < 2; ++k)
					{
						const ObjectID unitId = ids[k];
						if (unitId == INVALID_ID || unitId == obj->getID())
							continue;
						if (std::find(asked.begin(), asked.end(), unitId) != asked.end())
							continue;
						Object *otherObj = TheGameLogic->findObjectByID(unitId);
						if (!otherObj || !RA3AIUpdateInterface::of(otherObj) || !RA3AIUpdateInterface::of(otherObj)->ra3YieldCandidate(obj))
							continue;
						asked.push_back(unitId);
						otherObj->getAI()->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
						if (newYield)
							break;	// (M3 commit D2) 694930: the first that passes in each cell
					}
				}
			}
		}
		if (next == nullptr)
			break;
	}
	return FALSE;
}

/**
 * OpenCNC (rules 4, M3; round 17 fresh check: the path is flagged blocked by an ally only when the planner must go over
 * a standing friend; test11 crowd / S2, test12 B, E3): the path's footprint, walked as moveAlliesRA3 walks it, is over a
 * cell of a standing friend (checkForMovement's allyFixedCount: a friendly unit on its own goal cell, not obj, as the
 * grid's search sees it). Cost: the path's cells times the footprint's (at most 25), up to the first such cell
 */
Bool Pathfinder::ra3PathOverStandingAllies(const Object *obj, Path *path)
{
	if (obj == nullptr || obj->getAI() == nullptr || path == nullptr || path->getFirstNode() == nullptr)
		return FALSE;
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	ICoord2D last;
	last.x = last.y = -1000000;
	PathNode *node = path->getFirstNode();
	for (PathNode *next = node->getNext(); node != nullptr; node = next, next = next ? next->getNext() : nullptr)
	{
		const Coord3D *a = node->getPosition();
		const Coord3D *b = next ? next->getPosition() : a;
		const Real dx = b->x - a->x, dy = b->y - a->y;
		const Int steps = 1 + (Int)(sqrtf(dx * dx + dy * dy) / PATHFIND_CELL_SIZE_F);
		for (Int s = 0; s <= steps; ++s)
		{
			Coord3D p = *a;
			p.x += dx * (Real)s / (Real)steps;
			p.y += dy * (Real)s / (Real)steps;
			ICoord2D cell;
			worldToCell(&p, &cell);
			if (cell.x == last.x && cell.y == last.y)
				continue;
			last = cell;
			TCheckMovementInfo info;
			info.cell = cell;
			info.layer = node->getLayer();
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.considerTransient = false;
			info.acceptableSurfaces = obj->getAI()->getLocomotorSetValidSurfaces();
			checkForMovement(obj, info);
			if (info.allyFixedCount > 0)
				return TRUE;
		}
		if (next == nullptr)
			break;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (push E change 1; IDA round 24 A, r24_results_A section 7, E1 / E2). Red Alert 3's pathfinder looks at units on
// its own 20-unit cells (two of ours each way); a unit's footprint there is n x n of them (6882A0). Below: the unit rule
// of one such cell (69BBF0), the line query (786940 -> 6A7380 / 6A7400 -> 6A01E0), whether a path's band holds a standing
// friend (ours: when the navmesh's path needs the grid's search), the optimizer (6B0A30 -> 6ADDD0(4) -> 6A9DE0 -> 6A7400)
// and the path scan (70CD00 -> 6A05F0 -> 696570 -> 694930). The NORMAL search's way with units (68A720 / 69FA40 / 687F80)
// is examineNeighboringCells' cost mode (ra3SearchStep). (Round 25 A section 8.0) under rules 3 and 4 with Red Alert 3's
// giving way (ra3E1On): the scan (moveAlliesRA3E1) and its candidate test (68BCB0: ra3YieldCandidate) only, the user's
// decision of 2026-11-05 (push D item 7 in rules 3); the rest (the line query, the NORMAL search, the optimizer, the
// extend's seeds, the count) under rules 4 only (ra3E1R4); rules 3's +31 stays ra3PathOverStandingAllies'.
// GGC_RA3_PUSH_E1_OLD=1: the stand-ins before (ra3PathOverStandingAllies with Generals' grid costs, ra3ForwardYield, item
// 7 off, Generals' band and depth 2)
//-------------------------------------------------------------------------------------------------
static const Real RA3_PF_CELL = 20.0f;	// Red Alert 3's pathfinding cell (CAF9D0 etc.: 20 units)

// the steps of a walk from a to b on Red Alert 3's cells (the larger of the two cell differences)
static Int ra3CellSteps( const Coord3D &a, const Coord3D &b )
{
	Int dx = (Int)floorf( b.x / RA3_PF_CELL ) - (Int)floorf( a.x / RA3_PF_CELL );
	Int dy = (Int)floorf( b.y / RA3_PF_CELL ) - (Int)floorf( a.y / RA3_PF_CELL );
	if (dx < 0)
		dx = -dx;
	if (dy < 0)
		dy = -dy;
	return dx > dy ? dx : dy;
}

Bool Pathfinder::ra3PushE1Old()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_PUSH_E1_OLD") && GGC_LOGIC_ENV("GGC_RA3_PUSH_E1_OLD")[0] == '1';
	return old;
}

Bool Pathfinder::ra3E1On( const Object *obj )
{
	return RA3AIUpdateInterface::of(obj) != nullptr && !ra3PushE1Old() && RA3AIUpdateInterface::of(obj)->ra3YieldOn() && RA3Push::rules3Up( obj );
}

Int Pathfinder::ra3FootprintN( const Object *obj )
{
	// 6882A0: D = 2 x the bounding radius (Object+288); 20 < D < 40: 40; n = int(D x 0.05 + 0.3), at least 1 (the template's
	// +272 override: not mapped, round 24 A open point 4). A Hammer (BOX 20 x 14): 2; a Conscript: 1
	Real d = 2.0f * obj->getGeometryInfo().getBoundingCircleRadius();
	if (d > 20.0f && d < 40.0f)
		d = 40.0f;
	const Int n = (Int)(d * 0.05f + 0.3f);
	return n < 1 ? 1 : n;
}

void Pathfinder::ra3Box( Int n, const Coord3D &pos, Int &x0, Int &y0 )
{
	// the n x n box: odd n centred on the cell the point is in, even n on the cell corner nearest to it
	const Real ux = pos.x / RA3_PF_CELL, uy = pos.y / RA3_PF_CELL;
	if (n & 1)
	{
		x0 = (Int)floorf( ux ) - n / 2;
		y0 = (Int)floorf( uy ) - n / 2;
	}
	else
	{
		x0 = (Int)floorf( ux + 0.5f ) - n / 2;
		y0 = (Int)floorf( uy + 0.5f ) - n / 2;
	}
}

// The units in Red Alert 3's cell (rx, ry): its position claim chain (cell info +24), taken as the units whose own
// footprint box (n x n of its cells, 6882A0) covers the cell (a Conscript: its centre's cell; a Hammer: 2 x 2), found
// through our cells' position units around it, each once, in our cells' order (a stand-in for the chain's order)
static Int ra3UnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	Int count = 0;
	ObjectID looked[32];
	Int numLooked = 0;
	for (Int j = 2 * ry - 2; j <= 2 * ry + 3; ++j)
		for (Int i = 2 * rx - 2; i <= 2 * rx + 3; ++i)
		{
			PathfindCell *cell = pf->getCell( layer, i, j );
			if (cell == nullptr)
				continue;
			const ObjectID id = cell->getPosUnit();
			if (id == INVALID_ID)
				continue;
			Bool seen = FALSE;
			for (Int k = 0; k < numLooked; ++k)
				if (looked[k] == id)
					seen = TRUE;
			if (seen)
				continue;
			if (numLooked < 32)
				looked[numLooked++] = id;
			const Object *u = TheGameLogic->findObjectByID( id );
			if (u == nullptr)
				continue;
			const Int un = Pathfinder::ra3FootprintN( u );
			Int ux0, uy0;
			// (the push package P-C, POSCLAIM; t20p1_decode 2-2 / _p3 6-1, E3 + E2: 78E670 -> 6B1C90 after each ground move step,
			// its cell 68EFE0's, N x N) the claim where its move step left it this frame (RA3Push::claimPos), none at a special
			// node (6EFAC0: RA3Push::onSpecialNode); GGC_RA3_POSCLAIM_OLD=1: where it is, as before
			Coord3D up = *u->getPosition();
			if (RA3Push::posClaimOn())
			{
				if (RA3Push::onSpecialNode( u ))
					continue;
				RA3Push::claimPos( u, up );
			}
			Pathfinder::ra3Box( un, up, ux0, uy0 );
			if (rx < ux0 || rx >= ux0 + un || ry < uy0 || ry >= uy0 + un)
				continue;
			if (count < maxOut)
				out[count++] = id;
		}
	return count;
}

// a cell of Red Alert 3 blocked for the unit's ground (696FC0, the footprint's terrain gate). (Push E, round 26 A section
// 8.4.5) on the ground with Red Alert 3's cells: by its type: a cliff (2) without CLIFF among the unit's surfaces, a
// structure's (4) or a wall piece's (10) not the ignored obstacle's, a crushable obstacle's (9) the same unless it crushes,
// impassable (5) always, water (1 / 7) without WATER, clear (0) without GROUND, off the map always (the mapping a stand-in:
// 696FC0's table CB122C not exported). Else (other layers, GGC_RA3_PINCH_CLASS_OLD=1 or GGC_RA3_PINCH_STAMP_OLD=1): one of
// our four in it where it cannot be (e2's stand-in)
// OpenCNC (e7_surf; IDA r27 data_tables.tsv CB122C, r26 A 696FC0, E1 + E2) a cell type's passable-surface mask (Red Alert 3's
// surface bits: 0 GROUND 0x09, 1 shallow 0x0A, 2 cliff 0x0C, 3 rubble 0x18, 4 obstacle 0x28, 5 / 6 impassable 0x48, 7 deep
// 0x88, 8 0x08, 9 crushable 0x208, 10 crushable wall 0x408)
static UnsignedInt ra3CB122C( Int t )
{
	static const UnsignedInt m[11] = { 0x9, 0xA, 0xC, 0x18, 0x28, 0x48, 0x48, 0x88, 0x8, 0x208, 0x408 };
	return t >= 0 && t <= 10 ? m[t] : 0;
}
Bool Pathfinder::ra3SurfacesOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_SURFACES_OLD") ); }
UnsignedInt Pathfinder::ra3SurfMask( const Object *obj ) const
{
	if (obj == nullptr || !ra3Rules4Game() || ra3SurfacesOld())
		return 0;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	return ra3Ai != nullptr ? ra3Ai->getRA3LocomotorSet().getValidRA3Surfaces() : 0;
}

// OpenCNC (rules 4, pt1 11-22, E14) GGC_RA3_INVALIDGOAL_SURF_OLD=1: the navmesh path to a goal the unit cannot stand on as it
// is (as before)
Bool Pathfinder::ra3InvalidGoalSurfOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_INVALIDGOAL_SURF_OLD") ); }

// OpenCNC (rules 4, SG2 11-22, E30) the goal snap package's switches (AIPathfind.h); each read under rules 4 only
Bool Pathfinder::ra3GoalSurfGateOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_GOAL_SURFGATE_OLD") ); }
Bool Pathfinder::ra3PickAskedZOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_PICK_ASKEDZ_OLD") ); }
Bool Pathfinder::ra3MayAdjustOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_MAYADJUST_OLD") ); }
Bool Pathfinder::ra3NavMeshGoalOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_NAVMESH_GOAL_OLD") ); }
Bool Pathfinder::ra3ClosestSurfOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_CLOSEST_SURF_OLD") ); }
// OpenCNC (rules 4, bridge package 2, E45 11-24) a goal on a bridge's layer: the 20-unit search, not (C3) (AIUpdate.cpp)
Bool Pathfinder::ra3DeckGoalOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_DECK_GOAL_OLD") ); }

// OpenCNC (rules 4, pt1 11-22, E14; GGC_RA3_INVALIDGOAL_SURF_OLD) STAND-IN. computePath's (C3) branch (a goal where Generals'
// validMovementPosition says no) takes the navmesh's path, which ends at the goal itself when the navmesh's near search
// (NavMeshSystem::findPath, extents 5 cells, by the polygons' bounds) found an end polygon: pt1 5747 a Mirage drove the
// straight line into the deep cell 292 119 (z 134, under the water), 3350 a hydrofoil onto the land (282, 70) (pt1diag3, E3:
// GGC_NAVMESH_INVALIDGOAL_OLD=1 changes both). Such a path, its last point on a 20-unit cell whose terrain the unit's
// surfaces cannot use (696FC0's CB122C, IDA r27 / r26, E1 + E2: types 0 / 1 / 2 / 3 / 5 / 6 / 7; a structure's or an
// obstacle's 4 / 8 / 9 / 10 not tested, Q36: a miner by its dock), is walked in 5-unit steps and cut before the first such
// cell past the ones its start is on (a unit already on such a cell may come off it); none left: no path. A path with a
// node off the ground's layer is not tested. The original moves such a goal first (690F20 with 696FC0, r27 B 27.1.4 (4):
// our port has no such gate yet, waiting for round 37); what it does with one it cannot move is E0 (r37). Rules 4 only
// (SG2 11-22, E30; GGC_RA3_CLOSEST_SURF_OLD; STAND-IN) closest: computePath's closest-path fallback (Generals' findClosestPath
// on our cells, for a unit whose search gave none) held the same way. IDA r27 w27.c 6B26E0, E1: the original's partial path
// ends on its best expanded cell, each through 696FC0 (r37_result_A.md 2.7); t21r5 step 3 f5637: our hydrofoil's closest
// path into a type 1 cell, the original's stop at the deep water's edge (E3). The cut is ours, not the original's search
Path *Pathfinder::ra3HoldPathToSurfaces( const Object *obj, Path *path, Bool closest )
{
	if ( path == nullptr || obj == nullptr || !ra3Rules4Game() || ( closest ? ra3ClosestSurfOld() : ra3InvalidGoalSurfOld() )
		|| m_ra3Cells.empty()
		|| path->getFirstNode() == nullptr || path->getLastNode() == nullptr )
		return path;
	const UnsignedInt mask = ra3SurfMask( obj );
	if ( mask == 0 )
		return path;
	for ( PathNode *n = path->getFirstNode(); n != nullptr; n = n->getNext() )
		if ( n->getLayer() != LAYER_GROUND )
			return path;
	auto refused = [&]( Real x, Real y ) -> Bool
	{
		const RA3Cell *cell = ra3Cell( (Int)floorf( x * 0.05f ), (Int)floorf( y * 0.05f ) );
		if ( cell == nullptr )
			return TRUE;
		const Int t = (Int)cell->type;
		if ( t == 4 || t >= 8 )
			return FALSE;
		return ra3G20GateC( cell, INVALID_ID, 0, mask ) != 0;
	};
	const char *navalG20Old = GGC_LOGIC_ENV("GGC_RA3_NAVAL_GRID20_PATH_OLD");
	const Bool scanAllSegments = TheGlobalData && TheGlobalData->m_ra3Only && ra3Rules4Game() &&
		!(navalG20Old != nullptr && navalG20Old[0] == '1');
	const Coord3D *end = path->getLastNode()->getPosition();
	if ( !scanAllSegments && !refused( end->x, end->y ) )
		return path;
	PathNode *first = path->getFirstNode();
	Path *held = newInstance(Path);
	held->appendNode( first->getPosition(), first->getLayer() );
	Bool lead = refused( first->getPosition()->x, first->getPosition()->y );
	Bool cut = FALSE;
	Int kept = 0;
	Coord3D prev = *first->getPosition();
	for ( PathNode *n = first->getNext(); n != nullptr && !cut; n = n->getNext() )
	{
		const Coord3D to = *n->getPosition();
		const Real dx = to.x - prev.x, dy = to.y - prev.y, dz = to.z - prev.z;
		const Int steps = (Int)( sqrtf( dx * dx + dy * dy ) / 5.0f ) + 1;
		Coord3D good = prev;
		for ( Int k = 1; k <= steps; ++k )
		{
			const Real s = (Real)k / (Real)steps;
			Coord3D q;
			q.x = prev.x + dx * s;
			q.y = prev.y + dy * s;
			q.z = prev.z + dz * s;
			const Bool r = refused( q.x, q.y );
			if ( lead )
				lead = r;	// (still on the start's cells: not cut)
			else if ( r )
			{
				cut = TRUE;
				break;
			}
			good = q;
		}
		if ( !cut )
		{
			held->appendNode( &to, LAYER_GROUND );
			++kept;
			prev = to;
		}
		else if ( good.x != prev.x || good.y != prev.y )
		{
			held->appendNode( &good, LAYER_GROUND );
			++kept;
		}
	}
	if ( !cut )
	{
		deleteInstance( held );
		return path;
	}
	deleteInstance( path );
	if ( kept == 0 )
	{
		deleteInstance( held );
		return nullptr;
	}
	for ( PathNode *m = held->getFirstNode(); m != nullptr && m->getNext() != nullptr; m = m->getNext() )
		m->setNextOptimized( m->getNext() );	// (as NavMeshSystem::linkOptimized: the links the units follow)
	held->markOptimized();
	return held;
}

// OpenCNC (rules 4, M1 / MR-11; IDA round 38 R38-08 (a), E1 + E2) GGC_RA3_LINE_HARVBOX_OLD=1 (and rules 2 / 3): a miner's line
// query gates its first box as every unit's, as before
static Bool ra3LineHarvBoxOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LINE_HARVBOX_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// OpenCNC (rules 4, M2; IDA round 38 R38-08 (b), 696E40 gp27.c 551-582, E1) a miner (KindOf 17 HARVESTER) leaving its factory
// (status 93 IS_LEAVING_FACTORY: ours never sets it; STAND-IN, as SG2's pickBarred: its machine in 7,
// AIFollowExitProductionPath, which sets 93 first in 802610) passes an ore node's (KindOf 159 ORE_NODE) structure cells.
// 696FC0 has the object in 69BBF0's new cells, 6A01E0's own cell and 69FCF0's expansion (ours: ra3LineQuery's new cells,
// the 20-unit search's expansion; E0 one to one), not under 69C2E0's parent box (0). GGC_RA3_ORENODE_LEAVING_OLD=1 (and
// rules 2 / 3): as before
static Bool ra3LeavingOreNodePass( const Object *obj, ObjectID owner )
{
	if (obj == nullptr || owner == INVALID_ID || !obj->isKindOf( KINDOF_HARVESTER ))
		return FALSE;
	const char *v = GGC_LOGIC_ENV("GGC_RA3_ORENODE_LEAVING_OLD");
	if (!Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1'))
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	// OpenCNC (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-1 / -4) 7 sets 93 now (G-17) and 84 clears it at the
	// first leg's end: by the status itself, as 696E40 reads it, not by the root's state. GGC_RA3_EXIT_LEG1_OLD=1 (and
	// GGC_RA3_LEAVING93_OLD=1): the root in 7, the STAND-IN above, as before
	static const Int ra3Leaving = RA3WeaponStatuses::statusIndex( "IS_LEAVING_FACTORY" );
	if (RA3AIUpdateInterface::ra3ExitLeg1On() ? !(ra3Leaving >= 0 && RA3WeaponStatuses::isOn( obj, ra3Leaving ))
		: (ai == nullptr || ai->getCurrentStateID() != AI_FOLLOW_EXITPRODUCTION_PATH))
		return FALSE;
	const Object *node = TheGameLogic->findObjectByID( owner );
	return node != nullptr && RA3GameObjectTemplate::of(node->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_ORE_NODE );
}

// (e7_surf) ra3Surfaces (Pathfinder::ra3SurfMask, not 0): the ground's cell by 696FC0: a structure's (4) of the ignored object
// passes; else its type's CB122C against the bits (a crushable obstacle's 9 for a unit with CRUSHABLE_OBSTACLE, ...)
static Bool ra3CellGroundBlocked( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, Bool isCrusher,
	LocomotorSurfaceTypeMask surfaces, ObjectID ignoreId = INVALID_ID, UnsignedInt ra3Surfaces = 0, const Object *obj = nullptr )
{
	if (layer == LAYER_GROUND && pf->ra3PinchClassOn() && !ra3PinchStampOld())
	{
		const Pathfinder::RA3Cell *c = pf->ra3Cell( rx, ry );
		if (c == nullptr)
			return TRUE;
		// OpenCNC (rules 4, M2) 696E40: an ore node's structure cell passes a miner leaving its factory
		if (c->type == 4 && ra3LeavingOreNodePass( obj, c->owner ))
			return FALSE;
		if (ra3Surfaces != 0)
		{
			if (c->type == 4 && c->owner != INVALID_ID && c->owner == ignoreId)
				return FALSE;
			return (ra3CB122C( c->type ) & ra3Surfaces) == 0;
		}
		switch (c->type)
		{
		case 0: return (surfaces & LOCOMOTORSURFACE_GROUND) == 0;
		case 1: case 7: return (surfaces & LOCOMOTORSURFACE_WATER) == 0;
		case 2: return (surfaces & LOCOMOTORSURFACE_CLIFF) == 0;
		case 4: case 10: return c->owner == INVALID_ID || c->owner != ignoreId;
		case 9: return !isCrusher && (c->owner == INVALID_ID || c->owner != ignoreId);
		default: return TRUE;
		}
	}
	for (Int j = 2 * ry; j <= 2 * ry + 1; ++j)
		for (Int i = 2 * rx; i <= 2 * rx + 1; ++i)
		{
			PathfindCell *cell = pf->getCell( layer, i, j );
			if (cell == nullptr || !pf->validMovementPosition( isCrusher, surfaces, cell ))
				return TRUE;
		}
	return FALSE;
}

Bool Pathfinder::ra3CellUnitRule( const Object *obj, Int rx, Int ry, PathfindLayerEnum layer, UnsignedInt flags,
	Bool movingToo, RA3CellCtx &ctx )
{
	ObjectID ids[16];
	const Int n = ra3UnitsInCell( this, rx, ry, layer, ids, 16 );
	if (n == 0)
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignoreId = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const ThingTemplate *mt = obj->getTemplate();
	const Int myPrio = RA3Push::pathPriority( obj );
	// moving friends (the search's movingToo) further than 2 x CDBC58 at my top speed are not looked at (distance^2 /
	// speed^2 > 4 x CDBC58^2); CDBC58 = 15, the logic frames a second (round 25 A 25.2.2): 2 x my top speed a second.
	// Standing ones count at any distance (S2: c5 167 from the Hammer)
	Real reach = -1.0f;
	if (ai != nullptr && ai->hasCurLocomotor())
		reach = 2.0f * ai->getCurLocomotorMaxSpeedForCondition( BODY_PRISTINE ) * (Real)LOGICFRAMES_PER_SECOND;
	static const Int s_rush = RA3WeaponStatuses::statusIndex( "UNDER_RUSH_ATTACK" );
	static const Int s_immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	const Bool rushing = s_rush >= 0 && RA3WeaponStatuses::isOn( obj, s_rush );
	const AIGroup *myGroup = const_cast<Object *>( obj )->getGroup();
	for (Int k = 0; k < n; ++k)
	{
		if (ids[k] == obj->getID() || ids[k] == ignoreId)
			continue;
		// (e9_stand) 0x80 (ours): the query's exception (AI+384, RA3PushState::queryExcept) left out; 0x40 (69BBF0, 6F04A0):
		// the units of my avoid records (AI+1140: the flagged entries still running) left out
		if (RA3AIUpdateInterface::fromAI(ai) != nullptr && (flags & (RA3Q_AVOID | RA3Q_EXCEPT)) != 0)
		{
			const RA3PushState &qst = RA3AIUpdateInterface::fromAI(ai)->getRA3PushState();
			if ((flags & RA3Q_EXCEPT) != 0 && qst.queryExcept != 0 && (unsigned int)ids[k] == qst.queryExcept)
				continue;
			if ((flags & RA3Q_AVOID) != 0)
			{
				const UnsignedInt qnow = TheGameLogic->getFrame();
				Bool avoided = FALSE;
				for (size_t q = 0; q < qst.ignore.size() && !avoided; ++q)
					if (qst.ignore[q].flagged && qst.ignore[q].id == (unsigned int)ids[k] && qst.ignore[q].until > qnow)
						avoided = TRUE;
				if (avoided)
					continue;
			}
		}
		Object *u = TheGameLogic->findObjectByID( ids[k] );
		if (u == nullptr || u->isEffectivelyDead())
			continue;
		// 0x0069BBF0: (((mt->KindOf+212 >> 17) ^ (ut->KindOf+212 >> 17)) & 1) != 0 (KindOf 177 SUBMARINE) & submerged underwater pass-through
		if (ra3Rules4Game() &&
			!(GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMERGE_PATH_OLD")[0] == '1') &&
			!(GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD") && GGC_LOGIC_ENV("GGC_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1'))
		{
			const Bool mySub = RA3WeaponStatuses::isOn( obj, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( obj, "SURFACED" );
			const Bool hisSub = RA3WeaponStatuses::isOn( u, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( u, "SURFACED" );
			if (mySub != hisSub)
				continue;
		}
		if (obj->getRelationship( u ) != ALLIES)
		{
			if (RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES ) &&
				!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
				!(GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD")[0] == '1') &&
				u->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( u ) == ENEMIES)
				continue;
			// not a friend (6FB8D0 != 2: a neutral too): one I cannot crush (75CD30) is noted (+49); with 0x10 it blocks
			// unless it is my target or goal object (or holds it)
			if (!obj->canCrushOrSquish( u, TEST_CRUSH_ONLY ))
			{
				ctx.enemyUncrushable = TRUE;
				if (flags & RA3Q_ENEMY)
				{
					const Object *victim = ai != nullptr ? ai->getCurrentVictim() : nullptr;
					const Object *goal = ai != nullptr ? const_cast<AIUpdateInterface *>( ai )->getGoalObject() : nullptr;
					const Bool target = u == victim || u == goal || (victim != nullptr && u == victim->getContainedBy())
						|| (goal != nullptr && u == goal->getContainedBy());
					if (!target)
						return FALSE;
				}
			}
			continue;
		}
		// a friend: looked at when it stands at its goal cell (6DD350), or any with movingToo (the search: +129);
		// OpenCNC (rules 4, Allies playtest #3; GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD) as with non-allies above, the unit's own goal
		// transport (e.g. a parked Century Bomber while State 15 ignores the AlliedAirfield) does not block its passengers
		if (ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD")[0] == '1'))
		{
			const Object *goal = ai != nullptr ? const_cast<AIUpdateInterface *>( ai )->getGoalObject() : nullptr;
			if (goal != nullptr && (u == goal || u == goal->getContainedBy()))
				continue;
		}
		const Bool standing = RA3Push::standsAtGoal( u );
		if (!standing && !movingToo)
			continue;
		if (!standing && reach > 0.0f)
		{
			const Real dx = u->getPosition()->x - obj->getPosition()->x, dy = u->getPosition()->y - obj->getPosition()->y;
			if (dx * dx + dy * dy > reach * reach)
				continue;
		}
		const ThingTemplate *ut = u->getTemplate();
		if (RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER ) && RA3GameObjectTemplate::of(ut).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER ))
			continue;
		if (RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY ) && u->isKindOf( KINDOF_INFANTRY ))
			continue;
		// (LARGE_RECTANGLE_PATHFIND and SUBMARINE: not kinds of ours; not mapped)
		if (u->getAI() == nullptr)
			return FALSE;
		// 6883B0: one still moving (755BD0) is let through, not noted; (the push package P-C, CLAIM_OBST; R34-42, t20p1_decode
		// 2-5: 114 / 114 E3) but not the unit I am getting round (AI+1136: RA3PushState::obstacle) unless it is my ignored
		// obstacle (RA3Push::stillMoving6883; GGC_RA3_CLAIM_OBST_OLD=1: let through, as before)
		if (RA3Push::stillMoving6883( obj, u ))
			continue;
		// 716850: I am in 205 UNDER_RUSH_ATTACK and it may give way
		const Bool rushPass = rushing && !(s_immobile >= 0 && RA3WeaponStatuses::isOn( u, s_immobile )) && !u->isDisabled()
			&& !u->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) && !RA3GameObjectTemplate::of(ut).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_MOVE_FOR_NOONE );
		const Int hisPrio = RA3Push::pathPriority( u );
		const AIGroup *g = u->getGroup();
		if (g == nullptr || g != myGroup)	// another group (6DD310): a5[11], and +48 when its priority is not below mine
		{
			ctx.allyPassed = TRUE;
			if (hisPrio >= myPrio)
				ctx.allyHigherOrEqual = TRUE;
		}
		if ((flags & RA3Q_FRIEND_PRIO) && hisPrio >= myPrio && !rushPass)
			return FALSE;
		if ((flags & RA3Q_FRIEND) && !rushPass)
			return FALSE;
		if (u->isDisabled())
			return FALSE;
		if (RA3GameObjectTemplate::of(ut).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_MOVE_FOR_NOONE ) || u->testStatus( OBJECT_STATUS_IS_USING_ABILITY ))
			return FALSE;
	}
	return TRUE;
}

/*static*/ Int Pathfinder::ra3TerrainLineCallback( Pathfinder *pf, PathfindCell *from, PathfindCell *to, Int to_x, Int to_y, void *userData )
{
	// linePassableCallback without its unit tests (those are Red Alert 3's, on its cells); the footprint on the map
	const RA3TerrainLineInfo *d = (const RA3TerrainLineInfo *)userData;
	// (round 25 A 25.1.4, 68B140 +94) the optimizer before its first success: the start's cell (Red Alert 3's) not gated
	if (d->exempt && (to_x >> 1) == d->exemptRX && (to_y >> 1) == d->exemptRY)
		return 0;
	const Int above = d->centerInCell ? d->radius + 1 : d->radius;
	for (Int i = to_x - d->radius; i < to_x + above; ++i)
		for (Int j = to_y - d->radius; j < to_y + above; ++j)
			if (pf->getCell( to->getLayer(), i, j ) == nullptr)
				return 1;
	if (!d->allowPinched && to->getPinched())
		return 1;
	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer() && to->getType() == PathfindCell::CELL_CLEAR)
		return 0;
	if (!pf->validMovementPosition( d->isCrusher, d->surfaces, to, from ))
		return 1;
	return 0;
}

// a cell of Red Alert 3 by an obstacle (cell+0xE bit 0; off the map: so): (push E, round 26 A section 8.4.4) on the ground
// its own flag (6A01E0 8310: the line's own cell alone); else (other layers, GGC_RA3_PINCH_CLASS_OLD=1) one of our four in
// it pinched (e2's stand-in, round 25 A 25.1.4 (3))
static Bool ra3CellPinched( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer )
{
	if (layer == LAYER_GROUND && pf->ra3PinchClassOn())
	{
		const Pathfinder::RA3Cell *c = pf->ra3Cell( rx, ry );
		return c == nullptr || (c->flags & Pathfinder::RA3_CELL_PINCHED) != 0;
	}
	for (Int j = 2 * ry; j <= 2 * ry + 1; ++j)
		for (Int i = 2 * rx; i <= 2 * rx + 1; ++i)
		{
			PathfindCell *cell = pf->getCell( layer, i, j );
			if (cell == nullptr || cell->getPinched())
				return TRUE;
		}
	return FALSE;
}

Bool Pathfinder::ra3LineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags,
	Bool optimizer, Bool *passedFriends, Bool firstCellExempt )
{
	if (passedFriends != nullptr)
		*passedFriends = FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return FALSE;
	const Bool lineMoving = ra3LineMovingFor( obj );	// (r28 B 8.8) the request's req+56: moving friends looked at too
	const PathfindLayerEnum layer = obj->getLayer();
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const Bool isCrusher = obj->getCrusherLevel() > 0;
	// the ground along the line on our cells (the optimizer's: a cell by an obstacle, pinched, blocks: cell+0xE bit 0, on
	// Red Alert 3's cells, below; GGC_RA3_E1_PINCH20_OLD=1: on ours, here, as before); before the optimizer's first success
	// the start's cell is not gated (firstCellExempt, 68B140 +94)
	const Bool pinch20 = optimizer && !e1Pinch20Old();
	// (push E, round 26 A 8.4.6) the optimizer's line goes node to node: the boxes at its ends are the nodes' (ra3NodeBox: the
	// cell of Red Alert 3 the node is in); between them, and the 0x3E query's from the unit, as before (the walk 6A33E0 /
	// 696570: round 27). GGC_RA3_E1_NODEBOX_OLD=1: all round the nearest corner
	const Bool nodeEnds = optimizer && !ra3NodeBoxOld();
	const ObjectID ignoreId = ai->getIgnoredObstacleID();
	const Int startRX = (Int)floorf( from.x / RA3_PF_CELL ), startRY = (Int)floorf( from.y / RA3_PF_CELL );
	RA3TerrainLineInfo t;
	t.isCrusher = isCrusher;
	t.surfaces = surfaces;
	t.allowPinched = !optimizer || pinch20;
	t.exempt = firstCellExempt;
	t.exemptRX = startRX;
	t.exemptRY = startRY;
	getRadiusAndCenter( obj, t.radius, t.centerInCell );
	if (iterateCellsAlongLine( from, to, layer, ra3TerrainLineCallback, &t ) != 0)
		return FALSE;
	// Red Alert 3's cells under the footprint along the line (6A33E0's walk, 6A01E0: the first box whole, then the cells
	// newly under it): the ground (0x04) and the unit rule
	const Int n = ra3FootprintN( obj );
	// OpenCNC (rules 4, M1 / MR-11; IDA round 38 R38-08 (a): 786940 sets the query's +0x28 to !HARVESTER, 786B27-786B37, E2;
	// 6A01E0 line38.c, E1: with it 0 the first box is tested with the flag 0x4 off, so 69BBF0 skips 696FC0 for the whole box,
	// and the cell's own 696FC0 is skipped too; from the second box 69C2E0 tests the cells under the box before with 696FC0,
	// no object, and counts them) a miner's line (786940's: not the optimizer's) tests no ground in its first box (its own
	// refinery's cells under it pass), from the second box on the ground of the cells under the box before too, the unit
	// rule on the new cells only. GGC_RA3_LINE_HARVBOX_OLD=1: as before
	const Bool harvBox = !optimizer && obj->isKindOf( KINDOF_HARVESTER ) && ra3LineHarvBoxOn();
	const Int steps = ra3CellSteps( from, to );
	Int px0 = 0, py0 = 0;
	Bool havePrev = FALSE;
	Int pcx = 0, pcy = 0;
	Bool havePrevC = FALSE;
	for (Int s = 0; s <= steps; ++s)
	{
		Coord3D p = from;
		if (steps > 0)
		{
			p.x += (to.x - from.x) * (Real)s / (Real)steps;
			p.y += (to.y - from.y) * (Real)s / (Real)steps;
		}
		if (pinch20)
		{
			// (round 25 A 25.1.4 (3)) the line's own cells of Red Alert 3: one by an obstacle blocks the straightening
			const Int cx = (Int)floorf( p.x / RA3_PF_CELL ), cy = (Int)floorf( p.y / RA3_PF_CELL );
			if (!(havePrevC && cx == pcx && cy == pcy))
			{
				pcx = cx;
				pcy = cy;
				havePrevC = TRUE;
				if (!(firstCellExempt && cx == startRX && cy == startRY) && ra3CellPinched( this, cx, cy, layer ))
					return FALSE;
			}
		}
		Int x0, y0;
		if (nodeEnds && (s == 0 || s == steps))
		{
			x0 = (Int)floorf( p.x / RA3_PF_CELL ) - n / 2;
			y0 = (Int)floorf( p.y / RA3_PF_CELL ) - n / 2;
		}
		else
			ra3Box( n, p, x0, y0 );
		if (havePrev && x0 == px0 && y0 == py0)
			continue;
		RA3CellCtx ctx;
		ctx.clear();
		for (Int j = y0; j < y0 + n; ++j)
			for (Int i = x0; i < x0 + n; ++i)
			{
				const Bool underPrev = havePrev && i >= px0 && i < px0 + n && j >= py0 && j < py0 + n;
				if (underPrev && !harvBox)
					continue;
				if ((flags & RA3Q_TERRAIN) && !(firstCellExempt && i == startRX && j == startRY) && !(harvBox && !havePrev)
					&& ra3CellGroundBlocked( this, i, j, layer, isCrusher, surfaces, ignoreId, ra3SurfMask( obj ), underPrev ? nullptr : obj ))
					return FALSE;
				if (underPrev)
					continue;	// (M1) the unit rule on the new cells only (69C2E0 runs no units under the parent box)
				if (!ra3CellUnitRule( obj, i, j, layer, flags, lineMoving, ctx ))
					return FALSE;
			}
		if (ctx.allyPassed && passedFriends != nullptr)
			*passedFriends = TRUE;	// +95
		px0 = x0;
		py0 = y0;
		havePrev = TRUE;
	}
	return TRUE;
}

/** OpenCNC (rules 4, E257 12-14, the fourth cycle's no. 7 SQUEEZE_STEP_TEST: R51-15 = R51B-49 / -50; 740A10 740AB2-740AD9 E2, 690C20 E2
	(E274 12-18, R52-22 = R52A-38 / -39: 690E0B-690ECA), 6A7380 / 68B140's block +36 = 0, +37 = 1, +38 = 0 -> 0x3E E1 + E2) the magnetic
	singularity's "may it step there" (740A10's first half: both true -> 1; its second half's loop returns 0 on both ways out, never "yes":
	not done). 690C20 at to: the footprint (6882A0's count, ra3FootprintN, on Red Alert 3's 20-unit cells, ra3Box; our four cells each) each
	cell on the grid, not 5 / 6 (impassable), not a structure's (4: 690C20's a3 is 0, no obstacle let through), and no one else's claim on
	it, the position claim (+24's chain) nor the goal claim (+12's): not counted its own, the one it rides in on the position claim only
	(Object_resolveId1004, not on +12), a HORDE claimant when obj itself is not HORDE (+204 0x400), an infantryman to a
	PATH_THROUGH_INFANTRY one (+204 0x8000000, +192 0x400), its group's on the goal claim only (6DD310, not on +24). Then the line query
	from its place to to with 0x3E (ra3LineQuery: a standing friend, a friend of a priority not below, an enemy or a neutral it cannot
	crush and not its target, the ground, the layer; moving units not looked at). An EMPed victim stands: the pulled ones keep apart.
	STAND-IN: the claims are ours (our 10-unit cells, one claimant each; the original's chains hold all); the cell bit 0x40000 for a human
	player (6DD470) not mapped. Shares the footprint (ra3FootprintN / ra3Box) and the unit rule (ra3CellUnitRule) with the line query and
	69FCF0's readings (R51-24, R52-69: 6D9430 is in the air, not moving) */
Bool Pathfinder::ra3SqueezeStepFits( const Object *obj, const Coord3D &to )
{
	const ObjectID me = obj->getID();
	const Object *rideIn = obj->getContainedBy();
	const ThingTemplate *mt = obj->getTemplate();
	const Bool horde = RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
	const Bool rauPtevOn = Sage::isUprisingData() &&
		!(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD")[0] == '1');
	const Bool throughInfantry = RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	const Bool throughEnemyVehicles = rauPtevOn && RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES );
	const AIGroup *myGroup = const_cast<Object *>( obj )->getGroup();
	const PathfindLayerEnum layer = obj->getLayer();
	const Int n = ra3FootprintN( obj );
	Int x0, y0;
	ra3Box( n, to, x0, y0 );
	for (Int J = y0; J < y0 + n; ++J)
		for (Int I = x0; I < x0 + n; ++I)
			for (Int j = 2 * J; j <= 2 * J + 1; ++j)
				for (Int i = 2 * I; i <= 2 * I + 1; ++i)
				{
					PathfindCell *cell = getCell( layer, i, j );
					if (cell == nullptr)
						return FALSE;
					const PathfindCell::CellType type = cell->getType();
					if (type == PathfindCell::CELL_OBSTACLE || type == PathfindCell::CELL_BRIDGE_IMPASSABLE || type == PathfindCell::CELL_IMPASSABLE)
						return FALSE;
					if (cell->getFlags() == PathfindCell::NO_UNITS)
						continue;
					const ObjectID claims[2] = { cell->getPosUnit(), cell->getGoalUnit() };
					for (Int k = 0; k < 2; ++k)
					{
						if (claims[k] == INVALID_ID || claims[k] == me)
							continue;
						Object *u = TheGameLogic->findObjectByID( claims[k] );
						if (u == nullptr)
							continue;
						if (k == 0 && u == rideIn)
							continue;
						if (!horde && RA3GameObjectTemplate::of(u->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
							continue;
						if (throughInfantry && u->isKindOf( KINDOF_INFANTRY ))
							continue;
						if (throughEnemyVehicles && u->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( u ) == ENEMIES)
							continue;
						if (k == 1 && myGroup != nullptr && u->getGroup() == myGroup)
							continue;
						return FALSE;
					}
				}
	if (obj->getAI() == nullptr)
		return TRUE;
	return ra3LineQuery( obj, *obj->getPosition(), to, RA3Q_FRIEND | RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO, FALSE, nullptr );
}

Bool Pathfinder::ra3BandHasStandingFriends( const Object *obj, Path *path )
{
	// ours (where the navmesh's path needs the original's search): the path's band, as the line query walks it, holds a
	// friend that 0x02 stops (a standing one, as 69BBF0 tells it)
	if (path == nullptr || path->getFirstNode() == nullptr || obj->getAI() == nullptr)
		return FALSE;
	const Int n = ra3FootprintN( obj );
	// (the path as driven: its optimized chain)
	for (PathNode *node = path->getFirstNode(); node != nullptr; )
	{
		PathNode *next = node->getNextOptimized() != nullptr ? node->getNextOptimized() : node->getNext();
		if (next == nullptr)
			break;
		const Coord3D a = *node->getPosition(), b = *next->getPosition();
		const Int steps = ra3CellSteps( a, b );
		Int px0 = 0, py0 = 0;
		Bool havePrev = FALSE;
		for (Int s = 0; s <= steps; ++s)
		{
			Coord3D p = a;
			if (steps > 0)
			{
				p.x += (b.x - a.x) * (Real)s / (Real)steps;
				p.y += (b.y - a.y) * (Real)s / (Real)steps;
			}
			Int x0, y0;
			ra3Box( n, p, x0, y0 );
			if (havePrev && x0 == px0 && y0 == py0)
				continue;
			RA3CellCtx ctx;
			ctx.clear();
			for (Int j = y0; j < y0 + n; ++j)
				for (Int i = x0; i < x0 + n; ++i)
					if (!(havePrev && i >= px0 && i < px0 + n && j >= py0 && j < py0 + n)
						&& !ra3CellUnitRule( obj, i, j, node->getLayer(), RA3Q_FRIEND, FALSE, ctx ))
					{
						static const UnsignedInt s_e1Log = getenv("GGC_RA3_E1_LOG") ? (UnsignedInt)atoi(getenv("GGC_RA3_E1_LOG")) : 0u;
						if (s_e1Log != 0u && (UnsignedInt)obj->getID() == s_e1Log)
							fprintf( stderr, "[e1band] f%u %u: a standing friend in cell %d %d (at %.0f %.0f)\n", TheGameLogic->getFrame(),
								(unsigned)obj->getID(), i, j, p.x, p.y );
						return TRUE;
					}
			px0 = x0;
			py0 = y0;
			havePrev = TRUE;
		}
		node = next;
	}
	return FALSE;
}

Bool Pathfinder::ra3SearchStep( const Object *obj, PathfindCell *parentCell, const ICoord2D &newCoord, Bool centerInCell,
	LocomotorSurfaceTypeMask surfaces, Bool isCrusher, RA3CellCtx &ctx )
{
	// 69FA40 with 687F30's flags 0x0C and +129 (moving units looked at too): only Red Alert 3's cells newly under the
	// footprint (the new cell's box less the parent's); a friend blocks only when 69BBF0 says so (no AI, disabled,
	// MOVE_FOR_NOONE, status 73); the rest is cost (687F80): a5[11] / +48, +51, +49, a5[13]
	const Int n = ra3FootprintN( obj );
	Coord3D np, pp;
	const PathfindLayerEnum layer = parentCell->getLayer();	// (the new cell is on its parent's layer; it may have no info yet)
	adjustCoordToCell( newCoord.x, newCoord.y, centerInCell, np, layer );
	adjustCoordToCell( parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, pp, layer );
	Int x0, y0, px0, py0;
	// (push E, round 26 A 8.4.6, E1: 69C2E0) the boxes of the two cells as nodes: on their cells of Red Alert 3 (ra3NodeBox);
	// GGC_RA3_E1_NODEBOX_OLD=1: round the corner nearest the cell's point (e2's ra3Box)
	if (!ra3NodeBoxOld())
	{
		ra3NodeBox( n, newCoord.x, newCoord.y, x0, y0 );
		ra3NodeBox( n, parentCell->getXIndex(), parentCell->getYIndex(), px0, py0 );
	}
	else
	{
		ra3Box( n, np, x0, y0 );
		ra3Box( n, pp, px0, py0 );
	}
	if (x0 == px0 && y0 == py0)
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignoreId = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	for (Int j = y0; j < y0 + n; ++j)
		for (Int i = x0; i < x0 + n; ++i)
		{
			if (i >= px0 && i < px0 + n && j >= py0 && j < py0 + n)
				continue;
			if (!ra3CellUnitRule( obj, i, j, layer, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, ctx ))
				return FALSE;
			if (ra3CellGroundBlocked( this, i, j, layer, isCrusher, surfaces, ignoreId, ra3SurfMask( obj ) ))
				++ctx.blockedCells;
			// +51: a goal claimed there (one of our cells' goal units, not mine; the original's this[24] condition: not
			// mapped)
			for (Int b = 2 * j; b <= 2 * j + 1 && !ctx.goalClaim; ++b)
				for (Int a = 2 * i; a <= 2 * i + 1; ++a)
				{
					PathfindCell *c = getCell( layer, a, b );
					const ObjectID g = c != nullptr ? c->getGoalUnit() : INVALID_ID;
					if (g != INVALID_ID && g != obj->getID() && g != ignoreId)
					{
						ctx.goalClaim = TRUE;
						break;
					}
				}
		}
	return TRUE;
}

void Pathfinder::ra3OptimizePath( const Object *obj, Path *path )
{
	// 6ADDD0(..., 4, 0), round 25 A 25.1.4 (E1 / E2: the anchor, edi, changes only when a whole window fails): from the
	// anchor, the window of 4 of Red Alert 3's nodes (8 of ours) after the furthest node reached, the furthest first; one
	// that passes becomes the anchor's next and the window moves on past it, the anchor staying; the whole window failing,
	// the anchor goes on to the node after the furthest reached (round 26 B 26.2.3: 6A9DE0's pass of a whole cell's length,
	// gated by CE3E34, is never taken in the retail game: mv26.c 5363, CE3E34 read once, never set; not mapped). Each pair
	// tried once (a memo), at most 100 tries in all (an
	// empty candidate is a try too); a node that may not be straightened to, or on another layer, fails only itself. The
	// line query 0x3C (6A7400: the cells by obstacles blocking, on Red Alert 3's cells); before the first success the
	// start's cell is not gated (68B140 +94). A straightening that let a friend through flags the path (+31; set, never
	// cleared). GGC_RA3_E1_ANCHOR_OLD=1: the anchor following each straightening (e1_partial); GGC_RA3_E1_OPTIMIZER_OLD=1:
	// Generals' optimize (buildActualPath)
	PathNode *first = path->getFirstNode();
	if (obj->getAI() == nullptr || first == nullptr)
	{
		path->markOptimized();
		return;
	}
	enum { RA3_OPT_WINDOW = 8, RA3_OPT_TESTS = 100 };
	const UnsignedInt flags = RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO;	// 0x3C
	static const UnsignedInt s_e1Log = getenv("GGC_RA3_E1_LOG") ? (UnsignedInt)atoi(getenv("GGC_RA3_E1_LOG")) : 0u;
	const Bool log = s_e1Log != 0u && (UnsignedInt)obj->getID() == s_e1Log;
	if (e1AnchorOld())
	{
		// (e1_partial's) the anchor follows each straightening; the candidates stop at another layer or after a node that
		// may not be straightened to
		PathNode *anchor = first;
		Int tries = 0;
		while (anchor != nullptr && anchor != path->getLastNode())
		{
			PathNode *cand[RA3_OPT_WINDOW];
			Int nc = 0;
			for (PathNode *node = anchor->getNext(); node != nullptr && nc < RA3_OPT_WINDOW; node = node->getNext())
			{
				if (node->getLayer() != anchor->getLayer())
					break;
				cand[nc++] = node;
				if (!node->getCanOptimize())
					break;
			}
			PathNode *to = anchor->getNext();
			for (Int k = nc - 1; k >= 1 && tries < RA3_OPT_TESTS; --k)
			{
				++tries;
				Bool passed = FALSE;
				if (ra3LineQuery( obj, *anchor->getPosition(), *cand[k]->getPosition(), flags, TRUE, &passed ))
				{
					to = cand[k];
					if (passed)
						path->setBlockedByAlly( TRUE );
					break;
				}
			}
			if (log && to != nullptr)
				fprintf( stderr, "[e1opt] f%u %u: %.0f %.0f -> %.0f %.0f%s (anchor old)\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
					anchor->getPosition()->x, anchor->getPosition()->y, to->getPosition()->x, to->getPosition()->y,
					path->getBlockedByAlly() ? " (flagged)" : "" );
			anchor->setNextOptimized( to );
			anchor = to;
		}
		path->markOptimized();
		return;
	}
	struct Memo { PathNode *anchor; PathNode *cand; Bool ok; };
	std::vector<Memo> memo;
	Int tests = 0;
	Bool anySuccess = FALSE;
	PathNode *anchor = first;
	while (anchor != nullptr && anchor->getNext() != nullptr && tests < RA3_OPT_TESTS)
	{
		PathNode *reached = anchor;			// the chain's end so far (its next not set yet)
		PathNode *reachNext = anchor->getNext();
		while (tests < RA3_OPT_TESTS)
		{
			PathNode *cand[RA3_OPT_WINDOW];
			cand[0] = reachNext;
			for (Int k = 1; k < RA3_OPT_WINDOW; ++k)
				cand[k] = cand[k - 1] != nullptr ? cand[k - 1]->getNext() : nullptr;
			Int hit = -1;
			for (Int k = RA3_OPT_WINDOW - 1; k >= 0; --k)
			{
				Bool ok = FALSE, known = FALSE;
				for (size_t m = 0; m < memo.size(); ++m)
					if (memo[m].anchor == anchor && memo[m].cand == cand[k])
					{
						ok = memo[m].ok;
						known = TRUE;
						break;
					}
				if (!known)
				{
					Bool passed = FALSE;
					ok = cand[k] != nullptr && cand[k]->getCanOptimize() && cand[k]->getLayer() == anchor->getLayer()
						&& ra3LineQuery( obj, *anchor->getPosition(), *cand[k]->getPosition(), flags, TRUE, &passed, !anySuccess );
					Memo e;
					e.anchor = anchor;
					e.cand = cand[k];
					e.ok = ok;
					memo.push_back( e );
					++tests;
					if (ok && passed)
						path->setBlockedByAlly( TRUE );
				}
				if (ok)
				{
					hit = k;
					break;
				}
			}
			if (hit < 0)
				break;
			anchor->setNextOptimized( cand[hit] );
			anySuccess = TRUE;
			reached = cand[hit];
			if (log)
				fprintf( stderr, "[e1opt] f%u %u: anchor %.0f %.0f -> %.0f %.0f (window %d, tries %d)%s\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID(), anchor->getPosition()->x, anchor->getPosition()->y, reached->getPosition()->x,
					reached->getPosition()->y, hit, tests, path->getBlockedByAlly() ? " (flagged)" : "" );
			reachNext = reached->getNext();
			if (reachNext == nullptr)
			{
				path->markOptimized();
				return;
			}
		}
		// the whole window failed (or the tries ran out): on from the node after the furthest reached
		if (log)
			fprintf( stderr, "[e1opt] f%u %u: window failed past %.0f %.0f (anchor %.0f %.0f, tries %d): anchor -> %.0f %.0f\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), reached->getPosition()->x, reached->getPosition()->y,
				anchor->getPosition()->x, anchor->getPosition()->y, tests, reachNext->getPosition()->x, reachNext->getPosition()->y );
		reached->setNextOptimized( reachNext );
		anchor = reachNext;
	}
	// (the tries ran out) the rest node by node
	for (PathNode *node = anchor; node != nullptr && node->getNext() != nullptr; node = node->getNext())
		node->setNextOptimized( node->getNext() );
	path->markOptimized();
}

Bool Pathfinder::moveAlliesRA3E1( Object *obj, Path *path )
{
	static Int s_depth = 0;
	static const Int s_rush = RA3WeaponStatuses::statusIndex( "UNDER_RUSH_ATTACK" );
	static const Int s_rampage = RA3WeaponStatuses::statusIndex( "RAMPAGING" );
	static const Int s_flee = RA3WeaponStatuses::statusIndex( "FLEE_OFF_MAP" );
	// 70CD00's gate: the path flagged (+31) and I collide, or PATH_THROUGH_INFANTRY, or I am in 205; not when RAMPAGING or
	// FLEE_OFF_MAP (Object+176 0x200000 and the template's +784 byte: not mapped)
	const Bool pti = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	const Bool rushing = s_rush >= 0 && RA3WeaponStatuses::isOn( obj, s_rush );
	if (!((path->getBlockedByAlly() && !obj->isKindOf( KINDOF_NO_COLLIDE )) || pti || rushing))
		return FALSE;
	if ((s_rampage >= 0 && RA3WeaponStatuses::isOn( obj, s_rampage )) || (s_flee >= 0 && RA3WeaponStatuses::isOn( obj, s_flee )))
		return FALSE;
	// 6A05F0: only the first level (CE3E24); a scan started from inside a scan does not run (Generals': depth 2)
	if (s_depth >= 1)
		return FALSE;
	LatchRestore<Int> depth( s_depth, s_depth + 1 );
	std::vector<PathNode *> nodes;
	for (PathNode *node = path->getFirstNode(); node != nullptr; node = node->getNextOptimized() != nullptr ? node->getNextOptimized() : node->getNext())
		nodes.push_back( node );
	const Int n = ra3FootprintN( obj );
	ObjectID ids[16];
	// (push E, round 26 A 8.4.6) rules 4: a segment's ends are nodes: their boxes on their cells of Red Alert 3 (ra3NodeBox);
	// between them as before (696570: round 27); rules 3 as before (frozen). GGC_RA3_E1_NODEBOX_OLD=1: as before
	const Bool nodeEnds = ra3E1R4( obj ) && !ra3NodeBoxOld();
	// OpenCNC (push E rewrite 3, e4_grid20; IDA round 27 B 8.4 = A section 8.5's GGC_RA3_SCANWALK_OLD, one switch:
	// GGC_RA3_E1_SCAN_BRES_OLD=1: the walk below, as before): rules 4: from the last segment back, each from its far end's cell
	// to its near end's (cellOf: odd N truncated, even rounded) by Bresenham (696570: d = 2 short - long; d >= 0 a diagonal
	// step, d += 2 (short - long); else d += 2 short), at each cell the N x N box (i outer, j inner: 694930), in each of its
	// cells the first unit that passes 68BCB0 (ra3YieldCandidate) asked (command 48)
	if (ra3E1R4( obj ) && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_E1_SCAN_BRES_OLD") ))
	{
		const Bool odd = (n & 1) != 0;
		auto cellOf = [odd]( Real v ) -> Int { return odd ? (Int)(v * 0.05f) : (Int)(v * 0.05f + 0.5f); };
		for (Int k = (Int)nodes.size() - 2; k >= 0; --k)
		{
			const PathfindLayerEnum layer = nodes[k + 1]->getLayer();
			const Int ax = cellOf( nodes[k + 1]->getPosition()->x ), ay = cellOf( nodes[k + 1]->getPosition()->y );
			const Int bx = cellOf( nodes[k]->getPosition()->x ), by = cellOf( nodes[k]->getPosition()->y );
			const Int dx = abs( bx - ax ), dy = abs( by - ay );
			const Bool xMajor = dx >= dy;
			const Int L = xMajor ? dx : dy, S = xMajor ? dy : dx;
			const Int sx = ax > bx ? -1 : 1, sy = ay > by ? -1 : 1;
			Int e = 2 * S - L, x = ax, y = ay;
			for (Int s = 0; s <= L; ++s)
			{
				for (Int i = x - n / 2; i <= x + n - n / 2 - 1; ++i)
					for (Int j = y - n / 2; j <= y + n - n / 2 - 1; ++j)
					{
						const Int c = ra3UnitsInCell( this, i, j, layer, ids, 16 );
						for (Int u = 0; u < c; ++u)
						{
							Object *other = TheGameLogic->findObjectByID( ids[u] );
							if (other == nullptr || other == obj || RA3AIUpdateInterface::of(other) == nullptr || !RA3AIUpdateInterface::of(other)->ra3YieldCandidate( obj ))
								continue;
							if (RA3Push::logs( obj ))
								fprintf( stderr, "[yield] f%u %u %s: path scan (E1, Bresenham) asks %u %s (cell %d %d)\n", TheGameLogic->getFrame(),
									(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)other->getID(),
									other->getTemplate()->getName().str(), i, j );
							other->getAI()->aiMoveAwayFromUnit( obj, CMD_FROM_AI );
							break;
						}
					}
				if (e >= 0)
				{
					e += 2 * (S - L);
					x += sx;
					y += sy;
				}
				else
				{
					e += 2 * S;
					if (xMajor)
						x += sx;
					else
						y += sy;
				}
			}
		}
		return FALSE;
	}
	// the whole path from its last segment back; each segment on Red Alert 3's cells from its end to its start (696570);
	// at each the n x n box (694930): in each cell the first unit that passes 68BCB0 (ra3YieldCandidate) is asked
	// (command 48); the walk always goes on to the end. (The same unit may come up again: by then it is giving way and
	// no candidate: round 24 A open point 3)
	for (Int k = (Int)nodes.size() - 2; k >= 0; --k)
	{
		const Coord3D a = *nodes[k]->getPosition(), b = *nodes[k + 1]->getPosition();
		const PathfindLayerEnum layer = nodes[k]->getLayer();
		const Int steps = ra3CellSteps( a, b );
		for (Int s = 0; s <= steps; ++s)
		{
			Coord3D p = b;
			if (steps > 0)
			{
				p.x += (a.x - b.x) * (Real)s / (Real)steps;
				p.y += (a.y - b.y) * (Real)s / (Real)steps;
			}
			Int x0, y0;
			if (nodeEnds && (s == 0 || s == steps))
			{
				x0 = (Int)floorf( p.x / RA3_PF_CELL ) - n / 2;
				y0 = (Int)floorf( p.y / RA3_PF_CELL ) - n / 2;
			}
			else
				ra3Box( n, p, x0, y0 );
			for (Int j = y0; j < y0 + n; ++j)
				for (Int i = x0; i < x0 + n; ++i)
				{
					const Int c = ra3UnitsInCell( this, i, j, layer, ids, 16 );
					for (Int u = 0; u < c; ++u)
					{
						Object *other = TheGameLogic->findObjectByID( ids[u] );
						if (other == nullptr || other == obj || RA3AIUpdateInterface::of(other) == nullptr || !RA3AIUpdateInterface::of(other)->ra3YieldCandidate( obj ))
							continue;
						if (RA3Push::logs( obj ))
							fprintf( stderr, "[yield] f%u %u %s: path scan (E1) asks %u %s (cell %d %d)\n", TheGameLogic->getFrame(),
								(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (unsigned)other->getID(),
								other->getTemplate()->getName().str(), i, j );
						other->getAI()->aiMoveAwayFromUnit( obj, CMD_FROM_AI );
						break;
					}
				}
		}
	}
	return FALSE;
}

/**
 * Moves an allied unit out of the path of another unit.
 * Uses A* algorithm.
 */
/**
 * OpenCNC (push E, IDA round 26 B 26.2.1 / section 8.1, E1: mv26.c; the MOVE AWAY FROM class C18B60 run by 69B5E0) the
 * original's search for a way off, on its 20-unit cells (ra3Cell's grid), rules 4 only (getMoveAwayFromPath's gate). No goal
 * cell (its slot 4, 7A8B70, returns 1): the sum is g alone and its heap (r25 A 8.1.8's, the key capped at 0xFFFF; ties by the
 * heap's shape) takes the cheapest first. A step: 10 / 14, +14 a cell by an obstacle, +10 a cell by an obstacle or at the
 * deep water's edge (always: no goal), +98 a cliff not by an obstacle on flat ground (under 20 between the two cells), +50 a
 * friend let through, +100 an enemy not crushed, +10 each footprint cell it cannot stand on, +1000 another's structure
 * (687F80; its units Red Alert 3's, not doubled); the road's halving not mapped. A neighbour (CB12A0's order; a diagonal only
 * with a side opened this time) not looked at yet is counted (6AA960, 500 of its cells) and refused (closed) when its own
 * cell's ground does not take me (696FC0) or the unit rule refuses one of the cells newly under the box (69C2E0 with 0x0C).
 * A cell taken off is tested (6AE650): no when my position is strictly in the box of half width c = 10 x (my n + the asker's
 * n) - 5 round the cell's point ((x + o) x 20, o = 0.5 for an odd n, 0.05 even), when a segment of the asker's path or of
 * the second path meets the closed box (85B610), when the asker is strictly in it, at the start cell; yes when my footprint
 * fits there (6A6E40: ra3GoalFits). At the cap or with the open list empty: no path (5FF8A0: no half path). The path: my
 * position, the chain's points (the start cell's left out), the last the cell's point, the heights the ground's; then
 * straightened as getMoveAwayFromPath's (Path::optimize)
 */
Path *Pathfinder::ra3MoveAwaySearch( Object *obj, Object *asker, Path *askerPath, Path *path2 )
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || asker == nullptr)
		return nullptr;
	const PathfindLayerEnum layer = obj->getLayer();
	const Int n = ra3FootprintN( obj ), na = ra3FootprintN( asker );
	const Bool odd = (n & 1) != 0;
	const Real o = odd ? 0.5f : 0.05f;
	const Real c = 10.0f * (Real)(n + na) - 5.0f;	// 6A6CC0
	const Coord3D me = *obj->getPosition();
	const Coord3D *askerPos = asker->getPosition();
	const Int sx = odd ? (Int)(me.x * 0.05f) : (Int)(me.x * 0.05f + 0.5f);	// 696880
	const Int sy = odd ? (Int)(me.y * 0.05f) : (Int)(me.y * 0.05f + 0.5f);
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const Bool isCrusher = obj->getCrusherLevel() > 0;
	const ObjectID ignoreId = ai->getIgnoredObstacleID();
	const Bool useCells = layer == LAYER_GROUND && ra3PinchClassOn();
	struct Node { Int x, y, g, parent; Bool closed; };
	std::vector<Node> nodes;
	std::map<Int, Int> seen;
	auto keyOf = []( Int x, Int y ) { return ((y + 0x4000) << 15) ^ (x + 0x4000); };
	struct HeapEntry { UnsignedInt key; Int node; };
	std::vector<HeapEntry> heap;
	auto siftUp = [&heap]( Int h, const HeapEntry &e )
	{
		while (h > 0)
		{
			const Int p = (h - 1) >> 1;
			if (heap[p].key <= e.key)
				break;
			heap[h] = heap[p];
			h = p;
		}
		heap[h] = e;
	};
	auto push = [&]( Int node, Int g )
	{
		HeapEntry e;
		e.key = (UnsignedInt)(g > 0xFFFF ? 0xFFFF : g);
		e.node = node;
		heap.push_back( e );
		siftUp( (Int)heap.size() - 1, e );
	};
	auto pop = [&]() -> Int
	{
		const HeapEntry top = heap[0];
		const HeapEntry last = heap.back();
		heap.pop_back();
		const Int size = (Int)heap.size();
		if (size > 0)
		{
			Int h = 0, k = 2;	// (68DE70, as ra3HeapPop)
			while (k < size)
			{
				if (heap[k].key > heap[k - 1].key)
					--k;
				heap[h] = heap[k];
				h = k;
				k = 2 * k + 2;
			}
			if (k == size)
			{
				heap[h] = heap[size - 1];
				h = size - 1;
			}
			siftUp( h, last );
		}
		return top.node;
	};
	auto meetsPath = []( Path *p, const Region2D &box ) -> Bool
	{
		if (p == nullptr)
			return FALSE;
		for (PathNode *node = p->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized())
		{
			Coord2D a = node->getPosition()->asCoord2D(), b = node->getNextOptimized()->getPosition()->asCoord2D();
			if (LineInRegion( &a, &b, &box ))
				return TRUE;
		}
		return FALSE;
	};
	auto groundZ = [layer]( Real x, Real y ) { return TheTerrainLogic->getLayerHeight( x, y, layer ); };
	ra3BeginSearch( 1.0f, nullptr, false );
	{
		Node s;
		s.x = sx;
		s.y = sy;
		s.g = 0;
		s.parent = -1;
		s.closed = FALSE;
		nodes.push_back( s );
		seen[keyOf( sx, sy )] = 0;
		push( 0, 0 );
	}
	static const Int dx[8] = { 1, 0, -1, 0, 1, -1, -1, 1 }, dy[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };	// CB12A0 / CB12C0
	static const Int adjacent[5] = { 0, 1, 2, 3, 0 };
	while (!heap.empty())
	{
		const Int cur = pop();
		nodes[cur].closed = TRUE;
		const Int cx = nodes[cur].x, cy = nodes[cur].y;
		// 6AE650
		const Real px = (cx + o) * RA3_PF_CELL, py = (cy + o) * RA3_PF_CELL;
		Region2D box;
		box.lo.x = px - c;
		box.lo.y = py - c;
		box.hi.x = px + c;
		box.hi.y = py + c;
		const Bool meIn = me.x > box.lo.x && me.x < box.hi.x && me.y > box.lo.y && me.y < box.hi.y;
		const Bool askerIn = askerPos->x > box.lo.x && askerPos->x < box.hi.x && askerPos->y > box.lo.y && askerPos->y < box.hi.y;
		if (!meIn && !meetsPath( askerPath, box ) && !askerIn && !meetsPath( path2, box ) && !(cx == sx && cy == sy)
			&& ra3GoalFits( obj, 2 * (cx - n / 2) + n, 2 * (cy - n / 2) + n, layer, n, FALSE ))
		{
			Path *path = newInstance( Path );
			for (Int k = cur; nodes[k].parent >= 0; k = nodes[k].parent)
			{
				Coord3D pos;
				pos.x = (nodes[k].x + o) * RA3_PF_CELL;
				pos.y = (nodes[k].y + o) * RA3_PF_CELL;
				pos.z = groundZ( pos.x, pos.y );
				path->prependNode( &pos, layer );
				path->getFirstNode()->setCanOptimize( TRUE );
			}
			path->prependNode( &me, layer );
			// OpenCNC (e4_grid20; IDA round 27 A 4.1: the optimizer in mode 0 when a search's path is built) a unit the 20-unit
			// search serves: Red Alert 3's optimizer (ra3G20Optimize: its line test sees standing friends); GGC_RA3_MOVEAWAY_OPT_OLD=1:
			// Generals' Path::optimize, as before
			if (ra3Grid20On( obj, surfaces ) && layer == LAYER_GROUND
				&& !(GGC_LOGIC_ENV("GGC_RA3_MOVEAWAY_OPT_OLD") && GGC_LOGIC_ENV("GGC_RA3_MOVEAWAY_OPT_OLD")[0] == '1'))
				ra3G20Optimize( obj, path, surfaces );
			else
				path->optimize( obj, surfaces, FALSE );
			if (RA3Push::logs( obj ))
				fprintf( stderr, "[yield] f%u %u %s: way off (r26 B search) to %.1f %.1f (cell %d %d), from %.1f %.1f, %d cells, asked by %u\n",
					TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), px, py, cx, cy, me.x, me.y,
					(Int)nodes.size(), (unsigned)asker->getID() );
			return path;
		}
		if (ra3CapReached())
			return nullptr;
		Bool opened[8] = { FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, FALSE };
		for (Int i = 0; i < 8; ++i)
		{
			if (i >= 4 && !opened[adjacent[i - 4]] && !opened[adjacent[i - 3]])
				continue;
			const Int nx = cx + dx[i], ny = cy + dy[i];
			const Int key = keyOf( nx, ny );
			if (seen.find( key ) != seen.end())
				continue;
			m_ra3FrameCount += RA3_BLOCK_COUNT;
			Node nn;
			nn.x = nx;
			nn.y = ny;
			nn.g = 0;
			nn.parent = cur;
			nn.closed = TRUE;
			const Int idx = (Int)nodes.size();
			nodes.push_back( nn );
			seen[key] = idx;
			if (ra3CellGroundBlocked( this, nx, ny, layer, isCrusher, surfaces, ignoreId, ra3SurfMask( obj ), obj ))	// (M2: 69FCF0's)
				continue;
			RA3CellCtx ctx;
			ctx.clear();
			const Int x0 = nx - n / 2, y0 = ny - n / 2, px0 = cx - n / 2, py0 = cy - n / 2;
			Bool ok = TRUE;
			for (Int j = y0; j < y0 + n && ok; ++j)
				for (Int k = x0; k < x0 + n; ++k)
				{
					if (k >= px0 && k < px0 + n && j >= py0 && j < py0 + n)
						continue;
					if (!ra3CellUnitRule( obj, k, j, layer, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, ctx ))
					{
						ok = FALSE;
						break;
					}
					if (ra3CellGroundBlocked( this, k, j, layer, isCrusher, surfaces, ignoreId, ra3SurfMask( obj ), obj ))	// (M2)
						++ctx.blockedCells;
				}
			if (!ok)
				continue;
			const RA3Cell *rc = useCells ? ra3Cell( nx, ny ) : nullptr;
			const Bool pinched = rc != nullptr ? (rc->flags & RA3_CELL_PINCHED) != 0 : ra3CellPinched( this, nx, ny, layer );
			const Bool edge = rc != nullptr && !ra3PinchWaterOld() && (rc->flags & RA3_CELL_WATER_EDGE) != 0;
			Bool cliff;
			if (rc != nullptr)
				cliff = rc->type == 2;
			else
			{
				PathfindCell *oc = getCell( layer, 2 * nx, 2 * ny );
				cliff = oc != nullptr && oc->getType() == PathfindCell::CELL_CLIFF;
			}
			Int g = nodes[cur].g + (i < 4 ? 10 : 14) + (pinched ? 14 : 0) + ((pinched || edge) ? 10 : 0);
			if (cliff && !pinched
				&& fabs( groundZ( cx * RA3_PF_CELL, cy * RA3_PF_CELL ) - groundZ( nx * RA3_PF_CELL, ny * RA3_PF_CELL ) ) < RA3_PF_CELL)
				g += 98;
			if (ctx.allyPassed || ctx.allyHigherOrEqual)
				g += 50;
			if (ctx.enemyUncrushable)
				g += 100;
			g += 10 * ctx.blockedCells;
			if (rc != nullptr && rc->type == 4 && rc->owner != ignoreId)
				g += 1000;
			nodes[idx].g = g;
			nodes[idx].closed = FALSE;
			push( idx, g );
			opened[i] = TRUE;
		}
	}
	return nullptr;
}

Path *Pathfinder::getMoveAwayFromPath(Object* obj, Object *otherObj,
											Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2, Bool ra3Reject)
{
	GZTag gzTag( GZT_MOVEAWAY );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_AWAY);	// -perfReport (R9.5): reads only
	if (!m_isMapReady)
		return nullptr; // Should always be ok.
	// OpenCNC (P0-5 path cap, rules 4; 6B3C90's gate): over the frame's budget only SagePathfindSettings::get().m_maxExtraMoveAwayFromPathPathsPerFrame a frame
	if (!ra3MoveAwayAllowed())
		return nullptr;
	// OpenCNC (push E, round 26 B 8.1) rules 4 (85's way off): the original's own search (ra3MoveAwaySearch);
	// GGC_RA3_MOVEAWAY_SEARCH_OLD=1: the search below with the original's rejections, as before. Rules 3: below (frozen)
	if (ra3Reject && ra3E1R4(obj) && !ra3MoveAwaySearchOld() && otherObj != nullptr)
		return ra3MoveAwaySearch(obj, otherObj, pathToAvoid, pathToAvoid2);

#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Bool otherCenter;
	Int otherRadius;
	getRadiusAndCenter(otherObj, otherRadius, otherCenter);

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	m_zoneManager.setAllPassable();

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));

	// determine start cell
	ICoord2D startCellNdx;
	Coord3D startPos = *obj->getPosition();
	if (!centerInCell) {
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
	}
	worldToCell(&startPos, &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), obj->getPosition() );
	if (!parentCell)
		return nullptr;

	if (!obj->getAIUpdateInterface()) // shouldn't happen, but can't move it without an ai.
		return nullptr; 

	const PathfindLocoProps locomotorSet = obj->getAIUpdateInterface()->getPathfindLocoProps();

	m_isTunneling = false;
	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	TCheckMovementInfo info;
	info.cell = startCellNdx;
	info.layer = obj->getLayer();
	info.centerInCell = centerInCell;
	info.radius = radius;
	info.considerTransient = false;
	info.acceptableSurfaces = locomotorSet.getValidSurfaces();
	if (!checkForMovement(obj, info) || info.enemyFixed) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	if (!parentCell->allocateInfo(startCellNdx)) {
		return nullptr;
	}
	parentCell->startPathfind(nullptr);

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	Real boxHalfWidth = radius*PATHFIND_CELL_SIZE_F - (PATHFIND_CELL_SIZE_F/4.0f);
	if (centerInCell) boxHalfWidth+=PATHFIND_CELL_SIZE_F/2;
	boxHalfWidth += otherRadius*PATHFIND_CELL_SIZE_F;
	if (otherCenter) boxHalfWidth+=PATHFIND_CELL_SIZE_F/2;
	// OpenCNC (rules 4, M3 item 3): Red Alert 3's box "by both footprints" (6AE650; its size not closed) as both bounding
	// circles and a cell: test11 S2 (E3) put the Conscript that gave way 40 from the Hammer's path
	if (ra3Reject)
		boxHalfWidth = obj->getGeometryInfo().getBoundingCircleRadius() + otherObj->getGeometryInfo().getBoundingCircleRadius()
			+ PATHFIND_CELL_SIZE_F;

	ra3BeginSearch(1.0f, nullptr, false);	// OpenCNC (P0-5 path cap): MOVE AWAY FROM, none at the cap
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Region2D bounds;
		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());
		bounds.lo.x = cellCenter.x-boxHalfWidth;
		bounds.lo.y = cellCenter.y-boxHalfWidth;
		bounds.hi.x = cellCenter.x+boxHalfWidth;
		bounds.hi.y = cellCenter.y+boxHalfWidth;
		PathNode *node;
		Bool overlap = false;

		for( node = pathToAvoid->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized() )	{
			Coord2D start, end;
			start = node->getPosition()->asCoord2D();
			end = node->getNextOptimized()->getPosition()->asCoord2D();
			if (LineInRegion(&start, &end, &bounds)) {
				overlap = true;
				break;
			}
		}

		if (!overlap && pathToAvoid2) {
			for( node = pathToAvoid2->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized() )	{
				Coord2D start, end;
				start = node->getPosition()->asCoord2D();
				end = node->getNextOptimized()->getPosition()->asCoord2D();
				if (LineInRegion(&start, &end, &bounds)) {
					overlap = true;
					break;
				}
			}
		}
		if (!overlap) {
			if (startCellNdx.x == parentCell->getXIndex() && startCellNdx.y == parentCell->getYIndex()) {
				// we didn't move. Always move at least 1 cell. jba.
				overlap = true;
			}
		}
		// OpenCNC (rules 4, M3 item 3: 6AE650's rejections) not over either asker's centre
		if (!overlap && ra3Reject) {
			const Object *askers[2] = { otherObj, otherObj2 };
			for (Int k = 0; k < 2 && !overlap; ++k) {
				if (askers[k] == nullptr)
					continue;
				const Coord3D *c = askers[k]->getPosition();
				if (c->x >= bounds.lo.x && c->x <= bounds.hi.x && c->y >= bounds.lo.y && c->y <= bounds.hi.y)
					overlap = true;
			}
		}
		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		if (!overlap && checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(),
				parentCell->getLayer(), radius, centerInCell)) {
			// success - found a path to the goal
			if (false && TheGlobalData->m_debugAI)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *newPath = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding) {
				parentCell->releaseInfo();
				cleanOpenAndClosedLists();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return newPath;
		}
		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		if (ra3CapReached())	// OpenCNC (P0-5 path cap, rules 4): none at the cap (5FF8A0)
			break;

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		examineNeighboringCells(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);

	}

#if defined(RTS_DEBUG)
	debugShowSearch(true);
#endif

	DEBUG_LOG(("%d getMoveAwayFromPath pathfind failed --", TheGameLogic->getFrame()));
	DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));

	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
	}
	return nullptr;
}


/** Patch to the exiting path from the current position, either because we became blocked,
  or because we had to move off the path to avoid other units. */
Path *Pathfinder::patchPath( const Object *obj, const PathfindLocoProps& locomotorSet,
		Path *originalPath, Bool blocked )
{
	GZTag gzTag( GZT_PATCH );	// (GZ5 gzreads)
	gzNoted( "patchPath" );	// (GZ2)
	PerfStats::PathScope perfScope(PerfStats::PP_PATCH);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("Pathfinder::patchPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	if (originalPath==nullptr) return nullptr;
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	m_zoneManager.setAllPassable();

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));

	enum {CELL_LIMIT = 2000}; // max cells to examine.
	Int cellCount = 0;

	Coord3D currentPosition = *obj->getPosition();

	// determine start cell
	ICoord2D startCellNdx;
	Coord3D startPos = *obj->getPosition();
	if (!centerInCell) {
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
	}
	worldToCell(&startPos, &startCellNdx);
	//worldToCell(obj->getPosition(), &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &currentPosition);
	if (parentCell == nullptr)
		return nullptr;
	if (!obj->getAIUpdateInterface()) {
		return nullptr; // shouldn't happen, but can't move it without an ai.
	}

	m_isTunneling = false;

	if (!parentCell->allocateInfo(startCellNdx)) {
		return nullptr;
	}
	parentCell->startPathfind( nullptr);

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

#if defined(RTS_DEBUG)
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	if (TheGlobalData->m_debugAI)
	{
		RGBColor color;
		color.setFromInt(0);
		addIcon(nullptr, 0,0,color);
	}
#endif

	PathNode *startNode;
	Coord3D goalPos = *originalPath->getLastNode()->getPosition();
	Real goalDeltaSqr = sqr(goalPos.x-currentPosition.x) + sqr(goalPos.y - currentPosition.y);
	for( startNode = originalPath->getLastNode(); startNode != originalPath->getFirstNode(); startNode = startNode->getPrevious() )	{
		ICoord2D cellCoord;
		worldToCell(startNode->getPosition(), &cellCoord);
		TCheckMovementInfo info;
		info.cell = cellCoord;
		info.layer = startNode->getLayer();
		info.centerInCell = centerInCell;
		info.radius = radius;
		info.considerTransient = blocked;
		info.acceptableSurfaces = locomotorSet.getValidSurfaces();
#if defined(RTS_DEBUG)
		if (TheGlobalData->m_debugAI) {
			RGBColor color;
			color.setFromInt(0);
			color.green = 1;
			addIcon(startNode->getPosition(), PATHFIND_CELL_SIZE_F*0.5f, 100, color);
		}
#endif
		Int dx = cellCoord.x-startCellNdx.x;
		Int dy = cellCoord.y-startCellNdx.y;
		if (dx<-2 || dx>2) info.considerTransient = false;
		if (dy<-2 || dy>2) info.considerTransient = false;
		if (!checkForMovement(obj, info)) {
			break;
		}
		if (info.allyFixedCount || info.enemyFixed) {
			break;	// Don't patch through cells that are occupied.
		}
		Real curSqr = sqr(startNode->getPosition()->x-currentPosition.x) + sqr(startNode->getPosition()->y - currentPosition.y);
		if (curSqr < goalDeltaSqr) {
			goalPos = *startNode->getPosition();
			goalDeltaSqr = curSqr;
		}

	}
	if (startNode == originalPath->getLastNode()) {
#if RETAIL_COMPATIBLE_PATHFINDING
		if (!s_useFixedPathfinding) {
			cleanOpenAndClosedLists();
		}
		else
#endif
		{
			parentCell->releaseInfo();
		}
		return nullptr; // no open nodes.
	}
	PathfindCell *candidateGoal;
	candidateGoal = getCell(LAYER_GROUND, &goalPos); // just using for cost estimates.
	ICoord2D goalCellNdx;
	worldToCell(&goalPos, &goalCellNdx);
	if (!candidateGoal->allocateInfo(goalCellNdx)) {
#if RETAIL_COMPATIBLE_PATHFINDING
		if (s_useFixedPathfinding)
#endif
		{
			parentCell->releaseInfo();
		}
		return nullptr;
	}

	ra3BeginSearch(1.0f, nullptr, false);	// OpenCNC (P0-5 path cap): PATCH, none at the cap
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());
		PathNode *matchNode;
		Bool found = false;
		for( matchNode = originalPath->getLastNode(); matchNode != startNode; matchNode = matchNode->getPrevious() )	{
			if (cellCenter.x == matchNode->getPosition()->x && cellCenter.y == matchNode->getPosition()->y)	{
				found = true;
				break;
			}
		}
		if (found ) {
			// success - found a path to the goal
			if ( TheGlobalData->m_debugAI)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *path = newInstance(Path);
			PathNode *node;
			for( node = originalPath->getLastNode(); node != matchNode; node = node->getPrevious() )	{
				path->prependNode(node->getPosition(), node->getLayer());
			}
			prependCells(path, obj->getPosition(), parentCell, centerInCell);

			// cleanup the path by checking line of sight
			path->optimize(obj, locomotorSet.getValidSurfaces(), blocked);
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding) {
				parentCell->releaseInfo();
				cleanOpenAndClosedLists();
				candidateGoal->releaseInfo();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				candidateGoal->releaseInfo();
			}

			return path;
		}
		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		if (ra3CapReached())	// OpenCNC (P0-5 path cap, rules 4): none at the cap (5FF8A0)
			break;
		if (cellCount < CELL_LIMIT) {
			// Check to see if we can change layers in this cell.
			checkChangeLayers(parentCell);
			cellCount += examineNeighboringCells(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);
		}
	}

	DEBUG_LOG(("%d patchPath Pathfind failed --", TheGameLogic->getFrame()));
	DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI) {
		debugShowSearch(true);
	}
#endif
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		if (!candidateGoal->getOpen() && !candidateGoal->getClosed())
		{
			// Not on one of the lists 
			candidateGoal->releaseInfo();
		}
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		candidateGoal->releaseInfo();
	}
	return nullptr;
}


/** Find a short, valid path to a location that obj can attack victim from.  */
// OpenCNC (new pathfinding, Red Alert 3 survey 2026-11-01): the attack path of a unit the navmesh serves (on the ground
// layer, its victim too, not blocked and stuck): the navmesh's path toward the victim, cut at its first point (every half
// cell along it) from which the unit may attack: in range, its view not blocked by an obstacle, a spot it may stop on
// (the three tests the grid's search makes cell by cell, up to 2500 cells and more). No such point: when the victim
// cannot be reached, the navmesh's path as near as it goes (the caller moves the unit closer and tries again, as with
// the grid's closest cell); else null, and the grid searches (the victim crowded round, or seen from nowhere on the
// way). GGC_NAVMESH_ATTACK_OLD=1: always null (the grid, as before)
Path *Pathfinder::findNavMeshAttackPath(const Object *obj, const Coord3D *from, const Object *victim,
	const Coord3D *victimPos, const Weapon *weapon, Int radius, Bool centerInCell)
{
	const Bool s_old = GGC_LOGIC_ENV("GGC_NAVMESH_ATTACK_OLD") && GGC_LOGIC_ENV("GGC_NAVMESH_ATTACK_OLD")[0] == '1';
	if (s_old || obj == nullptr || weapon == nullptr || victimPos == nullptr || TheNavMesh == nullptr
		|| !OpenCNCRules::pathPart(OpenCNCRules::PATH_NAVQUERY))
		return nullptr;
	if (NavMeshSystem::kindOf(obj) < 0 || obj->getLayer() != LAYER_GROUND
		|| (victim != nullptr && victim->getLayer() != LAYER_GROUND))
		return nullptr;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr || ai->isBlockedAndStuck())
		return nullptr;
	const Coord3D goal = victim != nullptr ? *victim->getPosition() : *victimPos;
	Bool toNearest = FALSE;
	Path *full = TheNavMesh->findPath(obj, from, &goal, &toNearest);
	if (full == nullptr || full->getFirstNode() == nullptr)
	{
		if (full != nullptr)
			deleteInstance(full);
		return nullptr;
	}
	const Bool checkLOS = victim == nullptr || !victim->isSignificantlyAboveTerrain();
	const Real step = PATHFIND_CELL_SIZE_F * 0.5f;
	Path *path = newInstance(Path);
	Coord3D prev = *full->getFirstNode()->getPosition();
	path->appendNode(&prev, LAYER_GROUND);
	Bool found = FALSE;
	for (PathNode *next = full->getFirstNode()->getNext(); next != nullptr && !found; next = next->getNext())
	{
		const Coord3D to = *next->getPosition();
		const Real dx = to.x - prev.x, dy = to.y - prev.y;
		const Real len = (Real)sqrt(dx * dx + dy * dy);
		Int steps = (Int)ceil(len / step);
		if (steps < 1)
			steps = 1;
		for (Int i = 1; i <= steps; ++i)
		{
			Coord3D p;
			p.x = prev.x + dx * (Real)i / (Real)steps;
			p.y = prev.y + dy * (Real)i / (Real)steps;
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			const Real sx = p.x - from->x, sy = p.y - from->y;
			if (sx * sx + sy * sy < sqr(PATHFIND_CELL_SIZE_F * 0.5f))
				continue;	// (where it stands was tested by the caller)
			if (!weapon->isGoalPosWithinAttackRange(obj, &p, victim, victimPos))
				continue;
			ICoord2D cell;
			worldToCell(&p, &cell);
			if (!checkDestination(obj, cell.x, cell.y, LAYER_GROUND, radius, centerInCell))
				continue;
			if (checkLOS && isAttackViewBlockedByObstacle(obj, p, victim, *victimPos))
				continue;
			path->appendNode(&p, LAYER_GROUND);
			found = TRUE;
			break;
		}
		if (!found)
		{
			prev = to;
			path->appendNode(&prev, LAYER_GROUND);
		}
	}
	if (found)
	{
		deleteInstance(full);
		NavMeshSystem::linkOptimized(path);
		path->markOptimized();
		TheNavMesh->noteAttack(0);
		return path;
	}
	deleteInstance(path);
	if (toNearest)
	{
		full->markOptimized();
		TheNavMesh->noteAttack(1);
		return full;
	}
	deleteInstance(full);
	TheNavMesh->noteAttack(2);
	return nullptr;
}

Path *Pathfinder::findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )
{
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): no hierarchical search (all blocks passable). Under rules 4
	// only Generals' attack machine asks it (85 moves to the goal, RA3FsmTable.cpp): GGC_RA3_ATTACK_OLD, the forced subsets
	GZTag gzTag( ra3NoGeneralsZones() ? GZT_ZONEFREE : GZT_FINDATTACK );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_ATTACK);	// -perfReport (R9.5): reads only
	if (!m_isMapReady)
		return nullptr; // Should always be ok.

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	Int radius;
	Bool centerInCell;
	getRadiusAndCenter(obj, radius, centerInCell);

	// Quick check:  See if moving couple of cells towards the victim will work.
	{
		Coord3D curPos = *obj->getPosition();
		Coord3D goalPos = victim?*victim->getPosition():*victimPos;
		Coord3D delta;
		delta.set(goalPos.x-curPos.x, goalPos.y-curPos.y, 0);
		delta.normalize();
		delta.x *= PATHFIND_CELL_SIZE_F;
		delta.y *= PATHFIND_CELL_SIZE_F;
		Int i;
		for (i=1; i<10; i++) {
			Coord3D testPos = curPos;
			testPos.x += delta.x*i*0.5f;
			testPos.y += delta.y*i*0.5f;

			ICoord2D cellNdx;
			worldToCell(&testPos, &cellNdx);
			PathfindCell *aCell = getCell(obj->getLayer(), cellNdx.x, cellNdx.y);
			if (!aCell)
				break;

			if (!validMovementPosition(isCrusher, locomotorSet.getValidSurfaces(), aCell))
				break;

			if (!checkDestination(obj, cellNdx.x, cellNdx.y, obj->getLayer(), radius, centerInCell))
				break;

			if (!weapon->isGoalPosWithinAttackRange(obj, &testPos, victim, victimPos))
				continue;

			if (isAttackViewBlockedByObstacle(obj, testPos, victim, *victimPos))
				continue;

			// return path.
			Path *path = newInstance(Path);
			path->prependNode( &testPos, obj->getLayer() );
			path->prependNode( &curPos, obj->getLayer() );
			path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
			if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) {
				setDebugPath(path);
			}
			return path;
		}
	}

	// OpenCNC (new pathfinding, Red Alert 3 survey 2026-11-01): a unit the navmesh serves goes along the navmesh's path
	// and stops at its first point to attack from (see findNavMeshAttackPath); none such and the victim reachable: the
	// grid's search below, as before
	{
		Path *navPath = findNavMeshAttackPath(obj, from, victim, victimPos, weapon, radius, centerInCell);
		if (navPath != nullptr)
			return navPath;
	}
	const Int ATTACK_CELL_LIMIT = 2500; // this is a rather expensive operation, so limit the search.

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	m_zoneManager.clearPassableFlags();
	Path *hPat = ra3NoGeneralsZones() ? nullptr : findClosestHierarchicalPath(isHuman, locomotorSet, from, victimPos, isCrusher);	// (P-B PF-09)
	if (hPat) {
		deleteInstance(hPat);
	}	else {
		m_zoneManager.setAllPassable();
	}

	Int cellCount = 0;

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));

	Int attackDistance = weapon->getAttackDistance(obj, victim, victimPos);
	attackDistance += 3*PATHFIND_CELL_SIZE;

		// determine start cell
	ICoord2D startCellNdx;
	Coord3D objPos = *obj->getPosition();
	// since worldtocell truncates, add.
	if (centerInCell) {
		objPos.x += PATHFIND_CELL_SIZE_F/2.0f;
		objPos.y += PATHFIND_CELL_SIZE_F/2.0f;
	}

	if (!obj->getAIUpdateInterface()) // shouldn't happen, but can't move without an ai.
		return nullptr;

	worldToCell(&objPos, &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &objPos );
	if (!parentCell)
		return nullptr;

	if (!parentCell->allocateInfo(startCellNdx))
		return nullptr;

	const PathfindCell *startCell = parentCell;
	parentCell->startPathfind(nullptr);

	// determine start cell
	ICoord2D victimCellNdx;
	worldToCell(victim ? victim->getPosition() : victimPos, &victimCellNdx);

	// determine goal cell
	PathfindCell *goalCell = getCell( LAYER_GROUND, victimCellNdx.x, victimCellNdx.y );
	if (!goalCell)
		return nullptr;

 	if (!goalCell->allocateInfo(victimCellNdx)) {
		return nullptr;
	}

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	PathfindCell *closestCell = nullptr;
	Real closestDistanceSqr = FLT_MAX;
	Bool checkLOS = false;
	if (!victim) {
		checkLOS = true;
	}
	if (victim && !victim->isSignificantlyAboveTerrain()) {
		checkLOS = true;
	}

	// OpenCNC (P0-5 path cap, rules 4): Red Alert 3's ATTACK search (C189D0), its cap times AI+396's rule (7EE790)
	{
		const Real ra3MinRange = (weapon != nullptr && weapon->getTemplate() != nullptr) ? weapon->getTemplate()->getMinimumAttackRange() - 5.0f : 0.0f;
		ra3BeginSearch(ra3MinRange > 50.0f ? ra3MinRange * 0.02f : 1.0f, parentCell, false);
	}
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());

		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		if (weapon->isGoalPosWithinAttackRange(obj, &cellCenter, victim, victimPos) &&
			checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(),
				parentCell->getLayer(), radius, centerInCell)) {
			// check line of sight.
			Bool viewBlocked = false;
			if (checkLOS)
			{
				viewBlocked = isAttackViewBlockedByObstacle(obj, cellCenter, victim, *victimPos);
			}
			if (startCell == parentCell) {
				// We never want to accept our starting cell.
				// If we could attack from there, we wouldn't be calling
				// FindAttackPath.  Usually happens cause the cell is valid for attack, but
				// a point near the cell center isn't, and that happens to be where the
				// attacker is standing, and it's too close to move to.
				viewBlocked = true;
			} else {
				// If through some unfortunate rounding, we end up moving near ourselves,
				// don't want it.
				Coord3D cellPos;
				adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellPos, parentCell->getLayer());
				Real dx = (cellPos.x - objPos.x);
				Real dy = (cellPos.y - objPos.y);
				if (sqr(dx) + sqr(dy) < sqr(PATHFIND_CELL_SIZE_F*0.5f)) {
					viewBlocked = true;
				}
			}
			if (!viewBlocked)
			{
				// success - found a path to the goal
				Bool show = TheGlobalData->m_debugAI;
	#ifdef INTENSE_DEBUG
				Int count = 0;
				PathfindCell *cur;
				for (cur = m_closedList.getHead(); cur; cur=cur->getNextOpen()) {
					count++;
				}
				if (count>1000) {
					show = true;
					DEBUG_LOG(("FAP cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
	#ifdef STATE_MACHINE_DEBUG
					if( obj->getAIUpdateInterface() )
					{
						DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
					}
	#endif
					TheScriptEngine->AppendDebugMessage("Big Attack path", false);
				}
	#endif
				if (show)
					debugShowSearch(true);

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
				// put parent cell onto closed list - its evaluation is finished
				parentCell->putOnClosedList( m_closedList );

				if (obj->isKindOf(KINDOF_VEHICLE)) {
					// Strip backwards.
					PathfindCell *lastBlocked = nullptr;
					PathfindCell *cur = parentCell;
					Bool useLargeRadius = false;
					Int cellLimit = 12; // Magic number, yes I know - jba.   It is about 4 * size of an average vehicle width (3 cells) [8/15/2003]
					while (cur) {
						cellLimit--;
						if (cellLimit<0) {
							break;
						}
						TCheckMovementInfo info;
						info.cell.x = cur->getXIndex();
						info.cell.y = cur->getYIndex();
						info.layer = cur->getLayer();
						if (useLargeRadius) {
							info.centerInCell = centerInCell;
							info.radius = radius;
						} else {
							info.centerInCell = true;
							info.radius = 0;
						}
						info.considerTransient = false;
						info.acceptableSurfaces = locomotorSet.getValidSurfaces();
						PathfindCell	*cell = getCell(info.layer,info.cell.x,info.cell.y);
						Bool unitIdle = false;
						if (cell) {
							ObjectID posUnit = cell->getPosUnit();
							Object *unit = TheGameLogic->findObjectByID(posUnit);
							if (unit && unit->getAI() && unit->getAI()->isIdle()) {
								unitIdle = true;
							}
						}
						Bool checkMovement = checkForMovement(obj, info);
						Bool blockedByEnemy = info.enemyFixed;
						Bool blockedByAllies = info.allyFixedCount || info.allyGoal;
						if (unitIdle) {
							// If the unit present is idle, it doesn't block allies. [8/18/2003]
							blockedByAllies = false;
						}


						if (!checkMovement || blockedByEnemy || blockedByAllies) {
							lastBlocked = cur;
							useLargeRadius = true;
						} else {
							useLargeRadius = false;
						}
						cur = cur->getParentCell();
					}
					if (lastBlocked) {
						parentCell = lastBlocked;
						if (lastBlocked->getParentCell()) {
							parentCell = lastBlocked->getParentCell();
						}
					}
				}
#endif
				// construct and return path
				Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
#if RETAIL_COMPATIBLE_PATHFINDING
				if (!s_useFixedPathfinding) {
#if RTS_GENERALS
					parentCell->releaseInfo();
#endif

					if (goalCell->hasInfo() && !goalCell->getClosed() && !goalCell->getOpen()) {
						goalCell->releaseInfo();
					}
					cleanOpenAndClosedLists();
				}
				else
#endif
				{
					cleanOpenAndClosedLists();
					parentCell->releaseInfo();
					goalCell->releaseInfo();
				}
				return path;
			}
		}
		if (checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), radius, centerInCell)) {
			if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell )) {
				Real dx = IABS(victimCellNdx.x-parentCell->getXIndex());
				Real dy = IABS(victimCellNdx.y-parentCell->getYIndex());
				Real distSqr = dx*dx+dy*dy;
				if (distSqr < closestDistanceSqr) {
					closestCell = parentCell;
					closestDistanceSqr = distSqr;
				}
			}
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		// OpenCNC (P0-5 path cap, rules 4): at the cap the closest cell's path (6B24E0; Generals' closest cell as the stand-in
		// for its best), partial; Generals' ATTACK_CELL_LIMIT then not used
		if (ra3CapReached()) {
			m_ra3LastPartial = closestCell != nullptr;
			break;
		}
		if (cellCount < ATTACK_CELL_LIMIT || m_ra3CapOn) {
				// Check to see if we can change layers in this cell.
			checkChangeLayers(parentCell);
			cellCount += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell,
				radius, startCellNdx, obj, attackDistance);
		}

	}

#ifdef INTENSE_DEBUG
	DEBUG_LOG(("obj %s %x", obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
	if( obj->getAIUpdateInterface() )
	{
		DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
	}
#endif
	debugShowSearch(true);
	TheScriptEngine->AppendDebugMessage("Overflowed attack path", false);
#endif
#if 0
	if (closestCell) {
		// construct and return path
		Path *path = buildActualPath( obj, locomotorSet, obj->getPosition(), closestCell, centerInCell, false);
		cleanOpenAndClosedLists();
		return path;
	}
#if defined(RTS_DEBUG)
	DEBUG_LOG(("%d (%d cells) Attack Pathfind failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), cellCount, from->x, from->y, victim->getPosition()->x, victim->getPosition()->y));
	DEBUG_LOG(("Unit '%s', attacking '%s' time %f", obj->getTemplate()->getName().str(),  victim->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#endif
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		if (goalCell->hasInfo() && !goalCell->getClosed() && !goalCell->getOpen()) {
			goalCell->releaseInfo();
		}
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}

/** Find a short, valid path to a location that is safe from the repulsors.  */
Path *Pathfinder::findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius)
{
	GZTag gzTag( GZT_FINDSAFE );	// (GZ5 gzreads)
	gzNoted( "findSafePath" );	// (GZ2)
	PerfStats::PathScope perfScope(PerfStats::PP_SAFE);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("Pathfinder::findSafePath()"));
	if (m_isMapReady == false) return nullptr; // Should always be ok.
#if defined(RTS_DEBUG)
//	Int startTimeMS = ::GetTickCount();
#endif

	const Int MAX_CELLS = MAX_SAFE_PATH_CELL_COUNT; // this is a rather expensive operation, so limit the search.

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Real repulsorDistSqr = repulsorRadius*repulsorRadius;
	Int cellCount = 0;
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	m_zoneManager.setAllPassable();
	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(obj->getPosition(), &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), obj->getPosition() );
	if (parentCell == nullptr)
		return nullptr;
	if (!obj->getAIUpdateInterface()) {
		return nullptr; // shouldn't happen, but can't move it without an ai.
	}
	if (!parentCell->allocateInfo(startCellNdx)) {
		return nullptr;
	}
	parentCell->startPathfind( nullptr);

	// initialize "open" list to contain start cell
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		m_openList.reset(parentCell);
	}
	else
#endif
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	Real farthestDistanceSqr = 0;

	ra3BeginSearch(1.0f, nullptr, false);	// OpenCNC (P0-5 path cap): SAFE, none at the cap
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), centerInCell, cellCenter, parentCell->getLayer());

		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		Real dx = cellCenter.x-repulsorPos1->x;
		Real dy = cellCenter.y-repulsorPos1->y;
		Bool ok = false;
		Real distSqr = dx*dx+dy*dy;
		dx = cellCenter.x-repulsorPos2->x;
		dy = cellCenter.y-repulsorPos2->y;
		Real distSqr2 = dx*dx+dy*dy;
		if (distSqr2<distSqr) {
			distSqr = distSqr2;
		}
		if (distSqr>repulsorDistSqr) {
			ok = true;
		}
		if (m_openList.empty() && cellCount>0) {
			ok = true; // exhausted the search space, just take the last cell.
		}
		if (distSqr > farthestDistanceSqr) {
			farthestDistanceSqr = distSqr;
			if (cellCount > MAX_CELLS) {
#ifdef INTENSE_DEBUG
				DEBUG_LOG(("Took intermediate path, dist %f, goal dist %f", sqrt(farthestDistanceSqr), repulsorRadius));
#endif
				ok = true; // Already a big search, just take this one.
			}
		}
		if ( ok &&
			checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(),
				parentCell->getLayer(), radius, centerInCell)) {
			// success - found a path to the goal
			Bool show = TheGlobalData->m_debugAI;
#ifdef INTENSE_DEBUG
			Int count = 0;
			PathfindCell *cur;
			for (cur = m_closedList.getHead(); cur; cur=cur->getNextOpen()) {
				count++;
			}
			if (count>2000) {
				show = true;
				DEBUG_LOG(("cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big Safe path", false);
			}
#endif
			if (show)
				debugShowSearch(true);
#if defined(RTS_DEBUG)
			//DEBUG_LOG(("Attack path took %d cells, %f sec", cellCount, (::GetTickCount()-startTimeMS)/1000.0f));
#endif
			// construct and return path
			Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
#if RETAIL_COMPATIBLE_PATHFINDING
			if (!s_useFixedPathfinding) {
				parentCell->releaseInfo();
				cleanOpenAndClosedLists();
			}
			else
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return path;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		if (ra3CapReached())	// OpenCNC (P0-5 path cap, rules 4): none at the cap (5FF8A0)
			break;

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		cellCount += examineNeighboringCells(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);

	}

#ifdef INTENSE_DEBUG
	DEBUG_LOG(("obj %s %x count %d", obj->getTemplate()->getName().str(), obj, cellCount));
#ifdef STATE_MACHINE_DEBUG
	if( obj->getAIUpdateInterface() )
	{
		DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
	}
#endif
	TheScriptEngine->AppendDebugMessage("Overflowed Safe path", false);
#endif
#if 0
#if defined(RTS_DEBUG)
	DEBUG_LOG(("%d (%d cells) Attack Pathfind failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), cellCount, from->x, from->y, victim->getPosition()->x, victim->getPosition()->y));
	DEBUG_LOG(("Unit '%s', attacking '%s' time %f", obj->getTemplate()->getName().str(),  victim->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#endif
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
#if RETAIL_COMPATIBLE_PATHFINDING
	if (!s_useFixedPathfinding) {
		cleanOpenAndClosedLists();
	}
	else
#endif
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
	}
	return nullptr;
}

//-----------------------------------------------------------------------------
void Pathfinder::crc( Xfer *xfer )
{
	CRCDEBUG_LOG(("Pathfinder::crc() on frame %d", TheGameLogic->getFrame()));
	CRCDEBUG_LOG(("beginning CRC: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferUser( &m_extent, sizeof(IRegion2D) );
	CRCDEBUG_LOG(("m_extent: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferBool( &m_isMapReady );
	CRCDEBUG_LOG(("m_isMapReady: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferBool( &m_isTunneling );
	CRCDEBUG_LOG(("m_isTunneling: %8.8X", ((XferCRC *)xfer)->getCRC()));

	Int obsolete1 = 0;
	xfer->xferInt( &obsolete1 );

	xfer->xferUser(&m_ignoreObstacleID, sizeof(ObjectID));
	CRCDEBUG_LOG(("m_ignoreObstacleID: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferUser(m_queuedPathfindRequests, sizeof(ObjectID)*PATHFIND_QUEUE_LEN);
	CRCDEBUG_LOG(("m_queuedPathfindRequests: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferInt(&m_queuePRHead);
	CRCDEBUG_LOG(("m_queuePRHead: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferInt(&m_queuePRTail);
	CRCDEBUG_LOG(("m_queuePRTail: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferInt(&m_numWallPieces);
	CRCDEBUG_LOG(("m_numWallPieces: %8.8X", ((XferCRC *)xfer)->getCRC()));

#if RETAIL_COMPATIBLE_CRC
	// TheSuperHackers @fix The original code effectively accessed m_numWallPieces 128 times,
	// because it used &m_wallPieces[MAX_WALL_PIECES] which is out-of-bounds and points to m_numWallPieces.
	static_assert(sizeof(Int) == sizeof(ObjectID), "Type sizes must be equal for correct xfer");

	for (Int i = 0; i < MAX_WALL_PIECES; ++i)
	{
		xfer->xferInt(&m_numWallPieces);
	}
#else
	xfer->xferUser(m_wallPieces, sizeof(m_wallPieces));
#endif

	CRCDEBUG_LOG(("m_wallPieces: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferReal(&m_wallHeight);
	CRCDEBUG_LOG(("m_wallHeight: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferInt(&m_cumulativeCellsAllocated);
	CRCDEBUG_LOG(("m_cumulativeCellsAllocated: %8.8X", ((XferCRC *)xfer)->getCRC()));

}

//-----------------------------------------------------------------------------
void Pathfinder::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

}

//-----------------------------------------------------------------------------
void Pathfinder::loadPostProcess()
{

}

//-------------------------------------------------------------------------------------------------
// OpenCNC (push E rewrite 3, "e4_grid20"; IDA round 27 A section 8 1-4, B 8.2; rules 4 only: ra3E1R4 and a unit on the
// ground): Red Alert 3's NORMAL search (6AA960 / 69FA40 / 69C2E0 / 69BBF0 / 68A9C0 / 687F80 / 693C20 / 68A960), its line
// test (6A9DE0 -> 6A7400 -> 68B140 -> 6A33E0 / 6A01E0: Bresenham, the whole box) and its optimizer in mode 0 (6ADDD0 (..,
// 4, 0)) on its own 20-unit cells (m_ra3Cells: r26 A section 8's layer). findPath in the cost mode (m_ra3AllyCostMode)
// runs it instead of internalFindPath; AIUpdate::computePath, its line query refused, runs that search (no navmesh).
// Switches (=1): GGC_RA3_GRID20_OLD (none of this: E on our 10-unit cells, as e3_head), GGC_RA3_BOXCOUNT_OLD (the box's
// terrain counted on its cells not under the parent's box only: r25 A's reading), GGC_RA3_LINEWALK_OLD (the optimizer's
// line test: E's ra3LineQuery on our cells), GGC_RA3_CLASSIFY20_OLD (classifyMap: Generals' cliff expansion, as before);
// e4_r28: GGC_RA3_CORRIDOR_OLD (693C20's corridor term on the hierarchical route: ra3G20Route), GGC_RA3_WATERDEPTH_OLD
// (6891F0's water depths from AIData: ra3BuildCells), GGC_RA3_LINE_MOVING_OLD (r28 B 8.8: ra3LineMovingFor).
// STAND-INs (labelled where they are): the partial path's best cell (the least h; r25 A 25.1.3 (7)'s recordBest not
// re-read); the road bit 0x200000 (not mapped: no road); the route's regions (ra3G20Route: one per block's standable
// cells, all joined); the moving-unit filter is E's (ra3CellUnitRule: 2 s at the unit's top speed from my position); the
// goal's last node is the goal point asked for (8.1 makes it the cell's point). The cap's scale AI+396 = 1.0 (500 cells:
// r27 A 1 (6), E1, 7B71A0 its only writer).
//-------------------------------------------------------------------------------------------------
Bool Pathfinder::ra3Grid20Old() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_GRID20_OLD") ); }
static Bool ra3BoxCountOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_BOXCOUNT_OLD") ); }
static Bool ra3LineWalkOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_LINEWALK_OLD") ); }
// (e5_r29; IDA round 29 A 29.1.1-29.1.4, E1; the coordinator's decision A of 11-13) four switches OFF BY DEFAULT, read through
// GGC_LOGIC_ENV: unset (or anything but "0") the way before (HEAD 750f87054's, E4's), "=0" the E1 way. Built as round 29 A
// reads the original (E1), kept off: on alone or in part they go wrong with our stand-ins (the regions, ZONE: 698CE0's
// classes and the two level tables not done; the open edge cells, below): the route search alone -> hiercap's Hammer turns
// on the spot (its route loops round a gap the 2 x 2 box cannot pass, the net never set off); the best cell without the
// seeds -> aiemergency 23 (the MCV's best cell goes back on a looping route); all four -> selfabilities 53, spy 59,
// test16_9 g1 31 / 37 and ai6v6's ring 1 holding up to 206 units. To be turned on with the regions as the original's
// and test19 H1's live trace (t29).
// GGC_RA3_ROUTE_RESUME_OLD: unset / 1 the route search as E4 made it (ra3G20Route: cut at 500, its lists kept by unit and
// resumed from the first start by a seeded extend, asked for through the queue; no ring 1); =0 the original's
// (ra3G20RouteR29, ring 1). GGC_RA3_G20_BEST_ROUTE_OLD: unset / 1 the NORMAL search's best cell as E4 made it (the furthest
// along the route, then the least h; without one the least h; the start never); =0 6AEA20's. GGC_RA3_G20_SEED_OLD (r29 A
// 29.1.4, E1: 6A61A0): unset / 1 an extend's 20-unit NORMAL search from the unit; =0 seeded with its old path.
// GGC_RA3_G20_COMPLETE_OLD (r29 A 29.1.3, E1: 6B26E0 / 6988B0): see the .h; =0 6B26E0's own rule (its reading of an odd
// footprint, 68D0F0 with 0 against the path's 0.5, to be checked: DEFERRED, round 31)
// (the four-switch package B, the coordinator 11-16: "四开关转默认新") the four are ON BY DEFAULT in a rules-4 game: unset the
// E1 way there (and the way before outside rules 4: r4g2, rules 2 with the physics forced); =1 (anything but "0") the way
// before; =0 the E1 way anywhere, as before. GGC_RA3_PARTIAL_ARRIVE_OLD turns with them (r31 T6-4: AIStates.cpp,
// RA3FsmTable.cpp)
Bool Pathfinder::ra3FourDefaultOld( const char *v ) { return v != nullptr ? v[0] != '0' : !ra3Rules4Game(); }
static Bool ra3DefaultOldEnv( const char *v ) { return Pathfinder::ra3FourDefaultOld( v ); }
Bool Pathfinder::ra3SeedCursorOn() { return ra3Rules4Game() && !ra3DefaultOldEnv( GGC_LOGIC_ENV("GGC_RA3_G20_SEED_OLD") ); }
Bool Pathfinder::ra3Ring2CursorOn() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_RING2_CURSOR_OLD") ); }
// (P-D PF-04; goal20.c 6AD3A0) the curve in the path: GGC_RA3_RING2_CURVE_OLD=1, the curve the mover's own, as before
Bool Pathfinder::ra3Ring2CurveOn() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_RING2_CURVE_OLD") ); }
// (the edge-loop package, B3 widened, the coordinator 11-16; IDA round 33 R33-01 / R33-05, E2) 6AB980's edge loop, three rules
// each with its own switch (below, in ra3G20RouteR29), rules 4 only, =1: as before: a node in a list is no edge cell
// (GGC_RA3_EDGE_OPEN_OLD); the expanded node's own cell ends that whole edge (GGC_RA3_EDGE_STOP_OLD); the start's expansion
// leaves an edge cell in a list open (GGC_RA3_EDGE_STARTLIST_OLD)
static Bool ra3EdgeOpenOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_EDGE_OPEN_OLD") ); }
static Bool ra3EdgeStopOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_EDGE_STOP_OLD") ); }
static Bool ra3EdgeStartListOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_EDGE_STARTLIST_OLD") ); }
// (B4 item 1, the coordinator 11-17; IDA round 33 R33-07, r33_static_zone_p2.md 3.4 / 4 / 10-1, E2: 68A370 / 68DE70 compare
// the node's f (+0xA) as it is now; 6AA8E0 pushes a start not in a list with the f it has (0: 6969D0 cleared it) and writes
// f = h after it, on a node in a list too, the heap not fixed; E3 (section 11): the F2 start pushed with f 0 and popped with
// 438; T6 f9306's root (60,114) pushed by 6A61A0 with f 534, made 424 in place, (60,105) f 498 popped first) the 20-unit
// searches' heaps (ra3Grid20Search's, the route search R29's) compare the node's f as it is now; a start in a list gets f = h
// in place, not pushed again; a new start is pushed with f 0, then f = h. Rules 4 only; GGC_RA3_HEAP_LIVE_F_OLD=1: the entries
// keep the f they were pushed with, a start in a list pushed again with its f, a new one with f = h, as before. The NORMAL
// expansion (6AA960) never changes an f in a list (a node in a list is passed over), so only the start's can change. Types 6
// (6A64E0: no +21 test, the start pushed again) and 7 (6A6CC0) do not take 6AA8E0: ours of type 7 (ra3MoveAwaySearch) has
// its own heap, not touched; none of ours is known as type 6 (DEFERRED). ra3Detour76F (type 10, 6AA8E0 too) pushes its start
// alone and changes no f in the heap: as before
static Bool ra3HeapLiveFOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_HEAP_LIVE_F_OLD") ); }
// (B4 item 3, the coordinator 11-17; IDA round 33 R33-06, r33_static_zone_p2.md 3.1, E2 693C51-693CB9: 691730's d is the x87
// result (sqrt not rounded to float), tmp = float(d) or float(d - 10) when d > 10.0f, t4 = trunc((d - 10) * 100.0) in x87,
// the -5 when tmp <= 3.0f) 693C20's corridor term from d unrounded: ra3RouteDist's double, tmp a float against 3.0f. Rules 4
// only; GGC_RA3_CORRIDOR_PREC_OLD=1: d rounded to float first, the test in double, as before
static Bool ra3CorridorPrecOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_CORRIDOR_PREC_OLD") ); }
// (B4 item 4, the coordinator 11-17; IDA round 33, r33_static_zone.md 1.1 / _p2.md 6-11, E2 6ABC89-6ABCDA, 6DD470) 6AB980's edge
// loop: when Slot_code0 (S+0x10's object: its player +0x2C == 0) and the edge cell is outside the map's playable rectangle
// (map +0x1C..+0x28), the edge cell is closed (when +21 == 0 and +0x1C == 0), not counted, and the next cell taken. Rules 4
// only; GGC_RA3_EDGE_PLAYABLE_OLD=1: none, as before. STAND-INs: Slot_code0 taken as the unit's player being human
// (PLAYER_HUMAN, r33_static_zone.md: "人类玩家的单位"); the rectangle as TerrainLogic::getExtent (the active boundary, from 0), a
// cell outside when it does not overlap it
static Bool ra3EdgePlayableOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_EDGE_PLAYABLE_OLD") ); }
// (B4 item 2) the route search's neighbour test by 689130 (ra3Link689130) in place of our gate (ra3G20Gate on the neighbour,
// which also passed the cells of the object ignored: 689130 does not know it). Rules 4 only; GGC_RA3_ZONE_LINK_OLD=1: the
// gate, as before
static Bool ra3ZoneLinkOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ZONE_LINK_OLD") ); }
static Bool ra3RouteResumeOld() { return ra3DefaultOldEnv( GGC_LOGIC_ENV("GGC_RA3_ROUTE_RESUME_OLD") ); }
static Bool ra3G20BestRouteOld() { return ra3DefaultOldEnv( GGC_LOGIC_ENV("GGC_RA3_G20_BEST_ROUTE_OLD") ); }
// (the G20_BEST_STAND package, the coordinator 11-18; claude_docs r32_T19_b2.md / _p2.md) 6AEA20's stand step on Red Alert
// 3's cells for every node that comes to it (ra3Grid20Search: standFits), in a rules-4 game; GGC_RA3_G20_BEST_STAND_OLD=1: a
// node an expansion pushed stands (standAt), as before
static Bool ra3G20BestStandOn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_BEST_STAND_OLD") ); }
// (the same, the coordinator 11-18) the no-route best cell's "and the cell stood on" (the same 6AC440 in 6AEA20; R32-T19 saw a
// route only: its own switch) with standFits too; GGC_RA3_G20_BEST_STAND_NR_OLD=1: standAt, as before
static Bool ra3G20BestStandNROn() { return Pathfinder::ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_BEST_STAND_NR_OLD") ); }
static Bool ra3G20SeedOld() { return ra3DefaultOldEnv( GGC_LOGIC_ENV("GGC_RA3_G20_SEED_OLD") ); }
Bool Pathfinder::ra3G20CompleteOld() { return ra3DefaultOldEnv( GGC_LOGIC_ENV("GGC_RA3_G20_COMPLETE_OLD") ); }
Bool Pathfinder::ra3Ring1On() { return !ra3RouteResumeOld(); }
// (e10_perf) the four route switches all new (GGC_RA3_ROUTE_RESUME_OLD, _G20_BEST_ROUTE_OLD, _G20_SEED_OLD, _G20_COMPLETE_OLD =0):
// where 6AB380's type 4 goal and 6B1820's goal back-off hold (each with its own switch, =1: as before)
static Bool ra3FourRouteNew() { return !ra3RouteResumeOld() && !ra3G20BestRouteOld() && !ra3G20SeedOld() && !Pathfinder::ra3G20CompleteOld(); }
static Bool ra3RouteGoal4Old() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_ROUTE_GOAL4_OLD") ); }
static Bool ra3G20GoalBackOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_GOALBACK_OLD") ); }
// (B; r32 B R32-08 3, E1: 6928A0 / 68D340) ring 2's push: not twice (already in it: not pushed)
void Pathfinder::ra3PushRing2Cursor( ObjectID id )
{
	for (size_t q = 0; q < m_ra3Ring2.size(); ++q)
		if (m_ra3Ring2[q].id == id)
			return;
	RA3Ring2 r2;
	r2.id = id;
	r2.path = nullptr;
	r2.from = nullptr;
	r2.done = FALSE;
	r2.lastPos.zero();
	m_ra3Ring2.push_back( r2 );
}
void Pathfinder::ra3PushRing1( ObjectID id )
{
	// (692830: not twice; 512 entries at most)
	if (id == INVALID_ID || ra3InRing1( id ) || m_ra3Ring1.size() >= 512)
		return;
	m_ra3Ring1.push_back( id );
}
Bool Pathfinder::ra3InRing1( ObjectID id ) const
{
	for (size_t q = 0; q < m_ra3Ring1.size(); ++q)
		if (m_ra3Ring1[q] == id)
			return TRUE;
	return FALSE;
}
// (e5_r29; r29 A 29.1.1 (2), E1: 6B45F0 gp27.c 11890-12055) ring 1 after the frame's requests: while it holds a unit and the
// frame's count is under its budget, its first unit's extend (70D950 -> 6B4830) runs now; a cut again puts it back (at the
// end); what is left waits for the next frame's (after its requests). A unit whose partial path went (another request, its
// move over) is dropped
void Pathfinder::ra3Ring1Run()
{
	while (!m_ra3Ring1.empty() && m_ra3FrameCount < ra3PathCellsPerFrame())
	{
		const ObjectID id = m_ra3Ring1.front();
		m_ra3Ring1.erase( m_ra3Ring1.begin() );
		Object *obj = TheGameLogic->findObjectByID( id );
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		if (ai == nullptr || obj->isEffectivelyDead() || !ai->ra3RingExtendReady())
			continue;
		if (RA3Push::logs( obj ))
			fprintf( stderr, "[g20] f%u %u: ring 1 extend (count %d)\n", TheGameLogic->getFrame(), (unsigned)id, m_ra3FrameCount );
		m_ra3LastPartial = false;
		ai->ra3RunRingExtend( this );
		++m_ra3DiagExtends;
	}
}
// (rules 4 only: the user's decision 5 of 11-09, rules 3 frozen) the game runs rules 4: the new physics on for Red Alert 3
// (ra3PathCapOn: FEATURE_NEW_PHYSICS, in no rules version before L: on only when forced) and the rules version 3 or later
// (RA3Push::rules3Up's version test, E's own gate ra3E1R4 at the game's level); a rules-3 game (no physics) and r4g2 (rules
// 2 with the physics forced) are not rules 4
Bool Pathfinder::ra3Rules4Game()
{
	return ra3PathCapOn() && OpenCNCRules::version() >= 3;
}

// (e4_r28; IDA round 28 B 8.8, 28.2.2, E1 + E2) the request's req+56 byte (786940 -> 6B3360 writes 1, 6B3250 / 6EF3C0
// write AI+400 > 0; 69B180 makes it 0): the line tests of that request (6A7400 -> 68B140's arg 5, 69BBF0's ctx+17) look
// at moving friends too. AIUpdateInterface::computePath sets it for its own unit (ra3SetLineMoving) while it runs.
// GGC_RA3_LINE_MOVING_OLD=1: never, as before
Bool Pathfinder::ra3LineMovingOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_LINE_MOVING_OLD") ); }
Bool Pathfinder::ra3LineMovingFor( const Object *obj ) const
{
	return m_ra3LineMovingId != INVALID_ID && obj != nullptr && obj->getID() == m_ra3LineMovingId;
}

// (e4_r28; the coordinator's (c) of 11-12; STAND-IN, nothing of the original's) the 20-unit NORMAL search's safety net: its
// partial path ending within 2 of Red Alert 3's cells of the unit (P0-5 then takes it as complete and the unit stops: a long
// way round a wall, f10d hiercap, with the route's regions and 6AEA20 / 6ABD90 not exported) turns the unit's requests toward
// that goal (within 40) to the way before E4 (findPath and computePath skip the 20-unit search: our cells' search, the
// hierarchical one with its cut and resume); a request toward another goal drops it. GGC_RA3_G20_FALLBACK_OLD=1: never
Bool Pathfinder::ra3G20FallbackOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_FALLBACK_OLD") ); }
// (e4_bridge; the coordinator's 11-12 orders: bridge_cross / bridge_repair / crossnew under rules 4) STAND-IN: Red Alert 3's
// pathfinder has the bridges' layers on its 20-unit cells (r26 A 26.1.1: 6A54A0's 15 layer slots, 694DE0's bridge layer of
// types 0 / 5 / 6, the cell's layer bits 4-9; 69BBF0 refuses a bridge-layer query on a ground cell more than 60 below; the
// NORMAL search skips a neighbour on another layer, r27 A section 8), but how a search steps from the ground onto a bridge's
// layer is not exported (DEFERRED), and ours (m_ra3Cells) has the ground only: a request that needs a bridge (computePath:
// ra3SetBridgeRequest) takes the way before E4, whose grid and navmesh have the bridges' layers. A unit on a bridge, or a
// goal on one, never took the 20-unit search. GGC_RA3_G20_BRIDGE_OLD=1: never (the 20-unit search goes round or stops)
Bool Pathfinder::ra3G20BridgeOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_BRIDGE_OLD") ); }

Bool Pathfinder::ra3G20FallbackOn( const Object *obj, const Coord3D *goal ) const
{
	if (obj != nullptr && m_ra3BridgeReqFor != INVALID_ID && obj->getID() == m_ra3BridgeReqFor)
		return TRUE;	// (e4_bridge: this request needs a bridge)
	if (obj == nullptr || goal == nullptr || m_ra3G20Fallback.empty())
		return FALSE;
	std::map<ObjectID, RA3G20Fallback>::const_iterator it = m_ra3G20Fallback.find( obj->getID() );
	if (it == m_ra3G20Fallback.end() || !it->second.on)
		return FALSE;
	const Real dx = goal->x - it->second.gx, dy = goal->y - it->second.gy;
	return dx * dx + dy * dy < 40.0f * 40.0f;
}
// (package C, the coordinator 11-17; r31_trace_T6_p2.md T6-3, E3: test19-1 and T6, the original's even unit takes 6B26E0's
// "complete" as complete, drives to its path's end and stops before the dead wall; t20_f2 / t20_f2a's failing lines) the net
// is ours only (no original counterpart): in a rules-4 game it is off, the unit stops where its path ends. GGC_RA3_G20_NET_OLD=1:
// the net, as before (GGC_RA3_G20_FALLBACK_OLD=1 still turns it off in every game)
static Bool ra3G20NetOn() { return !Pathfinder::ra3Rules4Game() || ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_G20_NET_OLD") ); }
Bool Pathfinder::ra3G20NoteStuck( const Object *obj, const Coord3D *goal, Bool stuck )
{
	if (obj == nullptr || goal == nullptr || ra3G20FallbackOld())
		return FALSE;
	if (!ra3G20NetOn())
	{
		m_ra3G20Fallback.erase( obj->getID() );	// (package C: no net)
		return FALSE;
	}
	if (!stuck)
	{
		m_ra3G20Fallback.erase( obj->getID() );
		return FALSE;
	}
	if (m_ra3G20Fallback.size() > 64)
	{
		for (std::map<ObjectID, RA3G20Fallback>::iterator it = m_ra3G20Fallback.begin(); it != m_ra3G20Fallback.end(); )
		{
			if (TheGameLogic->findObjectByID( it->first ) == nullptr)
				m_ra3G20Fallback.erase( it++ );
			else
				++it;
		}
	}
	RA3G20Fallback f;
	f.gx = goal->x;
	f.gy = goal->y;
	f.on = TRUE;
	m_ra3G20Fallback[obj->getID()] = f;
	return TRUE;
}

Bool Pathfinder::ra3Classify20On()
{
	// GGC_RA3_CLASSIFY20_ANYRULES_OLD=1: the physics alone (as first built: r4g2's cells changed too)
	if (!TheGlobalData->m_ra3Only || !ra3PathCapOn() || ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_CLASSIFY20_OLD") ))
		return FALSE;
	return ra3Rules4Game() || ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_CLASSIFY20_ANYRULES_OLD") );
}

// (e6_r30; r30 A B6 9) forSearch (computePath / findPath's 20-unit search) with the bridges' layers: a unit on a bridge too,
// its layer 85F8C0's in the search (its preparation fails where its cell is not of that layer). Else (the pushing, the stand
// tests, the goal's snap, the move away: the ground's cells only, STAND-IN) a unit on the ground only, as before
Bool Pathfinder::ra3Grid20On( const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool forSearch ) const
{
	if (obj == nullptr || m_ra3Cells.empty() || ra3Grid20Old() || (obj->getLayer() != LAYER_GROUND && !(forSearch && m_ra3LayersBuilt)))
		return FALSE;
	const char *navalG20Old = GGC_LOGIC_ENV("GGC_RA3_NAVAL_GRID20_PATH_OLD");
	const Bool navalG20 = TheGlobalData && TheGlobalData->m_ra3Only && ra3Rules4Game() &&
		!(navalG20Old != nullptr && navalG20Old[0] == '1');
	if (navalG20)
	{
		if ((surfaces & LOCOMOTORSURFACE_AIR) != 0)
			return FALSE;
		if ((surfaces & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_WATER)) == 0)
			return FALSE;
	}
	else if ((surfaces & LOCOMOTORSURFACE_GROUND) == 0)
		return FALSE;
	return ra3E1R4( obj );
}

// (8.1 / A 2) a point's cell: odd N truncated, even N rounded (to the corner); a cell's point: odd 20X + 10, even 20X + 1
static inline Int ra3G20CellOf( Real v, Bool odd ) { return odd ? (Int)(v * 0.05f) : (Int)(v * 0.05f + 0.5f); }
static inline Real ra3G20PointOf( Int c, Bool odd ) { return ((Real)c + (odd ? 0.5f : 0.05f)) * 20.0f; }

//-------------------------------------------------------------------------------------------------
// OpenCNC (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-10 / -11 / -12, r52_result_TA 4-2; E2: 6114D0 -> 6D9BC0
// -> 693A00 -> 68DC60 with 6A6E40 / 6D9430 for the test and 6B1B40 for the claim; E3: t52a p29, six Twinblades and six Cryocopters sent
// to their airfields' rally points end at the cells (0, 0), (+2, 0), (0, +2), (-2, 0), (+2, +2), (-2, +2) from the point's cell, one
// after another, 11 of 11 as claude_docs/r52_result_tools/TA/spiral.py computes them; none moved once it stood). The original's move end
// of an aircraft (its current locomotor's appearance HOVER with a height, or WINGS):
//  1. n = 6882A0's count (ra3FootprintN: the two helicopters 2);
//  2. the start cell: n even round(x / 20), the cell's point 20 k + 1; n odd trunc(x / 20), 20 k + 10 (ra3G20CellOf / ra3G20PointOf);
//  3. a cell fits when no cell of the n x n box around it (even: [X - n / 2, X + n / 2)) holds another object's AIRCRAFT goal claim
//     (the cell data's +20). Nothing else: no ground unit's claim, no structure, no cliff, no height, no reach. Off the map: no; a
//     human player's inside the logical edge;
//  4. the start cell if it fits, else 68D810's laps (+x s, +y s, -x s + 1, -y s + 1 steps, s = 1, 3, 5 ...; the nearest of a whole lap,
//     the first of equals; 400 cells in all), as ra3G20AdjustGoal's;
//  5. claimed at once (85's enter), the old claim given back first, and kept at the move's end: to the next move, the landing (a
//     ground move's claim) or the death (removeGoal).
// Ours: the claim is PathfindCell's goalAircraft on our cells (four to one of Red Alert 3's), its size remembered on the AI
// (RA3AIUpdateInterface::ra3AirClaimN, not saved: the cells' claims are not saved either, loadPostProcess makes them again).
// STAND-IN: with no cell in the budget the point stays where ra3AirGoal20 snapped it, unclaimed (the HEAD's way; the original's
// answer there not read, E0). Called for the HOVER fliers only (RA3FsmTable.cpp ra3AirGoalPick): the winged ones' pick is the same
// code in the original (E2) but no recording has a winged move (E1 for what is seen: each circles its own point), they keep
// adjustGoalNearestRA3's way (aircraft claims alone too, on our cells): R52TA-11.
// GGC_RA3_AIR_GOAL_SPREAD_OLD=1: never called, no such claim: the HEAD's
Bool Pathfinder::ra3AirGoalSpreadOn() { return ra3Rules4Game() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_AIR_GOAL_SPREAD_OLD") ); }
Bool Pathfinder::ra3AirSpreadFallbackOn()
{
	return ra3AirGoalSpreadOn() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_AIR_SPREAD_FALLBACK_OLD") );
}
Bool Pathfinder::ra3ExitRallyReachOn()
{
	return ra3Rules4Game() && RA3AIUpdateInterface::ra3ExitLeg1On() && !ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_EXIT_RALLY_REACH_OLD") );
}

Bool Pathfinder::ra3ExitPackAdjust( std::vector<Coord3D> &exitPath, Bool hasRally, Object *obj, const PathfindLocoProps &locoSet, ObjectID factoryID )
{
	if (exitPath.empty() || obj == nullptr)
		return TRUE;
	Coord3D pt = exitPath.back();
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int h = n / 2;
	const Int gL = ra3LayersActive() ? ra3PointLayer( pt ) : 1;
	const Int cX = odd ? (Int)(pt.x * 0.05f) : (Int)(pt.x * 0.05f + 0.5f);
	const Int cY = odd ? (Int)(pt.y * 0.05f) : (Int)(pt.y * 0.05f + 0.5f);
	const UnsignedInt zsurf = ra3SurfMask( obj );
	const Bool isAir = (zsurf & 0x10u) != 0 || obj->isKindOf( KINDOF_AIRCRAFT );
	Bool pass440 = TRUE;
	for (Int i = cX - h; i <= cX + h - 1 + (odd ? 1 : 0) && pass440; ++i)
		for (Int j = cY - h; j <= cY + h - 1 + (odd ? 1 : 0); ++j)
		{
			const RA3Cell *b = ra3CellL( gL, i, j );
			if (b == nullptr)
			{
				pass440 = FALSE;
				break;
			}
			if (!isAir)
			{
				if (b->type == 2 || b->type == 5 || b->type == 6)
				{
					pass440 = FALSE;
					break;
				}
				if (b->type == 4 && (b->owner == INVALID_ID || b->owner != factoryID))
				{
					pass440 = FALSE;
					break;
				}
				if (zsurf != 0 && ra3G20GateC( b, factoryID, locoSet.getValidSurfaces(), zsurf ) != 0)
				{
					pass440 = FALSE;
					break;
				}
			}
		}
	AIUpdateInterface *ai = obj->getAI();
	auto trySpiral = [&]( Coord3D &cand, Bool allowRetry1084, Bool &hardOut ) -> Bool
	{
		const ObjectID oldIgn = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
		if (ai != nullptr)
			ai->ignoreObstacleID( factoryID );
		Bool ok = isAir ? ra3AirGoalSpread( obj, &cand ) : ra3G20AdjustGoal( obj, locoSet, &cand, TRUE );
		RA3AIUpdateInterface *ra3RetryAi = RA3AIUpdateInterface::fromAI(ai);
		if (!ok && !isAir && allowRetry1084 && ra3RetryAi != nullptr && !ra3RetryAi->getRA3PushState().yieldRefused)
		{
			ra3RetryAi->getRA3PushState().yieldRefused = TRUE;
			ok = ra3G20AdjustGoal( obj, locoSet, &cand, TRUE );
			ra3RetryAi->getRA3PushState().yieldRefused = FALSE;
			hardOut = !ok;
		}
		else if (!ok)
		{
			hardOut = TRUE;
		}
		if (ai != nullptr)
			ai->ignoreObstacleID( oldIgn );
		return ok;
	};
	Bool hardBlocked = FALSE;
	Bool unitBlocked = FALSE;
	Bool adjusted = FALSE;
	if (!pass440)
	{
		adjusted = trySpiral( pt, TRUE, hardBlocked );
	}
	else if (!isAir)
	{
		Bool needAdjust = FALSE;
		const Bool meHorde = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
		for (Int i = cX - h; i <= cX + h - 1 + (odd ? 1 : 0) && !needAdjust; ++i)
			for (Int j = cY - h; j <= cY + h - 1 + (odd ? 1 : 0) && !needAdjust; ++j)
			{
				const RA3Cell *b = ra3CellL( gL, i, j );
				const PathfindLayerEnum bl = b != nullptr && b->layer >= 2 ? (PathfindLayerEnum)b->layer : LAYER_GROUND;
				ObjectID ids[16];
				const Int nu = ra3UnitsInCell( this, i, j, bl, ids, 16 );
				for (Int k = 0; k < nu; ++k)
				{
					if (ids[k] == INVALID_ID || ids[k] == obj->getID())
						continue;
					const Object *u = TheGameLogic->findObjectByID( ids[k] );
					if (u == nullptr || u->isEffectivelyDead())
						continue;
					// 73A380 + 6FB8D0: non-disabled ally/neutral (non-horde) is skipped; disabled or enemy (or horde) triggers spiral
					const Bool hordeMismatch = meHorde || RA3GameObjectTemplate::of(u->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
					if (!u->isDisabled() && !hordeMismatch && obj->getRelationship( u ) != ENEMIES)
						continue;
					needAdjust = TRUE;
					break;
				}
			}
		if (needAdjust)
		{
			adjusted = trySpiral( pt, FALSE, hardBlocked );
			if (adjusted)
				unitBlocked = TRUE;
		}
	}
	if (!adjusted)
		return !hardBlocked;
	if (hasRally || unitBlocked)
		exitPath.back() = pt;
	else
		exitPath.push_back( pt );
	return TRUE;
}

void Pathfinder::ra3AirGoalUnclaim( Object *obj )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const Int n = ai != nullptr ? ai->ra3AirClaimN() : 0;
	if (n == 0)
		return;
	ai->ra3SetAirClaimN( 0 );
	const ICoord2D gc = *ai->getPathfindGoalCell();
	if (gc.x < 0 || gc.y < 0)
		return;
	ICoord2D ndx;
	for (ndx.x = gc.x - n; ndx.x < gc.x + n; ++ndx.x)
		for (ndx.y = gc.y - n; ndx.y < gc.y + n; ++ndx.y)
		{
			PathfindCell *cell = getCell( LAYER_GROUND, ndx.x, ndx.y );
			if (cell != nullptr && cell->getGoalAircraft() == obj->getID())
				cell->setGoalAircraft( INVALID_ID, ndx );
		}
}

void Pathfinder::ra3AirGoalClaim( Object *obj, const Coord3D &pt, Int n )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
	if (ai == nullptr || obj->isKindOf( KINDOF_IMMOBILE ))
		return;
	removeGoal( obj );	// (the old claim, an air goal's or Generals', and the goal cell)
	if (n < 1 || n > 100)
		return;
	// the box in our cells: [g - n, g + n) around g = 2 X (n even: the corner) or 2 X + 1 (n odd: the cell's middle)
	const Bool odd = (n & 1) != 0;
	ICoord2D gc;
	gc.x = 2 * ra3G20CellOf( pt.x, odd ) + (odd ? 1 : 0);
	gc.y = 2 * ra3G20CellOf( pt.y, odd ) + (odd ? 1 : 0);
	if (gc.x < 0 || gc.y < 0)
		return;
	ai->setPathfindGoalCell( gc );
	if (RA3AIUpdateInterface *ra3ClaimAi = RA3AIUpdateInterface::fromAI(ai))
		ra3ClaimAi->ra3SetAirClaimN( n );
	ICoord2D ndx;
	for (ndx.x = gc.x - n; ndx.x < gc.x + n; ++ndx.x)
		for (ndx.y = gc.y - n; ndx.y < gc.y + n; ++ndx.y)
		{
			PathfindCell *cell = getCell( LAYER_GROUND, ndx.x, ndx.y );
			if (cell != nullptr)
				cell->setGoalAircraft( obj->getID(), ndx );
		}
}

Bool Pathfinder::ra3AirGoalSpread( Object *obj, Coord3D *dest )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
	if (ai == nullptr || dest == nullptr || obj->isKindOf( KINDOF_IMMOBILE ))
		return FALSE;
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int h = n / 2;
	const Int sX = ra3G20CellOf( dest->x, odd ), sY = ra3G20CellOf( dest->y, odd );
	const Bool isHuman = !(obj->getControllingPlayer() && obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER);
	const ObjectID me = obj->getID();
	auto fits = [&]( Int X, Int Y ) -> Bool
	{
		if (isHuman && (2 * X < m_logicalExtent.lo.x || 2 * Y < m_logicalExtent.lo.y || 2 * X + 1 > m_logicalExtent.hi.x || 2 * Y + 1 > m_logicalExtent.hi.y))
			return FALSE;
		for (Int i = 2 * (X - h); i < 2 * (X + h + (odd ? 1 : 0)); ++i)
			for (Int j = 2 * (Y - h); j < 2 * (Y + h + (odd ? 1 : 0)); ++j)
			{
				PathfindCell *cell = getCell( LAYER_GROUND, i, j );
				if (cell == nullptr)
					return FALSE;
				const ObjectID g = cell->getGoalAircraft();
				if (g != INVALID_ID && g != me)
					return FALSE;
			}
		return TRUE;
	};
	Int X = sX, Y = sY;
	if (!fits( sX, sY ))
	{
		Int budget = SagePathfindSettings::get().m_maxCellsAdjustToNearestValidCell, a3 = 1, dx = 0, dy = 0;
		static const Int dirX[4] = { 1, 0, -1, 0 };
		static const Int dirY[4] = { 0, 1, 0, -1 };
		for (;;)
		{
			budget -= 2 + 4 * a3;
			Int best = 0;
			for (Int run = 0; run < 4; ++run)
			{
				const Int len = run < 2 ? a3 : a3 + 1;
				for (Int k = 0; k < len; ++k)
				{
					dx += dirX[run];
					dy += dirY[run];
					const Int d2 = dx * dx + dy * dy;
					if ((best == 0 || d2 < best) && fits( sX + dx, sY + dy ))
					{
						best = d2;
						X = sX + dx;
						Y = sY + dy;
					}
				}
			}
			if (best != 0)
				break;
			a3 += 2;
			if (budget <= 0)
			{
				if (!ra3AirSpreadFallbackOn())
					return FALSE;
				// 6114D0 -> 6ACF10 (3x3 scan around sX, sY, then snapped start cell) -> 6B1B40 (list 2 aircraft claim)
				X = sX;
				Y = sY;
				Bool found3x3 = FALSE;
				for (Int nx = sX - 1; nx <= sX + 1 && !found3x3; ++nx)
					for (Int ny = sY - 1; ny <= sY + 1; ++ny)
						if (fits( nx, ny ))
						{
							X = nx;
							Y = ny;
							found3x3 = TRUE;
							break;
						}
				break;
			}
		}
	}
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[airgoal] f%u %u %s: asked %.2f %.2f -> cell %d %d (%+d %+d from its own), n %d\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), dest->x, dest->y, X, Y, X - sX, Y - sY, n );
	dest->x = ra3G20PointOf( X, odd );
	dest->y = ra3G20PointOf( Y, odd );
	ra3AirGoalClaim( obj, *dest, n );
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (P-D PF-07 (1); r31_results_B_p1.md 31.1.6 (3)-(5), E1 + E2; r31_trace_T2RR.md, E3) a unit's layer under rules 4
// (GGC_RA3_UNIT_LAYER_OLD unset): AIUpdateInterface::doRA3MoverStep (7DCFD0's path case) and the direct move
Bool Pathfinder::ra3UnitLayerOld() { return ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_UNIT_LAYER_OLD") ); }

// 85FC20 (gs27.c 44641-44690): may obj take bridge layer L: the bridge of L; obj's box (its place +- its bounding circle's
// radius + 10) touches one of the two end sides less 20 at each end (85D6E0: c0 + 20u -> c1 - 20u, c2 + 20u' -> c3 - 20u'),
// or it is on the deck not over a gap (85F060: isPointOnBridge); and |z - the deck there| <= 10 (LayerZCloseEnough, r20).
// Not Generals' objectInteractsWithBridgeLayer (its minor radius, half a cell out, the ends whole, the bridge's health)
Bool Pathfinder::ra3BridgeGate( const Object *obj, Int L ) const
{
	if (L < 2 || L > 15 || obj == nullptr)
		return FALSE;
	Bridge *B = ra3BridgeOfLayer( L );
	if (B == nullptr)
		return FALSE;
	const Coord3D *p = obj->getPosition();
	Coord3D q = *p;
	const Bool onDeck = B->isPointOnBridge( &q ) != FALSE;
	const BridgeInfo *bi = B->peekBridgeInfo();
	auto unit3 = []( const Coord3D &a, const Coord3D &b, float &ux, float &uy )
	{
		const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
		const float l = sqrtf( dx * dx + dy * dy + dz * dz );
		ux = l > 0.0f ? dx / l : 0.0f;
		uy = l > 0.0f ? dy / l : 0.0f;
	};
	float ux, uy, vx, vy;
	unit3( bi->fromLeft, bi->fromRight, ux, uy );
	unit3( bi->toLeft, bi->toRight, vx, vy );
	const float r = obj->getGeometryInfo().getBoundingCircleRadius() + 10.0f;
	const float x0 = p->x - r, y0 = p->y - r, x1 = p->x + r, y1 = p->y + r;
	const Bool nearEnd =
		ra3SegRect( bi->fromLeft.x + 20.0f * ux, bi->fromLeft.y + 20.0f * uy, bi->fromRight.x - 20.0f * ux, bi->fromRight.y - 20.0f * uy,
			x0, y0, x1, y1 ) ||
		ra3SegRect( bi->toLeft.x + 20.0f * vx, bi->toLeft.y + 20.0f * vy, bi->toRight.x - 20.0f * vx, bi->toRight.y - 20.0f * vy,
			x0, y0, x1, y1 );
	if (!nearEnd && !onDeck)
		return FALSE;
	return fabs( p->z - B->getBridgeHeight( &q, nullptr ) ) <= 10.0f;
}

// 6D3A60 / 85F8C0 -> 69F000 -> 6DD870 -> 695E80 (7DCFD0's path case, each frame before the move step, a unit able to go on
// the ground): a = the sample's 85F8C0 inside a segment, else its node's layer (past the path's end: the last node's; no
// path: 1); a == 1: 690BB0's ground cell layer (ours 1: no layer 17 / >= 18, STAND-IN). 69F000: a in 2..15 -> a when 85FC20
// lets obj on, else its layer kept (no polygon layers: rec(a)+52 none); else 1 (the walls' branches: none). 6DD870: a change
// only (Object::setLayer: written, the pathfinder's position re-hung as 6B1C90 does the position claim)
void Pathfinder::ra3UnitLayerStep( Object *obj, const Coord3D *sample, Int nodeLayer )
{
	if (obj == nullptr)
		return;
	Int a = sample != nullptr ? ra3PointLayer( *sample ) : nodeLayer;
	if (a < 1)
		a = 1;
	const Int cur = (Int)obj->getLayer() >= 2 ? (Int)obj->getLayer() : 1;
	Int nw = 1;
	if (a >= 2 && a <= 15)
		nw = ra3BridgeGate( obj, a ) ? a : cur;
	if (getenv( "GGC_RA3_UNIT_LAYER_LOG" ) != nullptr && nw != cur)	// (a log, not a logic switch)
		fprintf( stderr, "[unitlayer] f%u %u %s a %d new %d old %d (%.2f %.2f %.2f)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (int)a, (int)nw, (int)cur, obj->getPosition()->x,
			obj->getPosition()->y, obj->getPosition()->z );
	obj->setLayer( (PathfindLayerEnum)nw );
	// 695E80 (gs27.c 4786-4810, E1; no case in T2RR: STAND-IN): obj on a layer whose sub-grid has no cell at its cell (68EFE0;
	// 544720 there: the ground's, STAND-IN): the ground's surface more than 20 above its z -> the ground; else the first
	// layer 2..15 with a cell (not 5) at (x * 0.05, y * 0.05) truncated whose surface is within 20 of its z
	const Int L = (Int)obj->getLayer();
	if (!ra3LayersActive() || L < 2 || L > 15)
		return;
	const Bool odd = (ra3FootprintN( obj ) & 1) != 0;
	const Coord3D *p = obj->getPosition();
	const Int X = ra3G20CellOf( p->x, odd ), Y = ra3G20CellOf( p->y, odd );
	if (ra3LayerCellW( L, X, Y ) != nullptr || ra3Cell( X, Y ) == nullptr)
		return;
	Int fix = 0;
	if (TheTerrainLogic->getLayerHeight( p->x, p->y, LAYER_GROUND ) > p->z + 20.0f)
		fix = 1;
	else
		for (Int k = 2; k <= 15 && fix == 0; ++k)
		{
			const RA3Cell *c = ra3LayerCellW( k, (Int)(p->x * 0.05f), (Int)(p->y * 0.05f) );
			if (c != nullptr && c->type != 5 && fabs( TheTerrainLogic->getLayerHeight( p->x, p->y, (PathfindLayerEnum)k ) - p->z ) < 20.0f)
				fix = k;
		}
	if (fix != 0)
	{
		if (getenv( "GGC_RA3_UNIT_LAYER_LOG" ) != nullptr)
			fprintf( stderr, "[unitlayer] f%u %u 695E80 %d -> %d\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, (unsigned)obj->getID(),
				(int)L, (int)fix );
		obj->setLayer( (PathfindLayerEnum)fix );
	}
}

// 7DD2B0 (7DCFD0's modes 2 / 4, E1; no case in T2 / T2R / T2RR: STAND-IN): each frame 85F8C0 of its own place, no gate (the
// original writes the field, no 6DD870: ours re-hangs the pathfinder's position on a change)
void Pathfinder::ra3DirectLayer( Object *obj )
{
	if (obj != nullptr)
		obj->setLayer( (PathfindLayerEnum)ra3PointLayer( *obj->getPosition() ) );
}

// (696FC0, the ground case) 0: a unit on the ground may stand on the cell: clear, or a structure's / a crushable's / a wall
// piece's (4 / 9 / 10) whose owner is the one it ignores (AI+384 / +388)
Int Pathfinder::ra3G20Gate( Int X, Int Y, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces ) const
{
	return ra3G20GateC( ra3Cell( X, Y ), ignore, surfaces, ra3Surfaces );
}

// OpenCNC (P-B PF-08, SPOT20; IDA round 33 R33-11 / r33_results_C.md section 2.5, E3 (M7 t33r); round 22 A 22.1.6, f3e22.c E1) 813540's
// cell test on Red Alert 3's 20-unit cells, layer L (1 the ground; a bridge's layer 2..15 where it has a cell, else the
// ground's): the cell itself through 696FC0's gate for obj's surfaces (ra3G20GateC, the ignored obstacle let through), then
// obj's footprint (the n x n box [X - n / 2, X - n / 2 + n)^2, n = ra3FootprintN) as 6AC440 -> 6A6E40 -> 69FCF0 reads it in
// round 23: a cell off the cells, a cliff (2), impassable (5 / 6) or a structure's (4) not of the ignored obstacle refuses.
// STAND-IN: 69FCF0's goal claims and units (ra3GoalFits' rule on our cells) not looked at; the box does not refuse the water
// types (1 / 7), 3, 9 / 10 (the gate looks at the cell itself)
Bool Pathfinder::ra3Spot20Fits( const Object *obj, Int X, Int Y, Int L ) const
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr || m_ra3Cells.empty())
		return FALSE;
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	if (ra3G20GateC( L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y ), ignore, surfaces, ra3SurfMask( obj ) ) != 0)
		return FALSE;
	const Int n = ra3FootprintN( obj );
	for (Int j = Y - n / 2; j < Y - n / 2 + n; ++j)
		for (Int i = X - n / 2; i < X - n / 2 + n; ++i)
		{
			const RA3Cell *b = L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j );
			if (b == nullptr || b->type == 2 || b->type == 5 || b->type == 6
				|| (b->type == 4 && !(b->owner != INVALID_ID && b->owner == ignore)))
				return FALSE;
		}
	return TRUE;
}

// (P-B PF-08, SPOT20) Point_times20 / 68D0F0 on the 20-unit cells (R33-11, E3: 20X + 1 for an even footprint, the centre for an
// odd one) at the layer's height; on the ground a water cell (type 1 / 7) at the water's surface when that is above
// (Sample_below15: TerrainLogic::isUnderwater)
Coord3D Pathfinder::ra3Spot20Point( const Object *obj, Int X, Int Y, Int L ) const
{
	const Bool odd = (ra3FootprintN( obj ) & 1) != 0;
	Coord3D p;
	p.x = ra3G20PointOf( X, odd );
	p.y = ra3G20PointOf( Y, odd );
	const PathfindLayerEnum layer = L >= 2 ? (PathfindLayerEnum)L : LAYER_GROUND;
	p.z = TheTerrainLogic->getLayerHeight( p.x, p.y, layer );
	if (layer == LAYER_GROUND)
	{
		const RA3Cell *c = ra3Cell( X, Y );
		Real water = 0.0f;
		if (c != nullptr && (c->type == 1 || c->type == 7) && TheTerrainLogic->isUnderwater( p.x, p.y, &water ) && water > p.z)
			p.z = water;
	}
	return p;
}
// (e6_r30) on a cell (a layer's too: its 5 / 6 refused, CB122C's 0x48)
// (e7_surf; r26 A 696FC0, E1 + E2: no cell 1; 0x40000 for a human 2 (never set: R31-1); type 3 off the ground's layer 3; a
// structure's (4) of the ignored object 0 (the gate's own owner and 6D5820's leave: not mapped); CB122C[type] & the bits == 0:
// 5; gate +12 with type 4 not 0x400000: 7 (+12 not mapped); else 0) with Red Alert 3's surface bits (ra3SurfMask, not 0);
// else (GGC_RA3_SURFACES_OLD=1, or none given) the stand-in on our surfaces, as before
Int Pathfinder::ra3G20GateC( const RA3Cell *c, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces ) const
{
	if (c == nullptr)
		return 1;
	if (ra3Surfaces != 0)
	{
		if (c->type == 3 && c->layer != 1)
			return 3;
		if (c->type == 4 && c->owner != INVALID_ID && c->owner == ignore)
			return 0;
		if ((ra3CB122C( c->type ) & ra3Surfaces) == 0)
			return 5;
		return 0;
	}
	switch (c->type)
	{
	case 0: return (surfaces & LOCOMOTORSURFACE_GROUND) != 0 ? 0 : 1;
	case 1: case 7: return (surfaces & LOCOMOTORSURFACE_WATER) != 0 ? 0 : 1;	// STAND-IN (E's mapping for amphibious units)
	case 4: case 9: case 10: return (c->owner != INVALID_ID && c->owner == ignore) ? 0 : 1;
	default: return 1;
	}
}

// (69C2E0 + 69BBF0) the n x n box of the cell (X, Y) ([X - n / 2, X - n / 2 + n)): off the cells -> reject; blocked: each cell
// type 5 (+1) and each the gate refuses (+1, when gateCount), over the whole box (wholeBox; else only the cells not under
// the parent's box P); units (ra3CellUnitRule with unitFlags) on the cells not under P
// (e6_r30; r30 A B6 4, _p1 30.1.2 (4)) on layer L (2..15): the box's cells the layer's (the ground's where it has none); a cell
// not under the parent's box that is the ground's: the deck's height at the query's centre less 60 above the cell's centre
// height (its own layer: the ground, the water's surface on 1 / 7) -> the whole box refused (69BBF0); bit 8 (69C2E0) never
// for a bridge's layer; the units of a layer cell on its layer
void Pathfinder::ra3G20Box( const Object *obj, Int n, Int X, Int Y, Bool hasP, Int pX, Int pY, UnsignedInt unitFlags,
	Bool movingToo, Bool gateCount, Bool wholeBox, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, RA3G20Ctx &out, Int L,
	UnsignedInt ra3SurfOverride )
{
	out.reject = FALSE;
	out.blocked = 0;
	out.allyPassed = FALSE;
	out.enemyUncrushable = FALSE;
	const UnsignedInt surfMask = ra3SurfOverride != 0 ? ra3SurfOverride : ra3SurfMask( obj );
	const Int x0 = X - n / 2, y0 = Y - n / 2, px0 = pX - n / 2, py0 = pY - n / 2;
	Real deckLess60 = 0.0f;
	if (L >= 2)
	{
		Bridge *br = ra3BridgeOfLayer( L );
		Coord3D q;
		q.set( ((Real)X + 0.5f) * 20.0f, ((Real)Y + 0.5f) * 20.0f, 0.0f );
		deckLess60 = br != nullptr ? br->getBridgeHeight( &q, nullptr ) - 60.0f : -1.0e9f;
	}
	for (Int j = y0; j < y0 + n; ++j)
		for (Int i = x0; i < x0 + n; ++i)
		{
			const RA3Cell *c = L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j );
			if (c == nullptr)
			{
				out.reject = TRUE;
				return;
			}
			const Bool inP = hasP && i >= px0 && i < px0 + n && j >= py0 && j < py0 + n;
			if (L >= 2 && !inP && c->layer < 2 && deckLess60 > ra3NodeZ( i, j, 1 ))
			{
				out.reject = TRUE;	// (69BBF0: a ground cell far below the deck)
				return;
			}
			if (wholeBox || !inP)
			{
				if (c->type == 5)
					++out.blocked;
				if (gateCount && ra3G20GateC( c, ignore, surfaces, surfMask ) != 0)
					++out.blocked;
			}
			if (!inP)
			{
				RA3CellCtx u;
				u.clear();
				if (!ra3CellUnitRule( obj, i, j, c->layer >= 2 ? (PathfindLayerEnum)c->layer : LAYER_GROUND, unitFlags, movingToo, u ))
				{
					out.reject = TRUE;
					return;
				}
				if (u.allyPassed)
					out.allyPassed = TRUE;
				if (u.enemyUncrushable)
					out.enemyUncrushable = TRUE;
			}
		}
}

// (6A01E0 over 6A33E0's cells) the line test from a's cell to b's: Bresenham (d = 2 short - long; d >= 0: a diagonal step,
// d += 2 (short - long); else d += 2 short); each cell's box: the first with every cell's units (its gate counted only
// with anySuccess), the next with the cells newly under it; any blocked cell, a refusing unit, a pinched cell (pinchCheck,
// the first too) or the cell's own gate (but the first while !anySuccess) -> FALSE. Units by 0x3C; moving ones looked at
// only for a request with req+56 (ctx+17: r28 B 8.8, ra3LineMovingFor; else not, A open point 4)
// (e6_r30; r30 A B6 8, _p1 30.1.2 (4)) on layer L: the whole line's cells on it (the ground's where it has none), the box too;
// a cell of a bridge's layer of type 0 after one of that layer passes at once (no gate, no box: 6A01E0's same-layer branch,
// the last good cell kept)
Bool Pathfinder::ra3G20Line( const Object *obj, const Coord3D &a, const Coord3D &b, Bool anySuccess, Bool pinchCheck,
	LocomotorSurfaceTypeMask surfaces, Bool *allyPassed, Int L )
{
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const Int ax = ra3G20CellOf( a.x, odd ), ay = ra3G20CellOf( a.y, odd );
	const Int bx = ra3G20CellOf( b.x, odd ), by = ra3G20CellOf( b.y, odd );
	const Int dx = abs( bx - ax ), dy = abs( by - ay );
	const Bool xMajor = dx >= dy;
	const Int LL = xMajor ? dx : dy, S = xMajor ? dy : dx;
	const Int sx = ax > bx ? -1 : 1, sy = ay > by ? -1 : 1;
	Int e = 2 * S - LL, x = ax, y = ay, px = 0, py = 0;
	Bool first = TRUE, passed = FALSE;
	const UnsignedInt flags = RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO;	// 0x3C
	const Bool lineMoving = ra3LineMovingFor( obj );
	const RA3Cell *prevCell = nullptr;
	for (Int k = 0; k <= LL; ++k)
	{
		const RA3Cell *c = L >= 2 ? ra3CellL( L, x, y ) : ra3Cell( x, y );
		const Bool same = L >= 2 && prevCell != nullptr && c != nullptr && c->layer >= 2 && c->layer <= 15 && prevCell->layer == c->layer
			&& c->type == 0;
		prevCell = c;
		if (!same)
		{
			RA3G20Ctx ctx;
			ra3G20Box( obj, n, x, y, !first, px, py, flags, lineMoving, first ? anySuccess : TRUE, TRUE, ignore, surfaces, ctx, L );
			if (ctx.reject || ctx.blocked != 0)
				return FALSE;
			if (pinchCheck && c != nullptr && (c->flags & RA3_CELL_PINCHED) != 0)
				return FALSE;
			if (!(first && !anySuccess) && ra3G20GateC( c, ignore, surfaces, ra3SurfMask( obj ) ) != 0)
				return FALSE;
			if (ctx.allyPassed)
				passed = TRUE;
			first = FALSE;
			px = x;
			py = y;
		}
		if (e >= 0)
		{
			e += 2 * (S - LL);
			x += sx;
			y += sy;
		}
		else
		{
			e += 2 * S;
			if (xMajor)
				x += sx;
			else
				y += sy;
		}
	}
	if (allyPassed != nullptr)
		*allyPassed = passed;
	return TRUE;
}

Bool Pathfinder::ra3MoverCellPassable( const Object *obj, const Coord3D &p, Int layer, UnsignedInt ra3SurfaceMask ) const
{
	if (m_ra3Cells.empty())
		return TRUE;
	const Int X = REAL_TO_INT_FLOOR( p.x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( p.y * 0.050000001f );
	const Int L = (layer >= 2 && layer <= 15 && m_ra3LayersBuilt) ? layer : 1;
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	if (c == nullptr || c->type == 5)
		return FALSE;
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const LocomotorSurfaceTypeMask surf = ai != nullptr ? ai->getLocomotorSetValidSurfaces() : LOCOMOTORSURFACE_GROUND;
	return ra3G20GateC( c, ignore, surf, ra3SurfaceMask ) == 0;
}

Bool Pathfinder::ra3MoverLineClear( const Object *obj, const Coord3D &a, const Coord3D &b, Int layer, UnsignedInt ra3SurfaceMask,
	Bool checkMoving )
{
	if (obj == nullptr || m_ra3Cells.empty())
		return TRUE;
	const Int n = obj->getStatusBits().test( OBJECT_STATUS_NO_COLLISIONS ) ? 1 : ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const LocomotorSurfaceTypeMask surf = ai != nullptr ? ai->getLocomotorSetValidSurfaces() : LOCOMOTORSURFACE_GROUND;
	const Int L = (layer >= 2 && layer <= 15 && m_ra3LayersBuilt) ? layer : 1;
	const Int ax = ra3G20CellOf( a.x, odd ), ay = ra3G20CellOf( a.y, odd );
	const Int bx = ra3G20CellOf( b.x, odd ), by = ra3G20CellOf( b.y, odd );
	const Int dx = abs( bx - ax ), dy = abs( by - ay );
	const Bool xMajor = dx >= dy;
	const Int LL = xMajor ? dx : dy, S = xMajor ? dy : dx;
	const Int sx = ax > bx ? -1 : 1, sy = ay > by ? -1 : 1;
	Int e = 2 * S - LL, x = ax, y = ay, px = 0, py = 0;
	Bool first = TRUE;
	const UnsignedInt flags = RA3Q_FRIEND | RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO;	// 0x3E (0x0068B0C0)
	const RA3Cell *prevCell = nullptr;
	for (Int k = 0; k <= LL; ++k)
	{
		const RA3Cell *c = L >= 2 ? ra3CellL( L, x, y ) : ra3Cell( x, y );
		const Bool same = L >= 2 && prevCell != nullptr && c != nullptr && c->layer >= 2 && c->layer <= 15 &&
			prevCell->layer == c->layer && c->type == 0;
		prevCell = c;
		if (!same)
		{
			RA3G20Ctx ctx;
			ra3G20Box( obj, n, x, y, !first, px, py, flags, checkMoving, !first, TRUE, ignore, surf, ctx, L, ra3SurfaceMask );
			if (ctx.reject || ctx.blocked != 0)
				return FALSE;
			if (c != nullptr && (c->flags & RA3_CELL_PINCHED) != 0)
				return FALSE;
			if (!first && ra3G20GateC( c, ignore, surf, ra3SurfaceMask ) != 0)
				return FALSE;
			first = FALSE;
			px = x;
			py = y;
		}
		if (e >= 0)
		{
			e += 2 * (S - LL);
			x += sx;
			y += sy;
		}
		else
		{
			e += 2 * S;
			if (xMajor)
				x += sx;
			else
				y += sy;
		}
	}
	return TRUE;
}

Bool Pathfinder::ra3LocomotorTemplateWorksAt( PathfindLayerEnum layer, const RA3LocomotorTemplate *lt, const Coord3D *pos ) const
{
	if (lt == nullptr || pos == nullptr || m_ra3Cells.empty() || lt->getRA3Surfaces() == 0)
		return FALSE;
	const Int X = REAL_TO_INT_FLOOR( pos->x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( pos->y * 0.050000001f );
	const Int L = ((Int)layer >= 2 && (Int)layer <= 15 && m_ra3LayersBuilt) ? (Int)layer : 1;
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	Int cellType = c != nullptr ? (Int)c->type : 0;
	const Int rawCellType = cellType;
	if (cellType == 4)
	{
		Real waterZ = 0.0f, terrainZ = 0.0f;
		if (TheTerrainLogic->isUnderwater( pos->x, pos->y, &waterZ, &terrainZ ))
		{
			const Real depth = waterZ - terrainZ;
			cellType = depth > m_ra3DeepWaterDepth ? 7 : (depth > m_ra3WadeWaterDepth ? 1 : 0);
		}
		else
			cellType = 0;
	}
	const UnsignedInt lsurf = lt->getRA3Surfaces();
	if ((ra3CB122C( cellType ) & lsurf) == 0)
		return FALSE;
	if (rawCellType == 9)
	{
		Real waterZ = 0.0f, terrainZ = 0.0f;
		if (TheTerrainLogic->isUnderwater( pos->x, pos->y, &waterZ, &terrainZ ))
		{
			const Real depth = waterZ - terrainZ;
			const Int subType = depth > m_ra3DeepWaterDepth ? 7 : (depth > m_ra3WadeWaterDepth ? 1 : 0);
			if ((ra3CB122C( subType ) & lsurf) == 0)
				return FALSE;
		}
	}
	return TRUE;
}

RA3Locomotor* Pathfinder::ra3ChooseBestLocomotor( const Object * /*obj*/, PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet,
	const Coord3D *pos, RA3Locomotor *curLocomotor ) const
{
	auto fallback = [&]() -> RA3Locomotor * {
		if (locomotorSet == nullptr || pos == nullptr)
			return nullptr;
		const Int fx = REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE);
		const Int fy = REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE);
		const PathfindCell *cell = const_cast<Pathfinder *>(this)->getCell(layer, fx, fy);
		const PathfindCell::CellType celltype = cell ? cell->getType() : PathfindCell::CELL_CLEAR;
		return locomotorSet->findLocomotor(validLocomotorSurfacesForCellType(celltype));
	};
	if (locomotorSet == nullptr || pos == nullptr || m_ra3Cells.empty())
		return fallback();
	const Int count = locomotorSet->getLocomotorCount();
	if (count <= 0)
		return nullptr;
	const Int X = REAL_TO_INT_FLOOR( pos->x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( pos->y * 0.050000001f );
	const Int L = ((Int)layer >= 2 && (Int)layer <= 15 && m_ra3LayersBuilt) ? (Int)layer : 1;
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	Int cellType = c != nullptr ? (Int)c->type : 0;
	const Int rawCellType = cellType;
	if (cellType == 4)
		cellType = TheTerrainLogic->isUnderwater( pos->x, pos->y ) ? 1 : 0;
	const UnsignedInt mask = ra3CB122C( cellType );
	RA3Locomotor *found = nullptr;
	for (Int i = 0; i < count; ++i)
	{
		RA3Locomotor *cand = locomotorSet->getLocomotorAt( i );
		if (cand == nullptr)
			continue;
		const UnsignedInt lsurf = cand->getLocomotorTemplate()->getRA3Surfaces();
		if (lsurf == 0)
			return fallback();
		if ((mask & lsurf) != 0)
		{
			found = cand;
			break;
		}
	}
	if (found != nullptr)
	{
		if (found == curLocomotor)
			return curLocomotor;
		if (rawCellType == 9)
		{
			Real waterZ = 0.0f, terrainZ = 0.0f;
			if (TheTerrainLogic->isUnderwater( pos->x, pos->y, &waterZ, &terrainZ ))
			{
				const Real depth = waterZ - terrainZ;
				const Int subType = depth > m_ra3DeepWaterDepth ? 7 : (depth > m_ra3WadeWaterDepth ? 1 : 0);
				if ((ra3CB122C( subType ) & found->getLocomotorTemplate()->getRA3Surfaces()) == 0)
					return curLocomotor != nullptr ? curLocomotor : found;
			}
		}
		return found;
	}
	if (curLocomotor == nullptr)
		return locomotorSet->getLocomotorAt( 0 );
	return curLocomotor;
}

Bool Pathfinder::ra3ChronoTerrainKillOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CHRONO_TERRAIN_KILL_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// OpenCNC (rules 4, IDA displacement package 1: 0x7A7FC0 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0 + 0x690AD0, E1 + E2)
Bool Pathfinder::ra3ChronoArrivalLegal( const Object *obj ) const
{
	if (obj == nullptr || obj->isKindOf( KINDOF_IMMOBILE ) || m_ra3Cells.empty())
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return TRUE;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI( ai );
	const UnsignedInt ra3Surfaces = ra3Ai != nullptr ? ra3Ai->getRA3LocomotorSet().getValidRA3Surfaces() : 0;
	if (ra3Surfaces == 0)
		return TRUE;
	const Coord3D &p = *obj->getPosition();
	const Int X = REAL_TO_INT_FLOOR( p.x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( p.y * 0.050000001f );
	const Int rawL = ra3LayersActive() ? ra3PointLayer( p ) : (Int)obj->getLayer();
	const Int L = (rawL >= 2 && rawL <= 15 && m_ra3LayersBuilt) ? rawL : 1;
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const LocomotorSurfaceTypeMask surf = ai->getLocomotorSetValidSurfaces();
	if (c != nullptr && c->type != 5 && c->type != 6 && ra3G20GateC( c, ignore, surf, ra3Surfaces ) == 0)
		return TRUE;
	// 0x7A7FC0: 0x690AD0 ground cell type == 4 (structure obstacle) exempts KINDOF_HARVESTER (bit 17 = 0x20000)
	const RA3Cell *gc = ra3Cell( X, Y );
	if (gc != nullptr && gc->type == 4 && obj->isKindOf( KINDOF_HARVESTER ))
		return TRUE;
	return FALSE;
}

Bool Pathfinder::ra3EjectSurfaceFifoOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_EJECT_SURFACE_FIFO_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// OpenCNC (rules 4, Allied Playtest-17 #7: 0x7D3E80 -> 0x6EAD20 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0, E1 + E2)
Bool Pathfinder::ra3EjectDropCellLegal( const Object *caster, const Object *passenger, const Coord3D &dropPos ) const
{
	if (caster == nullptr || passenger == nullptr || m_ra3Cells.empty())
		return TRUE;
	if (ra3LayersActive())
	{
		const Int casterLayer1 = (Int)caster->getLayer() >= 2 ? (Int)caster->getLayer() : 1;
		if (ra3PointLayer( *caster->getPosition() ) != casterLayer1)
			return FALSE;
	}
	const AIUpdateInterface *ai = passenger->getAI();
	if (ai == nullptr)
		return FALSE;
	const Int X = REAL_TO_INT_FLOOR( dropPos.x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( dropPos.y * 0.050000001f );
	const Int rawL = ra3LayersActive() ? ra3PointLayer( dropPos ) : 1;
	const Int L = (rawL >= 2 && rawL <= 15 && m_ra3LayersBuilt) ? rawL : 1;
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	if (c == nullptr || c->type == 5 || c->type == 6)
		return FALSE;
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::fromAI( ai );
	const LocomotorSurfaceTypeMask surf = ai->getLocomotorSetValidSurfaces();
	const UnsignedInt ra3Surfaces = ra3Ai != nullptr ? ra3Ai->getRA3LocomotorSet().getValidRA3Surfaces() : 0;
	if (ra3G20GateC( c, ignore, surf, ra3Surfaces ) != 0)
		return FALSE;
	return TRUE;
}

Bool Pathfinder::ra3LandingSurfaceKillOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_LANDING_SURFACE_KILL_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// OpenCNC (rules 4, IDA displacement package 1: 0x70CEB0 -> 0x6EF430, E1 + E2)
Bool Pathfinder::ra3HasLocomotorForSurfaceAt( const Object *obj, const Coord3D *posOverride, Bool classifyPointLayer ) const
{
	if (obj == nullptr || obj->isKindOf( KINDOF_IMMOBILE ) || m_ra3Cells.empty())
		return TRUE;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	if (ra3Ai == nullptr)
		return TRUE;
	const RA3LocomotorSet &locomotorSet = ra3Ai->getRA3LocomotorSet();
	if (locomotorSet.getValidRA3Surfaces() == 0)
		return TRUE;
	const Coord3D &p = posOverride != nullptr ? *posOverride : *obj->getPosition();
	Int rawL = (Int)obj->getLayer();
	if (classifyPointLayer && ra3LayersActive())
		rawL = ra3PointLayer( p );
	const Int L = (rawL >= 2 && rawL <= 15 && m_ra3LayersBuilt) ? rawL : 1;
	const Int X = REAL_TO_INT_FLOOR( p.x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( p.y * 0.050000001f );
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	Int cellType = c != nullptr ? (Int)c->type : 0;
	const Int rawCellType = cellType;
	if (cellType == 4)
		cellType = TheTerrainLogic->isUnderwater( p.x, p.y ) ? 1 : 0;
	const UnsignedInt mask = ra3CB122C( cellType );
	const RA3Locomotor *found = nullptr;
	const Int count = locomotorSet.getLocomotorCount();
	for (Int i = 0; i < count; ++i)
	{
		const RA3Locomotor *cand = locomotorSet.getLocomotorAt( i );
		if (cand == nullptr)
			continue;
		const UnsignedInt lsurf = cand->getLocomotorTemplate()->getRA3Surfaces();
		if ((mask & lsurf) != 0)
		{
			found = cand;
			break;
		}
	}
	if (found == nullptr)
		return FALSE;
	if (rawCellType == 9)
	{
		Real waterZ = 0.0f, terrainZ = 0.0f;
		if (TheTerrainLogic->isUnderwater( p.x, p.y, &waterZ, &terrainZ ))
		{
			const Real depth = waterZ - terrainZ;
			const Int subType = depth > m_ra3DeepWaterDepth ? 7 : (depth > m_ra3WadeWaterDepth ? 1 : 0);
			if ((ra3CB122C( subType ) & locomotorSet.getValidRA3Surfaces()) == 0)
				return FALSE;
		}
	}
	return TRUE;
}

Bool Pathfinder::ra3CheckLandingSurfaceOrKill( Object *obj, ObjectID killerID, Bool classifyPointLayer ) const
{
	if (!ra3LandingSurfaceKillOn() || obj == nullptr || obj->isEffectivelyDead())
		return TRUE;
	if (ra3HasLocomotorForSurfaceAt( obj, nullptr, classifyPointLayer ))
		return TRUE;
	// 0x7BA340: 0x79EA50(obj, 6 = DAMAGE_UNRESISTABLE, 1 = DEATH_NORMAL, killerID)
	BodyModuleInterface *body = obj->getBodyModule();
	if (body != nullptr)
	{
		DamageInfo di;
		di.in.m_damageType = DAMAGE_UNRESISTABLE;
		di.in.m_deathType = DEATH_NORMAL;
		di.in.m_sourceID = killerID;
		di.in.m_amount = body->getMaxHealth();
		di.in.m_kill = TRUE;
		obj->attemptDamage( &di );
	}
	else
	{
		obj->kill( DAMAGE_UNRESISTABLE, DEATH_NORMAL );
	}
	return FALSE;
}

Bool Pathfinder::ra3TransportExitSurfOn()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_TRANSPORT_EXIT_SURF_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// OpenCNC (rules 4, IDA displacement package 1: TransportContain 0x708940 + 0x68B0B0, E1 + E2)
Bool Pathfinder::ra3TransportRiderCanExitAt( PathfindLayerEnum layer, const RA3Locomotor *locomotor, const Coord3D *pos ) const
{
	if (locomotor == nullptr || pos == nullptr)
		return FALSE;
	const UnsignedInt lsurf = locomotor->getLocomotorTemplate()->getRA3Surfaces();
	if (m_ra3Cells.empty() || lsurf == 0)
		return const_cast<Pathfinder *>(this)->validMovementTerrain( layer, locomotor->getLegalSurfaces(), pos );
	const Int X = REAL_TO_INT_FLOOR( pos->x * 0.050000001f );
	const Int Y = REAL_TO_INT_FLOOR( pos->y * 0.050000001f );
	const Int L = ((Int)layer >= 2 && (Int)layer <= 15 && m_ra3LayersBuilt) ? (Int)layer : 1;
	const RA3Cell *c = L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y );
	if (c == nullptr || c->type == 4 || c->type == 5 || c->type == 6)
		return FALSE;
	if (L >= 2 && c->layer >= 2 && c->type == 0)
		return TRUE;
	return (lsurf & ra3CB122C( (Int)c->type )) != 0;
}

// (6ADDD0, A 4.1 / 4.2) the window walk over the nodes v (mode 0: the path's nodes; ring 2: its optimized chain) from the
// anchor: a window of W nodes after the anchor's reach, the furthest first; each pair tested once (memo; a test of an empty
// place counts too); 100 tests in all; a hit: opt[anchor] = it, anySuccess for good, the anchor stays and the window moves
// on past it; a window with no hit: the anchor is the window's head. Returns the last anchor
Int Pathfinder::ra3G20Window( const Object *obj, const std::vector<PathNode *> &v, Int anchor, Int W, Bool anySuccess, Path *path,
	LocomotorSurfaceTypeMask surfaces, std::vector<Int> &opt )
{
	const Int N = (Int)v.size();
	std::map<std::pair<Int, Int>, Int> memo;	// 0 no, 1 yes, 2 yes and a friend let through
	const Bool lineOld = ra3LineWalkOld();
	Int tests = 0;
	// (P-D PF-07 (2); 6A9DE0, r31_results_B_p1.md 31.1.7 (2), E1 + E2) the layers on and GGC_RA3_G20_NODE_LAYER_OLD unset:
	// per anchor run = qL = its layer, win its window's number (from 1); a test (not a memo's): not optimizable -> no; a
	// bridge layer (2..15) on one side of cand / run only -> no (run kept); else the line on qL; run a bridge's: past window 3
	// cand's node before it (+4) must be on run; run the ground's (or >= 17) and cand's layer not run: qL = run = it, past
	// window 3 no; then run = cand's layer. (Its "r > 5 at the path's end: |dir . direction| >= 0.9" is not ours, as before)
	const Bool nodeRules = ra3LayersActive() && !ra3G20NodeLayerOld();
	auto nodeL = []( const PathNode *n ) -> Int { return n != nullptr && n->getLayer() >= 2 ? (Int)n->getLayer() : 1; };
	auto isBridgeL = []( Int L ) -> Bool { return L >= 2 && L <= 15; };
	while (anchor + 1 < N && tests < 100)
	{
		Int reach = anchor + 1;
		Bool done = FALSE;
		Int run = nodeL( v[anchor] ), qL = run, win = 0;
		while (tests < 100)
		{
			Int hit = -1;
			++win;
			for (Int k = W - 1; k >= 0; --k)
			{
				const Int cand = reach + k;
				const std::pair<Int, Int> key( anchor, cand );
				std::map<std::pair<Int, Int>, Int>::const_iterator it = memo.find( key );
				Int r;
				if (it != memo.end())
					r = it->second;
				else
				{
					Bool ap = FALSE, ok = FALSE;
					// (e6_r30; r30 A B6 8; GGC_RA3_G20_NODE_LAYER_OLD=1: STAND-IN R31-3, 6A33E0's layer argument not read) two
					// nodes on one layer: the line on it; on two layers: not straightened
					const Int la = v[anchor]->getLayer() >= 2 ? (Int)v[anchor]->getLayer() : 1;
					const Int lc = cand < N && v[cand]->getLayer() >= 2 ? (Int)v[cand]->getLayer() : 1;
					if (nodeRules)
					{
						if (cand < N && v[cand]->getCanOptimize() && isBridgeL( lc ) == isBridgeL( run ))
						{
							if (lineOld)
								ok = ra3LineQuery( obj, *v[anchor]->getPosition(), *v[cand]->getPosition(), RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO, TRUE, &ap );
							else
								ok = ra3G20Line( obj, *v[anchor]->getPosition(), *v[cand]->getPosition(), anySuccess, TRUE, surfaces, &ap, qL );
							if (run != 1 && run < 17)
							{
								if (win > 3 && v[cand]->getPrevious() != nullptr && nodeL( v[cand]->getPrevious() ) != run)
									ok = FALSE;
							}
							else if (lc != run)
							{
								qL = run = lc;
								if (win > 3)
									ok = FALSE;
							}
							run = lc;
						}
					}
					else if (cand < N && v[cand]->getCanOptimize() && ra3LayersActive() && la != lc)
						ok = FALSE;
					else if (cand < N && v[cand]->getCanOptimize())
					{
						if (lineOld)
							ok = ra3LineQuery( obj, *v[anchor]->getPosition(), *v[cand]->getPosition(), RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO, TRUE, &ap );
						else
							ok = ra3G20Line( obj, *v[anchor]->getPosition(), *v[cand]->getPosition(), anySuccess, TRUE, surfaces, &ap,
								ra3LayersActive() ? la : 1 );
					}
					r = ok ? (ap ? 2 : 1) : 0;
					memo[key] = r;
					++tests;
				}
				if (r != 0)
				{
					hit = k;
					if (r == 2)
						path->setBlockedByAlly( TRUE );
					break;
				}
			}
			if (hit < 0)
				break;
			opt[anchor] = reach + hit;
			anySuccess = TRUE;
			reach = reach + hit + 1;
			if (reach >= N)
			{
				done = TRUE;
				break;
			}
		}
		if (done)
			break;
		anchor = reach;
	}
	return anchor;
}

// (6ADDD0 mode 0) the path's nodes from the head, a window of 4; the rest: next
void Pathfinder::ra3G20Optimize( const Object *obj, Path *path, LocomotorSurfaceTypeMask surfaces )
{
	std::vector<PathNode *> v;
	for (PathNode *p = path->getFirstNode(); p != nullptr; p = p->getNext())
		v.push_back( p );
	const Int N = (Int)v.size();
	std::vector<Int> opt( N, -1 );
	ra3G20Window( obj, v, 0, 4, FALSE, path, surfaces, opt );
	for (Int i = 0; i + 1 < N; ++i)
		v[i]->setNextOptimized( opt[i] >= 0 ? v[opt[i]] : v[i + 1] );
	path->markOptimized();
}

// (A 4.2, 69D770 / 698960 / 695BE0 / 6B45F0 / 6B1F50 / 6ADDD0 mode 1; GGC_RA3_RING2_OLD=1: not done) ring 2: each frame after
// the queue, at most 2 of the units on a whole 20-unit path that moved since the last frame (STAND-IN for "each move update
// with a step > 0 puts it in the queue"; the frame's cell budget not shared): the chain's segment the unit is on (the
// nearest to it) keeps its two nodes (not optimizable); from its far node (or where the last run stopped, if later) the
// window walk over the optimized chain with a window of 12, anySuccess from FALSE; lines may flag the path (no scan); no
// link changed: done. The push log: "[g20] ... ring2"
void Pathfinder::ra3Ring2Run()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_RING2_OLD") && GGC_LOGIC_ENV("GGC_RA3_RING2_OLD")[0] == '1';	// (P0-7: GGC_LOGIC_ENV)
	if (old || ra3Grid20Old())
	{
		m_ra3Ring2.clear();
		return;
	}
	Int ran = 0;
	// (the four-switch package B; r32 B R32-09, E1: 6B45F0 gp27.c 11890) ring 2 under the batch's budget: ">= 2000" stops it
	// (as ring 1); GGC_RA3_PF_GATE_OLD=1 (or GGC_RA3_PF_BUDGET_OLD=1): not shared, as before
	const Bool gate = ra3PathCapOn() && ra3Rules4Game() && !ra3PfGateOld();
	if (ra3Ring2CursorOn())
	{
		// (B; r32 B R32-08 5, E1: 6B45F0 / 6B1F50) popped in order, at most 2 run a batch; an entry whose object, AI or path
		// is gone popped and not counted
		while (!m_ra3Ring2.empty())
		{
			if ((gate && m_ra3FrameCount >= ra3PathCellsPerFrame()) || ran >= 2)
				break;
			const ObjectID id = m_ra3Ring2.front().id;
			m_ra3Ring2.erase( m_ra3Ring2.begin() );
			Object *obj = TheGameLogic->findObjectByID( id );
			AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
			Path *path = ai != nullptr && !obj->isEffectivelyDead() ? ai->getPath() : nullptr;
			if (path == nullptr || path->getFirstNode() == nullptr)
				continue;
			++ran;
			// 6B1F50: the cursor's node and its next keep their link (+0x1C cleared), then the window walk (6ADDD0, 12, mode 1:
			// ours from the node after them, or where the last window ended if later: A 4.2's stand-in for its mode 1)
			std::vector<PathNode *> v;
			for (PathNode *p = path->getFirstNode(); p != nullptr; p = p->getNextOptimized())
				v.push_back( p );
			const Int N = (Int)v.size();
			Bool changed = FALSE;
			Int a = -1;
			if (N >= 3)
			{
				Int s = 0;
				for (Int i = 0; i < N; ++i)
					if (v[i] == path->ra3CursorNode())
						s = i;
				if (s + 1 < N)
				{
					v[s]->setCanOptimize( FALSE );
					v[s + 1]->setCanOptimize( FALSE );
					a = s + 1;
					for (Int i = s + 2; i < N && path->ra3Ring2From() != nullptr; ++i)
						if (v[i] == path->ra3Ring2From())
							a = i;
					std::vector<Int> opt( N, -1 );
					const Int last = ra3G20Window( obj, v, a, 12, FALSE, path, ai->getLocomotorSetValidSurfaces(), opt );
					for (Int i = 0; i < N; ++i)
						if (opt[i] > i + 1)
						{
							v[i]->setNextOptimized( v[opt[i]] );
							changed = TRUE;
						}
					path->ra3SetRing2From( v[last]->getNextOptimized() );
				}
			}
			if (!changed)
				path->ra3SetRing2Done();	// (path +0x1E: no more pushes)
			path->ra3ResetCursor();	// (6B1F50: the head, t 0, then 69D770 with the unit's position)
			path->ra3UpdateCursor( *obj->getPosition(), TRUE );
			path->ra3NoteChanged();	// (P-D PF-04) its chain and cursor: the mover takes them again (RA3Mover::ra3Resync)
			if (RA3Push::logs( obj ))
			{
				fprintf( stderr, "[g20] f%u %u: ring2 from %d (%s):", TheGameLogic->getFrame(), (unsigned)obj->getID(), a, changed ? "changed" : "done" );
				for (PathNode *p = path->getFirstNode(); p != nullptr; p = p->getNextOptimized())
					fprintf( stderr, " (%.1f %.1f)", p->getPosition()->x, p->getPosition()->y );
				fprintf( stderr, "\n" );
			}
		}
		return;
	}
	for (size_t q = 0; q < m_ra3Ring2.size() && ran < 2; )
	{
		if (gate && m_ra3FrameCount >= ra3PathCellsPerFrame())
			break;
		RA3Ring2 &r = m_ra3Ring2[q];
		Object *obj = TheGameLogic->findObjectByID( r.id );
		AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
		if (ai == nullptr || obj->isEffectivelyDead() || ai->getPath() != r.path || r.done || r.path->getFirstNode() == nullptr)
		{
			m_ra3Ring2.erase( m_ra3Ring2.begin() + (ptrdiff_t)q );
			continue;
		}
		const Coord3D pos = *obj->getPosition();
		const Bool moved = pos.x != r.lastPos.x || pos.y != r.lastPos.y;
		r.lastPos = pos;
		if (!moved)
		{
			++q;
			continue;
		}
		++ran;
		std::vector<PathNode *> v;
		for (PathNode *p = r.path->getFirstNode(); p != nullptr; p = p->getNextOptimized())
			v.push_back( p );
		const Int N = (Int)v.size();
		if (N < 3)
		{
			r.done = TRUE;
			++q;
			continue;
		}
		Int s = 0;
		Real bd = 1.0e30f;
		for (Int i = 0; i + 1 < N; ++i)
		{
			const Coord3D &a = *v[i]->getPosition(), &b = *v[i + 1]->getPosition();
			const Real ux = b.x - a.x, uy = b.y - a.y, n2 = ux * ux + uy * uy;
			Real t = n2 > 0.0f ? ((pos.x - a.x) * ux + (pos.y - a.y) * uy) / n2 : 0.0f;
			t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
			const Real dx = pos.x - a.x - t * ux, dy = pos.y - a.y - t * uy, d = dx * dx + dy * dy;
			if (d < bd)
			{
				bd = d;
				s = i;
			}
		}
		v[s]->setCanOptimize( FALSE );
		v[s + 1]->setCanOptimize( FALSE );
		Int a = s + 1;
		for (Int i = s + 2; i < N && r.from != nullptr; ++i)
			if (v[i] == r.from)
				a = i;
		std::vector<Int> opt( N, -1 );
		const Int last = ra3G20Window( obj, v, a, 12, FALSE, r.path, ai->getLocomotorSetValidSurfaces(), opt );
		Bool changed = FALSE;
		for (Int i = 0; i < N; ++i)
			if (opt[i] > i + 1)
			{
				v[i]->setNextOptimized( v[opt[i]] );
				changed = TRUE;
			}
		r.from = v[last]->getNextOptimized();
		if (changed)
			r.path->ra3NoteChanged();	// (P-D PF-04)
		if (!changed)
			r.done = TRUE;
		if (RA3Push::logs( obj ))
		{
			fprintf( stderr, "[g20] f%u %u: ring2 from %d (%s):", TheGameLogic->getFrame(), (unsigned)obj->getID(), a, changed ? "changed" : "done" );
			for (PathNode *p = r.path->getFirstNode(); p != nullptr; p = p->getNextOptimized())
				fprintf( stderr, " (%.1f %.1f)", p->getPosition()->x, p->getPosition()->y );
			fprintf( stderr, "\n" );
		}
		++q;
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (e6_r30; IDA round 30 A B7, _p1 30.1.4, E1 + E3: the trace's crossing, the route search's pops (52, 209) (55, 207)
// (50, 196) (47, 162) ..., 6A6520's four points (50, 196) L1 g 168, (49, 184) L2 292, (48, 173) L2 406, (47, 162) L1 520;
// onto the bridge: 6AB7B0 at once, no points; off it: the start on layer 2, its points' parent the start, g 74 / 188) the
// bridges and the zones in the route searches (both: E4's and r29's):
// - a node's zone (6AE570): the ground's 68C950 level 0 (ZONE: the zones; GGC_RA3_ZONE_OLD=1 E4's regions), a bridge's layer
//   node its raw zone (L - 2; E4's: -L); S+200 the goal's (on a bridge: the bridge's);
// - popped, found when (its zone is S+200 and it is in the goal's block) (E4's regions: the goal's block on the goal's layer)
//   or its block has bridge doors (68CA00) and 6AB7B0 says so: each layer record 0..15 in use, not broken: its near end (A,
//   or B when A is not in the block) in the block with its level 0 zone the node's (else B when also in the block):
//   the bridge's zone S+200 -> found; else 6A6520 (far end, near end, the layer, the node, 1);
// - 6A6520: n = (|dx| + |dy|) / 16 + 1, the points i = 0..n ((i far + (n - i) near) / n), the ends on the ground, the others
//   on the layer, each with its node there and in no list: counted, g = its parent's + h to it, f = g + h to the goal, pushed,
//   (flag 1) the next one's parent; 6AB630: a start on a bridge's layer, 6A6520 (B, A, the layer, the start, 0), no gap
//   test; a node on a bridge's layer expands no edge (its zone no edge cell's: 6AB980 looks at the ground's).
//-------------------------------------------------------------------------------------------------
struct Pathfinder::RA3RouteBridgeCtx
{
	std::map<Int, Pathfinder::RA3RouteNode> *nodes;
	std::vector<Pathfinder::RA3RouteHeap> *heap;
	std::set<Int> *closed;
	Int W, WH, gX, gY, gL, cls, s200;
	Bool zoneOn, layersOn, log;
	std::function<Int( Int, Int )> region;
	ObjectID who;
	Bool liveF = FALSE;	// (B4 item 1: ra3HeapLiveFOn, the route search R29's)
};

Bool Pathfinder::ra3RouteSuccess( RA3RouteBridgeCtx &b, Int key, Int &count )
{
	const Int X = m_ra3X0 + (key % b.WH) % b.W, Y = m_ra3Y0 + (key % b.WH) / b.W, L = key / b.WH + 1;
	const Int bx = X / 16, by = Y / 16;
	auto zoneAt = [&]( Int x, Int y ) -> Int { return b.zoneOn ? ra3Zone0( b.cls, x, y ) : b.region( x, y ); };
	const Int z = L >= 2 ? (b.zoneOn ? L - 2 : -L) : zoneAt( X, Y );
	const Bool goalBlock = bx == b.gX / 16 && by == b.gY / 16;
	if (b.log)
		fprintf( stderr, "[g20hpop] f%u %u: %d %d L%d g %d f %d zone %d (S+200 %d) block %d %d\n", TheGameLogic->getFrame(), (unsigned)b.who,
			X, Y, L, (*b.nodes)[key].g, (*b.nodes)[key].f, z, b.s200, bx, by );
	if (goalBlock && (b.zoneOn ? z == b.s200 : L == b.gL))
		return TRUE;
	if (!b.layersOn)
		return FALSE;
	Bool portal = FALSE;
	if (b.zoneOn)
		portal = ra3ZoneBlockPortal( bx, by );
	else
	{
		for (Int y = by * 16; y < by * 16 + 16 && !portal; ++y)
			for (Int x = bx * 16; x < bx * 16 + 16 && !portal; ++x)
			{
				const RA3Cell *gc = ra3Cell( x, y );
				if (gc == nullptr || gc->conn < 2 || gc->conn > 15 || gc->type != 0)
					continue;
				Bridge *br = ra3BridgeOfLayer( gc->conn );
				portal = br == nullptr || br->ra3Gaps().empty();
			}
	}
	if (!portal)
		return FALSE;
	for (Int k = 2; k < 16; ++k)
	{
		const RA3Layer &ly = m_ra3Layer[k];
		if (!ly.on)
			continue;
		Bridge *br = ra3BridgeOfLayer( k );
		if (br != nullptr && !br->ra3Gaps().empty())
			continue;
		Int nx = ly.ax, ny = ly.ay, fx = ly.bx, fy = ly.by;
		if (!(nx / 16 == bx && ny / 16 == by))
		{
			std::swap( nx, fx );
			std::swap( ny, fy );
		}
		if (nx < 0 || ny < 0 || fx < 0 || fy < 0 || nx / 16 != bx || ny / 16 != by)
			continue;
		Bool use = zoneAt( nx, ny ) == z;
		if (!use && fx / 16 == bx && fy / 16 == by)
		{
			std::swap( nx, fx );
			std::swap( ny, fy );
			use = zoneAt( nx, ny ) == z;
		}
		if (!use)
			continue;
		if (b.zoneOn ? k - 2 == b.s200 : k == b.gL)
		{
			if (b.log)
				fprintf( stderr, "[g20hpop]   6AB7B0 layer %d: the goal's (found)\n", k );
			return TRUE;
		}
		if (b.log)
			fprintf( stderr, "[g20hpop]   6AB7B0 layer %d: 6A6520 far %d %d near %d %d\n", k, fx, fy, nx, ny );
		ra3RoutePlace( b, fx, fy, nx, ny, k, key, 1, count );
	}
	return FALSE;
}

void Pathfinder::ra3RoutePlace( RA3RouteBridgeCtx &b, Int fx, Int fy, Int nx, Int ny, Int k, Int parent, Int flag, Int &count )
{
	auto dist = []( Int ax, Int ay, Int bx, Int by ) -> Int
	{
		const Int dx = abs( ax - bx ), dy = abs( ay - by );
		return 10 * (dx > dy ? dx : dy) + 4 * (dx > dy ? dy : dx);
	};
	auto heapLess = [&b]( const RA3RouteHeap &p, const RA3RouteHeap &q )
	{
		if (b.liveF)	// (B4 item 1) the node's f as it is now
			return b.nodes->find( p.idx )->second.f > b.nodes->find( q.idx )->second.f;
		return p.f > q.f;
	};
	const Int D = abs( fx - nx ) + abs( fy - ny ), n = D / 16 + 1;
	Int par = parent;
	for (Int i = 0; i <= n; ++i)
	{
		const Int x = (i * fx + (n - i) * nx) / n, y = ((n - i) * ny + i * fy) / n;
		const Int L = (i == 0 || i == n) ? 1 : k;
		if (!ra3In( x, y ))
			continue;
		const RA3Cell *cl = ra3CellL( L, x, y );
		if (cl == nullptr || cl->layer != L)
			continue;
		const Int key = (L - 1) * b.WH + (y - m_ra3Y0) * b.W + (x - m_ra3X0);
		if (b.nodes->count( key ) != 0 || b.closed->count( key ) != 0)
			continue;
		++count;
		const Int pX = m_ra3X0 + (par % b.WH) % b.W, pY = m_ra3Y0 + (par % b.WH) / b.W;
		const Int g = dist( x, y, pX, pY ) + (*b.nodes)[par].g;
		RA3RouteNode a = { g, g + dist( x, y, b.gX, b.gY ), par, 2 };
		(*b.nodes)[key] = a;
		RA3RouteHeap h = { a.f, key };
		b.heap->push_back( h );
		std::push_heap( b.heap->begin(), b.heap->end(), heapLess );
		if (b.log)
			fprintf( stderr, "[g20hpop]   6A6520 point %d %d L%d g %d f %d parent %d %d\n", x, y, L, a.g, a.f, pX, pY );
		if (flag == 1)
			par = key;
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (e4_r28; IDA round 27 A 1 (4) / section 8 2.5, round 28 A section 4; E1: 6AB980 / 6A6770 gp27.c 7271-7660, 693C20
// 2933-2983, 691730 2984-3083, 68C0C0 7219-7270; E3: trace 20261111T215126Z f24667, the hierarchical search's pops (263, 114)
// g0 f248 -> (263, 111) g30 f260 -> (272, 103) g152 f260, the NORMAL search's last pop f 325 = g 330 - 5) the corridor:
// before the NORMAL search a hierarchical one on blocks of 16 x 16 of Red Alert 3's cells (C18AC0): a node is a cell; its
// expansion looks at its block's four edges (left, right, bottom, top), along each from the edge's middle (block + 7) by
// 0, +1, -1, +2, -2 ... (16 cells on the upright edges, 14 on the others), and pushes the cell across the edge (one a region
// an expansion), g = the parent's + 10 max + 4 min between the two, f = g + the same to the goal; a node in the goal's
// block popped: done. The route: the goal's cell, then that node back to the start (goal first). STAND-IN (68CD90 / 689130
// not exported, r28 A section 4: E0): a block's regions are the 4-connected parts of its cells the unit may stand on
// (ra3G20Gate), numbered from 1 in the order of their first cell (row by row); an edge cell counts for the node only in the
// node's own region (6A6770's 7), and the region across is joined where an open cell meets an open cell (e4_r28: one region
// a block let the route cross a wall inside a block, f10d hiercap). At most 500 pushes (+0x44, as the NORMAL search's) a
// request. Cut (e4_r28; r25 C b4's reading, as HEAD's hierarchical search on our cells: 6ABD90 / 6AB380 / 6AB630): its
// lists kept for the unit (who) and resumed by its extend toward the same goal cell (extend: the request's +164 / +168 go
// on), from the start it had; the route meanwhile from the best node (STAND-IN: the least distance to the goal) back to the
// start, and cut set (the extend at once, 6D9200: ra3TakeHierCut). A route found is kept too: the extends of the request
// take it (6A2350: no hierarchical search while the request has its route, +164); a new request searches afresh.
// (e5_r29) The default (GGC_RA3_ROUTE_RESUME_OLD unset / 1); =0 the original's, ra3G20RouteR29 below
void Pathfinder::ra3G20Route( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
	ObjectID ignore, std::vector<RA3RoutePt> &route, Bool &cut, Int sL, Int gL )
{
	route.clear();
	cut = FALSE;
	const Bool resumeOn = TRUE;	// (e5_r29: run by default, GGC_RA3_ROUTE_RESUME_OLD unset / 1: E4's, with its resume as HEAD's)
	if (m_ra3RouteSaved.size() > 64)
	{
		// (the kept searches of units gone: dropped)
		for (std::map<ObjectID, RA3RouteSave>::iterator it = m_ra3RouteSaved.begin(); it != m_ra3RouteSaved.end(); )
		{
			if (TheGameLogic->findObjectByID( it->first ) == nullptr)
				m_ra3RouteSaved.erase( it++ );
			else
				++it;
		}
	}
	std::map<ObjectID, RA3RouteSave>::iterator sv = m_ra3RouteSaved.find( who );
	if (sv != m_ra3RouteSaved.end() && !(resumeOn && extend && sv->second.gX == gX && sv->second.gY == gY && sv->second.gL == gL))
	{
		m_ra3RouteSaved.erase( sv );	// (a new request, or another goal: afresh)
		sv = m_ra3RouteSaved.end();
	}
	if (sv != m_ra3RouteSaved.end() && sv->second.done)
	{
		route = sv->second.route;	// (the request's route, +164)
		return;
	}
	typedef RA3RouteNode HNode;
	std::map<Int, HNode> nodes;
	const Int W = m_ra3X1 - m_ra3X0 + 1, WH = W * (m_ra3Y1 - m_ra3Y0 + 1);
	auto idxOf = [&]( Int X, Int Y ) -> Int { return (Y - m_ra3Y0) * W + (X - m_ra3X0); };
	auto kX = [&]( Int k ) -> Int { return m_ra3X0 + (k % WH) % W; };
	auto kY = [&]( Int k ) -> Int { return m_ra3Y0 + (k % WH) / W; };
	auto kL = [&]( Int k ) -> Int { return k / WH + 1; };
	const Bool layersOn = ra3LayersActive();	// (e6_r30)
	const Bool zoneOn = ra3Rules4Game() && !ra3ZoneOld();
	const UnsignedInt rsurf = ra3SurfMask( TheGameLogic->findObjectByID( who ) );	// (e7_surf: 696FC0 / 688C70 on Red Alert 3's bits)
	const Int cls = rsurf != 0 ? ra3ZoneClassMask( rsurf ) : ra3ZoneClass( surfaces );
	auto dist = []( Int ax, Int ay, Int bx, Int by ) -> Int
	{
		const Int dx = abs( ax - bx ), dy = abs( ay - by );
		return 10 * (dx > dy ? dx : dy) + 4 * (dx > dy ? dy : dx);
	};
	auto open = [&]( Int X, Int Y ) -> Bool { return ra3In( X, Y ) && ra3G20Gate( X, Y, ignore, surfaces, rsurf ) == 0; };
	// the regions (above): a block's 16 x 16 labels (0: not open), made when first asked; a region's number: block x 256 + label
	std::map<Int, std::vector<UnsignedShort> > labels;
	auto regionAt = [&]( Int X, Int Y ) -> Int
	{
		if (!open( X, Y ))
			return 0;
		const Int bx = X / 16, by = Y / 16, key = by * 4096 + bx;
		std::map<Int, std::vector<UnsignedShort> >::iterator it = labels.find( key );
		if (it == labels.end())
		{
			std::vector<UnsignedShort> lab( 256, 0 );
			UnsignedShort next = 0;
			std::vector<Int> stack;
			static const Int NX[4] = { 1, -1, 0, 0 };
			static const Int NY[4] = { 0, 0, 1, -1 };
			for (Int j = 0; j < 16; ++j)
				for (Int i = 0; i < 16; ++i)
				{
					if (lab[j * 16 + i] != 0 || !open( bx * 16 + i, by * 16 + j ))
						continue;
					lab[j * 16 + i] = ++next;
					stack.push_back( j * 16 + i );
					while (!stack.empty())
					{
						const Int c = stack.back();
						stack.pop_back();
						for (Int q = 0; q < 4; ++q)
						{
							const Int ni = (c & 15) + NX[q], nj = (c >> 4) + NY[q];
							if (ni < 0 || ni > 15 || nj < 0 || nj > 15 || lab[nj * 16 + ni] != 0 || !open( bx * 16 + ni, by * 16 + nj ))
								continue;
							lab[nj * 16 + ni] = next;
							stack.push_back( nj * 16 + ni );
						}
					}
				}
			it = labels.insert( std::make_pair( key, lab ) ).first;
		}
		return key * 256 + (Int)it->second[(Y - by * 16) * 16 + (X - bx * 16)];
	};
	typedef RA3RouteHeap HHeap;
	std::vector<HHeap> heap;
	auto heapLess = []( const HHeap &p, const HHeap &q ) { return p.f > q.f; };
	const Bool resumed = sv != m_ra3RouteSaved.end();
	if (resumed)
	{
		sX = sv->second.sX;
		sY = sv->second.sY;
		sL = sv->second.sL;
	}
	const Int sIdx = (sL - 1) * WH + idxOf( sX, sY );
	const Int gbx = gX / 16, gby = gY / 16;
	std::set<Int> closed;	// (a cell's +21: a node taken off the heap, or an edge cell looked at)
	Int bestIdx = -1, bestH = 0x7FFFFFFF;
	if (resumed)
	{
		nodes.swap( sv->second.nodes );
		heap.swap( sv->second.heap );
		closed.swap( sv->second.closed );
		bestIdx = sv->second.bestIdx;
		bestH = sv->second.bestH;
	}
	else
	{
		HNode s = { 0, dist( sX, sY, gX, gY ), -1, 2 };
		nodes[sIdx] = s;
		HHeap e = { s.f, sIdx };
		heap.push_back( e );
	}
	if (sv != m_ra3RouteSaved.end())
		m_ra3RouteSaved.erase( sv );
	Int count = 0, found = -1;
	// (e6_r30) the bridges and the zones (above, ra3RouteSuccess): S+200, the context; 6AB630: a start on a bridge's layer
	RA3RouteBridgeCtx bctx;
	bctx.nodes = &nodes;
	bctx.heap = &heap;
	bctx.closed = &closed;
	bctx.W = W;
	bctx.WH = WH;
	bctx.gX = gX;
	bctx.gY = gY;
	bctx.gL = gL;
	bctx.cls = cls;
	bctx.zoneOn = zoneOn;
	bctx.layersOn = layersOn;
	bctx.region = regionAt;
	bctx.who = who;
	bctx.s200 = gL >= 2 ? (zoneOn ? gL - 2 : -gL) : (zoneOn ? ra3Zone0( cls, gX, gY ) : regionAt( gX, gY ));
	{
		const char *hl = getenv( "GGC_RA3_G20_HPOPLOG" );	// (diagnosis only: prints)
		bctx.log = hl != nullptr && (UnsignedInt)atoi( hl ) == (UnsignedInt)who;
	}
	if (layersOn && sL >= 2 && sL <= 15 && m_ra3Layer[sL].on && m_ra3Layer[sL].ax >= 0)
		ra3RoutePlace( bctx, m_ra3Layer[sL].bx, m_ra3Layer[sL].by, m_ra3Layer[sL].ax, m_ra3Layer[sL].ay, sL, sIdx, 0, count );
	while (!heap.empty() && found < 0)
	{
		std::pop_heap( heap.begin(), heap.end(), heapLess );
		const Int cur = heap.back().idx;
		heap.pop_back();
		if (closed.count( cur ) != 0)
			continue;
		closed.insert( cur );
		HNode &nd = nodes[cur];
		const Int cX = kX( cur ), cY = kY( cur ), cL = kL( cur );
		if (cur != sIdx && dist( cX, cY, gX, gY ) < bestH)
		{
			bestH = dist( cX, cY, gX, gY );
			bestIdx = cur;
		}
		if ((layersOn || zoneOn) ? ra3RouteSuccess( bctx, cur, count ) : (cX / 16 == gbx && cY / 16 == gby))
		{
			found = cur;
			break;
		}
		const Int bx = cX / 16, by = cY / 16;
		const Int curRegion = cL >= 2 ? -cL : regionAt( cX, cY );	// (0: the start on a cell it may not stand on: any open edge cell counts)
		// (e6_r30, ZONE) the node's zone: the ground's level 0, a bridge's its own (no edge cell's); E4's start on a cell it may
		// not stand on kept (any open edge cell counts)
		const Int curZone = cL >= 2 ? cL - 2 : (zoneOn ? ra3Zone0( cls, cX, cY ) : 0);
		const Bool startExc = cur == sIdx && cL == 1 && !open( cX, cY );
		std::vector<Int> regions;	// (the expansion's list of regions pushed: a7 / a8)
		for (Int i = 0; i < 4 && count < 500; ++i)
		{
			Int ex, ey, ddx, ddy;
			switch (i)
			{
			case 0: ex = 16 * bx; ey = 16 * by + 7; ddx = -1; ddy = 0; break;
			case 1: ex = 16 * bx + 15; ey = 16 * by + 7; ddx = 1; ddy = 0; break;
			case 2: ex = 16 * bx + 7; ey = 16 * by; ddx = 0; ddy = -1; break;
			default: ex = 16 * bx + 7; ey = 16 * by + 15; ddx = 0; ddy = 1; break;
			}
			const Int len = i < 2 ? 16 : 14;
			for (Int k = 1; k <= len; ++k)
			{
				Int off = k >> 1;
				if ((k & 1) != 0)
					off = -off;
				const Int x = i < 2 ? ex : ex + off, y = i < 2 ? ey + off : ey;
				if (!ra3In( x, y ))
					continue;
				const Int eIdx = idxOf( x, y );
				const Bool isStart = cur == sIdx;
				if (eIdx == cur && !isStart)
					continue;
				if (closed.count( eIdx ) != 0 && !isStart)
					continue;
				// 6A6770 (its results: 2 the cell across closed, 3 off the cells, 7 the edge cell not in the parent's
				// region, 6 its region pushed already this expansion, 1 not connected, 8 pushed into the goal's block, 0 pushed)
				Int r;
				const Int ax = x + ddx, ay = y + ddy;
				if (!ra3In( ax, ay ))
					r = 3;
				else if (closed.count( idxOf( ax, ay ) ) != 0)
					r = 2;
				else
				{
					++count;
					const Int region = zoneOn ? ra3Zone0( cls, ax, ay ) : regionAt( ax, ay );
					Bool seen = FALSE;
					for (size_t q = 0; q < regions.size(); ++q)
						if (regions[q] == region)
							seen = TRUE;
					const Bool edgeIn = zoneOn ? (startExc ? open( x, y ) : ra3Zone0( cls, x, y ) == curZone)
						: (curRegion != 0 ? regionAt( x, y ) == curRegion : open( x, y ));
					if (!edgeIn)
						r = 7;
					else if (seen)
						r = 6;
					else if (zoneOn ? !open( ax, ay ) : region == 0)
						r = 1;
					else
					{
						regions.push_back( region );
						const Int aIdx = idxOf( ax, ay );
						const Int g = nd.g + dist( ax, ay, cX, cY );
						HNode a = { g, g + dist( ax, ay, gX, gY ), cur, 2 };
						nodes[aIdx] = a;	// (6A6770 sets g, parent and f whatever the cell had, and pushes it)
						HHeap h = { a.f, aIdx };
						heap.push_back( h );
						std::push_heap( heap.begin(), heap.end(), heapLess );
						r = (ax / 16 == gbx && ay / 16 == gby) ? 8 : 0;
					}
				}
				if (bctx.log && r != 7)	// (diagnosis only: prints)
					fprintf( stderr, "[g20hpop]   edge %d %d -> %d %d: r %d\n", x, y, ax, ay, r );
				if (r != 7 && r != 8)
					closed.insert( eIdx );	// (the edge cell's +21)
			}
		}
		if (count >= 500)
			break;
	}
	m_ra3DiagHier += count;	// (diagnosis only)
	Bool partialRoute = FALSE;
	if (found < 0)
	{
		if (!resumeOn || count < 500 || heap.empty() || bestIdx < 0)
			return;	// (no way: the lists ran out; or the resume off)
		RA3RouteSave &s = m_ra3RouteSaved[who];
		s.gX = gX;
		s.gY = gY;
		s.sX = sX;
		s.sY = sY;
		s.sL = sL;
		s.gL = gL;
		s.bestIdx = bestIdx;
		s.bestH = bestH;
		s.nodes = nodes;
		s.heap = heap;
		s.closed = closed;
		s.done = FALSE;
		cut = TRUE;
		found = bestIdx;
		partialRoute = TRUE;
	}
	std::vector<Int> chain;
	for (Int k = found; k >= 0; k = nodes[k].parent)
		chain.push_back( k );
	// goal first: the goal's cell (a cut search: its best node), then the found node back to the start
	std::vector<std::pair<Int, Int> > pts;
	std::vector<Int> ptsL;	// (e6_r30: each point's layer)
	if (!partialRoute)
	{
		pts.push_back( std::make_pair( gX, gY ) );
		ptsL.push_back( gL );
	}
	else
	{
		pts.push_back( std::make_pair( kX( found ), kY( found ) ) );
		ptsL.push_back( kL( found ) );
	}
	const Bool keepFound = resumeOn && !partialRoute;
	for (size_t q = 0; q < chain.size(); ++q)
	{
		const Int X = kX( chain[q] ), Y = kY( chain[q] );
		if (X != pts.back().first || Y != pts.back().second)
		{
			pts.push_back( std::make_pair( X, Y ) );
			ptsL.push_back( kL( chain[q] ) );
		}
	}
	for (size_t q = 0; q < pts.size(); ++q)
	{
		RA3RoutePt r;
		r.x = (Short)pts[q].first;
		r.y = (Short)pts[q].second;
		r.l = ptsL[q];
		r.z = layersOn ? ra3NodeZ( pts[q].first, pts[q].second, ptsL[q] ) : 0.0f;
		const size_t nx = q + 1 < pts.size() ? q + 1 : q;
		r.px = (Short)pts[nx].first;
		r.py = (Short)pts[nx].second;
		route.push_back( r );
	}
	if (keepFound)
	{
		RA3RouteSave &s = m_ra3RouteSaved[who];
		s.gX = gX;
		s.gY = gY;
		s.sX = sX;
		s.sY = sY;
		s.sL = sL;
		s.gL = gL;
		s.bestIdx = -1;
		s.bestH = 0;
		s.done = TRUE;
		s.route = route;
	}
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (e5_r29; IDA round 29 A 29.1.1, E1 + E2: 6AB980 gp27.c 7271-7518 (6AB986-6AB9D9), 6A6770 7521-7616, 6ABD90
// mx27.c 5777-5893 (6ABDFB-6ABE0D), 6AB380 / 6AB630 / 696CF0 / 6A69E0 ar28.c 3034-3363, 6B4830 gp27.c 11243-11382
// (6B48C5-6B4A67), 696950 3183-3215, 68AA70 / 6A6180 hp29.c 1027-1059) the hierarchical route search as the original's:
// - the request (ours: by the unit who asked; a new request drops what it had) keeps its route (+164), its +169 (1 at
//   first: 69D630), +181 (1; 0 when its start's cell is of type 4: 696CF0, no search) and its record (+196: the lists and
//   the best node). Its extend (6B4830: extend, the same goal cell) runs the search again (v8 = +183 || !+181 || +169;
//   +183 is S+108's, whose writer is not exported: 0, STAND-IN) from the record (+148), else takes the request's route
//   (and the record goes: N+196 is 0);
// - a search: from its own start (an extend's: the unit where it is; 696CF0: the start's cell of type 4 or the goal's
//   cell: no search, no route, +169 = 1); a start not in its lists pushed (6AA8E0: g 0, f = h); a count from 0, cap 500
//   x AI+396; each pop closed (696950); in the goal's block: found (6AE570; STAND-IN: its region test, 68CD90 = the
//   goal's, needs the regions: ZONE, not done; no bridges); else 6AB980: count >= cap with a best node 17 cells or more
//   from the start ((dx^2 + dy^2) >= 289): cut (S+220); else the best node (every node expanded, the start too:
//   (goal - node)^2 < S+216, 1.0e6 at first, strictly), then its four edges with no cap of their own; an edge cell in a
//   list is passed over (but for the start's expansion) and closed when looked at (not 7 / 8, not in a list: STAND-IN, as
//   E4: only a closed one passed over, an open one looked at and closed: with E1's rule test16_9's g1 (E3, the original's
//   route) took another way round, e5_r29 e5f); 6A6770: the
//   cell across off the cells or in a list (open or closed): 2; else counted; then 7 (the edge cell not in the node's
//   region), 6 (its region pushed this expansion: the cell across closed), 1 (not connected: closed), else pushed (g =
//   the parent's + 10 max + 4 min, f = g + the same to the goal; 8 in the goal's block) and its region noted (16 at most);
// - found: the route (the goal's cell, then the node back: 6A69E0), +169 = 0, the record gone; cut: the route to the
//   best node, +169 = 1, the record kept, the extend at once (6D9200: cut, ring 1); the lists out: the route to the best
//   node, +169 = 0, the record kept; no best node: +169 = 0, no route;
// - the count goes into the frame's budget (69B5E0: req+192).
// STAND-INs: the regions (one per 4-connected part of a block's standable cells, as E4: 29.1.6 / ZONE); 689130 (across
// open); the request's state changed as the search runs (the original copies
// N back only when the NORMAL search gives a path).
//-------------------------------------------------------------------------------------------------
void Pathfinder::ra3G20RouteR29( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
	ObjectID ignore, std::vector<RA3RoutePt> &route, RA3RouteOut &out, Int sL, Int gL )
{
	route.clear();
	out.cut = FALSE;
	out.ranV8 = FALSE;
	out.r181 = TRUE;
	if (m_ra3RouteSaved.size() > 64)
	{
		for (std::map<ObjectID, RA3RouteSave>::iterator it = m_ra3RouteSaved.begin(); it != m_ra3RouteSaved.end(); )
		{
			if (TheGameLogic->findObjectByID( it->first ) == nullptr)
				m_ra3RouteSaved.erase( it++ );
			else
				++it;
		}
	}
	Bool v8 = FALSE;
	std::map<ObjectID, RA3RouteSave>::iterator sv = m_ra3RouteSaved.find( who );
	if (sv != m_ra3RouteSaved.end() && !(extend && sv->second.gX == gX && sv->second.gY == gY && sv->second.gL == gL))
	{
		m_ra3RouteSaved.erase( sv );	// (a new request: its own state)
		sv = m_ra3RouteSaved.end();
	}
	if (sv == m_ra3RouteSaved.end())
	{
		RA3RouteSave fresh;
		fresh.gX = gX;
		fresh.gY = gY;
		fresh.sX = sX;
		fresh.sY = sY;
		fresh.sL = sL;
		fresh.gL = gL;
		fresh.bestIdx = -1;
		fresh.bestH = 0;
		fresh.done = FALSE;
		fresh.r169 = TRUE;	// (69D630)
		fresh.r181 = TRUE;
		fresh.hasRecord = FALSE;
		fresh.bestD2 = 1.0e6f;
		sv = m_ra3RouteSaved.insert( std::make_pair( who, fresh ) ).first;
	}
	else
	{
		RA3RouteSave &R0 = sv->second;
		if (R0.r181 && !R0.r169)
		{
			// (6B4830, v8 false) the request's route, no search; N+196 (0) copied back: the record goes
			route = R0.route;
			R0.hasRecord = FALSE;
			R0.nodes.clear();
			R0.heap.clear();
			R0.closed.clear();
			return;
		}
		v8 = TRUE;
	}
	RA3RouteSave &R = sv->second;
	const Int W = m_ra3X1 - m_ra3X0 + 1, WH = W * (m_ra3Y1 - m_ra3Y0 + 1);
	auto idxOf = [&]( Int X, Int Y ) -> Int { return (Y - m_ra3Y0) * W + (X - m_ra3X0); };
	auto kX = [&]( Int k ) -> Int { return m_ra3X0 + (k % WH) % W; };
	auto kY = [&]( Int k ) -> Int { return m_ra3Y0 + (k % WH) / W; };
	auto kL = [&]( Int k ) -> Int { return k / WH + 1; };
	const Bool layersOn = ra3LayersActive();	// (e6_r30)
	const Bool ignoreRouteFix = ra3Rules4Game() && ignore != INVALID_ID &&
		!(GGC_LOGIC_ENV("GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD")[0] == '1');
	const RA3Cell *rawStartCell = layersOn ? ra3CellL( sL, sX, sY ) : ra3Cell( sX, sY );
	const RA3Cell *rawGoalCell = layersOn ? ra3CellL( gL, gX, gY ) : ra3Cell( gX, gY );
	const Bool ignoreStructureInvolved = ignoreRouteFix &&
		((rawStartCell != nullptr && rawStartCell->type == 4 && rawStartCell->owner == ignore) ||
		 (rawGoalCell != nullptr && rawGoalCell->type == 4 && rawGoalCell->owner == ignore));
	const Bool zoneOn = ra3Rules4Game() && !ra3ZoneOld() && !ignoreStructureInvolved;
	const UnsignedInt rsurf = ra3SurfMask( TheGameLogic->findObjectByID( who ) );	// (e7_surf: 696FC0 / 688C70 on Red Alert 3's bits)
	const Int cls = rsurf != 0 ? ra3ZoneClassMask( rsurf ) : ra3ZoneClass( surfaces );
	auto dist = []( Int ax, Int ay, Int bx, Int by ) -> Int
	{
		const Int dx = abs( ax - bx ), dy = abs( ay - by );
		return 10 * (dx > dy ? dx : dy) + 4 * (dx > dy ? dy : dx);
	};
	// 696CF0: the start's cell of type 4 (+181 = 0) or the goal's cell: no search (no callback: no route, +169 = 1, no record)
	const RA3Cell *startCell = rawStartCell;
	const Bool type4 = startCell != nullptr && startCell->type == 4 && !(ignoreRouteFix && startCell->owner == ignore);
	if (type4 || (sX == gX && sY == gY && sL == gL))
	{
		R.r181 = !type4;
		R.r169 = TRUE;
		R.route.clear();
		R.hasRecord = FALSE;
		R.nodes.clear();
		R.heap.clear();
		R.closed.clear();
		out.r181 = R.r181;
		return;
	}
	R.r181 = TRUE;
	out.ranV8 = v8;	// (6AB630 runs: an extend's old path cut after its cursor's next node, 69DB00)
	// (e10_perf; IDA r28 ar28.c 3127-3170, r29 hp29.c 692C40 / 68DAF0, r25 C; E1) 6AB380: the goal's cell (its layer's) of type 4:
	// from the goal point toward the start point (this+20; both to cells truncated, CB11F4 0.05) along 68DAF0's Bresenham the
	// first cell not of type 4 (none off the cells; one of type 2 ends it with none); none: the same toward the goal +160 in x,
	// -160 in x, +160 in y, -160 in y; found: the goal to that cell (Point_times20), else as it was. Only with the four route
	// switches new (ra3FourRouteNew); GGC_RA3_ROUTE_GOAL4_OLD=1: never, as before. (The ai6v6 game: units with a building as
	// their goal object (a house to garrison, an ore node, a refinery) asked for its centre cell and searched the map out)
	if (ra3FourRouteNew() && !ra3RouteGoal4Old())
	{
		auto cellT = [&]( Int X, Int Y ) -> Int
		{
			const RA3Cell *q = layersOn ? ra3CellL( gL, X, Y ) : ra3Cell( X, Y );
			if (q == nullptr)
				return -1;
			if (ignoreRouteFix && q->type == 4 && q->owner == ignore)
				return 0;
			return (Int)q->type;
		};
		if (cellT( gX, gY ) == 4)
		{
			Bool got = FALSE;
			Int nX = gX, nY = gY;
			auto walk = [&]( Real ax0, Real ay0, Real bx0, Real by0 )
			{
				const Int ax = (Int)(ax0 * 0.05f), ay = (Int)(ay0 * 0.05f), bx = (Int)(bx0 * 0.05f), by = (Int)(by0 * 0.05f);
				const Int dx = abs( bx - ax ), dy = abs( by - ay );
				Int n, e, d1, d2, sx1, sy1, sx2 = 1, sy2 = 1;
				if (dx < dy)
				{
					n = dy + 1; d1 = 2 * dx; e = 2 * dx - dy; d2 = 2 * (dx - dy); sx1 = 0; sy1 = 1;
				}
				else
				{
					n = dx + 1; d1 = 2 * dy; e = 2 * dy - dx; d2 = 2 * (dy - dx); sx1 = 1; sy1 = 0;
				}
				if (ax > bx)
				{
					sx1 = -sx1;
					sx2 = -1;
				}
				if (ay > by)
				{
					sy1 = -sy1;
					sy2 = -1;
				}
				Int x = ax, y = ay;
				for (Int i = 0; i < n; ++i)
				{
					const Int ty = cellT( x, y );
					if (ty < 0)
						return;
					if (ty != 4)
					{
						if (ty != 2)
						{
							got = TRUE;
							nX = x;
							nY = y;
						}
						return;
					}
					if (e >= 0)
					{
						e += d2;
						x += sx2;
						y += sy2;
					}
					else
					{
						e += d1;
						x += sx1;
						y += sy1;
					}
				}
			};
			const Coord3D &gp = m_ra3RouteTo, &sp = m_ra3RouteFrom;
			walk( gp.x, gp.y, sp.x, sp.y );
			for (Int k = 0; k < 4 && !got; ++k)
				walk( gp.x, gp.y, gp.x + (k < 2 ? ((k & 1) ? -160.0f : 160.0f) : 0.0f), gp.y + (k >= 2 ? ((k & 1) ? -160.0f : 160.0f) : 0.0f) );
			if (got)
			{
				const Object *lo = TheGameLogic->findObjectByID( who );
				if (lo != nullptr && RA3Push::logs( lo ))
					fprintf( stderr, "[g20] f%u %u: route search: the goal %d %d of type 4 moved to %d %d (6AB380)\n", TheGameLogic->getFrame(),
						(unsigned)who, gX, gY, nX, nY );
				gX = nX;
				gY = nY;
			}
		}
	}
	auto open = [&]( Int X, Int Y ) -> Bool { return ra3In( X, Y ) && ra3G20Gate( X, Y, ignore, surfaces, rsurf ) == 0; };
	std::map<Int, std::vector<UnsignedShort> > labels;
	auto regionAt = [&]( Int X, Int Y ) -> Int
	{
		if (!open( X, Y ))
			return 0;
		const Int bx = X / 16, by = Y / 16, key = by * 4096 + bx;
		std::map<Int, std::vector<UnsignedShort> >::iterator it = labels.find( key );
		if (it == labels.end())
		{
			std::vector<UnsignedShort> lab( 256, 0 );
			UnsignedShort next = 0;
			std::vector<Int> stack;
			static const Int NX[4] = { 1, -1, 0, 0 };
			static const Int NY[4] = { 0, 0, 1, -1 };
			for (Int j = 0; j < 16; ++j)
				for (Int i = 0; i < 16; ++i)
				{
					if (lab[j * 16 + i] != 0 || !open( bx * 16 + i, by * 16 + j ))
						continue;
					lab[j * 16 + i] = ++next;
					stack.push_back( j * 16 + i );
					while (!stack.empty())
					{
						const Int c = stack.back();
						stack.pop_back();
						for (Int q = 0; q < 4; ++q)
						{
							const Int ni = (c & 15) + NX[q], nj = (c >> 4) + NY[q];
							if (ni < 0 || ni > 15 || nj < 0 || nj > 15 || lab[nj * 16 + ni] != 0 || !open( bx * 16 + ni, by * 16 + nj ))
								continue;
							lab[nj * 16 + ni] = next;
							stack.push_back( nj * 16 + ni );
						}
					}
				}
			it = labels.insert( std::make_pair( key, lab ) ).first;
		}
		return key * 256 + (Int)it->second[(Y - by * 16) * 16 + (X - bx * 16)];
	};
	typedef RA3RouteNode HNode;
	typedef RA3RouteHeap HHeap;
	std::map<Int, HNode> nodes;
	std::vector<HHeap> heap;
	std::set<Int> closed;
	const Bool liveF = ra3HeapLiveFOn();	// (B4 item 1)
	auto heapLess = [&nodes, liveF]( const HHeap &p, const HHeap &q )
	{
		if (liveF)	// (B4 item 1) the node's f as it is now
			return nodes.find( p.idx )->second.f > nodes.find( q.idx )->second.f;
		return p.f > q.f;
	};
	Int bestIdx = -1;
	Real bestD2 = 1.0e6f;	// (S+216: 0x49742400)
	if (v8 && R.hasRecord)
	{
		// 6AB380: the record's open list (made a heap again), closed list and best node
		nodes.swap( R.nodes );
		heap.swap( R.heap );
		closed.swap( R.closed );
		std::make_heap( heap.begin(), heap.end(), heapLess );
		bestIdx = R.bestIdx;
		if (bestIdx >= 0)
		{
			const Int bX = kX( bestIdx ), bY = kY( bestIdx );
			bestD2 = (Real)(gY - bY) * (Real)(gY - bY) + (Real)(gX - bX) * (Real)(gX - bX);
		}
	}
	R.hasRecord = FALSE;
	R.nodes.clear();
	R.heap.clear();
	R.closed.clear();
	auto inList = [&]( Int k ) -> Bool { return nodes.count( k ) != 0 || closed.count( k ) != 0; };	// (+21 != 0)
	const Bool edgeOpen = ra3EdgeOpenOn();	// (the edge-loop package: see the edge loop)
	const Bool edgeStop = ra3EdgeStopOn();
	const Bool edgeStartList = ra3EdgeStartListOn();
	const Bool zoneLink = ra3ZoneLinkOn();	// (B4 item 2)
	// (B4 item 4) a human player's unit: the playable rectangle in cells (a cell outside: no overlap)
	Bool edgePlayable = FALSE;
	Int pX0 = 0, pY0 = 0, pX1 = -1, pY1 = -1;
	if (ra3EdgePlayableOn() && TheTerrainLogic != nullptr)
	{
		const Object *po = TheGameLogic->findObjectByID( who );
		const Player *pp = po != nullptr ? po->getControllingPlayer() : nullptr;
		if (pp != nullptr && pp->getPlayerType() == PLAYER_HUMAN)
		{
			Region3D ext;
			TheTerrainLogic->getExtent( &ext );
			edgePlayable = TRUE;
			pX0 = (Int)floorf( ext.lo.x * 0.05f );
			pY0 = (Int)floorf( ext.lo.y * 0.05f );
			pX1 = (Int)ceilf( ext.hi.x * 0.05f ) - 1;
			pY1 = (Int)ceilf( ext.hi.y * 0.05f ) - 1;
		}
	}
	const Int sIdx = (sL - 1) * WH + idxOf( sX, sY );
	const Int gbx = gX / 16, gby = gY / 16;
	if (!inList( sIdx ))
	{
		// 6AA8E0: the start pushed (g 0, no parent), f = h ((B4 item 1) pushed with f 0, f = h after)
		HNode s = { 0, liveF ? 0 : dist( sX, sY, gX, gY ), -1, 2 };
		nodes[sIdx] = s;
		HHeap e = { s.f, sIdx };
		heap.push_back( e );
		std::push_heap( heap.begin(), heap.end(), heapLess );
		if (liveF)
			nodes[sIdx].f = dist( sX, sY, gX, gY );
	}
	else if (nodes.count( sIdx ) != 0)
		nodes[sIdx].f = dist( sX, sY, gX, gY );	// (6AA8E0's f = h on a node in a list; its heap place not changed)
	const Int cap = (Int)(500 * 1.0f);	// (68A720: 500 x AI+396 = 1.0)
	Int count = 0, found = -1;
	Bool cut = FALSE;
	// (e6_r30) the bridges and the zones (ra3RouteSuccess): S+200, the context; 6AB630: a start on a bridge's layer
	RA3RouteBridgeCtx bctx;
	bctx.nodes = &nodes;
	bctx.heap = &heap;
	bctx.closed = &closed;
	bctx.W = W;
	bctx.WH = WH;
	bctx.gX = gX;
	bctx.gY = gY;
	bctx.gL = gL;
	bctx.cls = cls;
	bctx.zoneOn = zoneOn;
	bctx.layersOn = layersOn;
	bctx.region = regionAt;
	bctx.who = who;
	bctx.liveF = liveF;
	bctx.s200 = gL >= 2 ? (zoneOn ? gL - 2 : -gL) : (zoneOn ? ra3Zone0( cls, gX, gY ) : regionAt( gX, gY ));
	{
		const char *hl = getenv( "GGC_RA3_G20_HPOPLOG" );	// (diagnosis only: prints)
		bctx.log = hl != nullptr && (UnsignedInt)atoi( hl ) == (UnsignedInt)who;
	}
	if (layersOn && sL >= 2 && sL <= 15 && m_ra3Layer[sL].on && m_ra3Layer[sL].ax >= 0)
		ra3RoutePlace( bctx, m_ra3Layer[sL].bx, m_ra3Layer[sL].by, m_ra3Layer[sL].ax, m_ra3Layer[sL].ay, sL, sIdx, 0, count );
	while (!heap.empty() && found < 0)
	{
		std::pop_heap( heap.begin(), heap.end(), heapLess );
		const Int cur = heap.back().idx;
		heap.pop_back();
		if (closed.count( cur ) != 0)
			continue;
		closed.insert( cur );	// (696950)
		const Int cX = kX( cur ), cY = kY( cur ), cL = kL( cur );
		if ((layersOn || zoneOn) ? ra3RouteSuccess( bctx, cur, count ) : (cX / 16 == gbx && cY / 16 == gby))
		{
			found = cur;	// (6AE570)
			break;
		}
		// 6AB980: the cap, then the best node
		if (count >= cap && bestIdx >= 0)
		{
			const Int bX = kX( bestIdx ), bY = kY( bestIdx );
			if ((sY - bY) * (sY - bY) + (sX - bX) * (sX - bX) >= 289)
			{
				cut = TRUE;
				break;
			}
		}
		{
			const Real d2 = (Real)(gY - cY) * (Real)(gY - cY) + (Real)(gX - cX) * (Real)(gX - cX);
			if (bestD2 > d2)
			{
				bestIdx = cur;
				bestD2 = d2;
			}
		}
		const HNode nd = nodes[cur];
		const Int bx = cX / 16, by = cY / 16;
		const Int curRegion = cL >= 2 ? -cL : regionAt( cX, cY );
		const Int curZone = cL >= 2 ? cL - 2 : (zoneOn ? ra3Zone0( cls, cX, cY ) : 0);	// (e6_r30, ZONE)
		const Bool startExc = cur == sIdx && cL == 1 && !open( cX, cY );
		Int regions[16];
		Int nRegions = 0;
		const Bool isStart = cur == sIdx;
		for (Int i = 0; i < 4; ++i)
		{
			Int ex, ey, ddx, ddy;
			switch (i)
			{
			case 0: ex = 16 * bx; ey = 16 * by + 7; ddx = -1; ddy = 0; break;
			case 1: ex = 16 * bx + 15; ey = 16 * by + 7; ddx = 1; ddy = 0; break;
			case 2: ex = 16 * bx + 7; ey = 16 * by; ddx = 0; ddy = -1; break;
			default: ex = 16 * bx + 7; ey = 16 * by + 15; ddx = 0; ddy = 1; break;
			}
			const Int len = i < 2 ? 16 : 14;
			for (Int k = 1; k <= len; ++k)
			{
				Int off = k >> 1;
				if ((k & 1) != 0)
					off = -off;
				const Int x = i < 2 ? ex : ex + off, y = i < 2 ? ey + off : ey;
				if (!ra3In( x, y ))
					continue;
				const Int eIdx = idxOf( x, y );
				// (the edge-loop package, GGC_RA3_EDGE_STOP_OLD; R33-01, E2: 6ABC53 / 6ABC59 the edge cell is the node's own, 6ABC69
				// not the start -> 6ABD5B / 6ABD65, the side + 1; E3: r33sim's F2 4th pop counts 155 with it, the original's 155, ours 161
				// without) the expanded node's own cell ends this whole edge (the start's goes on). =1: only that cell skipped, as before
				if (eIdx == cur && !isStart)
				{
					if (edgeStop)
						break;
					continue;
				}
				// (the edge-loop package, GGC_RA3_EDGE_OPEN_OLD; R33-05, E2: 6A6180 sets +21 = 2 on the node it pushes (6A618F; the
				// start 6AA919, the seeds 6A61A0, the resume 6A6C30 too), 6ABC6F-6ABC83 skip an edge cell whose +21 != 0, the start's
				// expansion excepted; E3: the original's route searches of F2 983, T6 998 / 1035 and test19-1 983 all pop (63,87) at
				// their 7th-9th pop, a node pushed earlier and an edge cell of a later expansion) a node in a list (open too) is no edge
				// cell: skipped, not closed, not counted. =1: only a closed one skipped, as before
				if ((closed.count( eIdx ) != 0 || (edgeOpen && nodes.count( eIdx ) != 0)) && !isStart)
					continue;
				// (B4 item 4, GGC_RA3_EDGE_PLAYABLE_OLD; E2 6ABC89-6ABCDA) a human player's unit: an edge cell outside the playable
				// rectangle is closed (not in a list), not counted, the next cell (STAND-INs: see ra3EdgePlayableOn)
				if (edgePlayable && (x < pX0 || x > pX1 || y < pY0 || y > pY1))
				{
					if (!inList( eIdx ))
						closed.insert( eIdx );
					continue;
				}
				Int r;
				const Int ax = x + ddx, ay = y + ddy;
				const Int aIdx = ra3In( ax, ay ) ? idxOf( ax, ay ) : -1;
				if (aIdx < 0)
					r = 2;	// (693DE0: no node)
				else if (inList( aIdx ))
					r = 2;
				else
				{
					++count;
					const Int region = zoneOn ? ra3Zone0( cls, ax, ay ) : regionAt( ax, ay );
					Bool seen = FALSE;
					for (Int q = 0; q < nRegions; ++q)
						if (regions[q] == region)
							seen = TRUE;
					const Bool edgeIn = zoneOn ? (startExc ? open( x, y ) : ra3Zone0( cls, x, y ) == curZone)
						: (curRegion != 0 ? regionAt( x, y ) == curRegion : open( x, y ));
					if (!edgeIn)
						r = 7;
					else if (seen)
					{
						closed.insert( aIdx );	// (68AA70)
						r = 6;
					}
					else if (zoneOn ? (zoneLink ? !ra3Link689130( cls, ra3Cell( x, y ), ra3Cell( ax, ay ) ) : !open( ax, ay ))
						: region == 0)	// ((B4 item 2) 689130, GGC_RA3_ZONE_LINK_OLD)
					{
						closed.insert( aIdx );	// (689130 no: 68AA70)
						r = 1;
					}
					else
					{
						if (nRegions < 16)
							regions[nRegions++] = region;
						const Int g = nd.g + dist( ax, ay, cX, cY );
						HNode a = { g, g + dist( ax, ay, gX, gY ), cur, 2 };
						nodes[aIdx] = a;
						HHeap h = { a.f, aIdx };
						heap.push_back( h );
						std::push_heap( heap.begin(), heap.end(), heapLess );
						r = (ax / 16 == gbx && ay / 16 == gby) ? 8 : 0;
					}
				}
				// (the edge-loop package, GGC_RA3_EDGE_STARTLIST_OLD; R33-05, E2 6ABD13-6ABD1D: the edge cell is closed only when its
				// +21 == 0 and +0x1C == 0) only the start's expansion gets here with an edge cell in a list (the others skipped it above,
				// with GGC_RA3_EDGE_OPEN_OLD unset): it stays as it is. =1: closed, as before
				if (r != 7 && r != 8 && !(edgeStartList && inList( eIdx )))
					closed.insert( eIdx );	// (the edge cell's +21 = 1)
			}
		}
	}
	m_ra3FrameCount += count * RA3_BLOCK_COUNT;	// (69B5E0: req+192 += S+100; the frame's budget)
	m_ra3DiagHier += count;	// (diagnosis only)
	{
		const Object *lo = TheGameLogic->findObjectByID( who );
		if (lo != nullptr && RA3Push::logs( lo ))
			fprintf( stderr, "[g20] f%u %u: route search (%s) from %d %d: %s, count %d, heap %d, best %d %d\n", TheGameLogic->getFrame(),
				(unsigned)who, v8 ? "the extend's, again" : "new", sX, sY, found >= 0 ? "found" : (cut ? "cut" : "out"), count,
				(int)heap.size(), bestIdx >= 0 ? kX( bestIdx ) : -1, bestIdx >= 0 ? kY( bestIdx ) : -1 );
	}
	Int end = found;
	if (found >= 0)
		R.r169 = FALSE;	// (6A69E0: +168 = +169 = 0, the record gone)
	else
	{
		R.r169 = cut;	// (6ABD90: +169 = S+220)
		if (bestIdx < 0)
		{
			R.route.clear();
			return;
		}
		end = bestIdx;
		R.hasRecord = TRUE;
		R.bestIdx = bestIdx;
		R.bestD2 = bestD2;
		R.nodes.swap( nodes );
		R.heap.swap( heap );
		R.closed.swap( closed );
		out.cut = cut;
	}
	// the route (6A5550, mx27.c 5896-6002), goal first: the chain's nodes (found: the goal's cell, its parent the found node
	// unless it is that cell: 6A69E0; else the best node), each back to the root; a node after the first whose block the one
	// before reaches in a step (the one before stepped one cell toward the node's block on each axis) gets 6A1DB0's points
	// inside its block (hp29.c 31-280): from that stepped cell (a5) to the node (a6), both in its region: the straight walk
	// (a step on each axis at once) staying in the region -> the node alone; else a best-first search in the node's block
	// from the node (8 neighbours, x -1 0 1 by y -1 0 1, x 0 without y 0; each marked once; the region's pushed; the
	// heap's key -1 - d^2 to a5 above x, y) until a5: the cells from a5's parent back to the node; none: the node alone.
	// (A cell off the cells or the two in other regions: the node alone.) Its points' heights: 68D0F0's at their centres.
	std::vector<std::pair<Int, Int> > chain;
	std::vector<Int> chainL;	// (e6_r30: each point's layer)
	if (found >= 0 && !(kX( found ) == gX && kY( found ) == gY))
	{
		chain.push_back( std::make_pair( gX, gY ) );
		chainL.push_back( gL );
	}
	const std::map<Int, HNode> &chainNodes = found >= 0 ? nodes : R.nodes;
	for (Int k = end; k >= 0; )
	{
		chain.push_back( std::make_pair( kX( k ), kY( k ) ) );
		chainL.push_back( kL( k ) );
		std::map<Int, HNode>::const_iterator it = chainNodes.find( k );
		k = it != chainNodes.end() ? it->second.parent : -1;
	}
	std::vector<std::pair<Int, Int> > pts;
	// (e6_r30, ZONE: 6A1DB0's region the zones' level 0, 68CD90)
	auto reg0 = [&]( Int x, Int y ) -> Int { return zoneOn ? ra3Zone0( cls, x, y ) : regionAt( x, y ); };
	auto inBlock = [&]( Int ax, Int ay, Int nX, Int nY )
	{
		if (!ra3In( ax, ay ) || !ra3In( nX, nY ))
		{
			pts.push_back( std::make_pair( nX, nY ) );
			return;
		}
		const Int reg = reg0( ax, ay );
		if ((!zoneOn && reg == 0) || reg0( nX, nY ) != reg)
		{
			pts.push_back( std::make_pair( nX, nY ) );
			return;
		}
		Int cx = ax, cy = ay;
		Bool left = FALSE;
		while (cx != nX || cy != nY)
		{
			cx += cx < nX ? 1 : (cx > nX ? -1 : 0);
			cy += cy < nY ? 1 : (cy > nY ? -1 : 0);
			if (reg0( cx, cy ) != reg)
			{
				left = TRUE;
				break;
			}
		}
		if (!left)
		{
			pts.push_back( std::make_pair( nX, nY ) );
			return;
		}
		const Int ox = nX - nX % 16, oy = nY - nY % 16;
		UnsignedShort seen[16];
		for (Int q = 0; q < 16; ++q)
			seen[q] = 0;
		Int par[256];
		for (Int q = 0; q < 256; ++q)
			par[q] = -1;
		std::vector<Int> bh;
		bh.push_back( (Int)(((UnsignedInt)(nX - ox) << 8) | (UnsignedInt)(nY - oy)) );
		seen[nX - ox] |= (UnsignedShort)(1 << (nY - oy));
		Bool reached = FALSE;
		while (!bh.empty())
		{
			std::pop_heap( bh.begin(), bh.end() );
			const Int e = bh.back();
			bh.pop_back();
			const Int ix = (e >> 8) & 0xFF, iy = e & 0xFF;
			if (ix + ox == ax && iy + oy == ay)
			{
				reached = TRUE;
				break;
			}
			for (Int dx = -1; dx <= 1; ++dx)
				for (Int dy = -1; dy <= 1; dy += (dx != 0 ? 1 : 2))
				{
					const Int jx = ix + dx, jy = iy + dy;
					if (jx < 0 || jy < 0 || jx > 15 || jy > 15 || !ra3In( jx + ox, jy + oy ) || (seen[jx] & (1 << jy)) != 0)
						continue;
					seen[jx] |= (UnsignedShort)(1 << jy);
					if (reg0( jx + ox, jy + oy ) != reg)
						continue;
					par[jx * 16 + jy] = ix * 16 + iy;
					const Int ddx = jx + ox - ax, ddy = jy + oy - ay;
					const Int key = -1 - ddy * ddy - ddx * ddx;
					bh.push_back( (Int)(((UnsignedInt)key << 16) | ((UnsignedInt)jx << 8) | (UnsignedInt)jy) );
					std::push_heap( bh.begin(), bh.end() );
				}
		}
		if (!reached)
		{
			pts.push_back( std::make_pair( nX, nY ) );
			return;
		}
		for (Int c = (ax - ox) * 16 + (ay - oy); c != (nX - ox) * 16 + (nY - oy) && par[c] >= 0; )
		{
			c = par[c];
			pts.push_back( std::make_pair( ox + c / 16, oy + c % 16 ) );
		}
	};
	std::vector<Int> ptsL;
	for (size_t q = 0; q < chain.size(); ++q)
	{
		const Int X = chain[q].first, Y = chain[q].second;
		const size_t before = pts.size();
		if (q == 0)
			pts.push_back( chain[q] );
		else
		{
			Int sx = chain[q - 1].first, sy = chain[q - 1].second;
			if (sx / 16 < X / 16) ++sx; else if (sx / 16 > X / 16) --sx;
			if (sy / 16 < Y / 16) ++sy; else if (sy / 16 > Y / 16) --sy;
			if (sx / 16 == X / 16 && sy / 16 == Y / 16 && chainL[q] == 1 && chainL[q - 1] == 1)	// (6A5550: both on the ground)
				inBlock( sx, sy, X, Y );
			else
				pts.push_back( chain[q] );
		}
		for (size_t p = before; p < pts.size(); ++p)
			ptsL.push_back( p + 1 == pts.size() ? chainL[q] : 1 );
	}
	for (size_t q = 0; q < pts.size(); ++q)
	{
		RA3RoutePt r;
		r.x = (Short)pts[q].first;
		r.y = (Short)pts[q].second;
		r.l = ptsL[q];
		r.z = layersOn ? ra3NodeZ( pts[q].first, pts[q].second, ptsL[q] ) : 0.0f;
		const size_t nx = q + 1 < pts.size() ? q + 1 : q;
		r.px = (Short)pts[nx].first;
		r.py = (Short)pts[nx].second;
		route.push_back( r );
	}
	R.route = route;
}

// 691730: the distance (in cells) from (X, Y) to the route near the progress prog (the segments from (n - (prog >> 6) - 2)
// to (n - (prog >> 6) + 1), within [0, n - 2]), and prog the nearest one's: (n - k) x 64 + its fraction x 64; n < 2: 0, prog kept
static double ra3RouteDist( const std::vector<Pathfinder::RA3RoutePt> &r, Int X, Int Y, UnsignedShort &prog,
	Int *nearX = nullptr, Int *nearY = nullptr )	// ((B4 item 3) double: 691730's x87 sqrt; callers that kept a Real round it)
{
	const Int n = (Int)r.size();
	if (n < 2)
		return 0.0f;
	const Int v5 = n - (Int)(prog >> 6);
	Int a = v5 - 2, b = v5 + 1;
	if (a >= 0) { if (a >= n - 1) a = n - 2; } else a = 0;
	if (b >= 0) { if (b >= n - 1) b = n - 2; } else b = 0;
	float best = 3.4028235e38f;
	const float px = (float)X, py = (float)Y;
	for (Int k = a; k <= b; ++k)
	{
		const float sx = (float)r[k].px, sy = (float)r[k].py;
		const float ex = (float)r[k].x - sx, ey = (float)r[k].y - sy;
		const float l2 = ey * ey + ex * ex;
		if (l2 == 0.0f)
			continue;
		const double inv = 1.0 / sqrt( (double)l2 );
		const float invf = (float)inv;
		const float ux = ex * invf, uy = ey * invf;
		float proj = (py - sy) * uy + (px - sx) * ux;
		const float len = (float)(1.0 / inv);
		if (proj < 0.0f)
			proj = 0.0f;
		else if (proj > len)
			proj = len;
		const float qy = uy * proj + sy, qx = ux * proj + sx;
		const float d2 = (qy - py) * (qy - py) + (qx - px) * (qx - px);
		if (best > d2)
		{
			prog = (UnsignedShort)((((UnsignedShort)n - (UnsignedShort)k) << 6) - (Int)((proj / len) * -64.0f));
			best = d2;
			if (nearX != nullptr)
			{
				*nearX = (Int)qx;	// (e5_r29: 691730's a4, the near point truncated)
				*nearY = (Int)qy;
			}
		}
	}
	return sqrt( (double)best );
}

// 68C0C0: the start's progress: (n - the index of the route point nearest it) x 64 (n < 2: 0)
// (e6_r30; r30 A B6 7, r29 A 29.1.5) zOn (the bridges' layers): among the points whose height is within 20 of the start
// node's (z) only (none: the first, 0)
static UnsignedShort ra3RouteStartProg( const std::vector<Pathfinder::RA3RoutePt> &r, Int X, Int Y, Bool zOn = FALSE, Real z = 0.0f )
{
	const Int n = (Int)r.size();
	if (n < 2)
		return 0;
	Int best = 0x7FFFFFFF, bi = 0;
	for (Int k = 0; k < n; ++k)
	{
		if (zOn && fabs( r[k].z - z ) > 20.0f)
			continue;
		const Int dx = r[k].x - X, dy = r[k].y - Y, d = dx * dx + dy * dy;
		if (d < best)
		{
			best = d;
			bi = k;
		}
	}
	return (UnsignedShort)((n - bi) << 6);
}

// (6AA960, A 2) the NORMAL search on Red Alert 3's cells, then its path (69A070) and the optimizer (mode 0)
Path *Pathfinder::ra3Grid20Search( Object *obj, LocomotorSurfaceTypeMask surfaces, const Coord3D *from, const Coord3D *to,
	Bool &partial )
{
	partial = FALSE;
	m_ra3G20NoProgress = FALSE;
	m_ra3G20NoBest = 0;	// (the pathfinding small package: set below when no best cell)
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int W = m_ra3X1 - m_ra3X0 + 1, H = m_ra3Y1 - m_ra3Y0 + 1;
	if (W <= 0 || H <= 0)
		return nullptr;
	const Int sX = ra3G20CellOf( from->x, odd ), sY = ra3G20CellOf( from->y, odd );
	Int gX = odd ? (Int)(to->x * 0.05f) : (Int)((to->x + 10.0f) * 0.05f);
	Int gY = odd ? (Int)(to->y * 0.05f) : (Int)((to->y + 10.0f) * 0.05f);
	if (!ra3In( sX, sY ) || !ra3In( gX, gY ))
		return nullptr;
	Coord3D toG = *to;	// (e10_perf: 6B1820 may back it off, below)
	// OpenCNC (e6_r30; IDA round 30 A B6 1-2, _p1 30.1.3 (4)-(5)) the bridges' layers (ra3LayersActive; GGC_RA3_G20_LAYERS_OLD=1:
	// none): a node of layer L at (X, Y) is key (L - 1) x W x H + the ground's index, only where 544720 + 693DE0's cell is of
	// layer L (the layer's sub-grid cell, not 5); every neighbour on the node's own layer. The start's and the goal's layers by
	// 85F8C0 (their points' heights); their cells not of those layers: the preparation fails (69B5E0 0: no success, no
	// failure; 6B4160 hands the request no path)
	const Bool layersOn = ra3LayersActive();
	const Int WH = W * H;
	const Int nL = layersOn ? m_ra3MaxL : 1;
	const Int sL = layersOn ? ra3PointLayer( *from ) : 1;
	const Int gL = layersOn ? ra3PointLayer( *to ) : 1;
	if (layersOn)
	{
		const RA3Cell *sc = sL <= nL ? ra3CellL( sL, sX, sY ) : nullptr;
		const RA3Cell *gc = gL <= nL ? ra3CellL( gL, gX, gY ) : nullptr;
		if (sc == nullptr || sc->layer != sL || gc == nullptr || gc->layer != gL)
		{
			if (RA3Push::logs( obj ))
				fprintf( stderr, "[g20] f%u %u: the preparation failed: start %d %d layer %d, goal %d %d layer %d (no cell there)\n",
					TheGameLogic->getFrame(), (unsigned)obj->getID(), sX, sY, sL, gX, gY, gL );
			return nullptr;
		}
	}
	auto kX = [&]( Int k ) -> Int { return m_ra3X0 + (k % WH) % W; };
	auto kY = [&]( Int k ) -> Int { return m_ra3Y0 + (k % WH) / W; };
	auto kL = [&]( Int k ) -> Int { return k / WH + 1; };
	if ((Int)m_ra3G20Nodes.size() != WH * nL)
	{
		m_ra3G20Nodes.assign( (size_t)WH * (size_t)nL, RA3G20Node() );
		for (size_t k = 0; k < m_ra3G20Nodes.size(); ++k)
		{
			m_ra3G20Nodes[k].state = 0;
			m_ra3G20Nodes[k].mark = 0;
		}
	}
	for (size_t k = 0; k < m_ra3G20Touched.size(); ++k)
	{
		RA3G20Node &z = m_ra3G20Nodes[(size_t)m_ra3G20Touched[k]];
		z.state = 0;
		z.mark = 0;
	}
	m_ra3G20Touched.clear();
	m_ra3G20Heap.clear();
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const UnsignedInt rsurf = ra3SurfMask( obj );	// (e7_surf: 696FC0 with Red Alert 3's bits)
	{
		static Bool s_dumped = FALSE;
		const char *dumpEnv = getenv( "GGC_RA3_G20_CELLDUMP" );
		Int bx0, by0, bx1, by1;
		if (!s_dumped && dumpEnv != nullptr && sscanf( dumpEnv, "%d,%d,%d,%d", &bx0, &by0, &bx1, &by1 ) == 4)
		{
			s_dumped = TRUE;
			for (Int y = by1; y >= by0; --y)
			{
				fprintf( stderr, "[g20cells] %3d:", y );
				for (Int x = bx0; x <= bx1; ++x)
				{
					const RA3Cell *c = ra3Cell( x, y );
					const Int g = c != nullptr ? ra3G20Gate( x, y, ignore, surfaces, ra3SurfMask( obj ) ) : 9;
					fprintf( stderr, " %c%c", c == nullptr ? '?' : (char)('0' + c->type), g != 0 ? '#' : ((c->flags & RA3_CELL_PINCHED) != 0 ? 'p' : '.') );
				}
				fprintf( stderr, "\n" );
			}
		}
	}
	auto idxOf = [&]( Int X, Int Y ) -> Int { return (Y - m_ra3Y0) * W + (X - m_ra3X0); };
	auto keyOf = [&]( Int X, Int Y, Int L ) -> Int { return (L - 1) * WH + (Y - m_ra3Y0) * W + (X - m_ra3X0); };
	auto hOf = [&]( Int X, Int Y ) -> Int
	{
		const Int dx = abs( X - gX ), dy = abs( Y - gY );
		return 10 * (dx > dy ? dx : dy) + 4 * (dx > dy ? dy : dx);	// 693C20's base
	};
	// (e4_r28; r27 A 2.5, E1 693C20 / 691730 / 68C0C0) the corridor: the hierarchical route (ra3G20Route) and 693C20's term:
	// the node's progress first its parent's, then 691730's; d (cells) above 10: + (d - 10) x 100; d (or d - 10 above 10) up
	// to 3 and the parent's progress below the node's: - 5. GGC_RA3_CORRIDOR_OLD=1: no route, the base alone (as before)
	// (e5_r29) the route search: E4's (ra3G20Route) by default; GGC_RA3_ROUTE_RESUME_OLD=0 the original's (ra3G20RouteR29)
	std::vector<RA3RoutePt> route;
	Bool routeCut = FALSE;
	RA3RouteOut routeOut;
	routeOut.cut = FALSE;
	routeOut.ranV8 = FALSE;
	routeOut.r181 = TRUE;
	if (!ra3PinchEnv( GGC_LOGIC_ENV("GGC_RA3_CORRIDOR_OLD") ))
	{
		if (ra3RouteResumeOld())
			ra3G20Route( obj->getID(), m_ra3SeedPath != nullptr, sX, sY, gX, gY, surfaces, ignore, route, routeCut, sL, gL );	// (an extend: seeded)
		else
		{
			m_ra3RouteFrom = *from;	// (e10_perf: 6AB380's this+20 / +32)
			m_ra3RouteTo = *to;
			ra3G20RouteR29( obj->getID(), m_ra3SeedPath != nullptr, sX, sY, gX, gY, surfaces, ignore, route, routeOut, sL, gL );
			routeCut = routeOut.cut;
		}
	}
	if (routeCut)
		m_ra3HierCutFor = obj->getID();	// (e4_r28) the route search cut and kept: the extend at once (6D9200, ra3TakeHierCut)
	// (e10_perf; IDA r27 gp27.c 16649-16752, r29 A 29.1.1 (4); E1) 6B1820, the NORMAL search's preparation: the goal point it may
	// get to from the start (Point_findChain's codes 0 / 3 / 8 / 9; STAND-IN: "in reach" does not ask the zones, only the point's
	// cell on the cells and through the ground gate: Point_findChain's body (6AF3A0) is not exported (a round 31 question), and
	// our level-1 zones took the cell (121,114) and the start for unconnected at a diagonal cliff band (powers4 line 56, unit
	// 985; DEFERRED), so no zones) stays; else back toward the start 20 a step, at most
	// min(-1 - (int)(d x -0.05), 5 x (req+152 + 1)) steps (d the 2-D distance), the first such point the goal (its height kept);
	// none: the search runs only when 20 x req+152 <= d, else the preparation fails (no path). Only with the four route
	// switches new (ra3FourRouteNew); GGC_RA3_G20_GOALBACK_OLD=1: never, as before
	if (ra3FourRouteNew() && !ra3G20GoalBackOld())
	{
		// (S1, e22_reach; IDA round 31 A _p3 (4), r27 gp27.c 16678-16752, the coordinator 11-15) "in reach" is Point_findChain +
		// 68B050 (ra3PointFindChain), after 68CC50; the probes backing off with no ignore (0), the goal's with the request's.
		// GGC_RA3_REACH_ZONES_OLD=1: as before (the cell on the grid and through the gate, s_gx2)
		const Bool reachZones = !ra3ReachZonesOld() && ra3Rules4Game();
		Coord3D fromC = *from;
		if (reachZones)
		{
			const Real cx = toG.x, cy = toG.y;
			ra3Clip68CC50( fromC, toG );
			if (toG.x != cx || toG.y != cy)
			{
				gX = odd ? (Int)(toG.x * 0.05f) : (Int)((toG.x + 10.0f) * 0.05f);
				gY = odd ? (Int)(toG.y * 0.05f) : (Int)((toG.y + 10.0f) * 0.05f);
			}
		}
		static const Bool s_diagReach = getenv( "GGC_DIAG_REACH" ) != nullptr;	// (diagnosis only: prints)
		auto reach = [&]( Real px, Real py, Bool backing ) -> Bool
		{
			if (reachZones)
			{
				Coord3D p = toG;
				p.x = px;
				p.y = py;
				Int det = 0;
				const Int code = ra3PointFindChain( obj, fromC, p, nullptr, backing ? INVALID_ID : ignore, &det );
				if (s_diagReach)
					fprintf( stderr, "[reach] f%u %u site %d code %d detail %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
						backing ? 2 : 1, code, det );
				return ra3FindChainReached( code, obj );
			}
			const Int X = odd ? (Int)(px * 0.05f) : (Int)((px + 10.0f) * 0.05f);
			const Int Y = odd ? (Int)(py * 0.05f) : (Int)((py + 10.0f) * 0.05f);
			return ra3In( X, Y ) && ra3G20Gate( X, Y, ignore, surfaces, rsurf ) == 0;
		};
		if (!reach( toG.x, toG.y, FALSE ))
		{
			const Real ddx = toG.x - from->x, ddy = toG.y - from->y;
			const Real d = (Real)sqrt( (double)(ddy * ddy + ddx * ddx) );
			Int steps = -1 - (Int)(d * -0.050000001f);
			const Int maxSteps = 5 * (m_ra3ExtendCount + 1);
			if (steps > maxSteps)
				steps = maxSteps;
			Bool moved = FALSE;
			if (steps > 0)
			{
				const Real k = 20.0f / d;
				const Real stx = ddx * k, sty = ddy * k;
				Real px = toG.x, py = toG.y;
				for (Int i = 0; i < steps; ++i)
				{
					px -= stx;
					py -= sty;
					if (reach( px, py, TRUE ))
					{
						toG.x = px;
						toG.y = py;
						moved = TRUE;
						break;
					}
				}
			}
			if (moved)
			{
				gX = odd ? (Int)(toG.x * 0.05f) : (Int)((toG.x + 10.0f) * 0.05f);
				gY = odd ? (Int)(toG.y * 0.05f) : (Int)((toG.y + 10.0f) * 0.05f);
			}
			else if (!((Real)(UnsignedInt)(20 * m_ra3ExtendCount) <= d))
			{
				if (RA3Push::logs( obj ))
					fprintf( stderr, "[g20] f%u %u: 6B1820: the goal %.1f %.1f out of reach, extend %d: no search\n", TheGameLogic->getFrame(),
						(unsigned)obj->getID(), to->x, to->y, m_ra3ExtendCount );
				return nullptr;
			}
			if (moved && RA3Push::logs( obj ))
				fprintf( stderr, "[g20] f%u %u: 6B1820: the goal %.1f %.1f backed off to %.1f %.1f (extend %d)\n", TheGameLogic->getFrame(),
					(unsigned)obj->getID(), to->x, to->y, toG.x, toG.y, m_ra3ExtendCount );
		}
	}
	const Bool corPrec = ra3CorridorPrecOn();	// (B4 item 3)
	auto hCor = [&]( Int X, Int Y, Bool hasParent, UnsignedShort parentProg, UnsignedShort &prog ) -> Int
	{
		prog = parentProg;
		Int add = 0;
		if (route.size() >= 2)
		{
			// ((B4 item 3) corPrec: d unrounded, tmp a float against 3.0f; else d rounded to float, the test in double, as before)
			const double d = corPrec ? ra3RouteDist( route, X, Y, prog ) : (double)(Real)ra3RouteDist( route, X, Y, prog );
			double t = d;
			Real tmp = (Real)d;
			if (d > 10.0)
			{
				t = d - 10.0;
				tmp = (Real)(d - 10.0);
				add = (Int)(long long)((d - 10.0) * 100.0);
			}
			if ((corPrec ? tmp <= 3.0f : t <= 3.0) && hasParent && parentProg < prog)
				add -= 5;
		}
		return add + hOf( X, Y );
	};
	// a log only, for a check against an original trace (e4_r28: 158 / 158 pops of test17b A's Hammer at f24724 as the
	// trace's): GGC_RA3_G20_POPLOG=<ObjectID> prints that unit's pops ([g20pop]); nothing of the logic reads it
	const char *popLogEnv = GGC_LOGIC_ENV("GGC_RA3_G20_POPLOG");
	const Bool popLog = popLogEnv != nullptr && popLogEnv[0] != 0 && (UnsignedInt)atoi( popLogEnv ) == (UnsignedInt)obj->getID();
	if (popLog || RA3Push::logs( obj ))
	{
		fprintf( stderr, "[g20] f%u %u: route", TheGameLogic->getFrame(), (unsigned)obj->getID() );
		for (size_t q = 0; q < route.size(); ++q)
			if (route[q].l >= 2)
				fprintf( stderr, " (%d %d L%d)", route[q].x, route[q].y, route[q].l );
			else
				fprintf( stderr, " (%d %d)", route[q].x, route[q].y );
		fprintf( stderr, "\n" );
	}
	const Bool liveF = ra3HeapLiveFOn();	// (B4 item 1)
	auto heapLess = [this, liveF]( const RA3G20Heap &p, const RA3G20Heap &q )	// only f (A 2.2)
	{
		if (liveF)	// (B4 item 1) the node's f as it is now
			return m_ra3G20Nodes[(size_t)p.idx].f > m_ra3G20Nodes[(size_t)q.idx].f;
		return p.f > q.f;
	};
	const Int gIdx = keyOf( gX, gY, gL );
	Int sIdx = keyOf( sX, sY, sL );
	const Int cap = (Int)(500 * 1.0f);	// AI+396 = 1.0 (r27 A 1 (6), E1: 7B71A0 writes 1.0 as the AI is made, its only writer)
	const Bool boxOld = ra3BoxCountOld();
	static const Int DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 };	// E N W S NE NW SW SE
	static const Int DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	Int count = 0, found = -1, best = -1, bestH = 0x7FFFFFFF;
	// (e4_r28; E4's, the default: GGC_RA3_G20_BEST_ROUTE_OLD unset / 1) with a route the partial path's best cell is the one furthest along it (its
	// progress; then the least h); without, the least h; never the start
	const Bool e4Best = ra3G20BestRouteOld();
	const Bool bestByRoute = route.size() >= 2;
	UnsignedShort bestProg = 0;
	const Bool logs = RA3Push::logs( obj );
	// (e5_r29; IDA round 29 A 29.1.2, E1 + E2: 6AEA20 gp27.c 3887-4061, 68C1C0 4064-4082, 691730 2984-3084; 69B5E0 6153-6204
	// for its result) the best cell, looked at for each node popped (the start too) and each seed as it is pushed: S+204
	// (best), S+200 (by the route: 1 at first), S+208 (its progress, -1 at first), S+212 (the score, 0x7FFFFFFF at first).
	// No route: the score (int)(g x 0.01 x g x req+60 + dx^2 + dy^2) to the goal's cell (req+60: RA3_BEST_COST_FACTOR),
	// strictly less, and the cell stood on; S+200 = 0; always expanded. A route (+164, any size): the node's progress p
	// below S+208: not; the cell's point's height z and the route's at p (68C1C0: none -> z + 1000) more than 20 apart with
	// the route's above (ground cells): not; 691730 from p over 3 cells off the route: not (p rewritten by it); not stood on:
	// not; within 20: the best (S+208 = p); else the line query (6A7380) from the cell's point to the route's near cell's:
	// the best, or (fails) the node not expanded (69B5E0: vt+0x1C 0). STAND-IN: 6AC440 (6A6E40's box) and 690C20 (the
	// footprint's cells and units: its unit rule is 690680's, now in r29 B 29.2.1, to come with item 3 of after L): a node
	// an expansion pushed passed our neighbour test (the gate and the box) as it was pushed; the start and the seeds: the gate
	// (696FC0) and the box with no parent; 6A7380 as ra3G20Line; the layer gates (bridges): our cells are the ground.
	// Off by default (E4's, above); GGC_RA3_G20_BEST_ROUTE_OLD=0: this
	Int bestP = -1;
	Int bestScore = 0x7FFFFFFF;
	std::map<Int, Bool> standOf;	// (the start's and the seeds')
	auto standAt = [&]( Int k ) -> Bool
	{
		std::map<Int, Bool>::const_iterator it = standOf.find( k );
		return it == standOf.end() ? TRUE : it->second;
	};
	auto standTest = [&]( Int k ) -> Bool
	{
		const Int X = kX( k ), Y = kY( k ), L = kL( k );
		if (ra3G20GateC( ra3CellL( L, X, Y ), ignore, surfaces, rsurf ) != 0)
			return FALSE;
		RA3G20Ctx ctx;
		ra3G20Box( obj, n, X, Y, FALSE, X, Y, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, !boxOld, ignore, surfaces, ctx, L );
		return !ctx.reject;
	};
	// (the G20_BEST_STAND package, the coordinator 11-18; claude_docs r32_T19_b2.md / _p2.md, R32-T19 (E-trace): the original's
	// 6AEA20 -> 6AC440 -> 6A6E40 (its caller 0x6AC46B) -> 69FCF0; the rule as IDA round 23 23.2.1-23.2.3 reads 6A6E40 / 69FCF0,
	// as ra3GoalFits has it) 6AEA20's stand step for every node that comes to it: one an expansion pushed, a seed, the start.
	// The footprint [X - n / 2, X - n / 2 + n)^2 of Red Alert 3's cells (the node's layer's; the ground's where it has none):
	// a cell off the cells (1), a cliff (2: type 2), impassable (3: 5 / 6), a structure's not of the ignored obstacle (4: 4)
	// -> no; then 69FCF0's goal claims on our 2 x 2 cells under it (5; ra3GoalFits' rule: obj's own, the ignored obstacle's
	// and a squad mate's left out; an ally's no; an enemy's or a neutral's no when it stands at its goal (UNIT_PRESENT_FIXED),
	// obj cannot crush it and obj is not PATH_THROUGH_INFANTRY over infantry). 0: it stands. A node refused is still
	// expanded (6AEA20 gives 1: the trace's pops and counts the same either side). test19_2o b2 (original f3330-3830): 488
	// stand steps, the 45 refusals in our cell dump and the 374 accepts all told apart by a cliff in (X-1..X) x (Y-1..Y).
	// STAND-IN: the types 1 / 7 (water), 3, 9 / 10 (a crushable's, a wall piece's) not refused (69FCF0 as round 23 reads it:
	// 2, 5, 6, 4); 69FCF0's gate (+0x14), the bit 0x40000 with 6DD470 and 6A6E40's units left out (a8) not mapped (as
	// ra3GoalFits). Rules 4: a route's why = 4 (ra3G20BestStandOn; GGC_RA3_G20_BEST_STAND_OLD=1: standAt, as before), no route's
	// "and the cell stood on" (ra3G20BestStandNROn; GGC_RA3_G20_BEST_STAND_NR_OLD=1: standAt, as before)
	const Bool standNew = ra3G20BestStandOn();
	const Bool standNewNR = ra3G20BestStandNROn();
	const Bool rauPtevOn = !(GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD") && GGC_LOGIC_ENV("GGC_RAU_COMPAT_OLD")[0] == '1') &&
		!(GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD") && GGC_LOGIC_ENV("GGC_RAU_GRINDER_COLLIDE_OLD")[0] == '1');
	const Bool standPTI = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	const Bool standPTEV = rauPtevOn && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES );
	auto standClaim = [&]( Int stCi, Int stCj, PathfindLayerEnum stLayer ) -> Bool
	{
		for (Int stB = 2 * stCj; stB <= 2 * stCj + 1; ++stB)
			for (Int stA = 2 * stCi; stA <= 2 * stCi + 1; ++stA)
			{
				PathfindCell *stPc = getCell( stLayer, stA, stB );
				if (stPc == nullptr)
					return FALSE;
				if (stPc->getFlags() == PathfindCell::NO_UNITS)
					continue;
				const ObjectID stGu = stPc->getGoalUnit();
				if (stGu == obj->getID() || stGu == ignore || stGu == INVALID_ID)
					continue;
				Object *stUnit = TheGameLogic->findObjectByID( stGu );
				if (stUnit == nullptr || sameSquad( obj, stUnit ))
					continue;
				if (obj->getRelationship( stUnit ) == ALLIES)
					return FALSE;	// (an ally's goal claim)
				if (stPc->getFlags() != PathfindCell::UNIT_PRESENT_FIXED)
					continue;	// (6DD350: it does not stand at its goal)
				if (RA3Push::crushes( obj, stUnit, TRUE ))
					continue;	// (75CE20 with 2)
				if (standPTI && stUnit->isKindOf( KINDOF_INFANTRY ))
					continue;
				if (standPTEV && stUnit->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( stUnit ) == ENEMIES)
					continue;
				return FALSE;
			}
		return TRUE;
	};
	auto standFits = [&]( Int k ) -> Int
	{
		const Int stX = kX( k ), stY = kY( k ), stL = kL( k );
		for (Int stJ = stY - n / 2; stJ < stY - n / 2 + n; ++stJ)
			for (Int stI = stX - n / 2; stI < stX - n / 2 + n; ++stI)
			{
				const RA3Cell *stC = stL >= 2 ? ra3CellL( stL, stI, stJ ) : ra3Cell( stI, stJ );
				if (stC == nullptr)
					return 1;
				if (stC->type == 2)
					return 2;
				if (stC->type == 5 || stC->type == 6)
					return 3;
				if (stC->type == 4 && !(stC->owner != INVALID_ID && stC->owner == ignore))
					return 4;
				if (!standClaim( stI, stJ, stC->layer >= 2 ? (PathfindLayerEnum)stC->layer : LAYER_GROUND ))
					return 5;
			}
		return 0;
	};
	auto routeZAt = [&]( Int k ) -> Real
	{
		if (layersOn)
			return route[(size_t)k].z;	// (e6_r30: 6A5550's point height, on its layer)
		return TheTerrainLogic->getGroundHeight( ((Real)route[(size_t)k].x + 0.5f) * 20.0f, ((Real)route[(size_t)k].y + 0.5f) * 20.0f );
	};
	// (e6_r30; r30 A B6 5-6) a node's height (+22: (int) 68D0F0 on its layer) and 6AEA20's layer gates: no route, a node on a
	// bridge's layer is no best cell for a goal off the bridges; with one, the route's height at its progress more than 20 from
	// the node's, the node on a bridge or the route above it: no best cell. E4's best cell (the default) takes them too
	auto nodeZ = [&]( Int k ) -> Real { return (Real)(Int)ra3NodeZ( kX( k ), kY( k ), kL( k ) ); };
	auto routeZProg = [&]( UnsignedShort p, Real z ) -> Real
	{
		const Int rn = (Int)route.size(), ri = rn - (Int)(p >> 6);
		if (ri >= 0 && ri <= rn - 2)
		{
			const Real za = routeZAt( ri ), zb = routeZAt( ri + 1 );
			return (Real)((float)((float)(p & 63) * 0.015625f) * (float)(za - zb)) + zb;
		}
		return z + 1000.0f;
	};
	auto layerBestOk = [&]( Int k ) -> Bool
	{
		if (!layersOn)
			return TRUE;
		const Int L = kL( k );
		if (route.empty())
			return !(L >= 2 && gL < 2);
		const Real z = nodeZ( k ), rz = routeZProg( m_ra3G20Nodes[(size_t)k].prog, z );
		return !(fabs( rz - z ) > 20.0f && (L != 1 || rz > z));
	};
	const char *bestLogEnv = getenv( "GGC_RA3_G20_BESTLOG" );
	const Bool bestLog = bestLogEnv != nullptr && (UnsignedInt)atoi( bestLogEnv ) == (UnsignedInt)obj->getID();
	auto bestCell0 = [&]( Int k, Int &why, Real &dz, Real &dd ) -> Bool
	{
		why = 0;
		dz = 0.0f;
		dd = 0.0f;
		RA3G20Node &nd = m_ra3G20Nodes[(size_t)k];
		const Int X = kX( k ), Y = kY( k );
		if (route.empty())
		{
			if (!layerBestOk( k ))
				return TRUE;	// (e6_r30: a bridge's node, the goal off the bridges)
			const Int dx = abs( gX - X ), dy = abs( gY - Y );
			const Int score = (Int)(float)((float)((float)((float)nd.g * 0.01f) * (float)nd.g) * RA3_BEST_COST_FACTOR + (float)(dx * dx + dy * dy));
			if (score < bestScore && (standNewNR ? standFits( k ) == 0 : standAt( k )))
			{
				bestScore = score;
				best = k;
			}
			return TRUE;
		}
		UnsignedShort p = nd.prog;
		if ((Int)p < bestP)
		{
			why = 1;
			return TRUE;
		}
		const Real px = ra3G20PointOf( X, odd ), py = ra3G20PointOf( Y, odd );
		const Real z = layersOn ? nodeZ( k ) : TheTerrainLogic->getGroundHeight( px, py );
		Real rz = z + 1000.0f;
		const Int rn = (Int)route.size(), ri = rn - (Int)(p >> 6);
		if (ri >= 0 && ri <= rn - 2)
		{
			const Real za = routeZAt( ri ), zb = routeZAt( ri + 1 );
			rz = (Real)((float)((float)(p & 63) * 0.015625f) * (float)(za - zb)) + zb;
		}
		dz = rz - z;
		if (fabs( rz - z ) > 20.0f && (rz > z || (layersOn && kL( k ) != 1)))
		{
			why = 2;
			return TRUE;
		}
		Int nX = 0, nY = 0;
		dd = (Real)ra3RouteDist( route, X, Y, p, &nX, &nY );
		if (dd > 3.0f)
		{
			why = 3;
			return TRUE;
		}
		if (standNew ? standFits( k ) != 0 : !standAt( k ))
		{
			why = 4;
			return TRUE;
		}
		if (fabs( rz - z ) > 20.0f)
		{
			Coord3D a, b;
			a.set( px, py, z );
			b.set( ra3G20PointOf( nX, odd ), ra3G20PointOf( nY, odd ), 0.0f );
			b.z = TheTerrainLogic->getGroundHeight( b.x, b.y );
			Bool ap = FALSE;
			if (!ra3G20Line( obj, a, b, FALSE, FALSE, surfaces, &ap ))
			{
				why = 5;
				return FALSE;
			}
		}
		why = 9;
		best = k;
		bestP = (Int)p;
		return TRUE;
	};
	auto bestCell = [&]( Int k ) -> Bool
	{
		Int why;
		Real dz, dd;
		const Bool r = bestCell0( k, why, dz, dd );
		if (bestLog && !route.empty())
			fprintf( stderr, "[g20best] f%u %d %d prog %d best %d: %s dz %.1f d %.2f\n", TheGameLogic->getFrame(), kX( k ),
				kY( k ), (int)m_ra3G20Nodes[(size_t)k].prog, bestP, why == 9 ? "BEST" : (why == 1 ? "behind" : (why == 2 ? "height" :
				(why == 3 ? "off" : (why == 4 ? "stand" : (why == 5 ? "line, not expanded" : "?"))))), dz, dd );
		return r;
	};
	// (e5_r29; IDA round 29 A 29.1.4, E1: 6A61A0 gp27.c 17021-17229, 696880 16756-16795, 6AA8E0 3831-3866, 68A960 3087-3112,
	// 687F40 / 687F80 / 68A9C0 2797-2930) an extend (the old path: ra3SetSeed) searches on from it: from the cursor (the node
	// the unit's piece of it starts at) along the nodes, each point's cell (odd N truncated, even rounded; clamped to the
	// cells), a point not on the ground no seed; the start (S+88) each point's node in turn; a node met again in a row
	// passed over; one already in a list ends the seeds (it the start); the last point the start, its parent the seed
	// before (pushed below: 6AA8E0, its progress 68C0C0's, f = h, g 0); each other seed: its parent the one before, g = 10
	// (+14 pinched: 68A9C0 on itself) + 687F80's on itself (+98 a cliff's cell, else +10 pinched or the water's edge more
	// than 3 from the goal; +1000 another's obstacle; the box's terms 0), h with its progress from the parent's (693C20),
	// f = g + h (0xFFFF at most), + 100 (0xFF9B: 0xFFFF), pushed, not counted; its progress then the running one through
	// 691730 (the first 68C0C0 at the cursor's cell); the best cell looked at (6AEA20). An extend that ran the route search
	// (ranV8: 6AB630's 69DB00 cut the old path after the cursor's next node) seeds the cursor and its next node only.
	// STAND-INs: a node's g before (6969D0 not exported: 0); 68C0C0's height test (as E4's: none); no cursor: no search.
	// On by default in a rules-4 game (the four-switch package B); GGC_RA3_G20_SEED_OLD=1: from the unit, as before
	const Bool seeded = m_ra3SeedPath != nullptr && !ra3G20SeedOld();
	Int nSeeds = 0;
	if (seeded)
	{
		if (m_ra3SeedNode == nullptr)
			return nullptr;
		PathNode *seedEnd = nullptr;
		if (routeOut.ranV8)
			seedEnd = m_ra3SeedNode->getNext() != nullptr ? m_ra3SeedNode->getNext() : m_ra3SeedNode;
		UnsignedShort t = 0;
		if (!route.empty())
		{
			const Int cx0 = ra3G20CellOf( m_ra3SeedNode->getPosition()->x, odd ), cy0 = ra3G20CellOf( m_ra3SeedNode->getPosition()->y, odd );
			const Int cl0 = m_ra3SeedNode->getLayer() >= 2 ? (Int)m_ra3SeedNode->getLayer() : 1;
			t = ra3RouteStartProg( route, cx0, cy0, layersOn, layersOn ? (Real)(Int)ra3NodeZ( cx0, cy0, cl0 ) : 0.0f );
		}
		Int prev = -1, start = -1;
		for (PathNode *q = m_ra3SeedNode; q != nullptr; q = q->getNext())
		{
			const Bool lastPt = q->getNext() == nullptr || q == seedEnd;
			Int X = ra3G20CellOf( q->getPosition()->x, odd ), Y = ra3G20CellOf( q->getPosition()->y, odd );
			X = X < m_ra3X0 ? m_ra3X0 : (X > m_ra3X1 ? m_ra3X1 : X);
			Y = Y < m_ra3Y0 ? m_ra3Y0 : (Y > m_ra3Y1 ? m_ra3Y1 : Y);
			Int k = q->getLayer() == LAYER_GROUND ? idxOf( X, Y ) : -1;
			if (layersOn)
			{
				// (e6_r30) the point's node on its layer (none there: no seed)
				const Int ql = q->getLayer() >= 2 ? (Int)q->getLayer() : 1;
				const RA3Cell *qc = ql <= nL ? ra3CellL( ql, X, Y ) : nullptr;
				k = qc != nullptr && qc->layer == ql ? keyOf( X, Y, ql ) : -1;
			}
			start = k;
			if (k >= 0 && k != prev)
			{
				RA3G20Node &s = m_ra3G20Nodes[(size_t)k];
				if (s.state != 0)
					break;	// (in a list: the seeds end, it the start)
				s.parent = prev;
				if (lastPt)
					break;
				const RA3Cell *mc = ra3CellL( kL( k ), X, Y );
				const Bool pinched = (mc->flags & RA3_CELL_PINCHED) != 0;
				Int g = 10 + (pinched ? 14 : 0);
				if (mc->type == 2 && !pinched)
					g += 98;
				else if ((pinched || (mc->flags & RA3_CELL_WATER_EDGE) != 0) && abs( X - gX ) + abs( Y - gY ) > 3)
					g += 10;
				if (mc->type == 4 && mc->owner != ignore)
					g += 1000;
				const Int h = hCor( X, Y, prev >= 0, prev >= 0 ? m_ra3G20Nodes[(size_t)prev].prog : (UnsignedShort)0, s.prog );
				UnsignedInt tot = (UnsignedInt)(h + g);
				if (tot >= 0xFFFF)
					tot = 0xFFFF;
				s.g = (UnsignedShort)g;
				s.f = tot == 0xFF9B ? (UnsignedShort)0xFFFF : (UnsignedShort)(tot + 100);
				s.state = 2;
				s.mark = 0;
				m_ra3G20Touched.push_back( k );
				RA3G20Heap e = { s.f, k };
				m_ra3G20Heap.push_back( e );
				std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
				++nSeeds;
				if (!route.empty())
				{
					s.prog = t;
					ra3RouteDist( route, X, Y, s.prog );
					t = s.prog;
				}
				standOf[k] = standTest( k );
				if (!e4Best)
					bestCell( k );
				prev = k;
			}
			if (lastPt)
				break;
		}
		if (start < 0)
			return nullptr;	// (the last point no node: S+88 0, no search)
		sIdx = start;
		if (m_ra3G20Nodes[(size_t)sIdx].state != 0)
		{
			// (6AA8E0 on a node in a list: f = h; the heap's entry again with it; (B4 item 1) only f = h, in place)
			RA3G20Node &s = m_ra3G20Nodes[(size_t)sIdx];
			const Int sx = kX( sIdx ), sy = kY( sIdx );
			const Int pp = s.parent;
			const Int h = hCor( sx, sy, pp >= 0, pp >= 0 ? m_ra3G20Nodes[(size_t)pp].prog : s.prog, s.prog );
			s.f = (UnsignedShort)h;
			if (!liveF)
			{
				RA3G20Heap e = { s.f, sIdx };
				m_ra3G20Heap.push_back( e );
				std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
			}
		}
	}
	if (!seeded || m_ra3G20Nodes[(size_t)sIdx].state == 0)
	{
		RA3G20Node &s = m_ra3G20Nodes[(size_t)sIdx];
		const Int sx = kX( sIdx ), sy = kY( sIdx );
		const Int pp = seeded ? s.parent : -1;	// (a seeded start's parent: the seed before)
		s.g = 0;
		s.prog = ra3RouteStartProg( route, sx, sy, layersOn, layersOn ? nodeZ( sIdx ) : 0.0f );	// (68C0C0)
		const Int h = hCor( sx, sy, pp >= 0, pp >= 0 ? m_ra3G20Nodes[(size_t)pp].prog : s.prog, s.prog );
		s.f = (UnsignedShort)(h > 0xFFFF ? 0xFFFF : h);
		s.parent = pp;
		s.state = 2;
		s.mark = 0;
		m_ra3G20Touched.push_back( sIdx );
		if (liveF)
			s.f = 0;	// (B4 item 1: pushed with f 0, f = h after)
		RA3G20Heap e = { s.f, sIdx };
		m_ra3G20Heap.push_back( e );
		std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		if (liveF)
			s.f = (UnsignedShort)(h > 0xFFFF ? 0xFFFF : h);
	}
	if (!e4Best)
		standOf[sIdx] = standTest( sIdx );
	if (seeded && logs)
		fprintf( stderr, "[g20] f%u %u: seeded with %d cells of the old path%s, the start %d %d\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), nSeeds, routeOut.ranV8 ? " (cut after the cursor's next node)" : "", kX( sIdx ), kY( sIdx ) );
	while (!m_ra3G20Heap.empty())
	{
		std::pop_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		const Int cur = m_ra3G20Heap.back().idx;
		m_ra3G20Heap.pop_back();
		RA3G20Node &nd = m_ra3G20Nodes[(size_t)cur];
		if (nd.state == 1)
			continue;	// (e5_r29: an entry left over, its node popped already; none but a seeded start's)
		nd.state = 1;
		const Int cX = kX( cur ), cY = kY( cur );
		if (popLog)
		{
			const Int pi = nd.parent;
			fprintf( stderr, "[g20pop] f%u %u: %d %d g %d f %d par %d %d count %d prog %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
				cX, cY, (int)nd.g, (int)nd.f, pi >= 0 ? kX( pi ) : -1, pi >= 0 ? kY( pi ) : -1, count, (int)nd.prog );
			if (popLog && layersOn)
				fprintf( stderr, "[g20pop]   layer %d (parent's %d), cell %d conn %d\n", kL( cur ), pi >= 0 ? kL( pi ) : -1,
					(int)ra3CellL( kL( cur ), cX, cY )->type, (int)ra3CellL( kL( cur ), cX, cY )->conn );
		}
		if (cur == gIdx)
		{
			found = cur;
			break;
		}
		if (e4Best)
		{
			const Int ch = hOf( cX, cY );
			if (cur != sIdx && (bestByRoute ? (best < 0 || nd.prog > bestProg || (nd.prog == bestProg && ch < bestH)) : ch < bestH)
				&& layerBestOk( cur ))
			{
				bestH = ch;	// (STAND-IN: the least h without a route; 6AEA20's own test with one, r25 C b3, not re-read)
				bestProg = nd.prog;
				best = cur;
			}
		}
		else if (!bestCell( cur ))
			continue;	// (6AEA20: 0, the node not expanded)
		if (count >= cap)
			break;
		// (e6_r30; IDA round 30 A B6 3, _p1 30.1.3 (1), E3: (50, 196) layer 1 g 148 f 655 then layer 2 g 148 f 655 its parent
		// (50, 196)) 6AA850, before the neighbours: a door's cell (conn: 1 -> the ground, L -> layer L) has its node on the
		// other layer pushed with this one's g, f and progress, its parent this one, when in no list (no step, not counted)
		const Int cL = kL( cur );
		if (layersOn)
		{
			const RA3Cell *cc0 = ra3CellL( cL, cX, cY );
			const Int cn = cc0 != nullptr ? (Int)cc0->conn : 0;
			if (cn != 0)
			{
				const Int L2 = (cn == 1 || cn >= 17) ? 1 : cn;
				const RA3Cell *c2 = L2 <= nL ? ra3CellL( L2, cX, cY ) : nullptr;
				if (c2 != nullptr && c2->layer == L2)
				{
					const Int k2 = keyOf( cX, cY, L2 );
					RA3G20Node &m2 = m_ra3G20Nodes[(size_t)k2];
					if (m2.state == 0)
					{
						m2.parent = cur;
						m2.g = nd.g;
						m2.f = nd.f;
						m2.prog = nd.prog;
						m2.state = 2;
						m2.mark = 0;
						m_ra3G20Touched.push_back( k2 );
						RA3G20Heap e2 = { m2.f, k2 };
						m_ra3G20Heap.push_back( e2 );
						std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
					}
				}
			}
		}
		Bool opened[4] = { FALSE, FALSE, FALSE, FALSE };
		Int c = 0;
		for (Int i = 0; i < 8; ++i)
		{
			if (i >= 4 && !opened[i & 3] && !opened[(i + 1) & 3])
				continue;
			const Int mX = cX + DX[i], mY = cY + DY[i];
			if (!ra3In( mX, mY ))
				continue;
			const RA3Cell *mcL = ra3CellL( cL, mX, mY );
			if (layersOn && (mcL == nullptr || mcL->layer != cL))
				continue;	// (693DE0: no node of this layer here)
			const Int mi = keyOf( mX, mY, cL );
			RA3G20Node &m = m_ra3G20Nodes[(size_t)mi];
			if (m.state != 0)
				continue;
			++c;
			m_ra3G20Touched.push_back( mi );
			if (ra3G20GateC( mcL, ignore, surfaces, rsurf ) != 0)
			{
				m.state = 1;
				continue;
			}
			RA3G20Ctx ctx;
			ra3G20Box( obj, n, mX, mY, TRUE, cX, cY, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, !boxOld, ignore, surfaces, ctx, cL );
			if (ctx.reject)
			{
				m.state = 1;
				continue;
			}
			opened[i & 3] = i < 4 ? TRUE : opened[i & 3];
			if (ctx.allyPassed)
				m.mark = 1;
			const RA3Cell *mc = mcL;
			const Bool pinched = (mc->flags & RA3_CELL_PINCHED) != 0;
			Int step = (DX[i] == 0 || DY[i] == 0) ? 10 : 14;
			if (pinched)
				step += 14;
			Int extra = 0;
			if (mc->type == 2 && !pinched)
			{
				const Real za = TheTerrainLogic->getGroundHeight( 20.0f * cX, 20.0f * cY );
				const Real zb = TheTerrainLogic->getGroundHeight( 20.0f * mX, 20.0f * mY );
				if (fabs( za - zb ) < 20.0f)
					extra += 98;
			}
			else if ((pinched || (mc->flags & RA3_CELL_WATER_EDGE) != 0) && abs( mX - gX ) + abs( mY - gY ) > 3)
				extra += 10;
			if (ctx.allyPassed)
				extra += 50;
			if (ctx.enemyUncrushable)
				extra += 100;
			if (mc->type == 4 && mc->owner != ignore)
				extra += 1000;
			extra += 10 * ctx.blocked;
			// (the road bit 0x200000 halves extra: not mapped, STAND-IN)
			m.g = (UnsignedShort)(nd.g + step + extra);
			m.parent = cur;
			const Int f = (Int)m.g + hCor( mX, mY, TRUE, nd.prog, m.prog );
			m.f = (UnsignedShort)(f > 0xFFFF ? 0xFFFF : f);
			m.state = 2;
			RA3G20Heap e = { m.f, mi };
			m_ra3G20Heap.push_back( e );
			std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		}
		count += c;
	}
	m_ra3SearchStart = m_ra3FrameCount;
	m_ra3FrameCount += count * RA3_BLOCK_COUNT;	// the frame's budget, in our cells' count as E's
	Int end = found;
	if (end < 0)
	{
		end = best;
		partial = TRUE;
	}
	// (e5_r29; IDA round 29 A 29.1.3, E1: 6B26E0 gp27.c 4802-4910, 6988B0 11185-11217, 68D0F0 (r21 clear21.c)) the partial path
	// is complete (req+180 = 0) when the request has an old path and a route and its best cell's point (68D0F0 with 0: (X +
	// 0.05) x 20, the cell's height) is its old path's last node's, all three alike (no distance rule); and (6988B0) a partial
	// path with no route is complete unless the start's cell was of type 4 (+181 = 0). With GGC_RA3_G20_COMPLETE_OLD=0 only
	// (off by default: AIUpdateInterface::computePath's 40, as before)
	Bool completeBy = FALSE;
	if (partial && end >= 0 && !ra3G20CompleteOld())
	{
		// (the old path's last node: after 69DB00, for an extend that ran the route search, the cursor's next node)
		PathNode *tailNode = m_ra3SeedPath != nullptr ? m_ra3SeedPath->getLastNode() : nullptr;
		if (routeOut.ranV8 && m_ra3SeedNode != nullptr)
			tailNode = m_ra3SeedNode->getNext() != nullptr ? m_ra3SeedNode->getNext() : m_ra3SeedNode;
		if (m_ra3SeedPath != nullptr && !route.empty() && tailNode != nullptr)
		{
			const Coord3D *tail = tailNode->getPosition();
			const Real bx = ra3G20PointOf( kX( end ), FALSE ), by = ra3G20PointOf( kY( end ), FALSE );
			Real bz = TheTerrainLogic->getGroundHeight( bx, by );
			if (layersOn && kL( end ) >= 2)
			{
				Bridge *br = ra3BridgeOfLayer( kL( end ) );
				Coord3D q;
				q.set( bx, by, 0.0f );
				if (br != nullptr)
					bz = br->getBridgeHeight( &q, nullptr );
			}
			if (bx == tail->x && by == tail->y && bz == tail->z)
			{
				partial = FALSE;
				completeBy = TRUE;
				m_ra3G20NoProgress = TRUE;	// (STAND-IN: the net, AIUpdateInterface::computePath)
			}
		}
		if (partial && route.empty() && routeOut.r181)
		{
			partial = FALSE;
			completeBy = TRUE;
		}
	}
	if (logs && completeBy)
		fprintf( stderr, "[g20] f%u %u: the partial path complete (%s)\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			route.empty() ? "6988B0: no route" : "6B26E0: its best cell is the old path's end" );
	if (logs)
		fprintf( stderr, "[g20] f%u %u %s: search %d %d -> %d %d (n %d): %s, count %d\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), sX, sY, gX, gY, n,
			found >= 0 ? "found" : (end >= 0 ? "partial" : "none"), count );
	if (logs && end < 0 && count <= 8)
	{
		// (a log only, e4_r28) why each of the start's four neighbours was refused: its gate, the cell, the box and its units
		for (Int i = 0; i < 4; ++i)
		{
			const Int mX = sX + DX[i], mY = sY + DY[i];
			const RA3Cell *mc = ra3Cell( mX, mY );
			if (mc == nullptr)
				continue;
			RA3G20Ctx ctx;
			ra3G20Box( obj, n, mX, mY, TRUE, sX, sY, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, !boxOld, ignore, surfaces, ctx );
			fprintf( stderr, "[g20] f%u %u: start's neighbour %d %d: gate %d type %d flags %x owner %u; box reject %d blocked %d\n",
				TheGameLogic->getFrame(), (unsigned)obj->getID(), mX, mY, (int)ra3G20Gate( mX, mY, ignore, surfaces, rsurf ), (int)mc->type,
				(unsigned)mc->flags, (unsigned)mc->owner, (int)ctx.reject, (int)ctx.blocked );
			for (Int j = mY - n / 2; j < mY - n / 2 + n; ++j)
				for (Int k = mX - n / 2; k < mX - n / 2 + n; ++k)
				{
					ObjectID ids[16];
					const Int c = ra3UnitsInCell( this, k, j, LAYER_GROUND, ids, 16 );
					for (Int q = 0; q < c; ++q)
					{
						const Object *u = TheGameLogic->findObjectByID( ids[q] );
						if (u != nullptr && u != obj)
							fprintf( stderr, "[g20]   cell %d %d: unit %u %s, relation %d, AI %d\n", k, j, (unsigned)ids[q],
								u->getTemplate()->getName().str(), (int)obj->getRelationship( u ), u->getAI() != nullptr ? 1 : 0 );
					}
				}
		}
	}
	// OpenCNC (rules 4, the pathfinding small package, E49 11-27; claude_docs/pf3_1127.md) no best cell (6B26E0 gp27.c 4802-4913:
	// this+204 0, no path): Pathfinder::ra3TakeG20NoBest, 2 at the cap (the loop's count >= cap: 69B68D n 501 > 500), else 1
	if (end < 0)
		m_ra3G20NoBest = count >= cap ? 2 : 1;
	if (end < 0)
		return nullptr;
	Path *path = newInstance(Path);
	Bool marked = FALSE;
	// (e5_r29) a seeded path goes back to its first seed (the cursor's: 69A070 from the root; nothing put before it); the
	// start the best cell (6AEA20): its cell's point after the unit's. (the four-switch package B, T6-1; r32 B R32-07, E1:
	// 69A070 gp27.c 4993, T6 E3 185 / 185) GGC_RA3_G20_SEED_OLD unset in a rules-4 game: the root (the node with no parent:
	// the start, or the first seed) is not built unless it is the end; from goes before the head when its x or y is not the
	// head's (below), seeded or not: the path [from, the root's next cell, ...]
	const Bool t61 = Pathfinder::ra3SeedCursorOn();
	const Bool startBest = !e4Best && found < 0 && end == sIdx;
	Int rootK = end;
	while (rootK >= 0 && m_ra3G20Nodes[(size_t)rootK].parent >= 0)
		rootK = m_ra3G20Nodes[(size_t)rootK].parent;
	// (P-D PF-07 (2); 69A070, gp27.c 5068-5074 / 5181, E1; T2R 3634 / 3907, T2RR 3927 / 4241, E3) the layers on and
	// GGC_RA3_G20_NODE_LAYER_OLD unset: a node's layer 85F8C0's at its point (its z its cell's layer's: the deck; the ground's
	// nodes the ground's height, not 68D0F0's water surface on types 1 / 7: STAND-IN, as before); a search node of the same
	// (X, Y) as the one built just before it (a door cell's two layers) is no node: that node takes its cell's layer, the
	// ground's -> the one built before it (the bridge's); nor its mark
	const Bool nodeRules = layersOn && !ra3G20NodeLayerOld();
	Int prevK = -1;
	for (Int k = end; k >= 0 && (t61 ? (m_ra3G20Nodes[(size_t)k].parent >= 0 || k == end) : (seeded || k != sIdx || startBest));
		k = m_ra3G20Nodes[(size_t)k].parent)
	{
		const Int X = kX( k ), Y = kY( k );
		if (nodeRules && prevK >= 0 && X == kX( prevK ) && Y == kY( prevK ))
		{
			PathNode *h = path->getFirstNode();
			if (h != nullptr)
				h->setLayer( (PathfindLayerEnum)(kL( k ) >= 2 ? (Int)kL( k ) : (kL( prevK ) >= 2 ? (Int)kL( prevK ) : 1)) );
			continue;
		}
		Coord3D p;
		if (k == found)
			p = toG;
		else
		{
			p.x = ra3G20PointOf( X, odd );
			p.y = ra3G20PointOf( Y, odd );
		}
		p.z = TheTerrainLogic->getGroundHeight( p.x, p.y );
		// (e6_r30; r30 A B8) a node on a bridge's layer: on its deck, of that layer (our layer: the bridge's PathfindLayerEnum).
		// (P-D PF-07 (1)) the unit's layer: AIUpdateInterface::doRA3MoverStep as 7DCFD0 / 69F000 (Pathfinder::ra3UnitLayerStep);
		// GGC_RA3_UNIT_LAYER_OLD=1: STAND-IN R31-2, as before (along these nodes' layers, Pathfinder::updateLayer)
		PathfindLayerEnum pl = LAYER_GROUND;
		if (layersOn && kL( k ) >= 2)
		{
			Bridge *br = ra3BridgeOfLayer( kL( k ) );
			if (br != nullptr)
				p.z = br->getBridgeHeight( &p, nullptr );
			pl = (PathfindLayerEnum)kL( k );
		}
		if (nodeRules)
			pl = (PathfindLayerEnum)ra3PointLayer( p );	// (P-D PF-07 (2)) 69A070 5181
		if (m_ra3G20Nodes[(size_t)k].mark)
			marked = TRUE;
		path->prependNode( &p, pl );
		prevK = k;
	}
	PathNode *firstNode = path->getFirstNode();
	if ((t61 || !seeded) && (firstNode == nullptr || firstNode->getPosition()->x != from->x || firstNode->getPosition()->y != from->y))
	{
		Coord3D head = *from;
		// (T6-1) its layer the root cell's (69A070: (*root + 12) >> 4 & 0x3F); unseeded the start's
		const Int hl = t61 && rootK >= 0 && layersOn ? (Int)kL( rootK ) : sL;
		path->prependNode( &head, hl >= 2 ? (PathfindLayerEnum)hl : LAYER_GROUND );
	}
	for (PathNode *p = path->getFirstNode(); p != nullptr; p = p->getNext())
		p->setCanOptimize( TRUE );	// (node +28: all but a cliff's junction and ring 2's two: none here)
	if (marked)
		path->setBlockedByAlly( TRUE );
	ra3G20Optimize( obj, path, surfaces );
	// (A 4.2) a whole path goes to ring 2 (replacing the unit's last); (B) with ring 2 from the move steps none here
	if (!partial && !ra3Ring2CursorOn())
	{
		RA3Ring2 r2;
		r2.id = obj->getID();
		r2.path = path;
		r2.from = nullptr;
		r2.done = FALSE;
		r2.lastPos = *obj->getPosition();
		Bool put = FALSE;
		for (size_t q = 0; q < m_ra3Ring2.size(); ++q)
			if (m_ra3Ring2[q].id == r2.id)
			{
				m_ra3Ring2[q] = r2;
				put = TRUE;
			}
		if (!put)
			m_ra3Ring2.push_back( r2 );
	}
	if (logs)
	{
		fprintf( stderr, "[g20] f%u %u: path", TheGameLogic->getFrame(), (unsigned)obj->getID() );
		for (PathNode *p = path->getFirstNode(); p != nullptr; p = p->getNextOptimized())
			if (p->getLayer() != LAYER_GROUND)
				fprintf( stderr, " (%.1f %.1f L%d)", p->getPosition()->x, p->getPosition()->y, (int)p->getLayer() );
			else
				fprintf( stderr, " (%.1f %.1f)", p->getPosition()->x, p->getPosition()->y );
		fprintf( stderr, "%s%s\n", partial ? " partial" : "", path->getBlockedByAlly() ? " flagged" : "" );
	}
	return path;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (push E rewrite 3 + IDA round 28 A section 6, "e4_r28"; rules 4 only: RA3PushGame.cpp calls these for a unit
// under ra3E1R4 on Red Alert 3's 20-unit cells, ra3Grid20On): 69D240's stand test (6.4) and 76F200's way round, splice and
// optimizer (6B4E90 type 10 -> 69E810 -> 6B0AE0, 6.1). GGC_RA3_DETOUR76F_OLD=1: 76F200's not called; 69D240's
// for the pause only with GGC_RA3_PAUSE_EARLYEND=1 (a diagnosis switch: 690680 not exported).
//-------------------------------------------------------------------------------------------------

// OpenCNC (e9_stand; IDA round 29 B 29.2.1 / 29.2.3, round 30 B 30.3.2 / 30.3.3; rules 4) GGC_RA3_CANSTAND_OLD=1: 69D240
// (ra3CanStandAt), the cap's release (RA3PushGame.cpp), 76F200's type 10 unit rule and 6EF7A0's step 2 (694AA0) as before
/*static*/ Bool Pathfinder::ra3CanStandOld()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_CANSTAND_OLD");
	return v != nullptr && v[0] == '1';
}

// (e9_stand) a unit's goal claim on Red Alert 3's cells (6B1B40's record +32 / +36; its N x N box, 6B0620). STAND-IN: taken
// from our goal cell (Pathfinder::updateGoal's, 10 units; its point as updateGoal took it: the cell's centre with
// centerInCell, else its corner) by the unit's N (odd truncated, even rounded)
static Bool ra3GoalCellOf( Pathfinder *pf, const Object *u, Int &gX, Int &gY )
{
	const AIUpdateInterface *ai = u != nullptr ? u->getAI() : nullptr;
	if (ai == nullptr)
		return FALSE;
	const ICoord2D g = *ai->getPathfindGoalCell();
	if (g.x < 0 || g.y < 0)
		return FALSE;
	Int radius = 0;
	Bool center = FALSE;
	pf->radiusAndCenterOf( u, radius, center );
	const Real px = center ? ((Real)g.x + 0.5f) * PATHFIND_CELL_SIZE_F : (Real)g.x * PATHFIND_CELL_SIZE_F;
	const Real py = center ? ((Real)g.y + 0.5f) * PATHFIND_CELL_SIZE_F : (Real)g.y * PATHFIND_CELL_SIZE_F;
	const Int n = Pathfinder::ra3FootprintN( u );
	const Bool odd = (n & 1) != 0;
	gX = ra3G20CellOf( px, odd );
	gY = ra3G20CellOf( py, odd );
	return TRUE;
}

// (e9_stand) the units in Red Alert 3's cell (rx, ry) by its goal claim chain (cell info +12, class 0): the units whose goal
// box (ra3GoalCellOf, N x N) covers the cell, found through our cells' goal units round it, each once (STAND-IN: our cells
// hold one goal unit each)
static Int ra3GoalUnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	Int count = 0;
	ObjectID looked[32];
	Int numLooked = 0;
	for (Int j = 2 * ry - 2; j <= 2 * ry + 3; ++j)
		for (Int i = 2 * rx - 2; i <= 2 * rx + 3; ++i)
		{
			PathfindCell *cell = pf->getCell( layer, i, j );
			if (cell == nullptr)
				continue;
			const ObjectID id = cell->getGoalUnit();
			if (id == INVALID_ID)
				continue;
			Bool seen = FALSE;
			for (Int k = 0; k < numLooked; ++k)
				if (looked[k] == id)
					seen = TRUE;
			if (seen)
				continue;
			if (numLooked < 32)
				looked[numLooked++] = id;
			const Object *u = TheGameLogic->findObjectByID( id );
			Int gX = 0, gY = 0;
			if (u == nullptr || !ra3GoalCellOf( pf, u, gX, gY ))
				continue;
			const Int un = Pathfinder::ra3FootprintN( u );
			const Int ux0 = gX - un / 2, uy0 = gY - un / 2;
			if (rx < ux0 || rx >= ux0 + un || ry < uy0 || ry >= uy0 + un)
				continue;
			if (count < maxOut)
				out[count++] = id;
		}
	return count;
}

// (e9_stand; IDA round 29 B 29.2.1 (2)-(4), E1, its comparisons E2; round 30 B 30.3.2) 690680: the unit rule of the box
// [c - h, c + h2)^2 (the cells of skip's box of the same size and those off the cells left out), x outer, y inner, each
// cell's three chains: (1) the goal claims (ours: ra3GoalUnitsInCell): each U but me, a8 and one I hold, with an AI, its
// priority (6EF770: PathPriority, +100 to a rally point; unsigned, friend or foe alike) above mine or a tie it wins
// (6EF7A0(me, U) false): standing at its goal (6DD350) -> -1; both with a locomotor: +2 when I get to the box's point P
// (68F330: (X + 0.5) x 20 odd N, (X + 0.05) x 20 even) later than U (2-D distance / 777A40, strictly; IEEE as the
// original's: a top speed 0 is +inf, 0 / 0 no); one without: +4. (2) the position claims of the units not moving (6EFAC0
// false and able to go on the ground, 6B1C90; ours: ra3UnitsInCell's): each U but me, a8, the last one this chain saw
// (one for the whole call) and one I hold, with an AI, through the same gate: not still moving (6883B0 -> 755BD0) -> -1,
// else +4. (3) unless noHorde (a7), the HORDE units' position claims: U not me, with an AI, my priority not above its
// -> -1. 0: none (a grid not built, no AI of mine)
Int Pathfinder::ra3Units690680( Object *obj, const ICoord2D *skip, Int cX, Int cY, PathfindLayerEnum layer, Int h, Int h2,
	Bool noHorde, ObjectID a8 )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (m_ra3Cells.empty() || ai == nullptr)
		return 0;
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Real po = odd ? 0.5f : 0.05f;
	const Real pX = ((Real)cX + po) * 20.0f, pY = ((Real)cY + po) * 20.0f;
	const UnsignedInt myPrio = (UnsignedInt)RA3Push::pathPriority( obj );
	const Bool myLoco = ai->hasCurLocomotor();
	Bool etaDone = FALSE;
	Real myEta = 0.0f;
	ObjectID last2 = INVALID_ID;
	Int count = 0;
	auto gate = [&]( const Object *u ) -> Bool
	{
		const UnsignedInt hp = (UnsignedInt)RA3Push::pathPriority( u );
		if (hp > myPrio)
			return TRUE;
		if (hp < myPrio)
			return FALSE;
		return !RA3Push::beatsMe( obj, u );
	};
	ObjectID ids[16];
	for (Int i = cX - h; i < cX + h2; ++i)
		for (Int j = cY - h; j < cY + h2; ++j)
		{
			if (skip != nullptr && i >= skip->x - h && i < skip->x + h2 && j >= skip->y - h && j < skip->y + h2)
				continue;
			if (ra3Cell( i, j ) == nullptr)
				continue;
			// (1) the goal claims
			Int c = ra3GoalUnitsInCell( this, i, j, layer, ids, 16 );
			for (Int k = 0; k < c; ++k)
			{
				if (ids[k] == obj->getID() || ids[k] == a8)
					continue;
				Object *u = TheGameLogic->findObjectByID( ids[k] );
				if (u == nullptr || u->isEffectivelyDead() || u->getContainedBy() == obj || u->getAI() == nullptr)
					continue;
				if (!gate( u ))
					continue;
				if (RA3Push::standsAtGoal( u ))
					return -1;
				if (myLoco && u->getAI()->hasCurLocomotor())
				{
					if (!etaDone)
					{
						const Real dx = obj->getPosition()->x - pX, dy = obj->getPosition()->y - pY;
						myEta = sqrtf( dx * dx + dy * dy ) / RA3Push::arrivalSpeed( obj );
						etaDone = TRUE;
					}
					const Real ux = u->getPosition()->x - pX, uy = u->getPosition()->y - pY;
					const Real hisEta = sqrtf( ux * ux + uy * uy ) / RA3Push::arrivalSpeed( u );
					if (myEta > hisEta)
						count += 2;
				}
				else
					count += 4;
			}
			// (2) / (3) the position claims of the units not moving
			// (the push package P-C, POSCLAIM: RA3Push::movingOnPath is 6EFAC0, a special node at or after its cursor, so a unit
			// driving on its path keeps its claim, refreshed each step: ra3UnitsInCell; t20p1_decode 2-2, E3)
			c = ra3UnitsInCell( this, i, j, layer, ids, 16 );
			for (Int k = 0; k < c; ++k)
			{
				Object *u = TheGameLogic->findObjectByID( ids[k] );
				if (u == nullptr || u->isEffectivelyDead() || !RA3Push::canMoveOnGround( u ) || RA3Push::movingOnPath( u ))
					continue;
				if (RA3GameObjectTemplate::of(u->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
				{
					if (noHorde || u == obj || u->getAI() == nullptr)
						continue;
					if (myPrio <= (UnsignedInt)RA3Push::pathPriority( u ))
						return -1;
					continue;
				}
				if (u == obj || ids[k] == a8 || ids[k] == last2 || u->getContainedBy() == obj)
					continue;
				last2 = ids[k];
				if (!gate( u ))
					continue;
				// (the push package P-C, CLAIM_OBST) 6883B0 with AI+1136's exception: the unit I am getting round -> -1
				if (!RA3Push::stillMoving6883( obj, u ))
					return -1;
				count += 4;
			}
		}
	return count;
}

// (e9_stand; IDA round 30 B 30.3.3, E1 + E2) 694AA0: x stands on y's goal: (1) x holds a position claim (able to go on the
// ground, not moving: 6B1C90); (2) y's goal point (6DD2D0 -> 68F110: its goal claim's cell at its layer; ours ra3GoalCellOf
// and the cell's point, 20 X + 10 odd, 20 X + 1 even) within (N + 2) x 20 of x (3-D); (3) x's footprint at its claim's cell
// (68EFE0: odd truncated, even rounded): N x N when N <= 3 or its facing in 12 steps (Dir_to12: STAND-IN, rounded) is 0 or 6,
// else the rectangle turned by it (68E960's 8.8 rows: STAND-IN, its rows as here); (4) a cell of y's goal claim (its N x N
// box) in it, by x's layer (ours: the two layers the same)
Bool Pathfinder::ra3OnGoalOf( const Object *x, const Object *y )
{
	if (m_ra3Cells.empty() || x == nullptr || y == nullptr || x->getAI() == nullptr)
		return FALSE;
	if (!RA3Push::canMoveOnGround( x ) || RA3Push::movingOnPath( x ))
		return FALSE;
	Int gX = 0, gY = 0;
	if (!ra3GoalCellOf( this, y, gX, gY ))
		return FALSE;
	const Int ny = ra3FootprintN( y ), nx = ra3FootprintN( x );
	const Bool oddY = (ny & 1) != 0, oddX = (nx & 1) != 0;
	const PathfindLayerEnum yl = y->getDestinationLayer();
	const Real gpx = ra3G20PointOf( gX, oddY ), gpy = ra3G20PointOf( gY, oddY );
	const Real gpz = TheTerrainLogic->getLayerHeight( gpx, gpy, yl );
	// (the push package P-C, POSCLAIM) x's position claim (RA3Push::claimPos); GGC_RA3_POSCLAIM_OLD=1: where it is
	Coord3D xclaim = *x->getPosition();
	if (RA3Push::posClaimOn())
		RA3Push::claimPos( x, xclaim );
	const Coord3D *xp = &xclaim;
	const Real dx = xp->x - gpx, dy = xp->y - gpy, dz = xp->z - gpz;
	const Real lim = (Real)((nx + 2) * 20);
	if (lim * lim < dx * dx + dy * dy + dz * dz)
		return FALSE;
	if (x->getLayer() != yl)
		return FALSE;
	const Int gx0 = gX - ny / 2, gy0 = gY - ny / 2;
	auto inGoal = [&]( Int i, Int j ) -> Bool { return i >= gx0 && i < gx0 + ny && j >= gy0 && j < gy0 + ny; };
	const Int cx = ra3G20CellOf( xp->x, oddX ), cy = ra3G20CellOf( xp->y, oddX );
	Real a = x->getOrientation();
	while (a < 0.0f)
		a += 6.2831855f;
	while (a >= 6.2831855f)
		a -= 6.2831855f;
	const Int bin = ((Int)floorf( a * 12.0f / 6.2831855f + 0.5f )) % 12;
	if (nx <= 3 || bin == 0 || bin == 6)
	{
		for (Int i = cx - nx / 2; i <= cx - nx / 2 + nx - 1; ++i)
			for (Int j = cy - nx / 2; j <= cy - nx / 2 + nx - 1; ++j)
				if (inGoal( i, j ))
					return TRUE;
		return FALSE;
	}
	const Real ang = 6.2831855f * 0.083333336f * (Real)bin;
	const Real hh = (Real)nx * 0.5f, cs = (Real)Cos( ang ), sn = (Real)Sin( ang );
	const Real ex[4] = { -hh, hh, hh, -hh }, ey[4] = { -hh, -hh, hh, hh };
	Int vx[4], vy[4];
	for (Int k = 0; k < 4; ++k)
	{
		vx[k] = (Int)((Real)cx + ex[k] * cs - ey[k] * sn);
		vy[k] = (Int)((Real)cy + ex[k] * sn + ey[k] * cs);
	}
	Int ymin = vy[0], ymax = vy[0];
	for (Int k = 1; k < 4; ++k)
	{
		ymin = vy[k] < ymin ? vy[k] : ymin;
		ymax = vy[k] > ymax ? vy[k] : ymax;
	}
	for (Int j = ymin; j <= ymax; ++j)
	{
		Int lo = 0x7FFFFFFF, hi = -0x7FFFFFFF;
		for (Int k = 0; k < 4; ++k)
		{
			const Int a0 = k, b0 = (k + 1) & 3;
			if (!((vy[a0] <= j && j <= vy[b0]) || (vy[b0] <= j && j <= vy[a0])))
				continue;
			if (vy[a0] == vy[b0])
			{
				lo = vx[a0] < lo ? vx[a0] : lo;
				hi = vx[a0] > hi ? vx[a0] : hi;
				lo = vx[b0] < lo ? vx[b0] : lo;
				hi = vx[b0] > hi ? vx[b0] : hi;
				continue;
			}
			const Int fx = (vx[a0] << 8) + ((j - vy[a0]) * ((vx[b0] - vx[a0]) << 8)) / (vy[b0] - vy[a0]);
			const Int xv = (fx + 128) / 256;
			lo = xv < lo ? xv : lo;
			hi = xv > hi ? xv : hi;
		}
		for (Int i = lo; i <= hi; ++i)
			if (inGoal( i, j ))
				return TRUE;
	}
	return FALSE;
}

// (69D240 -> 6882A0 / 696FC0 / 69C160 + 69BBF0 / 690680; r28 A 6.4) obj may stand at p: the N x N box of Red Alert 3's
// cells round p's cell (odd N truncated, even rounded); off the cells: no; without a path of its own each cell's ground
// gate first (696FC0); then each unit in the box but obj, its ignored obstacle and the query exception (690680's id != a8:
// RA3PushState::queryExcept), and with ignoreAvoid (a3 = 1: query bit 0x40) the units of its avoid records: not a friend,
// one it cannot crush that is not its target or goal object -> no (69BBF0's 0x10); any friend, standing or moving -> no
// (E3: the trace 20261111T215126Z, f24724: the Hammer's point 40 ahead refused for a conscript in its box; r28 A 6.4's
// "standing, PathPriority not below mine" (690680) does not hold there). STAND-IN: 690680's own rule (its arrival-time
// test, 777A40; 6DD350) not read
Bool Pathfinder::ra3CanStandAt( Object *obj, const Coord3D &p, Bool ignoreAvoid )
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return FALSE;
	// (e9_stand; IDA round 29 B 29.2.1 (7), E1; its pushes and flags E2) 69D240: no cells -> no; the box [c - h, c + h + odd)^2
	// round p's cell; without a path of its own each cell on the cells and through the ground gate (696FC0); 69C160: each
	// cell on the cells and 69BBF0 (ra3CellUnitRule) with 0x10, a VEHICLE 0x02 and the moving ones looked at, ignoreAvoid
	// (a3 = 1) 0x40, the query's exception left out; then 690680 (ra3Units690680, a7 0, a8 AI+384: queryExcept, else
	// AI+388: STAND-IN, the ignored obstacle) == 0 (-1 and a count both refuse)
	if (!ra3CanStandOld())
	{
		if (m_ra3Cells.empty())
			return FALSE;
		const Int sn = ra3FootprintN( obj );
		const Bool sodd = (sn & 1) != 0;
		const Int sX = ra3G20CellOf( p.x, sodd ), sY = ra3G20CellOf( p.y, sodd );
		const Int sx0 = sX - sn / 2, sy0 = sY - sn / 2;
		const PathfindLayerEnum sL = obj->getLayer();
		const ObjectID sIgnore = ai->getIgnoredObstacleID();
		static const RA3PushState kEmptyPushState;
		const RA3PushState &sst = RA3AIUpdateInterface::fromAI(ai) ? RA3AIUpdateInterface::fromAI(ai)->getRA3PushState() : kEmptyPushState;
		const ObjectID except = sst.queryExcept != 0 ? (ObjectID)sst.queryExcept : sIgnore;
		if (ai->getPath() == nullptr)
		{
			const LocomotorSurfaceTypeMask ssurf = ai->getLocomotorSetValidSurfaces();
			for (Int j = sy0; j < sy0 + sn; ++j)
				for (Int i = sx0; i < sx0 + sn; ++i)
				{
					if (ra3Cell( i, j ) == nullptr)
						return FALSE;
					if (ra3G20Gate( i, j, sIgnore, ssurf, ra3SurfMask( obj ) ) != 0)
						return FALSE;
				}
		}
		const Bool vehicle = obj->isKindOf( KINDOF_VEHICLE );
		const UnsignedInt qflags = RA3Q_ENEMY | RA3Q_EXCEPT | (vehicle ? RA3Q_FRIEND : 0) | (ignoreAvoid ? RA3Q_AVOID : 0);
		RA3CellCtx qctx;
		qctx.clear();
		for (Int j = sy0; j < sy0 + sn; ++j)
			for (Int i = sx0; i < sx0 + sn; ++i)
			{
				if (ra3Cell( i, j ) == nullptr)
					return FALSE;
				if (!ra3CellUnitRule( obj, i, j, sL, qflags, vehicle, qctx ))
					return FALSE;
			}
		return ra3Units690680( obj, nullptr, sX, sY, sL, sn / 2, sn / 2 + (sodd ? 1 : 0), FALSE, except ) == 0;
	}
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int X = ra3G20CellOf( p.x, odd ), Y = ra3G20CellOf( p.y, odd );
	const Int x0 = X - n / 2, y0 = Y - n / 2;
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	static const RA3PushState kEmptyPushState2;
	const RA3PushState &st = RA3AIUpdateInterface::fromAI(ai) ? RA3AIUpdateInterface::fromAI(ai)->getRA3PushState() : kEmptyPushState2;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool noPath = ai->getPath() == nullptr;
	for (Int j = y0; j < y0 + n; ++j)
		for (Int i = x0; i < x0 + n; ++i)
		{
			if (ra3Cell( i, j ) == nullptr)
				return FALSE;
			if (noPath && ra3G20Gate( i, j, ignore, surfaces, ra3SurfMask( obj ) ) != 0)
				return FALSE;
		}
	const Object *victim = ai->getCurrentVictim();
	const Object *goal = ai->getGoalObject();
	ObjectID ids[16];
	for (Int j = y0; j < y0 + n; ++j)
		for (Int i = x0; i < x0 + n; ++i)
		{
			const Int c = ra3UnitsInCell( this, i, j, LAYER_GROUND, ids, 16 );
			for (Int k = 0; k < c; ++k)
			{
				if (ids[k] == obj->getID() || ids[k] == ignore || (st.queryExcept != 0 && (unsigned int)ids[k] == st.queryExcept))
					continue;
				if (ignoreAvoid && st.ignoring( (unsigned int)ids[k], now ))
					continue;
				Object *u = TheGameLogic->findObjectByID( ids[k] );
				if (u == nullptr || u->isEffectivelyDead())
					continue;
				if (obj->getRelationship( u ) != ALLIES)
				{
					if (obj->canCrushOrSquish( u, TEST_CRUSH_ONLY ))
						continue;
					const Bool target = u == victim || u == goal || (victim != nullptr && u == victim->getContainedBy())
						|| (goal != nullptr && u == goal->getContainedBy());
					if (!target)
						return FALSE;
					continue;
				}
				if (ra3Rules4Game() && !(GGC_LOGIC_ENV("GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD") && GGC_LOGIC_ENV("GGC_RA3_ENTER_AIRFIELD_ROUTE_OLD")[0] == '1'))
				{
					if (goal != nullptr && (u == goal || u == goal->getContainedBy()))
						continue;
				}
				// a friend, standing or moving, of any PathPriority (E3, trace 20261111T215126Z f24724: the Hammer's point 40 ahead
				// refused for c7, a conscript, in its 2 x 2 box)
				return FALSE;
			}
		}
	return TRUE;
}

// (76F200 -> 6B4E90 type 10 "COLLISION FREE QUICK" -> 69E810 -> 6B0AE0; r28 A 6.1) obj's way round from where it is to tgt,
// spliced into its path and optimized again; nullptr: none (76F200's 2). STAND-IN (the class C18A70 not exported): an A* on
// Red Alert 3's cells like the NORMAL search (ra3Grid20Search: the VS2005 heap on f alone, E N W S NE NW SW SE,
// h = 10 max + 4 min, its ground gate, box and terrain costs, at most 500 cells counted in the frame's budget) but a cell
// whose N x N box holds a blocking unit (an enemy it cannot crush, a friend of a PathPriority not below its; its avoid
// records not left out) is closed, no unit costs,
// a diagonal step only with both its straight neighbours open ("and"), no partial path. Nodes: obj's position, the cells'
// points (20 X + 10 odd N, 20 X + 1 even), the goal cell's point last (E3, trace f24724; r28 A 6.1 said tgt). The splice (69E810 / 69D770, STAND-IN as our paths are new objects):
// the old path's optimized chain after the new last node, from its segment nearest that node, searched on from the one
// nearest obj. 6B0AE0 =
// 6ADDD0 mode 1 (r28 A 6.1: window 12, the anchor the node after the head, anySuccess FALSE: ra3G20Window as ring 2); the
// new path goes back to ring 2 in the old one's place (STAND-IN: done when the optimizer changed nothing, path+30)
Path *Pathfinder::ra3Detour76F( Object *obj, const Coord3D &tgt )
{
	// (the four-switch package B; r32 B R32-09, E1: 6B3C90 gp27.c 5862) over the budget ("count > 2000") a type 10 search
	// (COLLISION FREE QUICK, 6B4E90) only while "++(+0x1C) <= 5" (MaxExtraCollisionResponsePathsPerFrame); refused: none
	// (76F200's 2); GGC_RA3_PF_GATE_OLD=1 (or not rules 4): never refused, as before
	if (ra3PathCapOn() && ra3Rules4Game() && !ra3PfGateOld() && m_ra3FrameCount > ra3PathCellsPerFrame()
		&& ++m_ra3ExtraCollision > SagePathfindSettings::get().m_maxExtraCollisionResponsePathsPerFrame)
		return nullptr;
	AIUpdateInterface *ai = obj->getAI();
	Path *old = ai != nullptr ? ai->getPath() : nullptr;
	if (old == nullptr || old->getFirstNode() == nullptr)
		return nullptr;
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int W = m_ra3X1 - m_ra3X0 + 1, H = m_ra3Y1 - m_ra3Y0 + 1;
	if (W <= 0 || H <= 0)
		return nullptr;
	const Coord3D from = *obj->getPosition();
	const Int sX = ra3G20CellOf( from.x, odd ), sY = ra3G20CellOf( from.y, odd );
	const Int gX = ra3G20CellOf( tgt.x, odd ), gY = ra3G20CellOf( tgt.y, odd );
	if (!ra3In( sX, sY ) || !ra3In( gX, gY ))
		return nullptr;
	if ((Int)m_ra3G20Nodes.size() != W * H)
	{
		m_ra3G20Nodes.assign( (size_t)W * (size_t)H, RA3G20Node() );
		for (size_t k = 0; k < m_ra3G20Nodes.size(); ++k)
		{
			m_ra3G20Nodes[k].state = 0;
			m_ra3G20Nodes[k].mark = 0;
		}
	}
	for (size_t k = 0; k < m_ra3G20Touched.size(); ++k)
	{
		RA3G20Node &z = m_ra3G20Nodes[(size_t)m_ra3G20Touched[k]];
		z.state = 0;
		z.mark = 0;
	}
	m_ra3G20Touched.clear();
	m_ra3G20Heap.clear();
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const Bool boxOld = ra3BoxCountOld();
	auto idxOf = [&]( Int X, Int Y ) -> Int { return (Y - m_ra3Y0) * W + (X - m_ra3X0); };
	auto hOf = [&]( Int X, Int Y ) -> Int
	{
		const Int dx = abs( X - gX ), dy = abs( Y - gY );
		return 10 * (dx > dy ? dx : dy) + 4 * (dx > dy ? dy : dx);
	};
	auto heapLess = []( const RA3G20Heap &p, const RA3G20Heap &q ) { return p.f > q.f; };
	// a cell obj may go to from (pX, pY): on the cells, the gate, the box's terrain (ra3G20Box: its blocked count) and no
	// unit in the box that blocks: one not a friend that I cannot crush, a friend (standing or moving) whose PathPriority is
	// not below mine. STAND-IN (e4_r28 r1-r4, 11-11): r28 A 6.1's literal "every unit's cell closed" (tried in e4_r28 r1)
	// makes the Hammer's search fail round the men in t17b_Arets (r28 A 6.8
	// has it pass them: "c5 / c7 below the Hammer"); 0x3C's rule (moving friends let through) finds a way through the Hammer
	// coming the other way in t12_head's one-tank gap (r28 A 6.8: none there). Men among men (pgap c4, Bs c3): all the same
	const Int myPrio = RA3Push::pathPriority( obj );
	// (e9_stand; IDA round 29 B 29.2.1 (6), E1) C18A70's 69FC20: the goal cell, with a path of its own (always here), goes in;
	// else 690680 (a7 1, a8 the request's ignored obstacle, the parent's box left out) not -1 and the gate; 693D20 adds
	// 690680's count (a8: the original's 0, ours the ignored obstacle: STAND-IN, below; -1: 500) to g. The terrain's
	// stand-ins (the box, its costs) as before. GGC_RA3_CANSTAND_OLD=1: the unit rule before (a unit that blocks closes the
	// cell, no unit costs)
	const Bool standNew = !ra3CanStandOld();
	const Int hUp = n / 2 + (odd ? 1 : 0);
	auto open = [&]( Int X, Int Y, Int pX, Int pY, RA3G20Ctx &ctx ) -> Bool
	{
		ctx.reject = TRUE;
		ctx.blocked = 0;
		ctx.allyPassed = FALSE;
		ctx.enemyUncrushable = FALSE;
		if (standNew && X == gX && Y == gY && ra3In( X, Y ))
		{
			ctx.reject = FALSE;
			return TRUE;
		}
		if (!ra3In( X, Y ) || ra3G20Gate( X, Y, ignore, surfaces, ra3SurfMask( obj ) ) != 0)
			return FALSE;
		ra3G20Box( obj, n, X, Y, TRUE, pX, pY, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, !boxOld, ignore, surfaces, ctx );
		if (ctx.reject)
			return FALSE;
		if (standNew)
		{
			const ICoord2D par = { pX, pY };
			return ra3Units690680( obj, &par, X, Y, LAYER_GROUND, n / 2, hUp, TRUE, ignore ) != -1;
		}
		ObjectID ids[16];
		for (Int j = Y - n / 2; j < Y - n / 2 + n; ++j)
			for (Int i = X - n / 2; i < X - n / 2 + n; ++i)
			{
				const Int c = ra3UnitsInCell( this, i, j, LAYER_GROUND, ids, 16 );
				for (Int k = 0; k < c; ++k)
				{
					if (ids[k] == obj->getID() || ids[k] == ignore)
						continue;
					Object *u = TheGameLogic->findObjectByID( ids[k] );
					if (u == nullptr || u->isEffectivelyDead())
						continue;
					if (obj->getRelationship( u ) != ALLIES)
					{
						if (!obj->canCrushOrSquish( u, TEST_CRUSH_ONLY ))
							return FALSE;
						continue;
					}
					if (RA3Push::pathPriority( u ) >= myPrio)
						return FALSE;
				}
			}
		return TRUE;
	};
	const Int sIdx = idxOf( sX, sY ), gIdx = idxOf( gX, gY );
	{
		RA3G20Node &s = m_ra3G20Nodes[(size_t)sIdx];
		s.g = 0;
		const Int h = hOf( sX, sY );
		s.f = (UnsignedShort)(h > 0xFFFF ? 0xFFFF : h);
		s.parent = -1;
		s.state = 2;
		s.mark = 0;
		m_ra3G20Touched.push_back( sIdx );
		RA3G20Heap e = { s.f, sIdx };
		m_ra3G20Heap.push_back( e );
		std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
	}
	const Int cap = (Int)(500 * 1.0f);	// AI+396 = 1.0, as ra3Grid20Search (r27 A 1 (6), E1: 7B71A0 its only writer)
	static const Int DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 };	// E N W S NE NW SW SE
	static const Int DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	Int count = 0, found = -1;
	while (!m_ra3G20Heap.empty())
	{
		std::pop_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		const Int cur = m_ra3G20Heap.back().idx;
		m_ra3G20Heap.pop_back();
		RA3G20Node &nd = m_ra3G20Nodes[(size_t)cur];
		nd.state = 1;
		const Int cX = m_ra3X0 + cur % W, cY = m_ra3Y0 + cur / W;
		if (cur == gIdx)
		{
			found = cur;
			break;
		}
		if (count >= cap)
			break;
		Bool ok4[4];
		RA3G20Ctx ctx4[4];
		for (Int i = 0; i < 4; ++i)
			ok4[i] = open( cX + DX[i], cY + DY[i], cX, cY, ctx4[i] );
		Int c = 0;
		for (Int i = 0; i < 8; ++i)
		{
			if (i >= 4 && !(ok4[i & 3] && ok4[(i + 1) & 3]))
				continue;
			const Int mX = cX + DX[i], mY = cY + DY[i];
			if (!ra3In( mX, mY ))
				continue;
			const Int mi = idxOf( mX, mY );
			RA3G20Node &m = m_ra3G20Nodes[(size_t)mi];
			if (m.state != 0)
				continue;
			++c;
			m_ra3G20Touched.push_back( mi );
			RA3G20Ctx ctx;
			const Bool ok = i < 4 ? ok4[i] : open( mX, mY, cX, cY, ctx );
			if (i < 4)
				ctx = ctx4[i];
			if (!ok)
			{
				m.state = 1;
				continue;
			}
			const RA3Cell *mc = ra3Cell( mX, mY );
			const Bool pinched = (mc->flags & RA3_CELL_PINCHED) != 0;
			Int step = (DX[i] == 0 || DY[i] == 0) ? 10 : 14;
			if (pinched)
				step += 14;
			Int extra = 0;
			if (mc->type == 2 && !pinched)
			{
				const Real za = TheTerrainLogic->getGroundHeight( 20.0f * cX, 20.0f * cY );
				const Real zb = TheTerrainLogic->getGroundHeight( 20.0f * mX, 20.0f * mY );
				if (fabs( za - zb ) < 20.0f)
					extra += 98;
			}
			else if ((pinched || (mc->flags & RA3_CELL_WATER_EDGE) != 0) && abs( mX - gX ) + abs( mY - gY ) > 3)
				extra += 10;
			if (mc->type == 4 && mc->owner != ignore)
				extra += 1000;
			extra += 10 * ctx.blocked;
			// STAND-IN (e9_stand c34, the coordinator's decision 11-13): the original's 693D20 passes a8 = 0 (r29 B 29.2.1 (6),
			// E1). Copied, infantry cannot get into a transport: the one being entered (our ignored obstacle) stands at its goal
			// with a priority above theirs (30 > 25), so chain 1 gives -1, every cell of its box g +500, the search runs into its
			// 500 and 76F200 finds no way round (transport, enter_exit). Here a8 is the request's ignored obstacle, as 69FC20's.
			// Why the original has no such trouble is round 31's question (its type 10 request when entering a container, the
			// container's goal claim, the priorities compared)
			if (standNew)
			{
				const ICoord2D par = { cX, cY };
				const Int r = ra3Units690680( obj, &par, mX, mY, LAYER_GROUND, n / 2, hUp, TRUE, ignore );
				extra += r >= 0 ? r : 500;
			}
			m.g = (UnsignedShort)(nd.g + step + extra);
			m.parent = cur;
			const Int f = (Int)m.g + hOf( mX, mY );
			m.f = (UnsignedShort)(f > 0xFFFF ? 0xFFFF : f);
			m.state = 2;
			RA3G20Heap e = { m.f, mi };
			m_ra3G20Heap.push_back( e );
			std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		}
		count += c;
	}
	m_ra3FrameCount += count * RA3_BLOCK_COUNT;	// (counted in the frame's budget; 6B3C90's refusal not mapped: never refused)
	const Bool logs = RA3Push::logs( obj );
	if (logs)
		fprintf( stderr, "[r28] f%u %u %s: 76F200 type-10 search %d %d -> %d %d (n %d) to %.1f %.1f: %s, count %d\n",
			TheGameLogic->getFrame(), (unsigned)obj->getID(), obj->getTemplate()->getName().str(), sX, sY, gX, gY, n, tgt.x, tgt.y,
			found >= 0 ? "found" : "none", count );
	if (found < 0)
		return nullptr;
	// the new path's points: obj's position, the cells after the start, tgt
	std::vector<Coord3D> pts;
	for (Int k = found; k >= 0 && k != sIdx; k = m_ra3G20Nodes[(size_t)k].parent)
	{
		Coord3D q;
		q.x = ra3G20PointOf( m_ra3X0 + k % W, odd );
		q.y = ra3G20PointOf( m_ra3Y0 + k / W, odd );
		pts.push_back( q );
	}
	if (found == sIdx)
	{
		Coord3D q;
		q.x = ra3G20PointOf( gX, odd );
		q.y = ra3G20PointOf( gY, odd );
		pts.push_back( q );
	}
	const Coord3D tail = pts.front();	// (the goal cell's point: E3, f24724's new path ends (5441, 2041) for the point (5444.1, 2047.2))
	pts.push_back( from );
	std::reverse( pts.begin(), pts.end() );
	// the old path's optimized chain: its segment nearest obj, then on from it the one nearest tgt (69D770)
	std::vector<PathNode *> oc;
	for (PathNode *q = old->getFirstNode(); q != nullptr; q = q->getNextOptimized() != nullptr ? q->getNextOptimized() : q->getNext())
		oc.push_back( q );
	auto segDist2 = []( const Coord3D &a, const Coord3D &b, const Coord3D &p ) -> Real
	{
		const Real ux = b.x - a.x, uy = b.y - a.y, n2 = ux * ux + uy * uy;
		Real t = n2 > 0.0f ? ((p.x - a.x) * ux + (p.y - a.y) * uy) / n2 : 0.0f;
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		const Real dx = p.x - a.x - t * ux, dy = p.y - a.y - t * uy;
		return dx * dx + dy * dy;
	};
	Int s0 = 0;
	Real bd = 1.0e30f;
	for (Int i = 0; i + 1 < (Int)oc.size(); ++i)
	{
		const Real d = segDist2( *oc[i]->getPosition(), *oc[i + 1]->getPosition(), from );
		if (d < bd)
		{
			bd = d;
			s0 = i;
		}
	}
	Int sT = s0;
	bd = 1.0e30f;
	for (Int i = s0; i + 1 < (Int)oc.size(); ++i)
	{
		const Real d = segDist2( *oc[i]->getPosition(), *oc[i + 1]->getPosition(), tail );
		if (d < bd)
		{
			bd = d;
			sT = i;
		}
	}
	Path *way = newInstance(Path);
	Coord3D lastPt = from;
	Bool any = FALSE;
	// (P-D PF-07 (2b); 69E810, gp27.c 12789-12850, E1: the old path's nodes after the new tail are relinked as they are, none
	// rebuilt) rules 4 with the bridges' layers and GGC_RA3_G20_NODE_LAYER_OLD unset: the old path's kept nodes keep their z
	// (a deck's; e9d628: bridge_break's dog 628, its goal node on bridge 2 was rebuilt at the ground's 130 under it, the
	// samples toward it went below the deck and 85F8C0 took the ground). The new points as before: the ground's height (our
	// type-10 search is on the ground's cells, STAND-IN). GGC_RA3_G20_NODE_LAYER_OLD=1: every node the ground's height
	const Bool keepOldZ = ra3Rules4Game() && ra3LayersActive() && !ra3G20NodeLayerOld();
	auto add = [&]( const Coord3D &q, PathfindLayerEnum layer, Bool keepZ )
	{
		if (any && fabs( q.x - lastPt.x ) < 0.01f && fabs( q.y - lastPt.y ) < 0.01f)
			return;
		Coord3D z = q;
		if (!keepZ)
			z.z = TheTerrainLogic->getGroundHeight( z.x, z.y );
		way->appendNode( &z, layer );
		lastPt = q;
		any = TRUE;
	};
	for (size_t i = 0; i < pts.size(); ++i)
		add( pts[i], LAYER_GROUND, FALSE );
	for (Int i = sT + 1; i < (Int)oc.size(); ++i)
	{
		const Coord3D *q = oc[i]->getPosition();
		if (i == sT + 1 && (q->x - tail.x) * (q->x - tail.x) + (q->y - tail.y) * (q->y - tail.y) < 1.0f)
			continue;
		add( *q, oc[i]->getLayer(), keepOldZ );
	}
	// 6B0AE0: 6ADDD0 mode 1, window 12, from the node after the head
	std::vector<PathNode *> v;
	for (PathNode *q = way->getFirstNode(); q != nullptr; q = q->getNext())
	{
		q->setCanOptimize( TRUE );
		v.push_back( q );
	}
	const Int N = (Int)v.size();
	std::vector<Int> opt( N, -1 );
	if (N > 2)
		ra3G20Window( obj, v, 1, 12, FALSE, way, surfaces, opt );
	Bool changed = FALSE;
	for (Int i = 0; i + 1 < N; ++i)
	{
		if (opt[i] > i + 1)
			changed = TRUE;
		v[i]->setNextOptimized( opt[i] >= 0 ? v[opt[i]] : v[i + 1] );
	}
	way->markOptimized();
	if (ra3Ring2CursorOn())
	{
		if (!changed)
			way->ra3SetRing2Done();	// (B) the move steps push it while not done
	}
	else
	{
		RA3Ring2 r2;
		r2.id = obj->getID();
		r2.path = way;
		r2.from = nullptr;
		r2.done = !changed;
		r2.lastPos = from;
		Bool put = FALSE;
		for (size_t q = 0; q < m_ra3Ring2.size(); ++q)
			if (m_ra3Ring2[q].id == r2.id)
			{
				m_ra3Ring2[q] = r2;
				put = TRUE;
			}
		if (!put)
			m_ra3Ring2.push_back( r2 );
	}
	if (logs)
	{
		fprintf( stderr, "[r28] f%u %u: 76F200 spliced (old segments %d / %d)%s:", TheGameLogic->getFrame(), (unsigned)obj->getID(), s0, sT,
			changed ? " optimized" : "" );
		for (PathNode *q = way->getFirstNode(); q != nullptr; q = q->getNextOptimized())
			fprintf( stderr, " (%.1f %.1f)", q->getPosition()->x, q->getPosition()->y );
		fprintf( stderr, "\n" );
	}
	return way;
}
