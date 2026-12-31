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

// RA3Tutorial.cpp -- CustomSageEngine (Red Alert 3, Tutorial Module): see RA3Tutorial.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/SageTextCase.h"
#include "Common/RA3Tutorial.h"
#include "Common/RA3CampaignData5.h"
#include "Common/RA3Profile.h"
#include "Common/RA3Game.h"	// (E263 12-14) noteStartPending

#include "Common/FileSystem.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/UserPreferences.h"
#include "GameClient/GameText.h"
#include "GameClient/RA3Apt.h"
#include "GameClient/RA3Eva.h"
#include "GameClient/RA3Movie.h"
#include "GameClient/RA3Options.h"
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/LookAtXlat.h"
#include "Common/LogicSwitch.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/VictoryConditions.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace
{

RA3Tutorial::State g_state;
unsigned g_nextPopupSerial = 1;
bool g_victoryRecorded = false;
int g_pendingRestartLesson = 0;

struct DefaultLesson
{
	const char *map;
	const char *summary;
	const char *image;
};

const DefaultLesson DEFAULT_LESSONS[] = {
	{"data\\maps\\official\\TUTORIAL_Controls_Smith\\TUTORIAL_Controls_Smith.map", "APT:LESSONSUMMARY_1", "Tutorial1"},
	{"data\\maps\\official\\TUTORIAL_BaseBuilding_Smith\\TUTORIAL_BaseBuilding_Smith.map", "APT:LESSONSUMMARY_2", "Tutorial2"},
	{"data\\maps\\official\\TUTORIAL_UnitFunctions_Smith\\TUTORIAL_UnitFunctions_Smith.map", "APT:LESSONSUMMARY_3", "Tutorial3"},
	{"data\\maps\\official\\TUTORIAL_Protocols_Smith\\TUTORIAL_Protocols_Smith.map", "APT:LESSONSUMMARY_4", "Tutorial4"},
	{"data\\maps\\official\\TUTORIAL_Advanced_Smith\\TUTORIAL_Advanced_Smith.map", "APT:LESSONSUMMARY_5", "Tutorial5"},
	{"data\\maps\\official\\TUTORIAL_AICommander_Smith\\TUTORIAL_AICommander_Smith.map", "APT:LESSONSUMMARY_6", "Tutorial6"},
};

std::string normalizeMapPath(const std::string &raw)
{
	std::string p = raw;
	for (char &c : p)
		if (c == '/')
			c = '\\';
	return p;
}

std::string deriveMapTitleKey(const std::string &mapPath)
{
	std::string base = mapPath;
	const size_t slash = base.find_last_of("\\/");
	if (slash != std::string::npos)
		base = base.substr(slash + 1);
	const size_t dot = base.find_last_of('.');
	if (dot != std::string::npos)
		base = base.substr(0, dot);
	for (char &c : base)
		c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
	return "MAP:" + base;
}

/// Optional pointer attribute string in an Xml-group SAGE asset: slot holds offset to {len, charsOffset}
std::string readXmlAttrPtrString(const Sage::Asset &a, uint32_t slot)
{
	if (!a.data || static_cast<uint64_t>(slot) + 4 > a.size)
		return std::string();
	const uint32_t strStructAt = a.u32(slot);
	if (!strStructAt || static_cast<uint64_t>(strStructAt) + 8 > a.size)
		return std::string();
	const uint32_t len = a.u32(strStructAt);
	const uint32_t charsAt = a.u32(strStructAt + 4);
	if (!charsAt || static_cast<uint64_t>(charsAt) + len > a.size)
		return std::string();
	return std::string(reinterpret_cast<const char *>(a.data) + charsAt, len);
}

bool readTutorialAssetLessons(std::vector<RA3Tutorial::Lesson> &out)
{
	if (!TheSageAssetManager)
		return false;
	const Sage::Asset *a = TheSageAssetManager->find("TutorialMapData", "TutorialMaps");
	if (!a || !a->data || a->size < 12)
		return false;
	const uint32_t count = a->u32(4);
	const uint32_t listAt = a->u32(8);
	if (count == 0 || count > 32 || !listAt || static_cast<uint64_t>(listAt) + static_cast<uint64_t>(count) * 12 > a->size)
		return false;
	std::vector<RA3Tutorial::Lesson> parsed;
	for (uint32_t i = 0; i < count; ++i)
	{
		const uint32_t base = listAt + i * 12;
		RA3Tutorial::Lesson l;
		l.index = static_cast<int>(i) + 1;
		l.map = normalizeMapPath(readXmlAttrPtrString(*a, base + 0));
		l.summaryKey = readXmlAttrPtrString(*a, base + 4);
		l.image = readXmlAttrPtrString(*a, base + 8);
		if (l.map.empty())
			return false;
		l.titleKey = deriveMapTitleKey(l.map);
		parsed.push_back(std::move(l));
	}
	out = std::move(parsed);
	return true;
}

bool tutorialPrefFile(bool testFile, AsciiString &outFile)
{
	if (!TheGlobalData)
		return false;
	const bool inUiTest = TheGlobalData->m_ra3UI.startsWithNoCase("tests");
	outFile = (testFile || inUiTest) ? "RA3TutorialTest.ini" : "RA3Tutorial.ini";
	return true;
}

std::string normalizeCategory(const char *cat)
{
	const std::string low = Sage::lowerCase(cat);
	if (low == "attack" || low.find("attack") != std::string::npos || low.find("destroy") != std::string::npos)
		return "Attack";
	if (low == "protect" || low.find("protect") != std::string::npos || low.find("defend") != std::string::npos)
		return "Protect";
	if (low == "capture" || low.find("capture") != std::string::npos)
		return "Capture";
	if (low == "build" || low.find("build") != std::string::npos)
		return "Build";
	if (low == "move" || low.find("move") != std::string::npos)
		return "Move";
	return "Attack";
}

void recomputeObjectiveOrdinals()
{
	std::vector<RA3Tutorial::Objective *> shown;
	for (RA3Tutorial::Objective &obj : g_state.objectives)
	{
		if (obj.status != RA3Tutorial::OBJECTIVE_HIDDEN)
			shown.push_back(&obj);
	}
	std::stable_sort(shown.begin(), shown.end(), [](const RA3Tutorial::Objective *a, const RA3Tutorial::Objective *b) {
		const int oa = a->activationOrder > 0 ? a->activationOrder : 999999;
		const int ob = b->activationOrder > 0 ? b->activationOrder : 999999;
		return oa < ob;
	});
	int ord = 1;
	for (RA3Tutorial::Objective *obj : shown)
		obj->ordinal = ord++;
}

bool scriptOpParityOn()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !RA3Pathfinder::ra3Rules4Game())
		return false;
	const char *v = CSE_LOGIC_ENV("CSE_RA3_SCRIPT_OP_PARITY_OLD");
	return !(v != nullptr && v[0] == '1');
}

RA3Tutorial::Objective *findObjective(const char *id)
{
	if (!id || !*id)
		return nullptr;
	const bool exact = scriptOpParityOn();
	for (RA3Tutorial::Objective &obj : g_state.objectives)
		if (exact ? (strcmp(obj.id.c_str(), id) == 0) : (_stricmp(obj.id.c_str(), id) == 0))
			return &obj;
	return nullptr;
}

RA3Tutorial::HotSpot *findHotSpot(const char *id)
{
	if (!id || !*id)
		return nullptr;
	for (RA3Tutorial::HotSpot &hs : g_state.hotSpots)
		if (_stricmp(hs.id.c_str(), id) == 0)
			return &hs;
	return nullptr;
}

bool sameAbility(const RA3Tutorial::AbilityRef &a, const char *unitName, ObjectID objectId, const char *cmd)
{
	if (_stricmp(a.command.c_str(), cmd ? cmd : "") != 0)
		return false;
	if (objectId != INVALID_ID && a.objectId != INVALID_ID)
		return a.objectId == objectId;
	return _stricmp(a.unitName.c_str(), unitName ? unitName : "") == 0;
}

/// UIMouseHUDElementHotKeyGate mapping (Data/UI/Mouse/Settings.xml)
struct ElementHotKeyGate
{
	const char *elementId;
	const char *slot;
};

const ElementHotKeyGate ELEMENT_HOTKEY_GATES[] = {
	{"SellButton", "SellMode"},
	{"SELL_BUTTON", "SellMode"},
	{"RepairButton", "ToggleRepairMode"},
	{"TOGGLE_REPAIR_BUTTON", "ToggleRepairMode"},
	{"PowerButton", "TogglePowerMode"},
	{"TOGGLE_POWER_BUTTON", "TogglePowerMode"},
	{"SelectionRefinementTab", "SideBarSelectionRefinementPage"},
	{"MainStructuresTab", "SideBarMainStructurePage"},
	{"MAIN_STRUCTURE_TAB", "SideBarMainStructurePage"},
	{"OtherStructuresTab", "SideBarOtherStructurePage"},
	{"OTHER_STRUCTURE_TAB", "SideBarOtherStructurePage"},
	{"InfantryTab", "SideBarInfantryPage"},
	{"INFANTRY_TAB", "SideBarInfantryPage"},
	{"VehicleTab", "SideBarVehiclePage"},
	{"VEHICLE_TAB", "SideBarVehiclePage"},
	{"AircraftTab", "SideBarAircraftPage"},
	{"AIRCRAFT_TAB", "SideBarAircraftPage"},
	{"WatercraftTab", "SideBarWatercraftPage"},
	{"AttackMoveButton", "AttackMove"},
	{"ForceAttackButton", "ForceAttack"},
	{"ForceMoveButton", "ForceMove"},
	{"ReverseMoveButton", "ReverseMove"},
	{"StopButton", "Stop"},
	{"PlanningModeButton", "PlanningMode"},
	{"WaypointModeButton", "WaypointMode"},
	{"AggressiveStanceButton", "StanceAggressive"},
	{"GuardStanceButton", "StanceGuard"},
	{"HoldFireStanceButton", "StanceHoldFire"},
	{"HoldGroundStanceButton", "StanceHoldPosition"},
	{"OpenPlayerTechStoreButton", "OpenPlayerTechStore"},
	{"OpenAdvancedCommandsButton", "OpenAdvancedCommands"},
};

} // namespace

namespace RA3Tutorial
{

std::string normalizeName(const char *name)
{
	std::string low = Sage::lowerCase(name);
	const std::string prefix = Sage::lowerCase(Sage::definitionPrefix().c_str());
	if (!prefix.empty() && low.size() > prefix.size() && low.compare(0, prefix.size(), prefix) == 0)
		low = low.substr(prefix.size());
	else if (low.size() > 4 && low.compare(0, 4, "ra3_") == 0)
		low = low.substr(4);
	return low;
}

std::vector<Lesson> lessons(bool testFile)
{
	std::vector<Lesson> list;
	if (!readTutorialAssetLessons(list))
	{
		for (size_t i = 0; i < sizeof(DEFAULT_LESSONS) / sizeof(DEFAULT_LESSONS[0]); ++i)
		{
			Lesson l;
			l.index = static_cast<int>(i) + 1;
			l.map = DEFAULT_LESSONS[i].map;
			l.titleKey = deriveMapTitleKey(l.map);
			l.summaryKey = DEFAULT_LESSONS[i].summary;
			l.image = DEFAULT_LESSONS[i].image;
			list.push_back(std::move(l));
		}
	}

	AsciiString prefName;
	UserPreferences prefs;
	if (tutorialPrefFile(testFile, prefName) && prefs.load(prefName))
	{
		const std::string tag = RA3Profile::profileTag(RA3Profile::currentProfile(testFile));
		for (Lesson &l : list)
		{
			AsciiString key;
			if (tag == "player")
				key.format("lesson%d", l.index);
			else
				key.format("%s_lesson%d", tag.c_str(), l.index);
			l.completed = prefs.getInt(key, 0) != 0;
		}
	}
	return list;
}

bool setLessonCompleted(int index1Based, bool completed, bool testFile)
{
	const std::vector<Lesson> all = lessons(testFile);
	if (index1Based < 1 || index1Based > static_cast<int>(all.size()))
		return false;
	AsciiString prefName;
	if (!tutorialPrefFile(testFile, prefName))
		return false;
	UserPreferences prefs;
	prefs.load(prefName);
	const std::string tag = RA3Profile::profileTag(RA3Profile::currentProfile(testFile));
	for (const Lesson &l : all)
	{
		AsciiString key;
		if (tag == "player")
			key.format("lesson%d", l.index);
		else
			key.format("%s_lesson%d", tag.c_str(), l.index);
		const bool val = (l.index == index1Based) ? completed : l.completed;
		prefs[key.str()] = val ? "1" : "0";
	}
	return prefs.write();
}

bool startLesson(int index1Based, AsciiString &why)
{
	const std::vector<Lesson> all = lessons(false);
	if (index1Based < 1 || index1Based > static_cast<int>(all.size()))
	{
		why.format("no tutorial lesson %d", index1Based);
		return false;
	}
	if (!TheGameLogic || TheGameLogic->isInGame() || !TheMessageStream || !TheWritableGlobalData)
	{
		why = "a game is going on";
		return false;
	}

	const Lesson &chosen = all[static_cast<size_t>(index1Based - 1)];
	std::string resolved = chosen.map;
	if (TheFileSystem && !TheFileSystem->doesFileExist(resolved.c_str()))
	{
		std::string lower = Sage::lowerCase(resolved.c_str());
		if (TheFileSystem->doesFileExist(lower.c_str()))
			resolved = lower;
		else
		{
			why.format("missing tutorial map %s", chosen.map.c_str());
			return false;
		}
	}

	beginMission(index1Based);
	// Lesson 6 introduces Co-Commander orders; script action SET_COOP_AI_COMMAND_UI_ENABLED also controls it.
	if (index1Based == 6)
		g_state.coopAIEnabled = true;

	TheWritableGlobalData->m_mapName = resolved.c_str();
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	const UnsignedInt seed = GetTickCount();
	InitRandom(seed);

	RA3Game::noteStartPending();	// (E263 12-14) game.mode() says "loading" from here on (RA3Game::uiMode)
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(DIFFICULTY_NORMAL);
	msg->appendIntegerArgument(0);
	if (!TheGlobalData->m_noFpsLimit)
		msg->appendIntegerArgument(LOGICFRAMES_PER_SECOND);
	fprintf(stderr, "[ra3tutorial] starting lesson %d on %s\n", index1Based, resolved.c_str());
	fflush(stderr);
	return true;
}

bool restartLesson(AsciiString &why)
{
	if (!g_state.active || g_state.lesson < 1)
	{
		why = "not in a tutorial lesson";
		return false;
	}
	if (!TheGameLogic || !TheGameLogic->isInGame() || !TheMessageStream)
	{
		why = "not in a game";
		return false;
	}
	g_pendingRestartLesson = g_state.lesson;
	RA3Game::noteStartPending(true);	// (E263 12-14) the lesson again once this game is cleared: no front end between
	TheMessageStream->appendMessage(GameMessage::MSG_CLEAR_GAME_DATA);
	return true;
}

void clearReturnToMenu()
{
	g_state.wasTutorial = false;
}

void beginMission(int index1Based)
{
	resetMissionState();
	g_state.active = true;
	g_state.lesson = index1Based;
	g_state.lastLesson = index1Based;
	g_state.wasTutorial = false;
	g_victoryRecorded = false;
}

static UnsignedInt g_kwRadarMovieEndFrame = 0;

void resetMissionState()
{
	RA3CampaignData5::clearHotSpotMarkers(false);
	g_kwRadarMovieEndFrame = 0;
	const bool keepWas = g_state.wasTutorial;
	const int keepLast = g_state.lastLesson;
	g_state = State();
	g_state.wasTutorial = keepWas;
	g_state.lastLesson = keepLast;
	g_victoryRecorded = false;
}

void setActive(bool on, int lesson1Based)
{
	if (on)
	{
		g_state.active = true;
		if (lesson1Based > 0)
		{
			g_state.lesson = lesson1Based;
			g_state.lastLesson = lesson1Based;
		}
	}
	else
	{
		resetMissionState();
	}
}

/// (0xA9AF50) the lines of the films on the radar that are still to come, and the milliseconds until each
struct PendingSubtitle
{
	unsigned dueMs;
	std::string key;
};
static std::vector<PendingSubtitle> g_pendingSubtitles;

/// 0xB17110: the films of some characters have a 0 more in the names of their texts
static std::string subtitleNameOf(const char *movieName)
{
	std::string n = movieName;
	for (char &c : n)
		c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
	static const char *const WHO[] = {"JNA", "JSH", "SMO", "SOL", "SZH"};
	static const char *const WHAT[] = {"DE", "ND", "TD", "GR", "TG", "VI", "TV"};
	const auto at = [&n](size_t pos, const char *s) { return n.compare(pos, strlen(s), s) == 0; };
	if (n.size() > 5 && std::any_of(std::begin(WHO), std::end(WHO), [&](const char *s) { return at(0, s); }) &&
	    std::any_of(std::begin(WHAT), std::end(WHAT), [&](const char *s) { return at(3, s); }))
		n.insert(5, "0");
	return n;
}

/// (0xB18C00, 0xAA9100; KW 1.02 0x0082B06B, 0x00490086, E1) a film's lines go to the subtitles' panel, each at its time
static unsigned queueMovieSubtitles(const char *movieName)
{
	if (Sage::kwCampaignMissionsOn() && movieName && *movieName)
	{
		// KW 1.02 0x0082B06B & 0x00490086 (E1): RadarImpl::MovieLayer::Impl::onPlayRadarMovie fetches
		// "DIALOGEVENT:" + movieName + "SubTitle", where each [seconds] prefix is a delta delay between lines.
		const std::string kwKey = std::string("DIALOGEVENT:") + movieName + "SubTitle";
		const std::vector<RA3Profile::MovieSubtitle> kwParts = RA3Profile::timedSubtitles(kwKey);
		if (!kwParts.empty())
		{
			double cumSec = 0.0;
			for (size_t i = 0; i < kwParts.size(); ++i)
			{
				cumSec += kwParts[i].startTime;
				if (RA3Options::showSubtitles())
					g_pendingSubtitles.push_back({static_cast<unsigned>(cumSec * 1000.0 + 0.5), kwKey + "#" + std::to_string(i + 1)});
			}
			const double lastLen = std::max(4.0, kwParts.back().endTime - kwParts.back().startTime);
			return static_cast<unsigned>((cumSec + lastLen) * 1000.0 + 0.5);
		}
	}
	if (!RA3Options::showSubtitles())
		return 0;
	const std::string base = "SUBTITLE:" + subtitleNameOf(movieName);
	for (int idx = 0; idx < 100; ++idx)
	{
		char number[8] = "";
		if (idx > 0)
			snprintf(number, sizeof(number), "_%02d", idx);
		const std::string key = base + number;
		const std::vector<RA3Profile::MovieSubtitle> parts = RA3Profile::timedSubtitles(key);
		if (parts.empty() && idx > 0)
			break;
		for (size_t i = 0; i < parts.size(); ++i)
			g_pendingSubtitles.push_back({static_cast<unsigned>(parts[i].startTime * 1000.0 + 0.5), key + "#" + std::to_string(i + 1)});
	}
	std::stable_sort(g_pendingSubtitles.begin(), g_pendingSubtitles.end(),
		[](const PendingSubtitle &a, const PendingSubtitle &b) { return a.dueMs < b.dueMs; });
	return 0;
}

/// 0xA9AF50: their time does not run while the game is paused; each stays as long as the other lines (0xA86FD0 leaves its length out)
static void updateMovieSubtitles()
{
	static unsigned s_last = 0;
	const unsigned now = timeGetTime();
	const unsigned went = now - s_last;
	s_last = now;
	if (g_pendingSubtitles.empty() || (TheGameLogic && TheGameLogic->isGamePaused()))
		return;
	size_t due = 0;
	for (; due < g_pendingSubtitles.size() && g_pendingSubtitles[due].dueMs <= went; ++due)
		showSubtitle(g_pendingSubtitles[due].key.c_str(), 20u * LOGICFRAMES_PER_SECOND);
	g_pendingSubtitles.erase(g_pendingSubtitles.begin(), g_pendingSubtitles.begin() + static_cast<ptrdiff_t>(due));
	for (PendingSubtitle &p : g_pendingSubtitles)
		p.dueMs -= went;
}

/// 0xA78170: its time does not run while the game is paused
static void updateCaption()
{
	static unsigned s_last = 0;
	const unsigned now = timeGetTime();
	const unsigned went = now - s_last;
	s_last = now;
	if (g_state.militaryCaption.empty() || g_state.militaryCaptionExpireFrame == 0 || (TheGameLogic && TheGameLogic->isGamePaused()))
		return;
	if (went < g_state.militaryCaptionExpireFrame)
		g_state.militaryCaptionExpireFrame -= went;
	else
	{
		g_state.militaryCaption.clear();
		g_state.militaryCaptionExpireFrame = 0;
	}
}

/// 7 of its updates, 30 a second (52A9F0: 37 of 255 each): the box comes and goes in so much
static const unsigned SUBTITLE_FADE_MS = 233;
static const unsigned SUBTITLE_FADE_FRAMES = 4;

/// CSE_RA3_SUBTITLE_BOX_OLD=1: the subtitles' box as before
static bool subtitlesAsOriginal()
{
	static const char *old = getenv("CSE_RA3_SUBTITLE_BOX_OLD");
	return !(old != nullptr && old[0] == '1');
}

void update()
{
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	updateMovieSubtitles();
	// (52A9F0, 534300, E1) the box keeps all its lines till the last has been there for its time, and goes with them
	if (subtitlesAsOriginal())
	{
		if (!g_state.subtitleLines.empty() && g_state.subtitleLines.back().expireFrame > 0 &&
			frame >= g_state.subtitleLines.back().expireFrame + SUBTITLE_FADE_FRAMES)
			g_state.subtitleLines.clear();
	}
	else for (size_t i = 0; i < g_state.subtitleLines.size(); )
	{
		if (g_state.subtitleLines[i].expireFrame > 0 && frame >= g_state.subtitleLines[i].expireFrame)
			g_state.subtitleLines.erase(g_state.subtitleLines.begin() + static_cast<ptrdiff_t>(i));
		else
			++i;
	}
	if (!g_state.subtitleLines.empty())
	{
		g_state.subtitle = g_state.subtitleLines.back().keyOrText;
		g_state.subtitleExpireFrame = g_state.subtitleLines.back().expireFrame;
	}
	else if (!g_state.subtitle.empty() && g_state.subtitleExpireFrame > 0 && frame >= g_state.subtitleExpireFrame)
	{
		g_state.subtitle.clear();
		g_state.subtitleExpireFrame = 0;
	}
	else if (g_state.subtitleLines.empty() && g_state.subtitleExpireFrame > 0)
	{
		g_state.subtitle.clear();
		g_state.subtitleExpireFrame = 0;
	}
	if (RA3Scripts::checkedOpsOn())
		updateCaption();
	else if (!g_state.militaryCaption.empty() && g_state.militaryCaptionExpireFrame > 0 && frame >= g_state.militaryCaptionExpireFrame)
	{
		g_state.militaryCaption.clear();
		g_state.militaryCaptionExpireFrame = 0;
	}

	if (g_state.radarMoviePlaying && !g_state.radarMovie.empty())
	{
		const bool headless = TheGlobalData && TheGlobalData->m_headless;
		const bool kwSubHold = !headless && !RA3Movie::shown() && Sage::kwCampaignMissionsOn()
			&& g_kwRadarMovieEndFrame > 0 && frame < g_kwRadarMovieEndFrame;
		if (!kwSubHold && (headless || !RA3Movie::shown() || RA3Movie::ended()))
			notifyMovieFinished(g_state.radarMovie.c_str());
	}

	if (!g_state.active)
	{
		if (g_pendingRestartLesson > 0 && TheGameLogic && !TheGameLogic->isInGame() && !TheGameLogic->isLoadingMap())
		{
			const int lesson = g_pendingRestartLesson;
			g_pendingRestartLesson = 0;
			AsciiString why;
			startLesson(lesson, why);
		}
		return;
	}

	for (size_t i = g_state.infoBoxes.size(); i-- > 0;)
	{
		if (g_state.infoBoxes[i].expireFrame > 0 && frame >= g_state.infoBoxes[i].expireFrame)
			g_state.infoBoxes.erase(g_state.infoBoxes.begin() + static_cast<ptrdiff_t>(i));
	}

	if (!g_victoryRecorded && g_state.lesson >= 1 && TheVictoryConditions && TheGameLogic && TheGameLogic->isInGame())
	{
		if (TheVictoryConditions->isLocalAlliedVictory())
		{
			g_victoryRecorded = true;
			setLessonCompleted(g_state.lesson, true, false);
		}
	}
}

void onGameReset()
{
	if (Sage::tiberiumCampaignMissionsOn() && RA3CampaignData5::isMissionActive())
		RA3CampaignData5::captureMissionEndObjectives();
	RA3CampaignData5::clearHotSpotMarkers(false);
	g_pendingSubtitles.clear();
	g_kwRadarMovieEndFrame = 0;
	if (g_state.active)
	{
		if (g_state.radarMoviePlaying)
			RA3Movie::stop();
		const int lesson = g_state.lesson;
		g_state = State();
		if (lesson >= 1 && g_pendingRestartLesson == 0)
		{
			g_state.wasTutorial = true;
			g_state.lastLesson = lesson;
		}
		g_victoryRecorded = false;
	}
	else
	{
		if (g_state.radarMoviePlaying)
			RA3Movie::stop();
		g_state.radarMoviePlaying = false;
		g_state.hotSpots.clear();
		g_state.objectives.clear();
		g_state.popups.clear();
		g_state.subtitle.clear();
		g_state.subtitleExpireFrame = 0;
		g_state.subtitleLines.clear();
		g_state.displayedTimers.clear();
		g_state.displayedCounters.clear();
		g_state.militaryCaption.clear();
		g_state.militaryCaptionExpireFrame = 0;
		g_state.countdownTimerDisplayEnabled = true;
	}
}

State &savedState()
{
	return g_state;
}

const State &state()
{
	return g_state;
}

bool isActive()
{
	return g_state.active;
}

bool wasTutorial()
{
	return g_state.wasTutorial;
}

float currentFadeAlpha()
{
	if (g_state.fadeDurationMs == 0)
		return g_state.fadeTo;
	const UnsignedInt now = timeGetTime();
	if (now <= g_state.fadeStartMs)
		return g_state.fadeFrom;
	const UnsignedInt elapsed = now - g_state.fadeStartMs;
	if (elapsed >= g_state.fadeDurationMs)
		return g_state.fadeTo;
	const float t = static_cast<float>(elapsed) / static_cast<float>(g_state.fadeDurationMs);
	return g_state.fadeFrom + (g_state.fadeTo - g_state.fadeFrom) * t;
}

bool isInputDisabled()
{
	return g_state.active && g_state.inputDisabled;
}

bool isHudElementDisabled(const char *elementId)
{
	if (!g_state.active || !elementId || !*elementId)
		return false;
	return g_state.disabledElements.find(Sage::lowerCase(elementId)) != g_state.disabledElements.end();
}

bool isHotKeySlotBlocked(const char *slot)
{
	if (!g_state.active || !slot || !*slot)
		return false;
	if (g_state.inputDisabled)
		return true;
	for (const ElementHotKeyGate &g : ELEMENT_HOTKEY_GATES)
		if (strcmp(g.slot, slot) == 0 && isHudElementDisabled(g.elementId))
			return true;
	return false;
}

bool hasProposition(const char *name)
{
	if (!name || !*name)
		return false;
	for (const std::string &p : g_state.propositions)
		if (_stricmp(p.c_str(), name) == 0)
			return true;
	return false;
}

bool hasTriggeredEvent(const char *name)
{
	if (!name || !*name)
		return false;
	for (const std::string &e : g_state.triggeredEvents)
		if (_stricmp(e.c_str(), name) == 0)
			return true;
	return false;
}

bool hasFinishedVideo(const char *movieName)
{
	if (!movieName || !*movieName)
		return false;
	return g_state.finishedVideos.find(Sage::lowerCase(movieName)) != g_state.finishedVideos.end();
}

bool takeFinishedVideo(const char *movieName)
{
	if (!hasFinishedVideo(movieName))
		return false;
	g_state.finishedVideos.erase(Sage::lowerCase(movieName));
	return true;
}

bool isHotSpotActive(const char *id)
{
	const HotSpot *hs = findHotSpot(id);
	return hs && hs->active;
}

void showTutorialText(const char *keyOrText)
{
	g_state.tutorialText = keyOrText ? keyOrText : "";
}

void hideTutorialText()
{
	g_state.tutorialText.clear();
}

bool movieSubtitleText(const std::string &keyOrText, std::string &out)
{
	const size_t mark = keyOrText.rfind('#');
	const bool isSubtitleKey = keyOrText.compare(0, 9, "SUBTITLE:") == 0
		|| (Sage::kwCampaignMissionsOn() && _strnicmp(keyOrText.c_str(), "DIALOGEVENT:", 12) == 0);
	if (mark == std::string::npos || !isSubtitleKey)
		return false;
	const std::vector<RA3Profile::MovieSubtitle> parts = RA3Profile::timedSubtitles(keyOrText.substr(0, mark));
	const size_t n = static_cast<size_t>(atoi(keyOrText.c_str() + mark + 1));
	if (n < 1 || n > parts.size())
		return false;
	out = parts[n - 1].text;
	return true;
}

namespace
{

bool looksLikeMissingCsfKey(const char *s)
{
	if (!s || !*s)
		return false;
	const char *colon = strchr(s, ':');
	if (!colon || colon == s)
		return false;
	for (const char *p = s; p < colon; ++p)
	{
		const unsigned char ch = static_cast<unsigned char>(*p);
		if (!std::isalnum(ch) && ch != '_')
			return false;
	}
	return true;
}

bool resolveSubtitleUnicode(const std::string &keyOrText, UnicodeString &out)
{
	out.clear();
	if (keyOrText.empty())
		return false;
	std::string part;
	const bool ofMovie = movieSubtitleText(keyOrText, part);
	const char *k = ofMovie ? part.c_str() : keyOrText.c_str();
	if (*k == '$')
		++k;
	Bool exists = FALSE;
	if (TheGameText && !ofMovie)
	{
		const UnicodeString raw = TheGameText->fetch(k, &exists);
		if (exists && !raw.isEmpty())
		{
			const WideChar *ws = raw.str();
			while (*ws == L'*' || *ws == L' ' || *ws == L'\t')
				++ws;
			if (*ws == 0)
				return false;
			out = UnicodeString(ws);
			return true;
		}
	}
	if (!ofMovie && looksLikeMissingCsfKey(k))
		return false;
	const char *cs = k;
	while (*cs == '*' || *cs == ' ' || *cs == '\t')
		++cs;
	if (!*cs)
		return false;
	// UTF-8 -> UTF-16 conversion for literal subtitle strings
	const int needed = MultiByteToWideChar(CP_UTF8, 0, cs, -1, nullptr, 0);
	if (needed > 1)
	{
		std::vector<wchar_t> wbuf(static_cast<size_t>(needed));
		if (MultiByteToWideChar(CP_UTF8, 0, cs, -1, wbuf.data(), needed) > 0)
		{
			out = UnicodeString(wbuf.data());
			return !out.isEmpty();
		}
	}
	out.translate(AsciiString(cs));
	return !out.isEmpty();
}

} // namespace

void showSubtitle(const char *keyOrText, unsigned durationFrames)
{
	if (!keyOrText || !*keyOrText)
	{
		clearSubtitle();
		return;
	}
	const unsigned now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const unsigned expire = durationFrames > 0 ? (now + durationFrames) : 0u;
	const unsigned nowMs = timeGetTime();

	// Deduplicate identical consecutive key pushed within the same frame/moment
	if (!g_state.subtitleLines.empty() && _stricmp(g_state.subtitleLines.back().keyOrText.c_str(), keyOrText) == 0)
	{
		g_state.subtitleLines.back().expireFrame = expire;
	}
	else
	{
		SubtitleLine line;
		line.keyOrText = keyOrText;
		line.addedMs = nowMs;
		line.expireFrame = expire;
		g_state.subtitleLines.push_back(std::move(line));
		// SettingsCommon.xml <UISubtitleDisplay LineCount="8">
		while (g_state.subtitleLines.size() > 8)
			g_state.subtitleLines.erase(g_state.subtitleLines.begin());
	}
	g_state.subtitle = keyOrText;
	g_state.subtitleExpireFrame = expire;
}

void clearSubtitle()
{
	g_state.subtitle.clear();
	g_state.subtitleExpireFrame = 0;
	g_state.subtitleLines.clear();
}

bool hasVisibleSubtitles()
{
	if (!RA3Options::showSubtitles() || currentFadeAlpha() >= 0.98f)
		return false;
	UnicodeString tmp;
	for (const SubtitleLine &line : g_state.subtitleLines)
	{
		if (resolveSubtitleUnicode(line.keyOrText, tmp))
			return true;
	}
	return false;
}

/** (5343A0, 51BC70, 536880, E1) the box is 7 lines of h high. Its texts keep h / 2 from its edges, are cut off there, and stand h / 2 apart, the last
	* at the bottom. A new one comes up from below by h / 7 at each of 30 updates a second, one after the other: the next waits for it */
static void drawSubtitleLines(RA3AptCanvas &canvas, const std::vector<std::pair<UnicodeString, unsigned>> &texts, const AsciiString &font, float fontPx,
	float x0, float y0, float x1, float y1, uint32_t color)
{
	const float h = (y1 - y0) / 7.0f, half = h * 0.5f;
	const float left = x0 + half, right = x1 - half;
	if (h < 4.0f || right <= left + 4.0f)
		return;
	float width = 0.0f, one = 0.0f;
	canvas.text(UnicodeString(L"A"), font, fontPx, 0u, left, y0, right, y1, 0u, true, 0u);
	if (!canvas.lastTextSize(width, one) || one < 1.0f)
		one = fontPx * 1.15f;
	const float leading = std::max(0.0f, floorf(h - one + 0.5f));

	std::vector<float> heights(texts.size(), h);
	double free = 0.0;		// (ms) when the one before has come up
	float below = 0.0f;		// what is still to come up of the last that has begun
	size_t shown = 0;
	const double now = timeGetTime();
	for (size_t i = 0; i < texts.size(); ++i)
	{
		float tall = 0.0f;
		canvas.textLeading(leading);
		canvas.text(texts[i].first, font, fontPx, 0u, left, y0, right, y1, 0u, true, 0u);
		if (canvas.lastTextSize(width, tall))
			heights[i] = h * std::max(1.0f, floorf((tall + leading) / (one + leading) + 0.5f));
		const double begins = std::max(free, static_cast<double>(texts[i].second));
		if (begins > now)
			break;
		const float perMs = h / 7.0f * 30.0f / 1000.0f;
		free = begins + heights[i] / perMs;
		below = std::max(0.0f, static_cast<float>(free - now) * perMs);
		shown = i + 1;
	}

	canvas.textClip(true, x0, y0 + half, x1, y1 - half);
	float bottom = y1 - half + below;
	for (size_t i = shown; i-- > 0 && bottom > y0 + half;)
	{
		const float top = bottom - heights[i];
		canvas.textLeading(leading);
		canvas.text(texts[i].first, font, fontPx, color, left, top, right, bottom + h, 0u, true, 0u);
		bottom = top - half;
	}
}

void drawSubtitles(RA3AptCanvas &canvas, float x0, float y0, float x1, float y1, unsigned int color)
{
	if (x1 <= x0 + 2.0f || y1 <= y0 + 2.0f || (color >> 24) == 0 || !RA3Options::showSubtitles())
		return;
	const float fadeAlpha = currentFadeAlpha();
	if (fadeAlpha >= 0.98f && !subtitlesAsOriginal())
		return;

	std::vector<std::pair<UnicodeString, unsigned>> resolved;
	resolved.reserve(g_state.subtitleLines.size());
	for (const SubtitleLine &line : g_state.subtitleLines)
	{
		UnicodeString u;
		if (resolveSubtitleUnicode(line.keyOrText, u))
			resolved.emplace_back(std::move(u), line.addedMs);
	}
	if (resolved.empty())
		return;

	float visFactor = 1.0f - (fadeAlpha > 0.0f ? fadeAlpha : 0.0f);
	if (subtitlesAsOriginal())
	{
		// (the black of FADE_OUT_TO_BLACK is a clip of the interface's own, above it or below)
		const float come = static_cast<float>(timeGetTime() - resolved.front().second) / SUBTITLE_FADE_MS;
		const SubtitleLine &last = g_state.subtitleLines.back();
		const unsigned now = TheGameLogic ? TheGameLogic->getFrame() : 0;
		const float gone = last.expireFrame > 0 && now > last.expireFrame ? static_cast<float>(now - last.expireFrame) / SUBTITLE_FADE_FRAMES : 0.0f;
		visFactor = std::max(0.0f, std::min(1.0f, come) - gone);
	}
	const unsigned clipA = (color >> 24) & 0xFFu;
	const unsigned fadeA = static_cast<unsigned>(255.0f * visFactor + 0.5f);
	const unsigned maxA = std::min(clipA, fadeA);
	if (maxA == 0)
		return;

	// Retail GameSubTitles.cpp (0x00521E60) & SettingsCommon.xml (<UISubtitleDisplay>):
	//   1) PanelColor fill: R=0, G=0, B=0, A=min(128, maxA)
	//   2) Inner 1px black drop-border at (x0, y0) .. (x1 + 1, y1 + 1), A=min(255, 2 * panelA)
	//   3) Outer 1px grey-white border at (x0 - 1, y0 - 1) .. (x1 + 1, y1 + 1), 0x7F7F7FFF (A=min(127, maxA))
	const unsigned panelA = std::min(128u, maxA);
	const uint32_t fillCol = (panelA << 24);
	const RA3AptCanvas::Vertex fillQuad[6] = {
		{x0, y0, 0, 0, fillCol, 1}, {x1, y0, 0, 0, fillCol, 1}, {x1, y1, 0, 0, fillCol, 1},
		{x0, y0, 0, 0, fillCol, 1}, {x1, y1, 0, 0, fillCol, 1}, {x0, y1, 0, 0, fillCol, 1},
	};
	canvas.triangles(fillQuad, 6, nullptr);

	const unsigned innerA = std::min(255u, std::min(panelA * 2u, maxA));
	const uint32_t innerCol = (innerA << 24);
	const float ix0 = x0, iy0 = y0, ix1 = x1 + 1.0f, iy1 = y1 + 1.0f;
	const RA3AptCanvas::Vertex innerLines[8] = {
		{ix0, iy0, 0, 0, innerCol, 1}, {ix1, iy0, 0, 0, innerCol, 1},
		{ix1, iy0, 0, 0, innerCol, 1}, {ix1, iy1, 0, 0, innerCol, 1},
		{ix1, iy1, 0, 0, innerCol, 1}, {ix0, iy1, 0, 0, innerCol, 1},
		{ix0, iy1, 0, 0, innerCol, 1}, {ix0, iy0, 0, 0, innerCol, 1},
	};
	canvas.lines(innerLines, 8, 1.0f);

	const unsigned outerA = std::min(127u, maxA);
	const uint32_t outerCol = (outerA << 24) | 0x00FFFFFFu;
	const float ox0 = x0 - 1.0f, oy0 = y0 - 1.0f, ox1 = x1 + 1.0f, oy1 = y1 + 1.0f;
	const RA3AptCanvas::Vertex outerLines[8] = {
		{ox0, oy0, 0, 0, outerCol, 1}, {ox1, oy0, 0, 0, outerCol, 1},
		{ox1, oy0, 0, 0, outerCol, 1}, {ox1, oy1, 0, 0, outerCol, 1},
		{ox1, oy1, 0, 0, outerCol, 1}, {ox0, oy1, 0, 0, outerCol, 1},
		{ox0, oy1, 0, 0, outerCol, 1}, {ox0, oy0, 0, 0, outerCol, 1},
	};
	canvas.lines(outerLines, 8, 1.0f);

	// Retail UISubtitleDisplay text (0x00536880 & 0x00521E60): Font="Lucida Sans" Size="14" (14pt -> 18.67 stage px),
	// TextColor=(255,204,0) (#FFCC00), no outline, left-aligned, bottom-anchored inside subtitlePanelSurface
	// (panel width = 506.2, 7-line height = 162.0 on 1365x768 stage; 760 x 243 px at 1.5x scale).
	const float scale = (x1 - x0) / 506.2f;
	if (scale <= 0.05f)
		return;
	const float fontPx = 18.67f * scale;
	const float padX = 12.0f * scale;
	const float padY = 8.0f * scale;
	const float lineGap = 3.0f * scale;
	const float tx0 = x0 + padX;
	const float tx1 = x1 - padX;
	if (tx1 <= tx0 + 4.0f)
		return;

	const AsciiString fontName("Lucida Sans");
	if (subtitlesAsOriginal())
	{
		drawSubtitleLines(canvas, resolved, fontName, fontPx, x0, y0, x1, y1, (maxA << 24) | 0x00FFCC00u);
		return;
	}
	std::vector<float> heights(resolved.size(), fontPx * 1.15f);
	for (size_t i = 0; i < resolved.size(); ++i)
	{
		canvas.textLeading(2.0f * scale);
		canvas.text(resolved[i].first, fontName, fontPx, 0u, tx0, y0, tx1, y1, 0u, true, 0u);
		float mw = 0.0f, mh = 0.0f;
		if (canvas.lastTextSize(mw, mh) && mh > 1.0f)
			heights[i] = mh;
	}

	// Smooth 180ms upward scroll animation when a new line arrives at the bottom (matching GameSubTitles 0x00522190)
	float scrollSlide = 0.0f;
	const unsigned nowMs = timeGetTime();
	const unsigned newestMs = resolved.back().second;
	if (newestMs > 0 && nowMs >= newestMs && (nowMs - newestMs) < 180u)
	{
		const float t = 1.0f - static_cast<float>(nowMs - newestMs) / 180.0f;
		scrollSlide = (heights.back() + lineGap) * t;
	}

	const uint32_t textCol = (maxA << 24) | 0x00FFCC00u;
	float curBottom = (y1 - padY) + scrollSlide;
	for (size_t i = resolved.size(); i-- > 0;)
	{
		const float h = heights[i];
		const float top = curBottom - h;
		if (curBottom > y0)
		{
			canvas.textLeading(2.0f * scale);
			canvas.text(resolved[i].first, fontName, fontPx, textCol, tx0, top, tx1, curBottom + 4.0f * scale, 0u, true, 0u);
		}
		curBottom = top - lineGap;
		if (curBottom <= y0)
			break;
	}
}

void showInfoBox(const char *key, ObjectID objectId, const Coord3D *pos, const char *message, float durationSec, const char *image)
{
	std::string k = (key && *key) ? std::string(key) : (objectId != INVALID_ID ? ("#" + std::to_string(static_cast<unsigned>(objectId))) : "default");
	removeInfoBox(k.c_str(), objectId);

	InfoBox box;
	box.key = k;
	box.objectId = objectId;
	if (pos)
	{
		box.hasPos = true;
		box.pos = *pos;
	}
	box.message = message ? message : "";
	box.image = image ? image : "";
	if (durationSec > 0.0f && TheGameLogic)
	{
		const unsigned frames = static_cast<unsigned>(durationSec * LOGICFRAMES_PER_SECOND + 0.5f);
		box.expireFrame = TheGameLogic->getFrame() + (frames > 0 ? frames : 1u);
	}
	g_state.infoBoxes.push_back(std::move(box));
}

void removeInfoBox(const char *key, ObjectID objectId)
{
	for (size_t i = g_state.infoBoxes.size(); i-- > 0;)
	{
		const InfoBox &b = g_state.infoBoxes[i];
		const bool matchKey = key && *key && _stricmp(b.key.c_str(), key) == 0;
		const bool matchObj = objectId != INVALID_ID && b.objectId == objectId;
		if (matchKey || matchObj)
			g_state.infoBoxes.erase(g_state.infoBoxes.begin() + static_cast<ptrdiff_t>(i));
	}
}

void setFlashHudElement(const char *elementId, bool flash)
{
	if (!elementId || !*elementId)
		return;
	const std::string k = Sage::lowerCase(elementId);
	if (flash)
		g_state.flashElements.insert(k);
	else
		g_state.flashElements.erase(k);
}

void setFlashBuildButton(const char *templateName, bool flash)
{
	const std::string k = normalizeName(templateName);
	if (k.empty())
		return;
	if (flash)
		g_state.flashBuilds.insert(k);
	else
		g_state.flashBuilds.erase(k);
}

void setFlashAbilityButton(const char *unitName, ObjectID objectId, const char *commandName, bool flash)
{
	if (!commandName || !*commandName)
		return;
	for (size_t i = g_state.flashAbilities.size(); i-- > 0;)
		if (sameAbility(g_state.flashAbilities[i], unitName, objectId, commandName))
			g_state.flashAbilities.erase(g_state.flashAbilities.begin() + static_cast<ptrdiff_t>(i));
	if (flash)
	{
		AbilityRef ref;
		ref.unitName = unitName ? unitName : "";
		ref.objectId = objectId;
		ref.command = commandName;
		g_state.flashAbilities.push_back(std::move(ref));
	}
}

void setFlashPowerButton(const char *powerName, bool flash)
{
	const std::string k = normalizeName(powerName);
	if (k.empty())
		return;
	if (flash)
		g_state.flashPowers.insert(k);
	else
		g_state.flashPowers.erase(k);
}

void stopAllFlashing()
{
	g_state.flashElements.clear();
	g_state.flashBuilds.clear();
	g_state.flashAbilities.clear();
	g_state.flashPowers.clear();
}

void setDisableHudElement(const char *elementId, bool disable)
{
	if (!elementId || !*elementId)
		return;
	const std::string k = Sage::lowerCase(elementId);
	if (disable)
		g_state.disabledElements.insert(k);
	else
		g_state.disabledElements.erase(k);
}

void setDisableBuildButton(const char *templateName, bool disable)
{
	const std::string k = normalizeName(templateName);
	if (k.empty())
		return;
	if (disable)
		g_state.disabledBuilds.insert(k);
	else
		g_state.disabledBuilds.erase(k);
}

void setDisableAbilityButton(const char *unitName, ObjectID objectId, const char *commandName, bool disable)
{
	if (!commandName || !*commandName)
		return;
	for (size_t i = g_state.disabledAbilities.size(); i-- > 0;)
		if (sameAbility(g_state.disabledAbilities[i], unitName, objectId, commandName))
			g_state.disabledAbilities.erase(g_state.disabledAbilities.begin() + static_cast<ptrdiff_t>(i));
	if (disable)
	{
		AbilityRef ref;
		ref.unitName = unitName ? unitName : "";
		ref.objectId = objectId;
		ref.command = commandName;
		g_state.disabledAbilities.push_back(std::move(ref));
	}
}

void setDisablePowerButton(const char *powerName, bool disable)
{
	const std::string k = normalizeName(powerName);
	if (k.empty())
		return;
	if (disable)
		g_state.disabledPowers.insert(k);
	else
		g_state.disabledPowers.erase(k);
}

void defineObjective(const char *id, const char *title, const char *description, const char *category, bool bonus, bool initialActive)
{
	if (!id || !*id)
		return;
	Objective *existing = findObjective(id);
	const bool isNew = (existing == nullptr);
	if (!existing)
	{
		Objective obj;
		obj.id = id;
		g_state.objectives.push_back(std::move(obj));
		existing = &g_state.objectives.back();
	}
	existing->title = title ? title : "";
	existing->description = description ? description : "";
	existing->category = normalizeCategory(category);
	existing->bonus = bonus;
	// Retail MapMissionObjectives chunk reader (0x004EAC00) initializes status = 1 (Active) without popup/EVA.
	if (isNew && initialActive)
	{
		existing->status = OBJECTIVE_ACTIVE;
		existing->activationOrder = g_state.nextObjectiveOrder++;
	}
	recomputeObjectiveOrdinals();
}

void setObjectiveStatus(const char *id, ObjectiveStatus status, bool emitPopup)
{
	Objective *obj = findObjective(id);
	const bool checked = RA3Scripts::checkedOpsOn() != FALSE;
	if (!obj && !checked)
	{
		defineObjective(id, id, "", "Attack", false, false);
		obj = findObjective(id);
	}
	if (!obj)
		return;
	const ObjectiveStatus prev = obj->status;
	if (checked)
	{
		// (0x4DFB30, E1) only a change; it is said when a hidden one comes and when one is done
		if (prev == status)
			return;
		if (emitPopup && RA3Eva::get())
		{
			if (prev == OBJECTIVE_HIDDEN && status == OBJECTIVE_ACTIVE)
				RA3Eva::get()->playRA3Misc(obj->bonus ? "NewBonusObjective" : "NewMissionObjective");
			else if (status == OBJECTIVE_COMPLETED)
				RA3Eva::get()->playRA3Misc(obj->bonus ? "CompletedBonusMissionObjective" : "CompletedMissionObjective");
		}
		if (status == OBJECTIVE_ACTIVE && prev != OBJECTIVE_HIDDEN)
			emitPopup = false;
	}
	obj->status = status;
	if (status == OBJECTIVE_HIDDEN)
		obj->activationOrder = 0;
	else if (obj->activationOrder == 0)
		obj->activationOrder = g_state.nextObjectiveOrder++;
	recomputeObjectiveOrdinals();

	if (emitPopup && prev != status && (status == OBJECTIVE_ACTIVE || status == OBJECTIVE_COMPLETED))
	{
		ObjectivePopup pop;
		pop.serial = g_nextPopupSerial++;
		pop.objectiveId = obj->id;
		if (status == OBJECTIVE_ACTIVE)
			pop.title = obj->bonus ? "GUI:NEWBONUSTACTICALOBJECTIVE" : "GUI:NEWPRIMARYTACTICALOBJECTIVE";
		else
			pop.title = "GUI:TACTICALOBJECTIVECOMPLETE";
		pop.text = obj->title;
		pop.category = obj->category;
		pop.bonus = obj->bonus;
		g_state.popups.push_back(std::move(pop));
	}
}

void setObjectiveCategory(const char *id, const char *category)
{
	Objective *obj = findObjective(id);
	if (!obj && id && *id)
	{
		defineObjective(id, id, "", category, false);
		return;
	}
	if (obj && category && *category)
		obj->category = normalizeCategory(category);
}

void linkObjectiveObject(const char *id, ObjectID objectId)
{
	Objective *obj = findObjective(id);
	if (!obj && id && *id)
	{
		defineObjective(id, id, "", "Attack", false);
		obj = findObjective(id);
	}
	if (!obj)
		return;
	obj->objectId = objectId;
	obj->hasPos = false;
	obj->links.assign(1, MissionLink{objectId});
}

void linkObjectivePosition(const char *id, const Coord3D &pos)
{
	Objective *obj = findObjective(id);
	if (!obj && id && *id)
	{
		defineObjective(id, id, "", "Attack", false);
		obj = findObjective(id);
	}
	if (!obj)
		return;
	obj->objectId = INVALID_ID;
	obj->hasPos = true;
	obj->pos = pos;
	obj->links.assign(1, MissionLink{INVALID_ID, true, pos});
}

void unlinkObjective(const char *id)
{
	Objective *obj = findObjective(id);
	if (!obj)
		return;
	obj->objectId = INVALID_ID;
	obj->hasPos = false;
	obj->links.clear();
}

namespace
{
/// the last of its places is the one the single fields have
template <class T> void changeLink(T &what, const MissionLink &link, bool on)
{
	const auto at = std::find(what.links.begin(), what.links.end(), link);
	if (on && at == what.links.end())
		what.links.push_back(link);
	else if (on && at != what.links.end())
		at->category = link.category;
	else if (!on && at != what.links.end())
		what.links.erase(at);
	const MissionLink last = what.links.empty() ? MissionLink() : what.links.back();
	what.objectId = last.objectId;
	what.hasPos = last.hasPos;
	what.pos = last.pos;
}
}

void setObjectiveLink(const char *id, const MissionLink &link, bool on)
{
	if (Objective *obj = findObjective(id))
		changeLink(*obj, link, on);
}

void replaceObjectiveObject(ObjectID was, ObjectID now)
{
	for (Objective &one : g_state.objectives)
	{
		const auto at = std::find_if(one.links.begin(), one.links.end(), [was](const MissionLink &link) { return link.objectId == was; });
		if (at == one.links.end())
			continue;
		MissionLink link = *at;
		changeLink(one, link, false);
		link.objectId = now;
		changeLink(one, link, true);
	}
}

void setHotSpotLink(const char *id, const MissionLink &link, bool on)
{
	HotSpot *hs = findHotSpot(id);
	if (!hs)
		return;
	if (on && link.objectId != INVALID_ID)	// (an object is at one hot spot at a time)
		for (HotSpot &other : g_state.hotSpots)
			if (&other != hs)
				changeLink(other, link, false);
	changeLink(*hs, link, on);
	RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
}

void showHotSpot(const char *id, bool visible)
{
	HotSpot *hs = findHotSpot(id);
	if (!hs || hs->visible == visible)
		return;
	hs->visible = visible;
	RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
}

void ackPopup(unsigned serial)
{
	for (size_t i = 0; i < g_state.popups.size(); ++i)
	{
		if (g_state.popups[i].serial == serial)
		{
			g_state.popups.erase(g_state.popups.begin() + static_cast<ptrdiff_t>(i));
			return;
		}
	}
}

void defineHotSpot(const char *id, const char *title, const char *description)
{
	if (!id || !*id)
		return;
	HotSpot *hs = findHotSpot(id);
	if (!hs)
	{
		HotSpot created;
		created.id = id;
		g_state.hotSpots.push_back(std::move(created));
		hs = &g_state.hotSpots.back();
	}
	hs->title = title ? title : "";
	hs->description = description ? description : "";
}

void setHotSpotVisible(const char *id, bool visible)
{
	HotSpot *hs = findHotSpot(id);
	if (!hs && visible)
	{
		defineHotSpot(id, id, "");
		hs = findHotSpot(id);
	}
	if (hs)
	{
		hs->visible = visible;
		if (!visible)
			hs->active = false;
		RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
	}
}

void setHotSpotActiveness(const char *id, bool active)
{
	// IDA 0x556B70 (SET_MISSION_HOT_SPOT_ACTIVENESS): updates +49 active flag without hiding +48 visible.
	HotSpot *hs = findHotSpot(id);
	if (RA3Scripts::checkedOpsOn() && (!hs || hs->active == active))		// (0x4DF9B0, E1)
		return;
	if (!hs && active && id && *id)
	{
		defineHotSpot(id, id, "");
		hs = findHotSpot(id);
	}
	if (hs)
	{
		hs->active = active;
		if (active)
			RA3Scripts::notifyHotSpotActivated(AsciiString(id ? id : ""));
	}
}

void linkHotSpotObject(const char *id, ObjectID objectId)
{
	HotSpot *hs = findHotSpot(id);
	if (!hs && id && *id)
	{
		defineHotSpot(id, id, "");
		hs = findHotSpot(id);
	}
	if (hs)
	{
		hs->objectId = objectId;
		hs->hasPos = false;
		hs->links.assign(1, MissionLink{objectId});
		RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
	}
}

void linkHotSpotPosition(const char *id, const Coord3D &pos)
{
	HotSpot *hs = findHotSpot(id);
	if (!hs && id && *id)
	{
		defineHotSpot(id, id, "");
		hs = findHotSpot(id);
	}
	if (hs)
	{
		hs->objectId = INVALID_ID;
		hs->hasPos = true;
		hs->pos = pos;
		hs->links.assign(1, MissionLink{INVALID_ID, true, pos});
		RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
	}
}

void unlinkHotSpot(const char *id)
{
	HotSpot *hs = findHotSpot(id);
	if (hs)
	{
		hs->objectId = INVALID_ID;
		hs->hasPos = false;
		hs->links.clear();
		RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
	}
}

bool activateHotSpot(const char *id)
{
	HotSpot *hs = findHotSpot(id);
	if (!hs)
		return false;
	hs->active = true;
	hs->visible = false;
	RA3CampaignData5::syncHotSpotMarker(hs->id.c_str(), hs->visible, hs->hasPos, hs->pos, hs->objectId);
	RA3Scripts::notifyHotSpotActivated(AsciiString(id ? id : ""));
	return true;
}

void deactivateHotSpot(const char *id)
{
	HotSpot *hs = findHotSpot(id);
	if (hs)
		hs->active = false;
}

static std::string normalizeTimerCounterKey(const char *raw)
{
	if (scriptOpParityOn())
		return raw ? std::string(raw) : std::string();		// (0x57B890, 0x57B910, 0xAAD150: exact ASCII "<owner>/<name>")
	std::string out = Sage::lowerCase(raw);
	while (!out.empty() && out.front() == '/')
		out.erase(out.begin());
	return out;
}

void showCountdownTimer(const char *timerName, const char *labelKey)
{
	const std::string k = normalizeTimerCounterKey(timerName);
	if (k.empty())
		return;
	for (size_t i = 0; i < g_state.displayedTimers.size(); ++i)
	{
		if (g_state.displayedTimers[i].key == k)
		{
			g_state.displayedTimers[i].rawName = timerName ? timerName : "";
			g_state.displayedTimers[i].labelKey = labelKey ? labelKey : "";
			return;
		}
	}
	DisplayedTimer dt;
	dt.key = k;
	dt.rawName = timerName ? timerName : "";
	dt.labelKey = labelKey ? labelKey : "";
	g_state.displayedTimers.push_back(std::move(dt));
}

void hideCountdownTimer(const char *timerName)
{
	const std::string k = normalizeTimerCounterKey(timerName);
	if (k.empty())
		return;
	for (size_t i = g_state.displayedTimers.size(); i-- > 0;)
		if (g_state.displayedTimers[i].key == k)
			g_state.displayedTimers.erase(g_state.displayedTimers.begin() + static_cast<ptrdiff_t>(i));
}

void hideCounterRow(const char *name)
{
	const std::string k = normalizeTimerCounterKey(name);
	g_state.counterRows.erase(std::remove_if(g_state.counterRows.begin(), g_state.counterRows.end(),
		[&](const CounterRow &row) { return row.name == k; }), g_state.counterRows.end());
}

/// (0xAAD150, 0xAAD1E0, E1) one of a name; shown again it is a new one, below the others
void showCounterRow(const char *name, const char *labelKey, const std::string &counterKey, bool timer)
{
	hideCounterRow(name);
	CounterRow row;
	row.name = normalizeTimerCounterKey(name);
	row.labelKey = labelKey ? labelKey : "";
	row.counterKey = counterKey;
	row.timer = timer;
	if (!row.name.empty())
		g_state.counterRows.push_back(std::move(row));
}

/** (0xA98A10, 0xA92810, E1) the scripts' countdowns and counters, one below the other from the surface's corner, each on a
	* dark ground 5 wider on both sides. The fonts and colours are the UITimerDisplay's; a countdown that is over has the other
	* font and changes between its colour and the flash one. The fonts' sizes are for a window 768 high (0x522350) */
void drawCounterRows(RA3AptCanvas &canvas, float x0, float y0, float y1, unsigned int color)
{
	if (!RA3Scripts::checkedOpsOn() || !g_state.countdownTimerDisplayEnabled || !TheGameLogic || !TheGameText)
		return;
	const RA3TacticalUIData::TimerDisplayDataSpec &look = RA3TacticalUIData::timerDisplay();
	const float scale = (y1 - y0) / 100.0f;		// (the surface is 100 high on a stage of 768)
	const uint32_t alpha = color & 0xFF000000u;
	const auto argb = [alpha](const uint8_t rgb[3]) { return alpha | (uint32_t(rgb[0]) << 16) | (uint32_t(rgb[1]) << 8) | rgb[2]; };
	static UnsignedInt s_changed = 0;
	static bool s_normal = true;
	const UnsignedInt now = TheGameLogic->getFrame();
	// the original's oversight: the seconds of the data (0.5) are taken for frames (0xA81780), so it changes each time it is drawn
	const UnsignedInt period = static_cast<UnsignedInt>(look.flashDurationSec);
	float y = std::floor(y0 + 0.5f);
	for (const CounterRow &row : g_state.counterRows)
	{
		const Int value = RA3Scripts::counterOf(row.counterKey);
		const Int seconds = std::max(0, value) / LOGICFRAMES_PER_SECOND;
		const UnicodeString label = TheGameText->fetch(row.labelKey.c_str());
		UnicodeString text;
		if (row.timer)
			text.format(L"%s %d:%02d", label.str(), seconds / 60, seconds % 60);
		else
			text.format(L"%s %d", label.str(), value);
		const bool over = row.timer && seconds == 0;
		const RA3TacticalUIData::FontSpec &font = over ? look.readyFont : look.normalFont;
		const AsciiString face(font.name.c_str());
		const float height = std::floor(static_cast<float>(font.size) * scale + 0.5f) * 96.0f / 72.0f;
		uint32_t ink = argb(look.normalColor);
		if (over && look.flashDurationSec != 0.0f)
		{
			if (now >= s_changed + period || now < s_changed)
			{
				s_changed = now;
				s_normal = !s_normal;
			}
			if (!s_normal)
				ink = argb(look.flashColor);
		}
		float width = 0.0f, lines = height * 1.15f;
		canvas.text(text, face, height, 0u, x0, y, x0 + 4096.0f, y + 4.0f * height, 0u, false, 0u);
		canvas.lastTextSize(width, lines);
		const float x = std::floor(x0 + 0.5f) - (look.centered ? std::floor(width * 0.5f) : 0.0f);
		const uint32_t dark = ((alpha >> 25) << 24);
		const RA3AptCanvas::Vertex ground[6] = {
			{x - 5.0f, y, 0, 0, dark, 1}, {x + width + 5.0f, y, 0, 0, dark, 1}, {x + width + 5.0f, y + lines, 0, 0, dark, 1},
			{x - 5.0f, y, 0, 0, dark, 1}, {x + width + 5.0f, y + lines, 0, 0, dark, 1}, {x - 5.0f, y + lines, 0, 0, dark, 1},
		};
		canvas.triangles(ground, 6, nullptr);
		canvas.text(text, face, height, ink, x, y, x + width + 64.0f, y + 2.0f * lines, 0u, false, 1u);
		y += std::floor(lines);
	}
}

void setCountdownTimerDisplayEnabled(bool enabled)
{
	g_state.countdownTimerDisplayEnabled = enabled;
}

void showCounter(const char *counterName, const char *labelKey)
{
	const std::string k = normalizeTimerCounterKey(counterName);
	if (k.empty())
		return;
	for (size_t i = 0; i < g_state.displayedCounters.size(); ++i)
	{
		if (g_state.displayedCounters[i].key == k)
		{
			g_state.displayedCounters[i].rawName = counterName ? counterName : "";
			g_state.displayedCounters[i].labelKey = labelKey ? labelKey : "";
			return;
		}
	}
	DisplayedCounter dc;
	dc.key = k;
	dc.rawName = counterName ? counterName : "";
	dc.labelKey = labelKey ? labelKey : "";
	g_state.displayedCounters.push_back(std::move(dc));
}

void hideCounter(const char *counterName)
{
	const std::string k = normalizeTimerCounterKey(counterName);
	if (k.empty())
		return;
	for (size_t i = g_state.displayedCounters.size(); i-- > 0;)
		if (g_state.displayedCounters[i].key == k)
			g_state.displayedCounters.erase(g_state.displayedCounters.begin() + static_cast<ptrdiff_t>(i));
}

void showMilitaryCaption(const char *keyOrText, float durationSec)
{
	if (RA3Scripts::checkedOpsOn())
	{
		// (0xAC4CB0, 0xAC4BF0, 0xA7A260) of a dialog event only a text that begins with a star
		if (keyOrText && strncmp(keyOrText, "DIALOGEVENT:", 12) == 0 && keyOrText[12] && TheGameText)
		{
			const UnicodeString text = TheGameText->fetch(keyOrText);
			if (text.isEmpty() || text.str()[0] != L'*')
				return;
		}
		updateCaption();
		g_state.militaryCaption = keyOrText ? keyOrText : "";
		g_state.militaryCaptionExpireFrame = static_cast<unsigned>(std::max(0.0, std::ceil(static_cast<double>(durationSec) * 1000.0)));
		return;
	}
	g_state.militaryCaption = keyOrText ? keyOrText : "";
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const UnsignedInt durFrames = durationSec > 0.0f
		? static_cast<UnsignedInt>(durationSec * LOGICFRAMES_PER_SECOND + 0.5f)
		: static_cast<UnsignedInt>(5 * LOGICFRAMES_PER_SECOND);
	g_state.militaryCaptionExpireFrame = g_state.militaryCaption.empty() ? 0u : (now + durFrames);
}

void setLetterbox(bool on, bool withRadar)
{
	g_state.letterbox = on;
	g_state.uiShown = false;
	g_state.letterboxRadar = on && withRadar;
	if (!on && RA3Scripts::checkedOpsOn())
		g_state.uiHidden = false;		// (0xAB54B0, E1) the panel comes back, whatever hid it
	if (on && TheLookAtTranslator && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		const char *uiOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
		if (!(uiOld != nullptr && uiOld[0] == '1'))
			TheLookAtTranslator->stopScrolling();
	}
}

void fadeToBlack(float seconds)
{
	g_state.fadeFrom = currentFadeAlpha();
	g_state.fadeTo = 1.0f;
	g_state.fadeStartMs = timeGetTime();
	g_state.fadeDurationMs = seconds > 0.0f ? static_cast<unsigned>(seconds * 1000.0f + 0.5f) : 0u;
}

void fadeInFromBlack(float seconds)
{
	g_state.fadeFrom = currentFadeAlpha();
	g_state.fadeTo = 0.0f;
	g_state.fadeStartMs = timeGetTime();
	g_state.fadeDurationMs = seconds > 0.0f ? static_cast<unsigned>(seconds * 1000.0f + 0.5f) : 0u;
}

void setFadeImmediate(float alpha)
{
	const float clamped = alpha < 0.0f ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);
	g_state.fadeFrom = clamped;
	g_state.fadeTo = clamped;
	g_state.fadeStartMs = timeGetTime();
	g_state.fadeDurationMs = 0u;
}

void setInputDisabled(bool disabled)
{
	g_state.inputDisabled = disabled;
	if (disabled && TheLookAtTranslator && TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game())
	{
		const char *uiOld = CSE_LOGIC_ENV("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD");
		if (!(uiOld != nullptr && uiOld[0] == '1'))
			TheLookAtTranslator->stopScrolling();
	}
}

void setUIHidden(bool hidden)
{
	g_state.uiHidden = hidden;
	g_state.uiShown = !hidden && RA3Scripts::checkedOpsOn();
}

void setCoopAIEnabled(bool enabled)
{
	g_state.coopAIEnabled = enabled;
}

void setCoopAIOrder(const char *order, const Coord3D *pos, ObjectID targetObj)
{
	g_state.coopAIOrder = (order && *order) ? order : "normal";
	if (pos)
	{
		g_state.coopAIHasTarget = true;
		g_state.coopAITargetPos = *pos;
	}
	else
	{
		g_state.coopAIHasTarget = false;
	}
	g_state.coopAITargetObject = targetObj;
	RA3Scripts::notifyCoOpAIOrder(AsciiString(g_state.coopAIOrder.c_str()), targetObj, pos);
}

void playRadarMovie(const char *movieName)
{
	if (!movieName || !*movieName)
		return;
	g_kwRadarMovieEndFrame = 0;
	g_state.radarMovie = movieName;
	g_state.finishedVideos.erase(Sage::lowerCase(movieName));
	const bool fastMedia = getenv("RA3_TUTORIAL_FAST_AUDIO") && getenv("RA3_TUTORIAL_FAST_AUDIO")[0] == '1';
	if ((TheGlobalData && TheGlobalData->m_headless) || fastMedia)
	{
		if (Sage::kwCampaignMissionsOn())
		{
			// KW 1.02 0x0053C06B -> 0x0053983F (E1): defer completion to RA3Tutorial::update() between logic frames
			// so downstream scripts in the same ScriptList pass do not steal HAS_FINISHED_VIDEO before top-of-list scripts.
			g_state.radarMoviePlaying = true;
			return;
		}
		g_state.radarMoviePlaying = false;
		g_state.finishedVideos.insert(Sage::lowerCase(movieName));
		return;
	}
	if (RA3Movie::play(movieName, movieName))
	{
		g_state.radarMoviePlaying = true;
		queueMovieSubtitles(movieName);
	}
	else
	{
		if (Sage::kwCampaignMissionsOn())
		{
			const unsigned subMs = queueMovieSubtitles(movieName);
			const UnsignedInt nowFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
			g_kwRadarMovieEndFrame = subMs > 0
				? (nowFrame + static_cast<UnsignedInt>((subMs * LOGICFRAMES_PER_SECOND + 999u) / 1000u))
				: 0u;
			g_state.radarMoviePlaying = true;
			return;
		}
		g_state.radarMoviePlaying = false;
		g_state.finishedVideos.insert(Sage::lowerCase(movieName));
		// (ours: an installation without its films still has what is said in them)
		queueMovieSubtitles(movieName);
	}
}

void notifyMovieFinished(const char *movieName)
{
	const std::string key = Sage::lowerCase((movieName && *movieName) ? movieName : g_state.radarMovie.c_str());
	if (!key.empty())
		g_state.finishedVideos.insert(key);
	if (!movieName || !*movieName || _stricmp(g_state.radarMovie.c_str(), movieName) == 0)
	{
		g_state.radarMoviePlaying = false;
		g_kwRadarMovieEndFrame = 0;
	}
}

void setProposition(const char *name, bool on)
{
	if (!name || !*name)
		return;
	for (auto it = g_state.propositions.begin(); it != g_state.propositions.end(); )
	{
		if (_stricmp(it->c_str(), name) == 0)
			it = g_state.propositions.erase(it);
		else
			++it;
	}
	if (on)
		g_state.propositions.insert(name);
}

void triggerScriptEvent(const char *name)
{
	if (!name || !*name)
		return;
	g_state.triggeredEvents.insert(name);
}

void clearScriptEvent(const char *name)
{
	if (!name || !*name)
		return;
	for (auto it = g_state.triggeredEvents.begin(); it != g_state.triggeredEvents.end(); )
	{
		if (_stricmp(it->c_str(), name) == 0)
			it = g_state.triggeredEvents.erase(it);
		else
			++it;
	}
}

void requestProductionQueueTab(const char *tabName, int tabIndex)
{
	if (!g_state.active)
		g_state.active = true;
	if (tabName && *tabName)
	{
		g_state.requestedQueueTab = tabName;
	}
	else
	{
		static const char *const kQueueNames[] = {
			"MAIN_STRUCTURE", "OTHER_STRUCTURE", "INFANTRY", "VEHICLE", "AIRCRAFT", "UPGRADE", "WATERCRAFT"
		};
		if (tabIndex >= 0 && tabIndex < static_cast<int>(sizeof(kQueueNames) / sizeof(kQueueNames[0])))
			g_state.requestedQueueTab = kQueueNames[tabIndex];
		else
			g_state.requestedQueueTab.clear();
	}
	if (!g_state.requestedQueueTab.empty())
		++g_state.requestedQueueTabSerial;
}

void pushNewIntelPopup(const char *entryId)
{
	if (!g_state.active)
		g_state.active = true;
	g_state.lastNewIntelEntryId = entryId ? entryId : "";
	++g_state.newIntelPopupSerial;
}

void ackNewIntelPopup(unsigned serial)
{
	if (g_state.newIntelPopupSerial == serial)
	{
		g_state.newIntelPopupSerial = 0;
		g_state.lastNewIntelEntryId.clear();
	}
}

} // namespace RA3Tutorial
