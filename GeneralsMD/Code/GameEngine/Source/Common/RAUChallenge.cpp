// RAUChallenge.cpp -- see RAUChallenge.h.

#include "PreRTS.h"

#include "Common/RAUChallenge.h"

#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RA3Game.h"
#include "Common/RA3GlobalSettings1C.h"
#include "Common/RA3Player.h"
#include "Common/RA3Profile.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3RedAlertManager.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"

#include <algorithm>
#include <vector>

namespace
{

enum { FUND_LEAST = 10000 };		// 0x84A9E0: 0x2710
enum { TIME_NONE = 5999 };			// 0x4E9700: 99:59
enum { MOST_TEAM = 3 };				// 0xAA1100: a team above it is none

std::string g_faction;
bool g_prepared = false;
bool g_recorded = false;
bool g_fundTaken = false;
bool g_pendingRestart = false;
RAUChallenge::Last g_last;

/// a scenario's run (-ra3scenario) leaves the player's profile alone
bool testProfile()
{
	return TheGlobalData && TheGlobalData->m_ra3Scenario.isNotEmpty();
}

const RA3Profile::ScenarioItem *itemOf(const char *uiName)
{
	for (const RA3Profile::ScenarioItem &sc : RA3Profile::scenarioCatalog().scenarios)
		if (uiName && _stricmp(sc.uiName.c_str(), uiName) == 0)
			return &sc;
	return nullptr;
}

const RA3Profile::ScenarioItem *current()
{
	return itemOf(RA3Game::activeChallenge());
}

Int factionTemplate(const std::string &side)
{
	for (Int i = 0; ThePlayerTemplateStore && i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (pt && pt->isPlayableSide() && !pt->isObserver() && pt->getName().startsWith("Faction")
			&& pt->getSide().compareNoCase(side.c_str()) == 0)
			return i;
	}
	return PLAYERTEMPLATE_RANDOM;
}

/// 0x613A70: the colour's place in the players' list; -1: not there, any
Int colorIndex(uint32_t id)
{
	const Sage::Asset *a = id && TheSageAssetManager ? TheSageAssetManager->find(Sage::hash("MultiplayerColor"), id) : nullptr;
	if (!a || !a->data || !TheMultiplayerSettings)
		return -1;
	const Sage::TokenObject t = Sage::TokenObject::root(*a);
	const std::string name = t.isStructure() ? t.getString("TooltipName") : std::string();
	for (Int i = 0; !name.empty() && i < TheMultiplayerSettings->getNumColors(); ++i)
	{
		const MultiplayerColorDefinition *c = TheMultiplayerSettings->getColor(i);
		if (c && c->getTooltipName().compareNoCase(name.c_str()) == 0)
			return i;
	}
	return -1;
}

/// 0x2330000 (0x4E1510): what the challenges not won yet would unlock is off his list
void lockUnits()
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me)
		return;
	const RA3Profile::ScenarioProgress st = RA3Profile::scenarioState(testProfile());
	const std::vector<RA3Profile::ScenarioItem> &all = RA3Profile::scenarioCatalog().scenarios;
	unsigned locked = 0;
	for (size_t i = 0; i < all.size() && i < st.records.size(); ++i)
	{
		if (st.records[i].completed || all[i].unitUnlockObject.empty())
			continue;
		RA3Scripts::disallowBuilding(me, all[i].unitUnlockObject.c_str());
		++locked;
	}
	fprintf(stderr, "[challenge] %s: %u units locked\n", RA3Game::activeChallenge(), locked);
	fflush(stderr);
}

void record()
{
	const RA3Player *me = RA3Player::of(ThePlayerList->getLocalPlayer());
	const UnsignedInt end = TheVictoryConditions ? TheVictoryConditions->getEndFrame() : 0;
	const int seconds = g_fundTaken ? TIME_NONE
		: static_cast<int>((end ? end : TheGameLogic->getFrame()) / LOGICFRAMES_PER_SECOND);	// 0x8487D0
	const RA3Profile::ScenarioPostGameResult r = RA3Profile::completeScenario(RA3Game::activeChallenge(), std::max(1, seconds),
		g_faction.c_str(), testProfile(), me ? me->getRA3Efficiency() : 0.0f, g_fundTaken);
	fprintf(stderr, "[challenge] %s won in %d s, efficiency %.2f, reward %d, fund %d\n", r.uiName.c_str(), r.completionSeconds,
	        r.efficiency, r.totalBonus, r.emergencyFund);
	fflush(stderr);
}

} // namespace

namespace RAUChallenge
{

bool active()
{
	return RA3Game::activeChallenge()[0] != '\0';
}

const char *faction()
{
	return g_faction.c_str();
}

bool fundTaken()
{
	return g_fundTaken;
}

const Last &last()
{
	return g_last;
}

void clearReturn()
{
	g_last.was = false;
}

/// 0xAA1100
bool start(const char *uiName, const char *side, AsciiString &why)
{
	const RA3Profile::ScenarioItem *sc = itemOf(uiName);
	if (!sc)
	{
		why.format("no challenge %s", uiName ? uiName : "");
		return false;
	}
	const std::string mine = side && *side ? side : "Soviet";
	std::vector<RA3Game::SkirmishSlot> slots(1);
	slots[0].state = SLOT_PLAYER;
	slots[0].faction = factionTemplate(mine);
	slots[0].color = colorIndex(sc->playerColor);
	slots[0].team = sc->playerTeam > MOST_TEAM ? -1 : sc->playerTeam - 1;
	slots[0].position = sc->playerStartPosition - 1;
	for (const RA3Profile::ScenarioEnemyInfo &e : sc->enemies)
	{
		RA3Game::SkirmishSlot s;
		std::string level = e.difficulty;
		for (char &c : level)
			c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		if (level != "easy" && level != "hard" && level != "brutal")
			level = "medium";
		s.state = level == "easy" ? SLOT_EASY_AI : level == "medium" ? SLOT_MED_AI : SLOT_BRUTAL_AI;
		s.faction = factionTemplate(e.faction);
		s.color = colorIndex(e.color);
		s.team = e.team > MOST_TEAM ? -1 : e.team - 1;
		s.position = e.startPosition - 1;
		strncpy(s.difficulty, level.c_str(), sizeof(s.difficulty) - 1);
		strncpy(s.personality, e.personality.c_str(), sizeof(s.personality) - 1);
		slots.push_back(s);
	}
	std::string map = sc->mapName;
	const size_t slash = map.find_last_of("\\/");
	if (slash != std::string::npos)
		map.erase(0, slash + 1);
	const size_t dot = map.find_last_of('.');
	if (dot != std::string::npos)
		map.erase(dot);
	// 0xAA1100 fills the game's rules in with their defaults (0x636EE0, 0x849DF0) and sets no other money (+100, given at 0x860A70)
	Int money = 0;
	RA3Game::skirmishMoney(money);
	if (!RA3Game::startSkirmish(map.c_str(), static_cast<unsigned>(money), slots.data(), static_cast<int>(slots.size()), why, sc->uiName.c_str()))
		return false;
	g_faction = mine;
	g_prepared = g_recorded = g_fundTaken = false;
	g_last = Last();
	return true;
}

bool restart(AsciiString &why)
{
	if (!active() || !TheGameLogic || !TheGameLogic->isInGame() || !TheMessageStream)
	{
		why = "not in a challenge";
		return false;
	}
	g_pendingRestart = true;
	RA3Game::noteStartPending(true);
	TheMessageStream->appendMessage(GameMessage::MSG_CLEAR_GAME_DATA);
	return true;
}

const char *result()
{
	if (const char *scripted = RA3Scripts::scriptVictoryResult())
		return scripted;
	if (!TheVictoryConditions)
		return nullptr;
	// 0x55FC70: his own defeat ends it, whoever is left
	if (TheVictoryConditions->isLocalDefeat() || TheVictoryConditions->isLocalAlliedDefeat())
		return "defeat";
	return TheVictoryConditions->isLocalAlliedVictory() ? "victory" : nullptr;
}

Bool redAlertReady(const Player *player)
{
	const RA3Player *p = RA3Player::of(player);
	const RA3RedAlertManager *ram = p ? p->getRA3RedAlertManager() : nullptr;
	if (!active() || !ram || !ram->getTemplate() || ram->isRedAlertActive() || ram->getThreatLevel() < 2)
		return FALSE;
	return RA3Profile::scenarioState(testProfile()).emergencyFund >= FUND_LEAST;
}

UnsignedInt takeFund()
{
	const int taken = RA3Profile::takeEmergencyFund(testProfile());
	if (taken > 0)
		g_fundTaken = true;
	return static_cast<UnsignedInt>(std::max(0, taken));
}

void update()
{
	if (!TheGameLogic)
		return;
	if (g_pendingRestart && !TheGameLogic->isInGame() && !TheGameLogic->isLoadingMap())
	{
		g_pendingRestart = false;
		const Last before = g_last;
		AsciiString why;
		if (!start(before.uiName.c_str(), before.faction.c_str(), why))
		{
			fprintf(stderr, "[challenge] %s does not start again: %s\n", before.uiName.c_str(), why.str());
			g_last = before;
			g_last.was = true;
		}
		return;
	}
	if (!active() || !TheGameLogic->isInGame() || TheGameLogic->isLoadingMap())
		return;
	if (!g_prepared)
	{
		g_prepared = true;
		lockUnits();
		const RA3Profile::ScenarioItem *sc = current();
		if (sc && sc->useRandomCrates && !testProfile())	// 0xAA1100: the game's +116
			RA3GlobalSettings1C::spawnRandomCrateSpawner();
	}
	const char *how = g_recorded ? nullptr : result();
	if (how && strcmp(how, "victory") == 0)
	{
		g_recorded = true;
		record();
	}
}

void onGameReset()
{
	if (g_prepared)
	{
		g_last.uiName = RA3Game::lastChallenge();
		g_last.faction = g_faction;
		g_last.won = g_recorded;
		g_last.was = !g_pendingRestart;
		RA3Game::clearChallenge();
	}
	g_prepared = g_recorded = g_fundTaken = false;
}

} // namespace RAUChallenge
