// SageAIDataSettings.cpp -- see SageAIDataSettings.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageAIDataSettings.h"

#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageSettings/SageCameraSettings.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "GameLogic/AI.h"

SageAIDataSettings &SageAIDataSettings::get()
{
	static SageAIDataSettings s_settings;
	return s_settings;
}

void SageAIDataSettings::load(SageAssetManager *mgr)
{
	*this = SageAIDataSettings();
	const SageSettingsSource s(mgr, "AIData", "AIData");
	if (!s.isValid())
		return;
	m_loaded = TRUE;
	m_structureSeconds = s.real("StructureSeconds", 0.0f);
	m_teamSeconds = s.real("TeamSeconds", 0.0f);
	m_resourcesWealthy = s.integer("ResourcesWealthy", 0);
	m_resourcesPoor = s.integer("ResourcesPoor", 0);
	m_structuresWealthyMod = s.real("StructuresWealthyMod", 0.0f);
	m_teamWealthyMod = s.real("TeamWealthyMod", 0.0f);
	m_structuresPoorMod = s.real("StructuresPoorMod", 0.0f);
	m_teamPoorMod = s.real("TeamPoorMod", 0.0f);
	m_teamResourcesToBuild = s.real("TeamResourcesToBuild", 0.0f);
	m_guardChaseUnitFrames = s.unsignedInt("GuardChaseUnitFrames", 0);
	m_guardEnemyScanRate = s.unsignedInt("GuardEnemyScanRate", 7);
	m_guardEnemyReturnScanRate = s.unsignedInt("GuardEnemyReturnScanRate", 15);
	m_wallHeight = s.real("WallHeight", 0.0f);
	m_skirmishGroupFudgeValue = s.real("SkirmishGroupFudgeValue", 0.0f);
	m_maxRecruitDistance = s.real("MaxRecruitDistance", 0.0f);
	m_repulsedDistance = s.real("RepulsedDistance", 0.0f);
	m_minDistanceForGroup = s.real("MinDistanceForGroup", 100.0f);
	m_numTeamsToRecruit = s.integer("Optimization_NumTeamsToRecruit", 10);
	m_timeToKeepMetrics = s.real("Optimization_ConquerMetricsCacheTimeOut", 3.0f);
	m_timeToKeepMayBoard = s.real("Optimization_TimeToCacheCanEnterTransport", 2.0f);
	m_timeToKeepWayToMobile = s.real("Optimization_TimeToCacheCanReachMobileTarget", 1.0f);
	m_timeToKeepWayToImmobile = s.real("Optimization_TimeToCacheCanReachImmobileTarget", 1.0f);
	m_tacticsEmergencyKickPeriod = s.real("Optimization_TacticsEmergencyKickPeriod", 4.0f);
	m_rebuildDelaySeconds = s.integer("RebuildDelaySeconds", 10);
	m_supplyCenterSafeRadius = s.real("SupplyCenterSafeRadius", 250.0f);
	m_aiDozerBoredRadiusModifier = s.real("AIDozerBoredRadiusModifier", 2.0f);
	m_wadeWaterDepth = s.real("WadeWaterDepth", 0.0f);
	m_deepWaterDepth = s.real("DeepWaterDepth", 35.0f);
	m_altCameraZoomOverride = s.real("AltCameraZoomOverride", 0.5f);
	m_altCameraPitchOverride = s.real("AltCameraPitchOverride", 1.4f);
	m_maxRetaliateDistance = s.real("MaxRetaliateDistance", 200.0f);
	m_retaliateFriendsRadius = s.real("RetaliateFriendsRadius", 120.0f);
	m_enableRepulsors = s.boolean("EnableRepulsors", FALSE);
	m_forceSkirmishAI = s.boolean("ForceSkirmishAI", FALSE);
	m_rotateSkirmishBases = s.boolean("RotateSkirmishBases", FALSE);
	m_attackUsesLineOfSight = s.boolean("AttackUsesLineOfSight", TRUE);
	m_aiCrushesInfantry = s.boolean("AICrushesInfantry", TRUE);
	if (!Sage::isRedAlert3Family())
	{
		// (Tiberian Twilight, its program not read: milliseconds, as before)
		m_guardChaseUnitFrames = SageBinaryBinder::msToFramesDuration(m_guardChaseUnitFrames);
		m_guardEnemyScanRate = SageBinaryBinder::msToFramesDuration(m_guardEnemyScanRate);
		m_guardEnemyReturnScanRate = SageBinaryBinder::msToFramesDuration(m_guardEnemyReturnScanRate);
	}
}

void SageAIDataSettings::applyToEngine() const
{
	if (!m_loaded || !TheAI || !TheAI->getAiData())
		return;
	TAiData &d = *const_cast<TAiData *>(TheAI->getAiData());
	d.m_structureSeconds = m_structureSeconds;
	d.m_teamSeconds = m_teamSeconds;
	d.m_resourcesWealthy = m_resourcesWealthy;
	d.m_resourcesPoor = m_resourcesPoor;
	d.m_structuresWealthyMod = m_structuresWealthyMod;
	d.m_teamWealthyMod = m_teamWealthyMod;
	d.m_structuresPoorMod = m_structuresPoorMod;
	d.m_teamPoorMod = m_teamPoorMod;
	d.m_teamResourcesToBuild = m_teamResourcesToBuild;
	d.m_guardChaseUnitFrames = m_guardChaseUnitFrames;
	d.m_guardEnemyScanRate = m_guardEnemyScanRate;
	d.m_guardEnemyReturnScanRate = m_guardEnemyReturnScanRate;
	d.m_wallHeight = m_wallHeight;
	d.m_skirmishGroupFudgeValue = m_skirmishGroupFudgeValue;
	d.m_maxRecruitDistance = m_maxRecruitDistance;
	d.m_repulsedDistance = m_repulsedDistance;
	d.m_minDistanceForGroup = m_minDistanceForGroup;
	d.m_rebuildDelaySeconds = m_rebuildDelaySeconds;
	d.m_supplyCenterSafeRadius = m_supplyCenterSafeRadius;
	d.m_aiDozerBoredRadiusModifier = m_aiDozerBoredRadiusModifier;
	d.m_maxRetaliateDistance = m_maxRetaliateDistance;
	d.m_retaliateFriendsRadius = m_retaliateFriendsRadius;
	d.m_enableRepulsors = m_enableRepulsors;
	d.m_forceSkirmishAI = m_forceSkirmishAI;
	d.m_rotateSkirmishBases = m_rotateSkirmishBases;
	d.m_attackUsesLineOfSight = m_attackUsesLineOfSight;
	d.m_aiCrushesInfantry = m_aiCrushesInfantry;
}

void SageAIDataSettings::syncFromEngine()
{
	if (m_loaded || !TheAI || !TheAI->getAiData())
		return;
	const TAiData &d = *TheAI->getAiData();
	m_structureSeconds = d.m_structureSeconds;
	m_teamSeconds = d.m_teamSeconds;
	m_resourcesWealthy = d.m_resourcesWealthy;
	m_resourcesPoor = d.m_resourcesPoor;
	m_structuresWealthyMod = d.m_structuresWealthyMod;
	m_teamWealthyMod = d.m_teamWealthyMod;
	m_structuresPoorMod = d.m_structuresPoorMod;
	m_teamPoorMod = d.m_teamPoorMod;
	m_teamResourcesToBuild = d.m_teamResourcesToBuild;
	m_guardChaseUnitFrames = d.m_guardChaseUnitFrames;
	m_guardEnemyScanRate = d.m_guardEnemyScanRate;
	m_guardEnemyReturnScanRate = d.m_guardEnemyReturnScanRate;
	m_wallHeight = d.m_wallHeight;
	m_skirmishGroupFudgeValue = d.m_skirmishGroupFudgeValue;
	m_maxRecruitDistance = d.m_maxRecruitDistance;
	m_repulsedDistance = d.m_repulsedDistance;
	m_minDistanceForGroup = d.m_minDistanceForGroup;
	m_rebuildDelaySeconds = d.m_rebuildDelaySeconds;
	m_supplyCenterSafeRadius = d.m_supplyCenterSafeRadius;
	m_aiDozerBoredRadiusModifier = d.m_aiDozerBoredRadiusModifier;
	m_maxRetaliateDistance = d.m_maxRetaliateDistance;
	m_retaliateFriendsRadius = d.m_retaliateFriendsRadius;
	m_enableRepulsors = d.m_enableRepulsors;
	m_forceSkirmishAI = d.m_forceSkirmishAI;
	m_rotateSkirmishBases = d.m_rotateSkirmishBases;
	m_attackUsesLineOfSight = d.m_attackUsesLineOfSight;
	m_aiCrushesInfantry = d.m_aiCrushesInfantry;
	if (CC3CameraEngine::shouldUseDecoupledCamera())
	{
		// CC3 1.9 AIData ctor 0xA6CAD0 (+0xC0 AltCameraZoomOverride = 1.4f, +0xC4 AltCameraPitchOverride = 0.5f):
		m_altCameraZoomOverride = 1.4f;
		m_altCameraPitchOverride = 0.5f;
	}
}
