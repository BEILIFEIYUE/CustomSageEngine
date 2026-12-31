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

// FILE: RA3Pathfinder.cpp /////////////////////////////////////////////////////////////////////////
// Desc:   the pathfinder of a SAGE game (RA3Pathfinder.h)
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "GameLogic/Pathfinder/RA3Path.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AI/Steering/SteeringBaseline.h" // P1-S1 baseline instrumentation
#include "GameLogic/AI/Steering/SteeringSystem.h" // CustomSageEngine nav redesign P1
#include "GameLogic/AI/NavMesh/NavMeshSystem.h" // CustomSageEngine nav redesign P2
#include "GameLogic/AI/FlowField/FlowFieldCache.h" // CustomSageEngine nav redesign P3
#include "Common/CustomSageRules.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageAIDataSettings.h"
#include "Common/SageSettings/SagePathfindSettings.h"
#include "GameLogic/RA3PushGame.h"	// (rules 4, M3 commit D2: RA3Push::rules3Up)
#include "GameLogic/RA3AIData.h"	// (CustomSageEngine, e4_r28: AIData's WadeWaterDepth / DeepWaterDepth for Red Alert 3's cells)
#include "GameLogic/Module/RA3EncloseUpdate.h"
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
#include "GameLogic/RA3TargetRecord.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameText.h"
#include "Common/GameAudio.h"
#include "Common/MapObject.h"
#include "Common/MiscAudio.h"
#include "Common/NameKeyGenerator.h"
#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.
#include "GameLogic/ScriptEngine.h"
#include "Common/Xfer.h"
#include <algorithm>
#include <map>	// (CustomSageEngine push E, round 26 B 8.1: ra3MoveAwaySearch)
#include <functional>	// (CustomSageEngine e6_r30: the route searches' bridge context)
#include <set>	// (CustomSageEngine e4_r28: the hierarchical route, ra3G20Route)
#include "Common/XferCRC.h"
#include "Common/PerfMetrics.h"
#include "GameLogic/RA3Object/RA3GeometryInfo.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/ZHPathfinder.h"
#include "GameLogic/RA3Bridge.h"
#include "GameLogic/SageOldCells.h"
#include "RA3PathfinderInternal.h"
#include "AIPathfindInternal.h"

RA3Pathfinder *RA3Pathfinder::s_the = nullptr;

//-------------------------------------------------------------------------------------------------
RA3Pathfinder::RA3Pathfinder()
{
	reset();
}

//-------------------------------------------------------------------------------------------------
/*static*/ Pathfinder *Pathfinder::create()
{
	return RA3Pathfinder::create();
}

Bool Pathfinder::hasBridgeNavLayers() const
{
	const Bool on = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVLAYER_ON") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVLAYER_ON")[0] == '1';
	if (on)
		return TRUE;
	const Bool off = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVLAYER_OFF") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVLAYER_OFF")[0] == '1';
	return !off && CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS);
}

void Pathfinder::debugCellsOfTen( const Object *obj, ICoord2D &atCell, ICoord2D &toCell ) const
{
	RA3PathGrid::cellsOfTen( obj, atCell, toCell );
}

Bool Pathfinder::debugUnitHoldsCell10( const Object *obj, Int x, Int y, Bool goal ) const
{
	const PathfindCell *c = const_cast<Pathfinder *>( this )->getCell( obj->getLayer(), x, y );
	return c != nullptr && (goal ? c->getGoalUnit() : c->getPosUnit()) == obj->getID();
}

Bool Pathfinder::debugBuildingHoldsCell10( const Object *obj, Int x, Int y ) const
{
	const PathfindCell *c = const_cast<Pathfinder *>( this )->getCell( obj->getLayer(), x, y );
	return c != nullptr && c->getObstacleID() == obj->getID();
}

Bool RA3Pathfinder::isCustomBridge( const Bridge *bridge ) const
{
	return RA3Bridge::of( bridge ) != nullptr;
}

Bool RA3Pathfinder::anyCustomBridge() const
{
	return RA3Bridge::any();
}

Bool RA3Pathfinder::anyCustomBridgeCrossesLine( const Coord3D *from, const Coord3D *to ) const
{
	return RA3Bridge::anyCrossesLine( from, to );
}

Bool RA3Pathfinder::refusesBridgeNavFallback() const
{
	return CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVFALLBACK_OFF") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVFALLBACK_OFF")[0] == '1';
}

Bool RA3Pathfinder::refusesBridgeNavPartial() const
{
	return CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVPARTIAL_OFF") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVPARTIAL_OFF")[0] == '1';
}

Bool RA3Pathfinder::forcesBridgeNavGridRoute() const
{
	return CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVROUTE_OFF") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_NAVROUTE_OFF")[0] == '1';
}

Bool RA3Pathfinder::checkBridgeNavReach( const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b )
{
	if (ra3NavBridgeReachOn())
		return ra3QuickReach( "navbridge", obj, set, a, b );
	return gzNotedQuick( "NavMeshSystem bridges", set, a, b );
}

void RA3Pathfinder::snapBridgeLegEnd( const Object *obj, Coord3D *pos )
{
	const Bool legFitOld = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_LEGFIT_OLD") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_LEGFIT_OLD")[0] == '1';
	if (!legFitOld && ra3PathfindWidthCells( obj ) != 0)
		nearestStandableRA3( obj, pos );
}

Path *RA3Pathfinder::findBridgeLegPath( Object *obj, const PathfindLocoProps &locomotorSet, const Coord3D *from, const Coord3D *to )
{
	return findGridPathRA3( obj, locomotorSet, from, to );
}

Bool RA3Pathfinder::debugUnitHoldsCell10( const Object *obj, Int x, Int y, Bool goal ) const
{
	if (!ra3Claims10())
	{
		if (x < 0 || y < 0)
			return FALSE;
		const Int L = (Int)obj->getLayer() >= 2 ? (Int)obj->getLayer() : 1;
		for (const RA3PathGrid::Claim *c = firstClaim( L, x / 2, y / 2, goal ? RA3PathGrid::CLAIM_GOAL : RA3PathGrid::CLAIM_POS ); c != nullptr; c = c->next)
			if (c->obj == obj)
				return TRUE;
		return FALSE;
	}
	return Pathfinder::debugUnitHoldsCell10( obj, x, y, goal );
}

Bool RA3Pathfinder::debugBuildingHoldsCell10( const Object *obj, Int x, Int y ) const
{
	const RA3PathGrid::RA3Cell *c20 = !ra3Map10() && x >= 0 && y >= 0 ? ra3Cell( x / 2, y / 2 ) : nullptr;
	if (c20 != nullptr)
		return c20->owner == obj->getID();
	return Pathfinder::debugBuildingHoldsCell10( obj, x, y );
}

//-------------------------------------------------------------------------------------------------
/*static*/ Pathfinder *RA3Pathfinder::create()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only)
		return NEW ZHPathfinder;
	s_the = NEW RA3Pathfinder;
	return s_the;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void RA3Pathfinder::chooseForGame()
{
	const Bool old = SageOldCells::wanted();
	if (s_the == nullptr || (dynamic_cast<SageOldCells *>( s_the ) != nullptr) == old)
		return;
	TheAI->usePathfinder( nullptr );	// (s_the goes with it)
	if (old)
		s_the = NEW SageOldCells;
	else
		s_the = NEW RA3Pathfinder;
	TheAI->usePathfinder( s_the );
}

//-------------------------------------------------------------------------------------------------
PathfindLayerEnum RA3Pathfinder::addBridge( Bridge *theBridge )
{
	for (Int layer = LAYER_GROUND + 1; layer <= LAYER_WALL; ++layer)
		if (m_ra3LayerBridge[layer] == nullptr)
		{
			m_ra3LayerBridge[layer] = theBridge;
			return (PathfindLayerEnum)layer;
		}
	DEBUG_CRASH(("Ran out of bridge layers."));
	return LAYER_GROUND;
}

/// 6ADB10 (E1), its last step: the cells' zones (6A4430)
void RA3Pathfinder::newMap()
{
	newMap20();
	ra3NotePortals();
	if (ra3ZoneTablesOn())
		ra3ZoneRebuild();
	// (6234A0: 1.12 makes the cells first and then the map's objects, which claim as they are made; ours the other way round)
	if (!TheGameLogic->isLoadingSave())
		for (Object *obj = TheGameLogic->getFirstObject(); obj != nullptr; obj = obj->getNextObject())
			if (obj->getContainedBy() == nullptr)
				ra3ClaimBirthPlace( obj, *obj->getPosition() );
}

void RA3Pathfinder::crc( Xfer *xfer )
{
	Pathfinder::crc( xfer );
	Int count = (Int)m_ra3Requests.size();
	xfer->xferInt( &count );
	for (ObjectID &id : m_ra3Requests)
		xfer->xferObjectID( &id );
}

/// Nothing of the original's: the ground is read once, as the cells are made (6A8B60 is called by 6ADB10 alone, E2), and its water never rises (861E80).
/// CSE_RA3_MAP_RECALC_OLD=1: the cells made again, without the structures on them and the units' claims, as before
void RA3Pathfinder::forceMapRecalculation()
{
	if (!ra3Search23( CSE_LOGIC_ENV("CSE_RA3_MAP_RECALC_OLD") ))
		ra3BuildCells();
	if (TheNavMesh)
		TheNavMesh->markAllDirty();
	if (TheFlowField)
		TheFlowField->reset();
}

/// 6A8EB0 (E1): an object put on the map or taken off it; no projectile, nothing DO_NOT_CLASSIFY. Put on it claims where it is (6DD330); taken off it
/// gives both its claims back (6DD2C0, 6DD340). Then, a structure, its cells. CSE_RA3_NOCLASSIFY_CLAIM_OLD=1: something DO_NOT_CLASSIFY claims too
void RA3Pathfinder::classifyObjectFootprint( Object *obj, Bool insert )
{
	if (obj->isKindOf( KINDOF_PROJECTILE )
		|| RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_DO_NOT_CLASSIFY ))
		return;
	if (insert)
		updatePos( obj, obj->getPosition() );
	else
	{
		giveBackGoal( obj );
		giveBackPos( obj );
	}
	ra3ClassifyObject( obj, insert );
}

/// (863210 / 8632E0 -> 695E40) a stretch broken or the bridge repaired: its layer paved again at once (694DE0; the zones made again before the
/// next frame's searches)
void RA3Pathfinder::reclassifyRA3Bridge( Bridge *theBridge )
{
	if (theBridge == nullptr || !m_ra3LayersBuilt || (Int)theBridge->getLayer() < 2)
		return;
	// (695E40, E1) the last one too, that 6A54A0 never paves. CSE_RA3_BRIDGE15_OLD=1: not that one
	if ((Int)theBridge->getLayer() <= 14 || ra3Search23( CSE_LOGIC_ENV("CSE_RA3_BRIDGE15_OLD") ))
		ra3PaveLayer( (Int)theBridge->getLayer() );
}

//-------------------------------------------------------------------------------------------------
Path *RA3Pathfinder::patchPath( const Object *obj, const PathfindLocoProps& locomotorSet, Path *originalPath, Bool blocked )
{
	gzNoted( "patchPath" );	// (GZ2)
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Path *RA3Pathfinder::getMoveAwayFromPath(Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2)
{
	return getMoveAwayFromPath(obj, otherObj, pathToAvoid, otherObj2, pathToAvoid2, FALSE);
}


/// 6B4BE0 (E1): the grid emptied, then the requests
void RA3Pathfinder::reset()
{
	if (TheSteering)
		TheSteering->reset();
	if (TheNavMesh)
		TheNavMesh->reset();
	if (TheFlowField)
		TheFlowField->reset();
	gzReadsPrint( ra3Rules4Game() );	// (GZ5 gzreads)
	ra3ResetGrid();
	ra3ResetRequests();

	// what Pathfinder keeps for every game
	m_ignoreObstacleID = INVALID_ID;
	m_isTunneling = FALSE;
	m_cumulativeCellsAllocated = 0;
	m_moveAlliesDepth = 0;
	std::fill( m_queuedPathfindRequests, m_queuedPathfindRequests + PATHFIND_QUEUE_LEN, INVALID_ID );	// (in its checksum; ours are m_ra3Requests)
	m_queuePRHead = m_queuePRTail = 0;
	std::fill( m_wallPieces, m_wallPieces + MAX_WALL_PIECES, INVALID_ID );	// (Command & Conquer 4's)
	m_numWallPieces = 0;
	m_wallHeight = TheAI != nullptr && TheAI->getAiData() != nullptr ? TheAI->getAiData()->m_wallHeight : 0.0f;
	deleteInstance( debugPath );
	debugPath = nullptr;
	debugPathPos.zero();
	m_frameToShowObstacles = 0;
#if RTS_ZEROHOUR && RETAIL_COMPATIBLE_CRC
	m_classifyFenceZeroInit = FALSE;
#endif
}

/// 6ADA80 (E1), in its order: not ready (+8), the cells with their claims, how far they go (+12, +28), the bridges' layers (68CA70), the zones (6AD280)
void RA3Pathfinder::ra3ResetGrid()
{
	m_isMapReady = FALSE;
	claimsClear();
	m_ra3Cells.clear();
	m_humanClosed = FALSE;

	m_ra3X0 = m_ra3Y0 = 0;
	m_ra3X1 = m_ra3Y1 = -1;
	m_extent.lo.x = m_extent.lo.y = m_extent.hi.x = m_extent.hi.y = 0;
	m_logicalExtent = m_extent;

	for (RA3Layer &layer : m_ra3Layer)
	{
		layer.on = FALSE;
		layer.cells.clear();
		layer.ox = layer.oy = layer.w = layer.h = 0;
		layer.ax = layer.ay = layer.bx = layer.by = -1;
	}
	std::fill( m_ra3LayerBridge, m_ra3LayerBridge + LAYER_LAST + 1, (Bridge *)nullptr );
	m_ra3LayersBuilt = FALSE;
	m_ra3MaxL = 1;
	m_ra3Repave = FALSE;	// (+86264)
	m_ra3Portals.clear();

	m_ra3ZoneMap.clear();
	m_ra3ZBlocks.clear();
	m_ra3ZBX = m_ra3ZBY = 0;
	m_ra3ZKey.clear();
	m_ra3ZT140.clear();
	m_ra3ZT160.clear();
	for (Int k = 0; k < 7; ++k)
	{
		m_ra3ZPar[0][k].clear();
		m_ra3ZPar[1][k].clear();
		m_ra3ZParH[k].clear();
		m_ra3ZL1Dirty[k] = m_ra3ZL1HDirty[k] = FALSE;
	}
	m_ra3ZHumanSame = TRUE;
	m_ra3ZLevel1Dirty = m_ra3ZHumanDirty = m_ra3ZAuxDirty = FALSE;
	m_ra3ZoneBuilt = m_ra3ZoneFull = m_ra3ZoneSome = FALSE;
}

/// 6B3BD0 (E1): nothing asked for, nothing counted, no search kept to go on with
void RA3Pathfinder::ra3ResetRequests()
{
	m_ra3Requests.clear();
	m_ra3Ring1.clear();
	m_ra3RouteSaved.clear();
	m_ra3G20Fallback.clear();

	m_ra3Batch = 0;
	m_ra3FrameCount = m_ra3SearchStart = 0;
	m_ra3ExtraMoveAway = m_ra3ExtraCollision = 0;
	m_ra3ZonesSkipFrame = 0;
	m_ra3DiagHier = m_ra3DiagExtends = 0;

	// the running request's
	m_ra3AllyCostMode = m_ra3WantPartial = m_ra3LastPartial = FALSE;
	m_ra3SeedPath = nullptr;
	m_ra3SeedNode = nullptr;
	m_ra3ExtendCount = 0;
	m_ra3RouteFrom.zero();
	m_ra3RouteTo.zero();
	m_ra3G20NoProgress = FALSE;
	m_ra3G20NoBest = 0;
	m_ra3LineMovingId = m_ra3BridgeReqFor = m_ra3HierCutFor = INVALID_ID;
}

static void xferIDs( Xfer *xfer, std::vector<ObjectID> &ids )
{
	UnsignedInt count = (UnsignedInt)ids.size();
	xfer->xferUnsignedInt( &count );
	if (xfer->getXferMode() == XFER_LOAD)
		ids.assign( count, INVALID_ID );
	for (ObjectID &id : ids)
		xfer->xferObjectID( &id );
}

/// 6B21A0 (E1): the requests not served yet, the frame's count, the first ring, the second, the frame's extra searches (+28, +32). A request is its
/// unit's (what it wants is in the unit's own state)
void RA3Pathfinder::ra3XferRequests( Xfer *xfer )
{
	std::vector<ObjectID> second;
	for (const RA3Ring2 &waiting : m_ra3Ring2)
		second.push_back( waiting.id );
	xferIDs( xfer, m_ra3Requests );
	xfer->xferInt( &m_ra3FrameCount );
	xferIDs( xfer, m_ra3Ring1 );
	xferIDs( xfer, second );
	xfer->xferInt( &m_ra3ExtraCollision );
	xfer->xferInt( &m_ra3ExtraMoveAway );
	if (xfer->getXferMode() != XFER_LOAD)
		return;
	m_ra3Ring2.clear();
	for (ObjectID id : second)
		ra3PushRing2Cursor( id );
}

namespace
{
/// 689D00 (E1). A game saved without it goes on as it did: a unit that waited for its path then waits on till its next order.
/// CSE_RA3_PATH_SAVE_OLD=1, and the games of cells of 10: nothing in it
class RequestsSnapshot : public Snapshot
{
protected:
	virtual void crc( Xfer * ) override { }
	virtual void loadPostProcess() override { }
	virtual void xfer( Xfer *xfer ) override
	{
		const XferVersion currentVersion = 1;
		XferVersion version = currentVersion;
		xfer->xferVersion( &version, currentVersion );
		Bool there = RA3Pathfinder::get() != nullptr && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_SAVE_OLD") );
		xfer->xferBool( &there );
		if (there && RA3Pathfinder::get() != nullptr)
			RA3Pathfinder::get()->ra3XferRequests( xfer );
	}
};
}

Snapshot *RA3Pathfinder::requestsSnapshot()
{
	static RequestsSnapshot s_snapshot;
	return &s_snapshot;
}

/**
 * CustomSageEngine (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's layer (TerrainLogic::addRA3BridgeToLogic): addBridge
 * (the first free from 2, as the original's 699C60). Before newMap (the bridges built before the map objects, the
 * default) that is all: newMap allocates and classifies it with the others. After it (CSE_RA3_BRIDGE_AFTER=1, or again
 * after a load) the layer's cells are allocated and classified here and the zones calculated again, as newMap and
 * classifyMap do; the navmesh and the flow fields as forceMapRecalculation (the ground cells under the deck change)
 */
PathfindLayerEnum RA3Pathfinder::addRA3Bridge(Bridge *theBridge)
{
	const PathfindLayerEnum layer = addBridge(theBridge);
	// CustomSageEngine (e6_r30; r30 A B2 / B5, 699C60) after the cells: the layer's sub-grid now (698520), all the layers paved again
	// before the next frame's searches (pf+86264 -> 6A54A0) and the zones made again (pf+85265)
	if (m_ra3LayersBuilt && layer != LAYER_GROUND && !m_ra3Cells.empty())
	{
		ra3LayerAlloc( (Int)layer );
		m_ra3Repave = TRUE;
		m_ra3ZoneFull = TRUE;
	}
	return oldAddRA3Bridge( layer );
}

/**
 * CustomSageEngine (Red Alert 3, bridges; IDA round 23 reader C, 23.7.1: 6A8EB0, 7E2A90, 6A7900, E1): test13's T7. The original puts
 * a structure's footprint into the grid when it stands at most 20 over the water's surface (where the water is over the
 * height map) or the ground, 30 for a BRIDGE_SEGMENT or BRIDGE_ENDCAP, NO_COLLIDE or not; a centre piece or end cap (in the
 * data KindOf CAN_BUILD_ON_WATER and CAN_BUILD_ON_DEEP_WATER) takes the water cells alone (6A7900: cell types 1 and 7),
 * never land. So Snow Plow's low bridge (its deck 10 over the water) keeps the ships back, the high one (80) does not, a
 * broken stretch lets them through, a repaired one stops them again (test13 D, H, J, L: E3), and the end caps on the banks
 * never close the way onto the bridge. On in every Red Alert 3 game with the bridges (the rules' "bridge", whatever the
 * rules version, as commits 4 and 4b); CSE_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4=1: rules 4 alone (physicsPart(PHYS_SHAPES)).
 * Off with CSE_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1 (commit 3's exemption) or commit 3's CSE_RA3_BRIDGE_FOOTPRINT_OLD=1
 */
Bool RA3Pathfinder::ra3BridgePieceFootprint()
{
	const char *pieceOld = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PIECE_FOOTPRINT_OLD");
	const char *footprintOld = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_FOOTPRINT_OLD");
	const char *rules4 = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PIECE_FOOTPRINT_RULES4");
	if ((pieceOld != nullptr && pieceOld[0] == '1') || (footprintOld != nullptr && footprintOld[0] == '1'))
		return FALSE;
	if (!CustomSageRules::has(CustomSageRules::FEATURE_RA3_BRIDGES) || CustomSageRules::ruleSetOf(nullptr) != CustomSageRules::RULESET_RA3)
		return FALSE;
	return !(rules4 != nullptr && rules4[0] == '1') || CustomSageRules::physicsPart(CustomSageRules::PHYS_SHAPES, nullptr);
}

#if !(RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING)
Bool RA3Pathfinder::ra3WaterStructObstacleOn()
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_ra3Only || !ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_WATER_STRUCT_OBSTACLE_OLD");
	return !(old != nullptr && old[0] == '1');
}
#endif

/**
 * CustomSageEngine (Red Alert 3, rules 4; IDA round 23 23.2.4, E1: pq23.c 690F20 (11434); 68D810: round 22 f3e22.c 2950; 68A130's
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
 * All of it is ra3G20AdjustGoal's below: AI+1084 and the layer of each cell of the footprint with CSE_RA3_G20_FIT_OLD unset, a SHIP's height with
 * CSE_RA3_ADJUST_HEIGHT_OLD unset. Generals' adjustDestination differs: the first cell that passes (no lap), checkDestination's test, the exact point kept for a human's single unit.
 */
static Int ra3UnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut );	// (below)
// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 B 8.1: 690F20 / 68D810 / 68A130, fits = 6B0180 + 6A6E40 + 69FCF0) the
// goal snapped on Red Alert 3's 20-unit cells, always: the start cell (odd N truncated, even rounded) when it fits, else
// the square spiral (a3 +x, a3 +y, a3 + 1 -x, a3 + 1 -y; a3 += 2; budget 400 - (2 + 4 a3) a ring), the nearest of a ring
// (the first on a tie); the point (20 X + 10 odd, 20 X + 1 even). FALSE: adjustGoalRA3v23 (6ACF10).
// The footprint is 6A6E40's (ra3G20Fit) with the claims of the cells of 20. Below, with CSE_RA3_G20_FIT_OLD=1 alone: the 0x400 exception not
// mapped; "another's structure" = a type 4 cell not owned by the object the unit ignores; the logical edge on our cells
// CustomSageEngine (rules 4, SG2 11-22, E30; IDA r35 goal35.c 693A00, r27 gs27.c 6DDAC0 / 6FC5D0, E1; claude_docs/r37_result_A.md 2.4)
// 693A00's height for the pick (CSE_RA3_PICK_ASKEDZ_OLD): 6DDAC0 (the current locomotor goes on water: its Red Alert 3
// surfaces & 0x82) or 6FC5D0 (SUBMERGED, status 192): 85A780 at the point, the water's level where the point is under water,
// else 0 (no height window); else the asked point's
// own z (the formation's slot: the click's, 832C20). 6DDAC0's second half (R38A R38-01, E1 + E2): the locomotor's
// PreferredHeight (+0x44) + (+0x54, taken 0) > -19 (the Akula -40, the Yari -25, the Sea-wing -35 do not go "on" water)
Real ra3PickHeight( const Object *obj, const Coord3D &pt )
{
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *cur = ra3Ai != nullptr ? ra3Ai->getRA3CurLocomotor() : nullptr;
	const Bool onWaterSurf = cur != nullptr && cur->getLocomotorTemplate() != nullptr && (cur->getLocomotorTemplate()->getRA3Surfaces() & 0x82u) != 0;
	Bool water = onWaterSurf && cur->getPreferredHeight() > -19.0f;
	static const Int submerged = RA3WeaponStatuses::statusIndex( "SUBMERGED" );
	static const Int surfaced = RA3WeaponStatuses::statusIndex( "SURFACED" );
	if (!water && obj != nullptr && submerged >= 0 && RA3WeaponStatuses::isOn( obj, submerged ))
		water = TRUE;
	const Bool subMoveOld = (CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_MOVE_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_MOVE_OLD")[0] == '1') ||
		(CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1');
	// (693A00: 6DDAC0 or 6FC5D0, E1) those two and no more. CSE_RA3_PICK_SURFACED_OLD=1: one that is SURFACED too, as before
	if (!water && !RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PICK_SURFACED_OLD") ) && !subMoveOld && onWaterSurf && obj != nullptr && surfaced >= 0 && RA3WeaponStatuses::isOn( obj, surfaced ))
		water = TRUE;
	if (!water)
		return pt.z;
	Real w = 0.0f;
	return TheTerrainLogic->isUnderwater( pt.x, pt.y, &w ) ? w : 0.0f;
}

/// (6A8AB0, E1) the grid's +28 to +40: the playable map's corners in cells, the far ones one less
struct RA3PlayableCells
{
	Int x0, y0, x1, y1;
	RA3PlayableCells()
	{
		Region3D ext;
		TheTerrainLogic->getExtent( &ext );
		x0 = (Int)(ext.lo.x * 0.05f);
		y0 = (Int)(ext.lo.y * 0.05f);
		x1 = -1 - (Int)(ext.hi.x * -0.05f);
		y1 = -1 - (Int)(ext.hi.y * -0.05f);
	}
	Bool has( Int X, Int Y ) const { return X >= x0 && Y >= y0 && X <= x1 && Y <= y1; }
};
/// CSE_RA3_PLACE_EDGE_OLD=1: on our cells of 10, as before (half a cell off where the map's playable side is no multiple of 20)
static Bool ra3PlaceEdgeOn() { return RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PLACE_EDGE_OLD") ); }

Bool RA3Pathfinder::ra3G20AdjustGoal(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick)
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
	const RA3PlayableCells playable;
	const Bool edge20 = ra3PlaceEdgeOn();
	const Coord3D goal = *dest;
	// (690F20, E1) the layer the goal is on by its height (85F8C0), and that layer's cells, heights and units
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
	// CSE_RA3_PICK_ASKEDZ_OLD=1, not pick, not rules 4: the goal's layer's height, as before (690F20's)
	const Bool askedZ = pick && !ra3PickPointOld() && ra3Rules4Game() && !ra3PickAskedZOld();
	// (690F20, 6B0180, E1) not pick: a SHIP's goal is at the water's level (none there: 0, no window), and a cell's point is always 68D0F0's, the
	// water's surface on 1 / 7. CSE_RA3_ADJUST_HEIGHT_OLD=1: the ground's heights, as before
	static const Int shipKind = RA3GameObjectTemplate::kindOfBit( "SHIP" );
	const Bool waterZ29 = !askedZ && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ADJUST_HEIGHT_OLD") );
	Real shipZ = 0.0f;
	const Bool ship29 = waterZ29 && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfBit(shipKind);
	if (ship29 && !TheTerrainLogic->isUnderwater(goal.x, goal.y, &shipZ))
		shipZ = 0.0f;
	const Real goalZ = askedZ ? ra3PickHeight(obj, goal) : (ship29 ? shipZ : layerZ(goal.x, goal.y));
	// (6B0180, 6B1580: KindOf AIRCRAFT) an aircraft: over a cliff too, and once its footprint fits neither the height nor the reach is asked
	const Bool aircraft29 = obj->isKindOf(KINDOF_AIRCRAFT) && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AIR_GRID20_OLD") );
	AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const RA3AIUpdateInterface *ra3Ai0 = RA3AIUpdateInterface::fromAI(ai);
	const Bool ignoreUnits = ra3Ai0 != nullptr && ra3Ai0->getRA3PushState().yieldRefused;
	Coord3D crit = goal;
	// (e6_r30; only with CSE_RA3_ADJUST_REACH_OLD=1: 6AF940 is reachNew below) a point on a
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
	// 68CC50 clip), on Red Alert 3's level-1 zones, a bridge's layer by 85F8C0 in them. CSE_RA3_ADJUST_REACH_OLD=1, or not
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
	// 100), and 6F0360(AI) (AI+384, else +388, the ignored obstacle, as the gate's and the box's here) as the
	// ignore of the object->cell and goal->cell tests (object->goal: 0). The rest is the same: 68DC60 walks 68D810's laps (budget
	// [CE3E2C]+0x10, MaxCellsAdjustDestination: 400, as +0x28's), 693A00's start cell is ours, 6A6E40 takes a8 0 (ours always).
	// 693A00's height is ra3PickHeight's. 68A690's cell with the fewest units (the record's +28 / +32 / +36) never comes: 69FCF0 counts only with its
	// block's +8 set, and 6A6E40 makes it 0 both ways (E1).
	// CSE_RA3_PICK_POINT_OLD=1, or not rules 4: 6B0180's test, as before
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
	// (23, CSE_RA3_G20_FIT_OLD; 6B0180 / 6B1580, E1) the footprint by 6A6E40 (ra3G20Fit), 6B0180's with AI+1084 (nobody's place
	// looked at), 6B1580's without; every cell of it on the goal's layer (their a13)
	const Bool fit23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_FIT_OLD") );
	const Bool noClaims23 = !pickNew && ra3Ai0 != nullptr && ra3Ai0->ra3Ai1084();
	auto fits = [&](Int X, Int Y, Coord3D &p) -> Bool {
		const RA3Cell *c = ra3CellL(gL, X, Y);
		if (aircraft29)
		{
			// (6B1580, 6B0180, E1) the playable cells are asked for before the KindOf is: a player's aircraft picks no place outside them either.
			// CSE_RA3_AIR_PICK_EDGE_OLD=1: it does
			if (c != nullptr && isHuman && edge20 && !playable.has(X, Y) && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AIR_PICK_EDGE_OLD") ))
				return why(X, Y, "an aircraft: the logical edge");
			if (c == nullptr || !ra3G20Fit(obj, X, Y, gL, noClaims23))
				return why(X, Y, "an aircraft: off, or the footprint (6A6E40)");
			p = ra3Spot20Point(obj, X, Y, c->layer);
			return why(X, Y, "ok");
		}
		if (c == nullptr || c->type == 2)
			return why(X, Y, "the cell: off or a cliff");
		if (c->layer != gL)
			return why(X, Y, "the cell: not on the goal's layer");
		if (isHuman && (edge20 ? !playable.has(X, Y)
			: 2 * X < m_logicalExtent.lo.x || 2 * Y < m_logicalExtent.lo.y || 2 * X + 1 > m_logicalExtent.hi.x || 2 * Y + 1 > m_logicalExtent.hi.y))
			return why(X, Y, "the logical edge");
		if (fit23)
		{
			for (Int i = X - h; i < X - h + n; ++i)
				for (Int j = Y - h; j < Y - h + n; ++j)
				{
					const RA3Cell *b = ra3CellL(gL, i, j);
					if (b == nullptr || b->layer != gL)
						return why(X, Y, "a box cell: not on the goal's layer");
				}
			if (!ra3G20Fit(obj, X, Y, gL, noClaims23))
				return why(X, Y, "the footprint (6A6E40)");
		}
		else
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
				// CustomSageEngine (rules 4, SG2 11-22, E30; IDA r27 gs27.c 6A6E40 / 69FCF0 / 696FC0, E1; r37_result_A.md 2.2) each box cell
				// through 696FC0 first: CB122C[type] & the locomotor set's surfaces (AI+508 +20, their union: ra3SurfMask) == 0 -> 5,
				// refused (t21r5 step 5: 8 / 8 clicks by the water moved a cell inland, E3). CSE_RA3_GOAL_SURFGATE_OLD=1: not
				if (zsurf != 0 && !surfGateOld && ra3G20GateC(b, ignore, locomotorSet.getValidSurfaces(), zsurf) != 0)
					return why(X, Y, "a box cell: not for its surfaces (696FC0)");
				if (ignoreUnits)
					continue;
				if (claimsOn())	// (69FCF0: the cell's info +12; the ignored one, +12 of its block, passed over)
				{
					for (const Claim *gc = firstClaim(gL, i, j, CLAIM_GOAL); gc != nullptr; gc = gc->next)
					{
						const Object *u = gc->obj;
						if (u == obj || (ignore != INVALID_ID && u->getID() == ignore))
							continue;
						if (obj->getRelationship(u) == ALLIES)
							return why(X, Y, "a friend's goal claim");
						if (RA3Push::standsAtGoal(u) && !obj->canCrushOrSquish(gc->obj, TEST_CRUSH_ONLY))
							return why(X, Y, "a standing enemy's goal claim");
					}
				}
				else if (const char *r = oldGoalClaimed( obj, bl, i, j ))
					return why(X, Y, r);
				// a unit standing in the cell claims it (r26 B 8.2 / B 8.5: 755F70 / 6FB400): ours drops an idle unit's goal claim,
				// so a standing unit registered there by its position counts (CSE_RA3_G20_FIT_OLD=1 alone comes here); CSE_RA3_GOAL_STANDCLAIM_OLD=1: not
				if (!(CSE_LOGIC_ENV("CSE_RA3_GOAL_STANDCLAIM_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_STANDCLAIM_OLD")[0] == '1'))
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
		if ((askedZ || waterZ29) && gBridge == nullptr)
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

Bool RA3Pathfinder::adjustGoalNearestRA3(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick)
{
	if (obj == nullptr || dest == nullptr)
		return FALSE;
	PerfStats::SubScope snapScope(PerfStats::SUB_GOALSNAP);	// (c51, reads only)
	PerfStats::count(PerfStats::CNT_SNAP_CALLS);
	// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 B 8.1): a unit the 20-unit search serves snaps on Red Alert 3's cells
	// (CSE_RA3_GOAL_GRID20_OLD=1: on our cells below, as before)
	// (e6_r30) with the bridges' layers (r30 A B6 9: the requests on and over the bridges take the 20-unit search) its goal snap
	// too, a unit on a bridge or a goal on one (ra3G20AdjustGoal on the goal's layer)
	// (6B0180, 6B1580, E1: one search for all) an aircraft's too (ra3Grid20On, CSE_RA3_AIR_GRID20_OLD)
	if (ra3Grid20On(obj, locomotorSet.getValidSurfaces(), m_ra3LayersBuilt)
		&& (TheTerrainLogic->getLayerForDestination(dest) == LAYER_GROUND || m_ra3LayersBuilt)
		&& !(CSE_LOGIC_ENV("CSE_RA3_GOAL_GRID20_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_GRID20_OLD")[0] == '1'))
		return ra3G20AdjustGoal(obj, locomotorSet, dest, pick);
	return oldAdjustGoalNearestRA3( obj, locomotorSet, dest, pick );
}

/// 6B3150 -> 6B0B10 (E1): a unit has one request waiting: a new one takes the old one out and goes to the end (a PATCH request, type 5, would leave
/// it: ours has none). CSE_RA3_REPATH_OLD=1: the old one keeps its place, as before. CSE_RA3_PATHQUEUE_RING_OLD=1: in a ring of 511 (SageOldCells)
Bool RA3Pathfinder::queueForPath( ObjectID id )
{
	PerfStats::count( PerfStats::CNT_PATH_QUEUED );	// (-perfReport: reads only)
	const std::vector<ObjectID>::iterator waiting = std::find( m_ra3Requests.begin(), m_ra3Requests.end(), id );
	if (waiting != m_ra3Requests.end())
	{
		PerfStats::count( PerfStats::CNT_QUEUE_DUP );
		if (!ra3RepathNew())
			return TRUE;
		m_ra3Requests.erase( waiting );
	}
	m_ra3Requests.push_back( id );
	return TRUE;
}

Bool RA3Pathfinder::ra3HasWaiting( ObjectID id ) const
{
	return std::find( m_ra3Requests.begin(), m_ra3Requests.end(), id ) != m_ra3Requests.end();
}

/// the request a unit has waiting goes
void RA3Pathfinder::ra3TakeRequest( ObjectID id )
{
	const std::vector<ObjectID>::iterator waiting = std::find( m_ra3Requests.begin(), m_ra3Requests.end(), id );
	if (waiting != m_ra3Requests.end())
		m_ra3Requests.erase( waiting );
}

ObjectID RA3Pathfinder::ra3NextRequest()
{
	const ObjectID next = m_ra3Requests.front();
	m_ra3Requests.erase( m_ra3Requests.begin() );
	return next;
}

void RA3Pathfinder::ra3RequestsFirst( const std::vector<ObjectID> &ids, size_t from )
{
	m_ra3Requests.insert( m_ra3Requests.begin(), ids.begin() + from, ids.end() );
}

/// (786940 -> 7866A0 -> 70D310, E1) served at once, outside the batches: the request it has waiting goes, then its search as the queue has it run,
/// with a partial flag of its own
Bool RA3Pathfinder::ra3ServeNow( ObjectID id )
{
	Object *obj = TheGameLogic->findObjectByID( id );
	AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
	if (ai == nullptr)
		return FALSE;
	ra3TakeRequest( id );
	const Bool lastPartial = m_ra3LastPartial;
	m_ra3LastPartial = FALSE;
	ai->doPathfind( this );
	m_ra3LastPartial = lastPartial;
	return TRUE;
}


// ---------------------------------------------------------------------------------------------------------------------
// CustomSageEngine (P0-5 path cap, rules 4 only; IDA round 23 23.1 (pq23, E1 / E2), the user's OK of 2026-11-06; replaces the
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
// RA3Pathfinder's searches do that on Red Alert 3's own cells: 500 a search (CB11BC), 2000 a frame (m_ra3FrameCount and ra3PathCellsPerFrame
// both count a cell as four, so they compare alike). What follows is SageOldCells' (cells of 10: Command & Conquer 3, and CSE_RA3_PATHGRID_OLD
// and its like): the numbers x 4, a cell counted where 68A870 counts it; internalFindPath keeps its best cell for computePath, findClosestPath
// and findAttackPath give their closest cell's path, the hierarchical search has RA3_HIER_CELL_CAP and 34 cells.
// Red Alert 3's rule set with the new physics (rules 4) only; CSE_RA3_PATHCAP_OLD=1: as before. Rules 2 / 3 and Generals
// as before (m_ra3FrameCount is counted in every game, read only under rules 4).
// ---------------------------------------------------------------------------------------------------------------------
/// PathfindSettings' MaxPathfindCellsPerFrame (2000 of the original's cells) in our cells
static Int ra3PathCellsPerFrame()
{
	return SagePathfindSettings::get().m_maxPathfindCellsPerFrame * SagePathfindSettings::CELLS_PER_CELL;
}
/// (aiwalls step 3, round 24 C 24.4.3 (2), hp24 E1: 6A6770) the original counts each opposite cell that is there, not
/// open nor closed and in range, before the zone tests (about 45 a 320 x 320 block, 500 its cap: about 11 blocks): ra3G20RouteR29.
/// The same by area on cells of 10 (SageOldCells): about 28 a 100 x 100 block, 500 x (102400 / 45) / (10000 / 28) ~ 3200

Bool RA3Pathfinder::ra3ExtendSeedOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_EXTEND_SEED_OLD");
	return v != nullptr && v[0] == '1';
}

Bool RA3Pathfinder::ra3E1R4( const Object *obj )
{
	return ra3E1On( obj ) && ra3PathCapOn();
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (push E, IDA round 26 A sections 2-6 / 8, E1: pin26.c): Red Alert 3's own classification of its 20-unit cells
// (ra3Cell: a block of 2 x 2 of ours). Made with the map (ra3BuildCells: 6A8B60 = 6891F0 each cell, 6895E0, 689A00) and
// kept by the structures (ra3ClassifyObject: 6A8EB0's gates, stamp and three passes); read under rules 4 only (ra3E1R4:
// the NORMAL search's g, the optimizer's line test, the box count, the MOVE AWAY FROM search), so it changes nothing in
// rules 2 / 3 or Generals. The depths are AIData's (CE8908 +96 / +100: WadeWaterDepth, DeepWaterDepth), the road 0x200000 and 0x40000 the
// map's planes (6891F0: vt+104, vt+96), a bridge's cells its layer's (694DE0). Switches (=1, read once a call): CSE_RA3_PINCH_CLASS_OLD (no reader reads it:
// by our cells), CSE_RA3_PINCH_STAMP_OLD (a structure's cells from ours), CSE_RA3_PINCH_WALLPIECE_OLD (a
// wall piece as any structure), CSE_RA3_PINCH_PASS1_OLD (the first pass as Generals': by an obstacle when fewer than 2
// clear sides or 4 clear around), CSE_RA3_PINCH_WATER_OLD (no 0x800000 band)
//-------------------------------------------------------------------------------------------------
Bool ra3PinchEnv( const char *v ) { return v != nullptr && v[0] == '1'; }
// CustomSageEngine (23) the original's way, unless its switch is 1. CC3 and Kane's Wrath (cells of 10) keep ours
Bool RA3Pathfinder::ra3Search23( const char *old ) { return ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( old ); }
Bool RA3Pathfinder::ra3OrderClaimOn()
{
	return ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ORDER_CLAIM_OLD") ) && get() != nullptr && get()->claimsOn();
}
Bool RA3Pathfinder::ra3SentTogether( const Object *a, const Object *b )
{
	if (ra3OrderClaimOn())
	{
		const Int order = goalClaimExtra( a );
		return order != 0 && order == goalClaimExtra( b );
	}
	const AIGroup *group = const_cast<Object *>( a )->getGroup();
	return group != nullptr && const_cast<Object *>( b )->getGroup() == group;
}
void RA3Pathfinder::updateGoalOfOrder( Object *obj, const Coord3D *pos, PathfindLayerEnum layer )
{
	const Int order = goalClaimExtra( obj );
	updateGoal( obj, pos, layer );
	if (ra3OrderClaimOn())
		setGoalExtra( obj, order );
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[order] f%u %u: goal claimed %.1f %.1f, of order %d\n", TheGameLogic->getFrame(), (unsigned)obj->getID(), pos->x, pos->y,
			goalClaimExtra( obj ) );
}
Bool RA3Pathfinder::ra3PatchSearchOn() { return ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATCH_SEARCH_OLD") ); }
Bool RA3Pathfinder::ra3AttackSearchOn() { return ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_SEARCH_OLD") ); }
/// A KindOf by its name in the game's own table
struct RA3Kind23
{
	Int bit;
	explicit RA3Kind23( const char *name ) : bit( RA3GameObjectTemplate::kindOfBit( name ) ) { }
	Bool of( const Object *o ) const { return RA3GameObjectTemplate::of( o->getTemplate() ).hasKindOfBit( bit ); }
};
/// (699FC0, E1) a CRUSH_CRUSHABLE_BUILDINGS unit's way goes through a CRUSHABLE_BUILDING that is not a friend's: its owner, or INVALID_ID.
/// CSE_RA3_CRUSH_BUILDING_PATH_OLD=1: round it, as before
static ObjectID ra3BuildingToCrush( const Object *obj, const RA3Pathfinder::RA3Cell &c )
{
	if (c.owner == INVALID_ID || !RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_CRUSH_BUILDING_PATH_OLD") ))
		return INVALID_ID;
	static const RA3Kind23 crusher( "CRUSH_CRUSHABLE_BUILDINGS" );
	if (!crusher.of( obj ))
		return INVALID_ID;
	const Object *building = TheGameLogic->findObjectByID( c.owner );
	return building != nullptr && RA3GameObjectTemplate::of( building->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_BUILDING )
		&& obj->getRelationship( building ) != ALLIES ? c.owner : INVALID_ID;
}

/// (6AAAA3, 693E10, E2) a step stays on the layer it is on: a cell of another one is none. (68A870's doors after that are never come to.) From one
/// layer to the other only in the door's own cell (6AA850)
const RA3Pathfinder::RA3Cell *RA3Pathfinder::ra3StepTo( Int L, Int x, Int y ) const
{
	const RA3Cell *to = ra3In( x, y ) ? ra3CellL( L, x, y ) : nullptr;
	return to != nullptr && (Int)to->layer == L ? to : nullptr;
}

static Bool ra3PinchClassOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PINCH_CLASS_OLD") ); }
Bool ra3PinchStampOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PINCH_STAMP_OLD") ); }
static Bool ra3PinchWallPieceOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PINCH_WALLPIECE_OLD") ); }
static Bool ra3CliffPlaneOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CLIFFPLANE_OLD") ); }
static Bool ra3PinchPass1Old() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PINCH_PASS1_OLD") ); }
Bool ra3PinchWaterOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PINCH_WATER_OLD") ); }
Bool RA3Pathfinder::ra3NodeBoxOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_E1_NODEBOX_OLD") ); }
Bool RA3Pathfinder::ra3MoveAwaySearchOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_MOVEAWAY_SEARCH_OLD") ); }

static const Real RA3_CELL_UNITS = 20.0f;	// Red Alert 3's pathfinding cell

UnsignedInt RA3Pathfinder::ra3CellFlagsOf( Int i, Int j ) const
{
	const RA3Cell *c = ra3Cell( i >> 1, j >> 1 );
	return c != nullptr ? c->flags : (UnsignedInt)RA3_CELL_PINCHED;
}

Bool RA3Pathfinder::ra3PinchClassOn() const
{
	return !m_ra3Cells.empty() && !ra3PinchClassOld();
}

Bool RA3Pathfinder::ra3PathGridWanted()
{
	return ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PATHGRID_OLD") );
}

void RA3Pathfinder::ra3BuildCells()
{
	m_ra3Cells.clear();
	m_ra3X0 = m_ra3Y0 = 0;
	m_ra3X1 = m_ra3Y1 = -1;
	if (!TheGlobalData->m_ra3Only || !oldCellsReady())
		return;
	m_ra3X0 = m_extent.lo.x >> 1;
	m_ra3Y0 = m_extent.lo.y >> 1;
	m_ra3X1 = m_extent.hi.x >> 1;
	m_ra3Y1 = m_extent.hi.y >> 1;
	// (6ADB10, E1) the last column and row are those wholly on the map: a map whose size is odd in 10-unit cells has none for its last 10.
	// CSE_RA3_GRID_RANGE_OLD=1: it has, as before
	if (ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_GRID_RANGE_OLD") ))
	{
		Region3D whole;
		TheTerrainLogic->getMaximumPathfindExtent( &whole );
		m_ra3X1 = std::min( m_ra3X1, -1 - (Int)(whole.hi.x * -0.05f) );
		m_ra3Y1 = std::min( m_ra3Y1, -1 - (Int)(whole.hi.y * -0.05f) );
	}
	const Int w = m_ra3X1 - m_ra3X0 + 1, h = m_ra3Y1 - m_ra3Y0 + 1;
	if (w <= 0 || h <= 0)
		return;
	m_ra3Cells.resize( (size_t)w * (size_t)h );
	claimsReset( ra3PathGridWanted() );
	// 6891F0, each cell: its four of ours its samples: a cliff (ours: CELL_CLIFF, before Generals' rings) makes it a cliff
	// (2); else its first corner under water by its depth (1 or 7, below); else clear (0). The road bit: the map's plane, below.
	// CustomSageEngine (e4_r28; IDA round 26 export pin26.c 2240-2345, E1) rules 4 (ra3Rules4Game): the water by its depth as 6891F0
	// has it: its 10-unit sub-blocks in order (x outer, y inner), each while the cell has no type yet, its corners in order
	// (x0 y0, x0 y1, x1 y1, x1 y0): the first under water (85A780: the water's height less the ground's) decides: deeper than
	// the record's +100 -> deep (7), than its +96 -> shallow (1), else on to the next corner; a cliff sub-block (ours:
	// CELL_CLIFF) makes it 2 whatever came before. The record (**(CE8908 + 52)) is the AIData asset: our compiled layout of
	// it has WadeWaterDepth at +96 and DeepWaterDepth at +100 (RA3AILayout.inl, E2); Red Alert 3's SkirmishAI/AIData.xml sets
	// them 0.0 / 35.0. With every water sample deep, as before, every shore had a band of cliffs (6895E0 (1)): an amphibious
	// unit could not reach the water (dogwater), the guard point by the bay was in it (test9), and our cells took the band
	// too (CLASSIFY20: the AI's land path to the enemy gone, an island opening: ai2, aiemergency; aiwalls). No AIData
	// (another game's data), or CSE_RA3_WATERDEPTH_OLD=1: every water sample deep, as before
	Real wadeDepth = 0.0f, deepDepth = -1.0f;
	m_ra3WadeWaterDepth = 0.0f;
	m_ra3DeepWaterDepth = 35.0f;
	if (ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_WATERDEPTH_OLD") ))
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
	// CustomSageEngine (e6_r30; IDA round 30 A 30.1.6 / C1, E2 6891F0's machine code; the plane's layout as 8E5330 / 5C4DB0 reads it,
	// 30.1.5) rules 4 (ra3Rules4Game): the cliff from the map's plane, sub-block by sub-block (x outer, y inner; x0 = 20X + 10i,
	// y0 = 20Y + 10j, x1 = x0 + 10, y1 = y0 + 10): its bit at the sub-block's left-bottom corner only (isCliffCell: the same
	// plane as the original's +0x58, the file's first: 5C4DB0, E1) and NOT all four corners
	// under water (85A780) -> a cliff (2), over the water's 1 / 7 whatever came before. Our 10-unit cells (classifyMapCell) take
	// the bit too, but any corner under water turns them water: a cliff sub-block on a shore was deep water to us, and 6895E0
	// (1) then made its clear neighbour a cliff (test16_9 g2: (38, 276) 7 for 2, so (39, 276) 2 for 0; e6a / e6b). The bits
	// 0x40000 (vt+96, the plane at +0x98) and 0x200000 (vt+104, the plane at +0xA8, the road): planes29, below. CSE_RA3_CLIFFPLANE_OLD=1: our
	// 10-unit cells' CELL_CLIFF as before
	const Bool cliffPlane = ra3Rules4Game() && !ra3CliffPlaneOld();
	const Bool planes29 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_MAP_PLANES_OLD") );
	for (Int Y = m_ra3Y0; Y <= m_ra3Y1; ++Y)
		for (Int X = m_ra3X0; X <= m_ra3X1; ++X)
		{
			UnsignedByte t = 0;
			Bool cliff = FALSE, water = FALSE;
			oldSample( X, Y, cliff, water );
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
			// (6891F0: vt+96, vt+104; E2) one of its four quarters' lower left corners in the map's planes. CSE_RA3_MAP_PLANES_OLD=1: not read
			if (planes29)
			{
				Int found = 0;
				for (Int k = 0; k < 4; ++k)
					found |= TheTerrainLogic->pathPlanesAt( (Real)(20 * X + 10 * (k >> 1)), (Real)(20 * Y + 10 * (k & 1)) );
				if ((found & 1) != 0)
				{
					c.flags |= RA3_CELL_HUMAN_CLOSED;
					m_humanClosed = TRUE;
				}
				if ((found & 2) != 0)
					c.flags |= RA3_CELL_ROAD;
			}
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
	// CustomSageEngine (e6_r30; r30 A B4 order, 6A8B60: 6891F0, 6895E0, then 6A54A0, then 689A00) the bridges' layers (rules 4,
	// CSE_RA3_G20_LAYERS_OLD unset): each Red Alert 3 bridge's sub-grid (its layer the bridge's, from 2: 699C60's slot) and
	// 694DE0 over it, which sets the doors on the ground (conn) and the ground under a low deck (6 / 0); the zones then made
	m_ra3LayersBuilt = ra3Rules4Game() && !ra3G20LayersOld();
	m_ra3ZoneFull = TRUE;
	if (m_ra3LayersBuilt && TheTerrainLogic != nullptr)
	{
		for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
			if (RA3Bridge::of(b) && (Int)b->getLayer() >= 2)
				ra3LayerAlloc( (Int)b->getLayer() );
		for (Int L = 2; L <= 14; ++L)
			ra3PaveLayer( L );
	}
	// 689A00: the deep water's edge (a deep cell with a side neighbour, in the range, not deep) and a band 6 cells into the
	// water (deep or shallow): 0x800000. CSE_RA3_PINCH_WATER_OLD=1: none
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
// CustomSageEngine (e6_r30; IDA round 30 A section 2 B1-B5, _p1 30.1.1 (a)-(e), 30.1.3 (4); E1 + E2, E3: the trace's Snow Plow bridge 1:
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
//   not here: its v6 (WALK_ON_TOP_OF_WALL, not WALL_UPGRADE: stamped at any height): no object of the data is WALK_ON_TOP_OF_WALL.
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3G20LayersOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_LAYERS_OLD") ); }
Bool RA3Pathfinder::ra3G20NodeLayerOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_NODE_LAYER_OLD") ); }	// (P-D PF-07 (2))

Bridge *RA3Pathfinder::ra3BridgeOfLayer( Int L ) const
{
	if (TheTerrainLogic == nullptr || L < 2)
		return nullptr;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
		if (RA3Bridge::of(b) && (Int)b->getLayer() == L)
			return b;
	return nullptr;
}

void RA3Pathfinder::ra3LayerAlloc( Int L )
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
	claimsAddLayer( L );
	if (L > m_ra3MaxL)
		m_ra3MaxL = L;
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
// c1 -> c3 (unit); rect the cell's closed square. The cell reset (layer L, type 0, no door, no zone); then (10 below: LayerZCloseEnough)
// - its lower-left corner strictly inside c0 -> c2 -> c3 -> c1 (68C350): 5 (no bridge here); its four corners on the deck
//   not over a gap (85F060: isPointOnBridge): 4 -> 0; else 1..3 -> 6, the rails (85D970: the long sides' parallels 10.2 and
//   20.4 out) -> 6, else the end sides less 20 at each end (85D6E0) -> 0 and those pushed 10 out (85DC30) -> 0 and a door
//   (conn 1; the ground cell's conn L, only set). A cell not 5 nor a door: the ground's height (no water) at its centre
//   + 10 above the deck there (strictly) -> the ground cell 6 (a gap on the bridge: 0) unless 2 / 4 / 9 / 10 or owned;
// - else (B): the end sides or pushed out: 0 and a door (the ground's conn L), else 6;
// its end cells A (the from end's middle 14 out) and B (the to end's 14 out). The zones made again.
void RA3Pathfinder::ra3PaveLayer( Int L )
{
	if (L < 2 || L > 15 || !m_ra3Layer[L].on)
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
	const Bool gaps = !RA3Bridge::of(B)->ra3Gaps().empty();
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
					if ((double)SagePathfindSettings::get().m_layerZCloseEnough + (double)hg > (double)B->getBridgeHeight( &q, nullptr )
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
	if (getenv( "CSE_RA3_LAYERLOG" ) != nullptr)	// (diagnosis only: prints)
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

// CustomSageEngine (rules 4; IDA round 22 reader C, 22.7.1 / 22.7.2 item 6, E1) the layer pick with the water (ra3PointLayer) and
// TerrainLogic::getLayerForDestination as 85F8C0 on a map with Red Alert 3 bridges; CSE_RA3_BRIDGE_LAYERPICK_OLD=1: as before
// (the user's replay player1121: a dog under bridge 1 sent to its end over the bank came up through the deck)
Bool RA3Pathfinder::ra3LayerPickOn() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_LAYERPICK_OLD") ); }

// 85F8C0 (cp27.c 1505-1579): a point's layer: at or under the ground (ground - 1 >= z) the ground's; else the bridge (its
// quadrangle, not over a gap) whose deck is nearest z (|z - deck| - 1 below the best, the ground's |z - ground| first): its
// layer (a bridge with none: the ground). Layer 17's objects: none
Int RA3Pathfinder::ra3PointLayer( const Coord3D &p ) const
{
	if (TheTerrainLogic == nullptr)
		return 1;
	Real g = TheTerrainLogic->getGroundHeight( p.x, p.y );
	// CustomSageEngine (rules 4; IDA round 22 reader C, 22.7.1, E1: 85F8C0's ground is 85B9D0 = max(height map, the map's water level))
	// the water counts: a unit swimming under a bridge, or a point on the water, is on the ground
	// (861E80: the level is the first standing water area's height, TerrainLogic::isUnderwater).
	// CSE_RA3_BRIDGE_LAYERPICK_OLD=1: the height map alone, as before
	Real waterZ = 0.0f;
	if (ra3LayerPickOn() && TheTerrainLogic->isUnderwater( p.x, p.y, &waterZ ) && waterZ > g)
		g = waterZ;
	if (g - 1.0f >= p.z)
		return 1;
	Real best = fabs( p.z - g );
	Int L = 1;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b != nullptr; b = b->getNext())
	{
		if (!RA3Bridge::of(b))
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
Real RA3Pathfinder::ra3NodeZ( Int X, Int Y, Int L ) const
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
// CustomSageEngine (e6_r30; IDA round 30 A B7.1 / _p1 30.1.1 (f), B _p1 30.2.4; r29 A 29.1.6; E1 + E2, E3: the trace's layer 2 zone 0,
// the ground's 76 and up) the zones of the 20-unit cells, rules 4 (CSE_RA3_ZONE_OLD=1: none; the route searches keep E4's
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
//   zone to its bridge's). Only the classes 0..2 (688C70 on our surfaces, CSE_RA3_SURFACES_OLD=1: ours have no
//   CRUSHABLE bits). The four tables a class has go by CanPathThroughGates (+48, joins the same), human (+49: not through 0x40000)
//   and SlopeLimitIndex (+52: no object of Red Alert 3's data has one);
// All this with CSE_RA3_ZONE_TABLES_OLD=1 (and in Command & Conquer 3); else RA3ZoneMap, whose numbers are the original's too
// - made again: the whole (the cells made, a layer paved: 694DE0 / 699C60 / 863210 / 8632E0) or the dirty blocks (a cell's
//   type or 0x400000 changed: 688ED0 from 6A8EB0 / 6A8E00), before each frame's searches (6A8AB0 -> 6A4430). A dirty block's
//   level 0 made again; level 1 joined again over the whole (the original's part-rebuild gives the same).
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3ZoneOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZONE_OLD") ); }

/// Command & Conquer 3 and Kane's Wrath (their cells are 10 wide: 6F94C2) keep what they had
Bool ra3ZoneTablesOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZONE_TABLES_OLD") );
}

// (for an object without Red Alert 3's own surfaces; else ra3ZoneClassMask)
// 688C70 on our surfaces (GROUND 1, WATER 0x82 (shallow and deep), CLIFF 4; RUBBLE out): 1 / 2 / 4 / 0x80 alone 0,
// 0x83 1, 0x82 2, others -666 (-1: 68C950 says 0 for every zone); AIR (-2: 68C950 says 1)
Int RA3Pathfinder::ra3ZoneClass( LocomotorSurfaceTypeMask s )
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
Int RA3Pathfinder::ra3ZoneClassMask( UnsignedInt s )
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

Int RA3Pathfinder::ra3ZoneRoot( Int level, Int cls, Int zone ) const
{
	if (cls == -2)
		return 1;
	if (cls < 0 || !m_ra3ZoneBuilt)
		return 0;
	if (m_ra3ZoneMap.isBuilt())
		return m_ra3ZoneMap.root( (level & 1) != 0, cls, zone, FALSE );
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
				const_cast<RA3Pathfinder *>( this )->ra3ZoneEnsureClass( k );
			}
		}
		else if (m_ra3ZLevel1Dirty)
			const_cast<RA3Pathfinder *>( this )->ra3ZoneLevel1();	// (e7_surf: made when first asked; the zones change only before the frame's searches)
	}
	const std::vector<Int> &par = m_ra3ZPar[level & 1][cls > 6 ? 0 : cls];
	if (zone < 0 || zone >= (Int)par.size())
		return zone;
	return par[(size_t)zone];
}

Int RA3Pathfinder::ra3Zone0( Int cls, Int X, Int Y, Bool human ) const
{
	const RA3Cell *g = ra3Cell( X, Y );
	return ra3ZoneRootH( 0, cls, g != nullptr ? g->zone : -1, human );
}

/// 6ADB10 (E1): how far the cells go (the last whole one of the largest area units may be sent to), the ground on them (6A8B60), then every object
/// there is, as when it is put on the map (6A8EB0); the grid is ready (+8) last, so none of them claims a place here
void RA3Pathfinder::newMap20()
{
	Region3D area;
	TheTerrainLogic->getMaximumPathfindExtent( &area );	// (vt+56)
	const auto cellOf = []( Real v ) { return REAL_TO_INT_FLOOR( v / PATHFIND_CELL_SIZE_F ); };	// (m_extent counts in 10)
	m_extent.lo.x = cellOf( area.lo.x );
	m_extent.lo.y = cellOf( area.lo.y );
	m_extent.hi.x = cellOf( area.hi.x ) - 1;
	m_extent.hi.y = cellOf( area.hi.y ) - 1;
	m_wallHeight = TheAI->getAiData()->m_wallHeight;	// (in Pathfinder's checksum)
	ra3BuildCells();
	Object *obj = TheGameLogic->getFirstObject();
	while (obj != nullptr)
	{
		classifyObjectFootprint( obj, TRUE );
		obj = obj->getNextObject();
	}
	m_isMapReady = TRUE;
}

Int RA3Pathfinder::ra3TypeAt( Int L, const Coord3D &p ) const
{
	const RA3Cell *c = p.x >= 0.0f && p.y >= 0.0f ? ra3CellL( L >= 2 && L <= 15 ? L : 1, (Int)(p.x * 0.05f), (Int)(p.y * 0.05f) ) : nullptr;
	return c != nullptr ? (Int)c->type : -1;
}

Bool RA3Pathfinder::ra3OnCliff( const Object *obj ) const { return ra3TypeAt( (Int)obj->getLayer(), *obj->getPosition() ) == 2; }

const RA3Pathfinder::RA3Cell *RA3Pathfinder::ra3NearestCell( const Coord3D &p ) const
{
	const Int X = (Int)(p.x * 0.05f), Y = (Int)(p.y * 0.05f);
	return ra3Cell( std::max( m_ra3X0, std::min( m_ra3X1, X ) ), std::max( m_ra3Y0, std::min( m_ra3Y1, Y ) ) );
}

Int RA3Pathfinder::ra3SurfacesCode( UnsignedInt surfaces, const Coord3D &from, const Coord3D &to, ObjectID ignore ) const
{
	if (m_ra3Cells.empty() || !m_ra3ZoneBuilt)
		return 6;
	if ((surfaces & 0x8Fu) == 0)
		return 2;
	const Int cls = ra3ZoneClassMask( surfaces );
	if (cls == -1)
		return 5;
	const LocomotorSurfaceTypeMask ours = ((surfaces & 1u) != 0 ? LOCOMOTORSURFACE_GROUND : 0) | ((surfaces & 0x82u) != 0 ? LOCOMOTORSURFACE_WATER : 0) |
		((surfaces & 4u) != 0 ? LOCOMOTORSURFACE_CLIFF : 0) | ((surfaces & 8u) != 0 ? LOCOMOTORSURFACE_AIR : 0);
	return ra3PointFindChainCore( from, to, ignore, nullptr, ours, surfaces, cls, FALSE );
}

Int RA3Pathfinder::ra3ObjectSurfacesCode( UnsignedInt surfaces, const Coord3D &from, const Object *target, ObjectID ignore, Bool portals ) const
{
	if (m_ra3Cells.empty() || !m_ra3ZoneBuilt)
		return 6;
	if ((surfaces & 0x8Fu) == 0)
		return 2;
	const Int cls = ra3ZoneClassMask( surfaces );
	if (cls == -1)
		return 5;
	const LocomotorSurfaceTypeMask ours = ((surfaces & 1u) != 0 ? LOCOMOTORSURFACE_GROUND : 0) | ((surfaces & 0x82u) != 0 ? LOCOMOTORSURFACE_WATER : 0) |
		((surfaces & 4u) != 0 ? LOCOMOTORSURFACE_CLIFF : 0) | ((surfaces & 8u) != 0 ? LOCOMOTORSURFACE_AIR : 0);
	return ra3ObjectFindChainCore( from, target, ignore, ours, surfaces, cls, FALSE, portals );
}

Bool RA3Pathfinder::ra3SurfacesReach( UnsignedInt surfaces, const Coord3D &from, const Coord3D &to, ObjectID ignore ) const
{
	switch (ra3SurfacesCode( surfaces, from, to, ignore ))
	{
	case 0: case 3: case 7: case 8: case 9:
		return TRUE;
	}
	return FALSE;
}

static inline Int ra3G20CellOf( Real v, Bool odd ) { return odd ? (Int)(v * 0.05f) : (Int)(v * 0.05f + 0.5f); }

/** (6B2890, 6B0F00, 6AF980, E1) the square rings of cells round the target, from the one inner away outwards as far as there are steps, then from the
	* one outer away: the first cell one gets to (0), or that fails for good, decides; 1 or 8 when none does */
Int RA3Pathfinder::ra3FireCode( const Object *unit, UnsignedInt surfaces, const Coord3D &from, const Coord3D &to, ObjectID ignore, Real inner, Real outer, Bool byKind ) const
{
	// (68EFE0, 68F1D0) on the unit's own grid, each place at its own height; for one of its kind (6B2B00) in the cells' middles
	const Bool own = !byKind && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_FIRE_CODE_OLD") ), odd = !own || (ra3FootprintN( unit ) & 1) != 0;
	const Int cx = ra3G20CellOf( to.x, odd ), cy = ra3G20CellOf( to.y, odd );
	const Real across = (Real)std::min( m_ra3X1 - m_ra3X0, m_ra3Y1 - m_ra3Y0 ) * 20.0f;
	inner = std::min( std::max( inner, 0.0f ), across );
	outer = std::min( std::max( outer, 0.0f ), across );
	Int code = 1;
	const auto decided = [&]() { return code != 1 && code != 8; };
	const auto ask = [&]( Int x, Int y )
	{
		if (decided())
			return;
		Coord3D p = {( cx + x ) * 20.0f + 10.0f, ( cy + y ) * 20.0f + 10.0f, to.z};
		if (own)
			p = ra3Spot20Point( unit, cx + x, cy + y, 1 );
		const Int answer = ra3SurfacesCode( surfaces, from, p, ignore );
		if (answer != 1 && answer != 3)
			code = answer;
	};
	const auto rings = [&]( Real distance )
	{
		const Int r = (Int)(distance * 0.05f);
		Int side = r != 0 ? 2 * r + 1 : 1, steps = (Int)(distance * 0.05f * 4.0f + 2.0f) + (r != 0 ? ( r - 1 ) * ( r - 1 ) : 0), x = -r, y = -r;
		while (steps > 0)
		{
			steps -= 2 + 4 * side;
			for (Int n = 0; n < side; ++n)
				ask( ++x, y );
			for (Int n = 0; n < side; ++n)
				ask( x, ++y );
			for (Int n = 0; n <= side; ++n)
				ask( --x, y );
			for (Int n = 0; n <= side; ++n)
				ask( x, --y );
			if (decided())
				return;
			side += 2;
		}
	};
	rings( inner );
	if (!decided() && inner != outer)
		rings( outer );
	return code;
}

Bool RA3Pathfinder::ra3ZoneBlockPortal( Int bx, Int by ) const
{
	if (m_ra3ZoneMap.isBuilt())
		return m_ra3ZoneMap.hasDoors( bx, by );
	if (!m_ra3ZoneBuilt || bx < 0 || by < 0 || bx >= m_ra3ZBX || by >= m_ra3ZBY)
		return FALSE;
	return !m_ra3ZBlocks[(size_t)(by * m_ra3ZBX + bx)].portals.empty();
}

/// The block of 16 x 16 a changed cell is in is made anew at the zones' next update (6A4430: the block's +52, the map's +85220, E1)
void RA3Pathfinder::ra3ZoneMarkCell( Int X, Int Y )
{
	if (m_ra3ZoneMap.isBuilt())
	{
		m_ra3ZoneMap.markCell( X, Y );
		m_ra3ZoneSome = TRUE;
		return;
	}
	if (!m_ra3ZoneBuilt || m_ra3ZBlocks.empty() || X < 0 || Y < 0 || X / 16 >= m_ra3ZBX || Y / 16 >= m_ra3ZBY)
	{
		m_ra3ZoneFull = TRUE;
		return;
	}
	m_ra3ZBlocks[(size_t)((Y / 16) * m_ra3ZBX + X / 16)].dirty = TRUE;
	m_ra3ZoneSome = TRUE;
}

static UnsignedInt ra3ZoneKeyOf( const RA3Pathfinder::RA3Cell &c )
{
	return (UnsignedInt)(c.type & 15) | ((UnsignedInt)(c.layer & 63) << 4) | ((UnsignedInt)(c.conn & 63) << 10)
		| ((c.flags & 0x40000) != 0 ? 0x10000u : 0u) | (((c.flags >> 19) & 3u) << 17) | ((c.flags & 0x400000) != 0 ? 0x80000u : 0u);
}

// 695C10 / 688FE0's join of two zones for the surface class k
// (P-E PF-14, the coordinator 11-18; DEFERRED 161, r33_static_zone_p2.md 6-12 / r33_static_zone.md 3.2, E2 695CAF-695D9A)
// 695C10 joins two zones of the same type with the layers agreeing for k = 0 only; for k >= 1 by "(the same layer, or the
// same type with the layers agreeing) and both types in k's set". Ours joined the same type for every k. Rules 4 (the
// zones are); CSE_RA3_ZONE_JOIN_OLD=1: as before
static Bool ra3ZoneJoinOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZONE_JOIN_OLD") ); }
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
// k's set. A zone's dword is its cells' (ra3ZoneKeyOf). With CSE_RA3_ZONE_TABLES_OLD=1: v5 taken as 0 (a human's unit goes through
// what is closed to it); else RA3ZoneMap::linked
static Bool ra3Link689130( Int k, const RA3Pathfinder::RA3Cell *e, const RA3Pathfinder::RA3Cell *a )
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
void RA3Pathfinder::ra3ZoneLabelBlock( Int b )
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
				if (br != nullptr && !RA3Bridge::of(br)->ra3Gaps().empty())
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
void RA3Pathfinder::ra3ZoneEdges( Int b )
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
void RA3Pathfinder::ra3ZoneRebuild()
{
	const Bool on = ra3Rules4Game() && !ra3ZoneOld() && !m_ra3Cells.empty() && m_ra3X0 >= 0 && m_ra3Y0 >= 0;
	if (!on)
	{
		m_ra3ZoneFull = m_ra3ZoneSome = FALSE;
		return;
	}
	if (ra3ZoneTablesOn())
	{
		ra3ZoneMapUpdate();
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
	if (getenv( "CSE_RA3_ZONELOG" ) != nullptr)	// (diagnosis only: prints)
	{
		Int nzUsed = 0;
		for (Int z = 0; z < nz; ++z)
			nzUsed += m_ra3ZKey[(size_t)z] != 0xFFFFFFFFu;
		fprintf( stderr, "[g20zone] f%u: %s, %d blocks again, %d zones\n", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0,
			full ? "whole" : "blocks", (Int)dirty.size(), nzUsed );
	}
}

/// (6A8AB0) before each of a frame's two batches of searches; everything that changed at once, no limit a frame
void RA3Pathfinder::ra3ZoneMapUpdate()
{
	const Bool all = m_ra3ZoneFull || !m_ra3ZoneBuilt;
	if (!all && !m_ra3ZoneSome)
		return;
	RA3ZoneBuildTime buildTime( PerfStats::ZB_RA3_REBUILD );
	struct Cells : public RA3ZoneCells
	{
		explicit Cells( RA3Pathfinder &pathfinder ) : pf( pathfinder ) { }
		virtual UnsignedInt keyAt( Int X, Int Y ) const override { return ra3ZoneKeyOf( *pf.ra3CellW( X, Y ) ); }
		virtual void setZone( Int X, Int Y, Int zone ) override { pf.ra3CellW( X, Y )->zone = zone; }
		virtual void setLayerZone( Int L, Int zone ) override
		{
			std::vector<RA3Cell> &cells = pf.m_ra3Layer[L].cells;
			for (size_t i = 0; i < cells.size(); ++i)
				cells[i].zone = zone;
		}
		virtual Bool isLayerBroken( Int L ) const override
		{
			Bridge *bridge = pf.ra3BridgeOfLayer( L );
			return bridge != nullptr && !RA3Bridge::of( bridge )->ra3Gaps().empty();
		}
		RA3Pathfinder &pf;
	};
	Cells cells( *this );
	m_ra3ZoneMap.update( cells, m_ra3X0, m_ra3Y0, m_ra3X1, m_ra3Y1, all );
	m_ra3ZoneFull = m_ra3ZoneSome = FALSE;
	m_ra3ZoneBuilt = TRUE;
	if (getenv( "CSE_RA3_ZONELOG" ) != nullptr)
		fprintf( stderr, "[g20zone] f%u: %s, %d zones\n", TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0, all ? "whole" : "blocks",
			m_ra3ZoneMap.getZoneLimit() );
}

// (e7_surf) the zones' level 1 (695C10 (1, ...) along the adjacency), all the classes, when first asked after the zones were
// made again: the same tables as making it with them (nothing else changes the zones between)
void RA3Pathfinder::ra3ZoneLevel1()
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
void RA3Pathfinder::ra3ZoneLevel1Class( Int k )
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
void RA3Pathfinder::ra3ZoneHumanScan()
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
void RA3Pathfinder::ra3ZoneLevel1Human( Int k )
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
void RA3Pathfinder::ra3ZoneAux()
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
// (GZ1, the coordinator 11-15: a pure optimization; CSE_RA3_ZL1_LAZY_OLD=1: level 1 all at once when first asked, as before)
// Level 1 by part, each when a logic path first asks for it. The same tables as before: a part's only inputs are the blocks'
// adjacency, edges and doors and the zones' keys (m_ra3ZBlocks' adj / edge / portals, m_ra3ZKey), which only ra3ZoneRebuild
// writes (ra3ZoneLabelBlock, ra3ZoneEdges), at the head of the pathfind queue's processing; it marks every part dirty as it
// ends. So a part made at any moment before the next rebuild is the one made right after the rebuild: the moment does not
// matter, nor which machine asks first. A cell's change (a structure placed or gone: ra3ClassifyObject; a bridge broken or
// mended; the cells made: ra3BuildCells) only marks its block (ra3ZoneMarkCell: m_ra3ZoneSome / Full) and changes no input
// until that rebuild. Determinism: a part is made only inside the logic's update (GameLogic::isInGameLogicUpdate); asked from
// anywhere else (a client's own query) it is not made and the answer is the zone itself (no joining: "not reached"), counted
// ("summary zonebuilds ... nonlogic", must be 0)
// CustomSageEngine (rules 4, E161 12-06, the playtest's issue 1: PT6-1; the user's 12-06 leave, through the coordinator, to lift the 11-15 "the
// interface makes no table") but for the interface's reach query (RA3UiZoneScope, CommandXlat's ra3SelectionCanReach): asked outside
// the logic's update, the part is made then too, the same part as above (made at another moment), counted apart ("summary zoneui
// uibuild"). Making one draws no random value, writes only the tables and their dirty flags (neither saved nor in the CRC: xfer /
// crc have no zone) and is the same for every tier (the human tier's and the computers'); before, the zone itself answered ("not
// reached" between blocks: the forbidden cursor, the order not sent). CSE_RA3_UI_ZONEBUILD_OLD=1: as before (no scope)
static Int s_ra3UiZoneBuild = 0;
RA3Pathfinder::RA3UiZoneScope::RA3UiZoneScope( Bool on ) : m_on( on )
{
	if (m_on)
		++s_ra3UiZoneBuild;
}

RA3Pathfinder::RA3UiZoneScope::~RA3UiZoneScope()
{
	if (m_on)
		--s_ra3UiZoneBuild;
}

Bool RA3Pathfinder::ra3ZL1Lazy() { return !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZL1_LAZY_OLD") ); }

Bool RA3Pathfinder::ra3ZoneMayBuild() const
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

void RA3Pathfinder::ra3ZoneEnsureClass( Int k )
{
	RA3ZoneBuildTime buildTime(PerfStats::ZB_RA3_LEVEL1);	// (c51, reads only: one class)
	ra3ZoneLevel1Class( k );
	m_ra3ZL1Dirty[k] = FALSE;
}

void RA3Pathfinder::ra3ZoneEnsureHuman( Int k )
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

void RA3Pathfinder::ra3ZoneEnsureAux()
{
	RA3ZoneBuildTime auxTime(PerfStats::ZB_RA3_AUX);	// (c51, reads only)
	ra3ZoneAux();
	m_ra3ZAuxDirty = FALSE;
}

Int RA3Pathfinder::ra3ZoneRootH( Int level, Int cls, Int zone, Bool human ) const
{
	if (cls >= 0 && m_ra3ZoneBuilt && m_ra3ZoneMap.isBuilt())
		return m_ra3ZoneMap.root( (level & 1) != 0, cls, zone, human );
	if (!human || (level & 1) == 0 || cls < 0 || cls > 6)
		return ra3ZoneRoot( level, cls, zone );
	if (ra3ZL1Lazy())
	{
		// (GZ1) the scan, then the class's human table, when first asked (outside the logic's update: the zone itself)
		if (m_ra3ZHumanDirty || m_ra3ZL1HDirty[cls])
		{
			if (!ra3ZoneMayBuild())
				return zone;
			const_cast<RA3Pathfinder *>( this )->ra3ZoneEnsureHuman( cls );
		}
	}
	else if (m_ra3ZLevel1Dirty)
		const_cast<RA3Pathfinder *>( this )->ra3ZoneLevel1();
	if (m_ra3ZHumanSame || !m_ra3ZoneBuilt)
		return ra3ZoneRoot( level, cls, zone );
	const std::vector<Int> &par = m_ra3ZParH[cls];
	if (zone < 0 || zone >= (Int)par.size())
		return zone;
	return par[(size_t)zone];
}

// 68C8E0 (E2): no zone -> 0; GROUND: with WATER the +85160 table's root, else the +85140 table's; no GROUND: up the +85140 table's
// parents to its root (the same root: ours are flattened)
Int RA3Pathfinder::ra3ZoneTZ( Int zone, UnsignedInt mask ) const
{
	if (zone < 0)
		return 0;
	if (m_ra3ZoneMap.isBuilt())
		return m_ra3ZoneMap.terrainRoot( zone, (mask & 3) == 3 );
	if (ra3ZL1Lazy())
	{
		// (GZ1) the two extra tables when first asked (outside the logic's update: the zone itself)
		if (m_ra3ZAuxDirty)
		{
			if (!ra3ZoneMayBuild())
				return zone;
			const_cast<RA3Pathfinder *>( this )->ra3ZoneEnsureAux();
		}
	}
	else if (m_ra3ZLevel1Dirty)
		const_cast<RA3Pathfinder *>( this )->ra3ZoneLevel1();
	const std::vector<Int> &tab = ((mask & 1) != 0 && (mask & 2) != 0) ? m_ra3ZT160 : m_ra3ZT140;
	if (zone >= (Int)tab.size())
		return zone;
	return tab[(size_t)zone];
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (S1, e22_reach; IDA round 31 A _p1 B (6AF3A0, r29 hp29.c 1458-1683) / C (6AC480) / D (68B050), the coordinator 11-15)
// Point_findChain: can obj get from `from` to `to`; the codes in 6AF3A0's order:
//  6 no grid; 2 immobile (IMMOBILE / IMMOBILE_ALLOW_ROTATE) or no surface in the low byte's 0x8F; 4 no locomotor set (nor an AI) or
//  no object to ask whether its player is human; 5 a surface mask 688C70 knows no class for (AIR passes); 7 the start's cell one it
//  may not stand on (69BAB0: the cell by truncation, no clamp; 696FC0 = ra3G20GateC with the surface mask); 1 the goal's cell a
//  cliff (not for the air) or one it may not stand on; 0 the two cells' level-1 zones the same (68F0B0: the cells clamped to the
//  grid; when either cell is a structure's (type 4) both are TZ(L1(TZ(zone)))); 8 / 9 the goal / the start on a bridge (2..15)
//  with a broken stretch (85E240: the first bridge whose quad holds the point; 85B5C0: ra3Gaps not empty) one of whose ends'
//  ground cells is in the other end's zone; else 0 when 6AC480 finds another way between the zones through the map's portal waypoints
//  (ra3PortalsJoin), 1 when not (detail 13); no object -> 1, the portals not asked about. Every zone query at level 1, by the tier (human:
//  the controlling player a human; ra3ZoneRootH). Code 3 comes only from 6AFAE0 (to an object): not here
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3ReachZonesOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_REACH_ZONES_OLD") ); }

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (GZ2, rules 4 without Generals' zones, step 2; the coordinator 11-15) the quick reach tests the original makes with
// 6AF940 (6AF3A0 + 68B050): ra3QuickReach for an object (adjustDestination's checkForAdjust, adjustToPossibleDestination's
// checkForPossible, the crush test 75CE20), each with the ignore the original's 6AF940 callers pass, 0 (6B0180, 6B0420, 75CD30,
// the scripts' 57EDC0 ...: r31 fc31.c). A computer player's way for a kind of unit is 89BC10 (RA3AIPlayer::wayToTarget) and a dock's
// approach its bones: neither asks here.
// CSE_RA3_GZ_QUICK_OLD=1, or not rules 4: Generals' zones' quick path, as before
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3GZQuickNew() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_GZ_QUICK_OLD") ); }

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (GZ5 step 1 A, rules 4 without Generals' zones; the coordinator 11-16) RA3AIPlayer::findPath (our AI's question: a
// way for a kind of unit from its base to an enemy's buildings) on Red Alert 3's zones. GZ2 left it on Generals' zones: its
// points are nearestValid's on our 10-unit cells, and for a ship by a shore or in a yard the 20-unit cell under such a point is
// land, a cliff or a structure's, so 6AF3A0 said 1 (the goal cell not one to stand on) for ships (ai2 failed, e26e). Here each
// point first goes to the nearest 20-unit cell the kind may stand on (69BAB0's test, ignore 0), out to the same 1500 the 10-unit
// search uses; then 6AF3A0 (ra3PointFindChainCore: no object, the locomotor's surfaces as ra3PointFindChain makes its mask
// without one, its class (688C70), not human) and 68B050's reached. For CSE_RA3_AI_WAY_OLD=1 alone now: the original's question is
// 89BC10 (RA3AIPlayer::wayToTarget). CSE_RA3_AI_REACH_OLD=1, or not rules 4: Generals' zones' quick path, as before
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3AIReachNew() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_AI_REACH_OLD") ); }

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (GZ5 step 1 B, rules 4 without Generals' zones; the coordinator 11-16) the contact weapon's spot: the contact weapon's
// attack asks AIUpdateInterface::isPathAvailable (AIUpdate.cpp) and the partition's findPositionAround its quick path (its last
// rules-4 user after the dock package: a contact weapon's spot, Generals' dozers): both by 6AF940 (ra3QuickReach: the object,
// ignore 0, as GZ2's) under rules 4, as the original's (E2: 76EC2B asks 6AF940 for the spot, 8649FE for each place 866350 tries).
// CSE_RA3_GZ_QUICK2_OLD=1, or not rules 4: Generals' zones' quick path, as before
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3GZQuick2New() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_GZ_QUICK2_OLD") ); }

Bool RA3Pathfinder::ra3OpenGroundAt( const Coord3D &p ) const
{
	const RA3Cell *cell = p.x < 0.0f || p.y < 0.0f ? nullptr : ra3Cell( ra3CellOf( p.x, TRUE ), ra3CellOf( p.y, TRUE ) );
	return cell != nullptr && cell->type == 0;
}

Bool RA3Pathfinder::ra3NearestStand20( LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, const Coord3D &p, Real radius,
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

Bool RA3Pathfinder::ra3AIReach( const PathfindLocoProps &set, const Coord3D &from, const Coord3D &to ) const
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

Bool RA3Pathfinder::ra3QuickReach( const char *site, const Object *obj, const PathfindLocoProps &set, const Coord3D *a, const Coord3D *b,
	ObjectID ignore )
{
	(void)site;
	if (obj != nullptr && a != nullptr && b != nullptr && ra3GZQuickNew())
		return ra3FindChainReached( ra3PointFindChain( obj, *a, *b, &set, ignore ), obj );
	GZTag gzTag( GZT_QUICKREACH_OLD );	// (GZ5 gzreads)
	return clientSafeQuickDoesPathExist( set, a, b );
}

Bool RA3Pathfinder::ra3QuickReachInteraction( const Object *obj, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3SurfaceMask,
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
	// (6AF3A0's gate knows a human's unit, E1) not from or to a cell that is closed to the humans. CSE_RA3_UI_HUMAN_AREA_OLD=1: those too, as before
	const UnsignedInt mask = ra3SurfaceMask | (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_UI_HUMAN_AREA_OLD") ) ? ra3SurfMask( obj ) & RA3_SURF_HUMAN : 0u);
	return ra3FindChainReached( ra3PointFindChainCore( *a, *b, ignore, nullptr, surfaces, mask, cls, human, TRUE ), obj );
}

// (GZ2) the users of Generals' zones no rules-4 game reached in GZ0 (140 games: the xr4 set, the ai set's, four bridge maps,
// ai6v6): each printed once when a rules-4 game does reach it (the evidence; no assertion)
void RA3Pathfinder::gzNoted( const char *what ) const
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
Bool RA3Pathfinder::ra3AdjustReachOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ADJUST_REACH_OLD") ); }
Bool RA3Pathfinder::ra3PickPointOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PICK_POINT_OLD") ); }

Bool RA3Pathfinder::ra3FindChainReached( Int code, const Object *obj )
{
	if (code == 0 || code == 3 || code == 8 || code == 9)
		return TRUE;
	// (68B050) 7 (the start's cell not one to stand on) counts unless it is ATTACHED (ObjectStatus 102)
	static const Int attached = RA3WeaponStatuses::statusIndex( "ATTACHED" );
	return code == 7 && !(obj != nullptr && attached >= 0 && RA3WeaponStatuses::isOn( obj, attached ));
}

// 68CC50 (r29 hp29.c 1366-1410): the start's and the goal's cells ((int)(x * 0.05)) clipped to the grid's rectangle
// (Cohen-Sutherland, 51C160); a point moved is (20 X + 0.05, 20 Y + 0.05)
void RA3Pathfinder::ra3Clip68CC50( Coord3D &from, Coord3D &to ) const
{
	if (m_ra3Cells.empty())
		return;
	Int x0 = (Int)(from.x * 0.05f), y0 = (Int)(from.y * 0.05f), x1 = (Int)(to.x * 0.05f), y1 = (Int)(to.y * 0.05f);
	const Int xl = m_ra3X0, xh = m_ra3X1, yl = m_ra3Y0, yh = m_ra3Y1;
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_CLIP_STEPS_OLD") ))
	{
		// 51C160 (E1): each end by whole cells from its own cell, its y first, then its x; nothing is moved unless both ends are inside then.
		// CSE_RA3_CLIP_STEPS_OLD=1: both from the first one, as before (a cell apart)
		const Int fromX = x0, fromY = y0, toX = x1, toY = y1;
		const auto side = [&]( Int x, Int y ) -> Int { return (x < xl ? 1 : (x > xh ? 2 : 0)) | (y < yl ? 8 : (y > yh ? 4 : 0)); };
		const auto pull = [&]( Int &x, Int &y, Int was, Int otherX, Int otherY ) -> Bool
		{
			if ((was & 12) != 0)
			{
				const Int edge = (was & 8) != 0 ? yl : yh;
				if (otherY == y)
					return FALSE;
				x += (edge - y) * (otherX - x) / (otherY - y);
				y = edge;
			}
			if (x > xh || x < xl)
			{
				const Int edge = x > xh ? xh : xl;
				if (otherX == x)
					return FALSE;
				y += (edge - x) * (otherY - y) / (otherX - x);
				x = edge;
			}
			return TRUE;
		};
		const Int at0 = side( x0, y0 ), at1 = side( x1, y1 );
		if ((at0 & at1) != 0 || (at0 != 0 && !pull( x0, y0, at0, x1, y1 )) || (at1 != 0 && !pull( x1, y1, at1, x0, y0 ))
			|| side( x0, y0 ) != 0 || side( x1, y1 ) != 0)
			return;
		if (x0 != fromX || y0 != fromY)
		{
			from.x = 20.0f * x0 + 0.05f;
			from.y = 20.0f * y0 + 0.05f;
		}
		if (x1 != toX || y1 != toY)
		{
			to.x = 20.0f * x1 + 0.05f;
			to.y = 20.0f * y1 + 0.05f;
		}
		return;
	}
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

Int RA3Pathfinder::ra3PointFindChain( const Object *obj, const Coord3D &from, const Coord3D &to, const PathfindLocoProps *locoSet,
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
	LocomotorSurfaceTypeMask surfaces = 0;
	UnsignedInt mask = 0;
	Int cls = 0;
	Bool human = FALSE;
	if (const Int code = ra3ReachSurfaces( obj, locoSet, surfaces, mask, cls, human ))
		return code;
	return ra3PointFindChainCore( from, to, ignore, detail, surfaces, mask, cls, human, obj != nullptr );
}

Int RA3Pathfinder::ra3ReachSurfaces( const Object *obj, const PathfindLocoProps *locoSet, LocomotorSurfaceTypeMask &surfaces,
	UnsignedInt &mask, Int &cls, Bool &human ) const
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (locoSet == nullptr && ai == nullptr)
		return 4;
	surfaces = locoSet != nullptr ? locoSet->getValidSurfaces() : ai->getLocomotorSetValidSurfaces();
	mask = obj != nullptr ? ra3SurfMask( obj ) : 0;
	if (mask == 0)
		mask = ((surfaces & LOCOMOTORSURFACE_GROUND) ? 1u : 0u) | ((surfaces & LOCOMOTORSURFACE_WATER) ? 0x82u : 0u) |
			((surfaces & LOCOMOTORSURFACE_CLIFF) ? 4u : 0u) | ((surfaces & LOCOMOTORSURFACE_AIR) ? 8u : 0u);
	if ((mask & 0x8Fu) == 0)
		return 2;
	cls = ra3ZoneClassMask( mask );
	if (cls == -1)
		return 5;
	if (obj == nullptr)
		return 4;
	human = obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN;
	return 0;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3ObjectReachOn()
{
	return ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_OBJECT_REACH_OLD") );
}

Int RA3Pathfinder::ra3ObjectFindChain( const Object *obj, const Object *target, ObjectID ignore ) const
{
	if (m_ra3Cells.empty() || !m_ra3ZoneBuilt)
		return 6;
	static const Int immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	static const Int allowRotate = RA3WeaponStatuses::statusIndex( "IMMOBILE_ALLOW_ROTATE" );
	if ((immobile >= 0 && RA3WeaponStatuses::isOn( obj, immobile )) || (allowRotate >= 0 && RA3WeaponStatuses::isOn( obj, allowRotate )))
		return 2;
	LocomotorSurfaceTypeMask surfaces = 0;
	UnsignedInt mask = 0;
	Int cls = 0;
	Bool human = FALSE;
	if (const Int code = ra3ReachSurfaces( obj, nullptr, surfaces, mask, cls, human ))
		return code;
	return ra3ObjectFindChainCore( *obj->getPosition(), target, ignore, surfaces, mask, cls, human, TRUE );
}

/** Four lines from the target's middle out past its circle, to the corners: the first cell of each that is not the target's is one
	* to get to it from (6ACA30, 68D520: a line that finds none keeps the last one's) */
Int RA3Pathfinder::ra3ObjectFindChainCore( const Coord3D &from, const Object *target, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt mask,
	Int cls, Bool human, Bool portals ) const
{
	Coord3D to = *target->getPosition();
	const Int fromLayer = ra3LayersActive() ? ra3PointLayer( from ) : 1, toLayer = ra3LayersActive() ? ra3PointLayer( to ) : 1;
	if (ra3G20GateC( ra3CellL( fromLayer, (Int)(from.x * 0.05f), (Int)(from.y * 0.05f) ), ignore, surfaces, mask ) != 0)
		return 7;
	auto nearestCell = [&]( const Coord3D &p, Int L ) -> const RA3Cell *		// 68F0B0
	{
		return ra3CellL( L, std::max( m_ra3X0, std::min( m_ra3X1, (Int)(p.x * 0.05f) ) ), std::max( m_ra3Y0, std::min( m_ra3Y1, (Int)(p.y * 0.05f) ) ) );
	};
	const RA3Cell *start = nearestCell( from, fromLayer ), *goal = nearestCell( to, toLayer );
	if (goal->type != 4)
	{
		// its first shape's middle, not turned with it (985E80, 9860E0)
		const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( target->getGeometryInfo() );
		if (shapes != nullptr && !shapes->empty())
		{
			to.x += shapes->front().x;
			to.y += shapes->front().y;
			to.z += shapes->front().z;
			goal = nearestCell( to, toLayer );
		}
		if (goal->type != 4)
			return ra3PointFindChainCore( from, to, ignore, nullptr, surfaces, mask, cls, human, portals );
	}
	const ObjectID owner = goal->owner;
	if (start->type == 4 && start->owner == owner)
		return 3;

	auto joined = [&]( Int zone ) -> Int { return ra3ZoneRootH( 1, cls, zone, human ); };
	const Int startZone = start->type == 4 ? joined( ra3ZoneTZ( joined( start->zone ), mask ) ) : joined( start->zone );
	const Int X = (Int)(to.x * 0.05f), Y = (Int)(to.y * 0.05f);
	const Int reach = 2 - (Int)(target->getGeometryInfo().getBoundingCircleRadius() * -0.05f);
	static const Int CORNERS[4][2] = { { 1, 1 }, { -1, -1 }, { -1, 1 }, { 1, -1 } };
	Int zone = -1;
	for (Int corner = 0; corner < 4; ++corner)
	{
		for (Int i = 0; i <= reach; ++i)
		{
			const RA3Cell *cell = ra3CellL( toLayer, X + i * CORNERS[corner][0], Y + i * CORNERS[corner][1] );
			if (cell == nullptr)
				break;
			if (cell->owner != owner)
			{
				zone = cell->zone;
				break;
			}
		}
		if (zone != -1 && (joined( zone ) == startZone || (portals && ra3PortalsJoin( startZone, joined( zone ), cls, human ))))		// (6ACA30)
			return 0;
	}
	return 1;
}

//-------------------------------------------------------------------------------------------------
/** (6ADB10, 6AC480, E1; the names: C5C290, E2) Portal, WalkPortal, ClimbPortal, PreClimbPortal, FakePathfindPortal, MineshaftPortal; not Beacon (5) nor
	Spline (6). 861620's further conditions on each (+104 to +200) are never set for one of a map (861320 makes them all "anybody", E1), nor is one ever
	switched off (+72). Of Red Alert 3's maps only the third Soviet mission's has any: 9 -> 3, 11 -> 2 */
void RA3Pathfinder::ra3NotePortals()
{
	m_ra3Portals.clear();
	std::vector<const Waypoint *> those;
	for (MapObject *on = MapObject::getFirstMapObject(); on != nullptr; on = on->getNext())
	{
		if (!on->isWaypoint())
			continue;
		Bool has = FALSE;
		const Int kind = on->getProperties()->getInt( NAMEKEY("waypointType"), &has );
		if (!has || !((kind >= 1 && kind <= 4) || kind == 7 || kind == 8))
			continue;
		if (const Waypoint *waypoint = TheTerrainLogic->getWaypointByID( on->getWaypointID() ))
			those.push_back( waypoint );
	}
	for (const Waypoint *waypoint : those)
	{
		RA3Portal portal;
		portal.at = *waypoint->getLocation();
		for (Int link = 0; link < waypoint->getNumLinks(); ++link)
			for (size_t other = 0; other < those.size(); ++other)
				if (those[other] == waypoint->getLink( link ))
					portal.to.push_back( (Int)other );
		m_ra3Portals.push_back( portal );
	}
}

/** Each portal is in the zone of the cell under it, as the asker's surfaces join zones, whatever stands there by now; a link leads one way, and only to
	another portal. From the first zone on, each zone met once.
	What a yes does in 1.12: the search keeps the goal it was asked for (6B1820) and ends at its best cell (6B26E0), for it goes from cell to cell and
	knows no links (6AA960), and the path it makes has no portal in it: 69A070 gives a node a waypoint's number only by the cell's +0 (+8 there), and 0
	alone is ever written there (E2). So the unit walks as near as it gets and stops; nothing takes it across */
Bool RA3Pathfinder::ra3PortalsJoin( Int from, Int to, Int cls, Bool human ) const
{
	if (m_ra3Portals.empty() || !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PORTAL_ZONES_OLD") ))
		return FALSE;
	enum { NO_CELL = -2 };
	std::vector<Int> zoneOf;
	for (const RA3Portal &portal : m_ra3Portals)
	{
		const RA3Cell *cell = ra3CellL( ra3LayersActive() ? ra3PointLayer( portal.at ) : 1, (Int)(portal.at.x * 0.05f), (Int)(portal.at.y * 0.05f) );
		zoneOf.push_back( cell != nullptr ? ra3ZoneRootH( 1, cls, cell->zone, human ) : (Int)NO_CELL );
	}
	std::vector<Int> met( 1, from );
	for (size_t next = 0; next < met.size(); ++next)
	{
		const Int here = met[next];
		if (here == to)
			return TRUE;
		for (size_t i = 0; i < m_ra3Portals.size(); ++i)
		{
			if (zoneOf[i] != here)
				continue;
			for (const Int other : m_ra3Portals[i].to)
			{
				const Int there = zoneOf[(size_t)other];
				if (there != NO_CELL && std::find( met.begin(), met.end(), there ) == met.end())
					met.push_back( there );
			}
		}
	}
	return FALSE;
}

// (GZ2) 6AF3A0 after the object's tests: ra3PointFindChain's rest, unchanged (no object in it)
Int RA3Pathfinder::ra3PointFindChainCore( const Coord3D &from, const Coord3D &to, ObjectID ignore, Int *detail,
	LocomotorSurfaceTypeMask surfaces, UnsignedInt mask, Int cls, Bool human, Bool forObject ) const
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
			if (!RA3Bridge::of(b))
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
			if (RA3Bridge::of(b)->ra3Gaps().empty())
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
	if (forObject && ra3PortalsJoin( Z1, Z2, cls, human ))
		return 0;
	if (detail != nullptr)
		*detail = 13;
	return 1;
}

/// (6A8EB0's stamp, a cell) types 0 / 1 / 5 / 7 / 9 / 10 are taken (1 with CAN_BUILD_ON_WATER, 7 with
/// CAN_BUILD_ON_DEEP_WATER; a bridge piece takes 1 / 7 alone): a crushable obstacle's 9, a wall piece's 10, else 4; the flag
/// by an obstacle cleared, the owner the object, 0x400000 with SCALEABLE_WALL
static Bool ra3StampRulesOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_STAMP_RULES_OLD") );
}

/// CSE_RA3_STAMP_PINCH_OLD=1: whatever takes the cell, it is not narrow (RA3_CELL_PINCHED) any more
static Bool ra3BuildingKeepsPinch()
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_STAMP_PINCH_OLD") );
}

Bool RA3Pathfinder::ra3StampRA3Cell( RA3Cell &c, const Object *obj, Bool bridgePiece, Bool wallPiece )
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
	// (6A7900, E1) one that is rubble (its body's state 3) leaves rubble (type 3), and is not the cell's owner
	if (ra3StampRulesOn() && obj->getBodyModule() != nullptr && obj->getBodyModule()->getDamageState() == BODY_RUBBLE)
	{
		c.type = RA3_TYPE_RUBBLE;
		c.owner = INVALID_ID;
		c.ownerBits = 0;
		return TRUE;
	}
	c.type = RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_OBSTACLE ) ? 9 : (wallPiece ? 10 : 4);
	if (c.type != 4 || !ra3BuildingKeepsPinch())	// (6A7900, E2: only on the way of the types 9 and 10)
		c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
	c.owner = obj->getID();
	c.ownerBits = wallPiece ? 4 : 0;
	if (RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_SCALEABLE_WALL ))
		c.flags |= RA3_CELL_SCALEABLE;
	return TRUE;
}

/// 694BD0 (E1): a cell given back. Rubble (3), and a crushable obstacle or a wall piece nobody owns, go with any structure near; its own go with it.
/// TRUE: it changed
static Bool giveBackCell( RA3Pathfinder::RA3Cell &c, ObjectID id )
{
	Bool changed = FALSE;
	if (c.type == RA3Pathfinder::RA3_TYPE_RUBBLE)
	{
		c.type = 0;
		changed = TRUE;
	}
	else if ((c.type == 9 || c.type == 10) && c.owner == INVALID_ID)
	{
		c.type = 0;
		c.flags &= ~(UnsignedInt)RA3Pathfinder::RA3_CELL_PINCHED;
		changed = TRUE;
	}
	if (c.owner == INVALID_ID || c.owner != id)
		return changed;
	c.type = 0;
	c.owner = INVALID_ID;
	c.ownerBits = 0;
	return TRUE;
}

/// 688610 (E1): a cell somebody owns stays, or becomes, his (4, a wall piece's 10); else the type is taken
static void takeType( RA3Pathfinder::RA3Cell &c, Int type )
{
	if (c.owner == INVALID_ID)
		c.type = (UnsignedByte)type;
	else if (c.type != 4 && c.type != 9 && c.type != 10)
		c.type = (c.ownerBits & 4) != 0 ? 10 : 4;
}

/** 6A8EB0 (E1; its boxes' and circles' samples as below), step by step: no structure, one that can move, a small one, a PHANTOM_STRUCTURE or one more
	than 20 up (a bridge's piece 30): nothing, neither on nor off. The cells under its shapes (none more than 20 up) become its own, or are given
	back, and in either case get its SCALEABLE_WALL bit or lose the bit another left (6A8E00). Then its box and a cell more each way:
	- taken off: every cell given back and read from the terrain again (6891F0: the cliffs 6895E0 put along the deep water do not come back), and
	  its block's zones made again whatever has changed. The zones' numbers go by that, and a structure's zone is found by its number (68C8E0)
	- not for a wall's piece: a clear cell with fewer than 2 clear sides is by an obstacle, and one with fewer than 4 clear ones round it, unless
	  one owner (nobody too) has two of the others: then it goes the way of those under the shapes
	- nor these: those by an obstacle closed: a CRUSHABLE_BUILDING's own, also when that is just being taken off, as the original has it; else 688610's 5
	- the clear ones beside a structure's (4) or a crushable obstacle's (9) are by an obstacle.
	A RING (the Nanoswarm Hive's dome alone) closes only the cells from its inner radius to its outer one: inside, they are left as they are.
	(There they get 0x20000, 687C50, "in the dome": here RA3EncloseUpdate::domeAt works that out.)
	Not here: a shape that is not Active, WALK_ON_TOP_OF_WALL: no object of the data has any */
void RA3Pathfinder::ra3StructureCells( Object *obj, Bool insert )
{
	static const Int s_phantom = RA3WeaponStatuses::statusIndex( "PHANTOM_STRUCTURE" );
	if (!obj->isKindOf( KINDOF_STRUCTURE ) || obj->isMobile() || obj->getGeometryInfo().getIsSmall()
		|| (s_phantom >= 0 && RA3WeaponStatuses::isOn( obj, s_phantom )))
		return;
	const RA3GameObjectTemplate &t = RA3GameObjectTemplate::of( obj->getTemplate() );
	const Bool bridgePiece = obj->isKindOf( KINDOF_BRIDGE_SEGMENT ) || obj->isKindOf( KINDOF_BRIDGE_ENDCAP );
	if (obj->getHeightAboveTerrainOrWater() > (bridgePiece ? 30.0f : 20.0f))
		return;
	const Bool wallPiece = t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_WALL_PIECE );
	const Bool scaleable = insert && t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_SCALEABLE_WALL );
	const ObjectID id = obj->getID();

	// 6A8E00
	const auto touch = [&]( Int X, Int Y )
	{
		RA3Cell &c = *ra3CellW( X, Y );
		const UnsignedInt was = c.flags & RA3_CELL_SCALEABLE;
		const Bool changed = insert ? ra3StampRA3Cell( c, obj, bridgePiece, wallPiece ) : giveBackCell( c, id );
		if (scaleable)
			c.flags |= RA3_CELL_SCALEABLE;
		else
			c.flags &= ~(UnsignedInt)RA3_CELL_SCALEABLE;
		if (changed || (c.flags & RA3_CELL_SCALEABLE) != was)
			ra3ZoneMarkCell( X, Y );
	};

	// the cells under its shapes, each once; the map's last column and row never (sic)
	std::vector<ICoord2D> under;
	const auto addCell = [&]( Int X, Int Y )
	{
		for (const ICoord2D &one : under)
			if (one.x == X && one.y == Y)
				return;
		const ICoord2D at = { X, Y };
		under.push_back( at );
		if (X >= 0 && Y >= 0 && X < m_ra3X1 && Y < m_ra3Y1 && ra3In( X, Y ))
			touch( X, Y );
	};
	const Coord3D where = *obj->getPosition();
	const Real facing = obj->getOrientation();
	const GeometryInfo &geom = obj->getGeometryInfo();
	const std::vector<RA3GeometryShape> *shapes = RA3GeometryInfo::shapesOf( geom );
	const size_t count = shapes != nullptr ? shapes->size() : 1;
	const Bool entire = t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CLASSIFY_ENTIRE_FOOTPRINT );
	// CSE_RA3_STAMP_RING_OLD=1: a RING is a full circle, as before
	const RA3EncloseUpdate *dome = ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_STAMP_RING_OLD") ) ? nullptr : RA3EncloseUpdate::of( obj );
	const Real inner = dome != nullptr ? dome->ringInner() * 0.05f : 0.0f;
	Region2D whole;
	for (size_t k = 0; k < count; ++k)
	{
		GeometryInfo shape = geom;
		Coord3D at = where;
		if (shapes != nullptr)
			RA3GeometryInfo::placeShape( geom, k, where, facing, shape, at );
		Region2D box;
		shape.get2DBounds( at, facing, box );
		if (k == 0)
			whole = box;
		whole.lo.x = std::min( whole.lo.x, box.lo.x );
		whole.lo.y = std::min( whole.lo.y, box.lo.y );
		whole.hi.x = std::max( whole.hi.x, box.hi.x );
		whole.hi.y = std::max( whole.hi.y, box.hi.y );
		if (shapes != nullptr && (*shapes)[k].z > 20.0f)
			continue;
		const Real major = shape.getMajorRadius(), minor = shape.getMinorRadius();
		if (shape.getGeomType() == GEOMETRY_BOX)
		{
			// a sample every 2 units along both its sides; unless CLASSIFY_ENTIRE_FOOTPRINT only one near its cell's middle counts (68CEB0)
			const Real c = (Real)cos( facing ), s = (Real)sin( facing );
			const Int along = (Int)ceilf( major ), across = (Int)ceilf( minor );
			Real rowX = at.x - major * c - minor * s, rowY = minor * c + at.y - major * s;
			for (Int j = 0; j < across; ++j, rowX += 2.0f * s, rowY -= 2.0f * c)
			{
				Real x = rowX, y = rowY;
				for (Int i = 0; i < along; ++i, x += 2.0f * c, y += 2.0f * s)
				{
					const Real cellX = x * 0.05f, cellY = y * 0.05f;
					if (entire || ((Int)(cellX + 0.35f) == (Int)(cellX - 0.35f) && (Int)(cellY + 0.35f) == (Int)(cellY - 0.35f)))
						addCell( (Int)cellX, (Int)cellY );
				}
			}
			continue;
		}
		// a round one: the cells whose middle is no further from its own than its radius and 0.4 of a cell
		const Real r = major * 0.05f + 0.4f, midX = at.x * 0.05f, midY = at.y * 0.05f;
		const Int firstX = (Int)((at.x - major) * 0.05f + 0.5f) - 1, firstY = (Int)((at.y - major) * 0.05f + 0.5f) - 1;
		const Int endX = (Int)((Real)firstX + r * 2.0f + 2.0f), endY = (Int)((Real)firstY + r * 2.0f + 2.0f);
		for (Int Y = firstY; Y < endY; ++Y)
			for (Int X = firstX; X < endX; ++X)
			{
				const Real dx = (Real)X + 0.5f - midX, dy = (Real)Y + 0.5f - midY;
				const Real away = dx * dx + dy * dy;
				if (away <= r * r && (inner <= 0.0f || away > inner * inner))
					addCell( X, Y );
			}
	}

	const Int x0 = std::max( m_ra3X0, -1 - (Int)(whole.lo.x * -0.05f) ), y0 = std::max( m_ra3Y0, -1 - (Int)(whole.lo.y * -0.05f) );
	const Int x1 = std::min( m_ra3X1, (Int)ceilf( whole.hi.x * 0.05f ) + 1 ), y1 = std::min( m_ra3Y1, (Int)ceilf( whole.hi.y * 0.05f ) + 1 );
	const auto each = [&]( auto what )
	{
		for (Int Y = y0; Y <= y1; ++Y)
			for (Int X = x0; X <= x1; ++X)
				what( X, Y, *ra3CellW( X, Y ) );
	};
	if (!insert)
		each( [&]( Int X, Int Y, RA3Cell &c )
		{
			giveBackCell( c, id );
			// 6891F0
			c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
			takeType( c, c.base != 2 && (c.type == 4 || c.type == 10) ? c.type : c.base );
			ra3ZoneMarkCell( X, Y );
		} );
	if (!wallPiece)
	{
		each( [&]( Int X, Int Y, RA3Cell &c )
		{
			c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
			if (c.type != 0)
				return;
			Int clear = 0, clearSides = 0, others = 0;
			ObjectID owners[8];
			for (Int i = X - 1; i <= X + 1; ++i)
				for (Int j = Y - 1; j <= Y + 1; ++j)
				{
					const RA3Cell *n = i == X && j == Y ? nullptr : ra3Cell( i, j );
					if (n == nullptr)
						continue;
					if (n->type != 0)
						owners[others++] = n->owner;
					else
					{
						++clear;
						if (i == X || j == Y)
							++clearSides;
					}
				}
			if (clearSides >= 2)
			{
				if (clear >= 4)
					return;
				std::sort( owners, owners + others );
				if (std::adjacent_find( owners, owners + others ) != owners + others)
				{
					touch( X, Y );
					return;
				}
			}
			c.flags |= RA3_CELL_PINCHED;
		} );
		const Bool crushable = t.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_CRUSHABLE_BUILDING );
		each( [&]( Int X, Int Y, RA3Cell &c )
		{
			if (c.type != 0 || (c.flags & RA3_CELL_PINCHED) == 0)
				return;
			if (crushable)
				ra3StampRA3Cell( c, obj, bridgePiece, wallPiece );
			else
				takeType( c, 5 );
			c.flags &= ~(UnsignedInt)RA3_CELL_PINCHED;
			ra3ZoneMarkCell( X, Y );
		} );
	}
	each( [&]( Int X, Int Y, RA3Cell &c )
	{
		if (c.type != 0)
			return;
		static const Int SIDE_X[4] = { -1, 0, 0, 1 }, SIDE_Y[4] = { 0, -1, 1, 0 };
		for (Int k = 0; k < 4; ++k)
		{
			const RA3Cell *n = ra3Cell( X + SIDE_X[k], Y + SIDE_Y[k] );
			if (n != nullptr && (n->type == 4 || n->type == 9))
			{
				c.flags |= RA3_CELL_PINCHED;
				return;
			}
		}
	} );
}

void RA3Pathfinder::ra3ClassifyObject( Object *obj, Bool insert )
{
	if (m_ra3Cells.empty() || obj == nullptr)
		return;
	// CSE_RA3_STAMP_STEPS_OLD=1 (each of the switches of the old way too, and Command & Conquer 3's games): as before, below
	if (ra3StampRulesOn() && !ra3PinchStampOld() && !ra3PinchWallPieceOld() && !ra3PinchPass1Old() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_STAMP_STEPS_OLD") )
		&& !obj->isKindOf( KINDOF_PROJECTILE )
		&& !RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_DO_NOT_CLASSIFY ))
	{
		ra3StructureCells( obj, insert );
		return;
	}
	const ThingTemplate *t = obj->getTemplate();
	// 6A8EB0's gates: no projectile, nothing DO_NOT_CLASSIFY; a fence (FenceWidth, not WALK_ON_TOP_OF_WALL nor
	// DEFENSIVE_WALL) stamps its cells along it by 6A8BC0 -> 6A7900 (not done here: no template of Red Alert 3's has a FenceWidth); a structure
	// only, no higher than 20 over the ground or water (a bridge's centre piece or end cap 30)
	if (obj->isKindOf( KINDOF_PROJECTILE ) || RA3GameObjectTemplate::of(t).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_DO_NOT_CLASSIFY ))
		return;
	if (t->getFenceWidth() > 0.0f && !obj->isKindOf( KINDOF_WALK_ON_TOP_OF_WALL ) && !obj->isKindOf( KINDOF_DEFENSIVE_WALL ))
		return;
	if (!obj->isKindOf( KINDOF_STRUCTURE ))
		return;
	// (6A8EB0, E1) nor one that can move (717410), one whose geometry is small (+276), or a PHANTOM_STRUCTURE (status 91)
	const Bool stampRules = ra3StampRulesOn();
	static const Int s_phantom = RA3WeaponStatuses::statusIndex( "PHANTOM_STRUCTURE" );
	if (stampRules && (obj->isMobile() || obj->getGeometryInfo().getIsSmall() || (s_phantom >= 0 && RA3WeaponStatuses::isOn( obj, s_phantom ))))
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
	// CustomSageEngine (e6_r30; r30 B 30.2.4) ours, not what 6A8EB0 does (ra3StructureCells): a cell of the range whose type or 0x400000 changed here: its block's zones made again before the next frame's searches
	struct RA3ZoneWatch
	{
		RA3Pathfinder *pf;
		Int lx, ly, hx, hy;
		std::vector<UnsignedInt> was;
		RA3ZoneWatch( RA3Pathfinder *p, Int a, Int b, Int c, Int d ) : pf( p ), lx( a ), ly( b ), hx( c ), hy( d )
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
			// (CSE_RA3_PINCH_STAMP_OLD=1) a cell of Red Alert 3 with one of ours this structure's obstacle
			for (Int Y = ly; Y <= hy; ++Y)
				for (Int X = lx; X <= hx; ++X)
				{
					const Bool mine = oldStampedBy( id, X, Y );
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
					if (stampRules)	// (6A8E00: the bit goes with it)
						c.flags &= ~(UnsignedInt)RA3_CELL_SCALEABLE;
				}
				else if (stampRules && c.type == RA3_TYPE_RUBBLE)	// (694BD0: rubble has no owner to tell)
					owned = TRUE;
			}
		if (!owned)
			return;
		for (Int Y = ly; Y <= hy; ++Y)
			for (Int X = lx; X <= hx; ++X)
			{
				RA3Cell &c = *ra3CellW( X, Y );
				// (688610: what belongs to another stays, a crushable obstacle, 9, too)
				if (!((c.type == 4 || c.type == 10 || (stampRules && c.type == 9)) && c.owner != INVALID_ID))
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

Bool RA3Pathfinder::ra3RepathNew()
{
	if (!CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::ruleSetOf(nullptr) != CustomSageRules::RULESET_RA3)
		return false;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_REPATH_OLD");
	return !(old != nullptr && old[0] == '1');
}

Bool RA3Pathfinder::ra3PathCapOn()
{
	if (!CustomSageRules::has(CustomSageRules::FEATURE_NEW_PHYSICS) || CustomSageRules::ruleSetOf(nullptr) != CustomSageRules::RULESET_RA3)
		return false;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PATHCAP_OLD");
	return !(old != nullptr && old[0] == '1');
}

static Bool ra3PfGateOld();
/// (path cap) 6B3C90's gate for a move-away search: under the frame's budget always, over it SagePathfindSettings::get().m_maxExtraMoveAwayFromPathPathsPerFrame a frame.
/// (the four-switch package B; r32 B R32-09, E1: 6B3C90 gp27.c 5862) "count > 2000" is over it, then "++(+0x20) <= 1"
/// searches (the count goes on up when refused); CSE_RA3_PF_GATE_OLD=1 (or not rules 4): ">= 8000" over, as before
Bool RA3Pathfinder::ra3MoveAwayAllowed()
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

/// 6B3C90's gate for a way round (type 10): under the frame's budget always, over it so many more a frame
Bool RA3Pathfinder::ra3DetourAllowed()
{
	return !ra3PathCapOn() || m_ra3FrameCount <= ra3PathCellsPerFrame() ||
		++m_ra3ExtraCollision <= SagePathfindSettings::get().m_maxExtraCollisionResponsePathsPerFrame;
}

void RA3Pathfinder::ra3CountSearched( Int cells )
{
	m_ra3FrameCount += cells * RA3_BLOCK_COUNT;
}

/**
 * Process some path requests in the pathfind queue.
 */
//DECLARE_PERF_TIMER(processPathfindQueue)
// CustomSageEngine (rules 4, the four-switch package A, the coordinator 11-16; r31 trace T6 (E3): 6B45F0 runs twice a frame, 6B4160
// 3732 = 2 x 1866, the first from 6B4C00 before the AI's updates (the new requests), the second after them (all 200
// extends); static: 6B45F0's second caller 6B4F90, a slot of the table C18E34, as 6B4C00 6A8AB0 then 6B45F0, and 6B45F0
// clears its counts (+24 / +28 / +32) first, so each batch has its own 2000 (6B3C90's gate, between requests: r29 A p1
// 61, p2 97, E1). Ours: the first batch after the commands, before the objects' updates (GameLogic::update), the second
// processPathfindQueue from AI::update as before; each the whole routine (the queue, the extends put aside, ring 1, ring 2),
// its counts cleared, its budget ra3PathCellsPerFrame (2000 of Red Alert 3's cells). The second
// is TheAI's update (6B4F90: vtable C18E20 +20; 4F8914-4F891F, segment 5): after the updates of the phases 0 to 2, the
// terrain and the players, before phase 3's, which nothing of ours is in.
// Where ours are queued (the B3 package, E6's prints e6q1, 11-16; this corrects A's note that ours were queued in the
// objects' updates, the first batch serving only the frame before's leftovers): a player's command (the interface's message,
// or a scenario's with "messages: on") in the commands (processCommandList), so served by that frame's first batch, as the
// original's (787500 -> 786940 -> 6B3150, in the frame it runs); the move states' extends and re-requests in the objects'
// updates, served by that frame's second batch, as the original's; a scenario's direct command at the frame's end
// (RA3Game::update), so by the next frame's first batch (tools/ra3/README.md: a scenario's frame s = the original's s + 1).
// Generals' zones made in a batch with CSE_RA3_ZONE_SAMEFRAME_ON unset: no requests in the rest of that frame (both
// batches), as before. CSE_RA3_PF_TWICE_OLD=1: once a frame (after the objects), as before. CSE_RA3_PF_BUDGET_OLD=1: the
// second batch goes on with the first's count (one budget a frame)
Bool RA3Pathfinder::ra3PfTwiceOn() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PF_TWICE_OLD") ); }
// CustomSageEngine (P-B PF-09; the coordinator 11-16 06:0x, step 2 of "rules 4 without Generals' zones"; DEFERRED 142-144 / 146;
// the pathfinding closing list (p2) PF-09) the original has no Generals' zones (its zones are its own, ra3ZoneRebuild): in a rules-4 game
// findClosestPath's users take the 20-unit search's back-off (6B1820) and partial path (AIUpdate.cpp), findPath's Generals way
// the 20-unit search for every unit it serves (any request, a bridge's too with the layers built), findAttackPath's the move
// to the goal (85 without a spot: 82B930 -> AIInternal_moveShared; RA3FsmTable.cpp, AIUpdate.cpp computeAttackPath); then no
// calculateZones / updateZonesForModify after the map's (the zones the map was loaded with stay, read by nobody: gzreads);
// a unit the 20-unit search does not serve (none of Red Alert 3's on the ground or water: no locomotor set of its has both the air
// and another surface; with the old switches) searches our cells without the zones. CSE_RA3_GENERALS_ZONES_OLD=1:
// Generals' zones as before
Bool RA3Pathfinder::ra3NoGeneralsZones() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_GENERALS_ZONES_OLD") ); }
static Bool ra3PfBudgetOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PF_BUDGET_OLD") ); }
// (the four-switch package B; r32 B R32-09) the gate's comparators: 6B4160 "> 2000" between requests, ring 2 under ">= 2000";
// CSE_RA3_PF_GATE_OLD=1 (or CSE_RA3_PF_BUDGET_OLD=1): A's (the queue while under the budget, ring 2 not under it)
static Bool ra3PfGateOld() { return ra3PfBudgetOld() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PF_GATE_OLD") ); }

void RA3Pathfinder::ra3PathfindFirstBatch()
{
	m_ra3Batch = 1;
	processPathfindQueue();
	m_ra3Batch = 0;
}

void RA3Pathfinder::processPathfindQueue()
{
	//USE_PERF_TIMER(processPathfindQueue)
	// (four-switch package A) the second batch of a frame whose first ran (ra3PathfindFirstBatch)
	const Bool ra3Second = m_ra3Batch == 0 && ra3PfTwiceOn();
	// CustomSageEngine (P0-5 path cap): a new frame's count (6B45F0: +24 / +28 / +32 = 0); (A) each batch's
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
	// CustomSageEngine (e6_r30; r30 A B5, B 30.2.4: 6B4C00 -> 6A8AB0 before 6B45F0) a bridge built: all the layers paved again; then the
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

	if (oldZonesMade())
		return;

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
	// CustomSageEngine (P0-5 path cap, rules 4): Red Alert 3's budget in our cells, looked at between requests (6B4160)
	const Bool ra3Budget = ra3PathCapOn();
	// CustomSageEngine (push E change 1, round 25 A 25.1.5 (4), E1: 6B45F0 / 6B4160, ring 1 after the requests): the extends are put
	// aside and run after the frame's other requests, while the count is under the budget; CSE_RA3_EXTEND_SEED_OLD=1: in
	// the queue's order, as before (and with CSE_RA3_PUSH_E1_OLD=1, and in a game not of rules 4: ra3Rules4Game, e4_r28,
	// so r4g2, rules 2 with the physics forced, keeps its order)
	const Bool ra3ExtendsLast = ra3Budget && !ra3ExtendSeedOld() && !ra3PushE1Old() && ra3Rules4Game();
	std::vector<ObjectID> ra3Extends;
	// (the four-switch package B; r32 B R32-09, E1: 6B4160 gp27.c 6535) each request run, its cells added, then "> 2000" stops:
	// the next runs while the count is not over the budget (ring 1 / ring 2 stop at ">= 2000"); CSE_RA3_PF_GATE_OLD=1 (or
	// CSE_RA3_PF_BUDGET_OLD=1, or not rules 4): while under it, as before
	const Bool ra3OverStops = ra3Budget && ra3Rules4Game() && !ra3PfGateOld();
	while ((ra3Budget ? (ra3OverStops ? m_ra3FrameCount <= ra3PathCellsPerFrame() : m_ra3FrameCount < ra3PathCellsPerFrame())
		: m_cumulativeCellsAllocated < PATHFIND_CELLS_PER_FRAME) && !ra3NoRequests()) {
		Object *obj = TheGameLogic->findObjectByID(ra3NextRequest());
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
				m_ra3LastPartial = false;	// (CustomSageEngine P0-5 path cap) only this request's searches tell computePath
				ai->doPathfind(this);
				pathsFound++;
				// (C2 diagnosis) CSE_PATH_SLOWLOG=<cells>: who asked for a grid path that took that many cells or more
				static const Int s_slowCells = getenv("CSE_PATH_SLOWLOG") ? atoi(getenv("CSE_PATH_SLOWLOG")) : 0;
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
		ra3RequestDone();
	}
	// (push E change 1) the extends put aside: run if every other request has, while under the budget; the rest back to the
	// queue's head, in their order
	if (!ra3Extends.empty())
	{
		size_t k = 0;
		if (ra3NoRequests())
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
		ra3RequestsFirst( ra3Extends, k );
	}
	if (pathsFound > 0) {
		PROFILER_PLOT("PathfindCells", (double)m_cumulativeCellsAllocated);
		PROFILER_PLOT("PathfindPaths", (double)pathsFound);
	}
	// CustomSageEngine (e5_r29) ring 1: the cut route searches' extends, in this frame (ra3Ring1Run; empty but under rules 4's 20-unit
	// search with CSE_RA3_ROUTE_RESUME_OLD unset)
	ra3Ring1Run();
	// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 A 4.2): ring 2 after the queue (and ring 1, the extends, in it)
	ra3Ring2Run();
	// (e5_r29, diagnosis: prints only) CSE_RA3_PFFRAME_LOG=1: this frame's count, route count, extends, ring 1 left
	static const Bool s_pfFrameLog = getenv("CSE_RA3_PFFRAME_LOG") != nullptr && getenv("CSE_RA3_PFFRAME_LOG")[0] == '1';
	if (s_pfFrameLog && (m_ra3FrameCount > 0 || m_ra3DiagExtends > 0 || !m_ra3Ring1.empty()))
		fprintf(stderr, "[pfframe] f%u count %d hier %d requests %d extends %d ring1 %d%s\n", TheGameLogic->getFrame(), m_ra3FrameCount,
			m_ra3DiagHier, pathsFound, m_ra3DiagExtends, (int)m_ra3Ring1.size(), m_ra3Batch == 1 ? " (batch 1)" : ra3Second ? " (batch 2)" : "");
	// -perfReport: what the queue did this frame (reads only); (e12_ai) the 20-unit search's cells
	PerfStats::count(PerfStats::CNT_RA3_CELLS, m_ra3FrameCount);
	PerfStats::pathfindQueue(pathsFound, m_cumulativeCellsAllocated, ra3RequestCount());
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


static Bool ra3RouteKeepOn()
{
	return RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ROUTE_KEEP_OLD") );
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *RA3Pathfinder::findPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo)
{
	// CustomSageEngine (push E rewrite 3, e4_grid20; rules 4: ra3Grid20On): the cost mode's search (computePath's NORMAL search) on
	// Red Alert 3's 20-unit cells (ra3Grid20Search), ground to ground; an extend's seed (ra3SetSeed) is the old path it
	// searches on from there unless CSE_RA3_G20_SEED_OLD=1 (e5_r29, 6A61A0; =1: a fresh search from the unit; the four-switch
	// package B: on by default in a rules-4 game, ra3FourDefaultOld).
	// CSE_RA3_GRID20_OLD=1: as before
	// (e6_r30; r30 A B6 9) with the bridges' layers a goal on a bridge too (its layer 85F8C0's)
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): any request of a unit the 20-unit search serves (not only
	// computePath's cost mode), a bridge's too with the layers built
	const Bool ra3NoGZ = ra3NoGeneralsZones();
	if ((m_ra3AllyCostMode || ra3NoGZ) && obj != nullptr && ra3Grid20On( obj, locomotorSet.getValidSurfaces(), TRUE )
		&& (TheTerrainLogic->getLayerForDestination( rawTo ) == LAYER_GROUND || m_ra3LayersBuilt)
		&& (!ra3G20FallbackOn( obj, rawTo ) || (ra3NoGZ && m_ra3LayersBuilt)))
	{
		Bool partial = FALSE;
		// (6B4830) an extend that finds no path leaves the request as it was: its route and the search it can go on with
		const Bool keepRoute = m_ra3SeedPath != nullptr && ra3RouteKeepOn();
		std::map<ObjectID, RA3RouteSave> kept;
		if (keepRoute && m_ra3RouteSaved.count( obj->getID() ) != 0)
			kept[obj->getID()] = m_ra3RouteSaved[obj->getID()];
		const Bool keep56 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE56_KEEP_OLD") );
		const LatchRestore<ObjectID> moving56( m_ra3LineMovingId,
			keep56 && m_ra3SeedPath != nullptr && RA3Path::of( m_ra3SeedPath )->ra3LineMoving() ? obj->getID() : m_ra3LineMovingId );
		Path *g20 = ra3Grid20Search( obj, locomotorSet.getValidSurfaces(), from, rawTo, partial );
		if (keep56 && g20 != nullptr)
			RA3Path::of( g20 )->ra3SetLineMoving( ra3LineMovingFor( obj ) );
		if (g20 == nullptr && !kept.empty())
			m_ra3RouteSaved[obj->getID()] = kept[obj->getID()];
		m_ra3LastPartial = m_ra3WantPartial && ra3PathCapOn() && partial && g20 != nullptr;
		return g20;
	}
	return oldFindPath( obj, locomotorSet, from, rawTo, ra3NoGZ );
}
Int RA3Pathfinder::ra3PathfindWidthCells(const Object *obj)
{
	const Bool s_old = CSE_LOGIC_ENV("CSE_RA3_PATHDIAM_OLD") != nullptr && CSE_LOGIC_ENV("CSE_RA3_PATHDIAM_OLD")[0] == '1';
	if (s_old || obj == nullptr || !CustomSageRules::physicsPart(CustomSageRules::PHYS_SHAPES, obj))
		return 0;
	// (2026-11-06, P0-4 rules-4 health check: airfield, slaves) aircraft keep Generals' rule: 688230 is the size on the
	// ground grid (15.3.4); with it a Vindicator's landing on its pad and its take-off each came ~30 frames late and a
	// leeched drone's circling drifted out of 90. The original gives an aircraft its size like any (6882A0, RA3Pathfinder::ra3FootprintN); this
	// is asked by the cells of 10 and the navmesh alone. CSE_RA3_PATHDIAM_AIR_OLD=1: aircraft get the width too, as before
	if (obj->isKindOf(KINDOF_AIRCRAFT) && !(CSE_LOGIC_ENV("CSE_RA3_PATHDIAM_AIR_OLD") && CSE_LOGIC_ENV("CSE_RA3_PATHDIAM_AIR_OLD")[0] == '1'))
		return 0;
	float d = obj->getGeometryInfo().getBoundingCircleRadius() * 2.0f;
	if (d > 20.0f && d < 40.0f)
		d = 40.0f;
	Int cells = (Int)(d * 0.050000001f + 0.30000001f);	// cvttss2si
	if (cells == 0)
		cells = 1;
	return cells * 2;	// the original's cell is 20, ours PATHFIND_CELL_SIZE_F (10)
}

/// 6DD2C0 -> 69D5F0 (E1)
void RA3Pathfinder::removeGoal( Object *obj )
{
	giveBackGoal( obj );
}

/// 6882A0 (E1): half of its footprint's cells, and whether one is in the middle
void RA3Pathfinder::getRadiusAndCenter( const Object *obj, Int &half, Bool &odd )
{
	const Int cells = obj != nullptr ? ra3FootprintN( obj ) : 1;
	half = cells / 2;
	odd = (cells & 1) != 0;
}

Bool RA3Pathfinder::moveAllies(Object *obj, Path *path)
{
	// CustomSageEngine (rules 4, M3 item 3): Red Alert 3's scan for a unit that gives way as the original
	if (RA3AIUpdateInterface::of(obj) != nullptr && RA3AIUpdateInterface::of(obj)->ra3YieldOn())
		return moveAlliesRA3(obj, path);

	return oldMoveAllies( obj, path );
}


/**
 * CustomSageEngine (rules 4, M3 item 3; IDA round 17, 17.1.3.1, our check 5; its fresh check, E1 fsm_frame.c 216-262 (70CD00)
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
Bool RA3Pathfinder::moveAlliesRA3(Object *obj, Path *path)
{
	if (path == nullptr || path->getFirstNode() == nullptr)
		return FALSE;
	// CustomSageEngine (push E change 1, round 24 A 24.1.3, E1): the original's scan (moveAlliesRA3E1); CSE_RA3_E1_BAND_OLD=1:
	// this one (Generals' band, item 7's first per cell)
	const Bool s_e1BandOld = CSE_LOGIC_ENV("CSE_RA3_E1_BAND_OLD") && CSE_LOGIC_ENV("CSE_RA3_E1_BAND_OLD")[0] == '1';
	if (ra3E1On(obj) && !s_e1BandOld)
		return moveAlliesRA3E1(obj, path);
	return oldMoveAlliesRA3( obj, path );
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (push E change 1; IDA round 24 A, r24_results_A section 7, E1 / E2). Red Alert 3's pathfinder looks at units on
// its own 20-unit cells (two of ours each way); a unit's footprint there is n x n of them (6882A0). Below: the unit rule
// of one such cell (69BBF0), the line query (786940 -> 6A7380 / 6A7400 -> 6A01E0), whether a path's band holds a standing
// friend (ours: when the navmesh's path needs the grid's search), the optimizer (6B0A30 -> 6ADDD0(4) -> 6A9DE0 -> 6A7400)
// and the path scan (70CD00 -> 6A05F0 -> 696570 -> 694930). The NORMAL search's way with units (68A720 / 69FA40 / 687F80)
// is examineNeighboringCells' cost mode (ra3SearchStep). (Round 25 A section 8.0) under rules 3 and 4 with Red Alert 3's
// giving way (ra3E1On): the scan (moveAlliesRA3E1) and its candidate test (68BCB0: ra3YieldCandidate) only, the user's
// decision of 2026-11-05 (push D item 7 in rules 3); the rest (the line query, the NORMAL search, the optimizer, the
// extend's seeds, the count) under rules 4 only (ra3E1R4); rules 3's +31 stays ra3PathOverStandingAllies'.
// CSE_RA3_PUSH_E1_OLD=1: ours before (ra3PathOverStandingAllies with Generals' grid costs, ra3ForwardYield, item
// 7 off, Generals' band and depth 2)
//-------------------------------------------------------------------------------------------------

// the steps of a walk from a to b on Red Alert 3's cells (the larger of the two cell differences)
Int ra3CellSteps( const Coord3D &a, const Coord3D &b )
{
	Int dx = (Int)floorf( b.x / RA3_PF_CELL ) - (Int)floorf( a.x / RA3_PF_CELL );
	Int dy = (Int)floorf( b.y / RA3_PF_CELL ) - (Int)floorf( a.y / RA3_PF_CELL );
	if (dx < 0)
		dx = -dx;
	if (dy < 0)
		dy = -dy;
	return dx > dy ? dx : dy;
}

Bool RA3Pathfinder::ra3PushE1Old()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_PUSH_E1_OLD") && CSE_LOGIC_ENV("CSE_RA3_PUSH_E1_OLD")[0] == '1';
	return old;
}

Bool RA3Pathfinder::ra3E1On( const Object *obj )
{
	return RA3AIUpdateInterface::of(obj) != nullptr && !ra3PushE1Old() && RA3AIUpdateInterface::of(obj)->ra3YieldOn() && RA3Push::rules3Up( obj );
}

Int RA3Pathfinder::ra3FootprintN( const Object *obj )
{
	// 6882A0: D = 2 x the bounding radius (Object+288); 20 < D < 40: 40; n = int(D x 0.05 + 0.3), at least 1 (the template's
	// +272, PathfindDiameter, would go first: no object of Red Alert 3's data has one). A Hammer (BOX 20 x 14): 2; a Conscript: 1
	Real d = 2.0f * obj->getGeometryInfo().getBoundingCircleRadius();
	if (d > 20.0f && d < 40.0f)
		d = 40.0f;
	const Int n = (Int)(d * 0.05f + 0.3f);
	return n < 1 ? 1 : n;
}

void RA3Pathfinder::ra3Box( Int n, const Coord3D &pos, Int &x0, Int &y0 )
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
// by the cell's own chain (its info +24); with CSE_RA3_PATHGRID_OLD=1 and in Command & Conquer 3 through our cells' position units
// around it, each once, in our cells' order
static Int ra3UnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	// (the cell's info +24 itself, E1; the HORDE objects are in +28)
	const RA3Pathfinder *grid = static_cast<const RA3Pathfinder *>( pf );
	if (grid->claimsOn())
		return grid->claimsInCell( (Int)layer >= 2 ? (Int)layer : 1, rx, ry, RA3PathGrid::CLAIM_POS, out, maxOut );
	return static_cast<RA3Pathfinder *>( pf )->oldUnitsInCell( rx, ry, layer, out, maxOut );
}

// a cell of Red Alert 3 blocked for the unit's ground (696FC0, the footprint's terrain gate). (Push E, round 26 A section
// 8.4.5) on the ground with Red Alert 3's cells: by its type: a cliff (2) without CLIFF among the unit's surfaces, a
// structure's (4) or a wall piece's (10) not the ignored obstacle's, a crushable obstacle's (9) the same unless it crushes,
// impassable (5) always, water (1 / 7) without WATER, clear (0) without GROUND, off the map always (with Red Alert 3's
// surface bits by 696FC0's own table, ra3CB122C). Else (other layers, CSE_RA3_PINCH_CLASS_OLD=1 or CSE_RA3_PINCH_STAMP_OLD=1): one of
// our four in it where it cannot be
// CustomSageEngine (e7_surf; IDA r27 data_tables.tsv CB122C, r26 A 696FC0, E1 + E2) a cell type's passable-surface mask (Red Alert 3's
// surface bits: 0 GROUND 0x09, 1 shallow 0x0A, 2 cliff 0x0C, 3 rubble 0x18, 4 obstacle 0x28, 5 / 6 impassable 0x48, 7 deep
// 0x88, 8 0x08, 9 crushable 0x208, 10 crushable wall 0x408)
UnsignedInt ra3CB122C( Int t )
{
	static const UnsignedInt m[11] = { 0x9, 0xA, 0xC, 0x18, 0x28, 0x48, 0x48, 0x88, 0x8, 0x208, 0x408 };
	return t >= 0 && t <= 10 ? m[t] : 0;
}
Bool RA3Pathfinder::ra3SurfacesOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_SURFACES_OLD") ); }
UnsignedInt RA3Pathfinder::ra3SurfMask( const Object *obj ) const
{
	if (obj == nullptr || !ra3Rules4Game() || ra3SurfacesOld())
		return 0;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of( obj );
	UnsignedInt surfaces = ra3Ai != nullptr ? ra3Ai->getRA3LocomotorSet().getValidRA3Surfaces() : 0;
	// (AI+0x215, 78DB10) CSE_RA3_SCALE_WALL_OLD=1: not looked at, as before
	if (surfaces != 0 && ra3Ai->getRA3LocomotorSet().scalesWalls() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SCALE_WALL_OLD") ))
		surfaces |= RA3_SURF_SCALES;
	if (m_humanClosed && surfaces != 0 && obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
		return surfaces | RA3_SURF_HUMAN;
	return surfaces;
}

/** (68CAB0, E1: HUMAN_IMPASSABLE_AREA) the ground's cells whose middle is in the area are closed to, or opened again for, the
	* human players' units; the computers' go through. Of areas over one another the last one set counts. The zones are made
	* again (ra3ZoneKeyOf has the flag, the human tier's table leaves such zones alone) */
void RA3Pathfinder::closeToHumans( const PolygonTrigger *area, Bool closed )
{
	if (area == nullptr || m_ra3Cells.empty())
		return;
	m_humanClosed = m_humanClosed || closed;
	Coord3D middle;
	area->getCenterPoint( &middle );
	const Real radius = area->getRadius();
	const Int x0 = std::max( m_ra3X0, (Int)std::floor( (middle.x - radius) / RA3_CELL_UNITS ) ), x1 = std::min( m_ra3X1, (Int)std::floor( (middle.x + radius) / RA3_CELL_UNITS ) );
	const Int y0 = std::max( m_ra3Y0, (Int)std::floor( (middle.y - radius) / RA3_CELL_UNITS ) ), y1 = std::min( m_ra3Y1, (Int)std::floor( (middle.y + radius) / RA3_CELL_UNITS ) );
	for (Int Y = y0; Y <= y1; ++Y)
		for (Int X = x0; X <= x1; ++X)
		{
			ICoord3D at;
			at.x = X * 20 + 10;
			at.y = Y * 20 + 10;
			at.z = 0;
			RA3Cell *cell = ra3CellW( X, Y );
			if (cell == nullptr || ((cell->flags & RA3_CELL_HUMAN_CLOSED) != 0) == (closed != FALSE) || !area->pointInTrigger( at ))
				continue;
			cell->flags ^= RA3_CELL_HUMAN_CLOSED;
			ra3ZoneMarkCell( X, Y );
		}
}

// CustomSageEngine (rules 4, pt1 11-22, E14) CSE_RA3_INVALIDGOAL_SURF_OLD=1: the navmesh path to a goal the unit cannot stand on as it
// is (as before)
Bool RA3Pathfinder::ra3InvalidGoalSurfOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_INVALIDGOAL_SURF_OLD") ); }

// CustomSageEngine (rules 4, SG2 11-22, E30) the goal snap package's switches (AIPathfind.h); each read under rules 4 only
Bool RA3Pathfinder::ra3GoalSurfGateOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_GOAL_SURFGATE_OLD") ); }
Bool RA3Pathfinder::ra3PickAskedZOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_PICK_ASKEDZ_OLD") ); }
Bool RA3Pathfinder::ra3MayAdjustOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_MAYADJUST_OLD") ); }
Bool RA3Pathfinder::ra3NavMeshGoalOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_NAVMESH_GOAL_OLD") ); }
Bool RA3Pathfinder::ra3ClosestSurfOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CLOSEST_SURF_OLD") ); }
// CustomSageEngine (rules 4, bridge package 2, E45 11-24) a goal on a bridge's layer: the 20-unit search, not (C3) (AIUpdate.cpp)
Bool RA3Pathfinder::ra3DeckGoalOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_DECK_GOAL_OLD") ); }

// CustomSageEngine (rules 4, pt1 11-22, E14; CSE_RA3_INVALIDGOAL_SURF_OLD) ours, for a path of the navmesh. A game with
// Red Alert 3's cells asks the navmesh for none (ra3Grid20On is TRUE for every unit of it, computePath), so only a switch's old way comes here:
// CSE_RA3_GRID20_OLD, CSE_RA3_G20_LAYERS_OLD, CSE_RA3_G20_NET_OLD and their like. computePath's (C3) branch (a goal where Generals'
// validMovementPosition says no) takes the navmesh's path, which ends at the goal itself when the navmesh's near search
// (NavMeshSystem::findPath, extents 5 cells, by the polygons' bounds) found an end polygon: pt1 5747 a Mirage drove the
// straight line into the deep cell 292 119 (z 134, under the water), 3350 a hydrofoil onto the land (282, 70) (pt1diag3, E3:
// CSE_NAVMESH_INVALIDGOAL_OLD=1 changes both). Such a path, its last point on a 20-unit cell whose terrain the unit's
// surfaces cannot use (696FC0's CB122C, IDA r27 / r26, E1 + E2: types 0 / 1 / 2 / 3 / 5 / 6 / 7; a structure's or an
// obstacle's 4 / 8 / 9 / 10 not tested, Q36: a miner by its dock), is walked in 5-unit steps and cut before the first such
// cell past the ones its start is on (a unit already on such a cell may come off it); none left: no path. A path with a
// node off the ground's layer is not tested. The original moves such a goal first (690F20 with 696FC0: ra3G20AdjustGoal).
// (SG2 11-22, E30; CSE_RA3_CLOSEST_SURF_OLD) closest: computePath's closest-path fallback (Generals' findClosestPath
// on our cells, for a unit whose search gave none) held the same way. IDA r27 w27.c 6B26E0, E1: the original's partial path
// ends on its best expanded cell, each through 696FC0 (r37_result_A.md 2.7); t21r5 step 3 f5637: our hydrofoil's closest
// path into a type 1 cell, the original's stop at the deep water's edge (E3). The cut is ours, not the original's search
Path *RA3Pathfinder::ra3HoldPathToSurfaces( const Object *obj, Path *path, Bool closest )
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
	const char *navalG20Old = CSE_LOGIC_ENV("CSE_RA3_NAVAL_GRID20_PATH_OLD");
	const Bool scanAllSegments = TheGlobalData && TheGlobalData->m_ra3Only && ra3Rules4Game() &&
		!(navalG20Old != nullptr && navalG20Old[0] == '1');
	const Coord3D *end = path->getLastNode()->getPosition();
	if ( !scanAllSegments && !refused( end->x, end->y ) )
		return path;
	PathNode *first = path->getFirstNode();
	Path *held = Path::create();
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

// CustomSageEngine (rules 4, M1 / MR-11; IDA round 38 R38-08 (a), E1 + E2) CSE_RA3_LINE_HARVBOX_OLD=1 (and rules 2 / 3): a miner's line
// query gates its first box as every unit's, as before
Bool ra3LineHarvBoxOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LINE_HARVBOX_OLD");
	return RA3Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// CustomSageEngine (rules 4, M2; IDA round 38 R38-08 (b), 696E40 gp27.c 551-582, E1) a miner (KindOf 17 HARVESTER) leaving its factory
// (status 93 IS_LEAVING_FACTORY, set first in 802610; with CSE_RA3_EXIT_LEG1_OLD=1 by its machine in 7,
// AIFollowExitProductionPath, instead) passes an ore node's (KindOf 159 ORE_NODE) structure cells.
// 696FC0 is given the object by 69BBF0 (a box's new cells), 6A01E0 (the line's own cell) and 69FA40 (the search's next cell), 69FCF0 (the footprint) asks
// 696E40 itself: ra3G20Box, ra3G20Line, ra3GateObj, ra3G20Fit, one to one (E1); not by 69C2E0 (the parent box), 69BAB0, 69D240, 69FC20 (0).
// CSE_RA3_ORENODE_LEAVING_OLD=1 (and rules 2 / 3): as before
Bool ra3LeavingOreNodePass( const Object *obj, ObjectID owner )
{
	if (obj == nullptr || owner == INVALID_ID || !obj->isKindOf( KINDOF_HARVESTER ))
		return FALSE;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_ORENODE_LEAVING_OLD");
	if (!RA3Pathfinder::ra3Rules4Game() || (v != nullptr && v[0] == '1'))
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	// CustomSageEngine (rules 4, E265 12-16, the fifth cycle's no. 1: EXIT_LEG1; R52TA-1 / -4) 7 sets 93 now (G-17) and 84 clears it at the
	// first leg's end: by the status itself, as 696E40 reads it, not by the root's state. CSE_RA3_EXIT_LEG1_OLD=1 (and
	// CSE_RA3_LEAVING93_OLD=1): the root in 7, as before
	static const Int ra3Leaving = RA3WeaponStatuses::statusIndex( "IS_LEAVING_FACTORY" );
	if (RA3AIUpdateInterface::ra3ExitLeg1On() ? !(ra3Leaving >= 0 && RA3WeaponStatuses::isOn( obj, ra3Leaving ))
		: (ai == nullptr || ai->getCurrentStateID() != AI_FOLLOW_EXITPRODUCTION_PATH))
		return FALSE;
	const Object *node = TheGameLogic->findObjectByID( owner );
	return node != nullptr && RA3GameObjectTemplate::of(node->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_ORE_NODE );
}

/// 6F0360 (E1): whom its questions leave out: whom it gets round just now (AI+384), else what it ignores (AI+388), never both
static ObjectID ra3IgnoredNow( const Object *obj )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (ai == nullptr)
		return INVALID_ID;
	const unsigned int round = ai->getRA3PushState().queryExcept;
	return round != 0 ? (ObjectID)round : ai->getIgnoredObstacleID();
}
/// CSE_RA3_UNITRULE_STEPS_OLD=1: 69BBF0 as before: a unit in two cells of a box asked about twice, both left out (6F0360), one that cannot move finding
/// everybody near, an IMMOBILE kind giving way to a rush, 16 units of a cell
static Bool ra3UnitRuleSteps() { return RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_UNITRULE_STEPS_OLD") ); }
/// (69BBF0, 690C20, E1) whoever has a claim there counts, dead or not: a dead man has given his up (801FF0), a vehicle keeps them till it is taken off
/// the map. CSE_RA3_DEAD_CLAIMS_OLD=1: the dead passed over, as before
static Bool ra3DeadClaim() { return RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_DEAD_CLAIMS_OLD") ); }

/// (75CD30 with 2, E1) it can run over that one: one in a rush attack a frozen one; else its crusher level is the higher, the other is not inside something, and
/// it is just on a special stretch of its path (6D3AD0) or could get there (6AF940). Whose the other is, is not asked here (75CE20 asks): a neutral one too
static Bool ra3RunsOver( RA3Pathfinder *pf, const Object *obj, const Object *u )
{
	static const Int rush = RA3WeaponStatuses::statusIndex( "UNDER_RUSH_ATTACK" ), frozen = RA3WeaponStatuses::statusIndex( "UNDER_FROZEN" );
	static const Int enclosed = RA3WeaponStatuses::statusIndex( "ENCLOSED" ), garrison = RA3WeaponStatuses::statusIndex( "INSIDE_GARRISON" );
	const auto on = []( const Object *o, Int status ) -> Bool { return status >= 0 && RA3WeaponStatuses::isOn( o, status ); };
	if (on( obj, rush ) && on( u, frozen ))
		return TRUE;
	if (u->isContained() || on( u, enclosed ) || on( u, garrison ) || u->getCrushableLevel() >= obj->getCrusherLevelAgainst( u ))
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ((RA3Push::stillMoving( obj ) && RA3Push::onSpecialNode( obj ))
		|| pf->ra3QuickReach( "runs over", obj, ai->getPathfindLocoProps(), obj->getPosition(), u->getPosition() ));
}

Bool RA3Pathfinder::ra3CellUnitRule( const Object *obj, Int rx, Int ry, PathfindLayerEnum layer, UnsignedInt flags,
	Bool movingToo, RA3CellCtx &ctx, ObjectID *lastSeen )
{
	// (69BBF0's end, E1) u is that one, or in it, or holds it, or is in the same thing
	const auto isOrCarries = []( const Object *u, const Object *that ) -> Bool
	{
		if (that == nullptr)
			return FALSE;
		const Object *in = u->getContainedBy(), *holder = that->getContainedBy();
		return u == that || in == that || (holder != nullptr && (u == holder || in == holder));
	};
	const Bool steps = ra3UnitRuleSteps(), dead = ra3DeadClaim();
	ObjectID ids[64];
	const Int n = ra3UnitsInCell( this, rx, ry, layer, ids, steps ? 64 : 16 );
	if (n == 0)
		return TRUE;
	const AIUpdateInterface *ai = obj->getAI();
	const ObjectID ignoreId = steps ? ra3IgnoredNow( obj ) : ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	const ThingTemplate *mt = obj->getTemplate();
	const Int myPrio = RA3Push::pathPriority( obj );
	// moving friends (the search's movingToo) further than 2 x CDBC58 at my top speed are not looked at (distance^2 /
	// speed^2 > 4 x CDBC58^2); CDBC58 = 15, the logic frames a second (round 25 A 25.2.2): 2 x my top speed a second.
	// Standing ones count at any distance (S2: c5 167 from the Hammer)
	Real reach = -1.0f;
	if (ai != nullptr && ai->hasCurLocomotor())
		reach = 2.0f * ai->getCurLocomotorMaxSpeedForCondition( BODY_PRISTINE ) * (Real)LOGICFRAMES_PER_SECOND;
	// (69BBF0: 777A40) as fast as it is now: damaged, and behind another no faster than that. CSE_RA3_UNITRULE_SPEED_OLD=1: at its best, as before
	if (reach >= 0.0f && RA3AIUpdateInterface::fromAI(ai)->getRA3CurLocomotor() != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_UNITRULE_SPEED_OLD") ))
		reach = 2.0f * RA3Push::speedNow( obj ) * (Real)LOGICFRAMES_PER_SECOND;
	// CSE_RA3_UNITRULE_GOAL_OLD=1: whom it goes to and whom it fights both, not its group's target; a friend it goes to too, as before
	const Bool oneTarget = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_UNITRULE_GOAL_OLD") );
	static const Int s_rush = RA3WeaponStatuses::statusIndex( "UNDER_RUSH_ATTACK" );
	static const Int s_immobile = RA3WeaponStatuses::statusIndex( "IMMOBILE" );
	const Bool rushing = s_rush >= 0 && RA3WeaponStatuses::isOn( obj, s_rush );
	// (23, CSE_RA3_G20_UNITRULE_OLD; 69BBF0, E1) everybody alike, friend or not: one not at its place is looked at when the cell (not
	// it) is within 2 s of me, and only with movingToo (ctx+17) or, no friend, with 0x10; men are nothing to PATH_THROUGH_INFANTRY; a
	// SUBMARINE and a ship are nothing to each other (the KindOf, up or down)
	const Bool rule23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_UNITRULE_OLD") );
	Bool cellNear23 = TRUE;
	if (rule23 && (reach > 0.0f || (steps && reach == 0.0f)))	// (no speed: none is near)
	{
		const Real o = (ra3FootprintN( obj ) & 1) != 0 ? 0.5f : 0.05f;	// (68F260)
		const Real dx = obj->getPosition()->x - ((Real)rx + o) * 20.0f, dy = obj->getPosition()->y - ((Real)ry + o) * 20.0f;
		cellNear23 = dx * dx + dy * dy <= reach * reach;
	}
	for (Int k = 0; k < n; ++k)
	{
		if (ids[k] == obj->getID() || ids[k] == ignoreId)
			continue;
		if (steps && lastSeen != nullptr)
		{
			if (ids[k] == *lastSeen)
				continue;
			*lastSeen = ids[k];
		}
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
		if (u == nullptr || (!dead && u->isEffectivelyDead()))
			continue;
		if (rule23)
		{
			static const RA3Kind23 submarine( "SUBMARINE" );
			if (!RA3Push::standsAtGoal( u ))
			{
				if (!cellNear23 || (!movingToo && (obj->getRelationship( u ) == ALLIES || (flags & RA3Q_ENEMY) == 0)))
					continue;
			}
			if (steps && RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER )
				&& RA3GameObjectTemplate::of(u->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_EACH_OTHER ) && obj->getRelationship( u ) == ALLIES)
				continue;
			if (RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY ) && u->isKindOf( KINDOF_INFANTRY ))
				continue;
			if (submarine.of( obj ) != submarine.of( u ))
			{
				ctx.otherDepth = TRUE;
				continue;
			}
		}
		// 0x0069BBF0: (((mt->KindOf+212 >> 17) ^ (ut->KindOf+212 >> 17)) & 1) != 0 (KindOf 177 SUBMARINE) & submerged underwater pass-through
		else if (ra3Rules4Game() &&
			!(CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMERGE_PATH_OLD")[0] == '1') &&
			!(CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD") && CSE_LOGIC_ENV("CSE_RA3_SUBMARINE_MOVE_PATH_OLD")[0] == '1'))
		{
			const Bool mySub = RA3WeaponStatuses::isOn( obj, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( obj, "SURFACED" );
			const Bool hisSub = RA3WeaponStatuses::isOn( u, "SUBMERGED" ) && !RA3WeaponStatuses::isOn( u, "SURFACED" );
			if (mySub != hisSub)
				continue;
		}
		if (obj->getRelationship( u ) != ALLIES)
		{
			if (RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES ) &&
				!(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
				!(CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD") && CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD")[0] == '1') &&
				u->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( u ) == ENEMIES)
				continue;
			// not a friend (6FB8D0 != 2: a neutral too): one I cannot crush (75CD30) is noted (+49); with 0x10 it blocks
			// unless it is my target or goal object (or holds it)
			if (!(steps ? ra3RunsOver( this, obj, u ) : obj->canCrushOrSquish( u, TEST_CRUSH_ONLY )))
			{
				ctx.enemyUncrushable = TRUE;
				if (flags & RA3Q_ENEMY)
				{
					const Object *victim = ai != nullptr ? ai->getCurrentVictim() : nullptr;
					const Object *goal = ai != nullptr ? const_cast<AIUpdateInterface *>( ai )->getGoalObject() : nullptr;
					// (6D9B20, 6FC780) whom it goes to, or, going to nobody, whom it fights; then its group's (8266D0)
					const RA3AIUpdateInterface *const mine = RA3AIUpdateInterface::fromAI( ai );
					const Bool target = oneTarget ? isOrCarries( u, goal != nullptr ? goal : victim )
						|| (mine != nullptr && mine->ra3TargetRecord() != nullptr && isOrCarries( u, mine->ra3TargetRecord()->given( TRUE ) ))
						: u == victim || u == goal || (victim != nullptr && u == victim->getContainedBy())
						|| (goal != nullptr && u == goal->getContainedBy());
					if (!target)
						return FALSE;
				}
			}
			continue;
		}
		// a friend: looked at when it stands at its goal cell (6DD350), or any with movingToo (the search: +129);
		// CustomSageEngine (rules 4, Allies playtest #3; CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD) as with non-allies above, the unit's own goal
		// transport (e.g. a parked Century Bomber while State 15 ignores the AlliedAirfield) does not block its passengers
		if (!oneTarget && ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD")[0] == '1'))
		{
			const Object *goal = ai != nullptr ? const_cast<AIUpdateInterface *>( ai )->getGoalObject() : nullptr;
			if (goal != nullptr && (u == goal || u == goal->getContainedBy()))
				continue;
		}
		const Bool standing = RA3Push::standsAtGoal( u );
		if (!standing && !movingToo)
			continue;
		if (!rule23 && !standing && reach > 0.0f)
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
		// (LARGE_RECTANGLE_PATHFIND: Templates/Squad.xml alone, no object of the data)
		if (u->getAI() == nullptr)
			return FALSE;
		// 6883B0: one still moving (755BD0) is let through, not noted; (the push package P-C, CLAIM_OBST; R34-42, t20p1_decode
		// 2-5: 114 / 114 E3) but not the unit I am getting round (AI+1136: RA3PushState::obstacle) unless it is my ignored
		// obstacle (RA3Push::stillMoving6883; CSE_RA3_CLAIM_OBST_OLD=1: let through, as before)
		if (RA3Push::stillMoving6883( obj, u ))
			continue;
		// 716850: I am in 205 UNDER_RUSH_ATTACK and it may give way
		const Bool rushPass = rushing && !(steps && u->isKindOf( KINDOF_IMMOBILE )) && !(s_immobile >= 0 && RA3WeaponStatuses::isOn( u, s_immobile )) && !u->isDisabled()
			&& !u->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) && !RA3GameObjectTemplate::of(ut).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_MOVE_FOR_NOONE );
		const Int hisPrio = RA3Push::pathPriority( u );
		if (!ra3SentTogether( obj, u ))	// another group (6DD310): a5[11], and +48 when its priority is not below mine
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

Bool RA3Pathfinder::ra3LineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags,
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
	// (786940, 740A10 -> 6A7380 -> 68B140 with its +8 set: a pinched cell stops nothing; 6A5DC0 -> 6A33E0 -> 6A01E0, E1) from cell to
	// cell on the cells of 20 alone. Only a miner's first box asks for no ground (68B140's last argument, +94).
	// firstCellExempt: whoever asks has said so (740A10). CSE_RA3_LINE20_OLD=1: our cells of 10 along the line first, and the boxes at even steps of it, as before
	if (!optimizer && !m_ra3Cells.empty() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE20_OLD") ))
		return ra3G20Line( obj, from, to, !firstCellExempt && !(obj->isKindOf( KINDOF_HARVESTER ) && ra3LineHarvBoxOn()), FALSE, surfaces, passedFriends,
			(Int)layer >= 2 && (Int)layer <= 15 && m_ra3LayersBuilt ? (Int)layer : 1, flags );
	return oldLineQuery( obj, from, to, flags, optimizer, passedFriends, firstCellExempt, lineMoving, layer, surfaces );
}

/** CustomSageEngine (rules 4, E257 12-14, the fourth cycle's no. 7 SQUEEZE_STEP_TEST: R51-15 = R51B-49 / -50; 740A10 740AB2-740AD9 E2, 690C20 E2
	(E274 12-18, R52-22 = R52A-38 / -39: 690E0B-690ECA), 6A7380 / 68B140's block +36 = 0, +37 = 1, +38 = 0 -> 0x3E E1 + E2) the magnetic
	singularity's "may it step there" (740A10's first half: both true -> 1; its second half's loop returns 0 on both ways out, never "yes":
	not done). 690C20 at to: the footprint (6882A0's count, ra3FootprintN, on Red Alert 3's 20-unit cells, ra3Box; our four cells each) each
	cell on the grid, not 5 / 6 (impassable), not a structure's (4: 690C20's a3 is 0, no obstacle let through), and no one else's claim on
	it, the position claim (+24's chain) nor the goal claim (+12's): not counted its own, the one it rides in on the position claim only
	(Object_resolveId1004, not on +12), a HORDE claimant when obj itself is not HORDE (+204 0x400), an infantryman to a
	PATH_THROUGH_INFANTRY one (+204 0x8000000, +192 0x400), its group's on the goal claim only (6DD310, not on +24). Then the line query
	from its place to to with 0x3E (ra3LineQuery: a standing friend, a friend of a priority not below, an enemy or a neutral it cannot
	crush and not its target, the ground, the layer; moving units not looked at). An EMPed victim stands: the pulled ones keep apart.
	Where it stands the ground is not asked, neither the box's nor the cell's own (740A10's block +40 = 0, E1). CSE_RA3_SQUEEZE_FIRST_OLD=1: it is, as before.
	The claims are the cells' own chains (RA3PathGrid); with CSE_RA3_PATHGRID_OLD=1 our 10-unit cells, one claimant each. Shares the footprint (ra3FootprintN / ra3Box) and the unit rule (ra3CellUnitRule) with the line query and
	69FCF0's readings (R51-24, R52-69: 6D9430 is in the air, not moving) */
Bool RA3Pathfinder::ra3SqueezeStepFits( const Object *obj, const Coord3D &to )
{
	const Object *rideIn = obj->getContainedBy();
	const ThingTemplate *mt = obj->getTemplate();
	const Bool horde = RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
	const Bool rauPtevOn = Sage::isUprisingData() &&
		!(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD") && CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD")[0] == '1');
	const Bool throughInfantry = RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	const Bool throughEnemyVehicles = rauPtevOn && RA3GameObjectTemplate::of(mt).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES );
	const PathfindLayerEnum layer = obj->getLayer();
	const Int n = ra3FootprintN( obj );
	Int x0, y0;
	ra3Box( n, to, x0, y0 );
	const Bool grid = claimsOn();
	if (grid)	// (690C20 on the cells' own type, position chain and goal chain)
	{
		// on the place's own layer, and on no cell that is closed to the humans. CSE_RA3_POINT_GATE_OLD=1: on the unit's, and those too, as before
		const Bool gate112 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_POINT_GATE_OLD") );
		const Bool shut = gate112 && (ra3SurfMask( obj ) & RA3_SURF_HUMAN) != 0;
		const Int gl = gate112 ? ra3PointLayer( to ) : (Int)layer >= 2 ? (Int)layer : 1;
		for (Int J = y0; J < y0 + n; ++J)
			for (Int I = x0; I < x0 + n; ++I)
			{
				const RA3Cell *cell = ra3CellL( gl, I, J );
				if (cell == nullptr || cell->type == RA3_TYPE_OBSTACLE || cell->type == RA3_TYPE_NO_BRIDGE || cell->type == RA3_TYPE_IMPASSABLE)
					return FALSE;
				if (shut && (cell->flags & RA3_CELL_HUMAN_CLOSED) != 0)
					return FALSE;
				for (Int k = 0; k < 2; ++k)
					for (const Claim *c = firstClaim( gl, I, J, k == 0 ? CLAIM_POS : CLAIM_GOAL ); c != nullptr; c = c->next)
					{
						Object *u = c->obj;
						if (u == obj || (k == 0 && u == rideIn))
							continue;
						if (!horde && RA3GameObjectTemplate::of(u->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
							continue;
						if ((throughInfantry && u->isKindOf( KINDOF_INFANTRY ))
							|| (throughEnemyVehicles && u->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( u ) == ENEMIES))
							continue;
						if (k == 1 && ra3SentTogether( obj, u ))
							continue;
						return FALSE;
					}
			}
	}
	if (!grid && !oldSqueezeStepFits( obj, layer, n, x0, y0, rideIn, horde, throughInfantry, throughEnemyVehicles ))
		return FALSE;
	if (obj->getAI() == nullptr)
		return TRUE;
	const Bool first = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SQUEEZE_FIRST_OLD") ) && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE20_OLD") );
	return ra3LineQuery( obj, *obj->getPosition(), to, RA3Q_FRIEND | RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO, FALSE, nullptr, first );
}

Bool RA3Pathfinder::ra3BandHasStandingFriends( const Object *obj, Path *path )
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
						static const UnsignedInt s_e1Log = getenv("CSE_RA3_E1_LOG") ? (UnsignedInt)atoi(getenv("CSE_RA3_E1_LOG")) : 0u;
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

/// (70CD00, E1: Object+176 0x200000, the look CHARGING) one in its charge asks nobody to make way. CSE_RA3_CHARGE_MAKEWAY_OLD=1: it does, as before
static Bool ra3ChargesOn( const Object *obj )
{
	static const Int charging = ModelConditionFlags::getSingleBitFromName( "CHARGING" );
	const Drawable *look = obj->getDrawable();
	return charging >= 0 && look != nullptr && look->getModelConditionFlags().test( (ModelConditionFlagType)charging )
		&& RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_CHARGE_MAKEWAY_OLD") );
}

Bool RA3Pathfinder::moveAlliesRA3E1( Object *obj, Path *path )
{
	static Int s_depth = 0;
	static const Int s_rush = RA3WeaponStatuses::statusIndex( "UNDER_RUSH_ATTACK" );
	static const Int s_rampage = RA3WeaponStatuses::statusIndex( "RAMPAGING" );
	static const Int s_flee = RA3WeaponStatuses::statusIndex( "FLEE_OFF_MAP" );
	// 70CD00's gate: the path flagged (+31) and I collide, or PATH_THROUGH_INFANTRY, or I am in 205; not when RAMPAGING,
	// FLEE_OFF_MAP or in a charge. (The template's +784, CrushAllies, lets a DOZER or a HARVESTER by too, 6A05F0: no such unit has it)
	const Bool pti = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	const Bool rushing = s_rush >= 0 && RA3WeaponStatuses::isOn( obj, s_rush );
	if (!((path->getBlockedByAlly() && !obj->isKindOf( KINDOF_NO_COLLIDE )) || pti || rushing))
		return FALSE;
	if ((s_rampage >= 0 && RA3WeaponStatuses::isOn( obj, s_rampage )) || (s_flee >= 0 && RA3WeaponStatuses::isOn( obj, s_flee )))
		return FALSE;
	if (ra3ChargesOn( obj ))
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
	// between them as before (696570: round 27); rules 3 as before (frozen). CSE_RA3_E1_NODEBOX_OLD=1: as before
	const Bool nodeEnds = ra3E1R4( obj ) && !ra3NodeBoxOld();
	// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 B 8.4 = A section 8.5's CSE_RA3_SCANWALK_OLD, one switch:
	// CSE_RA3_E1_SCAN_BRES_OLD=1: the walk below, as before): rules 4: from the last segment back, each from its far end's cell
	// to its near end's (cellOf: odd N truncated, even rounded) by Bresenham (696570: d = 2 short - long; d >= 0 a diagonal
	// step, d += 2 (short - long); else d += 2 short), at each cell the N x N box (i outer, j inner: 694930), in each of its
	// cells the first unit that passes 68BCB0 (ra3YieldCandidate) asked (command 48)
	if (ra3E1R4( obj ) && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_E1_SCAN_BRES_OLD") ))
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
			// (696570, E1) off the cells the segment is over. CSE_RA3_SCAN_EDGE_OLD=1: it goes on, as before
			const Bool endsOff = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SCAN_EDGE_OLD") );
			for (Int s = 0; s <= L; ++s)
			{
				if (endsOff && !ra3In( x, y ))
					break;
				for (Int i = x - n / 2; i <= x + n - n / 2 - 1; ++i)
					for (Int j = y - n / 2; j <= y + n - n / 2 - 1; ++j)
					{
						// 694930: those that stand there and those that keep a place in the air there, the first of each. It looks at the
						// ground's cells whatever the path's layer (69499E, E2: on a bridge it asks those under it, not those on it; an
						// original bug, kept)
						for (Int chain = 0; chain < (claimsOn() ? 2 : 1); ++chain)
						{
							const Int c = chain == 0 ? ra3UnitsInCell( this, i, j, claimsOn() ? LAYER_GROUND : layer, ids, 16 )
								: claimsInCell( 1, i, j, CLAIM_AIR_GOAL, ids, 16 );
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

Path *RA3Pathfinder::getMoveAwayFromPath(Object* obj, Object *otherObj,
											Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2, Bool ra3Reject)
{
	GZTag gzTag( GZT_MOVEAWAY );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_AWAY);	// -perfReport (R9.5): reads only
	if (!m_isMapReady)
		return nullptr; // Should always be ok.
	// CustomSageEngine (P0-5 path cap, rules 4; 6B3C90's gate): over the frame's budget only SagePathfindSettings::get().m_maxExtraMoveAwayFromPathPathsPerFrame a frame
	m_ra3AwayOverBudget = !ra3MoveAwayAllowed();
	if (m_ra3AwayOverBudget)
		return nullptr;
	// CustomSageEngine (push E, round 26 B 8.1) rules 4 (85's way off): the original's own search (ra3MoveAwaySearch);
	// CSE_RA3_MOVEAWAY_SEARCH_OLD=1: the search below with the original's rejections, as before. Rules 3: below (frozen)
	// (29) with the bridges' cells and the footprint's own test (RA3PathAway.cpp). CSE_RA3_AWAY_SEARCH_OLD=1: ra3MoveAwaySearch, as before
	if (ra3Reject && ra3E1R4(obj) && !ra3MoveAwaySearchOld() && otherObj != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AWAY_SEARCH_OLD") ))
		return ra3AwayPath(obj, otherObj, pathToAvoid, pathToAvoid2);
	return oldMoveAwayFromPath( obj, otherObj, pathToAvoid, otherObj2, pathToAvoid2, ra3Reject );
}


Path *RA3Pathfinder::findAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )
{
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): no hierarchical search (all blocks passable). Under rules 4
	// only Generals' attack machine asks it (85 moves to the goal, RA3FsmTable.cpp): CSE_RA3_ATTACK_OLD, the forced subsets
	GZTag gzTag( ra3NoGeneralsZones() ? GZT_ZONEFREE : GZT_FINDATTACK );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_ATTACK);	// -perfReport (R9.5): reads only
	if (!m_isMapReady)
		return nullptr; // Should always be ok.

	// (23, CSE_RA3_ATTACK_SEARCH_OLD; 786C80 -> 6B3580, E1) the original's ATTACK search on its own cells, nothing tried before it
	if (ra3AttackSearchOn() && obj != nullptr && weapon != nullptr && ra3Grid20On( obj, locomotorSet.getValidSurfaces(), TRUE ))
	{
		// (7EE790; 6DED20: the weapon's nearest range less 5)
		const WeaponTemplate *asked = m_ra3AskedWeapon != nullptr ? m_ra3AskedWeapon : weapon->getTemplate();
		const Real nearest = asked != nullptr ? asked->getMinimumAttackRange() - 5.0f : 0.0f;
		RA3AttackAsk ask;
		ask.asked = asked;
		ask.victim = victim;
		ask.pos = victimPos != nullptr ? *victimPos : *victim->getPosition();
		ask.weapon = weapon;
		ask.cap = nearest > 50.0f ? nearest * 0.02f : 1.0f;
		Bool partial = FALSE;
		m_ra3Attack = &ask;
		Path *way = ra3Grid20Search( const_cast<Object *>( obj ), locomotorSet.getValidSurfaces(), from, &ask.pos, partial );
		m_ra3Attack = nullptr;
		ra3TakeG20NoBest();
		// (6ABD90 -> 6D9200, E1: a cut route is a cut route, whatever was asked for) left for the unit to take with the path (ra3NoteAttackPath); with no
		// path, or CSE_RA3_ATTACK_EXTEND_OLD=1, nobody takes it
		if (way == nullptr || !RA3AIUpdateInterface::ra3ExtendsAttacks())
			ra3TakeHierCut( obj->getID() );
		m_ra3LastPartial = partial && way != nullptr;
		return way;
	}

	return oldFindAttackPath( obj, locomotorSet, from, victim, victimPos, weapon );
}

/** Find a short, valid path to a location that is safe from the repulsors.  */
Path *RA3Pathfinder::findSafePath( const Object *obj, const PathfindLocoProps& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius)
{
	GZTag gzTag( GZT_FINDSAFE );	// (GZ5 gzreads)
	gzNoted( "findSafePath" );	// (GZ2)
	PerfStats::PathScope perfScope(PerfStats::PP_SAFE);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("RA3Pathfinder::findSafePath()"));
	if (m_isMapReady == false) return nullptr; // Should always be ok.
	// (29) CSE_RA3_SAFE_SEARCH_OLD=1: on our 10-unit cells, as before
	if (obj != nullptr && ra3E1R4( obj ) && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SAFE_SEARCH_OLD") ))
		return ra3SafePath( obj, *from, *repulsorPos1, *repulsorPos2, repulsorRadius );
	return oldFindSafePath( obj, locomotorSet, from, repulsorPos1, repulsorPos2, repulsorRadius );
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (push E rewrite 3, "e4_grid20"; IDA round 27 A section 8 1-4, B 8.2; rules 4 only: ra3E1R4 and a unit on the
// ground): Red Alert 3's NORMAL search (6AA960 / 69FA40 / 69C2E0 / 69BBF0 / 68A9C0 / 687F80 / 693C20 / 68A960), its line
// test (6A9DE0 -> 6A7400 -> 68B140 -> 6A33E0 / 6A01E0: Bresenham, the whole box) and its optimizer in mode 0 (6ADDD0 (..,
// 4, 0)) on its own 20-unit cells (m_ra3Cells: r26 A section 8's layer). findPath in the cost mode (m_ra3AllyCostMode)
// runs it instead of internalFindPath; AIUpdate::computePath, its line query refused, runs that search (no navmesh).
// Switches (=1): CSE_RA3_GRID20_OLD (none of this: E on our 10-unit cells, as e3_head), CSE_RA3_BOXCOUNT_OLD (the box's
// terrain counted on its cells not under the parent's box only: r25 A's reading), CSE_RA3_LINEWALK_OLD (the optimizer's
// line test: E's ra3LineQuery on our cells), CSE_RA3_CLASSIFY20_OLD (classifyMap: Generals' cliff expansion, as before);
// e4_r28: CSE_RA3_CORRIDOR_OLD (693C20's corridor term on the hierarchical route: ra3G20Route), CSE_RA3_WATERDEPTH_OLD
// (6891F0's water depths from AIData: ra3BuildCells), CSE_RA3_LINE_MOVING_OLD (r28 B 8.8: ra3LineMovingFor).
// The partial path's best cell is 6AEA20's and the route 6AB380's (ra3G20RouteR29), unless a switch asks for ours. The cap's scale AI+396 = 1.0 (500 cells:
// r27 A 1 (6), E1, 7B71A0 its only writer).
//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3Grid20Old() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_GRID20_OLD") ); }
static Bool ra3BoxCountOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_BOXCOUNT_OLD") ); }
static Bool ra3LineWalkOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_LINEWALK_OLD") ); }
// (e5_r29; IDA round 29 A 29.1.1-29.1.4, E1; the coordinator's decision A of 11-13) four switches OFF BY DEFAULT, read through
// CSE_LOGIC_ENV (on by default since package B, below).
// CSE_RA3_ROUTE_RESUME_OLD: unset / 1 the route search as E4 made it (ra3G20Route: cut at 500, its lists kept by unit and
// resumed from the first start by a seeded extend, asked for through the queue; no ring 1); =0 the original's
// (ra3G20RouteR29, ring 1). CSE_RA3_G20_BEST_ROUTE_OLD: unset / 1 the NORMAL search's best cell as E4 made it (the furthest
// along the route, then the least h; without one the least h; the start never); =0 6AEA20's. CSE_RA3_G20_SEED_OLD (r29 A
// 29.1.4, E1: 6A61A0): unset / 1 an extend's 20-unit NORMAL search from the unit; =0 seeded with its old path.
// CSE_RA3_G20_COMPLETE_OLD (r29 A 29.1.3, E1: 6B26E0 / 6988B0): see the .h; =0 6B26E0's own rule (its reading of an odd
// footprint, 68D0F0 with 0 against the path's 0.5, is right: E1. So an odd one is never at its old path's end)
// (the four-switch package B, the coordinator 11-16: "the four switches new by default") the four are ON BY DEFAULT in a rules-4 game: unset the
// E1 way there (and the way before outside rules 4: r4g2, rules 2 with the physics forced); =1 (anything but "0") the way
// before; =0 the E1 way anywhere, as before. CSE_RA3_PARTIAL_ARRIVE_OLD turns with them (r31 T6-4: AIStates.cpp,
// RA3FsmTable.cpp)
Bool RA3Pathfinder::ra3FourDefaultOld( const char *v ) { return v != nullptr ? v[0] != '0' : !ra3Rules4Game(); }
static Bool ra3DefaultOldEnv( const char *v ) { return RA3Pathfinder::ra3FourDefaultOld( v ); }
Bool RA3Pathfinder::ra3SeedCursorOn() { return ra3Rules4Game() && !ra3DefaultOldEnv( CSE_LOGIC_ENV("CSE_RA3_G20_SEED_OLD") ); }
Bool RA3Pathfinder::ra3Ring2CursorOn() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_RING2_CURSOR_OLD") ); }
// (P-D PF-04; goal20.c 6AD3A0) the curve in the path: CSE_RA3_RING2_CURVE_OLD=1, the curve the mover's own, as before
Bool RA3Pathfinder::ra3Ring2CurveOn() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_RING2_CURVE_OLD") ); }
// (the edge-loop package, B3 widened, the coordinator 11-16; IDA round 33 R33-01 / R33-05, E2) 6AB980's edge loop, three rules
// each with its own switch (below, in ra3G20RouteR29), rules 4 only, =1: as before: a node in a list is no edge cell
// (CSE_RA3_EDGE_OPEN_OLD); the expanded node's own cell ends that whole edge (CSE_RA3_EDGE_STOP_OLD); the start's expansion
// leaves an edge cell in a list open (CSE_RA3_EDGE_STARTLIST_OLD)
static Bool ra3EdgeOpenOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_EDGE_OPEN_OLD") ); }
static Bool ra3EdgeStopOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_EDGE_STOP_OLD") ); }
static Bool ra3EdgeStartListOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_EDGE_STARTLIST_OLD") ); }
// (B4 item 1, the coordinator 11-17; IDA round 33 R33-07, r33_static_zone_p2.md 3.4 / 4 / 10-1, E2: 68A370 / 68DE70 compare
// the node's f (+0xA) as it is now; 6AA8E0 pushes a start not in a list with the f it has (0: 6969D0 cleared it) and writes
// f = h after it, on a node in a list too, the heap not fixed; E3 (section 11): the F2 start pushed with f 0 and popped with
// 438; T6 f9306's root (60,114) pushed by 6A61A0 with f 534, made 424 in place, (60,105) f 498 popped first) the 20-unit
// searches' heaps (ra3Grid20Search's, the route search R29's) compare the node's f as it is now; a start in a list gets f = h
// in place, not pushed again; a new start is pushed with f 0, then f = h. Rules 4 only; CSE_RA3_HEAP_LIVE_F_OLD=1: the entries
// keep the f they were pushed with, a start in a list pushed again with its f, a new one with f = h, as before. The NORMAL
// expansion (6AA960) never changes an f in a list (a node in a list is passed over), so only the start's can change. Types 6
// (6A64E0: no +21 test, the start pushed again) and 7 (6A6CC0) do not take 6AA8E0: ours of type 7 (ra3MoveAwaySearch) has
// its own heap, not touched; nobody asks for type 6 (69D630's callers make 0, 1, 3, 4, 5, 7 and 10, E2). ra3Detour76F (type 10, 6AA8E0 too) pushes its start
// alone and changes no f in the heap: as before
static Bool ra3HeapLiveFOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_HEAP_LIVE_F_OLD") ); }
// (B4 item 3, the coordinator 11-17; IDA round 33 R33-06, r33_static_zone_p2.md 3.1, E2 693C51-693CB9: 691730's d is the x87
// result (sqrt not rounded to float), tmp = float(d) or float(d - 10) when d > 10.0f, t4 = trunc((d - 10) * 100.0) in x87,
// the -5 when tmp <= 3.0f) 693C20's corridor term from d unrounded: ra3RouteDist's double, tmp a float against 3.0f. Rules 4
// only; CSE_RA3_CORRIDOR_PREC_OLD=1: d rounded to float first, the test in double, as before
static Bool ra3CorridorPrecOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CORRIDOR_PREC_OLD") ); }
// (B4 item 4, the coordinator 11-17; IDA round 33, r33_static_zone.md 1.1 / _p2.md 6-11, E2 6ABC89-6ABCDA, 6DD470) 6AB980's edge
// loop: when Slot_code0 (S+0x10's object: its player +0x2C == 0) and the edge cell is outside the map's playable rectangle
// (map +0x1C..+0x28), the edge cell is closed (when +21 == 0 and +0x1C == 0), not counted, and the next cell taken. Rules 4
// only; CSE_RA3_EDGE_PLAYABLE_OLD=1: none, as before. Slot_code0 (6DD470, E1): the unit has a player and its type (+44) is 0, human
// (PLAYER_HUMAN, r33_static_zone.md: "a human player's unit"); the rectangle as TerrainLogic::getExtent (the active boundary, from 0), a
// cell outside when it does not overlap it
static Bool ra3EdgePlayableOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_EDGE_PLAYABLE_OLD") ); }
// (B4 item 2) the route search's neighbour test by 689130 (ra3Link689130) in place of our gate (ra3G20Gate on the neighbour,
// which also passed the cells of the object ignored: 689130 does not know it). Rules 4 only; CSE_RA3_ZONE_LINK_OLD=1: the
// gate, as before
static Bool ra3ZoneLinkOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZONE_LINK_OLD") ); }
static Bool ra3RouteResumeOld() { return ra3DefaultOldEnv( CSE_LOGIC_ENV("CSE_RA3_ROUTE_RESUME_OLD") ); }
static Bool ra3G20BestRouteOld() { return ra3DefaultOldEnv( CSE_LOGIC_ENV("CSE_RA3_G20_BEST_ROUTE_OLD") ); }
// (the G20_BEST_STAND package, the coordinator 11-18; claude_docs r32_T19_b2.md / _p2.md) 6AEA20's stand step on Red Alert
// 3's cells for every node that comes to it (ra3Grid20Search: standFits), in a rules-4 game; CSE_RA3_G20_BEST_STAND_OLD=1: a
// node an expansion pushed stands (standAt), as before
static Bool ra3G20BestStandOn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_BEST_STAND_OLD") ); }
// (the same, the coordinator 11-18) the no-route best cell's "and the cell stood on" (the same 6AC440 in 6AEA20; R32-T19 saw a
// route only: its own switch) with standFits too; CSE_RA3_G20_BEST_STAND_NR_OLD=1: standAt, as before
static Bool ra3G20BestStandNROn() { return RA3Pathfinder::ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_BEST_STAND_NR_OLD") ); }
static Bool ra3G20SeedOld() { return ra3DefaultOldEnv( CSE_LOGIC_ENV("CSE_RA3_G20_SEED_OLD") ); }
Bool RA3Pathfinder::ra3G20CompleteOld() { return ra3DefaultOldEnv( CSE_LOGIC_ENV("CSE_RA3_G20_COMPLETE_OLD") ); }
Bool RA3Pathfinder::ra3Ring1On() { return !ra3RouteResumeOld(); }
// (e10_perf) the four route switches all new (CSE_RA3_ROUTE_RESUME_OLD, _G20_BEST_ROUTE_OLD, _G20_SEED_OLD, _G20_COMPLETE_OLD =0):
// where 6AB380's type 4 goal and 6B1820's goal back-off hold (each with its own switch, =1: as before)
static Bool ra3FourRouteNew() { return !ra3RouteResumeOld() && !ra3G20BestRouteOld() && !ra3G20SeedOld() && !RA3Pathfinder::ra3G20CompleteOld(); }
static Bool ra3RouteGoal4Old() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ROUTE_GOAL4_OLD") ); }
static Bool ra3G20GoalBackOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_GOALBACK_OLD") ); }
// (B; r32 B R32-08 3, E1: 6928A0 / 68D340) ring 2's push: not twice (already in it: not pushed)
/// (692830, 6928A0, E1) a ring has 512 places and one of them stays free: a unit that comes to a full one is not taken, those in it stay.
/// CSE_RA3_PATH_RINGS_OLD=1: 512 in the first, any number in the second, as before
static Bool ra3RingFull( size_t waiting )
{
	enum { MOST_WAITING = 511 };
	return waiting >= MOST_WAITING && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_RINGS_OLD") );
}
void RA3Pathfinder::ra3PushRing2Cursor( ObjectID id )
{
	for (size_t q = 0; q < m_ra3Ring2.size(); ++q)
		if (m_ra3Ring2[q].id == id)
			return;
	if (ra3RingFull( m_ra3Ring2.size() ))
		return;
	RA3Ring2 r2;
	r2.id = id;
	r2.path = nullptr;
	r2.from = nullptr;
	r2.done = FALSE;
	r2.lastPos.zero();
	m_ra3Ring2.push_back( r2 );
}
Bool RA3Pathfinder::ra3PushRing1( ObjectID id )
{
	// (692830: not twice)
	if (id != INVALID_ID && ra3InRing1( id ))
		return TRUE;
	if (id == INVALID_ID || m_ra3Ring1.size() >= 512 || ra3RingFull( m_ra3Ring1.size() ))
		return FALSE;
	m_ra3Ring1.push_back( id );
	return TRUE;
}
Bool RA3Pathfinder::ra3ExtendRingOn() { return ra3Ring1On() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_EXTEND_RING_OLD") ); }
/// (692830, E1) whether it is in the ring already
Bool RA3Pathfinder::ra3InRing1( ObjectID id ) const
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
void RA3Pathfinder::ra3Ring1Run()
{
	while (!m_ra3Ring1.empty() && m_ra3FrameCount < ra3PathCellsPerFrame())
	{
		const ObjectID id = m_ra3Ring1.front();
		m_ra3Ring1.erase( m_ra3Ring1.begin() );
		Object *obj = TheGameLogic->findObjectByID( id );
		RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
		// (70D950, 6B4830, E1) a path is all that is asked: one that is dying has its own made longer too. CSE_RA3_RING1_DYING_OLD=1: passed over
		if (ai == nullptr || (obj->isEffectivelyDead() && !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_RING1_DYING_OLD") )) || !ai->ra3RingExtendReady())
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
Bool RA3Pathfinder::ra3Rules4Game()
{
	return ra3PathCapOn() && CustomSageRules::version() >= 3;
}

// (e4_r28; IDA round 28 B 8.8, 28.2.2, E1 + E2) the request's req+56 byte (786940 -> 6B3360 writes 1, 6B3250 / 6EF3C0
// write AI+400 > 0; 69B180 makes it 0): the line tests of that request (6A7400 -> 68B140's arg 5, 69BBF0's ctx+17) look
// at moving friends too. AIUpdateInterface::computePath sets it for its own unit (ra3SetLineMoving) while it runs. The path keeps it (its request, +60): an extend's search
// has it again (6B4830 copies the request) and so have ring 2's lines (6B1F50), E1; CSE_RA3_LINE56_KEEP_OLD=1: neither, as before.
// CSE_RA3_LINE_MOVING_OLD=1: never, as before
Bool RA3Pathfinder::ra3LineMovingOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_LINE_MOVING_OLD") ); }
Bool RA3Pathfinder::ra3LineMovingFor( const Object *obj ) const
{
	return m_ra3LineMovingId != INVALID_ID && obj != nullptr && obj->getID() == m_ra3LineMovingId;
}

// (e4_r28; the coordinator's (c) of 11-12) nothing of the original's, and off in a rules-4 game (ra3G20NetOn): the 20-unit NORMAL search's safety net: its
// partial path ending within 2 of Red Alert 3's cells of the unit (P0-5 then takes it as complete and the unit stops: a long
// way round a wall, f10d hiercap, with E4's own route) turns the unit's requests toward
// that goal (within 40) to the way before E4 (findPath and computePath skip the 20-unit search: our cells' search, the
// hierarchical one with its cut and resume); a request toward another goal drops it. CSE_RA3_G20_FALLBACK_OLD=1: never
Bool RA3Pathfinder::ra3G20FallbackOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_FALLBACK_OLD") ); }
// (e4_bridge) only where the bridges' layers are not made (CSE_RA3_G20_LAYERS_OLD=1): a request that needs a bridge (computePath:
// ra3SetBridgeRequest) takes the way before E4, whose grid and navmesh have them. With them (6A54A0, 694DE0, 6AA850) the search itself steps
// from the ground onto the deck: ra3NeedsBridge says no. CSE_RA3_G20_BRIDGE_OLD=1: never (the 20-unit search goes round or stops)
Bool RA3Pathfinder::ra3G20BridgeOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_BRIDGE_OLD") ); }

Bool RA3Pathfinder::ra3G20FallbackOn( const Object *obj, const Coord3D *goal ) const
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
// is ours only (no original counterpart): in a rules-4 game it is off, the unit stops where its path ends. CSE_RA3_G20_NET_OLD=1:
// the net, as before (CSE_RA3_G20_FALLBACK_OLD=1 still turns it off in every game)
static Bool ra3G20NetOn() { return !RA3Pathfinder::ra3Rules4Game() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_G20_NET_OLD") ); }
Bool RA3Pathfinder::ra3G20NoteStuck( const Object *obj, const Coord3D *goal, Bool stuck )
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

Bool RA3Pathfinder::ra3Classify20On()
{
	// CSE_RA3_CLASSIFY20_ANYRULES_OLD=1: the physics alone (as first built: r4g2's cells changed too)
	if (!TheGlobalData->m_ra3Only || !ra3PathCapOn() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CLASSIFY20_OLD") ))
		return FALSE;
	return ra3Rules4Game() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CLASSIFY20_ANYRULES_OLD") );
}

// (e6_r30; r30 A B6 9) forSearch (computePath / findPath's 20-unit search) with the bridges' layers: a unit on a bridge too,
// its layer 85F8C0's in the search (its preparation fails where its cell is not of that layer). Not forSearch: a unit on the ground only. The
// goal's snap asks with the layers made; the pushing and 69D240 do not ask here but take any of its units (onGrid20R4, ra3E1R4)
Bool RA3Pathfinder::ra3Grid20On( const Object *obj, LocomotorSurfaceTypeMask surfaces, Bool forSearch ) const
{
	if (obj == nullptr || m_ra3Cells.empty() || ra3Grid20Old() || (obj->getLayer() != LAYER_GROUND && !(forSearch && m_ra3LayersBuilt)))
		return FALSE;
	const char *navalG20Old = CSE_LOGIC_ENV("CSE_RA3_NAVAL_GRID20_PATH_OLD");
	const Bool navalG20 = TheGlobalData && TheGlobalData->m_ra3Only && ra3Rules4Game() &&
		!(navalG20Old != nullptr && navalG20Old[0] == '1');
	if (navalG20)
	{
		// (29; 690F20, 693A00, 6ACF10, 786C80, E1) an aircraft's goal and its attack path are found on the same cells; in the air it goes straight
		// there (786940: AI+528 & 8, not on the ground now -> 7866A0), so no search is asked for it.
		// CSE_RA3_AIR_GRID20_OLD=1: not served, its goal on our 10-unit cells, as before
		if ((surfaces & LOCOMOTORSURFACE_AIR) != 0)
			return forSearch && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AIR_GRID20_OLD") ) && ra3E1R4( obj );
		if ((surfaces & (LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_WATER)) == 0)
			return FALSE;
	}
	else if ((surfaces & LOCOMOTORSURFACE_GROUND) == 0)
		return FALSE;
	return ra3E1R4( obj );
}

// (8.1 / A 2) a point's cell: odd N truncated, even N rounded (to the corner); a cell's point: odd 20X + 10, even 20X + 1
static inline Real ra3G20PointOf( Int c, Bool odd ) { return ((Real)c + (odd ? 0.5f : 0.05f)) * 20.0f; }

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-10 / -11 / -12, r52_result_TA 4-2; E2: 6114D0 -> 6D9BC0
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
// With no cell in the budget 6114D0 (E1) takes 6ACF10's 3 x 3 round the point, else the point's own cell, and claims it.
// Called for the HOVER fliers only (RA3FsmTable.cpp ra3AirGoalPick): the winged ones' pick is the same
// code in the original (E2) but no recording has a winged move (E1 for what is seen: each circles its own point), they keep
// adjustGoalNearestRA3's way (aircraft claims alone too, on our cells): R52TA-11.
// CSE_RA3_AIR_GOAL_SPREAD_OLD=1: never called, no such claim: the HEAD's
Bool RA3Pathfinder::ra3AirGoalSpreadOn() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_AIR_GOAL_SPREAD_OLD") ); }
Bool RA3Pathfinder::ra3AirSpreadFallbackOn()
{
	return ra3AirGoalSpreadOn() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_AIR_SPREAD_FALLBACK_OLD") );
}
Bool RA3Pathfinder::ra3ExitRallyReachOn()
{
	return ra3Rules4Game() && RA3AIUpdateInterface::ra3ExitLeg1On() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_EXIT_RALLY_REACH_OLD") );
}

Bool RA3Pathfinder::ra3ExitPackAdjust( std::vector<Coord3D> &exitPath, Bool hasRally, Object *obj, const PathfindLocoProps &locoSet, ObjectID factoryID )
{
	if (exitPath.empty() || obj == nullptr)
		return TRUE;
	// CSE_RA3_EXIT_PACK_OLD=1: the whole footprint asked, the height and the ways of 693A00, those who stand there, as before
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_EXIT_PACK_OLD") ))
		return ra3PlaceExitPoint( exitPath, hasRally, obj, factoryID );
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

//-------------------------------------------------------------------------------------------------
// the cells of a line, first and last with it (Bresenham as 0x6A2E60 walks it); f( x, y ) TRUE: stop there
template <class F> static void ra3WalkCellLine( Int x, Int y, Int ex, Int ey, F f )
{
	const Int dx = ex > x ? ex - x : x - ex, dy = ey > y ? ey - y : y - ey;
	const Bool steep = dx < dy;
	const Int longer = steep ? dy : dx, shorter = steep ? dx : dy;
	const Int sx = x > ex ? -1 : 1, sy = y > ey ? -1 : 1;
	Int err = 2 * shorter - longer;
	for (Int i = 0; i <= longer; ++i)
	{
		if (f( x, y ))
			return;
		if (err >= 0)
		{
			err += 2 * (shorter - longer);
			x += sx;
			y += sy;
		}
		else
		{
			err += 2 * shorter;
			if (steep)
				y += sy;
			else
				x += sx;
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3ThrowLandCellOn() { return ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_THROW_LANDCELL_OLD") ); }

/** 0x6A75A0. The cells are the ground's (0x6A5F50 and 0x6A2E60 ask for layer 1). A cell will not do (0x69D520) when it is a cliff
	* (2), a structure's (4), impassable (5) or, unless the object is dead or a PROJECTILE, refused by 0x696FC0 for its current
	* locomotor's surfaces (1, the ground, without one). (0x69D520 also refuses a cell of a layer 18 to 64 after one of layer 1:
	* our cells have no layer above 15.) The point is the cell's low corner, 20 X; for an even footprint the start and the goal are
	* taken 10 further and 10 comes off the result: so written there, the cell tried is then the one up and right of the goal's.
	* The cell of the goal; else the laps round it (as ra3AirGoalSpread's), the nearest of a whole lap; else the line from the
	* start to the goal: the last cell before the first that will not do (the start when that is its own); a line without one:
	* dest as it was */
void RA3Pathfinder::ra3ThrowLanding( const Object *obj, const Coord3D &from, Coord3D &dest ) const
{
	if (obj == nullptr || m_ra3Cells.empty())
		return;
	const Bool odd = (ra3FootprintN( obj ) & 1) != 0;	// 0x688400
	const Real shift = odd ? 0.0f : 10.0f;
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	UnsignedInt mask = loco != nullptr ? loco->getRA3Surfaces() : 1u;
	if (mask == 0)
		return;	// (no surfaces came with its data: ra3G20GateC would take our surfaces instead)
	if (m_humanClosed && obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
		mask |= RA3_SURF_HUMAN;
	// (6DD190, E1) the one it moves by scales walls. CSE_RA3_THROW_SCALES_OLD=1: not looked at
	if (loco != nullptr && ai->getRA3LocomotorSet().scalesWalls() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_THROW_SCALES_OLD") ))
		mask |= RA3_SURF_SCALES;
	const Bool gated = !obj->isEffectivelyDead() && !obj->isKindOf( KINDOF_PROJECTILE );
	const auto fits = [&]( Int X, Int Y ) -> Bool
	{
		const RA3Cell *c = ra3Cell( X, Y );
		if (c == nullptr || c->type == 5 || c->type == 2 || c->type == 4)
			return FALSE;
		return !gated || ra3G20GateC( c, INVALID_ID, LOCOMOTORSURFACE_GROUND, mask ) == 0;
	};
	const Real gx = dest.x + shift, gy = dest.y + shift;
	Real px = from.x + shift, py = from.y + shift;
	const Int sX = ra3G20CellOf( gx, odd ), sY = ra3G20CellOf( gy, odd );
	Bool found = fits( sX, sY );
	Int X = sX, Y = sY;
	if (!found)
	{
		// 0x6A3540
		static const Int dirX[4] = { 1, 0, -1, 0 };
		static const Int dirY[4] = { 0, 1, 0, -1 };
		Int budget = SagePathfindSettings::get().m_maxCellsAdjustToPossibleDestination, step = 1, dx = 0, dy = 0;
		while (budget > 0 && !found)
		{
			budget -= 2 + 4 * step;
			Int best = 0;
			for (Int run = 0; run < 4; ++run)
			{
				const Int len = run < 2 ? step : step + 1;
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
			found = best != 0;
			step += 2;
		}
	}
	if (found)
	{
		px = 20.0f * X;
		py = 20.0f * Y;
	}
	else
	{
		// 0x6A5FC0, 0x6A2E60
		Bool stopped = FALSE;
		ra3WalkCellLine( (Int)(px * 0.05f), (Int)(py * 0.05f), (Int)(gx * 0.05f), (Int)(gy * 0.05f), [&]( Int x, Int y ) -> Bool
		{
			if (ra3Cell( x, y ) == nullptr)
				return TRUE;
			if (!fits( x, y ))
			{
				stopped = TRUE;
				return TRUE;
			}
			px = 20.0f * x;
			py = 20.0f * y;
			return FALSE;
		} );
		if (!stopped)
			return;
	}
	dest.x = px - shift;
	dest.y = py - shift;
}

//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3AirGoalSpread( Object *obj, Coord3D *dest )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
	if (ai == nullptr || dest == nullptr || obj->isKindOf( KINDOF_IMMOBILE ))
		return FALSE;
	const Int n = ra3FootprintN( obj );
	// (6114D0, E1) the same as anybody's: 693A00, and when it finds none 6ACF10; then the place is claimed (6B30A0). CSE_RA3_AIR_ONE_SEARCH_OLD=1: its
	// own, below
	if (claimsOn() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AIR_ONE_SEARCH_OLD") ))
	{
		Coord3D place = *dest;
		if (!ra3G20AdjustGoal( obj, ai->getPathfindLocoProps(), &place, TRUE ))
		{
			place = *dest;
			ra3G20Snap3x3( obj, &place );
		}
		if (RA3Push::logs( obj ))
			fprintf( stderr, "[airgoal] f%u %u %s: asked %.2f %.2f -> %.2f %.2f\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
				obj->getTemplate()->getName().str(), dest->x, dest->y, place.x, place.y );
		dest->x = place.x;
		dest->y = place.y;
		ra3AirGoalClaim( obj, place, n );	// (on the cells of 10)
		// (801F90: 6DD230 with 6DD310's, E1) the number of the order it goes by stays. CSE_RA3_AIR_GOAL_ORDER_OLD=1: none, as before
		const Int order = ra3OrderClaimOn() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_AIR_GOAL_ORDER_OLD") ) ? goalClaimExtra( obj ) : 0;
		claimGoal( obj, place, ra3PointLayer( place ), order );
		return TRUE;
	}
	const Bool odd = (n & 1) != 0;
	const Int h = n / 2;
	const Int sX = ra3G20CellOf( dest->x, odd ), sY = ra3G20CellOf( dest->y, odd );
	const Bool isHuman = !(obj->getControllingPlayer() && obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER);
	const ObjectID me = obj->getID();
	const Bool grid = claimsOn();
	const Int airL = grid ? ra3PointLayer( *dest ) : 1;
	auto fits = [&]( Int X, Int Y ) -> Bool
	{
		if (isHuman && (2 * X < m_logicalExtent.lo.x || 2 * Y < m_logicalExtent.lo.y || 2 * X + 1 > m_logicalExtent.hi.x || 2 * Y + 1 > m_logicalExtent.hi.y))
			return FALSE;
		if (grid)	// (6A6E40, E1: another in the cell's info +20)
		{
			for (Int i = X - h; i < X + h + (odd ? 1 : 0); ++i)
				for (Int j = Y - h; j < Y + h + (odd ? 1 : 0); ++j)
					if (!ra3In( i, j ) || claimedByOther( airL, i, j, CLAIM_AIR_GOAL, obj ))
						return FALSE;
			return TRUE;
		}
		if (!oldAirGoalFree( X, Y, h, odd, me ))
			return FALSE;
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
	ra3AirGoalClaim( obj, *dest, n );	// (on the cells of 10)
	if (claimsOn())
		claimGoal( obj, *dest, ra3PointLayer( *dest ) );	// (6B30A0 -> 6B1B40)
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (P-D PF-07 (1); r31_results_B_p1.md 31.1.6 (3)-(5), E1 + E2; r31_trace_T2RR.md, E3) a unit's layer under rules 4
// (CSE_RA3_UNIT_LAYER_OLD unset): AIUpdateInterface::doRA3MoverStep (7DCFD0's path case) and the direct move
Bool RA3Pathfinder::ra3UnitLayerOld() { return ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_UNIT_LAYER_OLD") ); }

// 85FC20 (gs27.c 44641-44690): may obj take bridge layer L: the bridge of L; obj's box (its place +- its bounding circle's
// radius + 10) touches one of the two end sides less 20 at each end (85D6E0: c0 + 20u -> c1 - 20u, c2 + 20u' -> c3 - 20u'),
// or it is on the deck not over a gap (85F060: isPointOnBridge); and |z - the deck there| <= 10 (LayerZCloseEnough, r20).
// Not Generals' objectInteractsWithBridgeLayer (its minor radius, half a cell out, the ends whole, the bridge's health)
// endsOnly: 85FD30 (E1), the same without the deck: may what claims a bridge's cells claim the ground's under them too
Bool RA3Pathfinder::ra3BridgeGate( const Object *obj, Int L, Bool endsOnly ) const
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
	if (!nearEnd && (endsOnly || !onDeck))
		return FALSE;
	return fabs( p->z - B->getBridgeHeight( &q, nullptr ) ) <= SagePathfindSettings::get().m_layerZCloseEnough;
}

// 6D3A60 / 85F8C0 -> 69F000 -> 6DD870 -> 695E80 (7DCFD0's path case, each frame before the move step, a unit able to go on
// the ground): a = the sample's 85F8C0 inside a segment, else its node's layer (past the path's end: the last node's; no
// path: 1); a == 1: 690BB0's ground cell layer (1: a cell gets 17 from 69EA20 alone, whose list, the grid's +85300, nothing in 1.12 puts anything
// in, E2; no writer of 18 and up found in the grid's own passes). 69F000: a in 2..15 -> a when 85FC20
// lets obj on, else its layer kept (no polygon layers: rec(a)+52 none); else 1 (the walls' branches: none). 6DD870: a change
// only (Object::setLayer: written, the pathfinder's position re-hung as 6B1C90 does the position claim)
void RA3Pathfinder::ra3UnitLayerStep( Object *obj, const Coord3D *sample, Int nodeLayer )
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
	if (getenv( "CSE_RA3_UNIT_LAYER_LOG" ) != nullptr && nw != cur)	// (a log, not a logic switch)
		fprintf( stderr, "[unitlayer] f%u %u %s a %d new %d old %d (%.2f %.2f %.2f)\n", TheGameLogic ? TheGameLogic->getFrame() : 0u,
			(unsigned)obj->getID(), obj->getTemplate()->getName().str(), (int)a, (int)nw, (int)cur, obj->getPosition()->x,
			obj->getPosition()->y, obj->getPosition()->z );
	obj->setLayer( (PathfindLayerEnum)nw );
	// 695E80 (E1)
	const Int L = (Int)obj->getLayer();
	if (!ra3LayersActive() || L < 2 || L > 15)
		return;
	const Bool odd = (ra3FootprintN( obj ) & 1) != 0;
	const Coord3D *p = obj->getPosition();
	const Int X = ra3G20CellOf( p->x, odd ), Y = ra3G20CellOf( p->y, odd );
	const char *pickOld = CSE_LOGIC_ENV("CSE_RA3_LAYER_PICK15_OLD");
	if (ra3Rules4Game() && !Sage::tiberiumGame() && !(pickOld != nullptr && pickOld[0] == '1'))
	{
		// The cell it is on is not of its layer (outside the bridge's cells, or one of them without the bridge): the cell's layer when that
		// lies more than 20 above it, and then in any case the first bridge with a cell there whose deck is within 20 of it.
		// CSE_RA3_LAYER_PICK15_OLD=1: only outside the bridge's cells, and the one or the other, as before
		const RA3Cell *under = ra3In( X, Y ) ? ra3CellL( L, X, Y ) : nullptr;
		if (under == nullptr || under->layer == L)
			return;
		if (TheTerrainLogic->getLayerHeight( p->x, p->y, (PathfindLayerEnum)under->layer ) > p->z + 20.0f)
			obj->setLayer( (PathfindLayerEnum)under->layer );
		const Int x = (Int)(p->x * 0.05f), y = (Int)(p->y * 0.05f);
		for (Int k = 2; k <= 15; ++k)
		{
			const RA3Cell *c = ra3BridgeOfLayer( k ) != nullptr && ra3In( x, y ) ? ra3CellL( k, x, y ) : nullptr;
			if (c == nullptr || c->layer != k || c->type == 5 || fabs( TheTerrainLogic->getLayerHeight( p->x, p->y, (PathfindLayerEnum)k ) - p->z ) >= 20.0f)
				continue;
			obj->setLayer( (PathfindLayerEnum)k );
			break;
		}
		return;
	}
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
		if (getenv( "CSE_RA3_UNIT_LAYER_LOG" ) != nullptr)
			fprintf( stderr, "[unitlayer] f%u %u 695E80 %d -> %d\n", TheGameLogic ? TheGameLogic->getFrame() : 0u, (unsigned)obj->getID(),
				(int)L, (int)fix );
		obj->setLayer( (PathfindLayerEnum)fix );
	}
}

// 7DD2B0 (7DCFD0's modes 2 / 4, E1): each frame 85F8C0 of its own place, no gate. (The original writes the field alone and its
// claim follows with the next 6B1C90, right after the step, 78E670; ours with setLayer)
void RA3Pathfinder::ra3DirectLayer( Object *obj )
{
	if (obj != nullptr)
		obj->setLayer( (PathfindLayerEnum)ra3PointLayer( *obj->getPosition() ) );
}

// (696FC0, the ground case) 0: a unit on the ground may stand on the cell: clear, or a structure's / a crushable's / a wall
// piece's (4 / 9 / 10) whose owner is the one it ignores (AI+384 / +388)
Int RA3Pathfinder::ra3G20Gate( Int X, Int Y, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces ) const
{
	return ra3G20GateC( ra3Cell( X, Y ), ignore, surfaces, ra3Surfaces );
}

// CustomSageEngine (P-B PF-08, SPOT20; IDA round 33 R33-11 / r33_results_C.md section 2.5, E3 (M7 t33r); round 22 A 22.1.6, f3e22.c E1) 813540's
// cell test on Red Alert 3's 20-unit cells, layer L (1 the ground; a bridge's layer 2..15 where it has a cell, else the
// ground's): the cell itself through 696FC0's gate for obj's surfaces (ra3G20GateC, nobody's structure let through: 813540 and 7F4310
// give it no one, E1; CSE_RA3_SPOT20_STEPS_OLD=1: the ignored obstacle, and an ability's place refused for somebody's claim, as before), then
// obj's footprint (the n x n box [X - n / 2, X - n / 2 + n)^2, n = ra3FootprintN) as 6AC440 -> 6A6E40 -> 69FCF0 reads it in
// round 23: a cell off the cells, a cliff (2), impassable (5 / 6) or a structure's (4) not of the ignored obstacle refuses.
// With CSE_RA3_G20_FIT_OLD=1: 69FCF0's goal claims and units (ra3GoalFits' rule on our cells) not looked at; the box does not refuse the water
// types (1 / 7), 3, 9 / 10 (the gate looks at the cell itself)
Bool RA3Pathfinder::ra3Spot20Fits( const Object *obj, Int X, Int Y, Int L, Bool noClaims ) const
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr || m_ra3Cells.empty())
		return FALSE;
	const ObjectID ignore = ai->getIgnoredObstacleID();
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const Bool steps = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SPOT20_STEPS_OLD") );
	if (ra3G20GateC( L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y ), steps ? INVALID_ID : ignore, surfaces, ra3SurfMask( obj ) ) != 0)
		return FALSE;
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_FIT_OLD") ))
		return ra3G20Fit( obj, X, Y, L, steps && noClaims );	// (23: 6AC440 -> 6A6E40 -> 69FCF0, all of it)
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

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (23) the footprint, the units in it and the goal's nine cells. All E1, 1.12
//-------------------------------------------------------------------------------------------------
static Int ra3GoalUnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut );	// (below)

// 6DD470 (a player, and its type 0); 6A8AB0: the grid's +28..+40 = the playable map's corners in cells, the far ones one less
Bool RA3Pathfinder::ra3HumanCells( const Object *obj, Int &x0, Int &y0, Int &x1, Int &y1 ) const
{
	const Player *player = obj != nullptr ? obj->getControllingPlayer() : nullptr;
	if (player == nullptr || player->getPlayerType() != PLAYER_HUMAN || TheTerrainLogic == nullptr)
		return FALSE;
	const RA3PlayableCells cells;
	x0 = cells.x0;
	y0 = cells.y0;
	x1 = cells.x1;
	y1 = cells.y1;
	return TRUE;
}

Int RA3Pathfinder::ra3GateObj( const Object *obj, const RA3Cell *c, ObjectID ignore, ObjectID startOwner, LocomotorSurfaceTypeMask surfaces,
	UnsignedInt ra3Surfaces ) const
{
	const Bool closed = c != nullptr && (c->flags & RA3_CELL_HUMAN_CLOSED) != 0 && (ra3Surfaces & RA3_SURF_HUMAN) != 0;
	if (c != nullptr && !closed && c->type == 4 && c->owner != INVALID_ID
		&& (c->owner == startOwner || ra3LeavingOreNodePass( obj, c->owner )))
		return 0;
	return ra3G20GateC( c, ignore, surfaces, ra3Surfaces );
}

// Who has its place to go to in the cell (the info's +12). A unit never sent anywhere has it where it is (755F70, 6FB400): with our
// 10-unit cells it has none, so it is taken from where it stands
static Int ra3Goals23( Pathfinder *pf, Int X, Int Y, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	Int count = ra3GoalUnitsInCell( pf, X, Y, layer, out, maxOut );
	// (6B1B40 is all that puts one in the chain, 69FCF0 and 690C20 read no more) CSE_RA3_GOAL_CHAIN_OLD=1: those that stand there without a place to go to
	// too, as before
	if (static_cast<const RA3Pathfinder *>( pf )->claimsOn() && RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_GOAL_CHAIN_OLD") ))
		return count;
	ObjectID here[16];
	const Int n = ra3UnitsInCell( pf, X, Y, layer, here, 16 );
	for (Int k = 0; k < n && count < maxOut; ++k)
	{
		Bool known = FALSE;
		for (Int q = 0; q < count; ++q)
			if (out[q] == here[k])
				known = TRUE;
		const Object *u = known ? nullptr : TheGameLogic->findObjectByID( here[k] );
		if (u != nullptr && u->getAI() != nullptr && ( static_cast<const RA3Pathfinder *>( pf )->ra3KeepsCells10() ? u->getAI()->getPathfindGoalCell()->x < 0 : RA3PathGrid::goalClaimOf( u ) == nullptr )
			&& RA3Push::standsAtGoal( u ))
			out[count++] = here[k];
	}
	return count;
}

Bool RA3Pathfinder::ra3FitsWhereItIs( const Object *obj ) const
{
	const Coord3D *p = obj->getPosition();
	const Int L = (Int)obj->getLayer();
	return ra3G20Fit( obj, (Int)(p->x * 0.05f + 0.5f), (Int)(p->y * 0.05f + 0.5f), L >= 2 && L <= 15 ? L : 1 );	// (68CE40: rounded, odd or even)
}

void RA3Pathfinder::adjustExitPoint( Object *obj, const PathfindLocoProps &locomotorSet, Coord3D *dest )
{
	if (!m_ra3Cells.empty() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_EXIT_SNAP20_OLD") ))
		adjustGoalNearestRA3( obj, locomotorSet, dest );	// (none: dest as it was)
	else
		adjustToPossibleDestination( obj, locomotorSet, dest );
}

/** 6ACAF0 (E1): where one that gets out goes. dest stays when the ground there is joined to the cell it is on (693E50, 68C950; on a structure's
	cell: to the ground that would be there, 68C8E0) and it fits there, nobody's place taken (6AC440). Else the cells round it in laps, 1 to the
	right, 1 up, 2 left, 2 down, 3 right and so on, MaxCellsAdjustToPossibleDestination of them (whole laps): the first such one of that very layer
	that is no structure's nor impassable. As there: the point of each joined cell looked at goes into dest at once, so when none will do dest is
	the last of them, not what was asked. CSE_RA3_POSSIBLE_DEST_OLD=1: adjustExitPoint */
Bool RA3Pathfinder::ra3PossibleDestination( Object *obj, const PathfindLocoProps &locomotorSet, Coord3D *dest )
{
	if (m_ra3Cells.empty() || !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_POSSIBLE_DEST_OLD") ))
	{
		adjustExitPoint( obj, locomotorSet, dest );
		return TRUE;
	}
	LocomotorSurfaceTypeMask surfaces = 0;
	UnsignedInt mask = 0;
	Int cls = 0;
	Bool human = FALSE;
	if (obj->getAI() == nullptr || ra3ReachSurfaces( obj, nullptr, surfaces, mask, cls, human ) != 0)
		return FALSE;
	const Bool odd = (ra3FootprintN( obj ) & 1) != 0;
	Int X = ra3G20CellOf( dest->x, odd ), Y = ra3G20CellOf( dest->y, odd );	// (68D060)
	if (!ra3In( X, Y ))
		return FALSE;
	const Int layer = ra3LayersActive() ? ra3PointLayer( *dest ) : 1;
	const Coord3D *at = obj->getPosition();
	const RA3Cell *start = ra3CellL( (Int)obj->getLayer(), std::max( m_ra3X0, std::min( m_ra3X1, (Int)(at->x * 0.05f) ) ),
		std::max( m_ra3Y0, std::min( m_ra3Y1, (Int)(at->y * 0.05f) ) ) );	// (68F0B0)
	if (start == nullptr)
		return FALSE;
	const auto joined = [&]( Int zone ) { return zone < 0 ? 0 : ra3ZoneRootH( 1, cls, zone, human ); };	// (692270)
	const Bool onStructure = start->type == 4;
	Int mine = joined( start->zone );
	if (onStructure)
		mine = joined( ra3ZoneTZ( mine, mask ) );
	const RA3Cell *there = ra3CellL( layer, X, Y );
	if (mine == (there != nullptr ? joined( there->zone ) : 0) && ra3G20Fit( obj, X, Y, layer ))
		return TRUE;
	static const Int WAY_X[4] = { 1, 0, -1, 0 }, WAY_Y[4] = { 0, 1, 0, -1 };
	Int left = SagePathfindSettings::get().m_maxCellsAdjustToPossibleDestination;
	for (Int side = 1; left > 0; side += 2)
		for (Int way = 0; way < 4; ++way)
			for (Int i = 0; i < side + way / 2; ++i)
			{
				--left;
				X += WAY_X[way];
				Y += WAY_Y[way];
				const RA3Cell *c = ra3In( X, Y ) ? ra3CellL( layer, X, Y ) : nullptr;
				if (c == nullptr || c->layer != layer || c->type == 4 || c->type == 5 || (human && (c->flags & RA3_CELL_HUMAN_CLOSED) != 0))
					continue;
				Int zone = joined( c->zone );
				if (onStructure)
					zone = ra3ZoneTZ( zone, mask );
				if (zone != mine)
					continue;
				*dest = ra3Spot20Point( obj, X, Y, layer );
				if (ra3G20Fit( obj, X, Y, layer ))
					return TRUE;
			}
	return FALSE;
}

Bool RA3Pathfinder::ra3PointObstructed( const Coord3D &p ) const
{
	Coord3D q = p;
	q.z += 2.0f;
	// (6EC330, E1: 85FA40) on the layer right under it. CSE_RA3_POINT_OBSTRUCTED_OLD=1: on the nearest one, over it or under it (85F8C0), as before
	const Int L = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_POINT_OBSTRUCTED_OLD") ) ? (Int)layerUnder( q, FALSE ) : ra3PointLayer( q );
	const RA3Cell *c = ra3CellL( L, (Int)(p.x * 0.05f), (Int)(p.y * 0.05f) );
	return c != nullptr && (c->type == 4 || c->type == 5 || c->type == 6);
}

/// (69FCF0, 690C20, 688680, E1) 1.12 goes through all who are on a cell, or are to be. CSE_RA3_UNITRULE_STEPS_OLD=1: 16 at most, as before
enum { MOST_ON_CELL = 64 };
static Int ra3MostOnCell()
{
	return RA3Pathfinder::ra3Search23( CSE_LOGIC_ENV("CSE_RA3_UNITRULE_STEPS_OLD") ) ? MOST_ON_CELL : 16;
}

Bool RA3Pathfinder::ra3G20Fit( const Object *obj, Int X, Int Y, Int L, Bool noClaims ) const
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	if (ai == nullptr || m_ra3Cells.empty())
		return FALSE;
	// (6A6E40, E1) INFANTRY off the ground's layer takes 2 x 2 cells, whatever its size. CSE_RA3_BRIDGE_MEN_FIT_OLD=1: its own, as before
	const Bool menOnBridge = L != 1 && obj->isKindOf( KINDOF_INFANTRY ) && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_BRIDGE_MEN_FIT_OLD") );
	const Int n = menOnBridge ? 2 : ra3FootprintN( obj ), x0 = X - n / 2, y0 = Y - n / 2;
	Int hx0, hy0, hx1, hy1;
	if (ra3HumanCells( obj, hx0, hy0, hx1, hy1 ) && (x0 < hx0 || y0 < hy0 || x0 + n > hx1 || y0 + n > hy1))
		return FALSE;
	if (ai->isAircraftThatAdjustsDestination())	// (6D9430) one that keeps a place in the air: no other's there, nothing else
	{
		for (Int i = x0; i < x0 + n; ++i)
			for (Int j = y0; j < y0 + n; ++j)
			{
				if ((L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j )) == nullptr)
					return FALSE;
				if (claimsOn())
				{
					if (claimedByOther( L, i, j, CLAIM_AIR_GOAL, obj ))
						return FALSE;
					continue;
				}
				if (!oldAirCellFree( obj, i, j ))
					return FALSE;
			}
		return TRUE;
	}
	ObjectID ignore = ra3UnitRuleSteps() ? ra3IgnoredNow( obj ) : ai->getIgnoredObstacleID();	// (6A6E40: 6F0360)
	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSetValidSurfaces();
	const UnsignedInt mask = ra3SurfMask( obj );
	static const RA3Kind23 heavyMelee( "HEAVY_MELEE_HITTER" );
	const Bool meHeavy = heavyMelee.of( obj );
	const Int most = ra3MostOnCell();
	const Bool throughMen = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	// (Uprising's Grinder; no kind of Red Alert 3's)
	const Bool throughFoes = !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") ) && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD") )
		&& RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES );
	const Bool skipDead = !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_FIT_DEAD_OLD") );	// (69FCF0 does not ask)
	for (Int i = x0; i < x0 + n; ++i)
		for (Int j = y0; j < y0 + n; ++j)
		{
			const RA3Cell *c = L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j );
			if (c != nullptr && ignore == INVALID_ID)
				ignore = ra3BuildingToCrush( obj, *c );
			if (c == nullptr || ra3GateObj( obj, c, ignore, INVALID_ID, surfaces, mask ) != 0)
				return FALSE;
			if (c->type == 2 || c->type == 5 || c->type == 6)
				return FALSE;
			if (c->type == 4)
			{
				if ((c->owner != INVALID_ID && c->owner == ignore) || ra3LeavingOreNodePass( obj, c->owner ))
					continue;	// (687D10, 696E40; nobody's place looked at in it)
				return FALSE;
			}
			if (noClaims)
				continue;
			ObjectID ids[MOST_ON_CELL];
			const Int count = ra3Goals23( const_cast<RA3Pathfinder *>( this ), i, j, c->layer >= 2 ? (PathfindLayerEnum)c->layer : LAYER_GROUND, ids, most );
			for (Int k = 0; k < count; ++k)
			{
				if (ids[k] == obj->getID() || ids[k] == ignore)
					continue;
				const Object *u = TheGameLogic->findObjectByID( ids[k] );
				if (u == nullptr || (skipDead && u->isEffectivelyDead()))
					continue;
				if (obj->getRelationship( u ) == ALLIES)
				{
					if (!meHeavy || heavyMelee.of( u ))
						return FALSE;
				}
				else if (RA3Push::standsAtGoal( u ) && !RA3Push::crushes( obj, u, TRUE ) && !(throughMen && u->isKindOf( KINDOF_INFANTRY ))
					&& !(throughFoes && u->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( u ) == ENEMIES))
					return FALSE;
			}
		}
	return TRUE;
}

/// 69BB70 -> 69BAB0 -> 696FC0 (E1): it may be on the cell under that point, on that layer
Bool RA3Pathfinder::ra3PointTakes( const Object *obj, const Coord3D &p, Int layer, ObjectID ignore ) const
{
	const AIUpdateInterface *ai = obj->getAI();
	return ai != nullptr && ra3G20GateC( ra3CellL( layer, (Int)(p.x * 0.05f), (Int)(p.y * 0.05f) ), ignore, ai->getLocomotorSetValidSurfaces(),
		ra3SurfMask( obj ) ) == 0;
}

/** 76C880, 73A380 (E1): the last point of its way out of a factory. A cell it may not be on (the factory itself lets it): to the nearest place that is
	its size, and without one to one that may be somebody else's (AI+1084 set for the while). A cell it may be on where an enemy or somebody disabled has
	his place to go to (690210): to the nearest place too. The rally point is replaced, and a point that is another's; else the new one comes after the
	old. FALSE: no place at all */
Bool RA3Pathfinder::ra3PlaceExitPoint( std::vector<Coord3D> &exitPath, Bool hasRally, Object *obj, ObjectID factoryID )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	if (exitPath.empty() || ai == nullptr)
		return TRUE;
	Coord3D place = exitPath.back();
	const auto move = [&]() { return ra3G20AdjustGoal( obj, ai->getPathfindLocoProps(), &place, FALSE ); };	// (690F20)
	const Int layer = (Int)obj->getLayer() >= 2 ? (Int)obj->getLayer() : 1;
	if (!ra3PointTakes( obj, place, layer, factoryID ))
	{
		if (!move())
		{
			if (ai->ra3Ai1084())
				return TRUE;
			ai->getRA3PushState().yieldRefused = TRUE;
			const Bool found = move();
			ai->getRA3PushState().yieldRefused = FALSE;
			if (!found)
				return FALSE;
		}
		if (hasRally)
			exitPath.back() = place;
		else
			exitPath.push_back( place );
		return TRUE;
	}

	const auto inTheWay = [&]( ObjectID id ) -> Bool
	{
		const Object *u = TheGameLogic->findObjectByID( id );
		if (u == nullptr)
			return FALSE;
		if (u->isDisabled())
			return TRUE;
		const auto isHorde = []( const Object *o ) { return RA3GameObjectTemplate::of( o->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ); };
		if (!ra3UnitRuleSteps() && u != obj && (isHorde( u ) || isHorde( obj )))		// (no unit is one)
			return TRUE;
		return obj->getRelationship( u ) == ENEMIES;	// (6FB8D0)
	};
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int X = ra3G20CellOf( place.x, odd ) - n / 2, Y = ra3G20CellOf( place.y, odd ) - n / 2;
	const Int layers = ra3BridgeGate( obj, layer, TRUE ) ? 2 : 1;	// (85FD30: the ground's cells too)
	const Int most = ra3MostOnCell();
	Bool taken = FALSE;
	for (Int x = X; x < X + n && !taken; ++x)
		for (Int y = Y; y < Y + n && !taken; ++y)
			for (Int k = 0; k < layers && !taken; ++k)
			{
				const RA3Cell *cell = ra3CellL( k == 0 ? layer : 1, x, y );
				if (cell == nullptr)
					continue;
				ObjectID ids[MOST_ON_CELL];
				const Int count = ra3Goals23( this, x, y, cell->layer >= 2 ? (PathfindLayerEnum)cell->layer : LAYER_GROUND, ids, most );
				for (Int i = 0; i < count && !taken; ++i)
					taken = inTheWay( ids[i] );
			}
	if (!taken)
		return TRUE;
	if (!move())
		return FALSE;
	exitPath.back() = place;
	return TRUE;
}

Bool RA3Pathfinder::ra3G20NobodyIn( const Object *obj, Int X, Int Y, Int L ) const
{
	if (obj == nullptr || m_ra3Cells.empty())
		return FALSE;
	const Int n = ra3FootprintN( obj );
	const Bool human = (ra3SurfMask( obj ) & RA3_SURF_HUMAN) != 0;
	const RA3GameObjectTemplate &mine = RA3GameObjectTemplate::of(obj->getTemplate());
	const Bool horde = mine.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE );
	const Bool throughMen = mine.hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	for (Int i = X - n / 2; i < X - n / 2 + n; ++i)
		for (Int j = Y - n / 2; j < Y - n / 2 + n; ++j)
		{
			const RA3Cell *c = L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j );
			if (c == nullptr || c->type == 4 || c->type == 5 || c->type == 6 || (human && (c->flags & RA3_CELL_HUMAN_CLOSED) != 0))
				return FALSE;
			const PathfindLayerEnum layer = c->layer >= 2 ? (PathfindLayerEnum)c->layer : LAYER_GROUND;
			for (Int goals = 0; goals < 2; ++goals)
			{
				ObjectID ids[MOST_ON_CELL];
				RA3Pathfinder *pf = const_cast<RA3Pathfinder *>( this );
				const Int most = ra3MostOnCell();
				const Int count = goals != 0 ? ra3Goals23( pf, i, j, layer, ids, most ) : ra3UnitsInCell( pf, i, j, layer, ids, most );
				for (Int k = 0; k < count; ++k)
				{
					Object *u = ids[k] != obj->getID() ? TheGameLogic->findObjectByID( ids[k] ) : nullptr;
					if (u == nullptr || (!ra3DeadClaim() && u->isEffectivelyDead()))
						continue;
					if (goals == 0 && u == obj->getContainedBy())
						continue;
					if (!horde && RA3GameObjectTemplate::of(u->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_HORDE ))
						continue;
					if (throughMen && u->isKindOf( KINDOF_INFANTRY ))
						continue;
					if (goals != 0 && ra3SentTogether( obj, u ))
						continue;	// (6DD310)
					return FALSE;
				}
			}
		}
	return TRUE;
}

void RA3Pathfinder::ra3G20Snap3x3( const Object *obj, Coord3D *dest ) const
{
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int X = ra3G20CellOf( dest->x, odd ), Y = ra3G20CellOf( dest->y, odd );
	const Int L = ra3LayersActive() ? ra3PointLayer( *dest ) : 1;
	*dest = ra3Spot20Point( obj, X, Y, L );
	if (ra3G20Fit( obj, X, Y, L ))
		return;
	for (Int i = X - 1; i < X + 2; ++i)
		for (Int j = Y - 1; j < Y + 2; ++j)
			if (ra3G20Fit( obj, i, j, L ))
			{
				*dest = ra3Spot20Point( obj, i, j, L );
				return;
			}
	if (n / 2 != 0)
		return;
	// a unit of one cell: the first that is nobody else's place to go to; else (688680) the first where nobody else stands on it
	for (Int pass = 0; pass < 2; ++pass)
		for (Int i = X - 1; i < X + 2; ++i)
			for (Int j = Y - 1; j < Y + 2; ++j)
			{
				const RA3Cell *c = L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j );
				if (c == nullptr)
					continue;
				const PathfindLayerEnum layer = c->layer >= 2 ? (PathfindLayerEnum)c->layer : LAYER_GROUND;
				RA3Pathfinder *pf = const_cast<RA3Pathfinder *>( this );
				ObjectID goals[MOST_ON_CELL], here[MOST_ON_CELL];
				const Int most = ra3MostOnCell();
				const Int g = ra3Goals23( pf, i, j, layer, goals, most );
				const Int h = pass != 0 ? ra3UnitsInCell( pf, i, j, layer, here, most ) : 0;
				Bool taken = FALSE;
				for (Int q = 0; q < g && !taken; ++q)
				{
					if (goals[q] == obj->getID())
						continue;
					taken = pass == 0;
					for (Int k = 0; k < h && !taken; ++k)
						taken = here[k] == goals[q];
				}
				if (!taken)
				{
					*dest = ra3Spot20Point( obj, i, j, L );
					return;
				}
			}
}

// (P-B PF-08, SPOT20) Point_times20 / 68D0F0 on the 20-unit cells (R33-11, E3: 20X + 1 for an even footprint, the centre for an
// odd one) at the layer's height; on the ground a water cell (type 1 / 7) at the water's surface when that is above
// (Sample_below15: TerrainLogic::isUnderwater)
Coord3D RA3Pathfinder::ra3Spot20Point( const Object *obj, Int X, Int Y, Int L ) const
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
// structure's (4) of the ignored object 0; CB122C[type] & the bits == 0:
// 5; one that scales walls (gate +12) on a type 4 not 0x400000: 7; else 0) with Red Alert 3's surface bits (ra3SurfMask, not 0);
// else (CSE_RA3_SURFACES_OLD=1, or none given) by our surfaces, as before
Int RA3Pathfinder::ra3G20GateC( const RA3Cell *c, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, UnsignedInt ra3Surfaces ) const
{
	if (c == nullptr)
		return 1;
	if (ra3Surfaces != 0)
	{
		if ((ra3Surfaces & RA3_SURF_HUMAN) != 0 && (c->flags & RA3_CELL_HUMAN_CLOSED) != 0)
			return 2;
		if (c->type == 3 && c->layer != 1)
			return 3;
		if (c->type == 4 && c->owner != INVALID_ID && c->owner == ignore)
			return 0;
		if ((ra3CB122C( c->type ) & ra3Surfaces) == 0)
			return 5;
		// (696FC0's end, E1) one that scales walls goes over a structure only if that is a SCALEABLE_WALL
		if ((ra3Surfaces & RA3_SURF_SCALES) != 0 && c->type == 4 && (c->flags & RA3_CELL_SCALEABLE) == 0)
			return 7;
		return 0;
	}
	switch (c->type)
	{
	case 0: return (surfaces & LOCOMOTORSURFACE_GROUND) != 0 ? 0 : 1;
	case 1: case 7: return (surfaces & LOCOMOTORSURFACE_WATER) != 0 ? 0 : 1;	// (that old way: E's mapping for amphibious units)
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
void RA3Pathfinder::ra3G20Box( const Object *obj, Int n, Int X, Int Y, Bool hasP, Int pX, Int pY, UnsignedInt unitFlags,
	Bool movingToo, Bool gateCount, Bool wholeBox, ObjectID ignore, LocomotorSurfaceTypeMask surfaces, RA3G20Ctx &out, Int L,
	UnsignedInt ra3SurfOverride )
{
	out.reject = FALSE;
	out.blocked = 0;
	out.allyPassed = FALSE;
	out.enemyUncrushable = FALSE;
	out.ignore = ignore;
	const UnsignedInt surfMask = ra3SurfOverride != 0 ? ra3SurfOverride : ra3SurfMask( obj );
	// (23) CSE_RA3_G20_STARTPASS_OLD: the new cells' gate with the object (696E40); CSE_RA3_G20_PLAYABLE_OLD: a cell closed to human
	// players counts by itself too (0x40000: once there, once in the gate)
	const Bool pass23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_STARTPASS_OLD") );
	const Bool human23 = (surfMask & RA3_SURF_HUMAN) != 0 && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_PLAYABLE_OLD") );
	const Int x0 = X - n / 2, y0 = Y - n / 2, px0 = pX - n / 2, py0 = pY - n / 2;
	Real deckLess60 = 0.0f;
	// (69BBF0: 68F110, 68F1D0) both heights at the points of an odd or an even footprint. CSE_RA3_DECK60_OLD=1: in the cells' middles, as before
	const Bool ownPoints = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_DECK60_OLD") );
	if (L >= 2 && ownPoints)
		deckLess60 = ra3BridgeOfLayer( L ) != nullptr ? ra3Spot20Point( obj, X, Y, L ).z - 60.0f : -1.0e9f;
	else if (L >= 2)
	{
		Bridge *br = ra3BridgeOfLayer( L );
		Coord3D q;
		q.set( ((Real)X + 0.5f) * 20.0f, ((Real)Y + 0.5f) * 20.0f, 0.0f );
		deckLess60 = br != nullptr ? br->getBridgeHeight( &q, nullptr ) - 60.0f : -1.0e9f;
	}
	ObjectID lastSeen = INVALID_ID;	// (69C2E0, 69C160: one for the whole box)
	for (Int i = x0; i < x0 + n; ++i)
		for (Int j = y0; j < y0 + n; ++j)
		{
			const RA3Cell *c = L >= 2 ? ra3CellL( L, i, j ) : ra3Cell( i, j );
			if (c == nullptr)
			{
				out.reject = TRUE;
				return;
			}
			if (out.ignore == INVALID_ID)
				out.ignore = ra3BuildingToCrush( obj, *c );
			const Bool inP = hasP && i >= px0 && i < px0 + n && j >= py0 && j < py0 + n;
			if (L >= 2 && !inP && c->layer < 2 && deckLess60 > (ownPoints ? ra3Spot20Point( obj, i, j, 1 ).z : ra3NodeZ( i, j, 1 )))
			{
				out.reject = TRUE;	// (69BBF0: a ground cell far below the deck)
				return;
			}
			if (wholeBox || !inP)
			{
				if (c->type == 5)
					++out.blocked;
				if (human23 && (c->flags & RA3_CELL_HUMAN_CLOSED) != 0)
					++out.blocked;
				if (gateCount && (pass23 && !inP ? ra3GateObj( obj, c, out.ignore, INVALID_ID, surfaces, surfMask )
					: ra3G20GateC( c, out.ignore, surfaces, surfMask )) != 0)
					++out.blocked;
			}
			if (!inP)
			{
				RA3CellCtx u;
				u.clear();
				if (!ra3CellUnitRule( obj, i, j, c->layer >= 2 ? (PathfindLayerEnum)c->layer : LAYER_GROUND, unitFlags, movingToo, u, &lastSeen ))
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
Bool RA3Pathfinder::ra3G20Line( const Object *obj, const Coord3D &a, const Coord3D &b, Bool anySuccess, Bool pinchCheck,
	LocomotorSurfaceTypeMask surfaces, Bool *allyPassed, Int L, UnsignedInt flags, Int moving, Bool road, UnsignedInt ra3Mask )
{
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const AIUpdateInterface *ai = obj->getAI();
	ObjectID ignore = ra3UnitRuleSteps() ? ra3IgnoredNow( obj ) : ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;	// (68B140: 6F0360)
	const UnsignedInt mask = ra3Mask != 0 ? ra3Mask : ra3SurfMask( obj );
	const Int ax = ra3G20CellOf( a.x, odd ), ay = ra3G20CellOf( a.y, odd );
	const Int bx = ra3G20CellOf( b.x, odd ), by = ra3G20CellOf( b.y, odd );
	const Int dx = abs( bx - ax ), dy = abs( by - ay );
	const Bool xMajor = dx >= dy;
	const Int LL = xMajor ? dx : dy, S = xMajor ? dy : dx;
	const Int sx = ax > bx ? -1 : 1, sy = ay > by ? -1 : 1;
	Int e = 2 * S - LL, x = ax, y = ay, px = 0, py = 0;
	Bool first = TRUE, passed = FALSE;
	const Bool lineMoving = moving >= 0 ? moving != 0 : ra3LineMovingFor( obj );
	const RA3Cell *prevCell = nullptr;
	// (29; 6A01E0, 6A33E0, E1) on a bridge the footprint is looked at on every cell, its units too; only the cell's own gate is not asked again, nor a
	// friend there noted; and a line off the cells ends well where they end. CSE_RA3_LINE_DECK_OLD=1: a bridge's cell after another
	// passes unseen, off the cells is refused, as before
	const Bool deck29 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE_DECK_OLD") );
	Bool onRoad = FALSE;
	for (Int k = 0; k <= LL; ++k)
	{
		const RA3Cell *c = L >= 2 ? ra3CellL( L, x, y ) : ra3Cell( x, y );
		const Bool same = L >= 2 && prevCell != nullptr && c != nullptr && c->layer >= 2 && c->layer <= 15 && prevCell->layer == c->layer
			&& c->type == 0;
		if (deck29 && c == nullptr)
			break;
		prevCell = c;
		// (6A7400 alone, the optimizer's: 68B140's arg 8) a line that is on a road does not leave it
		if (pinchCheck && road && c != nullptr)
		{
			if ((c->flags & RA3_CELL_ROAD) != 0)
				onRoad = TRUE;
			else if (onRoad)
				return FALSE;
		}
		if (!same || deck29)
		{
			RA3G20Ctx ctx;
			// (6A01E0: ctx+20, E1) the box is looked at on the layer this very cell is of. CSE_RA3_LINE_CELL_LAYER_OLD=1: on the line's, as before
			const Int boxL = c != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE_CELL_LAYER_OLD") ) ? (c->layer >= 2 ? (Int)c->layer : 1) : L;
			ra3G20Box( obj, n, x, y, !first, px, py, flags, lineMoving, first ? anySuccess : TRUE, TRUE, ignore, surfaces, ctx, boxL, ra3Mask );
			ignore = ctx.ignore;
			if (ctx.reject || ctx.blocked != 0)
				return FALSE;
			if (pinchCheck && c != nullptr && (c->flags & RA3_CELL_PINCHED) != 0)
				return FALSE;
			if (!same && !(first && !anySuccess) && (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_STARTPASS_OLD") )	// (23)
				? ra3GateObj( obj, c, ignore, INVALID_ID, surfaces, mask ) : ra3G20GateC( c, ignore, surfaces, mask )) != 0)
				return FALSE;
			if (ctx.allyPassed && !same)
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

/// 69BB70 -> 69BAB0 -> 696FC0 (E1): the cell under the point is there and lets these surfaces through, for the human player's and what scales walls
/// too; no obstacle is let through for a unit's sake
Bool RA3Pathfinder::ra3PointOpen( const Object *obj, const Coord3D &p, Int layer, UnsignedInt surfaces ) const
{
	const Int X = (Int)(p.x * 0.050000001f), Y = (Int)(p.y * 0.050000001f);
	const Int L = (layer >= 2 && layer <= 15 && m_ra3LayersBuilt) ? layer : 1;
	const UnsignedInt mask = surfaces | (ra3SurfMask( obj ) & (RA3_SURF_HUMAN | RA3_SURF_SCALES));
	return ra3G20GateC( L >= 2 ? ra3CellL( L, X, Y ) : ra3Cell( X, Y ), INVALID_ID, 0, mask ) == 0;
}

/// 69BAB0 -> 696FC0 (E1): the cell under a point is there, on its bridge's layer if it has one, and the gate lets these surfaces through (its own
/// ignored obstacle too)
Bool RA3Pathfinder::ra3MoverCellPassable( const Object *obj, const Coord3D &p, Int layer, UnsignedInt ra3SurfaceMask ) const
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

/// 6A7B70 -> 6A7380 (E1), the line on from an arc's end: the same line as any (0x3E; a narrow cell stops it; where it starts the ground is not asked; its
/// moving friends as whoever builds the arc says), with the surfaces it is given. CSE_RA3_ARC_LINE_OLD=1: its own walk, as before: on a bridge no footprint
/// after the first, no line off the cells, a unit with NO_COLLISIONS one cell wide, cells closed to the humans and walls that cannot be scaled not known
Bool RA3Pathfinder::ra3MoverLineClear( const Object *obj, const Coord3D &a, const Coord3D &b, Int layer, UnsignedInt ra3SurfaceMask,
	Bool checkMoving )
{
	if (obj == nullptr || m_ra3Cells.empty())
		return TRUE;
	if (obj->getAI() != nullptr && ra3SurfaceMask != 0 && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ARC_LINE_OLD") ))
		return ra3G20Line( obj, a, b, FALSE, TRUE, obj->getAI()->getLocomotorSetValidSurfaces(), nullptr, layer >= 2 && layer <= 15 && m_ra3LayersBuilt ? layer : 1,
			RA3Q_FRIEND | RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO, checkMoving ? 1 : 0, FALSE,
			ra3SurfaceMask | (ra3SurfMask( obj ) & (RA3_SURF_HUMAN | RA3_SURF_SCALES)) );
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
	const UnsignedInt flags = RA3Q_FRIEND | RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO;	// 0x3E (68B140)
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

/// (70CEB0, 70CFF0, E1) what the ground at the point is to a locomotor: the type of its cell on that layer; under a structure water or clear, whatever
/// else was there; off the cells clear
Int RA3Pathfinder::ra3GroundFor( PathfindLayerEnum layer, const Coord3D &p ) const
{
	const RA3Cell *cell = ra3CellL( (Int)layer, (Int)(p.x * 0.05f), (Int)(p.y * 0.05f) );
	if (cell == nullptr)
		return RA3_TYPE_CLEAR;
	if (cell->type != RA3_TYPE_OBSTACLE)
		return cell->type;
	return TheTerrainLogic->isUnderwater( p.x, p.y ) ? RA3_TYPE_SHALLOW : RA3_TYPE_CLEAR;
}

/// 70CFF0 (E1), asked for a set it does not use now: one for that ground. (The water's depth is not looked at: 6EF430 is for the set in use)
Bool RA3Pathfinder::ra3LocomotorTemplateWorksAt( PathfindLayerEnum layer, const RA3LocomotorTemplate *lt, const Coord3D *pos ) const
{
	return lt != nullptr && pos != nullptr && (ra3CB122C( ra3GroundFor( layer, *pos ) ) & lt->getRA3Surfaces()) != 0;
}

/** 70CEB0 (E1): the first of its set for the ground it is on. Over something to crush (9) under water that one has to be for the water's depth too
	(6EF430), else the one it uses stays. None: the set's first when it uses none yet, else nullptr (73ABC0 keeps the one it uses).
	CSE_RA3_LOCO_CHOICE_OLD=1: as before (SageOldCells) */
RA3Locomotor *RA3Pathfinder::ra3ChooseBestLocomotor( const Object *obj, PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet,
	const Coord3D *pos, RA3Locomotor *curLocomotor ) const
{
	const Int count = locomotorSet != nullptr && pos != nullptr ? locomotorSet->getLocomotorCount() : 0;
	const Int ground = count > 0 ? ra3GroundFor( layer, *pos ) : 0;
	RA3Locomotor *chosen = nullptr;
	for (Int i = 0; i < count && chosen == nullptr; ++i)
	{
		RA3Locomotor *one = locomotorSet->getLocomotorAt( i );
		if (one != nullptr && (ra3CB122C( ground ) & one->getLocomotorTemplate()->getRA3Surfaces()) != 0)
			chosen = one;
	}
	if (chosen != nullptr && chosen != curLocomotor && ground == RA3_TYPE_CRUSHABLE)	// (6EF430)
	{
		Real surface = 0.0f, bottom = 0.0f;
		if (TheTerrainLogic->isUnderwater( pos->x, pos->y, &surface, &bottom ))
		{
			const Real depth = surface - bottom;
			const Int water = depth > m_ra3DeepWaterDepth ? RA3_TYPE_DEEP : depth > m_ra3WadeWaterDepth ? RA3_TYPE_SHALLOW : RA3_TYPE_CLEAR;
			if ((ra3CB122C( water ) & chosen->getLocomotorTemplate()->getRA3Surfaces()) == 0)
				chosen = curLocomotor;
		}
	}
	if (chosen == nullptr && curLocomotor == nullptr && count > 0)
		return locomotorSet->getLocomotorAt( 0 );
	return chosen;
}

Bool RA3Pathfinder::ra3ChronoTerrainKillOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_CHRONO_TERRAIN_KILL_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// CustomSageEngine (rules 4, IDA displacement package 1: 0x7A7FC0 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0 + 0x690AD0, E1 + E2)
Bool RA3Pathfinder::ra3ChronoArrivalLegal( const Object *obj ) const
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
	// (7A7FC0) 69BB70 on the layer it was just put on (7CABF0: 85FA40's); CSE_RA3_POINT_GATE_OLD=1: 85F8C0's, and what is closed to the humans and the
	// walls that cannot be scaled not looked at, as before
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_POINT_GATE_OLD") ))
	{
		if (ra3PointTakes( obj, p, (Int)layerUnder( p, FALSE ), ai->getIgnoredObstacleID() ))
			return TRUE;
		const RA3Cell *ground = ra3Cell( (Int)(p.x * 0.05f), (Int)(p.y * 0.05f) );
		return ground != nullptr && ground->type == RA3_TYPE_OBSTACLE && obj->isKindOf( KINDOF_HARVESTER );
	}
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

Bool RA3Pathfinder::ra3EjectSurfaceFifoOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_EJECT_SURFACE_FIFO_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

/// 85FB50 (E1): the highest deck over a place, whatever the place's own height; none in a broken stretch, nor one below the ground
static Int ra3TopLayer( const Coord3D &p )
{
	Real top = TheTerrainLogic->getGroundHeight( p.x, p.y );
	Int layer = 1;
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge != nullptr; bridge = bridge->getNext())
	{
		if (!bridge->isPointOnBridge( &p ))
			continue;
		const Real deck = bridge->getBridgeHeight( &p, nullptr );
		if (deck >= top)
		{
			top = deck;
			layer = (Int)bridge->getLayer();
		}
	}
	return layer;
}

// CustomSageEngine (rules 4, Allied Playtest-17 #7: 0x7D3E80 -> 0x6EAD20 -> 0x69BB70 -> 0x69BAB0 -> 0x696FC0, E1 + E2)
Bool RA3Pathfinder::ra3EjectDropCellLegal( const Object *caster, const Object *passenger, const Coord3D &dropPos ) const
{
	if (caster == nullptr || passenger == nullptr || m_ra3Cells.empty())
		return TRUE;
	// (6EAD20) one that flies under a bridge lets nobody out; nothing is let through. CSE_RA3_POINT_GATE_OLD=1: the layers by 85F8C0, and the obstacle the
	// passenger ignores is no obstacle, as before
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_POINT_GATE_OLD") ))
		return (!ra3LayersActive() || ra3TopLayer( *caster->getPosition() ) == ((Int)caster->getLayer() >= 2 ? (Int)caster->getLayer() : 1))
			&& ra3PointTakes( passenger, dropPos, ra3TopLayer( dropPos ), INVALID_ID );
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

Bool RA3Pathfinder::ra3LandingSurfaceKillOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_LANDING_SURFACE_KILL_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// CustomSageEngine (rules 4, IDA displacement package 1: 0x70CEB0 -> 0x6EF430, E1 + E2)
Bool RA3Pathfinder::ra3HasLocomotorForSurfaceAt( const Object *obj, const Coord3D *posOverride, Bool classifyPointLayer ) const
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
	// (70CEB0) one of its set for that ground; it keeps the one it has when the water over it is too deep for the one found, and without one in use the
	// first will do. CSE_RA3_LANDING_LOCO_OLD=1: none then, as before
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LANDING_LOCO_OLD") ))
		return ra3ChooseBestLocomotor( obj, classifyPointLayer ? (PathfindLayerEnum)ra3PointLayer( p ) : obj->getLayer(),
			const_cast<RA3LocomotorSet *>( &locomotorSet ), &p, const_cast<RA3Locomotor *>( ra3Ai->getRA3CurLocomotor() ) ) != nullptr;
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

Bool RA3Pathfinder::ra3CheckLandingSurfaceOrKill( Object *obj, ObjectID killerID, Bool classifyPointLayer ) const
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

Bool RA3Pathfinder::ra3TransportExitSurfOn()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_TRANSPORT_EXIT_SURF_OLD");
	return TheGlobalData->m_ra3Only && ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

// CustomSageEngine (rules 4, IDA displacement package 1: TransportContain 0x708940 + 0x68B0B0, E1 + E2)
Bool RA3Pathfinder::ra3TransportRiderCanExitAt( PathfindLayerEnum layer, const RA3Locomotor *locomotor, const Coord3D *pos ) const
{
	if (locomotor == nullptr || pos == nullptr)
		return FALSE;
	const UnsignedInt lsurf = locomotor->getLocomotorTemplate()->getRA3Surfaces();
	if (m_ra3Cells.empty() || lsurf == 0)
		return const_cast<RA3Pathfinder *>(this)->validMovementTerrain( layer, locomotor->getLegalSurfaces(), pos );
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

//-------------------------------------------------------------------------------------------------
/// 68B0B0 (E1)
Bool RA3Pathfinder::ra3MoverMayBeOver( PathfindLayerEnum layer, const Object *obj, const Coord3D &pos )
{
	const RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of( obj );
	const RA3Locomotor *loco = ai != nullptr ? ai->getRA3CurLocomotor() : nullptr;
	if (loco == nullptr)
		return FALSE;
	const UnsignedInt surfaces = loco->getRA3Surfaces();
	if (m_ra3Cells.empty() || surfaces == 0)
		return validMovementTerrain( layer, loco->getLegalSurfaces(), &pos );	// (no surfaces came with its data)
	const RA3Cell *c = ra3CellL( (Int)layer, (Int)(pos.x * 0.05f), (Int)(pos.y * 0.05f) );
	if (c == nullptr)
		return FALSE;
	return c->type == 4 || c->type == 5 || (c->layer != 1 && c->type == 0) || (surfaces & ra3CB122C( (Int)c->type )) != 0;
}

//-------------------------------------------------------------------------------------------------
/// 691500 (E1): 688400, 85F8C0, 68CDD0, 68D0F0
void RA3Pathfinder::ra3SnapToCell( const Object *obj, Coord3D *pos ) const
{
	if (m_ra3Cells.empty())
		return;
	const Bool odd = (ra3FootprintN( obj ) & 1) != 0;
	const Int L = ra3LayersActive() ? ra3PointLayer( *pos ) : 1;
	*pos = ra3Spot20Point( obj, ra3G20CellOf( pos->x, odd ), ra3G20CellOf( pos->y, odd ), L <= 15 ? L : 1 );
}

namespace RA3AI
{
Bool weaponsReachFrom( const Object *obj, const Weapon *weapon, const Coord3D &from, const Object *target, const Coord3D &at, Bool least = TRUE );	// (RA3FsmTable.cpp)
}

/// (696C30, 6AABB0 -> 804620, E1) whether it could attack from there. CSE_RA3_SPOT_ANY_SLOT_OLD=1, Command & Conquer 3's: this weapon's range alone.
/// ROUTE_END (696C30's last argument, 0): where a route has run out the least range is not asked. Before (=1): it is
static Bool attackReaches( const Object *obj, const Weapon *weapon, const Coord3D &from, const Object *target, const Coord3D &at, Bool routeEnd )
{
	const char *leastOld = CSE_LOGIC_ENV("CSE_RA3_ROUTE_END_OLD");
	const Bool least = !routeEnd || (leastOld != nullptr && leastOld[0] == '1');
	const char *old = CSE_LOGIC_ENV("CSE_RA3_SPOT_ANY_SLOT_OLD");
	if (Sage::tiberiumGame() || (old != nullptr && old[0] == '1'))
		return weapon->isGoalPosWithinAttackRange( obj, &from, target, &at );
	return RA3AI::weaponsReachFrom( obj, weapon, from, target, at, least );
}

//-------------------------------------------------------------------------------------------------
/** 690F20 (E1) with a weapon given (786C80, for an aircraft's place to attack from): the asked point's cell, else 68D810's laps round it
	(as ra3AirGoalSpread's: the nearest of a whole lap, the first of equals, MaxCellsAdjustToNearestValidCell cells). A cell will do
	(6B1AD0) when 6B1A30 takes it and the weapons reach from its point (804620):
	* 6B0180: not one of a cliff, unless for a KindOf AIRCRAFT; for a player not a computer the footprint inside the logical map; no
	  other's aircraft goal in the footprint (6A6E40's way for a 6D9430: nothing else on the ground counts); then, unless for a KindOf
	  AIRCRAFT, the footprint on the point's layer, not 100 above or below the asked place, and a way there as 690F20's other goals;
	* 804620: any of its weapons. At a place and not an object the original measures to the cell's own point, not to the place: any
	  cell will do for a weapon without a least range and none for one with it (its own mistake, kept) */
Bool RA3Pathfinder::ra3AdjustAttackSpot( Object *obj, const Weapon *weapon, const Object *target, Coord3D *dest )
{
	if (obj == nullptr || weapon == nullptr || dest == nullptr || m_ra3Cells.empty())
		return FALSE;
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const Int below = n / 2, above = n / 2 + (odd ? 1 : 0);
	const Int pointLayer = ra3LayersActive() ? ra3PointLayer( *dest ) : 1;
	const Int L = pointLayer <= 15 ? pointLayer : 1;
	const Bool aircraft = obj->isKindOf( KINDOF_AIRCRAFT );
	const Bool human = !(obj->getControllingPlayer() != nullptr && obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER);
	const Real askedZ = TheTerrainLogic->getLayerHeight( dest->x, dest->y, L >= 2 ? (PathfindLayerEnum)L : LAYER_GROUND );
	const RA3PlayableCells playable;
	const Bool edge20 = ra3PlaceEdgeOn();
	Int hx0, hy0, hx1, hy1;
	const Bool boxed = edge20 && ra3HumanCells( obj, hx0, hy0, hx1, hy1 );	// (6A6E40: the whole footprint, for a human's alone)
	Coord3D last = *dest;	// (the record's +48: the asked point, then the last cell that passed 6B0180)
	auto reach = [&]( const Coord3D &a, const Coord3D &b ) -> Bool
	{
		return ra3FindChainReached( ra3PointFindChain( obj, a, b, nullptr, INVALID_ID ), obj );
	};
	auto fits = [&]( Int X, Int Y ) -> Bool
	{
		const RA3Cell *c = ra3CellL( L, X, Y );
		if (c == nullptr || (!aircraft && c->type == 2))
			return FALSE;
		if (edge20 && ((human && !playable.has( X, Y ))
			|| (boxed && (X - below < hx0 || Y - below < hy0 || X + above > hx1 || Y + above > hy1))))
			return FALSE;
		if (!edge20 && human && (2 * (X - below) < m_logicalExtent.lo.x || 2 * (Y - below) < m_logicalExtent.lo.y
			|| 2 * (X + above) + 1 > m_logicalExtent.hi.x || 2 * (Y + above) + 1 > m_logicalExtent.hi.y))
			return FALSE;
		for (Int i = X - below; i < X + above; ++i)
			for (Int j = Y - below; j < Y + above; ++j)
			{
				const RA3Cell *b = ra3CellL( L, i, j );
				if (b == nullptr || (!aircraft && b->layer != L))
					return FALSE;
				if (claimsOn())
				{
					if (claimedByOther( L, i, j, CLAIM_AIR_GOAL, obj ))
						return FALSE;
					continue;
				}
				if (!oldAirSpotFree( obj, i, j ))
					return FALSE;
			}
		const Coord3D p = ra3Spot20Point( obj, X, Y, c->layer );
		if (!aircraft)
		{
			if (askedZ > 0.0f && fabs( p.z - askedZ ) > 100.0f)
				return FALSE;
			const Coord3D &own = *obj->getPosition();
			if (!reach( own, p ) && (reach( own, last ) || !reach( last, p )))
				return FALSE;
		}
		last = p;
		return RA3AI::weaponsReachFrom( obj, weapon, ra3Spot20Point( obj, X, Y, 1 ), target, target != nullptr ? *target->getPosition() : last );
	};
	const Int sX = ra3G20CellOf( dest->x, odd ), sY = ra3G20CellOf( dest->y, odd );
	Int X = sX, Y = sY;
	Bool found = fits( sX, sY );
	static const Int dirX[4] = { 1, 0, -1, 0 };
	static const Int dirY[4] = { 0, 1, 0, -1 };
	Int budget = SagePathfindSettings::get().m_maxCellsAdjustToNearestValidCell, dx = 0, dy = 0;
	for (Int step = 1; !found && budget > 0; step += 2)
	{
		budget -= 2 + 4 * step;
		Int best = 0;
		for (Int run = 0; run < 4; ++run)
		{
			const Int len = run < 2 ? step : step + 1;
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
		found = best != 0;
	}
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[airspot] f%u %u: asked %.2f %.2f -> cell %d %d (%+d %+d)%s\n", TheGameLogic->getFrame(), (unsigned)obj->getID(),
			dest->x, dest->y, X, Y, X - sX, Y - sY, found ? "" : " none" );
	if (found)
		*dest = ra3Spot20Point( obj, X, Y, L );
	return found;
}

// (6ADDD0, A 4.1 / 4.2) the window walk over the nodes v (mode 0: the path's nodes; ring 2: its optimized chain) from the
// anchor: a window of W nodes after the anchor's reach, the furthest first; each pair tested once (memo; a test of an empty
// place counts too); 100 tests in all; a hit: opt[anchor] = it, anySuccess for good, the anchor stays and the window moves
// on past it; a window with no hit: the anchor is the window's head. Returns the last anchor
Int RA3Pathfinder::ra3G20Window( const Object *obj, const std::vector<PathNode *> &v, Int anchor, Int W, Bool anySuccess, Path *path,
	LocomotorSurfaceTypeMask surfaces, std::vector<Int> &opt, Bool *toTheEnd )
{
	const Int N = (Int)v.size();
	std::map<std::pair<Int, Int>, Int> memo;	// 0 no, 1 yes, 2 yes and a friend let through
	const Bool lineOld = ra3LineWalkOld();
	const Bool emptyOnce = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_WINDOW_EMPTY_OLD") );
	Int tests = 0;
	// (P-D PF-07 (2); 6A9DE0, r31_results_B_p1.md 31.1.7 (2), E1 + E2) the layers on and CSE_RA3_G20_NODE_LAYER_OLD unset:
	// per anchor run = qL = its layer, win its window's number (from 1); a test (not a memo's): not optimizable -> no; a
	// bridge layer (2..15) on one side of cand / run only -> no (run kept); else the line on qL; run a bridge's: past window 3
	// cand's node before it (+4) must be on run; run the ground's (or >= 17) and cand's layer not run: qL = run = it, past
	// window 3 no; then run = cand's layer. (Its "r > 5 at the path's end: |dir . direction| >= 0.9" is for the walk from the end back, 6B0A30 with its
	// block's +19 set: an ATTACK request's +81, which 7874BA alone gives, and gives as 0, E2. Never reached)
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
				// (its memo is by the two nodes: the places past the last one are all the same one, one test an anchor.)
				// CSE_RA3_WINDOW_EMPTY_OLD=1: each its own, so the 100 tests end sooner
				const std::pair<Int, Int> key( anchor, emptyOnce && cand > N ? N : cand );
				std::map<std::pair<Int, Int>, Int>::const_iterator it = memo.find( key );
				Int r;
				if (it != memo.end())
					r = it->second;
				else
				{
					Bool ap = FALSE, ok = FALSE;
					// (e6_r30; r30 A B6 8; CSE_RA3_G20_NODE_LAYER_OLD=1, not nodeRules (6A9DE0): ours) two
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
		{
			if (toTheEnd != nullptr)
				*toTheEnd = TRUE;	// (linked to the last node: no window's head left)
			break;
		}
		anchor = reach;
	}
	return anchor;
}

// (6ADDD0 mode 0) the path's nodes from the head, a window of 4; the rest: next
void RA3Pathfinder::ra3G20Optimize( const Object *obj, Path *path, LocomotorSurfaceTypeMask surfaces )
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

// (A 4.2, 69D770 / 698960 / 695BE0 / 6B45F0 / 6B1F50 / 6ADDD0 mode 1; CSE_RA3_RING2_OLD=1: not done) ring 2: each frame after
// the queue, at most 2 of the units on a whole 20-unit path that moved since the last frame (CSE_RA3_RING2_CURSOR_OLD=1 and
// Command & Conquer 3; else 695BE0's queue: each move step puts its unit in, within the frame's cell budget): the chain's segment the unit is on (the
// nearest to it) keeps its two nodes (not optimizable); from its far node (or where the last run stopped, if later) the
// window walk over the optimized chain with a window of 12, anySuccess from FALSE; lines may flag the path (no scan); no
// link changed: done. The push log: "[g20] ... ring2"
void RA3Pathfinder::ra3Ring2Run()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_RING2_OLD") && CSE_LOGIC_ENV("CSE_RA3_RING2_OLD")[0] == '1';	// (P0-7: CSE_LOGIC_ENV)
	if (old || ra3Grid20Old())
	{
		m_ra3Ring2.clear();
		return;
	}
	Int ran = 0;
	// (the four-switch package B; r32 B R32-09, E1: 6B45F0 gp27.c 11890) ring 2 under the batch's budget: ">= 2000" stops it
	// (as ring 1); CSE_RA3_PF_GATE_OLD=1 (or CSE_RA3_PF_BUDGET_OLD=1): not shared, as before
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
			// (6B45F0, E1) an object, its AI and a path are all it asks: one that is dying still takes its turn of the two.
			// CSE_RA3_RING2_DYING_OLD=1: passed over, as before
			Path *path = ai != nullptr && (!obj->isEffectivelyDead() || ra3Search23( CSE_LOGIC_ENV("CSE_RA3_RING2_DYING_OLD") )) ? ai->getPath() : nullptr;
			if (path == nullptr || path->getFirstNode() == nullptr)
				continue;
			++ran;
			// 6B1F50: the cursor's node and its next keep their link (+0x1C cleared), then the window walk (6ADDD0, 12, mode 1; 689D50, E1: from
			// the node after them, or where the last window ended (+0x18) if later; that one gone: a new walk, +0x1D cleared)
			const Bool walkOld = !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_RING2_WALK_OLD") );
			std::vector<PathNode *> v;
			for (PathNode *p = path->getFirstNode(); p != nullptr; p = p->getNextOptimized())
				v.push_back( p );
			const Int N = (Int)v.size();
			Bool changed = FALSE;
			Int a = -1;
			if (!walkOld && N >= 2)
			{
				RA3Path *way = RA3Path::of(path);
				Int s = 0, from = -1;
				for (Int i = 0; i < N; ++i)
				{
					if (v[i] == way->ra3CursorNode())
						s = i;
					if (v[i] == way->ra3Ring2From())
						from = i;
				}
				v[s]->setCanOptimize( FALSE );
				if (s + 1 < N)
					v[s + 1]->setCanOptimize( FALSE );
				a = from > s + 1 ? from : s + 1;
				changed = from >= 0 && way->ra3Ring2Changed();
				if (a < N)
				{
					std::vector<Int> opt( N, -1 );
					Bool toTheEnd = FALSE;
					const LatchRestore<ObjectID> moving56( m_ra3LineMovingId,
						way->ra3LineMoving() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE56_KEEP_OLD") ) ? id : m_ra3LineMovingId );
					const Int last = ra3G20Window( obj, v, a, 12, FALSE, path, ai->getLocomotorSetValidSurfaces(), opt, &toTheEnd );
					for (Int i = 0; i < N; ++i)
						if (opt[i] > i + 1)
						{
							v[i]->setNextOptimized( v[opt[i]] );
							changed = TRUE;
						}
					if (!toTheEnd)
					{
						way->ra3SetRing2Changed( changed );
						way->ra3SetRing2From( v[last]->getNextOptimized() );
						if (way->ra3Ring2From() != nullptr)
							changed = TRUE;	// (more of it to look at: not done)
					}
				}
			}
			else if (N >= 3)
			{
				Int s = 0;
				for (Int i = 0; i < N; ++i)
					if (v[i] == RA3Path::of(path)->ra3CursorNode())
						s = i;
				if (s + 1 < N)
				{
					v[s]->setCanOptimize( FALSE );
					v[s + 1]->setCanOptimize( FALSE );
					a = s + 1;
					for (Int i = s + 2; i < N && RA3Path::of(path)->ra3Ring2From() != nullptr; ++i)
						if (v[i] == RA3Path::of(path)->ra3Ring2From())
							a = i;
					std::vector<Int> opt( N, -1 );
					const Int last = ra3G20Window( obj, v, a, 12, FALSE, path, ai->getLocomotorSetValidSurfaces(), opt );
					for (Int i = 0; i < N; ++i)
						if (opt[i] > i + 1)
						{
							v[i]->setNextOptimized( v[opt[i]] );
							changed = TRUE;
						}
					RA3Path::of(path)->ra3SetRing2From( v[last]->getNextOptimized() );
				}
			}
			if (!changed)
				RA3Path::of(path)->ra3SetRing2Done();	// (path +0x1E: no more pushes)
			RA3Path::of(path)->ra3ResetCursor();	// (6B1F50: the head, t 0, then 69D770 with the unit's position)
			RA3Path::of(path)->ra3UpdateCursor( *obj->getPosition(), TRUE );
			RA3Path::of(path)->ra3NoteChanged();	// (P-D PF-04) its chain and cursor: the mover takes them again (RA3Mover::ra3Resync)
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
			RA3Path::of(r.path)->ra3NoteChanged();	// (P-D PF-04)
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
// CustomSageEngine (e6_r30; IDA round 30 A B7, _p1 30.1.4, E1 + E3: the trace's crossing, the route search's pops (52, 209) (55, 207)
// (50, 196) (47, 162) ..., 6A6520's four points (50, 196) L1 g 168, (49, 184) L2 292, (48, 173) L2 406, (47, 162) L1 520;
// onto the bridge: 6AB7B0 at once, no points; off it: the start on layer 2, its points' parent the start, g 74 / 188) the
// bridges and the zones in the route searches (both: E4's and r29's):
// - a node's zone (6AE570): the ground's 68C950 level 0 (ZONE: the zones; CSE_RA3_ZONE_OLD=1 E4's regions), a bridge's layer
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
struct RA3Pathfinder::RA3RouteBridgeCtx
{
	std::map<Int, RA3Pathfinder::RA3RouteNode> *nodes;
	std::vector<RA3Pathfinder::RA3RouteHeap> *heap;
	std::set<Int> *closed;
	Int W, WH, gX, gY, gL, cls, s200;
	Bool zoneOn, layersOn, log;
	std::function<Int( Int, Int )> region;
	ObjectID who;
	Bool liveF = FALSE;	// (B4 item 1: ra3HeapLiveFOn, the route search R29's)
	Bool human = FALSE;	// (S+49) the unit's player is one: not through what is closed to them
};

Bool RA3Pathfinder::ra3RouteSuccess( RA3RouteBridgeCtx &b, Int key, Int &count )
{
	const Int X = m_ra3X0 + (key % b.WH) % b.W, Y = m_ra3Y0 + (key % b.WH) / b.W, L = key / b.WH + 1;
	const Int bx = X / 16, by = Y / 16;
	auto zoneAt = [&]( Int x, Int y ) -> Int { return b.zoneOn ? ra3Zone0( b.cls, x, y, b.human ) : b.region( x, y ); };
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
				portal = br == nullptr || RA3Bridge::of(br)->ra3Gaps().empty();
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
		if (br != nullptr && !RA3Bridge::of(br)->ra3Gaps().empty())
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

void RA3Pathfinder::ra3RoutePlace( RA3RouteBridgeCtx &b, Int fx, Int fy, Int nx, Int ny, Int k, Int parent, Int flag, Int &count )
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
// CustomSageEngine (e4_r28; IDA round 27 A 1 (4) / section 8 2.5, round 28 A section 4; E1: 6AB980 / 6A6770 gp27.c 7271-7660, 693C20
// 2933-2983, 691730 2984-3083, 68C0C0 7219-7270; E3: trace 20261111T215126Z f24667, the hierarchical search's pops (263, 114)
// g0 f248 -> (263, 111) g30 f260 -> (272, 103) g152 f260, the NORMAL search's last pop f 325 = g 330 - 5) the corridor:
// before the NORMAL search a hierarchical one on blocks of 16 x 16 of Red Alert 3's cells (C18AC0): a node is a cell; its
// expansion looks at its block's four edges (left, right, bottom, top), along each from the edge's middle (block + 7) by
// 0, +1, -1, +2, -2 ... (16 cells on the upright edges, 14 on the others), and pushes the cell across the edge (one a region
// an expansion), g = the parent's + 10 max + 4 min between the two, f = g + the same to the goal; a node in the goal's
// block popped: done. The route: the goal's cell, then that node back to the start (goal first). This one is ours, for
// CSE_RA3_ROUTE_RESUME_OLD=1 alone (the original's, 6AB980 with 68CD90's zones: ra3G20RouteR29): a block's regions are the 4-connected parts of its cells the unit may stand on
// (ra3G20Gate), numbered from 1 in the order of their first cell (row by row); an edge cell counts for the node only in the
// node's own region (6A6770's 7), and the region across is joined where an open cell meets an open cell (e4_r28: one region
// a block let the route cross a wall inside a block, f10d hiercap). At most 500 pushes (+0x44, as the NORMAL search's) a
// request. Cut (e4_r28; r25 C b4's reading, as HEAD's hierarchical search on our cells: 6ABD90 / 6AB380 / 6AB630): its
// lists kept for the unit (who) and resumed by its extend toward the same goal cell (extend: the request's +164 / +168 go
// on), from the start it had; the route meanwhile from the best node (the least distance to the goal) back to the
// start, and cut set (the extend at once, 6D9200: ra3TakeHierCut). A route found is kept too: the extends of the request
// take it (6A2350: no hierarchical search while the request has its route, +164); a new request searches afresh.
// (e5_r29) The default (CSE_RA3_ROUTE_RESUME_OLD unset / 1); =0 the original's, ra3G20RouteR29 below
void RA3Pathfinder::ra3G20Route( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
	ObjectID ignore, std::vector<RA3RoutePt> &route, Bool &cut, Int sL, Int gL )
{
	route.clear();
	cut = FALSE;
	const Bool resumeOn = TRUE;	// (e5_r29: run by default, CSE_RA3_ROUTE_RESUME_OLD unset / 1: E4's, with its resume as HEAD's)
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
		const char *hl = getenv( "CSE_RA3_G20_HPOPLOG" );	// (diagnosis only: prints)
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
// CustomSageEngine (e5_r29; IDA round 29 A 29.1.1, E1 + E2: 6AB980 gp27.c 7271-7518 (6AB986-6AB9D9), 6A6770 7521-7616, 6ABD90
// mx27.c 5777-5893 (6ABDFB-6ABE0D), 6AB380 / 6AB630 / 696CF0 / 6A69E0 ar28.c 3034-3363, 6B4830 gp27.c 11243-11382
// (6B48C5-6B4A67), 696950 3183-3215, 68AA70 / 6A6180 hp29.c 1027-1059) the hierarchical route search as the original's:
// - the request (ours: by the unit who asked; a new request drops what it had) keeps its route (+164), its +169 (1 at
//   first: 69D630), +181 (1; 0 when its start's cell is of type 4: 696CF0, no search) and its record (+196: the lists and
//   the best node). Its extend (6B4830: extend, the same goal cell) runs the search again (v8 = +183 || !+181 || +169;
//   +183 is S+108's: 0, written by its constructor alone, 69B4DB) from the record (+148), else takes the request's route
//   (and the record goes: N+196 is 0);
// - a search: from its own start (an extend's: the unit where it is; 696CF0: the start's cell of type 4 or the goal's
//   cell: no search, no route, +169 = 1); a start not in its lists pushed (6AA8E0: g 0, f = h); a count from 0, cap 500
//   x AI+396; each pop closed (696950); in the goal's block: found (6AE570: its region the
//   goal's, 68CD90, or by a bridge, 6AB7B0: ra3RouteSuccess); else 6AB980: count >= cap with a best node 17 cells or more
//   from the start ((dx^2 + dy^2) >= 289): cut (S+220); else the best node (every node expanded, the start too:
//   (goal - node)^2 < S+216, 1.0e6 at first, strictly), then its four edges with no cap of their own; an edge cell in a
//   list, open or closed, is passed over (but for the start's expansion) and closed when looked at (not 7 / 8, not in a list); the
//   node's own cell ends its whole edge (test16_9's g1 needs both: CSE_RA3_EDGE_OPEN_OLD, CSE_RA3_EDGE_STOP_OLD); 6A6770: the
//   cell across off the cells or in a list (open or closed): 2; else counted; then 7 (the edge cell not in the node's
//   region), 6 (its region pushed this expansion: the cell across closed), 1 (not connected: closed), else pushed (g =
//   the parent's + 10 max + 4 min, f = g + the same to the goal; 8 in the goal's block) and its region noted (16 at most);
// - found: the route (the goal's cell, then the node back: 6A69E0), +169 = 0, the record gone; cut: the route to the
//   best node, +169 = 1, the record kept, the extend at once (6D9200: cut, ring 1); the lists out: the route to the best
//   node, +169 = 0, the record kept; no best node: +169 = 0, no route;
// - the count goes into the frame's budget (69B5E0: req+192).
// The regions are the zones (68CD90; ra3Zone0), 689130 RA3ZoneMap::linked. What the search changes in the request is taken back by
// findPath when an extend gives no path. E4's regions only with CSE_RA3_ZONE_OLD=1.
//-------------------------------------------------------------------------------------------------
/// 6AB980 / 6A6770: from a cell the unit may not stand on, too, only through edge cells of that cell's zone
static Bool ra3RouteStartOld()
{
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ROUTE_START_OLD") );
}
/// 6A8AB0 (6A8B09, cvttss2si): the last column a human's unit gets is trunc(x / 20) - 1
static Bool ra3RoutePlayRectOld()
{
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ROUTE_PLAYRECT_OLD") );
}
/// 696CF0, 68DAF0: a structure's cell is one whoever's it is, the object the unit goes to or comes out of too
static Bool ra3RouteOwnStructOld()
{
	return !RA3Pathfinder::ra3Rules4Game() || Sage::tiberiumGame() || ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ROUTE_OWN_STRUCT_OLD") );
}

void RA3Pathfinder::ra3G20RouteR29( ObjectID who, Bool extend, Int sX, Int sY, Int gX, Int gY, LocomotorSurfaceTypeMask surfaces,
	ObjectID ignore, std::vector<RA3RoutePt> &route, RA3RouteOut &out, Int sL, Int gL )
{
	route.clear();
	out.cut = FALSE;
	out.ranV8 = FALSE;
	out.r181 = TRUE;
	out.ranOut = FALSE;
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
	const Bool ignoreRouteFix = ra3RouteOwnStructOld() && ra3Rules4Game() && ignore != INVALID_ID &&
		!(CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD")[0] == '1');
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
	// (6AB630 runs: an extend's old path cut after its cursor's next node, 69DB00) one whose route is not there any more (a loaded game's) too: 6AB630
	// asks for an old path alone. CSE_RA3_EXTEND_CUT_OLD=1: not cut then, as before
	out.ranV8 = v8 || (extend && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_EXTEND_CUT_OLD") ));
	// (e10_perf; IDA r28 ar28.c 3127-3170, r29 hp29.c 692C40 / 68DAF0, r25 C; E1) 6AB380: the goal's cell (its layer's) of type 4:
	// from the goal point toward the start point (this+20; both to cells truncated, CB11F4 0.05) along 68DAF0's Bresenham the
	// first cell not of type 4 (none off the cells; one of type 2 ends it with none); none: the same toward the goal +160 in x,
	// -160 in x, +160 in y, -160 in y; found: the goal to that cell (Point_times20), else as it was. Only with the four route
	// switches new (ra3FourRouteNew); CSE_RA3_ROUTE_GOAL4_OLD=1: never, as before. (The ai6v6 game: units with a building as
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
			// (69B5E0 asks 6AB380 before 696CF0, E1) moved to the very cell the unit is on: no search, as for any goal there.
			// CSE_RA3_ROUTE_GOAL_HERE_OLD=1: a route of that one cell, as before
			if (got && sX == gX && sY == gY && sL == gL && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ROUTE_GOAL_HERE_OLD") ))
			{
				R.r169 = TRUE;
				R.route.clear();
				R.hasRecord = FALSE;
				R.nodes.clear();
				R.heap.clear();
				R.closed.clear();
				out.ranV8 = FALSE;
				return;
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
			pX1 = (ra3RoutePlayRectOld() ? (Int)ceilf( ext.hi.x * 0.05f ) : (Int)(ext.hi.x * 0.05f)) - 1;
			pY1 = (ra3RoutePlayRectOld() ? (Int)ceilf( ext.hi.y * 0.05f ) : (Int)(ext.hi.y * 0.05f)) - 1;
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
	// (68A720, E1: 500 x AI+396, for this search too) an attack's may be more. CSE_RA3_ATTACK_ROUTE_CAP_OLD=1: 500 always, as before
	const Int cap = (Int)(500 * (m_ra3Attack != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_ROUTE_CAP_OLD") ) ? m_ra3Attack->cap : 1.0f));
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
	const Bool human = (rsurf & RA3_SURF_HUMAN) != 0;	// (only while something is closed to them: else the same zones)
	bctx.human = human;
	bctx.s200 = gL >= 2 ? (zoneOn ? gL - 2 : -gL) : (zoneOn ? ra3Zone0( cls, gX, gY, human ) : regionAt( gX, gY ));
	{
		const char *hl = getenv( "CSE_RA3_G20_HPOPLOG" );	// (diagnosis only: prints)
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
		const Int curZone = cL >= 2 ? cL - 2 : (zoneOn ? ra3Zone0( cls, cX, cY, human ) : 0);	// (e6_r30, ZONE)
		const Bool startExc = cur == sIdx && cL == 1 && ra3RouteStartOld() && !open( cX, cY );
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
				// (the edge-loop package, CSE_RA3_EDGE_STOP_OLD; R33-01, E2: 6ABC53 / 6ABC59 the edge cell is the node's own, 6ABC69
				// not the start -> 6ABD5B / 6ABD65, the side + 1; E3: r33sim's F2 4th pop counts 155 with it, the original's 155, ours 161
				// without) the expanded node's own cell ends this whole edge (the start's goes on). =1: only that cell skipped, as before
				if (eIdx == cur && !isStart)
				{
					if (edgeStop)
						break;
					continue;
				}
				// (the edge-loop package, CSE_RA3_EDGE_OPEN_OLD; R33-05, E2: 6A6180 sets +21 = 2 on the node it pushes (6A618F; the
				// start 6AA919, the seeds 6A61A0, the resume 6A6C30 too), 6ABC6F-6ABC83 skip an edge cell whose +21 != 0, the start's
				// expansion excepted; E3: the original's route searches of F2 983, T6 998 / 1035 and test19-1 983 all pop (63,87) at
				// their 7th-9th pop, a node pushed earlier and an edge cell of a later expansion) a node in a list (open too) is no edge
				// cell: skipped, not closed, not counted. =1: only a closed one skipped, as before
				if ((closed.count( eIdx ) != 0 || (edgeOpen && nodes.count( eIdx ) != 0)) && !isStart)
					continue;
				// (B4 item 4, CSE_RA3_EDGE_PLAYABLE_OLD; E2 6ABC89-6ABCDA) a human player's unit: an edge cell outside the playable
				// rectangle is closed (not in a list), not counted, the next cell (see ra3EdgePlayableOn)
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
					const Int region = zoneOn ? ra3Zone0( cls, ax, ay, human ) : regionAt( ax, ay );
					Bool seen = FALSE;
					for (Int q = 0; q < nRegions; ++q)
						if (regions[q] == region)
							seen = TRUE;
					const Bool edgeIn = zoneOn ? (startExc ? open( x, y ) : ra3Zone0( cls, x, y, human ) == curZone)
						: (curRegion != 0 ? regionAt( x, y ) == curRegion : open( x, y ));
					if (!edgeIn)
						r = 7;
					else if (seen)
					{
						closed.insert( aIdx );	// (68AA70)
						r = 6;
					}
					else if (zoneOn ? (zoneLink ? !(m_ra3ZoneMap.isBuilt() ? m_ra3ZoneMap.linked( cls, ra3Cell( x, y )->zone, ra3Cell( ax, ay )->zone, human )
							: ra3Link689130( cls, ra3Cell( x, y ), ra3Cell( ax, ay ) )) : !open( ax, ay ))
						: region == 0)	// ((B4 item 2) 689130, CSE_RA3_ZONE_LINK_OLD)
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
				// (the edge-loop package, CSE_RA3_EDGE_STARTLIST_OLD; R33-05, E2 6ABD13-6ABD1D: the edge cell is closed only when its
				// +21 == 0 and +0x1C == 0) only the start's expansion gets here with an edge cell in a list (the others skipped it above,
				// with CSE_RA3_EDGE_OPEN_OLD unset): it stays as it is. =1: closed, as before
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
		out.ranOut = !cut;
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
	auto reg0 = [&]( Int x, Int y ) -> Int { return zoneOn ? ra3Zone0( cls, x, y, human ) : regionAt( x, y ); };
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
static double ra3RouteDist( const std::vector<RA3Pathfinder::RA3RoutePt> &r, Int X, Int Y, UnsignedShort &prog,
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
static UnsignedShort ra3RouteStartProg( const std::vector<RA3Pathfinder::RA3RoutePt> &r, Int X, Int Y, Bool zOn = FALSE, Real z = 0.0f )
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

//-------------------------------------------------------------------------------------------------
Bool RA3Pathfinder::ra3RouteLookedFor( ObjectID id ) const
{
	const std::map<ObjectID, RA3RouteSave>::const_iterator kept = m_ra3RouteSaved.find( id );
	return kept == m_ra3RouteSaved.end() || kept->second.r181;
}

//-------------------------------------------------------------------------------------------------
Int RA3Pathfinder::ra3RouteCost( const std::vector<RA3RoutePt> &route, Int X, Int Y, Bool hasParent, UnsignedShort parentProg, UnsignedShort &prog, Bool exact )
{
	prog = parentProg;
	Int add = 0;
	if (route.size() >= 2)
	{
		// ((B4 item 3) exact: d unrounded, tmp a float against 3.0f; else d rounded to float, the test in double, as before)
		const double d = exact ? ra3RouteDist( route, X, Y, prog ) : (double)(Real)ra3RouteDist( route, X, Y, prog );
		double t = d;
		Real tmp = (Real)d;
		if (d > 10.0)
		{
			t = d - 10.0;
			tmp = (Real)(d - 10.0);
			add = (Int)(long long)((d - 10.0) * 100.0);
		}
		if ((exact ? tmp <= 3.0f : t <= 3.0) && hasParent && parentProg < prog)
			add -= 5;
	}
	return add;
}

//-------------------------------------------------------------------------------------------------
/// how high it looks for the route's points: at the cell's height (68D0F0), in whole units for the one the search begins in (68F510, 6AA8E0, E2), as it is for
/// the one of an old path's cursor (6A61A0: 6A620F writes over the height of the cursor's own point, E2). CSE_RA3_ROUTE_START_HEIGHT_OLD=1: never in whole
/// units, as before
UnsignedShort RA3Pathfinder::ra3RouteStart( const std::vector<RA3RoutePt> &route, Int X, Int Y, Int L, Bool ofCursor ) const
{
	const Bool zOn = ra3LayersActive() || ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_HEIGHTS_OLD") );
	if (zOn && !ofCursor && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ROUTE_START_HEIGHT_OLD") ))
		return ra3RouteStartProg( route, X, Y, zOn, (Real)(Int)ra3NodeZ( X, Y, L ) );
	return ra3RouteStartProg( route, X, Y, zOn, zOn ? ra3NodeZ( X, Y, L ) : 0.0f );
}

//-------------------------------------------------------------------------------------------------
void RA3Pathfinder::ra3RouteFor( const Object *obj, const Coord3D &from, const Coord3D &to, Int sX, Int sY, Int sL, Int gX, Int gY, Int gL,
	std::vector<RA3RoutePt> &route, RA3RouteOut &out )
{
	route.clear();
	out.cut = out.ranV8 = FALSE;
	out.r181 = TRUE;
	if (ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CORRIDOR_OLD") ) || ra3RouteResumeOld())
		return;
	m_ra3RouteFrom = from;
	m_ra3RouteTo = to;
	ra3G20RouteR29( obj->getID(), m_ra3SeedPath != nullptr, sX, sY, gX, gY, obj->getAI()->getLocomotorSetValidSurfaces(), obj->getAI()->getIgnoredObstacleID(),
		route, out, sL, gL );
	if (!ra3LayersActive() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_HEIGHTS_OLD") ))
		for (size_t q = 0; q < route.size(); ++q)
			route[q].z = ra3NodeZ( route[q].x, route[q].y, 1 );
	if (out.cut)
		m_ra3HierCutFor = obj->getID();
}

// (6AA960, A 2) the NORMAL search on Red Alert 3's cells, then its path (69A070) and the optimizer (mode 0)
Path *RA3Pathfinder::ra3Grid20Search( Object *obj, LocomotorSurfaceTypeMask surfaces, const Coord3D *from, const Coord3D *to,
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
	// (6B1820, 68F480: 68CC50, E1) the first step of every search: a place off the cells is brought to their edge, along the line between the
	// two. CSE_RA3_SEARCH_CLIP_OLD=1: no search from or to such a one, as before
	Coord3D fromIn = *from, toIn = *to;
	// (68ACA0, E1) to the map's very corner there is no NORMAL search, only its route's. CSE_RA3_SEARCH_NOWHERE_OLD=1: as to any place, as before
	const Bool nowhere = to->x == 0.0f && to->y == 0.0f && m_ra3Attack == nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SEARCH_NOWHERE_OLD") );
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SEARCH_CLIP_OLD") ))
	{
		ra3Clip68CC50( fromIn, toIn );
		from = &fromIn;
		to = &toIn;
	}
	// (696880: 68CF10, E2) an even footprint within half a cell of the far edge starts in the last cell. CSE_RA3_SEARCH_START_EDGE_OLD=1: no search, as before
	const Bool startIn = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SEARCH_START_EDGE_OLD") );
	const auto startCell = [&]( Real v, Int least, Int most ) -> Int { const Int c = ra3G20CellOf( v, odd ); return startIn ? std::max( least, std::min( most, c ) ) : c; };
	const Int sX = startCell( from->x, m_ra3X0, m_ra3X1 ), sY = startCell( from->y, m_ra3Y0, m_ra3Y1 );
	Int gX = odd ? (Int)(to->x * 0.05f) : (Int)((to->x + 10.0f) * 0.05f);
	Int gY = odd ? (Int)(to->y * 0.05f) : (Int)((to->y + 10.0f) * 0.05f);
	if (!ra3In( sX, sY ) || !ra3In( gX, gY ))
		return nullptr;
	Coord3D toG = *to;	// (e10_perf: 6B1820 may back it off, below)
	// CustomSageEngine (e6_r30; IDA round 30 A B6 1-2, _p1 30.1.3 (4)-(5)) the bridges' layers (ra3LayersActive; CSE_RA3_G20_LAYERS_OLD=1:
	// none): a node of layer L at (X, Y) is key (L - 1) x W x H + the ground's index, only where 544720 + 693DE0's cell is of
	// layer L (the layer's sub-grid cell, not 5); every neighbour on the node's own layer. The start's and the goal's layers by
	// 85F8C0 (their points' heights); their cells not of those layers: the preparation fails (69B5E0 0: no success, no
	// failure; 6B4160 hands the request no path)
	const Bool layersOn = ra3LayersActive();
	const Int WH = W * H;
	const Int nL = layersOn ? m_ra3MaxL : 1;
	const Int sL = layersOn ? ra3PointLayer( *from ) : 1;
	// (6B1820, then 6ABF40, E1) the goal's layer is asked for where the goal has come to by then, half a cell on for an even footprint, and only then
	// is there no search without a cell there. CSE_RA3_SEARCH_GOAL_LAYER_OLD=1: at the place asked for, before it is moved, as before
	const Bool goalLate = layersOn && m_ra3Attack == nullptr && ra3FourRouteNew() && !ra3G20GoalBackOld()
		&& ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SEARCH_GOAL_LAYER_OLD") );
	auto goalLayer = [&]( const Coord3D &p ) -> Int
	{
		Coord3D q = p;
		if (goalLate && !odd)
		{
			q.x += 10.0f;
			q.y += 10.0f;
		}
		return ra3PointLayer( q );
	};
	auto goalCellThere = [&]( Int L ) -> Bool
	{
		const RA3Cell *gc = L <= nL ? ra3CellL( L, gX, gY ) : nullptr;
		return gc != nullptr && gc->layer == L;
	};
	Int gL = layersOn ? goalLayer( *to ) : 1;
	// (696C30, E1) an ATTACK search goes to the ground's cell whatever is over it; only its route wants one on the target's layer (6AB380).
	// CSE_RA3_ATTACK_GOAL_LAYER_OLD=1: none without that, as before
	const Bool goalAnyLayer = m_ra3Attack != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_GOAL_LAYER_OLD") );
	if (layersOn)
	{
		const RA3Cell *sc = sL <= nL ? ra3CellL( sL, sX, sY ) : nullptr;
		if (sc == nullptr || sc->layer != sL || (!goalLate && !goalAnyLayer && !goalCellThere( gL )))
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
		const char *dumpEnv = getenv( "CSE_RA3_G20_CELLDUMP" );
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
	// to 3 and the parent's progress below the node's: - 5. CSE_RA3_CORRIDOR_OLD=1: no route, the base alone (as before)
	// (e5_r29) the route search: E4's (ra3G20Route) by default; CSE_RA3_ROUTE_RESUME_OLD=0 the original's (ra3G20RouteR29)
	std::vector<RA3RoutePt> route;
	Bool routeCut = FALSE;
	RA3RouteOut routeOut;
	routeOut.cut = FALSE;
	routeOut.ranV8 = FALSE;
	routeOut.r181 = TRUE;
	if (!ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CORRIDOR_OLD") ) && ((!goalLate && !goalAnyLayer) || !layersOn || goalCellThere( gL )))	// (6AB380: no route without a cell there)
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
	// (23, CSE_RA3_G20_HEIGHTS_OLD; 6A5550, 68C0C0, 6AEA20, E1) the heights are looked at on every map, not only on one with bridges: the route's
	// points at their cells' (68D0F0, the water's surface on 1 / 7), the start's nearest one within 20 of its own, a best cell's at its point
	const Bool heights23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_HEIGHTS_OLD") );
	const Bool zOn = layersOn || heights23;
	for (size_t q = 0; heights23 && !layersOn && q < route.size(); ++q)
		route[q].z = ra3NodeZ( route[q].x, route[q].y, 1 );
	if (routeCut)
		m_ra3HierCutFor = obj->getID();	// (e4_r28) the route search cut and kept: the extend at once (6D9200, ra3TakeHierCut)
	if (nowhere)
		return nullptr;
	// (e10_perf; IDA r27 gp27.c 16649-16752, r29 A 29.1.1 (4); E1) 6B1820, the NORMAL search's preparation: the goal point it may
	// get to from the start (Point_findChain's codes 0 / 3 / 8 / 9: ra3PointFindChain on the zones, below) stays; else back toward the start 20 a step, at most
	// min(-1 - (int)(d x -0.05), 5 x (req+152 + 1)) steps (d the 2-D distance), the first such point the goal (its height kept);
	// none: the search runs only when 20 x req+152 <= d, else the preparation fails (no path). Only with the four route
	// switches new (ra3FourRouteNew); CSE_RA3_G20_GOALBACK_OLD=1: never, as before
	// (23, CSE_RA3_ATTACK_SEARCH_OLD; type 1, C189D0, E1) an ATTACK search (6B3580) differs from here on. 6A3A60: the goal comes 20 out of
	// the target toward the unit when the target can be seen from there (no melee weapon); 696C30: on the ground's cells, and with a route
	// that ran out before the goal only when the weapon reaches from there
	const RA3AttackAsk *const attack = m_ra3Attack;
	if (attack != nullptr)
	{
		Coord3D fromC = *from;
		ra3Clip68CC50( fromC, toG );
		// (696C30, 6A69E0, 6ABD90, E1) a goal moved off a structure's cells (6AB380) is one the route has got to.
		// CSE_RA3_ROUTE_RAN_OUT_OLD=1: one that it has not, as before
		const Bool ranOut = !ra3RouteResumeOld() && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ROUTE_RAN_OUT_OLD") ) ? routeOut.ranOut
			: !route.empty() && !(route[0].x == gX && route[0].y == gY) && !routeOut.cut;
		if (attack->victim != nullptr && !RA3WeaponTemplate::of( attack->asked ).isRA3MeleeWeapon())
		{
			const Real dx = fromC.x - toG.x, dy = fromC.y - toG.y, len = sqrtf( dx * dx + dy * dy );
			const Real out = attack->victim->getGeometryInfo().getBoundingCircleRadius() + 20.0f;
			Coord3D q = toG;
			if (len > 0.0f)
			{
				q.x += dx / len * out;
				q.y += dy / len * out;
			}
			if (!isAttackViewBlockedByObstacle( obj, q, attack->victim, toG ))
				toG = q;
		}
		if (ranOut && !attackReaches( obj, attack->weapon, toG, attack->victim, attack->pos, TRUE ))
			return nullptr;
		gX = ra3G20CellOf( toG.x, odd );
		gY = ra3G20CellOf( toG.y, odd );
		gL = 1;
		if (!ra3In( gX, gY ))
			return nullptr;
	}
	else if (ra3FourRouteNew() && !ra3G20GoalBackOld())
	{
		// (S1, e22_reach; IDA round 31 A _p3 (4), r27 gp27.c 16678-16752, the coordinator 11-15) "in reach" is Point_findChain +
		// 68B050 (ra3PointFindChain), after 68CC50; the probes backing off with no ignore (0), the goal's with the request's.
		// CSE_RA3_REACH_ZONES_OLD=1: as before (the cell on the grid and through the gate, s_gx2)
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
		static const Bool s_diagReach = getenv( "CSE_DIAG_REACH" ) != nullptr;	// (diagnosis only: prints)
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
		if (goalLate)
		{
			gL = goalLayer( toG );
			if (!goalCellThere( gL ))
				return nullptr;
		}
	}
	const Bool corPrec = ra3CorridorPrecOn();	// (B4 item 3)
	auto hCor = [&]( Int X, Int Y, Bool hasParent, UnsignedShort parentProg, UnsignedShort &prog ) -> Int
	{
		return ra3RouteCost( route, X, Y, hasParent, parentProg, prog, corPrec ) + hOf( X, Y );
	};
	// a log only, for a check against an original trace (e4_r28: 158 / 158 pops of test17b A's Hammer at f24724 as the
	// trace's): CSE_RA3_G20_POPLOG=<ObjectID> prints that unit's pops ([g20pop]); nothing of the logic reads it
	const char *popLogEnv = CSE_LOGIC_ENV("CSE_RA3_G20_POPLOG");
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
	// (68A720: x AI+396) 1.0 (r27 A 1 (6), E1: 7B71A0 as the AI is made); (23) 7EE790 writes an attack's
	const Int cap = (Int)(500 * (attack != nullptr ? attack->cap : 1.0f));
	const Bool boxOld = ra3BoxCountOld();
	static const Int DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 };	// E N W S NE NW SW SE
	static const Int DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	Int count = 0, found = -1, best = -1, bestH = 0x7FFFFFFF;
	// (e4_r28; E4's, the default: CSE_RA3_G20_BEST_ROUTE_OLD unset / 1) with a route the partial path's best cell is the one furthest along it (its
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
	// the best, or (fails) the node not expanded (69B5E0: vt+0x1C 0). With CSE_RA3_G20_FIT_OLD=1: 6AC440 (6A6E40's box) and 690C20 (the
	// footprint's cells and units: its unit rule is 690680's, now in r29 B 29.2.1, to come with item 3 of after L): a node
	// an expansion pushed passed our neighbour test (the gate and the box) as it was pushed; the start and the seeds: the gate
	// (696FC0) and the box with no parent; 6A7380 as ra3G20Line; the layer gates (bridges): our cells are the ground.
	// Off by default (E4's, above); CSE_RA3_G20_BEST_ROUTE_OLD=0: this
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
	// (CSE_RA3_G20_FIT_OLD=1 alone) the types 1 / 7 (water), 3, 9 / 10 (a crushable's, a wall piece's) not refused (as round 23 read it:
	// 2, 5, 6, 4); 69FCF0's gate (+0x14), the bit 0x40000 with 6DD470 and 6A6E40's units left out (a8) not mapped (as
	// ra3GoalFits). Rules 4: a route's why = 4 (ra3G20BestStandOn; CSE_RA3_G20_BEST_STAND_OLD=1: standAt, as before), no route's
	// "and the cell stood on" (ra3G20BestStandNROn; CSE_RA3_G20_BEST_STAND_NR_OLD=1: standAt, as before)
	const Bool standNew = ra3G20BestStandOn();
	const Bool standNewNR = ra3G20BestStandNROn();
	const Bool rauPtevOn = !(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD") && CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD")[0] == '1');
	const Bool standPTI = RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY );
	const Bool standPTEV = rauPtevOn && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES );
	auto standClaim = [&]( Int stCi, Int stCj, PathfindLayerEnum stLayer ) -> Bool
	{
		if (claimsOn())	// (69FCF0 on the cell's own chain, its info +12)
		{
			for (const Claim *sc = firstClaim( (Int)stLayer >= 2 ? (Int)stLayer : 1, stCi, stCj, CLAIM_GOAL ); sc != nullptr; sc = sc->next)
			{
				Object *stOne = sc->obj;
				if (stOne == obj || (ignore != INVALID_ID && stOne->getID() == ignore))
					continue;
				if (obj->getRelationship( stOne ) == ALLIES)
					return FALSE;
				if (!RA3Push::standsAtGoal( stOne ) || RA3Push::crushes( obj, stOne, TRUE ) || (standPTI && stOne->isKindOf( KINDOF_INFANTRY ))
					|| (standPTEV && stOne->isKindOf( KINDOF_VEHICLE ) && obj->getRelationship( stOne ) == ENEMIES))
					continue;
				return FALSE;
			}
			return TRUE;
		}
		return oldStandClaim( obj, stCi, stCj, stLayer, ignore, standPTI, standPTEV );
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
	// (23, 6AEA20's stand step as it is, E1: 6AC440 (6A6E40), 696FC0 on the cell, 690C20) CSE_RA3_G20_FIT_OLD: the footprint;
	// CSE_RA3_G20_BESTUNITS_OLD: nobody else in it
	const Bool fitNew23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_FIT_OLD") );
	const Bool nobodyNew23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_BESTUNITS_OLD") );
	auto stands23 = [&]( Int k, Bool was ) -> Bool
	{
		const Int X = kX( k ), Y = kY( k ), L = kL( k );
		if (fitNew23 ? !(ra3G20GateC( ra3CellL( L, X, Y ), ignore, surfaces, rsurf ) == 0 && ra3G20Fit( obj, X, Y, L )) : !was)
			return FALSE;
		return !nobodyNew23 || ra3G20NobodyIn( obj, X, Y, L );
	};
	// (6AEA20, 6AAEA0 -> 6A7380, their block's +36, +37, +38 and +40 all 0, E1) down to the route's place, or up to it: 0x3E, nobody's friends on their way
	// looked at, a narrow cell stops it. CSE_RA3_BEST_LINE_OLD=1: 0x3C, as the request has it, and it does not, as before
	auto bestLine = [&]( const Coord3D &a, const Coord3D &b ) -> Bool
	{
		const Bool steps = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_BEST_LINE_OLD") );
		return ra3G20Line( obj, a, b, FALSE, steps, surfaces, nullptr, 1, RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO | (steps ? RA3Q_FRIEND : 0),
			steps ? 0 : -1, FALSE );
	};
	auto routeZAt = [&]( Int k ) -> Real
	{
		if (zOn)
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
	// (23, the ATTACK search's own steps, E1) 6AABB0: the search ends at the first cell popped that the weapon reaches from (804620), where
	// the unit fits (6A6E40) and sees the target (69FED0; not asked for a target in the air, status 7), not the one it is on.
	// 6AAEA0: the best cell is the one furthest along the route (none without a route), of equals the nearest the goal's cell by the roots
	// of the two differences; no stand test in it. 6AAB70: from 0.9 x the square of the way in cells
	auto attackReached = [&]( Int k ) -> Bool
	{
		const Int X = kX( k ), Y = kY( k );
		const Coord3D at = ra3Spot20Point( obj, X, Y, kL( k ) );
		if (k == sIdx || (at.x - from->x) * (at.x - from->x) + (at.y - from->y) * (at.y - from->y) < 10.0f)
			return FALSE;
		if (!attackReaches( obj, attack->weapon, at, attack->victim, attack->pos, FALSE ) || !ra3G20Fit( obj, X, Y, kL( k ) ))
			return FALSE;
		static const Int airborne = RA3WeaponStatuses::statusIndex( "AIRBORNE_TARGET" );
		const Bool inAir = attack->victim != nullptr && airborne >= 0 && RA3WeaponStatuses::isOn( attack->victim, airborne );
		return inAir || !isAttackViewBlockedByObstacle( obj, at, attack->victim, attack->pos );
	};
	Int attackP = 0;
	Real attackD = (Real)((gX - sX) * (gX - sX) + (gY - sY) * (gY - sY)) * 0.9f;
	auto attackBest = [&]( Int k ) -> Bool
	{
		UnsignedShort p = m_ra3G20Nodes[(size_t)k].prog;
		if (route.empty() || (Int)p < attackP)
			return TRUE;
		const Int X = kX( k ), Y = kY( k );
		const Real z = ra3Spot20Point( obj, X, Y, kL( k ) ).z;
		const Real rz = routeZProg( p, z );
		const Bool apart = fabs( rz - z ) > 20.0f;
		if (apart && (kL( k ) != 1 || rz > z))
			return TRUE;
		Int nX = 0, nY = 0;
		if (ra3RouteDist( route, X, Y, p, &nX, &nY ) > 3.0)
			return TRUE;
		const Real d = sqrtf( (Real)abs( gX - X ) ) + sqrtf( (Real)abs( gY - Y ) );
		if ((Int)p < attackP || ((Int)p == attackP && attackD <= d))
			return TRUE;
		if (apart)
		{
			Coord3D a, b;
			a.set( ra3G20PointOf( X, odd ), ra3G20PointOf( Y, odd ), z );
			b = ra3Spot20Point( obj, nX, nY, 1 );
			if (!bestLine( a, b ))
				return FALSE;
		}
		best = k;
		attackP = (Int)p;
		attackD = d;
		return TRUE;
	};
	const char *bestLogEnv = getenv( "CSE_RA3_G20_BESTLOG" );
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
			const Int score = (Int)(float)((float)((float)((float)nd.g * 0.01f) * (float)nd.g) * (RA3_BEST_COST_FACTOR + m_ra3BestFactor) + (float)(dx * dx + dy * dy));
			if (score < bestScore && stands23( k, fitNew23 || (standNewNR ? standFits( k ) == 0 : standAt( k )) ))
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
		const Real z = heights23 ? ra3Spot20Point( obj, X, Y, kL( k ) ).z : (layersOn ? nodeZ( k ) : TheTerrainLogic->getGroundHeight( px, py ));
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
		if (!stands23( k, fitNew23 || (standNew ? standFits( k ) == 0 : standAt( k )) ))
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
			if (!bestLine( a, b ))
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
	// A node's g before is 0 (6969D0, E1); no cursor: no search.
	// On by default in a rules-4 game (the four-switch package B); CSE_RA3_G20_SEED_OLD=1: from the unit, as before
	const Bool seeded = m_ra3SeedPath != nullptr && !ra3G20SeedOld();
	Int nSeeds = 0;
	if (seeded)
	{
		if (m_ra3SeedNode == nullptr)
			return nullptr;
		// (69B740, 6A61A0, 6AAB70; E1, E2) an ATTACK search looks at its seeds as at its cells (6AAEA0), nearest or not; only then is the way in cells from
		// the last point on what the next has to be nearer than
		if (attack != nullptr)
			attackD = FLT_MAX;
		PathNode *seedEnd = nullptr;
		if (routeOut.ranV8)
			seedEnd = m_ra3SeedNode->getNext() != nullptr ? m_ra3SeedNode->getNext() : m_ra3SeedNode;
		UnsignedShort t = 0;
		// (6A61A0, 687F80, E1) what a road's cell costs more is halved for a seed too, and the cursor's height is taken as it is.
		// CSE_RA3_SEED_STEPS_OLD=1: not halved, and whole units of it, as before
		const Bool seedSteps = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SEED_STEPS_OLD") );
		if (!route.empty())
		{
			const Int cx0 = ra3G20CellOf( m_ra3SeedNode->getPosition()->x, odd ), cy0 = ra3G20CellOf( m_ra3SeedNode->getPosition()->y, odd );
			const Int cl0 = m_ra3SeedNode->getLayer() >= 2 ? (Int)m_ra3SeedNode->getLayer() : 1;
			const Real z0 = zOn ? ra3NodeZ( cx0, cy0, cl0 ) : 0.0f;		// (6A620F, E2: its cell's, not its own)
			t = ra3RouteStartProg( route, cx0, cy0, zOn, seedSteps ? z0 : (Real)(Int)z0 );
		}
		Int prev = -1, start = -1;
		for (PathNode *q = m_ra3SeedNode; q != nullptr; q = q->getNext())
		{
			const Bool lastPt = q->getNext() == nullptr || q == seedEnd;
			Int X = ra3G20CellOf( q->getPosition()->x, odd ), Y = ra3G20CellOf( q->getPosition()->y, odd );
			const Real toGoalX = (Real)(gX - X), toGoalY = (Real)(gY - Y);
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
			const Real wayLeft = (toGoalY * toGoalY + toGoalX * toGoalX) * 0.9f;	// (6AAB70)
			if (k >= 0 && k != prev)
			{
				RA3G20Node &s = m_ra3G20Nodes[(size_t)k];
				if (s.state == 0)
					s.parent = prev;
				if (s.state != 0 || lastPt)	// (in a list: the seeds end, it the start)
				{
					if (attack != nullptr)
						attackD = wayLeft;
					break;
				}
				const RA3Cell *mc = ra3CellL( kL( k ), X, Y );
				const Bool pinched = (mc->flags & RA3_CELL_PINCHED) != 0;
				Int more = 0;
				if (mc->type == 2 && !pinched)
					more += 98;
				else if ((pinched || (mc->flags & RA3_CELL_WATER_EDGE) != 0) && abs( X - gX ) + abs( Y - gY ) > 3)
					more += 10;
				if (mc->type == 4 && mc->owner != ignore)
					more += 1000;
				if (seedSteps && (mc->flags & RA3_CELL_ROAD) != 0)
					more >>= 1;
				const Int g = 10 + (pinched ? 14 : 0) + more;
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
				if (attack != nullptr)
					attackBest( k );
				else if (!e4Best)
					bestCell( k );
				prev = k;
			}
			if (lastPt)
			{
				if (attack != nullptr)
					attackD = wayLeft;
				break;
			}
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
		s.prog = ra3RouteStartProg( route, sx, sy, zOn, zOn ? nodeZ( sIdx ) : 0.0f );	// (68C0C0)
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
	// (23, CSE_RA3_G20_STARTPASS_OLD; 69FA40, E1) a neighbour's gate also lets through the cells of the structure the start is in (a miner in
	// its refinery). (CSE_RA3_G20_PLAYABLE_OLD; 68A870, E1) a human player's unit does not look past the playable map: not counted
	const Bool pass23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_STARTPASS_OLD") );
	const RA3Cell *startCell23 = ra3CellL( kL( sIdx ), kX( sIdx ), kY( sIdx ) );
	const ObjectID startOwner23 = startCell23 != nullptr ? startCell23->owner : INVALID_ID;
	Int hx0 = 0, hy0 = 0, hx1 = 0, hy1 = 0;
	const Bool play23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_PLAYABLE_OLD") ) && ra3HumanCells( obj, hx0, hy0, hx1, hy1 );
	ObjectID boxIgnore = ignore;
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
		if (attack != nullptr ? attackReached( cur ) : cur == gIdx)
		{
			found = cur;
			break;
		}
		if (attack != nullptr)
		{
			if (!attackBest( cur ))
				continue;	// (6AAEA0: 0, the node not expanded)
		}
		else if (e4Best)
		{
			const Int ch = hOf( cX, cY );
			if (cur != sIdx && (bestByRoute ? (best < 0 || nd.prog > bestProg || (nd.prog == bestProg && ch < bestH)) : ch < bestH)
				&& layerBestOk( cur ))
			{
				bestH = ch;	// (CSE_RA3_G20_BEST_ROUTE_OLD=1 alone)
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
			if (!ra3In( mX, mY ) || (play23 && (mX < hx0 || mX > hx1 || mY < hy0 || mY > hy1)))
				continue;
			Int mL = cL;
			const RA3Cell *mcL = layersOn ? ra3StepTo( cL, mX, mY ) : ra3CellL( cL, mX, mY );
			if (layersOn && mcL == nullptr)
				continue;	// (693DE0: no node of this layer here)
			const Int mi = keyOf( mX, mY, mL );
			RA3G20Node &m = m_ra3G20Nodes[(size_t)mi];
			if (m.state != 0)
				continue;
			++c;
			m_ra3G20Touched.push_back( mi );
			if ((pass23 ? ra3GateObj( obj, mcL, ignore, startOwner23, surfaces, rsurf ) : ra3G20GateC( mcL, ignore, surfaces, rsurf )) != 0)
			{
				m.state = 1;
				continue;
			}
			RA3G20Ctx ctx;
			ra3G20Box( obj, n, mX, mY, TRUE, cX, cY, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, !boxOld, boxIgnore, surfaces, ctx, cL );
			boxIgnore = ctx.ignore;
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
			// (687F80: +30 for a new cell that is somebody's place to go to, in an ATTACK search alone: its this+96)
			if (attack != nullptr)
			{
				Bool claimed = FALSE;
				// (69BBF0, E1) a ship over a SUBMARINE, or it under one, met on the way through them takes the claims seen so far back.
				// CSE_RA3_ATTACK_CLAIM_DEPTH_OLD=1: not, as before
				const Bool depth = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_CLAIM_DEPTH_OLD") );
				for (Int a = mX - n / 2; a < mX - n / 2 + n && (depth || !claimed); ++a)
					for (Int b = mY - n / 2; b < mY - n / 2 + n && (depth || !claimed); ++b)
					{
						if (a >= cX - n / 2 && a < cX - n / 2 + n && b >= cY - n / 2 && b < cY - n / 2 + n)
							continue;
						ObjectID id;
						const PathfindLayerEnum on = cL >= 2 ? (PathfindLayerEnum)cL : LAYER_GROUND;
						claimed = claimed || ra3Goals23( this, a, b, on, &id, 1 ) != 0;
						if (depth && claimed)
						{
							RA3CellCtx met;
							met.clear();
							ra3CellUnitRule( obj, a, b, on, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, met );
							if (met.otherDepth)
								claimed = FALSE;
						}
					}
				if (claimed)
					extra += 30;
			}
			if ((mc->flags & RA3_CELL_ROAD) != 0)	// (687F80's end)
				extra >>= 1;
			m.g = (UnsignedShort)(nd.g + step + extra);
			m.parent = cur;
			const Int f = (Int)m.g + hCor( mX, mY, TRUE, nd.prog, m.prog );
			m.f = (UnsignedShort)(f > 0xFFFF ? 0xFFFF : f);
			m.state = 2;
			RA3G20Heap e = { m.f, mi };
			m_ra3G20Heap.push_back( e );
			std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		}
		// (6AE569, E2: C189D0's +32 adds what 6AA960 gives back, and that has added it itself, 6AAB55) an ATTACK search's cells count twice: it ends after 250.
		// The original's own mistake, kept. CSE_RA3_ATTACK_COUNT_OLD=1: once, as before
		count += attack != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ATTACK_COUNT_OLD") ) ? 2 * c : c;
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
	// path with no route is complete unless the start's cell was of type 4 (+181 = 0). With CSE_RA3_G20_COMPLETE_OLD=0 only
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
			// (68D0F0) over a cell of water it is the water's surface, as the path's last node is. CSE_RA3_COMPLETE_HEIGHT_OLD=1: the bottom, so that one on the
			// water never was at its path's end, as before
			const RA3Cell *endCell = kL( end ) < 2 ? ra3Cell( kX( end ), kY( end ) ) : nullptr;
			Real surface = 0.0f;
			if (endCell != nullptr && (endCell->type == 1 || endCell->type == 7) && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_COMPLETE_HEIGHT_OLD") )
				&& TheTerrainLogic->isUnderwater( bx, by, &surface ) && surface > bz)
				bz = surface;
			if (bx == tail->x && by == tail->y && bz == tail->z)
			{
				partial = FALSE;
				completeBy = TRUE;
				m_ra3G20NoProgress = TRUE;	// (read by ra3G20NoteStuck alone, off in a rules-4 game)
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
	// CustomSageEngine (rules 4, the pathfinding small package, E49 11-27; claude_docs/pf3_1127.md) no best cell (6B26E0 gp27.c 4802-4913:
	// this+204 0, no path): RA3Pathfinder::ra3TakeG20NoBest, 2 at the cap (the loop's count >= cap: 69B68D n 501 > 500), else 1
	if (end < 0)
		m_ra3G20NoBest = count >= cap ? 2 : 1;
	if (end < 0)
		return nullptr;
	Path *path = Path::create();
	Bool marked = FALSE;
	// (e5_r29) a seeded path goes back to its first seed (the cursor's: 69A070 from the root; nothing put before it); the
	// start the best cell (6AEA20): its cell's point after the unit's. (the four-switch package B, T6-1; r32 B R32-07, E1:
	// 69A070 gp27.c 4993, T6 E3 185 / 185) CSE_RA3_G20_SEED_OLD unset in a rules-4 game: the root (the node with no parent:
	// the start, or the first seed) is not built unless it is the end; from goes before the head when its x or y is not the
	// head's (below), seeded or not: the path [from, the root's next cell, ...]
	const Bool t61 = RA3Pathfinder::ra3SeedCursorOn();
	const Bool startBest = !e4Best && found < 0 && end == sIdx;
	Int rootK = end;
	while (rootK >= 0 && m_ra3G20Nodes[(size_t)rootK].parent >= 0)
		rootK = m_ra3G20Nodes[(size_t)rootK].parent;
	// (P-D PF-07 (2); 69A070, gp27.c 5068-5074 / 5181, E1; T2R 3634 / 3907, T2RR 3927 / 4241, E3) the layers on and
	// CSE_RA3_G20_NODE_LAYER_OLD unset: a node's layer 85F8C0's at its point (its z its cell's layer's: the deck; the ground's
	// nodes the ground's height, not 68D0F0's water surface on types 1 / 7, with CSE_RA3_G20_PATHNODES_OLD=1 alone); a search node of the same
	// (X, Y) as the one built just before it (a door cell's two layers) is no node: that node takes its cell's layer, the
	// ground's -> the one built before it (the bridge's); nor its mark
	const Bool nodeRules = layersOn && !ra3G20NodeLayerOld();
	Int prevK = -1;
	// (23, CSE_RA3_G20_PATHNODES_OLD; 69A070, E1) the nodes' heights by 68D0F0; where the way goes onto a cliff's cells or off them, the node
	// off them stays (+28 = 0: the optimizer may not jump over it)
	const Bool node23 = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_G20_PATHNODES_OLD") );
	std::vector<PathNode *> fixed23;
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
		// (69A070, E1) the last point is its cell's, as every other. CSE_RA3_PATH_END_CELL_OLD=1: the very place asked for, as before
		if (k == found && attack == nullptr && !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATH_END_CELL_OLD") ))
			p = toG;
		else
		{
			p.x = ra3G20PointOf( X, odd );
			p.y = ra3G20PointOf( Y, odd );
		}
		p.z = TheTerrainLogic->getGroundHeight( p.x, p.y );
		if (node23 && kL( k ) < 2)
			p.z = ra3Spot20Point( obj, X, Y, 1 ).z;	// (68D0F0: the water's surface on 1 / 7)
		// (e6_r30; r30 A B8) a node on a bridge's layer: on its deck, of that layer (our layer: the bridge's PathfindLayerEnum).
		// (P-D PF-07 (1)) the unit's layer: AIUpdateInterface::doRA3MoverStep as 7DCFD0 / 69F000 (RA3Pathfinder::ra3UnitLayerStep);
		// CSE_RA3_UNIT_LAYER_OLD=1: as before (along these nodes' layers, Pathfinder::updateLayer)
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
		PathNode *after23 = path->getFirstNode();
		path->prependNode( &p, pl );
		if (node23 && prevK >= 0)
		{
			const Bool cliff = ra3CellL( kL( k ), X, Y )->type == 2, cliffAfter = ra3CellL( kL( prevK ), kX( prevK ), kY( prevK ) )->type == 2;
			if (cliff != cliffAfter)
				fixed23.push_back( cliff ? after23 : path->getFirstNode() );
		}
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
	for (size_t q = 0; q < fixed23.size(); ++q)
		fixed23[q]->setCanOptimize( FALSE );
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
// CustomSageEngine (23, CSE_RA3_PATCH_SEARCH_OLD) type 5, PATCH (6B3360; C18C00), E1: a unit held up before (AI+400) that has a path and asks for
// another looks for its way back onto the one it has.
// 6AC280: that path's cells from its end back to its start, each with the whole footprint (69C160 with 0x12: enemies and friends stop it;
// the ones not at their places only within 2 cells of the unit); the first that does not pass and all before it are no goals; the end not
// passing: none. 6AA960 with no goal cell: no h, so the nearest way (68A960), and 687F80's 10 by a wall at any distance. 68F550: done at
// the first cell popped that is one of the goals. 6A3CD0: the old path from there on, the way found before it, not optimized (ring 2 does
// that on the way). None at 500 cells (5FF8A0). The route search before it (6A2350) goes to (0, 0) and is read by nothing here: left out
// It starts from (0, 0) too: 6B3360 writes no from and no to into its request (E2: 6B3390 - 6B33FF; 69B180 made both 0), and 68A720, 696880 start
// from the request's from, 68CF10 at the nearest cell. So it finds nothing but in that corner of the map, and the unit keeps the path it has
// (70D310): the original's own mistake, kept. CSE_RA3_PATCH_FROM_OLD=1: from where the unit is, as before
//-------------------------------------------------------------------------------------------------
Path *RA3Pathfinder::ra3G20Patch( const Object *obj, LocomotorSurfaceTypeMask surfaces, Path *old )
{
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	const Int W = m_ra3X1 - m_ra3X0 + 1, WH = W * (m_ra3Y1 - m_ra3Y0 + 1);
	if (ai == nullptr || old == nullptr || m_ra3Cells.empty() || W <= 0 || WH <= 0)
		return nullptr;
	const Int n = ra3FootprintN( obj );
	const Bool odd = (n & 1) != 0;
	const ObjectID ignore = ai->getIgnoredObstacleID();	// (6B3360, the request's +0x10: fixed as it asked, 6F0360. computePath's RA3AsAsked has it here)
	const UnsignedInt rsurf = ra3SurfMask( obj );
	const Coord3D own = *obj->getPosition();
	Coord3D from = own;
	const Bool fromZero = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATCH_FROM_OLD") );
	if (fromZero)
		from.zero();
	const Bool layersOn = ra3LayersActive();
	const Int nL = layersOn ? m_ra3MaxL : 1;
	const Int fromX = ra3G20CellOf( from.x, odd ), fromY = ra3G20CellOf( from.y, odd );	// (S+72, S+76)
	const Int sX = fromZero ? std::max( m_ra3X0, std::min( m_ra3X1, fromX ) ) : fromX, sY = fromZero ? std::max( m_ra3Y0, std::min( m_ra3Y1, fromY ) ) : fromY;
	const Int sL = layersOn ? ra3PointLayer( from ) : 1;
	const RA3Cell *startCell = sL <= nL ? ra3CellL( sL, sX, sY ) : nullptr;
	if (startCell == nullptr || (layersOn && startCell->layer != sL))
		return nullptr;

	std::vector<PathNode *> was;
	for (PathNode *q = old->getFirstNode(); q != nullptr; q = q->getNext())
		was.push_back( q );
	Int stop = (Int)was.size() - 1;	// (S+192)
	for (; stop > 0; --stop)
	{
		const Coord3D *q = was[(size_t)stop]->getPosition();
		const Int X = (Int)(q->x * 0.05f), Y = (Int)(q->y * 0.05f);
		const Int L = layersOn && was[(size_t)stop]->getLayer() >= 2 ? (Int)was[(size_t)stop]->getLayer() : 1;
		RA3G20Ctx ctx;
		ra3G20Box( obj, n, X, Y, FALSE, X, Y, RA3Q_ENEMY | RA3Q_FRIEND, abs( X - fromX ) <= 2 && abs( Y - fromY ) <= 2, FALSE, TRUE, ignore, surfaces, ctx, L );
		if (ctx.reject)
			break;
	}
	if (stop < 0 || stop == (Int)was.size() - 1)
		return nullptr;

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
		m_ra3G20Nodes[(size_t)m_ra3G20Touched[k]].state = 0;
		m_ra3G20Nodes[(size_t)m_ra3G20Touched[k]].mark = 0;
	}
	m_ra3G20Touched.clear();
	m_ra3G20Heap.clear();
	auto keyOf = [&]( Int X, Int Y, Int L ) -> Int { return (L - 1) * WH + (Y - m_ra3Y0) * W + (X - m_ra3X0); };
	auto kX = [&]( Int k ) -> Int { return m_ra3X0 + (k % WH) % W; };
	auto kY = [&]( Int k ) -> Int { return m_ra3Y0 + (k % WH) / W; };
	auto kL = [&]( Int k ) -> Int { return k / WH + 1; };
	auto heapLess = []( const RA3G20Heap &p, const RA3G20Heap &q ) { return p.f > q.f; };
	auto push = [&]( Int k, Int parent, UnsignedShort g )
	{
		RA3G20Node &m = m_ra3G20Nodes[(size_t)k];
		m.g = m.f = g;
		m.prog = 0;
		m.parent = parent;
		m.state = 2;
		RA3G20Heap e = { m.f, k };
		m_ra3G20Heap.push_back( e );
		std::push_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
	};
	Int hx0 = 0, hy0 = 0, hx1 = 0, hy1 = 0;
	const Bool play = ra3HumanCells( obj, hx0, hy0, hx1, hy1 );
	const Bool boxOld = ra3BoxCountOld();
	static const Int DX[8] = { 1, 0, -1, 0, 1, -1, -1, 1 };	// E N W S NE NW SW SE
	static const Int DY[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
	Int count = 0, found = -1, onto = -1;
	// (69C2E0's +24, E1) a building it goes through, once met, is gone through for the rest of the search. CSE_RA3_PATCH_CRUSH_OLD=1: only in that box, as before
	const Bool crush = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_PATCH_CRUSH_OLD") );
	ObjectID boxIgnore = ignore;
	m_ra3G20Touched.push_back( keyOf( sX, sY, sL ) );
	push( keyOf( sX, sY, sL ), -1, 0 );
	while (!m_ra3G20Heap.empty())
	{
		std::pop_heap( m_ra3G20Heap.begin(), m_ra3G20Heap.end(), heapLess );
		const Int cur = m_ra3G20Heap.back().idx;
		m_ra3G20Heap.pop_back();
		m_ra3G20Nodes[(size_t)cur].state = 1;
		const Int cX = kX( cur ), cY = kY( cur ), cL = kL( cur );
		const UnsignedShort curG = m_ra3G20Nodes[(size_t)cur].g;
		const Real cx = ra3G20PointOf( cX, odd ), cy = ra3G20PointOf( cY, odd );
		for (Int q = (Int)was.size() - 1; q > stop && onto < 0; --q)
			if (was[(size_t)q]->getPosition()->x == cx && was[(size_t)q]->getPosition()->y == cy)
				onto = q;
		if (onto >= 0)
		{
			found = cur;
			break;
		}
		if (count >= 500)
			break;
		const RA3Cell *cc = ra3CellL( cL, cX, cY );
		if (layersOn && cc->conn != 0)	// (6AA850: a bridge's door)
		{
			const Int L2 = (cc->conn == 1 || cc->conn >= 17) ? 1 : (Int)cc->conn;
			const RA3Cell *c2 = L2 <= nL ? ra3CellL( L2, cX, cY ) : nullptr;
			if (c2 != nullptr && c2->layer == L2 && m_ra3G20Nodes[(size_t)keyOf( cX, cY, L2 )].state == 0)
			{
				m_ra3G20Touched.push_back( keyOf( cX, cY, L2 ) );
				push( keyOf( cX, cY, L2 ), cur, curG );
			}
		}
		Bool opened[4] = { FALSE, FALSE, FALSE, FALSE };
		for (Int i = 0; i < 8; ++i)
		{
			if (i >= 4 && !opened[i & 3] && !opened[(i + 1) & 3])
				continue;
			const Int mX = cX + DX[i], mY = cY + DY[i];
			if (!ra3In( mX, mY ) || (play && (mX < hx0 || mX > hx1 || mY < hy0 || mY > hy1)))
				continue;
			Int mL = cL;
			const RA3Cell *mc = layersOn ? ra3StepTo( cL, mX, mY ) : ra3CellL( cL, mX, mY );
			if (mc == nullptr)
				continue;
			const Int mi = keyOf( mX, mY, mL );
			RA3G20Node &m = m_ra3G20Nodes[(size_t)mi];
			if (m.state != 0)
				continue;
			++count;
			m_ra3G20Touched.push_back( mi );
			m.state = 1;
			if (ra3GateObj( obj, mc, ignore, startCell->owner, surfaces, rsurf ) != 0)
				continue;
			RA3G20Ctx ctx;
			ra3G20Box( obj, n, mX, mY, TRUE, cX, cY, RA3Q_TERRAIN | RA3Q_LAYER, TRUE, TRUE, !boxOld, boxIgnore, surfaces, ctx, cL );
			if (crush)
				boxIgnore = ctx.ignore;
			if (ctx.reject)
				continue;
			if (i < 4)
				opened[i] = TRUE;
			if (ctx.allyPassed)
				m.mark = 1;
			const Bool pinched = (mc->flags & RA3_CELL_PINCHED) != 0;
			Int g = 10 * ctx.blocked;	// (687F80)
			if (mc->type == 2 && !pinched)
			{
				const Real za = TheTerrainLogic->getGroundHeight( 20.0f * cX, 20.0f * cY );
				if (fabs( za - TheTerrainLogic->getGroundHeight( 20.0f * mX, 20.0f * mY ) ) < 20.0f)
					g += 98;
			}
			else if (pinched || (mc->flags & RA3_CELL_WATER_EDGE) != 0)
				g += 10;
			if (ctx.allyPassed)
				g += 50;
			if (ctx.enemyUncrushable)
				g += 100;
			if (mc->type == 4 && mc->owner != ignore)
				g += 1000;
			if ((mc->flags & RA3_CELL_ROAD) != 0)
				g >>= 1;
			g += (Int)curG + (i < 4 ? 10 : 14) + (pinched ? 14 : 0);	// (68A9C0)
			push( mi, cur, (UnsignedShort)g );
		}
	}
	m_ra3SearchStart = m_ra3FrameCount;
	m_ra3FrameCount += count * RA3_BLOCK_COUNT;
	if (RA3Push::logs( obj ))
		fprintf( stderr, "[g20] f%u %u: PATCH from %d %d onto node %d of %d (free after %d): %s, count %d\n", TheGameLogic->getFrame(),
			(unsigned)obj->getID(), sX, sY, onto, (Int)was.size(), stop, found >= 0 ? "found" : "none", count );
	if (found < 0)
		return nullptr;

	Path *path = Path::create();
	for (Int q = (Int)was.size() - 1; q > onto; --q)
		path->prependNode( was[(size_t)q]->getPosition(), was[(size_t)q]->getLayer() );
	Bool marked = FALSE;
	std::vector<PathNode *> made;
	Int root = found;
	for (Int k = found; k >= 0 && (k == found || m_ra3G20Nodes[(size_t)k].parent >= 0); k = m_ra3G20Nodes[(size_t)k].parent)
	{
		const Coord3D p = ra3Spot20Point( obj, kX( k ), kY( k ), kL( k ) );
		path->prependNode( &p, layersOn ? (PathfindLayerEnum)ra3PointLayer( p ) : LAYER_GROUND );
		made.push_back( path->getFirstNode() );
		marked = marked || m_ra3G20Nodes[(size_t)k].mark != 0;
	}
	while (m_ra3G20Nodes[(size_t)root].parent >= 0)
		root = m_ra3G20Nodes[(size_t)root].parent;
	if (path->getFirstNode()->getPosition()->x != own.x || path->getFirstNode()->getPosition()->y != own.y)	// (6A3CD0: the unit's own place)
		path->prependNode( &own, kL( root ) >= 2 ? (PathfindLayerEnum)kL( root ) : LAYER_GROUND );
	for (PathNode *q = path->getFirstNode(); q != nullptr; q = q->getNext())
	{
		q->setCanOptimize( FALSE );	// (696730: the old path's and the unit's own place are kept)
		q->setNextOptimized( q->getNext() );
	}
	for (size_t q = 0; q < made.size(); ++q)
		made[q]->setCanOptimize( TRUE );
	path->markOptimized();
	if (marked)
		path->setBlockedByAlly( TRUE );
	if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_LINE56_KEEP_OLD") ))
		RA3Path::of( path )->ra3SetLineMoving( ra3LineMovingFor( obj ) );
	return path;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (push E rewrite 3 + IDA round 28 A section 6, "e4_r28"; rules 4 only: RA3PushGame.cpp calls these for a unit
// under ra3E1R4 on Red Alert 3's 20-unit cells, ra3Grid20On): 69D240's stand test (6.4) and 76F200's way round, splice and
// optimizer (6B4E90 type 10 -> 69E810 -> 6B0AE0, 6.1). CSE_RA3_DETOUR76F_OLD=1: 76F200's not called.
//-------------------------------------------------------------------------------------------------

// CustomSageEngine (e9_stand; IDA round 29 B 29.2.1 / 29.2.3, round 30 B 30.3.2 / 30.3.3; rules 4) CSE_RA3_CANSTAND_OLD=1: 69D240
// (ra3CanStandAt), the cap's release (RA3PushGame.cpp), 76F200's type 10 unit rule and 6EF7A0's step 2 (694AA0) as before
/*static*/ Bool RA3Pathfinder::ra3CanStandOld()
{
	const char *v = CSE_LOGIC_ENV("CSE_RA3_CANSTAND_OLD");
	return v != nullptr && v[0] == '1';
}

// (e9_stand) a unit's goal claim on Red Alert 3's cells (6B1B40's record +32 / +36; its N x N box, 6B0620). Without
// the claims on them (CSE_RA3_PATHGRID_OLD=1, Command & Conquer 3) taken from our goal cell (Pathfinder::updateGoal's, 10 units; its point as updateGoal took it: the cell's centre with
// centerInCell, else its corner) by the unit's N (odd truncated, even rounded)
Bool ra3GoalCellOf( Pathfinder *pf, const Object *u, Int &gX, Int &gY )
{
	if (static_cast<const RA3Pathfinder *>( pf )->claimsOn())
	{
		const RA3PathClaim *goal = RA3PathGrid::goalClaimOf( u );
		if (goal == nullptr)
			return FALSE;
		gX = goal->x;
		gY = goal->y;
		return TRUE;
	}
	return static_cast<const RA3Pathfinder *>( pf )->oldGoalCellOf( u, gX, gY );
}

// (e9_stand) the units in Red Alert 3's cell (rx, ry) by its goal claim chain (cell info +12, class 0): the units whose goal
// box (ra3GoalCellOf, N x N) covers the cell; without the claims on them (CSE_RA3_PATHGRID_OLD=1, Command & Conquer 3) found
// through our cells' goal units round it, each once
static Int ra3GoalUnitsInCell( Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	const RA3Pathfinder *grid = static_cast<const RA3Pathfinder *>( pf );	// (the cell's info +12 itself, E1)
	if (grid->claimsOn())
		return grid->claimsInCell( (Int)layer >= 2 ? (Int)layer : 1, rx, ry, RA3PathGrid::CLAIM_GOAL, out, maxOut );
	return static_cast<RA3Pathfinder *>( pf )->oldGoalUnitsInCell( rx, ry, layer, out, maxOut );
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
Int RA3Pathfinder::ra3Units690680( Object *obj, const ICoord2D *skip, Int cX, Int cY, PathfindLayerEnum layer, Int h, Int h2,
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
				// (on the claims, claimsOn: the chain has just the units 6B1C90 put there)
				if (u == nullptr || u->isEffectivelyDead() || (!claimsOn() && (!RA3Push::canMoveOnGround( u ) || RA3Push::movingOnPath( u ))))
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
			// (3) the HORDE objects' own chain (+28)
			if (claimsOn() && !noHorde)
				for (const Claim *hc = firstClaim( (Int)layer >= 2 ? (Int)layer : 1, i, j, CLAIM_HORDE_POS ); hc != nullptr; hc = hc->next)
					if (hc->obj != obj && hc->obj->getAI() != nullptr && myPrio <= (UnsignedInt)RA3Push::pathPriority( hc->obj ))
						return -1;
		}
	return count;
}

// (e9_stand; IDA round 30 B 30.3.3, E1 + E2) 694AA0: x stands on y's goal: (1) x holds a position claim (able to go on the
// ground, not moving: 6B1C90); (2) y's goal point (6DD2D0 -> 68F110: its goal claim's cell at its layer; ours ra3GoalCellOf
// and the cell's point, 20 X + 10 odd, 20 X + 1 even) within (N + 2) x 20 of x (3-D); (3) x's footprint at its claim's cell
// (68EFE0: odd truncated, even rounded): N x N when N <= 3 or its facing in 12 steps is 0 or 6,
// else the rectangle turned by it (68E960: ra3WalkTurnedBox; with CSE_RA3_PATHGRID_OLD=1 the rows below); (4) a cell of y's goal claim (its N x N
// box) in it, by x's layer (ours: the two layers the same)
Bool RA3Pathfinder::ra3OnGoalOf( const Object *x, const Object *y )
{
	if (m_ra3Cells.empty() || x == nullptr || y == nullptr || x->getAI() == nullptr)
		return FALSE;
	if (claimsOn())
	{
		// 694AA0 (E1) on the claims: x's position claim, y's goal's point (6DD2D0) not further than (N + 2) x 20 (3-D), then y in the goal chain
		// of a cell under x (693000 -> 68E960 from x's claim, turned as it was; 68C060: on the layer x is on)
		const RA3PathClaim *under = posClaimOf( x );
		Coord3D goal;
		if (under == nullptr || !goalClaimPoint( y, goal ))
			return FALSE;
		// (694AA0, E1) how far: from where x is now. On which layer: 68C060 asks x itself (6DD8B0; 694AD6 to 694B63, E2), whatever layer the cells
		// were gone through on. CSE_RA3_ON_GOAL_NOW_OLD=1: from its claim, on x's layer. CSE_RA3_ON_GOAL_LAYER_OLD=1: on its claim's layer
		const Bool now = ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ON_GOAL_NOW_OLD") );
		Coord3D at = *x->getPosition();
		if (!now && RA3Push::posClaimOn())
			RA3Push::claimPos( x, at );
		const Int n = ra3FootprintN( x );
		const Real reach = (Real)((n + 2) * 20);
		const Real gx = at.x - goal.x, gy = at.y - goal.y, gz = at.z - goal.z;
		if (reach * reach < gx * gx + gy * gy + gz * gz)
			return FALSE;
		const Int stood = now && !ra3Search23( CSE_LOGIC_ENV("CSE_RA3_ON_GOAL_LAYER_OLD") ) ? (Int)under->layer : (Int)x->getLayer();
		const Int xl = stood >= 2 ? stood : 1;
		Bool found = FALSE;
		ra3WalkTurnedBox( under->x, under->y, n, n, 6.2831855f * 0.083333336f * (Real)under->dir, [&]( Int i, Int j )
		{
			for (const Claim *c = found ? nullptr : firstClaim( xl, i, j, CLAIM_GOAL ); c != nullptr && !found; c = c->next)
				found = c->obj == y;
		} );
		return found;
	}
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
	// (the push package P-C, POSCLAIM) x's position claim (RA3Push::claimPos); CSE_RA3_POSCLAIM_OLD=1: where it is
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
// (E3: the trace 20261111T215126Z, f24724: the Hammer's point 40 ahead refused for a conscript in its box). That is
// CSE_RA3_CANSTAND_OLD=1's; else as 69D240 has it, with 690680's own rule (ra3Units690680):
Bool RA3Pathfinder::ra3CanStandAt( Object *obj, const Coord3D &p, Bool ignoreAvoid )
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai == nullptr)
		return FALSE;
	// (e9_stand; IDA round 29 B 29.2.1 (7), E1; its pushes and flags E2) 69D240: no cells -> no; the box [c - h, c + h + odd)^2
	// round p's cell; without a path of its own each cell on the cells and through the ground gate (696FC0); 69C160: each
	// cell on the cells and 69BBF0 (ra3CellUnitRule) with 0x10, a VEHICLE 0x02 and the moving ones looked at, ignoreAvoid
	// (a3 = 1) 0x40, the query's exception left out; then 690680 (ra3Units690680, a7 0, a8 AI+384: queryExcept, else
	// AI+388: 6F0360, getIgnoredObstacleID) == 0 (-1 and a count both refuse)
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
			// (69D37C-69D464, E2) the ground is looked at in [c - h, c + h)^2 only, h = N / 2, on obj's layer: an odd box's last row and column
			// are not, and a one-cell unit's ground is not at all. CSE_RA3_CANSTAND_GATE_OLD=1: the whole box on the ground, as before
			const Bool gateNew = ra3Rules4Game() && !Sage::tiberiumGame() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CANSTAND_GATE_OLD") );
			const Int gateN = gateNew ? sn / 2 * 2 : sn, gateL = gateNew && (Int)sL >= 2 ? (Int)sL : 1;
			for (Int j = sy0; j < sy0 + gateN; ++j)
				for (Int i = sx0; i < sx0 + gateN; ++i)
				{
					const RA3Cell *gc = gateL >= 2 ? ra3CellL( gateL, i, j ) : ra3Cell( i, j );
					if (gc == nullptr)
						return FALSE;
					if (ra3G20GateC( gc, gateNew ? INVALID_ID : sIgnore, ssurf, ra3SurfMask( obj ) ) != 0)	// (69D406: nobody's is let through)
						return FALSE;
				}
		}
		const Bool vehicle = obj->isKindOf( KINDOF_VEHICLE );
		const UnsignedInt qflags = RA3Q_ENEMY | RA3Q_EXCEPT | (vehicle ? RA3Q_FRIEND : 0) | (ignoreAvoid ? RA3Q_AVOID : 0);
		// 69C160, all of it: on a bridge a ground cell far below the deck refuses too. CSE_RA3_CANSTAND_BOX_OLD=1: the units alone, as before
		if (ra3Search23( CSE_LOGIC_ENV("CSE_RA3_CANSTAND_BOX_OLD") ))
		{
			RA3G20Ctx box;
			ra3G20Box( obj, sn, sX, sY, FALSE, sX, sY, qflags, vehicle, FALSE, TRUE, sIgnore, ai->getLocomotorSetValidSurfaces(), box,
				(Int)sL >= 2 && ra3LayersActive() ? (Int)sL : 1 );
			return !box.reject && ra3Units690680( obj, nullptr, sX, sY, sL, sn / 2, sn / 2 + (sodd ? 1 : 0), FALSE, except ) == 0;
		}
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
				if (ra3Rules4Game() && !(CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD") && CSE_LOGIC_ENV("CSE_RA3_ENTER_AIRFIELD_ROUTE_OLD")[0] == '1'))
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
// spliced into its path and optimized again; nullptr: none (76F200's 2). Ours, for CSE_RA3_DETOUR_SEARCH_OLD=1 and
// Command & Conquer 3 alone (the original's, class C18A70: RA3PathDetour.cpp): an A* on
// Red Alert 3's cells like the NORMAL search (ra3Grid20Search: the VS2005 heap on f alone, E N W S NE NW SW SE,
// h = 10 max + 4 min, its ground gate, box and terrain costs, at most 500 cells counted in the frame's budget) but a cell
// whose N x N box holds a blocking unit (an enemy it cannot crush, a friend of a PathPriority not below its; its avoid
// records not left out) is closed, no unit costs,
// a diagonal step only with both its straight neighbours open ("and"), no partial path. Nodes: obj's position, the cells'
// points (20 X + 10 odd N, 20 X + 1 even), the goal cell's point last (E3, trace f24724; r28 A 6.1 said tgt). The splice (as 69E810 / 69D770, in a new path):
// the old path's optimized chain after the new last node, from its segment nearest that node, searched on from the one
// nearest obj. 6B0AE0 =
// 6ADDD0 mode 1 (r28 A 6.1: window 12, the anchor the node after the head, anySuccess FALSE: ra3G20Window as ring 2); the
// new path goes back to ring 2 in the old one's place
Path *RA3Pathfinder::ra3Detour76F( Object *obj, const Coord3D &tgt )
{
	// (the four-switch package B; r32 B R32-09, E1: 6B3C90 gp27.c 5862) over the budget ("count > 2000") a type 10 search
	// (COLLISION FREE QUICK, 6B4E90) only while "++(+0x1C) <= 5" (MaxExtraCollisionResponsePathsPerFrame); refused: none
	// (76F200's 2); CSE_RA3_PF_GATE_OLD=1 (or not rules 4): never refused, as before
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
	// not below mine. (e4_r28 r1-r4, 11-11) r28 A 6.1's literal "every unit's cell closed" (tried in e4_r28 r1)
	// makes the Hammer's search fail round the men in t17b_Arets (r28 A 6.8
	// has it pass them: "c5 / c7 below the Hammer"); 0x3C's rule (moving friends let through) finds a way through the Hammer
	// coming the other way in t12_head's one-tank gap (r28 A 6.8: none there). Men among men (pgap c4, Bs c3): all the same
	const Int myPrio = RA3Push::pathPriority( obj );
	// (e9_stand; IDA round 29 B 29.2.1 (6), E1) C18A70's 69FC20: the goal cell, with a path of its own (always here), goes in;
	// else 690680 (a7 1, a8 the request's ignored obstacle, the parent's box left out) not -1 and the gate; 693D20 adds
	// 690680's count (a8: the original's 0, ours the ignored obstacle, below; -1: 500) to g. The terrain's
	// part (the box, its costs) as before. CSE_RA3_CANSTAND_OLD=1: the unit rule before (a unit that blocks closes the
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
			// (e9_stand c34, the coordinator's decision 11-13; not so in ra3DetourSearch) the original's 693D20 passes a8 = 0 (r29 B 29.2.1 (6),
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
	Path *way = Path::create();
	Coord3D lastPt = from;
	Bool any = FALSE;
	// (P-D PF-07 (2b); 69E810, gp27.c 12789-12850, E1: the old path's nodes after the new tail are relinked as they are, none
	// rebuilt) rules 4 with the bridges' layers and CSE_RA3_G20_NODE_LAYER_OLD unset: the old path's kept nodes keep their z
	// (a deck's; e9d628: bridge_break's dog 628, its goal node on bridge 2 was rebuilt at the ground's 130 under it, the
	// samples toward it went below the deck and 85F8C0 took the ground). The new points as before: the ground's height (our
	// type-10 search here is on the ground's cells). CSE_RA3_G20_NODE_LAYER_OLD=1: every node the ground's height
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
			RA3Path::of(way)->ra3SetRing2Done();	// (B) the move steps push it while not done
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

// CustomSageEngine (rules 4, Red Alert 3's bridges; IDA round 22 reader C, 22.7.2 and its item 6, E1: the original's
// getLayerForDestination is 85F8C0) on a map with Red Alert 3 bridges the layer pick is 85F8C0's (Pathfinder::
// ra3PointLayer): the ground with the water (85B9D0), a bridge when |z - deck| - 1 is below |z - ground|, not over a gap.
// So an order on a bridge's end over the bank (the deck and the ground at one height) goes onto the bridge, as the
// original's; Generals' (below: the height map alone, the nearer strictly) keeps the ground on that tie. No wall layer on
// these maps. CSE_RA3_BRIDGE_LAYERPICK_OLD=1: Generals', as before
Bool RA3Pathfinder::pickHighestLayer( const Coord3D *pos, PathfindLayerEnum &layer )
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_HIGHEST_LAYER_OLD");
	if (!RA3Bridge::any() || !Sage::isRedAlert3Family() || (old != nullptr && old[0] == '1'))
		return FALSE;
	layer = layerUnder( *pos, FALSE );
	return TRUE;
}

PathfindLayerEnum RA3Pathfinder::layerUnder( const Coord3D &pos, Bool overGaps )
{
	const Real GROUND_HANDICAP = 1.0f, DECK_SLACK = 0.0002f;
	PathfindLayerEnum layer = LAYER_GROUND;
	Real nearest = (Real)fabs( pos.z - TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + GROUND_HANDICAP );
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge != nullptr; bridge = bridge->getNext())
	{
		RA3Bridge *ours = overGaps ? RA3Bridge::of( bridge ) : nullptr;
		if (!(ours != nullptr ? ours->ra3OnQuad( &pos ) : bridge->isPointOnBridge( &pos )))
			continue;
		const Real under = pos.z - bridge->getBridgeHeight( &pos, nullptr ) + DECK_SLACK;
		if (under >= 0.0f && under < nearest)
		{
			nearest = under;
			layer = bridge->getLayer();
		}
	}
	return layer;
}

/// 85F8C0 (E1), for TerrainLogic; without a bridge of Red Alert 3's on the map Generals' way finds the same
Bool RA3Pathfinder::pickLayer( const Coord3D *pos, PathfindLayerEnum &layer )
{
	if (!RA3Bridge::any() || !ra3LayerPickOn())
		return FALSE;
	layer = (PathfindLayerEnum)ra3LayerOfPoint( *pos );
	return TRUE;
}
