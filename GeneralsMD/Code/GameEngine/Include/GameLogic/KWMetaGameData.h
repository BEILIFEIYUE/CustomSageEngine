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
// KWMetaGameData.h -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// isolated static data stores and profile StrikeForce persistence:
//   - MetaGameStaticData:0 (0xCFD7C4BF, 0x004FFEB9 + 60)
//   - TheStrikeForceBuildTemplateStore (0x00BE1028, 0x004DC4F6)
//   - ThePlayerStrikeForceTemplateStoreManager (0x00BE6894, 0x005D41F6, ALAE2STR)
//   - TheMetagameOperationsInfoStore (0x00BE1020, 0x004DC06A)
//   - TheMetaGameMapZoneStore (0x00BE0FD0, 0x004EF22A)
//   - MetaGameUICommonOpCommandSlots & MetaGameUITacticalCommandSlots
// Strictly isolated to Kane's Wrath Global Conquest (Sage::kwMetaGameCoreOn()).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

class SageAssetManager;

namespace KWMetaGame
{

// KW 1.02 FactionType enum (SageXmlLayout_KW.inl ENUM[127] & 0x005E8E8D / 0x005E8EB1)
enum Subfaction : int
{
	SUBFACTION_INVALID = -1,
	SUBFACTION_GDI = 0,
	SUBFACTION_NOD = 1,
	SUBFACTION_ALIEN = 2,
	SUBFACTION_STEEL_TALONS = 3,
	SUBFACTION_BLACK_HAND = 4,
	SUBFACTION_REAPER_17 = 5,
	SUBFACTION_ZOCOM = 6,
	SUBFACTION_MARKED_OF_KANE = 7,
	SUBFACTION_TRAVELER_59 = 8,
	SUBFACTION_COUNT = 9,
	SUBFACTION_NEUTRAL = 9
};

// KW 1.02 parent faction (0x005E8EB1: subfaction % 3)
enum ParentFaction : int
{
	PARENT_FACTION_GDI = 0,
	PARENT_FACTION_NOD = 1,
	PARENT_FACTION_ALIEN = 2,
	PARENT_FACTION_COUNT = 3
};

// KW 1.02 MetaGamePhaseBitflags (0x00513D76 / 0x0051BEC8)
enum MetaGamePhase : int
{
	MG_PHASE_OPERATIONS = 0,
	MG_PHASE_RESOLVE_POWERS = 1,
	MG_PHASE_MOVEMENT = 2,
	MG_PHASE_BATTLE = 3,
	MG_PHASE_UPKEEP = 4,
	MG_PHASE_POST_UPKEEP = 5,
	MG_PHASE_ANY = 6
};

// KW 1.02 GameLogic+296 MetaGame mode (0x005012F4 / 0x0050A162)
enum MetaGameMode : int
{
	METAGAME_MODE_STRATEGIC = 0,
	METAGAME_MODE_TACTICAL_BATTLE = 1,
	METAGAME_MODE_NONE = 2
};

// KW 1.02 MetagameOperationsEnums (-1..92, 0x00514060)
enum MetaGameOpId : int
{
	MGOP_INVALID = -1,
	MGOP_CONSTRUCT_NEW_TIER_1_BASE = 0,
	MGOP_UPGRADE_BASE_TIER_2 = 1,
	MGOP_UPGRADE_BASE_TIER_3 = 2,
	MGOP_UPGRADE_BASE_DEFENSES = 3,
	MGOP_UPGRADE_BASE_EXTRA_POWER = 4,
	MGOP_REPAIR_BASE = 5,
	MGOP_DECOMMISSION_BASE = 6,
	MGOP_DETAILS_BASE = 7,
	MGOP_CONSTRUCT_STRIKE_FORCE_UL = 8,
	MGOP_CONSTRUCT_STRIKE_FORCE_L = 9,
	MGOP_CONSTRUCT_STRIKE_FORCE_M = 10,
	MGOP_CONSTRUCT_STRIKE_FORCE_H = 11,
	MGOP_CONSTRUCT_STRIKE_FORCE_UH = 12,
	MGOP_DECOMMISSION_STRIKE_FORCE = 13,
	MGOP_RESUPPLY_STRIKE_FORCE = 14,
	MGOP_DETAILS_STRIKE_FORCE = 15,
	MGOP_UPGRADE_STRIKE_FORCE = 16,
	MGOP_MOVE_STRIKE_FORCE = 17,
	MGOP_PATROL_STRIKE_FORCE = 18,
	MGOP_INTERCEPT_STRIKE_FORCE = 19,
	MGOP_CONSTRUCT_STRATEGIC_BUILDING = 20,
	MGOP_NAVAL_MOVE = 21,
	MGOP_AIRLIFT = 22,
	MGOP_REQUEST_TO_SELL = 23,
	MGOP_GDI_POWER_ION_BLAST = 24,
	MGOP_GDI_POWER_REFUGEE_AID = 25,
	MGOP_GDI_POWER_SKY_SENTRY = 26,
	MGOP_GDI_POWER_FIREHAWK_RAID = 27,
	MGOP_GDI_POWER_MEDIA_BLITZ = 28,
	MGOP_GDI_POWER_FIRESTORM_GENERATOR = 29,
	MGOP_GDI_POWER_COMMANDO_STRIKE = 30,
	MGOP_GDI_POWER_STATE_OF_EMERGENCY = 31,
	MGOP_GDI_POWER_SPECIAL_FORCES = 32,
	MGOP_GDI_POWER_SONIC_AGITATION = 33,
	MGOP_GDI_POWER_ZOCOM_INFILTRATION = 34,
	MGOP_NOD_POWER_VERTIGO_STRIKE = 35,
	MGOP_NOD_POWER_DOGS_OF_WAR = 36,
	MGOP_NOD_POWER_THE_FURY_OF_NOD = 37,
	MGOP_NOD_POWER_STEALTH_FIELD = 38,
	MGOP_NOD_POWER_BLACK_HAND = 39,
	MGOP_NOD_POWER_MARKED_OF_KANE = 40,
	MGOP_NOD_POWER_KANE_LIVES = 41,
	MGOP_NOD_POWER_FRIENDS_OF_NOD = 42,
	MGOP_NOD_POWER_NUCLEAR_MISSILE = 43,
	MGOP_NOD_POWER_BOOBY_TRAPS = 44,
	MGOP_NOD_POWER_FORCEABLE_EVOLUTION = 45,
	MGOP_NOD_POWER_RAISE_INSURRECTION = 46,
	MGOP_NOD_POWER_SABOTAGE = 47,
	MGOP_NOD_POWER_TRAITOR = 48,
	MGOP_NOD_POWER_DECOY_BASE = 49,
	MGOP_NOD_POWER_GUERRILLA_WARFARE = 50,
	MGOP_SCRIN_POWER_WORMHOLE = 51,
	MGOP_SCRIN_POWER_ION_SUPERSTORM = 52,
	MGOP_SCRIN_POWER_ORBITAL_TRANSPORT = 53,
	MGOP_SCRIN_POWER_PHASE_FIELD = 54,
	MGOP_SCRIN_POWER_DROPSHIP = 55,
	MGOP_SCRIN_POWER_ERADICATE = 56,
	MGOP_SCRIN_POWER_ASSIMILATE_TECHNOLOGY = 57,
	MGOP_SCRIN_POWER_ICHOR_INJECTION = 58,
	MGOP_SCRIN_POWER_ALIEN_PLAGUE = 59,
	MGOP_SCRIN_POWER_INFESTATION = 60,
	MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT = 61,
	MGOP_RANDOM_POWER_WEATHER = 62,
	MGOP_RANDOM_POWER_NOD_SPLINTER_GROUP = 63,
	MGOP_RANDOM_POWER_REFINERY_EXPLOSION = 64,
	MGOP_RANDOM_POWER_COMMAND_INTRIGUES = 65,
	MGOP_RANDOM_POWER_MUTANT_GUERRILLAS = 66,
	MGOP_RANDOM_POWER_MUTANT_ATTACK = 67,
	MGOP_RANDOM_POWER_FAMINE = 68,
	MGOP_RANDOM_POWER_POPULATION_BOOM = 69,
	MGOP_RANDOM_POWER_LOGISTICS_SNAFU = 70,
	MGOP_RANDOM_POWER_CORRUPTION = 71,
	MGOP_RANDOM_POWER_FIELD_REFIT = 72,
	MGOP_RANDOM_POWER_TIBERIUM_EXPOSURE = 73,
	MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_UL = 74,
	MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_L = 75,
	MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_M = 76,
	MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_H = 77,
	MGOP_CONSTRUCT_QUEUED_STRIKEFORCE_UH = 78,
	MGOP_NOD_POWER_NUCLEAR_MISSILE_WARHEAD = 79,
	MGOP_NOD_POWER_TIBERIUM_PRODUCTION_SURGE = 80,
	MGOP_NOD_POWER_DEACTIVATE_STEALTH_FIELD = 81,
	MGOP_CONSTRUCT_QUEUED_STRATEGIC_BUILDING = 82,
	MGOP_CANCEL_PENDING_OPERATION = 83,
	MGOP_GDI_POWER_ION_BLAST_WARHEAD = 84,
	MGOP_WORMHOLE_MOVE = 85,
	MGOP_SCRIN_POWER_PLANETARY_BOMBARDMENT_WARHEAD = 86,
	MGOP_SPECIAL_TRAVEL_POWERS = 87,
	MGOP_PATROL_STRIKE_FORCE_REPEATING = 88,
	MGOP_BUILD_STRIKEFORCE = 89,
	MGOP_SCRIN_POWER_RIFT_GENERATOR = 90,
	MGOP_SCRIN_POWER_RIFT_GENERATOR_WARHEAD = 91,
	MGOP_SCRIN_POWER_BUILD_TOWER = 92,
	MGOP_COUNT = 93
};

// KW 1.02 MGPowerPrereqBitFlags (0..23)
enum MGPowerPrereqBit : int
{
	MGPREREQ_ION_CANNON = 0,
	MGPREREQ_ASAT_DEFENSE = 1,
	MGPREREQ_INTELLIGENCE_OP_CENTER = 2,
	MGPREREQ_RECLAMATOR_HUB = 3,
	MGPREREQ_TIBERIUM_PROCESSING_CENTER = 4,
	MGPREREQ_TEMPLE_OF_NOD = 5,
	MGPREREQ_PROPAGANDA_CENTER = 6,
	MGPREREQ_TIBERIUM_FORGE = 7,
	MGPREREQ_WARMECH_ENGINEERING_FACILITY = 8,
	MGPREREQ_STEALTH_TOWER = 9,
	MGPREREQ_RIFT_GENERATOR = 10,
	MGPREREQ_TERRAFORMING_NEXUS = 11,
	MGPREREQ_LIFE_FORM_RECYCLING_PLANT = 12,
	MGPREREQ_HIVE = 13,
	MGPREREQ_ALIEN_TOWER = 14,
	MGPREREQ_AIR_TOWER = 15,
	MGPREREQ_TIER_1_BASE = 16,
	MGPREREQ_TIER_2_BASE = 17,
	MGPREREQ_TIER_3_BASE = 18,
	MGPREREQ_DISABLE_STRAT_BUILDING_1 = 19,
	MGPREREQ_DISABLE_STRAT_BUILDING_2 = 20,
	MGPREREQ_DISABLE_STRAT_BUILDING_3 = 21,
	MGPREREQ_DISABLE_STRAT_BUILDING_4 = 22,
	MGPREREQ_DISABLE_STRAT_BUILDING_5 = 23
};

// MetaGameStaticData:0 (0xCFD7C4BF, 1452B) -- loaded 1:1 from binary asset
struct StaticDataSpec
{
	bool loaded = false;
	float tiberiumAveragingRange = 0.0f;
	float greenZoneCutoff = 0.0f;
	float yellowZoneCutoff = 0.0f;
	std::string battleMarker;
	float autoresolveDamageOfBase = 0.0f;
	uint32_t maxAutoresolveAttacksPerBase = 0;
	float markerOffsetDistance = 0.0f;
	float moveLineTextureDistance = 0.0f;
	float moveLineWidth = 0.0f;
	std::string moveTurnMarker;
	std::string moveLineTexture;

	float gdiPercentOfWorldOwned = 0.0f;
	float nodPercentOfCitiesAt100Unrest = 0.0f;
	float alienNumberOfTowersOwned = 0.0f;
	float gdiPercentOfWorldOwnedEasy = 0.0f;
	float nodPercentOfCitiesAt100UnrestEasy = 0.0f;
	float alienNumberOfTowersOwnedEasy = 0.0f;
	float gdiPercentOfWorldOwnedHard = 0.0f;
	float nodPercentOfCitiesAt100UnrestHard = 0.0f;
	float alienNumberOfTowersOwnedHard = 0.0f;

	float gdiIonBlastTier2BaseDestruction = 0.0f;
	float gdiIonBlastTier3BaseDestruction = 0.0f;
	float gdiIonBlastMediumSFDestruction = 0.0f;
	float gdiIonBlastHeavySFDestruction = 0.0f;
	float gdiIonBlastMetaUnitSFDestruction = 0.0f;
	float gdiOrcaStrikeLightSFDestruction = 0.0f;
	float gdiOrcaStrikeMediumSFDestruction = 0.0f;
	float gdiOrcaStrikeHeavySFDestruction = 0.0f;
	float gdiOrcaStrikeMetaUnitSFDestruction = 0.0f;
	float gdiRefugeeAidUnrestMod = 0.0f;
	int gdiOrcaStrikeBuildingsToDestroy = 0;
	int gdiStateOfEmergencyOPToGive = 0;
	int gdiStateOfEmergencyOPToTake = 0;
	float gdiEmergencyCleanupTibDamage = 0.0f;
	float gdiZocomInfiltrationTibDamage = 0.0f;
	float gdiZocomInfiltrationBaseDamagePct = 0.0f;
	float gdiZocomInfiltrationSFDamagePct = 0.0f;

	float nodRaiseInsurrectionUnrestMod = 0.0f;
	float nodTibProductionSurgeTibMod = 0.0f;
	int nodTibProductionSurgeOPMod = 0;
	int nodVertigoStrikeBuildingsToDestroy = 0;
	float nodFuryOfNodUnrestMod = 0.0f;
	float nodFuryOfNodTroopDamagePct = 0.0f;
	float nodSabotageChanceOfSuccess = 0.0f;
	float nodNuclearMissileTier2BaseDestruction = 0.0f;
	float nodNuclearMissileTier3BaseDestruction = 0.0f;
	float nodNuclearMissileMediumSFDestruction = 0.0f;
	float nodNuclearMissileHeavySFDestruction = 0.0f;
	float nodNuclearMissileMetaUnitSFDestruction = 0.0f;
	float nodVertigoStrikeLightSFDestruction = 0.0f;
	float nodVertigoStrikeMediumSFDestruction = 0.0f;
	float nodVertigoStrikeHeavySFDestruction = 0.0f;
	float nodVertigoStrikeMetaUnitSFDestruction = 0.0f;

	float scrinEradicatePopulationMod = 0.0f;
	float scrinIchorInjectionTiberiumMod = 0.0f;
	uint32_t startingPlayerOpsPoints = 0;
	uint32_t startingPlayerMaxTiberium = 0;
	uint32_t startingPlayerTiberium = 0;
	uint32_t startingPlayerFreeTiberiumPerTurn = 0;
	float scrinIonSuperStormBaseDestruction = 0.0f;
	float scrinIonSuperStormSFDestruction = 0.0f;
	float scrinPlanetaryBombardmentBaseDestruction = 0.0f;
	float scrinPlanetaryBombardmentSFDestruction = 0.0f;
	float scrinPlanetaryBombardmentPopReductionPct = 0.0f;
	float scrinRiftGeneratorTier2BaseDestruction = 0.0f;
	float scrinRiftGeneratorTier3BaseDestruction = 0.0f;
	float scrinRiftGeneratorMediumSFDestruction = 0.0f;
	float scrinRiftGeneratorHeavySFDestruction = 0.0f;
	float scrinRiftGeneratorMetaUnitSFDestruction = 0.0f;

	std::string summonSFBlackHandT1;
	std::string summonSFBlackHandT2;
	std::string summonSFBlackHandT3;
	std::string summonSFMarkedOfKane;
	std::string summonSFKaneLives;
	std::string summonSFSpecialForces;
	std::string summonSFAlienDropship;

	float maximumAOIRadius = 0.0f;
	std::string allowStratBuildingUpgrade[5];
	std::string tempAirfieldBySubfaction[SUBFACTION_COUNT];
	std::string tempBaseHubBySubfaction[SUBFACTION_COUNT];
	std::string rigBySubfaction[SUBFACTION_COUNT];
	std::string battleBaseBySubfaction[SUBFACTION_COUNT];

	float basePlacementRadius = 0.0f;
	float baseStartingValue = 0.0f;
	int tiberiumPointValue = 0;
	int cityPointValue = 0;
	int highPointThreshold = 0;
	int lowPointThreshold = 0;
	float minTiberiumValueOfNode = 0.0f;
	float tiberiumValueOfNode = 0.0f;
	std::string skirmishLoadingScreen;
	int unresolvedBattleRefreshFrames = 0;
	float tiberiumGrowthThresholdPercent = 0.0f;
	float tiberiumAdjacencyDist = 0.0f;
	float tiberiumGrowthAmount = 0.0f;
	int mgAIBaseValue[7] = {0};
	std::map<std::string, std::string> mevaEvents;
};

// StrikeForceElementTemplateType (0x8AB0F551, 52B)
struct StrikeForceChoiceUnit
{
	uint32_t objectHash = 0;
	std::string objectName;		// raw GameObject name ("GDIPredator")
	int cost = 0;
	int tier = 1;				// 1..3
	int maximum = 50;
	int popCount = 1;
	std::string displayNameKey;
	std::string descriptionKey;
	std::string typeDescriptionKey;
	std::string buttonImage;
	int category = 0;			// 0=Support, 1=Infantry, 2=Vehicles, 3=Aircraft
};

// StrikeForceBuildTemplate (0x851CB478, 72B, 0x004DC4F6)
struct StrikeForceBuildTemplateSpec
{
	bool valid = false;
	std::string instanceName;
	std::string side;
	int subfaction = SUBFACTION_GDI;
	int tierCost[5] = {0};		// 0=UL, 1=L, 2=M, 3=H, 4=UH
	std::string mapRep[5];		// raw GameObject names for UL/L/M/H/UH map pawn
	int maxPop = 50;
	std::vector<StrikeForceChoiceUnit> support;
	std::vector<StrikeForceChoiceUnit> infantry;
	std::vector<StrikeForceChoiceUnit> vehicles;
	std::vector<StrikeForceChoiceUnit> aircraft;
};

// Element inside a preset or player-custom StrikeForceTemplate (ALAE2STR elemVer=3)
struct StrikeForceElementSpec
{
	uint32_t objectHash = 0;
	std::string objectName;		// resolved raw GameObject name
	std::string displayNameKey;
	std::string descriptionKey;
	std::string typeDescriptionKey;
	std::string buttonImage;
	int count = 1;
};

// Preset or custom StrikeForceTemplate (0x005D41F6, data\metagamemisc\strikeforces.dat + profile)
struct StrikeForceTemplateSpec
{
	std::string id;				// ASCII / UTF-8 identifier ("GDIT1MedCombat", custom name)
	UnicodeString wideName;
	int subfaction = SUBFACTION_GDI;
	uint8_t flags = 0;
	bool isCustom = false;
	std::vector<StrikeForceElementSpec> elements;

	int totalUnitCount() const;
	int computePopCount(const StrikeForceBuildTemplateSpec *buildTmpl = nullptr) const;
	int computeRequiredTier(const StrikeForceBuildTemplateSpec *buildTmpl = nullptr) const;
	int computeWeightClass(const StrikeForceBuildTemplateSpec *buildTmpl = nullptr) const; // 0=UL..4=UH
	int computeTotalCost(const StrikeForceBuildTemplateSpec *buildTmpl = nullptr) const;
	bool hasBuilderUnit() const;
};

// MetagameOperationsInfoType (0xBC517DFF, 72B, 0x004DC06A)
struct OperationInfoSpec
{
	bool valid = false;
	int id = MGOP_INVALID;
	std::string instanceName;
	std::string nameKey;
	std::string descriptionKey;
	std::string markerTemplateName;
	std::string objectMarkerTemplateName;
	std::string notificationPowerName;
	float notificationRadius = 0.0f;
	uint32_t turnsToComplete = 0;
	uint32_t turnsToCoolDown = 0;
	uint32_t powerPrereqs = 0;	// MGPowerPrereqBitFlags mask
	float effectLength = 0.0f;
	bool isInstantCast = false;
	bool isRepeating = false;
	int factionalCost[SUBFACTION_COUNT] = {0};
};

// MetaGameMapZoneData (0x5B4C8EEC, 84B, 0x004EF22A)
struct MapZoneSpec
{
	std::string name;			// e.g. "MapZoneNorthernEurope"
	// maps[playerGroup][tibZone]: playerGroup 0=2P, 1=3P, 2=4P; tibZone 0=Green, 1=Yellow, 2=Red
	std::vector<std::string> maps[3][3];
};

// Strategic building button power metadata from MetaGameStratButtonInfoModuleData (0x68651C22)
struct StratButtonPowerSpec
{
	std::string image;
	std::string titleKey;
	std::string descriptionKey;
	std::string typeDescriptionKey;
	int metaGameOp = MGOP_INVALID;
};

struct StratBuildingObjectMeta
{
	std::string objectName;
	std::string descriptionKey;
	std::string typeDescriptionKey;
	int buildCost = 0;
	std::vector<StratButtonPowerSpec> powers;
};

// Strategic MetaBaseBodyModuleData (0x1425AB30) cached per base GameObject ("GDIMetaBase", "NODMetaBase", "AlienMetaBase")
struct MetaBaseTemplateMeta
{
	std::string objectName;
	float maxHealth = 1000.0f;
	float influenceRadiusTier1 = 100.0f;
	float influenceRadiusTier2 = 150.0f;
	float influenceRadiusTier3 = 200.0f;
	float influenceDecayWithRange = 0.0f;
	float tiberiumInfluence[3] = {0.0f, 0.0f, 0.0f};
	float populationInfluence[3] = {0.0f, 0.0f, 0.0f};
	float unrestInfluence[3] = {0.0f, 0.0f, 0.0f};
	uint32_t tierTiberiumProduction[3] = {0, 0, 0};
	int startingTier = 1;
	int startWithStratBuilding = 0;
	bool startWithDefenses = false;
	bool startWithPowerPlants = false;
	bool startDamaged = false;
	bool specialTiberiumInfluence = false;
	std::string baseStratUpgrade[5];
	std::string upgradeBaseStratObject[5]; // tactical/strategic building object for slot 0..4
	std::vector<std::string> tierBaseObjects[3];
	std::vector<std::string> upgradeBasePowerObjects;
	std::vector<std::string> tierBaseDefenseObjects[3];
	std::vector<std::string> startingBaseObjects;
};

// Lifecycle & queries
void ensureLoaded();
void loadFromAssetDatabase();
void loadMapStrategicMetadata(SageAssetManager *mapMgr);
void reset();

bool isStrategicMapName(const char *mapPathOrName);
ParentFaction parentFactionOf(int subfaction);
const char *subfactionSideName(int subfaction);
const char *subfactionPlayerTemplateName(int subfaction);
const char *subfactionDisplayNameKey(int subfaction);
const char *subfactionBaseObjectName(int subfaction);
int subfactionFromString(const char *name);
std::string resolveWeakObjectName(uint32_t instanceId);
int resolveSpecialPowerMetaGameOp(const char *specialPowerName);

const StaticDataSpec &staticData();
const StrikeForceBuildTemplateSpec *buildTemplateForSubfaction(int subfaction);
const OperationInfoSpec *operationInfo(int opId);
const std::vector<OperationInfoSpec> &allOperations();
const std::vector<MapZoneSpec> &allMapZones();
const MapZoneSpec *findMapZone(const char *zoneName);
const MetaBaseTemplateMeta *findMetaBaseMeta(const char *baseObjectName);
const MetaBaseTemplateMeta *metaBaseMetaForSubfaction(int subfaction);
const StratBuildingObjectMeta *findStratBuildingMeta(const char *objectName);
void collectStrategicObjectNamesToImport(SageAssetManager *mapMgr, std::vector<std::string> &outRawNames);

// PlayerStrikeForceTemplateStoreManager (0x005D41F6, ALAE2STR preset + profile custom templates)
std::vector<StrikeForceTemplateSpec> strikeForceTemplatesForSubfaction(int subfaction, bool includePresets = true, bool includeCustom = true);
const StrikeForceTemplateSpec *findStrikeForceTemplate(int subfaction, const char *idOrName);
const StrikeForceTemplateSpec *findStrikeForceTemplateAnySubfaction(const char *idOrName);
bool saveCustomStrikeForceTemplate(const StrikeForceTemplateSpec &tmpl, std::string &outError);
bool deleteCustomStrikeForceTemplate(int subfaction, const char *idOrName);

// Profile tutorial prompt flag (0x00464AAA APT:MetagameTutorialWarning)
bool isTutorialWarningSeen();
void setTutorialWarningSeen(bool seen = true);

} // namespace KWMetaGame
