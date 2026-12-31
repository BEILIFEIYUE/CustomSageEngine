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

// FILE: RA3Bridge.h
// Desc: Red Alert 3's bridge: the quadrangle of a BridgeBuilder's shell, with its broken stretches

#pragma once

#include <vector>
#include "GameLogic/TerrainLogic.h"

/// CustomSageEngine (Red Alert 3, bridges, commit 3): a Red Alert 3 bridge's quadrangle (the original's 7923D0 188-257), from its
/// shell's BridgeBuilder (RA3BridgeBuilderBehavior::registerLayer): Bridge(const RA3BridgeGeom &) builds its Bridge
struct RA3BridgeGeom
{
	Coord3D from, to;		///< the axis: the shell's position, and from + direction x (2 E + nA LA + nB LB); z: the deck's
	Coord3D corners[4];		///< from-left, from-right, to-right, to-left (RA3BridgeView::getQuad), z: the deck's
	Real width;				///< Width
	ObjectID shellID;		///< the shell: the bridge's object
	AsciiString templateName;	///< the shell's template
};

//-------------------------------------------------------------------------------------------------
class RA3Bridge : public Bridge
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3Bridge, "RA3Bridge")

public:
	/// CustomSageEngine (Red Alert 3, bridges, commit 3): from its BridgeBuilder's quadrangle: no towers, no TerrainRoads template, no
	/// W3DBridgeBuffer model
	RA3Bridge(const RA3BridgeGeom &geom);

	static RA3Bridge *of(Bridge *bridge) { return bridge != nullptr && bridge->hasExtendedBridge() ? static_cast<RA3Bridge *>(bridge) : nullptr; }
	static const RA3Bridge *of(const Bridge *bridge) { return bridge != nullptr && bridge->hasExtendedBridge() ? static_cast<const RA3Bridge *>(bridge) : nullptr; }

	/// CustomSageEngine (Red Alert 3, bridges, commit 3): one more on the map (RA3BridgeBuilderBehavior::registerLayer): its Bridge and
	/// its pathfinding layer (RA3Pathfinder::addRA3Bridge); the layer, LAYER_GROUND: none free
	static PathfindLayerEnum addToLogic(const RA3BridgeGeom &geom);
	/// CustomSageEngine (bridges, commit 3): does the segment from-to touch a Red Alert 3 bridge's quadrangle (the navmesh, which
	/// has no bridge layer, leaves such a query to the grid: NavMeshSystem::findPath)
	static Bool anyCrossesLine(const Coord3D *from, const Coord3D *to);
	/// CustomSageEngine (Red Alert 3, bridges, commit 4): the broken stretches of the bridge whose shell this is (ra3SetGaps), and its
	/// layer's cells classified again (RA3Pathfinder::reclassifyRA3Bridge)
	static void setGapsOf(ObjectID shellID, const std::vector<Real> &gaps);
	/// CustomSageEngine (Red Alert 3, bridge 7 crossing, 2026-11-04): is there one on the map (NavMeshSystem::findPath)
	static Bool any();

	virtual Bool hasExtendedBridge() const override { return TRUE; }
	virtual Bool isBrokenAt(const Coord3D *pLoc) const override { return !m_ra3Gaps.empty() && ra3InGap(pLoc); }
	virtual Bool classifyGroundUnder(Int i, Int j, class PathfindCell *cell, const Coord3D &topLeftCorner, const Coord3D &center) override;

	/// CustomSageEngine (bridges, commit 3): does the segment from-to (two-dimensional) touch the quadrangle: an end on it, or
	/// across one of its sides
	Bool ra3CrossesLine(const Coord3D *from, const Coord3D *to);
	/// CustomSageEngine (Red Alert 3, bridges, commit 4): the broken stretches along the axis from `from`, (lo, hi) pairs
	/// (RA3BridgeBuilderBehavior's breakPiece): a point over one is not on the bridge (isPointOnBridge)
	void ra3SetGaps(const std::vector<Real> &gaps) { m_ra3Gaps = gaps; }
	/// CustomSageEngine (e6_r30: the 20-unit cells' bridge layers, 85B5C0) the broken stretches as they stand (read only)
	const std::vector<Real> &ra3Gaps() const { return m_ra3Gaps; }
	/// CustomSageEngine (bridges, commit 4): is the point (two-dimensional) over one of the broken stretches
	Bool ra3InGap(const Coord3D *pLoc) const;
	/// CustomSageEngine (bridges, commit 4): is the point on the quadrangle, broken stretches or not
	Bool ra3OnQuad(const Coord3D *pLoc);

private:
	std::vector<Real> m_ra3Gaps;	///< CustomSageEngine (bridges, commit 4): the broken stretches (ra3SetGaps)
};
EMPTY_DTOR(RA3Bridge)
