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

// RA3VictoryConditions.cpp -- Red Alert 3's victory conditions: who is out (UnitAISettings' victory filters), what the announcer says.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <set>

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/RA3CampaignData5.h"
#include "Common/RA3Player.h"
#include "Common/RA3Game.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Tutorial.h"
#include "Common/RAUChallenge.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingTemplate.h"
#include "GameClient/RA3Commander.h"
#include "GameClient/RA3Eva.h"
#include "GameLogic/AI.h"
#include "GameLogic/ElimVictoryConditions.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/RA3Scripts.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameCommon.h"
#include "Common/GameEngine.h"
#include "Common/KindOf.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/Recorder.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/GameText.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogicExtension.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkDefs.h"

//-------------------------------------------------------------------------------------------------
/// SAGE 2.0's victory conditions ([CDD1A0], 581070, vtable C07AB8): update 570B30, victory 558290, defeat 558380, one
/// player's defeat 5583E0, the players 558450
class RA3VictoryConditions : public VictoryConditionsInterface
{
public:
	RA3VictoryConditions() { reset(); }

	virtual void init() override { reset(); }
	virtual void reset() override;
	virtual void update() override;

	virtual Bool hasAchievedVictory(Player *player) override;
	virtual Bool hasBeenDefeated(Player *player) override;
	virtual Bool hasSinglePlayerBeenDefeated(Player *player) override;
	virtual void cachePlayerPtrs() override;
	virtual Bool isLocalAlliedVictory() override;
	virtual Bool isLocalAlliedDefeat() override;
	virtual Bool isLocalDefeat() override;
	virtual Bool amIObserver() override { return m_isObserver; }
	virtual UnsignedInt getEndFrame() override { return m_endFrame; }

private:
	/// which announcement a player's end gets
	enum EndLine { END_NONE, END_SELF, END_OBSERVED, END_ALLY, END_ENEMY };

	Bool isOut(Int slot) { return m_players[slot] == nullptr || hasSinglePlayerBeenDefeated(m_players[slot]); }
	Bool oneSideLeft();
	Bool takeOut(Int slot);						///< TRUE: an enemy's end is to be announced
	EndLine endLineOf(const Player *gone) const;
	void endForLocalPlayer(const Player *gone);
	Bool addPlayer(Player *player, const PlayerTemplate *civilian);

	// RA3VictoryConditionsOld.inl
	void updateOld();
	Bool hasAchievedVictoryOld(Player *player);
	Bool hasBeenDefeatedOld(Player *player);
	Player *findFirstUndefeatedPlayerOld();
	void markAllianceVictoriousOld(Player *victoriousPlayer);
	Bool multipleAlliancesExistOld();		///< still in the game
	Bool multipleAlliancesAtAllOld();		///< in the game or not
	void announceOld(Player *player, Bool won);

	Player *m_players[MAX_PLAYER_COUNT];
	Int m_playerCount;							///< (its +188)
	Int m_localSlotNum;
	/// (558570, 5585C0, E1) nobody where he has no place: in the campaign and the lessons nobody is counted
	Player *localOne() const { return m_localSlotNum >= 0 && m_localSlotNum < MAX_PLAYER_COUNT ? m_players[m_localSlotNum] : nullptr; }
	UnsignedInt m_endFrame;
	Bool m_isDefeated[MAX_PLAYER_COUNT];
	Bool m_isVictorious[MAX_PLAYER_COUNT];
	Bool m_localPlayerDefeated;
	Bool m_singleAllianceRemaining;
	Bool m_isObserver;
	Bool m_alliancesCounted;					///< m_oneAllianceAtStart is known
	Bool m_oneAllianceAtStart;				///< nobody to beat: no victory for being the last alliance
	Bool m_anyoneDefeated;						///< (its +184) a player was found out of the game
	Bool m_endAnnounced;
};

/// Red Alert 3's own rules; CSE_RA3_VICTORY_RULES_OLD=1: as before
static Bool ownRulesOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_RULES_OLD");
	return Sage::isRedAlert3Family() && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

//-------------------------------------------------------------------------------------------------
VictoryConditionsInterface *createVictoryConditions()
{
	// only one created, so no MemoryPool usage
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3VictoryConditions;
	return NEW VictoryConditions;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (Red Alert 3, R6.9 (1)): an object of the player's that keeps him in the game (MP_COUNT_FOR_VICTORY: his
	* structures but the ones IGNORE_FOR_VICTORY, his MCVs and Japanese nanocores; Common/SageObjectImport.cpp) */
//-------------------------------------------------------------------------------------------------
static void ra3KeepsInGame( Object *obj, void *userData )
{
	if (obj && !obj->isEffectivelyDead() && !obj->isDestroyed() && obj->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY))
		*(Bool *)userData = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (Red Alert 3, rules 4, base package 2a M-32; IDA round 34 R34-27 + Phase 5, E1+E2: 0x570FF0 mode 3):
	* Legacy fallback when CSE_RA3_VICTORY_KEEPALIVE_OLD=1 (scans every player object with player=nullptr). */
//-------------------------------------------------------------------------------------------------
static void ra3KeepsInGameByFilters( Object *obj, void *userData )
{
	const SageUnitAISettings &settings = SageUnitAISettings::get();
	if (obj && !obj->isEffectivelyDead() && !obj->isDestroyed() &&
	    (settings.m_victoryStructureFilter.matches(obj, nullptr) || settings.m_victoryUnitFilter.matches(obj, nullptr)))
		*(Bool *)userData = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, base package 2a M-32) the victory filters decide (UnitAISettings');
	* CSE_RA3_VICTORY_FILTER_OLD=1: not (MP_COUNT_FOR_VICTORY, as before). To go with CSE_RA3_EQUIV_OLD's new way (a naval MCV
	* is an MCV by EquivalentTo) */
//-------------------------------------------------------------------------------------------------
static Bool ra3VictoryFiltersOn()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_FILTER_OLD") && CSE_LOGIC_ENV("CSE_RA3_VICTORY_FILTER_OLD")[0] == '1';
	if (old || !RA3Pathfinder::ra3Rules4Game() || !TheAI)
		return FALSE;
	const SageUnitAISettings &settings = SageUnitAISettings::get();
	return settings.m_victoryUnitFilter.isSet() && settings.m_victoryStructureFilter.isSet();
}

//-------------------------------------------------------------------------------------------------
/** CustomSageEngine (rules 4, Phase 5; IDA E1+E2: 0x570FF0 mode 3 -> 0x838E60 / 0x83B890 / 0x852550 / 0x6FC510 / 0x845090 + R41A-10):
	* CSE_RA3_VICTORY_KEEPALIVE_OLD=1 reverts to ra3KeepsInGameByFilters above. */
//-------------------------------------------------------------------------------------------------
static Bool ra3VictoryKeepAliveOn()
{
	const Bool old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_KEEPALIVE_OLD") && CSE_LOGIC_ENV("CSE_RA3_VICTORY_KEEPALIVE_OLD")[0] == '1';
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

Bool RA3Player::hasNothingLeft() const
{
	return ra3HasSinglePlayerBeenDefeatedExact( const_cast<RA3Player *>( this ) );
}

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_VICTORY_SCRIPTS_OLD=1: on a map with scripts of its own nobody is out, and nothing a script decides is asked for; what comes after the
/// end still counts for the statistics; an enemy's end is not announced after it
static Bool asksScripts()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_SCRIPTS_OLD");
	return ownRulesOn() && !(old != nullptr && old[0] == '1');
}

/// (+202 and +203; 5595D0, 5596C0, 559670, 582EC0, E1) what a script has made of the game, but not over a network
static const char *decidedByScript()
{
	return asksScripts() && !TheGameLogic->isInMultiplayerGame() ? RA3Scripts::scriptVictoryResult() : nullptr;
}

static Bool isWonByScript()
{
	const char *result = decidedByScript();
	return result != nullptr && strcmp(result, "victory") == 0;
}

static Bool isLostByScript()
{
	const char *result = decidedByScript();
	return result != nullptr && strcmp(result, "defeat") == 0;
}

/// (600DE0, E1) not in the campaign's mode, whatever scripts a map has: update asks for the mode, and a test that plays a mission as a skirmish
/// says so itself. Uprising (not read) and CSE_RA3_VICTORY_SCRIPTS_OLD=1: a map with scripts is a mission
static Bool isMission()
{
	if (RA3Tutorial::isActive())
		return true;
	if (!asksScripts() || RA3Scripts::uprisingRules())
		return RA3Scripts::decideVictoryAlone();
	return RA3Game::isTestMission();
}

//-------------------------------------------------------------------------------------------------
/// (5583E0, 570FF0, E1) a script's word first: lost, everybody is out (and that counts for nobody's end); won, nobody. Then: out when
/// nothing that counts is left (ra3KeepsInGame)
Bool RA3VictoryConditions::hasSinglePlayerBeenDefeated(Player *player)
{
	if (!player)
		return false;
	// (5583E0) who watches is not out
	if (ownRulesOn() && player->isPlayerObserver())
		return false;
	if (isLostByScript())
		return true;
	if (isWonByScript())
		return false;
	if (ra3VictoryKeepAliveOn())
	{
		const Bool out = ra3HasSinglePlayerBeenDefeatedExact(player);
		if (out)
			m_anyoneDefeated = true;
		return out != FALSE;
	}
	Bool keeps = FALSE;
	// (rules 4, base package 2a M-32) by UnitAISettings' victory filters (ra3KeepsInGameByFilters)
	player->iterateObjects( ra3VictoryFiltersOn() ? ra3KeepsInGameByFilters : ra3KeepsInGame, &keeps );
	if (!keeps)
		m_anyoneDefeated = true;
	return !keeps;
}

//-------------------------------------------------------------------------------------------------
/// (632920, E2: the test at +72 of [CE3A74]) all who play are in one team, that of the local slot, or without one that of the first
/// slot taken: nobody can win or lose. Those who look on do not matter. CSE_RA3_VICTORY_ONETEAM_OLD=1: not asked, as before
static Bool allInOneTeam()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_ONETEAM_OLD");
	if (TheGameInfo == nullptr || (old != nullptr && old[0] == '1'))
		return false;
	const Int local = TheGameInfo->getLocalSlotNum();
	Bool known = false;
	Int team = -1;
	if (local >= 0 && local < MAX_SLOTS)
	{
		known = true;
		team = TheGameInfo->getConstSlot(local)->getTeamNumber();
	}
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(i);
		if (i == local || slot == nullptr || !slot->isOccupied())
			continue;
		if (!known)
		{
			known = true;
			team = slot->getTeamNumber();
		}
		const Int side = slot->getPlayerTemplate();
		const PlayerTemplate *pt = side >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(side) : nullptr;
		if (side == PLAYERTEMPLATE_OBSERVER || (pt != nullptr && pt->isObserver()))
			continue;
		if (slot->getTeamNumber() < 0 || slot->getTeamNumber() != team)
			return false;
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
/// (558050, E1) two players, each with the other's team for an ally's
static Bool areAllies(const Player *a, const Player *b)
{
	return a != b && a->getRelationship(b->getDefaultTeam()) == ALLIES && b->getRelationship(a->getDefaultTeam()) == ALLIES;
}

#include "RA3VictoryConditionsOld.inl"

//-------------------------------------------------------------------------------------------------
/** (558180, E1) nobody yet, no local place, nothing decided. Its rule is 3 (570FF0: a building or a unit the filters name); the flags
	* are the engine's own field, which only Generals' rules look at */
void RA3VictoryConditions::reset()
{
	std::fill_n(m_players, MAX_PLAYER_COUNT, nullptr);
	std::fill_n(m_isDefeated, MAX_PLAYER_COUNT, false);
	std::fill_n(m_isVictorious, MAX_PLAYER_COUNT, false);
	m_playerCount = 0;
	m_localSlotNum = -1;
	m_isObserver = m_localPlayerDefeated = false;
	m_singleAllianceRemaining = m_anyoneDefeated = false;
	m_endFrame = 0;
	m_endAnnounced = false;
	m_alliancesCounted = m_oneAllianceAtStart = false;
	m_victoryConditions = VICTORY_NOBUILDINGS | VICTORY_NOUNITS;
}

//-------------------------------------------------------------------------------------------------
/// (5584D0, E1) one more who can win or lose: neither the neutral player nor FactionCivilian's nor one who looks on
Bool RA3VictoryConditions::addPlayer(Player *player, const PlayerTemplate *civilian)
{
	if (player == nullptr || player == ThePlayerList->getNeutralPlayer())
		return false;
	const PlayerTemplate *side = player->getPlayerTemplate();
	if (side == nullptr || side == civilian || player->isPlayerObserver())
		return false;
	if (!TheGameLogic->getExtension()->countsForVictory(player))	// (Uprising 57EC80)
		return false;
	if (player->isLocalPlayer())
		m_localSlotNum = m_playerCount;
	m_players[m_playerCount++] = player;
	return true;
}

//-------------------------------------------------------------------------------------------------
/** (558450, E1) those of the player list, in its order; without the local player among them he looks on, and has no defeat to wait for.
	* (558450 does not begin at 0 again: it is called once after a reset. CustomSageEngine: ours may be called again) */
void RA3VictoryConditions::cachePlayerPtrs()
{
	if (!TheRecorder->isMultiplayer())
		return;
	const PlayerTemplate *civilian = ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY("FactionCivilian"));
	m_playerCount = 0;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		addPlayer(ThePlayerList->getNthPlayer(i), civilian);
	std::fill(m_players + m_playerCount, m_players + MAX_PLAYER_COUNT, nullptr);
	if (m_localSlotNum < 0)
		m_isObserver = m_localPlayerDefeated = true;
}

//-------------------------------------------------------------------------------------------------
/// (570B30, E1) everybody still in the game is the first such one's ally (nobody left at all: too)
Bool RA3VictoryConditions::oneSideLeft()
{
	const Player *first = nullptr;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		if (isOut(i))
			continue;
		if (first == nullptr)
			first = m_players[i];
		else if (!areAllies(first, m_players[i]))
			return false;
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
/** (570B30, 558240, E1) to a player: his own end, his ally's, else an enemy's; to one who looks on: the end of the one he follows, or of
	* that one's ally, else an enemy's. CSE_RA3_VICTORY_CALLS_OLD=1: as before (the followed one's end as one's own, and to one who
	* follows nobody "ObservedPlayerDefeated" for each) */
RA3VictoryConditions::EndLine RA3VictoryConditions::endLineOf(const Player *gone) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_CALLS_OLD");
	const Player *local = ThePlayerList->getLocalPlayer();
	const Player *followed = rts::getObservedOrLocalPlayer();
	if (local == nullptr || followed == nullptr)
		return END_NONE;
	if (old != nullptr && old[0] == '1')
	{
		if (followed == gone)
			return END_SELF;
		if (followed->isPlayerObserver())
			return END_OBSERVED;
		return followed->getRelationship(gone->getDefaultTeam()) == ALLIES ? END_ALLY : END_ENEMY;
	}
	if (local == gone)
		return END_SELF;
	if (local->getRelationship(gone->getDefaultTeam()) == ALLIES)
		return END_ALLY;
	if (!local->isPlayerObserver() || followed == local)
		return END_ENEMY;
	if (followed == gone)
		return END_OBSERVED;
	return followed->getRelationship(gone->getDefaultTeam()) == ALLIES ? END_ALLY : END_ENEMY;
}

static void say(const char *event)
{
	if (TheEva)
		RA3Eva::get()->playRA3End(event);
}

/// (5586B0, 580F30, 56D8D0, E1) his own end, or the game's: the announcer has nothing more to say after it. A sound's switch only:
/// CSE_RA3_EVA_AFTER_END_OLD=1: she goes on
static void sayNoMore()
{
	static const char *const s_old = getenv("CSE_RA3_EVA_AFTER_END_OLD");
	if (TheEva && ownRulesOn() && !(s_old != nullptr && s_old[0] == '1'))
		RA3Eva::get()->quietAfterEnd();
}

//-------------------------------------------------------------------------------------------------
/** (CustomSageEngine: 870DB0 tells the original's client that a player is gone; ours for the local one) the radar stays on, and he can talk to
	* everybody only */
void RA3VictoryConditions::endForLocalPlayer(const Player *gone)
{
	if (m_isObserver || m_localPlayerDefeated || gone != localOne())
		return;
	m_localPlayerDefeated = true;
	TheRadar->forceOn(gone->getPlayerIndex(), TRUE);
	SetInGameChatType(INGAME_CHAT_EVERYONE);
}

//-------------------------------------------------------------------------------------------------
/** (570B30, E1) one found out of the game: he sees the whole map, the announcer says so (an enemy's end waits: see update), and
	* what he still has dies (84D4E0). Not here: the frame in the statistics (600650, +280 of his ScoreKeeper), which ours has no place for */
Bool RA3VictoryConditions::takeOut(Int slot)
{
	Player *gone = m_players[slot];
	m_isDefeated[slot] = true;
	RA3Commander::notePlayerDefeated(gone);

	ThePartitionManager->revealMapForPlayerPermanently(gone->getPlayerIndex());
	TheGameClient->updateFakeDrawables();
	if (RA3Player::pausePersonalityOn() && TheInGameUI != nullptr &&
	    !RA3CampaignData5::isMissionActive() && !RA3Tutorial::isActive())
	{
		// (0x570B30 -> 0x870DB0 -> 0xA92520, E1) UIMessageDisplay player-defeated line with Rec_orHero (0x880C40)
		if ((TheGameLogic->isInSinglePlayerGame() || RAUChallenge::active()) && gone->isLocalPlayer())
			TheInGameUI->message("GUI:YouHaveBeenDefeated");
		else if (!TheGameLogic->isInSinglePlayerGame() && !RAUChallenge::active())
			TheInGameUI->message("GUI:PlayerHasBeenDefeated", RA3Player::ra3DefeatedDisplayName(gone).str());
	}
	const EndLine line = endLineOf(gone);
	switch (line)
	{
		case END_SELF:			say("LocalPlayerDefeated");	sayNoMore();	break;
		case END_OBSERVED:	say("ObservedPlayerDefeated");	break;
		case END_ALLY:			say("AllyDefeated");						break;
		default:																						break;
	}

	// (570E2F, E2: its loop over the slots compares the player's name with "", not with the slot's, so that no slot of one with a name gets
	// the frame: a bug of the original's, kept.) CSE_RA3_VICTORY_SLOTFRAME_OLD=1: a computer's slot gets it, as before
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_SLOTFRAME_OLD");
	const Int gameSlot = TheGameInfo && old != nullptr && old[0] == '1' ? ThePlayerList->getSlotIndex(gone->getPlayerIndex()) : -1;
	if (GameSlot *info = gameSlot >= 0 ? TheGameInfo->getSlot(gameSlot) : nullptr)
		if (info->isAI())
			info->setLastFrameInGame(TheGameLogic->getFrame());

	// (570E9C) the one an onlooker follows: what the announcer has to say comes at once
	if (asksScripts() && TheEva != nullptr && ThePlayerList->getLocalPlayer()->isPlayerObserver() && rts::getObservedOrLocalPlayer() == gone)
		TheEva->UPDATE();
	gone->killPlayer();
	PopulateInGameDiplomacyPopup();
	endForLocalPlayer(gone);
	return line == END_ENEMY;
}

//-------------------------------------------------------------------------------------------------
/** (570B30, E1; 605980: the 5 seconds at its +104, E2) not in the campaign: whether one side is left (then nothing counts for the
	* statistics any more, but not where all were in one team from the start), then each player who is out, then the end for the local player, once: his victory (580F30), or his side's defeat (56D8D0: the same line as for
	* his own end; both play the music of his PlayerTemplate, which is not imported); an enemy's end is announced only when it did not end the game. Not here: the frames of the
	* winners in the statistics (600670), as 600650 */
void RA3VictoryConditions::update()
{
	if (isMission())
		return;
	if (!TheRecorder->isMultiplayer() || (m_localSlotNum < 0 && !m_isObserver))
		return;
	if (!ownRulesOn())
	{
		updateOld();
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < (UnsignedInt)(5.0f * LOGICFRAMES_PER_SECOND))
		return;

	if (!m_singleAllianceRemaining && oneSideLeft())
	{
		m_singleAllianceRemaining = true;
		m_endFrame = now;
		if (asksScripts() && !allInOneTeam())
			TheGameLogic->enableScoring(FALSE);
	}

	Bool enemyGone = false;
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		if (m_players[i] != nullptr && !m_isDefeated[i] && isOut(i) && takeOut(i))
			enemyGone = true;

	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_CALLS_OLD");
	Player *who = old != nullptr && old[0] == '1' ? rts::getObservedOrLocalPlayer() : ThePlayerList->getLocalPlayer();
	if (m_endAnnounced && !asksScripts())
		return;
	if (!m_endAnnounced && hasAchievedVictory(who))
	{
		m_endAnnounced = true;
		say("LocalPlayerVictorious");
		sayNoMore();
	}
	else if (!m_endAnnounced && hasBeenDefeated(who))
	{
		m_endAnnounced = true;
		if (old == nullptr || old[0] != '1')
			say("LocalPlayerDefeated");
		sayNoMore();
	}
	else if (enemyGone)
		say("EnemyDefeated");
}

//-------------------------------------------------------------------------------------------------
/** (558290, 558620, E1) a script says so, to anybody who plays; or one side is left and somebody is out: his, when he or an ally of his is in the game still. To one who looks on
	* the game is won when anybody has won it */
Bool RA3VictoryConditions::hasAchievedVictory(Player *player)
{
	if (!ownRulesOn())
		return hasAchievedVictoryOld(player);
	if (player != nullptr && !player->isPlayerObserver() && isWonByScript())
		return true;
	if (player == nullptr || !m_singleAllianceRemaining || !m_anyoneDefeated || allInOneTeam())
		return false;
	const Bool anySide = player->isPlayerObserver();
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		if (!isOut(i) && (anySide || m_players[i] == player || areAllies(m_players[i], player)))
			return true;
	return false;
}

//-------------------------------------------------------------------------------------------------
/// (558380, E1) the game is decided and he plays and has not won it
Bool RA3VictoryConditions::hasBeenDefeated(Player *player)
{
	if (!ownRulesOn())
		return hasBeenDefeatedOld(player);
	const Bool decided = m_singleAllianceRemaining && m_anyoneDefeated && !allInOneTeam();
	return player != nullptr && decided && !player->isPlayerObserver() && !hasAchievedVictory(player);
}

//-------------------------------------------------------------------------------------------------
/// (558570, E1) in a game of one team nobody has won, a script's word or not. CSE_RA3_ONE_TEAM_WINS_OLD=1: the script's word goes first
Bool RA3VictoryConditions::isLocalAlliedVictory()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ONE_TEAM_WINS_OLD");
	if (ownRulesOn() && !(old != nullptr && old[0] == '1') && localOne() != nullptr && allInOneTeam())
		return false;
	return !m_isObserver && hasAchievedVictory(localOne());
}

//-------------------------------------------------------------------------------------------------
/// (5585C0, E1) to one who looks on: the game is decided
Bool RA3VictoryConditions::isLocalAlliedDefeat()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_VICTORY_CALLS_OLD");
	if (m_isObserver)
		return m_singleAllianceRemaining && (m_anyoneDefeated || !ownRulesOn() || (old != nullptr && old[0] == '1'));
	return hasBeenDefeated(localOne());
}

//-------------------------------------------------------------------------------------------------
/// (558600, E2)
Bool RA3VictoryConditions::isLocalDefeat()
{
	return !m_isObserver && m_localPlayerDefeated;
}
