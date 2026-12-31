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

// CC3EngineAIPlayer.h ////////////////////////////////////////////////////////////////////////////
// CustomSageEngine: Command & Conquer 3 1.9 and Kane's Wrath engine computer players (AIPlayer: ctor 0x57C0CB, vtable 0xA6D67C;
// AISkirmishPlayer: ctor 0x589422, vtable 0xA713EC), inheriting from RA3EngineAIPlayer / RA3EngineSkirmishPlayer.
//
//   newMap          0x589232  AIPlayer: initial build-list entries or incrementNumRebuilds; AISkirmishPlayer: 0x5B1D38 (retn)
//   isSkirmishAI    0x5C0622  TRUE for both
//   getAiEnemy      0x77A667  none for AIPlayer; AISkirmishPlayer: 0x58E947 -> 0x58E6DE every 5s (skips PlyrCreeps, checks
//                             hasAnyUnits 0x49E3D4 && hasAnyBuildFacility 0x49E5B3)
//   team building   0x59C022  selectTeamToBuild, 0x581981 canRecruit, 0x5949AB buildSpecificAITeam, 0x5890A5 checkQueuedTeams,
//                   0x5A3453 / 0x5A3801 doTeamBuilding
//
// CSE_CC3_ENGINE_AI_OLD=1: falls back to ZHAIPlayer / AISkirmishPlayer in SkirmishAI::createEngineAI.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/RA3EngineAIPlayer.h"

class CC3EngineAIPlayer : public RA3EngineAIPlayer
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3EngineAIPlayer, "CC3EngineAIPlayer" )

public:
	CC3EngineAIPlayer( Player *p );

	/// TRUE when Command & Conquer 3 / Kane's Wrath uses CC3EngineAIPlayer / CC3EngineSkirmishPlayer (CSE_CC3_ENGINE_AI_OLD != 1)
	static Bool active();
};

class CC3EngineSkirmishPlayer : public RA3EngineSkirmishPlayer
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3EngineSkirmishPlayer, "CC3EngineSkirmishPlayer" )

public:
	CC3EngineSkirmishPlayer( Player *p );
};
