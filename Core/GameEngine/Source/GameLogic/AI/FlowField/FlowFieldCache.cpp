/*
**	Command & Conquer Generals Zero Hour(tm) / CustomSageEngine
**	Navigation redesign, Phase 3 (P3-1): flow fields for large groups.
**	See FlowFieldCache.h.
*/

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/AI/FlowField/FlowFieldCache.h"

#include "Common/Debug.h"

#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Pathfinder/PathfindCell.h"

#include <queue>
#include <vector>

FlowFieldCache *TheFlowField = nullptr;

//-------------------------------------------------------------------------------------------------
FlowFieldCache::FlowFieldCache()
{
	TheFlowField = this;
}

//-------------------------------------------------------------------------------------------------
FlowFieldCache::~FlowFieldCache()
{
	TheFlowField = nullptr;
}

//-------------------------------------------------------------------------------------------------
void FlowFieldCache::reset()
{
	m_fields.clear();
	m_stamp = 0;
}

//-------------------------------------------------------------------------------------------------
Int FlowFieldCache::fieldCount() const
{
	return (Int)m_fields.size();
}

//-------------------------------------------------------------------------------------------------
const FlowFieldCache::Field *FlowFieldCache::find(Int goalX, Int goalY) const
{
	for (size_t i = 0; i < m_fields.size(); ++i)
		if (m_fields[i].goalX == goalX && m_fields[i].goalY == goalY)
			return &m_fields[i];
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Bool FlowFieldCache::hasField(Int goalCellX, Int goalCellY) const
{
	return find(goalCellX, goalCellY) != nullptr;
}

//-------------------------------------------------------------------------------------------------
void FlowFieldCache::buildField(Int goalCellX, Int goalCellY)
{
	if (find(goalCellX, goalCellY) != nullptr)
		return;	// already there

	if (TheAI == nullptr || TheAI->pathfinder() == nullptr)
		return;
	Pathfinder *pf = TheAI->pathfinder();
	const ICoord2D extent = *pf->getExtent();	// the hi corner; the lo corner is (0,0)
	const Int width = extent.x + 1;
	const Int height = extent.y + 1;
	if (goalCellX < 0 || goalCellX > extent.x || goalCellY < 0 || goalCellY > extent.y)
		return;

	// LRU eviction.
	if ((Int)m_fields.size() >= MAX_FIELDS)
	{
		size_t oldest = 0;
		for (size_t i = 1; i < m_fields.size(); ++i)
			if (m_fields[i].used < m_fields[oldest].used)
				oldest = i;
		m_fields.erase(m_fields.begin() + oldest);
	}

	Field field;
	field.goalX = goalCellX;
	field.goalY = goalCellY;
	field.width = width;
	field.height = height;
	field.used = ++m_stamp;
	field.cost.assign((size_t)width * height, -1);

	// Backward Dijkstra from the goal over the walkable cells of the ground
	// layer. (A binary heap: the map has tens of thousands of cells; this runs
	// once per goal, not per unit.)
	typedef std::pair<Int, Int> CostCell;	// (cost, y*width+x)
	std::priority_queue<CostCell, std::vector<CostCell>, std::greater<CostCell>> open;
	field.cost[(size_t)goalCellY * width + goalCellX] = 0;
	open.push(std::make_pair(0, goalCellY * width + goalCellX));

	static const Int dx8[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	static const Int dy8[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	static const Int cost8[8] = { 10, 10, 10, 10, 14, 14, 14, 14 };

	while (!open.empty())
	{
		const CostCell top = open.top();
		open.pop();
		const Int cellNdx = top.second;
		const Int x = cellNdx % width;
		const Int y = cellNdx / width;
		if (field.cost[(size_t)cellNdx] != top.first)
			continue;	// stale entry
		for (Int n = 0; n < 8; ++n)
		{
			const Int nx = x + dx8[n];
			const Int ny = y + dy8[n];
			if (nx < 0 || nx > extent.x || ny < 0 || ny > extent.y)
				continue;
			// Diagonal moves need a passable orthogonal side (like the A*).
			if (n >= 4)
			{
				const PathfindCell *o1 = pf->getCell(LAYER_GROUND, x + dx8[n], y);
				const PathfindCell *o2 = pf->getCell(LAYER_GROUND, x, y + dy8[n]);
				if (o1 == nullptr || o1->getType() != PathfindCell::CELL_CLEAR)
					if (o2 == nullptr || o2->getType() != PathfindCell::CELL_CLEAR)
						continue;
			}
			const PathfindCell *c = pf->getCell(LAYER_GROUND, nx, ny);
			if (c == nullptr || c->getType() != PathfindCell::CELL_CLEAR)
				continue;
			const Int newCost = top.first + cost8[n];
			const size_t ndx = (size_t)ny * width + nx;
			if (field.cost[ndx] < 0 || newCost < field.cost[ndx])
			{
				field.cost[ndx] = newCost;
				open.push(std::make_pair(newCost, (Int)ndx));
			}
		}
	}

	m_fields.push_back(field);
	DEBUG_LOG(("FlowFieldCache: field for goal %d,%d (%d cells)", goalCellX, goalCellY, width * height));
}

//-------------------------------------------------------------------------------------------------
Bool FlowFieldCache::getDirection(Int cellX, Int cellY, Int goalCellX, Int goalCellY, Real &outDx, Real &outDy) const
{
	const Field *f = find(goalCellX, goalCellY);
	if (f == nullptr)
		return false;
	if (cellX < 0 || cellX >= f->width || cellY < 0 || cellY >= f->height)
		return false;
	const Int here = f->cost[(size_t)cellY * f->width + cellX];
	if (here < 0)
		return false;

	// Steepest descent over the 8 neighbors.
	static const Int dx8[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	static const Int dy8[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	Int best = here;
	Int bestN = -1;
	for (Int n = 0; n < 8; ++n)
	{
		const Int nx = cellX + dx8[n];
		const Int ny = cellY + dy8[n];
		if (nx < 0 || nx >= f->width || ny < 0 || ny >= f->height)
			continue;
		const Int cost = f->cost[(size_t)ny * f->width + nx];
		if (cost >= 0 && cost < best)
		{
			best = cost;
			bestN = n;
		}
	}
	if (bestN < 0)
		return false;	// at the goal already, or walled in

	const Real len = (Real)sqrt((Real)(dx8[bestN] * dx8[bestN] + dy8[bestN] * dy8[bestN]));
	outDx = dx8[bestN] / len;
	outDy = dy8[bestN] / len;
	return true;
}
