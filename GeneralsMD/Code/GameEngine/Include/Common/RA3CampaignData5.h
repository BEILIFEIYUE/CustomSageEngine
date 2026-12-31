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
// RA3CampaignData5.h -- CustomSageEngine (rules 4, Phase 5): Red Alert 3 (1.12)
// campaign & mission hotspot global data assets loaded from the binary
// asset database (completing 245/245 RA3 1.12 asset-type accounting):
//   1. IntelDB (0x1F9865CE, CnC3IntelDB, 110 entries)   [CSE_RA3_CAMPAIGN_DATA_P5_OLD]
//   2. MissionHotSpotSettings (0xBD468ACC, 0x4D9020)    [CSE_RA3_CAMPAIGN_DATA_P5_OLD]
//      + 0x4E3620 / 0x4F5F50 / 0x4F5E30 MissionHotSpotWaypointMarker lifecycle
// ---------------------------------------------------------------------------

#pragma once

#include "Common/GameType.h"

#include <string>
#include <vector>

class AsciiString;
class SageAssetManager;
class Snapshot;

namespace RA3CampaignData5
{

struct IntelDBEntrySpec
{
	std::string categoryId;
	std::string entryId;
	std::string textureId;
};

struct HotSpotDecalComponentSpec
{
	std::string texture;
	std::string texture2;
	std::string styleName;
	int style = 0;
	float opacityMin = 1.0f;
	float opacityMax = 1.0f;
	float opacityPulsesPerSec = 0.0f;
	float rotationMin = 0.0f;
	float rotationMax = 0.0f;
	float rotationDegPerSec = 0.0f;
	float minRadius = 0.0f;
	float maxRadius = 0.0f;
	float radiusPulsesPerSec = 0.0f;
	float posOffsetMin = 0.0f;
	float posOffsetMax = 0.0f;
	float posOffsetPulsesPerSec = 0.0f;
	float r = 1.0f;
	float g = 1.0f;
	float b = 1.0f;
};

struct HotSpotSettingsSpec
{
	bool loaded = false;
	std::string instanceName;
	std::string waypointMarker;
	std::vector<HotSpotDecalComponentSpec> components;
};

struct SummaryStats
{
	int loadedAssetTypes = 0; // out of 2 Phase 5 newly wired PC asset types
	int intelEntries = 0;
	int intelCategories = 0;
	int unlockedIntelEntries = 0;
	int hotSpotComponents = 0;
	int activeHotSpotMarkers = 0;
};

struct MissionObjectiveSummary
{
	std::string id;
	std::string title;
	std::string description;
	bool bonus = false;
	int status = 0;
	int ordinal = 0;
};

using MissionEndObjectiveSummary = MissionObjectiveSummary;

struct MissionIntelSummary
{
	std::string categoryId;
	std::string entryId;
};

struct ActiveCampaignMission
{
	bool active = false;
	bool wasCampaign = false;
	bool lastWon = false;
	bool useAlternateFinale = false;
	bool lastDefeated = false;
	bool wasFrontierMission = false;
	bool wonLastAvailMission = false;
	bool justCompletedCampaign = false;
	bool lastSecondaryComplete = false;
	bool lastNewIntelComplete = false;
	int lastMissedIntelCount = 0;
	std::string faction;
	std::string missionId;
	int mission = 0;
	int missionCount = 0;
	std::string difficulty;
	std::string mapName;
	std::string displayNameKey;
	std::string displayName;
	std::string loadScreenImage;
	std::string loadScreenText;
	std::string commanderPortrait;
	std::string commanderPersonality;
	std::string commanderOverridePersonality;
	std::vector<std::string> victoryMovieFiles;
	std::vector<MissionObjectiveSummary> lastObjectives;
	std::vector<MissionIntelSummary> lastGatheredIntel;
	std::vector<std::string> lastUnlockedIntel;
};

Bool campaignData5On();
Bool campaignMissionR3On();

void loadFromDatabase();
void reset();
void update();
void onGameReset();

SummaryStats summaryStats();

// 3. Single-Player 3D Campaign Mission Launcher & Completion Flow (Route 3, CSE_RA3_CAMPAIGN_MISSION_R3_OLD)
bool startMission(const char *faction, int mission1Based, const char *difficulty, AsciiString &why,
                  const char *commanderOverride = nullptr);
bool restartMission(AsciiString &why);
Snapshot *missionSnapshot();		///< (saved games) which mission is being played
void notifyMissionVictory();
void capturePreResetSummary();
void registerMissionScriptIntel(const char *rawEntry);
void recordMissionIntelGathered(const char *rawEntry);
void clearReturnToMenu();
bool isMissionActive();
const ActiveCampaignMission &activeMission();

// 1. IntelDB (0x1F9865CE)
const std::vector<IntelDBEntrySpec> &intelEntries();
const std::vector<std::string> &intelCategories();
const IntelDBEntrySpec *findIntelEntry(const char *entryId);
int countIntelEntriesInCategory(const char *categoryId);
bool unlockIntelEntry(const char *entryId);
bool isIntelEntryUnlocked(const char *entryId);
void clearUnlockedIntel();

// 2. MissionHotSpotSettings (0xBD468ACC) & MissionHotSpotManager (0x4E3620 / 0x4F5F50 / 0x4F5E30)
const HotSpotSettingsSpec &hotSpotSettings();
const char *waypointMarkerTemplateName();

ObjectID syncHotSpotMarker(const char *hotSpotId, bool visible, bool hasPos, const Coord3D &pos,
                           ObjectID linkedObjId, bool allowWithoutMapScripts = false);
ObjectID hotSpotMarkerObject(const char *hotSpotId);
void clearHotSpotMarkers(bool destroyLiveObjects = true);

// 4. CC3 1.9 MissionObjectiveList (0x6CDDC801), CampaignFlags (0x4D7640 / 0x4DAF50), and in-mission IntelDB unlocks
int loadMapMissionObjectives(SageAssetManager *mapMgr);
void captureMissionEndObjectives();
void setCampaignFlag(int bitIndex, const char *flagName, bool value);
bool testCampaignFlag(int bitIndex, const char *flagName);
void clearCampaignFlags();
bool recordMissionIntelUnlock(const char *entryId);

} // namespace RA3CampaignData5
