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
#include "Common/SageGame.h"
#include "Common/Team.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/CC3EngineAIPlayer.h"
#include "GameLogic/RA3AIPlayer.h"
#include "GameLogic/RA3EngineAIPlayer.h"
#include "GameLogic/RA3EngineAIPlayerOld.h"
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
	if (ra3 && RA3EngineAIPlayerOld::wanted())
	{
		if (skirmish)
			return newInstance(RA3EngineSkirmishPlayerOld)( p );
		return newInstance(RA3EngineAIPlayerOld)( p );
	}
	if (CC3EngineAIPlayer::active())
	{
		if (skirmish)
			return newInstance(CC3EngineSkirmishPlayer)( p );
		return newInstance(CC3EngineAIPlayer)( p );
	}
	if (skirmish)
	{
		if (ra3)
			return newInstance(RA3EngineSkirmishPlayer)( p );
		return newInstance(AISkirmishPlayer)( p );
	}
	if (ra3)
		return newInstance(RA3EngineAIPlayer)( p );
	return newInstance(ZHAIPlayer)( p );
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
