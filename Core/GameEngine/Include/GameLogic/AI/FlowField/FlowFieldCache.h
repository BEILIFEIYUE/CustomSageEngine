/*
**	Command & Conquer Generals Zero Hour(tm) / CustomSageEngine
**	Navigation redesign, Phase 3 (P3-1): flow fields for large groups.
**
**	See NAVIGATION-REDESIGN.md section 3.2. When many units share one goal, one
**	backward Dijkstra integration field over the pathfind grid serves them all:
**	each unit then reads its desired direction in O(1) instead of N individual
**	A* searches diverging around each other. Fields are cached per (quantized)
**	goal cell, LRU, and used by the steering layer for the desired-velocity
**	direction (the unit's path keeps existing; the field only steers).
*/

#pragma once

#include "Common/GameType.h"

class FlowFieldCache
{
public:
	static const Int MAX_FIELDS = 16;		///< LRU capacity
	static const Int MIN_AGENTS = 8;		///< a goal needs this many units before a field is built

	FlowFieldCache();
	~FlowFieldCache();

	/// Zeroes the cache (new map / map-wide recalculation).
	void reset();

	/// True when a field for this goal exists (buildField() made one).
	Bool hasField(Int goalCellX, Int goalCellY) const;

	/// Builds the field for this goal cell (grid-wide backward Dijkstra). Cheap
	/// when it already exists.
	void buildField(Int goalCellX, Int goalCellY);

	/// The desired direction at a cell toward the field's goal (normalized).
	/// False: no field for this goal, or the cell cannot reach it.
	Bool getDirection(Int cellX, Int cellY, Int goalCellX, Int goalCellY, Real &outDx, Real &outDy) const;

	Int fieldCount() const;

private:
	struct Field
	{
		Int goalX, goalY;
		Int width, height;
		std::vector<Int> cost;	///< -1: unreachable/blocked; else cost to the goal
		Int used;				///< LRU stamp
	};

	const Field *find(Int goalX, Int goalY) const;

	std::vector<Field> m_fields;
	Int m_stamp = 0;
};

/// The one flow-field cache (created by GameLogic::init; see FlowFieldCache.cpp).
extern FlowFieldCache *TheFlowField;
