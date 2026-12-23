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

// RA3GlobalSettings1C.cpp -- see RA3GlobalSettings1C.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RA3GlobalSettings1C.h"

#include "Common/GlobalData.h"
#include "Common/KindOf.h"
#include "Common/LogicSwitch.h"
#include "Common/ModelState.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RA3Game.h"
#include "Common/SageAssetManager.h"
#include "Common/SageEnums.h"
#include "Common/SageObjectImport.h"
#include "Common/SageTokenized.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

namespace RA3GlobalSettings1C
{

namespace
{

struct RegisteredSetDef
{
	Bool loaded = FALSE;
	Int setId = -1;
	Int type = 0;	// 0 = GLOBAL, 1 = PLAYER
	WeaponObjectFilter filter;
};

static const char *const kSetNames[REGISTERED_SET_COUNT] =
{
	"PLAYER_EVERYTHING",
	"GARRISONS",
	"NEUTRAL_TECH",
	"TIBERIUM_FIELDS",
	"ORE_MINES",
	"SIGMA_FIELDS",
	"GLOBAL_HARVESTERS",
	"GLOBAL_TIBERIUM_REFINERIES",
	"GLOBAL_ORE_REFINERIES",
	"GLOBAL_SIGMA_REFINERIES",
	"STRUCTURES",
	"FACTION_STRUCTURES",
	"PLAYER_NEUTRAL_TECH",
	"UNITS",
	"BEACONS",
	"UNITS_AND_STRUCTURES",
	"BASE_DEFENSES_AND_GARRISONS",
	"MOBILE_GROUND_UNITS",
	"MCVS",
	"DOZERS",
	"HARVESTERS",
	"SURVEYORS",
	"OUTPOSTS",
	"INFANTRY",
	"VEHICLES",
	"SHIPS",
	"AIRCRAFT",
	"UNPACKS_INTO_BUILDING_UNITS",
	"HORDES",
	"HORDE_MEMBERS",
	"ENGINEERS",
	"ENEMY_ENGINEERS",
	"VICTORY_CONDITION_STRUCTURES",
	"CONYARDS",
	"FACTORIES",
	"UNIT_FACTORIES",
	"RADARS",
	"TECH_CENTERS",
	"POWER_PLANTS",
	"REFINERIES",
	"REFINERIES_AND_REFINERY_EGGS",
	"TIBERIUM_REFINERIES",
	"ORE_REFINERIES",
	"SIGMA_REFINERIES",
	"SILOS",
	"FARMS",
	"BASE_DEFENSES",
	"ENEMY_BASE_DEFENSES",
	"AI_PLAYER_POWER_UPDATABLE",
	"SKIRMISH_AI_DEFENSE_TARGETS",
	"SKIRMISH_AI_THREATS_TO_DODGE",
	"SKIRMISH_AI_NORMAL_COMBAT_UNITS",
	"ENCLOSURES"
};

RegisteredSetDef s_setDefs[REGISTERED_SET_COUNT];
Int s_loadedSetCount = 0;
std::set<ObjectID> s_registeredObjects;
std::set<ObjectID> s_globalMembers[REGISTERED_SET_COUNT];
std::set<ObjectID> s_playerMembers[MAX_PLAYER_COUNT][REGISTERED_SET_COUNT];
const std::set<ObjectID> s_emptyObjectSet;

UnsignedInt s_sharedMoneyCategories = 0x14u;	// HARVESTER (bit 2) | AUTO_DEPOSIT (bit 4)

AsciiString s_randomCrateSpawner = "GenericCrateSpawner";
std::vector<Real> s_handicapBuildSpeeds;

WeaponObjectFilter s_camoDetectorFilter;

WeaponObjectFilter s_giftAllowFilter;
Bool s_giftAllowTransferToSkirmish = FALSE;

OrdersManagerData s_ordersData;

Int s_networkRunAheadSlack = 30;
Bool s_savedBootRunAheadSlack = FALSE;
Int s_bootRunAheadSlack = 10;

std::vector<ProjectilePathData> s_projectilePaths;
std::vector<EmotionTemplateData> s_emotionTemplates;

bool wordBitOn(const std::vector<uint32_t> &words, int bit)
{
	return bit >= 0 && (size_t)(bit / 32) < words.size() && ((words[bit / 32] >> (bit % 32)) & 1u) != 0u;
}

const Sage::Asset *singleAsset(Sage::AssetDatabase &db, const char *type, const char *name)
{
	if (const Sage::Asset *a = db.find(type, name))
		if (db.ensureData(a))
			return a;
	for (const Sage::Asset *listed : db.all(Sage::hash(type)))
		if (const Sage::Asset *a = db.find(listed->typeId, listed->instanceId))
			if (db.ensureData(a))
				return a;
	return nullptr;
}

std::string formatObjectFilterLine(Sage::AssetDatabase &db, const Sage::TokenObject &f)
{
	static const char *const RULES[] = { "UNPARSED", "ALL", "ANY", "NONE" };
	const int rule = f.has("Rule") ? f.getInt("Rule", 3) : 3;
	std::string s = RULES[rule >= 0 && rule < 4 ? rule : 3];
	for (const char *sign : { "+", "-" })
	{
		const std::vector<uint32_t> kinds = f.getFlags(sign[0] == '+' ? "Include" : "Exclude", Sage::KindOfWords);
		for (const Sage::EnumName *e = Sage::KindOfNames; e->name; ++e)
			if (wordBitOn(kinds, e->value))
				s += std::string(" ") + sign + e->name;
	}
	static const char *const RELATIONS[] = { "ALLIES", "ENEMIES", "NEUTRAL", "SAME_PLAYER" };
	const std::vector<uint32_t> rel = f.getFlags("Relationship", 1);
	for (int k = 0; k < 4; ++k)
		if (wordBitOn(rel, k))
			s += std::string(" ") + RELATIONS[k];
	for (const char *sign : { "+", "-" })
	{
		const std::vector<uint32_t> st = f.getFlags(sign[0] == '+' ? "StatusBitFlags" : "StatusBitFlagsExclude", Sage::ObjectStatusWords);
		for (const Sage::EnumName *e = Sage::ObjectStatusNames; e->name; ++e)
			if (wordBitOn(st, e->value))
				s += std::string(" ") + sign + "STATUS:" + e->name;
	}
	for (const char *sign : { "+", "-" })
	{
		for (uint32_t id : f.ids(sign[0] == '+' ? "IncludeThing" : "ExcludeThing"))
		{
			if (const Sage::Asset *go = db.find(Sage::hash("GameObject"), id))
				s += std::string(" ") + sign + "THING:" + Sage::objectName(go->instanceName());
		}
	}
	return s;
}

void parseFilterFromToken(Sage::AssetDatabase &db, const Sage::TokenObject &f, WeaponObjectFilter &out)
{
	out = WeaponObjectFilter();
	if (!f.valid())
		return;
	const std::string line = formatObjectFilterLine(db, f);
	out.parseString(line.c_str());
	out.setRA3KindsAlways();
}

void extractModelConditionBits(const Sage::TokenObject &t, const char *field, std::vector<Int> &out)
{
	out.clear();
	const std::vector<uint32_t> words = t.getFlags(field, Sage::ModelConditionWords);
	if (words.empty())
		return;
	for (const Sage::EnumName *e = Sage::ModelConditionNames; e->name; ++e)
	{
		if (wordBitOn(words, e->value))
		{
			const Int bit = ModelConditionFlags::getSingleBitFromName(e->name);
			if (bit >= 0)
				out.push_back(bit);
		}
	}
}

void readLineSetting(const Sage::TokenObject &ls, LineSettingData &out)
{
	out = LineSettingData();
	if (!ls.valid())
		return;
	out.width = ls.getFloat("Width", 1.0f);
	out.vOffsetRate = ls.getFloat("VOffsetRate", 0.0f);
	if (const Sage::Asset *tex = ls.getRef("Texture"))
		out.texture = tex->instanceName();
	out.textureTileSize = ls.getFloat("TextureTileSize", 1.0f);
}

void readShadowInfo(const Sage::TokenObject &si, ShadowInfoData &out)
{
	out = ShadowInfoData();
	if (!si.valid())
		return;
	out.present = TRUE;
	out.type = si.getInt("Type", 0);
	if (const Sage::Asset *tex = si.getRef("Texture"))
		out.texture = tex->instanceName();
	if (const Sage::Asset *tex2 = si.getRef("AdditionalTexture"))
		out.additionalTexture = tex2->instanceName();
	out.sizeX = si.getFloat("SizeX", 0.0f);
	out.sizeY = si.getFloat("SizeY", 0.0f);
	out.offsetX = si.getFloat("OffsetX", 0.0f);
	out.offsetY = si.getFloat("OffsetY", 0.0f);
	out.opacityStart = si.getFloat("OpacityStart", 0.0f);
	out.opacityFadeInTime = si.getFloat("OpacityFadeInTime", 0.0f);
	out.opacityPeak = si.getFloat("OpacityPeak", 1.0f);
	out.opacityFadeOutTime = si.getFloat("OpacityFadeOutTime", 0.0f);
	out.opacityEnd = si.getFloat("OpacityEnd", 0.0f);
	out.maxHeight = si.getFloat("MaxHeight", 0.0f);
	out.sunAngle = si.getFloat("SunAngle", 0.0f);
	out.overrideLODVisibility = si.getBool("OverrideLODVisibility", false) ? TRUE : FALSE;
	out.useHouseColor = si.getBool("UseHouseColor", false) ? TRUE : FALSE;
	out.isRotatingWithObject = si.getBool("IsRotatingWithObject", false) ? TRUE : FALSE;
	out.localPlayerOnly = si.getBool("LocalPlayerOnly", false) ? TRUE : FALSE;
}

// Retail Obj_link156 (0x6FC8A0, E1 + E2):
// - Projectiles do not enter GlobalObjectRegistry (0x4FBD50).
// - If RA3 KindOf bit 89 (INERT) is set: allowed ONLY when bit 121 (SPELL_BOOK)
//   or bit 238 (SKIRMISH_AI_ATTEMPT_TO_DODGE) is also set.
// - If RA3 KindOf bit 89 (INERT) is clear: allowed UNLESS bit 180 (SIMPLE_OBJECT_PROP) is set.
Bool passesGlobalRegistryGate(const Object *obj)
{
	if (!obj || obj->isKindOf(KINDOF_PROJECTILE))
		return FALSE;
	const ThingTemplate *vt = obj->getTemplate();
	if (vt && RA3GameObjectTemplate::of(vt).hasKindOf())
	{
		if (RA3GameObjectTemplate::of(vt).hasKindOfBit(89))
			return (RA3GameObjectTemplate::of(vt).hasKindOfBit(121) || RA3GameObjectTemplate::of(vt).hasKindOfBit(238)) ? TRUE : FALSE;
		return RA3GameObjectTemplate::of(vt).hasKindOfBit(180) ? FALSE : TRUE;
	}
	return obj->isKindOf(KINDOF_INERT) ? FALSE : TRUE;
}

// Retail Tree_helper_4FBA30 (0x4FBA30, E1 + E2): evaluates Type=PLAYER sets across all players 0..N-1.
void evaluatePlayerSetsForObject(const Object *obj)
{
	if (!obj || !ThePlayerList)
		return;
	const ObjectID id = obj->getID();
	const Int playerCount = ThePlayerList->getPlayerCount();
	for (Int s = 0; s < REGISTERED_SET_COUNT; ++s)
	{
		const RegisteredSetDef &def = s_setDefs[s];
		if (!def.loaded || def.type != 1)
			continue;
		for (Int p = 0; p < playerCount && p < MAX_PLAYER_COUNT; ++p)
		{
			const Player *pl = ThePlayerList->getNthPlayer(p);
			if (pl && def.filter.matchesForPlayer(obj, pl))
				s_playerMembers[p][s].insert(id);
		}
	}
}

void removeFromPlayerSets(ObjectID id)
{
	for (Int p = 0; p < MAX_PLAYER_COUNT; ++p)
		for (Int s = 0; s < REGISTERED_SET_COUNT; ++s)
			s_playerMembers[p][s].erase(id);
}

} // namespace

Bool registeredObjSetOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_REGISTERED_OBJSET_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool globalSettings1COn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_GLOBAL_SETTINGS_1C_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

Bool emotionTrackerOn()
{
	const char *old = GGC_LOGIC_ENV("GGC_RA3_EMOTION_TRACKER_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

void loadFromDatabase()
{
	if (!TheSageAssetManager || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	if (!s_savedBootRunAheadSlack)
	{
		s_bootRunAheadSlack = TheGlobalData->m_networkRunAheadSlack;
		s_savedBootRunAheadSlack = TRUE;
	}

	Sage::ScopedGame sg(TheSageAssetManager->game());
	Sage::AssetDatabase &db = TheSageAssetManager->database();

	// 1. RegisteredObjectSet (0x3090CD40)
	for (Int i = 0; i < REGISTERED_SET_COUNT; ++i)
		s_setDefs[i] = RegisteredSetDef();
	s_loadedSetCount = 0;
	clearObjectRegistry();
	for (const Sage::Asset *listed : db.all(Sage::hash("RegisteredObjectSet")))
	{
		const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
		if (!a || !db.ensureData(a))
			continue;
		const Sage::TokenObject root = Sage::TokenObject::root(*a);
		if (!root.valid())
			continue;
		const Int setId = root.getInt("SetId", -1);
		if (setId < 0 || setId >= REGISTERED_SET_COUNT)
			continue;
		RegisteredSetDef &def = s_setDefs[setId];
		if (!def.loaded)
			++s_loadedSetCount;
		def.loaded = TRUE;
		def.setId = setId;
		def.type = root.getInt("Type", 0);
		parseFilterFromToken(db, root.object("ObjectFilter"), def.filter);
	}

	// 2. ResourceSettings (0xC376BC30)
	s_sharedMoneyCategories = 0x14u;
	if (const Sage::Asset *res = singleAsset(db, "ResourceSettings", "Settings_Resource"))
	{
		const Sage::TokenObject root = Sage::TokenObject::root(*res);
		const std::vector<uint32_t> words = root.getFlags("SharedMoneyTransactionCategories", 1);
		if (!words.empty())
			s_sharedMoneyCategories = words[0];
	}

	// 3. SkirmishSettings (0x17F749CF)
	s_randomCrateSpawner = "GenericCrateSpawner";
	s_handicapBuildSpeeds.clear();
	if (const Sage::Asset *sk = singleAsset(db, "SkirmishSettings", "Settings_Skirmish"))
	{
		const Sage::TokenObject root = Sage::TokenObject::root(*sk);
		const uint32_t spawnerId = root.getId("RandomCrateSpawner");
		if (spawnerId != 0)
			if (const Sage::Asset *go = db.find(Sage::hash("GameObject"), spawnerId))
				s_randomCrateSpawner = Sage::objectName(go->instanceName()).c_str();
		for (const Sage::TokenObject &bs : root.list("HandicapBuildSpeed"))
			s_handicapBuildSpeeds.push_back(bs.getFloat("Speed", 1.0f));
	}

	// 4. InvisibilityManagerSettings (0x0F2AEC14)
	s_camoDetectorFilter = WeaponObjectFilter();
	if (const Sage::Asset *inv = singleAsset(db, "InvisibilityManagerSettings", "Settings_Invisibility"))
	{
		const Sage::TokenObject root = Sage::TokenObject::root(*inv);
		parseFilterFromToken(db, root.object("CamouflageDetectorObjectFilter"), s_camoDetectorFilter);
	}
	if (!s_camoDetectorFilter.isSet())
	{
		s_camoDetectorFilter.parseString("ANY +INFANTRY +CAVALRY +MONSTER +MACHINE +VEHICLE");
		s_camoDetectorFilter.setRA3KindsAlways();
	}

	// 5. GiftManagerSettings (0x3E7426AC)
	s_giftAllowFilter = WeaponObjectFilter();
	s_giftAllowTransferToSkirmish = FALSE;
	if (const Sage::Asset *gm = singleAsset(db, "GiftManagerSettings", "Settings_GiftManager"))
	{
		const Sage::TokenObject root = Sage::TokenObject::root(*gm);
		const Sage::TokenObject ogs = root.object("ObjectGiftSettings");
		if (ogs.valid())
		{
			parseFilterFromToken(db, ogs.object("AllowObjectFilter"), s_giftAllowFilter);
			s_giftAllowTransferToSkirmish = ogs.getBool("AllowTransferToSkirmishPlayer", false) ? TRUE : FALSE;
		}
	}
	if (!s_giftAllowFilter.isSet())
	{
		s_giftAllowFilter.parseString("ALL ALLIES -STRUCTURE");
		s_giftAllowFilter.setRA3KindsAlways();
	}

	// 6. OrdersManagerSettings (0xB29F0574)
	s_ordersData = OrdersManagerData();
	if (const Sage::Asset *oms = singleAsset(db, "OrdersManagerSettings", "Settings_OrdersManager"))
	{
		const Sage::TokenObject root = Sage::TokenObject::root(*oms);
		if (root.valid())
		{
			s_ordersData.loaded = TRUE;
			s_ordersData.lineFadeTime = root.getFloat("LineFadeTime", 0.25f);
			if (const Sage::Asset *fp = root.getRef("FormationPreviewShader"))
				s_ordersData.formationPreviewShader = fp->instanceName();
			if (const Sage::Asset *bp = root.getRef("BuildPlacementShader"))
				s_ordersData.buildPlacementShader = bp->instanceName();
			static const char *const kLineFields[6] = {
				"ExecutingLine", "PendingLine", "PatrolLine",
				"PatrolPendingLine", "TargetMoveLine", "TargetAttackLine"
			};
			for (Int i = 0; i < 6; ++i)
				readLineSetting(root.object(kLineFields[i]), s_ordersData.lines[i]);
			static const char *const kShadowFields[4] = {
				"PatrolNode", "PatrolStart", "PendingNode", "PendingStart"
			};
			for (Int i = 0; i < 4; ++i)
				readShadowInfo(root.object(kShadowFields[i]), s_ordersData.shadows[i]);
		}
	}

	// 7. NetworkSettings (0xFEA876AD)
	s_networkRunAheadSlack = 30;
	if (const Sage::Asset *ns = singleAsset(db, "NetworkSettings", "Settings_Network"))
	{
		const Sage::TokenObject root = Sage::TokenObject::root(*ns);
		const Int slack = root.getInt("RunAheadSlack", 30);
		s_networkRunAheadSlack = slack > 0 ? slack : 30;
	}

	// 8. ProjectilePath (0x65EFB153, retail 0x735180 normalization)
	s_projectilePaths.clear();
	for (const Sage::Asset *listed : db.all(Sage::hash("ProjectilePath")))
	{
		const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
		if (!a || !db.ensureData(a))
			continue;
		const Sage::TokenObject root = Sage::TokenObject::root(*a);
		if (!root.valid())
			continue;
		ProjectilePathData pp;
		pp.name = a->instanceName();
		pp.scale.x = 1.0f;
		pp.scale.y = 1.0f;
		pp.scale.z = 1.0f;
		pp.scale.w = 1.0f;
		const Sage::TokenObject sc = root.object("ComponentScale");
		if (sc.valid())
		{
			pp.scale.x = sc.getFloat("x", 1.0f);
			pp.scale.y = sc.getFloat("y", 1.0f);
			pp.scale.z = sc.getFloat("z", 1.0f);
			pp.scale.w = sc.has("w") ? sc.getFloat("w", 1.0f) : 1.0f;
		}
		for (const Sage::TokenObject &pt : root.list("Point"))
		{
			ProjectilePathPoint p;
			p.x = pt.getFloat("x", 0.0f) * pp.scale.x;
			p.y = pt.getFloat("y", 0.0f) * pp.scale.y;
			p.z = pt.getFloat("z", 0.0f) * pp.scale.z;
			p.w = pt.getFloat("w", 0.0f) * pp.scale.w;
			pp.points.push_back(p);
		}
		if (!pp.points.empty())
		{
			const ProjectilePathPoint &last = pp.points.back();
			const Real normSq = last.x * last.x + last.y * last.y + last.z * last.z + last.w * last.w;
			if (normSq > 0.0f)
			{
				const Real invNorm = 1.0f / sqrtf(normSq);
				for (ProjectilePathPoint &p : pp.points)
				{
					p.x *= invNorm;
					p.y *= invNorm;
					p.z *= invNorm;
					p.w *= invNorm;
				}
			}
		}
		s_projectilePaths.push_back(pp);
	}

	// 9. EmotionTemplate (0xA9152D94)
	s_emotionTemplates.clear();
	for (const Sage::Asset *listed : db.all(Sage::hash("EmotionTemplate")))
	{
		const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
		if (!a || !db.ensureData(a))
			continue;
		const Sage::TokenObject root = Sage::TokenObject::root(*a);
		if (!root.valid())
			continue;
		EmotionTemplateData et;
		et.name = a->instanceName();
		et.instanceId = a->instanceId;
		et.type = root.getInt("Type", 0);
		const std::vector<uint32_t> optWords = root.getFlags("Options", 1);
		et.options = optWords.empty() ? 0u : optWords[0];
		et.durationActive = root.getFloat("DurationActive", 0.0f);
		et.durationInactive = root.getFloat("DurationInactive", 0.0f);
		et.durationInactiveObject = root.getFloat("DurationInactiveObject", 0.0f);
		et.durationInactiveType = root.getFloat("DurationInactiveType", 0.0f);
		et.enemyThreatComparison = root.getInt("EnemyThreatComparison", 0);
		et.enemyThreat = root.getInt("EnemyThreat", 0);
		et.friendlyThreatComparison = root.getInt("FriendlyThreatComparison", 0);
		et.friendlyThreat = root.getInt("FriendlyThreat", 0);
		if (const Sage::Asset *fx = root.getRef("StartFX"))
			et.startFX = fx->instanceName();
		if (const Sage::Asset *fx = root.getRef("UpdateFX"))
			et.updateFX = fx->instanceName();
		if (const Sage::Asset *fx = root.getRef("EndFX"))
			et.endFX = fx->instanceName();
		if (const Sage::Asset *am = root.getRef("AttributeModifier"))
			et.attributeModifier = am->instanceName();
		et.attributeModifierStartDelay = root.getFloat("AttributeModifierStartDelay", 0.0f);
		et.attributeModifierDuration = root.getFloat("AttributeModifierDuration", 0.0f);
		et.aiStateLockDuration = root.getFloat("AIStateLockDuration", 0.0f);
		et.aiState = root.getInt("AIState", 0);
		extractModelConditionBits(root, "ModelConditionsSetOnStart", et.setOnStart);
		extractModelConditionBits(root, "ModelConditionsSetOnEnd", et.setOnEnd);
		extractModelConditionBits(root, "ModelConditionsClearOnStart", et.clearOnStart);
		extractModelConditionBits(root, "ModelConditionsClearOnEnd", et.clearOnEnd);
		et.aiLuaEventsList = root.getString("AILuaEventsList").c_str();
		s_emotionTemplates.push_back(et);
	}
}

void applyMatchSettings()
{
	if (!TheWritableGlobalData || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	if (!s_savedBootRunAheadSlack)
	{
		s_bootRunAheadSlack = TheGlobalData->m_networkRunAheadSlack;
		s_savedBootRunAheadSlack = TRUE;
	}
	TheWritableGlobalData->m_networkRunAheadSlack = globalSettings1COn() ? s_networkRunAheadSlack : s_bootRunAheadSlack;
}

void clearObjectRegistry()
{
	s_registeredObjects.clear();
	for (Int s = 0; s < REGISTERED_SET_COUNT; ++s)
		s_globalMembers[s].clear();
	for (Int p = 0; p < MAX_PLAYER_COUNT; ++p)
		for (Int s = 0; s < REGISTERED_SET_COUNT; ++s)
			s_playerMembers[p][s].clear();
}

void onObjectAdded(Object *obj)
{
	if (!obj || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	if (!passesGlobalRegistryGate(obj))
		return;
	const ObjectID id = obj->getID();
	if (!s_registeredObjects.insert(id).second)
		return;
	for (Int s = 0; s < REGISTERED_SET_COUNT; ++s)
	{
		const RegisteredSetDef &def = s_setDefs[s];
		if (!def.loaded || def.type != 0)
			continue;
		if (def.filter.matchesForPlayer(obj, nullptr))
			s_globalMembers[s].insert(id);
	}
	evaluatePlayerSetsForObject(obj);
}

void onObjectTeamChanged(Object *obj)
{
	if (!obj || !TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	const ObjectID id = obj->getID();
	if (s_registeredObjects.count(id) == 0)
		return;
	removeFromPlayerSets(id);
	evaluatePlayerSetsForObject(obj);
}

void onObjectRemoved(const Object *obj)
{
	if (!obj)
		return;
	const ObjectID id = obj->getID();
	if (s_registeredObjects.erase(id) == 0)
		return;
	for (Int s = 0; s < REGISTERED_SET_COUNT; ++s)
		s_globalMembers[s].erase(id);
	removeFromPlayerSets(id);
}

const std::set<ObjectID> &globalObjectSet(Int setId)
{
	if (setId < 0 || setId >= REGISTERED_SET_COUNT)
		return s_emptyObjectSet;
	return s_globalMembers[setId];
}

const std::set<ObjectID> &playerObjectSet(Int playerIndex, Int setId)
{
	if (playerIndex < 0 || playerIndex >= MAX_PLAYER_COUNT || setId < 0 || setId >= REGISTERED_SET_COUNT)
		return s_emptyObjectSet;
	return s_playerMembers[playerIndex][setId];
}

Int findSetIdByName(const char *name)
{
	if (!name || !name[0])
		return -1;
	for (Int i = 0; i < REGISTERED_SET_COUNT; ++i)
		if (_stricmp(kSetNames[i], name) == 0)
			return i;
	return -1;
}

Bool isSetLoaded(Int setId)
{
	return setId >= 0 && setId < REGISTERED_SET_COUNT && s_setDefs[setId].loaded;
}

Int loadedSetCount()
{
	return s_loadedSetCount;
}

Bool isSharedMoneyCategory(Int category)
{
	return category >= 0 && category < 32 && ((s_sharedMoneyCategories >> category) & 1u) != 0u;
}

UnsignedInt sharedMoneyCategoryMask()
{
	return s_sharedMoneyCategories;
}

const AsciiString &randomCrateSpawnerTemplateName()
{
	return s_randomCrateSpawner;
}

Int handicapBuildSpeedCount()
{
	return (Int)s_handicapBuildSpeeds.size();
}

// Retail 0x7DF870 / 0x7DF952 (E1 + E2):
// h = -handicapPercent; valid for 1..100 divisible by 5 -> idx = h / 5 - 1.
// Reproduces retail 1:1 `test eax, eax; jle` quirk: idx == 0 (-5%) does NOT scale buildTime;
// idx 1..19 (-10%..-100%) scales buildTime by HandicapBuildSpeed[idx] (1.10..2.00).
Int applyHandicapBuildSpeed(Int buildTime, const Player *player)
{
	if (!player || !globalSettings1COn())
		return buildTime;
	const Int h = -player->getRA3HandicapPercent();
	if ((UnsignedInt)(h - 1) <= 99u && (h % 5) == 0)
	{
		const Int idx = h / 5 - 1;
		if (idx > 0 && (size_t)idx < s_handicapBuildSpeeds.size())
			buildTime = (Int)((Real)buildTime * s_handicapBuildSpeeds[idx]);
	}
	return buildTime;
}

// Retail 0x79DCC0:633-661 (E1 + E2):
// Applies permanent AttributeModifier "HandicapPercent%d" (5..100, including HandicapPercent5)
// on object creation when controlling player has negative handicapPercent (-5..-100 step 5).
void applyObjectHandicapModifier(Object *obj)
{
	if (!obj || !globalSettings1COn())
		return;
	const Player *controller = obj->getControllingPlayer();
	if (!controller)
		return;
	const Int h = -controller->getRA3HandicapPercent();
	if ((UnsignedInt)(h - 1) > 99u || (h % 5) != 0)
		return;
	RA3AttributeModifierPool *pool = RA3AttributeModifierPool::of(obj);
	if (!pool)
		return;
	char modName[32];
	snprintf(modName, sizeof(modName), "HandicapPercent%d", h);
	const AsciiString name(modName);
	if (!pool->hasModifier(name))
		pool->add(name, 0);
}

Object *spawnRandomCrateSpawner()
{
	if (!globalSettings1COn() || s_randomCrateSpawner.isEmpty() || !TheThingFactory || !ThePlayerList)
		return nullptr;
	const ThingTemplate *tmpl = TheThingFactory->findTemplate(s_randomCrateSpawner, FALSE);
	if (!tmpl)
	{
		RA3Game::ensureObjectImported(s_randomCrateSpawner.str());
		tmpl = TheThingFactory->findTemplate(s_randomCrateSpawner, FALSE);
	}
	if (!tmpl)
		return nullptr;
	Player *neutral = ThePlayerList->getNeutralPlayer();
	Team *team = neutral ? neutral->getDefaultTeam() : nullptr;
	Object *spawner = TheThingFactory->newObject(tmpl, team);
	if (spawner)
	{
		Coord3D pos;
		pos.x = 10.0f;
		pos.y = 10.0f;
		pos.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(pos.x, pos.y) : 0.0f;
		spawner->setPosition(&pos);
	}
	return spawner;
}

Bool matchesCamouflageDetector(const Object *detector, const Object *stealthedSelf)
{
	if (!detector || !stealthedSelf || detector == stealthedSelf || detector->isEffectivelyDead())
		return FALSE;
	if (detector->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || detector->testStatus(OBJECT_STATUS_SOLD))
		return FALSE;
	if (stealthedSelf->getRelationship(detector) != ENEMIES)
		return FALSE;
	return s_camoDetectorFilter.matches(detector, stealthedSelf);
}

Bool canGiftObject(const Object *obj, const Player *src, const Player *dst)
{
	if (!globalSettings1COn() || !obj || !src || !dst || src == dst)
		return FALSE;
	if (obj->isEffectivelyDead() || obj->getControllingPlayer() != src)
		return FALSE;
	if (!s_giftAllowTransferToSkirmish && dst->getPlayerType() == PLAYER_COMPUTER)
		return FALSE;
	return s_giftAllowFilter.matchesForPlayer(obj, dst);
}

// Retail GiftManager::transfer (0x4E9D10, E1 + E2)
Int giftObjects(Player *src, Player *dst, const std::vector<ObjectID> &ids)
{
	if (!globalSettings1COn() || !src || !dst || src == dst || !TheGameLogic)
		return 0;
	if (!s_giftAllowTransferToSkirmish && dst->getPlayerType() == PLAYER_COMPUTER)
		return 0;
	Team *dstTeam = dst->getDefaultTeam();
	if (!dstTeam)
		return 0;
	Int count = 0;
	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (!canGiftObject(obj, src, dst))
			continue;
		obj->setTeam(dstTeam);
		++count;
	}
	return count;
}

const OrdersManagerData &ordersManagerData()
{
	return s_ordersData;
}

const Sage::Asset *buildPlacementShaderAsset()
{
	if (!TheSageAssetManager)
		return nullptr;
	if (s_ordersData.loaded && s_ordersData.buildPlacementShader.isNotEmpty())
		if (const Sage::Asset *a = TheSageAssetManager->find("ShaderOverride", s_ordersData.buildPlacementShader.str()))
			return a;
	return TheSageAssetManager->find("ShaderOverride", "ShaderOverride_BuildPlacementCursor");
}

const Sage::Asset *formationPreviewShaderAsset()
{
	if (!TheSageAssetManager)
		return nullptr;
	if (s_ordersData.loaded && s_ordersData.formationPreviewShader.isNotEmpty())
		if (const Sage::Asset *a = TheSageAssetManager->find("ShaderOverride", s_ordersData.formationPreviewShader.str()))
			return a;
	return TheSageAssetManager->find("ShaderOverride", "ShaderOverride_FormationPreview");
}

Int networkRunAheadSlack()
{
	return globalSettings1COn() ? s_networkRunAheadSlack : s_bootRunAheadSlack;
}

const ProjectilePathData *findProjectilePath(const char *name)
{
	if (!name || !name[0])
		return nullptr;
	for (const ProjectilePathData &pp : s_projectilePaths)
		if (_stricmp(pp.name.str(), name) == 0)
			return &pp;
	return nullptr;
}

Int projectilePathCount()
{
	return (Int)s_projectilePaths.size();
}

const EmotionTemplateData *findEmotionTemplate(const char *name)
{
	if (!name || !name[0])
		return nullptr;
	for (const EmotionTemplateData &et : s_emotionTemplates)
		if (_stricmp(et.name.str(), name) == 0)
			return &et;
	return nullptr;
}

Int emotionTemplateCount()
{
	return (Int)s_emotionTemplates.size();
}

} // namespace RA3GlobalSettings1C
