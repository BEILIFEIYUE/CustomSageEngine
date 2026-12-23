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

// SkirmishAI.cpp /////////////////////////////////////////////////////////////////////////////////
// OpenCNC: which AI classes a computer player gets (SkirmishAI.h). The one place that knows the games.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3EngineAIPlayer.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/SkirmishAI.h"

//-------------------------------------------------------------------------------------------------
SkirmishAI::~SkirmishAI()
{
}

//-------------------------------------------------------------------------------------------------
// (844850) a skirmish player, or every one with AIData's ForceSkirmishAI: the skirmish class
AIPlayer *SkirmishAI::createEngineAI( Player *p, Bool skirmish )
{
	const Bool ra3 = TheGlobalData->m_ra3Only && Sage::isRedAlert3Family();
	if (skirmish)
	{
		if (ra3)
			return newInstance(RA3EngineSkirmishPlayer)( p );
		return newInstance(AISkirmishPlayer)( p );
	}
	if (ra3)
		return newInstance(RA3EngineAIPlayer)( p );
	return newInstance(AIPlayer)( p );
}

//-------------------------------------------------------------------------------------------------
// (844850, after the engine's class) Red Alert 3's, for a slot that says how it is to play or a campaign's side with an
// army definition (RA3AIPlayer::wantedFor)
SkirmishAI *SkirmishAI::create( Player *p )
{
	if (TheGlobalData->m_ra3Only && RA3AIPlayer::wantedFor(p))
		return newInstance(RA3AIPlayer)( p );
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
// OpenCNC (the AI timing package; IDA round 33 R33-12 (1), r33_results_B_p2.md 3-1, E2 4F81F0 + E3 t19m3: segment 5
// runs TheAI's update (7EF530 -> ThePlayerList::update 859E10, return 4F8914) before the second batch (6B4F90, return
// 4F8921), every frame of the game) the players' updates before the pathfinding queue's second batch, so that an AI player
// decides without the paths that batch hands out. With RA3Orders' list (GGC_RA3_AI_ORDERLIST_OLD unset) its orders still
// wait for the next frame's command segment. SAGE 2.0 only; GGC_RA3_AI_PHASE_OLD=1: after it, as before
Bool SkirmishAI::playersBeforePathfinding()
{
	const char *v = GGC_LOGIC_ENV("GGC_RA3_AI_PHASE_OLD");
	return Pathfinder::ra3Rules4Game() && !(v != nullptr && v[0] == '1');
}

//-------------------------------------------------------------------------------------------------
void SkirmishAI::clearPendingOrders()
{
	RA3Orders::clearAIPlayerOrders();
}
