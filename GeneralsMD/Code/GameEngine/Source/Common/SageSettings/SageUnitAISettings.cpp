// SageUnitAISettings.cpp -- see SageUnitAISettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageUnitAISettings.h"

#include "Common/GlobalData.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "GameLogic/RA3ObjectStatuses.h"
#include "GameLogic/Object.h"

SageUnitAISettings &SageUnitAISettings::get()
{
	static SageUnitAISettings s_settings;
	return s_settings;
}

void SageUnitAISettings::load(SageAssetManager *mgr)
{
	*this = SageUnitAISettings();
	if (TheGlobalData)
	{
		m_minDistFromEdgeOfMapForBuild = TheGlobalData->m_MinDistFromEdgeOfMapForBuild;
		m_supplyBuildBorder = TheGlobalData->m_SupplyBuildBorder;
		m_maxLineBuildObjects = TheGlobalData->m_maxLineBuildObjects;
		m_maxTunnelCapacity = TheGlobalData->m_maxTunnelCapacity;
		m_minLowEnergyProductionSpeed = TheGlobalData->m_MinLowEnergyProductionSpeed;
		m_maxLowEnergyProductionSpeed = TheGlobalData->m_MaxLowEnergyProductionSpeed;
		m_lowEnergyPenaltyModifier = TheGlobalData->m_LowEnergyPenaltyModifier;
		m_sellPercentage = TheGlobalData->m_sellPercentage;
		m_defaultStructureRubbleHeight = TheGlobalData->m_defaultStructureRubbleHeight;
		m_selectionFlashSaturationFactor = TheGlobalData->m_selectionFlashSaturationFactor;
		m_selectionFlashHouseColor = TheGlobalData->m_selectionFlashHouseColor;
		m_partitionCellSize = TheGlobalData->m_partitionCellSize;
		m_movementPenaltyDamageState = (Int)TheGlobalData->m_movementPenaltyDamageState;
	}

	const SageSettingsSource s(mgr, "UnitAISettings", "Settings_UnitAI");
	if (!s.isValid())
		return;
	m_loaded = TRUE;
	m_minLowEnergyProductionSpeed = s.real("MinLowEnergyProductionSpeed", 0.5f);
	m_maxLowEnergyProductionSpeed = s.real("MaxLowEnergyProductionSpeed", 0.8f);
	m_lowEnergyPenaltyModifier = s.real("LowEnergyPenaltyModifier", 1.0f);
	m_sellPercentage = s.real("SellPercentage", 0.5f);
	m_skipMoveMinDistance = s.real("SkipMoveMinDistance", 10.0f);
	m_formationMoveClusterRange = s.real("FormationMoveClusterRange", 200.0f);
	m_aiIgnoreDuplicateMoveCommandDistance = s.real("AIIgnoreDuplicateMoveCommandDistance", 20.0f);
	m_humanIgnoreDuplicateMoveCommandDistance = s.real("HumanIgnoreDuplicateMoveCommandDistance", 5.0f);
	m_considerHumanDuplicateMoveCommandDistance = s.real("ConsiderHumanDuplicateMoveCommandDistance", 100.0f);
	m_scatterDistance = s.real("ScatterDistance", 100.0f);
	m_attackMovementPersistFrames = s.integer("AttackMovementPersistFrames", Sage::isUprisingData() ? 2 : 0);
	m_captureWaitTime = s.real("CaptureWaitTime", 2.0f);
	m_captureWaitDistance = s.real("CaptureWaitDistance", 20.0f);

	// The rest only for the two games whose program was read for it: Tiberian Twilight keeps the engine's values
	if (!Sage::isRedAlert3Family())
		return;
	m_ownPlacement = TRUE;
	m_minDistFromEdgeOfMapForBuild = s.real("MinDistFromEdgeOfMapForBuild", 30.0f);
	m_supplyBuildBorder = s.real("SupplyBuildBorder", 20.0f);
	m_maxLineBuildObjects = s.integer("MaxLineBuildObjects", 50);
	m_maxTunnelCapacity = s.integer("MaxTunnelCapacity", 3);
	m_damageRadiusMinimumForSplash = s.real("DamageRadiusMinimumForSplash", 0.0f);
	m_unlookPersistDuration = s.real("UnlookPersistDuration", 10.0f);
	m_defaultStructureRubbleHeight = s.real("DefaultStructureRubbleHeight", 8.0f);
	m_selectionFlashSaturationFactor = s.real("SelectionFlashSaturationFactor", 0.5f);
	m_selectionFlashHouseColor = s.boolean("SelectionFlashHouseColor", FALSE);
	m_garrisonedRangeMultiplier = s.real("GarrisonedRangeMultiplier", 1.5f);
	m_groupMoveClickToGatherAreaFactor = s.real("GroupMoveClickToGatherAreaFactor", 0.5f);
	m_invisibilityOpacityCycleFrames = s.integer("InvisibilityOpacityCycleFrames", 60);
	m_partitionCellSize = s.real("PartitionCellSize", 40.0f);
	m_movementPenaltyDamageState = s.integer("MovementPenaltyDamageState", 2);
	m_parachuteDriftSpeed = s.real("ParachuteDriftSpeed", 2.0f);
	m_parachuteLandTime = s.real("ParachuteLandTime", 1.5f);
	s.filter("VictoryConditionUnitObjectFilter", m_victoryUnitFilter);
	s.filter("VictoryConditionStructureObjectFilter", m_victoryStructureFilter);
}

void SageUnitAISettings::applyToEngine() const
{
	if (!m_loaded || !TheWritableGlobalData)
		return;
	GlobalData &g = *TheWritableGlobalData;
	g.m_MinLowEnergyProductionSpeed = m_minLowEnergyProductionSpeed;
	g.m_MaxLowEnergyProductionSpeed = m_maxLowEnergyProductionSpeed;
	g.m_LowEnergyPenaltyModifier = m_lowEnergyPenaltyModifier;
	g.m_sellPercentage = m_sellPercentage;
	if (!m_ownPlacement)
		return;
	// The original never reads MinDistFromEdgeOfMapForBuild (+12): a building may stand up to the map's edge, its cells
	// strictly inside (4E7590, 5535F0)
	g.m_MinDistFromEdgeOfMapForBuild = 0.0f;
	g.m_SupplyBuildBorder = m_supplyBuildBorder;
	g.m_maxLineBuildObjects = m_maxLineBuildObjects;
	g.m_maxTunnelCapacity = m_maxTunnelCapacity;
	// 6234A0: (int)(seconds x frames a second), given to the shroud's manager as a map opens (9908E0)
	g.m_unlookPersistDuration = (UnsignedInt)(m_unlookPersistDuration * (Real)LOGICFRAMES_PER_SECOND);
	g.m_defaultStructureRubbleHeight = m_defaultStructureRubbleHeight;
	g.m_selectionFlashSaturationFactor = m_selectionFlashSaturationFactor;
	g.m_selectionFlashHouseColor = m_selectionFlashHouseColor;
	g.m_groupMoveClickToGatherFactor = m_groupMoveClickToGatherAreaFactor;
	g.m_partitionCellSize = m_partitionCellSize;
	g.m_movementPenaltyDamageState = (BodyDamageType)m_movementPenaltyDamageState;
}

void SageUnitAISettings::setFromGameDataIni(const std::map<std::string, float> &values)
{
	const char *old = GGC_LOGIC_ENV("GGC_CC3_GAMEDATA_OLD");
	if (m_loaded || values.empty() || !TheWritableGlobalData || !Sage::tiberiumGame() ||
	    (old != nullptr && old[0] == '1'))
		return;
	m_fromGameDataIni = TRUE;
	GlobalData &g = *TheWritableGlobalData;
	auto get = [&values](const char *name, Real &to, Real scale) {
		const auto it = values.find(name);
		if (it == values.end())
			return FALSE;
		to = it->second * scale;
		return TRUE;
	};
	// (A65530, +12EC: 5DD926; below 0: no adjustment)
	if (get("GarrisonedRangeMultiplier", m_garrisonedRangeMultiplier, 1.0f) && m_garrisonedRangeMultiplier < 0.0f)
		m_garrisonedRangeMultiplier = 1.0f;
	// (A64BE0, +CDC: 4DF9E5 to the shroud's manager; milliseconds, 40A953 rounds the frames up)
	Real unlook = 0.0f;
	if (get("UnlookPersistDuration", unlook, 1.0f))
	{
		m_unlookPersistDuration = unlook * 0.001f;
		g.m_unlookPersistDuration = (UnsignedInt)ceil((double)unlook * (double)((Real)LOGICFRAMES_PER_SECOND * 0.001f));
	}
	// (A63DE0, A63DF0, +F8, +FC: 665BDD)
	get("UnitDamagedThreshold", g.m_unitDamagedThresh, 1.0f);
	get("UnitReallyDamagedThreshold", g.m_unitReallyDamagedThresh, 1.0f);
	// (A64A10, +C60: 5A111F, 5A5A7F)
	if (get("GroupMoveClickToGatherAreaFactor", m_groupMoveClickToGatherAreaFactor, 1.0f))
		g.m_groupMoveClickToGatherFactor = m_groupMoveClickToGatherAreaFactor;
	// (+C54: 609F4F)
	if (get("SelectionFlashSaturationFactor", m_selectionFlashSaturationFactor, 1.0f))
		g.m_selectionFlashSaturationFactor = m_selectionFlashSaturationFactor;
	// (A64AB0, +C98: 566FDD)
	if (get("SellPercentage", m_sellPercentage, 0.01f))
		g.m_sellPercentage = m_sellPercentage;
	// (A64700.., +AD4, +AD8, +ADC: 673099)
	if (get("MinLowEnergyProductionSpeed", m_minLowEnergyProductionSpeed, 1.0f))
		g.m_MinLowEnergyProductionSpeed = m_minLowEnergyProductionSpeed;
	if (get("MaxLowEnergyProductionSpeed", m_maxLowEnergyProductionSpeed, 1.0f))
		g.m_MaxLowEnergyProductionSpeed = m_maxLowEnergyProductionSpeed;
	if (get("LowEnergyPenaltyModifier", m_lowEnergyPenaltyModifier, 1.0f))
		g.m_LowEnergyPenaltyModifier = m_lowEnergyPenaltyModifier;
	// CC3 1.9 GlobalData FieldParse 0xA639E0 (+0xAC8 / +0xACC / +0xAD0 / +0xAF4, E1 + E2: read in 0x56F3B9 & 0x57472E)
	const char *placeOld = GGC_LOGIC_ENV("GGC_CC3_BUILD_PLACEMENT_OLD");
	if (!(placeOld != nullptr && placeOld[0] == '1'))
	{
		if (get("MinDistFromEdgeOfMapForBuild", m_minDistFromEdgeOfMapForBuild, 1.0f))
			g.m_MinDistFromEdgeOfMapForBuild = m_minDistFromEdgeOfMapForBuild;
		if (get("SupplyBuildBorder", m_supplyBuildBorder, 1.0f))
			g.m_SupplyBuildBorder = m_supplyBuildBorder;
		get("AllowedHeightVariationForBuilding", g.m_allowedHeightVariationForBuilding, 1.0f);
		Real maxLine = 0.0f;
		if (get("MaxLineBuildObjects", maxLine, 1.0f) && maxLine > 0.0f)
		{
			m_maxLineBuildObjects = (Int)maxLine;
			g.m_maxLineBuildObjects = m_maxLineBuildObjects;
		}
	}
}

Real SageUnitAISettings::garrisonedReach(const Object *obj, Real multiplier, Real reach) const
{
	if (!m_fromGameDataIni || multiplier <= 1.0f || obj == nullptr || !RA3WeaponStatuses::isOn(obj, "INSIDE_GARRISON"))
		return reach;
	const Real sees = obj->getVisionRange() + obj->getGeometryInfo().getBoundingCircleRadius();
	return reach > sees ? sees : reach;
}

Real SageUnitAISettings::garrisonedRange(const Object *obj) const
{
	if (m_garrisonedRangeMultiplier == 1.0f || obj == nullptr || !RA3WeaponStatuses::isOn(obj, "INSIDE_GARRISON"))
		return 1.0f;
	return m_garrisonedRangeMultiplier;
}

Real SageUnitAISettings::opacityPhasePerFrame() const
{
	// 532AC0: sin(2 pi x (client frame % N) / N), 30 client frames a second: two to a logic frame
	const Int n = m_invisibilityOpacityCycleFrames > 0 ? m_invisibilityOpacityCycleFrames : 1;
	return 2.0f * PI * 30.0f / ((Real)n * (Real)LOGICFRAMES_PER_SECOND);
}
