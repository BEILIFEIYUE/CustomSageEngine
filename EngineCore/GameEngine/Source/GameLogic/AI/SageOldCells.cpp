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

// FILE: SageOldCells.cpp //////////////////////////////////////////////////////////////////////////
// Desc:   the SAGE games' pathfinder with Zero Hour's cells of 10 (SageOldCells.h)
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
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameText.h"
#include "Common/GameAudio.h"
#include "Common/MiscAudio.h"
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

static const Int RA3_PATH_CELL_CAP = 2000;			///< 500 (CB11BC) x 4
static const Int RA3_HIER_CELL_CAP = 5120;			///< 500 x (320 / 100)^2: RA3's blocks are 16 of its cells, ours 10 of ours
static const Int RA3_HIER_CUT_DIST_SQR = 34 * 34;	///< 6AB980's 289 (17 RA3 cells) in our cells
static const Int RA3_HIER_CELL_CAP24 = 3200;
static const Real RA3_ROUTE_NEAR = 60.0f;			///< 6AEA20: 3.0 (RA3 cells) off the route
static const Real RA3_ROUTE_DZ = 20.0f;				///< 6AEA20: 20 in height

// ---------------------------------------------------------------------------------------------------------------------
// CustomSageEngine (push E change 1 rewrite, IDA round 25 A section 8, r25_results_A.md; E1 / E2). Red Alert 3's NORMAL search
// (6B3150 / 69B5E0 / 6AA960) as examineNeighboringCells / internalFindPath run it in the cost mode (m_ra3AllyCostMode:
// computePath's search past standing friends, rules 4 only: RA3Pathfinder::ra3E1R4):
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
// Its switches (each takes one rule back to e1_partial's / Generals' way): CSE_RA3_E1_LINEWALK_OLD, _HEAP_OLD (with the
// diagonal rule), _COST_OLD (Generals' h and turn costs, the corridor in g, +60; CSE_RA3_CORRIDOR_G_OLD=1: the corridor in
// g alone), _CAPCOUNT_OLD (our cells, refused ones not closed, cap 2000 of them), _ANCHOR_OLD, _PINCH20_OLD (the
// optimizer), CSE_RA3_EXTEND_SEED_OLD (the extend)
// ---------------------------------------------------------------------------------------------------------------------
static Bool e1LinewalkOld() { const char *v = CSE_LOGIC_ENV("CSE_RA3_E1_LINEWALK_OLD"); return v != nullptr && v[0] == '1'; }

static Bool e1HeapOld() { const char *v = CSE_LOGIC_ENV("CSE_RA3_E1_HEAP_OLD"); return v != nullptr && v[0] == '1'; }

static Bool e1CostOld() { const char *v = CSE_LOGIC_ENV("CSE_RA3_E1_COST_OLD"); return v != nullptr && v[0] == '1'; }

static Bool e1CorridorGOld() { const char *v = CSE_LOGIC_ENV("CSE_RA3_CORRIDOR_G_OLD"); return v != nullptr && v[0] == '1'; }

static Bool e1CapCountOld() { const char *v = CSE_LOGIC_ENV("CSE_RA3_E1_CAPCOUNT_OLD"); return v != nullptr && v[0] == '1'; }

static Bool e1AnchorOld() { const char *v = CSE_LOGIC_ENV("CSE_RA3_E1_ANCHOR_OLD"); return v != nullptr && v[0] == '1'; }

static Bool e1Pinch20Old() { const char *v = CSE_LOGIC_ENV("CSE_RA3_E1_PINCH20_OLD"); return v != nullptr && v[0] == '1'; }

// (diagnosis) CSE_RA3_E1_LOG=<id> with CSE_RA3_E1_CELLS=x0,y0,x1,y1 (our cells): each cell of the box the cost mode's
// search looks at, opened or refused, with its costs ("[e1cell]"); only prints (so getenv, not CSE_LOGIC_ENV: the logs
// CSE_RA3_E1_LOG / _CELLS change nothing of the logic, here and in "[e1band]" / the optimizer's log below)
static Bool ra3CellLogOn( const Object *obj, Int x, Int y )
{
	static const UnsignedInt s_id = getenv("CSE_RA3_E1_LOG") ? (UnsignedInt)atoi(getenv("CSE_RA3_E1_LOG")) : 0u;
	static Int s_box[4] = { 0, 0, -1, -1 };
	static Bool s_read = FALSE;
	if (!s_read)
	{
		s_read = TRUE;
		const char *b = getenv("CSE_RA3_E1_CELLS");
		if (b != nullptr)
			sscanf(b, "%d,%d,%d,%d", &s_box[0], &s_box[1], &s_box[2], &s_box[3]);
	}
	return s_id != 0u && obj != nullptr && (UnsignedInt)obj->getID() == s_id && x >= s_box[0] && x <= s_box[2] && y >= s_box[1]
		&& y <= s_box[3];
}

/** CustomSageEngine (rules 4; IDA round 21 B, round 23) the start cell of the original's goal adjust (6ACF10 / 690F20: Point_scale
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

//-------------------------------------------------------------------------------------------------
SageOldCells::SageOldCells() : m_blockOfMapCells(nullptr), m_map(nullptr)
{
	PathfindCellInfo::allocateCellInfos();
	reset();
}

SageOldCells::~SageOldCells()
{
	PathfindCellInfo::releaseCellInfos();
}

//-------------------------------------------------------------------------------------------------
/*static*/ Bool SageOldCells::wanted()
{
	return !Sage::isRedAlert3Family() || !ra3Rules4Game() || LogicSwitch::anyOld()
		|| !ra3PathGridWanted() || !SageAIDataSettings::get().isLoaded() || CustomSageRules::pathPart( CustomSageRules::PATH_NAVMESH );
}

//-------------------------------------------------------------------------------------------------
void SageOldCells::reset()
{
	RA3Pathfinder::reset();
	DEBUG_LOG(("Pathfind cell is %d bytes, PathfindCellInfo is %d bytes", sizeof(PathfindCell), sizeof(PathfindCellInfo)));

	delete [] m_blockOfMapCells;
	m_blockOfMapCells = nullptr;

	delete [] m_map;
	m_map = nullptr;

	for (Int i=0; i<=LAYER_LAST; i++) {
		m_layers[i].reset();
	}

	m_openList.reset();
	m_closedList.reset();

	m_ra3HeapOn = false;
	m_ra3PopKey = 0;
	m_ra3Map10 = TRUE;
	m_ra3CapOn = false;
	m_ra3Cap = 0;
	m_ra3TrackBest = false;
	m_ra3HierResume.clear();	// (round 25 C b4)
	m_ra3HierObj = INVALID_ID;
	m_ra3StartCell = nullptr;
	m_ra3Best = nullptr;
	m_ra3BestScore = FLT_MAX;
	m_ra3BestIndex = -1;
	m_ra3HierPath = nullptr;
	m_ra3HierCount24 = false;
	m_zoneManager.reset();

#if RETAIL_COMPATIBLE_PATHFINDING
	s_useFixedPathfinding = false;
	s_forceCleanCells = false;
#endif
}

/** CustomSageEngine (multi-game 1.3.2): a Command & Conquer 3 / Kane's Wrath infantry squad and its members (KindOf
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

//-------------------------------------------------------------------------------------------------
// The map's cells of 10
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
void SageOldCells::internal_classifyObjectFootprint(Object *obj, Bool insert)
{
	if (!m_ra3Map10)
		return;
	internal_classifyObjectFootprint(obj, insert, FALSE);
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
void SageOldCells::classifyFence( Object *obj, Bool insert )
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
 * CustomSageEngine (rules 4; IDA round 23 reader C, 23.7.1: 6A8EB0, 7E2A90, E1): the original's height limit for Red Alert 3's other
 * structures: at most 20 over the water's surface or the ground (Thing::getHeightAboveTerrainOrWater, 7E2A90's measure),
 * not Zero Hour's 10 over the ground (and no blast crater's exception). Rules 4 (physicsPart(PHYS_SHAPES), as the
 * pathfinding width); CSE_RA3_FOOTPRINT_HEIGHT_OLD=1 or CSE_RA3_BRIDGE_PIECE_FOOTPRINT_OLD=1: Zero Hour's, as before. Not
 * done: the original stamps each of the object's shapes at its offset (those at most 20 up), ours the first shape at the
 * object's position (a gatehouse's box is 105 to the side of it in the data: ours sits on the bridge's axis)
 */
static Bool ra3StructureHeightRule(const Object *obj)
{
	const char *pieceOld = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_PIECE_FOOTPRINT_OLD");
	const char *heightOld = CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_HEIGHT_OLD");
	if ((pieceOld != nullptr && pieceOld[0] == '1') || (heightOld != nullptr && heightOld[0] == '1'))
		return FALSE;
	return CustomSageRules::physicsPart(CustomSageRules::PHYS_SHAPES, obj);
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
void SageOldCells::classifyObjectFootprint( Object *obj, Bool insert )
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

	// CustomSageEngine (push E, IDA round 26 A section 8.3: 6A8EB0) Red Alert 3's own cells of a structure (ra3ClassifyObject: its
	// gates, its stamp, its three passes); ours below, as before. CSE_RA3_PINCH_STAMP_OLD=1: after ours, from our cells
	if (!ra3PinchStampOld())
		ra3ClassifyObject(obj, insert);
	// (6A8EB0 -> 6DD330 -> 6B1C90, E1) a unit put on the map claims where it is at once
	// (nothing DO_NOT_CLASSIFY; CSE_RA3_NOCLASSIFY_CLAIM_OLD=1: that too, as before)
	if (insert && m_isMapReady && claimsOn() && !( asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_NOCLASSIFY_CLAIM_OLD") )
		&& RA3GameObjectTemplate::of( obj->getTemplate() ).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_DO_NOT_CLASSIFY ) ))
		claimPos( obj, *obj->getPosition(), obj->getOrientation() );
	if (!m_ra3Map10)
	{
		if (!insert && !obj->isKindOf( KINDOF_BLAST_CRATER ))
			removeUnitFromPathfindMap( obj );
		return;	// (the rest is the cells of 10)
	}

	// CustomSageEngine (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's parts with NO_COLLIDE (the centre pieces and the end
	// caps: the deck, which is the bridge's own layer) take no ground cells and are no steering obstacles, as the bridge
	// towers above; ships pass under them. The gatehouses (no NO_COLLIDE) take theirs. With the rules' "bridge" and Red
	// Alert 3's rule set; CSE_RA3_BRIDGE_FOOTPRINT_OLD=1: as before
	const Bool s_ra3BridgeFootprintOld = CSE_LOGIC_ENV("CSE_RA3_BRIDGE_FOOTPRINT_OLD") && CSE_LOGIC_ENV("CSE_RA3_BRIDGE_FOOTPRINT_OLD")[0] == '1';
	// (IDA round 23 reader C, 23.7.1) with ra3BridgePieceFootprint the centre pieces and end caps are not exempt (6A8EB0 does
	// not look at NO_COLLIDE): they take the water cells under them (below: ra3StampCell); still no steering obstacles
	const Bool ra3PieceFootprint = (obj->isKindOf(KINDOF_BRIDGE_SEGMENT) || obj->isKindOf(KINDOF_BRIDGE_ENDCAP))
		&& CustomSageRules::ruleSetOf(obj) == CustomSageRules::RULESET_RA3 && ra3BridgePieceFootprint();
	if (!s_ra3BridgeFootprintOld && obj->isKindOf(KINDOF_NO_COLLIDE)
		&& (obj->isKindOf(KINDOF_BRIDGE_SEGMENT) || obj->isKindOf(KINDOF_BRIDGE_ENDCAP) || obj->isKindOf(KINDOF_BRIDGE_GATEHOUSE))
		&& CustomSageRules::has(CustomSageRules::FEATURE_RA3_BRIDGES) && CustomSageRules::ruleSetOf(obj) == CustomSageRules::RULESET_RA3
		&& !ra3PieceFootprint) {
		return;
	}

	// CustomSageEngine nav redesign P1-S3: the same structure (its true geometry, not the
	// grid's rasterisation of it) as an ORCA obstacle. No-ops when the steering
	// layer is off; structures only (registerObstacle filters the rest).
	if (TheSteering && !(ra3PieceFootprint && obj->isKindOf(KINDOF_NO_COLLIDE)))	// (23.7.1: a piece, as commit 3: none)
	{
		if (insert)
			TheSteering->registerObstacle(obj);
		else
			TheSteering->unregisterObstacle(obj->getID());
	}

	// CustomSageEngine nav redesign P2-4 / audit A4: the navmesh tiles under the object are rebuilt and the flow fields cleared.
	// (2026-11-01) Only when its cells change: a fence, or a structure's footprint (below, where the grid is changed);
	// before, every object removed (each unit dying in battle5k: 2.4 ms a frame of tiles rebuilt from an unchanged
	// grid). CSE_NAVMESH_DIRTY_OLD=1: every object, as before
	const Bool s_dirtyOld = CSE_LOGIC_ENV("CSE_NAVMESH_DIRTY_OLD") && CSE_LOGIC_ENV("CSE_NAVMESH_DIRTY_OLD")[0] == '1';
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
	// CustomSageEngine (Red Alert 3; IDA round 23 reader C, 23.7.1: 6A8EB0 / 7E2A90, E1): the original's limit, over the water's
	// surface or the ground: 30 for a bridge's centre piece or end cap (ra3BridgePieceFootprint), 20 for the other structures
	// under rules 4 (ra3StructureHeightRule); else Zero Hour's, as before
	const Bool ra3Height = ra3PieceFootprint || ra3StructureHeightRule(obj);
	const Real ra3Up = ra3Height ? obj->getHeightAboveTerrainOrWater() : 0.0f;
	// (a log, not a logic switch) CSE_RA3_BRIDGE_PIECE_LOG=1: each bridge piece in or out, its height, whether it takes cells
	if (ra3PieceFootprint && getenv("CSE_RA3_BRIDGE_PIECE_LOG") != nullptr)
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
	if (ra3PinchStampOld())	// (push E, round 26 A section 8: CSE_RA3_PINCH_STAMP_OLD=1) Red Alert 3's cells from ours
		ra3ClassifyObject(obj, insert);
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
	const RA3Pathfinder *pf = RA3Pathfinder::get();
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
 * CustomSageEngine (Red Alert 3, bridges; IDA round 23 reader C, 23.7.1: 6A7900, E1): a cell under a bridge's centre piece or end
 * cap (waterOnly): a water cell alone is taken (the original's cell types 1 and 7 for the pieces' KindOf CAN_BUILD_ON_WATER
 * and CAN_BUILD_ON_DEEP_WATER; never land), and not for a dying piece's rubble (its cells stay water: it is gone at once);
 * (Route 1 Batch R1-3, 0x6A8EB0, E1 + E2: CSE_RA3_WATER_STRUCT_OBSTACLE_OLD) a water-buildable structure (!waterOnly) also
 * stamps water cells whose water depth matches CAN_BUILD_ON_WATER / CAN_BUILD_ON_DEEP_WATER as CELL_OBSTACLE.
 */
static Bool ra3StampCell(PathfindCell &cell, Object *obj, const ICoord2D &pos, Bool waterOnly)
{
	if (!waterOnly)
	{
		if (cell.getType() == PathfindCell::CELL_WATER && RA3Pathfinder::ra3WaterStructObstacleOn() && ra3ObjCanTakeWaterCell(obj, pos))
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
	const Bool waterStruct = !waterOnly && RA3Pathfinder::ra3WaterStructObstacleOn() && t != nullptr &&
		(RA3GameObjectTemplate::of(t).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_WATER) ||
		 RA3GameObjectTemplate::of(t).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_CAN_BUILD_ON_DEEP_WATER));
	if (waterOnly || waterStruct)
		SageOldCells::classifyMapCell(i, j, &cell);
	return true;
}

void SageOldCells::internal_classifyObjectFootprint( Object *obj, Bool insert, Bool ra3WaterOnly )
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
	// CustomSageEngine (Red Alert 3, bridges, 23.7.1): a bridge piece took water cells alone (ra3StampCell): no land cell round it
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
 * Classify all cells in grid as obstacles, etc.
 */
void SageOldCells::classifyMap()
{
	if (!m_ra3Map10)
	{
		ra3BuildCells();	// (6A8B60)
		return;
	}
	Int i, j;
	// for now, sample cell corners and classify cell accordingly
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			classifyMapCell( i, j, &m_map[i][j]);
		}
	}
	// CustomSageEngine (push E, IDA round 26 A section 8.2: 6A8B60) Red Alert 3's own cells, from our cells as classified before
	// Generals' cliff rings below (the original has none)
	ra3BuildCells();
	// CustomSageEngine (push E rewrite 3, e4_grid20; IDA round 27 B 8.2, 6891F0, rules 4 only: ra3Classify20On): our cells take Red
	// Alert 3's 20-unit rule: a block of 2 x 2 of ours is a cliff when its cell of Red Alert 3 is (any of its four samples a
	// cliff; deep water's clear neighbours), and Generals' three passes below (the 8-neighbour expansion, pinched -> cliff,
	// the pinched border) are not done. STAND-IN: our water cells stay as classifyMapCell made them (the depths not
	// exported). CSE_RA3_CLASSIFY20_OLD=1: Generals' passes, as before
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
 * CustomSageEngine (Red Alert 3, bridges, commit 4): a Red Alert 3 bridge's layer's cells classified again after its broken
 * stretches changed (TerrainLogic::setRA3BridgeGaps): the deck's cells over them off the bridge, the ground or water
 * cells under them free (PathfindLayer::classifyLayerMapCell); the zones marked dirty as changeBridgeState does, the
 * navmesh's tiles over it and the flow fields as an obstacle's change (classifyObjectFootprint)
 */
void SageOldCells::reclassifyRA3Bridge(Bridge *theBridge)
{
	if (theBridge == nullptr || (m_map == nullptr && m_ra3Map10))
		return;
	// CustomSageEngine (e6_r30; r30 A B5: 863210 / 8632E0 -> 695E40) a stretch broken or the bridge repaired: its layer paved again at
	// once (694DE0; the zones made again before the next frame's searches)
	if (m_ra3LayersBuilt && (Int)theBridge->getLayer() >= 2)
		ra3PaveLayer( (Int)theBridge->getLayer() );
	if (!m_ra3Map10)
		return;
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

/// (6ADB10) the zones are there before the first frame's scripts ask
// (Command & Conquer 4's walls are walked on in them)
Bool SageOldCells::ra3Map10Wanted() const
{
	return !ra3Rules4Game() || Sage::tiberiumGame() || LogicSwitch::anyOld() || !ra3PathGridWanted() || m_numWallPieces > 0
		|| !SageAIDataSettings::get().isLoaded() || CustomSageRules::pathPart( CustomSageRules::PATH_NAVMESH );
}

/// a bridge's cells are its layer's own (694DE0), paved again by reclassifyRA3Bridge
void SageOldCells::changeBridgeState( PathfindLayerEnum layer, Bool repaired )
{
	if (m_ra3Map10)
		oldChangeBridgeState( layer, repaired );
}

void SageOldCells::newMap()
{
	m_ra3Map10 = ra3Map10Wanted();
	if (m_ra3Map10)
		oldNewMap();
	else
		newMap20();
	if (ra3ZoneTablesOn())
		ra3ZoneRebuild();
}

PathfindLayerEnum SageOldCells::oldAddRA3Bridge( PathfindLayerEnum layer )
{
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

void SageOldCells::oldSample( Int X, Int Y, Bool &cliff, Bool &water ) const
{
			for (Int j = 2 * Y; j <= 2 * Y + 1; ++j)
				for (Int i = 2 * X; i <= 2 * X + 1; ++i)
				{
					if (m_map == nullptr || i < m_extent.lo.x || i > m_extent.hi.x || j < m_extent.lo.y || j > m_extent.hi.y)
						continue;
					const PathfindCell::CellType ct = m_map[i][j].getType();
					if (ct == PathfindCell::CELL_CLIFF)
						cliff = TRUE;
					else if (ct == PathfindCell::CELL_WATER)
						water = TRUE;
				}
}

Bool SageOldCells::oldStampedBy( ObjectID id, Int X, Int Y )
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
	return mine;
}

Bool SageOldCells::oldZonesMade()
{
	if (m_zoneManager.needToCalculateZones() && !ra3NoGeneralsZones()) {	// (P-B PF-09: none under rules 4)
		const Int64 zb0 = PerfStats::g_enabled ? PerfStats::now() : 0;	// (c51, reads only)
		m_zoneManager.calculateZones(m_map, m_layers, m_extent);
		if (zb0 != 0)
			PerfStats::zoneBuild(PerfStats::ZB_GENERALS, PerfStats::now() - zb0);
		PerfStats::pathfindZones();	// -perfReport: count it (reads only)
		// CustomSageEngine (rules 4, the dock package, the coordinator 11-15) the original makes its zones and serves the requests
		// in one frame: 6B4C00 (GameLogic_update's) calls 6A8AB0 (6A54A0 when +86264 / +86265, then 6A4430 each frame) and
		// then 6B45F0; 6B3C90 (a request's dispatch) has only the budget gate (r27 gs27.c, r19 goal.c, E1). So under rules
		// 4 the frame Generals' zones are made goes on to the requests (perf: "summary zoneframes", those frames'
		// pathfinding). Default OFF (CSE_RA3_ZONE_SAMEFRAME_ON=1 turns it on; rules 2 / 3: never): none that frame, as Generals',
		// until the budget package brings 6B3C90's budget gate with it: without it c54p's r4_2 frame 14162 (a zones frame: the
		// zones 18.04 ms, the requests about 5.4) took 34.69 ms, about 29.3 without the requests (the coordinator 11-15)
		// (P-B PF-09) the four-switch package A has the budget gate (6B4160): served in that frame by default under rules 4;
		// CSE_RA3_ZONE_SAMEFRAME_OLD=1: none that frame, as before (CSE_RA3_ZONE_SAMEFRAME_ON=1 still serves them; with
		// CSE_RA3_GENERALS_ZONES_OLD unset no rules-4 frame makes Generals' zones, so this holds for that switch =1)
		if (!ra3Rules4Game() || (ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZONE_SAMEFRAME_OLD") ) && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_ZONE_SAMEFRAME_ON") )))
		{
			m_ra3ZonesSkipFrame = TheGameLogic->getFrame() + 1;	// (A: the frame's other batch skips too)
			return TRUE;
		}
	}

	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// Who stands where in them
//-------------------------------------------------------------------------------------------------

void SageOldCells::oldClaimAircraftGoal( Object *obj, const ICoord2D &newCell, Int radius, Int numCellsAbove )
{
	if (!ra3Claims10())
		return;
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

void SageOldCells::oldUnclaimGoal( Object *obj, const ICoord2D &goalCell, Int radius, Int numCellsAbove )
{
	ICoord2D cellNdx;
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

void SageOldCells::oldClaimGoal( Object *obj, PathfindLayerEnum layer, const ICoord2D &newCell, Int radius, Int numCellsAbove, Bool doLayer, Bool doGround )
{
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

void SageOldCells::oldClaimPos( Object *obj, PathfindLayerEnum layer, const ICoord2D &curCell, const ICoord2D &newCell, Int radius, Int numCellsAbove,
	Bool doLayer, Bool doGround )
{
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

void SageOldCells::oldUnclaimPos( Object *obj, PathfindLayerEnum layer, const ICoord2D &curCell, Int radius, Int numCellsAbove )
{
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

void SageOldCells::oldUnclaimAirGoal( Object *obj, const ICoord2D &gc, Int n )
{
	ICoord2D ndx;
	for (ndx.x = gc.x - n; ndx.x < gc.x + n; ++ndx.x)
		for (ndx.y = gc.y - n; ndx.y < gc.y + n; ++ndx.y)
		{
			PathfindCell *cell = getCell( LAYER_GROUND, ndx.x, ndx.y );
			if (cell != nullptr && cell->getGoalAircraft() == obj->getID())
				cell->setGoalAircraft( INVALID_ID, ndx );
		}
}

void SageOldCells::oldClaimAirGoal( Object *obj, const ICoord2D &gc, Int n )
{
	if (!ra3Claims10())
		return;
	ICoord2D ndx;
	for (ndx.x = gc.x - n; ndx.x < gc.x + n; ++ndx.x)
		for (ndx.y = gc.y - n; ndx.y < gc.y + n; ++ndx.y)
		{
			PathfindCell *cell = getCell( LAYER_GROUND, ndx.x, ndx.y );
			if (cell != nullptr)
				cell->setGoalAircraft( obj->getID(), ndx );
		}
}

Bool SageOldCells::oldAirGoalFree( Int X, Int Y, Int h, Bool odd, ObjectID me )
{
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
}

Bool SageOldCells::oldAirCellFree( const Object *obj, Int i, Int j ) const
{
				for (Int q = 0; q < 4; ++q)
				{
					PathfindCell *cell = const_cast<SageOldCells *>( this )->getCell( LAYER_GROUND, 2 * i + (q & 1), 2 * j + (q >> 1) );
					if (cell != nullptr && cell->isAircraftGoal() && cell->getGoalAircraft() != obj->getID())
						return FALSE;
				}
	return TRUE;
}

Bool SageOldCells::oldAirSpotFree( const Object *obj, Int i, Int j )
{
				for (Int k = 2 * i; k <= 2 * i + 1; ++k)
					for (Int l = 2 * j; l <= 2 * j + 1; ++l)
					{
						PathfindCell *cell = getCell( LAYER_GROUND, k, l );
						const ObjectID other = cell != nullptr ? cell->getGoalAircraft() : INVALID_ID;
						if (other != INVALID_ID && other != obj->getID())
							return FALSE;
					}
	return TRUE;
}

Int SageOldCells::oldUnitsInCell( Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	Int count = 0;
	ObjectID looked[32];
	Int numLooked = 0;
	for (Int j = 2 * ry - 2; j <= 2 * ry + 3; ++j)
		for (Int i = 2 * rx - 2; i <= 2 * rx + 3; ++i)
		{
			PathfindCell *cell = getCell( layer, i, j );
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
			const Int un = RA3Pathfinder::ra3FootprintN( u );
			Int ux0, uy0;
			// (the push package P-C, POSCLAIM; t20p1_decode 2-2 / _p3 6-1, E3 + E2: 78E670 -> 6B1C90 after each ground move step,
			// its cell 68EFE0's, N x N) the claim where its move step left it this frame (RA3Push::claimPos), none at a special
			// node (6EFAC0: RA3Push::onSpecialNode); CSE_RA3_POSCLAIM_OLD=1: where it is, as before
			Coord3D up = *u->getPosition();
			if (RA3Push::posClaimOn())
			{
				if (RA3Push::onSpecialNode( u ))
					continue;
				RA3Push::claimPos( u, up );
			}
			RA3Pathfinder::ra3Box( un, up, ux0, uy0 );
			if (rx < ux0 || rx >= ux0 + un || ry < uy0 || ry >= uy0 + un)
				continue;
			if (count < maxOut)
				out[count++] = id;
		}
	return count;
}

Int SageOldCells::oldGoalUnitsInCell( Int rx, Int ry, PathfindLayerEnum layer, ObjectID *out, Int maxOut )
{
	Int count = 0;
	ObjectID looked[32];
	Int numLooked = 0;
	for (Int j = 2 * ry - 2; j <= 2 * ry + 3; ++j)
		for (Int i = 2 * rx - 2; i <= 2 * rx + 3; ++i)
		{
			PathfindCell *cell = getCell( layer, i, j );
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
			if (u == nullptr || !ra3GoalCellOf( this, u, gX, gY ))
				continue;
			const Int un = RA3Pathfinder::ra3FootprintN( u );
			const Int ux0 = gX - un / 2, uy0 = gY - un / 2;
			if (rx < ux0 || rx >= ux0 + un || ry < uy0 || ry >= uy0 + un)
				continue;
			if (count < maxOut)
				out[count++] = id;
		}
	return count;
}

Bool SageOldCells::oldSqueezeStepFits( const Object *obj, PathfindLayerEnum layer, Int n, Int x0, Int y0, const Object *rideIn, Bool horde, Bool throughInfantry,
	Bool throughEnemyVehicles )
{
	const ObjectID me = obj->getID();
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
						if (k == 1 && ra3SentTogether( obj, u ))
							continue;
						return FALSE;
					}
				}
	return TRUE;
}

Bool SageOldCells::oldStandClaim( Object *obj, Int stCi, Int stCj, PathfindLayerEnum stLayer, ObjectID ignore, Bool standPTI, Bool standPTEV )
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
}

/**
 * Checks to see if obj can occupy the pathfind cell at x,y.
 * Returns false if there is another unit's goal already there.
 * Assumes your locomotor already said you can go there.
 */
Bool SageOldCells::checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell)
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

			if (checkForAircraft && !ra3Claims10()) {
				if (ra3GoalRefused( obj, i, j, layer, TRUE, FALSE ))
					return false;
				continue;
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

			if (!ra3Claims10()) {
				if (ra3GoalRefused( obj, i, j, layer, FALSE, FALSE ))
					return false;
				continue;
			}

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

			// CustomSageEngine (1.3.2): a squad's members and the squad share their places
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

Bool SageOldCells::ra3GoalRefused( const Object *obj, Int x, Int y, PathfindLayerEnum layer, Bool aircraft, Bool original ) const
{
	const Int L = (Int)layer >= 2 ? (Int)layer : 1;
	if (x < 0 || y < 0)
		return FALSE;
	if (aircraft)
		return claimedByOther( L, x / 2, y / 2, CLAIM_AIR_GOAL, obj );
	const AIUpdateInterface *ai = obj != nullptr ? obj->getAI() : nullptr;
	const ObjectID ignore = ai != nullptr ? ai->getIgnoredObstacleID() : INVALID_ID;
	for (const Claim *c = firstClaim( L, x / 2, y / 2, CLAIM_GOAL ); c != nullptr; c = c->next)
	{
		Object *u = c->obj;
		if (u == obj || (ignore != INVALID_ID && u->getID() == ignore))
			continue;
		if (obj == nullptr)
			return TRUE;
		if (sameSquad( obj, u ))
			continue;
		if (obj->getRelationship( u ) == ALLIES)
			return TRUE;
		if (RA3Push::standsAtGoal( u ) && !(original ? RA3Push::crushes( obj, u, TRUE ) : obj->canCrushOrSquish( u, TEST_CRUSH_OR_SQUISH ))
			&& !(original && u->isKindOf( KINDOF_INFANTRY )
				&& RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra( RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY )))
			return TRUE;
	}
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
// Where one may go to
//-------------------------------------------------------------------------------------------------

Bool SageOldCells::checkForAdjust(Object *obj, const PathfindLocoProps& locomotorSet, Bool isHuman,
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

/**
 * CustomSageEngine (Red Alert 3, rules 4, M3 commit D2; IDA round 21 B 21.5.2 and "CHANGE FOR PUSH D" 4, E1 push21.c 2040-2252):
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
void SageOldCells::adjustGoalRA3(Object *obj, Coord3D *dest)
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
 * CustomSageEngine (Red Alert 3, rules 4; IDA round 23 23.2.1-23.2.3, E1: sh23.c 6A6E40 (422), 69FCF0 (1382); 6DD350 -> 68C030: E2)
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
Bool SageOldCells::ra3GoalFits(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell)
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
	const Bool rauPtevOn = !(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD") && CSE_LOGIC_ENV("CSE_RAU_GRINDER_COLLIDE_OLD")[0] == '1');
	const Bool pathThroughInfantry = obj != nullptr && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_INFANTRY);
	const Bool pathThroughEnemyVehicles = rauPtevOn && obj != nullptr && RA3GameObjectTemplate::of(obj->getTemplate()).hasKindOfExtra(RA3GameObjectTemplate::RA3_KIND_PATH_THROUGH_ENEMY_VEHICLES);
	for (Int i = cellX - iRadius; i < cellX + numCellsAbove; i++) {
		for (Int j = cellY - iRadius; j < cellY + numCellsAbove; j++) {
			PathfindCell *cell = getCell(layer, i, j);
			if (!cell) {
				return false;
			}
			if (checkForAircraft && !ra3Claims10()) {
				if (ra3GoalRefused( obj, i, j, layer, TRUE, TRUE ))
					return false;
				continue;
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
			if (!ra3Claims10()) {
				if (ra3GoalRefused( obj, i, j, layer, FALSE, TRUE ))
					return false;
				continue;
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

Bool SageOldCells::checkForPossible(const Object *obj, Bool isCrusher, Int fromZone,  Bool center, const PathfindLocoProps& locomotorSet,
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
Bool SageOldCells::adjustToPossibleDestination(Object *obj, const PathfindLocoProps& locomotorSet,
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
		// CustomSageEngine (GZ5 step 1 B, rules 4 without Generals' zones; the coordinator 11-16) the goal cell reached from the object by
		// 6AF940 (ra3QuickReach, ignore 0), as GZ2's checkForPossible in the spiral below (which then needs no zone1). The
		// original's counterpart is not known: STAND-IN. CSE_RA3_GZ_QUICK2_OLD=1 (or CSE_RA3_GZ_QUICK_OLD=1): the zones, as before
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

/** CustomSageEngine (rules 4): Red Alert 3's pathfinding size (688230; IDA round 15, 15.3.4, E2): the diameter twice the
	bounding circle's radius (the object's cached radius, +288), raised to 40 when 20 < d < 40; a positive
	PathfindDiameter (template +272, default -1) instead (not imported: no SDK data sets one); then trunc(d x 0.05 + 0.3)
	cells of the original's grid of 20, 0 -> 1. In our cells of 10: twice that (a Hammer, d 48.8: 2 cells, 40 wide, 4 of
	ours; Generals' rule below gives it 5, which a 50 gap on our grid does not have; a Conscript, d 10: 1 cell, 20 wide,
	2 of ours, Generals' 1). For Red Alert 3's objects with the physics' shapes part on (rules 4);
	CSE_RA3_PATHDIAM_OLD=1: Generals' rule. 0: Generals' rule */
/** CustomSageEngine (rules 4, P0-4 rules-4 health check, aitransport, 2026-11-06): the point nearest pos where obj's footprint may
	stand, as findPath asks of its goal (checkDestination on pos's layer, with the object's radius and centring): pos's own
	cell, then the rings round it (3 cells out at most), each in a fixed order (rows up, cells left to right); the point is
	the cell's as findPath reads a goal (its centre, or its corner when the width is even). FALSE, pos unchanged, when none.
	For NavMeshSystem::findPathOverRA3Bridge's grid leg over a bridge, whose far point (2 cells beyond the bridge's end)
	may not take an even-width footprint */
Bool SageOldCells::nearestStandableRA3(const Object *obj, Coord3D *pos)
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

void SageOldCells::oldAdjustGoalRA3v23( Object *obj, Coord3D *dest, Int iRadius, Bool center, Int w, Bool ra3Grid, Int step, PathfindLayerEnum layer,
	const ICoord2D &cell )
{
	const ObjectID me = obj->getID();
	// (the user's option (a), 2026-11-07) only an occupied goal is adjusted: when the footprint fits at the asked point's
	// own cell (ours, the 10-grid), the goal stays exactly where it was asked. The original's goals sit on its 20-grid,
	// but ours claim, push and crush on the 10-grid: snapping a free goal moved the encounters (t12_head, t12_merge,
	// voices); an occupied one goes to the 20-grid as round 23 reads 6ACF10 (spiderhole, test16-1)
	// (e4_grid20, IDA round 27 B 8.1: 6ACF10 has no such test) CSE_RA3_GOAL_SNAP_ALWAYS_OLD=1: option (a), as before
	if ((CSE_LOGIC_ENV("CSE_RA3_GOAL_SNAP_ALWAYS_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_SNAP_ALWAYS_OLD")[0] == '1') || !ra3Rules4Game())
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

const char *SageOldCells::oldGoalClaimed( Object *obj, PathfindLayerEnum bl, Int i, Int j )
{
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
							return "a friend's goal claim";
						if (RA3Push::standsAtGoal(u) && !obj->canCrushOrSquish(u, TEST_CRUSH_ONLY))
							return "a standing enemy's goal claim";
					}
	return nullptr;
}

Bool SageOldCells::oldAdjustGoalNearestRA3( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, Bool pick )
{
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
	// (SG2, PICK_ASKEDZ; see ra3G20AdjustGoal) pick's height 693A00's; CSE_RA3_PICK_ASKEDZ_OLD=1: the layer's height, as before
	const Bool askedZ = pick && !ra3PickPointOld() && ra3Rules4Game() && !ra3PickAskedZOld();
	const Real goalZ = askedZ ? ra3PickHeight(obj, goal) : TheTerrainLogic->getLayerHeight(goal.x, goal.y, layer);
	// (c50, ADJUST_REACH / PICK_POINT: see ra3G20AdjustGoal) the stand-in on our cells (in a rules-4 game: the units without
	// the ground, ships) with the same tests: 6AF940 for the reach (CSE_RA3_ADJUST_REACH_OLD=1: our quick path), and for pick
	// 6B1580's window 60 and ignore (CSE_RA3_PICK_POINT_OLD=1: 6B0180's)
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
	// CustomSageEngine (rules 4, SG2 11-22, E30; 69FCF0's 696FC0, E1: see ra3G20AdjustGoal) the stand-in's footprint on the 20-unit
	// cells under it for the unit's surfaces (a ship's goal on the land: pt1 3350, t21r5 step 3); CSE_RA3_GOAL_SURFGATE_OLD=1: not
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
		// layer only); CSE_RA3_GOAL_SURFGATE_OLD=1: not, as before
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
	// (e4_grid20, B 8.1: always snapped) CSE_RA3_GOAL_SNAP_ALWAYS_OLD=1: option (a), as before
	if ((CSE_LOGIC_ENV("CSE_RA3_GOAL_SNAP_ALWAYS_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_SNAP_ALWAYS_OLD")[0] == '1') || !ra3Rules4Game())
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
	// the Naginata's goal on land (naval) found no water 115 away. CSE_RA3_GOAL_NEAREST_AREA_OLD=1: 400 cells, as before
	const Bool areaOld = CSE_LOGIC_ENV("CSE_RA3_GOAL_NEAREST_AREA_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_NEAREST_AREA_OLD")[0] == '1';
	Int remaining = SagePathfindSettings::get().m_maxCellsAdjustToNearestValidCell * ((step == 1 && w != 0 && !areaOld) ? 4 : 1);
	Int dx = 0, dy = 0;
	// (test16-1, E3) a tie of the nearest: the smaller x offset first (both recorded stops took (-1, 0) where (0, -1) and
	// (0, +1) also fitted). CSE_RA3_GOAL_NEAREST_TIE_OLD=1: the spiral's first, as before
	// (e4_grid20, B 8.1: 68D810 keeps the spiral's first, d2 < best) the -x rule only with CSE_RA3_GOAL_TIE_WEST_OLD=1;
	// CSE_RA3_GOAL_NEAREST_TIE_OLD (the spiral's first) is the default now: retired (a notice when it is set)
	// (rules 4 only, ra3Rules4Game; otherwise as HEAD: the -x rule unless CSE_RA3_GOAL_NEAREST_TIE_OLD=1)
	const Bool tieOld = ra3Rules4Game() ? !(CSE_LOGIC_ENV("CSE_RA3_GOAL_TIE_WEST_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_TIE_WEST_OLD")[0] == '1')
		: (CSE_LOGIC_ENV("CSE_RA3_GOAL_NEAREST_TIE_OLD") && CSE_LOGIC_ENV("CSE_RA3_GOAL_NEAREST_TIE_OLD")[0] == '1');
	{
		static Bool s_noted = FALSE;
		if (!s_noted && ra3Rules4Game() && CSE_LOGIC_ENV("CSE_RA3_GOAL_NEAREST_TIE_OLD") != nullptr)
		{
			s_noted = TRUE;
			fprintf(stderr, "[ra3] CSE_RA3_GOAL_NEAREST_TIE_OLD is retired (the spiral's first is the default; CSE_RA3_GOAL_TIE_WEST_OLD=1: the -x rule)\n");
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

void SageOldCells::oldSnapClosestGoalPosition( Object *obj, Coord3D *pos )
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

Bool SageOldCells::oldAdjustDestination( Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest )
{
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

RA3Locomotor *SageOldCells::oldBestLocomotor( PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet, const Coord3D *pos ) const
{
		const Int fx = REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE);
		const Int fy = REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE);
		const PathfindCell *cell = const_cast<SageOldCells *>(this)->getCell(layer, fx, fy);
		const PathfindCell::CellType celltype = cell ? cell->getType() : PathfindCell::CELL_CLEAR;
		return locomotorSet->findLocomotor(validLocomotorSurfacesForCellType(celltype));
}

//-------------------------------------------------------------------------------------------------
// What stops one there
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/// 68B0B0 (E1): may a mover with these surfaces be over the point's cell; a structure's cell and an impassable one: yes. The original reads
/// its 20-unit cell and the mover template's own surface bits; this is our 10-unit cell and our bits
Bool SageOldCells::validMovementTerrain( PathfindLayerEnum layer, LocomotorSurfaceTypeMask legalSurfaces, const Coord3D *pos)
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
	const Bool byType = asOriginal( CSE_LOGIC_ENV("CSE_RA3_TERRAINTYPE_OLD") );	// (68B0B0: the cell's bits 4-9 not 1, its type 0)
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
Bool SageOldCells::validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces,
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
Bool SageOldCells::checkForMovement(const Object *obj, TCheckMovementInfo &info)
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

// (e7_surf) ra3Surfaces (RA3Pathfinder::ra3SurfMask, not 0): the ground's cell by 696FC0: a structure's (4) of the ignored object
// passes; else its type's CB122C against the bits (a crushable obstacle's 9 for a unit with CRUSHABLE_OBSTACLE, ...)
static Bool ra3CellGroundBlocked( RA3Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer, Bool isCrusher,
	LocomotorSurfaceTypeMask surfaces, ObjectID ignoreId = INVALID_ID, UnsignedInt ra3Surfaces = 0, const Object *obj = nullptr )
{
	if (layer == LAYER_GROUND && pf->ra3PinchClassOn() && !ra3PinchStampOld())
	{
		const RA3Pathfinder::RA3Cell *c = pf->ra3Cell( rx, ry );
		if (c == nullptr)
			return TRUE;
		// CustomSageEngine (rules 4, M2) 696E40: an ore node's structure cell passes a miner leaving its factory
		if (c->type == 4 && ra3LeavingOreNodePass( obj, c->owner ))
			return FALSE;
		if (ra3Surfaces != 0)
		{
			if ((ra3Surfaces & RA3Pathfinder::RA3_SURF_HUMAN) != 0 && (c->flags & RA3Pathfinder::RA3_CELL_HUMAN_CLOSED) != 0)
				return TRUE;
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

// a cell of Red Alert 3 by an obstacle (cell+0xE bit 0; off the map: so): (push E, round 26 A section 8.4.4) on the ground
// its own flag (6A01E0 8310: the line's own cell alone); else (other layers, CSE_RA3_PINCH_CLASS_OLD=1) one of our four in
// it pinched (e2's stand-in, round 25 A 25.1.4 (3))
static Bool ra3CellPinched( RA3Pathfinder *pf, Int rx, Int ry, PathfindLayerEnum layer )
{
	if (layer == LAYER_GROUND && pf->ra3PinchClassOn())
	{
		const RA3Pathfinder::RA3Cell *c = pf->ra3Cell( rx, ry );
		return c == nullptr || (c->flags & RA3Pathfinder::RA3_CELL_PINCHED) != 0;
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

/*static*/ Int SageOldCells::ra3TerrainLineCallback( Pathfinder *pf, PathfindCell *from, PathfindCell *to, Int to_x, Int to_y, void *userData )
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

Bool SageOldCells::ra3SearchStep( const Object *obj, PathfindCell *parentCell, const ICoord2D &newCoord, Bool centerInCell,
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
	// CSE_RA3_E1_NODEBOX_OLD=1: round the corner nearest the cell's point (e2's ra3Box)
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

/**
 * CustomSageEngine (rules 4, M3; round 17 fresh check: the path is flagged blocked by an ally only when the planner must go over
 * a standing friend; test11 crowd / S2, test12 B, E3): the path's footprint, walked as moveAlliesRA3 walks it, is over a
 * cell of a standing friend (checkForMovement's allyFixedCount: a friendly unit on its own goal cell, not obj, as the
 * grid's search sees it). Cost: the path's cells times the footprint's (at most 25), up to the first such cell
 */
Bool SageOldCells::ra3PathOverStandingAllies(const Object *obj, Path *path)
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

Bool SageOldCells::oldLineQuery( const Object *obj, const Coord3D &from, const Coord3D &to, UnsignedInt flags, Bool optimizer, Bool *passedFriends,
	Bool firstCellExempt, Bool lineMoving, PathfindLayerEnum layer, LocomotorSurfaceTypeMask surfaces )
{
	const AIUpdateInterface *ai = obj->getAI();
	const Bool isCrusher = obj->getCrusherLevel() > 0;
	// the ground along the line on our cells (the optimizer's: a cell by an obstacle, pinched, blocks: cell+0xE bit 0, on
	// Red Alert 3's cells, below; CSE_RA3_E1_PINCH20_OLD=1: on ours, here, as before); before the optimizer's first success
	// the start's cell is not gated (firstCellExempt, 68B140 +94)
	const Bool pinch20 = optimizer && !e1Pinch20Old();
	// (push E, round 26 A 8.4.6) the optimizer's line goes node to node: the boxes at its ends are the nodes' (ra3NodeBox: the
	// cell of Red Alert 3 the node is in); between them, and the 0x3E query's from the unit, as before (the walk 6A33E0 /
	// 696570: round 27). CSE_RA3_E1_NODEBOX_OLD=1: all round the nearest corner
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
	// CustomSageEngine (rules 4, M1 / MR-11; IDA round 38 R38-08 (a): 786940 sets the query's +0x28 to !HARVESTER, 786B27-786B37, E2;
	// 6A01E0 line38.c, E1: with it 0 the first box is tested with the flag 0x4 off, so 69BBF0 skips 696FC0 for the whole box,
	// and the cell's own 696FC0 is skipped too; from the second box 69C2E0 tests the cells under the box before with 696FC0,
	// no object, and counts them) a miner's line (786940's: not the optimizer's) tests no ground in its first box (its own
	// refinery's cells under it pass), from the second box on the ground of the cells under the box before too, the unit
	// rule on the new cells only. CSE_RA3_LINE_HARVBOX_OLD=1: as before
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

struct RA3ViewAttackBlockedStruct
{
	const Object *obj;
	const Object *victim;
	const PathfindCell *victimCell;
	Int		skipCount;
};

/*static*/ Int SageOldCells::linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	SageOldCells *pf = static_cast<SageOldCells *>(pathfinder);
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

Bool SageOldCells::isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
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

/// 69FED0 (E1; 6A3DB0 from the attack path's 786C80) is the original's view test, by the weapon's own line of sight flag. This is the KindOf's
static ObjectID ra3ContainerID(const Object* o)
{
	const Object* container = o ? o->getContainedBy() : nullptr;
	return container ? container->getID() : INVALID_ID;
}

/*static*/ Int SageOldCells::attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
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

Bool SageOldCells::oldViewBlocked( const Object *attacker, const Coord3D &attackerPos, const Object *victim, const Coord3D &victimPos )
{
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

/*static*/ Int SageOldCells::segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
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

Int SageOldCells::oldSegmentIntersects( const Coord3D &fromPos, const Coord3D &toPos, RA3SegmentIntersectsStruct &info )
{
	return iterateCellsAlongLine(fromPos, toPos, LAYER_GROUND, segmentIntersectsBuildingCallback, &info);
}

Bool SageOldCells::oldMoveAllies( Object *obj, Path *path )
{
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

Bool SageOldCells::oldMoveAlliesRA3( Object *obj, Path *path )
{
	// (M3 commit D2, round 20 A 20.4.2 and item 7, E1: 694930 / 68BCB0) the asking is this walk, for any idle, pathless
	// friend on the footprint, with no crush or type test (item 7, CSE_RA3_FOOTPRINT_YIELD_ON=1, off by
	// default: E1 mechanism, but something else in the original produces test11 S2, asked in IDA round 22; with it
	// ra3ForwardYield is off); in each cell
	// the first that passes 68BCB0 is asked (below). When 6A05F0 runs is open (round 21, request 5): round 17's gate
	// (70CD00, E1: a path flagged blocked by an ally) is kept. CSE_RA3_FOOTPRINT_YIELD_ANYPATH=1 (a test): every new path
	const Bool s_anyPath = CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_YIELD_ANYPATH") && CSE_LOGIC_ENV("CSE_RA3_FOOTPRINT_YIELD_ANYPATH")[0] == '1';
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

//-------------------------------------------------------------------------------------------------
// The searches on them
//-------------------------------------------------------------------------------------------------

//
// Releases the cells on the open & closed lists.
//
void SageOldCells::cleanOpenAndClosedLists() {
	PerfStats::PathScope perfScope(PerfStats::PP_CLEAN);	// -perfReport (R9.5): reads only
	Int count = 0;
	// CustomSageEngine (push E change 1): the cells left in Red Alert 3's heap (open, not linked)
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

void SageOldCells::ra3HeapSiftUp( Int h, const RA3HeapEntry &e )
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

void SageOldCells::ra3HeapPush( PathfindCell *cell, UnsignedInt key )
{
	RA3HeapEntry e;
	e.key = key;
	e.cell = cell;
	m_ra3Heap.push_back( e );
	ra3HeapSiftUp( (Int)m_ra3Heap.size() - 1, e );
}

PathfindCell *SageOldCells::ra3HeapPop()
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
		// (an older entry of a cell put in again by the line walk, CSE_RA3_E1_LINEWALK_OLD=1: passed over)
		if (cell == nullptr || !cell->hasInfo() || !cell->getOpen())
			continue;
		cell->unmarkOpen();
		m_ra3PopKey = top.key;
		return cell;
	}
	return nullptr;
}

Int SageOldCells::ra3HeapRelease()
{
	Int count = 0;
	for (size_t i = 0; i < m_ra3Heap.size(); ++i)
	{
		PathfindCell *cell = m_ra3Heap[i].cell;
		if (cell != nullptr && cell->hasInfo() && cell->getOpen())
		{
			cell->unmarkOpen();
			cell->releaseInfo();
			++count;
		}
	}
	m_ra3Heap.clear();
	return count;
}

// (round 25 A 25.1.3) the 2 x 2 block (Red Alert 3's cell) of a cell about to be counted is seen for the first time in
// this search: none of its other cells is open or closed (each cell counted is opened or closed, 69FA40)
Bool SageOldCells::ra3BlockFirstSeen( const ICoord2D &coord, PathfindLayerEnum layer )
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
Int SageOldCells::ra3CorridorH( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell )
{
	if (m_ra3HierPath == nullptr || ra3Hier24Old() || (parent != nullptr && layer != parent->getLayer()))
		return 0;
	Coord3D pos;
	adjustCoordToCell( x, y, centerInCell, pos, layer );
	Real dist = 0.0f, nodeZ = 0.0f;
	const Int progress = ra3RouteProgress( parent != nullptr ? parent->getRouteProgress() : -1, pos, dist, nodeZ );
	const Real d = dist / 20.0f;
	Int t = 0;
	Real dd = d;
	if (d > 10.0f)
	{
		dd = d - 10.0f;
		t = (Int)((d - 10.0f) * 100.0f) * 2;
	}
	if (parent != nullptr && dd <= 3.0f && progress > parent->getRouteProgress())
		t -= 10;
	return t;
}

// (round 25 A 25.1.5 (2), E1: 6A61A0) an extend's search seeded with the old path (ra3SetSeed): its cells from the node the
// unit's piece of it starts at to its last node, in order (a cell met again, or one already open or closed, ends them);
// each one's parent the one before; all but the last g = 10 (+14 pinched), total g + h + 200 (Red Alert 3's +100 in our
// units), not counted; the last one the start (g = 0, total h). Returns the start (nullptr: no seeds); the unit's own
// cell, not a seed, gives its info back
PathfindCell *SageOldCells::ra3SeedSearch( PathfindCell *unitCell, PathfindCell *goalCell, Bool centerInCell )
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
				// scale with its window (CSE_RA3_START_PROGRESS_OLD=1: the whole route, as e2 had it)
				cell->setRouteProgress( ra3StartProgress( pos, dist, nodeZ ) );
			}
			else
				ra3SetCellProgress( cell, prev, centerInCell );
		}
		const Bool seedPinched = ra3PinchClassOn()	// (round 26 A 8.4: Red Alert 3's cell's flag; CSE_RA3_PINCH_CLASS_OLD=1: ours)
			? (ra3CellFlagsOf( cell->getXIndex(), cell->getYIndex() ) & RA3_CELL_PINCHED) != 0 : cell->getPinched();
		const Int g = start ? 0 : COST_ORTHOGONAL + (seedPinched ? COST_DIAGONAL : 0);
		Int total = g + ra3CostToGoalXY( cell->getXIndex(), cell->getYIndex(), goalCell->getXIndex(), goalCell->getYIndex() )
			+ ra3CorridorH( prev, cell->getXIndex(), cell->getYIndex(), cell->getLayer(), centerInCell ) + (start ? 0 : 200);
		if (total < 0)
			total = 0;
		cell->setCostSoFar( g );
		cell->setTotalCost( total > 0xFFFF ? 0xFFFF : total );
		cell->setBlockedByAlly( false );
		cell->markOpen();
		ra3HeapPush( cell, (UnsignedInt)total );
		prev = cell;
	}
	if (unitCell != goalCell && !(unitCell->hasInfo() && (unitCell->getOpen() || unitCell->getClosed())))
		unitCell->releaseInfo();
	return seeds.back();
}

/// (path cap, p05f gap i; the user's decision of 2026-11-07) findClosestPath at the cap: its best cell by its hierarchical
/// route, as computePath's main search (6AEA20: the furthest along the route), not Generals' closest cell (aitransport:
/// c5 went to the river bank west of bridge 7 and stayed). CSE_RA3_PATHCAP_CLOSEST_OLD=1: Generals' closest, as before
Bool SageOldCells::ra3ClosestByRoute()
{
	if (!ra3PathCapOn())
		return false;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_PATHCAP_CLOSEST_OLD");
	return !(old != nullptr && old[0] == '1');
}

/// (path cap) a search begins: its cap (times capScale: AI+396), its start, whether it keeps its best cell
void SageOldCells::ra3BeginSearch( Real capScale, PathfindCell *start, Bool trackBest )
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
void SageOldCells::ra3NoteBest( const Object *obj, PathfindCell *cell, const PathfindCell *goalCell, Int radius,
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
			index = cell->getRouteProgress();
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

/// (aiwalls) CSE_RA3_HIER24_OLD=1: the route rules before round 24
Bool SageOldCells::ra3Hier24Old()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_HIER24_OLD") && CSE_LOGIC_ENV("CSE_RA3_HIER24_OLD")[0] == '1';
	return old;
}

Bool SageOldCells::ra3HierResumeOld()
{
	return CSE_LOGIC_ENV("CSE_RA3_HIER_RESUME_OLD") && CSE_LOGIC_ENV("CSE_RA3_HIER_RESUME_OLD")[0] == '1';
}

Bool SageOldCells::ra3RouteWindowOld()
{
	return CSE_LOGIC_ENV("CSE_RA3_ROUTE_WINDOW_OLD") && CSE_LOGIC_ENV("CSE_RA3_ROUTE_WINDOW_OLD")[0] == '1';
}

Bool SageOldCells::ra3StartProgressOld()
{
	return CSE_LOGIC_ENV("CSE_RA3_START_PROGRESS_OLD") && CSE_LOGIC_ENV("CSE_RA3_START_PROGRESS_OLD")[0] == '1';
}

/// (aiwalls step 1, round 24 C 24.4.2, E1: 691730) see the header. (Round 25 C b1, E1: 691730) the window is the segments
/// k-1 .. k+2 (in the route), looked at from k+2 back, a nearer one taking over only when strictly nearer (a tie keeps the
/// one further along); the route's last node is no segment. (Round 25 C b3) the progress is on the original's scale: +128,
/// so that the segment before the first (68C0C0's start) is not negative; k = from / 64 - 2
Int SageOldCells::ra3RouteProgress( Int from, const Coord3D &pos, Real &dist, Real &nodeZ )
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
	// (CSE_RA3_ROUTE_WINDOW_OLD=1, or a route of one node) as before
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
Int SageOldCells::ra3StartProgress( const Coord3D &from, Real &dist, Real &nodeZ )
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

Int SageOldCells::ra3CorridorCost( PathfindCell *parent, Int x, Int y, PathfindLayerEnum layer, Bool centerInCell )
{
	if (m_ra3HierPath == nullptr || ra3Hier24Old() || parent == nullptr || layer != parent->getLayer())
		return 0;
	Coord3D pos;
	adjustCoordToCell(x, y, centerInCell, pos, layer);
	Real dist = 0.0f, nodeZ = 0.0f;
	const Int progress = ra3RouteProgress(parent->getRouteProgress(), pos, dist, nodeZ);
	const Real d = dist / 20.0f;
	if (d > 10.0f)
		return (Int)((d - 10.0f) * 100.0f);
	if (d <= 3.0f && progress > parent->getRouteProgress())
		return -5;
	return 0;
}

void SageOldCells::ra3SetCellProgress( PathfindCell *cell, PathfindCell *parent, Bool centerInCell )
{
	if (m_ra3HierPath == nullptr || ra3Hier24Old())
		return;
	if (parent == nullptr || cell->getLayer() != parent->getLayer())
	{
		if (parent != nullptr)
			cell->setRouteProgress(parent->getRouteProgress());
		return;
	}
	Coord3D pos;
	adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), centerInCell, pos, cell->getLayer());
	Real dist = 0.0f, nodeZ = 0.0f;
	cell->setRouteProgress(ra3RouteProgress(parent->getRouteProgress(), pos, dist, nodeZ));
}

/// (path cap) the last segment of m_ra3HierPath within RA3_ROUTE_NEAR of pos (its index, its start's height), or -1
Int SageOldCells::ra3RouteIndex( const Coord3D &pos, Real &nodeZ )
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

void SageOldCells::checkChangeLayers(PathfindCell *parentCell)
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
		newCell->setRouteProgress(parentCell->getRouteProgress());	// (CustomSageEngine aiwalls step 1: layers changed, the parent's)
	// store cost of this path
	newCell->setCostSoFar(parentCell->getCostSoFar()); // same as parent cost
	newCell->setTotalCost(parentCell->getTotalCost());
	if (m_ra3HeapOn) {
		// CustomSageEngine (push E change 1): into Red Alert 3's heap, with its parent's key
		newCell->markOpen();
		ra3HeapPush(newCell, m_ra3PopKey);
		return;
	}
	// insert newCell in open list such that open list is sorted, smallest total path cost first
	newCell->putOnSortedOpenList( m_openList );
}

/*static*/ Int SageOldCells::examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ExamineCellsStruct* d = (ExamineCellsStruct*)userData;
	if (static_cast<SageOldCells *>(d->thePathfinder)->m_isTunneling) return 1; // abort.
	if (from && to) {
		// CustomSageEngine (R9.5): the lines from the cells examined to the goal cross the same cells again and again (on Red Alert
		// 3's big maps a search of 29000 cells walked 2.3 million line cells, 140 ms); the checks up to the cliff below
		// read only the cell and the search's settings (and its layer: on the ground only), so a cell that passed them
		// once in this search passes again without them
		const Bool lineMemo = from->getLayer() == LAYER_GROUND && to->getLayer() == LAYER_GROUND;
		if (!lineMemo || !to->isLineChecked())
		{
			if (!static_cast<SageOldCells *>(d->thePathfinder)->validMovementPosition( d->isCrusher, d->theLoco->getValidSurfaces(), to, from )) {
				return 1;
			}
			if ( (to->getLayer() == LAYER_GROUND) && !static_cast<SageOldCells *>(d->thePathfinder)->m_zoneManager.isPassable(to_x, to_y) ) {
				return 1;
			}

			if (to->getPinched()) {
				return 1; // abort.
			}
			if (d->isHuman) {
				// check if new cell is in logical map.	(computer can move off logical map)
				if (to_x < static_cast<SageOldCells *>(d->thePathfinder)->m_logicalExtent.lo.x) return 1; // abort
				if (to_y < static_cast<SageOldCells *>(d->thePathfinder)->m_logicalExtent.lo.y) return 1; // abort
				if (to_x > static_cast<SageOldCells *>(d->thePathfinder)->m_logicalExtent.hi.x) return 1; // abort
				if (to_y > static_cast<SageOldCells *>(d->thePathfinder)->m_logicalExtent.hi.y) return 1; // abort
			}
			TCheckMovementInfo info;
			info.cell.x = to_x;
			info.cell.y = to_y;
			info.layer = from->getLayer();
			info.centerInCell = d->centerInCell;
			info.radius = d->radius;
			info.considerTransient = false;
			info.acceptableSurfaces = d->theLoco->getValidSurfaces();
			if (!static_cast<SageOldCells *>(d->thePathfinder)->checkForMovement(d->obj, info)) {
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
			// (CustomSageEngine R9.5: in integers: a cost so far is 16 bits, exact in a float, plus 0.5f * COST_ORTHOGONAL is plus 5)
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
				to->setLineChecked();	// CustomSageEngine (R9.5): passed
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

			// CustomSageEngine (P0-5 path cap): each cell the line walk opens or re-opens counts (ours: so the cap bounds the work)
			++static_cast<SageOldCells *>(d->thePathfinder)->m_ra3FrameCount;

			// (CustomSageEngine R9.5: computed only when needed)
			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );

			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			// if to was on closed list, remove it from the list
			if (to->getClosed())
				to->removeFromClosedList( static_cast<SageOldCells *>(d->thePathfinder)->m_closedList );

			if (static_cast<SageOldCells *>(d->thePathfinder)->m_ra3HeapOn) {
				// CustomSageEngine (push E change 1, CSE_RA3_E1_LINEWALK_OLD=1 with Red Alert 3's heap): put in again (an older entry is
				// passed over when it comes out)
				to->markOpen();
				static_cast<SageOldCells *>(d->thePathfinder)->ra3HeapPush( to, to->getTotalCost() );
				return 0;
			}

			// if the to was already on the open list, remove it so it can be re-inserted in order
			if (to->getOpen())
				to->removeFromOpenList( static_cast<SageOldCells *>(d->thePathfinder)->m_openList );

			// insert to in open list such that open list is sorted, smallest total path cost first
			to->putOnSortedOpenList( static_cast<SageOldCells *>(d->thePathfinder)->m_openList );
	}

	return 0;	// keep going
}

Int SageOldCells::examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell, const PathfindLocoProps& locomotorSet,
																				 Bool isHuman, Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
																				 const Object *obj, Int attackDistance)
{
		Bool canPathThroughUnits = false;
		if (obj && obj->getAIUpdateInterface()) {
			canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
		}
		Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
		{
			// CustomSageEngine (R9.5): the line checks passed (PathfindCell::isLineChecked) count for these settings only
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
		// CustomSageEngine (push E change 1 rewrite, round 25 A section 8.1): Red Alert 3's NORMAL search in the cost mode (see
		// before ra3PathCapOn): it walks no line to the goal (25.1.2 (4): CSE_RA3_E1_LINEWALK_OLD=1: it does)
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
		// CustomSageEngine (R9.5): its height only when needed (the downhill and cliff checks)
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

			// (CustomSageEngine R9.5: after the cells already looked at, which most neighbors are)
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

			// CustomSageEngine (P0-5 path cap): Red Alert 3 counts the neighbour here (68A870: not looked at yet, before the passability
			// tests; 6AA960 adds them to the search's count). (push E change 1, 25.1.3) its search counts its own cells, each
			// once, when first seen (RA3_BLOCK_COUNT in our count); CSE_RA3_E1_CAPCOUNT_OLD=1: our cells, as before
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
			// CustomSageEngine (push E change 1, round 24 A 24.1.2: the NORMAL search, 687F30's flags 0x0C, E1): in the cost mode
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
			// CSE_RA3_PINCH_CLASS_OLD=1: our cell's pinched (e2's stand-in)
			const Bool ra3Class = ra3NewCost && ra3PinchClassOn();
			const UnsignedInt ra3Flags = ra3Class ? ra3CellFlagsOf(newCellCoord.x, newCellCoord.y) : 0u;
			const Bool ra3Pinched = ra3Class ? (ra3Flags & RA3_CELL_PINCHED) != 0 : newCell->getPinched();
			const Bool ra3PinchedOrEdge = ra3Class
				? (ra3Flags & (RA3_CELL_PINCHED | (ra3PinchWaterOld() ? 0u : (UnsignedInt)RA3_CELL_WATER_EDGE))) != 0 : newCell->getPinched();
			// (push E change 1, 25.1.1: 68A960's g, E1) the parent's + 10 / 14 + 14 pinched, no turn costs (costSoFar's);
			// CSE_RA3_E1_COST_OLD=1: Generals' costSoFar
			if (ra3NewCost)
				newCostSoFar = parentCell->getCostSoFar() + (i >= firstDiagonal ? COST_DIAGONAL : COST_ORTHOGONAL)
					+ (ra3Pinched ? COST_DIAGONAL : 0);
			else
				newCostSoFar = newCell->costSoFar( parentCell );
			if (ra3Cost) {
				// (687F80, E1) doubled (its 10 a 20-unit step, ours 10 a 10-unit cell): a friend +100, an enemy I cannot crush
				// +200, each footprint cell I cannot stand on +20 (NORMAL: no +30 for a goal claimed, 25.1.1; the +60 only
				// with CSE_RA3_E1_COST_OLD=1)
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

			// CustomSageEngine (aiwalls step 2, round 24 C (a) 2): with a route, the corridor's cost instead of Generals' "only the
			// route's blocks" (CSE_RA3_HIER24_OLD=1: Generals', as before)
			// (push E change 1, 25.1.1: 693C20) Red Alert 3's corridor is part of h, doubled (ra3CorridorH); there is no zone cost
			// in its search; CSE_RA3_E1_COST_OLD=1 (or CSE_RA3_CORRIDOR_G_OLD=1, the corridor alone): in g, as before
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
			ra3SetCellProgress(newCell, parentCell, centerInCell);	// (CustomSageEngine aiwalls step 1: with a route only)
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
					newCell->markOpen();
					ra3HeapPush(newCell, (UnsignedInt)total);
					if (ra3Diag && movementValid && !dozerHack)
						neighborFlags[i] = true;
					continue;
				}
			} else
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;
			if (m_ra3HeapOn) {
				newCell->markOpen();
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

Path *SageOldCells::oldFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *rawTo, Bool ra3NoGZ )
{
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
		// CustomSageEngine (P0-5 path cap, rules 4): computePath's search keeps the route for its best cell (6AEA20)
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
Path *SageOldCells::internalFindPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo)
{
	GZTag gzTag( GZT_INTERNALFIND );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_FIND);	// -perfReport (R9.5): reads only
	// CustomSageEngine (push E change 1, round 25 A 25.1.2 (1)): in the cost mode Red Alert 3's open list, a heap (m_ra3Heap);
	// CSE_RA3_E1_HEAP_OLD=1: Generals' sorted list (ties first in, first out), as before
	LatchRestore<Bool> ra3HeapLatch(m_ra3HeapOn, m_ra3AllyCostMode && obj != nullptr && !e1HeapOld());
	//CRCDEBUG_LOG(("RA3Pathfinder::findPath()"));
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
		// CustomSageEngine (push E change 1): Red Alert 3's heap; an extend's seeds (ra3SeedSearch, 6A61A0), the old path's last cell
		// the start; none: the unit's cell
		m_openList.reset();
		if (!ra3ExtendSeedOld())
			ra3Seeded = ra3SeedSearch(parentCell, goalCell, centerInCell);
		if (ra3Seeded == nullptr)
		{
			parentCell->markOpen();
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
	// CustomSageEngine (P0-5 path cap): Red Alert 3's NORMAL search (C18BB0)
	ra3BeginSearch(1.0f, ra3Seeded != nullptr ? ra3Seeded : parentCell, m_ra3WantPartial);
	// (aiwalls step 1, round 24 C 24.4.2: the start's progress; round 25 C b3, E1: 68C0C0's: ra3StartProgress; push E: the
	// seeds have theirs)
	if (m_ra3HierPath != nullptr && !ra3Hier24Old() && ra3Seeded == nullptr)
	{
		Real dist = 0.0f, nodeZ = 0.0f;
		parentCell->setRouteProgress(ra3StartProgress(*from, dist, nodeZ));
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

		// CustomSageEngine (P0-5 path cap, rules 4): the best cell (6AEA20), then the cap (6AA960: no expansion at it)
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

	// CustomSageEngine (P0-5 path cap, rules 4; 6B26E0): computePath's search, cut by the cap or with its open list run out (the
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
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
void SageOldCells::processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &delta, PathfindCell *parentCell,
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
Path *SageOldCells::internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from,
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
	const Bool ra3HierCap = ra3PathCapOn();	// CustomSageEngine (P0-5 path cap): 6AB980's cut
	Bool ra3HierCut = false;
	// (aiwalls steps 3 + 4, round 24 C 24.4.1 (4) / 24.4.3 (2), hp24 E1) 6A6770's count (processHierarchicalCell) with
	// its cap, and 6AB980's order (the cut tested before the popped node may become the closest). CSE_RA3_HIER34_OLD=1
	// (or CSE_RA3_HIER24_OLD=1): as before
	const Bool ra3Hier34 = ra3HierCap && !ra3Hier24Old()
		&& !( CSE_LOGIC_ENV("CSE_RA3_HIER34_OLD") && CSE_LOGIC_ENV("CSE_RA3_HIER34_OLD")[0] == '1' );
	m_ra3HierCount24 = ra3Hier34;
	const Int ra3HierCellCap = ra3Hier34 ? RA3_HIER_CELL_CAP24 : RA3_HIER_CELL_CAP;
	// CustomSageEngine (round 25 C b4, E1: 6AB380 / 6AB630; CSE_RA3_HIER_RESUME_OLD=1: afresh) the unit's search cut last time toward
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
				if (getenv("CSE_PATH_LOG") != nullptr)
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

		// CustomSageEngine (P0-5 path cap, rules 4; 6AB980): past its cap the search stops once its closest node is 17 RA3 cells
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

	// CustomSageEngine (round 25 C b4, E1: 6ABD90) cut: its lists and closest kept for the unit's next search toward this goal, and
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
			if (getenv("CSE_PATH_LOG") != nullptr)
				fprintf(stderr, "[hier] f%u %u: cut, kept (open %d, closed %d)\n", TheGameLogic->getFrame(), (unsigned)m_ra3HierObj,
					(int)r.open.size(), (int)r.closed.size());
		}
		else
			m_ra3HierResume.erase(m_ra3HierObj);
	}

	if ((closestOK || ra3HierCut) && closestCell) {	// (CustomSageEngine P0-5 path cap: or cut)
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
 * Find a short, valid path between the FROM location and a location NEAR the to location.
 * Uses A* algorithm.
 */
Path *SageOldCells::findClosestPath( Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
																	Coord3D *rawTo, Bool blocked, Real pathCostMultiplier, Bool moveAllies)
{
	// (P-B PF-09) without Generals' zones (ra3NoGeneralsZones): only the units the 20-unit search does not serve come here
	// (AIUpdate.cpp); no hierarchical search (all blocks passable)
	const Bool ra3NoGZ = ra3NoGeneralsZones();
	GZTag gzTag( ra3NoGZ ? GZT_ZONEFREE : GZT_FINDCLOSEST );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_CLOSEST);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("RA3Pathfinder::findClosestPath()"));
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
			// CustomSageEngine (P0-5 path cap, p05f gap i): the route kept for the best cell at the cap (6AEA20)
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
		SageOldCells *pf;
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
	ra3BeginSearch(1.0f, parentCell, ra3ClosestRoute.route != nullptr);	// CustomSageEngine (P0-5 path cap): a NORMAL-like search
	if (m_ra3HierPath != nullptr && !ra3Hier24Old())	// (aiwalls step 1: the start's progress; round 25 C b3: 68C0C0's)
	{
		Real dist = 0.0f, nodeZ = 0.0f;
		parentCell->setRouteProgress(ra3StartProgress(*from, dist, nodeZ));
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
		// CustomSageEngine (P0-5 path cap, p05f gap i): the best cell by the route (6AEA20), for the cap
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
		// CustomSageEngine (P0-5 path cap, rules 4): at the cap the closest cell's path, as when the open list runs out (partial);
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

/**
 * Work backwards from goal cell to construct final path.
 */
Path *SageOldCells::buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center, Bool blocked )
{
	PerfStats::PathScope perfScope(PerfStats::PP_BUILD);	// -perfReport (R9.5): reads only
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == nullptr") );

	Path *path = Path::create();

	if (goalCell->getPinched() && goalCell->getParentCell() && !goalCell->getParentCell()->getPinched()) {
		goalCell = goalCell->getParentCell();
	}

	prependCells(path, fromPos, goalCell, center);

	// cleanup the path by checking line of sight
	// CustomSageEngine (push E change 1, round 24 A 24.1.2.3, E2): the cost mode's path straightened by Red Alert 3's optimizer
	// (ra3OptimizePath); CSE_RA3_E1_OPTIMIZER_OLD=1: Generals' optimize
	const Bool s_e1OptOld = CSE_LOGIC_ENV("CSE_RA3_E1_OPTIMIZER_OLD") && CSE_LOGIC_ENV("CSE_RA3_E1_OPTIMIZER_OLD")[0] == '1';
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

void SageOldCells::ra3OptimizePath( const Object *obj, Path *path )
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
	// cleared). CSE_RA3_E1_ANCHOR_OLD=1: the anchor following each straightening (e1_partial); CSE_RA3_E1_OPTIMIZER_OLD=1:
	// Generals' optimize (buildActualPath)
	PathNode *first = path->getFirstNode();
	if (obj->getAI() == nullptr || first == nullptr)
	{
		path->markOptimized();
		return;
	}
	enum { RA3_OPT_WINDOW = 8, RA3_OPT_TESTS = 100 };
	const UnsignedInt flags = RA3Q_TERRAIN | RA3Q_LAYER | RA3Q_ENEMY | RA3Q_FRIEND_PRIO;	// 0x3C
	static const UnsignedInt s_e1Log = getenv("CSE_RA3_E1_LOG") ? (UnsignedInt)atoi(getenv("CSE_RA3_E1_LOG")) : 0u;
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

/**
 * Moves an allied unit out of the path of another unit.
 * Uses A* algorithm.
 */
/**
 * CustomSageEngine (push E, IDA round 26 B 26.2.1 / section 8.1, E1: mv26.c; the MOVE AWAY FROM class C18B60 run by 69B5E0) the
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
Path *SageOldCells::ra3MoveAwaySearch( Object *obj, Object *asker, Path *askerPath, Path *path2 )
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
	// (544720: a bridge's cells are its layer's) CSE_RA3_MOVEAWAY_LAYER_OLD=1: on a bridge by our cells of 10, as before
	const Int cellL = (Int)layer >= 2 && (Int)layer <= 15 && m_ra3LayersBuilt && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_MOVEAWAY_LAYER_OLD") )
		? (Int)layer : 1;
	const Bool useCells = (layer == LAYER_GROUND || cellL >= 2) && ra3PinchClassOn();
	auto groundBlocked = [&]( Int X, Int Y ) -> Bool
	{
		if (cellL >= 2)
			return ra3GateObj( obj, ra3CellL( cellL, X, Y ), ignoreId, INVALID_ID, surfaces, ra3SurfMask( obj ) ) != 0;	// (696FC0)
		return ra3CellGroundBlocked( this, X, Y, layer, isCrusher, surfaces, ignoreId, ra3SurfMask( obj ), obj );	// (M2: 69FCF0's)
	};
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
			Path *path = Path::create();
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
			// CustomSageEngine (e4_grid20; IDA round 27 A 4.1: the optimizer in mode 0 when a search's path is built) a unit the 20-unit
			// search serves: Red Alert 3's optimizer (ra3G20Optimize: its line test sees standing friends); CSE_RA3_MOVEAWAY_OPT_OLD=1:
			// Generals' Path::optimize, as before
			if (ra3Grid20On( obj, surfaces, cellL >= 2 ) && (layer == LAYER_GROUND || cellL >= 2)
				&& !(CSE_LOGIC_ENV("CSE_RA3_MOVEAWAY_OPT_OLD") && CSE_LOGIC_ENV("CSE_RA3_MOVEAWAY_OPT_OLD")[0] == '1'))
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
			if (groundBlocked( nx, ny ))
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
					if (groundBlocked( k, j ))
						++ctx.blockedCells;
				}
			if (!ok)
				continue;
			const RA3Cell *rc = useCells ? ra3CellL( cellL, nx, ny ) : nullptr;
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

Path *SageOldCells::oldMoveAwayFromPath( Object *obj, Object *otherObj, Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2, Bool ra3Reject )
{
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
	// CustomSageEngine (rules 4, M3 item 3): Red Alert 3's box "by both footprints" (6AE650; its size not closed) as both bounding
	// circles and a cell: test11 S2 (E3) put the Conscript that gave way 40 from the Hammer's path
	if (ra3Reject)
		boxHalfWidth = obj->getGeometryInfo().getBoundingCircleRadius() + otherObj->getGeometryInfo().getBoundingCircleRadius()
			+ PATHFIND_CELL_SIZE_F;

	ra3BeginSearch(1.0f, nullptr, false);	// CustomSageEngine (P0-5 path cap): MOVE AWAY FROM, none at the cap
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
		// CustomSageEngine (rules 4, M3 item 3: 6AE650's rejections) not over either asker's centre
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

		if (ra3CapReached())	// CustomSageEngine (P0-5 path cap, rules 4): none at the cap (5FF8A0)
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
Path *SageOldCells::patchPath( const Object *obj, const PathfindLocoProps& locomotorSet,
		Path *originalPath, Bool blocked )
{
	GZTag gzTag( GZT_PATCH );	// (GZ5 gzreads)
	gzNoted( "patchPath" );	// (GZ2)
	PerfStats::PathScope perfScope(PerfStats::PP_PATCH);	// -perfReport (R9.5): reads only
	//CRCDEBUG_LOG(("RA3Pathfinder::patchPath()"));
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

	ra3BeginSearch(1.0f, nullptr, false);	// CustomSageEngine (P0-5 path cap): PATCH, none at the cap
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
			Path *path = Path::create();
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

		if (ra3CapReached())	// CustomSageEngine (P0-5 path cap, rules 4): none at the cap (5FF8A0)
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

Path *SageOldCells::oldFindAttackPath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Object *victim, const Coord3D *victimPos,
	const Weapon *weapon )
{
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
			Path *path = Path::create();
			path->prependNode( &testPos, obj->getLayer() );
			path->prependNode( &curPos, obj->getLayer() );
			path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
			if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) {
				setDebugPath(path);
			}
			return path;
		}
	}

	// CustomSageEngine (new pathfinding, Red Alert 3 survey 2026-11-01): a unit the navmesh serves goes along the navmesh's path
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

	// CustomSageEngine (P0-5 path cap, rules 4): Red Alert 3's ATTACK search (C189D0), its cap times AI+396's rule (7EE790)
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

		// CustomSageEngine (P0-5 path cap, rules 4): at the cap the closest cell's path (6B24E0; Generals' closest cell as the stand-in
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

Path *SageOldCells::oldFindSafePath( const Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from, const Coord3D *repulsorPos1,
	const Coord3D *repulsorPos2, Real repulsorRadius )
{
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

	ra3BeginSearch(1.0f, nullptr, false);	// CustomSageEngine (P0-5 path cap): SAFE, none at the cap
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

		if (ra3CapReached())	// CustomSageEngine (P0-5 path cap, rules 4): none at the cap (5FF8A0)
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

//-------------------------------------------------------------------------------------------------
// What Pathfinder had of them, Zero Hour's too now (AIPathfind.cpp): the same text
//-------------------------------------------------------------------------------------------------

struct OldMADStruct
{
	SageOldCells				*thePathfinder;
	Object							*obj;
	ObjectID						ignoreID;
};

struct OldGroundCellsStruct
{
	SageOldCells				*thePathfinder;
	Bool								centerInCell;
	Int									pathDiameter;
	PathfindCell				*goalCell;
	Bool								crusher;
};

struct OldTightenPathStruct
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

struct OldGroundPathPassableStruct
{
	Int		diameter;
	Bool	crusher;
};

#if RETAIL_COMPATIBLE_PATHFINDING
void SageOldCells::forceCleanCells()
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

/**
 * Checks if a point is on the wall.
 */
Bool SageOldCells::isPointOnWall(const Coord3D *pos)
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
PathfindLayerEnum SageOldCells::addBridge(Bridge *theBridge)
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

//-------------------------------------------------------------------------------------------------
// CustomSageEngine nav redesign P2-4 / audit A4: an object's cells are about to change (classifyObjectFootprint): the navmesh
// tiles under it are rebuilt, the cached flow fields cleared (a new wall would still be routed through; they rebuild
// lazily on the next update() of a group that needs one)
//-------------------------------------------------------------------------------------------------
void SageOldCells::noteWalkabilityChange( Object *obj, Bool insert )
{
	if (TheNavMesh)
	{
		// (2026-11-01) CSE_NAVMESH_STATS=2: which objects make tiles dirty (reads only)
		static const Bool s_dirtyLog = getenv("CSE_NAVMESH_STATS") && getenv("CSE_NAVMESH_STATS")[0] == '2';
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

/**
 * Classify the given map cell as WATER, CLIFF, etc.
 * Note that this does NOT classify cells as OBSTACLES.
 * OBSTACLE cells are classified only via objects.
 * @todo optimize this - lots of redundant computation
 */
void SageOldCells::classifyMapCell( Int i, Int j , PathfindCell *cell)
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
void SageOldCells::oldNewMap()
{
	SteeringBaseline::reset(); // P1-S1 baseline instrumentation
	if (TheSteering)
		TheSteering->reset(); // CustomSageEngine nav redesign P1
	if (TheNavMesh)
		TheNavMesh->reset(); // CustomSageEngine nav redesign P2
	if (TheFlowField)
		TheFlowField->reset(); // CustomSageEngine nav redesign P3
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
 * Force pathfind map recomputation.
 */
void SageOldCells::forceMapRecalculation()
{
	classifyMap();
	if (TheNavMesh)
		TheNavMesh->markAllDirty(); // CustomSageEngine nav redesign P2-4
	if (TheFlowField)
		TheFlowField->reset(); // CustomSageEngine nav redesign P3: the map changed
}

/**
 * Show all cells touched in the last search
 */
void SageOldCells::debugShowSearch(  Bool pathFound  )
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

/*static*/ LocomotorSurfaceTypeMask SageOldCells::validLocomotorSurfacesForCellType(PathfindCell::CellType t)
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

Bool SageOldCells::checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon,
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
Bool SageOldCells::adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos,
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

#if defined(RTS_DEBUG)
void SageOldCells::doDebugIcons() {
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

bool SageOldCells::checkCellOutsideExtents(ICoord2D& cell) {
	return 	cell.x < m_logicalExtent.lo.x ||
					cell.x > m_logicalExtent.hi.x ||
					cell.y < m_logicalExtent.lo.y ||
					cell.y > m_logicalExtent.hi.y;
}

/**
 * Checks to see if there is enough path width at this cell for ground
 * movement.  Returns the width available.
 */
Int SageOldCells::clearCellForDiameter(Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter)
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
Path *SageOldCells::buildGroundPath(Bool isCrusher, const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Int pathDiameter )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == nullptr") );

	Path *path = Path::create();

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
Path *SageOldCells::buildHierarchicalPath( const Coord3D *fromPos, PathfindCell *goalCell )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildHierarchicalPath: goalCell == nullptr") );

	Path *path = Path::create();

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

/*static*/ Int SageOldCells::moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	OldMADStruct* d = (OldMADStruct*)userData;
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

void SageOldCells::moveAlliesAwayFromDestination(Object *obj,const Coord3D& destination)
{
	OldMADStruct info;
	info.obj = obj;
	info.ignoreID = obj->getAI()->getIgnoredObstacleID();
	info.thePathfinder = this;
	PathfindLayerEnum layer = obj->getLayer();
	if (layer==LAYER_GROUND) {
		layer = TheTerrainLogic->getLayerForDestination(&destination);
	}
	iterateCellsAlongLine(*obj->getPosition(), destination, layer, moveAlliesDestinationCallback, &info);

}

/*static*/ Int SageOldCells::groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	OldGroundCellsStruct* d = (OldGroundCellsStruct*)userData;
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
Path *SageOldCells::findGroundPath( const Coord3D *from,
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

		OldGroundCellsStruct info;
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
Path *SageOldCells::findHierarchicalPath( Bool isHuman, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *to, Bool crusher)
{
	GZTag gzTag( GZT_HIER );	// (GZ5 gzreads)
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, FALSE);
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *SageOldCells::findClosestHierarchicalPath( Bool isHuman, const PathfindLocoProps& locomotorSet, const Coord3D *from,
													 const Coord3D *to, Bool crusher)
{
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, TRUE);
}

/**
 * Does any broken bridge join from and to?
 * True means that if bridge BridgeID is repaired, there is a land path from to to..
 */
Bool SageOldCells::findBrokenBridge(const PathfindLocoProps& locoSet,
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
Bool SageOldCells::clientSafeQuickDoesPathExist( const PathfindLocoProps& locomotorSet,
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
Bool SageOldCells::clientSafeQuickDoesPathExistForUI( const PathfindLocoProps& locomotorSet,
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

/*static*/ Int SageOldCells::tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	OldTightenPathStruct* d = (OldTightenPathStruct*)userData;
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

	if (!static_cast<SageOldCells *>(pathfinder)->checkForAdjust(d->obj, *d->locomotorSet, true, to_x, to_y, to->getLayer(), d->radius, d->center, &pos, nullptr))
	{
		return 0; // failure
	}
	d->foundNewDest = true;
	d->newDestPos = pos;

	return 0; // success but continue
}

/* Returns the cost, which is in the same units as coord3d distance. */
void SageOldCells::tightenPath(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *from,
		const Coord3D *to)
{
	OldTightenPathStruct info;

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
Int SageOldCells::checkPathCost(Object *obj, const PathfindLocoProps& locomotorSet, const Coord3D *from,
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
 * Work backwards from goal cell to construct final path.
 */
void SageOldCells::prependCells( Path *path, const Coord3D *fromPos,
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

/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int SageOldCells::iterateCellsAlongLine( const Coord3D& startWorld, const Coord3D& endWorld,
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
Int SageOldCells::iterateCellsAlongLine( const ICoord2D &start, const ICoord2D &end,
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

/*static*/ Int SageOldCells::groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const OldGroundPathPassableStruct* d = (const OldGroundPathPassableStruct*)userData;

	Int curDiameter = static_cast<SageOldCells *>(pathfinder)->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->diameter);
	if (curDiameter==d->diameter) return 0;	//  good to go.
	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		return 0;
	}

	return 1;	// failed.
}

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool SageOldCells::isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer,
		const Coord3D& endWorld, Int pathDiameter)
{
	OldGroundPathPassableStruct info;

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
void SageOldCells::oldChangeBridgeState( PathfindLayerEnum layer, Bool repaired)
{
	if (m_layers[layer].isUnused()) return;
	if (m_layers[layer].setDestroyed(!repaired)) {
		m_zoneManager.markZonesDirty();
	}
}

/** Find a short, valid path to a location that obj can attack victim from.  */
// CustomSageEngine (new pathfinding, Red Alert 3 survey 2026-11-01): the attack path of a unit the navmesh serves (on the ground
// layer, its victim too, not blocked and stuck): the navmesh's path toward the victim, cut at its first point (every half
// cell along it) from which the unit may attack: in range, its view not blocked by an obstacle, a spot it may stop on
// (the three tests the grid's search makes cell by cell, up to 2500 cells and more). No such point: when the victim
// cannot be reached, the navmesh's path as near as it goes (the caller moves the unit closer and tries again, as with
// the grid's closest cell); else null, and the grid searches (the victim crowded round, or seen from nowhere on the
// way). CSE_NAVMESH_ATTACK_OLD=1: always null (the grid, as before)
Path *SageOldCells::findNavMeshAttackPath(const Object *obj, const Coord3D *from, const Object *victim,
	const Coord3D *victimPos, const Weapon *weapon, Int radius, Bool centerInCell)
{
	const Bool s_old = CSE_LOGIC_ENV("CSE_NAVMESH_ATTACK_OLD") && CSE_LOGIC_ENV("CSE_NAVMESH_ATTACK_OLD")[0] == '1';
	if (s_old || obj == nullptr || weapon == nullptr || victimPos == nullptr || TheNavMesh == nullptr
		|| !CustomSageRules::pathPart(CustomSageRules::PATH_NAVQUERY))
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
	Path *path = Path::create();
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

Int SageOldCells::oldCellsAlongLine( const Coord3D &from, const Coord3D &to, PathfindLayerEnum layer,
	Int (*proc)( Pathfinder *, PathfindCell *, PathfindCell *, Int, Int, void * ), void *userData )
{
	return iterateCellsAlongLine( from, to, layer, proc, userData );
}

Bool SageOldCells::oldCellFits( const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool center )
{
	return checkDestination( obj, cellX, cellY, layer, iRadius, center );
}

Bool SageOldCells::oldCellsReady() const
{
	return !(m_map == nullptr && m_ra3Map10);
}

/// 691500 (E1) on our 10-unit cells: as before CSE_RA3_WAYPATH_SNAP_OLD and CSE_RA3_MOVEEND_CLAIM_OLD (the original's: ra3SnapToCell)
void SageOldCells::snapPosition(Object *obj, Coord3D *pos)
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

/// 691690 (E1): the claimed goal cell's point (the object's +268 record: its cell +32 / +36, its layer +44); FALSE without a claim.
/// The original asks it when it files an object again (6FB2F0), who gives way (694AA0) and for a formation (7066E0), never at a move's
/// end (6D9320) or for an idle one (7EEE50, 7F8DC0): ours only with CSE_RA3_IDLE_CLAIM_OLD=1 or CSE_RA3_MOVEEND_CLAIM_OLD=1
Bool SageOldCells::goalPosition(Object *obj, Coord3D *pos)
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

/// 6ACF10 (E1): the point's cell, else the 3 x 3 round it (x outer, y inner), else for a one-cell unit the first without another's claim. As
/// round 23 reads it: adjustGoalRA3v23
void SageOldCells::snapClosestGoalPosition(Object *obj, Coord3D *pos)
{
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ADJUSTDEST_OLD") ))
	{
		adjustGoalRA3v23( obj, pos );	// (6ACF10)
		return;
	}
	oldSnapClosestGoalPosition( obj, pos );
}

/// 690F20 (E1; 691120 calls it for the states) is the original's search for a free place near the point (adjustGoalNearestRA3). This is the
/// spiral on our 10-unit cells
Bool SageOldCells::adjustDestination(Object *obj, const PathfindLocoProps& locomotorSet, Coord3D *dest, const Coord3D *groupDest)
{
	GZTag gzTag( GZT_ADJUSTDEST );	// (GZ5 gzreads)
	PerfStats::PathScope perfScope(PerfStats::PP_ADJUST);	// -perfReport (R9.5): reads only
	if( obj->isKindOf(KINDOF_PROJECTILE) && !( asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ADJUST_SHELL_OLD") ) && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ADJUSTDEST_OLD") ) ) )
	{
		return true; // missiles can go wherever they want to. jba.
	}
	// (1.9's, 713486, is on its cells of 10 and still has the group's place and the cost of the way to it: 713274, 70C9B0)
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_ADJUSTDEST_OLD") ))
		return adjustGoalNearestRA3( obj, locomotorSet, dest );	// (690F20: no group's place in it)

	return oldAdjustDestination( obj, locomotorSet, dest, groupDest );
}

/// The scripts' "can it get there". 57EDC0 (E1) asks 6AF940, no search; this one searches
Bool SageOldCells::slowDoesPathExist( Object *obj,
																const Coord3D *from,
																const Coord3D *to,
																ObjectID ignoreObject)
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai==nullptr) {
		return false;
	}
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_SLOWPATH_OLD") ))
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
void SageOldCells::updateLayer(Object *obj, PathfindLayerEnum layer)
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

/// The old way of 6B1B40, one owner a cell of 10
void SageOldCells::updateGoal10( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer )
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	const Bool ra3Claims = asOriginal( CSE_LOGIC_ENV("CSE_RA3_CLAIM_RULES_OLD") );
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
	oldClaimGoal( obj, layer, newCell, radius, numCellsAbove, doLayer, doGround );
}

/// The old way of 6B1C90, one owner a cell of 10
void SageOldCells::updatePos10( Object *obj, const Coord3D *newPos )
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
	if (asOriginal( CSE_LOGIC_ENV("CSE_RA3_CLAIM_RULES_OLD") ))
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
	oldClaimPos( obj, layer, curCell, newCell, radius, numCellsAbove, doLayer, doGround );
}

void SageOldCells::removePos10( Object *obj )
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

	oldUnclaimPos( obj, layer, curCell, radius, numCellsAbove );
}

void SageOldCells::getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center)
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
void SageOldCells::updateAircraftGoal( Object *obj, const Coord3D *newGoalPos)
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	// CustomSageEngine (rules 4, E266 12-16, the fifth cycle's no. 2: AIR_GOAL_SPREAD; R52TA-12: the claim stays where the aircraft stops) one
	// that holds an air goal's claim (ra3AirGoalSpread's) and still flies: its claim moved there in the same shape (the n x n box of
	// Red Alert 3's cells), not Generals' radius below. Never with CSE_RA3_AIR_GOAL_SPREAD_OLD=1 (no such claim is made)
	if (RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj))
		if (ra3Ai->ra3AirClaimN() != 0 && !ra3Ai->isDoingGroundMovement() && ra3AirGoalSpreadOn())
		{
			ra3AirGoalClaim( obj, *newGoalPos, ra3Ai->ra3AirClaimN() );
			return;
		}
	// (6B1B40, E1) one that claims no place in the air (6D9430) returns before the old claim is given back.
	// CSE_RA3_CLAIM_RULES_OLD=1: the old claim goes first
	if (ra3Rules4Game() && !ra3PinchEnv( CSE_LOGIC_ENV("CSE_RA3_CLAIM_RULES_OLD") ) && obj->getAIUpdateInterface() != nullptr
		&& !obj->getAIUpdateInterface()->isDoingGroundMovement() && !obj->getAIUpdateInterface()->isAircraftThatAdjustsDestination())
		return;
	removeGoal10(obj);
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
	oldClaimAircraftGoal( obj, newCell, radius, numCellsAbove );
}

void SageOldCells::removeGoal10( Object *obj )
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	ICoord2D goalCell = *ai->getPathfindGoalCell();
	// CustomSageEngine (rules 4, E266 12-16, AIR_GOAL_SPREAD) an air goal's claim (ra3AirGoalClaim: wider than the loop below) goes first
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
	ai->setPathfindGoalCell(newCell);
	oldUnclaimGoal( obj, goalCell, radius, numCellsAbove );
}

void SageOldCells::ra3AirGoalUnclaim( Object *obj )
{
	RA3AIUpdateInterface *ai = RA3AIUpdateInterface::of(obj);
	const Int n = ai != nullptr ? ai->ra3AirClaimN() : 0;
	if (n == 0)
		return;
	ai->ra3SetAirClaimN( 0 );
	const ICoord2D gc = *ai->getPathfindGoalCell();
	if (gc.x < 0 || gc.y < 0)
		return;
	oldUnclaimAirGoal( obj, gc, n );
}

void SageOldCells::ra3AirGoalClaim( Object *obj, const Coord3D &pt, Int n )
{
	AIUpdateInterface *ai = obj != nullptr ? obj->getAIUpdateInterface() : nullptr;
	if (ai == nullptr || obj->isKindOf( KINDOF_IMMOBILE ))
		return;
	removeGoal10( obj );	// (the old claim, an air goal's or Generals', and the goal cell)
	if (n < 1 || n > 100)
		return;
	// the box in our cells: [g - n, g + n) around g = 2 X (n even: the corner) or 2 X + 1 (n odd: the cell's middle)
	const Bool odd = (n & 1) != 0;
	ICoord2D gc;
	gc.x = 2 * ra3CellOf( pt.x, odd ) + (odd ? 1 : 0);
	gc.y = 2 * ra3CellOf( pt.y, odd ) + (odd ? 1 : 0);
	if (gc.x < 0 || gc.y < 0)
		return;
	ai->setPathfindGoalCell( gc );
	if (RA3AIUpdateInterface *ra3ClaimAi = RA3AIUpdateInterface::fromAI(ai))
		ra3ClaimAi->ra3SetAirClaimN( n );
	oldClaimAirGoal( obj, gc, n );
}

/**
 * CustomSageEngine (Red Alert 3, rules 4; IDA round 23 23.2.1 / 23.2.4, E1: sh23.c 6ACF10 (4-215)) 6ACF10 as round 23 reads it: the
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
void SageOldCells::adjustGoalRA3v23(Object *obj, Coord3D *dest)
{
	if (obj == nullptr || dest == nullptr)
		return;
	// (Red Alert 3's, unless a switch takes this or the search on its cells back)
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_SNAP_ANYUNIT_OLD") ) && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_SNAP3X3_OLD") )
		&& asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_GRID20_OLD") ) && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_NAVAL_GRID20_PATH_OLD") )
		&& asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_AIR_GRID20_OLD") ) && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_YIELD_OLD") )
		&& asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_PUSH_OFF") ) && !ra3PushE1Old() && ra3PathCapOn() && m_ra3LayersBuilt && !m_ra3Cells.empty())
	{
		RA3Pathfinder::adjustGoalRA3v23( obj, dest );
		return;
	}
	// (23, CSE_RA3_SNAP3X3_OLD) on Red Alert 3's own cells
	if (obj->getAI() != nullptr && ra3Search23( CSE_LOGIC_ENV("CSE_RA3_SNAP3X3_OLD") )
		&& ra3Grid20On(obj, obj->getAI()->getLocomotorSetValidSurfaces(), m_ra3LayersBuilt))
	{
		ra3G20Snap3x3(obj, dest);
		return;
	}
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	const Int w = ra3PathfindWidthCells(obj);
	const Bool ra3Grid = w != 0 && !center;
	const Int step = ra3Grid ? 2 : 1;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	const ICoord2D cell = ra3GoalStartCell(this, *dest, w, ra3Grid, center);
	oldAdjustGoalRA3v23( obj, dest, iRadius, center, w, ra3Grid, step, layer, cell );
}

/// Red Alert 3's claims, and the same on the cells of 10: for what the old switches and Command & Conquer 3 read there
void SageOldCells::updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer )
{
	RA3Pathfinder::updateGoal( obj, newGoalPos, layer );
	updateGoal10( obj, newGoalPos, layer );
}

void SageOldCells::updatePos( Object *obj, const Coord3D *newPos )
{
	RA3Pathfinder::updatePos( obj, newPos );
	updatePos10( obj, newPos );
}

void SageOldCells::removeGoal( Object *obj )
{
	RA3Pathfinder::removeGoal( obj );
	removeGoal10( obj );
}

void SageOldCells::removePos( Object *obj )
{
	RA3Pathfinder::removePos( obj );
	removePos10( obj );
}

/// (ra3GoalCellOf) taken from the goal cell of 10
Bool SageOldCells::oldGoalCellOf( const Object *u, Int &gX, Int &gY ) const
{
	const AIUpdateInterface *ai = u != nullptr ? u->getAI() : nullptr;
	if (ai == nullptr)
		return FALSE;
	const ICoord2D g = *ai->getPathfindGoalCell();
	if (g.x < 0 || g.y < 0)
		return FALSE;
	Int radius = 0;
	Bool center = FALSE;
	const_cast<SageOldCells *>( this )->getRadiusAndCenter( u, radius, center );
	const Real px = center ? ((Real)g.x + 0.5f) * PATHFIND_CELL_SIZE_F : (Real)g.x * PATHFIND_CELL_SIZE_F;
	const Real py = center ? ((Real)g.y + 0.5f) * PATHFIND_CELL_SIZE_F : (Real)g.y * PATHFIND_CELL_SIZE_F;
	const Int n = RA3Pathfinder::ra3FootprintN( u );
	const Bool odd = (n & 1) != 0;
	gX = ra3CellOf( px, odd );
	gY = ra3CellOf( py, odd );
	return TRUE;
}

/// 6A26F0 / 692910: how far off a tall building's radius (40.0; Zero Hour's: two of its cells, 20; 1.9's too: 70D367, 6FF98A, and Kane's
/// Wrath's 739530)
static Real ra3TallMargin()
{
	return asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_AIRPATH_OLD") ) ? 40.0f : 2*PATHFIND_CELL_SIZE_F;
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

Bool SageOldCells::segmentIntersectsTallBuilding(const PathNode *curNode,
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
		if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_VIEW_GRID_OLD") ) && !m_ra3Cells.empty())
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
			ret = oldSegmentIntersects( fromPos, toPos, info );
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

Bool SageOldCells::circleClipsTallBuilding(	const Coord3D *from, const Coord3D *to, Real circleRadius, ObjectID ignoreBuilding, Coord3D *adjustTo)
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

Path *SageOldCells::ra3AircraftPath( const Object *obj, const Coord3D *to, Real ahead )
{
	// (Command & Conquer 3's is this; CSE_RA3_AIRPATH_OLD=1, CSE_RA3_VIEW_GRID_OLD=1: as before)
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_AIRPATH_OLD") ) && asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_VIEW_GRID_OLD") )
		&& asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_AIRPATH_STEPS_OLD") ) && !m_ra3Cells.empty())
		return RA3Pathfinder::ra3AircraftPath( obj, to, ahead );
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
	const Bool ra3Path = asOriginal( CSE_LOGIC_ENV("CSE_RA3_AIRPATH_OLD") );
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

void RA3Path::optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked )
{
	PathNode *node, *anchor;

	// start with first node in the path
	anchor = getFirstNode();

	Bool firstNode = true;
	PathfindLayerEnum firstLayer = anchor->getLayer();

	// backwards.

	//
	// For each node in the path, check LOS from last node in path, working forward.
	// When a clear LOS is found, keep the resulting straight line segment.
	//
	while( anchor != getLastNode() )
	{
		// find the farthest node in the path that has a clear line-of-sight to this anchor
		Bool optimizedSegment = false;
		PathfindLayerEnum layer = anchor->getLayer();
		PathfindLayerEnum curLayer = anchor->getLayer();
		Int count = 0;
		const Int ALLOWED_STEPS = 3; // we can optimize 3 steps to or from a bridge.  Otherwise, we need to insert a point. jba.
		for (node = anchor->getNext(); node->getNext(); node=node->getNext()) {
			count++;
			if (curLayer==LAYER_GROUND) {
				if (node->getLayer() != curLayer) {
					layer = node->getLayer();
					curLayer = layer;
					if (count > ALLOWED_STEPS) break;
				}
			}	else {
				if (node->getNext()->getLayer() != curLayer) {
					if (count > ALLOWED_STEPS) break;
				}
			}
			curLayer = node->getLayer();
			if (node->getCanOptimize()==false) {
				break;
			}
		}
		if (firstNode) {
			layer = firstLayer;
			firstNode = false;
		}
		//PathfindLayerEnum curLayer = LAYER_GROUND;
		for( ; node != anchor; node = node->getPrevious() )
		{
			Bool isPassable = false;
			if (TheAI->pathfinder()->isLinePassable( obj, acceptableSurfaces, layer, *anchor->getPosition(),
				*node->getPosition(), blocked, false))
			{
				isPassable = true;
			}
			PathfindCell* cell = TheAI->pathfinder()->getCell( layer, node->getPosition());
			if (cell && cell->getType()==PathfindCell::CELL_CLIFF && !cell->getPinched()) {
				isPassable = true;
			}
			// Horizontal, diagonal, and vertical steps are passable.
			if (!isPassable) {
				Int dx = node->getPosition()->x - anchor->getPosition()->x;
				Int dy = node->getPosition()->y - anchor->getPosition()->y;
				Bool mightBePassable = false;
				if (IABS(dx)==PATHFIND_CELL_SIZE && IABS(dy)==PATHFIND_CELL_SIZE) {
					isPassable = true;
				}
				PathNode *tmpNode;
				if (dx==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						if (dx!=0) mightBePassable = false;
					}
				}
				if (dy==0) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode && tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=0) mightBePassable = false;
					}
				}
				if (dx == dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=dx) mightBePassable = false;
					}
				}
				if (dx == -dy) {
					mightBePassable = true;
					for (tmpNode = node->getPrevious(); tmpNode &&   tmpNode != anchor; tmpNode = tmpNode->getPrevious()) {
						dx = tmpNode->getNext()->getPosition()->x - tmpNode->getPosition()->x;
						dy = tmpNode->getNext()->getPosition()->y - tmpNode->getPosition()->y;
						if (dy!=-dx) mightBePassable = false;
					}
				}
				if (mightBePassable) {
					isPassable = true;
				}
			}
			if (isPassable)
			{
				// anchor can directly see this node, make it next in the optimized path
				anchor->setNextOptimized( node );
				anchor = node;
				optimizedSegment = true;
				break;
			}
		}

		if (optimizedSegment == false)
		{
			// for some reason, there is no clear LOS between the anchor node and the very next node
			anchor->setNextOptimized( anchor->getNext() );
			anchor = anchor->getNext();
		}
	}

	// the path has been optimized
	m_isOptimized = true;
}

/// (0.1 is the same place)
static Bool ra3ReallyClose(const Coord3D& a, const Coord3D& b)
{
	return fabs(a.x-b.x) <= 0.1f && fabs(a.y-b.y) <= 0.1f && fabs(a.z-b.z) <= 0.1f;
}

void RA3Path::computePointOnPath(
	const Object* obj,
	const PathfindLocoProps& locomotorSet,
	const Coord3D& pos,
	ClosestPointOnPathInfo& out
)
{

	out.layer = LAYER_GROUND;
	out.posOnPath.zero();
	out.distAlongPath = 0;

	if (m_path == nullptr)
	{
		m_cpopValid = false;
		return;
	}
	out.layer = m_path->getLayer();

	if (m_cpopValid && m_cpopCountdown>0 && ra3ReallyClose(pos, m_cpopIn))
	{
		out = m_cpopOut;
		m_cpopCountdown--;
		return;
	}
	m_cpopCountdown = MAX_CPOP;

	// default pathPos to end of the path
	out.posOnPath = *getLastNode()->getPosition();

	const PathNode* closeNode = nullptr;
	Coord2D toPos;
	Real closeDistSqr = 99999999.9f;
	Real totalPathLength = 0.0f;
	Real lengthAlongPathToPos = 0.0f;

	//
	// Find the closest segment of the path
	//
	const PathNode* prevNode = m_path;
	Coord2D segmentDirNorm;
	Real segmentLength;

	// note that the seg dir and len returned by this is the dist & vec from 'prevNode' to 'node'
	for ( const PathNode* node = prevNode->getNextOptimized(&segmentDirNorm, &segmentLength);
				node != nullptr;
				node = node->getNextOptimized(&segmentDirNorm, &segmentLength) )
	{
		const Coord3D* prevNodePos = prevNode->getPosition();
		const Coord3D* nodePos = node->getPosition();

		// compute vector from start of segment to pos
		toPos.x = pos.x - prevNodePos->x;
		toPos.y = pos.y - prevNodePos->y;

		// compute distance projection of 'toPos' onto segment
		Real alongPathDist = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;

		Coord3D pointOnPath;
		if (alongPathDist < 0.0f)
		{
			// projected point is before start of segment, use starting point
			alongPathDist = 0.0f;
			pointOnPath = *prevNodePos;
		}
		else if (alongPathDist > segmentLength)
		{
			// projected point is beyond end of segment, use end point
			if (node->getNextOptimized() == nullptr)
			{
				alongPathDist = segmentLength;
				pointOnPath = *nodePos;
			}
			else
			{
				// beyond the end of this segment, skip this segment
				// if bend is sharp, start of next segment will grab this point
				// if bend is gradual, the point will project into the next segment
				totalPathLength += segmentLength;
				prevNode = node;
				continue;
			}
		}
		else
		{
			// projected point is on this segment, compute it
			pointOnPath.x = prevNodePos->x + alongPathDist * segmentDirNorm.x;
			pointOnPath.y = prevNodePos->y + alongPathDist * segmentDirNorm.y;
			pointOnPath.z = 0;
		}

		// compute distance to point on path, and track the closest we've found so far
		Coord2D offset;
		offset.x = pos.x - pointOnPath.x;
		offset.y = pos.y - pointOnPath.y;

		Real offsetDistSqr = offset.x*offset.x + offset.y*offset.y;
		if (offsetDistSqr < closeDistSqr)
		{
			closeDistSqr = offsetDistSqr;
			closeNode = prevNode;
			out.posOnPath = pointOnPath;

			lengthAlongPathToPos = totalPathLength + alongPathDist;
		}

		// add this segment's length to find total path length
		/// @todo Precompute this and store in path
		totalPathLength += segmentLength;
		prevNode = node;
	}

	//
	// Compute the goal movement position for this agent
	//
	if (closeNode && closeNode->getNextOptimized())
	{
		// note that the seg dir and len returned by this is the dist & vec from 'closeNode' to 'closeNext'
		const PathNode* closeNext = closeNode->getNextOptimized(&segmentDirNorm, &segmentLength);
		const Coord3D* nextNodePos = closeNext->getPosition();
		const Coord3D* closeNodePos = closeNode->getPosition();

		const PathNode* closePrev = closeNode->getPrevious();
		if (closePrev && closePrev->getLayer() > LAYER_GROUND)
		{
			out.layer = closeNode->getLayer();
		}
		if (closeNode->getLayer() > LAYER_GROUND)
		{
			out.layer = closeNode->getLayer();
		}

		if (closeNext->getLayer() > LAYER_GROUND)
		{
			out.layer = closeNext->getLayer();
		}

		// compute vector from start of segment to pos
		toPos.x = pos.x - closeNodePos->x;
		toPos.y = pos.y - closeNodePos->y;

		// compute distance projection of 'toPos' onto segment
		Real alongPathDist = segmentDirNorm.x * toPos.x + segmentDirNorm.y * toPos.y;

		// we know this is the closest segment, so don't allow farther back than the start node
		if (alongPathDist < 0.0f)
			alongPathDist = 0.0f;

		// compute distance of point from this path segment
		Real toDistSqr = sqr(toPos.x) + sqr(toPos.y);
		Real offsetDistSq = toDistSqr - sqr(alongPathDist);
		Real offsetDist = (offsetDistSq <= 0.0) ? 0.0 : sqrt(offsetDistSq);

		// If we are basically on the path, return the next path node as the movement goal.
		// However, the farther off the path we get, the movement goal becomes closer to our
		// projected position on the path.  If we are very far off the path, we will move
		// directly towards the nearest point on the path, and not the next path node.
		const Real maxPathError = 3.0f * PATHFIND_CELL_SIZE_F;
		const Real maxPathErrorInv = 1.0 / maxPathError;
		Real k = offsetDist * maxPathErrorInv;
		if (k > 1.0f)
			k = 1.0f;

		Bool gotPos = false;
		if (TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos, *nextNodePos,
			false, true ))
		{
			out.posOnPath = *nextNodePos;
			gotPos = true;

			Bool tryAhead = alongPathDist > segmentLength * 0.5;
			if (closeNext->getCanOptimize() == false)
			{
				tryAhead = false; // don't go past no-opt nodes.
			}
			if (closeNode->getLayer() != closeNext->getLayer())
			{
				tryAhead = false; // don't go past layers.
			}
			if (obj->getLayer()!=LAYER_GROUND) {
				tryAhead = false;
			}
			Bool veryClose = false;
			if (segmentLength-alongPathDist<1.0f) {
				tryAhead = true;
				veryClose = true;
			}
			if (tryAhead)
			{
				// try next segment middle.
				const PathNode *next = closeNext->getNextOptimized();
				if (next)
				{
					Coord3D tryPos;
					tryPos.x = (nextNodePos->x + next->getPosition()->x) * 0.5;
					tryPos.y = (nextNodePos->y + next->getPosition()->y) * 0.5;
					tryPos.z = nextNodePos->z;
					if (veryClose || TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), closeNext->getLayer(), pos, tryPos, false, true ))
					{
						gotPos = true;
						out.posOnPath = tryPos;
					}
				}
			}
		}
		else if (k > 0.5f)
		{
			Real tryDist = alongPathDist + (0.5) * (segmentLength - alongPathDist);

			// projected point is on this segment, compute it
			out.posOnPath.x = closeNodePos->x + tryDist * segmentDirNorm.x;
			out.posOnPath.y = closeNodePos->y + tryDist * segmentDirNorm.y;
			out.posOnPath.z = closeNodePos->z;

			if (TheAI->pathfinder()->isLinePassable( obj, locomotorSet.getValidSurfaces(), out.layer, pos, out.posOnPath, false, true ))
			{
				k = 0.5f;
				gotPos = true;
			}
		}

		// if we are on the path (k == 0), then alongPathDist == segmentLength
		// if we are way off the path (k == 1), then alongPathDist is unchanged, and it projection of actual pos
		alongPathDist += (1.0f - k) * (segmentLength - alongPathDist);

		if (!gotPos)
		{
			if (alongPathDist > segmentLength)
			{
				alongPathDist = segmentLength;
				out.posOnPath = *nextNodePos;
			}
			else
			{
				// projected point is on this segment, compute it
				out.posOnPath.x = closeNodePos->x + alongPathDist * segmentDirNorm.x;
				out.posOnPath.y = closeNodePos->y + alongPathDist * segmentDirNorm.y;
				out.posOnPath.z = closeNodePos->z;
				Real dx = fabs(pos.x - out.posOnPath.x);
				Real dy = fabs(pos.y - out.posOnPath.y);
				if (dx<1 && dy<1 && closeNode->getNextOptimized() && closeNode->getNextOptimized()->getNextOptimized()) {
					out.posOnPath = *closeNode->getNextOptimized()->getNextOptimized()->getPosition();
				}
			}
		}
	}

	TheAI->pathfinder()->setDebugPathPosition( &out.posOnPath );

	out.distAlongPath = totalPathLength - lengthAlongPathToPos;

	Coord3D delta;
	delta.x = out.posOnPath.x - pos.x;
	delta.y = out.posOnPath.y - pos.y;
	delta.z = 0;
	Real lenDelta = delta.length();
	if (lenDelta > out.distAlongPath && out.distAlongPath > PATHFIND_CLOSE_ENOUGH)
	{
		out.distAlongPath = lenDelta;
	}

	m_cpopIn = pos;
	m_cpopOut = out;
	m_cpopValid = true;

}

Real RA3Path::oldFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos )
{
	if (m_path == nullptr)
	{
		goalPos.x = 0.0f;
		goalPos.y = 0.0f;
		goalPos.z = 0.0f;
		return 0.0f;
	}
	const char *flightOld = CSE_LOGIC_ENV("CSE_RA3_FLIGHTDIST_OLD");
	// (691F30; Command & Conquer 3's not read: 5E93D8, the distance's own code there, is only a jump)
	const Bool fromHead = RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame() && !(flightOld != nullptr && flightOld[0] == '1');
	const PathNode *curNode = getFirstNode();
	if (!fromHead && m_cpopRecentStart) {
		curNode = m_cpopRecentStart;
	} else {
		m_cpopRecentStart = curNode;
	}
	const PathNode *nextNode = curNode->getNextOptimized();
	goalPos = *curNode->getPosition();
	Real distance = 0;
	Bool useNext = true;
	while (nextNode) {

		if (useNext) {
			goalPos = *nextNode->getPosition();
		}

		Coord3D startPos = *curNode->getPosition();
		Coord3D endPos = *nextNode->getPosition();

		Coord2D posToGoalVector;
		// posToGoalVector is pos to goalPos vector.
		posToGoalVector.x = endPos.x - pos->x;
		posToGoalVector.y = endPos.y - pos->y;

		// pathVector is the startPos to goal pos vector.
		Coord2D pathVector;
		pathVector.x = endPos.x - startPos.x;
		pathVector.y = endPos.y - startPos.y;

		const Bool noLength = pathVector.x*pathVector.x + pathVector.y*pathVector.y <= 0.0001f;
		// Normalize pathVector
		pathVector.normalize();

		// Dot product is the posToGoal vector projected onto the path vector.
		const Real dotProduct = fromHead && noLength ? 0.0f : posToGoalVector.x*pathVector.x	+ posToGoalVector.y*pathVector.y;
		if (dotProduct>=0) {
			distance += dotProduct;
			useNext = false;
		}	else if (useNext && !fromHead) {
			m_cpopRecentStart = nextNode;
		}
		curNode = nextNode;
		nextNode = curNode->getNextOptimized();
	}
	return distance;

}

/// CSE_RA3_PATHQUEUE_RING_OLD=1, and Command & Conquer 3: the requests in Pathfinder's ring (511 at most, its slots in the checksum), as before
static Bool oldRing()
{
	return !asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_PATHQUEUE_RING_OLD") );
}

Bool SageOldCells::queueForPath( ObjectID id )
{
	if (!oldRing())
		return RA3Pathfinder::queueForPath( id );
	PerfStats::count(PerfStats::CNT_PATH_QUEUED);	// (e12_ai) -perfReport (reads only)

	/* Check & see if we are already queued. */
	Int slot = m_queuePRHead;
	while (slot != m_queuePRTail) {
		if (m_queuedPathfindRequests[slot] == id) {
			PerfStats::count(PerfStats::CNT_QUEUE_DUP);	// (e14_s56) -perfReport (reads only)
			// CustomSageEngine (rules 4, e14_s56: S6; IDA round 27 6B0B10, gp27.c E1) an object already queued: its old entry goes and
			// the new one is queued at the tail (the original's type 5 PATCH request keeps the old one instead: ours has no
			// PATCH request); CSE_RA3_REPATH_OLD=1: the old place kept, as before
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

void SageOldCells::ra3TakeRequest( ObjectID id )
{
	if (!oldRing())
	{
		RA3Pathfinder::ra3TakeRequest( id );
		return;
	}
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
}

Bool SageOldCells::ra3NoRequests() const
{
	return oldRing() ? m_queuePRTail == m_queuePRHead : RA3Pathfinder::ra3NoRequests();
}

Int SageOldCells::ra3RequestCount() const
{
	return oldRing() ? (m_queuePRTail - m_queuePRHead + PATHFIND_QUEUE_LEN) % PATHFIND_QUEUE_LEN : RA3Pathfinder::ra3RequestCount();
}

ObjectID SageOldCells::ra3NextRequest()
{
	if (!oldRing())
		return RA3Pathfinder::ra3NextRequest();
	const ObjectID id = m_queuedPathfindRequests[m_queuePRHead];
	m_queuedPathfindRequests[m_queuePRHead] = INVALID_ID;	// (its slot is free only when it is served: ra3RequestDone)
	return id;
}

void SageOldCells::ra3RequestDone()
{
	if (!oldRing())
		return;
	m_queuePRHead = m_queuePRHead+1;
	if (m_queuePRHead >= PATHFIND_QUEUE_LEN) {
		m_queuePRHead = 0;
	}
}

void SageOldCells::ra3RequestsFirst( const std::vector<ObjectID> &ids, size_t from )
{
	if (!oldRing())
	{
		RA3Pathfinder::ra3RequestsFirst( ids, from );
		return;
	}
	for (size_t j = ids.size(); j > from; --j)
	{
		m_queuePRHead = m_queuePRHead > 0 ? m_queuePRHead - 1 : PATHFIND_QUEUE_LEN - 1;
		m_queuedPathfindRequests[m_queuePRHead] = ids[j - 1];
	}
}

void SageOldCells::crc( Xfer *xfer )
{
	if (oldRing())
		Pathfinder::crc( xfer );
	else
		RA3Pathfinder::crc( xfer );
}

Bool SageOldCells::ra3LocomotorTemplateWorksAt( PathfindLayerEnum layer, const RA3LocomotorTemplate *lt, const Coord3D *pos ) const
{
	// (Red Alert 3's; Command & Conquer 3's is this; CSE_RA3_LOCO_CHOICE_OLD=1: as before)
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_LOCO_CHOICE_OLD") ) && !m_ra3Cells.empty())
		return RA3Pathfinder::ra3LocomotorTemplateWorksAt( layer, lt, pos );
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

RA3Locomotor* SageOldCells::ra3ChooseBestLocomotor( const Object *obj, PathfindLayerEnum layer, RA3LocomotorSet *locomotorSet,
	const Coord3D *pos, RA3Locomotor *curLocomotor ) const
{
	// (Red Alert 3's; Command & Conquer 3's is this; CSE_RA3_LOCO_CHOICE_OLD=1: as before)
	if (asRedAlert3( CSE_LOGIC_ENV("CSE_RA3_LOCO_CHOICE_OLD") ) && !m_ra3Cells.empty())
		return RA3Pathfinder::ra3ChooseBestLocomotor( obj, layer, locomotorSet, pos, curLocomotor );
	auto fallback = [&]() -> RA3Locomotor * {
		if (locomotorSet == nullptr || pos == nullptr)
			return nullptr;
		return oldBestLocomotor( layer, locomotorSet, pos );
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
