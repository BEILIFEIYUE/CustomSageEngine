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

// ---------------------------------------------------------------------------
// PerfStats.h -- OpenCNC: performance statistics of a game, for long test runs.
//
//   -perfReport <n>   every n logic frames of a game, a "[perf]" line on stderr; when the game
//                     ends (or the program quits), a "[perf] summary" of the whole game.
//
// Measured (all times in milliseconds of wall-clock time):
//  - logic frame: the time of GameLogic::update, average, 99th percentile and worst; split into
//    scripts, object updates, pathfinding, players (AI players, production), partition manager,
//    logic CRC and the rest.  The frame in which the map loads is not counted.
//  - pathfinding: paths computed, cells examined, the pathfind queue (requests waiting for their
//    turn: 5000 cells a frame are examined at most), requests dropped because it was full, and how
//    often the pathfind zones were computed again (after buildings appear or go; no paths that frame).
//  - client frames: passes of the main loop (one drawn frame each), frames a second, the
//    GameClient::update time (drawing included) and the longest gap between two frames.
//  - logic frames a second of wall-clock time (30 = the normal game speed; with -noFPSLimit and
//    -headless the logic runs as fast as it can).
//  - objects, process memory (private bytes), memory pools (bytes in use / allocated).
//  - in the summary: the memory pools that use the most; with GGC_PERF_MODULES=1 also the update
//    modules that took the most time (by module class).  Timing every module update makes the
//    object updates about 10% slower, so it is off by default.
//  - each period and the summary also give the slowest logic frame: its sections, whether the
//    pathfind zones were computed in it, and (with GGC_PERF_MODULES=1) its slowest module update.
//  - (R7.8 (4)) the drawn frames: the time between two of them (50th / 99th percentile, besides the
//    longest), and the parts of drawing one (Part below), each its CPU time ("cpu_<part>", the time
//    the game spends recording it) and its GPU time ("gpu_<part>", timestamps on the GPU, from the
//    display: setGpuMarker), averages per drawn frame; the GPU's whole frame ("gpu_frame"), the
//    draw calls of a frame ("draws") and the CPU's wait for the GPU when a frame begins ("gpu_wait").
//  - (R7.8 (5)) the process's handles ("handles"); what the renderer holds ("textures", "buffers", "gpu_used_mb",
//    "gpu_mb", "pipelines"): for long runs.
//  - (P5, the four-line plan) two parts of the partition manager's time, not in the sums of the sections:
//    "contacts" (the cells of the objects that moved, the possible collisions found) and "collide" (those pairs tested
//    and handled: onCollide, the physics' pushes and crushes). The physics itself (PhysicsBehavior) is an update
//    module: GGC_PERF_MODULES=1 gives its time.
//  - (e12_ai, the coordinator 11-14) beside the wall times, in the summary: the sections' CPU cycles of the thread
//    (QueryThreadCycleTime, millions: "summary cycles"; not the time the thread waited for the processor), and counts that
//    do not depend on the machine's load ("summary counts": the AI's commands, path requests queued, the 20-unit
//    search's cells, the AI's heuristic values, objects its look went through, states scored, strategy looks)
//  - (R11 perf) GGC_PERF_SHELL=1: outside a game too (the front end), every n drawn frames a "[perf] shell"
//    line with the same keys as the "draw" line of a game; it stops while a game is played.
//
// Reads only: the game logic does not depend on it (logic CRC unaffected).  Without -perfReport
// each measuring point costs one test of a flag.
// The lines are "key=value" pairs, for tools/perf/perf_summary.py.
// ---------------------------------------------------------------------------

#pragma once

namespace PerfStats
{
	enum Section
	{
		LOGIC,			///< GameLogic::update, whole
		SCRIPTS,		///< script engine
		OBJECTS,		///< update modules of the objects
		PATHFIND,		///< pathfind queue
		PLAYERS,		///< players (AI players, production, ...)
		PARTITION,	///< partition manager
		CRC,				///< logic CRC
		CLIENT,			///< GameClient::update (drawing included)
		SECTION_COUNT
	};

	extern Bool g_enabled;	///< -perfReport given
	extern Bool g_modules;	///< -perfReport and GGC_PERF_MODULES=1: time every module update

	/// GameEngine::init: read -perfReport
	void init();

	/// a time stamp (performance counter ticks)
	Int64 now();

	/// add a measured time to a section of the current frame
	void add(Section section, Int64 ticks);

	/// (P5) parts of a section, reported besides the sections (not in their sums)
	enum SubSection
	{
		SUB_CONTACTS,	///< PARTITION: the cells of the objects that moved, the possible collisions found
		SUB_COLLIDE,	///< PARTITION: those pairs tested and handled (onCollide)
		// (2026-11-01) parts of "other" (GameLogic::update outside the sections)
		SUB_TERRAIN,	///< TerrainLogic::update
		SUB_COMMANDS,	///< the recorder, the command list carried out
		SUB_DESTROY,	///< the objects destroyed at the end of the frame
		SUB_STORES,		///< the weapon and locomotor stores, the victory conditions, the disabled statuses
		SUB_RA3GAME,	///< RA3Game, TestSkirmish, DebugMode::watch
		SUB_STEERING,	///< the new pathfinding's steering pass
		SUB_NAVMESH,	///< the navmesh built
		SUB_RECORDER,	///< (2026-11-02) the recorder alone (in "commands": the replay written, flushed)
		SUB_GOALSNAP,	///< (c51) the goal snap (Pathfinder::adjustGoalNearestRA3: 690F20 / Goal_pickPoint's)
		SUB_REACHCHAIN,	///< (GZ2) 6AF3A0 (Pathfinder::ra3PointFindChainCore)
		SUB_QUICKPATH,	///< (GZ2) Generals' zones' quick path (Pathfinder::clientSafeQuickDoesPathExist)
		SUB_COUNT
	};
	void addSub(SubSection sub, Int64 ticks);

	/// (e12_ai) the thread's CPU cycles so far (QueryThreadCycleTime); a section's cycles of the current frame
	Int64 cycles();
	void addCycles(Section section, Int64 cycles);
	/// (e12_ai) the counts beside the times (the game's totals in the summary)
	enum Counter
	{
		CNT_AI_COMMANDS,	///< commands from the AI (aiDoCommand, CMD_FROM_AI)
		CNT_PATH_QUEUED,	///< path requests queued (Pathfinder::queueForPath)
		CNT_RA3_CELLS,		///< the 20-unit search's cells (our count, Pathfinder m_ra3FrameCount)
		CNT_AI_VALUES,		///< the AI's heuristic values (RA3AIPlayer::value)
		CNT_AI_LOOK,		///< objects the AI's look went through (RA3AIPlayer::look)
		CNT_AI_STATES,		///< the AI's states scored (RA3AIPlayer::updateStates)
		CNT_AI_STRATEGY,	///< the AI's strategy looks (RA3AIPlayer::updateStrategy)
		// (e14_s56) the path requests by where they come from ("summary requests")
		CNT_REQ_MOVE,		///< AIUpdateInterface::requestPath calls (786940's callers)
		CNT_REQ_REPATH,		///< AIInternalMoveToState::update's re-requests (8084B0's vt+80)
		CNT_REQ_BLOCKED,	///< AIInternalMoveToState::update found the unit blocked (Generals' forced repath; not with the new tier)
		CNT_REQ_CREATE85,	///< 85 UnitAICreatePathState's enter (RA3CreatePathState)
		CNT_ENTER_LOOP,		///< 802190's 2000 UnitAICanEnterState failed (-> 1 MoveToGoal again: a new 85)
		CNT_REQ_GATE,		///< requestPath not asked: on a special path node (786940's gate)
		CNT_QUEUE_DUP,		///< queueForPath: the object already queued (6B0B10)
		// (e16_ai) the RA3 AI's orders kept back (RA3AIPlayer::mayOrder; "summary aiorders")
		CNT_AI_SKIP_SAME_FRAME,	///< the same order to the unit this frame already
		CNT_AI_SKIP_GUARD,		///< the same guard to a unit guarding
		CNT_AI_SKIP_BACKOFF,	///< the same order after one the unit did not move for (4 periods)
		CNT_AI_SKIP_IMMOBILE,	///< a move to a unit that cannot move
		CNT_AI_SKIP_REENTER,	///< (e21_amove) the micro's enter to a unit already entering that building
		CNT_SNAP_CALLS,			///< (c51) the goal snaps (adjustGoalNearestRA3)
		CNT_SNAP_EXHAUSTED,		///< (c51) those whose spiral found no cell (its whole budget walked)
		CNT_CHAIN_CALLS,		///< (GZ2) 6AF3A0's calls
		CNT_QUICK_CALLS,		///< (GZ2) clientSafeQuickDoesPathExist's calls
		CNT_ZONE_NONLOGIC,		///< (GZ1) a level-1 table asked for outside the logic's update (not made; must be 0)
		CNT_ZONE_UIBUILD,       ///< (E161 12-06, PT6-1) a level-1 table part made outside the logic's update for the interface's reach query
		CNT_DOCK_PLACE_FAIL,	///< (dock package W1) DockCanGoDirect failed by an assisted-placement branch (81F0F0)
		CNT_DOCK_LINE,			///< (dock package) DockUpdate::computeApproachPosition's calls
		CNT_DOCK_LINE_FIND,		///< (dock package) those that ran findPositionAround (Generals' zones' quick path)
		CNT_SKIP_ADJUSTED,		///< (dock package) 104 skipped the move by the adjusted point (it would not have by the machine's)
		COUNTER_COUNT
	};
	void count(Counter counter, Int n = 1);

	/// measures the time of a block as a subsection (when enabled)
	class SubScope
	{
	public:
		explicit SubScope(SubSection sub) : m_sub(sub), m_start(g_enabled ? now() : 0) {}
		~SubScope() { if (m_start != 0) addSub(m_sub, now() - m_start); }
	private:
		SubScope(const SubScope &);
		SubScope &operator=(const SubScope &);
		SubSection m_sub;
		Int64 m_start;
	};

	/// measures the time of a block (when enabled)
	class Scope
	{
	public:
		explicit Scope(Section section) : m_section(section), m_start(g_enabled ? now() : 0), m_cycles(g_enabled ? cycles() : 0) {}
		~Scope() { if (m_start != 0) { add(m_section, now() - m_start); addCycles(m_section, cycles() - m_cycles); } }
	private:
		Scope(const Scope &);
		Scope &operator=(const Scope &);
		Section m_section;
		Int64 m_start;
		Int64 m_cycles;	///< (e12_ai) the thread's cycles at the start
	};

	/// (R7.8 (4)) the parts of drawing a frame (W3DDisplay::draw); some are in others (DRAW holds the rest;
	/// PREPARE holds SHROUD and ENGINE_PARTICLES; VIEWS the world's: SHADOWS .. PARTICLES; PARTICLES holds
	/// PARTICLE_UPDATE; UI holds UI_SCRIPTS)
	enum Part
	{
		PART_DRAW,			///< W3DDisplay::draw, whole
		PART_PREPARE,		///< before the frame's drawing: the shroud, the engine's particle systems, render targets
		PART_SHROUD,		///< ... the shroud's texture (W3DShroud::render)
		PART_ENGINE_PARTICLES,	///< ... the engine's (Zero Hour's) particle systems (ParticleSystemManager::draw)
		PART_VIEWS,			///< the views of the world (drawViews)
		PART_SHADOWS,		///< Red Alert 3's sun shadow map (RA3Shadows::render)
		PART_TERRAIN,		///< Red Alert 3's terrain (RA3TerrainRender::draw)
		PART_WATER,			///< Red Alert 3's water, its reflection included (RA3WaterRender::draw)
		PART_MODELS,		///< Red Alert 3's models, their opaque parts (RA3ModelDraw::renderPass)
		PART_BLENDED,		///< ... their blended parts
		PART_PARTICLES,	///< Red Alert 3's particles (RA3Particles::render; the beams and tracers)
		PART_PARTICLE_UPDATE,	///< ... the particles moved, made and gone (on the CPU)
		PART_SCENE_END,	///< the world finished: the sorted draws, post-processing, anti-aliasing, upscaling
		PART_UI,				///< the interface: the in-game UI's, the game client's, Red Alert 3's movies, the mouse
		PART_UI_SCRIPTS,	///< Red Alert 3's interface scripts (RA3UI::update: Lua)
		PART_OVERLAY,		///< over the interface: videos, the letter box, the debug displays, the model preview
		PART_PRESENT,		///< the frame handed to the GPU and shown (WW3D::End_Render)
		PART_COUNT
	};

	/// marks where a part's GPU work begins and ends in the frame being recorded (set by the display with
	/// -perfReport; nullptr: no GPU times)
	typedef void (*GpuMarker)(Int part, Bool begin);
	void setGpuMarker(GpuMarker marker);

	/// add the CPU time of a part of the frame being drawn
	void addPart(Part part, Int64 ticks);

	/// measures a part's CPU time, and marks its GPU work (when enabled)
	class PartScope
	{
	public:
		explicit PartScope(Part part);
		~PartScope();
	private:
		PartScope(const PartScope &);
		PartScope &operator=(const PartScope &);
		Part m_part;
		Int64 m_start;
	};

	/// the display: what the GPU took for the last frame it finished (milliseconds; partMs[PART_COUNT], a part
	/// < 0 when it was not marked), that frame's draw calls, and how long the CPU waited when it began (for the
	/// GPU to finish the frame before it, for a swapchain image: in the CPU time of the part that drew first)
	void gpuFrame(const double *partMs, double frameMs, Int draws, double waitMs);

	/// (R7.8 (5)) what the renderer holds now (from the display; long runs: it must not grow): live textures and
	/// buffers, GPU memory of the allocator in use and allocated (MB), pipelines (both kinds)
	struct DeviceStats
	{
		Int textures;
		Int buffers;
		Real gpuUsedMB;
		Real gpuMB;
		Int pipelines;
	};
	typedef Bool (*DeviceStatsFn)(DeviceStats &out);
	void setDeviceStats(DeviceStatsFn fn);
	Bool deviceStats(DeviceStats &out);		///< FALSE: no renderer
	/// (R7.8 (5)) the process now: private bytes (MB), kernel handles, GDI and USER objects
	void processStats(Real &privateMB, Int &handles, Int &gdiObjects, Int &userObjects);

	/// GameLogic::update: the time of one update of an update module (module class name key)
	void moduleUpdate(Int moduleNameKey, Int64 ticks);

	/// Pathfinder::processPathfindQueue: what it did this frame
	void pathfindQueue(Int pathsFound, Int cellsExamined, Int stillQueued);

	/// (R9.5) one request of the pathfind queue: its time, the cells it examined, the open list cells walked over to
	/// insert into it (g_openListSteps), the time of its searches (g_pathPartTicks, during it)
	void pathfindRequest(Int64 ticks, Int cells, Int64 steps, const Int64 *partTicks);

	/// (R9.5) open list cells walked over by the insertions into the pathfinder's sorted open list (always counted: one
	/// addition an insertion; read by the worst frame's report)
	extern Int64 g_openListSteps;

	/// (R9.5) the searches of the pathfinder (inclusive times of its functions, ticks), for the slowest request: what it was
	enum PathPart
	{
		PP_FIND, PP_CLOSEST, PP_GROUND, PP_HIER, PP_ATTACK, PP_SAFE, PP_PATCH, PP_AWAY, PP_CLEAN, PP_BUILD, PP_ADJUST,
		PP_COUNT
	};
	extern Int64 g_pathPartTicks[PP_COUNT];
	class PathScope
	{
	public:
		explicit PathScope(PathPart part) : m_part(part), m_start(g_enabled ? now() : 0) {}
		~PathScope() { if (m_start != 0) g_pathPartTicks[m_part] += now() - m_start; }
	private:
		PathPart m_part;
		Int64 m_start;
	};
	/// Pathfinder::queueForPath: the queue was full, the request is dropped
	void pathfindQueueFull();
	/// Pathfinder::processPathfindQueue: the zones were computed again (instead of paths)
	void pathfindZones();
	/// PathfindZoneManager::calculateZones: the time of one of its parts (ZONE_PHASES)
	enum { ZONE_PHASES = 5 };
	void zonePhase(Int phase, Int64 ticks);
	/// (c51) the zone builds: Generals' calculateZones (the pathfind queue's), our Red Alert 3 zones again (ra3ZoneRebuild),
	/// their level 1 (ra3ZoneLevel1, the extra tables in it) and its two extra tables; each one's time ("summary zonebuilds")
	enum ZoneBuild { ZB_GENERALS, ZB_RA3_REBUILD, ZB_RA3_LEVEL1, ZB_RA3_AUX, ZB_COUNT };
	void zoneBuild(Int which, Int64 ticks);

	/// GameEngine::update, after a logic frame
	void logicFrameDone();
	/// GameEngine::execute, after each pass of the main loop
	void clientFrameDone();
	/// GameEngine::execute, when it quits: the summary of a game being measured
	void shutdown();
}
