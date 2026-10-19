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

// TestSkirmish.cpp -- OpenCNC: start a skirmish from the command line (see TestSkirmish.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/TestSkirmish.h"

#include "Common/GameEngine.h"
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
#include "GameClient/Shell.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"

#include <cstdarg>
#include <cstdio>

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
	msg->appendIntegerArgument(30);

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

	// GGC_SKIRMISH_REPORT=1: also report games played back from replays
	static const Bool s_reportReplays = getenv("GGC_SKIRMISH_REPORT") != nullptr;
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

void TestSkirmish::clientUpdate()
{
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

	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame()
		|| TheGameLogic->isLoadingMap() || TheGameLogic->isLoadingSave())
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();

	if (g_resaveName.isNotEmpty())
	{
		AsciiString name = g_resaveName;
		g_resaveName.clear();
		SaveResult result = TheGameState->saveGame(name, UnicodeString(L"OpenCNC resave test"), SAVE_FILE_TYPE_NORMAL);
		say("resaved the loaded game as %s at frame %u: %s", name.str(), frame, result.saveCode == SC_OK ? "ok" : "FAILED");
	}

	if (TheGlobalData->m_testSaveAtFrame > 0 && !g_saved && frame >= (UnsignedInt)TheGlobalData->m_testSaveAtFrame)
	{
		g_saved = TRUE;
		AsciiString name;
		name.format("test_frame%d.sav", TheGlobalData->m_testSaveAtFrame);
		SaveResult result = TheGameState->saveGame(name, UnicodeString(L"OpenCNC save test"), SAVE_FILE_TYPE_NORMAL);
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

	if (TheGlobalData->m_testQuitAtFrame > 0 && frame >= (UnsignedInt)TheGlobalData->m_testQuitAtFrame)
	{
		say("quitting at frame %u", frame);
		TheGameEngine->setQuitting(TRUE);
	}
}
