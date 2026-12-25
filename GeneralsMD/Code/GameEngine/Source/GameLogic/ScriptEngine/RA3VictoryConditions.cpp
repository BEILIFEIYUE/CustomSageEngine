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
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Tutorial.h"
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

//-------------------------------------------------------------------------------------------------
class RA3VictoryConditions : public VictoryConditions
{
public:
	virtual Bool hasSinglePlayerBeenDefeated(Player *player) override;

protected:
	virtual Bool areScriptsDeciding() const override { return RA3Scripts::decideVictoryAlone(); }
	virtual Bool needsOpponent() const override { return TRUE; }
	virtual Bool showsDefeatMessage() const override { return FALSE; }		///< (R7.8) only the announcement
	virtual void announce(Player *player, Bool won) override;
};

//-------------------------------------------------------------------------------------------------
VictoryConditions *VictoryConditions::create()
{
	if (TheGlobalData && TheGlobalData->m_ra3Only)
		return NEW RA3VictoryConditions;
	return NEW VictoryConditions;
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
	if (old || !RA3Pathfinder::ra3Rules4Game() || !TheAI)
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
void RA3VictoryConditions::announce( Player *player, Bool won )
{
	if (!TheEva)
		return;
	Player *local = rts::getObservedOrLocalPlayer();
	if (!local || !player)
		return;
	if (won)
	{
		if (local == player || local->getRelationship(player->getDefaultTeam()) == ALLIES)
			RA3Eva::get()->playRA3Misc("LocalPlayerVictorious");
		return;
	}
	RA3Commander::notePlayerDefeated(player);
	if (local == player)
		RA3Eva::get()->playRA3Misc("LocalPlayerDefeated");
	else if (local->isPlayerObserver())
		RA3Eva::get()->playRA3Misc("ObservedPlayerDefeated");
	else if (local->getRelationship(player->getDefaultTeam()) == ALLIES)
		RA3Eva::get()->playRA3Misc("AllyDefeated");
	else
		RA3Eva::get()->playRA3Misc("EnemyDefeated");
}

//-------------------------------------------------------------------------------------------------
/// OpenCNC (R6.9 (1)): out when nothing that counts is left (ra3KeepsInGame)
Bool RA3VictoryConditions::hasSinglePlayerBeenDefeated(Player *player)
{
	if (!player)
		return false;
	if (ra3VictoryKeepAliveOn())
		return ra3HasSinglePlayerBeenDefeatedExact(player) != FALSE;
	Bool keeps = FALSE;
	// (rules 4, base package 2a M-32) by UnitAISettings' victory filters (ra3KeepsInGameByFilters)
	player->iterateObjects( ra3VictoryFiltersOn() ? ra3KeepsInGameByFilters : ra3KeepsInGame, &keeps );
	return !keeps;
}
