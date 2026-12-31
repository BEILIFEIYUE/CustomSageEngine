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

// RA3Lan.cpp -- CustomSageEngine (Red Alert 3, R9.1): network games on the local network in Red Alert 3 mode (see RA3Lan.h).
// What Zero Hour's LAN screens did (LanLobbyMenu.cpp, LanGameOptionsMenu.cpp) is done here for Red Alert 3's front end.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/RA3Lan.h"

#include "Common/SageGame.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/QuotedPrintable.h"
#include "Common/UserPreferences.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3AIData.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/FirewallHelper.h"

#include <cstdarg>
#include <cstdio>
#include <vector>

extern Bool LANbuttonPushed;
extern Bool LANSocketErrorDetected;

namespace
{

void say(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[ra3lan] %s", buf));
	fprintf(stderr, "[ra3lan] %s\n", buf);
	fflush(stderr);
}

std::string utf8(const UnicodeString &text)
{
	const WideChar *w = text.str();
	const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	if (n <= 1)
		return std::string();
	std::string out(static_cast<size_t>(n), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w, -1, &out[0], n, nullptr, nullptr);
	out.resize(static_cast<size_t>(n - 1));
	return out;
}

UnicodeString fromUtf8(const char *text)
{
	UnicodeString out;
	if (!text || !*text)
		return out;
	const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
	if (n <= 1)
		return out;
	std::vector<wchar_t> w(static_cast<size_t>(n));
	MultiByteToWideChar(CP_UTF8, 0, text, -1, w.data(), n);
	out.set(w.data());
	return out;
}

/// what is to be done for the front end before TheLAN reads more messages (LANbuttonPushed is set meanwhile)
enum Pending { PENDING_NONE, PENDING_HOST_SETUP, PENDING_JOIN_SETUP, PENDING_LOBBY };

Bool g_open = FALSE;
Pending g_pending = PENDING_NONE;
Bool g_hostLeft = FALSE;
Bool g_wasInGame = FALSE;			///< a game started from here was going on: back to the lobby after it
Bool g_useFpsLimit = TRUE;			///< the frame rate limit before the lobby (a network game turns it off)
UnsignedInt g_localIP = 0;
AsciiString g_lastMap;				///< the host's last map (the next game's to begin with)
unsigned g_lastMoney = 0;
bool g_lastCrates = false;
std::vector<RA3Lan::Event> g_events;

void addEvent(const char *kind, const std::string &text = std::string())
{
	RA3Lan::Event e;
	e.kind = kind;
	e.text = text;
	g_events.push_back(e);
	if (g_events.size() > 256)
		g_events.erase(g_events.begin());
}

const char *returnText(LANAPIInterface::ReturnType ret)
{
	switch (ret)
	{
	case LANAPIInterface::RET_OK: return "ok";
	case LANAPIInterface::RET_TIMEOUT: return "timeout";
	case LANAPIInterface::RET_GAME_FULL: return "gameFull";
	case LANAPIInterface::RET_DUPLICATE_NAME: return "duplicateName";
	case LANAPIInterface::RET_CRC_MISMATCH: return "crcMismatch";
	case LANAPIInterface::RET_SERIAL_DUPE: return "serialDupe";
	case LANAPIInterface::RET_GAME_STARTED: return "gameStarted";
	case LANAPIInterface::RET_GAME_EXISTS: return "gameExists";
	case LANAPIInterface::RET_GAME_GONE: return "gameGone";
	case LANAPIInterface::RET_BUSY: return "busy";
	default: return "unknown";
	}
}

/// TheLAN's front end: what it tells the WND screens comes here
class FrontEnd : public LANFrontEnd
{
public:
	virtual void lanLobbyChanged() override
	{
		// (once per change of the lists is enough)
		if (g_events.empty() || g_events.back().kind != "lobby")
			addEvent("lobby");
	}
	virtual void lanGameCreated(LANAPIInterface::ReturnType ret) override
	{
		if (ret == LANAPIInterface::RET_OK)
			g_pending = PENDING_HOST_SETUP;
		else
			addEvent("error", returnText(ret));
	}
	virtual void lanGameJoined(LANAPIInterface::ReturnType ret) override
	{
		if (ret == LANAPIInterface::RET_OK)
			g_pending = PENDING_JOIN_SETUP;
		else
			addEvent("joinFailed", returnText(ret));
	}
	virtual void lanGameChanged() override
	{
		if (g_events.empty() || g_events.back().kind != "changed")
			addEvent("changed");
	}
	virtual void lanGameLeft(Bool hostLeft) override
	{
		g_pending = PENDING_LOBBY;
		g_hostLeft = hostLeft;
	}
	virtual void lanChat(const UnicodeString &player, UnsignedInt ip, const UnicodeString &message,
		LANAPIInterface::ChatType type) override
	{
		// (Zero Hour's texts the game says that Red Alert 3's string table does not have: the front end says its own)
		if (type == LANAPIInterface::LANCHAT_SYSTEM && message.startsWith(L"MISSING:"))
			return;
		RA3Lan::Event e;
		e.kind = "chat";
		e.player = utf8(player);
		e.text = utf8(message);
		e.chatType = type == LANAPIInterface::LANCHAT_EMOTE ? "emote" : type == LANAPIInterface::LANCHAT_SYSTEM ? "system"
			: "normal";
		g_events.push_back(e);
		if (g_events.size() > 256)
			g_events.erase(g_events.begin());
	}
	virtual void lanStartTimer(Int seconds) override
	{
		RA3Lan::Event e;
		e.kind = "timer";
		e.seconds = seconds;
		g_events.push_back(e);
	}
	virtual void lanGameStart() override
	{
		// as RA3Game::startSkirmish: no shell map, no intro
		TheWritableGlobalData->m_shellMapOn = FALSE;
		TheWritableGlobalData->m_playIntro = FALSE;
		g_wasInGame = TRUE;
		LANGameInfo *game = TheLAN ? TheLAN->GetMyGame() : nullptr;
		say("the game starts: %s, seed %d, slot %d", game ? game->getMap().str() : "?", game ? game->getSeed() : 0,
			game ? game->getLocalSlotNum() : -1);
		addEvent("start");
	}
};

FrontEnd g_frontEnd;

/// a map of the cache: its file, its name ("map_mp_2_feasel1"), or a number n (the first multiplayer map with at least
/// n start positions)
const MapMetaData *findMap(const char *name, AsciiString &file)
{
	if (!TheMapCache || !name || !*name)
		return nullptr;
	AsciiString map = name;
	map.toLower();
	if (const MapMetaData *md = TheMapCache->findMap(map))
	{
		file = map;
		return md;
	}
	const Int wanted = atoi(name);
	AsciiString ending;
	ending.format("\\%s.map", map.str());
	for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		const Bool match = wanted > 0 ? it->second.m_isMultiplayer && it->second.m_numPlayers >= wanted
			: it->first.endsWithNoCase(ending.str());
		if (match)
		{
			file = it->first;
			return &it->second;
		}
	}
	return nullptr;
}

/// the host's map: as the map list of Zero Hour's setup screen sets it
void applyMap(LANGameInfo *game, const AsciiString &file)
{
	game->setMap(file);
	AsciiString lower = file;
	lower.toLower();
	std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lower);
	if (it != TheMapCache->end())
	{
		game->getSlot(0)->setMapAvailability(true);
		game->setMapCRC(it->second.m_CRC);
		game->setMapSize(it->second.m_filesize);
		game->resetStartSpots();
		game->adjustSlotsForMap(LAN_SETUP_SLOT_COUNT);
	}
	g_lastMap = file;
}

/// the host's setup changed: everybody accepts it again, everybody is told
void sendSetup(LANGameInfo *game, Bool unaccept = TRUE)
{
	if (unaccept)
		game->resetAccepted();
	TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
	addEvent("changed");
}

LANGameInfo *mySetup(AsciiString &why, Bool hostOnly)
{
	LANGameInfo *game = g_open && TheLAN && g_pending == PENDING_NONE ? TheLAN->GetMyGame() : nullptr;
	if (!game || TheLAN->IsInLobby())
	{
		why = "not in a game's setup";
		return nullptr;
	}
	if (game->isGameInProgress())
	{
		why = "the game has started";
		return nullptr;
	}
	if (hostOnly && !game->amIHost())
	{
		why = "only the host can";
		return nullptr;
	}
	return game;
}

/// into the lobby: TheLAN on the local address, our name, everybody asked where they are (as LanLobbyMenuInit)
bool enterLobby(AsciiString &why)
{
	if (!TheLAN)
	{
		TheLAN = NEW LANAPI();
		g_useFpsLimit = TheGlobalData->m_useFpsLimit;
	}
	else
	{
		TheWritableGlobalData->m_useFpsLimit = g_useFpsLimit;
		TheLAN->reset();
	}
	TheLANFrontEnd = &g_frontEnd;
	LANSocketErrorDetected = FALSE;

	UnsignedInt ip = TheGlobalData->m_defaultIP;
	if (!ip)
	{
		IPEnumeration ips;
		EnumeratedIP *list = ips.getAddresses();
		if (!list)
		{
			why = "no network address";
			return false;
		}
		ip = list->getIP();
	}
	TheLAN->init();
	if (!TheLAN->SetLocalIP(ip))
	{
		why = "the network cannot be used";
		return false;
	}
	g_localIP = ip;
	LANPreferences prefs;
	UnicodeString name = prefs.getUserName();
	name.truncateTo(g_lanPlayerNameLength);
	TheLAN->RequestSetName(name);
	TheLAN->RequestLocations();
	g_pending = PENDING_NONE;
	LANbuttonPushed = FALSE;
	say("in the lobby as %ls on %d.%d.%d.%d", name.str(), PRINTF_IP_AS_4_INTS(ip));
	return true;
}

/// the game we have made: as LanGameOptionsMenuInit for its host
void setUpHostedGame()
{
	LANGameInfo *game = TheLAN->GetMyGame();
	if (!game)
		return;
	LANGameSlot *slot = game->getLANSlot(0);
	slot->setColor(-1);
	slot->setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
	slot->setNATBehavior(FirewallHelperClass::FIREWALL_TYPE_SIMPLE);
	Money cash;
	cash.init();
	if (g_lastMoney)
		cash.deposit(g_lastMoney, FALSE, FALSE);
	else if (TheMultiplayerSettings)
		cash = TheMultiplayerSettings->getDefaultStartingMoney();
	game->setStartingCash(cash);
	game->setSuperweaponRestriction(0);
	game->setRandomCrates(g_lastCrates);
	TheMapCache->updateCache();
	// (the last game's map, else the skirmish's first: Cabana Republic)
	AsciiString file;
	if ((g_lastMap.isEmpty() || !findMap(g_lastMap.str(), file)) && !findMap("map_mp_2_feasel1", file))
		findMap("2", file);
	if (file.isNotEmpty())
		applyMap(game, file);
	TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
	TheLAN->RequestGameAnnounce();
	say("hosting a game on %s", game->getMap().str());
}

/// the game we have joined: as LanGameOptionsMenuInit for the others
void setUpJoinedGame()
{
	LANGameInfo *game = TheLAN->GetMyGame();
	if (!game)
		return;
	TheMapCache->updateCache();
	game->setMapCRC(game->getMapCRC());		// whether we have the map
	game->setMapSize(game->getMapSize());
	TheLAN->RequestHasMap();
	say("joined %ls's game, slot %d", game->getPlayerName(0).str(), game->getLocalSlotNum());
}

const char *slotState(const GameSlot *slot)
{
	switch (slot->getState())
	{
	case SLOT_OPEN: return "open";
	case SLOT_CLOSED: return "closed";
	case SLOT_PLAYER: return "player";
	default:
		break;
	}
	if (slot->getAILevel() >= 0)
		return RA3AI::difficultyName(slot->getAILevel());
	return slot->getState() == SLOT_EASY_AI ? "easy" : slot->getState() == SLOT_MED_AI ? "medium" : "hard";
}

} // namespace

bool RA3Lan::open(AsciiString &why)
{
	if (!TheGlobalData->m_ra3Only)
	{
		why = "not in Red Alert 3 mode";
		return false;
	}
	if (TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
	{
		why = "a game is going on";
		return false;
	}
	if (g_open)
		return true;
	if (!enterLobby(why))
	{
		close();
		return false;
	}
	g_open = TRUE;
	g_wasInGame = FALSE;
	g_events.clear();
	addEvent("lobby");
	return true;
}

void RA3Lan::close()
{
	if (TheLAN)
	{
		if (TheLAN->GetMyGame() && !TheLAN->IsInLobby() && !TheLAN->GetMyGame()->isGameInProgress())
			TheLAN->RequestGameLeave();
		delete TheLAN;	// (its reset tells the lobby we are leaving)
		TheLAN = nullptr;
		TheWritableGlobalData->m_useFpsLimit = g_useFpsLimit;
	}
	if (TheLANFrontEnd == &g_frontEnd)
		TheLANFrontEnd = nullptr;
	LANbuttonPushed = FALSE;
	g_open = FALSE;
	g_pending = PENDING_NONE;
	g_wasInGame = FALSE;
}

bool RA3Lan::isOpen()
{
	return g_open && TheLAN != nullptr;
}

void RA3Lan::update()
{
	if (!g_open || !TheLAN)
		return;
	// the game is a network game (TheNetwork): the lobby waits for it
	if (TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
		return;
	if (g_wasInGame)
	{
		// back from the game: the lobby again (as Zero Hour's score screen goes back to its lobby)
		g_wasInGame = FALSE;
		g_pending = PENDING_LOBBY;
		g_hostLeft = FALSE;
	}
	switch (g_pending)
	{
	case PENDING_HOST_SETUP:
		g_pending = PENDING_NONE;
		LANbuttonPushed = FALSE;
		setUpHostedGame();
		addEvent("created");
		break;
	case PENDING_JOIN_SETUP:
		g_pending = PENDING_NONE;
		LANbuttonPushed = FALSE;
		setUpJoinedGame();
		addEvent("joined");
		break;
	case PENDING_LOBBY:
	{
		AsciiString why;
		const Bool hostLeft = g_hostLeft;
		if (!enterLobby(why))
		{
			addEvent("error", why.str());
			close();
			return;
		}
		addEvent(hostLeft ? "hostLeft" : "left");
		addEvent("lobby");
		break;
	}
	default:
		break;
	}
	if (LANSocketErrorDetected)
	{
		say("network error: leaving the lobby");
		addEvent("error", "network");
		close();
		return;
	}
	TheLAN->update();
}

std::string RA3Lan::localName()
{
	return TheLAN ? utf8(TheLAN->GetMyName()) : std::string();
}

bool RA3Lan::setName(const char *name, AsciiString &why)
{
	if (!isOpen() || !TheLAN->IsInLobby())
	{
		why = "not in the lobby";
		return false;
	}
	UnicodeString n = fromUtf8(name);
	n.trim();
	if (n.isEmpty())
	{
		why = "no name";
		return false;
	}
	n.truncateTo(g_lanPlayerNameLength);
	LANPreferences prefs;
	prefs["UserName"] = UnicodeStringToQuotedPrintable(n);
	prefs.write();
	TheLAN->RequestSetName(n);
	return true;
}

std::vector<RA3Lan::Player> RA3Lan::lobbyPlayers()
{
	std::vector<Player> out;
	if (!isOpen())
		return out;
	for (LANPlayer *p = TheLAN->GetLobbyPlayers(); p; p = p->getNext())
	{
		Player player;
		player.name = utf8(p->getName());
		player.ip = p->getIP();
		out.push_back(player);
	}
	return out;
}

std::vector<RA3Lan::Game> RA3Lan::games()
{
	std::vector<Game> out;
	if (!isOpen())
		return out;
	for (LANGameInfo *g = TheLAN->GetGames(); g; g = g->getNext())
	{
		Game game;
		game.name = utf8(g->getPlayerName(0));
		game.map = g->getMap().str();
		game.ip = g->getIP(0);
		game.inProgress = g->isGameInProgress() != FALSE;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = g->getConstSlot(i);
			if (slot && slot->isOccupied())
				++game.players;
			else if (slot && slot->isOpen())
				++game.open;
		}
		out.push_back(game);
	}
	return out;
}

bool RA3Lan::host(AsciiString &why)
{
	if (!isOpen() || !TheLAN->IsInLobby() || g_pending != PENDING_NONE)
	{
		why = "not in the lobby";
		return false;
	}
	TheLAN->RequestGameCreate(UnicodeString::TheEmptyString, FALSE);
	return true;
}

bool RA3Lan::join(int index, AsciiString &why)
{
	if (!isOpen() || !TheLAN->IsInLobby() || g_pending != PENDING_NONE)
	{
		why = "not in the lobby";
		return false;
	}
	LANGameInfo *game = TheLAN->LookupGameByListOffset(index);
	if (!game)
	{
		why = "no such game";
		return false;
	}
	if (game->isGameInProgress())
	{
		why = "the game has started";
		return false;
	}
	TheLAN->RequestGameJoin(game);
	return true;
}

bool RA3Lan::chat(const char *text, AsciiString &why)
{
	if (!isOpen())
	{
		why = "not in the lobby";
		return false;
	}
	UnicodeString line = fromUtf8(text);
	line.trim();
	if (line.isEmpty())
	{
		why = "nothing to say";
		return false;
	}
	line.truncateTo(g_lanMaxChatLength);
	TheLAN->RequestPlayerChat(line);
	return true;
}

bool RA3Lan::inSetup()
{
	AsciiString why;
	return mySetup(why, FALSE) != nullptr;
}

bool RA3Lan::setup(Setup &out)
{
	AsciiString why;
	LANGameInfo *game = mySetup(why, FALSE);
	if (!game)
		return false;
	out.name = utf8(game->getName());
	out.map = game->getMap().str();
	out.money = game->getStartingCash().countMoney();
	out.randomCrates = game->hasRandomCrates() != FALSE;
	out.host = game->amIHost() != FALSE;
	out.localSlot = game->getLocalSlotNum();
	out.starting = TheLAN->IsStartTimerRunning() != FALSE;
	out.slots.clear();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const LANGameSlot *slot = game->getConstLANSlot(i);
		Slot s;
		s.state = slotState(slot);
		s.name = utf8(slot->getName());
		s.personality = slot->isAI() ? slot->getAIPersonality().str() : "";
		s.faction = slot->getPlayerTemplate();
		s.color = slot->getColor();
		s.team = slot->getTeamNumber();
		s.position = slot->getStartPos();
		s.local = i == out.localSlot;
		s.handicap = slot->getHandicap();
		s.accepted = slot->isAccepted() != FALSE;
		s.hasMap = slot->hasMap() != FALSE;
		s.ip = slot->getIP();
		out.slots.push_back(s);
	}
	return true;
}

bool RA3Lan::leave(AsciiString &why)
{
	if (!mySetup(why, FALSE))
		return false;
	TheLAN->RequestGameLeave();
	return true;
}

bool RA3Lan::setMap(const char *map, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	AsciiString file;
	const MapMetaData *md = findMap(map, file);
	if (!md || !md->m_isMultiplayer)
	{
		why.format("no multiplayer map %s", map ? map : "");
		return false;
	}
	applyMap(game, file);
	for (Int i = 0; i < MAX_SLOTS; ++i)
		game->getSlot(i)->setStartPos(-1);
	sendSetup(game);
	return true;
}

bool RA3Lan::setMoney(unsigned money, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	Money cash;
	cash.init();
	cash.deposit(money, FALSE, FALSE);
	game->setStartingCash(cash);
	g_lastMoney = money;
	sendSetup(game);
	return true;
}

bool RA3Lan::setHandicap(int index, int percent, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, FALSE);
	if (!game)
		return false;
	if (!game->amIHost())
	{
		if (index != game->getLocalSlotNum())
		{
			why = "not our slot";
			return false;
		}
		AsciiString options;
		options.format("Handicap=%d", percent);		// (the host checks it: OnGameOptions)
		TheLAN->RequestGameOptions(options, true);
		return true;
	}
	if (index < 0 || index >= MAX_SLOTS || !game->getConstSlot(index)->isOccupied())
	{
		why = "nobody plays that slot";
		return false;
	}
	game->getSlot(index)->setHandicap(percent);
	sendSetup(game);
	return true;
}

bool RA3Lan::setRandomCrates(bool on, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	game->setRandomCrates(on);
	g_lastCrates = on;
	sendSetup(game);
	return true;
}

bool RA3Lan::setSlot(int index, const char *state, const char *personality, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	if (index < 0 || index >= MAX_SLOTS || index == game->getLocalSlotNum())
	{
		why = "not a slot that can be changed";
		return false;
	}
	const std::string st = state ? state : "";
	SlotState to;
	Int level = -1;
	if (st == "open")
		to = SLOT_OPEN;
	else if (st == "closed")
		to = SLOT_CLOSED;
	else if ((level = RA3AI::difficultyByName(st.c_str())) >= 0)
		to = level == 0 ? SLOT_EASY_AI : level == 1 ? SLOT_MED_AI : SLOT_BRUTAL_AI;
	else
	{
		why.format("no slot state %s", st.c_str());
		return false;
	}
	if (to != SLOT_CLOSED)
	{
		const MapMetaData *md = TheMapCache->findMap(game->getMap());
		Int used = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (i != index && game->getConstSlot(i)->getState() != SLOT_CLOSED)
				++used;
		if (md && used >= md->m_numPlayers)
		{
			why.format("the map has %d start positions", md->m_numPlayers);
			return false;
		}
	}
	LANGameSlot *slot = game->getLANSlot(index);
	if (slot->getState() == SLOT_PLAYER)
	{
		// a player put out (as Zero Hour's setup screen does it)
		UnicodeString name = game->getPlayerName(index);
		slot->setState(to);
		game->resetAccepted();
		TheLAN->OnPlayerLeave(name);
	}
	else
		slot->setState(to);
	if (level >= 0)
	{
		slot->setAIProfile(level, AsciiString(personality ? personality : ""));
		AsciiString key;
		key.format("GUI:%sAI", RA3AI::difficultyName(level));
		Bool exists = FALSE;
		const UnicodeString name = TheGameText ? TheGameText->fetch(key, &exists) : UnicodeString();
		if (exists)
			slot->setName(name);
	}
	else
		slot->setAIProfile(-1, AsciiString::TheEmptyString);
	sendSetup(game);
	return true;
}

namespace
{
/// CSE_RA3_LAN_RULES_OLD=1, and the other games: the setup's rules as Zero Hour's screens have them
bool ownRules()
{
	static const char *old = getenv("CSE_RA3_LAN_RULES_OLD");
	return Sage::isRedAlert3Family() && !(old != nullptr && old[0] == '1');
}

/// (6537C0, E1) the host gives a start position away: whoever had it has none now
void vacate(LANGameInfo *game, Int position, Int except)
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (i != except && game->getConstSlot(i)->getStartPos() == position)
			game->getSlot(i)->setStartPos(-1);
}

/** a slot's faction, colour, team and start position; -3: as it is. (665280, 6537C0, 653580, E1) the numbers in range; an observer has no
	colour, no place and no team (62C8D0). That a colour is one player's only: ours, 1.12's place for it was not found */
bool setOptions(LANGameInfo *game, Int index, Int faction, Int color, Int team, Int position, AsciiString &why)
{
	LANGameSlot *slot = game->getLANSlot(index);
	if (faction != -3)
	{
		if (faction != PLAYERTEMPLATE_RANDOM && faction != PLAYERTEMPLATE_OBSERVER
			&& (faction < 0 || faction >= ThePlayerTemplateStore->getPlayerTemplateCount()))
		{
			why.format("no faction %d", faction);
			return false;
		}
		if (faction == PLAYERTEMPLATE_OBSERVER && slot->isAI())
		{
			why = "a computer does not watch";
			return false;
		}
	}
	if (color != -3 && color != -1)
	{
		if (color < 0 || color >= TheMultiplayerSettings->getNumColors())
		{
			why.format("no colour %d", color);
			return false;
		}
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (i != index && game->getConstSlot(i)->getColor() == color)
			{
				why = "the colour is taken";
				return false;
			}
	}
	if (team != -3 && (team < -1 || team >= MAX_SLOT_TEAMS))
	{
		why.format("no team %d", team + 1);
		return false;
	}
	if (position != -3 && position != -1)
	{
		const MapMetaData *md = TheMapCache->findMap(game->getMap());
		if (position < 0 || (md && position >= md->m_numPlayers))
		{
			why.format("no start position %d", position + 1);
			return false;
		}
		if (ownRules())
			vacate(game, position, index);
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (i != index && game->getConstSlot(i)->getStartPos() == position)
			{
				why = "the start position is taken";
				return false;
			}
	}
	if (faction != -3)
	{
		slot->setPlayerTemplate(faction);
		if (faction == PLAYERTEMPLATE_OBSERVER)
		{
			slot->setColor(-1);
			slot->setStartPos(-1);
			slot->setTeamNumber(-1);
			return true;
		}
	}
	if (color != -3)
		slot->setColor(color);
	if (team != -3)
		slot->setTeamNumber(team);
	if (position != -3)
		slot->setStartPos(position);
	return true;
}
}

bool RA3Lan::setSlotOptions(int index, int faction, int color, int team, int position, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	if (index < 0 || index >= MAX_SLOTS || !(index == game->getLocalSlotNum() || game->getConstSlot(index)->isAI()))
	{
		why = "the host sets its own slot and the computers'";
		return false;
	}
	if (!setOptions(game, index, faction, color, team, position, why))
		return false;
	sendSetup(game);
	return true;
}

bool RA3Lan::setSeed(int seed, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	game->setSeed(seed);
	sendSetup(game, FALSE);
	return true;
}

bool RA3Lan::setMine(int faction, int color, int team, int position, AsciiString &why)
{
	LANGameInfo *game = mySetup(why, FALSE);
	if (!game)
		return false;
	if (game->amIHost())
		return setSlotOptions(game->getLocalSlotNum(), faction, color, team, position, why);
	// asked of the host (it checks them: OnGameOptions)
	AsciiString options;
	if (faction != -3)
	{
		options.format("PlayerTemplate=%d", faction);
		TheLAN->RequestGameOptions(options, true);
	}
	if (color != -3)
	{
		options.format("Color=%d", color);
		TheLAN->RequestGameOptions(options, true);
	}
	if (team != -3)
	{
		options.format("Team=%d", team);
		TheLAN->RequestGameOptions(options, true);
	}
	if (position != -3)
	{
		options.format("StartPos=%d", position);
		TheLAN->RequestGameOptions(options, true);
	}
	return true;
}

bool RA3Lan::accept(AsciiString &why)
{
	LANGameInfo *game = mySetup(why, FALSE);
	if (!game)
		return false;
	if (game->amIHost())
	{
		why = "the host starts the game";
		return false;
	}
	const GameSlot *slot = game->getConstSlot(game->getLocalSlotNum());
	if (!slot || !slot->hasMap())
	{
		why = "we do not have the map";
		return false;
	}
	TheLAN->RequestAccept();
	return true;
}

namespace
{
/// (632550, E1) who is in the game: the people who play, the computers, and the first of the people without the map, or who has not accepted
struct Present
{
	Int players = 0;
	Int computers = 0;
	const GameSlot *withoutMap = nullptr;
	const GameSlot *undecided = nullptr;

	explicit Present(const LANGameInfo *game)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *slot = game->getConstSlot(i);
			if (slot->isAI())
				++computers;
			if (!slot->isHuman())
				continue;
			if (slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
				++players;
			if (withoutMap == nullptr && !slot->hasMap())
				withoutMap = slot;
			if (undecided == nullptr && !slot->isAccepted())
				undecided = slot;
		}
	}
};

/// (B2CC30, E1) every start position somebody has is one of the map's, and his alone
bool placesRight(const LANGameInfo *game, Int places)
{
	std::vector<bool> taken(static_cast<size_t>(MAX_SLOTS), false);
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const Int at = game->getConstSlot(i)->getStartPos();
		if (at == -1)
			continue;
		if (at < 0 || at >= places || at >= MAX_SLOTS || taken[static_cast<size_t>(at)])
			return false;
		taken[static_cast<size_t>(at)] = true;
	}
	return true;
}
}

bool RA3Lan::start(AsciiString &why)
{
	// (B2CEA0, E1) in this order: it is not starting already and we are the host, who agrees to it; enough people play (one, GUI:NEEDHUMANPLAYERS:
	// how many 1.12 wants in its LAN games is set where the screen is made, not read); no more play than the map has places for
	// (LAN:TOOMANYPLAYERS); the places are right (B2CC30); everybody, the ones who only watch too, agrees
	LANGameInfo *game = mySetup(why, TRUE);
	if (!game)
		return false;
	if (TheLAN->IsStartTimerRunning())
	{
		why = "the game is starting";
		return false;
	}
	game->getLANSlot(0)->setAccept();
	const Present present(game);
	const MapMetaData *md = TheMapCache->findMap(game->getMap());
	const Int places = md != nullptr ? md->m_numPlayers : 0;
	if (present.players + (ownRules() ? 0 : present.computers) < 1)
	{
		why = "nobody plays";
		return false;
	}
	if (present.players + present.computers > places)
	{
		why.format("%d players on a map for %d", present.players + present.computers, places);
		return false;
	}
	if (ownRules() && !placesRight(game, places))
	{
		game->resetStartSpots();
		sendSetup(game);
		why = "the start positions were not right: they are free again";
		return false;
	}
	if (present.withoutMap != nullptr)
	{
		why.format("%s does not have the map", utf8(present.withoutMap->getName()).c_str());
		return false;
	}
	if (present.undecided != nullptr)
	{
		why.format("%s has not accepted", utf8(present.undecided->getName()).c_str());
		return false;
	}
	game->closeOpenSlots();
	const Int seconds = TheMultiplayerSettings ? TheMultiplayerSettings->getStartCountdownTimerSeconds() : 0;
	TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
	if (seconds)
		TheLAN->RequestGameStartTimer(seconds);
	else
		TheLAN->RequestGameStart();
	return true;
}

std::vector<RA3Lan::Event> RA3Lan::events()
{
	std::vector<Event> out;
	out.swap(g_events);
	return out;
}
