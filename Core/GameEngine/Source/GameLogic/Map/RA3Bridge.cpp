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

// FILE: RA3Bridge.cpp
// Desc: Red Alert 3's bridge (RA3Bridge.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/RA3Bridge.h"
#include "GameLogic/RA3Pathfinder.h"

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge, from its BridgeBuilder's quadrangle (7923D0 188-257;
	* RA3BridgeBuilderBehavior::registerLayer): the bridge's object is its shell; no TerrainRoads template, no towers, no
	* GenericBridge object, no W3DBridgeBuffer model (bridgeIndex -1). Its cells are classified as Generals' bridges'
	* (PathfindLayer::classifyLayerMapCell: the four corners, the entry lines at the ends) */
//-------------------------------------------------------------------------------------------------
RA3Bridge::RA3Bridge(const RA3BridgeGeom &geom)
{
	m_templateName = geom.templateName;
	m_bridgeInfo.from = geom.from;
	m_bridgeInfo.to = geom.to;
	m_bridgeInfo.bridgeWidth = geom.width;
	m_bridgeInfo.fromLeft = geom.corners[0];
	m_bridgeInfo.fromRight = geom.corners[1];
	m_bridgeInfo.toRight = geom.corners[2];
	m_bridgeInfo.toLeft = geom.corners[3];
	m_bridgeInfo.bridgeIndex = -1;
	m_bridgeInfo.curDamageState = BODY_PRISTINE;
	m_bridgeInfo.bridgeObjectID = geom.shellID;

	m_bounds.lo = m_bridgeInfo.fromLeft.asCoord2D();
	m_bounds.hi = m_bounds.lo;
	m_bounds.uniteWith(m_bridgeInfo.fromRight.asCoord2D());
	m_bounds.uniteWith(m_bridgeInfo.toLeft.asCoord2D());
	m_bounds.uniteWith(m_bridgeInfo.toRight.asCoord2D());

	m_layer = LAYER_GROUND;
	m_next = nullptr;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 3): does the segment from-to (two-dimensional) touch the quadrangle: an end on
	* it (isPointOnBridge), or across one of its four sides */
//-------------------------------------------------------------------------------------------------
Bool RA3Bridge::ra3CrossesLine(const Coord3D *from, const Coord3D *to)
{
	const Real loX = from->x < to->x ? from->x : to->x, hiX = from->x < to->x ? to->x : from->x;
	const Real loY = from->y < to->y ? from->y : to->y, hiY = from->y < to->y ? to->y : from->y;
	if (hiX < m_bounds.lo.x || loX > m_bounds.hi.x || hiY < m_bounds.lo.y || loY > m_bounds.hi.y)
		return false;
	if (isPointOnBridge(from) || isPointOnBridge(to))
		return true;
	const Coord3D *c[4] = { &m_bridgeInfo.fromLeft, &m_bridgeInfo.fromRight, &m_bridgeInfo.toRight, &m_bridgeInfo.toLeft };
	const Real ux = to->x - from->x, uy = to->y - from->y;
	for (Int k = 0; k < 4; ++k)
	{
		const Coord3D *a = c[k];
		const Coord3D *b = c[(k + 1) & 3];
		const Real d1 = ux * (a->y - from->y) - uy * (a->x - from->x);
		const Real d2 = ux * (b->y - from->y) - uy * (b->x - from->x);
		const Real vx = b->x - a->x, vy = b->y - a->y;
		const Real d3 = vx * (from->y - a->y) - vy * (from->x - a->x);
		const Real d4 = vx * (to->y - a->y) - vy * (to->x - a->x);
		if (((d1 > 0.0f) != (d2 > 0.0f)) && ((d3 > 0.0f) != (d4 > 0.0f)))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 4): is the point (two-dimensional) over one of the broken stretches: its place
	* along the axis (from `from` towards `to`) within one (RA3BridgeBuilderBehavior's breakPiece: [t - r / 2 - 1,
	* t + r / 2 + 1], the original's 7D1030 765-766) */
//-------------------------------------------------------------------------------------------------
Bool RA3Bridge::ra3InGap(const Coord3D *pLoc) const
{
	const Real dx = m_bridgeInfo.to.x - m_bridgeInfo.from.x, dy = m_bridgeInfo.to.y - m_bridgeInfo.from.y;
	const Real len = sqrtf(dx * dx + dy * dy);
	if (len <= 0.0f)
		return false;
	const Real t = ((pLoc->x - m_bridgeInfo.from.x) * dx + (pLoc->y - m_bridgeInfo.from.y) * dy) / len;
	for (size_t k = 0; k + 1 < m_ra3Gaps.size(); k += 2)
		if (t >= m_ra3Gaps[k] && t <= m_ra3Gaps[k + 1])
			return true;
	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 4): isPointOnBridge with the broken stretches left out */
//-------------------------------------------------------------------------------------------------
Bool RA3Bridge::ra3OnQuad(const Coord3D *pLoc)
{
	if (m_ra3Gaps.empty())
		return isPointOnBridge(pLoc);
	std::vector<Real> gaps;
	gaps.swap(m_ra3Gaps);
	const Bool on = isPointOnBridge(pLoc);
	gaps.swap(m_ra3Gaps);
	return on;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge (RA3BridgeBuilderBehavior::registerLayer), as
	* addLandmarkBridgeToLogic: its Bridge in the list, its layer from the pathfinder (RA3Pathfinder::addRA3Bridge: the
	* first free from 2, as the original's 699C60; after newMap its cells are classified there) */
//-------------------------------------------------------------------------------------------------
PathfindLayerEnum RA3Bridge::addToLogic(const RA3BridgeGeom &geom)
{
	RA3Bridge *pBridge = newInstance(RA3Bridge)(geom);
	TheTerrainLogic->linkBridge(pBridge);
	PathfindLayerEnum layer = RA3Pathfinder::get()->addRA3Bridge(pBridge);
	pBridge->setLayer(layer);

	if (TheTacticalView) {
		TheTacticalView->onBridgeChanged();
	}
	return layer;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 3): does the segment from-to touch a Red Alert 3 bridge's quadrangle (only the
	* bridges Bridge(const RA3BridgeGeom &) built: Generals' never) */
//-------------------------------------------------------------------------------------------------
Bool RA3Bridge::anyCrossesLine(const Coord3D *from, const Coord3D *to)
{
	if (from == nullptr || to == nullptr)
		return false;
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
	{
		if (of(b) && of(b)->ra3CrossesLine(from, to))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridges, commit 4): the broken stretches of the Red Alert 3 bridge whose shell this is
	* (RA3BridgeBuilderBehavior: breakPiece, repair, restoreGaps), and its layer's cells classified again: a cell with a
	* corner over one is not on the bridge; the ground or the water under them as without a bridge
	* (RA3Pathfinder::reclassifyRA3Bridge) */
//-------------------------------------------------------------------------------------------------
void RA3Bridge::setGapsOf(ObjectID shellID, const std::vector<Real> &gaps)
{
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
	{
		RA3Bridge *pBridge = of(b);
		if (pBridge && pBridge->peekBridgeInfo()->bridgeObjectID == shellID)
		{
			pBridge->ra3SetGaps(gaps);
			if (TheAI != nullptr && TheAI->pathfinder() != nullptr)
				RA3Pathfinder::get()->reclassifyRA3Bridge(pBridge);
			if (TheTacticalView)
				TheTacticalView->onBridgeChanged();
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, bridge 7 crossing, 2026-11-04): is there a Red Alert 3 bridge (Bridge(const RA3BridgeGeom &)) */
//-------------------------------------------------------------------------------------------------
Bool RA3Bridge::any()
{
	for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
	{
		if (of(b))
			return true;
	}
	return false;
}

/**
 * OpenCNC (Red Alert 3, bridges, commits 4, 4b): the clearance under a Red Alert 3 bridge below which its ground cells
 * are impassable: the original's CE3E2C+60 (IDA round 19, 19.5.4.1d), PathfindSettings' LayerZCloseEnough, 10 (IDA
 * round 20 reader B, item 4, E1, and the SDK's Xml/System/PathfindSettings.xml): Generals' LAYER_Z_CLOSE_ENOUGH_F. The
 * original's test (694DE0, IDA round 21 reader C, 21.7, E1): the height map's ground at the cell's centre (no water)
 * + the clearance over the deck (the bridge's flat z, max(shell z, end z): 7923D0), strict. test13's T7 is not that
 * test: ra3BridgeT7StandIn. GGC_RA3_BRIDGE_CLEARANCE=<value> (40: the guess before round 20). (Generals' bridges: their
 * deck less than LAYER_Z_CLOSE_ENOUGH_F over the ground, below, unchanged)
 */
static Real ra3BridgeClearance()
{
	const Real clearance = []()
	{
		const char *v = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_CLEARANCE");
		return v != nullptr && v[0] != 0 ? (Real)atof(v) : 10.0f;
	}();
	return clearance;
}

/**
 * OpenCNC (Red Alert 3, bridges, commit 4): GGC_RA3_BRIDGE_CLEARANCE_OLD=1: a Red Alert 3 bridge's ground cells as before
 * commit 4 (Generals' test below: the ground's height, not the water's, + LAYER_Z_CLOSE_ENOUGH_F; no cell freed again).
 * No CLEARANCE value gives that: 0 frees the banks under the deck's ends, 10 and up count the water's surface
 */
static Bool ra3BridgeT7StandIn();

static Bool ra3BridgeClearanceOld()
{
	const Bool old = []()
	{
		const char *v = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_CLEARANCE_OLD");
		return v != nullptr && v[0] == '1';
	}();
	return old;
}

/**
 * OpenCNC (Red Alert 3, bridges, commit 4b): the STAND-IN for test13's T7 (E3: Snow Plow's low bridge, its deck 10 over
 * the water and 80 over the river bed, keeps the ships back until it is broken; the high one, 80 over the water, does
 * not). 694DE0 cannot give it (under bridge 2: 130 + 10 > 210 is false by 70; with the water, 200 + 10 > 210 is a
 * strict tie, also false: IDA round 21 reader C, 21.7, E1). T7 mechanism unknown after round 22: not 85F8C0 / 85FC20 /
 * 85FD30 (IDA round 22 reader C, 22.7.2, E1: 85F8C0's ground is max(height map, water level), 85B9D0, so a ship at the
 * surface gets the ground layer; 85FC20 / 85FD30 run only for a unit already on a bridge layer). Unverified guess: ships
 * collide with the bridge piece objects (E0). Its term is commit 4's test: the water's surface (or the ground)
 * + the clearance at or over the deck (inclusive: the tie on Snow Plow's bridges 2 and 4 blocked), so with it on the
 * cells blocked are commit 4's, on every map. GGC_RA3_BRIDGE_T7_STANDIN=0: 694DE0 alone; =1: on. (IDA round 23 reader C,
 * 23.7.1: T7 found: 6A8EB0, the low bridge's centre pieces and end caps take the water cells under them, AIPathfind.cpp
 * RA3Pathfinder::ra3BridgePieceFootprint. Where that is on the stand-in is off by default; elsewhere on, as before)
 * (GGC_RA3_BRIDGE_CLEARANCE_STRICT, commit 4's strict test over the water, is gone: 694DE0 is the strict test)
 */
static Bool ra3BridgeT7StandIn()
{
	// (IDA round 23 reader C, 23.7.1) set: =0 off, anything else on, as before; unset: off where the original's mechanism is
	// on (the pieces take the water cells: RA3Pathfinder::ra3BridgePieceFootprint), on elsewhere
	const char *v = GGC_LOGIC_ENV("GGC_RA3_BRIDGE_T7_STANDIN");
	if (v != nullptr && v[0] != 0)
		return v[0] != '0';
	return !RA3Pathfinder::ra3BridgePieceFootprint();
}

/**
 * OpenCNC (Red Alert 3, bridges, commit 4): the ground (water) cell under a Red Alert 3 bridge's layer cell (19.5.4.1d):
 * impassable when the layer cell is on the deck (not impassable, not an end cell joining the ground) and the deck is less
 * than ra3BridgeClearance() over the height map's ground (694DE0, strict) or, the T7 stand-in (ra3BridgeT7StandIn: off
 * by default where the pieces take the water cells, 23.7.1), at most that over the water's surface where there is water
 * (or the ground), and the cell's centre is
 * not over a broken stretch (Generals' layer keeps the cells on the side lines BRIDGE_IMPASSABLE through a gap,
 * isCellOnSide: the water there must not be fenced off: test13's H, the units swam through the gap). Else, when it is
 * impassable so (a broken stretch, a repaired one), classified again (Pathfinder::classifyMapCell: clear, cliff, water;
 * an obstacle kept). The cells Generals' test looks at (the layer's cells that are not impassable: the deck, its sides,
 * its end lines) and those with a corner on the quadrangle in a broken stretch (no other bridge's)
 */
static void classifyRA3BridgeGround(Int i, Int j, PathfindCell *cell, RA3Bridge *theBridge, const Coord3D &topLeftCorner,
	const Coord3D &center)
{
	PathfindCell *groundCell = TheAI->pathfinder()->getCell(LAYER_GROUND, i, j);
	if (groundCell == nullptr)
		return;
	Coord3D c[4];
	c[0] = topLeftCorner;
	c[1] = topLeftCorner;
	c[1].x += PATHFIND_CELL_SIZE_F;
	c[2] = c[1];
	c[2].y += PATHFIND_CELL_SIZE_F;
	c[3] = topLeftCorner;
	c[3].y += PATHFIND_CELL_SIZE_F;
	Bool mine = cell->getType() != PathfindCell::CELL_IMPASSABLE;
	for (Int k = 0; k < 4 && !mine; ++k)
		mine = theBridge->ra3OnQuad(&c[k]);
	if (!mine)
		return;
#if RTS_GENERALS && RETAIL_COMPATIBLE_PATHFINDING
	const PathfindCell::CellType blocked = PathfindCell::CELL_IMPASSABLE;
#else
	const PathfindCell::CellType blocked = PathfindCell::CELL_BRIDGE_IMPASSABLE;
#endif
	Bool block = false;
	if (cell->getType() != PathfindCell::CELL_IMPASSABLE && !(cell->getConnectLayer() == LAYER_GROUND) &&
		!theBridge->ra3InGap(&center))
	{
		// the original's test (694DE0, IDA round 21 reader C, 21.7, E1): the height map's ground at the cell's centre (no
		// water) + the clearance over the deck (the bridge's flat z), strict
		const Real ground = TheTerrainLogic->getLayerHeight(center.x, center.y, LAYER_GROUND);
		const Real deck = theBridge->getBridgeHeight(&center, nullptr);
		block = ground + ra3BridgeClearance() > deck;
		// T7 STAND-IN, not 694DE0 (ra3BridgeT7StandIn: T7 mechanism unknown after round 22, not 85F8C0 / 85FC20 / 85FD30,
		// 22.7.2, E1; unverified guess: ships collide with the bridge piece objects): commit 4's test, the water's surface
		// (or the ground) + the clearance
		// at or over the deck (Snow Plow's bridges 2 and 4 tie at exactly 10.0). With it on, the cells blocked are commit
		// 4's (694DE0's are among them)
		if (!block && ra3BridgeT7StandIn())
		{
			Real surface = ground;
			Real waterZ = 0.0f;
			if (TheTerrainLogic->isUnderwater(center.x, center.y, &waterZ) && waterZ > surface)
				surface = waterZ;
			block = surface + ra3BridgeClearance() >= deck;
		}
	}
	if (block)
	{
		if (!(groundCell->getType() == PathfindCell::CELL_OBSTACLE))
			groundCell->setType(blocked);
	}
	else if (groundCell->getType() == blocked)
		Pathfinder::classifyMapCell(i, j, groundCell);
}

//-------------------------------------------------------------------------------------------------
Bool RA3Bridge::classifyGroundUnder(Int i, Int j, PathfindCell *cell, const Coord3D &topLeftCorner, const Coord3D &center)
{
	if (ra3BridgeClearanceOld())
		return FALSE;
	classifyRA3BridgeGround(i, j, cell, this, topLeftCorner, center);
	return TRUE;
}
