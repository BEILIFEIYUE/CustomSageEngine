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
#include "Common/LogicSwitch.h"	// OpenCNC (base package 2a M-32) GGC_LOGIC_ENV
#include "Common/RA3GlobalSettings1C.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AI.h"
#include "Common/SageSettings/SageUnitAISettings.h"	// OpenCNC (base package 2a M-32) the victory filters
#include "GameLogic/AIPathfind.h"	// OpenCNC (base package 2a M-32) Pathfinder::ra3Rules4Game
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/RA3Scripts.h"
#include "Common/RA3Tutorial.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkDefs.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"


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
class VictoryConditions : public VictoryConditionsInterface
{
public:
	VictoryConditions();

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override;

	virtual Bool hasAchievedVictory(Player *player) override;					///< has a specific player and his allies won?
	virtual Bool hasBeenDefeated(Player *player) override;							///< has a specific player and his allies lost?
	virtual Bool hasSinglePlayerBeenDefeated(Player *player) override;	///< has a specific player lost?

	virtual void cachePlayerPtrs() override;											///< players have been created - cache the ones of interest

	virtual Bool isLocalAlliedVictory() override;								///< convenience function
	virtual Bool isLocalAlliedDefeat() override;									///< convenience function
	virtual Bool isLocalDefeat() override;												///< convenience function
	virtual Bool amIObserver() override { return m_isObserver;} 	///< Am I an observer?( need this for scripts )
	virtual UnsignedInt getEndFrame() override { return m_endFrame; }	///< on which frame was the game effectively over?
private:
	Player* findFirstUndefeatedPlayer(); ///< Find the first player that has not been defeated.
	void markAllianceVictorious(Player* victoriousPlayer); ///< Mark the victorious player and his allies as victorious.
	Bool multipleAlliancesExist(); ///< Are there multiple alliances still alive?
	Bool multipleAlliancesAtAll(); ///< (OpenCNC) are there multiple alliances, alive or not?

	Player*				m_players[MAX_PLAYER_COUNT];
	Int						m_localSlotNum;
	UnsignedInt		m_endFrame;
	Bool					m_isDefeated[MAX_PLAYER_COUNT];
	Bool					m_isVictorious[MAX_PLAYER_COUNT];
	Bool					m_localPlayerDefeated;												///< prevents condition from being signaled each frame
	Bool					m_singleAllianceRemaining;										///< prevents condition from being signaled each frame
	Bool					m_isObserver;
	Bool					m_alliancesCounted;										///< (OpenCNC) m_oneAllianceAtStart is known
	Bool					m_oneAllianceAtStart;									///< (OpenCNC) one side only (Red Alert 3 mode): nobody to beat
};

//-------------------------------------------------------------------------------------------------
VictoryConditionsInterface * createVictoryConditions()
{
	// only one created, so no MemoryPool usage
	return NEW VictoryConditions;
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

static void ra3Announce( Player *player, Bool won );	// OpenCNC (Red Alert 3, R6.9 (1)): below

//-------------------------------------------------------------------------------------------------
void VictoryConditions::update()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only && (RA3Scripts::hasRA3Scripts() || RA3Tutorial::isActive()))
		return;
	if (!TheRecorder->isMultiplayer() || (m_localSlotNum < 0 && !m_isObserver))
		return;

	// OpenCNC (2026-10-28, Red Alert 3 mode): a game begun with one alliance only -- the local player alone, or all the
	// players on one team (Zero Hour's sandbox) -- has nobody to beat: no victory for being the last alliance left (it
	// came at once, the game over before it began); the players can still be defeated. (Zero Hour's own rule unchanged:
	// its sandbox goes on, its scripts do not end it.)
	if (!m_alliancesCounted)
	{
		m_alliancesCounted = true;
		m_oneAllianceAtStart = TheGlobalData->m_ra3Only && !multipleAlliancesAtAll();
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
				ra3Announce(victoriousPlayer, TRUE);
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

				// (OpenCNC, R7.8: Red Alert 3 has no such message, only its announcement)
				if (!TheGlobalData->m_ra3Only)
				{
					TheInGameUI->message("GUI:PlayerHasBeenDefeated", p->getPlayerDisplayName().str() );
					// People are boneheads. Also play a sound
					static AudioEventRTS leftGameSound("GUIMessageReceived");
					TheAudio->addAudioEvent(&leftGameSound);
				}
				ra3Announce(p, FALSE);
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
/** OpenCNC (Red Alert 3, R6.9 (1)): an object of the player's that keeps him in the game (MP_COUNT_FOR_VICTORY: his
	* structures but the ones IGNORE_FOR_VICTORY, his MCVs and Japanese nanocores; Common/SageObjectImport.cpp) */
//-------------------------------------------------------------------------------------------------
static void ra3KeepsInGame( Object *obj, void *userData )
{
	if (obj && !obj->isEffectivelyDead() && !obj->isDestroyed() && obj->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
		*(Bool *)userData = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, rules 4, base package 2a M-32; IDA round 34 R34-27 + Phase 5, E1+E2: 0x570FF0 mode 3):
	* Legacy fallback when GGC_RA3_VICTORY_KEEPALIVE_OLD=1 (scans every player object with player=nullptr). */
//-------------------------------------------------------------------------------------------------
static void ra3KeepsInGameByFilters( Object *obj, void *userData )
{
	const SageUnitAISettings &settings = SageUnitAISettings::get();
	if (obj && !obj->isEffectivelyDead() && !obj->isDestroyed() &&
	    (settings.m_victoryStructureFilter.matches(obj, nullptr) || settings.m_victoryUnitFilter.matches(obj, nullptr)))
		*(Bool *)userData = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, base package 2a M-32) the victory filters decide (UnitAISettings');
	* GGC_RA3_VICTORY_FILTER_OLD=1: not (MP_COUNT_FOR_VICTORY, as before). To go with GGC_RA3_EQUIV_OLD's new way (a naval MCV
	* is an MCV by EquivalentTo) */
//-------------------------------------------------------------------------------------------------
static Bool ra3VictoryFiltersOn()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_VICTORY_FILTER_OLD") && GGC_LOGIC_ENV("GGC_RA3_VICTORY_FILTER_OLD")[0] == '1';
	if (old || !Pathfinder::ra3Rules4Game() || !TheAI)
		return FALSE;
	const SageUnitAISettings &settings = SageUnitAISettings::get();
	return settings.m_victoryUnitFilter.isSet() && settings.m_victoryStructureFilter.isSet();
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, Phase 5; IDA E1+E2: 0x570FF0 mode 3 -> 0x838E60 / 0x83B890 / 0x852550 / 0x6FC510 / 0x845090 + R41A-10):
	* GGC_RA3_VICTORY_KEEPALIVE_OLD=1 reverts to ra3KeepsInGameByFilters above. */
//-------------------------------------------------------------------------------------------------
static Bool ra3VictoryKeepAliveOn()
{
	const Bool old = GGC_LOGIC_ENV("GGC_RA3_VICTORY_KEEPALIVE_OLD") && GGC_LOGIC_ENV("GGC_RA3_VICTORY_KEEPALIVE_OLD")[0] == '1';
	return !old && ra3VictoryFiltersOn();
}

static Bool ra3ObjHasKindBit( const Object *obj, Int bit )
{
	if (!obj || bit < 0)
		return FALSE;
	const ThingTemplate *tt = obj->getTemplate();
	return (tt && RA3GameObjectTemplate::of(tt).hasKindOf() && RA3GameObjectTemplate::of(tt).hasKindOfBit(bit)) ? TRUE : FALSE;
}

struct RA3KeepAliveScanCtx
{
	Player *player = nullptr;
	const SageUnitAISettings *settings = nullptr;
	Bool keeps = FALSE;
	Bool unitPass = FALSE;
};

static void ra3ScanStructureTableEntry( Object *obj, void *userData )
{
	RA3KeepAliveScanCtx *ctx = static_cast<RA3KeepAliveScanCtx *>(userData);
	if (!ctx || ctx->keeps || !obj || obj->isEffectivelyDead() || obj->isDestroyed())
		return;
	// 0x852550 (Player+0x1260 structure table admission) + 0x6FC510 Byte_gate3(flags={0,0,0}):
	// admits STRUCTURE excluding MINE (56), TIBERIUM (226), WALL_SEGMENT (179), WALL_HUB (153).
	// Under-construction and selling structures ARE in +0x1260 and pass 0x6FC510(flags={0,0,0}).
	if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_MINE))
		return;
	static const Int s_tiberiumBit = RA3GameObjectTemplate::kindOfBit("TIBERIUM");
	static const Int s_wallSegBit = RA3GameObjectTemplate::kindOfBit("WALL_SEGMENT");
	static const Int s_wallHubBit = RA3GameObjectTemplate::kindOfBit("WALL_HUB");
	if (ra3ObjHasKindBit(obj, s_tiberiumBit) || ra3ObjHasKindBit(obj, s_wallSegBit) || ra3ObjHasKindBit(obj, s_wallHubBit))
		return;
	if (ctx->settings->m_victoryStructureFilter.matchesForPlayer(obj, ctx->player))
		ctx->keeps = TRUE;
}

static Bool ra3UnitMatchesKeepAlive( Object *obj, Player *player, const SageUnitAISettings *settings )
{
	if (!obj || !settings || obj->isEffectivelyDead() || obj->isDestroyed())
		return FALSE;
	// 0x845090 Tree_accept13: RegisteredObjectSet 13 (SET_UNITS), rejects PROJECTILE (5) and IGNORE_FOR_VICTORY (61).
	// Per R41A-10, retail model conditions 167/168 are DozerAIUpdate-only and permanently 0 in RA3 1.12.
	if (obj->isKindOf(KINDOF_PROJECTILE))
		return FALSE;
	static const Int s_ignoreVictoryBit = RA3GameObjectTemplate::kindOfBit("IGNORE_FOR_VICTORY");
	if (ra3ObjHasKindBit(obj, s_ignoreVictoryBit))
		return FALSE;
	return settings->m_victoryUnitFilter.matchesForPlayer(obj, player);
}

static void ra3ScanUnitFallbackEntry( Object *obj, void *userData )
{
	RA3KeepAliveScanCtx *ctx = static_cast<RA3KeepAliveScanCtx *>(userData);
	if (!ctx || ctx->keeps)
		return;
	if (ra3UnitMatchesKeepAlive(obj, ctx->player, ctx->settings))
		ctx->keeps = TRUE;
}

static Bool ra3HasSinglePlayerBeenDefeatedExact( Player *player )
{
	// 0x570FF0 -> 0x838E60: Player+0x123C dead flag (e.g. set by script PLAYER_KILL) defeats immediately.
	if (!player || player->isPlayerDead())
		return TRUE;

	if (!TheAI)
		return TRUE;

	// Step 1 (0x83B890): Player+0x1260 structure table filtered by VictoryStructureFilter(obj, player).
	RA3KeepAliveScanCtx ctx;
	ctx.player = player;
	ctx.settings = &SageUnitAISettings::get();
	player->iterateObjects( ra3ScanStructureTableEntry, &ctx );
	if (ctx.keeps)
		return FALSE;

	// Step 2 (0x845090): RegisteredObjectSet 13 (SET_UNITS) filtered by VictoryUnitFilter(obj, player).
	if (RA3GlobalSettings1C::registeredObjSetOn() && RA3GlobalSettings1C::isSetLoaded(RA3GlobalSettings1C::SET_UNITS) && TheGameLogic)
	{
		const std::set<ObjectID> &unitIds =
			RA3GlobalSettings1C::playerObjectSet(player->getPlayerIndex(), RA3GlobalSettings1C::SET_UNITS);
		for (std::set<ObjectID>::const_iterator it = unitIds.begin(); it != unitIds.end(); ++it)
		{
			Object *obj = TheGameLogic->findObjectByID(*it);
			if (ra3UnitMatchesKeepAlive(obj, player, ctx.settings))
				return FALSE;
		}
		return TRUE;
	}

	player->iterateObjects( ra3ScanUnitFallbackEntry, &ctx );
	return !ctx.keeps;
}

//-------------------------------------------------------------------------------------------------
/** OpenCNC (Red Alert 3, R6.9 (1)): what the announcer says to the local player when a player is out (his ally, an
	* enemy, himself) or his side has won (MiscEvaEvents) */
//-------------------------------------------------------------------------------------------------
static void ra3Announce( Player *player, Bool won )
{
	if (!TheGlobalData->m_ra3Only || !TheEva)
		return;
	Player *local = rts::getObservedOrLocalPlayer();
	if (!local || !player)
		return;
	if (won)
	{
		if (local == player || local->getRelationship(player->getDefaultTeam()) == ALLIES)
			TheEva->playRA3Misc("LocalPlayerVictorious");
		return;
	}
	if (local == player)
		TheEva->playRA3Misc("LocalPlayerDefeated");
	else if (local->isPlayerObserver())
		TheEva->playRA3Misc("ObservedPlayerDefeated");
	else if (local->getRelationship(player->getDefaultTeam()) == ALLIES)
		TheEva->playRA3Misc("AllyDefeated");
	else
		TheEva->playRA3Misc("EnemyDefeated");
}

//-------------------------------------------------------------------------------------------------
Bool VictoryConditions::hasSinglePlayerBeenDefeated(Player *player)
{
	if (!player)
		return false;

	// OpenCNC (Red Alert 3, R6.9 (1)): Red Alert 3's rule, out when nothing that counts is left (ra3KeepsInGame)
	if (TheGlobalData->m_ra3Only)
	{
		if (ra3VictoryKeepAliveOn())
			return ra3HasSinglePlayerBeenDefeatedExact(player) != FALSE;
		Bool keeps = FALSE;
		// (rules 4, base package 2a M-32) by UnitAISettings' victory filters (ra3KeepsInGameByFilters)
		player->iterateObjects( ra3VictoryFiltersOn() ? ra3KeepsInGameByFilters : ra3KeepsInGame, &keeps );
		return !keeps;
	}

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
		if (player && player != ThePlayerList->getNeutralPlayer() && player->getPlayerTemplate() && player->getPlayerTemplate() != civTemplate && !player->isPlayerObserver())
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



