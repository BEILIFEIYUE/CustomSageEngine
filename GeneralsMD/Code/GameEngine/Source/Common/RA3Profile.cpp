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

// RA3Profile.cpp -- OpenCNC (Red Alert 3): see RA3Profile.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/SageTextCase.h"
#include "Common/RA3Profile.h"

#include "Common/ArchiveFileSystem.h"
#include "Common/EngineExtension.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/RA3CampaignData5.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "Common/SageXmlView.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/UserPreferences.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/RA3Apt.h"
#include "GameClient/RA3UIData.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwctype>
#include <map>
#include <set>

namespace
{

const char *const DEFAULT_PROFILE = "Player";
const float CREDITS_STAGE_W = 535.0f;
const float CREDITS_STAGE_H = 329.115f;
const float CREDITS_INITIAL_OFFSET = 55.0f;

std::string trimAscii(const char *raw)
{
	if (!raw)
		return std::string();
	const char *b = raw;
	while (*b == ' ' || *b == '\t' || *b == '\r' || *b == '\n')
		++b;
	const char *e = b + strlen(b);
	while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n'))
		--e;
	return std::string(b, static_cast<size_t>(e - b));
}

bool sameProfileName(const std::string &a, const std::string &b)
{
	UnicodeString ua, ub;
	ua.translate(AsciiString(a.c_str()));
	ub.translate(AsciiString(b.c_str()));
	return _wcsicmp(ua.str(), ub.str()) == 0;
}

bool validProfileName(const std::string &trimmed)
{
	if (trimmed.empty())
		return false;
	UnicodeString u;
	u.translate(AsciiString(trimmed.c_str()));
	const int len = u.getLength();
	if (len < 1 || len > 16)
		return false;
	const WideChar *w = u.str();
	for (int i = 0; i < len; ++i)
	{
		const WideChar ch = w[i];
		if (ch < 0x20)
			return false;
		switch (ch)
		{
		case L'/':
		case L'\\':
		case L':':
		case L'*':
		case L'?':
		case L'"':
		case L'<':
		case L'>':
		case L'|':
		case L'=':
			return false;
		default:
			break;
		}
	}
	return true;
}

bool profilePrefFile(bool testFile, AsciiString &outFile)
{
	if (!TheGlobalData)
		return false;
	const bool inUiTest = TheGlobalData->m_ra3UI.startsWithNoCase("tests");
	const bool isTest = testFile || inUiTest;
	if (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath)
		outFile = isTest ? "KWProfilesTest.ini" : "KWProfiles.ini";
	else if (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::TiberiumWars)
		outFile = isTest ? "CC3ProfilesTest.ini" : "CC3Profiles.ini";
	else
		outFile = isTest ? "RA3ProfilesTest.ini" : "RA3Profiles.ini";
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

void readProfilesFromPrefs(const UserPreferences &prefs, std::vector<std::string> &list, std::string &current)
{
	list.clear();
	const int count = prefs.getInt("count", 0);
	for (int i = 0; i < count && i < 256; ++i)
	{
		AsciiString key;
		key.format("profile%d", i);
		const AsciiString val = prefs.getAsciiString(key, AsciiString::TheEmptyString);
		const std::string name = trimAscii(val.str());
		if (name.empty())
			continue;
		bool dup = false;
		for (const std::string &existing : list)
		{
			if (sameProfileName(existing, name))
			{
				dup = true;
				break;
			}
		}
		if (!dup)
			list.push_back(name);
	}
	if (list.empty())
		list.push_back(DEFAULT_PROFILE);

	const std::string wanted = trimAscii(prefs.getAsciiString("current", AsciiString::TheEmptyString).str());
	current = list.front();
	if (!wanted.empty())
	{
		for (const std::string &p : list)
		{
			if (sameProfileName(p, wanted))
			{
				current = p;
				break;
			}
		}
	}
}

void writeProfilesToPrefs(UserPreferences &prefs, const std::vector<std::string> &list, const std::string &current)
{
	// Remove old profileN entries first
	for (auto it = prefs.begin(); it != prefs.end();)
	{
		const char *k = it->first.str();
		if (strncmp(k, "profile", 7) == 0 && isdigit(static_cast<unsigned char>(k[7])))
			it = prefs.erase(it);
		else
			++it;
	}
	prefs["count"] = std::to_string(list.size()).c_str();
	for (size_t i = 0; i < list.size(); ++i)
	{
		AsciiString key;
		key.format("profile%u", static_cast<unsigned>(i));
		prefs[key] = list[i].c_str();
	}
	prefs["current"] = current.c_str();
}

std::string translateKeyUtf8(const std::string &key, bool *outFound = nullptr)
{
	if (outFound)
		*outFound = false;
	if (key.empty() || !TheGameText)
		return key;
	std::string k = key;
	if (k[0] == '$')
		k.erase(0, 1);
	Bool exists = FALSE;
	const UnicodeString u = TheGameText->fetch(k.c_str(), &exists);
	if (!exists)
		return key;
	if (outFound)
		*outFound = true;
	AsciiString utf8;
	utf8.translate(u);
	return utf8.str();
}

/// Locate a UI component view by concrete type name (top-level or inside UIConfigList:DynamicUIConfigList)
Sage::XmlView findUIComponent(const char *typeName)
{
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!TheSageAssetManager || !layout || !typeName)
		return Sage::XmlView();

	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash(typeName)))
	{
		Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (v.valid())
			return v;
	}

	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("UIConfigList")))
	{
		const Sage::XmlView cfgList = Sage::XmlView::of(a, *layout);
		if (!cfgList.valid())
			continue;
		for (const Sage::XmlView &dyn : cfgList.list("UIDynamicConfig"))
		{
			for (const Sage::XmlView &comp : dyn.list("ComponentList"))
			{
				if (strcmp(comp.typeName(), typeName) == 0)
					return comp;
			}
		}
	}
	return Sage::XmlView();
}

// ---------------------------------------------------------------------------
// Career statistics schema & computation
// ---------------------------------------------------------------------------

struct CareerStatDef
{
	std::string statType;			///< "Int", "Float", "Time"
	std::string statLabel;			///< "STAT:..."
	std::string counterKey;			///< stored counter key (empty for pure ratios)
	bool isRatio = false;
	std::string ratioNum;
	std::string ratioDen;
	bool noSummary = false;
	bool campaignOnly = false;
	bool onlineOnly = false;
};

struct DefaultStatSpec
{
	const char *type;
	const char *label;
	const char *counter;
	bool isRatio;
	const char *num;
	const char *den;
	bool noSummary;
	bool campaignOnly;
	bool onlineOnly;
};

const DefaultStatSpec DEFAULT_STATS[] = {
	{"Int", "STAT:CURRENT_WIN_STREAK", "CurrentWinStreak", false, "", "", true, false, false},
	{"Int", "STAT:CURRENT_LOSS_STREAK", "CurrentLossStreak", false, "", "", true, false, false},
	{"Int", "STAT:LONGEST_WIN_STREAK", "LongestWinStreak", false, "", "", true, false, false},
	{"Int", "STAT:LONGEST_LOSING_STREAK", "LongestLosingStreak", false, "", "", true, false, false},
	{"Int", "STAT:TOTAL_MATCHES_PLAYED", "TotalMatchesPlayed", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_LOSSES", "CareerLosses", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_WINS", "CareerWins", false, "", "", false, false, false},
	{"Float", "STAT:WIN_LOSS_RATIO", "", true, "CareerWins", "CareerLosses", false, false, false},
	{"Time", "STAT:AVG_GAME_LENGTH", "", true, "TotalTimePlayed", "TotalMatchesPlayed", false, false, false},
	{"Time", "STAT:TOTAL_TIME_PLAYED_OVERALL", "TotalTimePlayed", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_STRUCTURES_BUILT", "StructuresBuilt", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_STRUCTURES_LOST", "StructuresLost", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_ENEMY_STRUCTURES_DESTROYED", "StructuresDestroyed", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_ENEMY_STRUCTURES_CAPTURED", "StructuresCaptured", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_STRUCTURES_CAPTURED_BY_ENEMY", "StructuresCapturedByEnemy", false, "", "", false, false, false},
	{"Float", "STAT:CAREER_CAPTURE_RATIO", "", true, "StructuresCaptured", "StructuresCapturedByEnemy", false, false, false},
	{"Int", "STAT:CAREER_SUPER_WEAPONS_BUILT", "SuperWeaponsBuilt", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_BRIDGES_DESTROYED", "BridgesDestroyed", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_STRUCTURES_SOLD", "StructuresSold", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_UNITS_BUILT", "UnitsBuilt", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_UNITS_LOST", "UnitsLost", false, "", "", false, false, false},
	{"Int", "STAT:RTS_UNITS_KILLED", "UnitsKilled", false, "", "", false, false, false},
	{"Float", "STAT:RTS_UNIT_KILL_DEATH_RATIO", "", true, "UnitsKilled", "UnitsLost", false, false, false},
	{"Int", "STAT:RTS_AVERAGE_INCOME_RATE_PER_MINUTE", "", true, "ResourcesGathered", "TotalTimePlayed", false, false, false},
	{"Time", "STAT:SECONDS_IN_LOW_POWER", "SecondsInLowPower", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_RESOURCES_GATHERED", "ResourcesGathered", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_RESOURCES_SPENT", "ResourcesSpent", false, "", "", false, false, false},
	{"Int", "STAT:NUMBER_OF_TIMES_FORMATION_PREVIEW_USED", "FormationPreviewUsed", false, "", "", false, false, false},
	{"Float", "STAT:CAREER_EFFICIENCY_RATIO", "", true, "ValueOfUnitsKilled", "ValueOfUnitsLost", false, false, false},
	{"Int", "STAT:CAREER_VALUE_OF_UNITS_LOST", "ValueOfUnitsLost", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_VALUE_OF_UNITS_KILLED", "ValueOfUnitsKilled", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_FRIENDLY_FIRE_INCIDENTS", "FriendlyFireIncidents", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_ACTIVATED_UNIT_ABILITIES", "ActivatedUnitAbilities", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_ACTIVATED_COMMANDER_POWERS", "ActivatedCommanderPowers", false, "", "", false, false, false},
	{"Int", "STAT:CAREER_STRUCTURES_INFILTRATED", "StructuresInfiltrated", false, "", "", false, false, false},
	{"Int", "STAT:TOTAL_CAMPAIGN_MISSIONS_PLAYED", "TotalCampaignMissionsPlayed", false, "", "", false, true, false},
	{"Int", "STAT:NUMBER_OF_TIMES_DISCONNECTED", "TimesDisconnected", false, "", "", false, false, true},
	{"Int", "STAT:NUMBER_OF_TIMES_DESYNCED", "TimesDesynced", false, "", "", false, false, true},
};

const DefaultStatSpec *matchDefaultSpec(const std::string &label, size_t index)
{
	const size_t n = sizeof(DEFAULT_STATS) / sizeof(DEFAULT_STATS[0]);
	for (size_t i = 0; i < n; ++i)
	{
		if (_stricmp(DEFAULT_STATS[i].label, label.c_str()) == 0)
			return &DEFAULT_STATS[i];
	}
	return index < n ? &DEFAULT_STATS[index] : nullptr;
}

std::vector<CareerStatDef> loadCareerStatDefs()
{
	std::vector<CareerStatDef> out;
	const Sage::XmlView comp = findUIComponent("UIComponentCareerStats");
	if (comp.valid())
	{
		const std::vector<Sage::XmlView> items = comp.list("CareerStat");
		for (size_t i = 0; i < items.size(); ++i)
		{
			const Sage::XmlView &cs = items[i];
			CareerStatDef d;
			d.statType = cs.enumName("StatType");
			if (d.statType.empty())
				d.statType = "Int";
			d.statLabel = cs.string("StatLabel");
			d.isRatio = cs.boolean("IsRatio", false);
			if (d.isRatio)
			{
				d.ratioNum = cs.enumName("RatioNumerator");
				d.ratioDen = cs.enumName("RatioDenominator");
			}
			d.noSummary = cs.boolean("NoSummary", false);
			if (const DefaultStatSpec *spec = matchDefaultSpec(d.statLabel, i))
			{
				d.counterKey = spec->counter;
				d.campaignOnly = spec->campaignOnly;
				d.onlineOnly = spec->onlineOnly;
			}
			out.push_back(std::move(d));
		}
	}
	if (out.empty())
	{
		for (const DefaultStatSpec &s : DEFAULT_STATS)
		{
			CareerStatDef d;
			d.statType = s.type;
			d.statLabel = s.label;
			d.counterKey = s.counter;
			d.isRatio = s.isRatio;
			d.ratioNum = s.num;
			d.ratioDen = s.den;
			d.noSummary = s.noSummary;
			d.campaignOnly = s.campaignOnly;
			d.onlineOnly = s.onlineOnly;
			out.push_back(std::move(d));
		}
	}
	return out;
}

std::string normalizeSide(const std::string &raw)
{
	const std::string low = Sage::lowerCase(raw);
	if (Sage::tiberiumGame())
	{
		if (low.find("steeltalons") != std::string::npos || low.find("steel_talons") != std::string::npos)
			return "SteelTalons";
		if (low.find("zocom") != std::string::npos)
			return "ZOCOM";
		if (low.find("blackhand") != std::string::npos || low.find("black_hand") != std::string::npos)
			return "BlackHand";
		if (low.find("markedofkane") != std::string::npos || low.find("marked_of_kane") != std::string::npos || low == "mok")
			return "MarkedOfKane";
		if (low.find("reaper17") != std::string::npos || low.find("reaper") != std::string::npos)
			return "Reaper17";
		if (low.find("traveler59") != std::string::npos || low.find("traveler") != std::string::npos)
			return "Traveler59";
		if (low.find("gdi") != std::string::npos)
			return "GDI";
		if (low.find("nod") != std::string::npos || low.find("kaneswrath") != std::string::npos)
			return "NOD";
		if (low.find("alien") != std::string::npos || low.find("scrin") != std::string::npos)
			return "Alien";
		if (low.find("tutorial") != std::string::npos || low.find("bootcamp") != std::string::npos)
			return "Tutorial";
	}
	if (low.find("yuriko") != std::string::npos)
		return "Yuriko";
	if (low.find("soviet") != std::string::npos)
		return "Soviet";
	if (low.find("allies") != std::string::npos || low.find("allied") != std::string::npos)
		return "Allies";
	if (low.find("japan") != std::string::npos || low.find("empire") != std::string::npos || low.find("rising") != std::string::npos)
		return "Japan";
	return std::string();
}

std::vector<std::string> activeCareerSides()
{
	if (Sage::tiberiumGame())
	{
		const bool isKw = (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath) ||
		                  Sage::currentGame() == Sage::Game::KanesWrath;
		if (isKw)
			return {"GDI", "SteelTalons", "ZOCOM", "NOD", "BlackHand", "MarkedOfKane", "Alien", "Reaper17", "Traveler59"};
		return {"GDI", "NOD", "Alien"};
	}
	return {"Soviet", "Allies", "Japan"};
}

std::string normalizeBucket(const std::string &raw)
{
	const std::string low = Sage::lowerCase(raw);
	if (low == "campaign")
		return "campaign";
	if (low == "unranked" || low == "network" || low == "lan" || low == "online")
		return "unranked";
	if (low == "ranked1v1")
		return "ranked1v1";
	if (low == "ranked2v2")
		return "ranked2v2";
	if (low == "clan1v1")
		return "clan1v1";
	if (low == "clan2v2")
		return "clan2v2";
	return "skirmish";
}

bool isStreakCounter(const std::string &counter)
{
	return counter == "CurrentWinStreak" || counter == "CurrentLossStreak"
	    || counter == "LongestWinStreak" || counter == "LongestLosingStreak";
}

AsciiString statIniKey(const std::string &tag, const std::string &bucket, const std::string &side, const std::string &counter)
{
	AsciiString key;
	key.format("%s_%s_%s_%s", tag.c_str(), bucket.c_str(), side.c_str(), counter.c_str());
	return key;
}

int64_t getCounter(const UserPreferences &prefs, const std::string &tag, const std::vector<std::string> &buckets,
                   const std::string &side, const std::string &counter)
{
	if (counter.empty())
		return 0;
	if (side == "All")
	{
		if (isStreakCounter(counter))
		{
			// Streaks are only shown in single-bucket views (NoSummary=true), stored under side "All"
			int64_t val = 0;
			for (const std::string &b : buckets)
				val += prefs.getInt(statIniKey(tag, b, "All", counter), 0);
			return val;
		}
		int64_t sum = 0;
		for (const std::string &s : activeCareerSides())
			sum += getCounter(prefs, tag, buckets, s, counter);
		return sum;
	}
	int64_t total = 0;
	for (const std::string &b : buckets)
		total += prefs.getInt(statIniKey(tag, b, side, counter), 0);
	return total;
}

std::string formatTimeHms(int64_t secs)
{
	if (secs < 0)
		secs = 0;
	const long long h = static_cast<long long>(secs / 3600);
	const long long m = static_cast<long long>((secs / 60) % 60);
	const long long s = static_cast<long long>(secs % 60);
	char buf[32];
	snprintf(buf, sizeof(buf), "%02lld:%02lld:%02lld", h, m, s);
	return buf;
}

std::string formatStatCell(const CareerStatDef &def, const UserPreferences &prefs, const std::string &tag,
                           const std::vector<std::string> &buckets, const std::string &side)
{
	char buf[64];
	if (def.isRatio)
	{
		const int64_t num = getCounter(prefs, tag, buckets, side, def.ratioNum);
		const int64_t den = getCounter(prefs, tag, buckets, side, def.ratioDen);
		if (def.statType == "Float")
		{
			const double ratio = den > 0 ? static_cast<double>(num) / static_cast<double>(den) : 0.0;
			snprintf(buf, sizeof(buf), "%.2f", ratio);
			return buf;
		}
		if (def.statType == "Time")
		{
			const int64_t avg = den > 0 ? static_cast<int64_t>(std::floor(static_cast<double>(num) / static_cast<double>(den) + 0.5)) : 0;
			return formatTimeHms(avg);
		}
		// Int ratio (RTS_AVERAGE_INCOME_RATE_PER_MINUTE: ResourcesGathered per minute of TotalTimePlayed in seconds)
		const double scale = (def.ratioDen == "TotalTimePlayed") ? 60.0 : 1.0;
		const int64_t val = den > 0 ? static_cast<int64_t>(std::floor(static_cast<double>(num) * scale / static_cast<double>(den) + 0.5)) : 0;
		snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(val));
		return buf;
	}

	const int64_t val = getCounter(prefs, tag, buckets, side, def.counterKey);
	if (def.statType == "Time")
		return formatTimeHms(val);
	if (def.statType == "Float")
	{
		snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(val));
		return buf;
	}
	snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(val));
	return buf;
}

void addToPrefInt(UserPreferences &prefs, const AsciiString &key, int delta)
{
	if (delta == 0)
		return;
	const int cur = prefs.getInt(key, 0);
	prefs.setInt(key, cur + delta);
}

void updateStreaks(UserPreferences &prefs, const std::string &tag, const std::string &bucket, const std::string &side, bool won)
{
	const AsciiString curWinKey = statIniKey(tag, bucket, side, "CurrentWinStreak");
	const AsciiString curLossKey = statIniKey(tag, bucket, side, "CurrentLossStreak");
	const AsciiString maxWinKey = statIniKey(tag, bucket, side, "LongestWinStreak");
	const AsciiString maxLossKey = statIniKey(tag, bucket, side, "LongestLosingStreak");

	int curWin = prefs.getInt(curWinKey, 0);
	int curLoss = prefs.getInt(curLossKey, 0);
	int maxWin = prefs.getInt(maxWinKey, 0);
	int maxLoss = prefs.getInt(maxLossKey, 0);
	if (won)
	{
		curWin += 1;
		curLoss = 0;
		if (curWin > maxWin)
			maxWin = curWin;
	}
	else
	{
		curLoss += 1;
		curWin = 0;
		if (curLoss > maxLoss)
			maxLoss = curLoss;
	}
	prefs.setInt(curWinKey, curWin);
	prefs.setInt(curLossKey, curLoss);
	prefs.setInt(maxWinKey, maxWin);
	prefs.setInt(maxLossKey, maxLoss);
}

// ---------------------------------------------------------------------------
// Movie archive resolution
// ---------------------------------------------------------------------------

std::string lookupCc3VideoIniFilename(const std::string &videoName)
{
	if (videoName.empty() || !TheFileSystem)
		return videoName;
	const Sage::Game curGame = TheSageAssetManager ? TheSageAssetManager->game() : Sage::currentGame();
	static bool s_loaded = false;
	static Sage::Game s_loadedGame = Sage::Game::RedAlert3;
	static std::map<std::string, std::string> s_videoMap;
	if (!s_loaded || s_loadedGame != curGame)
	{
		s_loaded = true;
		s_loadedGame = curGame;
		s_videoMap.clear();
		File *f = TheSageAssetManager ? TheSageAssetManager->openGameFile("data\\ini\\video.ini", File::READ | File::BINARY) : nullptr;
		if (!f)
			f = TheFileSystem->openFile("data\\ini\\video.ini", File::READ | File::BINARY);
		if (f)
		{
			const Int sz = f->size();
			std::vector<uint8_t> bytes(sz > 0 ? static_cast<size_t>(sz) : 1);
			const bool rdOk = (sz > 0 && f->read(bytes.data(), sz) == sz);
			f->close();
			if (rdOk)
			{
				EngineExtension::decompressBufferIfNeeded(bytes);
				std::string curVideo;
				size_t pos = 0;
				while (pos < bytes.size())
				{
					size_t eol = pos;
					while (eol < bytes.size() && bytes[eol] != '\n' && bytes[eol] != '\r')
						++eol;
					std::string line(reinterpret_cast<const char *>(bytes.data() + pos), eol - pos);
					pos = eol;
					while (pos < bytes.size() && (bytes[pos] == '\n' || bytes[pos] == '\r'))
						++pos;
					const size_t c1 = line.find("//");
					if (c1 != std::string::npos)
						line.resize(c1);
					const size_t c2 = line.find(';');
					if (c2 != std::string::npos)
						line.resize(c2);
					line = trimAscii(line.c_str());
					if (line.empty())
						continue;
					if (_strnicmp(line.c_str(), "Video", 5) == 0 && (line[5] == ' ' || line[5] == '\t'))
					{
						curVideo = Sage::lowerCase(trimAscii(line.c_str() + 5));
					}
					else if (_stricmp(line.c_str(), "End") == 0)
					{
						curVideo.clear();
					}
					else if (!curVideo.empty() && _strnicmp(line.c_str(), "Filename", 8) == 0)
					{
						const size_t eq = line.find('=');
						if (eq != std::string::npos)
						{
							const std::string fn = trimAscii(line.c_str() + eq + 1);
							if (!fn.empty())
								s_videoMap[curVideo] = fn;
						}
					}
				}
			}
		}
	}
	const auto it = s_videoMap.find(Sage::lowerCase(videoName));
	return (it != s_videoMap.end()) ? it->second : videoName;
}

std::vector<std::string> resolveVideoFiles(const std::string &fileName)
{
	std::vector<std::string> files;
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (TheSageAssetManager && layout && !fileName.empty())
	{
		if (const Sage::Asset *velAsset = TheSageAssetManager->find("VideoEventList", fileName.c_str()))
		{
			TheSageAssetManager->database().ensureData(velAsset);
			const Sage::XmlView vel = Sage::XmlView::of(velAsset, *layout);
			if (vel.valid())
			{
				for (const Sage::XmlView &ev : vel.list("EventList"))
				{
					if (strcmp(ev.typeName(), "MovieEvent") != 0)
						continue;
					if (const Sage::Asset *vidAsset = ev.ref("MovieAsset"))
					{
						const Sage::XmlView vid = Sage::XmlView::of(vidAsset, *layout);
						const std::string fn = vid.valid() ? vid.string("Filename") : std::string();
						if (!fn.empty())
							files.push_back(fn);
						else if (*vidAsset->instanceName())
							files.push_back(vidAsset->instanceName());
					}
					else if (RA3Profile::tiberiumCampaignUiActive())
					{
						// CC3/KW VideoEventList MovieEvent stores the Video.ini entry name in MovieName (XV_STRING at +12)
						const std::string mn = ev.string("MovieName");
						if (!mn.empty())
							files.push_back(lookupCc3VideoIniFilename(mn));
					}
				}
			}
		}
		if (files.empty())
		{
			if (const Sage::Asset *vidAsset = TheSageAssetManager->find("Video", fileName.c_str()))
			{
				const Sage::XmlView vid = Sage::XmlView::of(vidAsset, *layout);
				const std::string fn = vid.valid() ? vid.string("Filename") : std::string();
				if (!fn.empty())
					files.push_back(fn);
			}
		}
	}
	if (files.empty() && !fileName.empty())
	{
		if (RA3Profile::tiberiumCampaignUiActive())
			files.push_back(lookupCc3VideoIniFilename(fileName));
		else
			files.push_back(fileName);
	}
	return files;
}

// ---------------------------------------------------------------------------
// Credits state & parser
// ---------------------------------------------------------------------------

struct CreditStyleInfo
{
	AsciiString font = "Lucida Sans";
	float size = 15.0f;
	uint32_t color = 0xFFF4B162u;
	bool bold = false;
};

struct CreditLine
{
	UnicodeString text;
	UnicodeString rightText;
	AsciiString font;
	float size = 15.0f;
	uint32_t color = 0xFFF4B162u;
	float y = 0.0f;
	float h = 20.0f;
	bool twoColumn = false;
	bool blank = false;
};

struct CreditsRuntime
{
	bool active = false;
	bool built = false;
	float offset = 0.0f;
	float totalHeight = 0.0f;
	float speed = 60.0f;
	bool scrollDown = false;
	unsigned lastTickMs = 0;
	std::vector<CreditLine> lines;
};

CreditsRuntime g_credits;

AsciiString mapCreditFontName(const std::string &raw)
{
	if (_stricmp(raw.c_str(), "Red Alert Extended") == 0 || _stricmp(raw.c_str(), "Red Alert") == 0)
		return AsciiString("Red Alert");
	if (_stricmp(raw.c_str(), "Lucida Sans Unicode") == 0 || _stricmp(raw.c_str(), "Lucida Sans") == 0)
		return AsciiString("Lucida Sans");
	return raw.empty() ? AsciiString("Lucida Sans") : AsciiString(raw.c_str());
}

std::string readAssetStringAt(const Sage::Asset &a, uint32_t at)
{
	if (!a.data || static_cast<uint64_t>(at) + 8 > a.size)
		return std::string();
	const uint32_t len = a.u32(at);
	const uint32_t ptr = a.u32(at + 4);
	if (!ptr || static_cast<uint64_t>(ptr) + len > a.size)
		return std::string();
	return std::string(reinterpret_cast<const char *>(a.data + ptr), len);
}

bool looksLikeCsfKey(const std::string &s)
{
	const size_t colon = s.find(':');
	if (colon == std::string::npos || colon == 0 || colon + 1 >= s.size())
		return false;
	for (size_t i = 0; i < colon; ++i)
	{
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (!isalnum(c) && c != '_')
			return false;
	}
	for (size_t i = colon + 1; i < s.size(); ++i)
	{
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (c == ' ' || c == '\t')
			return false;
	}
	return true;
}

bool isWideCjk(WideChar c)
{
	return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF);
}

/// Pre-wrap a wide string into lines fitting within maxUnits (in stage pixels) at fontSize
void appendWrappedCreditLine(const UnicodeString &u, const CreditStyleInfo &st, float &cursorY, std::vector<CreditLine> &out)
{
	const int len = u.getLength();
	const WideChar *w = u.str();
	const float lineH = std::max(14.0f, st.size * 1.38f);

	// Trim check for blank spacer line
	bool allSpace = true;
	int tabPos = -1;
	for (int i = 0; i < len; ++i)
	{
		if (w[i] == L'\t' && tabPos < 0)
			tabPos = i;
		if (w[i] != L' ' && w[i] != L'\t' && w[i] != L'\r')
			allSpace = false;
	}
	if (allSpace)
	{
		CreditLine cl;
		cl.font = st.font;
		cl.size = st.size;
		cl.color = st.color;
		cl.y = cursorY;
		cl.h = st.size * 0.95f;
		cl.blank = true;
		cursorY += cl.h;
		out.push_back(std::move(cl));
		return;
	}

	// Two-column row separated by tab
	if (tabPos > 0 && tabPos + 1 < len)
	{
		std::wstring leftW(w, static_cast<size_t>(tabPos));
		int rStart = tabPos + 1;
		while (rStart < len && w[rStart] == L'\t')
			++rStart;
		std::wstring rightW(w + rStart, static_cast<size_t>(len - rStart));
		if (!leftW.empty() && !rightW.empty())
		{
			CreditLine cl;
			cl.text = leftW.c_str();
			cl.rightText = rightW.c_str();
			cl.font = st.font;
			cl.size = st.size;
			cl.color = st.color;
			cl.y = cursorY;
			cl.h = lineH;
			cl.twoColumn = true;
			cursorY += cl.h;
			out.push_back(std::move(cl));
			return;
		}
	}

	const float maxUnits = CREDITS_STAGE_W - 24.0f;
	std::wstring cur;
	float curW = 0.0f;
	for (int i = 0; i < len;)
	{
		const WideChar c = w[i];
		if (c == L'\r')
		{
			++i;
			continue;
		}
		if (c == L' ' || c == L'\t')
		{
			const float cw = st.size * 0.34f;
			if (!cur.empty() && curW + cw <= maxUnits)
			{
				cur.push_back(L' ');
				curW += cw;
			}
			++i;
			continue;
		}
		if (isWideCjk(c))
		{
			const float cw = st.size * 1.02f;
			if (!cur.empty() && curW + cw > maxUnits)
			{
				CreditLine cl;
				cl.text = cur.c_str();
				cl.font = st.font;
				cl.size = st.size;
				cl.color = st.color;
				cl.y = cursorY;
				cl.h = lineH;
				cursorY += cl.h;
				out.push_back(std::move(cl));
				cur.clear();
				curW = 0.0f;
			}
			cur.push_back(c);
			curW += cw;
			++i;
			continue;
		}
		// Non-CJK word
		int j = i + 1;
		while (j < len && w[j] != L' ' && w[j] != L'\t' && w[j] != L'\r' && !isWideCjk(w[j]))
			++j;
		const float charFactor = (_stricmp(st.font.str(), "Red Alert") == 0) ? 0.72f : 0.58f;
		const float wordW = static_cast<float>(j - i) * st.size * charFactor;
		if (!cur.empty() && curW + wordW > maxUnits)
		{
			while (!cur.empty() && cur.back() == L' ')
				cur.pop_back();
			CreditLine cl;
			cl.text = cur.c_str();
			cl.font = st.font;
			cl.size = st.size;
			cl.color = st.color;
			cl.y = cursorY;
			cl.h = lineH;
			cursorY += cl.h;
			out.push_back(std::move(cl));
			cur.clear();
			curW = 0.0f;
		}
		cur.append(w + i, static_cast<size_t>(j - i));
		curW += wordW;
		i = j;
	}
	while (!cur.empty() && cur.back() == L' ')
		cur.pop_back();
	if (!cur.empty())
	{
		CreditLine cl;
		cl.text = cur.c_str();
		cl.font = st.font;
		cl.size = st.size;
		cl.color = st.color;
		cl.y = cursorY;
		cl.h = lineH;
		cursorY += cl.h;
		out.push_back(std::move(cl));
	}
}

void buildCreditsData()
{
	g_credits.lines.clear();
	g_credits.totalHeight = 0.0f;
	g_credits.speed = 60.0f;
	g_credits.scrollDown = false;

	std::map<std::string, CreditStyleInfo> styles;
	CreditStyleInfo titleSt;
	titleSt.font = "Red Alert";
	titleSt.size = 28.0f;
	titleSt.bold = true;
	styles["TitleFont"] = titleSt;

	CreditStyleInfo minorSt;
	minorSt.font = "Red Alert";
	minorSt.size = 24.0f;
	minorSt.bold = true;
	styles["MinorTitleFont"] = minorSt;

	CreditStyleInfo normalSt;
	normalSt.font = "Lucida Sans";
	normalSt.size = 15.0f;
	styles["NormalFont"] = normalSt;
	styles["ColumnFont"] = normalSt;

	const Sage::XmlLayout *layout = Sage::structLayout();
	const Sage::Asset *asset = nullptr;
	if (TheSageAssetManager)
	{
		asset = TheSageAssetManager->find("Credits", "RA3Credits");
		if (!asset)
		{
			const std::vector<const Sage::Asset *> all = TheSageAssetManager->database().all(Sage::hash("Credits"));
			if (!all.empty())
				asset = all.front();
		}
	}

	float cursorY = 0.0f;
	const Sage::XmlView view = (asset && layout) ? Sage::XmlView::of(asset, *layout) : Sage::XmlView();
	if (view.valid())
	{
		const Sage::XmlView scroll = view.child("Scroll");
		if (scroll.valid())
		{
			const int rate = std::max(1, scroll.integer("Rate", 2));
			const int every = std::max(1, scroll.integer("RateEveryFrame", 1));
			g_credits.speed = 30.0f * static_cast<float>(rate) / static_cast<float>(every);
			g_credits.scrollDown = scroll.boolean("ScrollDown", false);
		}
		for (const Sage::XmlView &st : view.list("Style"))
		{
			const std::string name = st.enumName("Name");
			if (name.empty())
				continue;
			CreditStyleInfo info;
			const Sage::XmlView col = st.child("Color");
			if (col.valid())
			{
				const uint32_t r = static_cast<uint32_t>(col.integer("R", 244)) & 0xFFu;
				const uint32_t g = static_cast<uint32_t>(col.integer("G", 177)) & 0xFFu;
				const uint32_t b = static_cast<uint32_t>(col.integer("B", 98)) & 0xFFu;
				info.color = 0xFF000000u | (r << 16) | (g << 8) | b;
			}
			const Sage::XmlView fnt = st.child("Font");
			if (fnt.valid())
			{
				info.font = mapCreditFontName(fnt.string("Name"));
				info.size = static_cast<float>(std::max(8, fnt.integer("Size", 15)));
				info.bold = fnt.boolean("Bold", false);
			}
			styles[name] = info;
		}
		for (const Sage::XmlView &item : view.list("CreditItem"))
		{
			const std::string stName = item.enumName("Style");
			const auto it = styles.find(stName);
			const CreditStyleInfo &st = (it != styles.end()) ? it->second : styles["NormalFont"];
			for (uint32_t off : item.itemOffsets("Text"))
			{
				const std::string raw = readAssetStringAt(*item.asset(), off);
				UnicodeString resolved;
				if (!raw.empty() && looksLikeCsfKey(raw) && TheGameText)
				{
					Bool exists = FALSE;
					const UnicodeString fetched = TheGameText->fetch(raw.c_str(), &exists);
					if (exists)
						resolved = fetched;
					else
						resolved.translate(AsciiString(raw.c_str()));
				}
				else
				{
					resolved.translate(AsciiString(raw.c_str()));
				}

				const WideChar *w = resolved.str();
				const int n = resolved.getLength();
				if (n == 0)
				{
					appendWrappedCreditLine(UnicodeString(), st, cursorY, g_credits.lines);
					continue;
				}
				int lineStart = 0;
				for (int k = 0; k <= n; ++k)
				{
					if (k == n || w[k] == L'\n')
					{
						std::wstring part(w + lineStart, static_cast<size_t>(k - lineStart));
						appendWrappedCreditLine(UnicodeString(part.c_str()), st, cursorY, g_credits.lines);
						lineStart = k + 1;
					}
				}
			}
		}
	}

	if (g_credits.lines.empty() && Sage::tiberiumGame() && TheSageAssetManager)
	{
		File *cf = TheSageAssetManager->openGameFile("data\\ini\\credits.ini", File::READ | File::BINARY);
		if (cf)
		{
			const Int sz = cf->size();
			std::vector<uint8_t> raw(sz > 0 ? static_cast<size_t>(sz) : 1);
			const bool ok = sz > 0 && cf->read(raw.data(), sz) == sz;
			cf->close();
			if (ok && Sage::isRefPack(raw.data(), raw.size()))
			{
				std::vector<uint8_t> expanded;
				std::string err;
				if (Sage::refPackDecompress(raw.data(), raw.size(), expanded, err))
					raw.swap(expanded);
			}
			if (ok)
			{
				styles["TitleFont"].font = "RussellSquare";
				styles["TitleFont"].size = 24.0f;
				styles["TitleFont"].color = 0xFFFFCC00u;
				styles["MinorTitleFont"].font = "RussellSquare";
				styles["MinorTitleFont"].size = 18.0f;
				styles["MinorTitleFont"].color = 0xFFFFCC00u;
				styles["NormalFont"].font = "RussellSquare";
				styles["NormalFont"].size = 14.0f;
				styles["NormalFont"].color = 0xFFFFFFFFu;
				styles["ColumnFont"] = styles["NormalFont"];

				auto parseRgb = [](const std::string &val, uint32_t &outArgb)
				{
					int r = 255, g = 255, b = 255;
					if (sscanf(val.c_str(), "R:%d G:%d B:%d", &r, &g, &b) == 3)
						outArgb = 0xFF000000u | ((static_cast<uint32_t>(r) & 255u) << 16) |
						          ((static_cast<uint32_t>(g) & 255u) << 8) | (static_cast<uint32_t>(b) & 255u);
				};
				auto resolveCreditText = [](const std::string &val) -> UnicodeString
				{
					std::string clean = val;
					if (clean.size() >= 2 && clean.front() == '"' && clean.back() == '"')
						clean = clean.substr(1, clean.size() - 2);
					if (clean == "<BLANK>" || clean.empty())
						return UnicodeString();
					if (looksLikeCsfKey(clean) && TheGameText)
					{
						Bool exists = FALSE;
						const UnicodeString fetched = TheGameText->fetch(clean.c_str(), &exists);
						if (exists)
							return fetched;
					}
					UnicodeString u;
					u.translate(AsciiString(clean.c_str()));
					return u;
				};

				std::string text(reinterpret_cast<const char *>(raw.data()), raw.size());
				if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
				    static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
					text.erase(0, 3);
				int rate = 1, every = 1;
				std::string curStyle = "NormalFont";
				bool hasPendingCol = false;
				UnicodeString pendingCol;
				size_t pos = 0;
				while (pos < text.size())
				{
					size_t eol = text.find('\n', pos);
					if (eol == std::string::npos)
						eol = text.size();
					std::string line = text.substr(pos, eol - pos);
					pos = eol + 1;
					const size_t semi = line.find(';');
					if (semi != std::string::npos)
						line.resize(semi);
					line = trimAscii(line.c_str());
					if (line.empty() || _stricmp(line.c_str(), "Credits") == 0 || _stricmp(line.c_str(), "End") == 0)
						continue;
					if (_stricmp(line.c_str(), "Blank") == 0)
					{
						if (hasPendingCol)
						{
							appendWrappedCreditLine(pendingCol, styles["ColumnFont"], cursorY, g_credits.lines);
							hasPendingCol = false;
						}
						appendWrappedCreditLine(UnicodeString(), styles[curStyle], cursorY, g_credits.lines);
						continue;
					}
					const size_t eq = line.find('=');
					if (eq == std::string::npos)
						continue;
					const std::string key = trimAscii(line.substr(0, eq).c_str());
					const std::string val = trimAscii(line.substr(eq + 1).c_str());
					if (_stricmp(key.c_str(), "ScrollRate") == 0)
						rate = std::max(1, atoi(val.c_str()));
					else if (_stricmp(key.c_str(), "ScrollRateEveryFrames") == 0)
						every = std::max(1, atoi(val.c_str()));
					else if (_stricmp(key.c_str(), "ScrollDown") == 0)
						g_credits.scrollDown = (_stricmp(val.c_str(), "Yes") == 0 || _stricmp(val.c_str(), "True") == 0);
					else if (_stricmp(key.c_str(), "TitleColor") == 0)
						parseRgb(val, styles["TitleFont"].color);
					else if (_stricmp(key.c_str(), "MinorTitleColor") == 0)
						parseRgb(val, styles["MinorTitleFont"].color);
					else if (_stricmp(key.c_str(), "NormalColor") == 0)
					{
						parseRgb(val, styles["NormalFont"].color);
						styles["ColumnFont"].color = styles["NormalFont"].color;
					}
					else if (_stricmp(key.c_str(), "Style") == 0)
					{
						if (hasPendingCol)
						{
							appendWrappedCreditLine(pendingCol, styles["ColumnFont"], cursorY, g_credits.lines);
							hasPendingCol = false;
						}
						if (_stricmp(val.c_str(), "TITLE") == 0)
							curStyle = "TitleFont";
						else if (_stricmp(val.c_str(), "MINORTITLE") == 0)
							curStyle = "MinorTitleFont";
						else if (_stricmp(val.c_str(), "COLUMN") == 0)
							curStyle = "ColumnFont";
						else
							curStyle = "NormalFont";
					}
					else if (_stricmp(key.c_str(), "Text") == 0)
					{
						const UnicodeString u = resolveCreditText(val);
						if (curStyle == "ColumnFont")
						{
							if (!hasPendingCol)
							{
								pendingCol = u;
								hasPendingCol = true;
							}
							else
							{
								UnicodeString row = pendingCol;
								row.concat(L'\t');
								row.concat(u);
								appendWrappedCreditLine(row, styles["ColumnFont"], cursorY, g_credits.lines);
								hasPendingCol = false;
							}
						}
						else
						{
							appendWrappedCreditLine(u, styles[curStyle], cursorY, g_credits.lines);
						}
					}
				}
				if (hasPendingCol)
					appendWrappedCreditLine(pendingCol, styles["ColumnFont"], cursorY, g_credits.lines);
				g_credits.speed = 30.0f * static_cast<float>(rate) / static_cast<float>(every);
			}
		}
	}

	if (g_credits.lines.empty())
	{
		UnicodeString fallbackTitle;
		fallbackTitle.translate(AsciiString(translateKeyUtf8("CREDITS:CREDITSTITLE").c_str()));
		appendWrappedCreditLine(fallbackTitle, styles["TitleFont"], cursorY, g_credits.lines);
	}

	g_credits.totalHeight = std::max(1.0f, cursorY);
	g_credits.built = true;
}

uint32_t multiplyArgb(uint32_t a, uint32_t b)
{
	uint32_t out = 0;
	for (int s = 0; s < 32; s += 8)
		out |= (((a >> s) & 0xFFu) * ((b >> s) & 0xFFu) / 255u) << s;
	return out;
}

void wrapCreditsOffset()
{
	const float cycle = CREDITS_STAGE_H + g_credits.totalHeight;
	if (cycle <= 1.0f)
		return;
	while (g_credits.offset >= cycle)
		g_credits.offset -= cycle;
	while (g_credits.offset < 0.0f)
		g_credits.offset += cycle;
}

} // namespace

namespace RA3Profile
{

std::string profileTag(const std::string &name)
{
	const std::string trimmed = trimAscii(name.c_str());
	if (trimmed.empty() || sameProfileName(trimmed, DEFAULT_PROFILE))
		return "player";
	UnicodeString u;
	u.translate(AsciiString(trimmed.c_str()));
	uint32_t h = 2166136261u;
	for (int i = 0; i < u.getLength(); ++i)
	{
		const uint32_t ch = static_cast<uint32_t>(towlower(u.str()[i]));
		h ^= (ch & 0xFFu);
		h *= 16777619u;
		h ^= ((ch >> 8) & 0xFFu);
		h *= 16777619u;
	}
	char buf[24];
	snprintf(buf, sizeof(buf), "p_%08x", h);
	return buf;
}

std::vector<std::string> profiles(bool testFile)
{
	std::vector<std::string> list;
	std::string current;
	AsciiString prefName;
	UserPreferences prefs;
	if (profilePrefFile(testFile, prefName))
		prefs.load(prefName);
	readProfilesFromPrefs(prefs, list, current);
	return list;
}

std::string currentProfile(bool testFile)
{
	std::vector<std::string> list;
	std::string current;
	AsciiString prefName;
	UserPreferences prefs;
	if (profilePrefFile(testFile, prefName))
		prefs.load(prefName);
	readProfilesFromPrefs(prefs, list, current);
	return current;
}

bool addProfile(const char *name, AsciiString &whyKey, bool testFile)
{
	const std::string trimmed = trimAscii(name);
	if (!validProfileName(trimmed))
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}
	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	for (const std::string &existing : list)
	{
		if (sameProfileName(existing, trimmed))
		{
			whyKey = "GUI:PMPROFILEEXISTS";
			return false;
		}
	}
	list.push_back(trimmed);
	current = trimmed;
	writeProfilesToPrefs(prefs, list, current);
	return prefs.write() != FALSE;
}

bool setCurrentProfile(const char *name, AsciiString &whyKey, bool testFile)
{
	const std::string trimmed = trimAscii(name);
	if (trimmed.empty())
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}
	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	for (const std::string &existing : list)
	{
		if (sameProfileName(existing, trimmed))
		{
			current = existing;
			writeProfilesToPrefs(prefs, list, current);
			return prefs.write() != FALSE;
		}
	}
	whyKey = "APT:INVALIDPROFILENAME";
	return false;
}

bool deleteProfile(const char *name, AsciiString &whyKey, bool testFile)
{
	const std::string trimmed = trimAscii(name);
	if (trimmed.empty())
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}
	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.size() <= 1 || sameProfileName(current, trimmed))
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}

	auto found = list.end();
	for (auto it = list.begin(); it != list.end(); ++it)
	{
		if (sameProfileName(*it, trimmed))
		{
			found = it;
			break;
		}
	}
	if (found == list.end())
	{
		whyKey = "APT:INVALIDPROFILENAME";
		return false;
	}

	const std::string tagPrefix = profileTag(*found) + "_";
	list.erase(found);
	for (auto it = prefs.begin(); it != prefs.end();)
	{
		if (strncmp(it->first.str(), tagPrefix.c_str(), tagPrefix.size()) == 0)
			it = prefs.erase(it);
		else
			++it;
	}
	writeProfilesToPrefs(prefs, list, current);
	const bool ok = prefs.write() != FALSE;

	// Clean up profile-scoped tutorial completion keys if any
	AsciiString tutPrefName;
	UserPreferences tutPrefs;
	if (tutorialPrefFile(testFile, tutPrefName) && tutPrefs.load(tutPrefName))
	{
		bool changed = false;
		for (auto it = tutPrefs.begin(); it != tutPrefs.end();)
		{
			if (strncmp(it->first.str(), tagPrefix.c_str(), tagPrefix.size()) == 0)
			{
				it = tutPrefs.erase(it);
				changed = true;
			}
			else
				++it;
		}
		if (changed)
			tutPrefs.write();
	}
	return ok;
}

std::vector<StatRow> careerStats(const char *viewMode, bool testFile)
{
	const std::string mode = Sage::lowerCase(viewMode ? viewMode : "overall");
	std::vector<std::string> buckets;
	bool isSummaryView = false;
	bool includeCampaign = false;
	if (mode == "overall" || mode.empty())
	{
		buckets = {"skirmish", "campaign", "unranked", "ranked1v1", "ranked2v2", "clan1v1", "clan2v2"};
		isSummaryView = true;
		includeCampaign = true;
	}
	else if (mode == "summary")
	{
		buckets = {"unranked", "ranked1v1", "ranked2v2", "clan1v1", "clan2v2"};
		isSummaryView = true;
	}
	else
	{
		buckets = {normalizeBucket(mode)};
		isSummaryView = false;
	}

	AsciiString prefName;
	UserPreferences prefs;
	if (profilePrefFile(testFile, prefName))
		prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const std::vector<CareerStatDef> defs = loadCareerStatDefs();
	std::vector<StatRow> rows;
	for (const CareerStatDef &d : defs)
	{
		if (isSummaryView && d.noSummary)
			continue;
		if (!includeCampaign && d.campaignOnly)
			continue;
		StatRow r;
		r.labelKey = d.statLabel;
		r.label = translateKeyUtf8(d.statLabel);
		r.type = d.statType;
		r.summary = formatStatCell(d, prefs, tag, buckets, "All");
		for (const std::string &sideName : activeCareerSides())
			r.sides[sideName] = formatStatCell(d, prefs, tag, buckets, sideName);
		if (Sage::tiberiumGame())
		{
			r.allies = r.sides["GDI"];
			r.soviet = r.sides["NOD"];
			r.japan = r.sides["Alien"];
		}
		else
		{
			r.soviet = r.sides["Soviet"];
			r.allies = r.sides["Allies"];
			r.japan = r.sides["Japan"];
		}
		rows.push_back(std::move(r));
	}
	return rows;
}

bool recordMatch(const MatchRecord &rec, bool testFile)
{
	const std::string side = normalizeSide(rec.side);
	if (side.empty() || side == "Yuriko")
		return false;
	const std::string bucket = normalizeBucket(rec.bucket);

	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;
	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	updateStreaks(prefs, tag, bucket, side, rec.won);
	updateStreaks(prefs, tag, bucket, "All", rec.won);

	addToPrefInt(prefs, statIniKey(tag, bucket, side, "TotalMatchesPlayed"), 1);
	addToPrefInt(prefs, statIniKey(tag, bucket, side, rec.won ? "CareerWins" : "CareerLosses"), 1);
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "TotalTimePlayed"), std::max(0, rec.seconds));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresBuilt"), std::max(0, rec.structuresBuilt));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresLost"), std::max(0, rec.structuresLost));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresDestroyed"), std::max(0, rec.structuresDestroyed));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresCaptured"), std::max(0, rec.structuresCaptured));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresCapturedByEnemy"), std::max(0, rec.structuresCapturedByEnemy));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "SuperWeaponsBuilt"), std::max(0, rec.superWeaponsBuilt));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "BridgesDestroyed"), std::max(0, rec.bridgesDestroyed));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresSold"), std::max(0, rec.structuresSold));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "UnitsBuilt"), std::max(0, rec.unitsBuilt));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "UnitsLost"), std::max(0, rec.unitsLost));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "UnitsKilled"), std::max(0, rec.unitsKilled));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "SecondsInLowPower"), std::max(0, rec.secondsInLowPower));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "ResourcesGathered"), std::max(0, rec.resourcesGathered));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "ResourcesSpent"), std::max(0, rec.resourcesSpent));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "FormationPreviewUsed"), std::max(0, rec.formationPreviewUsed));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "ValueOfUnitsLost"), std::max(0, rec.valueOfUnitsLost));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "ValueOfUnitsKilled"), std::max(0, rec.valueOfUnitsKilled));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "FriendlyFireIncidents"), std::max(0, rec.friendlyFireIncidents));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "ActivatedUnitAbilities"), std::max(0, rec.activatedUnitAbilities));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "ActivatedCommanderPowers"), std::max(0, rec.activatedCommanderPowers));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "StructuresInfiltrated"), std::max(0, rec.structuresInfiltrated));
	if (rec.campaignMission || bucket == "campaign")
		addToPrefInt(prefs, statIniKey(tag, bucket, side, "TotalCampaignMissionsPlayed"), 1);
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "TimesDisconnected"), std::max(0, rec.disconnected));
	addToPrefInt(prefs, statIniKey(tag, bucket, side, "TimesDesynced"), std::max(0, rec.desynced));

	return prefs.write() != FALSE;
}

std::vector<ArchiveMovie> movieArchive(const char *faction)
{
	const std::string wantSide = (faction && *faction) ? normalizeSide(faction) : std::string();
	std::vector<ArchiveMovie> out;

	const Sage::XmlView comp = findUIComponent("UIComponentMovieArchive");
	if (comp.valid())
	{
		for (const Sage::XmlView &fList : comp.list("FactionMovieArchive"))
		{
			const std::string side = normalizeSide(fList.enumName("Faction"));
			if (side.empty())
				continue;
			if (!wantSide.empty() && side != wantSide)
				continue;
			int idx = 0;
			for (const Sage::XmlView &mv : fList.list("Movie"))
			{
				ArchiveMovie m;
				m.faction = side;
				m.index = ++idx;
				m.progressLock = mv.integer("ProgressLock", 0);
				m.fileName = mv.string("FileName");
				m.files = resolveVideoFiles(m.fileName);
				if (const Sage::Asset *img = mv.ref("MovieImage"))
					m.image = img->instanceName();
				else
					m.image = m.fileName;
				m.titleKey = mv.string("OnScreenName");
				m.descriptionKey = mv.string("Description");
				m.title = translateKeyUtf8(m.titleKey);
				m.description = translateKeyUtf8(m.descriptionKey);
				m.unlocked = true;
				out.push_back(std::move(m));
			}
		}

		// Uprising schema: CampaignMovie, ScenarioMovie, GeneralMovie
		if (out.empty())
		{
			std::map<std::string, int> sideCounts;
			auto addUprisingMovie = [&](const Sage::XmlView &mv, const std::string &defaultSide)
			{
				std::string side = normalizeSide(mv.enumName("Faction"));
				if (side.empty())
					side = normalizeSide(mv.string("Icon"));
				if (side.empty())
					side = defaultSide;
				if (!wantSide.empty() && side != wantSide)
					return;
				ArchiveMovie m;
				m.faction = side;
				m.index = ++sideCounts[side];
				m.progressLock = mv.integer("ProgressLock", 0);
				m.fileName = mv.string("Movie");
				if (m.fileName.empty())
					return;
				m.files = resolveVideoFiles(m.fileName);
				if (const Sage::Asset *img = mv.ref("PreviewImage"))
					m.image = img->instanceName();
				else
					m.image = m.fileName;
				m.titleKey = mv.string("DisplayName");
				m.descriptionKey = mv.string("Description");
				m.title = translateKeyUtf8(m.titleKey);
				m.description = translateKeyUtf8(m.descriptionKey);
				m.unlocked = true;
				out.push_back(std::move(m));
			};
			for (const Sage::XmlView &mv : comp.list("GeneralMovie"))
				addUprisingMovie(mv, "Soviet");
			for (const Sage::XmlView &mv : comp.list("CampaignMovie"))
				addUprisingMovie(mv, "Soviet");
			for (const Sage::XmlView &mv : comp.list("ScenarioMovie"))
				addUprisingMovie(mv, "Allies");
		}
	}
	return out;
}

// ---------------------------------------------------------------------------
// Campaign UI data & per-profile campaign state
// ---------------------------------------------------------------------------

namespace
{

std::string normalizeDifficulty(const char *raw)
{
	if (!raw || !*raw)
		return "medium";
	const std::string low = Sage::lowerCase(trimAscii(raw));
	if (low == "easy" || low == "0")
		return "easy";
	if (low == "hard" || low == "2")
		return "hard";
	return "medium";
}

bool isPureRauActive()
{
	return !Sage::isDualRauMode() &&
	       ((TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::Uprising) ||
	        Sage::currentGame() == Sage::Game::Uprising);
}

bool isPureCc3Active()
{
	return (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::TiberiumWars) ||
	       Sage::currentGame() == Sage::Game::TiberiumWars;
}

bool cc3CampaignUiOld()
{
	const char *v = getenv("GGC_CC3_CAMPAIGN_UI_OLD");
	return v != nullptr && v[0] == '1';
}

bool isPureKwActive()
{
	return (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath) ||
	       Sage::currentGame() == Sage::Game::KanesWrath;
}

bool kwCampaignUiOld()
{
	const char *v = getenv("GGC_CC3_KW_CAMPAIGN_UI_OLD");
	return v != nullptr && v[0] == '1';
}

int difficultyToMedalIndex(const std::string &diff)
{
	if (diff == "easy")
		return 1;
	if (diff == "hard")
		return 3;
	return 2;
}

const char *campIniPrefix()
{
	return isPureRauActive() ? "_raucamp_" : "_camp_";
}

AsciiString campIniKey(const std::string &tag, const char *suffix)
{
	AsciiString k;
	k.format("%s%s%s", tag.c_str(), campIniPrefix(), suffix);
	return k;
}

int maxMissionsForSide(const std::string &side)
{
	for (const CampaignFaction &cf : campaigns())
	{
		if (cf.faction == side && !cf.missions.empty())
			return static_cast<int>(cf.missions.size());
	}
	if (Sage::tiberiumGame())
	{
		const bool isKw = (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath) ||
		                  Sage::currentGame() == Sage::Game::KanesWrath;
		if (isKw)
			return 13;
		if (side == "Alien")
			return 4;
		if (side == "Tutorial")
			return 1;
		return 17;
	}
	return isPureRauActive() ? (side == "Soviet" ? 4 : 3) : 9;
}

int clampMissionForSide(const std::string &side, int m)
{
	const int hi = std::max(1, maxMissionsForSide(side));
	return m < 1 ? 1 : (m > hi ? hi : m);
}

std::string resolveCommanderPortrait(const Sage::XmlView &cmd, const std::string &descKey)
{
	if (const Sage::Asset *pAsset = cmd.ref("Portrait"))
	{
		if (pAsset->instanceName() && *pAsset->instanceName())
			return pAsset->instanceName();
	}
	const uint32_t pid = cmd.id("Portrait");
	if (pid != 0 && TheSageAssetManager)
	{
		if (const Sage::Asset *pti = TheSageAssetManager->find(Sage::hash("PackedTextureImage"), pid))
			if (pti->instanceName() && *pti->instanceName())
				return pti->instanceName();
		if (const Sage::Asset *oti = TheSageAssetManager->find(Sage::hash("OnDemandTextureImage"), pid))
			if (oti->instanceName() && *oti->instanceName())
				return oti->instanceName();
		static const char *const kCommanders[] = {
			"Giles", "Warren", "Lissette", "Oleg", "Moskvin", "Zhana", "Shinzo", "Kenji", "Naomi"
		};
		for (const char *name : kCommanders)
		{
			if (Sage::hash(name) == pid)
				return name;
		}
	}

	const std::string lowDesc = Sage::lowerCase(descKey);
	if (lowDesc.find("alliedsquadronleader") != std::string::npos)
		return "Giles";
	if (lowDesc.find("alliedfirstassault") != std::string::npos)
		return "Warren";
	if (lowDesc.find("alliedspecialforces") != std::string::npos)
		return "Lissette";
	if (lowDesc.find("sovietheavyarmor") != std::string::npos)
		return "Oleg";
	if (lowDesc.find("sovietshockspecialist") != std::string::npos)
		return "Moskvin";
	if (lowDesc.find("sovietairmarshall") != std::string::npos)
		return "Zhana";
	if (lowDesc.find("japanambushdivision") != std::string::npos)
		return "Shinzo";
	if (lowDesc.find("japanmechawarfare") != std::string::npos)
		return "Kenji";
	if (lowDesc.find("japanfleetcommand") != std::string::npos)
		return "Naomi";
	return std::string();
}

std::string buildMapPreviewSpec(const std::string &mapName)
{
	if (mapName.empty())
		return std::string();
	std::string base = mapName;
	for (char &c : base)
	{
		if (c == '/')
			c = '\\';
	}
	if (base.size() > 4 && _stricmp(base.c_str() + base.size() - 4, ".map") == 0)
		base.erase(base.size() - 4);
	else if (base.size() > 4 && _stricmp(base.c_str() + base.size() - 4, ".tga") == 0)
		base.erase(base.size() - 4);

	const std::string artPath = base + "_art.tga";
	if (TheFileSystem && TheFileSystem->doesFileExist(artPath.c_str()))
		return "file:" + artPath;
	return "file:" + base + ".tga";
}

CampaignMission parseMissionAsset(const Sage::Asset *mAsset, const Sage::XmlLayout &layout, int index)
{
	CampaignMission cm;
	cm.index = index;
	if (!mAsset)
		return cm;
	if (mAsset->instanceName() && *mAsset->instanceName())
		cm.id = mAsset->instanceName();

	const Sage::XmlView mv = Sage::XmlView::of(mAsset, layout);
	if (!mv.valid())
		return cm;

	cm.displayNameKey = mv.string("DisplayName");
	cm.displayName = translateKeyUtf8(cm.displayNameKey);
	cm.shortDisplayNameKey = mv.string("ShortDisplayName");
	cm.shortDisplayName = translateKeyUtf8(cm.shortDisplayNameKey);
	if (cm.shortDisplayName.empty())
		cm.shortDisplayName = cm.displayName;

	cm.overviewTalkingHead = mv.string("OverviewTalkingHead");
	cm.talkingHeadFiles = resolveVideoFiles(cm.overviewTalkingHead);
	cm.overviewBackground = Sage::lowerCase(mv.string("OverviewBackground"));
	cm.briefingFLA = Sage::lowerCase(mv.string("BriefingFLA"));

	cm.briefingSummaryKey = mv.string("BriefingSummary");
	if (!cm.briefingSummaryKey.empty())
	{
		bool foundSummary = false;
		const std::string sum = translateKeyUtf8(cm.briefingSummaryKey, &foundSummary);
		if (foundSummary)
			cm.briefingSummary = sum;
	}

	cm.mapName = mv.string("MapName");
	cm.mapPreview = buildMapPreviewSpec(cm.mapName);

	for (uint32_t off : mv.itemOffsets("Objective"))
	{
		const std::string objKey = trimAscii(readAssetStringAt(*mAsset, off).c_str());
		if (objKey.empty())
			continue;
		cm.objectiveKeys.push_back(objKey);
		cm.objectives.push_back(translateKeyUtf8(objKey));
	}

	const Sage::XmlView intro = mv.child("IntroMovie");
	if (intro.valid())
	{
		cm.introMovieName = intro.string("FileName");
		cm.introMovieFiles = resolveVideoFiles(cm.introMovieName);
	}
	else
	{
		cm.introMovieName = mv.string("IntroMovieName");
		if (!cm.introMovieName.empty())
			cm.introMovieFiles = resolveVideoFiles(cm.introMovieName);
	}

	cm.titleKey = mv.string("Title");
	cm.title = cm.titleKey.empty() ? cm.displayName : translateKeyUtf8(cm.titleKey);
	cm.briefingTextKey = mv.string("BriefingText");
	if (!cm.briefingTextKey.empty())
	{
		bool foundBrief = false;
		const std::string bt = translateKeyUtf8(cm.briefingTextKey, &foundBrief);
		cm.briefingText = foundBrief ? bt : std::string();
		if (cm.briefingSummary.empty())
		{
			cm.briefingSummaryKey = cm.briefingTextKey;
			cm.briefingSummary = cm.briefingText;
		}
	}
	cm.briefingMovie = mv.string("BriefingMovie");
	if (!cm.briefingMovie.empty())
		cm.briefingMovieFiles = resolveVideoFiles(cm.briefingMovie);
	cm.briefingMovieFullScreen = mv.boolean("BriefingMovieFullScreen", false);
	cm.victoryMovieName = mv.string("VictoryMovieName");
	if (!cm.victoryMovieName.empty())
		cm.victoryMovieFiles = resolveVideoFiles(cm.victoryMovieName);

	cm.loadScreenImage = mv.string("LoadScreenImage");
	if (cm.loadScreenImage.empty() && TheSageAssetManager)
	{
		if (const Sage::Asset *imgRef = mv.ref("LoadScreenImage"))
		{
			if (imgRef->instanceName() && *imgRef->instanceName())
				cm.loadScreenImage = imgRef->instanceName();
		}
		else if (const uint32_t imgId = mv.id("LoadScreenImage"))
		{
			if (const Sage::Asset *oti = TheSageAssetManager->find(Sage::hash("OnDemandTextureImage"), imgId))
				cm.loadScreenImage = oti->instanceName();
			else if (const Sage::Asset *pti = TheSageAssetManager->find(Sage::hash("PackedTextureImage"), imgId))
				cm.loadScreenImage = pti->instanceName();
		}
	}
	cm.loadScreenTextKey = mv.string("LoadScreenText");
	if (!cm.loadScreenTextKey.empty())
	{
		bool foundLoad = false;
		const std::string lt = translateKeyUtf8(cm.loadScreenTextKey, &foundLoad);
		cm.loadScreenText = foundLoad ? lt : std::string();
	}
	cm.requiredToCompleteTow = mv.boolean("RequiredToCompleteTheaterOfWar", true);
	for (uint32_t pre : mv.ids("Prerequisite"))
		cm.prerequisites.push_back(static_cast<int>(static_cast<int32_t>(pre)));

	for (const Sage::XmlView &cmd : mv.list("AICommander"))
	{
		const bool explicitPortrait = (cmd.id("Portrait") != 0 || cmd.ref("Portrait") != nullptr);
		if (!explicitPortrait && !cm.commanders.empty())
			continue;
		const std::string descKey = cmd.string("Description");
		const std::string portrait = resolveCommanderPortrait(cmd, descKey);
		if (portrait.empty())
			continue;
		bool dup = false;
		for (const CampaignCommander &existing : cm.commanders)
		{
			if (_stricmp(existing.portrait.c_str(), portrait.c_str()) == 0)
			{
				dup = true;
				break;
			}
		}
		if (dup)
			continue;

		CampaignCommander cc;
		cc.portrait = portrait;
		cc.personality = cmd.string("Personality");
		cc.descriptionKey = descKey;
		bool foundDesc = false;
		const std::string desc = translateKeyUtf8(descKey, &foundDesc);
		cc.description = foundDesc ? desc : std::string();
		cc.faction = normalizeSide(cmd.enumName("Faction"));

		cc.nameKey = "PERSONALITY:" + Sage::upperCase(portrait);
		bool foundName = false;
		std::string nm = translateKeyUtf8(cc.nameKey, &foundName);
		if (!foundName && TheSageAssetManager && !cc.personality.empty())
		{
			if (const Sage::Asset *aiAsset = TheSageAssetManager->find("AIPersonalityDefinition", cc.personality.c_str()))
			{
				const Sage::XmlView aiView = Sage::XmlView::of(aiAsset, layout);
				if (aiView.valid())
				{
					const std::string uiKey = aiView.string("PersonalityUIName");
					if (!uiKey.empty())
					{
						cc.nameKey = uiKey;
						nm = translateKeyUtf8(uiKey, &foundName);
					}
				}
			}
		}
		cc.name = foundName ? nm : portrait;
		cm.commanders.push_back(std::move(cc));
	}

	return cm;
}

std::string findMissionTitle(const std::string &side, int missionIdx)
{
	for (const CampaignFaction &cf : campaigns())
	{
		if (cf.faction == side && missionIdx >= 1 && missionIdx <= static_cast<int>(cf.missions.size()))
			return cf.missions[static_cast<size_t>(missionIdx - 1)].displayName;
	}
	char fallback[64];
	snprintf(fallback, sizeof(fallback), "%s %d", side.c_str(), missionIdx);
	return fallback;
}

std::string findMissionShortTitle(const std::string &side, int missionIdx)
{
	for (const CampaignFaction &cf : campaigns())
	{
		if (cf.faction == side && missionIdx >= 1 && missionIdx <= static_cast<int>(cf.missions.size()))
		{
			const CampaignMission &cm = cf.missions[static_cast<size_t>(missionIdx - 1)];
			return !cm.shortDisplayName.empty() ? cm.shortDisplayName : cm.displayName;
		}
	}
	return findMissionTitle(side, missionIdx);
}

std::string findMissionId(const std::string &side, int missionIdx)
{
	for (const CampaignFaction &cf : campaigns())
	{
		if (cf.faction == side && missionIdx >= 1 && missionIdx <= static_cast<int>(cf.missions.size()))
			return cf.missions[static_cast<size_t>(missionIdx - 1)].id;
	}
	return std::string();
}

} // namespace

bool cc3CampaignUiActive()
{
	return (isPureCc3Active() && !cc3CampaignUiOld()) || Sage::kwCampaignMissionsOn();
}

bool kwCampaignUiActive()
{
	return isPureKwActive() && !kwCampaignUiOld();
}

bool tiberiumCampaignUiActive()
{
	return cc3CampaignUiActive() || kwCampaignUiActive();
}

bool isChineseSimplifiedTerritory()
{
	// KW 1.2 LoadVarCampaign (0x004555BE): InChinaTerritory = (_stricmp(language, "chinese_s") == 0)
	if (TheGlobalData && TheGlobalData->m_ra3Language.isNotEmpty())
		return _stricmp(TheGlobalData->m_ra3Language.str(), "chinese_s") == 0;
	if (TheArchiveFileSystem)
	{
		const AsciiString arch = TheArchiveFileSystem->getArchivePathForFile(AsciiString("data\\cnc3.csf"));
		if (arch.isNotEmpty())
		{
			const std::string low = Sage::lowerCase(arch.str());
			if (low.find("chinese_s") != std::string::npos)
				return true;
		}
	}
	return false;
}

namespace
{
std::string inferCc3IntelFaction(const std::string &catId)
{
	const std::string low = Sage::lowerCase(catId);
	if (low.find("alien") != std::string::npos || low.find("scrin") != std::string::npos)
		return "Alien";
	if (low.find("nod") != std::string::npos)
		return "NOD";
	if ((TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath) ||
	    Sage::currentGame() == Sage::Game::KanesWrath)
		return "NOD";
	return "GDI";
}
} // namespace

bool persistCc3IntelUnlock(const char *entryId, bool testFile)
{
	if (!tiberiumCampaignUiActive() || !entryId || !*entryId)
		return false;
	const RA3CampaignData5::IntelDBEntrySpec *found = RA3CampaignData5::findIntelEntry(entryId);
	if (!found)
		return false;
	RA3CampaignData5::unlockIntelEntry(found->entryId.c_str());

	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return true;
	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
		writeProfilesToPrefs(prefs, list, current);
	}
	const std::string tag = profileTag(current);
	const std::string key = tag + "intel_" + Sage::lowerCase(found->entryId);
	prefs.setInt(key.c_str(), 1);
	prefs.write();
	return true;
}

void syncCc3IntelUnlocks(bool testFile)
{
	if (!tiberiumCampaignUiActive())
		return;
	const std::vector<RA3CampaignData5::IntelDBEntrySpec> &entries = RA3CampaignData5::intelEntries();
	if (entries.empty())
		return;

	RA3CampaignData5::clearUnlockedIntel();

	AsciiString prefName;
	UserPreferences prefs;
	if (profilePrefFile(testFile, prefName) && prefs.load(prefName))
	{
		const std::string cur = currentProfile(testFile);
		const std::string prefix = profileTag(cur) + "intel_";
		for (auto it = prefs.begin(); it != prefs.end(); ++it)
		{
			const char *k = it->first.str();
			if (strncmp(k, prefix.c_str(), prefix.size()) == 0 && prefs.getInt(it->first, 0) > 0)
				RA3CampaignData5::unlockIntelEntry(k + prefix.size());
		}
	}

	// Unlock faction intel entries in step with campaign progression stored in CC3Profiles.ini / KWProfiles.ini
	const CampaignProgress st = campaignState(testFile);
	const bool kwUi = kwCampaignUiActive();
	const struct SideProg
	{
		const char *side;
		int unlocked;
	} sides[] = {
		{"GDI", st.gdiUnlocked},
		{"NOD", st.nodUnlocked},
		{"Alien", st.alienUnlocked},
	};

	for (const SideProg &sp : sides)
	{
		if (kwUi && _stricmp(sp.side, "NOD") != 0)
			continue;
		const int totalMissions = std::max(1, maxMissionsForSide(sp.side));
		int doneCount = std::max(0, sp.unlocked - 1);
		if (!st.completedMedals.empty())
		{
			int medalCount = 0;
			for (const CampaignFaction &cf : campaigns())
			{
				if (_stricmp(cf.faction.c_str(), sp.side) != 0)
					continue;
				for (const CampaignMission &cm : cf.missions)
				{
					if (!cm.id.empty() && st.completedMedals.count(cm.id) > 0)
						++medalCount;
				}
			}
			doneCount = std::max(doneCount, medalCount);
		}
		if (doneCount <= 0)
			continue;

		std::vector<const RA3CampaignData5::IntelDBEntrySpec *> sideEntries;
		for (const RA3CampaignData5::IntelDBEntrySpec &e : entries)
		{
			if (kwUi || _stricmp(inferCc3IntelFaction(e.categoryId).c_str(), sp.side) == 0)
				sideEntries.push_back(&e);
		}
		if (sideEntries.empty())
			continue;

		size_t grantCount = sideEntries.size();
		if (doneCount < totalMissions - 1 && sp.unlocked < totalMissions)
		{
			grantCount = static_cast<size_t>((static_cast<long long>(sideEntries.size()) * doneCount + totalMissions - 1) /
			                                 totalMissions);
			if (grantCount > sideEntries.size())
				grantCount = sideEntries.size();
		}
		for (size_t i = 0; i < grantCount; ++i)
			RA3CampaignData5::unlockIntelEntry(sideEntries[i]->entryId.c_str());
	}
}

std::vector<CampaignFaction> campaigns()
{
	std::vector<CampaignFaction> parsed;
	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!TheSageAssetManager || !layout)
		return parsed;

	std::vector<const Sage::Asset *> tmplAssets;
	for (const Sage::Asset *enumAsset : TheSageAssetManager->database().all(Sage::hash("CampaignEnumerator")))
	{
		const Sage::XmlView ev = Sage::XmlView::of(enumAsset, *layout);
		if (!ev.valid())
			continue;
		const std::vector<uint32_t> offs = ev.itemOffsets("Campaign");
		const std::vector<uint32_t> ids = ev.ids("Campaign");
		for (size_t i = 0; i < offs.size(); ++i)
		{
			const Sage::Asset *ca = enumAsset->reference(offs[i]);
			if (!ca && i < ids.size() && ids[i] != 0)
				ca = TheSageAssetManager->find(Sage::hash("CampaignTemplate"), ids[i]);
			if (ca && std::find(tmplAssets.begin(), tmplAssets.end(), ca) == tmplAssets.end())
				tmplAssets.push_back(ca);
		}
	}
	if (tmplAssets.empty())
	{
		if (Sage::tiberiumGame())
		{
			Sage::AssetDatabase &db = TheSageAssetManager->database();
			for (const Sage::Asset *listed : db.all(Sage::hash("CampaignTemplate")))
			{
				const Sage::Asset *ca = db.find(listed->typeId, listed->instanceId);
				if (!ca || !db.ensureData(ca))
					continue;
				const char *iname = ca->instanceName() ? ca->instanceName() : "";
				// Skip Global Conquest ACT_1..ACT_3 campaign templates in KW
				if (_strnicmp(iname, "ACT_", 4) == 0)
					continue;
				if (std::find(tmplAssets.begin(), tmplAssets.end(), ca) == tmplAssets.end())
					tmplAssets.push_back(ca);
			}
		}
		else
		{
			for (const char *sideName : {"Soviet", "Allies", "Japan", "Yuriko"})
			{
				if (const Sage::Asset *ca = TheSageAssetManager->find("CampaignTemplate", sideName))
					tmplAssets.push_back(ca);
			}
		}
	}

	for (const Sage::Asset *ca : tmplAssets)
	{
		if (TheSageAssetManager)
			TheSageAssetManager->database().ensureData(ca);
		const Sage::XmlView cv = Sage::XmlView::of(ca, *layout);
		if (!cv.valid())
			continue;
		const char *rawInstName = ca->instanceName() ? ca->instanceName() : "";
		if (Sage::tiberiumGame() && _strnicmp(rawInstName, "ACT_", 4) == 0)
			continue;
		std::string side = normalizeSide(rawInstName);
		if (side.empty())
			side = normalizeSide(cv.string("ConsoleAutosaveFilename"));
		if (side.empty())
			side = normalizeSide(cv.string("DisplayName"));
		if (side.empty())
			continue;

		CampaignFaction cf;
		cf.faction = side;
		cf.displayNameKey = cv.string("DisplayName");
		cf.displayName = translateKeyUtf8(cf.displayNameKey);
		cf.forceSinglePlayer = cv.boolean("ForceSinglePlayer", false);

		const Sage::XmlView finalMv = cv.child("FinalMovie");
		if (finalMv.valid())
		{
			cf.finalMovieName = finalMv.string("FileName");
			cf.finalMovieFiles = resolveVideoFiles(cf.finalMovieName);
		}
		else
		{
			cf.finalMovieName = cv.string("FinalMovie");
			if (!cf.finalMovieName.empty())
				cf.finalMovieFiles = resolveVideoFiles(cf.finalMovieName);
			cf.alternateFinalMovieName = cv.string("AlternateFinalMovie");
			if (!cf.alternateFinalMovieName.empty())
				cf.alternateFinalMovieFiles = resolveVideoFiles(cf.alternateFinalMovieName);
		}

		const std::vector<uint32_t> mOffs = cv.itemOffsets("Mission");
		const std::vector<uint32_t> mIds = cv.ids("Mission");
		int mIdx = 0;
		for (size_t i = 0; i < mOffs.size(); ++i)
		{
			const Sage::Asset *ma = ca->reference(mOffs[i]);
			if (!ma && i < mIds.size() && mIds[i] != 0)
				ma = TheSageAssetManager->find(Sage::hash("MissionTemplate"), mIds[i]);
			if (!ma)
				continue;
			TheSageAssetManager->database().ensureData(ma);
			cf.missions.push_back(parseMissionAsset(ma, *layout, ++mIdx));
		}

		// CC3 / KW hierarchy: CampaignTemplate -> TheaterOfWar (TheaterOfWarTemplate) -> Mission (MissionTemplate)
		if (cf.missions.empty())
		{
			const std::vector<uint32_t> towOffs = cv.itemOffsets("TheaterOfWar");
			const std::vector<uint32_t> towIds = cv.ids("TheaterOfWar");
			int towCount = 0;
			for (size_t ti = 0; ti < towOffs.size(); ++ti)
			{
				const Sage::Asset *ta = ca->reference(towOffs[ti]);
				if (!ta && ti < towIds.size() && towIds[ti] != 0)
					ta = TheSageAssetManager->find(Sage::hash("TheaterOfWarTemplate"), towIds[ti]);
				if (!ta || !TheSageAssetManager->database().ensureData(ta))
					continue;
				const Sage::XmlView tv = Sage::XmlView::of(ta, *layout);
				if (!tv.valid())
					continue;
				CampaignTow tow;
				tow.id = ta->instanceName() ? ta->instanceName() : "";
				tow.index = ++towCount;
				tow.displayNameKey = tv.string("DisplayName");
				tow.displayName = translateKeyUtf8(tow.displayNameKey);
				tow.aptTow = tv.string("AptTow");
				tow.autoStartMission = tv.integer("AutoStartMission", -1);
				if (const Sage::Asset *selMus = tv.ref("SelectionScreenMusic"))
					tow.selectionMusic = selMus->instanceName() ? selMus->instanceName() : "";
				if (const Sage::Asset *sumMus = tv.ref("SummaryScreenMusic"))
					tow.summaryMusic = sumMus->instanceName() ? sumMus->instanceName() : "";

				const std::vector<uint32_t> tmOffs = tv.itemOffsets("Mission");
				const std::vector<uint32_t> tmIds = tv.ids("Mission");
				int localIdx = 0;
				for (size_t mi = 0; mi < tmOffs.size(); ++mi)
				{
					const Sage::Asset *ma = ta->reference(tmOffs[mi]);
					if (!ma && mi < tmIds.size() && tmIds[mi] != 0)
						ma = TheSageAssetManager->find(Sage::hash("MissionTemplate"), tmIds[mi]);
					if (!ma || !TheSageAssetManager->database().ensureData(ma))
						continue;
					CampaignMission cm = parseMissionAsset(ma, *layout, ++mIdx);
					cm.towIndex = tow.index;
					cm.towMissionIndex = ++localIdx;
					cf.missions.push_back(std::move(cm));
					tow.missionIndices.push_back(mIdx);
				}
				cf.tows.push_back(std::move(tow));
			}
		}
		if (!cf.missions.empty())
			parsed.push_back(std::move(cf));
	}

	// Add Boot Camp Tutorial single-player mission entry for CC3
	if (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::TiberiumWars)
	{
		CampaignFaction tut;
		tut.faction = "Tutorial";
		tut.displayNameKey = "APT:Tutorial";
		tut.displayName = translateKeyUtf8("APT:Tutorial");
		tut.forceSinglePlayer = true;
		CampaignMission tm;
		tm.id = "MAP_SP_Tutorial_PC";
		tm.index = 1;
		tm.displayNameKey = "MAP:MAP_SP_Tutorial_PC";
		tm.displayName = translateKeyUtf8(tm.displayNameKey);
		tm.shortDisplayNameKey = tm.displayNameKey;
		tm.shortDisplayName = tm.displayName;
		tm.titleKey = tm.displayNameKey;
		tm.title = tm.displayName;
		tm.briefingTextKey = "Map:MAP_SP_Tutorial_PC/Desc";
		tm.briefingText = translateKeyUtf8(tm.briefingTextKey);
		tm.briefingSummaryKey = tm.briefingTextKey;
		tm.briefingSummary = tm.briefingText;
		tm.loadScreenTextKey = tm.briefingTextKey;
		tm.loadScreenText = tm.briefingText;
		tm.mapName = "data\\maps\\official\\MAP_SP_Tutorial_PC\\MAP_SP_Tutorial_PC.map";
		tm.mapPreview = buildMapPreviewSpec(tm.mapName);
		tut.missions.push_back(std::move(tm));
		parsed.push_back(std::move(tut));
	}

	// Canonical front-end order
	std::vector<CampaignFaction> ordered;
	const std::vector<const char *> wantOrder = Sage::tiberiumGame()
		? std::vector<const char *>{"GDI", "NOD", "Alien", "Tutorial"}
		: std::vector<const char *>{"Soviet", "Allies", "Japan", "Yuriko"};
	for (const char *want : wantOrder)
	{
		for (CampaignFaction &cf : parsed)
		{
			if (cf.faction == want)
			{
				ordered.push_back(std::move(cf));
				break;
			}
		}
	}
	return ordered;
}

CampaignProgress campaignState(bool testFile)
{
	CampaignProgress st;
	st.profile = currentProfile(testFile);
	const std::string tag = profileTag(st.profile);
	const bool isTib = Sage::tiberiumGame();
	const bool isKw = isPureKwActive();
	const bool tibUi = tiberiumCampaignUiActive();
	const char *defSide = isTib ? (isKw ? "NOD" : "GDI") : "Soviet";
	st.faction = defSide;
	st.sovietUnlocked = maxMissionsForSide("Soviet");
	st.alliesUnlocked = maxMissionsForSide("Allies");
	st.japanUnlocked = maxMissionsForSide("Japan");
	st.yurikoUnlocked = maxMissionsForSide("Yuriko");
	st.gdiUnlocked = tibUi ? 1 : maxMissionsForSide("GDI");
	st.nodUnlocked = tibUi ? 1 : maxMissionsForSide("NOD");
	st.alienUnlocked = tibUi ? 1 : maxMissionsForSide("Alien");

	AsciiString prefName;
	UserPreferences prefs;
	if (!profilePrefFile(testFile, prefName) || !prefs.load(prefName))
		return st;

	const AsciiString facRaw = prefs.getAsciiString(campIniKey(tag, "faction"), defSide);
	const std::string side = normalizeSide(facRaw.str());
	st.faction = side.empty() ? defSide : side;
	if (!isTib && st.faction == "Yuriko" && !isPureRauActive())
		st.faction = "Soviet";
	st.difficulty = normalizeDifficulty(prefs.getAsciiString(campIniKey(tag, "difficulty"), "medium").str());
	st.sovietMission = clampMissionForSide("Soviet", prefs.getInt(campIniKey(tag, "soviet_mission"), 1));
	st.alliesMission = clampMissionForSide("Allies", prefs.getInt(campIniKey(tag, "allies_mission"), 1));
	st.japanMission = clampMissionForSide("Japan", prefs.getInt(campIniKey(tag, "japan_mission"), 1));
	st.yurikoMission = clampMissionForSide("Yuriko", prefs.getInt(campIniKey(tag, "yuriko_mission"), 1));
	st.gdiMission = clampMissionForSide("GDI", prefs.getInt(campIniKey(tag, "gdi_mission"), 1));
	st.nodMission = clampMissionForSide("NOD", prefs.getInt(campIniKey(tag, "nod_mission"), 1));
	st.alienMission = clampMissionForSide("Alien", prefs.getInt(campIniKey(tag, "alien_mission"), 1));
	st.sovietUnlocked = clampMissionForSide("Soviet", prefs.getInt(campIniKey(tag, "soviet_unlocked"), st.sovietUnlocked));
	st.alliesUnlocked = clampMissionForSide("Allies", prefs.getInt(campIniKey(tag, "allies_unlocked"), st.alliesUnlocked));
	st.japanUnlocked = clampMissionForSide("Japan", prefs.getInt(campIniKey(tag, "japan_unlocked"), st.japanUnlocked));
	st.yurikoUnlocked = clampMissionForSide("Yuriko", prefs.getInt(campIniKey(tag, "yuriko_unlocked"), st.yurikoUnlocked));
	st.gdiUnlocked = clampMissionForSide("GDI", prefs.getInt(campIniKey(tag, "gdi_unlocked"), st.gdiUnlocked));
	st.nodUnlocked = clampMissionForSide("NOD", prefs.getInt(campIniKey(tag, "nod_unlocked"), st.nodUnlocked));
	st.alienUnlocked = clampMissionForSide("Alien", prefs.getInt(campIniKey(tag, "alien_unlocked"), st.alienUnlocked));

	int defaultMission = st.sovietMission;
	if (st.faction == "Allies") defaultMission = st.alliesMission;
	else if (st.faction == "Japan") defaultMission = st.japanMission;
	else if (st.faction == "Yuriko") defaultMission = st.yurikoMission;
	else if (st.faction == "GDI") defaultMission = st.gdiMission;
	else if (st.faction == "NOD") defaultMission = st.nodMission;
	else if (st.faction == "Alien") defaultMission = st.alienMission;
	st.mission = clampMissionForSide(st.faction, prefs.getInt(campIniKey(tag, "mission"), defaultMission));
	st.hasContinue = prefs.getInt(campIniKey(tag, "has_continue"), 0) != 0;
	st.launchCount = std::max(0, prefs.getInt(campIniKey(tag, "launch_count"), 0));
	st.lastLaunchedFaction = normalizeSide(prefs.getAsciiString(campIniKey(tag, "last_launched_faction"), "").str());
	st.lastLaunchedMission = std::max(0, prefs.getInt(campIniKey(tag, "last_launched_mission"), 0));
	const AsciiString lastDiff = prefs.getAsciiString(campIniKey(tag, "last_launched_difficulty"), "");
	st.lastLaunchedDifficulty = lastDiff.isEmpty() ? std::string() : normalizeDifficulty(lastDiff.str());
	if (tibUi)
	{
		const std::string medalPrefix = tag + campIniPrefix() + "medal_";
		const std::string playedPrefix = tag + campIniPrefix() + "played_";
		const std::string rib1Prefix = tag + campIniPrefix() + "ribbon1_";
		const std::string rib2Prefix = tag + campIniPrefix() + "ribbon2_";
		for (auto it = prefs.begin(); it != prefs.end(); ++it)
		{
			const char *k = it->first.str();
			if (strncmp(k, medalPrefix.c_str(), medalPrefix.size()) == 0)
			{
				const std::string mid = trimAscii(k + medalPrefix.size());
				const int medal = prefs.getInt(it->first, 0);
				if (!mid.empty() && medal >= 1 && medal <= 3)
					st.completedMedals[mid] = medal;
			}
			else if (strncmp(k, playedPrefix.c_str(), playedPrefix.size()) == 0)
			{
				const std::string mid = trimAscii(k + playedPrefix.size());
				if (!mid.empty() && prefs.getInt(it->first, 0) > 0)
					st.playedMissions[mid] = true;
			}
			else if (strncmp(k, rib1Prefix.c_str(), rib1Prefix.size()) == 0)
			{
				const std::string mid = trimAscii(k + rib1Prefix.size());
				if (!mid.empty() && prefs.getInt(it->first, 0) > 0)
					st.completedRibbon1[mid] = true;
			}
			else if (strncmp(k, rib2Prefix.c_str(), rib2Prefix.size()) == 0)
			{
				const std::string mid = trimAscii(k + rib2Prefix.size());
				if (!mid.empty() && prefs.getInt(it->first, 0) > 0)
					st.completedRibbon2[mid] = true;
			}
		}
	}
	return st;
}

bool setCampaignState(const char *faction, int mission, const char *difficulty, int hasContinue, bool markLaunched,
                      bool testFile)
{
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const bool isTib = Sage::tiberiumGame();
	const bool isKw = (TheSageAssetManager && TheSageAssetManager->game() == Sage::Game::KanesWrath) ||
	                  Sage::currentGame() == Sage::Game::KanesWrath;
	const char *defSide = isTib ? (isKw ? "NOD" : "GDI") : "Soviet";
	std::string curSide = normalizeSide(prefs.getAsciiString(campIniKey(tag, "faction"), defSide).str());
	if (curSide.empty() || (!isTib && curSide == "Yuriko" && !isPureRauActive()))
		curSide = defSide;
	if (faction && *faction)
	{
		const std::string norm = normalizeSide(faction);
		if (!norm.empty() && (isTib || norm != "Yuriko" || isPureRauActive()))
			curSide = norm;
	}
	prefs[campIniKey(tag, "faction")] = curSide.c_str();

	const int sideMax = maxMissionsForSide(curSide);
	int curMission = clampMissionForSide(curSide, prefs.getInt(campIniKey(tag, "mission"), 1));
	if (mission >= 1 && mission <= sideMax)
		curMission = mission;
	else if (mission > sideMax)
		curMission = sideMax;
	prefs.setInt(campIniKey(tag, "mission"), curMission);
	if (curSide == "Soviet")
		prefs.setInt(campIniKey(tag, "soviet_mission"), curMission);
	else if (curSide == "Allies")
		prefs.setInt(campIniKey(tag, "allies_mission"), curMission);
	else if (curSide == "Japan")
		prefs.setInt(campIniKey(tag, "japan_mission"), curMission);
	else if (curSide == "Yuriko")
		prefs.setInt(campIniKey(tag, "yuriko_mission"), curMission);
	else if (curSide == "GDI")
	{
		prefs.setInt(campIniKey(tag, "gdi_mission"), curMission);
		const int prevUnl = prefs.getInt(campIniKey(tag, "gdi_unlocked"), 1);
		if (curMission > prevUnl || tiberiumCampaignUiActive())
			prefs.setInt(campIniKey(tag, "gdi_unlocked"), std::max(prevUnl, curMission));
	}
	else if (curSide == "NOD")
	{
		prefs.setInt(campIniKey(tag, "nod_mission"), curMission);
		const int prevUnl = prefs.getInt(campIniKey(tag, "nod_unlocked"), 1);
		if (curMission > prevUnl || tiberiumCampaignUiActive())
			prefs.setInt(campIniKey(tag, "nod_unlocked"), std::max(prevUnl, curMission));
	}
	else if (curSide == "Alien")
	{
		prefs.setInt(campIniKey(tag, "alien_mission"), curMission);
		const int prevUnl = prefs.getInt(campIniKey(tag, "alien_unlocked"), 1);
		if (curMission > prevUnl || tiberiumCampaignUiActive())
			prefs.setInt(campIniKey(tag, "alien_unlocked"), std::max(prevUnl, curMission));
	}

	std::string curDiff = normalizeDifficulty(prefs.getAsciiString(campIniKey(tag, "difficulty"), "medium").str());
	if (difficulty && *difficulty)
		curDiff = normalizeDifficulty(difficulty);
	prefs[campIniKey(tag, "difficulty")] = curDiff.c_str();

	if (hasContinue >= 0)
		prefs.setInt(campIniKey(tag, "has_continue"), hasContinue > 0 ? 1 : 0);

	if (markLaunched)
	{
		prefs.setInt(campIniKey(tag, "has_continue"), 1);
		const int launches = std::max(0, prefs.getInt(campIniKey(tag, "launch_count"), 0)) + 1;
		prefs.setInt(campIniKey(tag, "launch_count"), launches);
		prefs[campIniKey(tag, "last_launched_faction")] = curSide.c_str();
		prefs.setInt(campIniKey(tag, "last_launched_mission"), curMission);
		prefs[campIniKey(tag, "last_launched_difficulty")] = curDiff.c_str();
		if (tiberiumCampaignUiActive())
		{
			const std::string mid = findMissionId(curSide, curMission);
			if (!mid.empty())
				prefs.setInt(campIniKey(tag, ("played_" + mid).c_str()), 1);
		}
	}

	const bool ok = prefs.write() != FALSE;
	if (ok && markLaunched)
	{
		const std::string autoName = findMissionShortTitle(curSide, curMission);
		saveCampaignSlot(autoName.c_str(), curSide.c_str(), curMission, curDiff.c_str(), testFile);
	}
	return ok;
}

bool recordMissionCompletion(const char *faction, int mission, const char *missionId, const char *difficulty,
                             bool testFile, bool ribbon1, bool ribbon2)
{
	if (!tiberiumCampaignUiActive())
		return false;
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const char *defSide = isPureKwActive() ? "NOD" : "GDI";
	std::string side = normalizeSide(faction ? faction : "");
	if (side.empty())
		side = normalizeSide(prefs.getAsciiString(campIniKey(tag, "faction"), defSide).str());
	if (side.empty())
		side = defSide;

	std::string mid = trimAscii(missionId);
	if (mid.empty() && mission >= 1)
		mid = findMissionId(side, mission);
	if (mid.empty())
		return false;

	const std::string curDiff = normalizeDifficulty(difficulty);
	const int medalIdx = difficultyToMedalIndex(curDiff);
	const AsciiString medalKey = campIniKey(tag, ("medal_" + mid).c_str());
	const int prevMedal = prefs.getInt(medalKey, 0);
	prefs.setInt(medalKey, std::max(prevMedal, medalIdx));
	prefs.setInt(campIniKey(tag, ("played_" + mid).c_str()), 1);
	if (ribbon1)
		prefs.setInt(campIniKey(tag, ("ribbon1_" + mid).c_str()), 1);
	if (ribbon2)
		prefs.setInt(campIniKey(tag, ("ribbon2_" + mid).c_str()), 1);
	prefs.setInt(campIniKey(tag, "has_continue"), 1);

	// Evaluate prerequisite graph across TOWs for this faction so linear unlocked counters stay accurate
	for (const CampaignFaction &cf : campaigns())
	{
		if (cf.faction != side)
			continue;
		std::map<std::string, bool> doneById;
		const std::string medalPrefix = tag + campIniPrefix() + "medal_";
		for (auto it = prefs.begin(); it != prefs.end(); ++it)
		{
			const char *k = it->first.str();
			if (strncmp(k, medalPrefix.c_str(), medalPrefix.size()) == 0 && prefs.getInt(it->first, 0) >= 1)
				doneById[trimAscii(k + medalPrefix.size())] = true;
		}
		int maxAvailIdx = 1;
		bool prevTowDone = true;
		for (const CampaignTow &tw : cf.tows)
		{
			std::vector<const CampaignMission *> towMissions;
			for (const CampaignMission &cm : cf.missions)
			{
				if (cm.towIndex == tw.index)
					towMissions.push_back(&cm);
			}
			if (!prevTowDone)
				break;
			bool allRequiredDone = true;
			for (const CampaignMission *cm : towMissions)
			{
				const bool cmDone = doneById[cm->id];
				if (cm->requiredToCompleteTow && !cmDone)
					allRequiredDone = false;
				bool prereqOk = true;
				for (int pre : cm->prerequisites)
				{
					if (pre >= 0 && pre < static_cast<int>(towMissions.size()))
					{
						if (!doneById[towMissions[static_cast<size_t>(pre)]->id])
						{
							prereqOk = false;
							break;
						}
					}
				}
				if (cmDone || prereqOk)
					maxAvailIdx = std::max(maxAvailIdx, cm->index);
			}
			prevTowDone = allRequiredDone;
		}
		const char *unlSuffix = (side == "NOD") ? "nod_unlocked" : ((side == "Alien") ? "alien_unlocked" : "gdi_unlocked");
		const char *misSuffix = (side == "NOD") ? "nod_mission" : ((side == "Alien") ? "alien_mission" : "gdi_mission");
		const int prevUnl = prefs.getInt(campIniKey(tag, unlSuffix), 1);
		prefs.setInt(campIniKey(tag, unlSuffix), std::max(prevUnl, maxAvailIdx));
		prefs.setInt(campIniKey(tag, misSuffix), maxAvailIdx);
		prefs.setInt(campIniKey(tag, "mission"), maxAvailIdx);
		break;
	}

	return prefs.write() != FALSE;
}

bool resetSideCampaignProgress(const char *faction, bool testFile)
{
	if (!tiberiumCampaignUiActive())
		return false;
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const bool resetAll = (!faction || !*faction || _stricmp(faction, "ALL") == 0);
	const std::string wantSide = resetAll ? std::string() : normalizeSide(faction);

	std::set<std::string> targetIds;
	for (const CampaignFaction &cf : campaigns())
	{
		if (resetAll || cf.faction == wantSide)
		{
			for (const CampaignMission &cm : cf.missions)
			{
				if (!cm.id.empty())
					targetIds.insert(cm.id);
			}
		}
	}

	const std::string medalPrefix = tag + campIniPrefix() + "medal_";
	const std::string playedPrefix = tag + campIniPrefix() + "played_";
	const std::string rib1Prefix = tag + campIniPrefix() + "ribbon1_";
	const std::string rib2Prefix = tag + campIniPrefix() + "ribbon2_";
	for (auto it = prefs.begin(); it != prefs.end();)
	{
		const char *k = it->first.str();
		std::string mid;
		if (strncmp(k, medalPrefix.c_str(), medalPrefix.size()) == 0)
			mid = trimAscii(k + medalPrefix.size());
		else if (strncmp(k, playedPrefix.c_str(), playedPrefix.size()) == 0)
			mid = trimAscii(k + playedPrefix.size());
		else if (strncmp(k, rib1Prefix.c_str(), rib1Prefix.size()) == 0)
			mid = trimAscii(k + rib1Prefix.size());
		else if (strncmp(k, rib2Prefix.c_str(), rib2Prefix.size()) == 0)
			mid = trimAscii(k + rib2Prefix.size());
		if (!mid.empty() && (resetAll || targetIds.count(mid) > 0))
			it = prefs.erase(it);
		else
			++it;
	}

	if (resetAll)
	{
		prefs.erase(campIniKey(tag, "gdi_mission"));
		prefs.erase(campIniKey(tag, "gdi_unlocked"));
		prefs.erase(campIniKey(tag, "nod_mission"));
		prefs.erase(campIniKey(tag, "nod_unlocked"));
		prefs.erase(campIniKey(tag, "alien_mission"));
		prefs.erase(campIniKey(tag, "alien_unlocked"));
		prefs.erase(campIniKey(tag, "mission"));
		prefs.erase(campIniKey(tag, "has_continue"));
		prefs.erase(campIniKey(tag, "launch_count"));
	}
	else
	{
		if (wantSide == "GDI")
		{
			prefs.setInt(campIniKey(tag, "gdi_mission"), 1);
			prefs.setInt(campIniKey(tag, "gdi_unlocked"), 1);
		}
		else if (wantSide == "NOD")
		{
			prefs.setInt(campIniKey(tag, "nod_mission"), 1);
			prefs.setInt(campIniKey(tag, "nod_unlocked"), 1);
		}
		else if (wantSide == "Alien")
		{
			prefs.setInt(campIniKey(tag, "alien_mission"), 1);
			prefs.setInt(campIniKey(tag, "alien_unlocked"), 1);
		}
		prefs.setInt(campIniKey(tag, "mission"), 1);
	}
	if (Sage::tiberiumCampaignMissionsOn() && !testFile)
		RA3CampaignData5::clearCampaignFlags();
	return prefs.write() != FALSE;
}

std::vector<CampaignSave> campaignSaves(bool testFile)
{
	std::vector<CampaignSave> out;
	const std::string cur = currentProfile(testFile);
	const std::string tag = profileTag(cur);

	AsciiString prefName;
	UserPreferences prefs;
	if (!profilePrefFile(testFile, prefName) || !prefs.load(prefName))
		return out;

	const int count = std::min(64, std::max(0, prefs.getInt(campIniKey(tag, "save_count"), 0)));
	for (int i = 0; i < count; ++i)
	{
		char kId[48], kName[48], kFac[48], kMis[48], kDiff[48], kTime[48], kDate[48];
		snprintf(kId, sizeof(kId), "save%d_id", i);
		snprintf(kName, sizeof(kName), "save%d_name", i);
		snprintf(kFac, sizeof(kFac), "save%d_faction", i);
		snprintf(kMis, sizeof(kMis), "save%d_mission", i);
		snprintf(kDiff, sizeof(kDiff), "save%d_difficulty", i);
		snprintf(kTime, sizeof(kTime), "save%d_time", i);
		snprintf(kDate, sizeof(kDate), "save%d_date", i);

		CampaignSave cs;
		cs.id = trimAscii(prefs.getAsciiString(campIniKey(tag, kId), "").str());
		cs.name = trimAscii(prefs.getAsciiString(campIniKey(tag, kName), "").str());
		const char *defSide = Sage::tiberiumGame() ? "NOD" : "Soviet";
		cs.faction = normalizeSide(prefs.getAsciiString(campIniKey(tag, kFac), defSide).str());
		if (cs.faction.empty() || (!Sage::tiberiumGame() && cs.faction == "Yuriko" && !isPureRauActive()))
			cs.faction = defSide;
		cs.mission = clampMissionForSide(cs.faction, prefs.getInt(campIniKey(tag, kMis), 1));
		cs.difficulty = normalizeDifficulty(prefs.getAsciiString(campIniKey(tag, kDiff), "medium").str());
		cs.time = trimAscii(prefs.getAsciiString(campIniKey(tag, kTime), "").str());
		cs.date = trimAscii(prefs.getAsciiString(campIniKey(tag, kDate), "").str());
		if (cs.name.empty())
			continue;
		if (cs.id.empty())
			cs.id = cs.name;
		cs.missionName = findMissionTitle(cs.faction, cs.mission);
		out.push_back(std::move(cs));
	}
	return out;
}

bool saveCampaignSlot(const char *name, const char *faction, int mission, const char *difficulty, bool testFile)
{
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;
	const std::string slotName = trimAscii(name);
	if (slotName.empty())
		return false;

	std::vector<CampaignSave> saves = campaignSaves(testFile);
	const char *defSide = Sage::tiberiumGame() ? "NOD" : "Soviet";
	std::string side = normalizeSide(faction ? faction : "");
	if (side.empty() || (!Sage::tiberiumGame() && side == "Yuriko" && !isPureRauActive()))
		side = defSide;
	const int mis = clampMissionForSide(side, mission);
	const std::string diff = normalizeDifficulty(difficulty);

	time_t now = time(nullptr);
	struct tm localTm = {};
	localtime_s(&localTm, &now);
	char timeBuf[32], dateBuf[32];
	strftime(timeBuf, sizeof(timeBuf), "%H:%M", &localTm);
	strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", &localTm);

	// Remove existing slot with same name so newest sits at top (index 0)
	for (auto it = saves.begin(); it != saves.end();)
	{
		if (_stricmp(it->name.c_str(), slotName.c_str()) == 0)
			it = saves.erase(it);
		else
			++it;
	}

	CampaignSave fresh;
	fresh.id = slotName;
	fresh.name = slotName;
	fresh.faction = side;
	fresh.mission = mis;
	fresh.difficulty = diff;
	fresh.time = timeBuf;
	fresh.date = dateBuf;
	saves.insert(saves.begin(), std::move(fresh));
	if (saves.size() > 32)
		saves.resize(32);

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const std::string savePrefix = tag + campIniPrefix() + "save";
	for (auto it = prefs.begin(); it != prefs.end();)
	{
		if (strncmp(it->first.str(), savePrefix.c_str(), savePrefix.size()) == 0)
			it = prefs.erase(it);
		else
			++it;
	}

	prefs.setInt(campIniKey(tag, "save_count"), static_cast<int>(saves.size()));
	for (size_t i = 0; i < saves.size(); ++i)
	{
		char kId[48], kName[48], kFac[48], kMis[48], kDiff[48], kTime[48], kDate[48];
		snprintf(kId, sizeof(kId), "save%u_id", static_cast<unsigned>(i));
		snprintf(kName, sizeof(kName), "save%u_name", static_cast<unsigned>(i));
		snprintf(kFac, sizeof(kFac), "save%u_faction", static_cast<unsigned>(i));
		snprintf(kMis, sizeof(kMis), "save%u_mission", static_cast<unsigned>(i));
		snprintf(kDiff, sizeof(kDiff), "save%u_difficulty", static_cast<unsigned>(i));
		snprintf(kTime, sizeof(kTime), "save%u_time", static_cast<unsigned>(i));
		snprintf(kDate, sizeof(kDate), "save%u_date", static_cast<unsigned>(i));
		prefs[campIniKey(tag, kId)] = saves[i].id.c_str();
		prefs[campIniKey(tag, kName)] = saves[i].name.c_str();
		prefs[campIniKey(tag, kFac)] = saves[i].faction.c_str();
		prefs.setInt(campIniKey(tag, kMis), saves[i].mission);
		prefs[campIniKey(tag, kDiff)] = saves[i].difficulty.c_str();
		prefs[campIniKey(tag, kTime)] = saves[i].time.c_str();
		prefs[campIniKey(tag, kDate)] = saves[i].date.c_str();
	}
	return prefs.write() != FALSE;
}

bool deleteCampaignSave(const char *idOrName, bool testFile)
{
	if (!idOrName || !*idOrName)
		return false;
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	std::vector<CampaignSave> saves = campaignSaves(testFile);
	bool removed = false;
	for (auto it = saves.begin(); it != saves.end();)
	{
		if (_stricmp(it->id.c_str(), idOrName) == 0 || _stricmp(it->name.c_str(), idOrName) == 0)
		{
			it = saves.erase(it);
			removed = true;
		}
		else
			++it;
	}
	if (!removed)
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const std::string savePrefix = tag + campIniPrefix() + "save";
	for (auto it = prefs.begin(); it != prefs.end();)
	{
		if (strncmp(it->first.str(), savePrefix.c_str(), savePrefix.size()) == 0)
			it = prefs.erase(it);
		else
			++it;
	}

	prefs.setInt(campIniKey(tag, "save_count"), static_cast<int>(saves.size()));
	for (size_t i = 0; i < saves.size(); ++i)
	{
		char kId[48], kName[48], kFac[48], kMis[48], kDiff[48], kTime[48], kDate[48];
		snprintf(kId, sizeof(kId), "save%u_id", static_cast<unsigned>(i));
		snprintf(kName, sizeof(kName), "save%u_name", static_cast<unsigned>(i));
		snprintf(kFac, sizeof(kFac), "save%u_faction", static_cast<unsigned>(i));
		snprintf(kMis, sizeof(kMis), "save%u_mission", static_cast<unsigned>(i));
		snprintf(kDiff, sizeof(kDiff), "save%u_difficulty", static_cast<unsigned>(i));
		snprintf(kTime, sizeof(kTime), "save%u_time", static_cast<unsigned>(i));
		snprintf(kDate, sizeof(kDate), "save%u_date", static_cast<unsigned>(i));
		prefs[campIniKey(tag, kId)] = saves[i].id.c_str();
		prefs[campIniKey(tag, kName)] = saves[i].name.c_str();
		prefs[campIniKey(tag, kFac)] = saves[i].faction.c_str();
		prefs.setInt(campIniKey(tag, kMis), saves[i].mission);
		prefs[campIniKey(tag, kDiff)] = saves[i].difficulty.c_str();
		prefs[campIniKey(tag, kTime)] = saves[i].time.c_str();
		prefs[campIniKey(tag, kDate)] = saves[i].date.c_str();
	}
	return prefs.write() != FALSE;
}

// ---------------------------------------------------------------------------
// Uprising Commander's Challenge (ScenarioManagerData)
// ---------------------------------------------------------------------------

namespace
{

std::string trimDisplayUtf8(const std::string &raw)
{
	size_t i = 0;
	while (i < raw.size())
	{
		const unsigned char c = static_cast<unsigned char>(raw[i]);
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
		{
			++i;
			continue;
		}
		if (i + 2 < raw.size() &&
		    static_cast<unsigned char>(raw[i]) == 0xE3 &&
		    static_cast<unsigned char>(raw[i + 1]) == 0x80 &&
		    static_cast<unsigned char>(raw[i + 2]) == 0x80)
		{
			i += 3;
			continue;
		}
		break;
	}
	size_t e = raw.size();
	while (e > i)
	{
		const unsigned char c = static_cast<unsigned char>(raw[e - 1]);
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
			--e;
		else
			break;
	}
	return raw.substr(i, e - i);
}

std::string formatTimeMmSs(int secs)
{
	if (secs < 0)
		secs = 0;
	char buf[32];
	if (secs >= 3600)
		snprintf(buf, sizeof(buf), "%d:%02d:%02d", secs / 3600, (secs / 60) % 60, secs % 60);
	else
		snprintf(buf, sizeof(buf), "%02d:%02d", secs / 60, secs % 60);
	return buf;
}

int parseScenarioNumber(const std::string &uiName)
{
	size_t pos = uiName.size();
	while (pos > 0 && isdigit(static_cast<unsigned char>(uiName[pos - 1])))
		--pos;
	if (pos < uiName.size())
		return atoi(uiName.c_str() + pos);
	return 0;
}

std::string normalizeChallengeSide(const char *raw)
{
	const std::string s = normalizeSide(raw ? raw : "");
	if (s == "Allies" || s == "Japan" || s == "Soviet")
		return s;
	return "Soviet";
}

AsciiString scenIniKey(const std::string &tag, const char *suffix)
{
	AsciiString k;
	k.format("%s_raucc_%s", tag.c_str(), suffix);
	return k;
}

void resolveChallengeUnitFields(Sage::AssetDatabase &db, uint32_t objHash,
                                std::string &outObjectName, std::string &outFaction,
                                std::string &outTitleKey, std::string &outTitle,
                                std::string &outTypeKey, std::string &outTypeDesc,
                                std::string &outDescKey, std::string &outDesc,
                                std::string &outImage)
{
	outObjectName.clear();
	outTitleKey.clear();
	outTitle.clear();
	outTypeKey.clear();
	outTypeDesc.clear();
	outDescKey.clear();
	outDesc.clear();
	outImage.clear();
	if (!objHash)
		return;

	const Sage::Asset *go = db.find(Sage::hash("GameObject"), objHash);
	if (!go || !db.ensureData(go))
		return;
	if (go->instanceName() && *go->instanceName())
		outObjectName = go->instanceName();
	if (outFaction.empty())
		outFaction = normalizeSide(outObjectName);
	if (outFaction == "Yuriko")
		outFaction = "Japan";

	const std::string engineName = Sage::objectName(outObjectName);
	const ThingTemplate *tt = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(engineName.c_str()), FALSE) : nullptr;
	if (tt)
	{
		if (!RA3GameObjectTemplate::of(tt).getButtonImageName().isEmpty())
			outImage = RA3GameObjectTemplate::of(tt).getButtonImageName().str();
		else if (!RA3GameObjectTemplate::of(tt).getPortraitName().isEmpty())
			outImage = RA3GameObjectTemplate::of(tt).getPortraitName().str();
		AsciiString dispUtf8;
		dispUtf8.translate(tt->getDisplayName());
		if (!dispUtf8.isEmpty())
			outTitle = trimDisplayUtf8(dispUtf8.str());
	}

	if (go->data)
	{
		const Sage::TokenObject tok = Sage::TokenObject::root(*go);
		outTitleKey = tok.getString("DisplayName");
		outTypeKey = tok.getString("TypeDescription");
		outDescKey = tok.getString("Description");
		if (outTitle.empty() && !outTitleKey.empty())
			outTitle = trimDisplayUtf8(translateKeyUtf8(outTitleKey));
		if (!outTypeKey.empty())
			outTypeDesc = trimDisplayUtf8(translateKeyUtf8(outTypeKey));
		if (!outDescKey.empty())
			outDesc = trimDisplayUtf8(translateKeyUtf8(outDescKey));
		if (outImage.empty())
		{
			for (const char *imgField : {"ButtonImage", "SelectPortrait"})
			{
				const uint32_t slot = tok.offset(imgField);
				if (!slot)
					continue;
				if (const Sage::Asset *ia = go->reference(slot))
				{
					if (ia->instanceName() && *ia->instanceName())
					{
						outImage = ia->instanceName();
						break;
					}
				}
				const uint32_t iid = tok.u32At(slot);
				if (iid != 0)
				{
					if (const Sage::Asset *pti = db.find(Sage::hash("PackedTextureImage"), iid))
					{
						if (pti->instanceName() && *pti->instanceName())
						{
							outImage = pti->instanceName();
							break;
						}
					}
					if (const Sage::Asset *oti = db.find(Sage::hash("OnDemandTextureImage"), iid))
					{
						if (oti->instanceName() && *oti->instanceName())
						{
							outImage = oti->instanceName();
							break;
						}
					}
				}
			}
		}
	}
	if (outTitle.empty())
		outTitle = outObjectName;
}

std::string extractMapShortStem(const std::string &mapPath)
{
	std::string s = mapPath;
	for (char &c : s)
	{
		if (c == '/')
			c = '\\';
	}
	const size_t slash = s.find_last_of('\\');
	if (slash != std::string::npos)
		s.erase(0, slash + 1);
	if (s.size() > 4 && _stricmp(s.c_str() + s.size() - 4, ".map") == 0)
		s.erase(s.size() - 4);
	return Sage::lowerCase(s);
}

std::vector<ScenarioMapStartPos> resolveScenarioMapStarts(const std::string &mapName)
{
	std::vector<ScenarioMapStartPos> out;
	if (!TheMapCache || mapName.empty())
		return out;
	TheMapCache->updateCache();

	std::string norm = mapName;
	for (char &c : norm)
	{
		if (c == '/')
			c = '\\';
	}
	if (norm.size() <= 4 || _stricmp(norm.c_str() + norm.size() - 4, ".map") != 0)
		norm += ".map";
	const std::string lowerNorm = Sage::lowerCase(norm);
	const std::string wantStem = extractMapShortStem(norm);

	const MapMetaData *matched = nullptr;
	MapCache::const_iterator directIt = TheMapCache->find(AsciiString(lowerNorm.c_str()));
	if (directIt != TheMapCache->end())
	{
		matched = &directIt->second;
	}
	else if (!wantStem.empty())
	{
		for (MapCache::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
		{
			if (extractMapShortStem(it->first.str()) == wantStem)
			{
				matched = &it->second;
				break;
			}
		}
	}

	if (!matched)
		return out;
	const float w = matched->m_extent.hi.x - matched->m_extent.lo.x;
	const float h = matched->m_extent.hi.y - matched->m_extent.lo.y;
	if (w <= 0.0f || h <= 0.0f)
		return out;

	for (int i = 1; i <= 8; ++i)
	{
		AsciiString wp;
		wp.format("Player_%d_Start", i);
		WaypointMap::const_iterator at = matched->m_waypoints.find(wp);
		if (at == matched->m_waypoints.end())
			continue;
		ScenarioMapStartPos sp;
		sp.index = i;
		sp.x = std::max(0.0f, std::min(1.0f, (at->second.x - matched->m_extent.lo.x) / w));
		sp.y = std::max(0.0f, std::min(1.0f, 1.0f - (at->second.y - matched->m_extent.lo.y) / h));
		out.push_back(sp);
	}
	return out;
}

std::map<std::string, ScenarioPostGameResult> g_lastScenarioPostGame;

} // namespace

const ScenarioCatalog &scenarioCatalog()
{
	static ScenarioCatalog s_catalog;
	static const SageAssetManager *s_builtForMgr = nullptr;
	static bool s_built = false;

	if (s_built && s_builtForMgr == TheSageAssetManager)
		return s_catalog;

	s_catalog = ScenarioCatalog();
	s_builtForMgr = TheSageAssetManager;
	s_built = true;

	const Sage::XmlLayout *layout = Sage::structLayout();
	if (!TheSageAssetManager || !layout)
		return s_catalog;

	Sage::AssetDatabase &db = TheSageAssetManager->database();

	for (const Sage::Asset *pa : db.all(Sage::hash("UIScenarioMapPreview")))
	{
		if (!pa || !db.ensureData(pa))
			continue;
		const Sage::XmlView pv = Sage::XmlView::of(pa, *layout);
		if (!pv.valid())
			continue;
		for (const Sage::XmlView &fs : pv.list("FactionSettings"))
		{
			std::string side = normalizeSide(fs.enumName("Faction"));
			if (side.empty())
			{
				if (const Sage::Asset *fa = fs.ref("Faction"))
					side = normalizeSide(fa->instanceName() ? fa->instanceName() : "");
			}
			std::string imgName;
			if (const Sage::Asset *ia = fs.ref("PlayerImage"))
				imgName = ia->instanceName() ? ia->instanceName() : "";
			if (imgName.empty())
			{
				for (uint32_t rIdx = 1; rIdx <= pa->refCount; ++rIdx)
				{
					if (pa->u32(fs.offset() + 4) == rIdx)
					{
						if (const Sage::Asset *ia = db.find(pa->refs[rIdx - 1].typeId, pa->refs[rIdx - 1].instanceId))
							imgName = ia->instanceName() ? ia->instanceName() : "";
						break;
					}
				}
			}
			if (side.empty())
				side = normalizeSide(imgName);
			if (!imgName.empty())
			{
				if (side == "Soviet")
					s_catalog.playerIconSoviet = imgName;
				else if (side == "Allies")
					s_catalog.playerIconAllies = imgName;
				else if (side == "Japan")
					s_catalog.playerIconJapan = imgName;
			}
		}
		break;
	}

	const Sage::Asset *mgrAsset = nullptr;
	for (const Sage::Asset *a : db.all(Sage::hash("ScenarioManagerData")))
	{
		if (a && db.ensureData(a))
		{
			mgrAsset = a;
			break;
		}
	}
	if (!mgrAsset)
		return s_catalog;

	const Sage::XmlView mv = Sage::XmlView::of(mgrAsset, *layout);
	if (!mv.valid())
		return s_catalog;

	s_catalog.introMovie = mv.string("IntroMovie");
	s_catalog.criticalPathMovie = mv.string("CriticalPathCompletionMovie");
	s_catalog.fullCompletionMovie = mv.string("FullCompletionMovie");
	s_catalog.maxRedAlertDeposit = std::max(1000, static_cast<int>(mv.integer("MaxRedAlertDeposit", 50000)));

	struct RawUnlockLinks
	{
		size_t idx = 0;
		std::vector<uint32_t> childIds;
	};
	std::vector<RawUnlockLinks> rawLinks;
	std::map<uint32_t, std::string> idToUiName;

	for (const Sage::XmlView &sv : mv.list("ScenarioTemplate"))
	{
		ScenarioItem sc;
		sc.id = sv.id("id");
		sc.uiName = sv.string("UiName");
		sc.number = parseScenarioNumber(sc.uiName);
		sc.titleKey = sv.string("Title");
		sc.title = trimDisplayUtf8(translateKeyUtf8(sc.titleKey));
		sc.shortTitleKey = sv.string("ShortTitle");
		bool foundShortTitle = false;
		const std::string rawShort = translateKeyUtf8(sc.shortTitleKey, &foundShortTitle);
		sc.shortTitle = foundShortTitle ? trimDisplayUtf8(rawShort) : std::string();
		if (sc.shortTitle.empty())
			sc.shortTitle = sc.title;
		sc.descriptionKey = sv.string("Description");
		sc.description = trimDisplayUtf8(translateKeyUtf8(sc.descriptionKey));
		sc.mapName = sv.string("MapName");
		sc.mapPreview = buildMapPreviewSpec(sc.mapName);
		sc.playerStartPosition = std::max(1, static_cast<int>(sv.integer("PlayerStartPosition", 1)));
		sc.playerTeam = static_cast<int>(sv.integer("PlayerTeam", 1));
		sc.playerColor = sv.id("PlayerColor");
		sc.parTimeSeconds = std::max(1.0f, sv.real("ParTime", 300.0f));
		sc.parTimeFormatted = formatTimeMmSs(static_cast<int>(std::floor(sc.parTimeSeconds + 0.5f)));
		sc.parTimeScoreBonus = static_cast<int>(sv.integer("ParTimeScoreBonus", 0));
		sc.difficultyScoreBonus = static_cast<int>(sv.integer("DifficultyScoreBonus", 0));
		sc.maxEfficiencyMultiplier = std::max(1.0f, sv.real("MaxEfficiencyScoreMultiplier", 1.0f));
		sc.isStartingScenario = sv.boolean("IsStartingScenario", false);
		sc.isCriticalPath = sv.boolean("IsCriticalPath", false);
		sc.useRandomCrates = sv.boolean("UseRandomCrates", false);

		std::string unitTitleKey, unitTypeKey, unitDescKey;
		resolveChallengeUnitFields(
			db, sv.id("UnitUnlock"),
			sc.unitUnlockObject, sc.unitUnlockFaction,
			unitTitleKey, sc.unitUnlockTitle,
			unitTypeKey, sc.unitUnlockType,
			unitDescKey, sc.unitUnlockDesc,
			sc.unitUnlockImage);

		for (const Sage::XmlView &ev : sv.list("Enemy"))
		{
			ScenarioEnemyInfo ei;
			if (const Sage::Asset *fa = ev.ref("Faction"))
				ei.faction = normalizeSide(fa->instanceName() ? fa->instanceName() : "");
			if (const Sage::Asset *pa = ev.ref("Personality"))
				ei.personality = pa->instanceName() ? pa->instanceName() : "";
			if (const Sage::Asset *ia = ev.ref("Portrait"))
				ei.portrait = ia->instanceName() ? ia->instanceName() : "";
			ei.difficulty = ev.enumName("Difficulty");
			ei.team = static_cast<int>(ev.integer("Team", 2));
			ei.startPosition = std::max(1, static_cast<int>(ev.integer("StartPosition", 2)));
			ei.color = ev.id("Color");
			sc.enemies.push_back(std::move(ei));
		}

		sc.mapStarts = resolveScenarioMapStarts(sc.mapName);
		if (sc.id != 0 && !sc.uiName.empty())
		{
			idToUiName[sc.id] = sc.uiName;
			idToUiName[Sage::instanceHash(sc.uiName.c_str())] = sc.uiName;
		}
		RawUnlockLinks rl;
		rl.idx = s_catalog.scenarios.size();
		rl.childIds = sv.ids("ScenarioUnlock");
		rawLinks.push_back(std::move(rl));
		s_catalog.scenarios.push_back(std::move(sc));
	}

	for (const RawUnlockLinks &rl : rawLinks)
	{
		if (rl.idx >= s_catalog.scenarios.size())
			continue;
		ScenarioItem &sc = s_catalog.scenarios[rl.idx];
		for (uint32_t cid : rl.childIds)
		{
			auto it = idToUiName.find(cid);
			if (it != idToUiName.end() && !it->second.empty())
				sc.unlocksUiNames.push_back(it->second);
		}
	}

	std::sort(s_catalog.scenarios.begin(), s_catalog.scenarios.end(),
	          [](const ScenarioItem &a, const ScenarioItem &b) { return a.number < b.number; });

	std::map<std::string, const ScenarioItem *> unitToScenario;
	for (const ScenarioItem &sc : s_catalog.scenarios)
	{
		if (!sc.unitUnlockObject.empty())
			unitToScenario[Sage::lowerCase(sc.unitUnlockObject)] = &sc;
	}

	std::map<std::string, int> facSlotIndex;
	for (const Sage::XmlView &uv : mv.list("UnlockableUnit"))
	{
		ScenarioUnlockUnit u;
		if (const Sage::Asset *fa = uv.ref("Faction"))
			u.faction = normalizeSide(fa->instanceName() ? fa->instanceName() : "");
		resolveChallengeUnitFields(
			db, uv.id("Name"),
			u.objectName, u.faction,
			u.titleKey, u.title,
			u.typeKey, u.typeDescription,
			u.descriptionKey, u.description,
			u.image);
		if (u.objectName.empty())
			continue;
		if (u.faction.empty() || u.faction == "Yuriko")
			u.faction = "Soviet";
		u.index = ++facSlotIndex[u.faction];

		auto it = unitToScenario.find(Sage::lowerCase(u.objectName));
		if (it != unitToScenario.end() && it->second)
		{
			u.unlockedByUiName = it->second->uiName;
			u.unlockedByTitle = it->second->title;
			u.unlockedByNumber = it->second->number;
		}
		s_catalog.units.push_back(std::move(u));
	}

	// Ensure scenario items pick up exact UnlockableUnit faction assignment
	for (const ScenarioUnlockUnit &u : s_catalog.units)
	{
		for (ScenarioItem &sc : s_catalog.scenarios)
		{
			if (_stricmp(sc.unitUnlockObject.c_str(), u.objectName.c_str()) == 0)
				sc.unitUnlockFaction = u.faction;
		}
	}

	return s_catalog;
}

/// for testers: all 50 challenges can be chosen, unless -raulockchallenges or RAU_ALL_CHALLENGES=0 asks for the original's unlocking
/// (the interface's tests have that, unless they ask: -rauallchallenges, RAU_ALL_CHALLENGES=1). The profile is not told, and the units
/// the challenges give stay locked
static bool allChallengesOpen()
{
	static const bool open = []
	{
		const char *env = getenv("RAU_ALL_CHALLENGES");
		if (env && (env[0] == '0' || env[0] == '1'))
			return env[0] == '1';
		for (int i = 1; i < __argc; ++i)
		{
			if (!__argv || !__argv[i])
				continue;
			if (_stricmp(__argv[i], "-raulockchallenges") == 0)
				return false;
			if (_stricmp(__argv[i], "-rauallchallenges") == 0)
				return true;
		}
		return !(TheGlobalData && TheGlobalData->m_ra3UI.startsWithNoCase("tests"));
	}();
	return open;
}

ScenarioProgress scenarioState(bool testFile)
{
	const ScenarioCatalog &cat = scenarioCatalog();
	ScenarioProgress st;
	st.profile = currentProfile(testFile);
	const std::string tag = profileTag(st.profile);
	st.totalScenarios = static_cast<int>(cat.scenarios.size());

	AsciiString prefName;
	UserPreferences prefs;
	if (profilePrefFile(testFile, prefName))
		prefs.load(prefName);

	st.selectedUiName = trimAscii(prefs.getAsciiString(scenIniKey(tag, "selected"), "Scenario_01").str());
	if (st.selectedUiName.empty())
		st.selectedUiName = "Scenario_01";
	st.preferredFaction = normalizeChallengeSide(prefs.getAsciiString(scenIniKey(tag, "faction"), "Soviet").str());
	st.emergencyFund = std::max(0, prefs.getInt(scenIniKey(tag, "fund"), 0));
	st.introSeen = prefs.getInt(scenIniKey(tag, "intro_seen"), 0) != 0;
	st.mainlineCompleteSeen = prefs.getInt(scenIniKey(tag, "mainline_seen"), 0) != 0;
	st.allCompleteSeen = prefs.getInt(scenIniKey(tag, "all_seen"), 0) != 0;

	std::map<std::string, size_t> uiToIdx;
	st.records.resize(cat.scenarios.size());
	for (size_t i = 0; i < cat.scenarios.size(); ++i)
	{
		const ScenarioItem &sc = cat.scenarios[i];
		uiToIdx[sc.uiName] = i;
		ScenarioRunRecord &rec = st.records[i];
		rec.uiName = sc.uiName;

		char kUnl[32], kCmp[32], kBest[32], kFac[32];
		snprintf(kUnl, sizeof(kUnl), "s%d_unlocked", sc.number);
		snprintf(kCmp, sizeof(kCmp), "s%d_completed", sc.number);
		snprintf(kBest, sizeof(kBest), "s%d_best", sc.number);
		snprintf(kFac, sizeof(kFac), "s%d_fac", sc.number);

		rec.unlocked = sc.isStartingScenario || (prefs.getInt(scenIniKey(tag, kUnl), 0) != 0);
		rec.completed = prefs.getInt(scenIniKey(tag, kCmp), 0) != 0;
		rec.bestTimeSeconds = std::max(0, prefs.getInt(scenIniKey(tag, kBest), 0));
		if (rec.completed && rec.bestTimeSeconds <= 0)
			rec.bestTimeSeconds = static_cast<int>(std::floor(sc.parTimeSeconds + 0.5f));
		if (rec.completed)
		{
			rec.unlocked = true;
			const int parSecs = static_cast<int>(std::floor(sc.parTimeSeconds + 0.5f));
			rec.underPar = (rec.bestTimeSeconds > 0 && rec.bestTimeSeconds <= parSecs);
			rec.bestTimeFormatted = formatTimeMmSs(rec.bestTimeSeconds);
		}
		rec.bestFaction = normalizeChallengeSide(prefs.getAsciiString(scenIniKey(tag, kFac), "Soviet").str());
	}

	// Propagate unlocks from completed challenges and reveal status from unlocked challenges
	for (size_t i = 0; i < cat.scenarios.size(); ++i)
	{
		if (!st.records[i].completed)
			continue;
		for (const std::string &childName : cat.scenarios[i].unlocksUiNames)
		{
			auto it = uiToIdx.find(childName);
			if (it != uiToIdx.end())
				st.records[it->second].unlocked = true;
		}
	}
	for (size_t i = 0; i < cat.scenarios.size(); ++i)
	{
		if (allChallengesOpen() && !testFile)
			st.records[i].unlocked = true;
		if (st.records[i].unlocked || st.records[i].completed)
		{
			st.records[i].revealed = true;
			for (const std::string &childName : cat.scenarios[i].unlocksUiNames)
			{
				auto it = uiToIdx.find(childName);
				if (it != uiToIdx.end())
					st.records[it->second].revealed = true;
			}
		}
	}

	std::set<std::string> completedScenarios;
	for (size_t i = 0; i < cat.scenarios.size(); ++i)
	{
		const ScenarioItem &sc = cat.scenarios[i];
		const ScenarioRunRecord &rec = st.records[i];
		if (sc.isCriticalPath)
			++st.mainlineTotalCount;
		if (rec.completed)
		{
			++st.completedCount;
			if (rec.underPar)
				++st.underParCount;
			if (sc.isCriticalPath)
				++st.mainlineCompletedCount;
			st.totalBestSeconds += rec.bestTimeSeconds;
			completedScenarios.insert(sc.uiName);
		}
	}
	if (st.totalScenarios > 0)
		st.completionPercent = (st.completedCount + st.underParCount) * 50 / st.totalScenarios;	// 0x4DDD10
	st.totalBestTimeFormatted = formatTimeHms(st.totalBestSeconds);

	for (const ScenarioUnlockUnit &u : cat.units)
	{
		if (u.unlockedByUiName.empty() || completedScenarios.count(u.unlockedByUiName) != 0)
			st.unlockedUnits.push_back(u.objectName);
	}

	auto postIt = g_lastScenarioPostGame.find(tag);
	if (postIt != g_lastScenarioPostGame.end())
		st.lastPostGame = postIt->second;

	return st;
}

bool selectScenario(const char *uiName, const char *preferredFaction, bool testFile)
{
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	if (uiName && *uiName)
		prefs[scenIniKey(tag, "selected")] = trimAscii(uiName).c_str();
	if (preferredFaction && *preferredFaction)
		prefs[scenIniKey(tag, "faction")] = normalizeChallengeSide(preferredFaction).c_str();
	return prefs.write() != FALSE;
}

ScenarioPostGameResult completeScenario(const char *uiName, int completionSeconds, const char *faction, bool testFile,
                                        float killedForBuilt, bool fundTaken)
{
	ScenarioPostGameResult res;
	if (!uiName || !*uiName)
		return res;

	const ScenarioCatalog &cat = scenarioCatalog();
	const ScenarioItem *target = nullptr;
	for (const ScenarioItem &sc : cat.scenarios)
	{
		if (_stricmp(sc.uiName.c_str(), uiName) == 0)
		{
			target = &sc;
			break;
		}
	}
	if (!target)
		return res;

	const ScenarioProgress before = scenarioState(testFile);
	const bool wasMainlineDone = (before.mainlineTotalCount > 0 && before.mainlineCompletedCount >= before.mainlineTotalCount);
	const bool wasAllDone = (before.totalScenarios > 0 && before.completedCount >= before.totalScenarios);

	bool wasCompletedBefore = false;
	int prevBest = 0;
	for (const ScenarioRunRecord &r : before.records)
	{
		if (_stricmp(r.uiName.c_str(), target->uiName.c_str()) == 0)
		{
			wasCompletedBefore = r.completed;
			prevBest = r.bestTimeSeconds;
			break;
		}
	}

	const int parSecs = std::max(1, static_cast<int>(std::floor(target->parTimeSeconds + 0.5f)));
	int runSecs = completionSeconds;
	if (runSecs <= 0)
		runSecs = std::max(45, static_cast<int>(std::floor(parSecs * 0.82 + 0.5)));

	const std::string chosenSide = normalizeChallengeSide(faction ? faction : before.preferredFaction.c_str());
	const bool underPar = (runSecs <= parSecs);
	const bool newBest = (!wasCompletedBefore || prevBest <= 0 || runSecs < prevBest);
	const int bestSecs = newBest ? runSecs : prevBest;

	// 0x4DD940: the par time's bonus grows with the time saved and shrinks with the time lost; both times the efficiency
	const int parBonus = static_cast<int>(target->parTimeSeconds / static_cast<double>(runSecs) * target->parTimeScoreBonus);
	const int diffBonus = target->difficultyScoreBonus;
	const float efficiency = killedForBuilt < 0.0f ? 1.0f : killedForBuilt;
	const int totalBonus = static_cast<int>(static_cast<double>(parBonus + diffBonus) * std::min(efficiency, target->maxEfficiencyMultiplier));
	const int newFund = before.emergencyFund + (fundTaken ? 0 : totalBonus);

	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return res;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	prefs[scenIniKey(tag, "selected")] = target->uiName.c_str();
	prefs[scenIniKey(tag, "faction")] = chosenSide.c_str();
	prefs.setInt(scenIniKey(tag, "fund"), newFund);

	char kUnl[32], kCmp[32], kBest[32], kFac[32];
	snprintf(kUnl, sizeof(kUnl), "s%d_unlocked", target->number);
	snprintf(kCmp, sizeof(kCmp), "s%d_completed", target->number);
	snprintf(kBest, sizeof(kBest), "s%d_best", target->number);
	snprintf(kFac, sizeof(kFac), "s%d_fac", target->number);

	prefs.setInt(scenIniKey(tag, kUnl), 1);
	prefs.setInt(scenIniKey(tag, kCmp), 1);
	prefs.setInt(scenIniKey(tag, kBest), bestSecs);
	if (newBest)
		prefs[scenIniKey(tag, kFac)] = chosenSide.c_str();

	for (const std::string &childUi : target->unlocksUiNames)
	{
		const int childNum = parseScenarioNumber(childUi);
		if (childNum > 0)
		{
			char kChildUnl[32];
			snprintf(kChildUnl, sizeof(kChildUnl), "s%d_unlocked", childNum);
			prefs.setInt(scenIniKey(tag, kChildUnl), 1);
		}
	}
	prefs.write();

	res.valid = true;
	res.uiName = target->uiName;
	res.title = target->title;
	res.faction = chosenSide;
	res.completionSeconds = runSecs;
	res.completionFormatted = formatTimeMmSs(runSecs);
	res.parSeconds = parSecs;
	res.parFormatted = target->parTimeFormatted;
	res.underPar = underPar;
	res.newBestTime = newBest;
	res.firstCompletion = !wasCompletedBefore;
	res.unlockedNewUnit = (!wasCompletedBefore && !target->unitUnlockObject.empty());
	res.unlockedUnitObject = target->unitUnlockObject;
	res.unlockedUnitFaction = target->unitUnlockFaction.empty() ? "Soviet" : target->unitUnlockFaction;
	res.unlockedUnitTitle = target->unitUnlockTitle;
	res.parBonus = parBonus;
	res.difficultyBonus = diffBonus;
	res.efficiency = efficiency;
	res.totalBonus = totalBonus;
	res.emergencyFund = newFund;

	g_lastScenarioPostGame[tag] = res;
	const ScenarioProgress after = scenarioState(testFile);
	const bool nowMainlineDone = (after.mainlineTotalCount > 0 && after.mainlineCompletedCount >= after.mainlineTotalCount);
	const bool nowAllDone = (after.totalScenarios > 0 && after.completedCount >= after.totalScenarios);
	res.justCompletedMainline = (!wasMainlineDone && nowMainlineDone);
	res.justCompletedAll = (!wasAllDone && nowAllDone);
	g_lastScenarioPostGame[tag] = res;

	return res;
}

int takeEmergencyFund(bool testFile)
{
	const int amount = std::min(scenarioState(testFile).emergencyFund, scenarioCatalog().maxRedAlertDeposit);
	AsciiString prefName;
	if (amount <= 0 || !profilePrefFile(testFile, prefName))
		return 0;
	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	const std::string key = scenIniKey(profileTag(current.empty() ? DEFAULT_PROFILE : current), "fund").str();
	prefs.setInt(key.c_str(), prefs.getInt(key.c_str(), 0) - amount);
	return prefs.write() ? amount : 0;
}

bool markScenarioMilestoneSeen(const char *milestone, bool testFile)
{
	if (!milestone || !*milestone)
		return false;
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const std::string low = Sage::lowerCase(trimAscii(milestone));
	if (low == "intro")
		prefs.setInt(scenIniKey(tag, "intro_seen"), 1);
	else if (low == "mainline")
		prefs.setInt(scenIniKey(tag, "mainline_seen"), 1);
	else if (low == "all")
		prefs.setInt(scenIniKey(tag, "all_seen"), 1);
	else
		return false;
	return prefs.write() != FALSE;
}

bool resetScenarioState(bool unlockAll, bool testFile)
{
	AsciiString prefName;
	if (!profilePrefFile(testFile, prefName))
		return false;

	UserPreferences prefs;
	prefs.load(prefName);
	std::vector<std::string> list;
	std::string current;
	readProfilesFromPrefs(prefs, list, current);
	if (list.empty())
	{
		list.push_back(DEFAULT_PROFILE);
		current = DEFAULT_PROFILE;
	}
	writeProfilesToPrefs(prefs, list, current);
	const std::string tag = profileTag(current);

	const std::string prefix = tag + "_raucc_";
	for (auto it = prefs.begin(); it != prefs.end();)
	{
		if (strncmp(it->first.str(), prefix.c_str(), prefix.size()) == 0)
			it = prefs.erase(it);
		else
			++it;
	}

	if (unlockAll)
	{
		const ScenarioCatalog &cat = scenarioCatalog();
		for (const ScenarioItem &sc : cat.scenarios)
		{
			char kUnl[32];
			snprintf(kUnl, sizeof(kUnl), "s%d_unlocked", sc.number);
			prefs.setInt(scenIniKey(tag, kUnl), 1);
		}
	}

	g_lastScenarioPostGame.erase(tag);
	return prefs.write() != FALSE;
}

void startCredits()
{
	buildCreditsData();
	g_credits.active = true;
	g_credits.offset = g_credits.scrollDown ? (CREDITS_STAGE_H + g_credits.totalHeight - CREDITS_INITIAL_OFFSET) : CREDITS_INITIAL_OFFSET;
	wrapCreditsOffset();
	g_credits.lastTickMs = GetTickCount();
}

void stopCredits()
{
	g_credits.active = false;
}

void scrollCredits(float deltaStageUnits)
{
	if (!g_credits.built)
		buildCreditsData();
	g_credits.offset += deltaStageUnits;
	wrapCreditsOffset();
}

CreditsInfo creditsState()
{
	if (!g_credits.built)
		buildCreditsData();
	CreditsInfo info;
	info.active = g_credits.active;
	info.offset = g_credits.offset;
	info.totalHeight = g_credits.totalHeight;
	info.lineCount = static_cast<int>(g_credits.lines.size());
	info.speed = g_credits.speed;
	info.scrollDown = g_credits.scrollDown;
	return info;
}

void drawCredits(RA3AptCanvas &canvas, float x0, float y0, float x1, float y1, uint32_t color)
{
	if (x1 <= x0 || y1 <= y0 || (color >> 24) == 0)
		return;
	if (!g_credits.built)
		buildCreditsData();

	const unsigned nowMs = GetTickCount();
	if (g_credits.active)
	{
		unsigned dtMs = g_credits.lastTickMs ? (nowMs - g_credits.lastTickMs) : 0;
		if (dtMs > 100)
			dtMs = 100;
		const float delta = (static_cast<float>(dtMs) * 0.001f) * g_credits.speed;
		g_credits.offset += g_credits.scrollDown ? -delta : delta;
		wrapCreditsOffset();
	}
	g_credits.lastTickMs = nowMs;

	const float scale = (y1 - y0) / CREDITS_STAGE_H;
	if (scale <= 0.01f)
		return;
	const float midX = (x0 + x1) * 0.5f;
	const float colGap = 10.0f * scale;

	for (const CreditLine &cl : g_credits.lines)
	{
		if (cl.blank)
			continue;
		const float stageY = CREDITS_STAGE_H + cl.y - g_credits.offset;
		const float py0 = y0 + stageY * scale;
		const float py1 = py0 + cl.h * scale * 1.25f;
		if (py1 < y0 || py0 > y1)
			continue;
		const uint32_t c = multiplyArgb(cl.color, color);
		if ((c >> 24) == 0)
			continue;
		const float pxSize = cl.size * scale;
		if (cl.twoColumn)
		{
			canvas.text(cl.text, cl.font, pxSize, c, x0, py0, midX - colGap, py1, 1, false, 1);
			canvas.text(cl.rightText, cl.font, pxSize, c, midX + colGap, py0, x1, py1, 0, false, 1);
		}
		else
		{
			canvas.text(cl.text, cl.font, pxSize, c, x0, py0, x1, py1, 2, false, 1);
		}
	}
}

std::vector<MovieSubtitle> timedSubtitles(const std::string &textKey)
{
	std::vector<MovieSubtitle> out;
	bool found = false;
	const std::string raw = translateKeyUtf8(textKey, &found);
	if (!found)
		return out;
	size_t at = raw.compare(0, 1, "*") == 0 ? 1 : 0;
	while (at < raw.size())
	{
		MovieSubtitle part;
		double length = 0.0;
		if (raw[at] == '[')
		{
			const size_t close = raw.find(']', at);
			if (close == std::string::npos)
				break;
			const std::string times = raw.substr(at + 1, close - at - 1);
			const size_t colon = times.find(':');
			part.startTime = std::max(0.0, atof(times.c_str()));
			if (colon != std::string::npos)
				length = std::max(0.0, atof(times.c_str() + colon + 1));
			at = close + 1;
		}
		const size_t next = std::min(raw.find('[', at), raw.size());
		part.text = trimAscii(raw.substr(at, next - at).c_str());
		at = next;
		// (a few have no length)
		part.endTime = part.startTime + (length > 0.0 ? length : 4.0);
		if (!part.text.empty())
			out.push_back(std::move(part));
	}
	return out;
}

std::vector<MovieSubtitle> movieSubtitles(const char *movieName)
{
	std::vector<MovieSubtitle> out;
	if (!movieName || !*movieName || !TheGameText)
		return out;

	std::string upper = trimAscii(movieName);
	if (upper.size() > 4 && _stricmp(upper.c_str() + upper.size() - 4, ".vp6") == 0)
		upper.erase(upper.size() - 4);
	for (char &c : upper)
		c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
	if (upper.empty())
		return out;

	// (0x983350, 0xB18C00) SUBTITLE:<film>, and SUBTITLE:<film>_01 on, up to the first there is none of
	for (int idx = 0; idx < 100; ++idx)
	{
		std::string key = "SUBTITLE:" + upper;
		if (idx > 0)
		{
			char number[8];
			snprintf(number, sizeof(number), "_%02d", idx);
			key += number;
		}
		bool found = false;
		translateKeyUtf8(key, &found);
		if (!found && idx > 0)
			break;
		if (!found)
			continue;
		for (MovieSubtitle &part : timedSubtitles(key))
			out.push_back(std::move(part));
	}
	return out;
}

PostGameUIConfig postGameUIConfig()
{
	// RA3 1.12 0x00A97250 / 0x00AA6A10 & Uprising 1.0 0x00AA8550 / 0x00AB95F0 (UIComponentPostGame 0xE9D43F6C, E1 + E2)
	PostGameUIConfig cfg;
	const Sage::XmlView comp = findUIComponent("UIComponentPostGame");
	if (comp.valid())
	{
		if (const Sage::Asset *a = comp.ref("AlliesFactionImage"))
			cfg.alliesImage = a->instanceName();
		if (const Sage::Asset *a = comp.ref("SovietFactionImage"))
			cfg.sovietImage = a->instanceName();
		if (const Sage::Asset *a = comp.ref("JapanFactionImage"))
			cfg.japanImage = a->instanceName();
		if (const Sage::Asset *a = comp.ref("YurikoFactionImage"))
			cfg.yurikoImage = a->instanceName();
		if (const Sage::Asset *a = comp.ref("DefaultImage"))
			cfg.defaultImage = a->instanceName();
		for (const Sage::XmlView &item : comp.list("PostGameStat"))
		{
			PostGameStatDef d;
			const char *en = item.enumName("StatType");
			d.type = en ? en : "";
			d.label = item.string("StatLabel");
			if (!d.type.empty() && !d.label.empty())
				cfg.stats.push_back(std::move(d));
		}
	}
	if (cfg.stats.empty())
	{
		static const struct { const char *type; const char *label; } RETAIL_POSTGAME_STATS[16] = {
			{"SessionLength", "APT:PostGameSessionLength"},
			{"StructuresCreated", "APT:PostGameStructuresCreated"},
			{"StructuresLost", "APT:PostGameStructuresLost"},
			{"StructuresDestroyed", "APT:PostGameStructuresDestroyed"},
			{"StructuresCaptured", "APT:PostGameStructuresCaptured"},
			{"StructuresSold", "APT:PostGameStructuresSold"},
			{"UnitsCreated", "APT:PostGameUnitsCreated"},
			{"UnitsLost", "APT:PostGameUnitsLost"},
			{"UnitsKilled", "APT:PostGameUnitsKilled"},
			{"UnitKillDeathRatio", "APT:PostGameUnitKillDeathRatio"},
			{"AvgIncomePerMinute", "APT:PostGameAvgIncomePerMinute"},
			{"ResourcesGathered", "APT:PostGameResourcesGathered"},
			{"EfficiencyRatio", "APT:PostGameEfficiencyRatio"},
			{"EnemyStructuresInfiltrated", "APT:PostGameEnemyStructuresInfiltrated"},
			{"UnitAbilitiesUsed", "APT:PostGameUnitAbilitiesUsed"},
			{"CommanderPowersUsed", "APT:PostGameCommanderPowersUsed"},
		};
		for (const auto &s : RETAIL_POSTGAME_STATS)
		{
			PostGameStatDef d;
			d.type = s.type;
			d.label = s.label;
			cfg.stats.push_back(std::move(d));
		}
	}
	return cfg;
}

} // namespace RA3Profile
