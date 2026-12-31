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

// AIPlayer.cpp ///////////////////////////////////////////////////////////////////////////////////
// Neutral computerized-opponent base (CustomSageEngine: Generals' rules are in ZHAIPlayer.cpp;
// SAGE 2.0's engine AI is in RA3EngineAIPlayer.cpp).
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/AIPlayer.h"
#include "GameLogic/ScriptEngine.h"

//-------------------------------------------------------------------------------------------------
AIPlayer::AIPlayer( Player *p ) :
m_player(p),
m_difficulty(TheScriptEngine ? TheScriptEngine->getGlobalDifficulty() : DIFFICULTY_NORMAL)
{
}

//-------------------------------------------------------------------------------------------------
AIPlayer::~AIPlayer()
{
}

//-------------------------------------------------------------------------------------------------
enum GameDifficulty AIPlayer::getAIDifficulty() const
{
	return m_difficulty;
}

//-------------------------------------------------------------------------------------------------
void AIPlayer::crc( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
void AIPlayer::xfer( Xfer *xfer )
{
}

//-------------------------------------------------------------------------------------------------
void AIPlayer::loadPostProcess()
{
}
