/*
**	Command & Conquer Generals Zero Hour(tm) / CustomSageEngine
**	Navigation redesign, Phase 1 (P1-S2): ORCA continuous steering layer.
**	See SteeringSystem.h.
*/

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/AI/Steering/SteeringSystem.h"

#include "Common/GlobalData.h"
#include "Common/Debug.h"
#include "Common/CustomSageRules.h"
#include "Common/LogicSwitch.h"
#include "WWMath/DetMath.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"
#include "GameLogic/AI/FlowField/FlowFieldCache.h"

#include <map>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <chrono>

#include <RVO.h>

SteeringSystem *TheSteering = nullptr;

namespace
{
	// (B2) tuning aids for tests (the defaults are the values in use): CSE_STEER_TH / CSE_STEER_THO the
	// time horizons in seconds (other units / obstacles), CSE_STEER_RSCALE the agent radius as a share of the bounding
	// circle, CSE_STEER_PUSH=1 steered units keep the physics' spring push
	// (net0, P0-7: logic switches, Common/LogicSwitch.h: read in each game, the defaults in a network game; they were
	// read once when the program started)
	Real envReal(const char *e, Real def)
	{
		return e != nullptr && e[0] != 0 ? (Real)atof(e) : def;
	}
	Real timeHorizonSec() { return envReal(CSE_LOGIC_ENV("CSE_STEER_TH"), 1.0f); }
	Real timeHorizonObstSec() { return envReal(CSE_LOGIC_ENV("CSE_STEER_THO"), 1.0f); }
	Real radiusScale() { return envReal(CSE_LOGIC_ENV("CSE_STEER_RSCALE"), 1.0f); }
	Bool keepPush() { return envReal(CSE_LOGIC_ENV("CSE_STEER_PUSH"), 0.0f) != 0.0f; }
	// (C1) structures and cliffs are not RVO2 obstacles (CSE_STEER_OBSTACLES=1: they are, as before)
	Bool staticObstacles() { return envReal(CSE_LOGIC_ENV("CSE_STEER_OBSTACLES"), 0.0f) != 0.0f; }
}

// The RVO2 side of the system (hidden from the engine's headers).
namespace
{
// (10-31, the user's decision: threads for the avoidance only) The agents' solve of one RVO2 step, split over worker
// threads. Each agent reads the others' state from before the step and writes only its own new velocity, so the
// result does not depend on the split or the number of threads (checked: CSE_STEER_THREADS=1 against several).
// CSE_STEER_THREADS=<n>: how many threads in all (1: none; default: the machine's, at most 8).
class SolvePool
{
public:
	explicit SolvePool(Int threads)
	{
		for (Int i = 1; i < threads; ++i)
			m_workers.emplace_back([this]() { work(); });
	}
	~SolvePool()
	{
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_quit = true;
		}
		m_wake.notify_all();
		for (std::thread &t : m_workers)
			t.join();
	}
	Int threads() const { return (Int)m_workers.size() + 1; }

	/// fn(begin, end) over [0, n), in chunks; returns when all are done
	void run(size_t n, const std::function<void(size_t, size_t)> &fn)
	{
		const size_t chunks = std::min<size_t>(n, (size_t)threads() * 4);
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_fn = &fn;
			m_n = n;
			m_chunks = chunks;
			m_next.store(0);
			m_done = 0;
			++m_generation;
		}
		m_wake.notify_all();
		drain();
		std::unique_lock<std::mutex> lock(m_mutex);
		m_finished.wait(lock, [this]() { return m_done == m_chunks; });
		m_fn = nullptr;
	}

private:
	void drain()
	{
		for (;;)
		{
			const size_t c = m_next.fetch_add(1);
			if (c >= m_chunks)
				return;
			(*m_fn)(m_n * c / m_chunks, m_n * (c + 1) / m_chunks);
			std::lock_guard<std::mutex> lock(m_mutex);
			if (++m_done == m_chunks)
				m_finished.notify_all();
		}
	}
	void work()
	{
		size_t seen = 0;
		for (;;)
		{
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				m_wake.wait(lock, [&]() { return m_quit || (m_generation != seen && m_fn != nullptr); });
				if (m_quit)
					return;
				seen = m_generation;
			}
			drain();
		}
	}

	std::vector<std::thread> m_workers;
	std::mutex m_mutex;
	std::condition_variable m_wake, m_finished;
	const std::function<void(size_t, size_t)> *m_fn = nullptr;
	size_t m_n = 0, m_chunks = 0, m_done = 0, m_generation = 0;
	std::atomic<size_t> m_next{0};
	bool m_quit = false;
};

Int steerThreads()
{
	if (const char *e = getenv("CSE_STEER_THREADS"))
		return std::max(1, atoi(e));
	const unsigned hw = std::thread::hardware_concurrency();
	return (Int)std::min(8u, hw > 0 ? hw : 1u);
}
} // namespace

class SteeringSystem::Impl
{
public:
	RVO::RVOSimulator sim;
	// (10-31) the solve's threads (none when one)
	std::unique_ptr<SolvePool> pool;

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
		// (B2, bug 7) RVO2 works in logic frames: velocities are per frame (as the physics'), the time step is one
		// frame, the horizons are in frames (set per agent in update()).
		sim.setTimeStep(1.0f);
		const Int threads = steerThreads();
		if (threads > 1)
		{
			pool.reset(new SolvePool(threads));
			sim.setParallelFor([this](size_t n, const std::function<void(size_t, size_t)> &fn)
			{
				if (n < 256)
					fn(0, n);	// (few agents: not worth waking the threads)
				else
					pool->run(n, fn);
			});
		}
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
	return CustomSageRules::pathPart(CustomSageRules::PATH_STEERING);
}

//-------------------------------------------------------------------------------------------------
void SteeringSystem::reset()
{
	delete m_impl;
	m_impl = new Impl;
	m_agentCount = 0;
	m_needsObstacleRebuild = false;
	m_obstaclesDirty = false;
	m_obstacleIds.clear();
	m_intent.clear();
	m_solved.clear();
	m_appliedFrame.clear();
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
			60.0f,		// neighborDist (tuned; was 15: audit A2 - addAgent args override setAgentDefaults)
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
	if (!isEnabled() || obj == nullptr || !staticObstacles())
		return;	// (C1) RVO2 avoids units only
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
		m_obstaclesDirty = true;	// (B2) the tree is built once, before the next solve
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
	if (!staticObstacles())
	{
		m_impl->terrainBuilt = true;	// (C1) cliffs are not RVO2 obstacles: nothing to build
		return;
	}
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
		m_obstaclesDirty = true;	// (B2) built before the next solve
	DEBUG_LOG(("SteeringSystem: terrain obstacles: %d line segments", added));
}

//-------------------------------------------------------------------------------------------------
namespace
{
// (C4) CSE_STEER_TIMING=1: where the steering's time goes (the whole update, the agents' set-up, the solve, the store),
// averaged over 300 frames; real time, printed only (it decides nothing)
struct SteerTiming
{
	const bool on = getenv("CSE_STEER_TIMING") != nullptr;
	double total = 0, prep = 0, solve = 0, store = 0;
	Int frames = 0;
	size_t agents = 0;
	static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
	void frame(double t0, double t1, double t2, double t3, size_t n)
	{
		total += t3 - t0; prep += t1 - t0; solve += t2 - t1; store += t3 - t2; agents += n;
		if (++frames == 300)
		{
			fprintf(stderr, "[steertime] f%u: %.2f ms a frame (set-up %.2f, solve %.2f, store %.2f), %.0f agents\n",
				TheGameLogic->getFrame(), total / frames, prep / frames, solve / frames, store / frames, (double)agents / frames);
			total = prep = solve = store = 0;
			frames = 0;
			agents = 0;
		}
	}
};
SteerTiming s_steerTiming;
} // namespace

void SteeringSystem::update()
{
	const double tStart = s_steerTiming.on ? SteerTiming::now() : 0.0;
	m_agentCount = 0;
	// (B2) the units steered this frame were marked by their doLocomotor; the collisions (PartitionManager, before this
	// pass) have asked isSteered already. The next frame's marks start from nothing.
	m_appliedFrame.clear();
	m_solved.clear();
	std::map<ObjectID, Intent> intents;	// (B2) this frame's doLocomotor intents (the map starts empty for the next)
	intents.swap(m_intent);
	if (!isEnabled())
		return;

	// (B2, bug 7) one RVO step = one logic frame; velocities per frame.
	m_impl->sim.setTimeStep(1.0f);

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

	// CustomSageEngine nav redesign P3: count the agents' goal cells; a goal with enough
	// of them gets one flow field (the direction then comes from the field, not
	// from each unit's own path: the group converges instead of queueing).
	std::map<std::pair<Int, Int>, Int> goalCounts;
	std::map<ObjectID, Int> agentLane;	///< P3-2: this agent's lane in its goal group
	if (CustomSageRules::pathPart(CustomSageRules::PATH_FLOWFIELD) && TheFlowField != nullptr)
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

		// (B2) The locomotor's own goal point this frame (doLocomotor): the
		// direction toward it. The path's first segment (above) is only the
		// fallback: once past that segment's start it points the wrong way.
		const std::map<ObjectID, Intent>::const_iterator intent = intents.find(it->first);
		const Bool hasIntent = intent != intents.end() && intent->second.frame == TheGameLogic->getFrame();
		if (hasIntent)
		{
			const Real ix = intent->second.gx - obj->getPosition()->x;
			const Real iy = intent->second.gy - obj->getPosition()->y;
			const Real il = sqrtf(ix * ix + iy * iy);
			if (il > 0.01f)
			{
				dir.x = ix / il;
				dir.y = iy / il;
			}
		}

		// The field's steepest descent replaces the path's direction for the
		// members of a large group (same goal); the path stays as the fallback.
		if (CustomSageRules::pathPart(CustomSageRules::PATH_FLOWFIELD) && TheFlowField != nullptr)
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
		const Real radius = obj->getGeometryInfo().getBoundingCircleRadius() * radiusScale();

		// (B2, bug 7) Desired speed, per frame: what doLocomotor gave the
		// locomotor this frame (the AI's desired speed, at most the locomotor's
		// top speed in this damage state, the bump limit). It was the measured
		// speed, at least 15 a frame (225 a second: faster than every unit).
		// No intent this frame (the unit is not following its path): zero, the
		// unit is only a neighbour for the others.
		PhysicsBehavior *phys = obj->getPhysics();
		const Real prefSpeed = hasIntent ? intent->second.speed : 0.0f;
		const Real fps = (Real)LOGICFRAMES_PER_SECOND;
		// frames: other units and obstacles (buildings, cliffs) one second ahead (B2 tuning: the best balance of the
		// three steering scenarios; 0.75-2 s tried)
		const Real timeHorizon = timeHorizonSec() * fps;
		const Real timeHorizonObst = timeHorizonObstSec() * fps;

		const size_t ndx = it->second;
		if (ndx < m_impl->sim.getNumAgents())
		{
			m_impl->sim.setAgentPosition(ndx, RVO::Vector2(pos->x, pos->y));
			m_impl->sim.setAgentRadius(ndx, radius);
			m_impl->sim.setAgentMaxSpeed(ndx, prefSpeed);
			m_impl->sim.setAgentTimeHorizon(ndx, timeHorizon);
			m_impl->sim.setAgentTimeHorizonObst(ndx, timeHorizonObst);
			// the neighbours that can matter within the horizon (both moving at this speed)
			m_impl->sim.setAgentNeighborDist(ndx, max(60.0f, 2.0f * prefSpeed * timeHorizon + 2.0f * radius));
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
			// (10-31) a unit not steered this frame is only a neighbour: no solve for it (its solved velocity was
			// never used). CSE_STEER_SKIPIDLE_OLD=1: every agent solved, as before
			const Bool s_skipIdleOld = CSE_LOGIC_ENV("CSE_STEER_SKIPIDLE_OLD") && CSE_LOGIC_ENV("CSE_STEER_SKIPIDLE_OLD")[0] == '1';
			m_impl->sim.setAgentActive(ndx, s_skipIdleOld || wantSpeed > 0.0f);
			// (Red Alert 3 survey, 2026-11-01) the object it goes to (to get into, dock with, attack) is no neighbour to
			// keep clear of: the conscripts went round the Bullfrog they were to get into. CSE_STEER_GOALOBJ_OLD=1: kept
			// clear of as any other (RVO2 local change: setAgentIgnore)
			const Bool s_goalObjOld = CSE_LOGIC_ENV("CSE_STEER_GOALOBJ_OLD") && CSE_LOGIC_ENV("CSE_STEER_GOALOBJ_OLD")[0] == '1';
			size_t ignoreNdx = RVO::RVO_ERROR;
			if (!s_goalObjOld)
				if (const Object *goalObj = ai->getGoalObject())
				{
					const auto g = m_impl->agents.find(goalObj->getID());
					if (g != m_impl->agents.end())
						ignoreNdx = g->second;
				}
			m_impl->sim.setAgentIgnore(ndx, ignoreNdx);
			// (B2) at its goal the unit is still a neighbour for the others, but its own locomotor brings it in
			if (wantSpeed > 0.0f)
				m_impl->frameInputs.push_back({it->first, ndx, wantSpeed * dir.x, wantSpeed * dir.y});
		}
		++m_agentCount;
		++it;
	}

	if (m_agentCount == 0)
		return;

	// (B2) the obstacles registered since the last solve: one tree build
	if (m_obstaclesDirty)
	{
		m_obstaclesDirty = false;
		m_impl->sim.processObstacles();
	}
	const double tSolve = s_steerTiming.on ? SteerTiming::now() : 0.0;
	m_impl->sim.doStep();
	const double tStore = s_steerTiming.on ? SteerTiming::now() : 0.0;

	// P1-S4 / B2: keep the solved velocities for the next frame's doLocomotor
	// (this pass runs after the AI and the locomotors).
	storeSolvedVelocities();
	if (s_steerTiming.on)
		s_steerTiming.frame(tStart, tSolve, tStore, SteerTiming::now(), m_impl->sim.getNumAgents());
}

//-------------------------------------------------------------------------------------------------
// P1-S4: every solved velocity is checked against the pathfind grid at a
// probe position a third of a second ahead (cheap rejection of into-wall
// solutions: the ORCA obstacle set may lag a frame behind). (B2) It is kept
// for the unit's next doLocomotor (steerLocomotorGoal), which turns the
// locomotor's goal onto it: no motive force of its own any more (the next
// frame's locomotor force replaced it: pathfinding bug 1).
//-------------------------------------------------------------------------------------------------
void SteeringSystem::storeSolvedVelocities()
{
	Pathfinder *pf = (TheAI != nullptr) ? TheAI->pathfinder() : nullptr;
	const Real fps = (Real)LOGICFRAMES_PER_SECOND;
	const Real probeFrames = max(1.0f, fps / 3.0f);
	const UnsignedInt frame = TheGameLogic->getFrame();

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
			probe.x += v.x() * probeFrames;
			probe.y += v.y() * probeFrames;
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

		Solved s;
		s.vx = v.x();
		s.vy = v.y();
		s.frame = frame;
		m_solved[in.id] = s;
	}
}

//-------------------------------------------------------------------------------------------------
Bool SteeringSystem::steerLocomotorGoal(const Object *obj, Coord3D &goalPos, Real &speed)
{
	if (!isEnabled() || obj == nullptr)
		return false;
	// this frame's intent, for this frame's solve (update() runs after the AI)
	Intent intent;
	intent.gx = goalPos.x;
	intent.gy = goalPos.y;
	intent.speed = speed;
	intent.frame = TheGameLogic->getFrame();
	m_intent[obj->getID()] = intent;
	const std::map<ObjectID, Solved>::const_iterator it = m_solved.find(obj->getID());
	if (it == m_solved.end() || it->second.frame + 1 != TheGameLogic->getFrame())
		return false;
	const Coord3D *pos = obj->getPosition();
	const Real gx = goalPos.x - pos->x;
	const Real gy = goalPos.y - pos->y;
	const Real dist = sqrtf(gx * gx + gy * gy);
	if (dist < 0.01f)
		return false;
	const Real vx = it->second.vx;
	const Real vy = it->second.vy;
	const Real vmag = sqrtf(vx * vx + vy * vy);
	if (vmag < 0.01f)
	{
		speed = 0.0f;	// give way: the locomotor brakes, the unit keeps its heading
	}
	else
	{
		goalPos.x = pos->x + vx / vmag * dist;
		goalPos.y = pos->y + vy / vmag * dist;
		if (speed > vmag)
			speed = vmag;
	}
	m_appliedFrame[obj->getID()] = (Int)TheGameLogic->getFrame();
	return true;
}

//-------------------------------------------------------------------------------------------------
Bool SteeringSystem::isSteered(ObjectID id) const
{
	// Only a unit whose solved velocity was actually applied this frame is
	// steered: when the solution was rejected (the grid probe), the unit keeps
	// its locomotor velocity and MUST keep the physics spring repulsion, or
	// overlaps that form near walls never separate again (the choke disaster:
	// collisions 10->446/frame).
	if (!isEnabled() || keepPush())
		return false;
	// Audit B1: O(log n) lookup; the map only holds this frame's applied units.
	return m_appliedFrame.find(id) != m_appliedFrame.end();
}
