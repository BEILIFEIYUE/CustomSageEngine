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

// FILE: VictoryConditions.cpp //////////////////////////////////////////////////////
// Generals multiplayer victory condition specifications
// Author: Matthew D. Campbell, February 2002

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/GameEngine.h"
#include "Common/GameUtility.h"
#include "Common/KindOf.h"
#include "Common/PlayerList.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/Recorder.h"

#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/AI.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/ElimVictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkDefs.h"


//-------------------------------------------------------------------------------------------------
#define ISSET(x) (m_victoryConditions & VICTORY_##x)

//-------------------------------------------------------------------------------------------------
VictoryConditionsInterface *TheVictoryConditions = nullptr;

//-------------------------------------------------------------------------------------------------
inline static Bool areAllies(const Player *p1, const Player *p2)
{
	if (p1 != p2 &&
		p1->getRelationship(p2->getDefaultTeam()) == ALLIES &&
		p2->getRelationship(p1->getDefaultTeam()) == ALLIES)
		return true;

	return false;
}

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
VictoryConditionsInterface * createVictoryConditions()
{
	// only one created, so no MemoryPool usage
	return VictoryConditions::create();
}

//-------------------------------------------------------------------------------------------------
VictoryConditions::VictoryConditions()
{
	reset();
}

//-------------------------------------------------------------------------------------------------
void VictoryConditions::init()
{
	reset();
}

//-------------------------------------------------------------------------------------------------
void VictoryConditions::reset()
{
	for (Int i=0; i<MAX_PLAYER_COUNT; ++i)
	{
		m_players[i] = nullptr;
		m_isDefeated[i] = false;
		m_isVictorious[i] = false;
	}
	m_localSlotNum = -1;

	m_localPlayerDefeated = false;
	m_singleAllianceRemaining = false;
	m_isObserver = false;
	m_alliancesCounted = false;
	m_oneAllianceAtStart = false;
	m_endFrame = 0;

	m_victoryConditions = VICTORY_NOBUILDINGS | VICTORY_NOUNITS;
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::multipleAlliancesExist()
{
	Player* alive = nullptr;

	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player* player = m_players[i];

		if (player && !hasSinglePlayerBeenDefeated(player))
		{
			if (alive)
			{
				// check to verify they are on the same team
				if (!areAllies(alive, player))
				{
					return true;
				}
			}
			else
			{
				alive = player; // save this pointer to check against
			}
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC: whether the players are of more than one alliance, defeated or not (how the game began) */
//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::multipleAlliancesAtAll()
{
	const Player* first = nullptr;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		const Player* player = m_players[i];
		if (!player)
			continue;
		if (!first)
			first = player;
		else if (!areAllies(first, player))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void VictoryConditions::update()
{
	if (areScriptsDeciding())
		return;
	if (!TheRecorder->isMultiplayer() || (m_localSlotNum < 0 && !m_isObserver))
		return;

	// OpenCNC (2026-10-28, a game that needs an opponent): a game begun with one alliance only -- the local player alone, or all the
	// players on one team (Zero Hour's sandbox) -- has nobody to beat: no victory for being the last alliance left (it
	// came at once, the game over before it began); the players can still be defeated. (Zero Hour's own rule unchanged:
	// its sandbox goes on, its scripts do not end it.)
	if (!m_alliancesCounted)
	{
		m_alliancesCounted = true;
		m_oneAllianceAtStart = needsOpponent() && !multipleAlliancesAtAll();
		if (m_oneAllianceAtStart)
			DEBUG_LOG(("VictoryConditions: one alliance at the start: no victory by elimination"));
	}

	// Check for a single winning alliance
	if (!m_singleAllianceRemaining && !m_oneAllianceAtStart)
	{
		if (!multipleAlliancesExist())
		{
			m_singleAllianceRemaining = true; // don't check again
			m_endFrame = TheGameLogic->getFrame();

			Player* victoriousPlayer = findFirstUndefeatedPlayer();

			if (victoriousPlayer)
			{
				markAllianceVictorious(victoriousPlayer);
				announce(victoriousPlayer, TRUE);
			}
		}
	}

	// check for player eliminations
	for (Int i=0; i<MAX_PLAYER_COUNT; ++i)
	{
		Player *p = m_players[i];
		if (p && !m_isDefeated[i] && hasSinglePlayerBeenDefeated(p))
		{
			m_isDefeated[i] = true;
			if (TheGameLogic->getFrame() > 1)
			{
				ThePartitionManager->revealMapForPlayerPermanently( p->getPlayerIndex() );
				TheGameClient->updateFakeDrawables();

				if (showsDefeatMessage())
				{
					TheInGameUI->message("GUI:PlayerHasBeenDefeated", p->getPlayerDisplayName().str() );
					// People are boneheads. Also play a sound
					static AudioEventRTS leftGameSound("GUIMessageReceived");
					TheAudio->addAudioEvent(&leftGameSound);
				}
				announce(p, FALSE);
			}

			if (TheGameInfo)
			{
				const Int slotIndex = ThePlayerList->getSlotIndex(p->getPlayerIndex());
				GameSlot *slot = slotIndex >= 0 ? TheGameInfo->getSlot(slotIndex) : nullptr;

				if (slot && slot->isAI())
				{
					DEBUG_LOG(("Marking AI player %s as defeated", TheNameKeyGenerator->keyToName(p->getPlayerNameKey()).str()));
					slot->setLastFrameInGame(TheGameLogic->getFrame());
				}
			}

			// destroy any remaining units (infantry if its a short game, for example)
			p->killPlayer();
			PopulateInGameDiplomacyPopup();
		}
	}

	// Check if the local player has been eliminated
	if (!m_localPlayerDefeated && !m_isObserver)
	{
		Player *localPlayer = m_players[m_localSlotNum];
		if (hasSinglePlayerBeenDefeated(localPlayer))
		{
			if (!m_singleAllianceRemaining)
			{
				//MessageBoxOk(TheGameText->fetch("GUI:Defeat"), TheGameText->fetch("GUI:LocalDefeat"), nullptr);
			}
			m_localPlayerDefeated = true;	// don't check again
			TheRadar->forceOn(localPlayer->getPlayerIndex(), TRUE);
			SetInGameChatType( INGAME_CHAT_EVERYONE ); // can't chat to allies after death.  Only to other observers.
		}
	}
}

//-------------------------------------------------------------------------------------------------
Player* VictoryConditions::findFirstUndefeatedPlayer()
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player* player = m_players[i];
		if (player && !hasSinglePlayerBeenDefeated(player))
			return player;
	}

	return nullptr;
}

// TheSuperHackers @bugfix Stubbjax 11/02/2026 This marks the player and any allies as victorious, including
// defeated allies. This also ensures players retain their victorious status if their assets are destroyed
// after the victory conditions are met (e.g. when quitting the game prior to the victory screen).
//-------------------------------------------------------------------------------------------------
void VictoryConditions::markAllianceVictorious(Player* victoriousPlayer)
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		Player* player = m_players[i];
		if (player == victoriousPlayer || (player && areAllies(player, victoriousPlayer)))
			m_isVictorious[i] = true;
	}
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::hasAchievedVictory(Player *player)
{
	if (!player)
		return false;

	if (!m_singleAllianceRemaining)
		return false;

	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if (player == m_players[i])
		{
			if (m_isVictorious[i])
				return true;

			break;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::hasBeenDefeated(Player *player)
{
	if (!player)
		return false;

	if (!m_singleAllianceRemaining)
		return false;

	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if (player == m_players[i])
		{
			if (m_isDefeated[i])
				return true;

			break;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::hasSinglePlayerBeenDefeated(Player *player)
{
	if (!player)
		return false;

	KindOfMaskType mask;
	mask.set(KINDOF_MP_COUNT_FOR_VICTORY);

	if ( ISSET(NOUNITS) && ISSET(NOBUILDINGS) )
	{
		if ( !player->hasAnyObjects() )
		{
			return true;
		}
	}
	else if ( ISSET(NOUNITS) )
	{
		if ( !player->hasAnyUnits() )
		{
			return true;
		}
	}
	else if ( ISSET(NOBUILDINGS) )
	{
		if ( !player->hasAnyBuildings(mask) )
		{
			return true;
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
void VictoryConditions::cachePlayerPtrs()
{
	if (!TheRecorder->isMultiplayer())
		return;

	Int playerCount = 0;
	const PlayerTemplate *civTemplate = ThePlayerTemplateStore->findPlayerTemplate( NAMEKEY("FactionCivilian") );
	for (Int i=0; i<MAX_PLAYER_COUNT; ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		DEBUG_LOG(("Checking whether to cache player %d - [%ls], house [%ls]", i, player?player->getPlayerDisplayName().str():L"<NOBODY>", (player&&player->getPlayerTemplate())?player->getPlayerTemplate()->getDisplayName().str():L"<NONE>"));
		if (player && player != ThePlayerList->getNeutralPlayer() && player->getPlayerTemplate() && player->getPlayerTemplate() != civTemplate && !player->isPlayerObserver()
			&& TheGameLogic->getExtension()->countsForVictory(player))
		{
			DEBUG_LOG(("Caching player"));
			m_players[playerCount] = player;
			if (m_players[playerCount]->isLocalPlayer())
				m_localSlotNum = playerCount;
			++playerCount;
		}
	}
	while (playerCount < MAX_PLAYER_COUNT)
	{
		m_players[playerCount++] = nullptr;
	}

	if (m_localSlotNum < 0)
	{
		m_localPlayerDefeated = true;	// if we have no local player, don't check for defeat
		m_isObserver = true;
	}
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::isLocalAlliedVictory()
{
	if (m_isObserver)
		return false;

	return (hasAchievedVictory(m_players[m_localSlotNum]));
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::isLocalAlliedDefeat()
{
	if (m_isObserver)
		return m_singleAllianceRemaining;

	return (hasBeenDefeated(m_players[m_localSlotNum]));
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::isLocalDefeat()
{
	if (m_isObserver)
		return FALSE;

	return (m_localPlayerDefeated);
}



