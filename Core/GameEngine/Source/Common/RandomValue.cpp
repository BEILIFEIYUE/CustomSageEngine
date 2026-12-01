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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// RandomValue.cpp
// Pseudo-random number generators
// Author: Michael S. Booth, January 1998

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RandomValue.h"
#include "Common/crc.h"
#include "Common/Debug.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"	// OpenCNC (E131 12-01, RI-1): Pathfinder::ra3Rules4Game
#include "Common/LogicSwitch.h"		// GGC_LOGIC_ENV

#undef DEBUG_RANDOM_AUDIO
#undef DEBUG_RANDOM_CLIENT
#undef DEBUG_RANDOM_LOGIC
#undef DETERMINISTIC

//#define DEBUG_RANDOM_AUDIO
//#define DEBUG_RANDOM_CLIENT
//#define DEBUG_RANDOM_LOGIC
//#define DETERMINISTIC       // to allow repetition for debugging

static const Real theMultFactor = 1.0f / static_cast<float>(UINT_MAX);

// Initial seed values.
static UnsignedInt theGameAudioSeed[6] =
{
	0xf22d0e56L, 0x883126e9L, 0xc624dd2fL, 0x702c49cL, 0x9e353f7dL, 0x6fdf3b64L
};

static UnsignedInt theGameClientSeed[6] =
{
	0xf22d0e56L, 0x883126e9L, 0xc624dd2fL, 0x702c49cL, 0x9e353f7dL, 0x6fdf3b64L
};

static UnsignedInt theGameLogicSeed[6] =
{
	0xf22d0e56L, 0x883126e9L, 0xc624dd2fL, 0x702c49cL, 0x9e353f7dL, 0x6fdf3b64L
};

static UnsignedInt theGameLogicBaseSeed = 0;

// OpenCNC (diagnosis, E113 2026-11-30, SD-8 of claude_docs/seed_1130.md): GGC_RANDOM_LOG=<last frame> with
// GGC_RANDOM_LOG_WORDS=1: each logic draw's "[rnd]" line (logRA3LogicRandom) also has its kind and range, its number since
// the last seeding (n=, from 0) and the six words of the logic stream before it (w=, hex, comma-separated); each seeding
// writes "[rndseed] <seed, unsigned> w=<the six words after it>" (whatever the frame), each logic frame up to the last one
// "[rndf] f<frame> n=<draws so far> w=<the six words>" (GameLogic::update). For claude_docs/seed_tools/cmp_draws.py and
// rng.py (the original's draws of a t44s trace against ours, draw by draw). Not in the CRC nor the save; changes nothing
static UnsignedInt theGameLogicDrawCount = 0;		// the logic stream's draws since the last seeding
static UnsignedInt theGameLogicFrameLogged = ~0u;	// the last frame "[rndf]" was written for

struct RandomLogSwitches
{
	UnsignedInt last;	// GGC_RANDOM_LOG: the last frame logged (0: no log)
	Bool words;			// GGC_RANDOM_LOG_WORDS=1 (with GGC_RANDOM_LOG)
};

static const RandomLogSwitches &randomLogSwitches()
{
	static const RandomLogSwitches s_switches = []()
	{
		RandomLogSwitches s;
		const char *last = getenv("GGC_RANDOM_LOG");
		const char *words = getenv("GGC_RANDOM_LOG_WORDS");
		s.last = last ? (UnsignedInt)atoi(last) : 0u;
		s.words = s.last != 0u && words != nullptr && words[0] == '1';
		return s;
	}();
	return s_switches;
}

static void formatRandomWords(char *buf, size_t size, const UnsignedInt *w)
{
	snprintf(buf, size, "%08X,%08X,%08X,%08X,%08X,%08X", w[0], w[1], w[2], w[3], w[4], w[5]);
}

// a seeding of the logic stream (InitRandom): the draws are counted from it
static void logRandomSeeding(UnsignedInt seed)
{
	theGameLogicDrawCount = 0;
	theGameLogicFrameLogged = ~0u;
	if (!randomLogSwitches().words)
		return;
	char w[80];
	formatRandomWords(w, sizeof(w), theGameLogicSeed);
	fprintf(stderr, "[rndseed] %u w=%s\n", seed, w);
}

UnsignedInt GetGameLogicRandomSeed()
{
	return theGameLogicBaseSeed;
}

UnsignedInt GetGameLogicRandomSeedCRC()
{
	CRC c;
	c.computeCRC(theGameLogicSeed, sizeof(theGameLogicSeed));
	return c.get();
}

static void seedRandom(UnsignedInt SEED, UnsignedInt (&seed)[6])
{
	UnsignedInt ax;

	ax = SEED;                      /* mov     eax,SEED                     */
	ax += 0xf22d0e56;               /* add     eax,0f22d0e56h               */
	seed[0] = ax;                   /* mov     seed,eax                     */
	ax += 0x883126e9 - 0xf22d0e56;  /* add     eax,0883126e9h-0f22d0e56h    */
	seed[1] = ax;                   /* mov     seed+4,eax                   */
	ax += 0xc624dd2f - 0x883126e9;  /* add     eax,0c624dd2fh-0883126e9h    */
	seed[2] = ax;                   /* mov     seed+8,eax                   */
	ax += 0x0702c49c - 0xc624dd2f;  /* add     eax,00702c49ch-0c624dd2fh    */
	seed[3] = ax;                   /* mov     seed+12,eax                  */
	ax += 0x9e353f7d - 0x0702c49c;  /* add     eax,09e353f7dh-00702c49ch    */
	seed[4] = ax;                   /* mov     seed+16,eax                  */
	ax += 0x6fdf3b64 - 0x9e353f7d;  /* add     eax,06fdf3b64h-09e353f7dh    */
	seed[5] = ax;                   /* mov     seed+20,eax                  */
}

void InitRandom()
{
#ifdef DETERMINISTIC
	// needs to be the same every time
	seedRandom(0, theGameAudioSeed);
	seedRandom(0, theGameClientSeed);
	seedRandom(0, theGameLogicSeed);
	theGameLogicBaseSeed = 0;
#else
	const time_t seconds = time( nullptr );

	seedRandom(seconds, theGameAudioSeed);
	seedRandom(seconds, theGameClientSeed);
	seedRandom(seconds, theGameLogicSeed);
	theGameLogicBaseSeed = seconds;
#endif
	logRandomSeeding(theGameLogicBaseSeed);	// (E113, SD-8) the draws are counted from here
}

void InitRandom( UnsignedInt seed )
{
#ifdef DETERMINISTIC
	seed = 0;
#endif

	seedRandom(seed, theGameAudioSeed);
	seedRandom(seed, theGameClientSeed);
	seedRandom(seed, theGameLogicSeed);
	theGameLogicBaseSeed = seed;
	logRandomSeeding(seed);	// (E113, SD-8) the draws are counted from here

#ifdef DEBUG_RANDOM_LOGIC
	DEBUG_LOG(("InitRandom %08lx", seed));
#endif
}

// Add with carry. SUM is replaced with A + B + C, C is replaced with 1 if there was a carry, 0 if there wasn't.
// A carry occurred if the sum is less than one of the inputs. This is addition, so carry can never be more than one.
#define ADC(SUM, A, B, C) SUM = (A) + (B) + (C); C = ((SUM < (A)) || (SUM < (B)))

static UnsignedInt randomValue(UnsignedInt (&seed)[6])
{
	UnsignedInt ax;
	UnsignedInt c = 0;

	ADC(ax, seed[5], seed[4], c);   /*  mov     ax,seed+20  */
	/*  add     ax,seed+16  */
	seed[4] = ax;                   /*  mov     seed+8,ax   */

	ADC(ax, ax, seed[3], c);        /*  adc     ax,seed+12  */
	seed[3] = ax;                   /*  mov     seed+12,ax  */

	ADC(ax, ax, seed[2], c);        /*  adc     ax,seed+8   */
	seed[2] = ax;                   /*  mov     seed+8,ax   */

	ADC(ax, ax, seed[1], c);        /*  adc     ax,seed+4   */
	seed[1] = ax;                   /*  mov     seed+4,ax   */

	ADC(ax, ax, seed[0], c);        /*  adc     ax,seed+0   */
	seed[0] = ax;                   /*  mov     seed+0,ax   */

	/* Increment seed array, bubbling up the carries. */
	if (!++seed[5])
	{
		if (!++seed[4])
		{
			if (!++seed[3])
			{
				if (!++seed[2])
				{
					if (!++seed[1])
					{
						++seed[0];
						++ax;
					}
				}
			}
		}
	}

	return ax;
}

//
// It is necessary to separate the GameClient and GameLogic usage of random
// values to ensure that the GameLogic remains deterministic, regardless
// of the effects displayed on the GameClient.
//

//
// Integer random value
//
Int GetGameAudioRandomValue( int lo, int hi, const char *file, int line )
{
	if (lo >= hi)
		return hi;

	const UnsignedInt delta = hi - lo + 1;
	const Int rval = ((Int)(randomValue(theGameAudioSeed) % delta)) + lo;

#ifdef DEBUG_RANDOM_AUDIO
	DEBUG_LOG(( "%d: GetGameAudioRandomValue = %d (%d - %d), %s line %d",
		TheGameLogic->getFrame(), rval, lo, hi, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//
// Real valued random value
//
Real GetGameAudioRandomValueReal( Real lo, Real hi, const char *file, int line )
{
	if (lo >= hi)
		return hi;

	const Real delta = hi - lo;
	const Real rval = ((Real)(randomValue(theGameAudioSeed)) * theMultFactor) * delta + lo;

#ifdef DEBUG_RANDOM_AUDIO
	DEBUG_LOG(( "%d: GetGameAudioRandomValueReal = %f, %s line %d",
		TheGameLogic->getFrame(), rval, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//
// Integer random value
//
Int GetGameClientRandomValue( int lo, int hi, const char *file, int line )
{
	if (lo >= hi)
		return hi;

	const UnsignedInt delta = hi - lo + 1;
	const Int rval = ((Int)(randomValue(theGameClientSeed) % delta)) + lo;

#ifdef DEBUG_RANDOM_CLIENT
	DEBUG_LOG(( "%d: GetGameClientRandomValue = %d (%d - %d), %s line %d",
		TheGameLogic ? TheGameLogic->getFrame() : -1, rval, lo, hi, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//
// Real valued random value
//
Real GetGameClientRandomValueReal( Real lo, Real hi, const char *file, int line )
{
	if (lo >= hi)
		return hi;

	const Real delta = hi - lo;
	const Real rval = ((Real)(randomValue(theGameClientSeed)) * theMultFactor) * delta + lo;

#ifdef DEBUG_RANDOM_CLIENT
	DEBUG_LOG(( "%d: GetGameClientRandomValueReal = %f, %s line %d",
		TheGameLogic->getFrame(), rval, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

// OpenCNC (diagnosis, 2026-11-04): GGC_RANDOM_LOG=<last frame>: each logic random number to stderr up to that frame
// ("[rnd] f<frame> <file>:<line>"), to see where two runs' sequences part. Changes nothing
// (E113, SD-8) with GGC_RANDOM_LOG_WORDS=1 (randomLogSwitches above): "[rnd] f<frame> <file>:<line> int|real <lo> <hi>
// n=<the draw's number since the seeding> w=<the six words before it>"; before: those words (nullptr: the line as before)
static void logRA3LogicRandom(const char *file, int line, const UnsignedInt *before, UnsignedInt n, const char *range)
{
	const UnsignedInt s_last = randomLogSwitches().last;
	if (s_last == 0u)
		return;
	const UnsignedInt frame = TheGameLogic != nullptr ? TheGameLogic->getFrame() : 0u;
	if (frame > s_last)
		return;
	const char *base = file != nullptr ? file : "?";
	for (const char *p = base; *p; ++p)
		if (*p == '/' || *p == '\\')
			base = p + 1;
	if (before != nullptr)
	{
		char w[80];
		formatRandomWords(w, sizeof(w), before);
		fprintf(stderr, "[rnd] f%u %s:%d %s n=%u w=%s\n", frame, base, line, range, n, w);
		return;
	}
	fprintf(stderr, "[rnd] f%u %s:%d\n", frame, base, line);
}

// OpenCNC (diagnosis, E113 2026-11-30, SD-8 / SD-1 of claude_docs/seed_1130.md: the scenario tool's "expect randomstream",
// GameLogic::update's "[rndf]"): nothing of these is in the CRC or the save
UnsignedInt GetGameLogicRandomDrawCount()
{
	return theGameLogicDrawCount;
}

Int GetGameLogicRandomStreamIndex( UnsignedInt seed, UnsignedInt most )
{
	UnsignedInt w[6];
	seedRandom(seed, w);
	for (UnsignedInt k = 0; k <= most; ++k)
	{
		if (memcmp(w, theGameLogicSeed, sizeof(w)) == 0)
			return (Int)k;
		randomValue(w);
	}
	return -1;
}

void LogGameLogicRandomFrame( UnsignedInt frame )
{
	const RandomLogSwitches &s = randomLogSwitches();
	if (!s.words || frame > s.last || frame == theGameLogicFrameLogged)
		return;
	theGameLogicFrameLogged = frame;
	char w[80];
	formatRandomWords(w, sizeof(w), theGameLogicSeed);
	fprintf(stderr, "[rndf] f%u n=%u w=%s\n", frame, theGameLogicDrawCount, w);
}

// OpenCNC (diagnosis, E131 2026-12-01): "[rndload]" (RandomValue.h); "[rndf] f0" is written again after it
void LogGameLogicRandomLoaded()
{
	const RandomLogSwitches &s = randomLogSwitches();
	if (!s.words)
		return;
	theGameLogicFrameLogged = ~0u;
	char w[80];
	formatRandomWords(w, sizeof(w), theGameLogicSeed);
	fprintf(stderr, "[rndload] n=%u w=%s\n", theGameLogicDrawCount, w);
}

// OpenCNC (rules 4, E131 2026-12-01, SD-3 / R44A-2; seed_1130.md 4.2 (5), E2): 613160 / 61B770 call 6008D0 inline and take the
// word % n: a draw even for n = 1 (not through 600A80's lo >= hi test, RI-1). n 0 taken as 1
Int GetGameLogicRandomModulo( UnsignedInt n, const char *file, int line )
{
	if (n == 0)
		n = 1;
	UnsignedInt ra3Before[6];
	const Bool ra3Words = randomLogSwitches().words;
	if (ra3Words)
		memcpy(ra3Before, theGameLogicSeed, sizeof(ra3Before));
	const UnsignedInt ra3Draw = theGameLogicDrawCount++;
	const Int rval = (Int)(randomValue(theGameLogicSeed) % n);
	char ra3Range[64];
	ra3Range[0] = 0;
	if (ra3Words)
		snprintf(ra3Range, sizeof(ra3Range), "int 0 %u", n - 1);
	logRA3LogicRandom(file, line, ra3Words ? ra3Before : nullptr, ra3Draw, ra3Range);
	return rval;
}

// OpenCNC (rules 4, E131 2026-12-01, RI-1 of claude_docs/randint_audit_1130.md 6.2; the user's 11-30 decision): Red Alert 3's
// Rand_rangeInt (600A80, E2: cmp lo, hi; jl draw; else return lo) draws nothing when lo >= hi and gives lo (t44s E3: 7F042F,
// 6AD561, 774284 with lo = hi, no draw). Only asked when lo >= hi (the common case pays one compare). The real version is
// the original's already (600B10: hi - lo <= 0 draws nothing, gives hi). GGC_RA3_RANDINT_EQ_OLD=1: as before (a draw even
// for (n, n))
static Bool ra3RandIntEqNoDraw()
{
	if (!Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_RANDINT_EQ_OLD");
	return !(old != nullptr && old[0] == '1');
}

//
// Integer random value
//
Int GetGameLogicRandomValue( int lo, int hi, const char *file, int line )
{
#if RETAIL_COMPATIBLE_CRC
	// (E131 12-01, RI-1) rules 4: the original's 600A80 (above)
	if (lo >= hi && ra3RandIntEqNoDraw())
		return lo;
	const UnsignedInt delta = hi - lo + 1;
	if (delta == 0)
		return hi;
#else
	if (lo >= hi)
		return hi;

	const UnsignedInt delta = hi - lo + 1;
#endif

	// (E113, SD-8) the draw's number since the seeding and the words before it, for the log
	UnsignedInt ra3Before[6];
	const Bool ra3Words = randomLogSwitches().words;
	if (ra3Words)
		memcpy(ra3Before, theGameLogicSeed, sizeof(ra3Before));
	const UnsignedInt ra3Draw = theGameLogicDrawCount++;
	const Int rval = ((Int)(randomValue(theGameLogicSeed) % delta)) + lo;
	char ra3Range[64];
	ra3Range[0] = 0;
	if (ra3Words)
		snprintf(ra3Range, sizeof(ra3Range), "int %d %d", lo, hi);
	logRA3LogicRandom(file, line, ra3Words ? ra3Before : nullptr, ra3Draw, ra3Range);

#ifdef DEBUG_RANDOM_LOGIC
	DEBUG_LOG(( "%d: GetGameLogicRandomValue = %d (%d - %d), %s line %d",
		TheGameLogic->getFrame(), rval, lo, hi, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//
// Real valued random value
//
Real GetGameLogicRandomValueReal( Real lo, Real hi, const char *file, int line )
{
#if RETAIL_COMPATIBLE_CRC
	const Real delta = hi - lo;
	if (delta <= 0.0f)
		return hi;
#else
	if (lo >= hi)
		return hi;

	const Real delta = hi - lo;
#endif

	// (E113, SD-8) the draw's number since the seeding and the words before it, for the log
	UnsignedInt ra3Before[6];
	const Bool ra3Words = randomLogSwitches().words;
	if (ra3Words)
		memcpy(ra3Before, theGameLogicSeed, sizeof(ra3Before));
	const UnsignedInt ra3Draw = theGameLogicDrawCount++;
	const Real rval = ((Real)(randomValue(theGameLogicSeed)) * theMultFactor) * delta + lo;
	char ra3Range[64];
	ra3Range[0] = 0;
	if (ra3Words)
		snprintf(ra3Range, sizeof(ra3Range), "real %.9g %.9g", (double)lo, (double)hi);
	logRA3LogicRandom(file, line, ra3Words ? ra3Before : nullptr, ra3Draw, ra3Range);

#ifdef DEBUG_RANDOM_LOGIC
	DEBUG_LOG(( "%d: GetGameLogicRandomValueReal = %f, %s line %d",
		TheGameLogic->getFrame(), rval, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//
// TheSuperHackers @info This function does not change the seed values with retail compatibility disabled.
// Consecutive calls always return the same value for the same combination of min / max values, assuming the seed values haven't changed in between.
// The intended use case for this function are randomized values that are desirable to be synchronized across clients,
// but should not result in a mismatch if they aren't synchronized; e.g. for scripted audio events.
//
Int GetGameLogicRandomValueUnchanged( int lo, int hi, const char *file, int line )
{
#if RETAIL_COMPATIBLE_CRC
	return GetGameLogicRandomValue(lo, hi, file, line);
#endif

	if (lo >= hi)
		return hi;

	UnsignedInt seed[ARRAY_SIZE(theGameLogicSeed)];
	memcpy(&seed[0], &theGameLogicSeed[0], sizeof(seed));

	const UnsignedInt delta = hi - lo + 1;
	const Int rval = ((Int)(randomValue(seed) % delta)) + lo;

#ifdef DEBUG_RANDOM_LOGIC
	DEBUG_LOG(( "%d: GetGameLogicRandomValueUnchanged = %d (%d - %d), %s line %d",
		TheGameLogic->getFrame(), rval, lo, hi, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//
// TheSuperHackers @info This function does not change the seed values with retail compatibility disabled.
// Consecutive calls always return the same value for the same combination of min / max values, assuming the seed values haven't changed in between.
// The intended use case for this function are randomized values that are desirable to be synchronized across clients,
// but should not result in a mismatch if they aren't synchronized; e.g. for scripted audio events.
//
Real GetGameLogicRandomValueRealUnchanged( Real lo, Real hi, const char *file, int line )
{
#if RETAIL_COMPATIBLE_CRC
	return GetGameLogicRandomValueReal(lo, hi, file, line);
#endif

	if (lo >= hi)
		return hi;

	UnsignedInt seed[ARRAY_SIZE(theGameLogicSeed)];
	memcpy(&seed[0], &theGameLogicSeed[0], sizeof(seed));

	const Real delta = hi - lo;
	const Real rval = ((Real)(randomValue(seed)) * theMultFactor) * delta + lo;

#ifdef DEBUG_RANDOM_LOGIC
	DEBUG_LOG(( "%d: GetGameLogicRandomValueRealUnchanged = %f, %s line %d",
		TheGameLogic->getFrame(), rval, file, line ));
#endif

	DEBUG_ASSERTCRASH(rval >= lo && rval <= hi, ("Bad random val"));
	return rval;
}

//--------------------------------------------------------------------------------------------------------------
// GameClientRandomVariable
//

const char *const GameClientRandomVariable::DistributionTypeNames[] =
{
	"CONSTANT", "UNIFORM", "GAUSSIAN", "TRIANGULAR", "LOW_BIAS", "HIGH_BIAS", nullptr
};
static_assert(ARRAY_SIZE(GameClientRandomVariable::DistributionTypeNames) == GameClientRandomVariable::DISTRIBUTION_COUNT + 1, "Incorrect array size");

/**
	define the range of random values, and the distribution of values
*/
void GameClientRandomVariable::setRange( Real low, Real high, DistributionType type )
{
	DEBUG_ASSERTCRASH(!(m_type == CONSTANT && m_low != m_high), ("CONSTANT GameClientRandomVariables should have low == high"));
	m_low = low;
	m_high = high;
	m_type = type;
}

/**
 * Return a value from the random distribution
 */
Real GameClientRandomVariable::getValue() const
{
	switch( m_type )
	{
		case CONSTANT:
			DEBUG_ASSERTLOG(m_low == m_high, ("m_low != m_high for a CONSTANT GameClientRandomVariable"));
			if (m_low == m_high) {
				return m_low;
			}
			FALLTHROUGH;

		case UNIFORM:
			return GameClientRandomValueReal( m_low, m_high );

		default:
			/// @todo fill in support for nonuniform GameClientRandomVariables.
			DEBUG_CRASH(("unsupported DistributionType in GameClientRandomVariable::getValue"));
			return 0.0f;
	}
}

//--------------------------------------------------------------------------------------------------------------
// GameLogicRandomVariable
//

const char *const GameLogicRandomVariable::DistributionTypeNames[] =
{
	"CONSTANT", "UNIFORM", "GAUSSIAN", "TRIANGULAR", "LOW_BIAS", "HIGH_BIAS", nullptr
};
static_assert(ARRAY_SIZE(GameLogicRandomVariable::DistributionTypeNames) == GameLogicRandomVariable::DISTRIBUTION_COUNT + 1, "Incorrect array size");

/**
	define the range of random values, and the distribution of values
*/
void GameLogicRandomVariable::setRange( Real low, Real high, DistributionType type )
{
	DEBUG_ASSERTCRASH(!(m_type == CONSTANT && m_low != m_high), ("CONSTANT GameLogicRandomVariables should have low == high"));
	m_low = low;
	m_high = high;
	m_type = type;
}

/**
 * Return a value from the random distribution
 */
Real GameLogicRandomVariable::getValue() const
{
	switch( m_type )
	{
		case CONSTANT:
			DEBUG_ASSERTLOG(m_low == m_high, ("m_low != m_high for a CONSTANT GameLogicRandomVariable"));
			if (m_low == m_high) {
				return m_low;
			}
			FALLTHROUGH;

		case UNIFORM:
			return GameLogicRandomValueReal( m_low, m_high );

		default:
			/// @todo fill in support for nonuniform GameLogicRandomVariables.
			DEBUG_CRASH(("unsupported DistributionType in GameLogicRandomVariable::getValue"));
			return 0.0f;
	}
}


Int LogicRandomValueClass::GetRandomValueInt( Int lo, Int hi, const char *file, Int line ) const
{
	return GetGameLogicRandomValue(lo, hi, file, line);
}

Real LogicRandomValueClass::GetRandomValueReal( Real lo, Real hi, const char *file, Int line ) const
{
	return GetGameLogicRandomValueReal(lo, hi, file, line);
}

Int ClientRandomValueClass::GetRandomValueInt( Int lo, Int hi, const char *file, Int line ) const
{
	return GetGameClientRandomValue(lo, hi, file, line);
}

Real ClientRandomValueClass::GetRandomValueReal( Real lo, Real hi, const char *file, Int line ) const
{
	return GetGameClientRandomValueReal(lo, hi, file, line);
}
