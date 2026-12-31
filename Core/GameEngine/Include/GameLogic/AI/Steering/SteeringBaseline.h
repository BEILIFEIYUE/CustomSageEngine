/*
**	Command & Conquer Generals Zero Hour(tm) / CustomSageEngine
**	Navigation redesign, Phase 1 baseline instrumentation (P1-S1).
**
**	Counts the symptoms the ORCA steering layer is meant to fix, so that
**	baseline runs and steering runs can be compared (see NAVIGATION-REDESIGN.md
**	section 4.1). Always compiled in; always counted; zero behavior change.
*/

#pragma once

#include "Common/GameType.h"

namespace SteeringBaseline
{
	// Incremented once per AI unit per frame that reports being blocked by
	// another unit (AIUpdateInterface sets m_isBlocked in processCollision).
	extern Int64 g_blockedUnitFrames;
	// Incremented once per AI unit per frame that is blocked and has been
	// stuck long enough to require a repath (m_isBlockedAndStuck).
	extern Int64 g_stuckUnitFrames;
	// Incremented once per AIUpdateInterface::processCollision call (the
	// AI-side collision arbitration entry point).
	extern Int64 g_collisionCalls;
	// Incremented once per successful pathfind that cleared the blocked state.
	extern Int64 g_unblockRepaths;

	// Counted at most once per logic frame (duplicate/same-frame calls ignored).
	extern Int64 g_framesMeasured;
	void noteLogicFrame(UnsignedInt frame);

	// Dumps the counters via DEBUG_LOG (called from PerfStats::shutdown).
	void report();
	// Zeroes all counters (new map).
	void reset();
}
