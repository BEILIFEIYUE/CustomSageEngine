/*
**	Command & Conquer Generals Zero Hour(tm) / OpenCNC
**	Navigation redesign, Phase 1 (P1-S2): ORCA continuous steering layer.
**	See SteeringSystem.h.
*/

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/AI/Steering/SteeringSystem.h"

#include "Common/GlobalData.h"
#include "Common/Debug.h"
#include "Common/OpenCNCRules.h"
#include "WWMath/DetMath.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/AI/FlowField/FlowFieldCache.h"

#include <map>
#include <cstdio>
#include <vector>
#include <algorithm>

#include <RVO.h>

SteeringSystem *TheSteering = nullptr;

// The RVO2 side of the system (hidden from the engine's headers).
class SteeringSystem::Impl
{
public:
	RVO::RVOSimulator sim;

	// ObjectID -> agent index in the simulator. Rebuilt when the set changes;
	// RVO2 agents persist between frames (their kd-tree caches survive).
	std::map<ObjectID, size_t> agents;

	// P1-S3: ObjectID -> obstacle number of a structure's footprint polygon.
	std::map<ObjectID, size_t> obstacles;

	// Per-agent bookkeeping for one frame.
	struct AgentInput
	{
		ObjectID id;
		size_t ndx;		// the RVO2 agent index of this frame
		float prefVx;
		float prefVy;
	};
	std::vector<AgentInput> frameInputs;

	// P1-S3: terrain boundary obstacles (cliff edges) built once per map.
	bool terrainBuilt = false;

	// Audit A1: the RVO2 agents nobody owns any more (RVO2 has no removeAgent).
	// Their slots are parked far away and reused by the next registration, so
	// the agent count does not grow and no ghost shapes a live unit's solve.
	std::vector<size_t> freeAgents;

	Impl()
	{
		// Placeholder parameters; P1-S5 tunes them (NAVIGATION-REDESIGN.md 4.4 step 5).
		sim.setTimeStep(1.0f / 30.0f);
		sim.setAgentDefaults(
			15.0f,		// neighborDist
			10,			// maxNeighbors
			5.0f,		// timeHorizon
			5.0f,		// timeHorizonObst
			20.0f,		// radius default (per-agent below)
			30.0f);		// maxSpeed default (per-agent below)
	}
};

//-------------------------------------------------------------------------------------------------
SteeringSystem::SteeringSystem()
{
	m_impl = new Impl;
	TheSteering = this;
}

//-------------------------------------------------------------------------------------------------
SteeringSystem::~SteeringSystem()
{
	TheSteering = nullptr;
	delete m_impl;
}

//-------------------------------------------------------------------------------------------------
Bool SteeringSystem::isEnabled() const
{
	return OpenCNCRules::pathPart(OpenCNCRules::PATH_STEERING);
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::reset()
{
	delete m_impl;
	m_impl = new Impl;
	m_agentCount = 0;
	m_needsObstacleRebuild = false;
	m_obstacleIds.clear();
}

//-------------------------------------------------------------------------------------------------
// Audit A1: an RVO2 agent has no removeAgent(); a unit that stops moving leaves
// its agent behind forever at its last position, where it keeps shaping every
// live unit's solve (a ghost obstacle). Parking moves it out of the world with
// radius ~0 and zero speeds, and its slot goes on the free list for reuse.
//-------------------------------------------------------------------------------------------------
void SteeringSystem::parkAgent(size_t ndx)
{
	m_impl->sim.setAgentPosition(ndx, RVO::Vector2(-100000.0f, -100000.0f));
	m_impl->sim.setAgentRadius(ndx, 0.01f);
	m_impl->sim.setAgentMaxSpeed(ndx, 0.0f);
	m_impl->sim.setAgentPrefVelocity(ndx, RVO::Vector2(0.0f, 0.0f));
	m_impl->sim.setAgentVelocity(ndx, RVO::Vector2(0.0f, 0.0f));
	m_impl->freeAgents.push_back(ndx);
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::retireAgent(ObjectID id)
{
	const std::map<ObjectID, size_t>::iterator it = m_impl->agents.find(id);
	if (it == m_impl->agents.end())
		return;
	parkAgent(it->second);
	m_impl->agents.erase(it);
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::registerUnit(const Object *obj)
{
	if (!isEnabled() || obj == nullptr)
		return;
	if (m_impl->agents.find(obj->getID()) != m_impl->agents.end())
		return;	// already in

	// Audit A1: a parked slot of a finished unit is reused instead of adding a
	// new agent (see parkAgent): the agent count follows the live movers.
	size_t ndx;
	if (!m_impl->freeAgents.empty())
	{
		ndx = m_impl->freeAgents.back();
		m_impl->freeAgents.pop_back();
		m_impl->sim.setAgentPosition(ndx, RVO::Vector2(obj->getPosition()->x, obj->getPosition()->y));
		m_impl->sim.setAgentRadius(ndx, obj->getGeometryInfo().getBoundingCircleRadius());
		m_impl->sim.setAgentNeighborDist(ndx, 60.0f);
		m_impl->sim.setAgentMaxNeighbors(ndx, 15);
		m_impl->sim.setAgentTimeHorizon(ndx, 5.0f);
		m_impl->sim.setAgentTimeHorizonObst(ndx, 5.0f);
		m_impl->sim.setAgentMaxSpeed(ndx, 30.0f);
		m_impl->sim.setAgentPrefVelocity(ndx, RVO::Vector2(0.0f, 0.0f));
		m_impl->sim.setAgentVelocity(ndx, RVO::Vector2(0.0f, 0.0f));
	}
	else
	{
		ndx = m_impl->sim.addAgent(
			RVO::Vector2(obj->getPosition()->x, obj->getPosition()->y),
			60.0f,		// neighborDist (tuned; was 15: audit A2 — addAgent args override setAgentDefaults)
			15,			// maxNeighbors (tuned; was 10: audit A2)
			5.0f,		// timeHorizon
			5.0f,		// timeHorizonObst
			obj->getGeometryInfo().getBoundingCircleRadius(),
			30.0f);		// maxSpeed (per-unit from the locomotor in P1-S4)
	}
	m_impl->agents[obj->getID()] = ndx;
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::unregisterUnit(ObjectID id)
{
	retireAgent(id);
}

//-------------------------------------------------------------------------------------------------
// P1-S3: a structure's footprint as an obstacle polygon. RVO2 wants the vertices
// counterclockwise. A rotated box gives its true four corners (more exact than the
// pathfind grid's rasterisation); a circle/cylinder becomes a 12-gon.
//-------------------------------------------------------------------------------------------------
void SteeringSystem::registerObstacle(const Object *obj)
{
	if (!isEnabled() || obj == nullptr)
		return;
	if (m_impl->obstacles.find(obj->getID()) != m_impl->obstacles.end())
		return;

	if (!obj->isStructure())
		return;	// only structures are static obstacles (units are RVO agents)

	const GeometryInfo &geo = obj->getGeometryInfo();
	const Real major = geo.getMajorRadius();
	const Real minor = geo.getMinorRadius();
	if (major < 5.0f && minor < 5.0f)
		return;	// tiny (fences, small props): the pathfind grid already handles them

	const Real x = obj->getPosition()->x;
	const Real y = obj->getPosition()->y;
	std::vector<RVO::Vector2> verts;

	if (geo.getGeomType() == GEOMETRY_BOX && minor > 1.0f)
	{
		// True rotated corners: forward half length major, side half width minor.
		Coord3D dir;
		obj->getUnitDirectionVector2D(dir);
		const Real fx = dir.x * major, fy = dir.y * major;	// forward vector * half length
		const Real sx = -dir.y * minor, sy = dir.x * minor;	// side vector * half width
		// Counterclockwise.
		verts.push_back(RVO::Vector2(x - fx - sx, y - fy - sy));
		verts.push_back(RVO::Vector2(x + fx - sx, y + fy - sy));
		verts.push_back(RVO::Vector2(x + fx + sx, y + fy + sy));
		verts.push_back(RVO::Vector2(x - fx + sx, y - fy + sy));
	}
	else
	{
		// Sphere/cylinder: a 12-gon of the bounding radius.
		const Real r = geo.getBoundingCircleRadius();
		for (Int i = 0; i < 12; ++i)
		{
			const Real a = (Real)(2.0 * PI * i / 12.0);
			verts.push_back(RVO::Vector2(x + r * Cos(a), y + r * Sin(a)));
		}
	}

	const size_t obstNo = m_impl->sim.addObstacle(verts);
	if (obstNo != RVO::RVO_ERROR)
	{
		m_impl->obstacles[obj->getID()] = obstNo;
		m_obstacleIds.push_back(obj->getID());
		m_impl->sim.processObstacles();
	}
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::unregisterObstacle(ObjectID id)
{
	// RVO2 has no removeObstacle: the whole set is rebuilt when something goes
	// (rare enough for prototype purposes; P2 moves this onto the navmesh side
	// anyway, where Detour handles dynamic obstacles natively).
	if (m_impl->obstacles.erase(id) > 0)
		m_needsObstacleRebuild = true;
}

//-------------------------------------------------------------------------------------------------
// P1-S3: fresh simulator, then everything static again (terrain boundary + the
// structures still alive). RVO2 cannot remove a single obstacle in place.
//-------------------------------------------------------------------------------------------------
void SteeringSystem::rebuildObstacleSet()
{
	delete m_impl;
	m_impl = new Impl;

	buildTerrainObstacles();

	// The structures again (registerObstacle needs isEnabled(); it is, or we
	// would not be here).
	std::vector<ObjectID> ids;
	ids.swap(m_obstacleIds);
	for (size_t i = 0; i < ids.size(); ++i)
	{
		Object *obj = TheGameLogic->findObjectByID(ids[i]);
		if (obj != nullptr)
			registerObstacle(obj);	// re-fills m_obstacleIds
	}
}

//-------------------------------------------------------------------------------------------------
// P1-S3: cliff-cell boundaries as line obstacles, built once per map after the
// pathfind grid is classified (cliff cells are CELL_CLIFF; water is not a wall
// for the prototype: amphibious units exist, the grid path keeps them honest).
// Boundary runs are merged along each axis to keep the obstacle count low.
//-------------------------------------------------------------------------------------------------
void SteeringSystem::buildTerrainObstacles()
{
	if (TheAI == nullptr || TheAI->pathfinder() == nullptr)
		return;
	Pathfinder *pf = TheAI->pathfinder();
	const ICoord2D extent = *pf->getExtent();
	// A map is loaded (Pathfinder::newMap ran): before that the grid is not
	// allocated (getCell would dereference a null map) and the extent is 0.
	if (extent.x <= 0 || extent.y <= 0)
		return;
	m_impl->terrainBuilt = true;

	const Int maxSegments = 4000;	// prototype cap
	Int added = 0;

	// A run of boundary edges along an axis becomes one line segment.
	// Horizontal: cliff cell with a passable/nothing below it (y-1).
	for (Int y = 0; y <= extent.y && added < maxSegments; ++y)
	{
		Int runStart = -1;
		for (Int x = 0; x <= extent.x + 1; ++x)
		{
			Bool boundary = FALSE;
			if (x <= extent.x)
			{
				const PathfindCell *c = pf->getCell(LAYER_GROUND, x, y);
				const PathfindCell *n = y > 0 ? pf->getCell(LAYER_GROUND, x, y - 1) : nullptr;
				boundary = c != nullptr && c->getType() == PathfindCell::CELL_CLIFF
					&& (n == nullptr || n->getType() != PathfindCell::CELL_CLIFF);
			}
			if (boundary && runStart < 0)
				runStart = x;
			else if (!boundary && runStart >= 0)
			{
				std::vector<RVO::Vector2> seg;
				seg.push_back(RVO::Vector2(runStart * PATHFIND_CELL_SIZE_F, y * PATHFIND_CELL_SIZE_F));
				seg.push_back(RVO::Vector2(x * PATHFIND_CELL_SIZE_F, y * PATHFIND_CELL_SIZE_F));
				if (m_impl->sim.addObstacle(seg) != RVO::RVO_ERROR)
					++added;
				runStart = -1;
			}
		}
	}
	// Vertical: cliff cell with a passable/nothing to its left (x-1).
	for (Int x = 0; x <= extent.x && added < maxSegments; ++x)
	{
		Int runStart = -1;
		for (Int y = 0; y <= extent.y + 1; ++y)
		{
			Bool boundary = FALSE;
			if (y <= extent.y)
			{
				const PathfindCell *c = pf->getCell(LAYER_GROUND, x, y);
				const PathfindCell *n = x > 0 ? pf->getCell(LAYER_GROUND, x - 1, y) : nullptr;
				boundary = c != nullptr && c->getType() == PathfindCell::CELL_CLIFF
					&& (n == nullptr || n->getType() != PathfindCell::CELL_CLIFF);
			}
			if (boundary && runStart < 0)
				runStart = y;
			else if (!boundary && runStart >= 0)
			{
				std::vector<RVO::Vector2> seg;
				seg.push_back(RVO::Vector2(x * PATHFIND_CELL_SIZE_F, runStart * PATHFIND_CELL_SIZE_F));
				seg.push_back(RVO::Vector2(x * PATHFIND_CELL_SIZE_F, y * PATHFIND_CELL_SIZE_F));
				if (m_impl->sim.addObstacle(seg) != RVO::RVO_ERROR)
					++added;
				runStart = -1;
			}
		}
	}

	if (added > 0)
		m_impl->sim.processObstacles();
	DEBUG_LOG(("SteeringSystem: terrain obstacles: %d line segments", added));
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::update()
{
	m_agentCount = 0;
	if (!isEnabled())
		return;

	// The RVO timestep must match the logic rate: RA3 runs 15 frames a second
	// (Sage logic rate), and a 1/30 step doubled every solved velocity's
	// horizon (the choke/column pile-ups: collisions 10->446/frame).
	m_impl->sim.setTimeStep(1.0f / (Real)LOGICFRAMES_PER_SECOND);

	// P1-S3: an obstacle went away (RVO2 cannot remove in place): rebuild the
	// whole set (terrain + live structures); the units re-register from their
	// next doLocomotor.
	if (m_needsObstacleRebuild)
	{
		m_needsObstacleRebuild = false;
		rebuildObstacleSet();
	}
	// P1-S3: the terrain boundary is built lazily, once, after the pathfind map
	// of this map is classified (reset() runs before classification).
	if (!m_impl->terrainBuilt)
		buildTerrainObstacles();

	m_impl->frameInputs.clear();

	// OpenCNC nav redesign P3: count the agents' goal cells; a goal with enough
	// of them gets one flow field (the direction then comes from the field, not
	// from each unit's own path: the group converges instead of queueing).
	std::map<std::pair<Int, Int>, Int> goalCounts;
	std::map<ObjectID, Int> agentLane;	///< P3-2: this agent's lane in its goal group
	if (OpenCNCRules::pathPart(OpenCNCRules::PATH_FLOWFIELD) && TheFlowField != nullptr)
	{
		for (auto it = m_impl->agents.begin(); it != m_impl->agents.end(); ++it)
		{
			Object *obj = TheGameLogic->findObjectByID(it->first);
			AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
			const ICoord2D *goal = ai ? ai->getPathfindGoalCell() : nullptr;
			if (goal != nullptr)
				++goalCounts[std::make_pair(goal->x, goal->y)];
		}
		for (auto g = goalCounts.begin(); g != goalCounts.end(); ++g)
			if (g->second >= FlowFieldCache::MIN_AGENTS)
				TheFlowField->buildField(g->first.first, g->first.second);
		// P3-2: a stable lane per member of a large group (sorted by id: the
		// lanes do not swap between frames), so the group forms a front instead
		// of a single-file column behind one shared path.
		std::map<ObjectID, ObjectID> ids;	// sorted set of the agents' ids
		for (auto it = m_impl->agents.begin(); it != m_impl->agents.end(); ++it)
			ids[it->first] = it->first;
		std::map<std::pair<Int, Int>, Int> laneTally;
		for (auto id = ids.begin(); id != ids.end(); ++id)
		{
			Object *obj = TheGameLogic->findObjectByID(id->first);
			AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
			const ICoord2D *goal = ai ? ai->getPathfindGoalCell() : nullptr;
			if (goal == nullptr)
				continue;
			const std::pair<Int, Int> key(goal->x, goal->y);
			const Int count = goalCounts.count(key) > 0 ? goalCounts[key] : 0;
			if (count < FlowFieldCache::MIN_AGENTS)
				continue;	// a small group: no lanes, the field already agrees
			const Int lane = laneTally[key]++;
			agentLane[id->first] = lane - count / 2;	// lanes centered on 0
		}
	}

	// Sync: feed every live agent its state and its desired velocity; drop the
	// units that are gone or have stopped moving (their next doLocomotor
	// re-registers them).
	for (auto it = m_impl->agents.begin(); it != m_impl->agents.end(); )
	{
		Object *obj = TheGameLogic->findObjectByID(it->first);
		AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
		Path *path = ai ? ai->getPath() : nullptr;
		if (obj == nullptr || ai == nullptr || path == nullptr)
		{
			// Audit A1: park the slot (it would otherwise stay in the world as a
			// ghost for every live agent's solve); the iterator is advanced
			// before the erase inside retireAgent.
			const ObjectID deadId = it->first;
			++it;
			retireAgent(deadId);
			continue;
		}

		const PathNode *node = path->getFirstNode();
		Coord2D dir(1.0f, 0.0f);
		// The optimized path's links carry the precomputed direction to the next
		// node worth steering at (PathNode::getNextOptimized).
		for (const PathNode *n = node; n != nullptr; n = n->getNextOptimized())
		{
			Coord2D d;
			if (n->getNextOptimized(&d, nullptr) != nullptr && (d.x != 0.0f || d.y != 0.0f))
			{
				dir = d;
				break;
			}
		}

		// The field's steepest descent replaces the path's direction for the
		// members of a large group (same goal); the path stays as the fallback.
		if (OpenCNCRules::pathPart(OpenCNCRules::PATH_FLOWFIELD) && TheFlowField != nullptr)
		{
			const ICoord2D *goal = ai->getPathfindGoalCell();
			if (goal != nullptr)
			{
				const ICoord2D *cur = ai->getCurPathfindCell();
				if (cur != nullptr)
				{
					Real fx, fy;
					ICoord2D c;
					Coord3D p = *obj->getPosition();
					TheAI->pathfinder()->worldToCell(&p, &c);
					if (TheFlowField->getDirection(c.x, c.y, goal->x, goal->y, fx, fy))
					{
						dir.x = fx;
						dir.y = fy;
						// P3-2: bend this unit's share of the direction toward
						// its lane, perpendicular to the field. Near the goal
						// the lanes fade out (offset / distance shrinks).
						const auto lane = agentLane.find(obj->getID());
						if (lane != agentLane.end() && obj->getGeometryInfo().getBoundingCircleRadius() > 0.0f)
						{
							const Real laneDist = lane->second * (2.5f * obj->getGeometryInfo().getBoundingCircleRadius());
							Real toGoalX = (Real)(goal->x * PATHFIND_CELL_SIZE) - obj->getPosition()->x;
							Real toGoalY = (Real)(goal->y * PATHFIND_CELL_SIZE) - obj->getPosition()->y;
							const Real toGoalLen = (Real)sqrt(toGoalX * toGoalX + toGoalY * toGoalY);
							if (toGoalLen > 1.0f)
							{
								Real gain = laneDist / toGoalLen;
								if (gain > 0.7f) gain = 0.7f;
								if (gain < -0.7f) gain = -0.7f;
								dir.x += -fy * gain;
								dir.y += fx * gain;
								const Real len = (Real)sqrt(dir.x * dir.x + dir.y * dir.y);
								dir.x /= len;
								dir.y /= len;
							}
						}
					}
				}
			}
		}

		const Coord3D *pos = obj->getPosition();
		const Real radius = obj->getGeometryInfo().getBoundingCircleRadius();

		// Desired speed: the unit's real measured speed (its physics), so the
		// intent keeps up with how fast the unit actually travels; at least a
		// walking pace so a stopped-but-pathed unit still intents to move.
		PhysicsBehavior *phys = obj->getPhysics();
		const Real measured = phys != nullptr ? phys->getVelocityMagnitude() : 0.0f;
		const Real prefSpeed = max(15.0f, measured);

		const size_t ndx = it->second;
		if (ndx < m_impl->sim.getNumAgents())
		{
			m_impl->sim.setAgentPosition(ndx, RVO::Vector2(pos->x, pos->y));
			m_impl->sim.setAgentRadius(ndx, radius);
			m_impl->sim.setAgentMaxSpeed(ndx, prefSpeed * 1.2f);
			// Audit A3: ORCA must know the unit's REAL velocity (the last solved
			// one may have been bent by the turn cone or eaten by friction), or
			// the velocity obstacles are built on a wrong assumption.
			if (phys != nullptr)
				m_impl->sim.setAgentVelocity(ndx, RVO::Vector2(phys->getVelocity()->x, phys->getVelocity()->y));
			// Audit C1: at the goal (within one cell of it) the desire is zero:
			// no residual creeping around the destination.
			Real wantSpeed = prefSpeed;
			const ICoord2D *goalCell = ai->getPathfindGoalCell();
			if (goalCell != nullptr)
			{
				ICoord2D here;
				Coord3D p = *pos;
				TheAI->pathfinder()->worldToCell(&p, &here);
				const Int dcx = goalCell->x - here.x, dcy = goalCell->y - here.y;
				if (dcx * dcx + dcy * dcy <= 1)
					wantSpeed = 0.0f;
			}
			m_impl->sim.setAgentPrefVelocity(ndx, wantSpeed * RVO::Vector2(dir.x, dir.y));
			m_impl->frameInputs.push_back({it->first, ndx, wantSpeed * dir.x, wantSpeed * dir.y});
		}
		++m_agentCount;
		++it;
	}

	if (m_agentCount == 0)
		return;

	if (m_agentCount > 0)
	m_impl->sim.doStep();

	// P1-S4: apply the solved velocities (NAVIGATION-REDESIGN.md 4.4 step 4).
	// This runs AFTER the locomotor modules (GameLogic::update calls it last),
	// so the motive force below replaces the locomotor's within this frame and
	// integrates in the next one.
	applySolvedVelocities();
}

//-------------------------------------------------------------------------------------------------
// P1-S4: every solved velocity is checked against the pathfind grid at its
// next-frame probe position (cheap rejection of into-wall solutions: the ORCA
// obstacle set may lag a frame behind), then applied as the motive force that
// brings the unit from its current velocity to the solved one in one frame.
//-------------------------------------------------------------------------------------------------
void SteeringSystem::applySolvedVelocities()
{
	// Audit B1: presence in this map IS "steered this frame" (it is cleared
	// here), so PhysicsBehavior's isSteered() is O(log n) instead of a linear
	// scan of a vector, on the per-collision-pair hot path.
	m_appliedFrame.clear();
	Pathfinder *pf = (TheAI != nullptr) ? TheAI->pathfinder() : nullptr;
	const Real fps = (Real)LOGICFRAMES_PER_SECOND;
	const Int frame = (Int)TheGameLogic->getFrame();

	for (size_t i = 0; i < m_impl->frameInputs.size(); ++i)
	{
		const Impl::AgentInput &in = m_impl->frameInputs[i];
		Object *obj = TheGameLogic->findObjectByID(in.id);
		PhysicsBehavior *physics = obj ? obj->getPhysics() : nullptr;
		if (obj == nullptr || physics == nullptr)
			continue;

		RVO::Vector2 v = m_impl->sim.getAgentVelocity(in.ndx);

		// Turn-cone constraint (the P1-S4 leftover): a vehicle cannot execute a
		// sideways ORCA solution (it has a turn rate), so a solution more than
		// this far off its heading is bent onto the cone; executing a pure
		// sideways solution is what stalled units (steer_open v1/v2: stuck up).
		// Infantry moves any way it faces: no cone.
		if (!obj->isKindOf(KINDOF_INFANTRY))
		{
			Coord3D fwd;
			obj->getUnitDirectionVector2D(fwd);
			const Real mag = (Real)sqrt(v.x() * v.x() + v.y() * v.y());
			if (mag > 0.01f && (fwd.x != 0.0f || fwd.y != 0.0f))
			{
				const Real dot = v.x() * fwd.x + v.y() * fwd.y;
				const Real cross = fwd.x * v.y() - fwd.y * v.x();
				Real angle = (Real)DETMATH_atan2(cross, dot);	// DetMath: the same bits on every CPU (bug 8)
				const Real limit = PI * 75.0f / 180.0f;
				if (angle > limit)
					angle = limit;
				else if (angle < -limit)
					angle = -limit;
				const Real cosA = (Real)DETMATH_cos(angle);
				const Real sinA = (Real)DETMATH_sin(angle);
				v = RVO::Vector2(mag * (fwd.x * cosA - fwd.y * sinA),
					mag * (fwd.y * cosA + fwd.x * sinA));
			}
		}

		// Grid check at the probe position: obstacle/impassable/cliff cells
		// reject the solution (the unit keeps its locomotor velocity instead).
		if (pf != nullptr)
		{
			Coord3D probe = *obj->getPosition();
			probe.x += v.x() / fps;
			probe.y += v.y() / fps;
			ICoord2D cell;
			pf->worldToCell(&probe, &cell);
			const PathfindCell *c = pf->getCell(LAYER_GROUND, cell.x, cell.y);
			if (c == nullptr)
				continue;
			const PathfindCell::CellType t = c->getType();
			if (t == PathfindCell::CELL_OBSTACLE || t == PathfindCell::CELL_IMPASSABLE
				|| t == PathfindCell::CELL_CLIFF || t == PathfindCell::CELL_BRIDGE_IMPASSABLE)
				continue;
		}

		// One frame of acceleration from the current velocity to the solved one.
		const Coord3D *vCur = physics->getVelocity();
		Coord3D force;
		force.x = (v.x() - vCur->x) * fps;
		force.y = (v.y() - vCur->y) * fps;
		force.z = 0.0f;
		physics->applyMotiveForce(&force);
		m_appliedFrame[in.id] = frame;
	}
}

//-------------------------------------------------------------------------------------------------
Bool SteeringSystem::isSteered(ObjectID id) const
{
	// Only a unit whose solved velocity was actually applied this frame is
	// steered: when the solution was rejected (the grid probe), the unit keeps
	// its locomotor velocity and MUST keep the physics spring repulsion, or
	// overlaps that form near walls never separate again (the choke disaster:
	// collisions 10->446/frame).
	if (!isEnabled())
		return false;
	// Audit B1: O(log n) lookup; the map only holds this frame's applied units.
	return m_appliedFrame.find(id) != m_appliedFrame.end();
}
