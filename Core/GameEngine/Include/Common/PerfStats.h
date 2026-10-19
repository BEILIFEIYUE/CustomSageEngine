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

	/// measures the time of a block (when enabled)
	class Scope
	{
	public:
		explicit Scope(Section section) : m_section(section), m_start(g_enabled ? now() : 0) {}
		~Scope() { if (m_start != 0) add(m_section, now() - m_start); }
	private:
		Scope(const Scope &);
		Scope &operator=(const Scope &);
		Section m_section;
		Int64 m_start;
	};

	/// GameLogic::update: the time of one update of an update module (module class name key)
	void moduleUpdate(Int moduleNameKey, Int64 ticks);

	/// Pathfinder::processPathfindQueue: what it did this frame
	void pathfindQueue(Int pathsFound, Int cellsExamined, Int stillQueued);
	/// Pathfinder::queueForPath: the queue was full, the request is dropped
	void pathfindQueueFull();
	/// Pathfinder::processPathfindQueue: the zones were computed again (instead of paths)
	void pathfindZones();
	/// PathfindZoneManager::calculateZones: the time of one of its parts (ZONE_PHASES)
	enum { ZONE_PHASES = 5 };
	void zonePhase(Int phase, Int64 ticks);

	/// GameEngine::update, after a logic frame
	void logicFrameDone();
	/// GameEngine::execute, after each pass of the main loop
	void clientFrameDone();
	/// GameEngine::execute, when it quits: the summary of a game being measured
	void shutdown();
}
