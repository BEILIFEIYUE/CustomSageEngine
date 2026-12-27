// SageSettingsLog.cpp -- GGC_RA3_SETTINGS_LOG=1: the global settings the engine runs with, once they are all in, one
// "[settings] <name> = <value> (<bits>)" line each: what a SAGE game's settings assets (Common/SageSettings) gave it. For
// comparing two builds, or a run with a changed value (SageSettingsSource.h, GGC_RA3_SETTING_TEST).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/SageSettings/SageBuildSystemSettings.h"
#include "Common/SageSettings/SagePathfindSettings.h"
#include "Common/SageSettings/SageSettingsSource.h"
#include "Common/SageSettings/SageUnitAISettings.h"

#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "GameLogic/AI.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{

void real(const char *name, Real v)
{
	UnsignedInt bits = 0;
	memcpy(&bits, &v, sizeof(bits));
	fprintf(stderr, "[settings] %s = %g (%08X)\n", name, v, bits);
}

void integer(const char *name, Int v)
{
	fprintf(stderr, "[settings] %s = %d\n", name, v);
}

} // namespace

void SageSettings::logEngineValues()
{
	const char *on = getenv("GGC_RA3_SETTINGS_LOG");
	if (on == nullptr || on[0] != '1' || !TheGlobalData)
		return;

#define G_REAL(f) real("GlobalData." #f, TheGlobalData->f)
#define G_INT(f) integer("GlobalData." #f, (Int)TheGlobalData->f)
	G_REAL(m_MinLowEnergyProductionSpeed); G_REAL(m_MaxLowEnergyProductionSpeed); G_REAL(m_LowEnergyPenaltyModifier);
	G_REAL(m_sellPercentage); G_REAL(m_partitionCellSize); G_REAL(m_defaultStructureRubbleHeight);
	G_INT(m_movementPenaltyDamageState); G_REAL(m_SupplyBuildBorder); G_REAL(m_MinDistFromEdgeOfMapForBuild);
	G_INT(m_maxLineBuildObjects); G_INT(m_maxTunnelCapacity); G_INT(m_unlookPersistDuration);
	G_REAL(m_selectionFlashSaturationFactor); G_INT(m_selectionFlashHouseColor); G_REAL(m_groupMoveClickToGatherFactor);
	G_REAL(m_minCameraHeight); G_REAL(m_maxCameraHeight); G_REAL(m_cameraHeight); G_REAL(m_cameraPitch); G_REAL(m_cameraYaw);
	G_REAL(m_scrollAmountCutoff); G_REAL(m_cameraAdjustSpeed); G_REAL(m_shakeSubtleIntensity); G_REAL(m_shakeNormalIntensity);
	G_REAL(m_shakeStrongIntensity); G_REAL(m_shakeSevereIntensity); G_REAL(m_shakeCineExtremeIntensity);
	G_REAL(m_shakeCineInsaneIntensity); G_REAL(m_maxShakeIntensity); G_REAL(m_maxShakeRange);
#undef G_REAL
#undef G_INT

	const SageUnitAISettings &u = SageUnitAISettings::get();
	real("SkipMoveMinDistance", u.m_skipMoveMinDistance);
	real("FormationMoveClusterRange", u.m_formationMoveClusterRange);
	real("ScatterDistance", u.m_scatterDistance);
	integer("AttackMovementPersistFrames", u.m_attackMovementPersistFrames);
	real("AIIgnoreDuplicateMoveCommandDistance", u.m_aiIgnoreDuplicateMoveCommandDistance);
	real("HumanIgnoreDuplicateMoveCommandDistance", u.m_humanIgnoreDuplicateMoveCommandDistance);
	real("ConsiderHumanDuplicateMoveCommandDistance", u.m_considerHumanDuplicateMoveCommandDistance);
	real("CaptureWaitTime", u.m_captureWaitTime);
	real("CaptureWaitDistance", u.m_captureWaitDistance);
	integer("VictoryUnitFilter.isSet", u.m_victoryUnitFilter.isSet());
	integer("VictoryStructureFilter.isSet", u.m_victoryStructureFilter.isSet());
	real("GarrisonedRangeMultiplier", u.m_garrisonedRangeMultiplier);
	real("DamageRadiusMinimumForSplash", u.m_damageRadiusMinimumForSplash);
	real("ParachuteDriftSpeed", u.m_parachuteDriftSpeed);
	integer("InvisibilityOpacityCycleFrames", u.m_invisibilityOpacityCycleFrames);
	const SageBuildSystemSettings &b = SageBuildSystemSettings::get();
	real("AllowedHeightVariationForBuildingPlacement", b.m_allowedHeightVariation);
	real("RotationalSnapIterations", b.m_rotationalSnapIterations);
	real("BuildabilityDisplayRadius", b.m_buildabilityDisplayRadius);
	const SagePathfindSettings &p = SagePathfindSettings::get();
	integer("MaxPathfindCellsPerFrame", p.m_maxPathfindCellsPerFrame);
	integer("MaxCellsAdjustDestination", p.m_maxCellsAdjustDestination);
	integer("MaxCellsAdjustToPossibleDestination", p.m_maxCellsAdjustToPossibleDestination);
	integer("MaxCellsAdjustToNearestValidCell", p.m_maxCellsAdjustToNearestValidCell);
	integer("MaxExtraCollisionResponsePathsPerFrame", p.m_maxExtraCollisionResponsePathsPerFrame);
	integer("MaxExtraMoveAwayFromPathPathsPerFrame", p.m_maxExtraMoveAwayFromPathPathsPerFrame);
	real("LayerZCloseEnough", p.m_layerZCloseEnough);

	if (const TAiData *ai = TheAI ? TheAI->getAiData() : nullptr)
	{
#define A_REAL(f) real("AIData." #f, ai->f)
#define A_INT(f) integer("AIData." #f, (Int)ai->f)
		A_REAL(m_structureSeconds); A_REAL(m_teamSeconds); A_INT(m_resourcesWealthy); A_INT(m_resourcesPoor);
		A_INT(m_forceIdleFramesCount); A_REAL(m_structuresWealthyMod); A_REAL(m_teamWealthyMod); A_REAL(m_structuresPoorMod);
		A_REAL(m_teamPoorMod); A_REAL(m_teamResourcesToBuild); A_REAL(m_guardInnerModifierAI); A_REAL(m_guardOuterModifierAI);
		A_REAL(m_guardInnerModifierHuman); A_REAL(m_guardOuterModifierHuman); A_INT(m_guardChaseUnitFrames);
		A_INT(m_guardEnemyScanRate); A_INT(m_guardEnemyReturnScanRate); A_REAL(m_wallHeight); A_REAL(m_alertRangeModifier);
		A_REAL(m_aggressiveRangeModifier); A_REAL(m_attackPriorityDistanceModifier); A_REAL(m_skirmishGroupFudgeValue);
		A_REAL(m_maxRecruitDistance); A_REAL(m_skirmishBaseDefenseExtraDistance); A_REAL(m_repulsedDistance);
		A_INT(m_enableRepulsors); A_INT(m_forceSkirmishAI); A_INT(m_rotateSkirmishBases); A_INT(m_attackUsesLineOfSight);
		A_INT(m_attackIgnoreInsignificantBuildings); A_INT(m_minInfantryForGroup); A_INT(m_minVehiclesForGroup);
		A_REAL(m_minDistanceForGroup); A_REAL(m_distanceRequiresGroup); A_INT(m_rebuildDelaySeconds);
		A_REAL(m_supplyCenterSafeRadius); A_REAL(m_aiDozerBoredRadiusModifier); A_INT(m_aiCrushesInfantry);
		A_REAL(m_maxRetaliateDistance); A_REAL(m_retaliateFriendsRadius);
#undef A_REAL
#undef A_INT
	}

	if (TheMultiplayerSettings)
	{
		MultiplayerSettings &mp = *TheMultiplayerSettings;
		integer("Multiplayer.StartCountdownTimer", mp.getStartCountdownTimerSeconds());
		integer("Multiplayer.MaxBeaconsPerPlayer", mp.getMaxBeaconsPerPlayer());
		integer("Multiplayer.UseShroud", mp.isShroudInMultiplayer());
		integer("Multiplayer.ShowRandomPlayerTemplate", mp.showRandomPlayerTemplate());
		integer("Multiplayer.ShowRandomStartPos", mp.showRandomStartPos());
		integer("Multiplayer.ShowRandomColor", mp.showRandomColor());
		integer("Multiplayer.StartingMoneyChoices", (Int)mp.getStartingMoneyList().size());
		if (!mp.getStartingMoneyList().empty())
			integer("Multiplayer.DefaultStartingMoney", (Int)mp.getDefaultStartingMoney().countMoney());
		for (Int i = 0; i < mp.getNumColors(); ++i)
			if (const MultiplayerColorDefinition *c = mp.getColor(i))
			{
				const RGBColor day = c->getRGBValue(), night = c->getRGBNightValue();
				fprintf(stderr, "[settings] color %d = %08X %08X, %.6f %.6f %.6f, %.6f %.6f %.6f, %s\n", i, c->getColor(),
				        c->getNightColor(), day.red, day.green, day.blue, night.red, night.green, night.blue, c->getTooltipName().str());
			}
	}

	if (ThePlayerTemplateStore)
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			if (const PlayerTemplate *pt = ThePlayerTemplateStore->getNthPlayerTemplate(i))
			{
				AsciiString shown;
				shown.translate(pt->getDisplayName());
				const RGBColor *c = pt->getPreferredColor();
				fprintf(stderr, "[settings] faction %d = %s key %d side %s playable %d observer %d color %.6f %.6f %.6f building %s name %s\n",
				        i, pt->getName().str(), (Int)pt->getNameKey(), pt->getSide().str(), pt->isPlayableSide(), pt->isObserver(),
				        c->red, c->green, c->blue, pt->getStartingBuilding().str(), shown.str());
			}
	fflush(stderr);
}
