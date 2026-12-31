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

// TestSkirmish.cpp -- CustomSageEngine: start a skirmish from the command line (see TestSkirmish.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/TestSkirmish.h"

#include "Common/GameEngine.h"
#include "Common/FramePacer.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/MapUtil.h"
#include "GameClient/RA3Lan.h"
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"

#include "MiniDumper/MiniDumper.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace
{

Bool g_started = FALSE;		///< this process started a game with -skirmish
Bool g_reported = FALSE;
Bool g_saved = FALSE;			///< -testSaveAtFrame done
AsciiString g_resaveName;		///< -testResaveAfterLoad: still to do, under this name

void say(const char *fmt, ...)
{
	char buf[2048];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	DEBUG_LOG(("[skirmish] %s", buf));
	fprintf(stderr, "[skirmish] %s\n", buf);
	fflush(stderr);
}

/// The map: a map file name, or part of one ('_' matching a space).
const MapMetaData *findMap(AsciiString name, AsciiString &mapName)
{
	if (!TheMapCache)
		return nullptr;
	name.toLower();
	const MapMetaData *md = TheMapCache->findMap(name);
	if (md)
	{
		mapName = name;
		return md;
	}

	// A number: the first multiplayer map with at least that many start positions.
	const Int wanted = atoi(name.str());
	if (wanted > 0)
	{
		for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
		{
			if (it->second.m_isMultiplayer && it->second.m_numPlayers >= wanted)
			{
				mapName = it->first;
				return &it->second;
			}
		}
		return nullptr;
	}

	AsciiString pattern;
	for (const char *c = name.str(); *c; ++c)
		pattern.concat(*c == '_' ? ' ' : *c);
	for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		if (it->second.m_isMultiplayer && strstr(it->first.str(), pattern.str()) != nullptr)
		{
			mapName = it->first;
			return &it->second;
		}
	}
	return nullptr;
}

/// Press a button (layout.wnd:Name) as a click would.
Bool pressButton(const char *name)
{
	GameWindow *button = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY(name));
	// as a click: not on a hidden or disabled button (a disabled start button means the start
	// countdown runs; pressing it again would restart it)
	if (!button || !button->winGetInstanceData() || button->winIsHidden()
		|| !BitIsSet(button->winGetStatus(), WIN_STATUS_ENABLED))
		return FALSE;
	TheWindowManager->winSendSystemMsg(button->winGetInstanceData()->getOwner(), GBM_SELECTED,
		(WindowMsgData)button, button->winGetWindowId());
	return TRUE;
}

// -lanTest: the steps of a LAN game set up by itself
enum LanTestStep { LANTEST_START, LANTEST_LOBBY, LANTEST_SETUP, LANTEST_DONE };
LanTestStep g_lanStep = LANTEST_START;
UnsignedInt g_lanStepFrame = 0;		///< client frame the step began
UnsignedInt g_lanLastTry = 0;			///< client frame of the last join / accept / start
Bool g_lanMapSet = FALSE;

void lanTestStep(LanTestStep step, UnsignedInt frame)
{
	g_lanStep = step;
	g_lanStepFrame = frame;
}

/// (R9.1) -lanTest in Red Alert 3 mode: a slot's faction (Allies, Soviet, Japan by turns) and team (-skirmishTeams k:
/// slot i in team i % k)
void ra3LanTestOptions(Int slot, Int &faction, Int &team)
{
	static const char *const FACTIONS[] = { "FactionAllies", "FactionSoviet", "FactionJapan" };
	faction = ThePlayerTemplateStore ? ThePlayerTemplateStore->getTemplateNumByName(AsciiString(FACTIONS[slot % 3])) : -1;
	if (faction < 0)
		faction = PLAYERTEMPLATE_RANDOM;
	team = TheGlobalData->m_testSkirmishTeams > 0 ? slot % TheGlobalData->m_testSkirmishTeams : -1;
}

Bool g_lanMineSet = FALSE;	///< (R9.1) a player joining has asked for its faction and team
Bool g_quitOutOfGame = FALSE;	///< (R9.6) CSE_LAN_TEST_QUIT_TEAM: left the game, quit once out of it

/// (R9.1) -lanTest in Red Alert 3 mode: no WND screens there; RA3Lan does what their buttons did. (R9.4) The waits are
/// in milliseconds, not client frames: with -noFPSLimit the front end's frames are a fraction of a millisecond, and the
/// LAN's own actions (a join: 5 seconds) are timed by the clock
UnsignedInt g_ra3StepMs = 0;		///< when the step began (timeGetTime)
UnsignedInt g_ra3LastTryMs = 0;	///< the last join / start / accept

void ra3LanTestStep(LanTestStep step)
{
	lanTestStep(step, 0);
	g_ra3StepMs = timeGetTime();
}

void ra3LanTestUpdate(Bool host, UnsignedInt frame)
{
	AsciiString why;
	const UnsignedInt now = timeGetTime();
	// what went wrong (the joins refused, ...)
	for (const RA3Lan::Event &e : RA3Lan::events())
		if (e.kind == "joinFailed" || e.kind == "error" || e.kind == "hostLeft")
			say("lan test: %s %s", e.kind.c_str(), e.text.c_str());
	switch (g_lanStep)
	{
	case LANTEST_START:
		if (frame >= 30 && !(TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()))
		{
			if (RA3Lan::open(why))
			{
				say("lan test: in the lobby as %s (%s)", host ? "host" : "join", RA3Lan::localName().c_str());
				ra3LanTestStep(LANTEST_LOBBY);
			}
			else
			{
				say("lan test: no lobby: %s", why.str());
				ra3LanTestStep(LANTEST_DONE);
			}
		}
		break;

	case LANTEST_LOBBY:
	{
		if (now < g_ra3StepMs + 2000)
			break;
		RA3Lan::Setup setup;
		if (RA3Lan::setup(setup))
		{
			say("lan test: in the game setup, slot %d", setup.localSlot);
			g_lanMineSet = FALSE;
			ra3LanTestStep(LANTEST_SETUP);
			break;
		}
		// (a join waits for its answer: 5 seconds at most)
		if (g_ra3LastTryMs != 0 && now < g_ra3LastTryMs + 6000)
			break;
		g_ra3LastTryMs = now;
		if (host)
		{
			if (RA3Lan::host(why))
				say("lan test: hosting a game");
		}
		else
		{
			const std::vector<RA3Lan::Game> games = RA3Lan::games();
			if (!games.empty() && RA3Lan::join(0, why))
				say("lan test: joining %s's game", games[0].name.c_str());
		}
		break;
	}

	case LANTEST_SETUP:
	{
		RA3Lan::Setup setup;
		if (!RA3Lan::setup(setup))
		{
			// (the game starting: GameLogic has it a frame later)
			if (!RA3Lan::isOpen() || (TheLAN && TheLAN->GetMyGame() && TheLAN->GetMyGame()->isGameInProgress()))
				break;
			say("lan test: back in the lobby");
			g_lanMapSet = FALSE;
			g_ra3LastTryMs = 0;
			ra3LanTestStep(LANTEST_LOBBY);
			break;
		}
		if (host)
		{
			if (!g_lanMapSet && now >= g_ra3StepMs + 1000)
			{
				g_lanMapSet = TRUE;
				if (!RA3Lan::setMap(TheGlobalData->m_lanTestMap.str(), why))
					say("lan test: no map %s: %s", TheGlobalData->m_lanTestMap.str(), why.str());
				RA3Lan::setSeed(TheGlobalData->m_testSkirmishSeed, why);
				Int faction, team;
				ra3LanTestOptions(0, faction, team);
				RA3Lan::setSlotOptions(0, faction, -3, team, -3, why);
				// computers (hard and brutal by turns) in the first open slots: the players joining get the later slots
				RA3Lan::setup(setup);
				Int ai = 0;
				for (Int i = 1; i < (Int)setup.slots.size() && ai < TheGlobalData->m_lanTestAI; ++i)
				{
					if (setup.slots[i].state != "open")
						continue;
					if (!RA3Lan::setSlot(i, ai % 2 ? "brutal" : "hard", "", why))
					{
						say("lan test: no computer in slot %d: %s", i, why.str());
						break;
					}
					ra3LanTestOptions(i, faction, team);
					RA3Lan::setSlotOptions(i, faction, -3, team, -3, why);
					++ai;
				}
				RA3Lan::setup(setup);
				say("lan test: map %s, %d computers", setup.map.c_str(), ai);
				g_ra3LastTryMs = now;
			}
			Int humans = 0;
			Bool ready = TRUE;
			for (size_t i = 0; i < setup.slots.size(); ++i)
			{
				const RA3Lan::Slot &slot = setup.slots[i];
				if (slot.state != "player")
					continue;
				++humans;
				if (i != 0 && (!slot.accepted || !slot.hasMap))
					ready = FALSE;
			}
			if (g_lanMapSet && ready && humans >= TheGlobalData->m_lanTestPlayers && !setup.starting
				&& now >= g_ra3LastTryMs + 5000)
			{
				g_ra3LastTryMs = now;
				if (RA3Lan::start(why))
					say("lan test: %d players ready, starting", humans);
				else
					say("lan test: cannot start: %s", why.str());
			}
		}
		else
		{
			if (!g_lanMineSet && now >= g_ra3StepMs + 1000)
			{
				g_lanMineSet = TRUE;
				Int faction, team;
				ra3LanTestOptions(setup.localSlot, faction, team);
				RA3Lan::setMine(faction, -3, team, -3, why);
				g_ra3LastTryMs = now;
			}
			const RA3Lan::Slot *mine = setup.localSlot >= 0 ? &setup.slots[setup.localSlot] : nullptr;
			if (g_lanMineSet && mine && mine->hasMap && !mine->accepted && now >= g_ra3LastTryMs + 2000)
			{
				g_ra3LastTryMs = now;
				if (RA3Lan::accept(why))
					say("lan test: accepted the game's setup");
			}
		}
		break;
	}

	default:
		break;
	}
}

/// -lanTest, every client frame until the game starts
void lanTestUpdate(UnsignedInt frame)
{
	const AsciiString &role = TheGlobalData->m_lanTestRole;
	if (role.isEmpty() || g_lanStep == LANTEST_DONE)
		return;
	const Bool host = role.compareNoCase("host") == 0;

	if (TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
	{
		say("lan test: the game started (%s, slot %d)", host ? "host" : "join",
			TheGameInfo ? TheGameInfo->getLocalSlotNum() : -1);
		lanTestStep(LANTEST_DONE, frame);
		return;
	}

	if (TheGlobalData->m_ra3Only)
	{
		ra3LanTestUpdate(host, frame);
		return;
	}

	switch (g_lanStep)
	{
	case LANTEST_START:
		if (frame >= 30 && TheShell && TheShell->isShellActive())
		{
			TheShell->push("Menus/LanLobbyMenu.wnd");
			say("lan test: opened the LAN lobby as %s", host ? "host" : "join");
			lanTestStep(LANTEST_LOBBY, frame);
		}
		break;

	case LANTEST_LOBBY:
		if (!TheLAN || frame < g_lanStepFrame + 60)
			break;
		if (TheLAN->GetMyGame() && TheLAN->GetMyGame()->isInGame())
		{
			say("lan test: in the game setup, slot %d", TheLAN->GetMyGame()->getLocalSlotNum());
			lanTestStep(LANTEST_SETUP, frame);
			break;
		}
		if (frame < g_lanLastTry + 90)
			break;
		g_lanLastTry = frame;
		if (host)
		{
			if (pressButton("LanLobbyMenu.wnd:ButtonHost"))
				say("lan test: hosting a game");
		}
		else if (LANGameInfo *game = TheLAN->LookupGameByListOffset(0))
		{
			TheLAN->RequestGameJoin(game);
			say("lan test: joining %ls", game->getName().str());
		}
		break;

	case LANTEST_SETUP:
	{
		LANGameInfo *game = TheLAN ? TheLAN->GetMyGame() : nullptr;
		if (!game)
			break;
		if (host)
		{
			Bool LanTestScreenReady();
			if (!g_lanMapSet && frame >= g_lanStepFrame + 30 && LanTestScreenReady())
			{
				g_lanMapSet = TRUE;
				AsciiString mapName;
				if (findMap(TheGlobalData->m_lanTestMap, mapName))
				{
					void LanTestSetMapAndAI(AsciiString map, Int aiPlayers);
					LanTestSetMapAndAI(mapName, TheGlobalData->m_lanTestAI);
					say("lan test: map %s, %d AI players", mapName.str(), TheGlobalData->m_lanTestAI);
				}
				else
				{
					say("lan test: no map %s", TheGlobalData->m_lanTestMap.str());
				}
			}
			Int humans = 0;
			Bool ready = TRUE;
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				const GameSlot *slot = game->getConstSlot(i);
				if (!slot || !slot->isHuman())
					continue;
				++humans;
				if (i != 0 && (!slot->isAccepted() || !slot->hasMap()))
					ready = FALSE;
			}
			if (g_lanMapSet && ready && humans >= TheGlobalData->m_lanTestPlayers && frame >= g_lanLastTry + 150 && LanTestScreenReady())
			{
				g_lanLastTry = frame;
				if (pressButton("LanGameOptionsMenu.wnd:ButtonStart"))
					say("lan test: %d players ready, pressed start", humans);
			}
		}
		else
		{
			Bool LanTestScreenReady();
			const GameSlot *slot = game->getConstSlot(game->getLocalSlotNum());
			if (slot && slot->hasMap() && !slot->isAccepted() && frame >= g_lanLastTry + 60 && LanTestScreenReady())
			{
				g_lanLastTry = frame;
				if (pressButton("LanGameOptionsMenu.wnd:ButtonStart"))
					say("lan test: accepted the game options");
			}
		}
		break;
	}

	default:
		break;
	}
}

} // namespace

void TestSkirmish::start()
{
	if (TheGlobalData && TheGlobalData->m_testResaveAfterLoad && TheGlobalData->m_loadSaveGame.isNotEmpty())
	{
		// remember the name now: loading the save clears m_loadSaveGame
		AsciiString base = TheGlobalData->m_loadSaveGame;
		const char *slash = base.reverseFind('\\');
		if (slash)
			base = slash + 1;
		if (base.endsWithNoCase(".sav"))
			base.truncateBy(4);
		g_resaveName.format("%s_resave.sav", base.str());
		g_started = TRUE;	// report the loaded game too
	}

	if (!TheGlobalData || TheGlobalData->m_testSkirmishMap.isEmpty())
		return;

	AsciiString map;
	const MapMetaData *md = findMap(TheGlobalData->m_testSkirmishMap, map);
	if (!md)
	{
		say("map %s not found", TheGlobalData->m_testSkirmishMap.str());
		return;
	}

	const Bool observe = TheGlobalData->m_testSkirmishObserve;
	Int aiCount = max(0, min(TheGlobalData->m_testSkirmishAI, MAX_PLAYING_SLOTS - (observe ? 0 : 1)));
	const Int startSpots = md->m_numPlayers;
	if (aiCount + (observe ? 0 : 1) > startSpots)
	{
		aiCount = max(0, startSpots - (observe ? 0 : 1));
		say("%s has %d start positions: %d AI", map.str(), startSpots, aiCount);
	}
	const Int playing = aiCount + (observe ? 0 : 1);
	const Int observers = max(0, min(TheGlobalData->m_testSkirmishObservers, MAX_SLOTS - 1 - aiCount));
	const Int teams = TheGlobalData->m_testSkirmishTeams >= 2 ? min(TheGlobalData->m_testSkirmishTeams, MAX_SLOT_TEAMS) : 0;

	if (!TheSkirmishGameInfo)
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->setLocalIP(TheSkirmishGameInfo->getSlot(0)->getIP());
	TheSkirmishGameInfo->enterGame();

	Int playingIndex = 0;
	Int slotIndex = 0;

	// the local player
	{
		GameSlot human;
		human.setState(SLOT_PLAYER, UnicodeString(L"Player"));
		if (observe)
		{
			human.setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
		}
		else
		{
			human.setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
			human.setTeamNumber(teams ? playingIndex % teams : -1);
			++playingIndex;
		}
		TheSkirmishGameInfo->setSlot(slotIndex++, human);
	}

	for (Int i = 0; i < aiCount; ++i)
	{
		GameSlot ai;
		ai.setState(SLOT_BRUTAL_AI);
		ai.setPlayerTemplate(PLAYERTEMPLATE_RANDOM);
		ai.setTeamNumber(teams ? playingIndex % teams : -1);
		++playingIndex;
		TheSkirmishGameInfo->setSlot(slotIndex++, ai);
	}

	for (Int i = 0; i < observers; ++i)
	{
		UnicodeString name;
		name.format(L"Observer%d", i + 1);
		GameSlot observer;
		observer.setState(SLOT_PLAYER, name);
		observer.setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
		TheSkirmishGameInfo->setSlot(slotIndex++, observer);
	}

	for (; slotIndex < MAX_SLOTS; ++slotIndex)
	{
		GameSlot closed;
		closed.setState(SLOT_CLOSED);
		TheSkirmishGameInfo->setSlot(slotIndex, closed);
	}

	if (TheMultiplayerSettings)
		TheSkirmishGameInfo->setStartingCash(TheMultiplayerSettings->getDefaultStartingMoney());
	TheSkirmishGameInfo->setMap(map);
	TheSkirmishGameInfo->setMapCRC(md->m_CRC);
	TheSkirmishGameInfo->setMapSize(md->m_filesize);
	TheSkirmishGameInfo->setSeed(TheGlobalData->m_testSkirmishSeed);
	TheSkirmishGameInfo->startGame(0);

	TheWritableGlobalData->m_mapName = map;
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	InitRandom(TheSkirmishGameInfo->getSeed());
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SKIRMISH);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	// the frame rate limit of the game (as the skirmish screen sets it); not with -noFPSLimit
	if (!TheGlobalData->m_noFpsLimit)
		msg->appendIntegerArgument(30);

	// -testLogicFps: the game speed (e.g. 120 = four times as fast, the drawing keeps its own rate)
	if (TheGlobalData->m_testLogicFps > 0 && TheFramePacer)
	{
		TheFramePacer->setLogicTimeScaleFps(TheGlobalData->m_testLogicFps);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}

	g_started = TRUE;
	g_reported = FALSE;
	say("starting %s: %d playing (%d AI%s), %d observer slots, %s, seed %d, %d slot list entries, rules %d",
		map.str(), playing, aiCount, observe ? ", local player observes" : "", observers,
		teams ? "teams" : "free for all", TheSkirmishGameInfo->getSeed(),
		GetGameInfoSlotEntryCount(*TheSkirmishGameInfo), TheSkirmishGameInfo->getRulesVersion());
}

namespace
{
struct ObjectCounts
{
	Int structures;
	Int others;
};

void countObject(Object *obj, void *userData)
{
	ObjectCounts *counts = (ObjectCounts *)userData;
	if (obj->isEffectivelyDead())
		return;
	if (obj->isKindOf(KINDOF_STRUCTURE))
		++counts->structures;
	else
		++counts->others;
}

void reportPlayers(UnsignedInt frame)
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		const Int slot = ThePlayerList->getSlotIndex(i);
		if (!player || slot < 0 || player->isPlayerObserver())
			continue;
		ObjectCounts counts = { 0, 0 };
		player->iterateObjects(countObject, &counts);
		say("frame %5u player %2d slot %2d: %3d buildings, %4d other objects, $%u", frame, i, slot,
			counts.structures, counts.others, player->getMoney()->countMoney());
	}
}
} // namespace

void TestSkirmish::update()
{
	// -skirmishReport: periodic report of every playing player (reads only)
	if (g_started && g_reported && TheGlobalData->m_testSkirmishReport > 0 && TheGameLogic && TheGameLogic->isInGame()
		&& !TheGameLogic->isInShellGame() && TheGameLogic->getFrame() % TheGlobalData->m_testSkirmishReport == 0)
	{
		reportPlayers(TheGameLogic->getFrame());
	}

	// CSE_SKIRMISH_REPORT=1: also report games played back from replays
	static const Bool s_reportReplays = getenv("CSE_SKIRMISH_REPORT") != nullptr;
	const Bool replay = s_reportReplays && TheRecorder && TheRecorder->isPlaybackMode();
	if ((!g_started && !replay) || g_reported || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	if (TheGameLogic->getFrame() < 1)
		return;
	g_reported = TRUE;

	const Int playerCount = ThePlayerList->getPlayerCount();
	say("in game: %d players, %s save/CRC layout (%d per-player entries), rules %d", playerCount,
		Xfer::isWidePlayerLayout() ? "wide" : "original", Xfer::getPlayerLayoutCount(),
		TheGameInfo ? TheGameInfo->getRulesVersion() : -1);
	for (Int i = 0; i < playerCount; ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player)
			continue;
		const PlayerTemplate *pt = player->getPlayerTemplate();
		const Int slot = ThePlayerList->getSlotIndex(i);
		AsciiString name;
		name.translate(player->getPlayerDisplayName());
		say("  player %2d: slot %2d, %-12s %-24s%s color %06X", i, slot, name.str(),
			pt ? KEYNAME(pt->getNameKey()).str() : "-", player->isPlayerObserver() ? " observer" : "",
			(UnsignedInt)player->getPlayerColor() & 0xFFFFFF);
	}
	if (TheGameInfo)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *s = TheGameInfo->getConstSlot(i);
			if (s && s->isOccupied())
				say("  slot %2d: team %d, start %d, color %d, template %d", i, s->getTeamNumber(),
					s->getStartPos(), s->getColor(), s->getPlayerTemplate());
		}
	}
}

void TestSkirmish::reset()
{
	g_reported = FALSE;
}

namespace
{
std::atomic<UnsignedInt> g_hangBeat{0};	///< (R9.6) client frames, for CSE_HANG_DUMP

/// (R9.6) CSE_HANG_DUMP=<seconds>: when the client's frames stop that long, a minimal dump (every thread's stack) in the
/// crash dumps' folder, once: where a hung instance is
void hangWatch()
{
	static Bool started = FALSE;
	g_hangBeat.fetch_add(1, std::memory_order_relaxed);
	if (started)
		return;
	started = TRUE;
	const char *v = getenv("CSE_HANG_DUMP");
	const Int secs = v ? atoi(v) : 0;
	if (secs <= 0)
		return;
	std::thread([secs]()
	{
		UnsignedInt last = g_hangBeat.load();
		Int still = 0;
		for (;;)
		{
			::Sleep(1000);
			const UnsignedInt beat = g_hangBeat.load();
			if (beat != last)
			{
				last = beat;
				still = 0;
				continue;
			}
			if (++still >= secs)
			{
				fprintf(stderr, "[hang] no client frame for %d seconds: a dump\n", secs);
				fflush(stderr);
				if (TheMiniDumper && TheMiniDumper->IsInitialized())
					TheMiniDumper->TriggerMiniDump(DumpType_Minimal);
				fprintf(stderr, "[hang] dumped\n");
				fflush(stderr);
				return;
			}
		}
	}).detach();
}
} // namespace

void TestSkirmish::clientUpdate()
{
	hangWatch();

	// -testScreen, -testClick: shell screens (counted in client frames, the shell has no logic frames)
	static UnsignedInt s_clientFrame = 0;
	static Bool s_screenPushed = FALSE;
	static Bool s_clicked = FALSE;
	++s_clientFrame;
	if (TheGlobalData->m_testScreen.isNotEmpty() && !s_screenPushed && s_clientFrame >= 30 && TheShell && TheShell->isShellActive())
	{
		s_screenPushed = TRUE;
		TheShell->push(TheGlobalData->m_testScreen);
		say("opened %s at client frame %u", TheGlobalData->m_testScreen.str(), s_clientFrame);
	}
	if (TheGlobalData->m_testClick.isNotEmpty() && !s_clicked && s_clientFrame >= (UnsignedInt)TheGlobalData->m_testClickFrame)
	{
		s_clicked = TRUE;
		GameWindow *button = TheWindowManager->winGetWindowFromId(nullptr, NAMEKEY(TheGlobalData->m_testClick));
		if (button && button->winGetInstanceData())
		{
			TheWindowManager->winSendSystemMsg(button->winGetInstanceData()->getOwner(), GBM_SELECTED,
				(WindowMsgData)button, button->winGetWindowId());
			say("pressed %s at client frame %u", TheGlobalData->m_testClick.str(), s_clientFrame);
		}
		else
		{
			say("button %s not found", TheGlobalData->m_testClick.str());
		}
	}

	lanTestUpdate(s_clientFrame);

	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame()
		|| TheGameLogic->isLoadingMap() || TheGameLogic->isLoadingSave())
	{
		// (R9.6) out of the game CSE_LAN_TEST_QUIT_TEAM left
		if (g_quitOutOfGame && TheGameLogic && !TheGameLogic->isInGame())
		{
			say("quitting after leaving the game");
			TheGameEngine->setQuitting(TRUE);
			g_quitOutOfGame = FALSE;
		}
		return;
	}
	const UnsignedInt frame = TheGameLogic->getFrame();

	if (g_resaveName.isNotEmpty())
	{
		AsciiString name = g_resaveName;
		g_resaveName.clear();
		SaveResult result = TheGameState->saveGame(name, UnicodeString(L"CustomSageEngine resave test"), SAVE_FILE_TYPE_NORMAL);
		say("resaved the loaded game as %s at frame %u: %s", name.str(), frame, result.saveCode == SC_OK ? "ok" : "FAILED");
	}

	if (TheGlobalData->m_testSaveAtFrame > 0 && !g_saved && frame >= (UnsignedInt)TheGlobalData->m_testSaveAtFrame)
	{
		g_saved = TRUE;
		AsciiString name;
		name.format("test_frame%d.sav", TheGlobalData->m_testSaveAtFrame);
		SaveResult result = TheGameState->saveGame(name, UnicodeString(L"CustomSageEngine save test"), SAVE_FILE_TYPE_NORMAL);
		say("saved %s at frame %u: %s", name.str(), frame, result.saveCode == SC_OK ? "ok" : "FAILED");
	}

	static Bool s_actionDone = FALSE;
	if (TheGlobalData->m_testAction.isNotEmpty() && !s_actionDone && frame >= (UnsignedInt)TheGlobalData->m_testActionFrame)
	{
		s_actionDone = TRUE;
		if (TheGlobalData->m_testAction.compareNoCase("diplomacy") == 0)
		{
			ToggleDiplomacy(TRUE);
			say("opened the diplomacy window at frame %u", frame);
		}
		else if (TheGlobalData->m_testAction.compareNoCase("endgame") == 0)
		{
			TheGameLogic->exitGame();
			say("left the game for the score screen at frame %u", frame);
		}
		else
		{
			say("unknown -testAction %s", TheGlobalData->m_testAction.str());
		}
	}

	// -testLogicFpsUntil: back to the normal game speed
	static Bool s_normalSpeed = FALSE;
	if (TheGlobalData->m_testLogicFps > 0 && TheGlobalData->m_testLogicFpsUntil > 0 && !s_normalSpeed
		&& frame >= (UnsignedInt)TheGlobalData->m_testLogicFpsUntil)
	{
		s_normalSpeed = TRUE;
		TheFramePacer->enableLogicTimeScale(FALSE);
		say("normal game speed from frame %u", frame);
	}

	if (TheGlobalData->m_testHangAtFrame > 0 && frame >= (UnsignedInt)TheGlobalData->m_testHangAtFrame)
	{
		// a player whose game stops (the others see the disconnect screen); until the process is killed
		say("hanging at frame %u", frame);
		for (;;)
			Sleep(1000);
	}

	if (TheGlobalData->m_testQuitAtFrame > 0 && frame >= (UnsignedInt)TheGlobalData->m_testQuitAtFrame)
	{
		say("quitting at frame %u", frame);
		reportPlayers(frame);
		TheGameEngine->setQuitting(TRUE);
	}

	// (R9.6) CSE_LAN_TEST_QUIT_TEAM=<team>:<frame>: in a network game, the players of that team (from 0, as the slots
	// have it) give up at that frame (MSG_SELF_DESTRUCT, as the pause menu's quit: their things destroyed, the other team
	// wins), leave the game three seconds later (the others told: no disconnect screen) and then quit
	static Int quitTeam = -2, quitFrame = 0;
	static UnsignedInt gaveUp = 0;
	if (quitTeam == -2)
	{
		quitTeam = -1;
		if (const char *q = getenv("CSE_LAN_TEST_QUIT_TEAM"))
			sscanf(q, "%d:%d", &quitTeam, &quitFrame);
	}
	if (quitTeam >= 0 && TheNetwork && TheGameInfo && frame >= (UnsignedInt)quitFrame)
	{
		const Int local = TheGameInfo->getLocalSlotNum();
		const GameSlot *slot = local >= 0 ? TheGameInfo->getConstSlot(local) : nullptr;
		if (slot && slot->getTeamNumber() == quitTeam)
		{
			if (!gaveUp)
			{
				gaveUp = frame;
				GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
				msg->appendBooleanArgument(TRUE);
				say("giving up at frame %u (team %d)", frame, quitTeam + 1);
			}
			else if (frame >= gaveUp + 90)
			{
				say("leaving the game at frame %u (team %d)", frame, quitTeam + 1);
				if (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
					TheRecorder->stopRecording();
				TheGameLogic->exitGame();
				g_quitOutOfGame = TRUE;
				quitTeam = -1;
			}
		}
		else
			quitTeam = -1;
	}
}
