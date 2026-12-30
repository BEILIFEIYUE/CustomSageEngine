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
// KWMetaGameLogic.cpp -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// core strategic lifecycle, world grid, AOI & radial aura calculations
// (0x004EF5E6 / 0x004F10C5), Alien Tower capture/destroy (0x0050883F),
// 5-phase turn state machine (0x00513D76 / 0x0051BEC8), 4 victory conditions
// (0x005403EB / 0x004B721F..0x004B7326), and Snapshot / CRC serialization.
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/KWMetaGameLogic.h"

#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Game.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/KWMetaGameModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace KWMetaGame
{

namespace
{

std::string lowerStr(const char *s)
{
	std::string out = s ? s : "";
	for (char &c : out)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

float dist2DSq(const Coord3D &a, const Coord3D &b)
{
	const float dx = a.x - b.x;
	const float dy = a.y - b.y;
	return dx * dx + dy * dy;
}

float dist2D(const Coord3D &a, const Coord3D &b)
{
	return std::sqrt(dist2DSq(a, b));
}

bool isAlienTowerTemplateName(const char *tmplName)
{
	if (!tmplName || !*tmplName)
		return false;
	const std::string low = lowerStr(tmplName);
	return low.find("mg_alien_tower") != std::string::npos
		|| low.find("alienmetatower") != std::string::npos;
}

bool isBaseSpotTemplateName(const char *tmplName)
{
	if (!tmplName || !*tmplName)
		return false;
	std::string low = lowerStr(tmplName);
	if (low.compare(0, 3, "kw_") == 0)
		low.erase(0, 3);
	return low.compare(0, 4, "mge_") == 0 && low.size() >= 6;
}

int detectActModeFromMapName(const char *mapPath)
{
	const std::string low = lowerStr(mapPath);
	if (low.find("metagameworldact1") != std::string::npos) return 1;
	if (low.find("metagameworldact2") != std::string::npos) return 2;
	if (low.find("metagameworldact3") != std::string::npos) return 3;
	return 0;
}

} // namespace

Logic &TheKWMetaGameLogic()
{
	static Logic s_instance;
	return s_instance;
}

Logic::Logic()
{
	configureDefaultFreeplayLobby(SUBFACTION_GDI);
}

Logic::~Logic() = default;

void Logic::configureDefaultFreeplayLobby(int humanSubfaction)
{
	m_lobby = LobbySetupConfig();
	m_lobby.mapPath = "data\\maps\\official\\metagameworld\\metagameworld.map";
	m_lobby.actMode = 0;
	m_lobby.victoryConditionMode = 0;

	const ParentFaction humanParent = parentFactionOf(humanSubfaction);
	int slotIdx = 0;
	m_lobby.slots[slotIdx].occupied = true;
	m_lobby.slots[slotIdx].isHuman = true;
	m_lobby.slots[slotIdx].subfaction = (humanSubfaction >= 0 && humanSubfaction < SUBFACTION_COUNT) ? humanSubfaction : SUBFACTION_GDI;
	++slotIdx;

	const int defaults[3] = { SUBFACTION_GDI, SUBFACTION_NOD, SUBFACTION_ALIEN };
	for (int d : defaults)
	{
		if (parentFactionOf(d) == humanParent)
			continue;
		if (slotIdx < 3)
		{
			m_lobby.slots[slotIdx].occupied = true;
			m_lobby.slots[slotIdx].isHuman = false;
			m_lobby.slots[slotIdx].subfaction = d;
			m_lobby.slots[slotIdx].aiDifficulty = 1;
			++slotIdx;
		}
	}
}

void Logic::configureActCampaignLobby(int actNumber)
{
	m_lobby = LobbySetupConfig();
	m_lobby.pendingLaunch = true;
	m_lobby.actMode = std::max(1, std::min(3, actNumber));
	if (m_lobby.actMode == 1)
	{
		m_lobby.mapPath = "data\\maps\\official\\metagameworldact1\\metagameworldact1.map";
		m_lobby.slots[0] = { true, true, SUBFACTION_GDI, 1, 0, 0 };
		m_lobby.slots[1] = { true, false, SUBFACTION_NOD, 1, 0, 0 };
	}
	else if (m_lobby.actMode == 2)
	{
		m_lobby.mapPath = "data\\maps\\official\\metagameworldact2\\metagameworldact2.map";
		m_lobby.slots[0] = { true, true, SUBFACTION_NOD, 1, 0, 0 };
		m_lobby.slots[1] = { true, false, SUBFACTION_GDI, 1, 0, 0 };
		m_lobby.slots[2] = { true, false, SUBFACTION_ZOCOM, 1, 0, 0 };
	}
	else
	{
		m_lobby.mapPath = "data\\maps\\official\\metagameworldact3\\metagameworldact3.map";
		m_lobby.slots[0] = { true, true, SUBFACTION_MARKED_OF_KANE, 1, 0, 0 };
		m_lobby.slots[1] = { true, false, SUBFACTION_GDI, 1, 0, 0 };
	}
}

void Logic::reset()
{
	// Preserve m_transition when transitioning between strategic map and tactical arena!
	if (m_transition.inTacticalBattle || m_transition.returningToStrategic)
	{
		m_cities.clear();
		m_tiberiumNodes.clear();
		m_ports.clear();
		m_alienTowers.clear();
		m_baseSpots.clear();
		m_alienTowerSpots.clear();
		return;
	}

	m_mode = METAGAME_MODE_NONE;
	m_actMode = 0;
	m_turn = 1;
	m_phase = MG_PHASE_OPERATIONS;
	m_phaseEnterFrame = 0;
	m_lastMovementStepFrame = 0;
	m_initialScriptsSettled = false;
	m_gameOver = false;
	m_winningSlot = -1;
	m_victoryReason.clear();
	m_activeMapName.clear();

	for (int i = 0; i < MAX_MG_PLAYERS; ++i)
		m_players[i] = MetaGamePlayerState();

	m_cities.clear();
	m_tiberiumNodes.clear();
	m_ports.clear();
	m_alienTowers.clear();
	m_baseSpots.clear();
	m_alienTowerSpots.clear();
	m_bases.clear();
	m_strikeForces.clear();
	m_pendingOps.clear();
	m_battles.clear();
	m_events.clear();
	m_triggeredOpsHistory.clear();
	m_turnTimerKeys.clear();
	m_dialogStates.clear();
	m_targetingPowerName.clear();
	m_targetingSourceID = INVALID_ID;
	m_scriptStrikeForceLists.clear();
	m_activeStrikeForceListName.clear();
	m_battleRestrictions.clear();
	m_nextOpUid = 1;
	m_nextBattleUid = 1;
}

void Logic::onBeforeMapLoad(const AsciiString &mapName)
{
	if (!Sage::kwMetaGameCoreOn())
	{
		m_mode = METAGAME_MODE_NONE;
		return;
	}

	m_activeMapName = mapName;
	if (isStrategicMapName(mapName.str()))
	{
		m_mode = METAGAME_MODE_STRATEGIC;
		m_actMode = m_lobby.pendingLaunch ? m_lobby.actMode : detectActModeFromMapName(mapName.str());
		if (m_actMode == 0)
			m_actMode = detectActModeFromMapName(mapName.str());
		m_victoryConditionMode = m_lobby.victoryConditionMode;
		if (!m_transition.returningToStrategic)
		{
			m_turn = 1;
			m_phase = MG_PHASE_OPERATIONS;
			m_phaseEnterFrame = 0;
			m_initialScriptsSettled = false;
			m_gameOver = false;
			m_winningSlot = -1;
			m_victoryReason.clear();
		}
	}
	else if (m_transition.inTacticalBattle)
	{
		m_mode = METAGAME_MODE_TACTICAL_BATTLE;
	}
	else
	{
		m_mode = METAGAME_MODE_NONE;
	}
}

void Logic::onAfterMapLoad(const AsciiString &mapName)
{
	(void)mapName;
	if (!Sage::kwMetaGameCoreOn())
		return;
	if (m_mode == METAGAME_MODE_STRATEGIC)
	{
		loadMapStrategicMetadata(SageAssetManager::mapManager());
	}
}

void Logic::onStartPlaced()
{
	if (!Sage::kwMetaGameCoreOn())
		return;
	if (m_mode == METAGAME_MODE_STRATEGIC && TheGameLogic && !TheGameLogic->isLoadingSave())
	{
		initStrategicPlayersFromMap();
		m_lobby.pendingLaunch = false;
		rescanWorldObjects();
		recalculateAOIAndAuras();
		syncAllVisualConditions();
	}
}

bool Logic::launchConfiguredStrategicGame(std::string &outWhy)
{
	if (!Sage::kwMetaGameCoreOn())
	{
		outWhy = "Kane's Wrath Global Conquest core is disabled";
		return false;
	}
	if (!TheGameLogic || !TheMessageStream || !TheWritableGlobalData)
	{
		outWhy = "Engine logic is not ready";
		return false;
	}

	int occupiedCount = 0;
	for (int i = 0; i < MAX_MG_LOBBY_SLOTS; ++i)
		if (m_lobby.slots[i].occupied)
			++occupiedCount;
	if (occupiedCount <= 0)
		configureDefaultFreeplayLobby(SUBFACTION_GDI);

	std::string rawMap = m_lobby.mapPath.empty()
		? std::string("data\\maps\\official\\metagameworld\\metagameworld.map")
		: m_lobby.mapPath;
	for (char &ch : rawMap)
		if (ch == '/')
			ch = '\\';

	AsciiString resolved(rawMap.c_str());
	resolved.toLower();
	bool found = (TheMapCache && TheMapCache->findMap(resolved) != nullptr)
		|| (TheFileSystem && TheFileSystem->doesFileExist(resolved.str()));
	if (!found && TheMapCache)
	{
		for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
		{
			if (it->first.endsWithNoCase(resolved.str()))
			{
				resolved = it->first;
				found = true;
				break;
			}
		}
	}
	if (!found)
	{
		outWhy = "Strategic map not found: " + rawMap;
		return false;
	}

	m_lobby.mapPath = resolved.str();
	m_lobby.pendingLaunch = true;
	m_transition = BattleTransitionState();

	if (TheGameLogic->isInGame() || TheGameLogic->isLoadingMap() || TheGameLogic->isLoadingSave())
	{
		m_pendingLaunchStrategic = true;
		RA3Game::noteStartPending(true);
		if (TheGameLogic->isInGame())
			TheMessageStream->appendMessage(GameMessage::MSG_CLEAR_GAME_DATA);
		return true;
	}

	m_pendingLaunchStrategic = false;
	TheWritableGlobalData->m_mapName = resolved;
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	InitRandom(GetTickCount());

	RA3Game::noteStartPending(false);
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	if (!TheGlobalData || !TheGlobalData->m_noFpsLimit)
		msg->appendIntegerArgument(LOGICFRAMES_PER_SECOND);
	return true;
}

Bool Logic::placeStart(Int slotNum, Int startPos, Player *player, const PlayerTemplate *pt)
{
	if (!Sage::kwMetaGameCoreOn())
		return FALSE;
	if (m_mode == METAGAME_MODE_STRATEGIC)
	{
		// Strategic world maps spawn bases & power stores via map objects / map scripts, NEVER standard skirmish ConYards.
		return TRUE;
	}
	if (m_mode == METAGAME_MODE_TACTICAL_BATTLE && Sage::kwMetaGameBattleOn())
	{
		return placeTacticalArenaStart(slotNum, startPos, player, pt);
	}
	return FALSE;
}

void Logic::initStrategicPlayersFromMap()
{
	const StaticDataSpec &sd = staticData();
	const int startTib = (m_lobby.startingTiberiumOverride > 0)
		? m_lobby.startingTiberiumOverride
		: (sd.startingPlayerTiberium > 0 ? static_cast<int>(sd.startingPlayerTiberium) : 6000);
	const int maxTib = sd.startingPlayerMaxTiberium > 0 ? static_cast<int>(sd.startingPlayerMaxTiberium) : 30000;
	const int freeTib = sd.startingPlayerFreeTiberiumPerTurn > 0 ? static_cast<int>(sd.startingPlayerFreeTiberiumPerTurn) : 500;
	const int startOps = static_cast<int>(sd.startingPlayerOpsPoints);

	for (int i = 0; i < MAX_MG_PLAYERS; ++i)
		m_players[i] = MetaGamePlayerState();

	if (!ThePlayerList)
		return;

	int nextSlot = 0;
	for (Int pi = 0; pi < ThePlayerList->getPlayerCount() && nextSlot < MAX_MG_PLAYERS; ++pi)
	{
		Player *p = ThePlayerList->getNthPlayer(pi);
		if (!p)
			continue;
		const AsciiString pName = TheNameKeyGenerator ? TheNameKeyGenerator->keyToName(p->getPlayerNameKey()) : AsciiString::TheEmptyString;
		const std::string lowName = lowerStr(pName.str());
		const std::string lowSide = lowerStr(p->getSide().str());
		if (lowName.empty() || lowName.find("neutral") != std::string::npos
			|| lowName.find("civilian") != std::string::npos
			|| lowName.find("creeps") != std::string::npos
			|| lowName.find("skirmish") == 0
			|| lowName == "meta_map"
			|| lowName == "replayobserver"
			|| lowName.find("observer") != std::string::npos
			|| p->isPlayerObserver()
			|| lowSide == "civilian" || lowSide == "observer" || lowSide == "commentator" || lowSide == "neutral")
			continue;

		int fixedLobbySlot = -1;
		if (lowName == "player_1") fixedLobbySlot = 0;
		else if (lowName == "player_2") fixedLobbySlot = 1;
		else if (lowName == "player_3") fixedLobbySlot = 2;
		else if (lowName == "player_4") fixedLobbySlot = 3;

		if (m_actMode == 0 && fixedLobbySlot >= 0 && m_lobby.pendingLaunch && !m_lobby.slots[fixedLobbySlot].occupied)
			continue;

		int sub = subfactionFromString(p->getSide().str());
		if (sub < 0 && p->getPlayerTemplate())
			sub = subfactionFromString(p->getPlayerTemplate()->getName().str());
		if (sub < 0)
		{
			if (lowName.find("zocom") != std::string::npos) sub = SUBFACTION_ZOCOM;
			else if (lowName.find("mok") != std::string::npos || lowName.find("marked") != std::string::npos) sub = SUBFACTION_MARKED_OF_KANE;
			else if (lowName.find("gdi") != std::string::npos) sub = SUBFACTION_GDI;
			else if (lowName.find("nod") != std::string::npos || lowName.find("templeprime") != std::string::npos) sub = SUBFACTION_NOD;
			else if (lowName.find("alien") != std::string::npos || lowName.find("scrin") != std::string::npos) sub = SUBFACTION_ALIEN;
		}
		if (sub < 0 && fixedLobbySlot >= 0)
		{
			const int defSub[4] = { SUBFACTION_GDI, SUBFACTION_NOD, SUBFACTION_ALIEN, SUBFACTION_ZOCOM };
			sub = m_lobby.slots[fixedLobbySlot].occupied ? m_lobby.slots[fixedLobbySlot].subfaction : defSub[fixedLobbySlot];
		}
		if (sub < 0)
			continue;

		MetaGamePlayerState &ps = m_players[nextSlot];
		ps.active = true;
		ps.slotIndex = nextSlot;
		ps.enginePlayerIndex = p->getPlayerIndex();
		ps.playerName = pName;
		ps.subfaction = sub;
		ps.parentFaction = parentFactionOf(sub);

		if (m_actMode == 1)
		{
			// metagameworldact1.map SidesList marks PlyrNOD and PlyrAlien human=True in raw map data; only PlyrGDI is the human tutorial player.
			ps.isHuman = (lowName == "plyrgdi");
		}
		else if (m_actMode == 2)
		{
			ps.isHuman = (lowName == "humanplayernod");
		}
		else if (m_actMode == 3)
		{
			ps.isHuman = (lowName == "plyrnod");
		}
		else if (fixedLobbySlot >= 0 && m_lobby.slots[fixedLobbySlot].occupied)
		{
			ps.subfaction = m_lobby.slots[fixedLobbySlot].subfaction;
			ps.parentFaction = parentFactionOf(ps.subfaction);
			ps.aiDifficulty = m_lobby.slots[fixedLobbySlot].aiDifficulty;
			ps.aiPersonality = m_lobby.slots[fixedLobbySlot].aiPersonality;
			ps.isHuman = m_lobby.slots[fixedLobbySlot].isHuman;
		}
		else
		{
			ps.isHuman = (p->getPlayerType() == PLAYER_HUMAN) || (lowName.find("human") != std::string::npos);
			if (nextSlot < MAX_MG_LOBBY_SLOTS && m_lobby.slots[nextSlot].occupied && m_lobby.pendingLaunch)
			{
				ps.aiDifficulty = m_lobby.slots[nextSlot].aiDifficulty;
				ps.aiPersonality = m_lobby.slots[nextSlot].aiPersonality;
				ps.isHuman = m_lobby.slots[nextSlot].isHuman;
			}
		}

		ps.tiberium = startTib;
		ps.maxTiberium = maxTib;
		ps.freeTiberiumPerTurn = freeTib;
		ps.opsPoints = startOps;

		// Ensure hostility between strategic competitors on freeplay map
		if (m_actMode == 0)
		{
			for (int prev = 0; prev < nextSlot; ++prev)
			{
				if (Player *other = enginePlayerForSlot(prev))
				{
					p->setPlayerRelationship(other, ENEMIES);
					other->setPlayerRelationship(p, ENEMIES);
				}
			}
		}

		// Sync engine Money display with strategic Tiberium pool
		if (Money *money = p->getMoney())
		{
			const UnsignedInt cur = money->countMoney();
			if (cur > 0)
				money->withdraw(cur, FALSE);
			money->deposit(static_cast<UnsignedInt>(ps.tiberium), FALSE);
		}
		++nextSlot;
	}

	if (Player *humPlayer = enginePlayerForSlot(localHumanSlot()))
	{
		if (ThePlayerList->getLocalPlayer() != humPlayer)
			ThePlayerList->setLocalPlayer(humPlayer);
	}
}

int Logic::localHumanSlot() const
{
	for (int i = 0; i < MAX_MG_PLAYERS; ++i)
		if (m_players[i].active && m_players[i].isHuman && !m_players[i].isEliminated)
			return i;
	for (int i = 0; i < MAX_MG_PLAYERS; ++i)
		if (m_players[i].active && !m_players[i].isEliminated)
			return i;
	return 0;
}

MetaGamePlayerState *Logic::player(int slot)
{
	return (slot >= 0 && slot < MAX_MG_PLAYERS && m_players[slot].active) ? &m_players[slot] : nullptr;
}

const MetaGamePlayerState *Logic::player(int slot) const
{
	return (slot >= 0 && slot < MAX_MG_PLAYERS && m_players[slot].active) ? &m_players[slot] : nullptr;
}

int Logic::slotForEnginePlayer(const Player *p) const
{
	if (!p)
		return -1;
	const int idx = p->getPlayerIndex();
	for (int i = 0; i < MAX_MG_PLAYERS; ++i)
		if (m_players[i].active && m_players[i].enginePlayerIndex == idx)
			return i;
	return -1;
}

MetaGamePlayerState *Logic::playerByEnginePlayer(const Player *p)
{
	return player(slotForEnginePlayer(p));
}

const MetaGamePlayerState *Logic::playerByEnginePlayer(const Player *p) const
{
	return player(slotForEnginePlayer(p));
}

Player *Logic::enginePlayerForSlot(int slot) const
{
	const MetaGamePlayerState *ps = player(slot);
	if (!ps || !ThePlayerList || ps->enginePlayerIndex < 0)
		return nullptr;
	return ThePlayerList->getNthPlayer(ps->enginePlayerIndex);
}

uint32_t Logic::computePlayerPowerPrereqMask(int slot, const MetaBaseState *specificBase) const
{
	const MetaGamePlayerState *ps = player(slot);
	if (!ps)
		return 0u;
	uint32_t mask = ps->assimilatedPrereqMask;
	const ParentFaction pf = ps->parentFaction;

	auto addBaseBits = [&](const MetaBaseState &b)
	{
		if (b.disabledTurns > 0)
			return;
		if (b.tier >= 1) mask |= (1u << MGPREREQ_TIER_1_BASE);
		if (b.tier >= 2) mask |= (1u << MGPREREQ_TIER_2_BASE);
		if (b.tier >= 3) mask |= (1u << MGPREREQ_TIER_3_BASE);
		// Map faction strategic building slots 0..4 to MGPowerPrereqBitFlags (0..13, 15)
		for (int s = 0; s < 5; ++s)
		{
			if ((b.stratBuildingMask & (1u << s)) == 0)
				continue;
			if (pf == PARENT_FACTION_GDI)
			{
				// GDI slots: 0=IonCannon(0), 1=ASAT(1), 2=IntelCenter(2), 3=ReclamatorHub(3), 4=TibProcCenter(4), plus AirTower(15) on T2+
				mask |= (1u << (MGPREREQ_ION_CANNON + s));
			}
			else if (pf == PARENT_FACTION_NOD)
			{
				// Nod slots: 0=TempleOfNod(5), 1=PropCenter(6), 2=TibForge(7), 3=WarmechFacility(8), 4=StealthTower(9)
				mask |= (1u << (MGPREREQ_TEMPLE_OF_NOD + s));
			}
			else if (pf == PARENT_FACTION_ALIEN)
			{
				// Scrin slots: 0=RiftGen(10), 1=TerraformingNexus(11), 2=LifeFormRecycling(12), 3=Hive(13), 4=AlienTower(14)
				mask |= (1u << (MGPREREQ_RIFT_GENERATOR + s));
			}
		}
		if (b.tier >= 2)
			mask |= (1u << MGPREREQ_AIR_TOWER);
	};

	if (specificBase)
	{
		addBaseBits(*specificBase);
	}
	else
	{
		for (const MetaBaseState &b : m_bases)
			if (b.ownerSlot == slot)
				addBaseBits(b);
	}
	if (countAlienTowersForSlot(slot) > 0)
		mask |= (1u << MGPREREQ_ALIEN_TOWER);
	return mask;
}

void Logic::pruneDeadReferences()
{
	if (!TheGameLogic)
		return;
	auto keepAliveIDs = [](std::vector<ObjectID> &vec)
	{
		vec.erase(std::remove_if(vec.begin(), vec.end(), [](ObjectID id)
		{
			const Object *o = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
			return o == nullptr || o->isEffectivelyDead();
		}), vec.end());
	};
	keepAliveIDs(m_cities);
	keepAliveIDs(m_tiberiumNodes);
	keepAliveIDs(m_ports);
	keepAliveIDs(m_alienTowers);
	keepAliveIDs(m_baseSpots);

	m_bases.erase(std::remove_if(m_bases.begin(), m_bases.end(), [](const MetaBaseState &b)
	{
		const Object *o = b.objectID != INVALID_ID ? TheGameLogic->findObjectByID(b.objectID) : nullptr;
		return o == nullptr || o->isEffectivelyDead();
	}), m_bases.end());

	m_strikeForces.erase(std::remove_if(m_strikeForces.begin(), m_strikeForces.end(), [](const MetaStrikeForceState &sf)
	{
		const Object *o = sf.objectID != INVALID_ID ? TheGameLogic->findObjectByID(sf.objectID) : nullptr;
		return o == nullptr || o->isEffectivelyDead();
	}), m_strikeForces.end());
}

void Logic::rescanWorldObjects()
{
	if (!TheGameLogic || !Sage::kwMetaGameWorldOn())
		return;

	pruneDeadReferences();

	auto addUnique = [](std::vector<ObjectID> &vec, ObjectID id)
	{
		if (id != INVALID_ID && std::find(vec.begin(), vec.end(), id) == vec.end())
			vec.push_back(id);
	};

	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead())
			continue;
		const ObjectID id = obj->getID();
		const char *tmplName = obj->getTemplate() ? obj->getTemplate()->getName().str() : "";

		if (KWMetaCityBody::of(obj) != nullptr)
		{
			addUnique(m_cities, id);
			continue;
		}
		if (KWMetaTiberiumBody::of(obj) != nullptr)
		{
			addUnique(m_tiberiumNodes, id);
			continue;
		}
		if (KWMetaICMUMOBody::of(obj) != nullptr)
		{
			addUnique(m_ports, id);
			continue;
		}
		if (KWMetaBaseBody::of(obj) != nullptr)
		{
			int slot = slotForEnginePlayer(obj->getControllingPlayer());
			if (slot < 0)
			{
				const std::string lowT = lowerStr(tmplName);
				const ParentFaction wantPf = lowT.find("nod") != std::string::npos ? PARENT_FACTION_NOD
					: (lowT.find("alien") != std::string::npos ? PARENT_FACTION_ALIEN : PARENT_FACTION_GDI);
				for (int s = 0; s < MAX_MG_PLAYERS; ++s)
					if (m_players[s].active && m_players[s].parentFaction == wantPf)
					{
						slot = s;
						break;
					}
			}
			if (slot >= 0)
			{
				MetaBaseState *existing = findBase(id);
				if (!existing)
					registerBaseObject(obj, slot, m_players[slot].subfaction, 0);
				else
					existing->ownerSlot = slot;
			}
			continue;
		}
		if (KWMetaSFBody::of(obj) != nullptr)
		{
			int slot = slotForEnginePlayer(obj->getControllingPlayer());
			if (slot >= 0 && !findStrikeForce(id))
				registerPreplacedStrikeForceObject(obj, slot, m_players[slot].subfaction);
			continue;
		}
		if (isAlienTowerTemplateName(tmplName))
		{
			addUnique(m_alienTowers, id);
			continue;
		}
		if (isBaseSpotTemplateName(tmplName))
		{
			addUnique(m_baseSpots, id);
			continue;
		}
	}

	// Cache 'Spawn Alien Tower 01..16' waypoints once
	if (m_alienTowerSpots.empty() && TheTerrainLogic)
	{
		for (const Waypoint *wp = TheTerrainLogic->getFirstWaypoint(); wp; wp = wp->getNext())
		{
			const std::string lowWp = lowerStr(wp->getName().str());
			if (lowWp.find("spawn alien tower") != std::string::npos)
				m_alienTowerSpots.push_back(*wp->getLocation());
		}
	}

	// On freeplay metagameworld.map, once map scripts have spawned initial bases (frame >= 2),
	// ensure every active player with at least 1 base also starts with an initial combat StrikeForce if none exists yet.
	if (m_actMode == 0 && !m_initialScriptsSettled && TheGameLogic->getFrame() >= 2)
	{
		bool anyBase = !m_bases.empty();
		if (!anyBase && TheTerrainLogic)
		{
			// Fallback if map was loaded without script execution: spawn 1 base per active player at faction base spawn waypoint
			for (int s = 0; s < MAX_MG_PLAYERS; ++s)
			{
				if (!m_players[s].active)
					continue;
				const char *wpPrefix = m_players[s].parentFaction == PARENT_FACTION_NOD ? "nod base spawn #1"
					: (m_players[s].parentFaction == PARENT_FACTION_ALIEN ? "scrin base spawn #1" : "gdi base spawn #1");
				for (const Waypoint *wp = TheTerrainLogic->getFirstWaypoint(); wp; wp = wp->getNext())
				{
					if (lowerStr(wp->getName().str()) == wpPrefix)
					{
						createStrategicBaseAt(s, m_players[s].subfaction, *wp->getLocation(), 1);
						break;
					}
				}
			}
			anyBase = !m_bases.empty();
		}
		if (anyBase)
		{
			m_initialScriptsSettled = true;
			for (int s = 0; s < MAX_MG_PLAYERS; ++s)
			{
				if (!m_players[s].active)
					continue;
				bool hasSF = false;
				for (const MetaStrikeForceState &sf : m_strikeForces)
					if (sf.ownerSlot == s) { hasSF = true; break; }
				if (!hasSF)
				{
					const MetaBaseState *firstBase = nullptr;
					for (const MetaBaseState &b : m_bases)
						if (b.ownerSlot == s) { firstBase = &b; break; }
					const Object *baseObj = firstBase ? TheGameLogic->findObjectByID(firstBase->objectID) : nullptr;
					const auto presets = strikeForceTemplatesForSubfaction(m_players[s].subfaction, true, false);
					if (baseObj && !presets.empty())
					{
						Coord3D spawnPos = *baseObj->getPosition();
						spawnPos.x += 45.0f;
						spawnPos.y += 25.0f;
						spawnStrikeForceFromTemplate(s, m_players[s].subfaction, presets.front(), spawnPos);
					}
				}
			}
			recalculateAOIAndAuras();
			syncAllVisualConditions();
		}
	}
}

// IDA 0x004EF5E6: AOI control bitmasks on cities and Tiberium nodes from all living strategic bases
void Logic::recalculateAOIAndAuras()
{
	if (!TheGameLogic || !Sage::kwMetaGameWorldOn())
		return;

	for (ObjectID cid : m_cities)
		if (Object *co = TheGameLogic->findObjectByID(cid))
			if (KWMetaCityBody *cb = KWMetaCityBody::of(co))
				cb->setControllingParentFactionMask(0u);

	for (ObjectID tid : m_tiberiumNodes)
		if (Object *to = TheGameLogic->findObjectByID(tid))
			if (KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to))
				tb->setControllingParentFactionMask(0u);

	for (const MetaBaseState &base : m_bases)
	{
		if (base.isDecoy || base.disabledTurns > 0)
			continue;
		const Object *bo = TheGameLogic->findObjectByID(base.objectID);
		const KWMetaBaseBody *bb = KWMetaBaseBody::of(bo);
		const MetaGamePlayerState *ps = player(base.ownerSlot);
		if (!bo || !bb || !ps)
			continue;
		const Real radius = bb->getInfluenceRadiusForTier(base.tier);
		if (radius <= 0.0f)
			continue;
		const Real rSq = radius * radius;
		const UnsignedInt pfBit = (1u << static_cast<unsigned>(ps->parentFaction));

		for (ObjectID cid : m_cities)
		{
			Object *co = TheGameLogic->findObjectByID(cid);
			KWMetaCityBody *cb = KWMetaCityBody::of(co);
			if (co && cb && dist2DSq(*bo->getPosition(), *co->getPosition()) <= rSq)
				cb->setControllingParentFactionMask(cb->getControllingParentFactionMask() | pfBit);
		}
		for (ObjectID tid : m_tiberiumNodes)
		{
			Object *to = TheGameLogic->findObjectByID(tid);
			KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to);
			if (to && tb && dist2DSq(*bo->getPosition(), *to->getPosition()) <= rSq)
				tb->setControllingParentFactionMask(tb->getControllingParentFactionMask() | pfBit);
		}
	}
}

void Logic::syncAllVisualConditions()
{
	if (!TheGameLogic)
		return;
	for (ObjectID cid : m_cities)
		if (Object *co = TheGameLogic->findObjectByID(cid))
			if (KWMetaCityBody *cb = KWMetaCityBody::of(co))
				cb->syncVisualModelConditions();
	for (ObjectID tid : m_tiberiumNodes)
		if (Object *to = TheGameLogic->findObjectByID(tid))
			if (KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to))
				tb->syncVisualModelConditions();
	for (MetaBaseState &b : m_bases)
		syncBaseVisualConditions(b);
}

// IDA 0x0050883F: Alien Tower capture (Scrin subfactions 2,5,8) or destruction (GDI/Nod subfactions 0,1,3,4,6,7)
void Logic::updateAlienTowerControl()
{
	if (!TheGameLogic || !Sage::kwMetaGameWorldOn())
		return;
	for (auto it = m_alienTowers.begin(); it != m_alienTowers.end();)
	{
		Object *tower = TheGameLogic->findObjectByID(*it);
		if (!tower || tower->isEffectivelyDead())
		{
			it = m_alienTowers.erase(it);
			continue;
		}
		const int oldSlot = slotForEnginePlayer(tower->getControllingPlayer());
		int capturingSlot = -1;
		for (const MetaBaseState &base : m_bases)
		{
			if (base.ownerSlot == oldSlot || base.isDecoy || base.disabledTurns > 0)
				continue;
			const Object *bo = TheGameLogic->findObjectByID(base.objectID);
			const KWMetaBaseBody *bb = KWMetaBaseBody::of(bo);
			if (!bo || !bb)
				continue;
			const Real rad = bb->getInfluenceRadiusForTier(base.tier);
			if (dist2DSq(*tower->getPosition(), *bo->getPosition()) <= rad * rad)
			{
				capturingSlot = base.ownerSlot;
				break;
			}
		}

		if (capturingSlot >= 0 && capturingSlot != oldSlot)
		{
			if (MetaGamePlayerState *oldPs = player(oldSlot))
				if (oldPs->parentFaction == PARENT_FACTION_ALIEN && oldPs->alienTowersCount > 0)
					--oldPs->alienTowersCount;

			MetaGamePlayerState *newPs = player(capturingSlot);
			if (newPs && newPs->parentFaction == PARENT_FACTION_ALIEN)
			{
				if (Player *engP = enginePlayerForSlot(capturingSlot))
					if (Team *tm = engP->getDefaultTeam())
						tower->setTeam(tm);
				++newPs->alienTowersCount;
				addEventNote(capturingSlot, "Threshold Tower captured.", tower->getPosition());
				++it;
			}
			else
			{
				if (newPs)
					++newPs->alienTowersCount;
				addEventNote(capturingSlot, "Enemy Threshold Tower destroyed!", tower->getPosition());
				TheGameLogic->destroyObject(tower);
				it = m_alienTowers.erase(it);
			}
		}
		else
		{
			++it;
		}
	}
}

// IDA 0x004EF5E6 + 0x004F10C5: UPKEEP economy income, radial aura application, and Tiberium node regrowth
void Logic::processUpkeepEconomyAndAuras()
{
	if (!TheGameLogic || !Sage::kwMetaGameWorldOn())
		return;

	rescanWorldObjects();
	recalculateAOIAndAuras();

	const StaticDataSpec &sd = staticData();

	// 1. Apply radial aura influence from all bases, cities, StrikeForces, and Tiberium nodes (0x004F10C5)
	auto applyInfluenceFrom = [&](const Coord3D &srcPos, Real radius, Real decayRate, Real tibInf, Real popInf, Real unrestInf)
	{
		if (radius <= 0.0f || ( std::fabs(tibInf) < 1e-4f && std::fabs(popInf) < 1e-4f && std::fabs(unrestInf) < 1e-4f ))
			return;
		const Real rSq = radius * radius;
		if (std::fabs(popInf) > 1e-4f || std::fabs(unrestInf) > 1e-4f)
		{
			for (ObjectID cid : m_cities)
			{
				Object *co = TheGameLogic->findObjectByID(cid);
				KWMetaCityBody *cb = KWMetaCityBody::of(co);
				if (!co || !cb)
					continue;
				const Real dSq = dist2DSq(srcPos, *co->getPosition());
				if (dSq > rSq)
					continue;
				const Real dist = std::sqrt(dSq);
				const Real atten = std::max(0.0f, 1.0f - decayRate * (dist / radius));
				if (std::fabs(popInf) > 1e-4f)
					cb->modifyPopulation(popInf * atten);
				if (std::fabs(unrestInf) > 1e-4f)
					cb->modifyUnrest(unrestInf * atten);
			}
		}
		if (std::fabs(tibInf) > 1e-4f)
		{
			for (ObjectID tid : m_tiberiumNodes)
			{
				Object *to = TheGameLogic->findObjectByID(tid);
				KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to);
				if (!to || !tb)
					continue;
				const Real dSq = dist2DSq(srcPos, *to->getPosition());
				if (dSq > rSq)
					continue;
				const Real dist = std::sqrt(dSq);
				const Real atten = std::max(0.0f, 1.0f - decayRate * (dist / radius));
				tb->modifyTiberiumAmount(tibInf * atten);
			}
		}
	};

	for (const MetaBaseState &base : m_bases)
	{
		if (base.isDecoy || base.disabledTurns > 0)
			continue;
		const Object *bo = TheGameLogic->findObjectByID(base.objectID);
		const KWMetaBaseBody *bb = KWMetaBaseBody::of(bo);
		if (!bo || !bb)
			continue;
		const KWMetaBaseBodyModuleData *bd = bb->bodyData();
		Real unrestInf = bb->getUnrestInfluenceForTier(base.tier);
		if (const MetaGamePlayerState *ps = player(base.ownerSlot))
		{
			if (ps->mediaBlitzTurns > 0)
				unrestInf -= 10.0f;
			if (ps->friendsOfNodTurns > 0)
				unrestInf += 10.0f;
		}
		applyInfluenceFrom(*bo->getPosition(), bb->getInfluenceRadiusForTier(base.tier),
			bd->m_influenceDecayWithRange,
			bb->getTiberiumInfluenceForTier(base.tier),
			bb->getPopulationInfluenceForTier(base.tier),
			unrestInf);
	}

	// Tiberium adjacency spread / regrowth (MetaGameStaticData TiberiumGrowthThresholdPercent / TiberiumAdjacencyDist / TiberuimGrowthAmount)
	if (sd.tiberiumGrowthAmount > 0.0f && sd.tiberiumAdjacencyDist > 0.0f)
	{
		const Real adjSq = sd.tiberiumAdjacencyDist * sd.tiberiumAdjacencyDist;
		std::vector<Real> growthDeltas(m_tiberiumNodes.size(), 0.0f);
		for (size_t i = 0; i < m_tiberiumNodes.size(); ++i)
		{
			Object *srcObj = TheGameLogic->findObjectByID(m_tiberiumNodes[i]);
			KWMetaTiberiumBody *srcTb = KWMetaTiberiumBody::of(srcObj);
			if (!srcObj || !srcTb || srcTb->getTiberiumFraction() < sd.tiberiumGrowthThresholdPercent)
				continue;
			for (size_t j = 0; j < m_tiberiumNodes.size(); ++j)
			{
				if (i == j)
					continue;
				Object *dstObj = TheGameLogic->findObjectByID(m_tiberiumNodes[j]);
				if (dstObj && dist2DSq(*srcObj->getPosition(), *dstObj->getPosition()) <= adjSq)
				{
					growthDeltas[j] = sd.tiberiumGrowthAmount;
				}
			}
		}
		for (size_t j = 0; j < m_tiberiumNodes.size(); ++j)
			if (growthDeltas[j] > 0.0f)
				if (Object *dstObj = TheGameLogic->findObjectByID(m_tiberiumNodes[j]))
					if (KWMetaTiberiumBody *dstTb = KWMetaTiberiumBody::of(dstObj))
						dstTb->modifyTiberiumAmount(growthDeltas[j]);
	}

	// 2. Compute per-player Tiberium income (0x004EF5E6 + 0x005FCD7B)
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		MetaGamePlayerState &ps = m_players[s];
		if (!ps.active || ps.isEliminated)
			continue;

		int income = ps.freeTiberiumPerTurn;
		const UnsignedInt pfBit = (1u << static_cast<unsigned>(ps.parentFaction));

		// Base tier production
		for (const MetaBaseState &b : m_bases)
		{
			if (b.ownerSlot != s || b.isDecoy || b.disabledTurns > 0)
				continue;
			if (const Object *bo = TheGameLogic->findObjectByID(b.objectID))
				if (const KWMetaBaseBody *bb = KWMetaBaseBody::of(bo))
					income += static_cast<int>(bb->getTiberiumProductionForTier(b.tier));
		}

		// Exclusively controlled cities (mask == single parent faction bit: 0x004EF5E6)
		// Count active players sharing parent faction so income splits or credits owning base
		for (ObjectID cid : m_cities)
		{
			const Object *co = TheGameLogic->findObjectByID(cid);
			const KWMetaCityBody *cb = KWMetaCityBody::of(co);
			if (!co || !cb || cb->getControllingParentFactionMask() != pfBit)
				continue;
			// Verify this specific player has an AOI base covering this city
			bool coveredByPlayer = false;
			for (const MetaBaseState &b : m_bases)
			{
				if (b.ownerSlot != s || b.isDecoy || b.disabledTurns > 0)
					continue;
				const Object *bo = TheGameLogic->findObjectByID(b.objectID);
				const KWMetaBaseBody *bb = KWMetaBaseBody::of(bo);
				if (bo && bb)
				{
					const Real rad = bb->getInfluenceRadiusForTier(b.tier);
					if (dist2DSq(*bo->getPosition(), *co->getPosition()) <= rad * rad)
					{
						coveredByPlayer = true;
						break;
					}
				}
			}
			if (coveredByPlayer)
				income += cb->computeTurnIncomeForSubfaction(ps.subfaction);
		}

		// Controlled Tiberium crystal nodes (0x004EF5E6: minVal + (maxVal - minVal) * tibFrac)
		for (ObjectID tid : m_tiberiumNodes)
		{
			Object *to = TheGameLogic->findObjectByID(tid);
			KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to);
			if (!to || !tb || (tb->getControllingParentFactionMask() & pfBit) == 0)
				continue;
			const Real frac = tb->getTiberiumFraction();
			if (frac <= 0.001f)
				continue;
			bool coveredByPlayer = false;
			for (const MetaBaseState &b : m_bases)
			{
				if (b.ownerSlot != s || b.isDecoy || b.disabledTurns > 0)
					continue;
				const Object *bo = TheGameLogic->findObjectByID(b.objectID);
				const KWMetaBaseBody *bb = KWMetaBaseBody::of(bo);
				if (bo && bb)
				{
					const Real rad = bb->getInfluenceRadiusForTier(b.tier);
					if (dist2DSq(*bo->getPosition(), *to->getPosition()) <= rad * rad)
					{
						coveredByPlayer = true;
						break;
					}
				}
			}
			if (coveredByPlayer)
			{
				const Real nodeYield = sd.minTiberiumValueOfNode + (sd.tiberiumValueOfNode - sd.minTiberiumValueOfNode) * frac;
				income += std::max(0, static_cast<int>(std::round(nodeYield)));
			}
		}

		if (ps.tiberiumSurgeTurns > 0)
			income = static_cast<int>(std::round(income * (1.0f + sd.nodTibProductionSurgeTibMod)));
		if (ps.logisticsSnafuTurns > 0)
			income = income / 2;

		ps.lastTurnIncome = std::max(0, income);
		const int cap = ps.forceMoneyCap ? ps.moneyCapValue : ps.maxTiberium;
		ps.tiberium = std::min(cap, ps.tiberium + ps.lastTurnIncome);

		// Decrement cooldowns and timed buffs
		if (ps.tiberiumSurgeTurns > 0) --ps.tiberiumSurgeTurns;
		if (ps.stateOfEmergencyTurns > 0) --ps.stateOfEmergencyTurns;
		if (ps.mediaBlitzTurns > 0) --ps.mediaBlitzTurns;
		if (ps.friendsOfNodTurns > 0) --ps.friendsOfNodTurns;
		if (ps.logisticsSnafuTurns > 0) --ps.logisticsSnafuTurns;
		for (auto it = ps.opCooldowns.begin(); it != ps.opCooldowns.end();)
		{
			if (--(it->second) <= 0)
				it = ps.opCooldowns.erase(it);
			else
				++it;
		}

		if (Player *engP = enginePlayerForSlot(s))
		{
			if (Money *money = engP->getMoney())
			{
				const UnsignedInt cur = money->countMoney();
				if (cur > 0)
					money->withdraw(cur, FALSE);
				money->deposit(static_cast<UnsignedInt>(std::max(0, ps.tiberium)), FALSE);
			}
		}
	}

	// Snapshot city start-of-turn population for next turn's Scrin pop-drop bonus & tick KWMetaGameLifetimeUpdate
	for (ObjectID cid : m_cities)
		if (Object *co = TheGameLogic->findObjectByID(cid))
			if (KWMetaCityBody *cb = KWMetaCityBody::of(co))
				cb->recordTurnStartPopulation();

	std::vector<Object *> lifetimeCandidates;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (!obj->isEffectivelyDead() && KWMetaGameLifetimeUpdate::of(obj) != nullptr)
			lifetimeCandidates.push_back(obj);
	for (Object *obj : lifetimeCandidates)
		if (KWMetaGameLifetimeUpdate *lu = KWMetaGameLifetimeUpdate::of(obj))
			lu->onStrategicTurnAdvance(m_turn);

	// Tick base & StrikeForce turn durations
	std::vector<ObjectID> expiredDecoys;
	for (MetaBaseState &b : m_bases)
	{
		b.autoResolveAttacksThisTurn = 0;
		if (b.stealthFieldTurns > 0) --b.stealthFieldTurns;
		if (b.plagueTurns > 0) --b.plagueTurns;
		if (b.disabledTurns > 0) --b.disabledTurns;
		if (b.isDecoy && b.decoyTurns > 0 && --b.decoyTurns <= 0)
			expiredDecoys.push_back(b.objectID);
	}
	for (ObjectID did : expiredDecoys)
		decommissionBase(did, false);

	for (MetaStrikeForceState &sf : m_strikeForces)
	{
		if (sf.stealthTurns > 0) --sf.stealthTurns;
		if (sf.phaseFieldTurns > 0) --sf.phaseFieldTurns;
		if (sf.disabledTurns > 0) --sf.disabledTurns;
		if (sf.plagueTurns > 0)
		{
			--sf.plagueTurns;
			for (MetaStrikeForceUnitEntry &u : sf.units)
				if (u.healthFraction > 0.10f)
					u.healthFraction = std::max(0.10f, u.healthFraction - 0.12f);
		}
	}

	updateAlienTowerControl();
	syncAllVisualConditions();
}

float Logic::computeWorldOwnershipFraction(int slot) const
{
	const MetaGamePlayerState *ps = player(slot);
	if (!ps || !TheGameLogic)
		return 0.0f;
	const int totalNodes = static_cast<int>(m_cities.size() + m_tiberiumNodes.size());
	if (totalNodes <= 0)
		return 0.0f;
	const int controlled = countCitiesControlledBySlot(slot) + countTiberiumNodesControlledBySlot(slot);
	return static_cast<float>(controlled) / static_cast<float>(totalNodes);
}

float Logic::computeCitiesAtFullUnrestFraction() const
{
	if (!TheGameLogic || m_cities.empty())
		return 0.0f;
	int fullCount = 0, validCount = 0;
	for (ObjectID cid : m_cities)
	{
		if (const Object *co = TheGameLogic->findObjectByID(cid))
		{
			if (const KWMetaCityBody *cb = KWMetaCityBody::of(co))
			{
				++validCount;
				if (cb->isAtFullUnrest())
					++fullCount;
			}
		}
	}
	return validCount > 0 ? static_cast<float>(fullCount) / static_cast<float>(validCount) : 0.0f;
}

int Logic::countCitiesControlledBySlot(int slot) const
{
	const MetaGamePlayerState *ps = player(slot);
	if (!ps || !TheGameLogic)
		return 0;
	const UnsignedInt pfBit = (1u << static_cast<unsigned>(ps->parentFaction));
	int count = 0;
	for (ObjectID cid : m_cities)
	{
		const Object *co = TheGameLogic->findObjectByID(cid);
		const KWMetaCityBody *cb = KWMetaCityBody::of(co);
		if (co && cb && (cb->getControllingParentFactionMask() & pfBit) != 0)
			++count;
	}
	return count;
}

int Logic::countTiberiumNodesControlledBySlot(int slot) const
{
	const MetaGamePlayerState *ps = player(slot);
	if (!ps || !TheGameLogic)
		return 0;
	const UnsignedInt pfBit = (1u << static_cast<unsigned>(ps->parentFaction));
	int count = 0;
	for (ObjectID tid : m_tiberiumNodes)
	{
		const Object *to = TheGameLogic->findObjectByID(tid);
		const KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to);
		if (to && tb && (tb->getControllingParentFactionMask() & pfBit) != 0)
			++count;
	}
	return count;
}

int Logic::countAlienTowersForSlot(int slot) const
{
	const MetaGamePlayerState *ps = player(slot);
	if (!ps || !TheGameLogic)
		return 0;
	int liveOwned = 0;
	for (ObjectID id : m_alienTowers)
	{
		const Object *tower = TheGameLogic->findObjectByID(id);
		if (tower && !tower->isEffectivelyDead() && slotForEnginePlayer(tower->getControllingPlayer()) == slot)
			++liveOwned;
	}
	return ps->parentFaction == PARENT_FACTION_ALIEN ? std::max(liveOwned, ps->alienTowersCount) : ps->alienTowersCount;
}

// IDA 0x004D90F4: 50.0-radius Tiberium averaging -> 0..100 density
float Logic::computeLocalTiberiumDensity(const Coord3D &pos) const
{
	if (!TheGameLogic)
		return 0.0f;
	const StaticDataSpec &sd = staticData();
	const float range = sd.tiberiumAveragingRange > 0.0f ? sd.tiberiumAveragingRange : 50.0f;
	const float rSq = range * range;
	float sumPct = 0.0f;
	int count = 0;
	for (ObjectID tid : m_tiberiumNodes)
	{
		const Object *to = TheGameLogic->findObjectByID(tid);
		const KWMetaTiberiumBody *tb = KWMetaTiberiumBody::of(to);
		if (to && tb && dist2DSq(pos, *to->getPosition()) <= rSq)
		{
			sumPct += tb->getTiberiumFraction() * 100.0f;
			++count;
		}
	}
	return count > 0 ? (sumPct / static_cast<float>(count)) : 0.0f;
}

int Logic::classifyTiberiumZone(const Coord3D &pos) const
{
	const StaticDataSpec &sd = staticData();
	const float density = computeLocalTiberiumDensity(pos);
	const float greenCut = sd.greenZoneCutoff > 0.0f ? sd.greenZoneCutoff : 10.0f;
	const float yellowCut = sd.yellowZoneCutoff > 0.0f ? sd.yellowZoneCutoff : 60.0f;
	if (density <= greenCut)
		return 0; // Green Zone
	if (density <= yellowCut)
		return 1; // Yellow Zone
	return 2; // Red Zone
}

std::string Logic::findMapZoneAtPosition(const Coord3D &pos) const
{
	ICoord3D ipt;
	ipt.x = REAL_TO_INT_FLOOR(pos.x + 0.5f);
	ipt.y = REAL_TO_INT_FLOOR(pos.y + 0.5f);
	ipt.z = REAL_TO_INT_FLOOR(pos.z + 0.5f);
	for (PolygonTrigger *trig = PolygonTrigger::getFirstPolygonTrigger(); trig; trig = trig->getNext())
	{
		const char *nm = trig->getTriggerName().str();
		if (_strnicmp(nm, "MapZone", 7) == 0 && trig->pointInTrigger(ipt))
			return nm;
	}
	// Nearest MapZone fallback if battle lies on coastline between polygon borders
	std::string best;
	float bestDistSq = 1e30f;
	for (PolygonTrigger *trig = PolygonTrigger::getFirstPolygonTrigger(); trig; trig = trig->getNext())
	{
		const char *nm = trig->getTriggerName().str();
		if (_strnicmp(nm, "MapZone", 7) != 0)
			continue;
		Coord3D center = {0.0f, 0.0f, 0.0f};
		trig->getCenterPoint(&center);
		const float dSq = dist2DSq(pos, center);
		if (dSq < bestDistSq)
		{
			bestDistSq = dSq;
			best = nm;
		}
	}
	return best;
}

// IDA 0x005403EB / 0x004B721F / 0x004B7278 / 0x004B72DE / 0x004B7326: 4 Victory Conditions
void Logic::evaluateVictoryConditions()
{
	if (m_gameOver || m_actMode != 0 || m_turn < 2 || !m_initialScriptsSettled)
		return;

	const StaticDataSpec &sd = staticData();
	int alivePlayers = 0;
	int lastAliveSlot = -1;

	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		MetaGamePlayerState &ps = m_players[s];
		if (!ps.active)
			continue;
		bool hasBase = false;
		for (const MetaBaseState &b : m_bases)
			if (b.ownerSlot == s && !b.isDecoy) { hasBase = true; break; }
		bool hasBuilderSF = false;
		for (const MetaStrikeForceState &sf : m_strikeForces)
			if (sf.ownerSlot == s && sf.hasAliveBuilderUnit()) { hasBuilderSF = true; break; }

		if (!hasBase && !hasBuilderSF)
		{
			if (!ps.isEliminated)
			{
				ps.isEliminated = true;
				addEventNote(s, std::string(subfactionSideName(ps.subfaction)) + " has been eliminated!");
			}
		}
		else
		{
			++alivePlayers;
			lastAliveSlot = s;
		}
	}

	// 1. Military / Total Annihilation Victory (victoryConditionMode 0 or 2)
	if (m_victoryConditionMode != 1 && alivePlayers == 1 && lastAliveSlot >= 0)
	{
		m_gameOver = true;
		m_winningSlot = lastAliveSlot;
		m_victoryReason = "Military Conquest (all rival factions eliminated)";
		addEventNote(lastAliveSlot, m_victoryReason);
		return;
	}
	if (alivePlayers == 0)
	{
		m_gameOver = true;
		m_winningSlot = -1;
		m_victoryReason = "Draw";
		return;
	}

	// 2..4. Factional Alternate Victory Thresholds (victoryConditionMode 0 or 1)
	if (m_victoryConditionMode != 2)
	{
		for (int s = 0; s < MAX_MG_PLAYERS; ++s)
		{
			const MetaGamePlayerState &ps = m_players[s];
			if (!ps.active || ps.isEliminated)
				continue;
			if (ps.parentFaction == PARENT_FACTION_GDI)
			{
				const float thresh = ps.aiDifficulty == 0 ? sd.gdiPercentOfWorldOwnedEasy
					: (ps.aiDifficulty >= 2 ? sd.gdiPercentOfWorldOwnedHard : sd.gdiPercentOfWorldOwned);
				if (thresh > 0.0f && computeWorldOwnershipFraction(s) >= thresh)
				{
					m_gameOver = true;
					m_winningSlot = s;
					m_victoryReason = "GDI Global Territory Control Victory";
					addEventNote(s, m_victoryReason);
					return;
				}
			}
			else if (ps.parentFaction == PARENT_FACTION_NOD)
			{
				const float thresh = ps.aiDifficulty == 0 ? sd.nodPercentOfCitiesAt100UnrestEasy
					: (ps.aiDifficulty >= 2 ? sd.nodPercentOfCitiesAt100UnrestHard : sd.nodPercentOfCitiesAt100Unrest);
				// Require at least 1 living Nod base so Nod only wins while active
				if (thresh > 0.0f && computeCitiesAtFullUnrestFraction() >= thresh)
				{
					m_gameOver = true;
					m_winningSlot = s;
					m_victoryReason = "Nod Global Unrest Uprising Victory";
					addEventNote(s, m_victoryReason);
					return;
				}
			}
			else if (ps.parentFaction == PARENT_FACTION_ALIEN)
			{
				const float thresh = ps.aiDifficulty == 0 ? sd.alienNumberOfTowersOwnedEasy
					: (ps.aiDifficulty >= 2 ? sd.alienNumberOfTowersOwnedHard : sd.alienNumberOfTowersOwned);
				if (thresh > 0.0f && static_cast<float>(countAlienTowersForSlot(s)) >= thresh)
				{
					m_gameOver = true;
					m_winningSlot = s;
					m_victoryReason = "Scrin Threshold Tower Network Victory";
					addEventNote(s, m_victoryReason);
					return;
				}
			}
		}
	}
}

// ---------------------------------------------------------------------------
// 5-Phase Turn State Machine (0x00513D76 / 0x0051BEC8)
//   OPERATIONS (0) -> RESOLVE_POWERS (1) -> MOVEMENT (2) -> BATTLE (3) -> UPKEEP (4) -> POST_UPKEEP (5) -> OPERATIONS (turn+1)
// ---------------------------------------------------------------------------
void Logic::commitEndOperationsPhase(int slot)
{
	if (!isStrategicActive() || m_gameOver || m_phase != MG_PHASE_OPERATIONS)
		return;
	if (MetaGamePlayerState *ps = player(slot))
		ps->readyToAdvanceOps = true;

	// Check if any human player still hasn't ended turn
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
		if (m_players[s].active && !m_players[s].isEliminated && m_players[s].isHuman && !m_players[s].readyToAdvanceOps)
			return;

	// Run Strategic AI for all active computer players before leaving OPERATIONS phase (0x0050D384)
	if (Sage::kwMetaGameAIScriptOn())
		runStrategicAIForAllComputerPlayers();

	advanceToPhase(MG_PHASE_RESOLVE_POWERS);
}

void Logic::advanceToPhase(MetaGamePhase nextPhase)
{
	m_phase = nextPhase;
	m_phaseEnterFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	m_lastMovementStepFrame = m_phaseEnterFrame;

	switch (m_phase)
	{
		case MG_PHASE_OPERATIONS:
		{
			for (int s = 0; s < MAX_MG_PLAYERS; ++s)
			{
				m_players[s].readyToAdvanceOps = false;
				m_players[s].aiTurnBudgetSpent = 0;
			}
			rescanWorldObjects();
			recalculateAOIAndAuras();
			syncAllVisualConditions();
			break;
		}
		case MG_PHASE_RESOLVE_POWERS:
		{
			if (Sage::kwMetaGameOpsOn())
				processPhaseOperations(MG_PHASE_RESOLVE_POWERS);
			recalculateAOIAndAuras();
			syncAllVisualConditions();
			break;
		}
		case MG_PHASE_MOVEMENT:
		{
			if (Sage::kwMetaGameOpsOn())
				processPhaseOperations(MG_PHASE_MOVEMENT);
			break;
		}
		case MG_PHASE_BATTLE:
		{
			if (Sage::kwMetaGameBattleOn())
				detectAndCreateBattles();
			break;
		}
		case MG_PHASE_UPKEEP:
		{
			if (Sage::kwMetaGameOpsOn())
				processPhaseOperations(MG_PHASE_UPKEEP);
			processUpkeepEconomyAndAuras();
			evaluateVictoryConditions();
			break;
		}
		case MG_PHASE_POST_UPKEEP:
		{
			++m_turn;
			if (Sage::kwMetaGameAIScriptOn())
			{
				for (const std::string &tk : m_turnTimerKeys)
					RA3Scripts::decrementTimerByKey(tk);
			}
			break;
		}
		default:
			break;
	}
}

void Logic::update()
{
	if (!Sage::kwMetaGameCoreOn() || !TheGameLogic)
		return;

	if (TheGlobalData && TheGlobalData->m_headless)
		processPendingTransitions();

	if (m_mode == METAGAME_MODE_TACTICAL_BATTLE)
	{
		if (Sage::kwMetaGameBattleOn())
			updateTacticalArenaMonitor();
		return;
	}

	if (m_mode != METAGAME_MODE_STRATEGIC || m_gameOver)
		return;

	rescanWorldObjects();

	const UnsignedInt now = TheGameLogic->getFrame();
	switch (m_phase)
	{
		case MG_PHASE_OPERATIONS:
		{
			// Wait for human player(s) to call commitEndOperationsPhase; if all active players are AI, auto-advance every 15 frames
			bool anyHuman = false;
			for (int s = 0; s < MAX_MG_PLAYERS; ++s)
				if (m_players[s].active && !m_players[s].isEliminated && m_players[s].isHuman)
					anyHuman = true;
			if (!anyHuman && now >= m_phaseEnterFrame + 5)
			{
				if (Sage::kwMetaGameAIScriptOn())
					runStrategicAIForAllComputerPlayers();
				advanceToPhase(MG_PHASE_RESOLVE_POWERS);
			}
			break;
		}
		case MG_PHASE_RESOLVE_POWERS:
		{
			if (now >= m_phaseEnterFrame + 3)
				advanceToPhase(MG_PHASE_MOVEMENT);
			break;
		}
		case MG_PHASE_MOVEMENT:
		{
			if (Sage::kwMetaGameOpsOn())
				stepMovementPhase();
			else
				advanceToPhase(MG_PHASE_BATTLE);
			break;
		}
		case MG_PHASE_BATTLE:
		{
			if (Sage::kwMetaGameBattleOn())
				updateBattlePhase();
			else
				advanceToPhase(MG_PHASE_UPKEEP);
			break;
		}
		case MG_PHASE_UPKEEP:
		{
			if (now >= m_phaseEnterFrame + 2)
				advanceToPhase(MG_PHASE_POST_UPKEEP);
			break;
		}
		case MG_PHASE_POST_UPKEEP:
		{
			if (now >= m_phaseEnterFrame + 1)
				advanceToPhase(MG_PHASE_OPERATIONS);
			break;
		}
		default:
			break;
	}
}

Object *Logic::spawnMapPawn(const char *rawTemplateName, int ownerSlot, const Coord3D &pos, Real angle)
{
	if (!rawTemplateName || !*rawTemplateName || !TheThingFactory || !TheTerrainLogic)
		return nullptr;
	const std::string engName = Sage::objectName(rawTemplateName);
	const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(engName.c_str()), FALSE);
	if (!tt)
		tt = TheThingFactory->findTemplate(AsciiString(rawTemplateName), FALSE);
	if (!tt)
		return nullptr;

	Player *p = enginePlayerForSlot(ownerSlot);
	Team *team = p ? p->getDefaultTeam() : (ThePlayerList && ThePlayerList->getNeutralPlayer() ? ThePlayerList->getNeutralPlayer()->getDefaultTeam() : nullptr);
	Object *obj = TheThingFactory->newObject(tt, team);
	if (!obj)
		return nullptr;

	Coord3D placed = pos;
	placed.z = TheTerrainLogic->getGroundHeight(placed.x, placed.y);
	obj->setPosition(&placed);
	obj->setOrientation(angle);
	return obj;
}

void Logic::destroyMapPawn(ObjectID &id)
{
	if (id == INVALID_ID || !TheGameLogic)
		return;
	if (Object *obj = TheGameLogic->findObjectByID(id))
		TheGameLogic->destroyObject(obj);
	id = INVALID_ID;
}

void Logic::addEventNote(int ownerSlot, const std::string &msg, const Coord3D *pos)
{
	StrategicEventNote n;
	n.turn = m_turn;
	n.phase = m_phase;
	n.ownerSlot = ownerSlot;
	n.message = msg;
	if (pos)
		n.position = *pos;
	m_events.push_back(std::move(n));
	if (m_events.size() > 64)
		m_events.erase(m_events.begin(), m_events.begin() + (m_events.size() - 64));
}

bool Logic::isStrategicTurnTimerKey(const std::string &key) const
{
	return m_mode == METAGAME_MODE_STRATEGIC
		&& std::find(m_turnTimerKeys.begin(), m_turnTimerKeys.end(), key) != m_turnTimerKeys.end();
}

void Logic::registerStrategicTurnTimerKey(const std::string &key)
{
	if (!key.empty() && std::find(m_turnTimerKeys.begin(), m_turnTimerKeys.end(), key) == m_turnTimerKeys.end())
		m_turnTimerKeys.push_back(key);
}

void Logic::recordTriggeredOperation(int ownerSlot, int opId, ObjectID sourceID, ObjectID targetID, const Coord3D &targetPos)
{
	TriggeredOpRecord rec;
	rec.opId = opId;
	rec.ownerSlot = ownerSlot;
	rec.sourceID = sourceID;
	rec.targetID = targetID;
	rec.targetPos = targetPos;
	rec.turn = m_turn;
	m_triggeredOpsHistory.push_back(rec);
	if (m_triggeredOpsHistory.size() > 128)
		m_triggeredOpsHistory.erase(m_triggeredOpsHistory.begin(), m_triggeredOpsHistory.begin() + (m_triggeredOpsHistory.size() - 128));
}

void Logic::setDialogState(int dialogId, int stateVal)
{
	m_dialogStates[dialogId] = stateVal;
}

int Logic::dialogState(int dialogId) const
{
	const auto it = m_dialogStates.find(dialogId);
	return it != m_dialogStates.end() ? it->second : -1;
}

void Logic::setActiveTargetingPower(const char *powerName, ObjectID sourceID)
{
	m_targetingPowerName = powerName ? powerName : "";
	m_targetingSourceID = sourceID;
}

void Logic::modifyScriptStrikeForceList(const char *listName, const char *sfTemplateName, bool add)
{
	if (!listName || !*listName || !sfTemplateName || !*sfTemplateName)
		return;
	const std::string key = lowerStr(listName);
	std::vector<std::string> &vec = m_scriptStrikeForceLists[key];
	auto it = std::find_if(vec.begin(), vec.end(), [&](const std::string &s) { return _stricmp(s.c_str(), sfTemplateName) == 0; });
	if (add)
	{
		if (it == vec.end())
			vec.push_back(sfTemplateName);
	}
	else if (it != vec.end())
	{
		vec.erase(it);
		if (vec.empty())
			m_scriptStrikeForceLists.erase(key);
	}
}

void Logic::setActiveScriptStrikeForceList(const char *listName, bool enableRestriction)
{
	if (!enableRestriction || !listName || !*listName)
		m_activeStrikeForceListName.clear();
	else
		m_activeStrikeForceListName = lowerStr(listName);
}

bool Logic::isStrikeForceTemplateAllowedByScript(const char *templateId) const
{
	if (m_activeStrikeForceListName.empty())
		return true;
	if (!templateId || !*templateId)
		return false;
	const auto it = m_scriptStrikeForceLists.find(m_activeStrikeForceListName);
	if (it == m_scriptStrikeForceLists.end())
		return false;
	for (const std::string &allowed : it->second)
		if (_stricmp(allowed.c_str(), templateId) == 0)
			return true;
	return false;
}

std::vector<StrikeForceTemplateSpec> Logic::availableBuildableStrikeForces(int subfaction, int baseTier) const
{
	std::vector<StrikeForceTemplateSpec> all = strikeForceTemplatesForSubfaction(subfaction, true, m_actMode == 0);
	std::vector<StrikeForceTemplateSpec> out;
	for (const StrikeForceTemplateSpec &t : all)
	{
		if (t.computeRequiredTier() > baseTier)
			continue;
		if (!isStrikeForceTemplateAllowedByScript(t.id.c_str()))
			continue;
		out.push_back(t);
	}
	return out;
}

void Logic::setBattleRestriction(ObjectID objId, int mode)
{
	if (objId == INVALID_ID)
		return;
	if (mode <= 0)
		m_battleRestrictions.erase(objId);
	else
		m_battleRestrictions[objId] = mode;
}

int Logic::battleRestriction(ObjectID objId) const
{
	const auto it = m_battleRestrictions.find(objId);
	return it != m_battleRestrictions.end() ? it->second : 0;
}

void Logic::requestTacticalArenaBattle(int battleUid)
{
	m_pendingTacticalBattleUid = battleUid;
}

void Logic::requestLoadGlobalConquest(const char *saveFileName)
{
	m_pendingLoadSaveName = saveFileName ? saveFileName : "";
}

void Logic::requestFinishTacticalArena(int winnerStrategicSlot)
{
	m_hasPendingFinishTactical = true;
	m_pendingFinishWinnerSlot = winnerStrategicSlot;
}

void Logic::processPendingTransitions()
{
	if (m_pendingLaunchStrategic && TheGameLogic && !TheGameLogic->isInGame()
		&& !TheGameLogic->isLoadingMap() && !TheGameLogic->isLoadingSave())
	{
		m_pendingLaunchStrategic = false;
		std::string why;
		launchConfiguredStrategicGame(why);
		return;
	}
	if (!m_pendingLoadSaveName.empty())
	{
		const std::string name = m_pendingLoadSaveName;
		m_pendingLoadSaveName.clear();
		loadGlobalConquest(name.c_str());
		return;
	}
	if (m_hasPendingFinishTactical)
	{
		const int winner = m_pendingFinishWinnerSlot;
		m_hasPendingFinishTactical = false;
		m_pendingFinishWinnerSlot = -1;
		completeTacticalArenaAndReturn(winner);
		return;
	}
	if (m_pendingTacticalBattleUid > 0)
	{
		const int uid = m_pendingTacticalBattleUid;
		m_pendingTacticalBattleUid = 0;
		beginTacticalArenaBattle(uid);
	}
}

// ---------------------------------------------------------------------------
// Deterministic CRC & Save/Load Snapshot (CHUNK_KWMetaGame)
// ---------------------------------------------------------------------------
void Logic::xferCRC(Xfer *xfer)
{
	if (!xfer || !Sage::kwMetaGameCoreOn() || m_mode == METAGAME_MODE_NONE)
		return;
	Int modeInt = static_cast<Int>(m_mode);
	Int phaseInt = static_cast<Int>(m_phase);
	Int turnInt = m_turn;
	xfer->xferInt(&modeInt);
	xfer->xferInt(&turnInt);
	xfer->xferInt(&phaseInt);
	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		if (!m_players[s].active)
			continue;
		Int tib = m_players[s].tiberium;
		Int res = m_players[s].reservedTiberium;
		Int twr = m_players[s].alienTowersCount;
		xfer->xferInt(&tib);
		xfer->xferInt(&res);
		xfer->xferInt(&twr);
	}
	UnsignedInt baseCnt = static_cast<UnsignedInt>(m_bases.size());
	UnsignedInt sfCnt = static_cast<UnsignedInt>(m_strikeForces.size());
	UnsignedInt opCnt = static_cast<UnsignedInt>(m_pendingOps.size());
	xfer->xferUnsignedInt(&baseCnt);
	xfer->xferUnsignedInt(&sfCnt);
	xfer->xferUnsignedInt(&opCnt);
}

void Logic::crc(Xfer *xfer)
{
	xferCRC(xfer);
}

static void xferStdString(Xfer *xfer, std::string &s)
{
	AsciiString tmp(s.c_str());
	xfer->xferAsciiString(&tmp);
	if (xfer->getXferMode() == XFER_LOAD)
		s = tmp.str();
}

void Logic::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	Int modeInt = static_cast<Int>(m_mode);
	xfer->xferInt(&modeInt);
	m_mode = static_cast<MetaGameMode>(modeInt);

	xfer->xferInt(&m_actMode);
	xfer->xferInt(&m_victoryConditionMode);
	xfer->xferInt(&m_turn);
	Int phaseInt = static_cast<Int>(m_phase);
	xfer->xferInt(&phaseInt);
	m_phase = static_cast<MetaGamePhase>(phaseInt);
	xfer->xferUnsignedInt(&m_phaseEnterFrame);
	Bool initSettled = m_initialScriptsSettled ? TRUE : FALSE;
	Bool gOver = m_gameOver ? TRUE : FALSE;
	xfer->xferBool(&initSettled);
	xfer->xferBool(&gOver);
	m_initialScriptsSettled = (initSettled != FALSE);
	m_gameOver = (gOver != FALSE);
	xfer->xferInt(&m_winningSlot);
	xferStdString(xfer, m_victoryReason);
	xfer->xferAsciiString(&m_activeMapName);
	xfer->xferInt(&m_nextOpUid);
	xfer->xferInt(&m_nextBattleUid);

	for (int s = 0; s < MAX_MG_PLAYERS; ++s)
	{
		MetaGamePlayerState &ps = m_players[s];
		Bool act = ps.active ? TRUE : FALSE;
		Bool hum = ps.isHuman ? TRUE : FALSE;
		Bool elim = ps.isEliminated ? TRUE : FALSE;
		xfer->xferBool(&act);
		xfer->xferBool(&hum);
		xfer->xferBool(&elim);
		ps.active = (act != FALSE);
		ps.isHuman = (hum != FALSE);
		ps.isEliminated = (elim != FALSE);
		xfer->xferInt(&ps.slotIndex);
		xfer->xferInt(&ps.enginePlayerIndex);
		xfer->xferAsciiString(&ps.playerName);
		xfer->xferInt(&ps.subfaction);
		ps.parentFaction = parentFactionOf(ps.subfaction);
		xfer->xferInt(&ps.aiDifficulty);
		xfer->xferInt(&ps.aiPersonality);
		xfer->xferInt(&ps.tiberium);
		xfer->xferInt(&ps.maxTiberium);
		xfer->xferInt(&ps.freeTiberiumPerTurn);
		xfer->xferInt(&ps.opsPoints);
		xfer->xferInt(&ps.reservedTiberium);
		xfer->xferInt(&ps.lastTurnIncome);
		xfer->xferInt(&ps.alienTowersCount);
		xfer->xferInt(&ps.tiberiumSurgeTurns);
		xfer->xferInt(&ps.stateOfEmergencyTurns);
		xfer->xferInt(&ps.mediaBlitzTurns);
		xfer->xferInt(&ps.friendsOfNodTurns);
		xfer->xferInt(&ps.logisticsSnafuTurns);
		xfer->xferUnsignedInt(&ps.assimilatedPrereqMask);
		xfer->xferUnsignedInt(&ps.disallowedBaseTierMask);
		xfer->xferUnsignedInt(&ps.disallowedStratBuildingMask);
	}

	UnsignedShort baseCount = static_cast<UnsignedShort>(m_bases.size());
	xfer->xferUnsignedShort(&baseCount);
	if (xfer->getXferMode() == XFER_LOAD)
		m_bases.resize(baseCount);
	for (UnsignedShort i = 0; i < baseCount; ++i)
	{
		MetaBaseState &b = m_bases[i];
		xfer->xferObjectID(&b.objectID);
		xfer->xferInt(&b.ownerSlot);
		xfer->xferInt(&b.subfaction);
		xferStdString(xfer, b.customName);
		xfer->xferInt(&b.tier);
		Bool hp = b.hasPower ? TRUE : FALSE, hd = b.hasDefenses ? TRUE : FALSE, dc = b.isDecoy ? TRUE : FALSE, bt = b.boobyTrapped ? TRUE : FALSE;
		xfer->xferBool(&hp); xfer->xferBool(&hd); xfer->xferBool(&dc); xfer->xferBool(&bt);
		b.hasPower = (hp != FALSE); b.hasDefenses = (hd != FALSE); b.isDecoy = (dc != FALSE); b.boobyTrapped = (bt != FALSE);
		xfer->xferUnsignedInt(&b.stratBuildingMask);
		for (int k = 0; k < 5; ++k)
			xferStdString(xfer, b.stratBuildingObjects[k]);
		xfer->xferInt(&b.queuedTier);
		xfer->xferUnsignedInt(&b.queuedStratMask);
		xfer->xferInt(&b.stealthFieldTurns);
		xfer->xferInt(&b.plagueTurns);
		xfer->xferInt(&b.disabledTurns);
		xfer->xferInt(&b.decoyTurns);
		UnsignedShort stCnt = static_cast<UnsignedShort>(b.tacticalStructures.size());
		xfer->xferUnsignedShort(&stCnt);
		if (xfer->getXferMode() == XFER_LOAD)
			b.tacticalStructures.resize(stCnt);
		for (UnsignedShort k = 0; k < stCnt; ++k)
			xferStdString(xfer, b.tacticalStructures[k]);
	}

	UnsignedShort sfCount = static_cast<UnsignedShort>(m_strikeForces.size());
	xfer->xferUnsignedShort(&sfCount);
	if (xfer->getXferMode() == XFER_LOAD)
		m_strikeForces.resize(sfCount);
	for (UnsignedShort i = 0; i < sfCount; ++i)
	{
		MetaStrikeForceState &sf = m_strikeForces[i];
		xfer->xferObjectID(&sf.objectID);
		xfer->xferInt(&sf.ownerSlot);
		xfer->xferInt(&sf.subfaction);
		xfer->xferInt(&sf.weightClass);
		xferStdString(xfer, sf.templateId);
		xferStdString(xfer, sf.customName);
		Int mm = static_cast<Int>(sf.moveMode);
		xfer->xferInt(&mm);
		sf.moveMode = static_cast<StrikeForceMoveMode>(mm);
		xfer->xferCoord3D(&sf.moveStartPos);
		xfer->xferCoord3D(&sf.moveTargetPos);
		xfer->xferCoord3D(&sf.patrolPointA);
		xfer->xferCoord3D(&sf.patrolPointB);
		xfer->xferObjectID(&sf.interceptTargetID);
		xfer->xferInt(&sf.stealthTurns);
		xfer->xferInt(&sf.phaseFieldTurns);
		xfer->xferInt(&sf.plagueTurns);
		xfer->xferInt(&sf.disabledTurns);
		Bool lw = sf.loneWolfUpgrade ? TRUE : FALSE;
		xfer->xferBool(&lw);
		sf.loneWolfUpgrade = (lw != FALSE);

		UnsignedShort uCnt = static_cast<UnsignedShort>(sf.units.size());
		xfer->xferUnsignedShort(&uCnt);
		if (xfer->getXferMode() == XFER_LOAD)
			sf.units.resize(uCnt);
		for (UnsignedShort u = 0; u < uCnt; ++u)
		{
			MetaStrikeForceUnitEntry &ue = sf.units[u];
			xferStdString(xfer, ue.objectName);
			xfer->xferReal(&ue.healthFraction);
			xfer->xferInt(&ue.veterancy);
			xfer->xferInt(&ue.maxCost);
			xfer->xferInt(&ue.popCount);
			Bool ia = ue.isAircraft ? TRUE : FALSE, ib = ue.isBuilder ? TRUE : FALSE;
			xfer->xferBool(&ia); xfer->xferBool(&ib);
			ue.isAircraft = (ia != FALSE); ue.isBuilder = (ib != FALSE);
		}
	}

	UnsignedShort opCount = static_cast<UnsignedShort>(m_pendingOps.size());
	xfer->xferUnsignedShort(&opCount);
	if (xfer->getXferMode() == XFER_LOAD)
		m_pendingOps.resize(opCount);
	for (UnsignedShort i = 0; i < opCount; ++i)
	{
		PendingOperation &op = m_pendingOps[i];
		xfer->xferInt(&op.uid);
		xfer->xferInt(&op.opId);
		xfer->xferInt(&op.ownerSlot);
		xfer->xferInt(&op.subfaction);
		xfer->xferObjectID(&op.sourceObjectID);
		xfer->xferObjectID(&op.targetObjectID);
		xfer->xferCoord3D(&op.targetPos);
		xfer->xferCoord3D(&op.secondaryPos);
		xfer->xferInt(&op.turnsToComplete);
		xfer->xferInt(&op.activeEffectTurns);
		xfer->xferInt(&op.reservedCost);
		xfer->xferInt(&op.stratSlot);
		xferStdString(xfer, op.templateId);
		xferStdString(xfer, op.customName);
		xfer->xferObjectID(&op.markerObjectID);
	}

	xferStdString(xfer, m_activeStrikeForceListName);
	UnsignedShort tkCount = static_cast<UnsignedShort>(m_turnTimerKeys.size());
	xfer->xferUnsignedShort(&tkCount);
	if (xfer->getXferMode() == XFER_LOAD)
		m_turnTimerKeys.resize(tkCount);
	for (UnsignedShort i = 0; i < tkCount; ++i)
		xferStdString(xfer, m_turnTimerKeys[i]);
}

void Logic::loadPostProcess()
{
	if (m_mode == METAGAME_MODE_STRATEGIC)
	{
		loadMapStrategicMetadata(SageAssetManager::mapManager());
		rescanWorldObjects();
		recalculateAOIAndAuras();
		syncAllVisualConditions();
	}
}

} // namespace KWMetaGame
