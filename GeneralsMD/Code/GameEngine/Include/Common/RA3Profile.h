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
// RA3Profile.h -- CustomSageEngine (Red Alert 3, Front-End Profiles, Career Stats,
// Video Archive & Credits):
//   - User profile management & persistence (RA3Profiles.ini / RA3ProfilesTest.ini)
//   - Per-profile persistent career statistics (UIComponentCareerStats)
//   - Campaign movie archive catalogue (UIComponentMovieArchive + VideoEventList)
//   - Credits parser, scroll timer, and APT surface renderer (Credits:RA3Credits)
// ---------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <map>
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
	std::map<std::string, std::string> sides;	///< Per-side formatted values (including CC3 3 / KW 9 factions)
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

// --- Post-Game Statistics Configuration (UIComponentPostGame, 0xE9D43F6C) ---
struct PostGameStatDef
{
	std::string type;			///< PostGameStatType enum name ("SessionLength", ...)
	std::string label;			///< CSF key ("APT:PostGameSessionLength", ...)
};

struct PostGameUIConfig
{
	std::string alliesImage = "FactionIconAllies";
	std::string sovietImage = "FactionIconSoviet";
	std::string japanImage = "FactionIconJapan";
	std::string yurikoImage = "FactionIconYuriko";
	std::string defaultImage = "FactionIconRandom";
	std::vector<PostGameStatDef> stats;
};

PostGameUIConfig postGameUIConfig();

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
/// (0x608240, 0x6081D0) the parts of a film's text, "*[start:length]text[start:length]text...": seconds
std::vector<MovieSubtitle> timedSubtitles(const std::string &textKey);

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
	std::string introMovieName;				///< "SFS01" / CC3/KW IntroMovieName
	std::vector<std::string> introMovieFiles;	///< resolved VP6 base names
	std::string titleKey;					///< CC3/KW Title key
	std::string title;						///< translated Title
	std::string briefingTextKey;			///< CC3/KW BriefingText key
	std::string briefingText;				///< translated BriefingText
	std::string briefingMovie;				///< CC3/KW BriefingMovie
	std::vector<std::string> briefingMovieFiles;
	bool briefingMovieFullScreen = false;
	std::string victoryMovieName;			///< CC3/KW VictoryMovieName
	std::vector<std::string> victoryMovieFiles;
	std::string loadScreenImage;			///< CC3/KW LoadScreenImage
	std::string loadScreenTextKey;			///< CC3/KW LoadScreenText
	std::string loadScreenText;				///< translated LoadScreenText
	int towIndex = 0;						///< 1-based TheaterOfWar index
	int towMissionIndex = 0;				///< 1-based mission index inside its TheaterOfWar
	bool requiredToCompleteTow = true;
	std::vector<int> prerequisites;			///< 0-based TOW mission indices (-1: none)
	std::vector<CampaignCommander> commanders;
};

struct CampaignTow
{
	std::string id;							///< "GDI_1", "NOD_1", "KW_1", ...
	int index = 0;							///< 1-based TOW index
	std::string displayNameKey;				///< "ToWName:GDI_1", "ToWName:Act_1"
	std::string displayName;				///< translated UTF-8
	std::string aptTow;						///< "TowGdi_1", "TowNod_1", "TowAlien_1"
	int autoStartMission = -1;				///< 0-based auto-start mission index, or -1
	std::string selectionMusic;
	std::string summaryMusic;
	std::vector<int> missionIndices;		///< 1-based indices into CampaignFaction::missions
};

struct CampaignFaction
{
	std::string faction;					///< "Soviet", "Allies", "Japan", "Yuriko" (or "GDI", "NOD", "Alien", "Tutorial")
	std::string displayNameKey;				///< "Side:Soviet", "Side:Allies", "Side:Japan", "APT:YURIKOSHORTNAME"
	std::string displayName;				///< translated UTF-8
	std::string finalMovieName;
	std::vector<std::string> finalMovieFiles;
	std::string alternateFinalMovieName;
	std::vector<std::string> alternateFinalMovieFiles;
	bool forceSinglePlayer = false;			///< Uprising: skips co-commander overview screen
	std::vector<CampaignTow> tows;			///< CC3 / KW Theater of War acts
	std::vector<CampaignMission> missions;	///< 9 chapters in RA3; 4 Soviet / 3 Allies / 3 Japan / 3 Yuriko in Uprising; 17/17/4 in CC3; 13 in KW
};

struct CampaignProgress
{
	std::string profile;
	std::string faction = "Soviet";			///< "Soviet", "Allies", "Japan", "Yuriko", "GDI", "NOD", "Alien"
	int mission = 1;						///< 1..maxMissions
	std::string difficulty = "medium";		///< "easy", "medium", "hard"
	int sovietMission = 1;
	int alliesMission = 1;
	int japanMission = 1;
	int yurikoMission = 1;
	int gdiMission = 1;
	int nodMission = 1;
	int alienMission = 1;
	int sovietUnlocked = 9;
	int alliesUnlocked = 9;
	int japanUnlocked = 9;
	int yurikoUnlocked = 3;
	int gdiUnlocked = 17;
	int nodUnlocked = 17;
	int alienUnlocked = 4;
	bool hasContinue = false;
	int launchCount = 0;
	std::string lastLaunchedFaction;
	int lastLaunchedMission = 0;
	std::string lastLaunchedDifficulty;
	std::map<std::string, int> completedMedals;
	std::map<std::string, bool> playedMissions;
	std::map<std::string, bool> completedRibbon1;
	std::map<std::string, bool> completedRibbon2;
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

bool cc3CampaignUiActive();
bool kwCampaignUiActive();
bool tiberiumCampaignUiActive();
bool isChineseSimplifiedTerritory();
void syncCc3IntelUnlocks(bool testFile = false);
bool persistCc3IntelUnlock(const char *entryId, bool testFile = false);
std::vector<CampaignFaction> campaigns();
CampaignProgress campaignState(bool testFile = false);
bool setCampaignState(const char *faction, int mission, const char *difficulty, int hasContinue, bool markLaunched,
                      bool testFile = false);
bool recordMissionCompletion(const char *faction, int mission, const char *missionId, const char *difficulty,
                             bool testFile = false, bool ribbon1 = false, bool ribbon2 = false);
bool resetSideCampaignProgress(const char *faction = nullptr, bool testFile = false);
std::vector<CampaignSave> campaignSaves(bool testFile = false);
bool saveCampaignSlot(const char *name, const char *faction, int mission, const char *difficulty, bool testFile = false);
bool deleteCampaignSave(const char *idOrName, bool testFile = false);

// --- Uprising Commander's Challenge (ScenarioManagerData) ---
struct ScenarioMapStartPos
{
	int index = 0;		///< 1-based start position index (Player_1_Start ..)
	float x = 0.5f;		///< 0..1 from left of map extent
	float y = 0.5f;		///< 0..1 from top of map extent
};

struct ScenarioEnemyInfo
{
	std::string faction;		///< "Soviet", "Allies", "Japan"
	std::string personality;	///< AIPersonalityDefinition instance name
	std::string portrait;		///< PackedTextureImage / OnDemandTextureImage name ("Hill", "Vera", "Takara", ...)
	std::string difficulty;		///< enum name ("EASY", "MEDIUM", "HARD", "BRUTAL")
	int team = 0;
	int startPosition = 1;
	uint32_t color = 0;
};

struct ScenarioItem
{
	int number = 0;								///< 1..50 parsed from UiName ("Scenario_01" -> 1)
	uint32_t id = 0;							///< ScenarioTemplate.id hash
	std::string uiName;							///< "Scenario_01" .. "Scenario_50"
	std::string titleKey;
	std::string title;
	std::string shortTitleKey;
	std::string shortTitle;
	std::string descriptionKey;
	std::string description;
	std::string mapName;
	std::string mapPreview;						///< "file:data\maps\official\...\*_art.tga"
	int playerStartPosition = 1;
	int playerTeam = 1;
	uint32_t playerColor = 0;
	float parTimeSeconds = 0.0f;
	std::string parTimeFormatted;				///< "MM:SS"
	int parTimeScoreBonus = 0;
	int difficultyScoreBonus = 0;
	float maxEfficiencyMultiplier = 1.0f;
	std::string unitUnlockObject;				///< GameObject name ("AlliedScoutInfantry", ...)
	std::string unitUnlockFaction;				///< "Soviet", "Allies", "Japan"
	std::string unitUnlockTitle;
	std::string unitUnlockType;
	std::string unitUnlockDesc;
	std::string unitUnlockImage;				///< PackedTextureImage button icon
	bool isStartingScenario = false;
	bool isCriticalPath = false;
	bool useRandomCrates = false;
	std::vector<std::string> unlocksUiNames;	///< child Scenario_XX unlocked on completion
	std::vector<ScenarioEnemyInfo> enemies;
	std::vector<ScenarioMapStartPos> mapStarts;
};

struct ScenarioUnlockUnit
{
	std::string faction;						///< "Soviet", "Allies", "Japan"
	int index = 0;								///< 1-based slot index within faction
	std::string objectName;						///< GameObject name ("SovietAntiInfantryInfantry", ...)
	std::string titleKey;
	std::string title;
	std::string typeKey;
	std::string typeDescription;
	std::string descriptionKey;
	std::string description;
	std::string image;							///< PackedTextureImage button icon
	std::string unlockedByUiName;				///< empty if starter unit, else "Scenario_01" .. "Scenario_50"
	std::string unlockedByTitle;				///< translated scenario title or default starter label
	int unlockedByNumber = 0;					///< 0 if starter unit, else 1..50
};

struct ScenarioCatalog
{
	std::string introMovie;						///< "FFS01"
	std::string criticalPathMovie;				///< "FFS02"
	std::string fullCompletionMovie;			///< "CHWINFS"
	int maxRedAlertDeposit = 50000;
	std::string playerIconSoviet = "Scenario_Soviet";
	std::string playerIconAllies = "Scenario_Allied";
	std::string playerIconJapan = "Scenario_Japan";
	std::vector<ScenarioItem> scenarios;		///< 50 items sorted 1..50
	std::vector<ScenarioUnlockUnit> units;		///< 75 items in XML order
};

struct ScenarioRunRecord
{
	std::string uiName;
	bool unlocked = false;
	bool revealed = false;						///< unlocked, completed, or child of an unlocked/completed challenge
	bool completed = false;
	bool underPar = false;
	int bestTimeSeconds = 0;					///< 0 if not completed
	std::string bestTimeFormatted;				///< "" if not completed, else "MM:SS"
	std::string bestFaction;
};

struct ScenarioPostGameResult
{
	bool valid = false;
	std::string uiName;
	std::string title;
	std::string faction;
	int completionSeconds = 0;
	std::string completionFormatted;
	int parSeconds = 0;
	std::string parFormatted;
	bool underPar = false;
	bool newBestTime = false;
	bool firstCompletion = false;
	bool unlockedNewUnit = false;
	std::string unlockedUnitObject;
	std::string unlockedUnitFaction;
	std::string unlockedUnitTitle;
	bool justCompletedMainline = false;
	bool justCompletedAll = false;
	int parBonus = 0;
	int difficultyBonus = 0;
	float efficiency = 1.0f;
	int totalBonus = 0;
	int emergencyFund = 0;
};

struct ScenarioProgress
{
	std::string profile;
	std::string selectedUiName = "Scenario_01";
	std::string preferredFaction = "Soviet";	///< "Soviet", "Allies", "Japan"
	int completedCount = 0;
	int underParCount = 0;
	int mainlineCompletedCount = 0;
	int mainlineTotalCount = 0;
	int totalScenarios = 50;
	int completionPercent = 0;					///< 0..100: a challenge won over its par time counts half (0x4DDD10)
	int totalBestSeconds = 0;
	std::string totalBestTimeFormatted = "00:00:00";
	int emergencyFund = 0;						///< no limit (0x4E9700); maxRedAlertDeposit is what one red alert takes at most
	bool introSeen = false;
	bool mainlineCompleteSeen = false;
	bool allCompleteSeen = false;
	std::vector<ScenarioRunRecord> records;
	std::vector<std::string> unlockedUnits;
	ScenarioPostGameResult lastPostGame;
};

const ScenarioCatalog &scenarioCatalog();
ScenarioProgress scenarioState(bool testFile = false);
bool selectScenario(const char *uiName, const char *preferredFaction = nullptr, bool testFile = false);
/// efficiency: what the player's units destroyed cost / what those he made cost (below 0: 1, a test's); fundTaken: the red
/// alert's money was taken, no reward (0x4E9700, 0x4DD940)
ScenarioPostGameResult completeScenario(const char *uiName, int completionSeconds, const char *faction,
                                        bool testFile = false, float efficiency = -1.0f, bool fundTaken = false);
/// (0x4DAFD0) takes the emergency fund out, at most maxRedAlertDeposit; what it was
int takeEmergencyFund(bool testFile = false);
bool markScenarioMilestoneSeen(const char *milestone, bool testFile = false);
bool resetScenarioState(bool unlockAll = false, bool testFile = false);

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
