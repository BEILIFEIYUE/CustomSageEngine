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

// CC3EngineAIPlayer.cpp //////////////////////////////////////////////////////////////////////////
// CustomSageEngine: see CC3EngineAIPlayer.h (Command & Conquer 3 1.9 IDA: 0x57C0CB, 0x589422, 0x589232, 0x58E6DE, 0x5890A5)
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "GameLogic/CC3EngineAIPlayer.h"

//-------------------------------------------------------------------------------------------------
Bool CC3EngineAIPlayer::active()
{
	const char *old = CSE_LOGIC_ENV("CSE_CC3_ENGINE_AI_OLD");
	return TheGlobalData != nullptr && TheGlobalData->m_ra3Only && Sage::tiberiumGame() && Sage::sage2PathsOn() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
CC3EngineAIPlayer::CC3EngineAIPlayer( Player *p ) : RA3EngineAIPlayer( p )
{
}

CC3EngineAIPlayer::~CC3EngineAIPlayer()
{
}

//-------------------------------------------------------------------------------------------------
CC3EngineSkirmishPlayer::CC3EngineSkirmishPlayer( Player *p ) : RA3EngineSkirmishPlayer( p )
{
}

CC3EngineSkirmishPlayer::~CC3EngineSkirmishPlayer()
{
}
