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
// RA3CampaignData5.cpp -- OpenCNC (rules 4, Phase 5): Red Alert 3 (1.12)
// IntelDB (0x1F9865CE) and MissionHotSpotSettings (0xBD468ACC) binary asset
// loader + MissionHotSpotWaypointMarker (0x4E3620 / 0x4F5F50 / 0x4F5E30)
// lifecycle in scripted missions.
// ---------------------------------------------------------------------------

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RA3CampaignData5.h"

#include "Common/GlobalData.h"
#include "Common/LogicSwitch.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageObjectImport.h"
#include "Common/SageXmlView.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Scripts.h"
#include "GameLogic/TerrainLogic.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <set>

namespace RA3CampaignData5
{

namespace
{

std::string toLowerAscii(const char *s)
{
	std::string out = s ? s : "";
	for (size_t i = 0; i < out.size(); ++i)
		out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
	return out;
}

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
	if (!TheGlobalData || !TheGlobalData->m_ra3Only || !Pathfinder::ra3Rules4Game())
		return FALSE;
	const char *old = GGC_LOGIC_ENV("GGC_RA3_CAMPAIGN_DATA_P5_OLD");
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
	for (const Sage::Asset *a : db.all(Sage::hash("IntelDB")))
	{
		if (!a || !a->data || a->size == 0)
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
			const std::string lowKey = toLowerAscii(spec.entryId.c_str());
			const size_t idx = g_cache.intelEntries.size();
			g_cache.intelEntries.push_back(spec);
			if (g_cache.intelByEntryLower.find(lowKey) == g_cache.intelByEntryLower.end())
				g_cache.intelByEntryLower[lowKey] = idx;
			if (!spec.categoryId.empty() && seenCats.insert(toLowerAscii(spec.categoryId.c_str())).second)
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
	std::map<std::string, size_t>::const_iterator it = g_cache.intelByEntryLower.find(toLowerAscii(entryId));
	if (it == g_cache.intelByEntryLower.end() || it->second >= g_cache.intelEntries.size())
		return nullptr;
	return &g_cache.intelEntries[it->second];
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
	g_cache.unlockedIntelLower.insert(toLowerAscii(found->entryId.c_str()));
	return true;
}

bool isIntelEntryUnlocked(const char *entryId)
{
	if (!campaignData5On() || !entryId || !*entryId)
		return false;
	return g_cache.unlockedIntelLower.count(toLowerAscii(entryId)) != 0;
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
	const std::string key = toLowerAscii(hotSpotId);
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
	std::map<std::string, ObjectID>::const_iterator it = g_cache.hotSpotMarkers.find(toLowerAscii(hotSpotId));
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

} // namespace RA3CampaignData5
