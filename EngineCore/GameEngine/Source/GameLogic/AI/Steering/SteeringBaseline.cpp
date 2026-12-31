/*
**	Command & Conquer Generals Zero Hour(tm) / CustomSageEngine
**	Navigation redesign, Phase 1 baseline instrumentation (P1-S1).
**	See SteeringBaseline.h.
*/

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/AI/Steering/SteeringBaseline.h"
#include "Common/Debug.h"
#include <cstdio>

namespace SteeringBaseline
{
	Int64 g_blockedUnitFrames = 0;
	Int64 g_stuckUnitFrames = 0;
	Int64 g_collisionCalls = 0;
	Int64 g_unblockRepaths = 0;
	Int64 g_framesMeasured = 0;

	static UnsignedInt s_lastFrame = 0;

	void noteLogicFrame(UnsignedInt frame)
	{
		if (frame != s_lastFrame)
		{
			s_lastFrame = frame;
			++g_framesMeasured;
		}
	}

	void report()
	{
		fprintf(stderr, "[steer] frames=%I64d collisionCalls=%I64d blockedUnitFrames=%I64d stuckUnitFrames=%I64d unblockRepaths=%I64d\n",
			g_framesMeasured, g_collisionCalls, g_blockedUnitFrames, g_stuckUnitFrames, g_unblockRepaths);
		if (g_framesMeasured > 0)
		{
			fprintf(stderr, "[steer] per-frame: collisionCalls=%.3f blocked=%.3f stuck=%.3f\n",
				(double)g_collisionCalls / (double)g_framesMeasured,
				(double)g_blockedUnitFrames / (double)g_framesMeasured,
				(double)g_stuckUnitFrames / (double)g_framesMeasured);
		}
		DEBUG_LOG(("SteeringBaseline: frames=%I64d collisionCalls=%I64d blockedUnitFrames=%I64d stuckUnitFrames=%I64d unblockRepaths=%I64d",
			g_framesMeasured, g_collisionCalls, g_blockedUnitFrames, g_stuckUnitFrames, g_unblockRepaths));
	}

	void reset()
	{
		g_blockedUnitFrames = 0;
		g_stuckUnitFrames = 0;
		g_collisionCalls = 0;
		g_unblockRepaths = 0;
		g_framesMeasured = 0;
		s_lastFrame = 0;
	}
}
