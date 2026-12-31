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

// PerfStats.cpp -- CustomSageEngine: performance statistics of a game (see PerfStats.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/PerfStats.h"

#include "Common/GameMemory.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AI/Steering/SteeringBaseline.h" // P1-S1 baseline instrumentation

#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2
#endif
#include <psapi.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace PerfStats
{
	Bool g_enabled = FALSE;
	Bool g_modules = FALSE;
	Int64 g_openListSteps = 0;
	Int64 g_pathPartTicks[PP_COUNT];
}

namespace
{
using namespace PerfStats;

Int64 s_freq = 1;
Int s_every = 0;

/// sums over a number of logic frames
struct Totals
{
	Int frames;
	Int64 section[SECTION_COUNT];		///< ticks
	Int64 sub[SUB_COUNT];				///< (P5) ticks
	Int64 logicMax;
	Int64 pathfindMax;
	Int paths;
	Int64 cells;
	Int64 queueSum;
	Int queueMax;
	Int queueWaitFrames;		///< frames that ended with requests still queued
	Int queueFull;
	Int zones;			///< pathfind zones computed again
	Int clientFrames;
	Int64 clientGapMax;
	// (R7.8 (4)) the parts of the drawn frames: CPU ticks; GPU milliseconds and the frames they were measured in
	Int64 partTicks[PART_COUNT];
	double gpuPartMs[PART_COUNT];
	Int gpuPartFrames[PART_COUNT];
	double gpuFrameMs;
	double gpuWaitMs;
	Int gpuFrames;
	Int64 draws;
	// the slowest logic frame
	UnsignedInt worstFrame;
	Int64 worstSection[SECTION_COUNT];
	Int64 worstSub[SUB_COUNT];
	Int worstZones;
	Int worstModuleKey;
	Int64 worstModuleTicks;
	// (R9.5) its pathfinding: paths, cells, open list steps; its slowest request
	Int worstPaths;
	Int worstCells;
	Int64 worstSteps;
	Int64 worstRequestTicks;
	Int worstRequestCells;
	Int64 worstRequestSteps;
	Int64 worstRequestParts[PP_COUNT];

	void clear() { memset(this, 0, sizeof(*this)); }
};

Totals s_window;
Totals s_game;
std::vector<float> s_windowLogicMs;

/// the logic frame times of the whole game, 0.1 ms buckets (the last one: 200 ms and more)
const Int HIST_BUCKETS = 2000;
Int s_hist[HIST_BUCKETS + 1];
/// (P0-5, user 11-06) the logic frame times less the players' update (the skirmish-AI players: section PLAYERS), the
/// whole game's (as s_hist); their sum, the slowest and its frame
Int s_histNoPl[HIST_BUCKETS + 1];
double s_noPlSumMs = 0.0;
double s_noPlMaxMs = 0.0;
UnsignedInt s_noPlMaxFrame = 0;
/// (R7.8 (4)) the times between drawn frames: the period's (milliseconds), the whole game's (as s_hist)
std::vector<float> s_windowGapMs;
Int s_gapHist[HIST_BUCKETS + 1];

GpuMarker s_gpuMarker = nullptr;
DeviceStatsFn s_deviceStats = nullptr;

const char *const s_partNames[PART_COUNT] =
{
	"draw", "prepare", "shroud", "engine_particles", "views", "shadows", "terrain", "water", "models", "blended",
	"particles", "particle_update", "scene_end", "ui", "ui_scripts", "overlay", "present"
};

/// the current logic frame
Int64 s_frame[SECTION_COUNT];
Int64 s_frameCycles[SECTION_COUNT];		///< (e12_ai) the thread's cycles by section in the frame
Int64 s_gameCycles[SECTION_COUNT];		///< (e12_ai) ... in the game
Int64 s_gameCyclesLogicMax = 0;			///< (e12_ai) the frame with the most logic cycles
Int64 s_counts[COUNTER_COUNT];			///< (e12_ai) the game's counts
Int64 s_frameSub[SUB_COUNT];
Int s_framePaths = 0;
Int s_frameCells = 0;
Int s_frameQueue = 0;
Int s_frameZones = 0;
Int s_frameModuleKey = 0;			///< the slowest module update of the frame
Int64 s_frameModuleTicks = 0;
Int64 s_frameStepsStart = 0;		///< (R9.5) g_openListSteps when the frame began
Int64 s_frameRequestTicks = 0;		///< (R9.5) the slowest pathfind request of the frame
Int s_frameRequestCells = 0;
Int64 s_frameRequestSteps = 0;
Int64 s_frameRequestParts[PP_COUNT];

Bool s_measuring = FALSE;
Bool s_shell = FALSE;			///< (R11 perf) CSE_PERF_SHELL=1: the drawn frames outside a game too
Bool s_inShell = FALSE;			///< measuring the shell's drawn frames now (s_measuring is set as well)
UnsignedInt s_firstFrame = 0;
UnsignedInt s_lastFrame = 0;
UnsignedInt s_windowFirstFrame = 0;
Int64 s_gameStart = 0;
Int64 s_windowStart = 0;
Int64 s_lastClientFrame = 0;

/// the time of the update modules by module class (whole game)
struct ModuleTime
{
	Int64 ticks;
	Int64 calls;
	Int64 maxTicks;
};
std::map<Int, ModuleTime> s_modules;

/// the parts of the pathfind zone computation (whole game)
Int64 s_zonePhases[ZONE_PHASES];
Int s_zbCount[ZB_COUNT];					///< (c51) the zone builds: how many, their time, the longest and its frame
Int64 s_zbTicks[ZB_COUNT];
Int64 s_zbMax[ZB_COUNT];
UnsignedInt s_zbMaxFrame[ZB_COUNT];
Int s_zfCount = 0;							///< (dock package) the frames Generals' zones were made in: how many, their pathfinding,
Int64 s_zfPath = 0;							///< its longest (and frame), their longest logic (and frame)
Int64 s_zfPathMax = 0;
UnsignedInt s_zfPathMaxFrame = 0;
Int64 s_zfLogicMax = 0;
UnsignedInt s_zfLogicMaxFrame = 0;

Real s_peakPrivateMB = 0;
Real s_peakPoolUsedMB = 0;
UnsignedInt s_peakObjects = 0;

const char *const s_sectionNames[SECTION_COUNT] =
{
	"logic", "scripts", "objects", "pathfind", "players", "partition", "crc", "client"
};

const char *const s_subNames[SUB_COUNT] = { "contacts", "collide", "terrain", "commands", "destroy", "stores", "ra3game",
	"steering", "navmesh", "recorder", "goalsnap", "reachchain", "quickpath" };

double ms(Int64 ticks)
{
	return (double)ticks * 1000.0 / (double)s_freq;
}

void say(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	fprintf(stderr, "[perf] %s\n", buf);
	fflush(stderr);
}

void clearFrame()
{
	memset(s_frame, 0, sizeof(s_frame));
	memset(s_frameCycles, 0, sizeof(s_frameCycles));
	memset(s_frameSub, 0, sizeof(s_frameSub));
	s_framePaths = 0;
	s_frameCells = 0;
	s_frameQueue = 0;
	s_frameZones = 0;
	s_frameModuleKey = 0;
	s_frameModuleTicks = 0;
	s_frameStepsStart = g_openListSteps;
	s_frameRequestTicks = 0;
	s_frameRequestCells = 0;
	s_frameRequestSteps = 0;
}

Real privateMB()
{
	PROCESS_MEMORY_COUNTERS_EX pmc;
	memset(&pmc, 0, sizeof(pmc));
	pmc.cb = sizeof(pmc);
	if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&pmc, sizeof(pmc)))
		return (Real)((double)pmc.PrivateUsage / (1024.0 * 1024.0));
	return 0;
}

DWORD handleCount()
{
	DWORD n = 0;
	if (!GetProcessHandleCount(GetCurrentProcess(), &n))
		n = 0;
	return n;
}

void poolMB(Real &usedMB, Real &totalMB)
{
	double used = 0;
	double total = 0;
	if (TheMemoryPoolFactory)
	{
		const Int count = TheMemoryPoolFactory->getMemoryPoolCount();
		for (Int i = 0; i < count; ++i)
		{
			MemoryPool *pool = TheMemoryPoolFactory->getNthMemoryPool(i);
			if (!pool)
				continue;
			const double size = pool->getAllocationSize();
			used += size * pool->getUsedBlockCount();
			total += size * pool->getTotalBlockCount();
		}
	}
	usedMB = (Real)(used / (1024.0 * 1024.0));
	totalMB = (Real)(total / (1024.0 * 1024.0));
}

void addFrame(Totals &t, Int64 logic)
{
	++t.frames;
	for (Int s = 0; s < SECTION_COUNT; ++s)
		if (s != CLIENT)
			t.section[s] += s_frame[s];
	for (Int s = 0; s < SUB_COUNT; ++s)
		t.sub[s] += s_frameSub[s];
	if (logic > t.logicMax)
	{
		t.logicMax = logic;
		t.worstFrame = s_lastFrame;
		memcpy(t.worstSection, s_frame, sizeof(t.worstSection));
		memcpy(t.worstSub, s_frameSub, sizeof(t.worstSub));
		t.worstZones = s_frameZones;
		t.worstModuleKey = s_frameModuleKey;
		t.worstModuleTicks = s_frameModuleTicks;
		t.worstPaths = s_framePaths;
		t.worstCells = s_frameCells;
		t.worstSteps = g_openListSteps - s_frameStepsStart;
		t.worstRequestTicks = s_frameRequestTicks;
		t.worstRequestCells = s_frameRequestCells;
		t.worstRequestSteps = s_frameRequestSteps;
		memcpy(t.worstRequestParts, s_frameRequestParts, sizeof(t.worstRequestParts));
	}
	t.pathfindMax = max(t.pathfindMax, s_frame[PATHFIND]);
	t.paths += s_framePaths;
	t.cells += s_frameCells;
	t.queueSum += s_frameQueue;
	t.queueMax = max(t.queueMax, s_frameQueue);
	if (s_frameQueue > 0)
		++t.queueWaitFrames;
}

/// the slowest logic frame: its sections and its slowest module update
void reportWorst(const char *what, const Totals &t)
{
	char buf[1024];
	size_t len = 0;
	Int64 parts = 0;
	buf[0] = 0;
	for (Int s = SCRIPTS; s < CLIENT; ++s)
	{
		parts += t.worstSection[s];
		len += snprintf(buf + len, sizeof(buf) - min(len, sizeof(buf)), "%s=%.2f ", s_sectionNames[s], ms(t.worstSection[s]));
	}
	len += snprintf(buf + min(len, sizeof(buf)), sizeof(buf) - min(len, sizeof(buf)), "other=%.2f", ms(t.worstSection[LOGIC] - parts));
	for (Int s = 0; s < SUB_COUNT; ++s)
		len += snprintf(buf + min(len, sizeof(buf)), sizeof(buf) - min(len, sizeof(buf)), " %s=%.2f", s_subNames[s], ms(t.worstSub[s]));
	say("%s frame=%u logic=%.2f %s zones=%d module=%s module_ms=%.2f paths=%d cells=%d open_steps=%lld request_ms=%.2f "
		"request_cells=%d request_steps=%lld", what, t.worstFrame, ms(t.logicMax), buf,
		t.worstZones, t.worstModuleKey && TheNameKeyGenerator ? TheNameKeyGenerator->keyToName((NameKeyType)t.worstModuleKey).str() : "-",
		ms(t.worstModuleTicks), t.worstPaths, t.worstCells, (long long)t.worstSteps, ms(t.worstRequestTicks),
		t.worstRequestCells, (long long)t.worstRequestSteps);
	static const char *const partNames[PP_COUNT] =
		{ "find", "closest", "ground", "hier", "attack", "safe", "patch", "away", "clean", "build", "adjust" };
	char parts2[512];
	size_t len2 = 0;
	parts2[0] = 0;
	for (Int i = 0; i < PP_COUNT; ++i)
		if (t.worstRequestParts[i] != 0)
			len2 += snprintf(parts2 + len2, sizeof(parts2) - min(len2, sizeof(parts2)), "%s=%.2f ", partNames[i], ms(t.worstRequestParts[i]));
	if (parts2[0])
		say("%s request_parts %s", what, parts2);
}

/// "scripts=0.41 objects=..." averages per logic frame
void sectionAverages(const Totals &t, char *buf, size_t size)
{
	const double frames = t.frames > 0 ? t.frames : 1;
	Int64 parts = 0;
	size_t len = 0;
	buf[0] = 0;
	for (Int s = SCRIPTS; s < CLIENT; ++s)
	{
		parts += t.section[s];
		len += snprintf(buf + len, size - min(len, size), "%s=%.2f ", s_sectionNames[s], ms(t.section[s]) / frames);
	}
	len += snprintf(buf + min(len, size), size - min(len, size), "other=%.2f", ms(t.section[LOGIC] - parts) / frames);
	for (Int s = 0; s < SUB_COUNT; ++s)
		len += snprintf(buf + min(len, size), size - min(len, size), " %s=%.2f", s_subNames[s], ms(t.sub[s]) / frames);
}

void start(UnsignedInt frame)
{
	s_measuring = TRUE;
	s_window.clear();
	s_game.clear();
	s_windowLogicMs.clear();
	memset(s_hist, 0, sizeof(s_hist));
	memset(s_histNoPl, 0, sizeof(s_histNoPl));
	s_noPlSumMs = 0.0;
	s_noPlMaxMs = 0.0;
	s_noPlMaxFrame = 0;
	s_windowGapMs.clear();
	memset(s_gapHist, 0, sizeof(s_gapHist));
	s_firstFrame = frame;
	s_lastFrame = frame;
	s_windowFirstFrame = frame;
	s_gameStart = s_windowStart = s_lastClientFrame = now();
	s_peakPrivateMB = 0;
	s_peakPoolUsedMB = 0;
	s_peakObjects = 0;
	s_modules.clear();
	memset(s_zonePhases, 0, sizeof(s_zonePhases));
	memset(s_zbCount, 0, sizeof(s_zbCount));
	memset(s_zbTicks, 0, sizeof(s_zbTicks));
	memset(s_zbMax, 0, sizeof(s_zbMax));
	memset(s_zbMaxFrame, 0, sizeof(s_zbMaxFrame));
	s_zfCount = 0; s_zfPath = 0; s_zfPathMax = 0; s_zfPathMaxFrame = 0; s_zfLogicMax = 0; s_zfLogicMaxFrame = 0;
	memset(s_gameCycles, 0, sizeof(s_gameCycles));
	s_gameCyclesLogicMax = 0;
	memset(s_counts, 0, sizeof(s_counts));
	say("start map=%s players=%d frame=%u every=%d", TheGlobalData->m_mapName.str(),
		ThePlayerList ? ThePlayerList->getPlayerCount() : 0, frame, s_every);
}

/// the percentile q of sorted values (0 when none)
double percentile(const std::vector<float> &sorted, double q)
{
	return sorted.empty() ? 0.0 : sorted[(size_t)(q * (sorted.size() - 1))];
}

/// (R7.8 (4)) a period's or the game's drawn frames: frames a second, the times between them, the parts' CPU
/// and GPU times (averages per drawn frame), the GPU's frame, the draw calls
void reportDraw(const char *what, const Totals &t, double wall, double p50, double p99)
{
	const double n = t.clientFrames > 0 ? t.clientFrames : 1;
	char cpu[512], gpu[512];
	size_t c = 0, g = 0;
	cpu[0] = gpu[0] = 0;
	for (Int p = 0; p < PART_COUNT; ++p)
	{
		c += snprintf(cpu + c, sizeof(cpu) - min(c, sizeof(cpu)), "%scpu_%s=%.2f", p ? " " : "", s_partNames[p],
		              ms(t.partTicks[p]) / n);
		if (t.gpuPartFrames[p] > 0)
			g += snprintf(gpu + g, sizeof(gpu) - min(g, sizeof(gpu)), " gpu_%s=%.2f", s_partNames[p],
			              t.gpuPartMs[p] / max(1, t.gpuFrames));
	}
	DeviceStats dev;
	if (!deviceStats(dev))
		memset(&dev, 0, sizeof(dev));
	say("%s client_frames=%d client_fps=%.1f client_avg=%.2f client_rest=%.2f client_p50=%.2f client_p99=%.2f "
		"client_gap_max=%.1f %s gpu_frame=%.2f gpu_wait=%.2f gpu_frames=%d%s draws=%.0f textures=%d buffers=%d "
		"gpu_used_mb=%.0f gpu_mb=%.0f pipelines=%d",
		what, t.clientFrames, wall > 0 ? t.clientFrames / wall : 0.0, ms(t.section[CLIENT]) / n,
		(ms(t.section[CLIENT]) - ms(t.partTicks[PART_DRAW])) / n, p50, p99, ms(t.clientGapMax), cpu,
		t.gpuFrames > 0 ? t.gpuFrameMs / t.gpuFrames : 0.0, t.gpuFrames > 0 ? t.gpuWaitMs / t.gpuFrames : 0.0, t.gpuFrames, gpu, t.gpuFrames > 0 ? (double)t.draws / t.gpuFrames : 0.0,
		dev.textures, dev.buffers, dev.gpuUsedMB, dev.gpuMB, dev.pipelines);
}

/// (R11 perf) a game is being played (not the shell, its map or a load)
Bool inGameNow()
{
	return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()
		&& !TheGameLogic->isLoadingMap() && !TheGameLogic->isLoadingSave();
}

/// (R11 perf) CSE_PERF_SHELL: begins measuring the drawn frames of the shell (front end)
void startShell()
{
	s_measuring = TRUE;
	s_inShell = TRUE;
	s_window.clear();
	s_game.clear();
	s_windowGapMs.clear();
	s_windowStart = s_lastClientFrame = now();
	say("shell start every=%d", s_every);
}

/// (R11 perf) every n drawn frames in the shell: the "[perf] shell" line (as the "draw" line of a game)
void reportShell()
{
	const Int64 t = now();
	const double wall = ms(t - s_windowStart) / 1000.0;
	std::vector<float> gaps(s_windowGapMs);
	std::sort(gaps.begin(), gaps.end());
	reportDraw("shell", s_window, wall, percentile(gaps, 0.5), percentile(gaps, 0.99));
	s_window.clear();
	s_windowGapMs.clear();
	s_windowStart = t;
}

void reportWindow(UnsignedInt frame)
{
	const Int64 t = now();
	const double wall = ms(t - s_windowStart) / 1000.0;
	const Int n = max(1, s_window.frames);

	std::vector<float> sorted(s_windowLogicMs);
	std::sort(sorted.begin(), sorted.end());
	const double p99 = sorted.empty() ? 0.0 : sorted[(size_t)(0.99 * (sorted.size() - 1))];

	const UnsignedInt objects = TheGameLogic->getObjectCount();
	const Real priv = privateMB();
	Real poolUsed, poolTotal;
	poolMB(poolUsed, poolTotal);
	s_peakObjects = max(s_peakObjects, objects);
	s_peakPrivateMB = max(s_peakPrivateMB, priv);
	s_peakPoolUsedMB = max(s_peakPoolUsedMB, poolUsed);

	char sections[1024];
	sectionAverages(s_window, sections, sizeof(sections));
	say("frame=%u frames=%d wall_s=%.1f logic_fps=%.1f logic_avg=%.2f logic_p99=%.2f logic_max=%.2f %s "
		"pathfind_max=%.2f paths=%d cells_avg=%.0f queue_avg=%.1f queue_max=%d queue_wait=%d queue_full=%d zones=%d "
		"client_frames=%d client_fps=%.1f client_avg=%.2f client_gap_max=%.1f objs=%u private_mb=%.0f pool_used_mb=%.0f pool_mb=%.0f "
		"handles=%d",
		frame, s_window.frames, wall, wall > 0 ? s_window.frames / wall : 0.0,
		ms(s_window.section[LOGIC]) / n, p99, ms(s_window.logicMax), sections,
		ms(s_window.pathfindMax), s_window.paths, (double)s_window.cells / n, (double)s_window.queueSum / n,
		s_window.queueMax, s_window.queueWaitFrames, s_window.queueFull, s_window.zones,
		s_window.clientFrames, wall > 0 ? s_window.clientFrames / wall : 0.0,
		s_window.clientFrames > 0 ? ms(s_window.section[CLIENT]) / s_window.clientFrames : 0.0,
		ms(s_window.clientGapMax), objects, priv, poolUsed, poolTotal, (Int)handleCount());
	reportWorst("worst", s_window);
	{
		std::vector<float> gaps(s_windowGapMs);
		std::sort(gaps.begin(), gaps.end());
		char what[64];
		snprintf(what, sizeof(what), "draw frame=%u", frame);
		reportDraw(what, s_window, wall, percentile(gaps, 0.5), percentile(gaps, 0.99));
	}

	s_window.clear();
	s_windowLogicMs.clear();
	s_windowGapMs.clear();
	s_windowFirstFrame = frame;
	s_windowStart = t;
}

double histPercentile(double q, const Int *hist = s_hist)
{
	Int total = 0;
	for (Int i = 0; i <= HIST_BUCKETS; ++i)
		total += hist[i];
	if (total == 0)
		return 0;
	const Int wanted = (Int)(q * total + 0.5);
	Int sum = 0;
	for (Int i = 0; i <= HIST_BUCKETS; ++i)
	{
		sum += hist[i];
		if (sum >= max(1, wanted))
			return (i + 1) * 0.1;
	}
	return HIST_BUCKETS * 0.1;
}

struct ModuleUse
{
	Int key;
	ModuleTime time;
};

bool byTime(const ModuleUse &a, const ModuleUse &b)
{
	return a.time.ticks > b.time.ticks;
}

struct PoolUse
{
	const char *name;
	double peakMB;
	double usedMB;
	double totalMB;
	Int initial;
	Int total;
};

bool byPeak(const PoolUse &a, const PoolUse &b)
{
	return a.peakMB > b.peakMB;
}

void reportSummary()
{
	const Int64 t = now();
	const double wall = ms(t - s_gameStart) / 1000.0;
	const Int n = max(1, s_game.frames);
	Int over16 = 0;
	Int over33 = 0;
	for (Int i = 0; i <= HIST_BUCKETS; ++i)
	{
		if (i >= 160)
			over16 += s_hist[i];
		if (i >= 330)
			over33 += s_hist[i];
	}
	s_peakPrivateMB = max(s_peakPrivateMB, privateMB());

	char sections[1024];
	sectionAverages(s_game, sections, sizeof(sections));
	say("summary map=%s players=%d frames=%d first=%u last=%u game_s=%.1f wall_s=%.1f logic_fps=%.1f",
		TheGlobalData->m_mapName.str(), ThePlayerList ? ThePlayerList->getPlayerCount() : 0, s_game.frames,
		s_firstFrame, s_lastFrame, s_game.frames / (double)LOGICFRAMES_PER_SECOND, wall, wall > 0 ? s_game.frames / wall : 0.0);
	say("summary logic_avg=%.2f logic_p50=%.1f logic_p99=%.1f logic_p999=%.1f logic_max=%.2f over16=%d over33=%d %s pathfind_max=%.2f",
		ms(s_game.section[LOGIC]) / n, histPercentile(0.5), histPercentile(0.99), histPercentile(0.999),
		ms(s_game.logicMax), over16, over33, sections, ms(s_game.pathfindMax));
	{
		// (P0-5, user 11-06) the logic less the players' update
		Int noPlOver16 = 0;
		Int noPlOver33 = 0;
		for (Int i = 0; i <= HIST_BUCKETS; ++i)
		{
			if (i >= 160)
				noPlOver16 += s_histNoPl[i];
			if (i >= 330)
				noPlOver33 += s_histNoPl[i];
		}
		say("summary nopl_avg=%.2f nopl_p50=%.1f nopl_p99=%.1f nopl_p999=%.1f nopl_max=%.2f nopl_over16=%d nopl_over33=%d nopl_frame=%u",
			s_noPlSumMs / n, histPercentile(0.5, s_histNoPl), histPercentile(0.99, s_histNoPl),
			histPercentile(0.999, s_histNoPl), s_noPlMaxMs, noPlOver16, noPlOver33, s_noPlMaxFrame);
	}
	reportWorst("summary worst", s_game);
	// (e12_ai) the sections' thread cycles (millions) and the counts, beside the times
	say("summary cycles logic=%.0f scripts=%.0f objects=%.0f pathfind=%.0f players=%.0f partition=%.0f crc=%.0f logic_max=%.2f",
		s_gameCycles[LOGIC] / 1.0e6, s_gameCycles[SCRIPTS] / 1.0e6, s_gameCycles[OBJECTS] / 1.0e6, s_gameCycles[PATHFIND] / 1.0e6,
		s_gameCycles[PLAYERS] / 1.0e6, s_gameCycles[PARTITION] / 1.0e6, s_gameCycles[CRC] / 1.0e6, s_gameCyclesLogicMax / 1.0e6);
	say("summary counts ai_commands=%lld path_queued=%lld ra3_cells=%lld ai_values=%lld ai_look=%lld ai_states=%lld ai_strategy=%lld",
		(long long)s_counts[CNT_AI_COMMANDS], (long long)s_counts[CNT_PATH_QUEUED], (long long)s_counts[CNT_RA3_CELLS],
		(long long)s_counts[CNT_AI_VALUES], (long long)s_counts[CNT_AI_LOOK], (long long)s_counts[CNT_AI_STATES],
		(long long)s_counts[CNT_AI_STRATEGY]);
	// (e14_s56) the path requests by where they come from
	say("summary requests move=%lld repath8084=%lld blocked=%lld create85=%lld enter_loop=%lld gate786940=%lld queue_dup=%lld",
		(long long)s_counts[CNT_REQ_MOVE], (long long)s_counts[CNT_REQ_REPATH], (long long)s_counts[CNT_REQ_BLOCKED],
		(long long)s_counts[CNT_REQ_CREATE85], (long long)s_counts[CNT_ENTER_LOOP], (long long)s_counts[CNT_REQ_GATE],
		(long long)s_counts[CNT_QUEUE_DUP]);
	// (e16_ai) the RA3 AI's orders kept back
	say("summary aiorders skip_same_frame=%lld skip_guard=%lld skip_backoff=%lld skip_immobile=%lld skip_reenter=%lld",
		(long long)s_counts[CNT_AI_SKIP_SAME_FRAME], (long long)s_counts[CNT_AI_SKIP_GUARD], (long long)s_counts[CNT_AI_SKIP_BACKOFF],
		(long long)s_counts[CNT_AI_SKIP_IMMOBILE], (long long)s_counts[CNT_AI_SKIP_REENTER]);
	// (c51) the goal snap: its whole time, its calls, the spirals walked to their end
	say("summary goalsnap ms=%.1f calls=%lld exhausted=%lld worst_frame_ms=%.2f", ms(s_game.sub[SUB_GOALSNAP]),
		(long long)s_counts[CNT_SNAP_CALLS], (long long)s_counts[CNT_SNAP_EXHAUSTED], ms(s_game.worstSub[SUB_GOALSNAP]));
	// (GZ2) the reach tests: 6AF3A0's and Generals' zones' quick path's whole time and calls
	say("summary reach chain_ms=%.1f chain_calls=%lld quick_ms=%.1f quick_calls=%lld", ms(s_game.sub[SUB_REACHCHAIN]),
		(long long)s_counts[CNT_CHAIN_CALLS], ms(s_game.sub[SUB_QUICKPATH]), (long long)s_counts[CNT_QUICK_CALLS]);
	// (c51) the zone builds, each kind: how many, the whole time, the longest (its frame)
	say("summary zonebuilds generals n=%d ms=%.1f max=%.2f@%u ra3rebuild n=%d ms=%.1f max=%.2f@%u ra3level1 n=%d ms=%.1f max=%.2f@%u "
		"ra3aux n=%d ms=%.1f max=%.2f@%u nonlogic=%lld",
		s_zbCount[ZB_GENERALS], ms(s_zbTicks[ZB_GENERALS]), ms(s_zbMax[ZB_GENERALS]), s_zbMaxFrame[ZB_GENERALS],
		s_zbCount[ZB_RA3_REBUILD], ms(s_zbTicks[ZB_RA3_REBUILD]), ms(s_zbMax[ZB_RA3_REBUILD]), s_zbMaxFrame[ZB_RA3_REBUILD],
		s_zbCount[ZB_RA3_LEVEL1], ms(s_zbTicks[ZB_RA3_LEVEL1]), ms(s_zbMax[ZB_RA3_LEVEL1]), s_zbMaxFrame[ZB_RA3_LEVEL1],
		s_zbCount[ZB_RA3_AUX], ms(s_zbTicks[ZB_RA3_AUX]), ms(s_zbMax[ZB_RA3_AUX]), s_zbMaxFrame[ZB_RA3_AUX],
		(long long)s_counts[CNT_ZONE_NONLOGIC]);
	// (E161 12-06, PT6-1) the level-1 table parts made for the interface's reach query (outside the logic's update)
	say("summary zoneui uibuild=%lld", (long long)s_counts[CNT_ZONE_UIBUILD]);
	// (dock package) the frames Generals' zones were made in (with CSE_RA3_ZONE_SAMEFRAME_ON=1 rules 4 serves the
	// requests in them too); the dock's counts
	say("summary zoneframes n=%d pathfind_ms=%.1f pathfind_avg=%.2f pathfind_max=%.2f@%u logic_max=%.2f@%u", s_zfCount, ms(s_zfPath),
		s_zfCount > 0 ? ms(s_zfPath) / s_zfCount : 0.0, ms(s_zfPathMax), s_zfPathMaxFrame, ms(s_zfLogicMax), s_zfLogicMaxFrame);
	say("summary dock place_fail=%lld line=%lld line_find=%lld skip_adjusted=%lld", (long long)s_counts[CNT_DOCK_PLACE_FAIL],
		(long long)s_counts[CNT_DOCK_LINE], (long long)s_counts[CNT_DOCK_LINE_FIND], (long long)s_counts[CNT_SKIP_ADJUSTED]);
	if (s_game.zones > 0)
	{
		const double z = s_game.zones;
		say("summary zones=%d zones_avg_ms=%.2f blocks=%.2f collapse=%.2f block_zones=%.2f hierarchy=%.2f flatten=%.2f",
			s_game.zones, (ms(s_zonePhases[0]) + ms(s_zonePhases[1]) + ms(s_zonePhases[2]) + ms(s_zonePhases[3]) + ms(s_zonePhases[4])) / z,
			ms(s_zonePhases[0]) / z, ms(s_zonePhases[1]) / z, ms(s_zonePhases[2]) / z, ms(s_zonePhases[3]) / z, ms(s_zonePhases[4]) / z);
	}
	say("summary paths=%d cells_avg=%.0f queue_avg=%.1f queue_max=%d queue_wait=%d queue_full=%d zones=%d",
		s_game.paths, (double)s_game.cells / n, (double)s_game.queueSum / n, s_game.queueMax,
		s_game.queueWaitFrames, s_game.queueFull, s_game.zones);
	say("summary client_frames=%d client_fps=%.1f client_avg=%.2f client_gap_max=%.1f peak_objects=%u peak_private_mb=%.0f peak_pool_used_mb=%.0f",
		s_game.clientFrames, wall > 0 ? s_game.clientFrames / wall : 0.0,
		s_game.clientFrames > 0 ? ms(s_game.section[CLIENT]) / s_game.clientFrames : 0.0,
		ms(s_game.clientGapMax), s_peakObjects, s_peakPrivateMB, s_peakPoolUsedMB);
	reportDraw("summary draw", s_game, wall, histPercentile(0.5, s_gapHist), histPercentile(0.99, s_gapHist));

	// the update modules that take the most time
	{
		std::vector<ModuleUse> modules;
		for (std::map<Int, ModuleTime>::const_iterator it = s_modules.begin(); it != s_modules.end(); ++it)
		{
			ModuleUse use;
			use.key = it->first;
			use.time = it->second;
			modules.push_back(use);
		}
		std::sort(modules.begin(), modules.end(), byTime);
		for (size_t i = 0; i < modules.size() && i < 15; ++i)
		{
			const ModuleTime &m = modules[i].time;
			say("module name=%s ms_per_frame=%.3f calls_per_frame=%.1f us_per_call=%.2f max_ms=%.2f",
				TheNameKeyGenerator ? TheNameKeyGenerator->keyToName((NameKeyType)modules[i].key).str() : "?",
				ms(m.ticks) / n, (double)m.calls / n, m.calls > 0 ? ms(m.ticks) * 1000.0 / m.calls : 0.0, ms(m.maxTicks));
		}
	}

	// the memory pools that use the most
	if (TheMemoryPoolFactory)
	{
		std::vector<PoolUse> pools;
		const Int count = TheMemoryPoolFactory->getMemoryPoolCount();
		for (Int i = 0; i < count; ++i)
		{
			MemoryPool *pool = TheMemoryPoolFactory->getNthMemoryPool(i);
			if (!pool)
				continue;
			const double size = pool->getAllocationSize() / (1024.0 * 1024.0);
			PoolUse use;
			use.name = pool->getPoolName();
			use.peakMB = size * pool->getPeakBlockCount();
			use.usedMB = size * pool->getUsedBlockCount();
			use.totalMB = size * pool->getTotalBlockCount();
			use.initial = pool->getInitialBlockCount();
			use.total = pool->getTotalBlockCount();
			pools.push_back(use);
		}
		std::sort(pools.begin(), pools.end(), byPeak);
		Int grown = 0;
		for (size_t i = 0; i < pools.size(); ++i)
			if (pools[i].total > pools[i].initial)
				++grown;
		say("summary pools=%d grown=%d", (Int)pools.size(), grown);
		for (size_t i = 0; i < pools.size() && i < 10; ++i)
		{
			say("pool name=%s peak_mb=%.2f used_mb=%.2f total_mb=%.2f blocks=%d initial=%d",
				pools[i].name ? pools[i].name : "?", pools[i].peakMB, pools[i].usedMB, pools[i].totalMB,
				pools[i].total, pools[i].initial);
		}
	}
	s_measuring = FALSE;
}

} // namespace

void PerfStats::init()
{
	LARGE_INTEGER freq;
	if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0)
		s_freq = freq.QuadPart;
	s_every = TheGlobalData ? TheGlobalData->m_perfReport : 0;
	g_enabled = s_every > 0;
	g_modules = g_enabled && getenv("CSE_PERF_MODULES") != nullptr;
	s_shell = g_enabled && getenv("CSE_PERF_SHELL") != nullptr;
	clearFrame();
}

Int64 PerfStats::now()
{
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return t.QuadPart;
}

void PerfStats::add(Section section, Int64 ticks)
{
	if (section == CLIENT)
	{
		if (s_measuring)
		{
			s_window.section[CLIENT] += ticks;
			s_game.section[CLIENT] += ticks;
		}
		return;
	}
	s_frame[section] += ticks;
}

Int64 PerfStats::cycles()
{
	ULONG64 c = 0;
	QueryThreadCycleTime(GetCurrentThread(), &c);
	return (Int64)c;
}

void PerfStats::addCycles(Section section, Int64 c)
{
	if (section == CLIENT)
		return;
	s_frameCycles[section] += c;
}

void PerfStats::count(Counter counter, Int n)
{
	if (!g_enabled || !s_measuring)
		return;
	s_counts[counter] += n;
}

void PerfStats::addSub(SubSection sub, Int64 ticks)
{
	s_frameSub[sub] += ticks;
}

void PerfStats::setDeviceStats(DeviceStatsFn fn)
{
	s_deviceStats = fn;
}

Bool PerfStats::deviceStats(DeviceStats &out)
{
	return s_deviceStats && s_deviceStats(out);
}

void PerfStats::processStats(Real &privateMB_, Int &handles, Int &gdiObjects, Int &userObjects)
{
	privateMB_ = privateMB();
	handles = (Int)handleCount();
	gdiObjects = (Int)GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
	userObjects = (Int)GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS);
}

void PerfStats::setGpuMarker(GpuMarker marker)
{
	s_gpuMarker = marker;
}

void PerfStats::addPart(Part part, Int64 ticks)
{
	if (!s_measuring || part < 0 || part >= PART_COUNT)
		return;
	s_window.partTicks[part] += ticks;
	s_game.partTicks[part] += ticks;
}

PerfStats::PartScope::PartScope(Part part) : m_part(part), m_start(0)
{
	if (!g_enabled)
		return;
	m_start = now();
	if (s_gpuMarker)
		s_gpuMarker(part, TRUE);
}

PerfStats::PartScope::~PartScope()
{
	if (m_start == 0)
		return;
	if (s_gpuMarker)
		s_gpuMarker(m_part, FALSE);
	addPart(m_part, now() - m_start);
}

void PerfStats::gpuFrame(const double *partMs, double frameMs, Int draws, double waitMs)
{
	if (!g_enabled || !s_measuring)
		return;
	Totals *totals[2] = { &s_window, &s_game };
	for (Totals *t : totals)
	{
		for (Int p = 0; p < PART_COUNT; ++p)
			if (partMs && partMs[p] >= 0)
			{
				t->gpuPartMs[p] += partMs[p];
				++t->gpuPartFrames[p];
			}
		if (frameMs >= 0)
		{
			t->gpuFrameMs += frameMs;
			t->gpuWaitMs += waitMs;
			++t->gpuFrames;
			t->draws += draws;
		}
	}
}

void PerfStats::moduleUpdate(Int moduleNameKey, Int64 ticks)
{
	if (!s_measuring)
		return;
	ModuleTime &m = s_modules[moduleNameKey];
	m.ticks += ticks;
	++m.calls;
	if (ticks > m.maxTicks)
		m.maxTicks = ticks;
	if (ticks > s_frameModuleTicks)
	{
		s_frameModuleTicks = ticks;
		s_frameModuleKey = moduleNameKey;
	}
}

void PerfStats::pathfindQueue(Int pathsFound, Int cellsExamined, Int stillQueued)
{
	if (!g_enabled)
		return;
	s_framePaths += pathsFound;
	s_frameCells += cellsExamined;
	s_frameQueue = stillQueued;
}

void PerfStats::pathfindRequest(Int64 ticks, Int cells, Int64 steps, const Int64 *partTicks)
{
	if (!g_enabled || ticks <= s_frameRequestTicks)
		return;
	s_frameRequestTicks = ticks;
	s_frameRequestCells = cells;
	s_frameRequestSteps = steps;
	memcpy(s_frameRequestParts, partTicks, sizeof(s_frameRequestParts));
}

void PerfStats::pathfindQueueFull()
{
	if (!g_enabled || !s_measuring)
		return;
	++s_window.queueFull;
	++s_game.queueFull;
}

void PerfStats::pathfindZones()
{
	if (!g_enabled || !s_measuring)
		return;
	++s_window.zones;
	++s_game.zones;
	++s_frameZones;
}

void PerfStats::zoneBuild(Int which, Int64 ticks)
{
	if (!g_enabled || !s_measuring || which < 0 || which >= ZB_COUNT)
		return;
	++s_zbCount[which];
	s_zbTicks[which] += ticks;
	if (ticks > s_zbMax[which])
	{
		s_zbMax[which] = ticks;
		s_zbMaxFrame[which] = s_lastFrame + 1;	// (the frame being run)
	}
}

void PerfStats::zonePhase(Int phase, Int64 ticks)
{
	if (!g_enabled || !s_measuring || phase < 0 || phase >= ZONE_PHASES)
		return;
	s_zonePhases[phase] += ticks;
}

void PerfStats::logicFrameDone()
{
	if (!g_enabled)
		return;
	const Bool inGame = inGameNow();
	if (!inGame)
	{
		if (s_measuring && !s_inShell)
			reportSummary();
		clearFrame();
		return;
	}
	if (s_inShell)
	{
		// (R11 perf) a game begins: the shell's measurement ends, the game's begins below
		s_inShell = FALSE;
		s_measuring = FALSE;
	}

	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!s_measuring)
	{
		// the frame in which the map loaded is not counted
		start(frame);
		clearFrame();
		return;
	}
	if (frame == s_lastFrame)
	{
		// no logic step (time frozen by a script)
		clearFrame();
		return;
	}
	s_lastFrame = frame;
	// (e12_ai) the sections' cycles
	for (Int s = 0; s < SECTION_COUNT; ++s)
		s_gameCycles[s] += s_frameCycles[s];
	if (s_frameCycles[LOGIC] > s_gameCyclesLogicMax)
		s_gameCyclesLogicMax = s_frameCycles[LOGIC];

	const Int64 logic = s_frame[LOGIC];
	addFrame(s_window, logic);
	addFrame(s_game, logic);
	if (s_frameZones > 0)
	{
		// (dock package) a frame Generals' zones were made in
		++s_zfCount;
		s_zfPath += s_frame[PATHFIND];
		if (s_frame[PATHFIND] > s_zfPathMax)
		{
			s_zfPathMax = s_frame[PATHFIND];
			s_zfPathMaxFrame = frame;
		}
		if (logic > s_zfLogicMax)
		{
			s_zfLogicMax = logic;
			s_zfLogicMaxFrame = frame;
		}
	}
	const double logicMs = ms(logic);
	s_windowLogicMs.push_back((float)logicMs);
	s_hist[min(HIST_BUCKETS, (Int)(logicMs * 10.0))]++;
	{
		// (P0-5, user 11-06) the logic less the players' update
		double noPlMs = ms(logic - s_frame[PLAYERS]);
		if (noPlMs < 0.0)
			noPlMs = 0.0;
		s_noPlSumMs += noPlMs;
		s_histNoPl[min(HIST_BUCKETS, (Int)(noPlMs * 10.0))]++;
		if (noPlMs > s_noPlMaxMs)
		{
			s_noPlMaxMs = noPlMs;
			s_noPlMaxFrame = frame;
		}
	}

	if (s_every > 0 && frame % s_every == 0)
		reportWindow(frame);
	clearFrame();
}

void PerfStats::clientFrameDone()
{
	if (!g_enabled)
		return;
	if (!s_measuring)
	{
		if (s_shell && !inGameNow())
			startShell();
		return;
	}
	const Int64 t = now();
	const Int64 gap = t - s_lastClientFrame;
	s_lastClientFrame = t;
	const double gapMs = ms(gap);
	s_windowGapMs.push_back((float)gapMs);
	s_gapHist[min(HIST_BUCKETS, (Int)(gapMs * 10.0))]++;
	++s_window.clientFrames;
	++s_game.clientFrames;
	s_window.clientGapMax = max(s_window.clientGapMax, gap);
	s_game.clientGapMax = max(s_game.clientGapMax, gap);
	if (s_inShell && s_every > 0 && s_window.clientFrames >= s_every)
		reportShell();
}

void PerfStats::shutdown()
{
	if (g_enabled && s_measuring && !s_inShell)
	{
		reportSummary();
		SteeringBaseline::report(); // P1-S1 baseline instrumentation
	}
}
