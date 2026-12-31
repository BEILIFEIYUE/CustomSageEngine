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
// RA3GlobalSettings1C.h -- CustomSageEngine (rules 4, Phase 1C): Red Alert 3 (1.12)
// global gameplay settings and registries loaded from the binary asset database:
//   1. RegisteredObjectSet (0x3090CD40, 53 sets 0..52)   [CSE_RA3_REGISTERED_OBJSET_OLD]
//   2. ResourceSettings (0xC376BC30, Settings_Resource)  [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   3. SkirmishSettings (0x17F749CF, Settings_Skirmish)  [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   4. InvisibilityManagerSettings (0x0F2AEC14)          [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   5. GiftManagerSettings (0x3E7426AC)                  [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   6. OrdersManagerSettings (0xB29F0574)                [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   7. NetworkSettings (0xFEA876AD, Settings_Network)    [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   8. ProjectilePath (0x65EFB153, 5 splines)            [CSE_RA3_GLOBAL_SETTINGS_1C_OLD]
//   9. EmotionTemplate (0xA9152D94, CheerIdle/CheerBusy) [CSE_RA3_EMOTION_TRACKER_OLD]
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/GameType.h"

#include <set>
#include <vector>

class Object;
class Player;
namespace Sage { struct Asset; }

namespace RA3GlobalSettings1C
{

enum
{
	REGISTERED_SET_COUNT = 53,
	SET_PLAYER_EVERYTHING = 0,
	SET_GARRISONS = 1,
	SET_NEUTRAL_TECH = 2,
	SET_ORE_MINES = 4,
	SET_GLOBAL_HARVESTERS = 6,
	SET_ORE_REFINERIES = 8,
	SET_STRUCTURES = 10,
	SET_FACTION_STRUCTURES = 11,
	SET_PLAYER_NEUTRAL_TECH = 12,
	SET_UNITS = 13,
	SET_BEACONS = 14,
	SET_UNITS_AND_STRUCTURES = 15,
	SET_MCVS = 18,
	SET_HARVESTERS = 20,
	SET_OUTPOSTS = 22,
	SET_UNPACKING_UNITS = 27,
	SET_ENGINEERS = 30,
	SET_ENEMY_ENGINEERS = 31,
	SET_VICTORY_STRUCTURES = 32,
	SET_CONYARDS = 33,
	SET_FACTORIES = 34,
	SET_TECH_CENTERS = 37,
	SET_REFINERIES = 39,
	SET_REFINERIES_AND_EGGS = 40,
	SET_ORE_COLLECTORS = 42,
	SET_BASE_DEFENSES = 46,
	SET_ENEMY_BASE_DEFENSES = 47,
	SET_AI_PLAYER_POWER_UPDATABLE = 48,
	SET_SKIRMISH_AI_THREATS_TO_DODGE = 50,
	SET_ENCLOSURES = 52,

	MONEY_CATEGORY_HARVESTER = 2,
	MONEY_CATEGORY_AUTO_DEPOSIT = 4,

	EMOTION_TYPE_CHEER = 1,

	EMOTION_OPT_IGNORE_IF_IDLE = (1u << 0),
	EMOTION_OPT_IGNORE_IF_BUSY = (1u << 1),
	EMOTION_OPT_IGNORE_IF_AI = (1u << 2),
	EMOTION_OPT_IGNORE_IF_HUMAN = (1u << 3),
	EMOTION_OPT_ATTRMOD_WHILE_ACTIVE = (1u << 4),
	EMOTION_OPT_PREVENT_PLAYER_COMMANDS = (1u << 5),

	EMOTION_THREAT_NONE = 0,
	EMOTION_THREAT_VALID_IF_BELOW = 1,
	EMOTION_THREAT_VALID_IF_ABOVE = 2
};

struct LineSettingData
{
	Real width = 1.0f;
	Real vOffsetRate = 0.0f;
	AsciiString texture;
	Real textureTileSize = 1.0f;
};

struct ShadowInfoData
{
	Bool present = FALSE;
	Int type = 0;
	AsciiString texture;
	AsciiString additionalTexture;
	Real sizeX = 0.0f;
	Real sizeY = 0.0f;
	Real offsetX = 0.0f;
	Real offsetY = 0.0f;
	Real opacityStart = 0.0f;
	Real opacityFadeInTime = 0.0f;
	Real opacityPeak = 1.0f;
	Real opacityFadeOutTime = 0.0f;
	Real opacityEnd = 0.0f;
	Real maxHeight = 0.0f;
	Real sunAngle = 0.0f;
	Bool overrideLODVisibility = FALSE;
	Bool useHouseColor = FALSE;
	Bool isRotatingWithObject = FALSE;
	Bool localPlayerOnly = FALSE;
};

struct OrdersManagerData
{
	Bool loaded = FALSE;
	Real lineFadeTime = 0.25f;
	AsciiString formationPreviewShader;
	AsciiString buildPlacementShader;
	LineSettingData lines[6];
	ShadowInfoData shadows[4];
};

struct ProjectilePathPoint
{
	Real x = 0.0f;
	Real y = 0.0f;
	Real z = 0.0f;
	Real w = 0.0f;
};

struct ProjectilePathData
{
	AsciiString name;
	ProjectilePathPoint scale;
	std::vector<ProjectilePathPoint> points;
};

struct EmotionTemplateData
{
	AsciiString name;
	UnsignedInt instanceId = 0;
	Int type = 0;
	UnsignedInt options = 0;
	Real durationActive = 0.0f;
	Real durationInactive = 0.0f;
	Real durationInactiveObject = 0.0f;
	Real durationInactiveType = 0.0f;
	Int enemyThreatComparison = 0;
	Int enemyThreat = 0;
	Int friendlyThreatComparison = 0;
	Int friendlyThreat = 0;
	AsciiString startFX;
	AsciiString updateFX;
	AsciiString endFX;
	AsciiString attributeModifier;
	Real attributeModifierStartDelay = 0.0f;
	Real attributeModifierDuration = 0.0f;
	Real aiStateLockDuration = 0.0f;
	Int aiState = 0;
	std::vector<Int> setOnStart;
	std::vector<Int> setOnEnd;
	std::vector<Int> clearOnStart;
	std::vector<Int> clearOnEnd;
	AsciiString aiLuaEventsList;
};

Bool registeredObjSetOn();
Bool globalSettings1COn();
Bool emotionTrackerOn();

void loadFromDatabase();
void applyMatchSettings();

// 1. RegisteredObjectSet (0x4FBD50 / 0x4FBA30 / 0x6FC8A0)
void clearObjectRegistry();
void onObjectAdded(Object *obj);
void registerAllAgain();		///< (a loaded game) all objects, by the numbers and players they have now
void onObjectTeamChanged(Object *obj);
void onObjectRemoved(const Object *obj);
const std::set<ObjectID> &globalObjectSet(Int setId);
const std::set<ObjectID> &playerObjectSet(Int playerIndex, Int setId);
Int findSetIdByName(const char *name);
Bool isSetLoaded(Int setId);
Int loadedSetCount();

// 2. ResourceSettings (0x841590)
Bool isSharedMoneyCategory(Int category);
UnsignedInt sharedMoneyCategoryMask();

// 3. SkirmishSettings (0x7DF870 / 0x79DCC0 / 0x616D60)
const AsciiString &randomCrateSpawnerTemplateName();
Int handicapBuildSpeedCount();
Int applyHandicapBuildSpeed(Int buildTime, const Player *player);
void applyObjectHandicapModifier(Object *obj);
Object *spawnRandomCrateSpawner();

// 4. InvisibilityManagerSettings (0x4DF5F0)
Bool matchesCamouflageDetector(const Object *detector, const Object *stealthedSelf);

// 5. GiftManagerSettings (0x4E9D10)
Bool canGiftObject(const Object *obj, const Player *src, const Player *dst);
Int giftObjects(Player *src, Player *dst, const std::vector<ObjectID> &ids);

// 6. OrdersManagerSettings
const OrdersManagerData &ordersManagerData();
const Sage::Asset *buildPlacementShaderAsset();
const Sage::Asset *formationPreviewShaderAsset();

// 7. NetworkSettings
Int networkRunAheadSlack();

// 8. ProjectilePath (0x735180)
const ProjectilePathData *findProjectilePath(const char *name);
Int projectilePathCount();

// 9. EmotionTemplate (0x756AA0 / 0x4DE410 / 0x4ED8E0)
const EmotionTemplateData *findEmotionTemplate(const char *name);
Int emotionTemplateCount();

} // namespace RA3GlobalSettings1C
