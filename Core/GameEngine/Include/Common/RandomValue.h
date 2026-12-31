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

// RandomValue.h
// Random number generation system
// Author: Michael S. Booth, January 1998

#pragma once

extern void InitRandom();
extern void InitRandom( UnsignedInt seed );
extern UnsignedInt GetGameLogicRandomSeed();   ///< Get the seed (used for replays)
extern UnsignedInt GetGameLogicRandomSeedCRC();///< Get the seed (used for CRCs)
// CustomSageEngine (diagnosis, E113 2026-11-30, SD-8 / SD-1 of claude_docs/seed_1130.md): none of these is in the CRC or the save
extern UnsignedInt GetGameLogicRandomDrawCount();	///< the logic stream's draws since the last seeding (InitRandom)
extern Int GetGameLogicRandomStreamIndex( UnsignedInt seed, UnsignedInt most );	///< how many draws after a seeding with seed the logic stream is now (-1: not within most)
extern void LogGameLogicRandomFrame( UnsignedInt frame );	///< CSE_RANDOM_LOG=<last frame> CSE_RANDOM_LOG_WORDS=1: "[rndf] f<frame> n=<draws> w=<the six words>", once a frame
// CustomSageEngine (diagnosis, E131 2026-12-01): CSE_RANDOM_LOG_WORDS=1: "[rndload] n=<draws> w=<the six words>" when a new game's map
// is loaded (GameLogic::update after startNewGame), and "[rndf] f0" once more after it: the load's draws apart from the frames'
extern void LogGameLogicRandomLoaded();
// CustomSageEngine (rules 4, E131 2026-12-01, SD-3 of claude_docs/seed_1130.md 4.2 (5)): the original's inline draws (613160's start
// positions, 61B770's faction and colours: the word % n, E2): a draw always, even for n = 1; "int 0 <n - 1>" in the log
extern Int GetGameLogicRandomModulo( UnsignedInt n, const char *file, int line );

struct RandomValueClass
{
	virtual Int GetRandomValueInt( Int lo, Int hi, const char *file, Int line ) const = 0;
	virtual Real GetRandomValueReal( Real lo, Real hi, const char *file, Int line ) const = 0;
};
struct LogicRandomValueClass final : RandomValueClass
{
	virtual Int GetRandomValueInt( Int lo, Int hi, const char *file, Int line ) const override;
	virtual Real GetRandomValueReal( Real lo, Real hi, const char *file, Int line ) const override;
};
struct ClientRandomValueClass final : RandomValueClass
{
	virtual Int GetRandomValueInt( Int lo, Int hi, const char *file, Int line ) const override;
	virtual Real GetRandomValueReal( Real lo, Real hi, const char *file, Int line ) const override;
};

// use these macros to access the random value functions
#define RandomValueInt(randomValueClass, lo, hi) randomValueClass.GetRandomValueInt( lo, hi, __FILE__, __LINE__ )
#define RandomValueReal(randomValueClass, lo, hi) randomValueClass.GetRandomValueReal( lo, hi, __FILE__, __LINE__ )

//--------------------------------------------------------------------------------------------------------------
