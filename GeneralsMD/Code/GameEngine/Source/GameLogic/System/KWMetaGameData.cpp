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
// KWMetaGameData.cpp -- OpenCNC SAGE 2.0 Kane's Wrath 1.02 Global Conquest
// isolated static data stores, map stream metadata loader, and ALAE2STR
// preset + custom StrikeForce persistence (0x004FFEB9, 0x004DC4F6,
// 0x004DC06A, 0x004EF22A, 0x005D41F6, 0x00464AAA).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/KWMetaGameData.h"

#include "Common/GlobalData.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <unordered_map>

namespace KWMetaGame
{

namespace
{

struct DataStores
{
	bool globalLoaded = false;
	bool mapLoaded = false;
	StaticDataSpec staticSpec;
	StrikeForceBuildTemplateSpec buildTemplates[SUBFACTION_COUNT];
	std::vector<OperationInfoSpec> operationsById; // indexed 0..MGOP_COUNT-1
	std::vector<OperationInfoSpec> activeOperations;
	std::vector<MapZoneSpec> mapZones;
	std::map<std::string, MetaBaseTemplateMeta> metaBases; // lowercase raw name -> meta
	std::map<std::string, StratBuildingObjectMeta> stratBuildings; // lowercase raw name -> meta
	std::vector<StrikeForceTemplateSpec> presetTemplates;
	std::vector<StrikeForceTemplateSpec> customTemplates;
	bool customLoaded = false;
	std::unordered_map<uint32_t, std::string> weakObjectHashToName;
	std::unordered_map<uint32_t, std::string> weakUpgradeHashToName;
};

DataStores &stores()
{
	static DataStores s;
	return s;
}

std::string toLowerAscii(const std::string &s)
{
	std::string out = s;
	for (char &c : out)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return out;
}

std::string userProfileDir()
{
	if (TheGlobalData && TheGlobalData->getPath_UserData().isNotEmpty())
	{
		std::string p = TheGlobalData->getPath_UserData().str();
		while (!p.empty() && (p.back() == '\\' || p.back() == '/'))
			p.pop_back();
		return p;
	}
	return ".";
}

std::string customStrikeForcesPath()
{
	return userProfileDir() + "\\KWCustomStrikeForces.dat";
}

std::string profileIniPath()
{
	return userProfileDir() + "\\KWMetagameProfile.ini";
}

void indexObjectAndUpgradeHashes(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	DataStores &st = stores();
	for (const Sage::Asset *a : mgr->database().all(Sage::hash("GameObject")))
	{
		if (!a)
			continue;
		const char *nm = a->instanceName();
		if (nm && *nm)
			st.weakObjectHashToName[a->instanceId] = nm;
	}
	for (const Sage::Asset *a : mgr->database().all(Sage::hash("UpgradeTemplate")))
	{
		if (!a)
			continue;
		const char *nm = a->instanceName();
		if (nm && *nm)
			st.weakUpgradeHashToName[a->instanceId] = nm;
	}
}

std::string resolveUpgradeHash(uint32_t h)
{
	if (h == 0)
		return std::string();
	const DataStores &st = stores();
	const auto it = st.weakUpgradeHashToName.find(h);
	return it != st.weakUpgradeHashToName.end() ? it->second : std::string();
}

void parseStaticDataAsset(const Sage::Asset &a, StaticDataSpec &out)
{
	const Sage::TokenObject t = Sage::TokenObject::root(a);
	if (!t.valid())
		return;
	out.loaded = true;
	out.tiberiumAveragingRange = t.getFloat("TiberiumAveragingRange", 50.0f);
	out.greenZoneCutoff = t.getFloat("GreenZoneCutoff", 10.0f);
	out.yellowZoneCutoff = t.getFloat("YellowZoneCutoff", 60.0f);
	out.battleMarker = t.getString("BattleMarker");
	out.autoresolveDamageOfBase = t.getFloat("AutoresolveDamageofBase", 1500.0f);
	out.maxAutoresolveAttacksPerBase = t.getU32("MaxAutoresolveAttacksPerBase", 15u);
	out.markerOffsetDistance = t.getFloat("MarkerOffsetDistance", 25.0f);
	out.moveLineTextureDistance = t.getFloat("MoveLineTextureDistance", 16.0f);
	out.moveLineWidth = t.getFloat("MoveLineWidth", 8.0f);
	out.moveTurnMarker = t.getString("MoveTurnMarker");
	out.moveLineTexture = t.getString("MoveLineTexture");

	out.gdiPercentOfWorldOwned = t.getFloat("GDIPercentOfWorldOwned", 0.33f);
	out.nodPercentOfCitiesAt100Unrest = t.getFloat("NODPercentOfCitiesAt100Unrest", 0.615f);
	out.alienNumberOfTowersOwned = t.getFloat("ALIENNumberOfTowersOwned", 9.0f);
	out.gdiPercentOfWorldOwnedEasy = t.getFloat("GDIPercentOfWorldOwnedEASY", out.gdiPercentOfWorldOwned);
	out.nodPercentOfCitiesAt100UnrestEasy = t.getFloat("NODPercentOfCitiesAt100UnrestEASY", out.nodPercentOfCitiesAt100Unrest);
	out.alienNumberOfTowersOwnedEasy = t.getFloat("ALIENNumberOfTowersOwnedEASY", out.alienNumberOfTowersOwned);
	out.gdiPercentOfWorldOwnedHard = t.getFloat("GDIPercentOfWorldOwnedHARD", out.gdiPercentOfWorldOwned);
	out.nodPercentOfCitiesAt100UnrestHard = t.getFloat("NODPercentOfCitiesAt100UnrestHARD", out.nodPercentOfCitiesAt100Unrest);
	out.alienNumberOfTowersOwnedHard = t.getFloat("ALIENNumberOfTowersOwnedHARD", out.alienNumberOfTowersOwned);

	out.gdiIonBlastTier2BaseDestruction = t.getFloat("MetaGDIIonBlastTier2BaseDestruction", 1.0f);
	out.gdiIonBlastTier3BaseDestruction = t.getFloat("MetaGDIIonBlastTier3BaseDestruction", 1.0f);
	out.gdiIonBlastMediumSFDestruction = t.getFloat("MetaGDIIonBlastMediumStrikeForceDestruction", 0.75f);
	out.gdiIonBlastHeavySFDestruction = t.getFloat("MetaGDIIonBlastHeavyStrikeForceDestruction", 0.75f);
	out.gdiIonBlastMetaUnitSFDestruction = t.getFloat("MetaGDIIonBlastMetaUnitStrikeForceDestruction", 0.50f);
	out.gdiOrcaStrikeLightSFDestruction = t.getFloat("MetaGDIOrcaStrikeLightStrikeForceDestruction", 0.50f);
	out.gdiOrcaStrikeMediumSFDestruction = t.getFloat("MetaGDIOrcaStrikeMediumStrikeForceDestruction", 0.35f);
	out.gdiOrcaStrikeHeavySFDestruction = t.getFloat("MetaGDIOrcaStrikeHeavyStrikeForceDestruction", 0.25f);
	out.gdiOrcaStrikeMetaUnitSFDestruction = t.getFloat("MetaGDIOrcaStrikeMetaUnitStrikeForceDestruction", 0.20f);
	out.gdiRefugeeAidUnrestMod = t.getFloat("MetaGDIRefugeeAidUnrestModificationAmount", -25.0f);
	out.gdiOrcaStrikeBuildingsToDestroy = t.getInt("MetaGDIOrcaStrikeNumberOfBuildingsToDestroy", 2);
	out.gdiStateOfEmergencyOPToGive = t.getInt("MetaGDIStateOfEmergencyNumberOfOPToGive", 0);
	out.gdiStateOfEmergencyOPToTake = t.getInt("MetaGDIStateOfEmergenctNumberOfOPToTake", 0);
	out.gdiEmergencyCleanupTibDamage = t.getFloat("MetaGDIEmergencyCleanupAmountToDamageTiberiumBy", 25.0f);
	out.gdiZocomInfiltrationTibDamage = t.getFloat("MetaGDIZOCOMInfiltrationAmountToDamageTiberiumBy", 25.0f);
	out.gdiZocomInfiltrationBaseDamagePct = t.getFloat("MetaGDIZOCOMInfiltrationPercentOfDamageToBase", 0.25f);
	out.gdiZocomInfiltrationSFDamagePct = t.getFloat("MetaGDIZOCOMInfiltrationPercentOfDamageToStrikeForce", 0.25f);

	out.nodRaiseInsurrectionUnrestMod = t.getFloat("MetaNODRaiseInsurrectionUnrestModifier", 30.0f);
	out.nodTibProductionSurgeTibMod = t.getFloat("MetaNODTiberiumProductionSurgeTiberiumModifier", 0.25f);
	out.nodTibProductionSurgeOPMod = t.getInt("MetaNODTiberiumProductionSurgeOPModifier", 0);
	out.nodVertigoStrikeBuildingsToDestroy = t.getInt("MetaNODVertigoStrikeNumberOfBuildingsToDestroy", 2);
	out.nodFuryOfNodUnrestMod = t.getFloat("MetaNODTheFuryOfNodUnrestModifier", 35.0f);
	out.nodFuryOfNodTroopDamagePct = t.getFloat("MetaNODTheFuryOfNodPercentageOfTroopDamage", 0.25f);
	out.nodSabotageChanceOfSuccess = t.getFloat("MetaNODSabotageChanceOfSuccess", 0.75f);
	out.nodNuclearMissileTier2BaseDestruction = t.getFloat("MetaNODNuclearMissleTier2BaseDestruction", 1.0f);
	out.nodNuclearMissileTier3BaseDestruction = t.getFloat("MetaNODNuclearMissleTier3BaseDestruction", 1.0f);
	out.nodNuclearMissileMediumSFDestruction = t.getFloat("MetaNODNuclearMissleMediumStrikeForceDestruction", 0.75f);
	out.nodNuclearMissileHeavySFDestruction = t.getFloat("MetaNODNuclearMissleHeavyStrikeForceDestruction", 0.75f);
	out.nodNuclearMissileMetaUnitSFDestruction = t.getFloat("MetaGNODNuclearMissleMetaUnitStrikeForceDestruction", 0.50f);
	out.nodVertigoStrikeLightSFDestruction = t.getFloat("MetaNODVertigoStrikeLightStrikeForceDestruction", 0.50f);
	out.nodVertigoStrikeMediumSFDestruction = t.getFloat("MetaNODVertigoStrikeMediumStrikeForceDestruction", 0.35f);
	out.nodVertigoStrikeHeavySFDestruction = t.getFloat("MetaNODVertigoStrikeHeavyStrikeForceDestruction", 0.25f);
	out.nodVertigoStrikeMetaUnitSFDestruction = t.getFloat("MetaGNODVertigoStrikeMetaUnitStrikeForceDestruction", 0.20f);

	out.scrinEradicatePopulationMod = t.getFloat("MetaSCRINEradicatePopulationModifier", -35.0f);
	out.scrinIchorInjectionTiberiumMod = t.getFloat("MetaSCRINIchorInjectionTiberiumModifier", 40.0f);
	out.startingPlayerOpsPoints = t.getU32("StartingPlayerOpsPoints", 0u);
	out.startingPlayerMaxTiberium = t.getU32("StartingPlayerMaxTiberium", 30000u);
	out.startingPlayerTiberium = t.getU32("StartingPlayerTiberium", 6000u);
	out.startingPlayerFreeTiberiumPerTurn = t.getU32("StartingPlayerFREETiberiumPerTurn", 500u);
	out.scrinIonSuperStormBaseDestruction = t.getFloat("MetaSCRINIonSuperStormBaseDestruction", 0.30f);
	out.scrinIonSuperStormSFDestruction = t.getFloat("MetaSCRINIonSuperStormStrikeForceDestruction", 0.30f);
	out.scrinPlanetaryBombardmentBaseDestruction = t.getFloat("MetaSCRINPlanetaryBombardmentBaseDestruction", 0.60f);
	out.scrinPlanetaryBombardmentSFDestruction = t.getFloat("MetaSCRINPlanetaryBombardmentStrikeForceDestruction", 0.60f);
	out.scrinPlanetaryBombardmentPopReductionPct = t.getFloat("MetaSCRINPlanetaryBombardmentPopulationReductionPercent", 0.50f);
	out.scrinRiftGeneratorTier2BaseDestruction = t.getFloat("MetaSCRINRiftGeneratorTier2BaseDestruction", 1.0f);
	out.scrinRiftGeneratorTier3BaseDestruction = t.getFloat("MetaSCRINRiftGeneratorTier3BaseDestruction", 1.0f);
	out.scrinRiftGeneratorMediumSFDestruction = t.getFloat("MetaSCRINRiftGeneratorMediumStrikeForceDestruction", 0.75f);
	out.scrinRiftGeneratorHeavySFDestruction = t.getFloat("MetaSCRINRiftGeneratorHeavyStrikeForceDestruction", 0.75f);
	out.scrinRiftGeneratorMetaUnitSFDestruction = t.getFloat("MetaSCRINRiftGeneratorMetaUnitStrikeForceDestruction", 0.50f);

	out.summonSFBlackHandT1 = t.getString("SummonSFBlackHandT1");
	out.summonSFBlackHandT2 = t.getString("SummonSFBlackHandT2");
	out.summonSFBlackHandT3 = t.getString("SummonSFBlackHandT3");
	out.summonSFMarkedOfKane = t.getString("SummonSFMarkedOfKane");
	out.summonSFKaneLives = t.getString("SummonSFKaneLives");
	out.summonSFSpecialForces = t.getString("SummonSFSpecialForces");
	out.summonSFAlienDropship = t.getString("SummonSFAlienDropship");

	out.maximumAOIRadius = t.getFloat("MaximumAOIRadius", 300.0f);
	static const char *const kAllowStratFields[5] = {
		"AllowStratBuilding1Upgrade", "AllowStratBuilding2Upgrade", "AllowStratBuilding3Upgrade",
		"AllowStratBuilding4Upgrade", "AllowStratBuilding5Upgrade"
	};
	for (int i = 0; i < 5; ++i)
		out.allowStratBuildingUpgrade[i] = resolveUpgradeHash(t.getId(kAllowStratFields[i]));

	out.tempAirfieldBySubfaction[SUBFACTION_GDI] = resolveWeakObjectName(t.getId("GDI_TempAirfield"));
	out.tempAirfieldBySubfaction[SUBFACTION_STEEL_TALONS] = resolveWeakObjectName(t.getId("STEEL_TempAirfield"));
	out.tempAirfieldBySubfaction[SUBFACTION_ZOCOM] = resolveWeakObjectName(t.getId("ZOCOM_TempAirfield"));
	out.tempAirfieldBySubfaction[SUBFACTION_NOD] = resolveWeakObjectName(t.getId("NOD_TempAirfield"));
	out.tempAirfieldBySubfaction[SUBFACTION_BLACK_HAND] = resolveWeakObjectName(t.getId("BHAND_TempAirfield"));
	out.tempAirfieldBySubfaction[SUBFACTION_MARKED_OF_KANE] = resolveWeakObjectName(t.getId("MARKED_TempAirfield"));

	out.tempBaseHubBySubfaction[SUBFACTION_GDI] = resolveWeakObjectName(t.getId("GDI_TempBaseHub"));
	out.tempBaseHubBySubfaction[SUBFACTION_STEEL_TALONS] = resolveWeakObjectName(t.getId("STEEL_TempBaseHub"));
	out.tempBaseHubBySubfaction[SUBFACTION_ZOCOM] = resolveWeakObjectName(t.getId("ZOCOM_TempBaseHub"));
	out.tempBaseHubBySubfaction[SUBFACTION_NOD] = resolveWeakObjectName(t.getId("NOD_TempBaseHub"));
	out.tempBaseHubBySubfaction[SUBFACTION_BLACK_HAND] = resolveWeakObjectName(t.getId("BHAND_TempBaseHub"));
	out.tempBaseHubBySubfaction[SUBFACTION_MARKED_OF_KANE] = resolveWeakObjectName(t.getId("MARKED_TempBaseHub"));

	out.rigBySubfaction[SUBFACTION_GDI] = resolveWeakObjectName(t.getId("GDI_Rig"));
	out.battleBaseBySubfaction[SUBFACTION_GDI] = resolveWeakObjectName(t.getId("GDI_BattleBase"));
	out.rigBySubfaction[SUBFACTION_STEEL_TALONS] = resolveWeakObjectName(t.getId("STEEL_Rig"));
	out.battleBaseBySubfaction[SUBFACTION_STEEL_TALONS] = resolveWeakObjectName(t.getId("STEEL_BattleBase"));
	out.rigBySubfaction[SUBFACTION_ZOCOM] = resolveWeakObjectName(t.getId("ZOCOM_Rig"));
	out.battleBaseBySubfaction[SUBFACTION_ZOCOM] = resolveWeakObjectName(t.getId("ZOCOM_BattleBase"));

	out.basePlacementRadius = t.getFloat("BasePlacementRadius", 120.0f);
	out.baseStartingValue = t.getFloat("BaseStartingValue", 2000.0f);
	out.tiberiumPointValue = t.getInt("TiberiumPointValue", 10);
	out.cityPointValue = t.getInt("CityPointValue", 20);
	out.highPointThreshold = t.getInt("HighPointThreshold", 100);
	out.lowPointThreshold = t.getInt("LowPointThreshold", 40);
	out.minTiberiumValueOfNode = t.getFloat("MinTiberiumValueOfNode", 10.0f);
	out.tiberiumValueOfNode = t.getFloat("TiberiumValueOfNode", 100.0f);
	out.skirmishLoadingScreen = t.getString("SkirmishLoadingScreen");
	out.unresolvedBattleRefreshFrames = t.getInt("UnresolvedBattle", 45);
	out.tiberiumGrowthThresholdPercent = t.getFloat("TiberiumGrowthThresholdPercent", 0.50f);
	out.tiberiumAdjacencyDist = t.getFloat("TiberiumAdjacencyDist", 120.0f);
	out.tiberiumGrowthAmount = t.getFloat("TiberuimGrowthAmount", 5.0f);

	static const char *const kAIBaseValFields[7] = {
		"MGAIBaseValue0", "MGAIBaseValue1", "MGAIBaseValue2", "MGAIBaseValue3",
		"MGAIBaseValue4", "MGAIBaseValue5", "MGAIBaseValue6"
	};
	for (int i = 0; i < 7; ++i)
		out.mgAIBaseValue[i] = t.getInt(kAIBaseValFields[i], 0);
}

void parseBuildChoiceList(const Sage::TokenObject &parent, const char *listField, int category, std::vector<StrikeForceChoiceUnit> &out)
{
	out.clear();
	const Sage::TokenObject container = parent.object(listField);
	if (!container.valid())
		return;
	for (const Sage::TokenObject &el : container.list("StrikeForceElementTemplate"))
	{
		StrikeForceChoiceUnit u;
		u.objectHash = el.getId("Object");
		u.objectName = resolveWeakObjectName(u.objectHash);
		u.cost = el.getInt("Cost", 0);
		u.tier = std::max(1, std::min(3, (int)el.getInt("Tier", 1)));
		u.maximum = std::max(1, (int)el.getInt("Maximum", 30));
		u.popCount = std::max(1, (int)el.getInt("PopCount", 1));
		u.displayNameKey = el.getString("DisplayName");
		u.descriptionKey = el.getString("Description");
		u.typeDescriptionKey = el.getString("TypeDescription");
		u.buttonImage = el.getString("ButtonImage");
		u.category = category;
		if (u.objectHash != 0)
			out.push_back(std::move(u));
	}
}

void parseBuildTemplateAsset(const Sage::Asset &a)
{
	if (!a.data || a.size == 0)
		return;
	const Sage::TokenObject t = Sage::TokenObject::root(a);
	if (!t.valid())
		return;
	const std::string side = t.getString("Side");
	int sub = subfactionFromString(side.c_str());
	if (sub < 0)
		sub = subfactionFromString(a.instanceName());
	if (sub < 0 || sub >= SUBFACTION_COUNT)
		return;

	StrikeForceBuildTemplateSpec &dst = stores().buildTemplates[sub];
	dst.valid = true;
	dst.instanceName = a.instanceName();
	dst.side = side;
	dst.subfaction = sub;
	dst.tierCost[0] = t.getInt("UltraLightCost", 1000);
	dst.tierCost[1] = t.getInt("LightCost", 2500);
	dst.tierCost[2] = t.getInt("MediumCost", 5000);
	dst.tierCost[3] = t.getInt("HeavyCost", 8000);
	dst.tierCost[4] = t.getInt("UltraHeavyCost", 15000);
	dst.mapRep[0] = resolveWeakObjectName(t.getId("UltraLightMapRep"));
	dst.mapRep[1] = resolveWeakObjectName(t.getId("LightMapRep"));
	dst.mapRep[2] = resolveWeakObjectName(t.getId("MediumMapRep"));
	dst.mapRep[3] = resolveWeakObjectName(t.getId("HeavyMapRep"));
	dst.mapRep[4] = resolveWeakObjectName(t.getId("UltraHeavyMapRep"));
	dst.maxPop = std::max(1, (int)t.getInt("MaxPop", 50));

	parseBuildChoiceList(t, "Support", 0, dst.support);
	parseBuildChoiceList(t, "Infantry", 1, dst.infantry);
	parseBuildChoiceList(t, "Vehicles", 2, dst.vehicles);
	parseBuildChoiceList(t, "Aircraft", 3, dst.aircraft);
}

void parseOperationInfoAsset(const Sage::Asset &a)
{
	if (!a.data || a.size == 0)
		return;
	const Sage::TokenObject t = Sage::TokenObject::root(a);
	if (!t.valid())
		return;
	const int id = t.getInt("ID", MGOP_INVALID);
	if (id < 0 || id >= MGOP_COUNT)
		return;
	DataStores &st = stores();
	if ((int)st.operationsById.size() < MGOP_COUNT)
		st.operationsById.resize(MGOP_COUNT);

	OperationInfoSpec &op = st.operationsById[id];
	op.valid = true;
	op.id = id;
	op.instanceName = a.instanceName();
	op.nameKey = t.getString("Name");
	op.descriptionKey = t.getString("Description");
	op.markerTemplateName = t.getString("MarkerTemplateName");
	op.objectMarkerTemplateName = t.getString("ObjectMarkerTemplateName");
	if (const Sage::Asset *np = t.getRef("NotificationPower"))
	{
		op.notificationPowerName = np->instanceName();
		if (np->data && np->size > 0)
		{
			const Sage::TokenObject npt = Sage::TokenObject::root(*np);
			if (npt.valid())
				op.notificationRadius = npt.getFloat("RadiusCursorRadius", 0.0f);
		}
	}
	op.turnsToComplete = t.getU32("TurnsToComplete", 0u);
	op.turnsToCoolDown = t.getU32("TurnsToCoolDown", 0u);
	const std::vector<uint32_t> flags = t.getFlags("PowerPrereqs", 1);
	op.powerPrereqs = flags.empty() ? 0u : flags[0];
	op.effectLength = t.getFloat("EffectLength", 0.0f);
	op.isInstantCast = t.getBool("IsInstantCast", false);
	op.isRepeating = t.getBool("IsRepeating", false);
	for (int f = 0; f < SUBFACTION_COUNT; ++f)
		op.factionalCost[f] = 0;
	for (const Sage::TokenObject &fc : t.list("FactionalCost"))
	{
		const int fac = fc.getInt("Faction", -1);
		if (fac >= 0 && fac < SUBFACTION_COUNT)
			op.factionalCost[fac] = fc.getInt("Cost", 0);
	}
}

void parseMapZoneAsset(const Sage::Asset &a)
{
	if (!a.data || a.size == 0)
		return;
	const Sage::TokenObject t = Sage::TokenObject::root(a);
	if (!t.valid())
		return;
	std::string nm = t.getString("Name");
	if (nm.empty())
		nm = a.instanceName();
	if (nm.empty())
		return;

	MapZoneSpec zone;
	zone.name = nm;
	static const char *const kGroupFields[3] = { "Group2Player", "Group3Player", "Group4Player" };
	static const char *const kTibFields[3] = { "GreenGroup", "YellowGroup", "RedGroup" };
	for (int pg = 0; pg < 3; ++pg)
	{
		const Sage::TokenObject pgObj = t.object(kGroupFields[pg]);
		if (!pgObj.valid())
			continue;
		for (int tz = 0; tz < 3; ++tz)
		{
			const Sage::TokenObject tzObj = pgObj.object(kTibFields[tz]);
			if (!tzObj.valid())
				continue;
			for (const Sage::TokenObject &me : tzObj.list("MapEntry"))
			{
				const std::string mn = me.getString("MapName");
				if (!mn.empty())
					zone.maps[pg][tz].push_back(mn);
			}
		}
	}
	DataStores &st = stores();
	for (MapZoneSpec &existing : st.mapZones)
	{
		if (_stricmp(existing.name.c_str(), zone.name.c_str()) == 0)
		{
			existing = std::move(zone);
			return;
		}
	}
	st.mapZones.push_back(std::move(zone));
}

void scanStrategicGameObjectMeta(SageAssetManager *mgr)
{
	if (!mgr)
		return;
	DataStores &st = stores();
	for (const Sage::Asset *go : mgr->database().all(Sage::hash("GameObject")))
	{
		if (!go || !go->data || go->size == 0)
			continue;
		const Sage::TokenObject t = Sage::TokenObject::root(*go);
		if (!t.valid())
			continue;

		// Scan Body for MetaBaseBody (0x1425AB30)
		const Sage::TokenObject bodyContainer = t.object("Body");
		std::vector<Sage::TokenObject> bodies = t.list("Body");
		if (bodies.empty() && bodyContainer.valid())
			bodies.push_back(bodyContainer);
		for (const Sage::TokenObject &b : bodies)
		{
			if (!b.isType("MetaBaseBody"))
				continue;
			MetaBaseTemplateMeta mb;
			mb.objectName = go->instanceName();
			mb.maxHealth = b.getFloat("MaxHealth", 1000.0f);
			mb.influenceRadiusTier1 = b.getFloat("InfluenceRadius", 100.0f);
			mb.influenceRadiusTier2 = b.getFloat("InfluenceRadiusTier2", mb.influenceRadiusTier1);
			mb.influenceRadiusTier3 = b.getFloat("InfluenceRadiusTier3", mb.influenceRadiusTier2);
			mb.influenceDecayWithRange = b.getFloat("InfluenceDecayWithRange", 0.0f);
			mb.tiberiumInfluence[0] = b.getFloat("TiberiumInfluence", 0.0f);
			mb.tiberiumInfluence[1] = b.getFloat("Tier2TiberiumInfluence", mb.tiberiumInfluence[0]);
			mb.tiberiumInfluence[2] = b.getFloat("Tier3TiberiumInfluence", mb.tiberiumInfluence[1]);
			mb.populationInfluence[0] = b.getFloat("PopulationInfluence", 0.0f);
			mb.populationInfluence[1] = b.getFloat("Tier2PopulationInfluence", mb.populationInfluence[0]);
			mb.populationInfluence[2] = b.getFloat("Tier3PopulationInfluence", mb.populationInfluence[1]);
			mb.unrestInfluence[0] = b.getFloat("UnrestInfluence", 0.0f);
			mb.unrestInfluence[1] = b.getFloat("Tier2UnrestInfluence", mb.unrestInfluence[0]);
			mb.unrestInfluence[2] = b.getFloat("Tier3UnrestInfluence", mb.unrestInfluence[1]);
			mb.tierTiberiumProduction[0] = b.getU32("Tier1TiberiumProduction", 0u);
			mb.tierTiberiumProduction[1] = b.getU32("Tier2TiberiumProduction", 0u);
			mb.tierTiberiumProduction[2] = b.getU32("Tier3TiberiumProduction", 0u);
			mb.startingTier = std::max(1, std::min(3, (int)b.getInt("StartingTier", 1)));
			mb.startWithStratBuilding = b.getInt("StartWithStratBuilding", 0);
			mb.startWithDefenses = b.getBool("StartWithDefenses", false);
			mb.startWithPowerPlants = b.getBool("StartWithPowerPlants", false);
			mb.startDamaged = b.getBool("StartDamaged", false);
			mb.specialTiberiumInfluence = b.getBool("SpecialTiberiumInfluence", false);

			static const char *const kBaseStratUpg[5] = {
				"BaseStrat1Upgrade", "BaseStrat2Upgrade", "BaseStrat3Upgrade", "BaseStrat4Upgrade", "BaseStrat5Upgrade"
			};
			static const char *const kUpgBaseStrat[5] = {
				"UpgradeBaseStrat1", "UpgradeBaseStrat2", "UpgradeBaseStrat3", "UpgradeBaseStrat4", "UpgradeBaseStrat5"
			};
			for (int i = 0; i < 5; ++i)
			{
				mb.baseStratUpgrade[i] = resolveUpgradeHash(b.getId(kBaseStratUpg[i]));
				mb.upgradeBaseStratObject[i] = resolveWeakObjectName(b.getId(kUpgBaseStrat[i]));
			}
			static const char *const kTierBaseFields[3] = { "Tier1Base", "Tier2Base", "Tier3Base" };
			static const char *const kTierDefFields[3] = { "Tier1BaseDefense", "Tier2BaseDefense", "Tier3BaseDefense" };
			for (int tierIdx = 0; tierIdx < 3; ++tierIdx)
			{
				for (uint32_t h : b.ids(kTierBaseFields[tierIdx]))
				{
					const std::string nm = resolveWeakObjectName(h);
					if (!nm.empty())
						mb.tierBaseObjects[tierIdx].push_back(nm);
				}
				for (uint32_t h : b.ids(kTierDefFields[tierIdx]))
				{
					const std::string nm = resolveWeakObjectName(h);
					if (!nm.empty())
						mb.tierBaseDefenseObjects[tierIdx].push_back(nm);
				}
			}
			for (uint32_t h : b.ids("UpgradeBasePower"))
			{
				const std::string nm = resolveWeakObjectName(h);
				if (!nm.empty())
					mb.upgradeBasePowerObjects.push_back(nm);
			}
			for (uint32_t h : b.ids("StartingBase"))
			{
				const std::string nm = resolveWeakObjectName(h);
				if (!nm.empty())
					mb.startingBaseObjects.push_back(nm);
			}
			st.metaBases[toLowerAscii(mb.objectName)] = std::move(mb);
		}

		// Scan Behaviors for MetaGameStratButtonInfo (0x68651C22)
		for (const Sage::TokenObject &m : t.list("Behaviors"))
		{
			if (!m.isType("MetaGameStratButtonInfo"))
				continue;
			StratBuildingObjectMeta sb;
			sb.objectName = go->instanceName();
			sb.descriptionKey = m.getString("MetaGameDescription");
			sb.typeDescriptionKey = m.getString("MetaGameTypeDescription");
			sb.buildCost = (int)t.getNumber("BuildCost", 1500.0f);
			for (const Sage::TokenObject &pw : m.list("Powers"))
			{
				StratButtonPowerSpec p;
				p.image = pw.getString("Image");
				p.titleKey = pw.getString("Title");
				p.descriptionKey = pw.getString("Description");
				p.typeDescriptionKey = pw.getString("TypeDescription");
				p.metaGameOp = pw.getInt("MetaGameOp", MGOP_INVALID);
				sb.powers.push_back(std::move(p));
			}
			st.stratBuildings[toLowerAscii(sb.objectName)] = std::move(sb);
		}
	}
}

// ---------------------------------------------------------------------------
// ALAE2STR Binary Reader & Writer (0x005D41F6, verified 83 templates, 0 diff)
// ---------------------------------------------------------------------------
struct BinaryBufReader
{
	const uint8_t *data = nullptr;
	size_t size = 0;
	size_t pos = 0;

	bool has(size_t n) const { return pos + n <= size; }
	uint8_t u8()
	{
		return has(1) ? data[pos++] : 0;
	}
	uint16_t u16()
	{
		if (!has(2))
			return 0;
		const uint16_t v = static_cast<uint16_t>(data[pos]) | (static_cast<uint16_t>(data[pos + 1]) << 8);
		pos += 2;
		return v;
	}
	uint32_t u32()
	{
		if (!has(4))
			return 0;
		const uint32_t v = static_cast<uint32_t>(data[pos])
			| (static_cast<uint32_t>(data[pos + 1]) << 8)
			| (static_cast<uint32_t>(data[pos + 2]) << 16)
			| (static_cast<uint32_t>(data[pos + 3]) << 24);
		pos += 4;
		return v;
	}
	std::string astr()
	{
		size_t ln = u8();
		if (ln == 0xFF)
			ln = u16();
		if (!has(ln))
		{
			pos = size;
			return std::string();
		}
		std::string s(reinterpret_cast<const char *>(data + pos), ln);
		pos += ln;
		return s;
	}
	UnicodeString ustr(std::string &outAsciiFallback)
	{
		size_t ln = u8();
		if (ln == 0xFF)
			ln = u16();
		if (!has(ln * 2))
		{
			pos = size;
			outAsciiFallback.clear();
			return UnicodeString::TheEmptyString;
		}
		UnicodeString ws;
		outAsciiFallback.clear();
		outAsciiFallback.reserve(ln);
		for (size_t i = 0; i < ln; ++i)
		{
			const WideChar wc = static_cast<WideChar>(
				static_cast<uint16_t>(data[pos + i * 2]) | (static_cast<uint16_t>(data[pos + i * 2 + 1]) << 8));
			ws.concat(wc);
			outAsciiFallback.push_back((wc >= 32 && wc < 127) ? static_cast<char>(wc) : '_');
		}
		pos += ln * 2;
		return ws;
	}
};

void writeU8(std::vector<uint8_t> &out, uint8_t v) { out.push_back(v); }
void writeU16(std::vector<uint8_t> &out, uint16_t v)
{
	out.push_back(static_cast<uint8_t>(v & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
}
void writeU32(std::vector<uint8_t> &out, uint32_t v)
{
	out.push_back(static_cast<uint8_t>(v & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 16) & 0xFF));
	out.push_back(static_cast<uint8_t>((v >> 24) & 0xFF));
}
void writeAStr(std::vector<uint8_t> &out, const std::string &s)
{
	const size_t ln = std::min<size_t>(s.size(), 65534);
	if (ln < 0xFF)
		writeU8(out, static_cast<uint8_t>(ln));
	else
	{
		writeU8(out, 0xFF);
		writeU16(out, static_cast<uint16_t>(ln));
	}
	out.insert(out.end(), s.begin(), s.begin() + ln);
}
void writeUStr(std::vector<uint8_t> &out, const UnicodeString &ws, const std::string &asciiFallback)
{
	std::vector<uint16_t> chars;
	if (!ws.isEmpty())
	{
		const Int len = ws.getLength();
		for (Int i = 0; i < len; ++i)
			chars.push_back(static_cast<uint16_t>(ws.getCharAt(i)));
	}
	else
	{
		for (unsigned char ch : asciiFallback)
			chars.push_back(static_cast<uint16_t>(ch));
	}
	const size_t ln = std::min<size_t>(chars.size(), 65534);
	if (ln < 0xFF)
		writeU8(out, static_cast<uint8_t>(ln));
	else
	{
		writeU8(out, 0xFF);
		writeU16(out, static_cast<uint16_t>(ln));
	}
	for (size_t i = 0; i < ln; ++i)
		writeU16(out, chars[i]);
}

bool parseALAE2STRBuffer(const std::vector<uint8_t> &rawInput, bool isCustomFlag, std::vector<StrikeForceTemplateSpec> &outList)
{
	if (rawInput.size() < 22)
		return false;
	std::vector<uint8_t> decomp;
	const uint8_t *bufPtr = rawInput.data();
	size_t bufLen = rawInput.size();
	if (bufLen >= 8 && std::memcmp(bufPtr, "EAR\0", 4) == 0)
	{
		std::string err;
		if (!Sage::refPackDecompress(bufPtr + 8, bufLen - 8, decomp, err))
			return false;
		bufPtr = decomp.data();
		bufLen = decomp.size();
	}
	else if (Sage::isRefPack(bufPtr, bufLen))
	{
		std::string err;
		if (!Sage::refPackDecompress(bufPtr, bufLen, decomp, err))
			return false;
		bufPtr = decomp.data();
		bufLen = decomp.size();
	}
	if (bufLen < 22 || std::memcmp(bufPtr, "ALAE2STR", 8) != 0)
		return false;

	BinaryBufReader r{ bufPtr, bufLen, 8 };
	/* hdr1 = */ r.u32();
	/* hdr2 = */ r.u32();
	/* outerVer = */ r.u8();
	/* innerVer = */ r.u8();
	const uint32_t numBuckets = r.u32();
	for (uint32_t b = 0; b < numBuckets && r.has(8); ++b)
	{
		const int bucketSub = static_cast<int>(r.u32());
		const uint32_t numTmpl = r.u32();
		for (uint32_t t = 0; t < numTmpl && r.has(6); ++t)
		{
			/* tmplVer = */ r.u8();
			StrikeForceTemplateSpec spec;
			spec.wideName = r.ustr(spec.id);
			spec.subfaction = static_cast<int>(r.u32());
			if (spec.subfaction < 0 || spec.subfaction >= SUBFACTION_COUNT)
				spec.subfaction = (bucketSub >= 0 && bucketSub < SUBFACTION_COUNT) ? bucketSub : SUBFACTION_GDI;
			spec.flags = r.u8();
			spec.isCustom = isCustomFlag;
			const uint32_t numElem = r.u32();
			for (uint32_t e = 0; e < numElem && r.has(6); ++e)
			{
				const uint8_t elemVer = r.u8();
				StrikeForceElementSpec el;
				el.objectHash = r.u32();
				el.objectName = resolveWeakObjectName(el.objectHash);
				if (elemVer >= 2)
				{
					el.displayNameKey = r.astr();
					el.descriptionKey = r.astr();
					el.typeDescriptionKey = r.astr();
				}
				if (elemVer >= 3)
					el.buttonImage = r.astr();
				el.count = std::max(1, static_cast<int>(r.u8()));
				spec.elements.push_back(std::move(el));
			}
			if (!spec.id.empty() && !spec.elements.empty())
				outList.push_back(std::move(spec));
		}
	}
	return true;
}

bool serializeALAE2STRFile(const std::string &filePath, const std::vector<StrikeForceTemplateSpec> &templates)
{
	std::vector<uint8_t> out;
	out.insert(out.end(), { 'A', 'L', 'A', 'E', '2', 'S', 'T', 'R' });
	writeU32(out, 1u);
	writeU32(out, 0u);
	writeU8(out, 1u);
	writeU8(out, 1u);
	writeU32(out, SUBFACTION_COUNT);
	for (int sub = 0; sub < SUBFACTION_COUNT; ++sub)
	{
		writeU32(out, static_cast<uint32_t>(sub));
		std::vector<const StrikeForceTemplateSpec *> bucket;
		for (const StrikeForceTemplateSpec &t : templates)
			if (t.subfaction == sub)
				bucket.push_back(&t);
		writeU32(out, static_cast<uint32_t>(bucket.size()));
		for (const StrikeForceTemplateSpec *tp : bucket)
		{
			writeU8(out, 2u);
			writeUStr(out, tp->wideName, tp->id);
			writeU32(out, static_cast<uint32_t>(tp->subfaction));
			writeU8(out, tp->flags);
			writeU32(out, static_cast<uint32_t>(tp->elements.size()));
			for (const StrikeForceElementSpec &el : tp->elements)
			{
				writeU8(out, 3u);
				const uint32_t h = el.objectHash != 0 ? el.objectHash : Sage::instanceHash(el.objectName.c_str());
				writeU32(out, h);
				writeAStr(out, el.displayNameKey);
				writeAStr(out, el.descriptionKey);
				writeAStr(out, el.typeDescriptionKey);
				writeAStr(out, el.buttonImage);
				writeU8(out, static_cast<uint8_t>(std::max(1, std::min(255, el.count))));
			}
		}
	}
	FILE *fp = std::fopen(filePath.c_str(), "wb");
	if (!fp)
		return false;
	const size_t written = std::fwrite(out.data(), 1, out.size(), fp);
	std::fclose(fp);
	return written == out.size();
}

void ensureCustomStrikeForcesLoaded()
{
	DataStores &st = stores();
	if (st.customLoaded)
		return;
	st.customLoaded = true;
	st.customTemplates.clear();
	const std::string path = customStrikeForcesPath();
	FILE *fp = std::fopen(path.c_str(), "rb");
	if (!fp)
		return;
	std::fseek(fp, 0, SEEK_END);
	const long sz = std::ftell(fp);
	std::fseek(fp, 0, SEEK_SET);
	if (sz > 0 && sz < 16 * 1024 * 1024)
	{
		std::vector<uint8_t> buf(static_cast<size_t>(sz));
		if (std::fread(buf.data(), 1, buf.size(), fp) == buf.size())
			parseALAE2STRBuffer(buf, true, st.customTemplates);
	}
	std::fclose(fp);
}

const StrikeForceChoiceUnit *findChoiceInBuildTemplate(const StrikeForceBuildTemplateSpec *bt, uint32_t objHash, const std::string &objName)
{
	if (!bt || !bt->valid)
		return nullptr;
	const std::vector<StrikeForceChoiceUnit> *cats[4] = { &bt->support, &bt->infantry, &bt->vehicles, &bt->aircraft };
	for (const auto *vec : cats)
	{
		for (const StrikeForceChoiceUnit &cu : *vec)
		{
			if ((objHash != 0 && cu.objectHash == objHash)
				|| (!objName.empty() && _stricmp(cu.objectName.c_str(), objName.c_str()) == 0))
				return &cu;
		}
	}
	return nullptr;
}

} // namespace

// ---------------------------------------------------------------------------
// StrikeForceTemplateSpec calculations (0x004D0EAD / 0x004EFEE2 / 0x00847BCD)
// ---------------------------------------------------------------------------
int StrikeForceTemplateSpec::totalUnitCount() const
{
	int total = 0;
	for (const StrikeForceElementSpec &e : elements)
		total += std::max(0, e.count);
	return total;
}

int StrikeForceTemplateSpec::computePopCount(const StrikeForceBuildTemplateSpec *buildTmpl) const
{
	const StrikeForceBuildTemplateSpec *bt = buildTmpl ? buildTmpl : buildTemplateForSubfaction(subfaction);
	int pop = 0;
	for (const StrikeForceElementSpec &e : elements)
	{
		const StrikeForceChoiceUnit *cu = findChoiceInBuildTemplate(bt, e.objectHash, e.objectName);
		const int unitPop = cu ? std::max(1, cu->popCount) : 1;
		pop += unitPop * std::max(0, e.count);
	}
	return pop;
}

int StrikeForceTemplateSpec::computeRequiredTier(const StrikeForceBuildTemplateSpec *buildTmpl) const
{
	const StrikeForceBuildTemplateSpec *bt = buildTmpl ? buildTmpl : buildTemplateForSubfaction(subfaction);
	int reqTier = 1;
	for (const StrikeForceElementSpec &e : elements)
	{
		if (e.count <= 0)
			continue;
		if (const StrikeForceChoiceUnit *cu = findChoiceInBuildTemplate(bt, e.objectHash, e.objectName))
			reqTier = std::max(reqTier, cu->tier);
	}
	return reqTier;
}

int StrikeForceTemplateSpec::computeTotalCost(const StrikeForceBuildTemplateSpec *buildTmpl) const
{
	const StrikeForceBuildTemplateSpec *bt = buildTmpl ? buildTmpl : buildTemplateForSubfaction(subfaction);
	int cost = 0;
	for (const StrikeForceElementSpec &e : elements)
	{
		if (e.count <= 0)
			continue;
		int unitCost = 300;
		if (const StrikeForceChoiceUnit *cu = findChoiceInBuildTemplate(bt, e.objectHash, e.objectName))
			unitCost = cu->cost;
		else if (SageAssetManager *mgr = SageAssetManager::mapManager() ? SageAssetManager::mapManager() : TheSageAssetManager)
		{
			if (const Sage::Asset *go = !e.objectName.empty() ? mgr->find("GameObject", e.objectName.c_str())
			                                                   : mgr->find(Sage::hash("GameObject"), e.objectHash))
			{
				if (go->data && go->size > 0)
					unitCost = static_cast<int>(Sage::TokenObject::root(*go).getNumber("BuildCost", 300.0f));
			}
		}
		cost += unitCost * e.count;
	}
	return cost;
}

// 0x004EFDE3: weight class 0..4 (UL/L/M/H/UH) selected by comparing total unit cost against build template thresholds
int StrikeForceTemplateSpec::computeWeightClass(const StrikeForceBuildTemplateSpec *buildTmpl) const
{
	const StrikeForceBuildTemplateSpec *bt = buildTmpl ? buildTmpl : buildTemplateForSubfaction(subfaction);
	const int cost = computeTotalCost(bt);
	if (!bt || !bt->valid)
	{
		if (cost <= 1000) return 0;
		if (cost <= 2500) return 1;
		if (cost <= 5000) return 2;
		if (cost <= 8000) return 3;
		return 4;
	}
	for (int w = 0; w < 4; ++w)
	{
		if (bt->tierCost[w] > 0 && cost <= bt->tierCost[w])
			return w;
	}
	return 4;
}

bool StrikeForceTemplateSpec::hasBuilderUnit() const
{
	for (const StrikeForceElementSpec &e : elements)
	{
		if (e.count <= 0)
			continue;
		const std::string low = toLowerAscii(e.objectName);
		if (low.find("mcv") != std::string::npos
			|| low.find("explorer") != std::string::npos
			|| low.find("emissary") != std::string::npos
			|| low.find("droneship") != std::string::npos
			|| low.find("minidroneship") != std::string::npos
			|| low.find("surveyor") != std::string::npos)
			return true;
	}
	return false;
}

// ---------------------------------------------------------------------------
// Public Helpers & Queries
// ---------------------------------------------------------------------------
bool isStrategicMapName(const char *mapPathOrName)
{
	if (!mapPathOrName || !*mapPathOrName)
		return false;
	const std::string low = toLowerAscii(mapPathOrName);
	return low.find("metagameworld") != std::string::npos;
}

ParentFaction parentFactionOf(int subfaction)
{
	if (subfaction < 0 || subfaction >= SUBFACTION_COUNT)
		return PARENT_FACTION_GDI;
	return static_cast<ParentFaction>(subfaction % 3);
}

const char *subfactionSideName(int subfaction)
{
	switch (subfaction)
	{
		case SUBFACTION_GDI: return "GDI";
		case SUBFACTION_NOD: return "NOD";
		case SUBFACTION_ALIEN: return "Alien";
		case SUBFACTION_STEEL_TALONS: return "SteelTalons";
		case SUBFACTION_BLACK_HAND: return "BlackHand";
		case SUBFACTION_REAPER_17: return "Reaper17";
		case SUBFACTION_ZOCOM: return "ZOCOM";
		case SUBFACTION_MARKED_OF_KANE: return "MarkedOfKane";
		case SUBFACTION_TRAVELER_59: return "Traveler59";
		default: return "GDI";
	}
}

const char *subfactionPlayerTemplateName(int subfaction)
{
	switch (subfaction)
	{
		case SUBFACTION_GDI: return "FactionGDI";
		case SUBFACTION_NOD: return "FactionNOD";
		case SUBFACTION_ALIEN: return "FactionAlien";
		case SUBFACTION_STEEL_TALONS: return "FactionSteelTalons";
		case SUBFACTION_BLACK_HAND: return "FactionBlackHand";
		case SUBFACTION_REAPER_17: return "FactionReaper17";
		case SUBFACTION_ZOCOM: return "FactionZOCOM";
		case SUBFACTION_MARKED_OF_KANE: return "FactionMarkedOfKane";
		case SUBFACTION_TRAVELER_59: return "FactionTraveler59";
		default: return "FactionGDI";
	}
}

const char *subfactionDisplayNameKey(int subfaction)
{
	switch (subfaction)
	{
		case SUBFACTION_GDI: return "NAME:GDI";
		case SUBFACTION_NOD: return "NAME:NOD";
		case SUBFACTION_ALIEN: return "NAME:Alien";
		case SUBFACTION_STEEL_TALONS: return "NAME:SteelTalons";
		case SUBFACTION_BLACK_HAND: return "NAME:BlackHand";
		case SUBFACTION_REAPER_17: return "NAME:Reaper17";
		case SUBFACTION_ZOCOM: return "NAME:ZOCOM";
		case SUBFACTION_MARKED_OF_KANE: return "NAME:MarkedOfKane";
		case SUBFACTION_TRAVELER_59: return "NAME:Traveler59";
		default: return "NAME:GDI";
	}
}

const char *subfactionBaseObjectName(int subfaction)
{
	switch (parentFactionOf(subfaction))
	{
		case PARENT_FACTION_GDI: return "GDIMetaBase";
		case PARENT_FACTION_NOD: return "NODMetaBase";
		case PARENT_FACTION_ALIEN: return "AlienMetaBase";
		default: return "GDIMetaBase";
	}
}

int subfactionFromString(const char *name)
{
	if (!name || !*name)
		return SUBFACTION_INVALID;
	std::string low = toLowerAscii(name);
	if (low.compare(0, 15, "playertemplate:") == 0)
		low.erase(0, 15);
	if (low.compare(0, 7, "faction") == 0 && low.size() > 7)
		low.erase(0, 7);
	if (low == "gdi" || low == "strikeforcebuildtemplategdi") return SUBFACTION_GDI;
	if (low == "nod" || low == "strikeforcebuildtemplatenod") return SUBFACTION_NOD;
	if (low == "alien" || low == "scrin" || low == "strikeforcebuildtemplatealien") return SUBFACTION_ALIEN;
	if (low == "steeltalons" || low == "steel_talons" || low == "strikeforcebuildtemplatesteeltalons") return SUBFACTION_STEEL_TALONS;
	if (low == "blackhand" || low == "black_hand" || low == "strikeforcebuildtemplateblackhand") return SUBFACTION_BLACK_HAND;
	if (low == "reaper17" || low == "reaper_17" || low == "strikeforcebuildtemplatereaper17") return SUBFACTION_REAPER_17;
	if (low == "zocom" || low == "strikeforcebuildtemplatezocom") return SUBFACTION_ZOCOM;
	if (low == "markedofkane" || low == "marked_of_kane" || low == "strikeforcebuildtemplatemarkedofkane") return SUBFACTION_MARKED_OF_KANE;
	if (low == "traveler59" || low == "traveler_59" || low == "strikeforcebuildtemplatetraveler59") return SUBFACTION_TRAVELER_59;
	return SUBFACTION_INVALID;
}

int resolveSpecialPowerMetaGameOp(const char *specialPowerName)
{
	if (!specialPowerName || !*specialPowerName)
		return MGOP_INVALID;
	SageAssetManager *mgrs[2] = { SageAssetManager::mapManager(), TheSageAssetManager };
	for (SageAssetManager *mgr : mgrs)
	{
		if (!mgr)
			continue;
		if (const Sage::Asset *sp = mgr->find("SpecialPowerTemplate", specialPowerName))
		{
			if (sp->data && sp->size > 0)
			{
				const int op = Sage::TokenObject::root(*sp).getInt("MetaGameOperation", MGOP_INVALID);
				if (op >= 0 && op < MGOP_COUNT)
					return op;
			}
		}
	}
	return MGOP_INVALID;
}

std::string resolveWeakObjectName(uint32_t instanceId)
{
	if (instanceId == 0)
		return std::string();
	DataStores &st = stores();
	const auto it = st.weakObjectHashToName.find(instanceId);
	if (it != st.weakObjectHashToName.end())
		return it->second;

	SageAssetManager *mgrs[2] = { SageAssetManager::mapManager(), TheSageAssetManager };
	for (SageAssetManager *mgr : mgrs)
	{
		if (!mgr)
			continue;
		if (const Sage::Asset *a = mgr->find(Sage::hash("GameObject"), instanceId))
		{
			const char *nm = a->instanceName();
			if (nm && *nm)
			{
				st.weakObjectHashToName[instanceId] = nm;
				return nm;
			}
		}
	}
	return std::string();
}

void ensureLoaded()
{
	if (!Sage::kwMetaGameCoreOn())
		return;
	if (!stores().globalLoaded)
		loadFromAssetDatabase();
	ensureCustomStrikeForcesLoaded();
}

void loadFromAssetDatabase()
{
	if (!Sage::kwMetaGameCoreOn() || !TheSageAssetManager)
		return;
	Sage::ScopedGame sg(TheSageAssetManager->game());
	DataStores &st = stores();
	indexObjectAndUpgradeHashes(TheSageAssetManager);

	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("MetaGameStaticData")))
		if (a && a->data && a->size > 0)
			parseStaticDataAsset(*a, st.staticSpec);

	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("StrikeForceBuildTemplate")))
		if (a && a->data && a->size > 0)
			parseBuildTemplateAsset(*a);

	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("MetagameOperationsInfoType")))
		if (a && a->data && a->size > 0)
			parseOperationInfoAsset(*a);

	for (const Sage::Asset *a : TheSageAssetManager->database().all(Sage::hash("MetaGameMapZoneData")))
		if (a && a->data && a->size > 0)
			parseMapZoneAsset(*a);

	st.activeOperations.clear();
	for (const OperationInfoSpec &op : st.operationsById)
		if (op.valid)
			st.activeOperations.push_back(op);

	// Load preset StrikeForces from data\metagamemisc\strikeforces.dat (0x005D41F6)
	st.presetTemplates.clear();
	std::vector<uint8_t> sfBytes;
	if (TheSageAssetManager->files().read("data\\metagamemisc\\strikeforces.dat", sfBytes))
		parseALAE2STRBuffer(sfBytes, false, st.presetTemplates);

	st.globalLoaded = true;
}

void loadMapStrategicMetadata(SageAssetManager *mapMgr)
{
	if (!Sage::kwMetaGameCoreOn())
		return;
	ensureLoaded();
	SageAssetManager *mgr = mapMgr ? mapMgr : (SageAssetManager::mapManager() ? SageAssetManager::mapManager() : TheSageAssetManager);
	if (!mgr)
		return;
	Sage::ScopedGame sg(mgr->game());
	DataStores &st = stores();
	indexObjectAndUpgradeHashes(mgr);

	for (const Sage::Asset *a : mgr->database().all(Sage::hash("MetaGameStaticData")))
		if (a && a->data && a->size > 0)
			parseStaticDataAsset(*a, st.staticSpec);

	for (const Sage::Asset *a : mgr->database().all(Sage::hash("StrikeForceBuildTemplate")))
		if (a && a->data && a->size > 0)
			parseBuildTemplateAsset(*a);

	for (const Sage::Asset *a : mgr->database().all(Sage::hash("MetagameOperationsInfoType")))
		if (a && a->data && a->size > 0)
			parseOperationInfoAsset(*a);

	for (const Sage::Asset *a : mgr->database().all(Sage::hash("MetaGameMapZoneData")))
		if (a && a->data && a->size > 0)
			parseMapZoneAsset(*a);

	st.activeOperations.clear();
	for (const OperationInfoSpec &op : st.operationsById)
		if (op.valid)
			st.activeOperations.push_back(op);

	scanStrategicGameObjectMeta(mgr);

	// Refresh weak object names in preset/custom StrikeForce templates now that metagame.manifest is mounted
	for (StrikeForceTemplateSpec &tmpl : st.presetTemplates)
		for (StrikeForceElementSpec &el : tmpl.elements)
			if (el.objectName.empty() && el.objectHash != 0)
				el.objectName = resolveWeakObjectName(el.objectHash);
	for (StrikeForceTemplateSpec &tmpl : st.customTemplates)
		for (StrikeForceElementSpec &el : tmpl.elements)
			if (el.objectName.empty() && el.objectHash != 0)
				el.objectName = resolveWeakObjectName(el.objectHash);

	st.mapLoaded = true;
}

void reset()
{
	stores() = DataStores();
}

const StaticDataSpec &staticData()
{
	ensureLoaded();
	return stores().staticSpec;
}

const StrikeForceBuildTemplateSpec *buildTemplateForSubfaction(int subfaction)
{
	ensureLoaded();
	if (subfaction < 0 || subfaction >= SUBFACTION_COUNT)
		return nullptr;
	const StrikeForceBuildTemplateSpec &bt = stores().buildTemplates[subfaction];
	return bt.valid ? &bt : nullptr;
}

const OperationInfoSpec *operationInfo(int opId)
{
	ensureLoaded();
	const DataStores &st = stores();
	if (opId < 0 || opId >= static_cast<int>(st.operationsById.size()))
		return nullptr;
	const OperationInfoSpec &op = st.operationsById[opId];
	return op.valid ? &op : nullptr;
}

const std::vector<OperationInfoSpec> &allOperations()
{
	ensureLoaded();
	return stores().activeOperations;
}

const std::vector<MapZoneSpec> &allMapZones()
{
	ensureLoaded();
	return stores().mapZones;
}

const MapZoneSpec *findMapZone(const char *zoneName)
{
	if (!zoneName || !*zoneName)
		return nullptr;
	ensureLoaded();
	for (const MapZoneSpec &z : stores().mapZones)
		if (_stricmp(z.name.c_str(), zoneName) == 0)
			return &z;
	return nullptr;
}

const MetaBaseTemplateMeta *findMetaBaseMeta(const char *baseObjectName)
{
	if (!baseObjectName || !*baseObjectName)
		return nullptr;
	ensureLoaded();
	const DataStores &st = stores();
	const auto it = st.metaBases.find(toLowerAscii(baseObjectName));
	return it != st.metaBases.end() ? &it->second : nullptr;
}

const MetaBaseTemplateMeta *metaBaseMetaForSubfaction(int subfaction)
{
	return findMetaBaseMeta(subfactionBaseObjectName(subfaction));
}

const StratBuildingObjectMeta *findStratBuildingMeta(const char *objectName)
{
	if (!objectName || !*objectName)
		return nullptr;
	ensureLoaded();
	const DataStores &st = stores();
	const auto it = st.stratBuildings.find(toLowerAscii(objectName));
	return it != st.stratBuildings.end() ? &it->second : nullptr;
}

void collectStrategicObjectNamesToImport(SageAssetManager *mapMgr, std::vector<std::string> &outRawNames)
{
	outRawNames.clear();
	if (!Sage::kwMetaGameCoreOn())
		return;
	SageAssetManager *mgr = mapMgr ? mapMgr : (SageAssetManager::mapManager() ? SageAssetManager::mapManager() : TheSageAssetManager);
	if (!mgr)
		return;

	std::set<std::string> uniqueNames;
	auto addIfPresent = [&](const std::string &nm)
	{
		if (nm.empty())
			return;
		if (const Sage::Asset *a = mgr->find("GameObject", nm.c_str()))
			uniqueNames.insert(a->instanceName());
	};

	// Every GameObject inside data\metagame.manifest stream
	for (const Sage::Asset *go : mgr->database().all(Sage::hash("GameObject")))
	{
		if (!go || !go->source)
			continue;
		const std::string src = toLowerAscii(go->source);
		if (src.find("metagame") != std::string::npos)
		{
			const char *nm = go->instanceName();
			if (nm && *nm)
				uniqueNames.insert(nm);
		}
	}

	const DataStores &st = stores();
	addIfPresent(st.staticSpec.battleMarker);
	addIfPresent(st.staticSpec.moveTurnMarker);
	addIfPresent("GDIMetaBase");
	addIfPresent("NODMetaBase");
	addIfPresent("AlienMetaBase");
	addIfPresent("GDIMetaGamePowerStore");
	addIfPresent("NODMetaGamePowerStore");
	addIfPresent("AlienMetaGamePowerStore");
	addIfPresent("MetaGameTutorialPowerStore");
	addIfPresent("MG_Alien_Tower");
	addIfPresent("ALIENMetaTower");

	for (int sub = 0; sub < SUBFACTION_COUNT; ++sub)
	{
		const StrikeForceBuildTemplateSpec &bt = st.buildTemplates[sub];
		if (!bt.valid)
			continue;
		for (int w = 0; w < 5; ++w)
			addIfPresent(bt.mapRep[w]);
	}
	for (const OperationInfoSpec &op : st.activeOperations)
	{
		addIfPresent(op.markerTemplateName);
		addIfPresent(op.objectMarkerTemplateName);
	}
	for (const auto &kv : st.metaBases)
	{
		addIfPresent(kv.second.objectName);
		for (int i = 0; i < 5; ++i)
			addIfPresent(kv.second.upgradeBaseStratObject[i]);
	}
	for (const auto &kv : st.stratBuildings)
		addIfPresent(kv.second.objectName);

	outRawNames.assign(uniqueNames.begin(), uniqueNames.end());
}

std::vector<StrikeForceTemplateSpec> strikeForceTemplatesForSubfaction(int subfaction, bool includePresets, bool includeCustom)
{
	ensureLoaded();
	std::vector<StrikeForceTemplateSpec> out;
	const DataStores &st = stores();
	if (includePresets)
	{
		for (const StrikeForceTemplateSpec &t : st.presetTemplates)
			if (subfaction < 0 || t.subfaction == subfaction)
				out.push_back(t);
	}
	if (includeCustom)
	{
		for (const StrikeForceTemplateSpec &t : st.customTemplates)
			if (subfaction < 0 || t.subfaction == subfaction)
				out.push_back(t);
	}
	return out;
}

const StrikeForceTemplateSpec *findStrikeForceTemplate(int subfaction, const char *idOrName)
{
	if (!idOrName || !*idOrName)
		return nullptr;
	ensureLoaded();
	const DataStores &st = stores();
	for (const StrikeForceTemplateSpec &t : st.customTemplates)
		if ((subfaction < 0 || t.subfaction == subfaction) && _stricmp(t.id.c_str(), idOrName) == 0)
			return &t;
	for (const StrikeForceTemplateSpec &t : st.presetTemplates)
		if ((subfaction < 0 || t.subfaction == subfaction) && _stricmp(t.id.c_str(), idOrName) == 0)
			return &t;
	return nullptr;
}

const StrikeForceTemplateSpec *findStrikeForceTemplateAnySubfaction(const char *idOrName)
{
	return findStrikeForceTemplate(-1, idOrName);
}

bool saveCustomStrikeForceTemplate(const StrikeForceTemplateSpec &tmpl, std::string &outError)
{
	ensureLoaded();
	if (tmpl.id.empty())
	{
		outError = "Strike force name cannot be empty.";
		return false;
	}
	if (tmpl.subfaction < 0 || tmpl.subfaction >= SUBFACTION_COUNT)
	{
		outError = "Invalid subfaction.";
		return false;
	}
	if (tmpl.elements.empty() || tmpl.totalUnitCount() <= 0)
	{
		outError = "Strike force must contain at least one unit.";
		return false;
	}
	const StrikeForceBuildTemplateSpec *bt = buildTemplateForSubfaction(tmpl.subfaction);
	if (bt)
	{
		const int pop = tmpl.computePopCount(bt);
		if (pop > bt->maxPop)
		{
			outError = "Strike force exceeds maximum population cap.";
			return false;
		}
		for (const StrikeForceElementSpec &el : tmpl.elements)
		{
			if (const StrikeForceChoiceUnit *cu = findChoiceInBuildTemplate(bt, el.objectHash, el.objectName))
			{
				if (el.count > cu->maximum)
				{
					outError = "Unit count exceeds per-type maximum.";
					return false;
				}
			}
		}
	}

	StrikeForceTemplateSpec normalized = tmpl;
	normalized.isCustom = true;
	if (normalized.wideName.isEmpty())
		normalized.wideName.translate(normalized.id.c_str());
	for (StrikeForceElementSpec &el : normalized.elements)
	{
		if (el.objectHash == 0 && !el.objectName.empty())
			el.objectHash = Sage::instanceHash(el.objectName.c_str());
		if (el.objectName.empty() && el.objectHash != 0)
			el.objectName = resolveWeakObjectName(el.objectHash);
		if (bt)
		{
			if (const StrikeForceChoiceUnit *cu = findChoiceInBuildTemplate(bt, el.objectHash, el.objectName))
			{
				if (el.displayNameKey.empty()) el.displayNameKey = cu->displayNameKey;
				if (el.descriptionKey.empty()) el.descriptionKey = cu->descriptionKey;
				if (el.typeDescriptionKey.empty()) el.typeDescriptionKey = cu->typeDescriptionKey;
				if (el.buttonImage.empty()) el.buttonImage = cu->buttonImage;
			}
		}
	}

	DataStores &st = stores();
	bool replaced = false;
	for (StrikeForceTemplateSpec &existing : st.customTemplates)
	{
		if (existing.subfaction == normalized.subfaction && _stricmp(existing.id.c_str(), normalized.id.c_str()) == 0)
		{
			existing = std::move(normalized);
			replaced = true;
			break;
		}
	}
	if (!replaced)
		st.customTemplates.push_back(std::move(normalized));

	if (!serializeALAE2STRFile(customStrikeForcesPath(), st.customTemplates))
	{
		outError = "Failed to write custom strike force profile file.";
		return false;
	}
	return true;
}

bool deleteCustomStrikeForceTemplate(int subfaction, const char *idOrName)
{
	if (!idOrName || !*idOrName)
		return false;
	ensureLoaded();
	DataStores &st = stores();
	bool removed = false;
	for (auto it = st.customTemplates.begin(); it != st.customTemplates.end();)
	{
		if ((subfaction < 0 || it->subfaction == subfaction) && _stricmp(it->id.c_str(), idOrName) == 0)
		{
			it = st.customTemplates.erase(it);
			removed = true;
		}
		else
			++it;
	}
	if (removed)
		serializeALAE2STRFile(customStrikeForcesPath(), st.customTemplates);
	return removed;
}

bool isTutorialWarningSeen()
{
	FILE *fp = std::fopen(profileIniPath().c_str(), "rb");
	if (!fp)
		return false;
	char buf[256] = {};
	const size_t n = std::fread(buf, 1, sizeof(buf) - 1, fp);
	std::fclose(fp);
	buf[n] = '\0';
	return std::strstr(buf, "TutorialWarningSeen=1") != nullptr;
}

void setTutorialWarningSeen(bool seen)
{
	FILE *fp = std::fopen(profileIniPath().c_str(), "wb");
	if (!fp)
		return;
	std::fprintf(fp, "TutorialWarningSeen=%d\r\n", seen ? 1 : 0);
	std::fclose(fp);
}

} // namespace KWMetaGame
