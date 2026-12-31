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
// RA3CampaignData5.cpp -- CustomSageEngine (rules 4, Phase 5): Red Alert 3 (1.12)
// IntelDB (0x1F9865CE) and MissionHotSpotSettings (0xBD468ACC) binary asset
// loader + MissionHotSpotWaypointMarker (0x4E3620 / 0x4F5F50 / 0x4F5E30)
// lifecycle in scripted missions.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageTextCase.h"
#include "Common/RA3CampaignData5.h"

#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/RA3Profile.h"
#include "Common/RA3Tutorial.h"
#include "Common/RandomValue.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageXmlView.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/Snapshot.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace RA3CampaignData5
{

namespace
{

struct CampaignDataCache
{
	bool loaded = false;
	bool intelLoaded = false;
	std::vector<IntelDBEntrySpec> intelEntries;
	std::vector<std::string> intelCategories;
	std::map<std::string, size_t> intelByEntryLower;
	std::set<std::string> unlockedIntelLower;

	HotSpotSettingsSpec hotSpot;
	std::map<std::string, ObjectID> hotSpotMarkers;
};

CampaignDataCache g_cache;
ActiveCampaignMission g_activeMission;
bool g_pendingRestartMission = false;
bool g_victoryRecorded = false;
UnsignedInt g_campaignFlagBits[8] = {0};
std::set<std::string> g_campaignFlagNames;
bool g_summaryCaptured = false;
std::set<std::string> g_missionScriptIntelLower;
std::set<std::string> g_missionGatheredIntelLower;
std::vector<MissionIntelSummary> g_missionGatheredIntel;

const std::vector<IntelDBEntrySpec> kEmptyIntelEntries;
const std::vector<std::string> kEmptyIntelCategories;
const HotSpotSettingsSpec kEmptyHotSpotSettings;

std::string resolveRefAssetName(SageAssetManager *mgr, const Sage::XmlView &v, const char *fieldName, const char *fallbackType)
{
	if (const Sage::Asset *ref = v.ref(fieldName))
	{
		if (ref->instanceName() && *ref->instanceName())
			return ref->instanceName();
	}
	const uint32_t refId = v.id(fieldName);
	if (refId != 0 && mgr)
	{
		if (fallbackType && *fallbackType)
		{
			if (const Sage::Asset *found = mgr->find(Sage::hash(fallbackType), refId))
				if (found->instanceName() && *found->instanceName())
					return found->instanceName();
		}
		static const char *const kTexTypes[] = {
			"Texture", "OnDemandTexture", "PackedTextureImage", "OnDemandTextureImage", "GameObject"
		};
		for (size_t i = 0; i < sizeof(kTexTypes) / sizeof(kTexTypes[0]); ++i)
		{
			if (const Sage::Asset *found = mgr->find(Sage::hash(kTexTypes[i]), refId))
				if (found->instanceName() && *found->instanceName())
					return found->instanceName();
		}
	}
	return std::string();
}

const ThingTemplate *findWaypointMarkerTemplate(const std::string &rawName)
{
	if (rawName.empty() || !TheThingFactory)
		return nullptr;
	if (const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(rawName.c_str()), FALSE))
		return tt;
	const std::string pref = Sage::objectName(rawName);
	if (const ThingTemplate *tt = TheThingFactory->findTemplate(AsciiString(pref.c_str()), FALSE))
		return tt;
	for (const ThingTemplate *it = TheThingFactory->firstTemplate(); it; it = it->friend_getNextTemplate())
	{
		if (it->getName().compareNoCase(rawName.c_str()) == 0 || it->getName().compareNoCase(pref.c_str()) == 0)
			return it;
	}
	return nullptr;
}

void ensureLoaded()
{
	if (!campaignData5On())
		return;
	if (g_cache.loaded)
		return;
	loadFromDatabase();
}

} // namespace

Bool campaignData5On()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only)
		return FALSE;
	if (!Sage::tiberiumGame() && !RA3Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CAMPAIGN_DATA_P5_OLD");
	if (old && old[0] == '1')
		return FALSE;
	return TRUE;
}

Bool campaignMissionR3On()
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || (!RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumCampaignMissionsOn()))
		return FALSE;
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CAMPAIGN_MISSION_R3_OLD");
	if (old && old[0] == '1')
		return FALSE;
	return TRUE;
}

void loadFromDatabase()
{
	g_cache.loaded = false;
	g_cache.intelLoaded = false;
	g_cache.intelEntries.clear();
	g_cache.intelCategories.clear();
	g_cache.intelByEntryLower.clear();
	g_cache.hotSpot = HotSpotSettingsSpec();

	if (!campaignData5On())
		return;

	SageAssetManager *mgr = TheSageAssetManager ? TheSageAssetManager : SageAssetManager::active();
	if (!mgr)
		return;

	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout(mgr->game());
	if (!layout)
		return;

	const Sage::AssetDatabase &db = mgr->database();

	// 1. IntelDB (0x1F9865CE, CnC3IntelDB: 110 IntelDBEntry records)
	std::set<std::string> seenCats;
	Sage::AssetDatabase &mutableDb = mgr->database();
	for (const Sage::Asset *listed : db.all(Sage::hash("IntelDB")))
	{
		const Sage::Asset *a = mutableDb.find(listed->typeId, listed->instanceId);
		if (!a || !mutableDb.ensureData(a) || !a->data || a->size == 0)
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (!v.valid())
			continue;
		g_cache.intelLoaded = true;
		const std::vector<Sage::XmlView> entries = v.list("IntelDBEntry");
		for (size_t i = 0; i < entries.size(); ++i)
		{
			const Sage::XmlView &ev = entries[i];
			IntelDBEntrySpec spec;
			spec.categoryId = ev.string("CategoryId");
			spec.entryId = ev.string("EntryId");
			spec.textureId = ev.string("TextureId");
			if (spec.entryId.empty())
				continue;
			const std::string lowKey = Sage::lowerCase(spec.entryId.c_str());
			const size_t idx = g_cache.intelEntries.size();
			g_cache.intelEntries.push_back(spec);
			if (g_cache.intelByEntryLower.find(lowKey) == g_cache.intelByEntryLower.end())
				g_cache.intelByEntryLower[lowKey] = idx;
			if (!spec.categoryId.empty() && seenCats.insert(Sage::lowerCase(spec.categoryId.c_str())).second)
				g_cache.intelCategories.push_back(spec.categoryId);
		}
	}

	// 2. MissionHotSpotSettings (0xBD468ACC, 0x4D9020 -> dword_CD8D04)
	for (const Sage::Asset *a : db.all(Sage::hash("MissionHotSpotSettings")))
	{
		if (!a || !a->data || a->size == 0)
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (!v.valid())
			continue;
		HotSpotSettingsSpec hs;
		hs.loaded = true;
		hs.instanceName = a->instanceName() ? a->instanceName() : "MissionHotSpotSettings";
		hs.waypointMarker = resolveRefAssetName(mgr, v, "WaypointMarker", "GameObject");
		if (hs.waypointMarker.empty() && v.id("WaypointMarker") == Sage::instanceHash("MissionHotSpotWaypointMarker"))
			hs.waypointMarker = "MissionHotSpotWaypointMarker";

		const Sage::XmlView dt = v.child("DecalTemplate");
		if (dt.valid())
		{
			const std::vector<Sage::XmlView> comps = dt.list("Component");
			for (size_t i = 0; i < comps.size(); ++i)
			{
				const Sage::XmlView &cv = comps[i];
				HotSpotDecalComponentSpec c;
				c.texture = resolveRefAssetName(mgr, cv, "Texture", "Texture");
				c.texture2 = resolveRefAssetName(mgr, cv, "Texture2", "Texture");
				c.style = cv.integer("Style", 0);
				const char *en = cv.enumName("Style");
				c.styleName = en ? en : "";
				c.opacityMin = cv.real("OpacityMin", 1.0f);
				c.opacityMax = cv.real("OpacityMax", 1.0f);
				c.opacityPulsesPerSec = cv.real("OpacityPulsesPerSecond", 0.0f);
				c.rotationMin = cv.real("RotationMin", 0.0f);
				c.rotationMax = cv.real("RotationMax", 0.0f);
				c.rotationDegPerSec = cv.real("RotationDegreesPerSecond", 0.0f);
				c.minRadius = cv.real("MinRadius", 0.0f);
				c.maxRadius = cv.real("MaxRadius", 0.0f);
				c.radiusPulsesPerSec = cv.real("RadiusPulsesPerSecond", 0.0f);
				c.posOffsetMin = cv.real("PositionOffsetMin", 0.0f);
				c.posOffsetMax = cv.real("PositionOffsetMax", 0.0f);
				c.posOffsetPulsesPerSec = cv.real("PositionOffsetPulsesPerSecond", 0.0f);
				const Sage::XmlView col = cv.child("Color");
				if (col.valid())
				{
					c.r = col.real("R", 1.0f);
					c.g = col.real("G", 1.0f);
					c.b = col.real("B", 1.0f);
				}
				hs.components.push_back(c);
			}
		}
		g_cache.hotSpot = hs;
	}

	g_cache.loaded = true;
}

void reset()
{
	clearHotSpotMarkers(false);
	g_cache.unlockedIntelLower.clear();
}

SummaryStats summaryStats()
{
	SummaryStats st;
	if (!campaignData5On())
		return st;
	ensureLoaded();
	if (g_cache.intelLoaded)
		++st.loadedAssetTypes;
	if (g_cache.hotSpot.loaded)
		++st.loadedAssetTypes;
	st.intelEntries = static_cast<int>(g_cache.intelEntries.size());
	st.intelCategories = static_cast<int>(g_cache.intelCategories.size());
	st.unlockedIntelEntries = static_cast<int>(g_cache.unlockedIntelLower.size());
	st.hotSpotComponents = static_cast<int>(g_cache.hotSpot.components.size());

	int liveMarkers = 0;
	if (TheGameLogic)
	{
		for (std::map<std::string, ObjectID>::const_iterator it = g_cache.hotSpotMarkers.begin();
		     it != g_cache.hotSpotMarkers.end(); ++it)
		{
			if (it->second != INVALID_ID)
			{
				if (Object *o = TheGameLogic->findObjectByID(it->second))
					if (!o->isEffectivelyDead() && !o->isDestroyed())
						++liveMarkers;
			}
		}
	}
	st.activeHotSpotMarkers = liveMarkers;
	return st;
}

const std::vector<IntelDBEntrySpec> &intelEntries()
{
	if (!campaignData5On())
		return kEmptyIntelEntries;
	ensureLoaded();
	return g_cache.intelEntries;
}

const std::vector<std::string> &intelCategories()
{
	if (!campaignData5On())
		return kEmptyIntelCategories;
	ensureLoaded();
	return g_cache.intelCategories;
}

const IntelDBEntrySpec *findIntelEntry(const char *entryId)
{
	if (!campaignData5On() || !entryId || !*entryId)
		return nullptr;
	ensureLoaded();
	const std::string rawLow = Sage::lowerCase(entryId);
	std::map<std::string, size_t>::const_iterator it = g_cache.intelByEntryLower.find(rawLow);
	if (it != g_cache.intelByEntryLower.end() && it->second < g_cache.intelEntries.size())
		return &g_cache.intelEntries[it->second];
	if (Sage::kwCampaignMissionsOn() || RA3Profile::tiberiumCampaignUiActive())
	{
		// KW 1.02 0x005391E5 -> 0x0057B2A6 -> 0x00588F7B (E1): ADD_TO_INTELL_DATABASE passes "<CategoryId>-<EntryId>".
		const char *dash = strchr(entryId, '-');
		if (dash && dash > entryId && dash[1] != '\0')
		{
			const std::string catPart(entryId, static_cast<size_t>(dash - entryId));
			const std::string entPart(dash + 1);
			for (size_t i = 0; i < g_cache.intelEntries.size(); ++i)
			{
				if (_stricmp(g_cache.intelEntries[i].categoryId.c_str(), catPart.c_str()) == 0 &&
				    _stricmp(g_cache.intelEntries[i].entryId.c_str(), entPart.c_str()) == 0)
					return &g_cache.intelEntries[i];
			}
			std::map<std::string, size_t>::const_iterator eit = g_cache.intelByEntryLower.find(Sage::lowerCase(entPart));
			if (eit != g_cache.intelByEntryLower.end() && eit->second < g_cache.intelEntries.size())
				return &g_cache.intelEntries[eit->second];
		}

		std::string norm = rawLow;
		if (norm.compare(0, 4, "idb:") == 0)
			norm.erase(0, 4);
		const size_t sep = norm.find_last_of("/\\");
		if (sep != std::string::npos && sep + 1 < norm.size())
		{
			const std::string catPart = norm.substr(0, sep);
			const std::string entPart = norm.substr(sep + 1);
			for (size_t i = 0; i < g_cache.intelEntries.size(); ++i)
			{
				const IntelDBEntrySpec &e = g_cache.intelEntries[i];
				if (_stricmp(e.entryId.c_str(), entPart.c_str()) == 0 &&
				    (catPart.empty() || _stricmp(e.categoryId.c_str(), catPart.c_str()) == 0))
					return &e;
			}
			it = g_cache.intelByEntryLower.find(entPart);
			if (it != g_cache.intelByEntryLower.end() && it->second < g_cache.intelEntries.size())
				return &g_cache.intelEntries[it->second];
		}
		for (size_t i = 0; i < g_cache.intelEntries.size(); ++i)
		{
			const IntelDBEntrySpec &e = g_cache.intelEntries[i];
			if (!e.categoryId.empty())
			{
				const std::string joined = Sage::lowerCase((e.categoryId + "_" + e.entryId).c_str());
				if (joined == norm)
					return &e;
			}
		}
	}
	return nullptr;
}

int countIntelEntriesInCategory(const char *categoryId)
{
	if (!campaignData5On() || !categoryId || !*categoryId)
		return 0;
	ensureLoaded();
	int count = 0;
	for (size_t i = 0; i < g_cache.intelEntries.size(); ++i)
	{
		if (_stricmp(g_cache.intelEntries[i].categoryId.c_str(), categoryId) == 0)
			++count;
	}
	return count;
}

bool unlockIntelEntry(const char *entryId)
{
	const IntelDBEntrySpec *found = findIntelEntry(entryId);
	if (!found)
		return false;
	g_cache.unlockedIntelLower.insert(Sage::lowerCase(found->entryId.c_str()));
	return true;
}

bool isIntelEntryUnlocked(const char *entryId)
{
	if (!campaignData5On() || !entryId || !*entryId)
		return false;
	if (g_cache.unlockedIntelLower.count(Sage::lowerCase(entryId)) != 0)
		return true;
	if (Sage::kwCampaignMissionsOn() && strchr(entryId, '-') != nullptr)
	{
		const IntelDBEntrySpec *found = findIntelEntry(entryId);
		if (found)
			return g_cache.unlockedIntelLower.count(Sage::lowerCase(found->entryId)) != 0;
	}
	return false;
}

void clearUnlockedIntel()
{
	g_cache.unlockedIntelLower.clear();
}

const HotSpotSettingsSpec &hotSpotSettings()
{
	if (!campaignData5On())
		return kEmptyHotSpotSettings;
	ensureLoaded();
	return g_cache.hotSpot;
}

const char *waypointMarkerTemplateName()
{
	if (!campaignData5On())
		return "";
	ensureLoaded();
	return g_cache.hotSpot.waypointMarker.c_str();
}

// IDA 0x4E3620 / 0x4F5F50 / 0x4F5E30: MissionHotSpotManager spawns MissionHotSpotSettings.WaypointMarker
// when a hotspot is visible and linked to a waypoint, and destroys it when hidden or unlinked.
ObjectID syncHotSpotMarker(const char *hotSpotId, bool visible, bool hasPos, const Coord3D &pos,
                           ObjectID linkedObjId, bool allowWithoutMapScripts)
{
	if (!hotSpotId || !*hotSpotId)
		return INVALID_ID;
	const std::string key = Sage::lowerCase(hotSpotId);
	const bool enabled = (campaignData5On() != FALSE) && (RA3Scripts::hasRA3Scripts() != FALSE || allowWithoutMapScripts);
	const bool wantMarker = enabled && visible && hasPos && (linkedObjId == INVALID_ID);

	std::map<std::string, ObjectID>::iterator it = g_cache.hotSpotMarkers.find(key);
	Object *existing = (it != g_cache.hotSpotMarkers.end() && it->second != INVALID_ID && TheGameLogic)
		? TheGameLogic->findObjectByID(it->second)
		: nullptr;
	if (existing && (existing->isEffectivelyDead() || existing->isDestroyed()))
		existing = nullptr;

	if (!wantMarker)
	{
		if (existing && TheGameLogic)
			TheGameLogic->destroyObject(existing);
		if (it != g_cache.hotSpotMarkers.end())
			g_cache.hotSpotMarkers.erase(it);
		return INVALID_ID;
	}

	ensureLoaded();
	if (g_cache.hotSpot.waypointMarker.empty() || !TheThingFactory || !ThePlayerList || !TheGameLogic)
		return INVALID_ID;

	Coord3D worldPos = pos;
	if (TheTerrainLogic)
		worldPos.z = TheTerrainLogic->getGroundHeight(worldPos.x, worldPos.y);

	if (existing)
	{
		existing->setPosition(&worldPos);
		return existing->getID();
	}

	const ThingTemplate *markerTmpl = findWaypointMarkerTemplate(g_cache.hotSpot.waypointMarker);
	if (!markerTmpl)
		return INVALID_ID;

	Player *neutral = ThePlayerList->getNeutralPlayer();
	Team *team = neutral ? neutral->getDefaultTeam() : nullptr;
	if (!team && ThePlayerList->getLocalPlayer())
		team = ThePlayerList->getLocalPlayer()->getDefaultTeam();
	if (!team)
		return INVALID_ID;

	Object *created = TheThingFactory->newObject(markerTmpl, team);
	if (!created)
		return INVALID_ID;
	created->setPosition(&worldPos);
	g_cache.hotSpotMarkers[key] = created->getID();
	return created->getID();
}

ObjectID hotSpotMarkerObject(const char *hotSpotId)
{
	if (!campaignData5On() || !hotSpotId || !*hotSpotId || !TheGameLogic)
		return INVALID_ID;
	std::map<std::string, ObjectID>::const_iterator it = g_cache.hotSpotMarkers.find(Sage::lowerCase(hotSpotId));
	if (it == g_cache.hotSpotMarkers.end() || it->second == INVALID_ID)
		return INVALID_ID;
	Object *o = TheGameLogic->findObjectByID(it->second);
	if (!o || o->isEffectivelyDead() || o->isDestroyed())
		return INVALID_ID;
	return o->getID();
}

void clearHotSpotMarkers(bool destroyLiveObjects)
{
	if (destroyLiveObjects && TheGameLogic)
	{
		for (std::map<std::string, ObjectID>::const_iterator it = g_cache.hotSpotMarkers.begin();
		     it != g_cache.hotSpotMarkers.end(); ++it)
		{
			if (it->second != INVALID_ID)
			{
				if (Object *o = TheGameLogic->findObjectByID(it->second))
					if (!o->isDestroyed())
						TheGameLogic->destroyObject(o);
			}
		}
	}
	g_cache.hotSpotMarkers.clear();
}

namespace
{

std::string normalizeCampaignSide(const char *s)
{
	const std::string low = Sage::lowerCase(s);
	if (low == "soviet" || low == "soviets" || low == "factionsoviet")
		return "Soviet";
	if (low == "allies" || low == "allied" || low == "factionallies")
		return "Allies";
	if (low == "japan" || low == "empire" || low == "factionjapan")
		return "Japan";
	if (low == "yuriko" || low == "factionyuriko")
		return "Yuriko";
	if (low == "gdi" || low == "factiongdi")
		return "GDI";
	if (low == "nod" || low == "factionnod")
		return "NOD";
	if (low == "alien" || low == "aliens" || low == "scrin" || low == "factionalien")
		return "Alien";
	if (low == "tutorial" || low == "bootcamp")
		return "Tutorial";
	return s ? std::string(s) : (Sage::tiberiumGame() ? std::string("NOD") : std::string("Soviet"));
}

std::string normalizeCampaignDiff(const char *s, GameDifficulty &outEngineDiff)
{
	const std::string low = Sage::lowerCase(s);
	if (low == "easy" || low == "0")
	{
		outEngineDiff = DIFFICULTY_EASY;
		return "easy";
	}
	if (low == "hard" || low == "brutal" || low == "2" || low == "3")
	{
		outEngineDiff = DIFFICULTY_HARD;
		return "hard";
	}
	outEngineDiff = DIFFICULTY_NORMAL;
	return "medium";
}

std::string resolveCampaignMapPath(const std::string &rawMap)
{
	if (rawMap.empty())
		return std::string();
	std::string norm = rawMap;
	for (size_t i = 0; i < norm.size(); ++i)
	{
		if (norm[i] == '/')
			norm[i] = '\\';
	}
	while (!norm.empty() && norm[0] == '\\')
		norm.erase(norm.begin());

	std::vector<std::string> candidates;
	if (norm.size() > 4 && _stricmp(norm.c_str() + norm.size() - 4, ".map") == 0)
	{
		candidates.push_back(norm);
	}
	else
	{
		candidates.push_back(norm + ".map");
		const size_t slash = norm.find_last_of('\\');
		const std::string stem = (slash != std::string::npos) ? norm.substr(slash + 1) : norm;
		if (!stem.empty())
		{
			candidates.push_back(norm + "\\" + stem + ".map");
			candidates.push_back("data\\maps\\official\\" + stem + "\\" + stem + ".map");
		}
	}

	for (size_t i = 0; i < candidates.size(); ++i)
	{
		const std::string &cand = candidates[i];
		if (!TheFileSystem || TheFileSystem->doesFileExist(cand.c_str()))
			return cand;
		const std::string low = Sage::lowerCase(cand.c_str());
		if (TheFileSystem->doesFileExist(low.c_str()))
			return low;
	}
	return std::string();
}

} // namespace

bool startMission(const char *faction, int mission1Based, const char *difficulty, AsciiString &why,
                  const char *commanderOverride)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_CAMPAIGN_MISSION_R3_OLD");
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || (old && old[0] == '1'))
	{
		why = "campaign mission launcher disabled";
		return false;
	}
	if (!TheGameLogic || TheGameLogic->isInGame() || !TheMessageStream || !TheWritableGlobalData)
	{
		why = "a game is going on";
		return false;
	}

	const std::string wantSide = normalizeCampaignSide(faction);
	const std::vector<RA3Profile::CampaignFaction> all = RA3Profile::campaigns();
	const RA3Profile::CampaignFaction *chosenFaction = nullptr;
	for (size_t i = 0; i < all.size(); ++i)
	{
		if (_stricmp(all[i].faction.c_str(), wantSide.c_str()) == 0)
		{
			chosenFaction = &all[i];
			break;
		}
	}
	if (!chosenFaction || chosenFaction->missions.empty())
	{
		why.format("no campaign faction %s", wantSide.c_str());
		return false;
	}
	if (mission1Based < 1 || mission1Based > static_cast<int>(chosenFaction->missions.size()))
	{
		why.format("no mission %d for %s", mission1Based, wantSide.c_str());
		return false;
	}

	const RA3Profile::CampaignMission &cm = chosenFaction->missions[static_cast<size_t>(mission1Based - 1)];
	const std::string resolved = resolveCampaignMapPath(cm.mapName);
	if (resolved.empty())
	{
		why.format("missing campaign map %s", cm.mapName.c_str());
		return false;
	}

	GameDifficulty engineDiff = DIFFICULTY_NORMAL;
	const std::string diffName = normalizeCampaignDiff(difficulty, engineDiff);

	RA3Tutorial::beginMission(0);
	if (Sage::tiberiumCampaignMissionsOn())
	{
		const bool inUiTest = TheGlobalData && !TheGlobalData->m_ra3UI.isEmpty();
		RA3Profile::syncCc3IntelUnlocks(inUiTest);
	}

	g_missionScriptIntelLower.clear();
	g_missionGatheredIntelLower.clear();
	g_missionGatheredIntel.clear();
	g_summaryCaptured = false;

	g_activeMission = ActiveCampaignMission();
	g_activeMission.active = true;
	g_activeMission.wasCampaign = false;
	g_activeMission.lastWon = false;
	g_activeMission.faction = chosenFaction->faction;
	g_activeMission.missionId = cm.id;
	g_activeMission.mission = mission1Based;
	g_activeMission.missionCount = static_cast<int>(chosenFaction->missions.size());
	g_activeMission.difficulty = diffName;
	g_activeMission.mapName = resolved;
	g_activeMission.displayNameKey = cm.displayNameKey;
	g_activeMission.displayName = cm.displayName;
	g_activeMission.loadScreenImage = cm.loadScreenImage;
	g_activeMission.loadScreenText = cm.loadScreenText;
	if (RA3Profile::kwCampaignUiActive())
	{
		g_activeMission.victoryMovieFiles = cm.victoryMovieFiles;
		const bool inUiTest = TheGlobalData && !TheGlobalData->m_ra3UI.isEmpty();
		const RA3Profile::CampaignProgress preSt = RA3Profile::campaignState(inUiTest);
		g_activeMission.wasFrontierMission = cm.id.empty() || (preSt.completedMedals.find(cm.id) == preSt.completedMedals.end());
	}
	if (!cm.commanders.empty())
	{
		size_t chosenIdx = 0;
		bool matched = false;
		if (commanderOverride && *commanderOverride)
		{
			char *endPtr = nullptr;
			const long oneBased = strtol(commanderOverride, &endPtr, 10);
			if (endPtr && *endPtr == '\0' && oneBased >= 1 && static_cast<size_t>(oneBased) <= cm.commanders.size())
			{
				chosenIdx = static_cast<size_t>(oneBased - 1);
				matched = true;
			}
			else
			{
				for (size_t ci = 0; ci < cm.commanders.size(); ++ci)
				{
					const RA3Profile::CampaignCommander &cc = cm.commanders[ci];
					if (_stricmp(cc.portrait.c_str(), commanderOverride) == 0 ||
					    _stricmp(cc.personality.c_str(), commanderOverride) == 0 ||
					    _stricmp(cc.name.c_str(), commanderOverride) == 0)
					{
						chosenIdx = ci;
						matched = true;
						break;
					}
				}
			}
		}
		g_activeMission.commanderPortrait = cm.commanders[chosenIdx].portrait;
		g_activeMission.commanderPersonality = cm.commanders[chosenIdx].personality;
		if (commanderOverride && *commanderOverride)
		{
			if (matched && chosenIdx > 0)
			{
				g_activeMission.commanderOverridePersonality = cm.commanders[chosenIdx].personality;
			}
			else if (!matched)
			{
				g_activeMission.commanderPersonality = commanderOverride;
				g_activeMission.commanderOverridePersonality = commanderOverride;
				static const struct { const char *key; const char *portrait; } KNOWN[] = {
					{"giles", "Giles"}, {"alliedsquadronleader", "Giles"},
					{"warren", "Warren"}, {"alliedfirstassault", "Warren"},
					{"lissette", "Lissette"}, {"alliedspecialforces", "Lissette"},
					{"oleg", "Oleg"}, {"sovietheavyarmor", "Oleg"},
					{"moskvin", "Moskvin"}, {"sovietshockspecialist", "Moskvin"},
					{"zhana", "Zhana"}, {"sovietairmarshall", "Zhana"},
					{"shinzo", "Shinzo"}, {"japanambushdivision", "Shinzo"},
					{"kenji", "Kenji"}, {"japanmechawarfare", "Kenji"},
					{"naomi", "Naomi"}, {"japanfleetcommand", "Naomi"}
				};
				const std::string low = Sage::lowerCase(commanderOverride);
				for (const auto &k : KNOWN)
				{
					if (low.find(k.key) != std::string::npos)
					{
						g_activeMission.commanderPortrait = k.portrait;
						break;
					}
				}
			}
		}
	}
	else if (commanderOverride && *commanderOverride)
	{
		g_activeMission.commanderPersonality = commanderOverride;
		g_activeMission.commanderOverridePersonality = commanderOverride;
	}
	g_victoryRecorded = false;

	TheWritableGlobalData->m_mapName = resolved.c_str();
	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;
	const UnsignedInt seed = GetTickCount();
	InitRandom(seed);

	RA3Game::noteStartPending();
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	msg->appendIntegerArgument(GAME_SINGLE_PLAYER);
	msg->appendIntegerArgument(engineDiff);
	msg->appendIntegerArgument(0);
	if (!TheGlobalData->m_noFpsLimit)
		msg->appendIntegerArgument(LOGICFRAMES_PER_SECOND);
	fprintf(stderr, "[ra3campaign] starting %s mission %d (%s) on %s\n",
	        g_activeMission.faction.c_str(), mission1Based, diffName.c_str(), resolved.c_str());
	fflush(stderr);
	return true;
}

/// the mission being played, in a saved game: read before the map is, whose scripts and players ask for it
class CampaignMissionSnapshot : public Snapshot
{
protected:
	virtual void crc( Xfer *xfer ) override { }
	virtual void xfer( Xfer *xfer ) override
	{
		XferVersion version = 2;
		xfer->xferVersion( &version, 2 );
		ActiveCampaignMission &m = g_activeMission;
		xfer->xferBool( &m.active );
		if (!m.active)
			return;
		xfer->xferInt( &m.mission );
		xfer->xferInt( &m.missionCount );
		for (std::string *s : { &m.faction, &m.difficulty, &m.mapName, &m.displayNameKey, &m.displayName, &m.commanderPortrait,
				&m.commanderPersonality, &m.commanderOverridePersonality })
		{
			AsciiString text = s->c_str();
			xfer->xferAsciiString( &text );
			*s = text.str();
		}
		if (version >= 2)
		{
			AsciiString midText = m.missionId.c_str();
			xfer->xferAsciiString( &midText );
			m.missionId = midText.str();
			for (size_t wi = 0; wi < sizeof(g_campaignFlagBits) / sizeof(g_campaignFlagBits[0]); ++wi)
				xfer->xferUnsignedInt( &g_campaignFlagBits[wi] );
			Int nameCount = static_cast<Int>(g_campaignFlagNames.size());
			xfer->xferInt( &nameCount );
			if (xfer->getXferMode() == XFER_LOAD)
			{
				g_campaignFlagNames.clear();
				for (Int ni = 0; ni < nameCount && ni < 512; ++ni)
				{
					AsciiString fn;
					xfer->xferAsciiString( &fn );
					if (fn.isNotEmpty())
						g_campaignFlagNames.insert(fn.str());
				}
			}
			else
			{
				for (const std::string &fnStr : g_campaignFlagNames)
				{
					AsciiString fn = fnStr.c_str();
					xfer->xferAsciiString( &fn );
				}
			}
		}
		if (xfer->getXferMode() == XFER_LOAD)
		{
			m.wasCampaign = false;
			m.lastWon = false;
			m.useAlternateFinale = false;
			g_victoryRecorded = false;
		}
	}
	virtual void loadPostProcess() override { }
};

Snapshot *missionSnapshot()
{
	static CampaignMissionSnapshot s_snapshot;
	return &s_snapshot;
}

bool restartMission(AsciiString &why)
{
	if (!g_activeMission.active || g_activeMission.mission < 1)
	{
		why = "not in a campaign mission";
		return false;
	}
	if (!TheGameLogic || !TheGameLogic->isInGame() || !TheMessageStream)
	{
		why = "not in a game";
		return false;
	}
	g_pendingRestartMission = true;
	RA3Game::noteStartPending(true);
	TheMessageStream->appendMessage(GameMessage::MSG_CLEAR_GAME_DATA);
	return true;
}

void registerMissionScriptIntel(const char *rawEntry)
{
	if (!RA3Profile::kwCampaignUiActive() || !rawEntry || !*rawEntry)
		return;
	if (const IntelDBEntrySpec *found = findIntelEntry(rawEntry))
		g_missionScriptIntelLower.insert(Sage::lowerCase(found->entryId.c_str()));
	else
		g_missionScriptIntelLower.insert(Sage::lowerCase(rawEntry));
}

void recordMissionIntelGathered(const char *rawEntry)
{
	if (!rawEntry || !*rawEntry)
		return;
	recordMissionIntelUnlock(rawEntry);
	if (!RA3Profile::kwCampaignUiActive())
		return;
	const bool inUiTest = TheGlobalData && !TheGlobalData->m_ra3UI.isEmpty();
	if (const IntelDBEntrySpec *found = findIntelEntry(rawEntry))
	{
		RA3Profile::persistCc3IntelUnlock(found->entryId.c_str(), inUiTest);
		const std::string low = Sage::lowerCase(found->entryId.c_str());
		g_missionScriptIntelLower.insert(low);
		if (g_missionGatheredIntelLower.insert(low).second)
		{
			MissionIntelSummary item;
			item.categoryId = found->categoryId;
			item.entryId = found->entryId;
			g_missionGatheredIntel.push_back(item);
		}
	}
	else
	{
		const std::string low = Sage::lowerCase(rawEntry);
		g_missionScriptIntelLower.insert(low);
		if (g_missionGatheredIntelLower.insert(low).second)
		{
			MissionIntelSummary item;
			const char *sep = strrchr(rawEntry, '/');
			if (!sep)
				sep = strrchr(rawEntry, '\\');
			if (sep && sep[1])
			{
				item.categoryId.assign(rawEntry, static_cast<size_t>(sep - rawEntry));
				item.entryId = sep + 1;
			}
			else
			{
				item.entryId = rawEntry;
			}
			g_missionGatheredIntel.push_back(item);
		}
	}
}

void capturePreResetSummary()
{
	if (!RA3Profile::kwCampaignUiActive() || !g_activeMission.active || g_summaryCaptured)
		return;
	g_summaryCaptured = true;
	g_activeMission.lastObjectives.clear();
	bool secondaryOk = true;
	for (const RA3Tutorial::Objective &ob : RA3Tutorial::state().objectives)
	{
		MissionObjectiveSummary item;
		item.id = ob.id;
		item.title = ob.title;
		item.description = ob.description;
		item.bonus = ob.bonus;
		item.status = static_cast<int>(ob.status);
		item.ordinal = ob.ordinal;
		g_activeMission.lastObjectives.push_back(item);
		if (ob.bonus && ob.status != RA3Tutorial::OBJECTIVE_COMPLETED)
			secondaryOk = false;
	}
	g_activeMission.lastSecondaryComplete = secondaryOk;
	g_activeMission.lastGatheredIntel = g_missionGatheredIntel;
	int missed = 0;
	for (const std::string &scriptKey : g_missionScriptIntelLower)
	{
		if (g_missionGatheredIntelLower.count(scriptKey) == 0)
			++missed;
	}
	g_activeMission.lastMissedIntelCount = missed;
	g_activeMission.lastNewIntelComplete = (missed == 0);
}

void notifyMissionVictory()
{
	if (!g_activeMission.active || g_victoryRecorded)
		return;
	g_victoryRecorded = true;
	g_activeMission.lastWon = true;
	g_activeMission.lastDefeated = false;
	if (Sage::tiberiumCampaignMissionsOn())
		g_activeMission.useAlternateFinale = testCampaignFlag(0, "Use_Alternate_Campaign_Finale");
	const bool inUiTest = TheGlobalData && !TheGlobalData->m_ra3UI.isEmpty();
	const bool kwUi = RA3Profile::kwCampaignUiActive();
	bool prevAllDone = false;
	if (kwUi)
	{
		capturePreResetSummary();
		const RA3Profile::CampaignProgress preSt = RA3Profile::campaignState(inUiTest);
		for (const RA3Profile::CampaignFaction &cf : RA3Profile::campaigns())
		{
			if (_stricmp(cf.faction.c_str(), g_activeMission.faction.c_str()) != 0 || cf.missions.empty())
				continue;
			prevAllDone = true;
			for (const RA3Profile::CampaignMission &cm : cf.missions)
			{
				if (cm.id.empty() || preSt.completedMedals.find(cm.id) == preSt.completedMedals.end())
				{
					prevAllDone = false;
					break;
				}
			}
			break;
		}
	}
	const int nextMission = (g_activeMission.mission < g_activeMission.missionCount)
		? (g_activeMission.mission + 1)
		: g_activeMission.mission;
	RA3Profile::setCampaignState(
		g_activeMission.faction.c_str(),
		nextMission,
		g_activeMission.difficulty.c_str(),
		1,
		false,
		inUiTest);
	if (RA3Profile::tiberiumCampaignUiActive())
	{
		RA3Profile::recordMissionCompletion(
			g_activeMission.faction.c_str(),
			g_activeMission.mission,
			g_activeMission.missionId.empty() ? nullptr : g_activeMission.missionId.c_str(),
			g_activeMission.difficulty.c_str(),
			inUiTest,
			kwUi && g_activeMission.lastSecondaryComplete,
			kwUi && g_activeMission.lastNewIntelComplete);
	}
	if (kwUi)
	{
		bool afterAllDone = false;
		const RA3Profile::CampaignProgress postSt = RA3Profile::campaignState(inUiTest);
		for (const RA3Profile::CampaignFaction &cf : RA3Profile::campaigns())
		{
			if (_stricmp(cf.faction.c_str(), g_activeMission.faction.c_str()) != 0 || cf.missions.empty())
				continue;
			afterAllDone = true;
			for (const RA3Profile::CampaignMission &cm : cf.missions)
			{
				if (cm.id.empty() || postSt.completedMedals.find(cm.id) == postSt.completedMedals.end())
				{
					afterAllDone = false;
					break;
				}
			}
			break;
		}
		if (!prevAllDone && afterAllDone)
		{
			g_activeMission.justCompletedCampaign = true;
			g_activeMission.wonLastAvailMission = false;
		}
		else
		{
			g_activeMission.wonLastAvailMission = g_activeMission.wasFrontierMission;
		}
	}
}

void update()
{
	if (!g_activeMission.active)
	{
		if (g_pendingRestartMission && TheGameLogic && !TheGameLogic->isInGame() && !TheGameLogic->isLoadingMap())
		{
			g_pendingRestartMission = false;
			const std::string fac = g_activeMission.faction;
			const int mis = g_activeMission.mission;
			const std::string diff = g_activeMission.difficulty;
			const std::string cmdr = g_activeMission.commanderOverridePersonality;
			AsciiString why;
			startMission(fac.c_str(), mis, diff.c_str(), why, cmdr.empty() ? nullptr : cmdr.c_str());
		}
		return;
	}

	if (!g_victoryRecorded && TheGameLogic && TheGameLogic->isInGame())
	{
		const char *sres = RA3Scripts::scriptVictoryResult();
		if ((sres && strcmp(sres, "victory") == 0) ||
		    (TheVictoryConditions && TheVictoryConditions->isLocalAlliedVictory()))
		{
			notifyMissionVictory();
		}
		else if (RA3Profile::kwCampaignUiActive() && !g_activeMission.lastDefeated &&
		         ((sres && strcmp(sres, "defeat") == 0) ||
		          (TheVictoryConditions && (TheVictoryConditions->isLocalAlliedDefeat() || TheVictoryConditions->isLocalDefeat()))))
		{
			g_activeMission.lastDefeated = true;
		}
	}
}

void onGameReset()
{
	clearHotSpotMarkers(false);
	g_cache.unlockedIntelLower.clear();
	g_missionScriptIntelLower.clear();
	g_missionGatheredIntelLower.clear();
	g_missionGatheredIntel.clear();
	g_summaryCaptured = false;
	if (g_activeMission.active)
	{
		g_activeMission.active = false;
		if (!g_pendingRestartMission)
			g_activeMission.wasCampaign = true;
		g_victoryRecorded = false;
	}
}

void clearReturnToMenu()
{
	g_activeMission.wasCampaign = false;
	g_activeMission.lastWon = false;
	g_activeMission.useAlternateFinale = false;
	g_activeMission.lastDefeated = false;
	g_activeMission.wasFrontierMission = false;
	g_activeMission.wonLastAvailMission = false;
	g_activeMission.justCompletedCampaign = false;
	g_activeMission.lastSecondaryComplete = false;
	g_activeMission.lastNewIntelComplete = false;
	g_activeMission.lastMissedIntelCount = 0;
	g_activeMission.victoryMovieFiles.clear();
	g_activeMission.lastObjectives.clear();
	g_activeMission.lastGatheredIntel.clear();
	g_activeMission.lastUnlockedIntel.clear();
}

bool isMissionActive()
{
	return g_activeMission.active;
}

const ActiveCampaignMission &activeMission()
{
	return g_activeMission;
}

// CC3 1.9 / KW 1.02 MissionObjectiveList (0x6CDDC801) -> MissionObjectiveTag (0x9E866109, 1-based indices "1".."N")
int loadMapMissionObjectives(SageAssetManager *mapMgr)
{
	if (!Sage::tiberiumCampaignMissionsOn())
		return 0;
	SageAssetManager *mgr = mapMgr ? mapMgr : SageAssetManager::mapManager();
	if (!mgr)
		return 0;
	Sage::ScopedGame sg(mgr->game());
	const Sage::XmlLayout *layout = Sage::structLayout(mgr->game());
	if (!layout)
		return 0;
	Sage::AssetDatabase &db = mgr->database();
	const std::vector<const Sage::Asset *> lists = db.all(Sage::hash("MissionObjectiveList"));
	if (lists.empty())
		return 0;

	int defined = 0;
	for (size_t li = 0; li < lists.size(); ++li)
	{
		const Sage::Asset *listed = lists[li];
		const Sage::Asset *a = listed ? db.find(listed->typeId, listed->instanceId) : nullptr;
		if (!a || !db.ensureData(a) || !a->data || a->size == 0)
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		if (!v.valid())
			continue;
		const std::vector<Sage::XmlView> tags = v.list("MissionObjectiveTag");
		if (tags.empty())
			continue;
		if (!RA3Tutorial::isActive())
			RA3Tutorial::setActive(true, 0);
		for (size_t ti = 0; ti < tags.size(); ++ti)
		{
			const Sage::XmlView &tv = tags[ti];
			const std::string idStr = std::to_string(ti + 1);
			const std::string scriptKey = tv.string("Script");
			const std::string descKey = tv.string("Description");
			const bool isBonus = tv.boolean("IsBonusObjective", false);
			bool initialActive = !scriptKey.empty() || !descKey.empty();
			if (initialActive && Sage::kwCampaignMissionsOn())
			{
				// KW 1.02 36-byte MissionObjectiveTag adds Faction at +16 (empty on cm_*/tutorial, 'GDI'/'NOD'/'Alien' on metagameworld*).
				const std::string facFilter = tv.string("Faction");
				if (!facFilter.empty() && !g_activeMission.faction.empty() &&
				    _stricmp(facFilter.c_str(), g_activeMission.faction.c_str()) != 0)
					initialActive = false;
			}
			// Retail MapMissionObjectives reader (CC3 0x004EAC00 / KW 0x00508DE1) initializes objectives active; empty spacer slots stay hidden.
			RA3Tutorial::defineObjective(
				idStr.c_str(),
				scriptKey.c_str(),
				descKey.c_str(),
				"Attack",
				isBonus,
				initialActive);
			++defined;
		}
	}
	if (defined > 0)
	{
		fprintf(stderr, "[cc3objectives] loaded %d MissionObjectiveTag entries from map stream\n", defined);
		fflush(stderr);
	}
	return defined;
}

void captureMissionEndObjectives()
{
	if (!Sage::tiberiumCampaignMissionsOn() || !g_activeMission.active || g_summaryCaptured)
		return;
	g_activeMission.lastObjectives.clear();
	const RA3Tutorial::State &st = RA3Tutorial::state();
	for (size_t i = 0; i < st.objectives.size(); ++i)
	{
		const RA3Tutorial::Objective &obj = st.objectives[i];
		if (obj.title.empty() && obj.description.empty())
			continue;
		if (obj.status == RA3Tutorial::OBJECTIVE_HIDDEN)
			continue;
		MissionEndObjectiveSummary sum;
		sum.id = obj.id;
		sum.title = obj.title;
		sum.description = obj.description;
		sum.bonus = obj.bonus;
		sum.status = static_cast<int>(obj.status);
		sum.ordinal = obj.ordinal;
		g_activeMission.lastObjectives.push_back(std::move(sum));
	}
}

// IDA 0x00556AD0 -> 0x004DAF50, 0x00556EA0 -> 0x004D7640 (CampaignFlag bitset in CampaignManager)
void setCampaignFlag(int bitIndex, const char *flagName, bool value)
{
	if (bitIndex >= 0 && bitIndex < static_cast<int>(sizeof(g_campaignFlagBits) * 8))
	{
		const size_t word = static_cast<size_t>(bitIndex >> 5);
		const UnsignedInt mask = (1u << (bitIndex & 31));
		if (value)
			g_campaignFlagBits[word] |= mask;
		else
			g_campaignFlagBits[word] &= ~mask;
	}
	if (flagName && *flagName)
	{
		const std::string low = Sage::lowerCase(flagName);
		if (value)
			g_campaignFlagNames.insert(low);
		else
			g_campaignFlagNames.erase(low);
	}
}

bool testCampaignFlag(int bitIndex, const char *flagName)
{
	if (bitIndex >= 0 && bitIndex < static_cast<int>(sizeof(g_campaignFlagBits) * 8))
	{
		const size_t word = static_cast<size_t>(bitIndex >> 5);
		const UnsignedInt mask = (1u << (bitIndex & 31));
		if ((g_campaignFlagBits[word] & mask) != 0)
			return true;
	}
	if (flagName && *flagName)
	{
		if (g_campaignFlagNames.count(Sage::lowerCase(flagName)) != 0)
			return true;
	}
	return false;
}

void clearCampaignFlags()
{
	std::memset(g_campaignFlagBits, 0, sizeof(g_campaignFlagBits));
	g_campaignFlagNames.clear();
}

bool recordMissionIntelUnlock(const char *entryId)
{
	if (!entryId || !*entryId)
		return false;
	const IntelDBEntrySpec *found = findIntelEntry(entryId);
	if (!found)
		return false;
	const bool wasUnlocked = isIntelEntryUnlocked(found->entryId.c_str());
	unlockIntelEntry(found->entryId.c_str());
	const bool inUiTest = TheGlobalData && !TheGlobalData->m_ra3UI.isEmpty();
	if (RA3Profile::tiberiumCampaignUiActive())
		RA3Profile::persistCc3IntelUnlock(found->entryId.c_str(), inUiTest);
	if (g_activeMission.active)
	{
		const bool alreadyRecorded = std::any_of(
			g_activeMission.lastUnlockedIntel.begin(),
			g_activeMission.lastUnlockedIntel.end(),
			[&](const std::string &s) { return _stricmp(s.c_str(), found->entryId.c_str()) == 0; });
		if (!alreadyRecorded)
			g_activeMission.lastUnlockedIntel.push_back(found->entryId);
	}
	if (!wasUnlocked && TheGameLogic && TheGameLogic->getFrame() > 3)
		RA3Tutorial::pushNewIntelPopup(found->entryId.c_str());
	return true;
}

} // namespace RA3CampaignData5
