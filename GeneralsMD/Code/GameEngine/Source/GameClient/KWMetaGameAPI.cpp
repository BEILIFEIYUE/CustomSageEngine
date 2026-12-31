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

// ---------------------------------------------------------------------------
// KWMetaGameAPI.cpp -- Isolated Lua bridge (`game.kwMeta.*`) for OpenCNC
// SAGE 2.0 Kane's Wrath 1.02 Global Conquest front-end Lobby, Custom
// StrikeForce Editor (ALAE2STR), Save/Load, and Strategic World HUD.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameClient/KWMetaGameAPI.h"

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Game.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/KWMetaGameData.h"
#include "GameLogic/KWMetaGameLogic.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"

#include "lua.h"
#include "lauxlib.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace KWMetaGameAPI
{

namespace
{

bool kwMetaAvailable()
{
	return Sage::currentGame() == Sage::Game::KanesWrath && Sage::kwMetaGameCoreOn() && Sage::kwMetaGameUIOn();
}

void setStr(lua_State *L, const char *k, const char *v)
{
	lua_pushstring(L, v ? v : "");
	lua_setfield(L, -2, k);
}

void setInt(lua_State *L, const char *k, lua_Integer v)
{
	lua_pushinteger(L, v);
	lua_setfield(L, -2, k);
}

void setNum(lua_State *L, const char *k, double v)
{
	lua_pushnumber(L, v);
	lua_setfield(L, -2, k);
}

void setBoolean(lua_State *L, const char *k, bool v)
{
	lua_pushboolean(L, v ? 1 : 0);
	lua_setfield(L, -2, k);
}

int pushFail(lua_State *L, const char *why)
{
	lua_pushboolean(L, 0);
	lua_pushstring(L, why ? why : "failed");
	return 2;
}

std::string wideToUtf8Str(const UnicodeString &u)
{
	if (u.isEmpty())
		return std::string();
#ifdef _WIN32
	const wchar_t *ws = u.str();
	const int len = u.getLength();
	if (!ws || len <= 0)
		return std::string();
	const int needed = WideCharToMultiByte(CP_UTF8, 0, ws, len, nullptr, 0, nullptr, nullptr);
	if (needed <= 0)
		return std::string();
	std::string out(static_cast<size_t>(needed), '\0');
	WideCharToMultiByte(CP_UTF8, 0, ws, len, &out[0], needed, nullptr, nullptr);
	while (!out.empty() && (out.back() == '\r' || out.back() == '\n'))
		out.pop_back();
	return out;
#else
	std::string out;
	for (int i = 0; i < u.getLength(); ++i)
	{
		const WideChar wc = u.getCharAt(i);
		out.push_back(wc < 128 ? static_cast<char>(wc) : '?');
	}
	return out;
#endif
}

UnicodeString utf8ToWideStr(const char *utf8)
{
	UnicodeString out;
	if (!utf8 || !*utf8)
		return out;
#ifdef _WIN32
	const int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
	if (wlen > 1)
	{
		std::vector<wchar_t> buf(static_cast<size_t>(wlen), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf.data(), wlen);
		out.set(buf.data());
		return out;
	}
#endif
	out.translate(utf8);
	return out;
}

std::string localizeKeyOrFallback(const std::string &rawKey, const std::string &fallback)
{
	if (!rawKey.empty() && TheGameText)
	{
		std::string clean = rawKey;
		if (!clean.empty() && clean[0] == '$')
			clean.erase(0, 1);
		UnicodeString got = TheGameText->fetch(clean.c_str());
		if (!got.isEmpty() && !got.startsWith(L"MISSING:"))
		{
			const std::string u8 = wideToUtf8Str(got);
			if (!u8.empty())
				return u8;
		}
	}
	return fallback;
}

std::string resolveGameObjectDisplayName(const std::string &rawObjName)
{
	if (rawObjName.empty())
		return std::string();
	SageAssetManager *mgr = SageAssetManager::mapManager() ? SageAssetManager::mapManager() : TheSageAssetManager;
	if (mgr)
	{
		if (const Sage::Asset *go = mgr->find("GameObject", rawObjName.c_str()))
		{
			if (go->data && go->size > 0)
			{
				const std::string dnKey = Sage::TokenObject::root(*go).getString("DisplayName");
				if (!dnKey.empty())
					return localizeKeyOrFallback(dnKey, rawObjName);
			}
		}
	}
	return rawObjName;
}

const char *phaseDisplayName(KWMetaGame::MetaGamePhase p)
{
	switch (p)
	{
		case KWMetaGame::MG_PHASE_OPERATIONS: return "OPERATIONS";
		case KWMetaGame::MG_PHASE_RESOLVE_POWERS: return "RESOLVE POWERS";
		case KWMetaGame::MG_PHASE_MOVEMENT: return "MOVEMENT";
		case KWMetaGame::MG_PHASE_BATTLE: return "BATTLE";
		case KWMetaGame::MG_PHASE_UPKEEP: return "UPKEEP";
		case KWMetaGame::MG_PHASE_POST_UPKEEP: return "POST UPKEEP";
		default: return "OPERATIONS";
	}
}

const char *subfactionReadableFallback(int sub)
{
	switch (sub)
	{
		case KWMetaGame::SUBFACTION_GDI: return "GDI";
		case KWMetaGame::SUBFACTION_NOD: return "Nod";
		case KWMetaGame::SUBFACTION_ALIEN: return "Scrin";
		case KWMetaGame::SUBFACTION_STEEL_TALONS: return "Steel Talons";
		case KWMetaGame::SUBFACTION_BLACK_HAND: return "Black Hand";
		case KWMetaGame::SUBFACTION_REAPER_17: return "Reaper-17";
		case KWMetaGame::SUBFACTION_ZOCOM: return "ZOCOM";
		case KWMetaGame::SUBFACTION_MARKED_OF_KANE: return "Marked of Kane";
		case KWMetaGame::SUBFACTION_TRAVELER_59: return "Traveler-59";
		default: return "GDI";
	}
}

const char *opReadableName(int opId)
{
	using namespace KWMetaGame;
	switch (opId)
	{
		case MGOP_BUILD_STRIKEFORCE: return "Build Strike Force";
		case MGOP_UPGRADE_BASE_TIER_2: return "Upgrade Base Tier 2";
		case MGOP_UPGRADE_BASE_TIER_3: return "Upgrade Base Tier 3";
		case MGOP_UPGRADE_BASE_EXTRA_POWER: return "Upgrade Base Power";
		case MGOP_UPGRADE_BASE_DEFENSES: return "Upgrade Base Defenses";
		case MGOP_CONSTRUCT_NEW_TIER_1_BASE: return "Deploy New Tier 1 Base";
		case MGOP_CONSTRUCT_STRATEGIC_BUILDING: return "Construct Strategic Building";
		case MGOP_DECOMMISSION_STRIKE_FORCE: return "Decommission Strike Force";
		case MGOP_DECOMMISSION_BASE: return "Decommission Base";
		case MGOP_RESUPPLY_STRIKE_FORCE: return "Resupply Strike Force";
		case MGOP_UPGRADE_STRIKE_FORCE: return "Lone Wolf Upgrade";
		case MGOP_REPAIR_BASE: return "Repair Base";
		case MGOP_CANCEL_PENDING_OPERATION: return "Cancel Operation";
		case MGOP_MOVE_STRIKE_FORCE: return "Move Strike Force";
		case MGOP_PATROL_STRIKE_FORCE: return "Patrol Strike Force";
		case MGOP_PATROL_STRIKE_FORCE_REPEATING: return "Repeating Patrol";
		case MGOP_INTERCEPT_STRIKE_FORCE: return "Intercept Strike Force";
		case MGOP_NAVAL_MOVE: return "Naval Transport Move";
		case MGOP_AIRLIFT: return "Airlift Strike Force";
		case MGOP_WORMHOLE_MOVE: return "Wormhole Teleport";
		case MGOP_GDI_POWER_ION_BLAST: return "Ion Cannon Strike";
		case MGOP_GDI_POWER_SPECIAL_FORCES: return "Special Forces";
		case MGOP_GDI_POWER_MEDIA_BLITZ: return "Media Blitz";
		case MGOP_GDI_POWER_REFUGEE_AID: return "Refugee Aid";
		case MGOP_GDI_POWER_FIREHAWK_RAID: return "Firehawk Raid";
		case MGOP_GDI_POWER_COMMANDO_STRIKE: return "Commando Strike";
		case MGOP_GDI_POWER_FIRESTORM_GENERATOR: return "Orbital Bombardment";
		case MGOP_GDI_POWER_SONIC_AGITATION: return "Sonic Agitation";
		case MGOP_GDI_POWER_ZOCOM_INFILTRATION: return "ZOCOM Infiltration";
		case MGOP_GDI_POWER_SKY_SENTRY: return "Sky Sentry ASAT";
		case MGOP_GDI_POWER_STATE_OF_EMERGENCY: return "State of Emergency";
		case MGOP_NOD_POWER_NUCLEAR_MISSILE: return "Nuclear Missile";
		case MGOP_NOD_POWER_RAISE_INSURRECTION: return "Raise Insurrection";
		case MGOP_NOD_POWER_FRIENDS_OF_NOD: return "Friends of Nod";
		case MGOP_NOD_POWER_BLACK_HAND: return "Black Hand Strike";
		case MGOP_NOD_POWER_MARKED_OF_KANE: return "Marked of Kane Raid";
		case MGOP_NOD_POWER_KANE_LIVES: return "Kane Lives";
		case MGOP_NOD_POWER_STEALTH_FIELD: return "Cloaking Field";
		case MGOP_NOD_POWER_TRAITOR: return "Traitor";
		case MGOP_NOD_POWER_SABOTAGE: return "Sabotage Base";
		case MGOP_NOD_POWER_THE_FURY_OF_NOD: return "Fury of Nod";
		case MGOP_NOD_POWER_VERTIGO_STRIKE: return "Vertigo Strike";
		case MGOP_NOD_POWER_DECOY_BASE: return "Decoy Base";
		case MGOP_NOD_POWER_BOOBY_TRAPS: return "Booby Traps";
		case MGOP_NOD_POWER_GUERRILLA_WARFARE: return "Guerrilla Warfare";
		case MGOP_NOD_POWER_TIBERIUM_PRODUCTION_SURGE: return "Tiberium Production Surge";
		case MGOP_SCRIN_POWER_RIFT_GENERATOR: return "Rift Generator";
		case MGOP_SCRIN_POWER_ALIEN_PLAGUE: return "Ichor Plague";
		case MGOP_SCRIN_POWER_WORMHOLE: return "Create Wormhole";
		case MGOP_SCRIN_POWER_ERADICATE: return "Eradicate City";
		case MGOP_SCRIN_POWER_ICHOR_INJECTION: return "Ichor Injection";
		case MGOP_SCRIN_POWER_ION_SUPERSTORM: return "Ion Superstorm";
		case MGOP_SCRIN_POWER_PHASE_FIELD: return "Phase Field";
		case MGOP_SCRIN_POWER_DROPSHIP: return "Planetary Dropship";
		case MGOP_SCRIN_POWER_INFESTATION: return "Tiberium Infestation";
		case MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT: return "Planetary Bombardment";
		case MGOP_SCRIN_POWER_BUILD_TOWER: return "Construct Threshold Tower";
		default: break;
	}
	if (const KWMetaGame::OperationInfoSpec *info = KWMetaGame::operationInfo(opId))
	{
		if (!info->instanceName.empty())
			return info->instanceName.c_str();
	}
	return "Strategic Operation";
}

const char *opTargetMode(int opId)
{
	using namespace KWMetaGame;
	switch (opId)
	{
		case MGOP_BUILD_STRIKEFORCE: return "template_pos";
		case MGOP_MOVE_STRIKE_FORCE:
		case MGOP_NAVAL_MOVE:
		case MGOP_AIRLIFT:
		case MGOP_WORMHOLE_MOVE:
		case MGOP_GDI_POWER_ION_BLAST:
		case MGOP_GDI_POWER_FIRESTORM_GENERATOR:
		case MGOP_GDI_POWER_SONIC_AGITATION:
		case MGOP_NOD_POWER_NUCLEAR_MISSILE:
		case MGOP_NOD_POWER_DECOY_BASE:
		case MGOP_SCRIN_POWER_RIFT_GENERATOR:
		case MGOP_SCRIN_POWER_WORMHOLE:
		case MGOP_SCRIN_POWER_ICHOR_INJECTION:
		case MGOP_SCRIN_POWER_ION_SUPERSTORM:
		case MGOP_SCRIN_POWER_DROPSHIP:
		case MGOP_SCRIN_POWER_INFESTATION:
		case MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT:
		case MGOP_SCRIN_POWER_BUILD_TOWER:
			return "pos";
		case MGOP_PATROL_STRIKE_FORCE:
		case MGOP_PATROL_STRIKE_FORCE_REPEATING:
			return "pos";
		case MGOP_INTERCEPT_STRIKE_FORCE:
		case MGOP_GDI_POWER_FIREHAWK_RAID:
		case MGOP_GDI_POWER_COMMANDO_STRIKE:
		case MGOP_GDI_POWER_SPECIAL_FORCES:
		case MGOP_NOD_POWER_VERTIGO_STRIKE:
		case MGOP_NOD_POWER_STEALTH_FIELD:
		case MGOP_SCRIN_POWER_PHASE_FIELD:
		case MGOP_SCRIN_POWER_ALIEN_PLAGUE:
			return "object";
		case MGOP_GDI_POWER_REFUGEE_AID:
		case MGOP_NOD_POWER_RAISE_INSURRECTION:
		case MGOP_NOD_POWER_BLACK_HAND:
		case MGOP_NOD_POWER_MARKED_OF_KANE:
		case MGOP_NOD_POWER_KANE_LIVES:
		case MGOP_NOD_POWER_THE_FURY_OF_NOD:
		case MGOP_SCRIN_POWER_ERADICATE:
			return "city";
		case MGOP_GDI_POWER_ZOCOM_INFILTRATION:
		case MGOP_NOD_POWER_SABOTAGE:
		case MGOP_NOD_POWER_TRAITOR:
		case MGOP_NOD_POWER_BOOBY_TRAPS:
			return "base";
		default:
			return "none";
	}
}

Object *resolveInspectedObject(lua_State *L, int argIdx)
{
	if (!TheGameLogic)
		return nullptr;
	if (!lua_isnoneornil(L, argIdx))
	{
		const ObjectID id = static_cast<ObjectID>(luaL_checkinteger(L, argIdx));
		return id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
	}
	if (TheInGameUI && TheInGameUI->getSelectCount() > 0)
	{
		const DrawableList *sel = TheInGameUI->getAllSelectedDrawables();
		if (sel && !sel->empty() && sel->front())
			return sel->front()->getObject();
	}
	return nullptr;
}

bool launchLobbyNow(std::string &outWhy)
{
	return KWMetaGame::TheKWMetaGameLogic().launchConfiguredStrategicGame(outWhy);
}

void applyLobbyTableFromLua(lua_State *L, int idx)
{
	using namespace KWMetaGame;
	if (!lua_istable(L, idx))
		return;
	Logic &mg = TheKWMetaGameLogic();
	LobbySetupConfig &cfg = mg.lobbyConfig();

	lua_getfield(L, idx, "actMode");
	if (!lua_isnil(L, -1))
	{
		const int act = static_cast<int>(lua_tointeger(L, -1));
		if (act >= 1 && act <= 3)
		{
			mg.configureActCampaignLobby(act);
		}
		else
		{
			cfg.actMode = 0;
			cfg.mapPath = "data\\maps\\official\\metagameworld\\metagameworld.map";
		}
	}
	lua_pop(L, 1);

	lua_getfield(L, idx, "mapPath");
	if (lua_isstring(L, -1))
	{
		const char *mp = lua_tostring(L, -1);
		if (mp && *mp)
			cfg.mapPath = mp;
	}
	lua_pop(L, 1);

	lua_getfield(L, idx, "victoryConditionMode");
	if (!lua_isnil(L, -1))
		cfg.victoryConditionMode = std::max(0, std::min(2, static_cast<int>(lua_tointeger(L, -1))));
	lua_pop(L, 1);

	lua_getfield(L, idx, "startingTiberium");
	if (!lua_isnil(L, -1))
		cfg.startingTiberiumOverride = std::max(0, static_cast<int>(lua_tointeger(L, -1)));
	lua_pop(L, 1);

	lua_getfield(L, idx, "slots");
	if (lua_istable(L, -1))
	{
		for (int i = 0; i < MAX_MG_PLAYERS; ++i)
			cfg.slots[i].occupied = false;
		for (int i = 0; i < MAX_MG_LOBBY_SLOTS; ++i)
		{
			if (lua_rawgeti(L, -1, i + 1) != LUA_TTABLE)
			{
				lua_pop(L, 1);
				continue;
			}
			auto &sl = cfg.slots[i];
			lua_getfield(L, -1, "occupied");
			sl.occupied = lua_isnil(L, -1) ? true : (lua_toboolean(L, -1) != 0);
			lua_pop(L, 1);

			lua_getfield(L, -1, "isHuman");
			if (!lua_isnil(L, -1))
				sl.isHuman = lua_toboolean(L, -1) != 0;
			lua_pop(L, 1);

			lua_getfield(L, -1, "subfaction");
			if (lua_isnumber(L, -1))
				sl.subfaction = std::max(0, std::min(SUBFACTION_COUNT - 1, static_cast<int>(lua_tointeger(L, -1))));
			else if (lua_isstring(L, -1))
			{
				const int parsed = subfactionFromString(lua_tostring(L, -1));
				if (parsed >= 0) sl.subfaction = parsed;
			}
			lua_pop(L, 1);

			lua_getfield(L, -1, "aiDifficulty");
			if (!lua_isnil(L, -1))
				sl.aiDifficulty = std::max(0, std::min(3, static_cast<int>(lua_tointeger(L, -1))));
			lua_pop(L, 1);

			lua_getfield(L, -1, "aiPersonality");
			if (!lua_isnil(L, -1))
				sl.aiPersonality = std::max(-1, std::min(7, static_cast<int>(lua_tointeger(L, -1))));
			lua_pop(L, 1);

			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);
}

// ---------------------------------------------------------------------------
// Lua C Functions (`game.kwMeta.*`)
// ---------------------------------------------------------------------------
int lIsAvailable(lua_State *L)
{
	lua_pushboolean(L, kwMetaAvailable() ? 1 : 0);
	return 1;
}

int lIsStrategic(lua_State *L)
{
	lua_pushboolean(L, (kwMetaAvailable() && KWMetaGame::TheKWMetaGameLogic().isStrategicActive()) ? 1 : 0);
	return 1;
}

int lIsTacticalBattle(lua_State *L)
{
	lua_pushboolean(L, (kwMetaAvailable() && KWMetaGame::TheKWMetaGameLogic().isTacticalBattleActive()) ? 1 : 0);
	return 1;
}

int lTutorialSeen(lua_State *L)
{
	lua_pushboolean(L, KWMetaGame::isTutorialWarningSeen() ? 1 : 0);
	return 1;
}

int lSetTutorialSeen(lua_State *L)
{
	const bool seen = lua_isnoneornil(L, 1) ? true : (lua_toboolean(L, 1) != 0);
	KWMetaGame::setTutorialWarningSeen(seen);
	lua_pushboolean(L, 1);
	return 1;
}

int lSubfactions(lua_State *L)
{
	using namespace KWMetaGame;
	ensureLoaded();
	lua_createtable(L, SUBFACTION_COUNT, 0);
	for (int s = 0; s < SUBFACTION_COUNT; ++s)
	{
		lua_createtable(L, 0, 7);
		setInt(L, "id", s);
		setStr(L, "side", subfactionSideName(s));
		setStr(L, "playerTemplate", subfactionPlayerTemplateName(s));
		setStr(L, "labelKey", subfactionDisplayNameKey(s));
		const std::string lbl = localizeKeyOrFallback(subfactionDisplayNameKey(s), subfactionReadableFallback(s));
		setStr(L, "label", lbl.c_str());
		setInt(L, "parentFaction", static_cast<int>(parentFactionOf(s)));
		setStr(L, "baseObject", subfactionBaseObjectName(s));
		lua_rawseti(L, -2, s + 1);
	}
	return 1;
}

int lLobbyState(lua_State *L)
{
	using namespace KWMetaGame;
	ensureLoaded();
	const LobbySetupConfig &cfg = TheKWMetaGameLogic().lobbyConfig();
	lua_createtable(L, 0, 5);
	setStr(L, "mapPath", cfg.mapPath.c_str());
	setInt(L, "actMode", cfg.actMode);
	setInt(L, "victoryConditionMode", cfg.victoryConditionMode);
	const int defTib = staticData().startingPlayerTiberium > 0 ? static_cast<int>(staticData().startingPlayerTiberium) : 6000;
	setInt(L, "startingTiberium", cfg.startingTiberiumOverride > 0 ? cfg.startingTiberiumOverride : defTib);

	lua_createtable(L, MAX_MG_LOBBY_SLOTS, 0);
	for (int i = 0; i < MAX_MG_LOBBY_SLOTS; ++i)
	{
		const auto &sl = cfg.slots[i];
		lua_createtable(L, 0, 7);
		setInt(L, "slot", i + 1);
		setBoolean(L, "occupied", sl.occupied);
		setBoolean(L, "isHuman", sl.isHuman);
		setInt(L, "subfaction", sl.subfaction);
		setStr(L, "side", subfactionSideName(sl.subfaction));
		setInt(L, "aiDifficulty", sl.aiDifficulty);
		setInt(L, "aiPersonality", sl.aiPersonality);
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "slots");
	return 1;
}

int lConfigureLobby(lua_State *L)
{
	if (!kwMetaAvailable())
		return pushFail(L, "Kane's Wrath Global Conquest is not active");
	KWMetaGame::ensureLoaded();
	applyLobbyTableFromLua(L, 1);
	lua_pushboolean(L, 1);
	return 1;
}

int lStartGlobalConquest(lua_State *L)
{
	if (!kwMetaAvailable())
		return pushFail(L, "Kane's Wrath Global Conquest is not active");
	KWMetaGame::ensureLoaded();
	if (lua_istable(L, 1))
		applyLobbyTableFromLua(L, 1);
	std::string why;
	if (!launchLobbyNow(why))
		return pushFail(L, why.c_str());
	lua_pushboolean(L, 1);
	return 1;
}

int lStartActMap(lua_State *L)
{
	if (!kwMetaAvailable())
		return pushFail(L, "Kane's Wrath Global Conquest is not active");
	KWMetaGame::ensureLoaded();
	const int act = static_cast<int>(luaL_optinteger(L, 1, 1));
	if (act <= 0)
		KWMetaGame::TheKWMetaGameLogic().configureDefaultFreeplayLobby(KWMetaGame::SUBFACTION_GDI);
	else
		KWMetaGame::TheKWMetaGameLogic().configureActCampaignLobby(act);
	std::string why;
	if (!launchLobbyNow(why))
		return pushFail(L, why.c_str());
	lua_pushboolean(L, 1);
	return 1;
}

int lListSaves(lua_State *L)
{
	lua_newtable(L);
	if (!kwMetaAvailable())
		return 1;
	const std::vector<std::string> files = KWMetaGame::TheKWMetaGameLogic().listGlobalConquestSaves();
	struct Entry { std::string file; SaveGameInfo info; bool hasInfo = false; };
	std::vector<Entry> parsed;
	for (const std::string &f : files)
	{
		if (f.find("_KWTacticalTransitionTemp") != std::string::npos)
			continue;
		Entry e;
		e.file = f;
		if (TheGameState)
		{
			try
			{
				TheGameState->getSaveGameInfoFromFile(AsciiString(f.c_str()), &e.info);
				e.hasInfo = true;
			}
			catch (...) {}
		}
		parsed.push_back(std::move(e));
	}
	std::stable_sort(parsed.begin(), parsed.end(), [](const Entry &a, const Entry &b)
	{
		if (a.hasInfo && b.hasInfo)
		{
			SaveDate other = b.info.date;
			SaveDate mine = a.info.date;
			return mine.isNewerThan(&other) != 0;
		}
		return a.file > b.file;
	});

	lua_Integer n = 0;
	for (const Entry &e : parsed)
	{
		lua_createtable(L, 0, 5);
		setStr(L, "file", e.file.c_str());
		std::string disp = e.hasInfo ? wideToUtf8Str(e.info.description) : std::string();
		if (disp.empty())
		{
			disp = e.file;
			if (_strnicmp(disp.c_str(), "KW_MG_", 6) == 0)
				disp.erase(0, 6);
			if (disp.size() > 4 && _stricmp(disp.c_str() + disp.size() - 4, ".sav") == 0)
				disp.erase(disp.size() - 4);
		}
		setStr(L, "name", disp.c_str());
		setStr(L, "mapName", e.hasInfo ? e.info.mapLabel.str() : "Global Conquest");
		char dBuf[32] = "", tBuf[32] = "";
		if (e.hasInfo)
		{
			std::snprintf(dBuf, sizeof(dBuf), "%04u-%02u-%02u", e.info.date.year, e.info.date.month, e.info.date.day);
			std::snprintf(tBuf, sizeof(tBuf), "%02u:%02u", e.info.date.hour, e.info.date.minute);
		}
		setStr(L, "date", dBuf);
		setStr(L, "time", tBuf);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int lSaveGame(lua_State *L)
{
	if (!kwMetaAvailable() || !KWMetaGame::TheKWMetaGameLogic().isStrategicActive())
		return pushFail(L, "Not in a Global Conquest strategic session");
	const char *name = luaL_checkstring(L, 1);
	std::string path;
	if (!KWMetaGame::TheKWMetaGameLogic().saveGlobalConquest(name, &path))
		return pushFail(L, "Failed to save Global Conquest session");
	lua_pushboolean(L, 1);
	lua_pushstring(L, path.c_str());
	return 2;
}

int lLoadSave(lua_State *L)
{
	if (!kwMetaAvailable())
		return pushFail(L, "Global Conquest not available");
	const char *name = luaL_checkstring(L, 1);
	if (!name || !*name)
		return pushFail(L, "Empty save name");
	KWMetaGame::TheKWMetaGameLogic().requestLoadGlobalConquest(name);
	lua_pushboolean(L, 1);
	return 1;
}

int lDeleteSave(lua_State *L)
{
	if (!kwMetaAvailable() || !TheGameState)
		return pushFail(L, "No save directory");
	std::string leaf = luaL_checkstring(L, 1);
	if (_strnicmp(leaf.c_str(), "KW_MG_", 6) != 0)
		leaf = "KW_MG_" + leaf;
	if (leaf.size() < 4 || _stricmp(leaf.c_str() + leaf.size() - 4, ".sav") != 0)
		leaf += ".sav";
#ifdef _WIN32
	if (!DeleteFileA(TheGameState->getFilePathInSaveDirectory(AsciiString(leaf.c_str())).str()))
		return pushFail(L, "Could not delete save file");
#endif
	lua_pushboolean(L, 1);
	return 1;
}

void pushChoiceCategory(lua_State *L, const char *fieldName, const std::vector<KWMetaGame::StrikeForceChoiceUnit> &units)
{
	lua_createtable(L, static_cast<int>(units.size()), 0);
	for (size_t i = 0; i < units.size(); ++i)
	{
		const auto &u = units[i];
		lua_createtable(L, 0, 8);
		setStr(L, "objectName", u.objectName.c_str());
		const std::string disp = !u.displayNameKey.empty()
			? localizeKeyOrFallback(u.displayNameKey, resolveGameObjectDisplayName(u.objectName))
			: resolveGameObjectDisplayName(u.objectName);
		setStr(L, "displayName", disp.c_str());
		setInt(L, "cost", u.cost);
		setInt(L, "tier", u.tier);
		setInt(L, "maximum", u.maximum);
		setInt(L, "popCount", u.popCount);
		setStr(L, "buttonImage", u.buttonImage.c_str());
		const std::string desc = localizeKeyOrFallback(u.descriptionKey, "");
		setStr(L, "description", desc.c_str());
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, fieldName);
}

int lBuildTemplate(lua_State *L)
{
	using namespace KWMetaGame;
	ensureLoaded();
	int sub = SUBFACTION_GDI;
	if (lua_isnumber(L, 1))
		sub = static_cast<int>(lua_tointeger(L, 1));
	else if (lua_isstring(L, 1))
	{
		const int p = subfactionFromString(lua_tostring(L, 1));
		if (p >= 0) sub = p;
	}
	const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(sub);
	if (!bt || !bt->valid)
	{
		lua_pushnil(L);
		return 1;
	}

	lua_createtable(L, 0, 6);
	setInt(L, "subfaction", bt->subfaction);
	setStr(L, "side", subfactionSideName(bt->subfaction));
	setInt(L, "maxPopulation", bt->maxPop);

	lua_createtable(L, 4, 0);
	for (int i = 0; i < 4; ++i)
	{
		lua_pushinteger(L, bt->tierCost[i]);
		lua_rawseti(L, -2, i + 1);
	}
	lua_setfield(L, -2, "tierCost");

	lua_createtable(L, 0, 4);
	pushChoiceCategory(L, "support", bt->support);
	pushChoiceCategory(L, "infantry", bt->infantry);
	pushChoiceCategory(L, "vehicles", bt->vehicles);
	pushChoiceCategory(L, "aircraft", bt->aircraft);
	lua_setfield(L, -2, "categories");
	return 1;
}

void pushStrikeForceSpecTable(lua_State *L, const KWMetaGame::StrikeForceTemplateSpec &t)
{
	using namespace KWMetaGame;
	const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(t.subfaction);
	lua_createtable(L, 0, 11);
	setStr(L, "id", t.id.c_str());
	const std::string wName = wideToUtf8Str(t.wideName);
	const std::string disp = !wName.empty() ? localizeKeyOrFallback(wName, wName) : localizeKeyOrFallback(t.id, t.id);
	setStr(L, "name", disp.c_str());
	setInt(L, "subfaction", t.subfaction);
	setBoolean(L, "isCustom", t.isCustom);
	setInt(L, "requiredTier", t.computeRequiredTier(bt));
	setInt(L, "weightClass", t.computeWeightClass(bt));
	setInt(L, "totalCost", t.computeTotalCost(bt));
	setInt(L, "popCount", t.computePopCount(bt));
	setInt(L, "unitCount", t.totalUnitCount());
	setBoolean(L, "hasBuilder", t.hasBuilderUnit());

	lua_createtable(L, static_cast<int>(t.elements.size()), 0);
	for (size_t i = 0; i < t.elements.size(); ++i)
	{
		const StrikeForceElementSpec &el = t.elements[i];
		const std::string uName = el.objectName.empty() ? resolveWeakObjectName(el.objectHash) : el.objectName;
		lua_createtable(L, 0, 4);
		setStr(L, "objectName", uName.c_str());
		setStr(L, "displayName", resolveGameObjectDisplayName(uName).c_str());
		setInt(L, "count", el.count);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	lua_setfield(L, -2, "elements");
}

int lStrikeForceTemplates(lua_State *L)
{
	using namespace KWMetaGame;
	ensureLoaded();
	int sub = SUBFACTION_GDI;
	if (lua_isnumber(L, 1))
		sub = static_cast<int>(lua_tointeger(L, 1));
	else if (lua_isstring(L, 1))
	{
		const int p = subfactionFromString(lua_tostring(L, 1));
		if (p >= 0) sub = p;
	}
	const bool incPre = lua_isnoneornil(L, 2) ? true : (lua_toboolean(L, 2) != 0);
	const bool incCus = lua_isnoneornil(L, 3) ? true : (lua_toboolean(L, 3) != 0);
	const std::vector<StrikeForceTemplateSpec> list = strikeForceTemplatesForSubfaction(sub, incPre, incCus);
	lua_createtable(L, static_cast<int>(list.size()), 0);
	for (size_t i = 0; i < list.size(); ++i)
	{
		pushStrikeForceSpecTable(L, list[i]);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

int lSaveCustomStrikeForce(lua_State *L)
{
	using namespace KWMetaGame;
	if (!kwMetaAvailable())
		return pushFail(L, "Global Conquest not available");
	ensureLoaded();
	luaL_checktype(L, 1, LUA_TTABLE);

	StrikeForceTemplateSpec tmpl;
	tmpl.isCustom = true;
	tmpl.flags = 1;

	lua_getfield(L, 1, "subfaction");
	if (lua_isnumber(L, -1))
		tmpl.subfaction = std::max(0, std::min(SUBFACTION_COUNT - 1, static_cast<int>(lua_tointeger(L, -1))));
	else if (lua_isstring(L, -1))
	{
		const int p = subfactionFromString(lua_tostring(L, -1));
		if (p >= 0) tmpl.subfaction = p;
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "name");
	const char *nm = lua_tostring(L, -1);
	if (!nm || !*nm)
	{
		lua_pop(L, 1);
		return pushFail(L, "Strike Force name cannot be empty");
	}
	tmpl.id = nm;
	tmpl.wideName = utf8ToWideStr(nm);
	lua_pop(L, 1);

	lua_getfield(L, 1, "elements");
	if (lua_istable(L, -1))
	{
		const size_t n = static_cast<size_t>(lua_rawlen(L, -1));
		for (size_t i = 1; i <= n; ++i)
		{
			if (lua_rawgeti(L, -1, static_cast<lua_Integer>(i)) == LUA_TTABLE)
			{
				lua_getfield(L, -1, "objectName");
				const char *on = lua_tostring(L, -1);
				std::string objStr = on ? on : "";
				lua_pop(L, 1);

				lua_getfield(L, -1, "count");
				const int cnt = static_cast<int>(luaL_optinteger(L, -1, 1));
				lua_pop(L, 1);

				if (!objStr.empty() && cnt > 0)
				{
					StrikeForceElementSpec el;
					el.objectName = objStr;
					el.objectHash = Sage::hash(objStr.c_str());
					el.count = cnt;
					tmpl.elements.push_back(std::move(el));
				}
			}
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);

	std::string err;
	if (!saveCustomStrikeForceTemplate(tmpl, err))
		return pushFail(L, err.c_str());
	lua_pushboolean(L, 1);
	return 1;
}

int lDeleteCustomStrikeForce(lua_State *L)
{
	using namespace KWMetaGame;
	if (!kwMetaAvailable())
		return pushFail(L, "Global Conquest not available");
	ensureLoaded();
	int sub = SUBFACTION_GDI;
	if (lua_isnumber(L, 1))
		sub = static_cast<int>(lua_tointeger(L, 1));
	else if (lua_isstring(L, 1))
	{
		const int p = subfactionFromString(lua_tostring(L, 1));
		if (p >= 0) sub = p;
	}
	const char *id = luaL_checkstring(L, 2);
	if (!deleteCustomStrikeForceTemplate(sub, id))
		return pushFail(L, "Custom Strike Force not found");
	lua_pushboolean(L, 1);
	return 1;
}

int lWorldState(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
	{
		lua_pushnil(L);
		return 1;
	}

	const StaticDataSpec &sd = staticData();
	lua_createtable(L, 0, 16);
	setInt(L, "turn", mg.currentTurn());
	setInt(L, "phase", static_cast<int>(mg.currentPhase()));
	setStr(L, "phaseName", phaseDisplayName(mg.currentPhase()));
	setInt(L, "actMode", mg.actMode());
	setInt(L, "victoryConditionMode", mg.victoryConditionMode());
	setBoolean(L, "gameOver", mg.isGameOver());
	setInt(L, "winningSlot", mg.winningSlot());
	setStr(L, "victoryReason", mg.victoryReason().c_str());
	setInt(L, "localSlot", mg.localHumanSlot());
	setNum(L, "citiesAtFullUnrestPct", mg.computeCitiesAtFullUnrestFraction() * 100.0);
	setNum(L, "gdiVictoryTargetPct", sd.gdiPercentOfWorldOwned * 100.0);
	setNum(L, "nodVictoryTargetPct", sd.nodPercentOfCitiesAt100Unrest * 100.0);
	setInt(L, "scrinVictoryTargetTowers", static_cast<int>(sd.alienNumberOfTowersOwned));

	// Players table
	lua_createtable(L, MAX_MG_PLAYERS, 0);
	int pOut = 0;
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		const MetaGamePlayerState *ps = mg.player(s);
		if (!ps)
			continue;
		int baseCnt = 0, sfCnt = 0;
		for (const MetaBaseState &b : mg.bases())
			if (b.ownerSlot == s && !b.isDecoy) ++baseCnt;
		for (const MetaStrikeForceState &sf : mg.strikeForces())
			if (sf.ownerSlot == s && sf.aliveUnitCount() > 0) ++sfCnt;

		lua_createtable(L, 0, 20);
		setInt(L, "slot", s);
		setBoolean(L, "active", ps->active);
		setBoolean(L, "isHuman", ps->isHuman);
		setBoolean(L, "isEliminated", ps->isEliminated);
		setStr(L, "name", ps->playerName.str());
		setInt(L, "subfaction", ps->subfaction);
		setStr(L, "side", subfactionSideName(ps->subfaction));
		const std::string fLbl = localizeKeyOrFallback(subfactionDisplayNameKey(ps->subfaction), subfactionReadableFallback(ps->subfaction));
		setStr(L, "factionLabel", fLbl.c_str());
		setInt(L, "parentFaction", static_cast<int>(ps->parentFaction));
		setInt(L, "tiberium", ps->tiberium);
		setInt(L, "maxTiberium", ps->maxTiberium);
		setInt(L, "reservedTiberium", ps->reservedTiberium);
		setInt(L, "availableTiberium", ps->availableTiberium());
		setInt(L, "lastTurnIncome", ps->lastTurnIncome);
		setInt(L, "freeTiberiumPerTurn", ps->freeTiberiumPerTurn);
		setInt(L, "alienTowersCount", mg.countAlienTowersForSlot(s));
		setNum(L, "worldOwnershipPct", mg.computeWorldOwnershipFraction(s) * 100.0);
		setInt(L, "citiesControlled", mg.countCitiesControlledBySlot(s));
		setInt(L, "tiberiumNodesControlled", mg.countTiberiumNodesControlledBySlot(s));
		setInt(L, "baseCount", baseCnt);
		setInt(L, "strikeForceCount", sfCnt);
		lua_rawseti(L, -2, ++pOut);
	}
	lua_setfield(L, -2, "players");

	// Lightweight strategic map objects snapshot for Strategic Radar & quick cycling
	lua_createtable(L, 0, 5);
	if (TheGameLogic)
	{
		lua_createtable(L, static_cast<int>(mg.bases().size()), 0);
		int bi = 0;
		for (const MetaBaseState &b : mg.bases())
		{
			if (const Object *o = TheGameLogic->findObjectByID(b.objectID))
			{
				lua_createtable(L, 0, 7);
				setInt(L, "id", b.objectID);
				setNum(L, "x", o->getPosition()->x);
				setNum(L, "y", o->getPosition()->y);
				setInt(L, "ownerSlot", b.ownerSlot);
				setInt(L, "subfaction", b.subfaction);
				setInt(L, "tier", b.tier);
				setStr(L, "name", b.customName.empty() ? subfactionBaseObjectName(b.subfaction) : b.customName.c_str());
				lua_rawseti(L, -2, ++bi);
			}
		}
		lua_setfield(L, -2, "bases");

		lua_createtable(L, static_cast<int>(mg.strikeForces().size()), 0);
		int si = 0;
		for (const MetaStrikeForceState &sf : mg.strikeForces())
		{
			if (sf.aliveUnitCount() <= 0) continue;
			if (const Object *o = TheGameLogic->findObjectByID(sf.objectID))
			{
				lua_createtable(L, 0, 9);
				setInt(L, "id", sf.objectID);
				setNum(L, "x", o->getPosition()->x);
				setNum(L, "y", o->getPosition()->y);
				setInt(L, "ownerSlot", sf.ownerSlot);
				setInt(L, "subfaction", sf.subfaction);
				setInt(L, "weightClass", sf.weightClass);
				setInt(L, "moveMode", static_cast<int>(sf.moveMode));
				setNum(L, "targetX", sf.moveTargetPos.x);
				setNum(L, "targetY", sf.moveTargetPos.y);
				setStr(L, "name", sf.customName.c_str());
				lua_rawseti(L, -2, ++si);
			}
		}
		lua_setfield(L, -2, "strikeForces");

		lua_createtable(L, static_cast<int>(mg.cityObjectIDs().size()), 0);
		int ci = 0;
		for (ObjectID cid : mg.cityObjectIDs())
		{
			const Object *o = TheGameLogic->findObjectByID(cid);
			const KWMetaCityBody *cb = KWMetaCityBody::of(o);
			if (o && cb)
			{
				lua_createtable(L, 0, 6);
				setInt(L, "id", cid);
				setNum(L, "x", o->getPosition()->x);
				setNum(L, "y", o->getPosition()->y);
				setNum(L, "populationPct", cb->getPopulationFraction() * 100.0);
				setNum(L, "unrestPct", cb->getUnrestFraction() * 100.0);
				setStr(L, "name", o->getName().isNotEmpty() ? o->getName().str() : "City");
				lua_rawseti(L, -2, ++ci);
			}
		}
		lua_setfield(L, -2, "cities");

		lua_createtable(L, static_cast<int>(mg.tiberiumNodeObjectIDs().size()), 0);
		int ti = 0;
		for (ObjectID tid : mg.tiberiumNodeObjectIDs())
		{
			const Object *o = TheGameLogic->findObjectByID(tid);
			const KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(o);
			if (o && tb)
			{
				lua_createtable(L, 0, 4);
				setInt(L, "id", tid);
				setNum(L, "x", o->getPosition()->x);
				setNum(L, "y", o->getPosition()->y);
				setNum(L, "amountPct", tb->getTiberiumFraction() * 100.0);
				lua_rawseti(L, -2, ++ti);
			}
		}
		lua_setfield(L, -2, "tiberiumNodes");

		lua_createtable(L, static_cast<int>(mg.alienTowerObjectIDs().size()), 0);
		int wi = 0;
		for (ObjectID wid : mg.alienTowerObjectIDs())
		{
			if (const Object *o = TheGameLogic->findObjectByID(wid))
			{
				lua_createtable(L, 0, 4);
				setInt(L, "id", wid);
				setNum(L, "x", o->getPosition()->x);
				setNum(L, "y", o->getPosition()->y);
				setInt(L, "ownerSlot", mg.slotForEnginePlayer(o->getControllingPlayer()));
				lua_rawseti(L, -2, ++wi);
			}
		}
		lua_setfield(L, -2, "alienTowers");
	}
	lua_setfield(L, -2, "mapObjects");
	return 1;
}

int lInspectObject(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
	{
		lua_pushnil(L);
		return 1;
	}
	Object *obj = resolveInspectedObject(L, 1);
	if (!obj || obj->isEffectivelyDead())
	{
		lua_pushnil(L);
		return 1;
	}

	const int localSlot = mg.localHumanSlot();
	const MetaGamePlayerState *localPs = mg.player(localSlot);

	if (const MetaBaseState *b = mg.findBase(obj->getID()))
	{
		lua_createtable(L, 0, 18);
		setStr(L, "kind", "base");
		setInt(L, "id", b->objectID);
		setNum(L, "x", obj->getPosition()->x);
		setNum(L, "y", obj->getPosition()->y);
		setInt(L, "ownerSlot", b->ownerSlot);
		setBoolean(L, "isLocal", b->ownerSlot == localSlot);
		setInt(L, "subfaction", b->subfaction);
		setStr(L, "side", subfactionSideName(b->subfaction));
		setStr(L, "name", b->customName.empty() ? subfactionBaseObjectName(b->subfaction) : b->customName.c_str());
		setInt(L, "tier", b->tier);
		setInt(L, "queuedTier", b->queuedTier);
		setBoolean(L, "hasPower", b->hasPower);
		setBoolean(L, "queuedPower", b->queuedPower);
		setBoolean(L, "hasDefenses", b->hasDefenses);
		setBoolean(L, "queuedDefenses", b->queuedDefenses);
		setInt(L, "disabledTurns", b->disabledTurns);
		setInt(L, "plagueTurns", b->plagueTurns);
		setInt(L, "stealthTurns", b->stealthFieldTurns);
		setBoolean(L, "isDecoy", b->isDecoy);
		const KWMetaBaseBody *bb = KWMetaBaseBody::of(obj);
		setNum(L, "influenceRadius", bb ? bb->getInfluenceRadiusForTier(b->tier) : 100.0);

		const MetaGamePlayerState *ownerPs = mg.player(b->ownerSlot);
		lua_createtable(L, 5, 0);
		for (int s = 0; s < 5; ++s)
		{
			lua_createtable(L, 0, 7);
			setInt(L, "slot", s);
			const std::string &stObj = b->stratBuildingObjects[s];
			setStr(L, "objectName", stObj.c_str());
			setStr(L, "displayName", resolveGameObjectDisplayName(stObj).c_str());
			setInt(L, "cost", mg.computeOperationCost(MGOP_CONSTRUCT_STRATEGIC_BUILDING, b->subfaction, b->objectID, nullptr, s));
			setBoolean(L, "built", (b->stratBuildingMask & (1u << s)) != 0);
			setBoolean(L, "queued", (b->queuedStratMask & (1u << s)) != 0);
			setBoolean(L, "restricted", ownerPs && ((ownerPs->disallowedStratBuildingMask & (1u << s)) != 0));
			lua_rawseti(L, -2, s + 1);
		}
		lua_setfield(L, -2, "stratBuildings");

		const std::vector<StrikeForceTemplateSpec> buildables = mg.availableBuildableStrikeForces(b->subfaction, b->tier);
		lua_createtable(L, static_cast<int>(buildables.size()), 0);
		for (size_t i = 0; i < buildables.size(); ++i)
		{
			pushStrikeForceSpecTable(L, buildables[i]);
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "buildableStrikeForces");
		return 1;
	}

	if (const MetaStrikeForceState *sf = mg.findStrikeForce(obj->getID()))
	{
		lua_createtable(L, 0, 20);
		setStr(L, "kind", "strikeforce");
		setInt(L, "id", sf->objectID);
		setNum(L, "x", obj->getPosition()->x);
		setNum(L, "y", obj->getPosition()->y);
		setInt(L, "ownerSlot", sf->ownerSlot);
		setBoolean(L, "isLocal", sf->ownerSlot == localSlot);
		setInt(L, "subfaction", sf->subfaction);
		setStr(L, "side", subfactionSideName(sf->subfaction));
		setStr(L, "name", sf->customName.c_str());
		setStr(L, "templateId", sf->templateId.c_str());
		setInt(L, "weightClass", sf->weightClass);
		setInt(L, "moveMode", static_cast<int>(sf->moveMode));
		setNum(L, "targetX", sf->moveTargetPos.x);
		setNum(L, "targetY", sf->moveTargetPos.y);
		setInt(L, "aliveUnits", sf->aliveUnitCount());
		setInt(L, "totalUnits", static_cast<int>(sf->units.size()));
		setNum(L, "avgHealthPct", sf->averageHealthFraction() * 100.0);
		setInt(L, "currentValue", sf->currentTotalValue());
		setInt(L, "maxValue", sf->maxTotalValue());
		setBoolean(L, "hasBuilder", sf->hasAliveBuilderUnit());
		setBoolean(L, "loneWolf", sf->loneWolfUpgrade);
		setInt(L, "stealthTurns", sf->stealthTurns);
		setInt(L, "phaseTurns", sf->phaseFieldTurns);
		setInt(L, "plagueTurns", sf->plagueTurns);
		setInt(L, "disabledTurns", sf->disabledTurns);
		setInt(L, "engagedBattleUid", sf->engagedBattleUid);

		lua_createtable(L, static_cast<int>(sf->units.size()), 0);
		for (size_t i = 0; i < sf->units.size(); ++i)
		{
			const MetaStrikeForceUnitEntry &u = sf->units[i];
			lua_createtable(L, 0, 7);
			setStr(L, "objectName", u.objectName.c_str());
			setStr(L, "displayName", resolveGameObjectDisplayName(u.objectName).c_str());
			setNum(L, "healthPct", u.healthFraction * 100.0);
			setInt(L, "veterancy", u.veterancy);
			setInt(L, "cost", u.maxCost);
			setBoolean(L, "isAircraft", u.isAircraft);
			setBoolean(L, "isBuilder", u.isBuilder);
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "units");
		return 1;
	}

	if (const KWMetaCityBody *cb = KWMetaCityBody::of(obj))
	{
		lua_createtable(L, 0, 11);
		setStr(L, "kind", "city");
		setInt(L, "id", obj->getID());
		setNum(L, "x", obj->getPosition()->x);
		setNum(L, "y", obj->getPosition()->y);
		setStr(L, "name", obj->getName().isNotEmpty() ? obj->getName().str() : "City");
		setNum(L, "population", cb->getPopulation());
		setNum(L, "maxPopulation", cb->getMaxPopulation());
		setNum(L, "populationPct", cb->getPopulationFraction() * 100.0);
		setNum(L, "unrest", cb->getUnrest());
		setNum(L, "maxUnrest", cb->getMaxUnrest());
		setNum(L, "unrestPct", cb->getUnrestFraction() * 100.0);
		setInt(L, "controlMask", static_cast<int>(cb->getControllingParentFactionMask()));
		setInt(L, "incomeForLocal", localPs ? cb->computeTurnIncomeForSubfaction(localPs->subfaction) : 0);
		return 1;
	}

	if (const KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(obj))
	{
		lua_createtable(L, 0, 9);
		setStr(L, "kind", "tiberium");
		setInt(L, "id", obj->getID());
		setNum(L, "x", obj->getPosition()->x);
		setNum(L, "y", obj->getPosition()->y);
		setStr(L, "name", obj->getName().isNotEmpty() ? obj->getName().str() : "Tiberium Field");
		setNum(L, "amount", tb->getTiberiumAmount());
		setNum(L, "maxAmount", tb->getMaxTiberiumAmount());
		setNum(L, "amountPct", tb->getTiberiumFraction() * 100.0);
		setInt(L, "zone", mg.classifyTiberiumZone(*obj->getPosition()));
		setInt(L, "controlMask", static_cast<int>(tb->getControllingParentFactionMask()));
		return 1;
	}

	lua_createtable(L, 0, 5);
	setStr(L, "kind", "other");
	setInt(L, "id", obj->getID());
	setNum(L, "x", obj->getPosition()->x);
	setNum(L, "y", obj->getPosition()->y);
	setStr(L, "name", obj->getName().isNotEmpty() ? obj->getName().str()
		: (obj->getTemplate() ? obj->getTemplate()->getName().str() : "Object"));
	return 1;
}

int lAvailableOps(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	lua_newtable(L);
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return 1;

	const int localSlot = mg.localHumanSlot();
	const MetaGamePlayerState *ps = mg.player(localSlot);
	if (!ps)
		return 1;

	Object *obj = resolveInspectedObject(L, 1);
	const ObjectID srcID = obj ? obj->getID() : INVALID_ID;
	const Coord3D pos = obj ? *obj->getPosition() : Coord3D{0.0f, 0.0f, 0.0f};
	const MetaBaseState *base = srcID != INVALID_ID ? mg.findBase(srcID) : nullptr;
	const MetaStrikeForceState *sf = srcID != INVALID_ID ? mg.findStrikeForce(srcID) : nullptr;

	std::vector<std::pair<int, const char *> > candidates;
	if (base && base->ownerSlot == localSlot)
	{
		candidates.push_back({ MGOP_BUILD_STRIKEFORCE, "base" });
		if (base->tier == 1 && base->queuedTier == 0)
			candidates.push_back({ MGOP_UPGRADE_BASE_TIER_2, "base" });
		if (base->tier == 2 && base->queuedTier == 0)
			candidates.push_back({ MGOP_UPGRADE_BASE_TIER_3, "base" });
		if (!base->hasPower && !base->queuedPower)
			candidates.push_back({ MGOP_UPGRADE_BASE_EXTRA_POWER, "base" });
		if (!base->hasDefenses && !base->queuedDefenses)
			candidates.push_back({ MGOP_UPGRADE_BASE_DEFENSES, "base" });
		if (base->disabledTurns > 0 || base->plagueTurns > 0)
			candidates.push_back({ MGOP_REPAIR_BASE, "base" });
		candidates.push_back({ MGOP_DECOMMISSION_BASE, "base" });
	}
	else if (sf && sf->ownerSlot == localSlot)
	{
		candidates.push_back({ MGOP_MOVE_STRIKE_FORCE, "move" });
		candidates.push_back({ MGOP_PATROL_STRIKE_FORCE, "move" });
		candidates.push_back({ MGOP_INTERCEPT_STRIKE_FORCE, "move" });
		candidates.push_back({ MGOP_NAVAL_MOVE, "move" });
		if (ps->parentFaction == PARENT_FACTION_GDI || ps->parentFaction == PARENT_FACTION_NOD)
			candidates.push_back({ MGOP_AIRLIFT, "move" });
		if (ps->parentFaction == PARENT_FACTION_ALIEN)
			candidates.push_back({ MGOP_WORMHOLE_MOVE, "move" });
		if (sf->hasAliveBuilderUnit())
			candidates.push_back({ MGOP_CONSTRUCT_NEW_TIER_1_BASE, "strikeforce" });
		if (sf->averageHealthFraction() < 0.999f || sf->plagueTurns > 0)
			candidates.push_back({ MGOP_RESUPPLY_STRIKE_FORCE, "strikeforce" });
		if (!sf->loneWolfUpgrade)
			candidates.push_back({ MGOP_UPGRADE_STRIKE_FORCE, "strikeforce" });
		candidates.push_back({ MGOP_DECOMMISSION_STRIKE_FORCE, "strikeforce" });
	}

	// Factional Strategic Powers for local player's parent faction
	if (ps->parentFaction == PARENT_FACTION_GDI)
	{
		static const int kGdiPowers[] = {
			MGOP_GDI_POWER_ION_BLAST, MGOP_GDI_POWER_FIRESTORM_GENERATOR, MGOP_GDI_POWER_FIREHAWK_RAID,
			MGOP_GDI_POWER_COMMANDO_STRIKE, MGOP_GDI_POWER_SPECIAL_FORCES, MGOP_GDI_POWER_MEDIA_BLITZ,
			MGOP_GDI_POWER_REFUGEE_AID, MGOP_GDI_POWER_SONIC_AGITATION, MGOP_GDI_POWER_ZOCOM_INFILTRATION,
			MGOP_GDI_POWER_SKY_SENTRY, MGOP_GDI_POWER_STATE_OF_EMERGENCY
		};
		for (int p : kGdiPowers) candidates.push_back({ p, "power" });
	}
	else if (ps->parentFaction == PARENT_FACTION_NOD)
	{
		static const int kNodPowers[] = {
			MGOP_NOD_POWER_NUCLEAR_MISSILE, MGOP_NOD_POWER_RAISE_INSURRECTION, MGOP_NOD_POWER_FRIENDS_OF_NOD,
			MGOP_NOD_POWER_THE_FURY_OF_NOD, MGOP_NOD_POWER_BLACK_HAND, MGOP_NOD_POWER_MARKED_OF_KANE,
			MGOP_NOD_POWER_KANE_LIVES, MGOP_NOD_POWER_STEALTH_FIELD, MGOP_NOD_POWER_VERTIGO_STRIKE,
			MGOP_NOD_POWER_SABOTAGE, MGOP_NOD_POWER_TRAITOR, MGOP_NOD_POWER_DECOY_BASE,
			MGOP_NOD_POWER_BOOBY_TRAPS, MGOP_NOD_POWER_TIBERIUM_PRODUCTION_SURGE
		};
		for (int p : kNodPowers) candidates.push_back({ p, "power" });
	}
	else if (ps->parentFaction == PARENT_FACTION_ALIEN)
	{
		static const int kScrinPowers[] = {
			MGOP_SCRIN_POWER_RIFT_GENERATOR, MGOP_SCRIN_POWER_BUILD_TOWER, MGOP_SCRIN_POWER_WORMHOLE,
			MGOP_SCRIN_POWER_ALIEN_PLAGUE, MGOP_SCRIN_POWER_ERADICATE, MGOP_SCRIN_POWER_ICHOR_INJECTION,
			MGOP_SCRIN_POWER_ION_SUPERSTORM, MGOP_SCRIN_POWER_PHASE_FIELD, MGOP_SCRIN_POWER_DROPSHIP,
			MGOP_SCRIN_POWER_INFESTATION, MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT
		};
		for (int p : kScrinPowers) candidates.push_back({ p, "power" });
	}

	lua_Integer outIdx = 0;
	for (const auto &cand : candidates)
	{
		const int opId = cand.first;
		const OperationInfoSpec *info = operationInfo(opId);
		const int cost = mg.computeOperationCost(opId, ps->subfaction, srcID);
		if (cost > 1000000000)
			continue; // Subfaction cannot use this power (cost >= 2147483647 sentinel)
		std::string why;
		const bool canCast = mg.canEnqueueOperation(localSlot, opId, srcID, INVALID_ID, pos, nullptr, -1, &why);

		lua_createtable(L, 0, 9);
		setInt(L, "opId", opId);
		const std::string title = (info && !info->nameKey.empty())
			? localizeKeyOrFallback(info->nameKey, opReadableName(opId))
			: std::string(opReadableName(opId));
		setStr(L, "name", title.c_str());
		setStr(L, "category", cand.second);
		setInt(L, "cost", cost);
		setBoolean(L, "canCast", canCast);
		setStr(L, "why", why.c_str());
		setInt(L, "turnsToComplete", info ? static_cast<int>(info->turnsToComplete) : 0);
		setInt(L, "cooldown", info ? static_cast<int>(info->turnsToCoolDown) : 0);
		setStr(L, "targetMode", opTargetMode(opId));
		lua_rawseti(L, -2, ++outIdx);
	}
	return 1;
}

int lEnqueueOp(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return pushFail(L, "Not in strategic mode");
	luaL_checktype(L, 1, LUA_TTABLE);

	lua_getfield(L, 1, "opId");
	const int opId = static_cast<int>(luaL_checkinteger(L, -1));
	lua_pop(L, 1);

	lua_getfield(L, 1, "ownerSlot");
	const int ownerSlot = lua_isnil(L, -1) ? mg.localHumanSlot() : static_cast<int>(lua_tointeger(L, -1));
	lua_pop(L, 1);

	lua_getfield(L, 1, "sourceId");
	const ObjectID srcId = lua_isnil(L, -1) ? INVALID_ID : static_cast<ObjectID>(lua_tointeger(L, -1));
	lua_pop(L, 1);

	lua_getfield(L, 1, "targetId");
	const ObjectID dstId = lua_isnil(L, -1) ? INVALID_ID : static_cast<ObjectID>(lua_tointeger(L, -1));
	lua_pop(L, 1);

	Coord3D targetPos = {0.0f, 0.0f, 0.0f};
	if (TheGameLogic && dstId != INVALID_ID)
		if (const Object *to = TheGameLogic->findObjectByID(dstId))
			targetPos = *to->getPosition();
	else if (TheGameLogic && srcId != INVALID_ID)
		if (const Object *so = TheGameLogic->findObjectByID(srcId))
			targetPos = *so->getPosition();

	lua_getfield(L, 1, "x");
	if (lua_isnumber(L, -1)) targetPos.x = static_cast<float>(lua_tonumber(L, -1));
	lua_pop(L, 1);
	lua_getfield(L, 1, "y");
	if (lua_isnumber(L, -1)) targetPos.y = static_cast<float>(lua_tonumber(L, -1));
	lua_pop(L, 1);

	bool hasSec = false;
	Coord3D secPos = targetPos;
	lua_getfield(L, 1, "x2");
	if (lua_isnumber(L, -1)) { secPos.x = static_cast<float>(lua_tonumber(L, -1)); hasSec = true; }
	lua_pop(L, 1);
	lua_getfield(L, 1, "y2");
	if (lua_isnumber(L, -1)) { secPos.y = static_cast<float>(lua_tonumber(L, -1)); hasSec = true; }
	lua_pop(L, 1);

	lua_getfield(L, 1, "templateId");
	const std::string tmplId = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
	lua_pop(L, 1);

	lua_getfield(L, 1, "stratSlot");
	const int stratSlot = lua_isnil(L, -1) ? -1 : static_cast<int>(lua_tointeger(L, -1));
	lua_pop(L, 1);

	lua_getfield(L, 1, "customName");
	const std::string customName = lua_isstring(L, -1) ? lua_tostring(L, -1) : "";
	lua_pop(L, 1);

	std::string why;
	if (!mg.canEnqueueOperation(ownerSlot, opId, srcId, dstId, targetPos,
		tmplId.empty() ? nullptr : tmplId.c_str(), stratSlot, &why))
	{
		return pushFail(L, why.c_str());
	}

	const int uid = mg.enqueueOperation(ownerSlot, opId, srcId, dstId, targetPos,
		hasSec ? &secPos : nullptr,
		tmplId.empty() ? nullptr : tmplId.c_str(),
		stratSlot,
		customName.empty() ? nullptr : customName.c_str());
	if (uid <= 0)
		return pushFail(L, "Operation could not be queued");
	lua_pushinteger(L, uid);
	return 1;
}

int lCancelOp(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return pushFail(L, "Not in strategic mode");
	const int uid = static_cast<int>(luaL_checkinteger(L, 1));
	const bool ok = mg.cancelPendingOperation(uid, mg.localHumanSlot());
	lua_pushboolean(L, ok ? 1 : 0);
	return 1;
}

int lPendingOps(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	lua_newtable(L);
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return 1;
	const int localSlot = mg.localHumanSlot();
	lua_Integer n = 0;
	for (const PendingOperation &op : mg.pendingOperations())
	{
		if (op.cancelled || op.executed || op.ownerSlot != localSlot)
			continue;
		lua_createtable(L, 0, 10);
		setInt(L, "uid", op.uid);
		setInt(L, "opId", op.opId);
		setStr(L, "name", opReadableName(op.opId));
		setInt(L, "sourceId", op.sourceObjectID);
		setInt(L, "targetId", op.targetObjectID);
		setNum(L, "x", op.targetPos.x);
		setNum(L, "y", op.targetPos.y);
		setInt(L, "turnsToComplete", op.turnsToComplete);
		setInt(L, "reservedCost", op.reservedCost);
		setStr(L, "templateId", op.templateId.c_str());
		setInt(L, "stratSlot", op.stratSlot);
		lua_rawseti(L, -2, ++n);
	}
	return 1;
}

int lEndTurn(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return pushFail(L, "Not in strategic mode");
	mg.commitEndOperationsPhase(mg.localHumanSlot());
	lua_pushboolean(L, 1);
	return 1;
}

int lBattles(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	lua_newtable(L);
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return 1;

	lua_Integer bi = 0;
	for (const MetaBattleState &b : mg.battles())
	{
		lua_createtable(L, 0, 12);
		setInt(L, "uid", b.uid);
		setNum(L, "x", b.position.x);
		setNum(L, "y", b.position.y);
		setStr(L, "mapZone", b.mapZoneName.c_str());
		setInt(L, "tiberiumZone", b.tiberiumZone);
		setStr(L, "arenaMap", b.arenaMapPath.c_str());
		setBoolean(L, "awaitingHumanChoice", b.awaitingHumanChoice);
		setBoolean(L, "autoResolving", b.autoResolving);
		setBoolean(L, "resolved", b.resolved);
		setInt(L, "restrictionMode", b.restrictionMode);
		setInt(L, "round", b.autoResolveRound);
		setInt(L, "winnerSlot", b.winnerOwnerSlot);

		lua_createtable(L, static_cast<int>(b.combatants.size()), 0);
		for (size_t i = 0; i < b.combatants.size(); ++i)
		{
			const MetaBattleCombatant &c = b.combatants[i];
			const MetaGamePlayerState *cps = mg.player(c.ownerSlot);
			int curVal = c.initialValue;
			double hpPct = 100.0;
			if (!c.isBase)
			{
				if (const MetaStrikeForceState *sf = mg.findStrikeForce(c.strategicObjectID))
				{
					curVal = sf->currentTotalValue();
					hpPct = sf->averageHealthFraction() * 100.0;
				}
				else
				{
					curVal = 0;
					hpPct = 0.0;
				}
			}
			else if (const Object *bo = TheGameLogic ? TheGameLogic->findObjectByID(c.strategicObjectID) : nullptr)
			{
				if (const BodyModuleInterface *bm = bo->getBodyModule())
					if (bm->getMaxHealth() > 0.0f)
						hpPct = (bm->getHealth() / bm->getMaxHealth()) * 100.0;
			}

			lua_createtable(L, 0, 10);
			setInt(L, "ownerSlot", c.ownerSlot);
			setInt(L, "subfaction", c.subfaction);
			setStr(L, "side", subfactionSideName(c.subfaction));
			setBoolean(L, "isHuman", cps && cps->isHuman);
			setBoolean(L, "isBase", c.isBase);
			setInt(L, "objectId", c.strategicObjectID);
			setStr(L, "name", c.displayName.c_str());
			setInt(L, "initialValue", c.initialValue);
			setInt(L, "currentValue", curVal);
			setNum(L, "healthPct", hpPct);
			setBoolean(L, "retreating", c.retreating);
			lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
		}
		lua_setfield(L, -2, "combatants");
		lua_rawseti(L, -2, ++bi);
	}
	return 1;
}

int lResolveBattle(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return pushFail(L, "Not in strategic mode");
	const int uid = static_cast<int>(luaL_checkinteger(L, 1));
	const char *mode = luaL_optstring(L, 2, "autoresolve");
	const MetaBattleState *b = mg.findBattle(uid);
	if (!b || b->resolved)
		return pushFail(L, "Battle not active");

	if (_stricmp(mode, "tactical") == 0)
	{
		if (b->restrictionMode == 1)
			return pushFail(L, "Mission requires Auto-Resolve for this battle");
		mg.requestTacticalArenaBattle(uid);
		lua_pushboolean(L, 1);
		return 1;
	}
	if (b->restrictionMode == 2)
		return pushFail(L, "Mission requires Real-Time Tactical Play for this battle");

	const bool instant = (_stricmp(mode, "instant") == 0);
	const bool ok = mg.startAutoResolveBattle(uid, instant);
	lua_pushboolean(L, ok ? 1 : 0);
	return 1;
}

int lRetreatBattle(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return pushFail(L, "Not in strategic mode");
	const int uid = static_cast<int>(luaL_checkinteger(L, 1));
	const bool ok = mg.requestAutoResolveRetreat(uid, mg.localHumanSlot());
	lua_pushboolean(L, ok ? 1 : 0);
	return 1;
}

int lFinishTacticalBattle(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	if (!kwMetaAvailable() || !mg.isTacticalBattleActive())
		return pushFail(L, "Not in a Global Conquest tactical battle");
	const int winner = lua_isnoneornil(L, 1) ? mg.battleTransition().humanStrategicSlot : static_cast<int>(lua_tointeger(L, 1));
	mg.requestFinishTacticalArena(winner);
	lua_pushboolean(L, 1);
	return 1;
}

int lSetDialogState(lua_State *L)
{
	if (!kwMetaAvailable())
		return 0;
	const int dlg = static_cast<int>(luaL_checkinteger(L, 1));
	const int st = static_cast<int>(luaL_checkinteger(L, 2));
	KWMetaGame::TheKWMetaGameLogic().setDialogState(dlg, st);
	lua_pushboolean(L, 1);
	return 1;
}

int lSetTargetingOp(lua_State *L)
{
	if (!kwMetaAvailable())
		return 0;
	const char *pw = lua_isnoneornil(L, 1) ? "" : lua_tostring(L, 1);
	const ObjectID src = lua_isnoneornil(L, 2) ? INVALID_ID : static_cast<ObjectID>(lua_tointeger(L, 2));
	KWMetaGame::TheKWMetaGameLogic().setActiveTargetingPower(pw, src);
	lua_pushboolean(L, 1);
	return 1;
}

int lEvents(lua_State *L)
{
	using namespace KWMetaGame;
	Logic &mg = TheKWMetaGameLogic();
	lua_newtable(L);
	if (!kwMetaAvailable() || !mg.isStrategicActive())
		return 1;
	const auto &evs = mg.eventNotes();
	for (size_t i = 0; i < evs.size(); ++i)
	{
		const StrategicEventNote &n = evs[i];
		lua_createtable(L, 0, 5);
		setInt(L, "turn", n.turn);
		setInt(L, "phase", static_cast<int>(n.phase));
		setInt(L, "ownerSlot", n.ownerSlot);
		setStr(L, "message", n.message.c_str());
		setNum(L, "x", n.position.x);
		setNum(L, "y", n.position.y);
		lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
	}
	return 1;
}

const luaL_Reg KW_META_FUNCTIONS[] = {
	{ "isAvailable", lIsAvailable },
	{ "isStrategic", lIsStrategic },
	{ "isTacticalBattle", lIsTacticalBattle },
	{ "tutorialSeen", lTutorialSeen },
	{ "setTutorialSeen", lSetTutorialSeen },
	{ "subfactions", lSubfactions },
	{ "lobbyState", lLobbyState },
	{ "configureLobby", lConfigureLobby },
	{ "startGlobalConquest", lStartGlobalConquest },
	{ "startActMap", lStartActMap },
	{ "listSaves", lListSaves },
	{ "saveGame", lSaveGame },
	{ "loadSave", lLoadSave },
	{ "deleteSave", lDeleteSave },
	{ "buildTemplate", lBuildTemplate },
	{ "strikeForceTemplates", lStrikeForceTemplates },
	{ "saveCustomStrikeForce", lSaveCustomStrikeForce },
	{ "deleteCustomStrikeForce", lDeleteCustomStrikeForce },
	{ "worldState", lWorldState },
	{ "inspectObject", lInspectObject },
	{ "availableOps", lAvailableOps },
	{ "enqueueOp", lEnqueueOp },
	{ "cancelOp", lCancelOp },
	{ "pendingOps", lPendingOps },
	{ "endTurn", lEndTurn },
	{ "battles", lBattles },
	{ "resolveBattle", lResolveBattle },
	{ "retreatBattle", lRetreatBattle },
	{ "finishTacticalBattle", lFinishTacticalBattle },
	{ "setDialogState", lSetDialogState },
	{ "setTargetingOp", lSetTargetingOp },
	{ "events", lEvents },
	{ nullptr, nullptr }
};

} // namespace

void registerSubtable(lua_State *L)
{
	lua_newtable(L);
	luaL_setfuncs(L, KW_META_FUNCTIONS, 0);
	lua_setfield(L, -2, "kwMeta");
}

void processDeferredTransitions()
{
	if (kwMetaAvailable())
		KWMetaGame::TheKWMetaGameLogic().processPendingTransitions();
}

} // namespace KWMetaGameAPI
