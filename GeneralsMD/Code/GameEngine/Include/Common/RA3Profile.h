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
// RA3Profile.h -- OpenCNC (Red Alert 3, Front-End Profiles, Career Stats,
// Video Archive & Credits):
//   - User profile management & persistence (RA3Profiles.ini / RA3ProfilesTest.ini)
//   - Per-profile persistent career statistics (UIComponentCareerStats)
//   - Campaign movie archive catalogue (UIComponentMovieArchive + VideoEventList)
//   - Credits parser, scroll timer, and APT surface renderer (Credits:RA3Credits)
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <string>
#include <vector>

class AsciiString;
class RA3AptCanvas;

namespace RA3Profile
{

// --- Profiles ---
std::vector<std::string> profiles(bool testFile = false);
std::string currentProfile(bool testFile = false);
bool addProfile(const char *name, AsciiString &whyKey, bool testFile = false);
bool setCurrentProfile(const char *name, AsciiString &whyKey, bool testFile = false);
bool deleteProfile(const char *name, AsciiString &whyKey, bool testFile = false);

/// Stable ASCII INI prefix tag for a profile name ("player" for default "Player", else "p_<8hex>")
std::string profileTag(const std::string &name);

// --- Career Statistics ---
struct StatRow
{
	std::string labelKey;		///< CSF key ("STAT:TOTAL_MATCHES_PLAYED", ...)
	std::string label;			///< translated UTF-8 text (fallback: labelKey)
	std::string type;			///< "Int", "Float", "Time"
	std::string summary;		///< All factions combined
	std::string soviet;
	std::string allies;
	std::string japan;
};

struct MatchRecord
{
	std::string bucket;			///< "skirmish", "campaign", "unranked", "ranked1v1", "ranked2v2", "clan1v1", "clan2v2"
	std::string side;			///< "Soviet", "Allies", "Japan"
	bool won = false;
	int seconds = 0;
	int structuresBuilt = 0;
	int structuresLost = 0;
	int structuresDestroyed = 0;
	int structuresCaptured = 0;
	int structuresCapturedByEnemy = 0;
	int superWeaponsBuilt = 0;
	int bridgesDestroyed = 0;
	int structuresSold = 0;
	int unitsBuilt = 0;
	int unitsLost = 0;
	int unitsKilled = 0;
	int secondsInLowPower = 0;
	int resourcesGathered = 0;
	int resourcesSpent = 0;
	int formationPreviewUsed = 0;
	int valueOfUnitsLost = 0;
	int valueOfUnitsKilled = 0;
	int friendlyFireIncidents = 0;
	int activatedUnitAbilities = 0;
	int activatedCommanderPowers = 0;
	int structuresInfiltrated = 0;
	bool campaignMission = false;
	int disconnected = 0;
	int desynced = 0;
};

/// viewMode: "overall", "summary", "unranked", "ranked1v1", "ranked2v2", "clan1v1", "clan2v2"
std::vector<StatRow> careerStats(const char *viewMode, bool testFile = false);
bool recordMatch(const MatchRecord &rec, bool testFile = false);

// --- Video Archive ---
struct ArchiveMovie
{
	std::string faction;				///< "Soviet", "Allies", "Japan"
	int index = 0;						///< 1-based index within faction
	int progressLock = 0;
	std::string fileName;				///< ArchivableMovie.FileName ("SFS00a", "AFS01", ...)
	std::vector<std::string> files;		///< Resolved VP6 base names ("SFS00", ...)
	std::string image;					///< OnDemandTextureImage asset name ("SFS01", "AFS01", ...)
	std::string titleKey;				///< "MOVIE:SFS01_NAME"
	std::string descriptionKey;			///< "MOVIE:SFS01_DESC"
	std::string title;					///< translated UTF-8
	std::string description;			///< translated UTF-8
	bool unlocked = true;
};

/// faction: "Soviet", "Allies", "Japan", or nullptr/"" for all factions
std::vector<ArchiveMovie> movieArchive(const char *faction = nullptr);

struct MovieSubtitle
{
	double startTime = 0.0;		///< seconds from movie start
	double endTime = 0.0;		///< startTime + duration
	std::string text;			///< UTF-8 localized line (prefix *[start:duration] stripped)
};
std::vector<MovieSubtitle> movieSubtitles(const char *movieName);

// --- Campaign UI Data & Progress ---
struct CampaignCommander
{
	std::string portrait;		///< PackedTextureImage / OnDemandTextureImage asset name ("Oleg", "Giles", "Shinzo", ...)
	std::string nameKey;		///< CSF key ("PERSONALITY:OLEG", ...)
	std::string name;			///< translated UTF-8
	std::string personality;	///< AIPersonalityDefinition id
	std::string descriptionKey;	///< CSF key ("CommanderDescription:Coop_SovietHeavyArmor", ...)
	std::string description;	///< translated UTF-8
	std::string faction;		///< "Soviet", "Allies", "Japan"
};

struct CampaignMission
{
	std::string id;							///< "Soviets_1", "Allies_1", "Japan_1", ...
	int index = 0;							///< 1-based chapter index (1..9)
	std::string displayNameKey;				///< "MissionName:Soviets_1"
	std::string displayName;				///< translated UTF-8
	std::string shortDisplayNameKey;		///< "MissionName:Soviets_1_Short"
	std::string shortDisplayName;			///< translated UTF-8
	std::string overviewTalkingHead;		///< "SMB01"
	std::vector<std::string> talkingHeadFiles;	///< resolved VP6 base names
	std::string overviewBackground;			///< lowercase APT screen ("s01_global_briefing")
	std::string briefingFLA;				///< lowercase APT screen ("s01_objective_briefing")
	std::string briefingSummaryKey;			///< "BriefingSummary:Soviets_1"
	std::string briefingSummary;			///< translated UTF-8 (empty if key absent in CSF)
	std::string mapName;					///< "data\maps\official\..."
	std::string mapPreview;					///< "file:data\maps\official\...\*.tga"
	std::vector<std::string> objectiveKeys;	///< {"MISSIONOBJ:S01_OBJECTIVE_1", ...}
	std::vector<std::string> objectives;	///< translated UTF-8 objective lines
	std::string introMovieName;				///< "SFS01"
	std::vector<std::string> introMovieFiles;	///< resolved VP6 base names
	std::vector<CampaignCommander> commanders;
};

struct CampaignFaction
{
	std::string faction;					///< "Soviet", "Allies", "Japan"
	std::string displayNameKey;				///< "Side:Soviet", "Side:Allies", "Side:Japan"
	std::string displayName;				///< translated UTF-8
	std::string finalMovieName;
	std::vector<std::string> finalMovieFiles;
	std::vector<CampaignMission> missions;	///< 9 chapters
};

struct CampaignProgress
{
	std::string profile;
	std::string faction = "Soviet";			///< "Soviet", "Allies", "Japan"
	int mission = 1;						///< 1..9
	std::string difficulty = "medium";		///< "easy", "medium", "hard"
	int sovietMission = 1;
	int alliesMission = 1;
	int japanMission = 1;
	int sovietUnlocked = 9;
	int alliesUnlocked = 9;
	int japanUnlocked = 9;
	bool hasContinue = false;
	int launchCount = 0;
	std::string lastLaunchedFaction;
	int lastLaunchedMission = 0;
	std::string lastLaunchedDifficulty;
};

struct CampaignSave
{
	std::string id;
	std::string name;
	std::string faction;
	int mission = 1;
	std::string missionName;
	std::string difficulty;
	std::string time;
	std::string date;
};

std::vector<CampaignFaction> campaigns();
CampaignProgress campaignState(bool testFile = false);
bool setCampaignState(const char *faction, int mission, const char *difficulty, int hasContinue, bool markLaunched,
                      bool testFile = false);
std::vector<CampaignSave> campaignSaves(bool testFile = false);
bool saveCampaignSlot(const char *name, const char *faction, int mission, const char *difficulty, bool testFile = false);
bool deleteCampaignSave(const char *idOrName, bool testFile = false);

// --- Credits ---
struct CreditsInfo
{
	bool active = false;
	float offset = 0.0f;		///< current scroll offset in stage units
	float totalHeight = 0.0f;	///< total credits content height in stage units
	int lineCount = 0;
	float speed = 60.0f;		///< stage units per second
	bool scrollDown = false;
};

void startCredits();
void stopCredits();
void scrollCredits(float deltaStageUnits);
CreditsInfo creditsState();
void drawCredits(RA3AptCanvas &canvas, float x0, float y0, float x1, float y1, uint32_t color);

} // namespace RA3Profile
