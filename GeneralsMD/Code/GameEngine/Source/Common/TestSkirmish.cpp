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

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"

#include <cstdarg>
#include <cstdio>

namespace
{

Bool g_started = FALSE;		///< this process started a game with -skirmish
Bool g_reported = FALSE;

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
	say("starting %s: %d playing (%d AI%s), %d observer slots, %s, seed %d, %d slot list entries",
		map.str(), playing, aiCount, observe ? ", local player observes" : "", observers,
		teams ? "teams" : "free for all", TheSkirmishGameInfo->getSeed(),
		GetGameInfoSlotEntryCount(*TheSkirmishGameInfo));
}

void TestSkirmish::update()
{
	if (!g_started || g_reported || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	if (TheGameLogic->getFrame() < 1)
		return;
	g_reported = TRUE;

	const Int playerCount = ThePlayerList->getPlayerCount();
	say("in game: %d players, %s save/CRC layout (%d per-player entries)", playerCount,
		Xfer::isWidePlayerLayout() ? "wide" : "original", Xfer::getPlayerLayoutCount());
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
